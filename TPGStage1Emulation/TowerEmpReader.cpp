#include "TowerEmpReader.h"
#include <stdexcept>
#include <utility>

namespace tower {
namespace {
class Bits {
public:
  Bits(const uint32_t* data, std::size_t words) : data_(data), bits_(words * 32) {}
  uint32_t take(unsigned count) {
    if (count > 32 || position_ + count > bits_)
      throw std::runtime_error("ECON packet is shorter than its configured payload");
    uint32_t value = 0;
    for (unsigned i = 0; i < count; ++i, ++position_)
      value = (value << 1) | ((data_[position_ / 32] >> (31 - position_ % 32)) & 1);
    return value;
  }
private:
  const uint32_t* data_;
  std::size_t bits_, position_{0};
};
}

uint16_t convert4E3MTo5E4M(uint16_t code) {
  if (code >= 128) throw std::invalid_argument("STC4A code exceeds 7 bits");
  // Identical to Stage1IO: lower-edge 4E3M decode, then 5E4M encode.
  if (code < 16) return code;
  return static_cast<uint16_t>(((code >> 3) - 1) * 16 + 2 * (code & 7));
}

EmpReader::EmpReader(const std::string& path, bool streamOrder)
    : EmpReader(l1t::demo::read(path, l1t::demo::FileFormat::EMPv2), streamOrder) {}
EmpReader::EmpReader(l1t::demo::BoardData data, bool streamOrder)
    : data_(std::move(data)), streamOrder_(streamOrder) { inspect(); }

void EmpReader::inspect() {
  for (const auto& channel : data_) channels_.push_back(channel.first);
  if (channels_.empty() || channels_.size() % 2)
    throw std::invalid_argument("PRR EMP input requires a nonempty even number of links");
  const auto& first = data_.at(channels_.front());
  for (std::size_t pair = 0; pair < pairs(); ++pair)
    if (channels_[2 * pair] % 2 || channels_[2 * pair + 1] != channels_[2 * pair] + 1)
      throw std::invalid_argument("PRR EMP links must be consecutive even/odd pairs");
  for (auto channel : channels_)
    if (data_.at(channel).size() != first.size())
      throw std::invalid_argument("EMP links have different frame counts");
  for (std::size_t f = 0; f < first.size(); ++f) {
    if (!first[f].valid || !first[f].strobe || !first[f].startOfPacket) continue;
    if (f + 7 > first.size()) throw std::runtime_error("Truncated seven-frame EMP packet");
    for (auto channel : channels_) {
      const auto& frames = data_.at(channel);
      for (std::size_t word = 0; word < 7; ++word) {
        const auto& frame = frames[f + word];
        if (!frame.valid || !frame.strobe || frame.startOfPacket != (word == 0) ||
            frame.endOfPacket != (word == 6))
          throw std::runtime_error("Invalid or misaligned EMP packet at link " +
                                   std::to_string(channel) + ", frame " + std::to_string(f + word));
        if ((frame.data.to_uint64() >> 32) != 0)
          throw std::runtime_error("PRR input expects 32-bit e-links in the low half of each EMP word");
      }
    }
    starts_.push_back(f);
    f += 6;
  }
  if (starts_.empty()) throw std::runtime_error("EMP file contains no valid start-of-packet frames");
  for (auto channel : channels_) {
    const auto& frames = data_.at(channel);
    for (std::size_t f = 0; f < frames.size(); ++f)
      if (frames[f].valid && frames[f].strobe && frames[f].startOfPacket &&
          !(first[f].valid && first[f].strobe && first[f].startOfPacket))
        throw std::runtime_error("EMP links have different packet boundaries");
  }
}

EmpInputs EmpReader::packet(std::size_t index) const {
  EmpInputs out;
  out.packetIndex = index;
  out.firstFrame = starts_.at(index);
  out.moduleSums.resize(pairs() * 2);
  // Two six-word slots per STC ECON. STC16's second slot is unused.
  out.stcs.assign(6, std::vector<uint64_t>(pairs() * 6));
  out.validStcs.assign(6, std::vector<bool>(pairs() * 6, false));
  bool haveBx = false;
  for (std::size_t pair = 0; pair < pairs(); ++pair) {
    std::array<uint32_t, 14> elinks{};
    for (std::size_t link = 0; link < 2; ++link)
      for (std::size_t word = 0; word < 7; ++word)
        elinks[7 * link + word] = static_cast<uint32_t>(
            data_.at(channels_[2 * pair + link])[out.firstFrame + word].data.to_uint64());
    for (auto offset : {0u, 4u, 6u, 10u, 12u}) {
      const unsigned bx = elinks[offset] >> 28;
      if (haveBx && bx != out.bx)
        throw std::runtime_error("ECON BX headers disagree at EMP packet " + std::to_string(index));
      out.bx = bx;
      haveBx = true;
    }
    out.moduleSums[2 * pair] = (elinks[0] >> 20) & 0xff;
    out.moduleSums[2 * pair + 1] = (elinks[4] >> 20) & 0xff;
    const unsigned offsets[3]{6, 10, 12};
    for (unsigned module = 0; module < 3; ++module) {
      const bool stc4 = module == 0;
      const unsigned count = stc4 ? 12 : 3;
      Bits bits(elinks.data() + offsets[module], stc4 ? 4 : 2);
      bits.take(4);
      for (unsigned tc = 0; tc < count; ++tc) bits.take(stc4 ? 2 : 4);
      for (unsigned tc = 0; tc < count; ++tc) {
        const auto code = bits.take(stc4 ? 7 : 9);
        const auto energy = stc4 ? convert4E3MTo5E4M(code) : code;
        const unsigned slot = stc4 ? (streamOrder_ ? tc % 2 : tc / 6) : 0;
        const unsigned word = stc4 ? (streamOrder_ ? tc / 2 : tc % 6) : tc;
        const auto channel = pair * 6 + module * 2 + slot;
        out.stcs[word][channel] = energy;
        out.validStcs[word][channel] = true;
      }
    }
  }
  return out;
}
} // namespace tower
