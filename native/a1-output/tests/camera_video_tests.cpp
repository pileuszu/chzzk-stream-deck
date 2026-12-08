#include "camera_shared.hpp"
#include <dshow.h>
#include <wrl.h>
#include <thread>
#include <mutex>
#include <iostream>
using Microsoft::WRL::ComPtr;
using namespace a1;
static const GUID grabberClass={0xc1f400a0,0x3f08,0x11d3,{0x9f,0x0b,0x00,0x60,0x08,0x03,0x9e,0x37}};
static const GUID nullClass={0xc1f400a4,0x3f08,0x11d3,{0x9f,0x0b,0x00,0x60,0x08,0x03,0x9e,0x37}};
MIDL_INTERFACE("0579154A-2B53-4994-B0D0-E773148EFF85") GrabberCallback:public IUnknown{
    virtual HRESULT STDMETHODCALLTYPE SampleCB(double,IMediaSample*)=0;
    virtual HRESULT STDMETHODCALLTYPE BufferCB(double,BYTE*,long)=0;
};
MIDL_INTERFACE("6B652FFF-11FE-4FCE-92AD-0266B5D7C78F") Grabber:public IUnknown{
    virtual HRESULT STDMETHODCALLTYPE SetOneShot(BOOL)=0;
    virtual HRESULT STDMETHODCALLTYPE SetMediaType(const AM_MEDIA_TYPE*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetConnectedMediaType(AM_MEDIA_TYPE*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetBufferSamples(BOOL)=0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentBuffer(long*,long*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSample(IMediaSample**)=0;
    virtual HRESULT STDMETHODCALLTYPE SetCallback(GrabberCallback*,long)=0;
};
class Observer final:public GrabberCallback{
    std::atomic<ULONG> refs{1};bool audio,high=false;
public:
    std::mutex mutex;std::vector<double> pulses;int count=0;double end=-1;bool monotonic=true;
    explicit Observer(bool isAudio):audio(isAudio){}
    STDMETHODIMP QueryInterface(REFIID id,void** out)override{if(!out)return E_POINTER;*out=nullptr;if(id!=IID_IUnknown&&id!=__uuidof(GrabberCallback))return E_NOINTERFACE;*out=this;AddRef();return S_OK;}
    STDMETHODIMP_(ULONG) AddRef()override{return ++refs;}
    STDMETHODIMP_(ULONG) Release()override{auto n=--refs;if(!n)delete this;return n;}
    STDMETHODIMP BufferCB(double,BYTE*,long)override{return E_NOTIMPL;}
    STDMETHODIMP SampleCB(double time,IMediaSample* sample)override{
        BYTE* p=nullptr;sample->GetPointer(&p);const long bytes=sample->GetActualDataLength();
        bool signal=false;if(p&&bytes>3)signal=audio?std::abs(int(reinterpret_cast<int16_t*>(p)[0]))>1000:p[0]>180;
        std::lock_guard lock(mutex);if(time+.002<end)monotonic=false;end=time;++count;if(signal&&!high)pulses.push_back(time);high=signal;return S_OK;
    }
};
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    SetEnvironmentVariableW(L"CHZZK_CAPTURE_TEST_SCOPE",std::to_wstring(GetCurrentProcessId()).c_str());
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    try{
        Library dll(std::filesystem::absolute(argv[1]));
        auto getFactory=symbol<HRESULT(__stdcall*)(REFCLSID,REFIID,void**)>(dll,"DllGetClassObject");
        auto unload=symbol<HRESULT(__stdcall*)()>(dll,"DllCanUnloadNow");
        {
            ComPtr<IClassFactory> factory;check(getFactory(cameraGuid,IID_PPV_ARGS(&factory)),"Get camera factory");
            ComPtr<IBaseFilter> source;check(factory->CreateInstance(nullptr,IID_PPV_ARGS(&source)),"Create AV source");
            ComPtr<IEnumPins> pins;check(source->EnumPins(&pins),"Enumerate AV pins");int videoPins=0,audioPins=0;ComPtr<IPin> pin;
            while(pins->Next(1,&pin,nullptr)==S_OK){ComPtr<IEnumMediaTypes> types;pin->EnumMediaTypes(&types);AM_MEDIA_TYPE* mt=nullptr;if(types->Next(1,&mt,nullptr)==S_OK){if(mt->majortype==MEDIATYPE_Video)++videoPins;if(mt->majortype==MEDIATYPE_Audio)++audioPins;CoTaskMemFree(mt->pbFormat);if(mt->pUnk)mt->pUnk->Release();CoTaskMemFree(mt);}pin.Reset();}
            require(videoPins==1&&audioPins==0,"camera must expose only a video capture pin; audio is a separate Windows endpoint");pins.Reset();
            ComPtr<IGraphBuilder> graph;ComPtr<ICaptureGraphBuilder2> builder;ComPtr<IMediaControl> control;
            check(CoCreateInstance(CLSID_FilterGraph,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&graph)),"Create graph");
            check(CoCreateInstance(CLSID_CaptureGraphBuilder2,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&builder)),"Create capture builder");builder->SetFiltergraph(graph.Get());graph.As(&control);
            check(graph->AddFilter(source.Get(),L"Selected Camera"),"Add single camera");
            ComPtr<Observer> videoObserver;videoObserver.Attach(new Observer(false));
            ComPtr<IBaseFilter> videoGrab,videoNull;
            ComPtr<Grabber> vg;
            auto attach=[&](bool audio,IBaseFilter** grabOut,IBaseFilter** nullOut,Grabber** ifaceOut,Observer* observer){
                check(CoCreateInstance(grabberClass,nullptr,CLSCTX_INPROC_SERVER,IID_IBaseFilter,reinterpret_cast<void**>(grabOut)),"Create sample observer");
                check(CoCreateInstance(nullClass,nullptr,CLSCTX_INPROC_SERVER,IID_IBaseFilter,reinterpret_cast<void**>(nullOut)),"Create silent sink");
                check((*grabOut)->QueryInterface(__uuidof(Grabber),reinterpret_cast<void**>(ifaceOut)),"Observer interface");
                AM_MEDIA_TYPE requested{};requested.majortype=audio?MEDIATYPE_Audio:MEDIATYPE_Video;(*ifaceOut)->SetMediaType(&requested);(*ifaceOut)->SetCallback(observer,0);
                graph->AddFilter(*grabOut,audio?L"Audio observer":L"Video observer");graph->AddFilter(*nullOut,audio?L"Silent audio sink":L"Video sink");
                check(builder->RenderStream(&PIN_CATEGORY_CAPTURE,&requested.majortype,source.Get(),*grabOut,*nullOut),"Connect from selected camera");
            };
            attach(false,&videoGrab,&videoNull,&vg,videoObserver.Get());
            CameraFrames frames(true);
            std::vector<uint8_t> pixels(1920*1080*2);
            check(control->Run(),"Run AV graph");
            const Tick epoch=qpc();int64_t vi=0;
            for(int tick=0;tick<180;++tick){
                const auto stamp=epoch+tick*10*ms;while(qpc()<stamp)Sleep(1);bool pulse=tick>=20&&tick%20<5;
                if(frameTime(epoch,vi,30)<=stamp){for(size_t i=0;i<pixels.size();i+=4){pixels[i]=pixels[i+2]=128;pixels[i+1]=pixels[i+3]=pulse?235:16;}frames.publish(pixels,1920,1080,30,stamp-500*ms,stamp);++vi;}
            }
            Sleep(100);check(control->Stop(),"Stop AV graph");
            {
                std::scoped_lock lock(videoObserver->mutex);
                std::cout<<"video="<<videoObserver->count<<" pulses="<<videoObserver->pulses.size()<<'\n';
                require(videoObserver->count>25,"video pin must deliver samples");
                require(videoObserver->monotonic,"sample timestamps must stay monotonic");
                require(videoObserver->pulses.size()>=6,"video pin must carry actual buffered pulse data");
            }
            // A capture graph must survive stop/start without a new process.
            check(control->Run(),"Restart same graph");Sleep(70);check(control->Stop(),"Stop restarted graph");
            vg->SetCallback(nullptr,0);
            for(auto f:{videoGrab.Get(),videoNull.Get(),source.Get()})graph->RemoveFilter(f);
        }
        require(unload()==S_OK,"camera leaked COM objects after graph release");
        std::cout<<"PASS: video-only camera, buffered pulses, reconnect and COM cleanup (audio driver not loaded by this test)\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';CoUninitialize();return 1;}
    CoUninitialize();return 0;
}
