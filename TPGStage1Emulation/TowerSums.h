#ifndef TOWER_SUMS_H
#define TOWER_SUMS_H

#include <algorithm>
#include <bitset>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Utilities.h"

using namespace std;

namespace tower {

struct BitWindow {
  unsigned inputBits;
  unsigned outputBits;
  unsigned ignoredHighBits;
  // Negative means appending zero fractional bits below the decoded input.
  int shift() const;
  void validate() const;
};

struct Reduced {
  uint64_t value;
  bool highSaturation;
  bool roundingSaturation;
  bool saturated() const { return highSaturation || roundingSaturation; }
};

// All calculations, including the rounding carry, use uint64_t. No high bit
// is silently masked away. outputBits <= 63 leaves room for the carry bit.
Reduced reduceBits(uint64_t value, const BitWindow& window);
uint64_t unpack4E4M(uint64_t code);
// vFin: retain the four fractional bits until AFTER multiplication.
uint64_t sixteenths(uint64_t ms, unsigned k);

enum class InputOverflow27 { Reject, Saturate };

struct Config {
  static constexpr unsigned fractionBits = 4;
  // outputBits is the actual retained width TB+4, not TB itself.
  BitWindow inputE{27, 18, 9};
  BitWindow inputH{27, 18, 9};
  BitWindow sumE{21, 19, 2};
  BitWindow sumH{23, 19, 4};
  std::size_t maxContributionsE{6};
  std::size_t maxContributionsH{25};
  InputOverflow27 overflow27{InputOverflow27::Reject};
  void validate() const;
};

struct InputTrace {
  uint64_t packed{0};
  uint64_t decoded{0};
  uint64_t clipped27{0};
  uint64_t trimmed{0};
  uint64_t integerPart{0}; // Diagnostic only; multiplication uses all trimmed bits.
  uint64_t totalWeight{0};
  bool valid{true};
  bool saturated27{false};
  Reduced inputReduction{0, false, false};
};

struct TowerTrace {
  long double idealEnergy{0};
  long double clipped27Energy{0};
  long double trimmedEnergy{0};
  long double fractionEnergy{0};
  uint64_t weightedSum{0};
  Reduced sumReduction{0, false, false};
  uint64_t packed{0};
  uint64_t reconstructed{0};
};

struct Summary {
  std::size_t validInputs{0};
  std::size_t unmappedInputs{0};
  std::size_t nonconservingInputs{0}; // Total mapping weight differs from 16.
  std::size_t saturated27{0};
  std::size_t saturatedInputHigh{0};
  std::size_t saturatedInputRounding{0};
  std::size_t saturatedSumHigh{0};
  std::size_t saturatedSumRounding{0};
  long double inputEnergy{0};
  long double input27Energy{0};
  long double mappedInputEnergy{0};
  long double mapped27Energy{0};
  long double afterInputWindowEnergy{0};
  long double afterFractionsEnergy{0};
  long double afterSumWindowEnergy{0};
  long double outputEnergy{0};
  uint64_t maximumDecoded{0};
};

struct Result {
  std::vector<InputTrace> inputs;
  std::vector<TowerTrace> towers;
  Summary summary;
  long double inputWindowScale{1};
  long double outputScale{1};
  // CE-H trace index = channel * words + word. CE-E has words=1.
  std::size_t words{1};
};

using EMap = std::vector<std::vector<int>>;
using HMap = std::vector<std::vector<std::vector<int>>>;

} // namespace tower

// One implementation of E/H tower arithmetic, defined in TowerSums.cpp.
// Readers supply packed codes; drivers own result-file output.
class TowerSums {
public:
   pair<int, int> getParametersFromVhFile(const string&);
   vector<vector<int>> vhArchInputToArray_CE_E(const string&, int, int);
   vector<vector<vector<int>>> vhArchInputToArray_CE_H(const string&, int, int, const string&);

   tower::Result emulateCE_E(const vector<uint64_t>& packed, const tower::EMap& mapping,
                            const tower::Config& config = {},
                            const vector<bool>& valid = {}) const;
   tower::Result emulateCE_H(const vector<vector<uint64_t>>& packed, const tower::HMap& mapping,
                            const tower::Config& config = {},
                            const vector<vector<bool>>& valid = {}) const;
};
#endif
