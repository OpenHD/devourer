/* Run the real UsbTransport event loop against an in-memory USB queue.
 * Only the device and event calls are wrapped. Allocation, callback
 * bookkeeping, cancellation, and the TX soft cap use the production code. */
#include "UsbTransport.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace {
std::vector<libusb_transfer *> pending;
unsigned polls, waits;
bool hold_out;
void check(bool ok, const char *reason) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", reason);
    std::exit(1);
  }
}
} // namespace

extern "C" {
libusb_device *__wrap_libusb_get_device(libusb_device_handle *) { return nullptr; }
int __wrap_libusb_get_device_speed(libusb_device *) { return LIBUSB_SPEED_HIGH; }
int __wrap_libusb_get_device_descriptor(libusb_device *, libusb_device_descriptor *desc) {
  *desc = {};
  return 0;
}
int __wrap_libusb_clear_halt(libusb_device_handle *, unsigned char) { return 0; }
int __wrap_libusb_control_transfer(libusb_device_handle *, uint8_t, uint8_t,
                                   uint16_t, uint16_t, unsigned char *data,
                                   uint16_t length, unsigned) {
  if (length)
    std::memset(data, 0, length);
  return length;
}
int __wrap_libusb_submit_transfer(libusb_transfer *t) {
  t->status = LIBUSB_TRANSFER_COMPLETED;
  pending.push_back(t);
  return 0;
}
int __wrap_libusb_cancel_transfer(libusb_transfer *t) {
  t->status = LIBUSB_TRANSFER_CANCELLED;
  return 0;
}
int __wrap_libusb_handle_events_timeout_completed(libusb_context *, timeval *tv, int *) {
  if (tv->tv_sec || tv->tv_usec)
    ++waits;
  else {
    ++polls;
    if (hold_out)
      return 0;
  }
  for (auto *t : std::exchange(pending, {})) {
    // A quiet IN endpoint must not prevent OUT completions.
    if ((t->endpoint & LIBUSB_ENDPOINT_IN) && t->status != LIBUSB_TRANSFER_CANCELLED) {
      pending.push_back(t);
      continue;
    }
    t->actual_length = t->status == LIBUSB_TRANSFER_COMPLETED ? t->length : 0;
    t->callback(t);
  }
  return 0;
}
}

int main() {
  devourer::UsbTransport usb(nullptr, std::make_shared<Logger>(), nullptr,
                            nullptr, false);
  uint8_t packet[64]{};
  const auto submit = [&] { return usb.tx_async(2, packet, sizeof(packet), 0); };
  check(submit() && submit(), "TX-only submission");
  check(polls == 2 && usb.tx_stats().inflight == 1, "TX-only pump");

  // Run a TX burst on the first stop check inside the RX event loop.
  // Never rely on a scheduler race to put the two paths in this state.
  bool sent = false, verified = false;
  usb.rx_loop(256, 1, [](const uint8_t *, int) {}, [&] {
    if (verified)
      return true; // Also queried by the IN cancellation callback.
    if (sent) {
      check(usb.tx_stats().inflight == 0 && pending.size() == 1,
            "quiet RX must service TX before shutdown");
      verified = true;
      return true;
    }
    sent = true;
    for (unsigned i = 0; i < 7; ++i)
      check(submit(), "duplex submission");
    check(polls == 2 && waits == 0 && usb.tx_stats().inflight == 8,
          "duplex TX competed with the RX event loop");
    check(submit() && polls == 3 && usb.tx_stats().inflight == 1,
          "burst did not drain ready transfers");
    // Make OUT completions unavailable to nonblocking polls.
    hold_out = true;
    for (unsigned i = 0; i < 255; ++i)
      check(submit(), "backpressured submission");
    check(waits == 0 && usb.tx_stats().inflight == 256,
          "unexpected blocking below the soft cap");
    check(submit() && waits == 1 && usb.tx_stats().inflight == 1,
          "soft cap must still drain");
    hold_out = false;
    return false;
  });
  check(verified && pending.empty() && usb.tx_stats().inflight == 0,
        "RX loop did not retire all transfers");
  const auto before = polls;
  check(submit() && polls == before + 1, "TX-only pump after RX stops");
  usb.quiesce_tx();
  check(pending.empty() && usb.tx_stats().inflight == 0 && !usb.tx_stats().failed,
        "cancel and drain");
  check(!submit() && polls == before + 1, "send after shutdown");
  std::puts("USB TX completion checks passed");
}
