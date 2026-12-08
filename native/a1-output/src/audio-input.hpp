#pragma once
#include "common.hpp"
#include <memory>
#include <vector>

namespace a1 {
constexpr int maxAudioSamples = 4096;
struct AudioBlock {
    Tick time{}; int rate{}, count{};
    std::array<float, maxAudioSamples * 2> samples{}; // planar, right starts at count
};
struct AudioDevice { std::string id, label, flow; };
struct Config;

class AudioInput {
public:
    virtual ~AudioInput() = default;
    virtual void pump() = 0;
    Ring<AudioBlock, 1024> queue;
    std::atomic<uint64_t> callbacks{0}, overflows{0}, invalidBlocks{0}, restarts{0};
    std::atomic<int> sampleRate{0}, blockSize{0};
    std::atomic<Tick> lastCallback{0};
};

std::unique_ptr<AudioInput> openAudio(const Config& config);
std::vector<AudioDevice> audioDevices();
} // namespace a1
