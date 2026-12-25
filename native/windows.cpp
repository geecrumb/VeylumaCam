// VeylumaCam's 64-bit DirectShow source. Built with the Microsoft SDK base classes.
#include <streams.h>
#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <chrono>
#include <thread>

static const CLSID cameraId = {0x922beab1,0x7373,0x419a,{0x8e,0x64,0x47,0x87,0x78,0x78,0x16,0xea}};
static const wchar_t name[] = L"VeylumaCam";
constexpr LONG w=1280, h=720, length=w*h*3;
constexpr REFERENCE_TIME step=10000000/30;
using Clock = std::chrono::steady_clock;

class Pin final : public CSourceStream, public IAMStreamConfig, public IKsPropertySet {
    Clock::time_point start;
    LONGLONG index=0;
    HANDLE mapping=nullptr;
    BYTE *data=nullptr;
public:
    Pin(HRESULT *hr,CSource *owner):CSourceStream(NAME("VeylumaCam Capture"),hr,owner,L"Capture") {}
    ~Pin() {
        if(data) UnmapViewOfFile(data);
        if(mapping) CloseHandle(mapping);
    }
    DECLARE_IUNKNOWN;
    STDMETHODIMP NonDelegatingQueryInterface(REFIID id,void **out) override {
        if(id==IID_IAMStreamConfig) return GetInterface(static_cast<IAMStreamConfig*>(this),out);
        if(id==IID_IKsPropertySet) return GetInterface(static_cast<IKsPropertySet*>(this),out);
        return CSourceStream::NonDelegatingQueryInterface(id,out);
    }
    HRESULT GetMediaType(CMediaType *mt) override {
        mt->InitMediaType();
        mt->SetType(&MEDIATYPE_Video);
        mt->SetSubtype(&MEDIASUBTYPE_RGB24);
        mt->SetFormatType(&FORMAT_VideoInfo);
        mt->SetSampleSize(length);
        auto v=reinterpret_cast<VIDEOINFOHEADER*>(mt->AllocFormatBuffer(sizeof(VIDEOINFOHEADER)));
        if(!v) return E_OUTOFMEMORY;
        *v={};
        v->AvgTimePerFrame=step;
        v->bmiHeader={sizeof(BITMAPINFOHEADER),w,h,1,24,BI_RGB,length};
        return S_OK;
    }
    HRESULT CheckMediaType(const CMediaType *mt) override {
        if(mt->majortype!=MEDIATYPE_Video || mt->subtype!=MEDIASUBTYPE_RGB24 ||
           mt->formattype!=FORMAT_VideoInfo || !mt->pbFormat || mt->cbFormat<sizeof(VIDEOINFOHEADER))
            return VFW_E_TYPE_NOT_ACCEPTED;
        auto &b=reinterpret_cast<VIDEOINFOHEADER*>(mt->pbFormat)->bmiHeader;
        return b.biWidth==w && b.biHeight==h && b.biBitCount==24 && b.biCompression==BI_RGB
            ? S_OK : VFW_E_TYPE_NOT_ACCEPTED;
    }
    HRESULT DecideBufferSize(IMemAllocator *a,ALLOCATOR_PROPERTIES *p) override {
        ALLOCATOR_PROPERTIES got={};
        p->cBuffers=2; p->cbBuffer=length; p->cbAlign=1;
        HRESULT hr=a->SetProperties(p,&got);
        return FAILED(hr) ? hr : (got.cbBuffer>=length ? S_OK : E_FAIL);
    }
    HRESULT OnThreadCreate() override { start=Clock::now(); index=0; return S_OK; }
    HRESULT FillBuffer(IMediaSample *sample) override {
        std::this_thread::sleep_until(start+std::chrono::microseconds(index*1000000/30));
        BYTE *out=nullptr;
        if(FAILED(sample->GetPointer(&out)) || sample->GetSize()<length) return E_FAIL;
        if(!mapping) {
            mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,L"Local\\VeylumaCam.video.v1");
            if(mapping) data=(BYTE*)MapViewOfFile(mapping,FILE_MAP_READ,0,0,length+16);
        }
        bool valid=false;
        if(data) {
            auto header=reinterpret_cast<volatile ULONGLONG*>(data);
            // The producer may be copying a frame at the instant we read.
            // Retry within a fraction of a frame, never reuse stale pixels.
            for(int attempt=0;attempt<5 && !valid;++attempt) {
                if(attempt) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ULONGLONG seq=header[0];
                MemoryBarrier();
                if(!seq || (!(seq&1) && GetTickCount64()-header[1]>=1000)) break;
                if(seq&1) continue;
                memcpy(out,data+16,length);
                MemoryBarrier();
                valid=seq==header[0];
            }
        }
        if(!valid) ZeroMemory(out,length);
        REFERENCE_TIME t=index*step,end=t+step;
        sample->SetTime(&t,&end);
        sample->SetSyncPoint(TRUE);
        sample->SetActualDataLength(length);
        ++index;
        return S_OK;
    }
    STDMETHODIMP SetFormat(AM_MEDIA_TYPE *mt) override {
        if(!mt) return E_POINTER;
        CMediaType type(*mt);
        return CheckMediaType(&type);
    }
    STDMETHODIMP GetFormat(AM_MEDIA_TYPE **out) override {
        if(!out) return E_POINTER;
        CMediaType mt;
        HRESULT hr=GetMediaType(&mt);
        if(FAILED(hr)) return hr;
        *out=CreateMediaType(&mt);
        return *out ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetNumberOfCapabilities(int *n,int *size) override {
        if(!n || !size) return E_POINTER;
        *n=1; *size=sizeof(VIDEO_STREAM_CONFIG_CAPS); return S_OK;
    }
    STDMETHODIMP GetStreamCaps(int i,AM_MEDIA_TYPE **mt,BYTE *caps) override {
        if(i) return S_FALSE;
        if(!caps) return E_POINTER;
        auto &c=*reinterpret_cast<VIDEO_STREAM_CONFIG_CAPS*>(caps);
        c={}; c.guid=FORMAT_VideoInfo;
        c.InputSize=c.MinCroppingSize=c.MaxCroppingSize=c.MinOutputSize=c.MaxOutputSize=SIZE{w,h};
        c.MinFrameInterval=c.MaxFrameInterval=step;
        c.MinBitsPerSecond=c.MaxBitsPerSecond=length*8*30;
        return GetFormat(mt);
    }
    STDMETHODIMP Set(REFGUID,DWORD,LPVOID,DWORD,LPVOID,DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP QuerySupported(REFGUID set,DWORD id,DWORD *flags) override {
        if(set!=AMPROPSETID_Pin || id!=AMPROPERTY_PIN_CATEGORY) return E_NOTIMPL;
        if(flags) *flags=KSPROPERTY_SUPPORT_GET;
        return S_OK;
    }
    STDMETHODIMP Get(REFGUID set,DWORD id,LPVOID,DWORD,LPVOID out,DWORD size,DWORD *written) override {
        if(FAILED(QuerySupported(set,id,nullptr))) return E_NOTIMPL;
        if(written) *written=sizeof(GUID);
        if(!out) return written ? S_OK : E_POINTER;
        if(size<sizeof(GUID)) return E_INVALIDARG;
        memcpy(out,&PIN_CATEGORY_CAPTURE,sizeof(GUID)); return S_OK;
    }
};

class Camera final : public CSource {
public:
    Camera(LPUNKNOWN outer,HRESULT *hr):CSource(NAME("VeylumaCam"),outer,cameraId,hr) {
        if(SUCCEEDED(*hr)) new Pin(hr,this);
    }
    static CUnknown * WINAPI Create(LPUNKNOWN outer,HRESULT *hr) { return new Camera(outer,hr); }
};
CFactoryTemplate g_Templates[]={{name,&cameraId,Camera::Create,nullptr,nullptr}};
int g_cTemplates=1;
extern "C" BOOL WINAPI DllEntryPoint(HINSTANCE,ULONG,LPVOID);
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID reserved) {
    return DllEntryPoint(instance,reason,reserved);
}
static HRESULT registration(bool add) {
    HRESULT init=CoInitialize(nullptr);
    if(FAILED(init) && init!=RPC_E_CHANGED_MODE) return init;
    IFilterMapper2 *mapper=nullptr;
    HRESULT hr=CoCreateInstance(CLSID_FilterMapper2,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&mapper));
    if(SUCCEEDED(hr)) {
        if(add) {
            hr=AMovieDllRegisterServer2(TRUE);
            if(SUCCEEDED(hr)) {
                REGPINTYPES type={&MEDIATYPE_Video,&MEDIASUBTYPE_RGB24};
                REGFILTERPINS2 pin={REG_PINFLAG_B_OUTPUT,1,1,&type,0,nullptr,&PIN_CATEGORY_CAPTURE};
                REGFILTER2 reg={};
                reg.dwVersion=2; reg.dwMerit=MERIT_DO_NOT_USE;
                reg.cPins2=1; reg.rgPins2=&pin;
                hr=mapper->RegisterFilter(cameraId,name,nullptr,&CLSID_VideoInputDeviceCategory,nullptr,&reg);
                if(FAILED(hr)) AMovieDllRegisterServer2(FALSE);
            }
        } else {
            mapper->UnregisterFilter(&CLSID_VideoInputDeviceCategory,nullptr,cameraId);
            hr=AMovieDllRegisterServer2(FALSE);
        }
        mapper->Release();
    }
    if(SUCCEEDED(init)) CoUninitialize();
    return hr;
}
STDAPI DllRegisterServer() { return registration(true); }
STDAPI DllUnregisterServer() { return registration(false); }
