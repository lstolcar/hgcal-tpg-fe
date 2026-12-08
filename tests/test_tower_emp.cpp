#include "TowerSums.h"
#include "TowerEmpReader.h"
#include <chrono>
#include <numeric>

namespace {
std::size_t checks = 0;
void require(bool condition, const char* message) {
  ++checks;
  if (!condition) throw std::runtime_error(message);
}
template<class Exception = std::runtime_error, class Call> void rejects(Call call) {
  try { call(); } catch (const Exception&) { ++checks; return; }
  throw std::runtime_error("Expected malformed EMP input to fail");
}
struct Source {
  unsigned bx;
  std::array<unsigned, 2> sums;
  std::array<unsigned, 12> stc4;
  std::array<std::array<unsigned, 3>, 2> stc16;
};
// Independent packet constructor: assemble a bit vector, then turn it into
// e-link words. This exercises fields crossing 32-bit word boundaries.
std::vector<uint32_t> words(const std::vector<std::pair<unsigned, unsigned>>& fields, unsigned count) {
  std::vector<bool> bits;
  for (const auto& field : fields)
    for (unsigned b = field.second; b > 0; --b) bits.push_back((field.first >> (b - 1)) & 1);
  require(bits.size() <= 32 * count, "Synthetic packet exceeds its e-links");
  std::vector<uint32_t> out(count);
  for (std::size_t i = 0; i < bits.size(); ++i) if (bits[i]) out[i / 32] |= uint32_t{1} << (31 - i % 32);
  return out;
}
std::array<uint32_t, 14> encode(const Source& source) {
  std::array<uint32_t, 14> result{};
  for (unsigned bc = 0; bc < 2; ++bc) {
    std::vector<std::pair<unsigned, unsigned>> fields{{source.bx, 4}, {source.sums[bc], 8}};
    if (bc == 0) for (unsigned i = 0; i < 48; ++i) fields.emplace_back(i < 9, 1);
    else for (unsigned i = 0; i < 4; ++i) fields.emplace_back(i, 6);
    for (unsigned i = 0; i < (bc ? 4u : 9u); ++i) fields.emplace_back(i, 7);
    const auto packet = words(fields, bc ? 2 : 4);
    std::copy(packet.begin(), packet.end(), result.begin() + (bc ? 4 : 0));
  }
  for (unsigned module = 0; module < 3; ++module) {
    std::vector<std::pair<unsigned, unsigned>> fields{{source.bx, 4}};
    const unsigned count = module ? 3 : 12;
    for (unsigned tc = 0; tc < count; ++tc) fields.emplace_back(tc % (module ? 16 : 4), module ? 4 : 2);
    for (unsigned tc = 0; tc < count; ++tc)
      fields.emplace_back(module ? source.stc16[module - 1][tc] : source.stc4[tc], module ? 9 : 7);
    const auto packet = words(fields, module ? 2 : 4);
    const unsigned offset = module == 0 ? 6 : module == 1 ? 10 : 12;
    std::copy(packet.begin(), packet.end(), result.begin() + offset);
  }
  return result;
}
l1t::demo::BoardData board(const std::vector<Source>& events) {
  l1t::demo::BoardData result("SyntheticTowerInput");
  for (unsigned link = 0; link < 2; ++link) {
    l1t::demo::BoardData::Channel channel;
    for (std::size_t event = 0; event < events.size(); ++event) {
      const auto payload = encode(events[event]);
      for (unsigned word = 0; word < 8; ++word) {
        l1t::demo::Frame frame;
        frame.valid = word < 7;
        frame.startOfPacket = word == 0;
        frame.endOfPacket = word == 6;
        frame.startOfOrbit = event == 0 && word == 0;
        frame.data = word < 7 ? uint64_t(payload[link * 7 + word]) : ~uint64_t{0};
        channel.push_back(frame);
      }
    }
    result.add(4 + link, channel);
  }
  return result;
}
unsigned oldConversion(unsigned code) {
  const unsigned exponent = code / 8, mantissa = code % 8;
  uint64_t energy = exponent == 0 ? mantissa : exponent == 1 ? 8 + mantissa :
      uint64_t(16 + 2 * mantissa) << (exponent - 2);
  if (energy < 16) return static_cast<unsigned>(energy);
  unsigned e = 1;
  while (energy >= 32) { ++e; energy /= 2; }
  return static_cast<unsigned>(16 * (e - 1) + energy);
}
void compare(const tower::EmpInputs& result, const Source& expected, bool streams) {
  require(result.bx == expected.bx, "BX header mismatch");
  require(result.moduleSums.size() == 2 && result.moduleSums[0] == expected.sums[0] &&
          result.moduleSums[1] == expected.sums[1], "EMP module sum was lost or zeroed");
  unsigned valid = 0;
  for (unsigned i = 0; i < 12; ++i) {
    const unsigned slot = streams ? i % 2 : i / 6, word = streams ? i / 2 : i % 6;
    require(result.stcs[word][slot] == oldConversion(expected.stc4[i]) &&
            result.validStcs[word][slot], "STC4A energy/order/conversion mismatch");
  }
  for (unsigned module = 0; module < 2; ++module)
    for (unsigned tc = 0; tc < 3; ++tc)
      require(result.stcs[tc][2 + 2 * module] == expected.stc16[module][tc] &&
              result.validStcs[tc][2 + 2 * module], "STC16 energy mismatch");
  for (const auto& row : result.validStcs) for (bool v : row) valid += v;
  require(valid == 18, "Padding counted as a valid STC");
}
void synthetic() {
  for (unsigned code = 0; code < 128; ++code)
    require(tower::convert4E3MTo5E4M(code) == oldConversion(code), "STC4A normalisation differs from Stage1IO");
  rejects<std::invalid_argument>([] { tower::convert4E3MTo5E4M(128); });
  std::vector<Source> events(33);
  for (unsigned i = 0; i < events.size(); ++i) {
    events[i].bx = (i + 15) % 16;
    events[i].sums = {static_cast<unsigned>((i * 71) % 256), static_cast<unsigned>((i * 11 + 255) % 256)};
    for (unsigned t = 0; t < 12; ++t) events[i].stc4[t] = (i * 13 + t * 7) % 128;
    for (unsigned m = 0; m < 2; ++m) for (unsigned t = 0; t < 3; ++t)
      events[i].stc16[m][t] = (i * 37 + m * 11 + t * 123) % 512;
  }
  auto data = board(events);
  for (bool streams : {true, false}) {
    tower::EmpReader reader(data, streams);
    require(reader.packets() == events.size() && reader.pairs() == 1, "EMP packet count mismatch");
    for (std::size_t i = 0; i < events.size(); ++i) {
      const auto result = reader.packet(i);
      compare(result, events[i], streams);
      require(result.packetIndex == i && result.firstFrame == 8 * i, "EMP packet identity mismatch");
    }
  }
  namespace fs = std::filesystem;
  const auto file = fs::temp_directory_path() / ("tower_emp_test_" +
      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt");
  struct Cleanup { fs::path p; ~Cleanup() { std::error_code e; fs::remove(p, e); } } cleanup{file};
  l1t::demo::write(data, file.string(), l1t::demo::FileFormat::EMPv2);
  tower::EmpReader roundTrip(file.string());
  require(roundTrip.packets() == events.size(), "EMPv2 text round trip changed packet count");
  for (std::size_t i = 0; i < events.size(); ++i) compare(roundTrip.packet(i), events[i], true);
  auto invalid = data;
  invalid.at(4)[2].valid = false;
  rejects([&] { tower::EmpReader bad(invalid); });
  invalid = data; invalid.at(5)[0].startOfPacket = false;
  rejects([&] { tower::EmpReader bad(invalid); });
  invalid = data; invalid.at(4)[0].data = uint64_t{1} << 40;
  rejects([&] { tower::EmpReader bad(invalid); });
  invalid = data; invalid.at(4)[4].data = uint64_t{0} << 28;
  rejects([&] { tower::EmpReader bad(invalid); bad.packet(0); });
  invalid = data; invalid.at(5).pop_back();
  rejects<std::invalid_argument>([&] { tower::EmpReader bad(invalid); });
  l1t::demo::BoardData odd("OddLinks"); odd.add(4, data.at(4));
  rejects<std::invalid_argument>([&] { tower::EmpReader bad(odd); });
}
void writeFixtures(const std::filesystem::path& directory) {
  std::filesystem::create_directories(directory);
  std::vector<Source> low(32), high(2);
  for (unsigned i = 0; i < low.size(); ++i) {
    low[i].bx = i % 16;
    low[i].sums = {48 + i % 16, 52 + i % 12};
    for (unsigned t = 0; t < 12; ++t) low[i].stc4[t] = 40 + (i + t) % 16;
    for (unsigned m = 0; m < 2; ++m) for (unsigned t = 0; t < 3; ++t)
      low[i].stc16[m][t] = 80 + (i + 3 * m + t) % 16;
  }
  for (unsigned i = 0; i < high.size(); ++i) {
    high[i].bx = i; high[i].sums = {255, 255};
    high[i].stc4.fill(127);
    for (auto& row : high[i].stc16) row.fill(511);
  }
  auto save = [&](const std::vector<Source>& source, const char* name) {
    std::ostringstream text;
    l1t::demo::write(board(source), text, l1t::demo::FileFormat::EMPv2);
    std::istringstream lines(text.str());
    std::ofstream file(directory / name);
    std::string line;
    while (std::getline(lines, line)) {
      while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
      file << line << '\n';
    }
    if (!file) throw std::runtime_error("Cannot write generated EMP fixture");
  };
  save(low, "low_energy_emp.txt");
  save(high, "saturation_emp.txt");
  auto bounded = high;
  for (auto& event : bounded) {
    event.sums = {199, 199}; // Highest 5E3M code decoding below 2^27.
    for (auto& row : event.stc16) row.fill(383); // Highest valid 5E4M code.
  }
  save(bounded, "bounded_saturation_emp.txt");
  save(std::vector<Source>(1), "zero_emp.txt");
  std::ofstream e(directory / "CE_E_test.vh"), h(directory / "CE_H_test.vh");
  e << "parameter integer matrixE [0:4] = {\n/* num inputs = 2(in0-in1) */\n"
      "/* num outputs = 1(out0-out0) */\n/* out0000_test*/ 2,0,16,1,16\n};\n";
  h << "parameter integer matrixH [0:54] = {\n/* num inputs = 6(in0-in5) */\n"
      "/* num outputs = 1(out0-out0) */\n/* out0000_test*/ 18";
  for (unsigned channel : {0, 1, 2, 4})
    for (unsigned word = 0; word < (channel < 2 ? 6u : 3u); ++word)
      h << ',' << channel << ',' << word << ",16";
  h << "\n};\n";
  if (!e || !h) throw std::runtime_error("Cannot write generated EMP test mappings");
}
void repositorySample() {
  const std::string path = "input/stage1-PRR/EMPSample/rx_summary_60.txt";
  tower::EmpReader reader(path);
  require(reader.packets() == 128 && reader.pairs() == 60, "Repository EMP sample dimensions changed");
  for (std::size_t i = 0; i < reader.packets(); ++i) {
    const auto input = reader.packet(i);
    require(input.moduleSums.size() == 120 && input.stcs.size() == 6 && input.stcs[0].size() == 360,
            "Repository EMP input dimensions mismatch");
    unsigned valid = 0;
    for (const auto& row : input.validStcs) for (bool x : row) valid += x;
    require(valid == 1080, "Repository EMP physical STC count incorrect");
  }
  const auto input = reader.packet(0);
  require(input.moduleSums[0] == 167 && input.moduleSums[1] == 84,
          "Known repository EMP module sums are incorrect");
  TowerSums ts;
  const auto mapE = ts.vhArchInputToArray_CE_E(
      "input/stage1-PRR/Verilog/CE_E_dummy_20x30_241217.vh", 600, 120);
  const auto mapH = ts.vhArchInputToArray_CE_H(
      "input/stage1-PRR/Verilog/CE_H_dummy_20x30_241217.vh", 600, 360, "oneSize");
  rejects<std::domain_error>([&] { ts.emulateFirmwareCE_E(input.moduleSums, mapE); });
  rejects<std::domain_error>([&] { ts.emulateFirmwareCE_H(input.stcs, mapH, {}, input.validStcs); });
  tower::Config stress; stress.overflow27 = tower::InputOverflow27::Saturate;
  const auto e = ts.emulateFirmwareCE_E(input.moduleSums, mapE, stress);
  const auto h = ts.emulateFirmwareCE_H(input.stcs, mapH, stress, input.validStcs);
  require(e.towers.size() == 600 && h.towers.size() == 600 &&
          e.summary.inputEnergy > 0 && h.summary.inputEnergy > 0, "Repository EMP processing failed");
  for (const auto& t : e.towers) require(t.packed < 256, "E packed tower exceeds 8 bits");
  for (const auto& t : h.towers) require(t.packed < 256, "H packed tower exceeds 8 bits");
}
}
int main(int argc, char** argv) {
  try {
    synthetic(); repositorySample();
    if (argc == 3 && std::string(argv[1]) == "--write-fixtures") writeFixtures(argv[2]);
    else if (argc != 1) throw std::invalid_argument("Usage: test_tower_emp.exe [--write-fixtures DIRECTORY]");
    std::cout << "EMP reader/integration: " << checks << " checks passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "EMP integration test failed: " << e.what() << '\n'; return 1;
  }
}
