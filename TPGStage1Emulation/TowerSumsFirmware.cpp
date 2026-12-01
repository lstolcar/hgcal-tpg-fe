#include "TowerSumsFirmware.h"
#include "Utilities.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace tower {
namespace {
uint64_t mask(unsigned bits) { return (uint64_t{1} << bits) - 1; }

uint64_t addProduct(uint64_t sum, uint64_t value, uint64_t weight) {
  if (weight && value > (std::numeric_limits<uint64_t>::max() - sum) / weight)
    throw std::overflow_error("Tower sum exceeds the uint64_t calculation range");
  return sum + value * weight;
}

Result process(const std::vector<uint64_t>& packed, const std::vector<uint64_t>& decoded,
               const EMap& mapping, const std::vector<bool>& valid,
               const BitWindow& inputWindow, const BitWindow& sumWindow,
               std::size_t maxContributions) {
  if (!valid.empty() && valid.size() != packed.size())
    throw std::invalid_argument("Input validity mask has the wrong size");
  Result result;
  result.inputWindowScale = std::ldexp(1.0L, static_cast<int>(inputWindow.shift())) / 16;
  result.outputScale = std::ldexp(result.inputWindowScale, static_cast<int>(sumWindow.shift()));
  result.inputs.resize(packed.size());
  auto& summary = result.summary;
  for (std::size_t i = 0; i < packed.size(); ++i) {
    auto& input = result.inputs[i];
    input.valid = valid.empty() || valid[i];
    input.packed = packed[i];
    if (!input.valid) continue;
    input.decoded = decoded[i];
    input.saturated27 = input.decoded >= (uint64_t{1} << 27);
    input.clipped27 = std::min(input.decoded, mask(27));
    input.inputReduction = reduceBits(input.clipped27, inputWindow);
    input.trimmed = input.inputReduction.value;
    ++summary.validInputs;
    summary.saturated27 += input.saturated27;
    summary.saturatedInputHigh += input.inputReduction.highSaturation;
    summary.saturatedInputRounding += input.inputReduction.roundingSaturation;
    summary.inputEnergy += input.decoded;
    summary.input27Energy += input.clipped27;
  }
  result.towers.reserve(mapping.size());
  std::vector<uint64_t> toPack;
  toPack.reserve(mapping.size());
  for (const auto& row : mapping) {
    if (row.size() != packed.size())
      throw std::invalid_argument("Input count does not match the tower mapping");
    TowerTrace trace;
    std::size_t contributions = 0;
    uint64_t idealNumerator = 0, clippedNumerator = 0;
    for (std::size_t i = 0; i < row.size(); ++i) {
      if (row[i] < 0 || row[i] > 16)
        throw std::invalid_argument("Mapping weights must be in the range 0..16");
      if (!row[i]) continue;
      if (++contributions > maxContributions)
        throw std::invalid_argument("Mapping exceeds the configured contribution limit");
      auto& input = result.inputs[i];
      input.totalWeight = addProduct(input.totalWeight, 1, static_cast<uint64_t>(row[i]));
      if (!input.valid) continue;
      idealNumerator = addProduct(idealNumerator, input.decoded, row[i]);
      clippedNumerator = addProduct(clippedNumerator, input.clipped27, row[i]);
      trace.weightedSum = addProduct(trace.weightedSum, input.trimmed, row[i]);
    }
    if (trace.weightedSum > mask(sumWindow.inputBits))
      throw std::overflow_error("Configured accumulator width is too small for the weighted sum");
    trace.idealEnergy = static_cast<long double>(idealNumerator) / 16;
    trace.clipped27Energy = static_cast<long double>(clippedNumerator) / 16;
    trace.trimmedEnergy = trace.weightedSum * result.inputWindowScale;
    trace.sumReduction = reduceBits(trace.weightedSum, sumWindow);
    toPack.push_back(trace.sumReduction.value);
    summary.mappedInputEnergy += trace.idealEnergy;
    summary.mapped27Energy += trace.clipped27Energy;
    summary.afterInputWindowEnergy += trace.trimmedEnergy;
    summary.afterSumWindowEnergy += trace.sumReduction.value * result.outputScale;
    summary.saturatedSumHigh += trace.sumReduction.highSaturation;
    summary.saturatedSumRounding += trace.sumReduction.roundingSaturation;
    result.towers.push_back(trace);
  }
  Utilities utilities;
  const auto codes = utilities.pack4e4mFromInt(toPack);
  for (std::size_t t = 0; t < result.towers.size(); ++t) {
    auto& trace = result.towers[t];
    // This shortcut applies to a saturated 19-bit final result, never to a
    // saturated input. For a smaller configured output width use its encoding.
    trace.packed = trace.sumReduction.saturated() && sumWindow.outputBits == 19
                       ? 0xff : codes[t];
    trace.reconstructed = unpack4E4M(trace.packed);
    summary.outputEnergy += trace.reconstructed * result.outputScale;
  }
  for (const auto& input : result.inputs) {
    if (!input.valid) continue;
    summary.unmappedInputs += input.totalWeight == 0;
    summary.nonconservingInputs += input.totalWeight != 16;
  }
  return result;
}
} // namespace

void BitWindow::validate() const {
  if (inputBits == 0 || inputBits > 63 || outputBits == 0 || outputBits > 63 ||
      ignoredHighBits >= inputBits || outputBits > inputBits - ignoredHighBits)
    throw std::invalid_argument("Bit window requires 1 <= outputBits <= inputBits-ignoredHighBits <= 63");
}

unsigned BitWindow::shift() const {
  validate();
  return inputBits - ignoredHighBits - outputBits;
}

Reduced reduceBits(uint64_t value, const BitWindow& window) {
  window.validate();
  const unsigned top = window.inputBits - window.ignoredHighBits;
  const unsigned shift = top - window.outputBits;
  const uint64_t maximum = mask(window.outputBits);
  if (value >> top) return {maximum, true, false};
  // Kept bits plus the first discarded bit; an extra bit is available for carry.
  const uint64_t rounded = (value >> shift) + (shift ? ((value >> (shift - 1)) & 1) : 0);
  if (rounded > maximum) return {maximum, false, true};
  return {rounded, false, false};
}

uint64_t unpack4E4M(uint64_t code) {
  if (code > 0xff) throw std::invalid_argument("4E4M code exceeds 8 bits");
  const unsigned exponent = (code >> 4) & 15;
  const uint64_t mantissa = code & 15;
  if (exponent == 0) return mantissa;
  if (exponent == 1) return 16 + mantissa;
  return (33 + 2 * mantissa) << (exponent - 2);
}

void Config::validate() const {
  inputE.validate(); inputH.validate(); sumE.validate(); sumH.validate();
  if (inputE.inputBits != 27 || inputH.inputBits != 27)
    throw std::invalid_argument("Input windows operate on the saturated 27-bit decoded inputs");
  if (sumE.outputBits > 19 || sumH.outputBits > 19)
    throw std::invalid_argument("Final output must fit the 19-bit input of pack4E4M");
  if (!maxContributionsE || !maxContributionsH)
    throw std::invalid_argument("Contribution limits must be positive");
}

Result emulateE(const std::vector<uint64_t>& packed, const EMap& mapping,
                const Config& config, const std::vector<bool>& valid) {
  config.validate();
  for (auto code : packed)
    if (code > 0xff) throw std::invalid_argument("CE-E input must be an 8-bit 5E3M code");
  Utilities utilities;
  return process(packed, utilities.unpack5e3mToInt(packed), mapping, valid,
                 config.inputE, config.sumE, config.maxContributionsE);
}

Result emulateH(const std::vector<std::vector<uint64_t>>& packed, const HMap& mapping,
                const Config& config, const std::vector<std::vector<bool>>& valid) {
  config.validate();
  if (packed.empty()) throw std::invalid_argument("CE-H input must have word rows");
  const std::size_t words = packed.size(), channels = packed.front().size();
  if (!valid.empty() && valid.size() != words)
    throw std::invalid_argument("CE-H validity mask has the wrong word count");
  for (std::size_t word = 0; word < words; ++word) {
    if (packed[word].size() != channels || (!valid.empty() && valid[word].size() != channels))
      throw std::invalid_argument("CE-H input/validity rows have inconsistent lengths");
    for (auto code : packed[word])
      if (code > 0x1ff) throw std::invalid_argument("CE-H input must be a 9-bit 5E4M code");
  }
  Utilities utilities;
  const auto decoded = utilities.unpack5e4mToInt(packed);
  std::vector<uint64_t> flat(channels * words), flatDecoded(channels * words);
  std::vector<bool> flatValid(channels * words, true);
  for (std::size_t channel = 0; channel < channels; ++channel)
    for (std::size_t word = 0; word < words; ++word) {
      const auto i = channel * words + word;
      flat[i] = packed[word][channel];
      flatDecoded[i] = decoded[word][channel];
      if (!valid.empty()) flatValid[i] = valid[word][channel];
    }
  EMap flatMap(mapping.size(), std::vector<int>(flat.size()));
  for (std::size_t t = 0; t < mapping.size(); ++t) {
    if (mapping[t].size() != channels)
      throw std::invalid_argument("CE-H channel count does not match the mapping");
    for (std::size_t channel = 0; channel < channels; ++channel) {
      if (mapping[t][channel].size() != words)
        throw std::invalid_argument("CE-H word count does not match the mapping");
      for (std::size_t word = 0; word < words; ++word)
        flatMap[t][channel * words + word] = mapping[t][channel][word];
    }
  }
  auto result = process(flat, flatDecoded, flatMap, flatValid,
                        config.inputH, config.sumH, config.maxContributionsH);
  result.words = words;
  return result;
}
} // namespace tower
