#pragma once
#include "desktop.hpp"
#include "audio-input.hpp"
#include "config.hpp"

namespace a1 {
// Shared by NDI and the OBS source: output adapters receive the same stereo samples,
// video frames, holdback, and monotonic content timestamps. No network code here.
class AlignedCapture {
    Tick started_, epoch_, delay_, offset_;
    int fps_;
    int64_t videoIndex_ = 0;
    bool audioStarted_ = false;
    bool videoEnabled_;
    Tick lastContent_ = 0;
public:
    std::unique_ptr<AudioInput> audio;
    Desktop desktop;
    uint64_t videoSent = 0, audioSent = 0, lateVideo = 0, lateAudio = 0, repeats = 0;
    float peak = 0;

    explicit AlignedCapture(const Config& config)
        : started_(qpc()), epoch_(started_), delay_(config.bufferMs * ms),
          offset_(Tick(std::llround(config.audioOffsetMs * ms))), fps_(config.fps), videoEnabled_(config.videoEnabled),
          audio(openAudio(config)), desktop(config.width, config.height, config.fps, config.monitor, config.bufferMs, config.videoEnabled) {}

    // Returns false when neither stream is due; caller waits on its stop event.
    // Sinks must consume/copy audio before returning. Video is shared for async NDI.
    template<class AudioSink, class VideoSink>
    bool step(Tick now, AudioSink&& audioSink, VideoSink&& videoSink) {
        audio->pump();
        if (!audioStarted_ && audio->queue.peek()) {
            epoch_ = audio->queue.peek()->time + offset_; audioStarted_ = true;
        }
        if (now-started_ > 5*second && !audio->lastCallback)
            throw std::runtime_error("No packets received from the selected audio device");
        if (!audioStarted_) return false;
        Tick due = now-delay_;
        while (auto a=audio->queue.peek()) {
            if (a->time+offset_ >= due-250*ms) break;
            audio->queue.pop(); ++lateAudio;
        }
        Tick vt=frameTime(epoch_,videoIndex_,fps_);
        if (videoEnabled_ && vt < due-250*ms) {
            auto next=(due-epoch_)*fps_/second;
            lateVideo += uint64_t(next-videoIndex_); videoIndex_=next;
            vt=frameTime(epoch_,videoIndex_,fps_);
        }
        auto a=audio->queue.peek();
        if (a && a->time+offset_<=due && (!videoEnabled_ || a->time+offset_<=vt)) {
            for (int i=0; i<a->count*2; ++i) peak=std::max(peak,std::abs(a->samples[size_t(i)]));
            audioSink(*a,a->time+offset_); ++audioSent; audio->queue.pop(); return true;
        }
        if (videoEnabled_ && vt<=due) {
            auto pixels=desktop.at(vt);
            if (pixels) {
                videoSink(pixels,vt); ++videoSent;
                if (pixels->time==lastContent_) ++repeats;
                lastContent_=pixels->time;
            }
            ++videoIndex_; return true;
        }
        return false;
    }
};
} // namespace a1
