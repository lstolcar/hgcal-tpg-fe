// EMPv2 -> PRR ECON payloads -> firmware tower sums -> energy accounting.
#include "TowerSums.h"
#include "TowerEmpReader.h"
#include "TowerVFin.h"
#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace fs = std::filesystem;
namespace {
struct Options {
  std::string input = "input/stage1-PRR/EMPSample/rx_summary_60.txt";
  std::string mapE = "input/stage1-PRR/Verilog/CE_E_dummy_20x30_241217.vh";
  std::string mapH = "input/stage1-PRR/Verilog/CE_H_dummy_20x30_241217.vh";
  std::string output = "output/TowerSumsEMP";
  std::string parametersE, parametersH;
  std::optional<tower::VFinParametersE> profileE;
  std::optional<tower::VFinParametersH> profileH;
  tower::Config config;
  std::size_t first = 0, maximum = std::numeric_limits<std::size_t>::max();
  bool trace = false, streamOrder = true;
};
void usage() {
  std::cout << "Usage: ./EmulTowerPRRTest.exe [options]\n"
    "  --input FILE             PRR EMPv2 input (default: rx_summary_60.txt)\n"
    "  --map-e FILE --map-h FILE CE-E / CE-H Verilog mappings\n"
    "  --parameters-e FILE --parameters-h FILE  E/H vFin parameters (use together)\n"
    "                           Files define independent E/H windows and dimensions;\n"
    "                           cannot combine with manual bit/window options\n"
    "  --output DIRECTORY       Results (default: output/TowerSumsEMP)\n"
    "  --first-bx N --max-bx N   Select packets by index (default: all)\n"
    "  --trim-bits N            TB; early trimming retains TB+4 bits (default: 14)\n"
    "  --input-msb-e N          Highest retained E bit, zero-based (default: 17)\n"
    "  --input-msb-h N          Highest retained H bit, zero-based (default: 17)\n"
    "  --input-overflow POLICY  reject or saturate; default is saturate with parameter\n"
    "                           files, reject with manual/legacy defaults\n"
    "  --input-ignore-e N       Alternative to input-msb-e (default: 9)\n"
    "  --input-ignore-h N       Alternative to input-msb-h (default: 9)\n"
    "  --input-kept-bits N      Actual retained TB+4 width (default: 18)\n"
    "  --sum-width-e N          E accumulator width (default: 21)\n"
    "  --sum-width-h N          H accumulator width (default: 23)\n"
    "  --sum-msb-e N            Highest retained E sum bit (default: 18)\n"
    "  --sum-msb-h N            Highest retained H sum bit (default: 18)\n"
    "  --sum-ignore-e N         Ignored high sum bits, E (default: 2)\n"
    "  --sum-ignore-h N         Ignored high sum bits, H (default: 4)\n"
    "  --sum-kept-bits N        Final integer width; must be exactly 19\n"
    "  --stc-order streams|sequential  STC4 slot ordering (default: streams)\n"
    "  --trace                  Write per-input and per-tower diagnostics\n";
}
std::size_t number(const std::string& value) {
  if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos)
    throw std::invalid_argument("Expected a nonnegative integer: " + value);
  const auto n = std::stoull(value);
  if (n > std::numeric_limits<std::size_t>::max()) throw std::invalid_argument("Integer is too large");
  return static_cast<std::size_t>(n);
}
Options parse(int argc, char** argv) {
  Options o;
  std::array<std::optional<unsigned>, 4> requestedMsb;
  std::array<bool, 4> requestedIgnore{};
  bool manualBits = false, explicitOverflow = false;
  for (int i = 1; i < argc; ++i) {
    const std::string key = argv[i];
    if (key == "--trace") { o.trace = true; continue; }
    if (i + 1 == argc) throw std::invalid_argument("Missing value for " + key);
    const std::string value = argv[++i];
    if (key == "--input") o.input = value;
    else if (key == "--map-e") o.mapE = value;
    else if (key == "--map-h") o.mapH = value;
    else if (key == "--output") o.output = value;
    else if (key == "--parameters-e" || key == "--parameters-h") {
      if (value.empty()) throw std::invalid_argument("Parameter file path must not be empty");
      (key == "--parameters-e" ? o.parametersE : o.parametersH) = value;
    }
    else if (key == "--first-bx") o.first = number(value);
    else if (key == "--max-bx") o.maximum = number(value);
    else if (key == "--input-overflow") {
      explicitOverflow = true;
      if (value != "reject" && value != "saturate")
        throw std::invalid_argument("--input-overflow must be reject or saturate");
      o.config.overflow27 = value == "reject" ? tower::InputOverflow27::Reject
                                            : tower::InputOverflow27::Saturate;
    }
    else if (key == "--stc-order") {
      if (value != "streams" && value != "sequential")
        throw std::invalid_argument("--stc-order must be streams or sequential");
      o.streamOrder = value == "streams";
    } else {
      manualBits = true;
      const auto n = number(value);
      if (n > 63) throw std::invalid_argument("Bit parameters cannot exceed 63");
      const auto bits = static_cast<unsigned>(n);
      if (key == "--trim-bits") {
        if (bits < 1 || bits > 27) throw std::invalid_argument("TB must be in 1..27");
        o.config.inputE.outputBits = o.config.inputH.outputBits = bits + tower::Config::fractionBits;
      }
      else if (key == "--input-msb-e") requestedMsb[0] = bits;
      else if (key == "--input-msb-h") requestedMsb[1] = bits;
      else if (key == "--sum-msb-e") requestedMsb[2] = bits;
      else if (key == "--sum-msb-h") requestedMsb[3] = bits;
      else if (key == "--input-ignore-e") {
        o.config.inputE.ignoredHighBits = bits; requestedIgnore[0] = true;
      }
      else if (key == "--input-ignore-h") {
        o.config.inputH.ignoredHighBits = bits; requestedIgnore[1] = true;
      }
      else if (key == "--input-kept-bits") o.config.inputE.outputBits = o.config.inputH.outputBits = bits;
      else if (key == "--sum-width-e") o.config.sumE.inputBits = bits;
      else if (key == "--sum-width-h") o.config.sumH.inputBits = bits;
      else if (key == "--sum-ignore-e") {
        o.config.sumE.ignoredHighBits = bits; requestedIgnore[2] = true;
      }
      else if (key == "--sum-ignore-h") {
        o.config.sumH.ignoredHighBits = bits; requestedIgnore[3] = true;
      }
      else if (key == "--sum-kept-bits") o.config.sumE.outputBits = o.config.sumH.outputBits = bits;
      else throw std::invalid_argument("Unknown option: " + key);
    }
  }
  if (o.parametersE.empty() != o.parametersH.empty())
    throw std::invalid_argument("Specify both --parameters-e and --parameters-h");
  if (!o.parametersE.empty()) {
    if (manualBits)
      throw std::invalid_argument("Parameter files cannot be combined with manual bit/window options");
    o.profileE = tower::readVFinParametersE(o.parametersE);
    o.profileH = tower::readVFinParametersH(o.parametersH);
    const auto e = o.profileE->config(), h = o.profileH->config();
    o.config.inputE = e.inputE; o.config.sumE = e.sumE;
    o.config.inputH = h.inputH; o.config.sumH = h.sumH;
    if (!explicitOverflow) o.config.overflow27 = tower::InputOverflow27::Saturate;
  }
  tower::BitWindow* windows[]{&o.config.inputE, &o.config.inputH, &o.config.sumE, &o.config.sumH};
  for (unsigned i = 0; i < 4; ++i) if (requestedMsb[i]) {
    if (requestedIgnore[i])
      throw std::invalid_argument("Specify an MSB or ignored-high-bit count for a window, not both");
    if (*requestedMsb[i] >= windows[i]->inputBits)
      throw std::invalid_argument("MSB index must be smaller than the register width");
    windows[i]->ignoredHighBits = windows[i]->inputBits - *requestedMsb[i] - 1;
  }
  o.config.validate();
  if (!o.maximum) throw std::invalid_argument("--max-bx must be positive");
  return o;
}
std::ofstream open(const fs::path& path) {
  std::ofstream out(path);
  if (!out) throw std::runtime_error("Cannot write " + path.string());
  out << std::setprecision(18);
  return out;
}
void relative(std::ostream& out, long double actual, long double reference) {
  if (reference != 0) out << 100 * (actual - reference) / reference;
}
void packedHeader(std::ostream& out, std::size_t count) {
  out << "packet,bx,first_frame";
  for (std::size_t i = 0; i < count; ++i) out << ",ptt_" << i;
  out << '\n';
}
void record(std::ostream& energy, std::ostream& packed,
            std::ostream* inputTrace, std::ostream* towerTrace,
            const tower::EmpInputs& event, char region, const tower::Result& result) {
  const auto& s = result.summary;
  energy << event.packetIndex << ',' << event.bx << ',' << event.firstFrame << ',' << region << ','
    << s.validInputs << ',' << s.inputEnergy << ',' << s.input27Energy << ','
    << s.mappedInputEnergy << ',' << s.mapped27Energy << ',' << s.afterInputWindowEnergy << ','
    << s.afterSumWindowEnergy << ',' << s.outputEnergy << ',' << s.outputEnergy - s.inputEnergy << ',';
  relative(energy, s.outputEnergy, s.inputEnergy);
  energy << ',' << s.outputEnergy - s.mappedInputEnergy << ',';
  relative(energy, s.outputEnergy, s.mappedInputEnergy);
  energy << ',' << s.saturated27 << ',' << s.saturatedInputHigh << ',' << s.saturatedInputRounding
    << ',' << s.saturatedSumHigh << ',' << s.saturatedSumRounding << ',' << s.unmappedInputs
    << ',' << s.nonconservingInputs << ',' << result.outputScale << ','
    << s.afterFractionsEnergy << ',' << s.maximumDecoded << '\n';
  packed << event.packetIndex << ',' << event.bx << ',' << event.firstFrame;
  for (const auto& t : result.towers)
    packed << ',' << std::hex << std::setw(2) << std::setfill('0') << t.packed << std::dec;
  packed << '\n';
  if (inputTrace) for (std::size_t i = 0; i < result.inputs.size(); ++i) {
    const auto& x = result.inputs[i];
    *inputTrace << event.packetIndex << ',' << event.bx << ',' << region << ','
      << i / result.words << ',' << i % result.words << ',' << x.valid << ',' << x.packed << ','
      << x.decoded << ',' << x.clipped27 << ',' << x.trimmed << ',' << x.totalWeight << ','
      << x.saturated27 << ',' << x.inputReduction.highSaturation << ','
      << x.inputReduction.roundingSaturation << ',' << x.integerPart << ','
      << (x.trimmed & 15) << '\n';
  }
  if (towerTrace) for (std::size_t i = 0; i < result.towers.size(); ++i) {
    const auto& t = result.towers[i];
    *towerTrace << event.packetIndex << ',' << event.bx << ',' << region << ',' << i << ','
      << t.idealEnergy << ',' << t.clipped27Energy << ',' << t.trimmedEnergy << ','
      << t.weightedSum << ',' << t.sumReduction.value << ',' << t.packed << ','
      << t.reconstructed << ',' << t.reconstructed * result.outputScale << ','
      << t.sumReduction.highSaturation << ',' << t.sumReduction.roundingSaturation << ','
      << t.fractionEnergy << '\n';
  }
}
struct Totals {
  long double input = 0, mapped = 0, output = 0;
  std::size_t clipped27 = 0, clippedInput = 0, clippedSum = 0;
  void add(const tower::Summary& s) {
    input += s.inputEnergy; mapped += s.mappedInputEnergy; output += s.outputEnergy;
    clipped27 += s.saturated27;
    clippedInput += s.saturatedInputHigh + s.saturatedInputRounding;
    clippedSum += s.saturatedSumHigh + s.saturatedSumRounding;
  }
  void print(char region) const {
    std::cout << "CE-" << region << ": input=" << input << ", mapped=" << mapped
      << ", reconstructed=" << output << ", error vs mapped (%)=";
    if (mapped) relative(std::cout, output, mapped); else std::cout << "undefined (zero reference)";
    std::cout << "; saturated 27/input/sum=" << clipped27 << '/' << clippedInput << '/' << clippedSum << '\n';
  }
};
void metadata(const fs::path& path, const Options& o, const tower::EmpReader& reader, std::size_t count) {
  auto out = open(path);
  out << "{\n  \"input\": " << std::quoted(o.input) << ",\n  \"map_e\": " << std::quoted(o.mapE)
      << ",\n  \"map_h\": " << std::quoted(o.mapH) << ",\n  \"packets\": " << count
      << ",\n  \"first_packet\": " << o.first << ",\n  \"link_pairs\": " << reader.pairs()
      << ",\n  \"stc_order\": \"" << (o.streamOrder ? "streams" : "sequential") << "\",\n"
      << "  \"trace\": " << (o.trace ? "true" : "false") << ",\n"
      << "  \"energy_unit\": \"decoded input integer units; not calibrated GeV\",\n"
      << "  \"decoder\": \"Utilities.cpp midpoint 5E3M/5E4M\",\n"
      << "  \"algorithm\": \"vfin_multiply_then_shift\",\n"
      << "  \"fraction_rule\": \"contribution = (T*k)>>4\",\n"
      << "  \"input_overflow\": \""
      << (o.config.overflow27 == tower::InputOverflow27::Reject ? "reject" : "saturate") << "\",\n"
      << "  \"configuration_source\": \"" << (o.profileE ? "parameter_files" : "manual_or_legacy_defaults") << "\",\n"
      << "  \"output_scale_e\": " << std::ldexp(1.0L, o.config.inputE.shift() + o.config.sumE.shift()) << ",\n"
      << "  \"output_scale_h\": " << std::ldexp(1.0L, o.config.inputH.shift() + o.config.sumH.shift()) << ",\n"
      << "  \"parameters_e\": ";
  if (o.profileE) out << std::quoted(o.parametersE); else out << "null";
  out << ",\n  \"parameters_h\": ";
  if (o.profileH) out << std::quoted(o.parametersH); else out << "null";
  out << ",\n  \"completed\": true,\n  \"windows\": {\n";
  const tower::BitWindow windows[]{o.config.inputE, o.config.inputH, o.config.sumE, o.config.sumH};
  const char* names[]{"input_e", "input_h", "sum_e", "sum_h"};
  for (unsigned i = 0; i < 4; ++i) {
    out << "    \"" << names[i] << "\": {\"input_bits\": " << windows[i].inputBits
      << ", \"output_bits\": " << windows[i].outputBits << ", \"ignored_high_bits\": "
      << windows[i].ignoredHighBits << ", \"msb\": "
      << windows[i].inputBits - windows[i].ignoredHighBits - 1
      << ", \"discarded_low_bits\": " << windows[i].shift();
    if (i < 2) out << ", \"target_bits_tb\": " << windows[i].outputBits - tower::Config::fractionBits
      << ", \"extended_register_bits\": " << windows[i].outputBits + tower::Config::fractionBits
      << ", \"fraction_bits\": 4, \"fraction_shift_after_multiplication\": 4";
    out << "}" << (i < 3 ? "," : "") << '\n';
  }
  out << "  }\n}\n";
  out.flush();
  if (!out) throw std::runtime_error("Failed writing run metadata");
}
}

int main(int argc, char** argv) {
  if (argc == 2 && std::string(argv[1]) == "--help") { usage(); return 0; }
  try {
    const auto options = parse(argc, argv);
    tower::EmpReader reader(options.input, options.streamOrder);
    TowerSums sums;
    const auto eDimensions = sums.getParametersFromVhFile(options.mapE);
    const auto hDimensions = sums.getParametersFromVhFile(options.mapH);
    if (eDimensions.first != static_cast<int>(reader.pairs() * 2) ||
        hDimensions.first != static_cast<int>(reader.pairs() * 6))
      throw std::invalid_argument("PRR mapping dimensions must be 2 E inputs and 6 H slots per link pair");
    if (options.profileE && (options.profileE->inputs != static_cast<std::size_t>(eDimensions.first) ||
                            options.profileE->outputs != static_cast<std::size_t>(eDimensions.second)))
      throw std::invalid_argument("CE-E parameter dimensions do not match the mapping and EMP input");
    if (options.profileH && (options.profileH->inputChannels() != static_cast<std::size_t>(hDimensions.first) ||
                            options.profileH->outputs != static_cast<std::size_t>(hDimensions.second)))
      throw std::invalid_argument("CE-H parameter dimensions do not match the mapping and EMP input");
    const auto eMap = sums.vhArchInputToArray_CE_E(options.mapE, eDimensions.second, eDimensions.first);
    const auto hMap = sums.vhArchInputToArray_CE_H(options.mapH, hDimensions.second, hDimensions.first, "oneSize");
    if (options.first >= reader.packets()) throw std::invalid_argument("--first-bx is outside the EMP file");
    const auto count = std::min(options.maximum, reader.packets() - options.first);
    const fs::path output = options.output;
    fs::create_directories(output);
    // Remove stale success metadata before a run which might fail part-way.
    fs::remove(output / "run.json");
    if (!options.trace) {
      fs::remove(output / "input_trace.csv");
      fs::remove(output / "tower_trace.csv");
    }
    auto energy = open(output / "energy.csv");
    energy << "packet,bx,first_frame,region,valid_inputs,input_energy,input_after_27_energy,"
      "mapped_input_energy,mapped_after_27_energy,after_input_window_energy,after_sum_window_energy,"
      "output_energy,delta_from_input,relative_to_input_percent,delta_from_mapped,relative_to_mapped_percent,"
      "saturated_27,saturated_input_high,saturated_input_rounding,saturated_sum_high,saturated_sum_rounding,"
      "unmapped_inputs,nonconserving_inputs,output_scale,after_fractions_energy,max_decoded_input\n";
    auto packedE = open(output / "ptt_E.csv"), packedH = open(output / "ptt_H.csv");
    packedHeader(packedE, eMap.size()); packedHeader(packedH, hMap.size());
    std::ofstream inputTrace, towerTrace;
    if (options.trace) {
      inputTrace = open(output / "input_trace.csv"); towerTrace = open(output / "tower_trace.csv");
      inputTrace << "packet,bx,region,input_channel,word,valid,packed,decoded,clipped_27,trimmed,total_weight,"
        "saturated_27,saturated_input_high,saturated_input_rounding,trimmed_integer_part,trimmed_fraction_low4\n";
      towerTrace << "packet,bx,region,tower,ideal_energy,after_27_energy,after_input_window_energy,weighted_sum,"
        "reduced_sum,packed_4e4m,reconstructed_integer,output_energy,saturated_sum_high,saturated_sum_rounding,"
        "after_fractions_energy\n";
    }
    Totals totalsE, totalsH;
    for (std::size_t i = options.first; i < options.first + count; ++i) {
      const auto event = reader.packet(i);
      const auto e = sums.emulateCE_E(event.moduleSums, eMap, options.config);
      const auto h = sums.emulateCE_H(event.stcs, hMap, options.config, event.validStcs);
      record(energy, packedE, options.trace ? &inputTrace : nullptr,
             options.trace ? &towerTrace : nullptr, event, 'E', e);
      record(energy, packedH, options.trace ? &inputTrace : nullptr,
             options.trace ? &towerTrace : nullptr, event, 'H', h);
      totalsE.add(e.summary); totalsH.add(h.summary);
    }
    energy.flush(); packedE.flush(); packedH.flush();
    if (options.trace) { inputTrace.flush(); towerTrace.flush(); }
    if (!energy || !packedE || !packedH || (options.trace && (!inputTrace || !towerTrace)))
      throw std::runtime_error("Failed writing output; check available disk quota");
    metadata(output / "run.json", options, reader, count);
    std::cout << std::setprecision(12) << "Processed " << count << " EMP packets; " << reader.pairs()
      << " link pairs; " << eMap.size() << " E and " << hMap.size() << " H towers per packet\n";
    totalsE.print('E'); totalsH.print('H');
    std::cout << "Results: " << output << '\n';
    return 0;
  } catch (const std::invalid_argument& error) {
    std::cerr << "Configuration error: " << error.what() << '\n'; return 2;
  } catch (const std::exception& error) {
    std::cerr << "EMP tower emulation failed: " << error.what() << '\n'; return 1;
  }
}
