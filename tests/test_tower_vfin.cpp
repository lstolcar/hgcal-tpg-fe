#include "TowerSums.h"
#include "TowerVFin.h"
#include <chrono>
#include <filesystem>
#include <random>

namespace {
std::size_t checks = 0;
void require(bool condition, const char* message) {
  ++checks;
  if (!condition) throw std::runtime_error(message);
}
template<class Call> void rejects(Call call) {
  try { call(); } catch (const std::invalid_argument&) { ++checks; return; }
  throw std::runtime_error("Expected invalid input/configuration to be rejected");
}
uint64_t decoded(uint64_t code, unsigned mantissaBits = 3) {
  const uint64_t base = uint64_t{1} << mantissaBits;
  const unsigned e = code / base;
  const auto m = code % base;
  if (!e) return m;
  return ((base + m) * (uint64_t{1} << (e - 1))) +
         (e > 1 ? uint64_t{1} << (e - 2) : 0);
}
uint64_t reduced(uint64_t value, const tower::BitWindow& w) {
  const unsigned top = w.inputBits - w.ignoredHighBits;
  const auto maximum = (uint64_t{1} << w.outputBits) - 1;
  if (value >= (uint64_t{1} << top)) return maximum;
  if (top < w.outputBits) return value * (uint64_t{1} << (w.outputBits - top));
  const auto divisor = uint64_t{1} << (top - w.outputBits);
  const auto answer = value / divisor + (divisor > 1 && value % divisor >= divisor / 2);
  return std::min(answer, maximum);
}
uint64_t encoded(uint64_t value) {
  uint64_t code = 0;
  for (unsigned candidate = 1; candidate < 256; ++candidate) {
    const unsigned exponent = candidate / 16, mantissa = candidate % 16;
    const auto lower = exponent ? (uint64_t{16 + mantissa} << (exponent - 1)) : mantissa;
    if (lower > value) break;
    code = candidate;
  }
  return code;
}
void checkCalculation(const std::vector<uint64_t>& input, const tower::EMap& mapping,
                      const tower::Config& config) {
  const auto actual = TowerSums{}.emulateCE_E(input, mapping, config);
  std::vector<uint64_t> raw(input.size()), trimmed(input.size());
  for (std::size_t i = 0; i < input.size(); ++i) {
    raw[i] = decoded(input[i]);
    trimmed[i] = reduced(std::min<uint64_t>(raw[i], 134217727), config.inputE);
    require(actual.inputs[i].decoded == raw[i] && actual.inputs[i].trimmed == trimmed[i],
            "Decoded value or input reduction differs from arithmetic reference");
  }
  for (std::size_t t = 0; t < mapping.size(); ++t) {
    uint64_t sum = 0;
    for (std::size_t i = 0; i < input.size(); ++i) sum += trimmed[i] * mapping[t][i] / 16;
    const auto final = reduced(sum, config.sumE);
    require(actual.towers[t].weightedSum == sum, "Weighted sum differs from arithmetic reference");
    require(actual.towers[t].sumReduction.value == final, "Final window differs from arithmetic reference");
    require(actual.towers[t].packed == encoded(final), "4E4M code differs from arithmetic reference");
  }
}
void checkCalculation(const std::vector<std::vector<uint64_t>>& input, const tower::HMap& mapping,
                      const tower::Config& config) {
  const auto actual = TowerSums{}.emulateCE_H(input, mapping, config);
  const auto words = input.size(), channels = input.front().size();
  std::vector<std::vector<uint64_t>> trimmed(words, std::vector<uint64_t>(channels));
  require(actual.words == words, "H trace word count is incorrect");
  for (std::size_t channel = 0; channel < channels; ++channel)
    for (std::size_t word = 0; word < words; ++word) {
      const auto raw = decoded(input[word][channel], 4);
      trimmed[word][channel] = reduced(std::min<uint64_t>(raw, 134217727), config.inputH);
      const auto& trace = actual.inputs[channel * words + word];
      require(trace.decoded == raw && trace.trimmed == trimmed[word][channel] &&
              trace.saturated27 == (raw >= (uint64_t{1} << 27)),
              "H input decoding, saturation or channel/word order differs");
    }
  for (std::size_t t = 0; t < mapping.size(); ++t) {
    uint64_t sum = 0;
    for (std::size_t channel = 0; channel < channels; ++channel)
      for (std::size_t word = 0; word < words; ++word)
        sum += trimmed[word][channel] * mapping[t][channel][word] / 16;
    const auto final = reduced(sum, config.sumH);
    require(actual.towers[t].weightedSum == sum, "H weighted sum differs from arithmetic reference");
    require(actual.towers[t].sumReduction.value == final, "H final window differs from arithmetic reference");
    require(actual.towers[t].packed == encoded(final), "H 4E4M code differs from arithmetic reference");
  }
}
}
int main() {
  namespace fs = std::filesystem;
  const std::string fixture = "tests/data/tower_vfin/";
  const auto temporary = fs::temp_directory_path() / ("tower_vfin_" +
      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt");
  struct Cleanup { fs::path path; ~Cleanup() { std::error_code e; fs::remove(path, e); } } cleanup{temporary};
  auto write = [&](const std::string& value) { std::ofstream out(temporary); out << value; };
  try {
    auto p = tower::readVFinParametersE(fixture + "parameters_3_E_vFin.vh");
    const auto c = p.config();
    require(p.inputs == 120 && p.outputs == 600 && p.trimBits == 18 && p.totalSumBits == 19,
            "Parameter expressions/comments were not read correctly");
    require(c.inputE.outputBits == 22 && c.inputE.shift() == 5 && c.sumE.inputBits == 23 &&
            c.sumE.shift() == 4 && c.overflow27 == tower::InputOverflow27::Saturate,
            "vFin windows or 27-bit policy are incorrect");
    const auto inputs = tower::readVFinInputsE(fixture + "inputs_E_PRR_fullTest_max27b_9b_5e3m.txt", 120);
    TowerSums sums;
    const auto mapping = sums.vhArchInputToArray_CE_E(fixture + "CE_E_dummy_20x30_241217.vh", 600, 120);
    checkCalculation(inputs, mapping, c);
    // Every valid input code and every coefficient. These expectations are
    // calculated from the arithmetic, never read from supplied output files.
    for (uint64_t code = 0; code < 256; ++code)
      for (int k = 1; k <= 16; ++k)
        checkCalculation(std::vector<uint64_t>{code}, tower::EMap{{k}}, c);
    std::mt19937_64 random(20261218);
    for (unsigned trial = 0; trial < 96; ++trial) {
      std::vector<uint64_t> values(inputs.size());
      for (auto& value : values) value = trial == 0 ? 0 : trial == 1 ? 255 : random() % 256;
      auto changed = c;
      if (trial % 3 == 1) changed.inputE.ignoredHighBits = 9; // zero padding plus input saturation
      if (trial % 3 == 2) changed.sumE.ignoredHighBits = 4;  // output saturation
      checkCalculation(values, mapping, changed);
    }
    const auto high = TowerSums{}.emulateCE_E({200}, {{16}}, c);
    require(high.inputs[0].clipped27 == 134217727 && high.inputs[0].trimmed == 4194303 &&
            high.summary.saturated27 == 1 && high.summary.saturatedInputRounding == 1,
            "vFin decoder/input rounding saturation is incorrect");
    require(high.towers[0].sumReduction.value == 262144 && !high.towers[0].sumReduction.saturated(),
            "Input saturation incorrectly forced final-sum saturation");
    auto padded = p; padded.inputIgnore = 9;
    const auto paddedResult = TowerSums{}.emulateCE_E({23}, {{8}}, padded.config());
    require(paddedResult.inputs[0].trimmed == 31 * 16 && paddedResult.towers[0].weightedSum == 31 * 8 &&
            paddedResult.outputScale == 1 && paddedResult.towers[0].sumReduction.value == 16,
            "Zero padding, fractional multiplication, or final rounding is incorrect");
    auto narrow = p; narrow.totalSumBits = 18;
    rejects([&] { TowerSums{}.emulateCE_E(inputs, mapping, narrow.config()); });
    rejects([&] { auto bad = p; bad.inputIgnore = 10; bad.config(); });
    rejects([&] { auto bad = p; bad.outputIgnore = 5; bad.config(); });
    rejects([&] { auto bad = p; bad.decodedBits = 28; bad.config(); });
    write("000010010 // valid padded code\r\n00010010 // same code\r\n");
    require(tower::readVFinInputsE(temporary.string(), 2) == std::vector<uint64_t>({18, 18}),
            "Binary input padding/comments/CRLF handling failed");
    write("100010010\n"); rejects([&] { tower::readVFinInputsE(temporary.string(), 1); });
    write("000010010 trailing\n"); rejects([&] { tower::readVFinInputsE(temporary.string(), 1); });
    write("000010010\n"); rejects([&] { tower::readVFinInputsE(temporary.string(), 2); });
    std::ifstream parameterFile(fixture + "parameters_3_E_vFin.vh");
    std::string parameterText((std::istreambuf_iterator<char>(parameterFile)), {});
    write(parameterText + "\nNUM_TRIM_BITS_E = 18;\n");
    rejects([&] { tower::readVFinParametersE(temporary.string()); });
    const auto position = parameterText.find("TOTAL_SUM_BITS_E = 18+1");
    require(position != std::string::npos, "Parameter fixture changed unexpectedly");
    parameterText.replace(position, std::string("TOTAL_SUM_BITS_E = 18+1").size(), "TOTAL_SUM_BITS_E = 18*1");
    write(parameterText); rejects([&] { tower::readVFinParametersE(temporary.string()); });
    write("NUM_TRIM_BITS_E = 18;\n"); rejects([&] { tower::readVFinParametersE(temporary.string()); });
    // H: actual declarations take precedence over stale comments in the file.
    const auto hp = tower::readVFinParametersH(fixture + "parameters_3_H_vFin.vh");
    const auto hc = hp.config();
    require(hp.doubleStreams == 180 && hp.inputChannels() == 360 && hp.outputs == 600,
            "H double-stream/single-channel dimensions are incorrect");
    require(hp.trimBits == 15 && hp.totalSumBits == 19 && hc.inputH.outputBits == 19 &&
            hc.inputH.shift() == 8 && hc.sumH.inputBits == 23 && hc.sumH.shift() == 4,
            "H window parameters were taken from comments rather than declarations");
    const auto hi = tower::readVFinInputsH(fixture + "inputs_H_PRR_fullTest_max27b.txt", hp.inputChannels());
    const auto hm = sums.vhArchInputToArray_CE_H(fixture + "CE_H_dummy_20x30_241217.vh",
                                               hp.outputs, hp.inputChannels(), "oneSize");
    checkCalculation(hi, hm, hc);
    require(TowerSums{}.emulateCE_H(hi, hm, hc).outputScale == 4096, "H output energy scale is incorrect");
    for (uint64_t code = 0; code < 512; ++code)
      for (int k = 1; k <= 16; ++k) {
        std::vector<std::vector<uint64_t>> values(6, std::vector<uint64_t>(1));
        tower::HMap map(1, std::vector<std::vector<int>>(1, std::vector<int>(6)));
        values[code % 6][0] = code; map[0][0][code % 6] = k;
        checkCalculation(values, map, hc);
      }
    for (unsigned trial = 0; trial < 64; ++trial) {
      auto values = hi;
      for (auto& row : values) for (auto& value : row)
        value = trial == 0 ? 0 : trial == 1 ? 511 : random() % 512;
      auto changed = hc;
      if (trial % 3 == 1) changed.inputH.ignoredHighBits = 12; // four zero fraction bits
      if (trial % 3 == 2) changed.sumH.ignoredHighBits = 4;    // sum saturation
      checkCalculation(values, hm, changed);
    }
    auto highH = hi;
    for (auto& row : highH) for (auto& value : row) value = 511;
    auto sumSaturation = hc; sumSaturation.sumH.ignoredHighBits = 4;
    const auto saturatedH = TowerSums{}.emulateCE_H(highH, hm, sumSaturation);
    require(saturatedH.summary.saturated27 == 2160 && saturatedH.summary.saturatedSumHigh > 0,
            "H high-code and final-sum saturation cases were not exercised");
    for (const auto& t : saturatedH.towers)
      if (t.sumReduction.saturated()) require(t.packed == 255, "H final saturation did not encode as 0xFF");
    write("000000001 000000010 000000011 000000100 000000101 000000110 // channel 0\r\n"
          "000000111 000001000 000001001 000001010 000001011 000001100 // channel 1\r\n");
    const auto ordered = tower::readVFinInputsH(temporary.string(), 2);
    require(ordered.size() == 6 && ordered[0][0] == 1 && ordered[5][0] == 6 &&
            ordered[0][1] == 7 && ordered[5][1] == 12, "H input channel/word transposition is incorrect");
    rejects([&] { tower::readVFinInputsH(temporary.string(), 1); });
    rejects([&] { tower::readVFinInputsH(temporary.string(), 3); });
    for (const auto& malformed : {
        "000000001 000000010 000000011 000000100 000000101\n",
        "000000001 000000010 000000011 000000100 000000101 000000110 000000111\n",
        "00000001 000000010 000000011 000000100 000000101 000000110\n",
        "00000000x 000000010 000000011 000000100 000000101 000000110\n"}) {
      write(malformed); rejects([&] { tower::readVFinInputsH(temporary.string(), 1); });
    }
    rejects([&] { auto bad = hp; bad.doubleStreams = 0; bad.config(); });
    rejects([&] { auto bad = hp; bad.inputIgnore = 13; bad.config(); });
    rejects([&] { auto bad = hp; bad.outputIgnore = 5; bad.config(); });
    auto narrowH = hp; narrowH.totalSumBits = 18;
    rejects([&] { TowerSums{}.emulateCE_H(hi, hm, narrowH.config()); });
    std::cout << "vFin arithmetic, all input codes, random vectors and boundary tests: " << checks << " checks passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "vFin test failed: " << error.what() << '\n'; return 1;
  }
}
