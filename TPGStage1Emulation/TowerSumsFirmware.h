#ifndef TOWER_SUMS_FIRMWARE_H
#define TOWER_SUMS_FIRMWARE_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tower {

struct BitWindow {
  unsigned inputBits;
  unsigned outputBits;
  unsigned ignoredHighBits;
  unsigned shift() const;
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
// X contains the upper TB bits of the TB+4-bit trimmed value, with four
// leading zero bits. The table computes k*X; do not divide the product again.
uint64_t sixteenthsFromX(uint64_t x, unsigned k);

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
  uint64_t fractionBaseX{0};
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

Result emulateE(const std::vector<uint64_t>& packed, const EMap& mapping,
                const Config& config = {}, const std::vector<bool>& valid = {});
Result emulateH(const std::vector<std::vector<uint64_t>>& packed, const HMap& mapping,
                const Config& config = {},
                const std::vector<std::vector<bool>>& valid = {});

} // namespace tower
#endif
