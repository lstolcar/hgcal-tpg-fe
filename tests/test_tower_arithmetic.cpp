#include "TowerSums.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <random>

namespace {
std::size_t checks = 0;
void require(bool condition, const char* message) {
  ++checks;
  if (!condition) throw std::runtime_error(message);
}
template<class Exception = std::invalid_argument, class Call>
void rejects(Call call) {
  try { call(); } catch (const Exception&) { ++checks; return; }
  throw std::runtime_error("Expected an exception");
}
// Reference uses integer division/remainder, independently of the bit-window
// implementation's shifts and guard-bit addition.
tower::Reduced reference(uint64_t value, const tower::BitWindow& w) {
  const unsigned top = w.inputBits - w.ignoredHighBits;
  const auto limit = uint64_t{1} << w.outputBits;
  if (value >= (uint64_t{1} << top)) return {limit - 1, true, false};
  if (top < w.outputBits) return {value * (uint64_t{1} << (w.outputBits - top)), false, false};
  const auto divisor = uint64_t{1} << (top - w.outputBits);
  auto result = value / divisor;
  if (divisor > 1 && value % divisor >= divisor / 2) ++result;
  if (result >= limit) return {limit - 1, false, true};
  return {result, false, false};
}
void compareWindow(uint64_t value, const tower::BitWindow& window) {
  const auto a = tower::reduceBits(value, window), b = reference(value, window);
  require(a.value == b.value && a.highSaturation == b.highSaturation &&
          a.roundingSaturation == b.roundingSaturation, "Bit-window/reference mismatch");
}
tower::HMap hmap(std::size_t channels, int weight = 0) {
  return tower::HMap(1, std::vector<std::vector<int>>(channels, std::vector<int>(6, weight)));
}
std::vector<std::vector<uint64_t>> hdata(std::size_t channels = 1) {
  return std::vector<std::vector<uint64_t>>(6, std::vector<uint64_t>(channels));
}
void windows() {
  for (unsigned n = 1; n <= 9; ++n)
    for (unsigned out = 1; out <= n + 4; ++out)
      for (unsigned ignored = 0; ignored < n; ++ignored)
        for (uint64_t value = 0; value < (uint64_t{1} << (n + 1)); ++value)
          compareWindow(value, {n, out, ignored});
  std::mt19937_64 random(20261130);
  for (unsigned i = 0; i < 200000; ++i) {
    const unsigned n = 1 + random() % 63, out = 1 + random() % n;
    compareWindow(random(), {n, out, static_cast<unsigned>(random() % (n - out + 1))});
  }
  require(tower::reduceBits(30, {5, 3, 0}).roundingSaturation, "Rounding overflow was missed");
  require(tower::reduceBits(31, {5, 3, 0}).value == 7, "Rounding wrapped to zero");
  require(tower::reduceBits(32, {6, 3, 1}).highSaturation, "High-bit saturation was missed");
  require(tower::reduceBits(7, {6, 3, 3}).value == 7, "Zero-shift window changed the value");
  require(tower::reduceBits(8, {6, 3, 3}).value == 7, "Zero-shift window failed saturation");
  const tower::BitWindow input{27, 14, 9};
  for (uint64_t x : {0ULL, 7ULL, 8ULL, 15ULL, 16ULL, 23ULL, 24ULL,
                    262135ULL, 262136ULL, 262143ULL, 262144ULL, 134217727ULL})
    compareWindow(x, input);
  require(tower::reduceBits(262136, input).roundingSaturation, "14-bit rounding carry lost");
  require(tower::reduceBits(262144, input).highSaturation, "14-bit high saturation lost");
  compareWindow(std::numeric_limits<uint64_t>::max(), {63, 63, 0});
  compareWindow((uint64_t{1} << 63) - 1, {63, 62, 0});
  require(tower::reduceBits(31, {5, 9, 0}).value == 496, "Missing low fractional bits were not zero-padded");
  require(tower::reduceBits(32, {6, 9, 1}).highSaturation, "Zero-padding bypassed high saturation");
  rejects([] { tower::reduceBits(0, {27, 14, 27}); });
  rejects([] { tower::reduceBits(0, {64, 19, 0}); });
  rejects([] { tower::reduceBits(0, {27, 0, 0}); });
}
void codecs() {
  Utilities u;
  std::vector<uint64_t> e(256);
  std::vector<std::vector<uint64_t>> h(1, std::vector<uint64_t>(512));
  for (std::size_t i = 0; i < e.size(); ++i) e[i] = i;
  for (std::size_t i = 0; i < h[0].size(); ++i) h[0][i] = i;
  const auto de = u.unpack5e3mToInt(e), dh = u.unpack5e4mToInt(h)[0];
  require(de.back() == 16642998272ULL, "5E3M decode was truncated to 32 bits");
  require(dh.back() == 33822867456ULL, "5E4M decode was truncated to 32 bits");
  require(de[199] < (1ULL << 27) && de[200] >= (1ULL << 27), "5E3M 27-bit boundary incorrect");
  require(dh[383] < (1ULL << 27) && dh[384] >= (1ULL << 27), "5E4M 27-bit boundary incorrect");
  for (unsigned ignore = 0; ignore <= 9; ++ignore) {
    tower::Config c; c.inputE.ignoredHighBits = c.inputH.ignoredHighBits = ignore;
    c.overflow27 = tower::InputOverflow27::Saturate;
    for (auto code : e) {
      auto r = TowerSums{}.emulateCE_E({code}, {{1}}, c);
      const auto clipped = std::min<uint64_t>(de[code], (uint64_t{1} << 27) - 1);
      require(r.inputs[0].clipped27 == clipped, "5E3M 27-bit saturation incorrect");
      require(r.inputs[0].trimmed == reference(clipped, c.inputE).value, "5E3M window incorrect");
      require(r.inputs[0].integerPart == reference(clipped, c.inputE).value / 16,
              "5E3M integer-part diagnostic is incorrect");
    }
    for (auto code : h[0]) {
      auto values = hdata(); values[0][0] = code;
      auto map = hmap(1); map[0][0][0] = 1;
      const auto r = TowerSums{}.emulateCE_H(values, map, c);
      const auto clipped = std::min<uint64_t>(dh[code], (uint64_t{1} << 27) - 1);
      require(r.inputs[0].clipped27 == clipped, "5E4M 27-bit saturation incorrect");
      require(r.inputs[0].trimmed == reference(clipped, c.inputH).value, "5E4M window incorrect");
      require(r.inputs[0].integerPart == reference(clipped, c.inputH).value / 16,
              "5E4M integer-part diagnostic is incorrect");
    }
  }
  // All 19-bit integers, checked using independently constructed code-bin edges.
  std::vector<uint64_t> values(1 << 19), edges(256);
  for (std::size_t i = 0; i < values.size(); ++i) values[i] = i;
  for (unsigned code = 0; code < 256; ++code) {
    const unsigned exponent = code / 16, mantissa = code % 16;
    edges[code] = exponent == 0 ? mantissa : (uint64_t{16 + mantissa} << (exponent - 1));
  }
  const auto packed = u.pack4e4mFromInt(values);
  for (std::size_t i = 0; i < values.size(); ++i)
    require(packed[i] == static_cast<uint64_t>(std::upper_bound(edges.begin(), edges.end(), i) - edges.begin() - 1),
            "4E4M code differs from its bin edges");
  require(packed.back() == 255 && tower::unpack4E4M(255) == 516096, "4E4M maximum incorrect");
  rejects([] { tower::unpack4E4M(256); });
}
void fractions() {
  // Every TB=14, TB+4-bit trimmed value and all sixteen coefficients. The
  // reference uses division; the production helper multiplies then shifts.
  for (uint64_t x = 0; x < (uint64_t{1} << 18); ++x)
    for (unsigned k = 1; k <= 16; ++k)
      require(tower::sixteenths(x, k) == x * k / 16, "vFin sixteenths mismatch");
  for (unsigned tb = 1; tb <= 27; ++tb) {
    const uint64_t maximum = (uint64_t{1} << (tb + 4)) - 1;
    for (unsigned k = 1; k <= 16; ++k)
      require(tower::sixteenths(maximum, k) == maximum * k / 16,
              "Sixteenths failed for a different TB");
    tower::Config c;
    c.inputE = {27, tb + 4, 0}; // Keep the same MSB=26 while changing TB.
    c.sumE = {35, 19, 0};
    const auto r = TowerSums{}.emulateCE_E({199}, {{1}}, c);
    const auto t = reference(r.inputs[0].decoded, c.inputE);
    require(r.inputs[0].trimmed == t.value && r.inputs[0].integerPart == t.value / 16 &&
            r.towers[0].weightedSum == t.value / 16,
            "The pipeline did not honor a different TB");
    require(r.inputWindowScale == std::ldexp(1.0L, 23 - static_cast<int>(tb)),
            "Changing TB did not update the energy scale");
  }
  const uint64_t largest = std::numeric_limits<uint64_t>::max() >> 4;
  for (unsigned k = 1; k <= 16; ++k)
    require(tower::sixteenths(largest, k) == largest * k / 16, "Wide product overflowed");
  rejects([] { tower::sixteenths(1, 0); });
  rejects([] { tower::sixteenths(1, 17); });
  rejects<std::overflow_error>([&] { tower::sixteenths(largest + 1, 16); });
  // These distinguish (T*k)/16 from the previous k*(T/16).
  const auto half = TowerSums{}.emulateCE_E({23}, {{8}}); // 5E3M code 23 decodes to 31.
  const auto whole = TowerSums{}.emulateCE_E({23}, {{16}});
  require(half.inputs[0].trimmed == 31 && half.inputs[0].integerPart == 1,
          "Trimmed integer diagnostic is incorrect");
  require(half.towers[0].weightedSum == 15 && whole.towers[0].weightedSum == 31,
          "Fraction bits were discarded before multiplication");
  const auto guard = TowerSums{}.emulateCE_E({33}, {{16}}); // Decode=76, T=76.
  require(guard.inputs[0].trimmed == 76 && guard.towers[0].weightedSum == 76,
          "A 16/16 coefficient must retain the whole trimmed value");
  require(guard.towers[0].trimmedEnergy == 76 && guard.towers[0].fractionEnergy == 76,
          "Full-weight energy diagnostics differ");
  tower::Config rounded;
  rounded.inputE.ignoredHighBits = 8; // msb=18, 18-bit T, discard bit 0.
  const auto roundedInput = TowerSums{}.emulateCE_E({23}, {{16}}, rounded);
  require(roundedInput.inputs[0].trimmed == 16 && roundedInput.inputs[0].integerPart == 1,
          "Input rounding was not performed before multiplication");
  require(roundedInput.towers[0].weightedSum == 16 && roundedInput.outputScale == 2,
          "Energy scale contains an extra factor of sixteen");
  const auto small = TowerSums{}.emulateCE_E({1}, {{16}});
  require(small.summary.inputEnergy == 1 && small.summary.afterFractionsEnergy == 1 &&
          small.summary.outputEnergy == 1, "A small full-weight input lost its fraction bits");
}
void inputPolicy() {
  require(TowerSums{}.emulateCE_E({199}, {{1}}).summary.saturated27 == 0,
          "A valid 27-bit E input was rejected");
  rejects<std::domain_error>([] { TowerSums{}.emulateCE_E({200}, {{1}}); });
  auto values = hdata(); values[0][0] = 383;
  auto map = hmap(1); map[0][0][0] = 1;
  require(TowerSums{}.emulateCE_H(values, map).summary.saturated27 == 0,
          "A valid 27-bit H input was rejected");
  values[0][0] = 384;
  rejects<std::domain_error>([&] { TowerSums{}.emulateCE_H(values, map); });
  tower::Config stress; stress.overflow27 = tower::InputOverflow27::Saturate;
  require(TowerSums{}.emulateCE_E({200}, {{1}}, stress).summary.saturated27 == 1,
          "Explicit saturation policy lost its diagnostic counter");
  rejects([] { tower::Config c; c.sumE.outputBits = 18; c.validate(); });
  rejects([] { tower::Config c; c.inputE.outputBits = 4; c.validate(); });
  rejects([] { tower::Config c; c.inputE.ignoredHighBits = 14; c.validate(); });
}
void sums() {
  const auto small = TowerSums{}.emulateCE_E({32}, {{16}}); // Decode=68, T=68.
  require(small.inputs[0].decoded == 68 && small.inputs[0].trimmed == 68 &&
          small.inputs[0].integerPart == 4, "Known input case failed");
  require(small.towers[0].weightedSum == 68 && small.towers[0].packed == 49 &&
          small.towers[0].reconstructed == 70, "Known end-to-end case failed");
  require(small.summary.inputEnergy == 68 && small.summary.mappedInputEnergy == 68 &&
          small.summary.outputEnergy == 70 && small.outputScale == 1, "Energy accounting failed");
  for (int k = 1; k <= 16; ++k) {
    const auto r = TowerSums{}.emulateCE_E({36}, {{k}}); // Decode=100, T=100.
    require(r.towers[0].weightedSum == uint64_t(100 * k / 16), "Weighted sum is incorrect or divided by 16");
    require(r.towers[0].idealEnergy == 100.0L * k / 16, "Ideal weighted reference incorrect");
  }
  tower::Config stress; stress.overflow27 = tower::InputOverflow27::Saturate;
  auto e = TowerSums{}.emulateCE_E(std::vector<uint64_t>(6, 255), {std::vector<int>(6, 16)}, stress);
  require(e.towers[0].weightedSum == 1572858 && e.towers[0].packed == 255,
          "Maximum six-term E sum or saturation incorrect");
  require(e.summary.saturated27 == 6 && e.summary.saturatedInputHigh == 6 &&
          e.summary.saturatedSumHigh == 1, "E saturation counters incorrect");
  const auto validE = TowerSums{}.emulateCE_E(std::vector<uint64_t>(6, 127), {std::vector<int>(6, 16)});
  require(validE.summary.saturated27 == 0 && validE.summary.saturatedInputHigh == 0 &&
          validE.summary.saturatedSumHigh == 1, "E sum-only saturation was missed");
  const auto one = TowerSums{}.emulateCE_E({255}, {{1}}, stress);
  require(one.inputs[0].trimmed == 262143 && one.inputs[0].integerPart == 16383 &&
          one.towers[0].packed != 255 &&
          !one.towers[0].sumReduction.saturated(), "Input saturation incorrectly forced output to 0xFF");
  auto values = hdata(5);
  auto map = hmap(5);
  for (std::size_t i = 0; i < 25; ++i) { values[i % 6][i / 6] = 511; map[0][i / 6][i % 6] = 16; }
  const auto h = TowerSums{}.emulateCE_H(values, map, stress);
  require(h.towers[0].weightedSum == 6553575 && h.towers[0].packed == 255,
          "Maximum 25-term H sum or saturation incorrect");
  require(h.summary.saturated27 == 25 && h.summary.saturatedInputHigh == 25 &&
          h.summary.saturatedSumHigh == 1, "H saturation counters incorrect");
  auto boundedH = values;
  for (auto& row : boundedH) for (auto& code : row) code = 239; // Decode=258048.
  const auto validH = TowerSums{}.emulateCE_H(boundedH, map);
  require(validH.summary.saturated27 == 0 && validH.summary.saturatedInputHigh == 0 &&
          validH.summary.saturatedSumHigh == 1, "H sum-only saturation was missed");
  auto two = hdata(); two[0][0] = two[1][0] = 16;
  auto twoMap = hmap(1); twoMap[0][0][0] = twoMap[0][0][1] = 1;
  require(TowerSums{}.emulateCE_H(two, twoMap).towers[0].weightedSum == 2, "H word contributions lost");
  auto valid = std::vector<std::vector<bool>>(6, std::vector<bool>(5, false));
  const auto invalid = TowerSums{}.emulateCE_H(values, map, {}, valid);
  require(invalid.summary.validInputs == 0 && invalid.summary.outputEnergy == 0 &&
          invalid.summary.saturated27 == 0, "Invalid padding was counted as energy");
  require(TowerSums{}.emulateCE_E({}, tower::EMap(3)).towers[0].packed == 0, "Empty E mapping failed");
  require(TowerSums{}.emulateCE_H(hdata(0), tower::HMap(3)).towers[0].packed == 0, "Empty H mapping failed");
  const auto split = TowerSums{}.emulateCE_E({32}, {{8}, {8}});
  require(split.summary.inputEnergy == split.summary.mappedInputEnergy &&
          split.inputs[0].totalWeight == 16, "Split mapping failed conservation");
  tower::Config c; c.inputE.ignoredHighBits = 8; c.sumE = {23, 19, 0};
  const auto scaled = TowerSums{}.emulateCE_E({32}, {{16}}, c);
  require(scaled.outputScale == 32 && scaled.towers[0].weightedSum == 34 &&
          scaled.towers[0].sumReduction.value == 2 && scaled.summary.outputEnergy == 64,
          "Energy rescaling for changed windows failed");
  rejects([] { TowerSums{}.emulateCE_E({256}, {{1}}); });
  rejects([] { TowerSums{}.emulateCE_E({1}, {{17}}); });
  rejects([] { TowerSums{}.emulateCE_E({1}, {{1, 2}}); });
  rejects([] { TowerSums{}.emulateCE_E(std::vector<uint64_t>(7), {std::vector<int>(7, 1)}); });
  rejects([&] { auto m = map; m[0][4][1] = 1; TowerSums{}.emulateCE_H(values, m, stress); });
  rejects([] { TowerSums{}.emulateCE_H({}, {}); });
  rejects([] { auto v = hdata(); v[0][0] = 512; TowerSums{}.emulateCE_H(v, hmap(1)); });
  rejects<std::invalid_argument>([] {
    tower::Config wrong; wrong.sumE = {19, 19, 0};
    wrong.overflow27 = tower::InputOverflow27::Saturate;
    TowerSums{}.emulateCE_E(std::vector<uint64_t>(6, 255), {std::vector<int>(6, 16)}, wrong);
  });
}
uint64_t decodedReference(uint64_t code, unsigned mantissaBits) {
  const uint64_t base = uint64_t{1} << mantissaBits;
  const unsigned exponent = static_cast<unsigned>(code / base);
  const uint64_t mantissa = code % base;
  if (!exponent) return mantissa;
  const uint64_t lowerEdge = (base + mantissa) * (uint64_t{1} << (exponent - 1));
  return lowerEdge + (exponent > 1 ? uint64_t{1} << (exponent - 2) : 0);
}
uint64_t packedReference(uint64_t value) {
  unsigned code = 0;
  for (unsigned candidate = 1; candidate < 256; ++candidate) {
    const unsigned e = candidate / 16, m = candidate % 16;
    const uint64_t edge = e ? (uint64_t{16 + m} << (e - 1)) : m;
    if (edge > value) break;
    code = candidate;
  }
  return code;
}
void randomSums() {
  std::mt19937_64 random(112358);
  for (unsigned trial = 0; trial < 2000; ++trial) {
    tower::Config c;
    c.inputE.ignoredHighBits = random() % 10;
    c.inputH.ignoredHighBits = random() % 10;
    c.overflow27 = tower::InputOverflow27::Saturate;
    c.sumE.ignoredHighBits = random() % 3;
    c.sumH.ignoredHighBits = random() % 5;
    std::vector<uint64_t> packedE(6);
    auto packedH = hdata(5);
    tower::EMap mapE(4, std::vector<int>(6));
    tower::HMap mapH(4, std::vector<std::vector<int>>(5, std::vector<int>(6)));
    for (auto& code : packedE) code = random() % 256;
    for (auto& row : packedH) for (auto& code : row) code = random() % 512;
    for (auto& row : mapE) for (auto& k : row) k = random() % 17;
    for (auto& row : mapH) for (unsigned i = 0; i < 25; ++i) row[i / 6][i % 6] = random() % 17;
    const auto e = TowerSums{}.emulateCE_E(packedE, mapE, c), h = TowerSums{}.emulateCE_H(packedH, mapH, c);
    for (unsigned region = 0; region < 2; ++region) {
      const auto& result = region ? h : e;
      const auto& inputWindow = region ? c.inputH : c.inputE;
      const auto& sumWindow = region ? c.sumH : c.sumE;
      long double totalReference = 0, totalOutput = 0;
      for (std::size_t t = 0; t < result.towers.size(); ++t) {
        uint64_t expected = 0, numerator = 0;
        const unsigned count = region ? 25 : 6;
        for (unsigned i = 0; i < count; ++i) {
          const auto code = region ? packedH[i % 6][i / 6] : packedE[i];
          const auto k = region ? mapH[t][i / 6][i % 6] : mapE[t][i];
          const auto x = decodedReference(code, region ? 4 : 3);
          const auto clipped = std::min<uint64_t>(x, (uint64_t{1} << 27) - 1);
          numerator += x * k;
          expected += reference(clipped, inputWindow).value * k / 16;
        }
        const auto final = reference(expected, sumWindow);
        const auto code = packedReference(final.value);
        require(result.towers[t].weightedSum == expected, "Random weighted sum mismatch");
        require(result.towers[t].sumReduction.value == final.value && result.towers[t].packed == code,
                "Random final reduction/encoding mismatch");
        require(result.towers[t].idealEnergy == static_cast<long double>(numerator) / 16,
                "Random reference energy mismatch");
        totalReference += static_cast<long double>(numerator) / 16;
        totalOutput += decodedReference(code, 4) * result.outputScale;
      }
      require(result.summary.mappedInputEnergy == totalReference && result.summary.outputEnergy == totalOutput,
              "Random aggregate energy mismatch");
    }
    std::reverse(packedE.begin(), packedE.end());
    for (auto& row : mapE) std::reverse(row.begin(), row.end());
    const auto permuted = TowerSums{}.emulateCE_E(packedE, mapE, c);
    for (unsigned t = 0; t < 4; ++t)
      require(permuted.towers[t].weightedSum == e.towers[t].weightedSum, "Input permutation changed sum");
  }
}
void mappingValidation() {
  namespace fs = std::filesystem;
  const auto path = fs::temp_directory_path() / ("tower_map_test_" +
      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".vh");
  struct Cleanup { fs::path p; ~Cleanup() { std::error_code e; fs::remove(p, e); } } cleanup{path};
  auto write = [&](const char* content) { std::ofstream out(path); out << content; };
  TowerSums ts;
  write("/* out0000_test*/ 1,0,16,\r\n");
  require(ts.vhArchInputToArray_CE_E(path.string(), 1, 1)[0][0] == 16,
          "CRLF/trailing comma mapping failed");
  write("/* out0000_test*/ 1,1,16,\n");
  rejects([&] { ts.vhArchInputToArray_CE_E(path.string(), 1, 1); });
  write("/* out0000_test*/ 1,0,6,16,\n");
  rejects([&] { ts.vhArchInputToArray_CE_H(path.string(), 1, 1, "oneSize"); });
  write("/* out0000_test*/ 1,0,\n");
  rejects([&] { ts.vhArchInputToArray_CE_E(path.string(), 1, 1); });
}
}
int main() {
  try {
    windows(); codecs(); fractions(); inputPolicy(); sums(); randomSums(); mappingValidation();
    std::cout << "Firmware arithmetic: " << checks << " checks passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Firmware arithmetic test failed: " << e.what() << '\n'; return 1;
  }
}
