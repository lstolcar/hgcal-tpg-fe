#ifndef TOWER_EMP_READER_H
#define TOWER_EMP_READER_H
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "L1Trigger/DemonstratorTools/interface/utilities.h"

namespace tower {
struct EmpInputs {
  std::size_t packetIndex{0}, firstFrame{0};
  unsigned bx{0};
  std::vector<uint64_t> moduleSums;
  std::vector<std::vector<uint64_t>> stcs;
  std::vector<std::vector<bool>> validStcs;
};
// PRR pair: BC9(4), BC4(2), STC4A(4), STC16(2), STC16(2) e-links.
// Each physical link carries seven 32-bit e-links per EMP packet.
class EmpReader {
public:
  explicit EmpReader(const std::string& path, bool streamOrder = true);
  explicit EmpReader(l1t::demo::BoardData data, bool streamOrder = true);
  std::size_t packets() const { return starts_.size(); }
  std::size_t pairs() const { return channels_.size() / 2; }
  const std::string& name() const { return data_.name(); }
  const std::vector<std::size_t>& channels() const { return channels_; }
  EmpInputs packet(std::size_t index) const;
private:
  void inspect();
  l1t::demo::BoardData data_;
  std::vector<std::size_t> channels_, starts_;
  bool streamOrder_;
};
uint16_t convert4E3MTo5E4M(uint16_t value);
} // namespace tower
#endif
