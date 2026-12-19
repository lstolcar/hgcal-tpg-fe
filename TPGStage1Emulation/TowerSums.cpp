// CE-E / CE-H tower sums: mapping and the single arithmetic implementation.
#include "TowerSums.h"
#include <cmath>
#include <limits>

// Mapping-file input: tower -> input channel[/word] -> coefficient k/16.
pair<int, int> TowerSums::getParametersFromVhFile( const string& inputFileName )
{
   ifstream inputFile(inputFileName);
   
   if (!inputFile.is_open())
   {
      throw runtime_error("Cannot open mapping: " + inputFileName);
   }
   
   string line;
   
   int numInputs = 0;
   int numOutputs = 0;
   bool foundInputs = false;
   bool foundOutputs = false;
   
   regex inputRegex(R"(/\* num inputs = (\d+).*\*/)");
   regex outputRegex(R"(/\* num outputs = (\d+).*\*/)");
   smatch match;

   while (getline(inputFile, line))
   {
      if (regex_search(line, match, inputRegex))
      {
         numInputs = stoi(match[1]);
         foundInputs = true;
      }
      else if (std::regex_search(line, match, outputRegex))
      {
         numOutputs = stoi(match[1]);
         foundOutputs = true;
      }
      
      // Break if both values are found
      if (foundInputs && foundOutputs)
      {
         break;
      }
   }

   inputFile.close();

   if (!foundInputs || !foundOutputs)
   {
      throw runtime_error("Missing input/output dimensions in mapping: " + inputFileName);
   }

   return {numInputs, numOutputs};
}
//==============================================================================



//==================================================================================================================
namespace {
vector<vector<int>> mappingRows(const string& path, int outputs, int tupleWidth) {
   if (outputs < 0) throw invalid_argument("Negative mapping output count");
   ifstream file(path);
   if (!file) throw runtime_error("Cannot open mapping: " + path);
   vector<vector<int>> rows(outputs);
   vector<bool> seen(outputs, false);
   regex record(R"(/\*\s*out(\d+)[^*]*\*/\s*(.*))");
   string line;
   smatch match;
   while (getline(file, line)) {
      if (!regex_search(line, match, record)) continue;
      const auto index = stoull(match[1]);
      if (index >= rows.size() || seen[index])
         throw invalid_argument("Duplicate or out-of-range tower index in " + path);
      string payload = match[2];
      replace(payload.begin(), payload.end(), ',', ' ');
      replace(payload.begin(), payload.end(), ';', ' ');
      istringstream fields(payload);
      vector<int> values;
      int value;
      while (fields >> value) values.push_back(value);
      if (!fields.eof() || values.empty() || values[0] < 0 ||
          values.size() != 1 + static_cast<size_t>(values[0]) * tupleWidth)
         throw invalid_argument("Malformed mapping row in " + path);
      rows[index] = vector<int>(values.begin() + 1, values.end());
      seen[index] = true;
   }
   if (find(seen.begin(), seen.end(), false) != seen.end())
      throw invalid_argument("Missing tower rows in mapping: " + path);
   return rows;
}
void checkMappingEntry(int input, int inputs, int weight) {
   if (input < 0 || input >= inputs || weight < 0 || weight > 16)
      throw invalid_argument("Mapping input index or weight is out of range");
}
}

vector<vector<int>> TowerSums::vhArchInputToArray_CE_E(const string& path, int outputs, int inputs) {
   if (inputs < 0 || outputs < 0) throw invalid_argument("Negative mapping dimension");
   vector<vector<int>> result(outputs, vector<int>(inputs));
   const auto rows = mappingRows(path, outputs, 2);
   for (int tower = 0; tower < outputs; ++tower)
      for (size_t i = 0; i < rows[tower].size(); i += 2) {
         const int channel = rows[tower][i], weight = rows[tower][i + 1];
         checkMappingEntry(channel, inputs, weight);
         if (result[tower][channel]) throw invalid_argument("Duplicate CE-E mapping input");
         result[tower][channel] = weight;
      }
   return result;
}

vector<vector<vector<int>>> TowerSums::vhArchInputToArray_CE_H(const string& path, int outputs,
                                                              int inputs, const string& mode) {
   const int words = mode == "STC4" ? 12 : mode == "STC16" ? 3 : mode == "oneSize" ? 6 : 0;
   if (!words || inputs < 0 || outputs < 0) throw invalid_argument("Invalid CE-H mapping mode or dimension");
   vector<vector<vector<int>>> result(outputs, vector<vector<int>>(inputs, vector<int>(words)));
   const auto rows = mappingRows(path, outputs, 3);
   for (int tower = 0; tower < outputs; ++tower)
      for (size_t i = 0; i < rows[tower].size(); i += 3) {
         const int channel = rows[tower][i], word = rows[tower][i + 1], weight = rows[tower][i + 2];
         checkMappingEntry(channel, inputs, weight);
         if (word < 0 || word >= words || result[tower][channel][word])
            throw invalid_argument("Invalid or duplicate CE-H mapping word");
         result[tower][channel][word] = weight;
      }
   return result;
}

// Shared reduction, fraction arithmetic and per-tower calculation.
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
               std::size_t maxContributions, InputOverflow27 overflow27, const char* region) {
  if (!valid.empty() && valid.size() != packed.size())
    throw std::invalid_argument("Input validity mask has the wrong size");
  Result result;
  // Each contribution already divides the product by 16. Restore only the
  // input and sum window scales; never divide the reconstructed energy again.
  result.inputWindowScale = std::ldexp(1.0L, static_cast<int>(inputWindow.shift()));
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
    if (input.saturated27 && overflow27 == InputOverflow27::Reject)
      throw std::domain_error(std::string(region) + " decoded input " + std::to_string(i) +
          " = " + std::to_string(input.decoded) + " exceeds the 27-bit maximum 134217727. "
          "Prepare the input with an appropriate float-to-integer packing constant. "
          "--input-overflow saturate is available only for explicit saturation studies.");
    input.clipped27 = std::min(input.decoded, mask(27));
    input.inputReduction = reduceBits(input.clipped27, inputWindow);
    input.trimmed = input.inputReduction.value;
    input.integerPart = input.trimmed >> Config::fractionBits;
    ++summary.validInputs;
    summary.saturated27 += input.saturated27;
    summary.saturatedInputHigh += input.inputReduction.highSaturation;
    summary.saturatedInputRounding += input.inputReduction.roundingSaturation;
    summary.inputEnergy += input.decoded;
    summary.input27Energy += input.clipped27;
    summary.maximumDecoded = std::max(summary.maximumDecoded, input.decoded);
  }
  result.towers.reserve(mapping.size());
  std::vector<uint64_t> toPack;
  toPack.reserve(mapping.size());
  for (const auto& row : mapping) {
    if (row.size() != packed.size())
      throw std::invalid_argument("Input count does not match the tower mapping");
    TowerTrace trace;
    std::size_t contributions = 0;
    uint64_t maximumSum = 0;
    uint64_t idealNumerator = 0, clippedNumerator = 0, trimmedNumerator = 0;
    for (std::size_t i = 0; i < row.size(); ++i) {
      if (row[i] < 0 || row[i] > 16)
        throw std::invalid_argument("Mapping weights must be in the range 0..16");
      if (!row[i]) continue;
      if (++contributions > maxContributions)
        throw std::invalid_argument("Mapping exceeds the configured contribution limit");
      maximumSum = addProduct(maximumSum, sixteenths(mask(inputWindow.outputBits), row[i]), 1);
      if (maximumSum > mask(sumWindow.inputBits))
        throw std::invalid_argument("Configured accumulator width is too small for this mapping's coefficients");
      auto& input = result.inputs[i];
      input.totalWeight = addProduct(input.totalWeight, 1, static_cast<uint64_t>(row[i]));
      if (!input.valid) continue;
      idealNumerator = addProduct(idealNumerator, input.decoded, row[i]);
      clippedNumerator = addProduct(clippedNumerator, input.clipped27, row[i]);
      trimmedNumerator = addProduct(trimmedNumerator, input.trimmed, row[i]);
      const auto contribution = sixteenths(input.trimmed, static_cast<unsigned>(row[i]));
      if (contribution > std::numeric_limits<uint64_t>::max() - trace.weightedSum)
        throw std::overflow_error("Tower sum exceeds the uint64_t calculation range");
      trace.weightedSum += contribution;
    }
    if (trace.weightedSum > mask(sumWindow.inputBits))
      throw std::overflow_error("Configured accumulator width is too small for the weighted sum");
    trace.idealEnergy = static_cast<long double>(idealNumerator) / 16;
    trace.clipped27Energy = static_cast<long double>(clippedNumerator) / 16;
    trace.trimmedEnergy = static_cast<long double>(trimmedNumerator) * result.inputWindowScale / 16;
    trace.fractionEnergy = trace.weightedSum * result.inputWindowScale;
    trace.sumReduction = reduceBits(trace.weightedSum, sumWindow);
    toPack.push_back(trace.sumReduction.value);
    summary.mappedInputEnergy += trace.idealEnergy;
    summary.mapped27Energy += trace.clipped27Energy;
    summary.afterInputWindowEnergy += trace.trimmedEnergy;
    summary.afterFractionsEnergy += trace.fractionEnergy;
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
      ignoredHighBits >= inputBits)
    throw std::invalid_argument("Bit window widths must be in 1..63, with ignoredHighBits < inputBits");
}

int BitWindow::shift() const {
  validate();
  return static_cast<int>(inputBits - ignoredHighBits) - static_cast<int>(outputBits);
}

Reduced reduceBits(uint64_t value, const BitWindow& window) {
  window.validate();
  const unsigned top = window.inputBits - window.ignoredHighBits;
  const int shift = window.shift();
  const uint64_t maximum = mask(window.outputBits);
  if (value >> top) return {maximum, true, false};
  if (shift < 0) return {value << -shift, false, false};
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

uint64_t sixteenths(uint64_t ms, unsigned k) {
  if (k < 1 || k > 16)
    throw std::invalid_argument("A sixteenths coefficient must be in 1..16");
  if (ms > std::numeric_limits<uint64_t>::max() / k)
    throw std::overflow_error("Sixteenths product exceeds the uint64_t calculation range");
  return (ms * k) >> Config::fractionBits;
}

void Config::validate() const {
  inputE.validate(); inputH.validate(); sumE.validate(); sumH.validate();
  if (inputE.inputBits != 27 || inputH.inputBits != 27)
    throw std::invalid_argument("Input windows operate on 27-bit decoded inputs");
  if (inputE.outputBits <= fractionBits || inputH.outputBits <= fractionBits)
    throw std::invalid_argument("Early trimming must retain TB+4 bits, with TB >= 1");
  for (const auto& w : {inputE, inputH})
    if (w.outputBits - fractionBits > w.inputBits - w.ignoredHighBits)
      throw std::invalid_argument("Input window must retain all TB integer bits; at most four zero fraction bits may be appended");
  if (sumE.outputBits != 19 || sumH.outputBits != 19)
    throw std::invalid_argument("Final trimming must retain exactly 19 bits");
  if (sumE.shift() < 0 || sumH.shift() < 0)
    throw std::invalid_argument("The final sum window must contain at least 19 bits");
  if (overflow27 != InputOverflow27::Reject && overflow27 != InputOverflow27::Saturate)
    throw std::invalid_argument("Unknown policy for inputs exceeding 27 bits");
  if (!maxContributionsE || !maxContributionsH)
    throw std::invalid_argument("Contribution limits must be positive");
}

} // namespace tower

// Public E/H entry points used by every input driver and arithmetic test.
tower::Result TowerSums::emulateCE_E(const std::vector<uint64_t>& packed, const tower::EMap& mapping,
                const tower::Config& config, const std::vector<bool>& valid) const {
  using namespace tower;
  config.validate();
  for (auto code : packed)
    if (code > 0xff) throw std::invalid_argument("CE-E input must be an 8-bit 5E3M code");
  Utilities utilities;
  return process(packed, utilities.unpack5e3mToInt(packed), mapping, valid,
                 config.inputE, config.sumE, config.maxContributionsE, config.overflow27, "CE-E");
}

tower::Result TowerSums::emulateCE_H(const std::vector<std::vector<uint64_t>>& packed, const tower::HMap& mapping,
                const tower::Config& config, const std::vector<std::vector<bool>>& valid) const {
  using namespace tower;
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
                        config.inputH, config.sumH, config.maxContributionsH, config.overflow27, "CE-H");
  result.words = words;
  return result;
}
