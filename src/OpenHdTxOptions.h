#pragma once
#include "DeviceConfig.h"
#include <cstdlib>
#include <string_view>

namespace devourer::openhd_tx {
// Select by the backend resolved by WiFiDriver. Several USB IDs are shared.
enum class Backend { Other, Jaguar2B, Jaguar3, Rtl8733B, Mt7612U };

inline int number(const char* raw, int limit) {
  if (!raw || !*raw) return -1;
  std::string_view s(raw);
  int base = 10;
  if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    s.remove_prefix(2);
    base = 16;
  }
  if (s.empty()) return -1;
  int result = 0;
  for (char c : s) {
    int digit = c >= '0' && c <= '9' ? c-'0' :
                c >= 'a' && c <= 'f' ? c-'a'+10 :
                c >= 'A' && c <= 'F' ? c-'A'+10 : 16;
    if (digit >= base) return -1;
    result = result * base + digit;
    if (result > limit) return -1;
  }
  return result;
}

template<class Lookup>
inline bool configure(DeviceConfig::Tx& tx, Backend chip, Lookup lookup) {
  if (chip == Backend::Other) return false;
  const bool mt = chip == Backend::Mt7612U;
  bool changed = false;
  auto set = [&](int& field, int value) {
    if (value >= 0 && field == -1) {
      field = value;
      changed = true;
    }
  };
  if (!tx.ampdu) {
    set(tx.be_aifs_us, number(lookup("OPENHD_TX_BE_AIFS_US"), mt ? 151 : 255));
    const int cw = number(lookup("OPENHD_TX_BE_CW"), 1023);
    if (cw >= 0 && (cw & (cw + 1)) == 0) set(tx.be_cw, cw);
    if (!mt) set(tx.be_fast_edca_th, number(lookup("OPENHD_TX_BE_FAST_EDCA_TH"), 127));
    // Jaguar2's own endpoint gate still decides whether data can use BE.
    if (changed && (chip == Backend::Jaguar2B || chip == Backend::Rtl8733B))
      tx.data_on_be = true;
  }
  if (chip != Backend::Jaguar2B) {
    const int rates = number(lookup("OPENHD_TX_RESPONSE_RATES"), 4095);
    if (!response_rates_refused(rates)) set(tx.response_rates, rates);
  }
  return changed;
}
}  // namespace devourer::openhd_tx
