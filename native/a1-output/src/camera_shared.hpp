#pragma once
#include "common.hpp"
#include <vector>
#include <cstring>

namespace a1 {
inline std::wstring captureIpcName(const wchar_t* base) {
    wchar_t scope[64]{};
    const auto length = GetEnvironmentVariableW(L"CHZZK_CAPTURE_TEST_SCOPE", scope, 64);
    return std::wstring(base) + (length && length < 64 ? std::wstring(L".") + scope : L"");
}
inline constexpr wchar_t cameraName[]=L"CHZZK Buffered Camera";
inline constexpr wchar_t cameraClsid[]=L"{A5F88CF7-29CB-46DD-A265-6F9B319110C1}";
inline constexpr GUID cameraGuid={0xa5f88cf7,0x29cb,0x46dd,{0xa2,0x65,0x6f,0x9b,0x31,0x91,0x10,0xc1}};
// Versioned, session-local IPC. Only the active sender publishes, after holdback.
class CameraFrames {
    struct Header { uint32_t magic,version,width,height,fps,bytes,owner,active; uint64_t sequence; Tick published,content; };
    static constexpr uint32_t magic=0x43485A4B;
    static constexpr size_t capacity=3840u*2160u*2u;
    HANDLE mapping=nullptr,mutex=nullptr;
    Header* header=nullptr;
    bool writer=false;
    bool lock(DWORD timeout) { auto result=WaitForSingleObject(mutex,timeout); return result==WAIT_OBJECT_0||result==WAIT_ABANDONED; }
public:
    int width=1920,height=1080,fps=30;
    uint64_t sequence=0;
    Tick content=0,presentation=0;
    explicit CameraFrames(bool publish=false):writer(publish) {
        mutex=CreateMutexW(nullptr,FALSE,captureIpcName(L"Local\\CHZZK.BufferedCamera.v1.Mutex").c_str());
        const auto name=captureIpcName(L"Local\\CHZZK.BufferedCamera.v1.Frames");
        mapping=publish ? CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Header)+capacity),name.c_str())
                        : OpenFileMappingW(FILE_MAP_READ,FALSE,name.c_str());
        if(mapping) header=static_cast<Header*>(MapViewOfFile(mapping,publish?FILE_MAP_ALL_ACCESS:FILE_MAP_READ,0,0,sizeof(Header)+capacity));
        if(publish && (!header||!mutex)) throw std::runtime_error("Cannot create virtual camera frame buffer");
        if(publish && lock(1000)) { *header={}; header->magic=magic; header->version=1; header->owner=GetCurrentProcessId(); ReleaseMutex(mutex); }
    }
    ~CameraFrames() {
        if(writer&&header&&lock(1000)) { header->active=0; header->bytes=0; ReleaseMutex(mutex); }
        if(header)UnmapViewOfFile(header); if(mapping)CloseHandle(mapping); if(mutex)CloseHandle(mutex);
    }
    CameraFrames(const CameraFrames&)=delete;
    CameraFrames& operator=(const CameraFrames&)=delete;
    bool available() const { return header!=nullptr; }
    bool publish(const std::vector<uint8_t>& pixels,int w,int h,int rate,Tick stamp,Tick presented=0) {
        if(!writer||pixels.size()!=size_t(w)*h*2||pixels.size()>capacity||!lock(0)) return false;
        std::memcpy(header+1,pixels.data(),pixels.size());
        header->width=w;header->height=h;header->fps=rate;header->bytes=uint32_t(pixels.size());
        header->content=stamp;header->published=presented?presented:qpc();header->active=1;++header->sequence;
        ReleaseMutex(mutex); return true;
    }
    bool read(std::vector<uint8_t>& pixels) {
        if(!header||!lock(10)) return false;
        bool valid=header->magic==magic&&header->version==1&&header->active&&header->width>=320&&header->width<=3840&&!(header->width%2)&&
            header->height>=180&&header->height<=2160&&header->fps>=15&&header->fps<=60&&header->bytes==header->width*header->height*2&&
            header->bytes<=capacity&&qpc()-header->published<second;
        if(valid) {
            width=int(header->width);height=int(header->height);fps=int(header->fps);content=header->content;presentation=header->published;
            if(sequence!=header->sequence||pixels.size()!=header->bytes) {
                pixels.resize(header->bytes);std::memcpy(pixels.data(),header+1,header->bytes);sequence=header->sequence;
            }
        }
        ReleaseMutex(mutex); return valid;
    }
};
}
