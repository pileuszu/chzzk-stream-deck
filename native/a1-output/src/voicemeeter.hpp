#pragma once
#include "audio-input.hpp"
#include "VoicemeeterRemote.h"
#include <array>
#include <atomic>
#include <memory>

namespace a1 {
class Voicemeeter final : public AudioInput {
    Library dll_;
    T_VBVMR_Logout logout_{};
    T_VBVMR_AudioCallbackStop stop_{};
    T_VBVMR_AudioCallbackUnregister unregister_{};
    bool logged_ = false, registered_ = false;
    int busBase_ = 22;
    SampleClock clock_;
    std::atomic<bool> restartNeeded{false};
    static long __stdcall callback(void*, long, void*, long) noexcept;
public:
    explicit Voicemeeter(const std::filesystem::path& path);
    ~Voicemeeter() override;
    void pump() override;
private:
    T_VBVMR_AudioCallbackStart start_{};
};
} // namespace a1
