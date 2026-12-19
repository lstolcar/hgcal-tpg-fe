#include "TowerVFin.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <limits>
#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace tower {
namespace {
unsigned addition(const std::string& expression) {
  std::istringstream input(expression);
  uint64_t total = 0;
  while (true) {
    input >> std::ws;
    if (!std::isdigit(input.peek()))
      throw std::invalid_argument("vFin parameters require nonnegative decimal integers joined by '+'");
    uint64_t value;
    if (!(input >> value) || value > std::numeric_limits<unsigned>::max() - total)
      throw std::invalid_argument("vFin parameter value is too large");
    total += value;
    input >> std::ws;
    if (input.eof()) return static_cast<unsigned>(total);
    if (input.get() != '+')
      throw std::invalid_argument("Unsupported vFin parameter expression: " + expression);
  }
}
Config configuration(std::size_t inputs, std::size_t outputs, unsigned decodedBits,
                     unsigned trimBits, unsigned totalSumBits, unsigned inputIgnore,
                     unsigned outputIgnore, char region) {
  if (!inputs || !outputs || decodedBits != 27 || trimBits < 1 || trimBits > 27 ||
      totalSumBits < 15 || totalSumBits > 59 || inputIgnore > 27 - trimBits ||
      outputIgnore > totalSumBits + 4 - 19)
    throw std::invalid_argument("Invalid vFin dimensions or bit parameters");
  Config result;
  auto& input = region == 'H' ? result.inputH : result.inputE;
  auto& sum = region == 'H' ? result.sumH : result.sumE;
  input = {decodedBits, trimBits + Config::fractionBits, inputIgnore};
  sum = {totalSumBits + Config::fractionBits, 19, outputIgnore};
  // vFin decoders saturate overflowing decoded values to 27 ones.
  result.overflow27 = InputOverflow27::Saturate;
  result.validate();
  return result;
}

std::array<unsigned, 7> parameters(const std::string& path, char region) {
  std::ifstream file(path);
  if (!file) throw std::runtime_error("Cannot open vFin parameters: " + path);
  std::ostringstream content;
  content << file.rdbuf();
  const auto text = std::regex_replace(content.str(), std::regex(R"(//[^\n]*|/\*[\s\S]*?\*/)"), " ");
  const std::regex assignment(R"(\b([A-Za-z_][A-Za-z_0-9]*)\s*=\s*([^,;]+))");
  const std::string suffix = std::string("_") + region;
  const std::vector<std::string> required{
      "NUM_DOUBLESTREAMS_IN" + suffix, "NUM_OUTPUTS" + suffix, "NUM_DECODED_INT_BITS" + suffix,
      "NUM_TRIM_BITS" + suffix, "TOTAL_SUM_BITS" + suffix, "IN_IGNORE_MSB" + suffix,
      "OUT_IGNORE_MSB" + suffix};
  std::map<std::string, unsigned> values;
  for (std::sregex_iterator it(text.begin(), text.end(), assignment), end; it != end; ++it) {
    const std::string name = (*it)[1];
    if (std::find(required.begin(), required.end(), name) == required.end()) continue;
    if (!values.emplace(name, addition((*it)[2])).second)
      throw std::invalid_argument("Duplicate vFin parameter: " + name);
  }
  for (const auto& name : required)
    if (!values.count(name)) throw std::invalid_argument("Missing vFin parameter: " + name);
  std::array<unsigned, 7> result;
  for (std::size_t i = 0; i < required.size(); ++i) result[i] = values.at(required[i]);
  return result;
}
}

Config VFinParametersE::config() const {
  return configuration(inputs, outputs, decodedBits, trimBits, totalSumBits, inputIgnore, outputIgnore, 'E');
}
std::size_t VFinParametersH::inputChannels() const {
  if (!doubleStreams || doubleStreams > static_cast<std::size_t>(std::numeric_limits<int>::max()) / 2)
    throw std::invalid_argument("Invalid H double-stream count");
  return 2 * doubleStreams;
}
Config VFinParametersH::config() const {
  return configuration(inputChannels(), outputs, decodedBits, trimBits, totalSumBits,
                       inputIgnore, outputIgnore, 'H');
}
VFinParametersE readVFinParametersE(const std::string& path) {
  const auto v = parameters(path, 'E');
  VFinParametersE result{v[0], v[1], v[2], v[3], v[4], v[5], v[6]};
  result.config();
  return result;
}
VFinParametersH readVFinParametersH(const std::string& path) {
  const auto v = parameters(path, 'H');
  VFinParametersH result{v[0], v[1], v[2], v[3], v[4], v[5], v[6]};
  result.config();
  return result;
}

std::vector<uint64_t> readVFinInputsE(const std::string& path, std::size_t count) {
  std::ifstream file(path);
  if (!file) throw std::runtime_error("Cannot open vFin inputs: " + path);
  std::vector<uint64_t> result;
  std::string line;
  while (std::getline(file, line)) {
    line = line.substr(0, line.find("//"));
    const auto first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) continue;
    const auto last = line.find_last_not_of(" \t\r");
    const auto bits = line.substr(first, last - first + 1);
    if ((bits.size() != 8 && bits.size() != 9) ||
        bits.find_first_not_of("01") != std::string::npos || (bits.size() == 9 && bits[0] != '0'))
      throw std::invalid_argument("CE-E input must be an 8-bit 5E3M code (or nine bits with a zero padding bit)");
    result.push_back(std::stoull(bits, nullptr, 2));
  }
  if (result.size() != count)
    throw std::invalid_argument("Input count differs from NUM_DOUBLESTREAMS_IN_E");
  return result;
}

std::vector<std::vector<uint64_t>> readVFinInputsH(const std::string& path,
                                                std::size_t channels) {
  std::ifstream file(path);
  if (!file) throw std::runtime_error("Cannot open vFin H inputs: " + path);
  std::vector<std::vector<uint64_t>> result(VFinParametersH::wordsPerChannel);
  std::string line;
  std::size_t channel = 0;
  while (std::getline(file, line)) {
    line = line.substr(0, line.find("//"));
    std::istringstream words(line);
    std::string bits;
    if (!(words >> bits)) continue;
    if (channel >= channels) throw std::invalid_argument("Too many H input channels");
    for (std::size_t word = 0; word < VFinParametersH::wordsPerChannel; ++word) {
      if (word && !(words >> bits))
        throw std::invalid_argument("Each H input channel requires exactly six words");
      if (bits.size() != 9 || bits.find_first_not_of("01") != std::string::npos)
        throw std::invalid_argument("Each H input word must be a 9-bit 5E4M code");
      result[word].push_back(std::stoull(bits, nullptr, 2));
    }
    if (words >> bits) throw std::invalid_argument("Each H input channel requires exactly six words");
    ++channel;
  }
  if (channel != channels)
    throw std::invalid_argument("H input row count must equal 2*NUM_DOUBLESTREAMS_IN_H");
  return result;
}
} // namespace tower
