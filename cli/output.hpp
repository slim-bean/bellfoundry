#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>

namespace output {
constexpr int rate = 48000;

class Wave {
    std::ofstream file_;
    std::ostream& stream_;
public:
    Wave(const std::string& path, std::size_t frames);
    void write(const std::int16_t* stereo, std::size_t frames);
    void finish();
};

class Playback {
    struct Handle;
    std::unique_ptr<Handle> handle_;
public:
    explicit Playback(const std::string& device);
    Playback(const Playback&) = delete;
    Playback& operator=(const Playback&) = delete;
    ~Playback();
    void write(const std::int16_t* stereo, std::size_t frames);
    void finish();
};
} // namespace output
