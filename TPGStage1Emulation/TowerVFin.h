#ifndef TOWER_VFIN_H
#define TOWER_VFIN_H

#include "TowerSums.h"
#include <string>

namespace tower {

struct VFinParametersE {
  std::size_t inputs{0}, outputs{0};
  unsigned decodedBits{0}, trimBits{0}, totalSumBits{0};
  unsigned inputIgnore{0}, outputIgnore{0};
  Config config() const;
};

struct VFinParametersH {
  std::size_t doubleStreams{0}, outputs{0};
  unsigned decodedBits{0}, trimBits{0}, totalSumBits{0};
  unsigned inputIgnore{0}, outputIgnore{0};
  static constexpr std::size_t wordsPerChannel = 6;
  // Each declared H double stream has two single-stream mapping channels.
  std::size_t inputChannels() const;
  Config config() const;
};

// Reads the seven numeric parameters used by E or H arithmetic. Expressions may
// contain decimal integer literals and '+', e.g. TOTAL_SUM_BITS_E = 18+1.
// Comments and timing parameters are not part of the arithmetic.
VFinParametersE readVFinParametersE(const std::string& path);
VFinParametersH readVFinParametersH(const std::string& path);
// One 5E3M code per line, optionally zero-padded to nine bits, with // comments.
std::vector<uint64_t> readVFinInputsE(const std::string& path, std::size_t count);
// One channel per line, six 9-bit 5E4M words per channel. Return [word][channel].
std::vector<std::vector<uint64_t>> readVFinInputsH(const std::string& path,
                                                std::size_t channels);

} // namespace tower
#endif
