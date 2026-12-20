#ifdef NDEBUG
#undef NDEBUG
#endif
#include "OpenHdTxOptions.h"
#include <cassert>
#include <map>
#include <string>
using namespace devourer::openhd_tx;
int main() {
  using Tx = devourer::DeviceConfig::Tx;
  std::map<std::string,const char*> env;
  auto read = [&](const char* key){ return env[key]; };
  Tx tx;
  assert(!configure(tx, Backend::Jaguar3, read));
  assert(tx.be_fast_edca_th == -1 && !tx.data_on_be);
  env = {{"OPENHD_TX_BE_AIFS_US","43"}, {"OPENHD_TX_BE_CW","15"},
         {"OPENHD_TX_BE_FAST_EDCA_TH","0"}, {"OPENHD_TX_RESPONSE_RATES","0x151"}};
  assert(!configure(tx, Backend::Other, read));
  for (auto chip : {Backend::Jaguar2B, Backend::Jaguar3, Backend::Rtl8733B, Backend::Mt7612U}) {
    Tx t;
    assert(configure(t,chip,read));
    assert(t.be_aifs_us == 43 && t.be_cw == 15);
    assert(t.be_fast_edca_th == (chip == Backend::Mt7612U ? -1 : 0));
    assert(t.response_rates == (chip == Backend::Jaguar2B ? -1 : 0x151));
    assert(t.data_on_be == (chip == Backend::Jaguar2B || chip == Backend::Rtl8733B));
  }
  tx.be_fast_edca_th = 5;
  env = {{"OPENHD_TX_BE_FAST_EDCA_TH","0"}};
  assert(!configure(tx, Backend::Jaguar3, read) && tx.be_fast_edca_th == 5);
  env = {{"OPENHD_TX_BE_CW","14"},{"OPENHD_TX_BE_AIFS_US","256"},
         {"OPENHD_TX_BE_FAST_EDCA_TH","128"},{"OPENHD_TX_RESPONSE_RATES","0xf"}};
  Tx invalid;
  assert(!configure(invalid, Backend::Rtl8733B, read) && !invalid.data_on_be);
  for (auto v : {"","0x","-1","1 ","wrong","9999999999999999999","0x1000"})
    assert(number(v,4095) == -1);
  env = {{"OPENHD_TX_BE_AIFS_US","152"}};
  assert(!configure(invalid, Backend::Mt7612U, read));
  invalid.ampdu.emplace();
  assert(!configure(invalid, Backend::Jaguar3, read));
}
