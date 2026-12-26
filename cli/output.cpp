#include "output.hpp"

#include <stdexcept>
#ifdef HAVE_ALSA
#include <alsa/asoundlib.h>
#endif

namespace output {
namespace {
void little(std::ostream& stream, std::uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) stream.put(static_cast<char>((value >> (8 * i)) & 255));
}
} // namespace

Wave::Wave(const std::string& path, std::size_t frames) : file_(path, std::ios::binary) {
    if (!file_) throw std::runtime_error("Cannot open output: " + path);
    file_.exceptions(std::ios::badbit | std::ios::failbit);
    const auto bytes = static_cast<std::uint32_t>(frames * 4);
    file_ << "RIFF";
    little(file_, 36 + bytes, 4);
    file_ << "WAVEfmt ";
    little(file_, 16, 4);
    little(file_, 1, 2);
    little(file_, 2, 2);
    little(file_, rate, 4);
    little(file_, rate * 4, 4);
    little(file_, 4, 2);
    little(file_, 16, 2);
    file_ << "data";
    little(file_, bytes, 4);
}

void Wave::write(const std::int16_t* stereo, std::size_t frames) {
    for (std::size_t i = 0; i < 2 * frames; ++i) little(file_, static_cast<std::uint16_t>(stereo[i]), 2);
}
void Wave::finish() { file_.close(); }

#ifdef HAVE_ALSA
struct Playback::Handle {
    snd_pcm_t* pcm = nullptr;
    ~Handle() { if (pcm) snd_pcm_close(pcm); }
};

static void check(int status) {
    if (status < 0) throw std::runtime_error(std::string("ALSA: ") + snd_strerror(status));
}
Playback::Playback(const std::string& device) : handle_(std::make_unique<Handle>()) {
    check(snd_pcm_open(&handle_->pcm, device.c_str(), SND_PCM_STREAM_PLAYBACK, 0));
    check(snd_pcm_set_params(handle_->pcm, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, rate, 1, 60000));
}
Playback::~Playback() = default;
void Playback::write(const std::int16_t* stereo, std::size_t frames) {
    while (frames) {
        const auto written = snd_pcm_writei(handle_->pcm, stereo, frames);
        if (written < 0) { check(snd_pcm_recover(handle_->pcm, static_cast<int>(written), 1)); continue; }
        if (!written) throw std::runtime_error("ALSA: no progress");
        stereo += 2 * written;
        frames -= static_cast<std::size_t>(written);
    }
}
void Playback::finish() { check(snd_pcm_drain(handle_->pcm)); }
#else
struct Playback::Handle {};
Playback::Playback(const std::string&) {
    throw std::runtime_error("Built without ALSA. Install libasound2-dev and reconfigure, or use render.");
}
Playback::~Playback() = default;
void Playback::write(const std::int16_t*, std::size_t) {}
void Playback::finish() {}
#endif
} // namespace output
