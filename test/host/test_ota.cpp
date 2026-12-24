// g++ -std=c++17 -Wall -I test/host -I src test/host/test_ota.cpp -o /tmp/t && /tmp/t servo.bin merged.bin motor.bin
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#include "config.h"
#include "ota_check.h"
int main(int c, char **v) {
  int fails = 0;
  const bool wantApp[] = {true, false, true}, wantTank[] = {true, true, false};
  for (int i = 1; i < c && i < 4; i++) {
    std::ifstream f(v[i], std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    for (size_t step : {1, 7, 1436, 1 << 20}) {  // the marker may be split over packets
      OtaCheck k(FW_MARKER); k.feed(d.data(), 5); k.reset();
      for (size_t p = 0; p < d.size(); p += step) k.feed(d.data() + p, std::min(step, d.size() - p));
      if (d.empty() || k.isApp() != wantApp[i - 1] || k.rightTank() != wantTank[i - 1]) { printf("FAIL %s step %zu app %d tank %d\n", v[i], step, k.isApp(), k.rightTank()); fails++; }
    }
  }
  puts(fails || c < 4 ? "FAILED" : "update checks passed");
  return fails || c < 4;
}
