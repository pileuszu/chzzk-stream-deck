#include "audio-input.hpp"
#include "config.hpp"
#include "voicemeeter.hpp"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>

namespace a1 {
namespace {
using Microsoft::WRL::ComPtr;
class Apartment {
    HRESULT result_ = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
public:
    Apartment() { if (result_ != RPC_E_CHANGED_MODE) check(result_, "Initialize Windows audio"); }
    ~Apartment() { if (SUCCEEDED(result_)) CoUninitialize(); }
};
struct DeviceId {
    LPWSTR value{};
    ~DeviceId() { CoTaskMemFree(value); }
};
struct Property {
    PROPVARIANT value{};
    ~Property() { PropVariantClear(&value); }
};
ComPtr<IMMDeviceEnumerator> enumerator() {
    ComPtr<IMMDeviceEnumerator> result;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(result.GetAddressOf())), "Enumerate Windows audio devices");
    return result;
}
std::wstring wide(const std::string& value) {
    const auto length = static_cast<int>(value.size());
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, nullptr, 0);
    if (!size) throw std::runtime_error("Invalid Windows audio device ID");
    std::wstring result(size, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, result.data(), size))
        throw std::runtime_error("Invalid Windows audio device ID");
    return result;
}

class Wasapi final : public AudioInput {
    static constexpr int rate = 48000;
    static constexpr int silenceFrames = 480;
    Apartment apartment_;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> reader_;
    bool loopback_;
    Tick nextTime_{}, lastPacket_{};

    void publish(const float* interleaved, int count, Tick time, Tick now) noexcept {
        nextTime_ = time + samplesTime(count, rate);
        lastCallback = now; blockSize = count; ++callbacks;
        auto* block = queue.beginWrite();
        if (!block) { ++overflows; return; }
        block->time = time; block->count = count; block->rate = rate;
        for (int i = 0; i < count; ++i) {
            block->samples[i] = interleaved ? interleaved[2*i] : 0;
            block->samples[count+i] = interleaved ? interleaved[2*i+1] : 0;
        }
        queue.commitWrite();
    }
public:
    explicit Wasapi(const std::string& selection) : loopback_(!selection.starts_with("input:")) {
        auto devices = enumerator();
        ComPtr<IMMDevice> device;
        if (selection == "default_output") {
            check(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device), "Find the default Windows playback device");
        } else {
            const auto id = wide(selection.substr(selection.find(':') + 1));
            check(devices->GetDevice(id.c_str(), &device), "Find the selected Windows audio device");
        }
        ComPtr<IMMEndpoint> endpoint;
        check(device.As(&endpoint), "Read Windows audio device type");
        EDataFlow flow;
        check(endpoint->GetDataFlow(&flow), "Read Windows audio device direction");
        if (flow != (loopback_ ? eRender : eCapture))
            throw std::runtime_error("The selected Windows audio device has the wrong direction");
        check(device->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                               reinterpret_cast<void**>(client_.GetAddressOf())), "Open Windows audio device");
        WAVEFORMATEX format{WAVE_FORMAT_IEEE_FLOAT, 2, rate, rate * 8, 8, 32, 0};
        const DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY |
                            (loopback_ ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0);
        check(client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 100 * ms, 0, &format, nullptr),
              "Initialize stereo Windows audio capture");
        check(client_->GetService(IID_PPV_ARGS(reader_.GetAddressOf())), "Open Windows audio capture stream");
        check(client_->Start(), "Start Windows audio capture");
        sampleRate = rate;
        nextTime_ = lastPacket_ = qpc();
    }
    ~Wasapi() override { client_->Stop(); }

    void pump() override {
        UINT32 available = 0;
        check(reader_->GetNextPacketSize(&available), "Check Windows audio packets");
        while (available) {
            BYTE* bytes{};
            UINT32 count{};
            DWORD flags{};
            UINT64 stamp{};
            const auto result = reader_->GetBuffer(&bytes, &count, &flags, nullptr, &stamp);
            check(result, "Read Windows audio");
            if (!count) break;
            const Tick now = qpc();
            lastPacket_ = now;
            Tick time = static_cast<Tick>(stamp);
            if ((flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) || time <= 0 || time > now || now-time > second) {
                time = std::max(nextTime_, now-samplesTime(count, rate));
                ++invalidBlocks;
            }
            // Trim samples already represented by loopback silence or a previous packet.
            const int skipped = static_cast<int>(std::min<Tick>(count,
                (std::max<Tick>(0, nextTime_-time)*rate + second-1)/second));
            const float* samples = (flags & AUDCLNT_BUFFERFLAGS_SILENT) ? nullptr : reinterpret_cast<float*>(bytes);
            for (int index = skipped; index < static_cast<int>(count);) {
                const int size = std::min(maxAudioSamples, static_cast<int>(count)-index);
                publish(samples ? samples + 2*index : nullptr, size, time + samplesTime(index, rate), now);
                index += size;
            }
            check(reader_->ReleaseBuffer(count), "Release Windows audio packet");
            check(reader_->GetNextPacketSize(&available), "Check Windows audio packets");
        }
        const Tick now = qpc();
        // An idle playback device may not produce packets. Keep the A/V clock running
        // while leaving time for the endpoint to deliver a real packet before filling a gap.
        if (loopback_ && now-lastPacket_ >= 30*ms && nextTime_ <= now-30*ms)
            publish(nullptr, silenceFrames, std::max(nextTime_, now-100*ms), now);
    }
};
} // namespace

std::unique_ptr<AudioInput> openAudio(const Config& config) {
    if (config.audioDevice == "legacy_a1") return std::make_unique<Voicemeeter>(config.vm);
    return std::make_unique<Wasapi>(config.audioDevice);
}

std::vector<AudioDevice> audioDevices() {
    Apartment apartment;
    auto devices = enumerator();
    std::vector<AudioDevice> result;
    for (const auto flow : {eRender, eCapture}) {
        ComPtr<IMMDeviceCollection> collection;
        check(devices->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection), "List active Windows audio devices");
        UINT count{};
        check(collection->GetCount(&count), "Count Windows audio devices");
        const std::string kind = flow == eRender ? "output" : "input";
        for (UINT index = 0; index < count; ++index) {
            ComPtr<IMMDevice> device;
            if (FAILED(collection->Item(index, &device))) continue; // Device was removed during enumeration.
            DeviceId id;
            if (FAILED(device->GetId(&id.value))) continue;
            const auto deviceId = utf8(id.value);
            ComPtr<IPropertyStore> properties;
            Property label;
            const bool named = SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) &&
                SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &label.value)) && label.value.vt == VT_LPWSTR;
            result.push_back({kind + ":" + deviceId, named && label.value.pwszVal ? utf8(label.value.pwszVal) : deviceId, kind});
        }
    }
    return result;
}
} // namespace a1
