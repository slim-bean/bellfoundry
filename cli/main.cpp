#include "bellfoundry/patch.hpp"
#include "output.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace bellfoundry;
using Options = std::map<std::string, std::string>;
using Error = std::runtime_error;

const char usage[] = R"(Bellfoundry · physical bell synthesizer
  bellfoundry render FILE.wav [options]     48 kHz, signed 16-bit stereo
  bellfoundry play [--device ALSA] [options]
  bellfoundry inspect [options]             geometry and modal doublets

  --profile minster|carillon|temple     start with a factory casting
  --patch FILE.bell                     load a lab recipe; CLI options win
  --pitch HZ          45..1200          --alloy bronze|brass|steel
  --decay FACTOR      0.2..2.5          --split FACTOR     0..4
  --modes COUNT       even, 2..2048     limit resonators, original pairs first
  --damping FACTOR    0.25..4           high-frequency loss (default 1)
  --family all|original|rim|axial|shell|local   solo a family within the cap
  --seed INTEGER      0..4294967295     --space dry|tower|cathedral
  --mallet iron|steel|wood|felt          --velocity M/S     0.1..5
  --height FRACTION   0.2..1            --angle DEGREES    -180..180
  --seconds LENGTH    0.1..600 (default 20)
  --hit SEC[:M/S[:HEIGHT[:ANGLE]]]     repeatable; replaces initial strike at 0
)";

constexpr const char* profiles[] = {"minster", "carillon", "temple"};
constexpr const char* alloys[] = {"bronze", "brass", "steel"};
constexpr const char* mallets[] = {"iron", "steel", "wood", "felt"};
constexpr const char* spaces[] = {"dry", "tower", "cathedral"};
constexpr const char* families[] = {"all", "original", "rim", "axial", "shell", "local"};

std::string trim(const std::string& text) {
    auto start = text.find_first_not_of(" \t\r\n");
    return start == std::string::npos ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

Options readPatch(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw Error("Cannot read recipe: " + path);
    Options opts;
    std::string line;
    bool legacy = false;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line == "# Bellfoundry 1") legacy = true;
        if (line.empty() || line[0] == '#') continue;
        const auto pos = line.find('=');
        if (pos == std::string::npos || !opts.emplace(trim(line.substr(0, pos)), trim(line.substr(pos + 1))).second)
            throw Error("Expected unique key=value in " + path + ": " + line);
    }
    if (input.bad()) throw Error("Error reading " + path);
    // The old lab saved a cap of 64 for Temple even though only 48 existed.
    if (legacy && opts.count("profile") && opts.at("profile") == "temple" &&
        opts.count("modes") && opts.at("modes") == "64") opts["modes"] = "48";
    return opts;
}

double number(const std::string& key, const std::string& value, double min, double max) {
    char* end = nullptr;
    const auto x = std::strtod(value.c_str(), &end);
    if (value.empty() || end != value.c_str() + value.size() || !(x >= min && x <= max))
        throw Error("Invalid " + key + ": " + value);
    return x;
}

template<std::size_t N>
unsigned choice(const std::string& key, const std::string& value, const char* const (&names)[N]) {
    for (unsigned i = 0; i < N; ++i) if (names[i] == value) return i;
    throw Error("Unknown " + key + ": " + value);
}

Patch patchFrom(const Options& opts) {
    const auto profile = opts.find("profile");
    Patch p = presets[profile == opts.end() ? 0 : choice("profile", profile->second, profiles)];
    auto& d = p.design;
    auto& s = p.strike;
    for (const auto& [k, v] : opts) {
        if (k == "profile") continue;
        if (k == "alloy") d.alloy = Alloy(choice(k, v, alloys));
        else if (k == "pitch") d.pitch = number(k, v, 45, 1200);
        else if (k == "decay") d.decay = number(k, v, .2, 2.5);
        else if (k == "split") d.split = number(k, v, 0, 4);
        else if (k == "damping") d.damping = number(k, v, .25, 4);
        else if (k == "family") p.family = Family(choice(k, v, families));
        else if (k == "modes") {
            const double modes = number(k, v, 2, Bell::maxModes);
            if (std::fmod(modes, 2) != 0) throw Error("Expected an even number of modes");
            d.modes = static_cast<unsigned>(modes);
        } else if (k == "seed") {
            const double seed = number(k, v, 0, 4294967295.0);
            if (std::floor(seed) != seed) throw Error("Expected integer seed");
            d.seed = static_cast<std::uint32_t>(seed);
        } else if (k == "mallet") s.mallet = Mallet(choice(k, v, mallets));
        else if (k == "velocity") s.velocity = number(k, v, .1, 5);
        else if (k == "height") s.height = number(k, v, .2, 1);
        else if (k == "angle") s.angle = number(k, v, -180, 180);
        else if (k == "space") p.space = Space(choice(k, v, spaces));
        else throw Error("Unknown setting: " + k);
    }
    if (!opts.count("modes") && p.family > Family::Original) d.modes = Bell::maxModes;
    return p;
}

struct Event { std::size_t frame; Strike strike; };

Event eventFrom(const std::string& hit, Strike strike, std::size_t frames) {
    std::size_t start = 0, frame = 0;
    for (int i = 0;; ++i) {
        const auto end = hit.find(':', start);
        const auto value = hit.substr(start, end - start);
        switch (i) {
            case 0: frame = static_cast<std::size_t>(std::round(number("time", value, 0, 600) * output::rate)); break;
            case 1: strike.velocity = number("velocity", value, .1, 5); break;
            case 2: strike.height = number("height", value, .2, 1); break;
            case 3: strike.angle = number("angle", value, -180, 180); break;
            default: throw Error("Too many fields in --hit " + hit);
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (frame >= frames) throw Error("Strike falls outside requested duration: " + hit);
    return {frame, strike};
}

void inspect(const Bell& bell, Family family, std::size_t selected) {
    const auto g = bell.geometry();
    std::cout << std::fixed << std::setprecision(3) << "Estimated diameter: " << g.diameter << " m, mass: "
              << std::setprecision(1) << g.mass << " kg\n" << selected << " modes\n"
              << "  Order      Low Hz     High Hz    Beat Hz    T60 A (s)    T60 B (s)    Family\n";
    for (std::size_t i = 0; i < bell.modeCount(); i += 2) {
        const auto& a = bell.mode(i);
        if (family != Family::All && family != a.family) continue;
        const auto& b = bell.mode(i + 1);
        std::cout << std::setw(7) << a.order << std::setprecision(3) << std::setw(12) << a.hz
                  << std::setw(12) << b.hz << std::setw(11) << b.hz - a.hz << std::setprecision(2)
                  << std::setw(13) << a.t60 << std::setw(13) << b.t60 << "    "
                  << families[static_cast<unsigned>(a.family)] << '\n';
    }
}

template<class Output>
void perform(Instrument& synth, const std::vector<Event>& events, std::size_t frames, Output& out) {
    std::array<float, 1024> samples;
    std::array<std::int16_t, 1024> pcm;
    auto hit = events.begin();
    for (std::size_t i = 0; i < frames;) {
        while (hit != events.end() && hit->frame == i) {
            if (!synth.strike(hit->strike)) throw Error("Too many simultaneous contacts");
            ++hit;
        }
        const auto end = hit == events.end() ? frames : hit->frame;
        const auto n = std::min(samples.size() / 2, end - i);
        synth.render(samples.data(), n);
        for (std::size_t j = 0; j < n; ++j) {
            const double fade = std::min(1., (frames - 1 - i - j) / (.05 * output::rate));
            for (auto k : {j * 2, j * 2 + 1})
                pcm[k] = static_cast<std::int16_t>(std::lround(32767 * fade * samples[k]));
        }
        out.write(pcm.data(), n);
        i += n;
    }
    out.finish();
}

int run(int argc, char** argv) {
    if (argc < 2 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
        std::cout << usage;
        return 0;
    }
    const std::string command = argv[1];
    if (command != "render" && command != "play" && command != "inspect") throw Error("Unknown command: " + command);
    if (command == "render" && (argc < 3 || std::string(argv[2]).find("--") == 0)) throw Error("Expected output filename");
    Options defaults, overrides;
    std::string device = "default";
    std::vector<std::string> hits;
    double seconds = 20;
    for (int i = command == "render" ? 3 : 2; i < argc; i += 2) {
        const std::string arg = argv[i];
        if (arg.find("--") != 0 || i + 1 == argc) throw Error("Expected --option value, got " + arg);
        const std::string value = argv[i + 1];
        if (arg == "--patch") defaults = readPatch(value);
        else if (arg == "--device" && command == "play") device = value;
        else if (arg == "--seconds" && command != "inspect") seconds = number("seconds", value, .1, 600);
        else if (arg == "--hit" && command != "inspect") hits.push_back(value);
        else overrides[arg.substr(2)] = value;
    }
    overrides.insert(defaults.begin(), defaults.end());
    const auto p = patchFrom(overrides);
    auto synth = std::make_unique<Instrument>();
    if (!synth->cast(p.design, p.space, output::rate)) throw Error("Invalid casting");
    const auto& bell = synth->bell();
    std::size_t selected = 0;
    for (std::size_t i = 0; i < bell.modeCount(); ++i)
        if (p.family == Family::All || p.family == bell.mode(i).family) ++selected;
    if (!selected) throw Error("No modes in this family at the selected pitch and cap");
    if (command == "inspect") { inspect(bell, p.family, selected); return 0; }
    synth->listen(p.design.modes, p.family);
    const auto frames = static_cast<std::size_t>(std::round(seconds * output::rate));
    std::vector<Event> events;
    if (hits.empty()) hits.push_back("0");
    for (const auto& h : hits) events.push_back(eventFrom(h, p.strike, frames));
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b){ return a.frame < b.frame; });
    if (command == "render") {
        output::Wave wav(argv[2], frames);
        perform(*synth, events, frames, wav);
    } else {
        output::Playback pcm(device);
        perform(*synth, events, frames, pcm);
    }
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try { return run(argc, argv); }
    catch (const std::exception& e) { std::cerr << "bellfoundry: " << e.what() << '\n'; return 1; }
}
