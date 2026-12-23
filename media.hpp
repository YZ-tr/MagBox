#pragma once
#include "platform.hpp"

inline bool imageType(const wstring& path){
    auto ext=PathFindExtensionW(path.c_str());
    for(auto s:{L".jpg",L".jpeg",L".jpe",L".jfif",L".png",L".bmp",L".gif",L".tiff",L".tif",L".webp",L".heic",L".heif",L".avif",L".wdp",L".jxr"})
        if(!_wcsicmp(ext,s))return true;
    return false;
}
struct Pixels {
    UINT width=0,height=0,originalW=0,originalH=0;
    bool missing=false,photo=false;
    uint64 stamp=0;
    vector<BYTE> bytes;
    bool copy(IWICImagingFactory* f,IWICBitmapSource* src){
        ComPtr<IWICFormatConverter> converter;
        if(FAILED(f->CreateFormatConverter(&converter))||FAILED(converter->Initialize(src,GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
        if(FAILED(converter->GetSize(&width,&height))||!width||!height||width>4096||height>4096)return false;
        bytes.resize(size_t(width)*height*4);
        if(FAILED(converter->CopyPixels(nullptr,width*4,UINT(bytes.size()),bytes.data()))){
            bytes.clear();return false;
        }
        return true;
    }
};
inline unsigned orientation(IWICBitmapFrameDecode* frame){
    ComPtr<IWICMetadataQueryReader> r;
    if(FAILED(frame->GetMetadataQueryReader(&r)))return 1;
    for(auto tag:{L"/app1/ifd/{ushort=274}",L"/ifd/{ushort=274}",L"/eXIf/ifd/{ushort=274}"}){
        PROPVARIANT v{};
        if(SUCCEEDED(r->GetMetadataByName(tag,&v))){
            unsigned result=v.vt==VT_UI2?v.uiVal:1;
            PropVariantClear(&v);
            if(result>=1 && result<=8)return result;
        }
    }
    return 1;
}
inline bool decode(IWICImagingFactory* f,const wstring& path,UINT edge,Pixels& out){
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    if(FAILED(f->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))
        || FAILED(decoder->GetFrame(0,&frame)))return false;
    UINT w=0,h=0;
    if(FAILED(frame->GetSize(&w,&h)) || !w || !h || uint64(w)*h>150000000 || w>100000 || h>100000)return false;
    unsigned angle=orientation(frame.Get());
    out.originalW=angle>4?h:w;out.originalH=angle>4?w:h;
    ComPtr<IWICBitmapSource> src=frame;
    if(max(w,h)>edge){
        UINT x=max(1u,UINT((uint64(w)*edge+max(w,h)/2)/max(w,h)));
        UINT y=max(1u,UINT((uint64(h)*edge+max(w,h)/2)/max(w,h)));
        ComPtr<IWICBitmapScaler> scale;
        if(FAILED(f->CreateBitmapScaler(&scale))||FAILED(scale->Initialize(src.Get(),x,y,WICBitmapInterpolationModeFant)))return false;
        src=scale;
    }
    if(angle!=1){
        constexpr unsigned flags[]={0,0,8,2,16,9,1,17,3};
        ComPtr<IWICBitmapFlipRotator> rot;
        if(FAILED(f->CreateBitmapFlipRotator(&rot))||FAILED(rot->Initialize(src.Get(),WICBitmapTransformOptions(flags[angle]))))return false;
        src=rot;
    }
    out.photo=out.copy(f,src.Get());return out.photo;
}
inline void shellIcon(IWICImagingFactory* f,const wstring& path,UINT edge,Pixels& out){
    ComPtr<IShellItemImageFactory> item;
    if(!out.missing && SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item)))){
        HBITMAP hb=nullptr;
        if(SUCCEEDED(item->GetImage({LONG(edge),LONG(edge)},SIIGBF_ICONONLY|SIIGBF_BIGGERSIZEOK,&hb))){
            ComPtr<IWICBitmap> icon;
            auto hr=f->CreateBitmapFromHBITMAP(hb,nullptr,WICBitmapUsePremultipliedAlpha,&icon);
            DeleteObject(hb);
            if(SUCCEEDED(hr) && out.copy(f,icon.Get()))return;
        }
    }
    SHFILEINFOW info{};
    if(SHGetFileInfoW(path.c_str(),FILE_ATTRIBUTE_NORMAL,&info,sizeof(info),SHGFI_ICON|SHGFI_LARGEICON|SHGFI_USEFILEATTRIBUTES)){
        ComPtr<IWICBitmap> bitmap;
        auto hr=f->CreateBitmapFromHICON(info.hIcon,&bitmap);
        DestroyIcon(info.hIcon);
        if(SUCCEEDED(hr))out.copy(f,bitmap.Get());
    }
}
struct Job {
    wstring path; UINT edge; uint64 serial; bool large;
    uint64 prior=0;
    HWND owner=nullptr;
};
struct Loaded { Job job; Pixels image; bool unchanged=false; };
// A single STA handles shell extensions and WIC. Pending requests follow the
// viewport. A slow disconnected drive must not block window shutdown.
class Media {
    struct Queue {
        std::mutex guard;
        std::condition_variable signal;
        std::deque<Job> jobs;
        std::map<HWND,std::deque<Loaded>> finished;
        bool stop=false;
    };
    std::shared_ptr<Queue> q=std::make_shared<Queue>();
    static void run(std::shared_ptr<Queue> q){
        auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        ComPtr<IWICImagingFactory> factory;
        CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
        // Share decoded thumbnails across boxes, never keep full previews here.
        std::deque<Loaded> cache;
        size_t cachedBytes=0;
        for(;;){
            Loaded result{};
            {
                std::unique_lock lock(q->guard);
                q->signal.wait(lock,[&]{return q->stop||!q->jobs.empty();});
                if(q->stop)break;
                result.job=std::move(q->jobs.front());q->jobs.pop_front();
            }
            auto& j=result.job;auto& image=result.image;
            try{
                WIN32_FILE_ATTRIBUTE_DATA a{};
                image.missing=!GetFileAttributesExW(j.path.c_str(),GetFileExInfoStandard,&a);
                image.stamp=(uint64(a.ftLastWriteTime.dwHighDateTime)<<32)|a.ftLastWriteTime.dwLowDateTime;
                result.unchanged=!image.missing&&j.prior&&j.prior==image.stamp;
                if(!result.unchanged && factory){
                    auto it=std::find_if(cache.begin(),cache.end(),[&](const Loaded& item){
                        return !j.large&&!image.missing&&image.stamp&&item.image.stamp==image.stamp&&
                            item.job.edge==j.edge&&equalPath(item.job.path,j.path);
                    });
                    if(it!=cache.end()){
                        image=it->image;
                        std::rotate(cache.begin(),it,it+1);
                    }else{
                        bool local=!(a.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS));
                        if(!image.missing&&local&&imageType(j.path))decode(factory.Get(),j.path,j.edge,image);
                        if(!image.photo&&!j.large)shellIcon(factory.Get(),j.path,j.edge,image);
                        if(!j.large&&!image.missing&&!image.bytes.empty()){
                            cache.push_front(result);cachedBytes+=image.bytes.size();
                            while(cache.size()>64||cachedBytes>4*1024*1024){
                                cachedBytes-=cache.back().image.bytes.size();cache.pop_back();
                            }
                        }
                    }
                }
            }catch(...){image.bytes.clear();}
            {
                std::lock_guard lock(q->guard);
                if(q->stop)break;
                auto dest=q->finished.find(j.owner);
                if(dest!=q->finished.end()){
                    dest->second.push_back(std::move(result));
                    PostMessageW(dest->first,mediaMessage,0,0);
                }
            }
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
        factory.Reset();
        if(SUCCEEDED(init))CoUninitialize();
    }
public:
    void start(){std::thread(run,q).detach();}
    void attach(HWND window){std::lock_guard lock(q->guard);q->finished.try_emplace(window);}
    void detach(HWND window){
        std::lock_guard lock(q->guard);q->finished.erase(window);
        std::erase_if(q->jobs,[&](auto& j){return j.owner==window;});
    }
    void quit(){std::lock_guard lock(q->guard);q->stop=true;q->jobs.clear();q->signal.notify_one();}
    void post(HWND window,Job j){
        j.owner=window;
        std::lock_guard lock(q->guard);
        if(j.large){
            std::erase_if(q->jobs,[&](auto& old){return old.owner==window && old.large;});
            q->jobs.push_front(std::move(j));
        }else q->jobs.push_back(std::move(j));
        q->signal.notify_one();
    }
    void prune(HWND window,const std::set<uint64>& wanted){
        std::lock_guard lock(q->guard);
        std::erase_if(q->jobs,[&](auto& old){return old.owner==window&&!wanted.contains(old.serial);});
    }
    std::deque<Loaded> take(HWND window){
        std::lock_guard lock(q->guard);
        std::deque<Loaded> out;out.swap(q->finished[window]);return out;
    }
};
