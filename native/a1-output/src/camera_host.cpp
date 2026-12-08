#include "camera_shared.hpp"
#include "config.hpp"
#include "desktop.hpp"
#include <iostream>
#include <mmsystem.h>

namespace {
using namespace a1;
constexpr wchar_t stopName[] = L"Local\\CHZZK.BufferedCamera.Stop";
struct Handle {
    HANDLE value;
    ~Handle() { if (value) CloseHandle(value); }
};
struct TimerResolution {
    TimerResolution() { timeBeginPeriod(1); }
    ~TimerResolution() { timeEndPeriod(1); }
};

void writeStatus(const std::string& json) {
    const fs::path status = L"logs/camera/status.json";
    auto temporary = status;
    temporary += L".tmp";
    { std::ofstream stream(temporary); stream << json; }
    MoveFileExW(temporary.c_str(), status.c_str(), MOVEFILE_REPLACE_EXISTING);
}
}

int main(int argc, char** argv) {
    using namespace a1;
    if (argc == 2 && std::string_view(argv[1]) == "--stop") {
        Handle stop{OpenEventW(EVENT_MODIFY_STATE, FALSE, stopName)};
        return stop.value && SetEvent(stop.value) ? 0 : 1;
    }
    Handle stop{CreateEventW(nullptr, TRUE, FALSE, stopName)};
    if (!stop.value || GetLastError() == ERROR_ALREADY_EXISTS) return 1;
    try {
        fs::create_directories(L"logs/camera");
        writeStatus(R"({"running":true,"healthy":false})");
        const auto settings = config(L"camera-capture.ini", true);
        if (size_t(settings.monitor) >= displayDevices().size())
            throw std::runtime_error("Selected monitor is no longer available");
        TimerResolution timer;
        CameraFrames output(true);
        Desktop desktop(settings.width, settings.height, settings.fps, settings.monitor, settings.bufferMs);
        const Tick start = qpc();
        const Tick delay = settings.bufferMs * ms;
        Tick nextReport = start;
        int64_t frameIndex = 0;
        uint64_t frames = 0;
        while (WaitForSingleObject(stop.value, 1) == WAIT_TIMEOUT) {
            const Tick now = qpc();
            if (const Tick due = frameTime(start, frameIndex, settings.fps) + delay; now >= due) {
                if (auto frame = desktop.at(due - delay)) {
                    if (output.publish(frame->pixels, settings.width, settings.height, settings.fps, frame->time, now))
                        ++frames;
                }
                ++frameIndex;
                if (now - due > 100 * ms) frameIndex = (now - start - delay) * settings.fps / second + 1;
            }
            if (now >= nextReport) {
                const bool healthy = frames > 0 && desktop.error().empty();
                writeStatus(std::string("{\"running\":true,\"healthy\":") + (healthy ? "true" : "false") +
                    ",\"video_sent\":" + std::to_string(frames) + "}");
                nextReport = now + second / 2;
            }
            if (!frames && now - start > 5 * second)
                throw std::runtime_error(desktop.error().empty() ? "No video frames received" : desktop.error());
        }
        writeStatus(R"({"running":false,"healthy":false})");
    } catch (const std::exception& error) {
        writeStatus(R"({"running":false,"healthy":false})");
        std::cerr << error.what() << '\n';
        return 1;
    }
}
