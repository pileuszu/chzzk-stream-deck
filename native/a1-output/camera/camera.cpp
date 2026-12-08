// Standalone DirectShow camera. The source engine never loads OBS.
#include <source/output-filter.hpp>
#include "camera_shared.hpp"
#include <thread>
#include <memory>
#include <atomic>
#include <mutex>

static HMODULE moduleHandle=nullptr;
static std::atomic<long> objects{0},serverLocks{0};
namespace DShow { std::wstring ConvertHRToEnglish(HRESULT hr) {
    wchar_t text[256]{};FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,hr,0,text,256,nullptr);return text;
} }
class BufferedCamera final : public DShow::OutputFilter {
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::atomic<bool> quitting{false},active{false};
    std::atomic<REFERENCE_TIME> graphStart{0};
    std::thread worker;
    std::mutex clockMutex;
    REFERENCE_TIME streamTime(a1::Tick presentation) {
        ComPtr<IReferenceClock> reference;
        {std::lock_guard lock(clockMutex);reference=clock;}
        REFERENCE_TIME now=a1::qpc();if(reference)reference->GetTime(&now);
        return graphStart ? std::max<REFERENCE_TIME>(0,now-graphStart.load()+presentation-a1::qpc()) : 0;
    }
    void frames() noexcept {
        CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        std::unique_ptr<a1::CameraFrames> input;
        std::vector<uint8_t> pixels;
        a1::Tick next=a1::qpc();
        while(!quitting) {
            if(!active) { input.reset(); pixels.clear(); WaitForSingleObject(wake,100); next=a1::qpc(); continue; }
            auto now=a1::qpc();
            if(now<next) { WaitForSingleObject(wake,DWORD(std::max<int64_t>(1,(next-now)/a1::ms))); continue; }
            if(!input||!input->available()) input=std::make_unique<a1::CameraFrames>();
            bool ready=input->read(pixels);
            const int w=GetCX(),h=GetCY(); const auto interval=GetInterval();
            if(w<1||h<1||w>3840||h>2160||w%2||interval<=0) { active=false; continue; }
            unsigned char* output=nullptr;
            if(LockSampleData(&output)) {
                // YUY2 is widely supported by DirectShow clients. Convert the
                // already buffered UYVY frame, scaling only when requested.
                if(ready&&w==input->width&&h==input->height) {
                    auto src=reinterpret_cast<const uint32_t*>(pixels.data());auto dst=reinterpret_cast<uint32_t*>(output);
                    for(size_t i=0;i<size_t(w)*h/2;++i)dst[i]=((src[i]>>8)&0x00ff00ffu)|((src[i]<<8)&0xff00ff00u);
                } else for(int y=0;y<h;++y) {
                    int sy=ready?y*input->height/h:0;
                    for(int x=0;x<w;x+=2) {
                        size_t dst=(size_t(y)*w+x)*2;
                        if(ready) {
                            int sx=(x*input->width/w)&~1;
                            size_t src=(size_t(sy)*input->width+sx)*2;
                            output[dst]=pixels[src+1];output[dst+1]=pixels[src];output[dst+2]=pixels[src+3];output[dst+3]=pixels[src+2];
                        } else { output[dst]=output[dst+2]=16;output[dst+1]=output[dst+3]=128; }
                    }
                }
                REFERENCE_TIME timestamp=streamTime(ready?input->presentation:a1::qpc());
                UnlockSampleData(timestamp,timestamp+interval);
            }
            next=std::max(next+interval,a1::qpc());
        }
        CoUninitialize();
    }
public:
    BufferedCamera():OutputFilter(DShow::VideoFormat::YUY2,1920,1080,a1::second/30) {
        ++objects;
        for(auto size: {std::pair{640,360},std::pair{1280,720},std::pair{1920,1080},std::pair{2560,1440},std::pair{3840,2160}})
            for(int fps:{30,60}) AddVideoFormat(DShow::VideoFormat::YUY2,size.first,size.second,a1::second/fps);
        a1::CameraFrames input; std::vector<uint8_t> pixels;
        if(input.read(pixels)) {
            AddVideoFormat(DShow::VideoFormat::YUY2,input.width,input.height,a1::second/input.fps);
            SetVideoFormat(DShow::VideoFormat::YUY2,input.width,input.height,a1::second/input.fps);
        }
        worker=std::thread([this]{frames();});
    }
    ~BufferedCamera() override { quitting=true;active=false;SetEvent(wake);OutputFilter::Stop();if(worker.joinable())worker.join();CloseHandle(wake);--objects; }
    const wchar_t* FilterName() const override {return a1::cameraName;}
    HRESULT STDMETHODCALLTYPE GetClassID(CLSID* id) override {if(!id)return E_POINTER;*id=a1::cameraGuid;return S_OK;}
    HRESULT STDMETHODCALLTYPE SetSyncSource(IReferenceClock* value)override{std::lock_guard lock(clockMutex);return OutputFilter::SetSyncSource(value);}
    HRESULT STDMETHODCALLTYPE Pause() override {auto hr=OutputFilter::Pause();active=SUCCEEDED(hr);SetEvent(wake);return hr;}
    HRESULT STDMETHODCALLTYPE Run(REFERENCE_TIME start) override {graphStart=start;auto hr=OutputFilter::Run(start);active=SUCCEEDED(hr);SetEvent(wake);return hr;}
    HRESULT STDMETHODCALLTYPE Stop() override {active=false;SetEvent(wake);return OutputFilter::Stop();}
};
class Factory final : public IClassFactory {
    std::atomic<ULONG> refs{1};
public:
    Factory(){++objects;} ~Factory(){--objects;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {if(!out)return E_POINTER;*out=nullptr;if(id!=IID_IUnknown&&id!=IID_IClassFactory)return E_NOINTERFACE;*out=static_cast<IClassFactory*>(this);AddRef();return S_OK;}
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID id,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;if(outer)return CLASS_E_NOAGGREGATION;
        try {auto filter=new BufferedCamera();filter->AddRef();auto hr=filter->QueryInterface(id,out);filter->Release();return hr;} catch(...) {return E_OUTOFMEMORY;}
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override {if(lock)++serverLocks;else --serverLocks;return S_OK;}
};
extern "C" BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,void*) {if(reason==DLL_PROCESS_ATTACH){moduleHandle=instance;DisableThreadLibraryCalls(instance);}return TRUE;}
extern "C" HRESULT __stdcall DllGetClassObject(REFCLSID id,REFIID iid,void** out) {if(id!=a1::cameraGuid)return CLASS_E_CLASSNOTAVAILABLE;auto f=new Factory;auto hr=f->QueryInterface(iid,out);f->Release();return hr;}
extern "C" HRESULT __stdcall DllCanUnloadNow(){return objects==0&&serverLocks==0?S_OK:S_FALSE;}
static HRESULT registerCamera(bool install) {
    const std::wstring cls=std::wstring(L"Software\\Classes\\CLSID\\")+a1::cameraClsid;
    // Installed by the elevated installer; only our dedicated CLSID is modified.
    if(install) {
        wchar_t path[32768];DWORD n=GetModuleFileNameW(moduleHandle,path,32768);if(!n||n==32768)return E_FAIL;
        HKEY key=nullptr;
        if(RegCreateKeyExW(HKEY_LOCAL_MACHINE,(cls+L"\\InprocServer32").c_str(),0,nullptr,0,KEY_WRITE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return E_ACCESSDENIED;
        LONG r=RegSetValueExW(key,nullptr,0,REG_SZ,reinterpret_cast<BYTE*>(path),(n+1)*sizeof(wchar_t));
        RegSetValueExW(key,L"ThreadingModel",0,REG_SZ,reinterpret_cast<const BYTE*>(L"Both"),sizeof(L"Both"));RegCloseKey(key);if(r!=ERROR_SUCCESS)return E_FAIL;
    } else RegDeleteTreeW(HKEY_LOCAL_MACHINE,cls.c_str());
    const std::wstring device=std::wstring(L"Software\\Classes\\CLSID\\{860BB310-5D01-11D0-BD3B-00A0C911CE86}\\Instance\\")+a1::cameraClsid;
    if(!install) {RegDeleteTreeW(HKEY_LOCAL_MACHINE,device.c_str());return S_OK;}
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_LOCAL_MACHINE,device.c_str(),0,nullptr,0,KEY_WRITE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return E_ACCESSDENIED;
    auto r=RegSetValueExW(key,L"FriendlyName",0,REG_SZ,reinterpret_cast<const BYTE*>(a1::cameraName),sizeof(a1::cameraName));
    RegSetValueExW(key,L"CLSID",0,REG_SZ,reinterpret_cast<const BYTE*>(a1::cameraClsid),sizeof(a1::cameraClsid));RegCloseKey(key);return r==ERROR_SUCCESS?S_OK:E_FAIL;
}
extern "C" HRESULT __stdcall DllRegisterServer(){return registerCamera(true);}
extern "C" HRESULT __stdcall DllUnregisterServer(){return registerCamera(false);}
