// CE-E / CE-H binary input + vFin parameters -> shared tower arithmetic.
#include "TowerSums.h"
#include "TowerVFin.h"
#include <array>

namespace fs = std::filesystem;
namespace {
struct Options {
  fs::path data = "tests/data/tower_vfin", input, parameters, mapping;
  fs::path output;
  char region = 'E';
  bool trace = false;
};
void usage() {
  std::cout << "Usage: ./EmulTowerVFinTest.exe [options]\n"
    "  --region E|H             Detector section (default: E)\n"
    "  --data-dir DIRECTORY     Input, parameters and mapping files\n"
    "                           (default: tests/data/tower_vfin)\n"
    "  --input FILE             Override the binary input vector\n"
    "  --parameters FILE        Override parameters_3_E/H_vFin.vh\n"
    "  --map FILE               Override the CE-E / CE-H .vh mapping\n"
    "  --trace                  Also write per-input and per-pTT diagnostics\n"
    "  --output DIRECTORY       Results (default: output/TowerSumsVFin_CPP[_H])\n"
    "Exit status: 0 success, 1 I/O/runtime failure, 2 invalid input/configuration.\n";
}
Options parse(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const std::string key = argv[i];
    if (key == "--trace") { o.trace = true; continue; }
    if (i + 1 == argc) throw std::invalid_argument("Missing value for " + key);
    const std::string value = argv[++i];
    if (key == "--region") {
      if (value != "E" && value != "H") throw std::invalid_argument("--region must be E or H");
      o.region = value[0];
    }
    else if (key == "--data-dir") o.data = value;
    else if (key == "--input") o.input = value;
    else if (key == "--parameters") o.parameters = value;
    else if (key == "--map") o.mapping = value;
    else if (key == "--output") o.output = value;
    else throw std::invalid_argument("Unknown option: " + key);
  }
  const std::string region(1, o.region);
  if (o.input.empty()) o.input = o.data / (o.region == 'H' ? "inputs_H_PRR_fullTest_max27b.txt"
                                                                       : "inputs_E_PRR_fullTest_max27b_9b_5e3m.txt");
  if (o.parameters.empty()) o.parameters = o.data / ("parameters_3_" + region + "_vFin.vh");
  if (o.mapping.empty()) o.mapping = o.data / ("CE_" + region + "_dummy_20x30_241217.vh");
  if (o.output.empty()) o.output = o.region == 'H' ? "output/TowerSumsVFin_CPP_H" : "output/TowerSumsVFin_CPP";
  const auto output = fs::weakly_canonical(o.output);
  if (output == fs::weakly_canonical(o.data))
    throw std::invalid_argument("Output directory must differ from the input directory");
  for (const auto& source : {o.input, o.parameters, o.mapping})
    if (output == fs::weakly_canonical(source.parent_path()))
      throw std::invalid_argument("Output directory must differ from the source file directory");
  return o;
}
std::ofstream open(const fs::path& path) {
  std::ofstream out(path);
  if (!out) throw std::runtime_error("Cannot write " + path.string());
  out << std::setprecision(18);
  return out;
}
void finish(std::ofstream& out) {
  out.flush();
  if (!out) throw std::runtime_error("Failed writing results; check available disk quota");
}
}

int main(int argc, char** argv) {
  if (argc == 2 && std::string(argv[1]) == "--help") { usage(); return 0; }
  try {
    const auto o = parse(argc, argv);
    fs::create_directories(o.output);
    fs::remove(o.output / "run.json");
    if (!o.trace) {
      fs::remove(o.output / "input_trace.csv");
      fs::remove(o.output / "tower_trace.csv");
    }
    tower::Config config;
    std::size_t channels, outputCount, declaredStreams;
    unsigned trimBits, inputIgnore, outputIgnore;
    if (o.region == 'H') {
      const auto p = tower::readVFinParametersH(o.parameters.string());
      config = p.config(); channels = p.inputChannels(); outputCount = p.outputs;
      declaredStreams = p.doubleStreams; trimBits = p.trimBits;
      inputIgnore = p.inputIgnore; outputIgnore = p.outputIgnore;
    } else {
      const auto p = tower::readVFinParametersE(o.parameters.string());
      config = p.config(); channels = p.inputs; outputCount = p.outputs;
      declaredStreams = p.inputs; trimBits = p.trimBits;
      inputIgnore = p.inputIgnore; outputIgnore = p.outputIgnore;
    }
    const auto& inputWindow = o.region == 'H' ? config.inputH : config.inputE;
    const auto& sumWindow = o.region == 'H' ? config.sumH : config.sumE;
    TowerSums sums;
    const auto dimensions = sums.getParametersFromVhFile(o.mapping.string());
    if (dimensions.first != static_cast<int>(channels) || dimensions.second != static_cast<int>(outputCount))
      throw std::invalid_argument("Mapping dimensions differ from the vFin parameter file");
    tower::Result result;
    if (o.region == 'H') {
      const auto input = tower::readVFinInputsH(o.input.string(), channels);
      const auto mapping = sums.vhArchInputToArray_CE_H(o.mapping.string(), dimensions.second, dimensions.first, "oneSize");
      result = sums.emulateCE_H(input, mapping, config);
    } else {
      const auto input = tower::readVFinInputsE(o.input.string(), channels);
      const auto mapping = sums.vhArchInputToArray_CE_E(o.mapping.string(), dimensions.second, dimensions.first);
      result = sums.emulateCE_E(input, mapping, config);
    }
    const std::string prefix = std::string("rezultati_") + o.region + "_cpp";
    const std::array<std::string, 4> names{prefix + "_integer.txt", prefix + "_integer_bin.txt",
                                         prefix + ".txt", prefix + "_4e4m.txt"};
    std::array<std::ofstream, 4> outputs;
    for (unsigned i = 0; i < names.size(); ++i) outputs[i] = open(o.output / names[i]);
    std::ofstream trace, inputs;
    if (o.trace) {
      trace = open(o.output / "tower_trace.csv");
      trace << "packet,bx,region,tower,ideal_energy,after_27_energy,after_input_window_energy,weighted_sum,"
      "reduced_sum,packed_4e4m,reconstructed_integer,output_energy,saturated_sum_high,saturated_sum_rounding,"
      "after_fractions_energy\n";
      inputs = open(o.output / "input_trace.csv");
      inputs << "input," << (o.region == 'H' ? "packed_5e4m" : "packed_5e3m")
        << ",decoded,clipped_27,trimmed,trimmed_integer_part,trimmed_fraction_low4,"
        "saturated_27,saturated_input_high,saturated_input_rounding,total_weight,input_channel,word\n";
    }
    if (o.trace) for (std::size_t i = 0; i < result.inputs.size(); ++i) {
      const auto& x = result.inputs[i];
      inputs << i << ',' << x.packed << ',' << x.decoded << ',' << x.clipped27 << ',' << x.trimmed << ','
        << x.integerPart << ',' << (x.trimmed & 15) << ',' << x.saturated27 << ','
        << x.inputReduction.highSaturation << ',' << x.inputReduction.roundingSaturation << ',' << x.totalWeight
        << ',' << i / result.words << ',' << i % result.words << '\n';
    }
    for (std::size_t i = 0; i < result.towers.size(); ++i) {
      const auto& t = result.towers[i];
      const auto value = t.sumReduction.value;
      const std::string bits = std::bitset<8>(t.packed).to_string();
      outputs[0] << value << '\n'; outputs[1] << std::bitset<19>(value) << '\n';
      outputs[2] << t.packed << '\n'; outputs[3] << bits.substr(0, 4) << '_' << bits.substr(4) << '\n';
      if (o.trace) trace << "0,0," << o.region << ',' << i << ',' << t.idealEnergy << ',' << t.clipped27Energy << ',' << t.trimmedEnergy << ','
        << t.weightedSum << ',' << value << ',' << t.packed << ',' << t.reconstructed << ','
        << t.reconstructed * result.outputScale << ','
        << t.sumReduction.highSaturation << ',' << t.sumReduction.roundingSaturation << ',' << t.fractionEnergy << '\n';
    }
    for (auto& out : outputs) finish(out);
    if (o.trace) { finish(trace); finish(inputs); }
    const auto& s = result.summary;
    auto metadata = open(o.output / "run.json");
    metadata << "{\n  \"completed\": true,\n  \"algorithm\": \"vfin_multiply_then_shift\",\n"
      << "  \"fraction_rule\": \"contribution = (T*k)>>4\",\n"
      << "  \"region\": \"" << o.region << "\",\n"
      << "  \"parameters\": " << std::quoted(o.parameters.string()) << ",\n"
      << "  \"input\": " << std::quoted(o.input.string()) << ",\n"
      << "  \"mapping\": " << std::quoted(o.mapping.string()) << ",\n"
      << "  \"declared_double_streams\": " << declaredStreams << ",\n  \"input_channels\": " << channels
      << ",\n  \"words_per_channel\": " << result.words << ",\n  \"input_count\": " << result.inputs.size()
      << ",\n  \"tower_count\": " << result.towers.size()
      << ",\n  \"trim_bits_tb\": " << trimBits << ",\n  \"input_window_bits\": " << inputWindow.outputBits
      << ",\n  \"input_ignore_msb\": " << inputIgnore << ",\n  \"input_window_shift\": " << inputWindow.shift()
      << ",\n  \"sum_register_bits\": " << sumWindow.inputBits << ",\n  \"output_ignore_msb\": " << outputIgnore
      << ",\n  \"sum_window_shift\": " << sumWindow.shift() << ",\n  \"output_scale\": " << result.outputScale
      << ",\n  \"input_overflow\": \"saturate\",\n  \"energy_unit\": \"decoded input integer units; not calibrated GeV\",\n"
      << "  \"input_energy\": " << s.inputEnergy << ",\n  \"mapped_input_energy\": " << s.mappedInputEnergy
      << ",\n  \"after_27_energy\": " << s.mapped27Energy << ",\n  \"after_input_window_energy\": " << s.afterInputWindowEnergy
      << ",\n  \"after_fractions_energy\": " << s.afterFractionsEnergy
      << ",\n  \"after_sum_window_energy\": " << s.afterSumWindowEnergy
      << ",\n  \"output_energy\": " << s.outputEnergy
      << ",\n  \"unmapped_inputs\": " << s.unmappedInputs
      << ",\n  \"saturated_27\": " << s.saturated27
      << ",\n  \"saturated_input_high\": " << s.saturatedInputHigh
      << ",\n  \"saturated_input_rounding\": " << s.saturatedInputRounding
      << ",\n  \"saturated_sum_high\": " << s.saturatedSumHigh
      << ",\n  \"saturated_sum_rounding\": " << s.saturatedSumRounding << "\n}\n";
    finish(metadata);
    std::cout << std::setprecision(12) << "CE-" << o.region << " vFin: " << result.inputs.size()
      << " input words (" << channels << " channels x " << result.words << ") -> " << result.towers.size()
      << " pTTs; input window " << inputWindow.outputBits << " bits; sum register " << sumWindow.inputBits
      << " bits; output scale " << result.outputScale << '\n';
    std::cout << "Saturated 27/input/sum=" << s.saturated27 << '/'
      << s.saturatedInputHigh + s.saturatedInputRounding << '/' << s.saturatedSumHigh + s.saturatedSumRounding
      << "\nResults: " << o.output << '\n';
    return 0;
  } catch (const std::invalid_argument& error) {
    std::cerr << "Configuration error: " << error.what() << '\n'; return 2;
  } catch (const std::exception& error) {
    std::cerr << "vFin tower emulation failed: " << error.what() << '\n'; return 1;
  }
}
