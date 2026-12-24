#pragma once
#include "platform.hpp"
#include "media.hpp"

namespace comp=winrt::Windows::UI::Composition;
struct Graphics {
    ComPtr<ABI::Windows::System::IDispatcherQueueController> controller;
    comp::Compositor compositor{nullptr};
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> dw;
    std::map<int,ComPtr<IDWriteTextFormat>> formats;
};
class Backdrop {
    HWND host=nullptr;
    Graphics& graphics;
    comp::Desktop::DesktopWindowTarget target{nullptr};
    comp::SpriteVisual panel{nullptr};
    comp::CompositionRoundedRectangleGeometry shape{nullptr};
public:
    explicit Backdrop(Graphics& g):graphics(g){}
    bool enabled()const{return host!=nullptr;}
    void clear(){
        if(target)try{target.Root(nullptr);}catch(...){}
        panel=nullptr;shape=nullptr;target=nullptr;
        if(host){DestroyWindow(host);host=nullptr;}
    }
    void setup(){
        HIGHCONTRASTW contrast{};contrast.cbSize=sizeof(contrast);
        SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0);
        if(GetSystemMetrics(SM_REMOTESESSION)||(contrast.dwFlags&HCF_HIGHCONTRASTON)||!preference(L"EnableTransparency",true)){
            clear();return;
        }
        if(host)return;
        try{
            host=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
                L"Static",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            BOOL on=TRUE;
            winrt::check_hresult(DwmSetWindowAttribute(host,17,&on,sizeof(on)));
            auto& controller=graphics.controller;
            auto& compositor=graphics.compositor;
            if(!controller){
                DispatcherQueueOptions opts{sizeof(opts),DQTYPE_THREAD_CURRENT,DQTAT_COM_STA};
                winrt::check_hresult(CreateDispatcherQueueController(opts,&controller));
            }
            if(!compositor)compositor=comp::Compositor();
            auto interop=compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>();
            winrt::check_hresult(interop->CreateDesktopWindowTarget(host,false,
                reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget**>(winrt::put_abi(target))));
            panel=compositor.CreateSpriteVisual();
            panel.Brush(compositor.CreateHostBackdropBrush());
            shape=compositor.CreateRoundedRectangleGeometry();
            panel.Clip(compositor.CreateGeometricClip(shape));target.Root(panel);
        }catch(...){clear();}
    }
    void sync(HWND hwnd,float dpi){
        if(!host)return;
        if(!IsWindowVisible(hwnd)||IsIconic(hwnd)){ShowWindow(host,SW_HIDE);return;}
        RECT r{};GetWindowRect(hwnd,&r);
        int p=px(pad*dpi),w=r.right-r.left-2*p,h=r.bottom-r.top-2*p;
        if(w<=0||h<=0)return;
        try{
            panel.Size({float(w),float(h)});shape.Size({float(w),float(h)});shape.CornerRadius({22*dpi,22*dpi});
            SetWindowPos(host,hwnd,r.left+p,r.top+p,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        }catch(...){clear();}
    }
};
struct Canvas {
    Graphics& graphics;
    explicit Canvas(Graphics& g):graphics(g){}
    ComPtr<ID2D1DCRenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    HDC dc=nullptr;
    HBITMAP dib=nullptr;
    HGDIOBJ prev=nullptr;
    int w=0,h=0;
    void freeDib(){
        if(dc){SelectObject(dc,prev);DeleteObject(dib);DeleteDC(dc);dc=nullptr;}
    }
    ~Canvas(){freeDib();}
    void init(){
        auto& factory=graphics.factory;auto& dw=graphics.dw;
        if(!factory){
            winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()));
            winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(dw.GetAddressOf())));
        }
        auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        winrt::check_hresult(factory->CreateDCRenderTarget(&props,&rt));
        winrt::check_hresult(rt->CreateSolidColorBrush(D2D1::ColorF(0u),&brush));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    bool begin(int width,int height,float dpi,float offset=0){
        if(!rt)init();
        if(width<=0||height<=0)return false;
        if(w!=width||h!=height||!dc){
            freeDib();w=width;h=height;
            BITMAPINFO bi{};auto& b=bi.bmiHeader;
            b.biSize=sizeof(b);b.biWidth=w;b.biHeight=-h;b.biPlanes=1;b.biBitCount=32;b.biCompression=BI_RGB;
            void* bits=nullptr;
            dc=CreateCompatibleDC(nullptr);
            dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
            if(!dib){DeleteDC(dc);dc=nullptr;return false;}
            prev=SelectObject(dc,dib);
        }
        RECT r{0,0,w,h};
        if(FAILED(rt->BindDC(dc,&r)))return false;
        rt->SetDpi(96*dpi,96*dpi);
        rt->BeginDraw();rt->SetTransform(D2D1::Matrix3x2F::Translation(offset,offset));
        rt->Clear(D2D1::ColorF(0u,0));return true;
    }
    bool end(){
        if(FAILED(rt->EndDraw())){brush.Reset();rt.Reset();return false;}return true;
    }
    bool present(HWND window,BYTE opacity=255){
        RECT r{};GetWindowRect(window,&r);
        POINT p{r.left,r.top},zero{};SIZE sz{w,h};
        BLENDFUNCTION blend{AC_SRC_OVER,0,opacity,AC_SRC_ALPHA};
        return UpdateLayeredWindow(window,nullptr,&p,&sz,dc,&zero,0,&blend,ULW_ALPHA);
    }
    ID2D1Brush* color(UINT rgb,float alpha=1){
        brush->SetColor(D2D1::ColorF(rgb,clamp(alpha,0.f,1.f)));return brush.Get();
    }
    void fill(Rect r,float radius,UINT rgb,float a=1){
        rt->FillRoundedRectangle({r,radius,radius},color(rgb,a));
    }
    void border(Rect r,float radius,UINT rgb,float a=1,float thick=1){
        rt->DrawRoundedRectangle({r,radius,radius},color(rgb,a),thick);
    }
    void line(Pt from,Pt to,UINT rgb,float a=1,float thick=1){
        rt->DrawLine(from,to,color(rgb,a),thick);
    }
    IDWriteTextFormat* format(int size,int align,int face){
        auto& dw=graphics.dw;
        auto& fmt=graphics.formats[face*1000+size*3+align];
        if(!fmt){
            PCWSTR family=face==1?L"Microsoft YaHei UI":L"Segoe UI";
            if(face==2){
                ComPtr<IDWriteFontCollection> fonts;UINT index=0;BOOL found=FALSE;
                if(SUCCEEDED(dw->GetSystemFontCollection(&fonts)))fonts->FindFamilyName(L"Segoe Fluent Icons",&index,&found);
                family=found?L"Segoe Fluent Icons":L"Segoe MDL2 Assets";
            }
            winrt::check_hresult(dw->CreateTextFormat(family,nullptr,face==1?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"zh-CN",&fmt));
            fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            fmt->SetTextAlignment(align==0?DWRITE_TEXT_ALIGNMENT_CENTER:align<0?DWRITE_TEXT_ALIGNMENT_LEADING:DWRITE_TEXT_ALIGNMENT_TRAILING);
            fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            ComPtr<IDWriteInlineObject> dots;
            if(SUCCEEDED(dw->CreateEllipsisTrimmingSign(fmt.Get(),&dots)))fmt->SetTrimming(&trim,dots.Get());
        }
        return fmt.Get();
    }
    float textWidth(const wstring& str,int size,int face=0){
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        if(SUCCEEDED(graphics.dw->CreateTextLayout(str.c_str(),UINT(str.size()),format(size,-1,face),2048,64,&layout)))
            layout->GetMetrics(&metrics);
        return ceilf(metrics.width);
    }
    void text(const wstring& str,Rect r,UINT rgb,int size=12,float a=1,int align=0,int face=0){
        if(str.empty()||r.right<=r.left)return;
        rt->DrawTextW(str.c_str(),UINT(str.size()),format(size,align,face),r,color(rgb,a),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    ComPtr<ID2D1Bitmap> bitmap(const Pixels& img){
        ComPtr<ID2D1Bitmap> bm;
        if(!img.bytes.empty()){
            auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            rt->CreateBitmap({img.width,img.height},img.bytes.data(),img.width*4,props,&bm);
        }
        return bm;
    }
    void image(ID2D1Bitmap* bm,Rect bounds,float a,float corner=0){
        if(!bm)return;
        if(corner<=0){rt->DrawBitmap(bm,bounds,a);return;}
        ComPtr<ID2D1BitmapBrush> b;
        if(FAILED(rt->CreateBitmapBrush(bm,&b)))return;
        auto sz=bm->GetSize();
        b->SetTransform(D2D1::Matrix3x2F::Scale((bounds.right-bounds.left)/sz.width,(bounds.bottom-bounds.top)/sz.height)
            *D2D1::Matrix3x2F::Translation(bounds.left,bounds.top));
        b->SetOpacity(a);rt->FillRoundedRectangle({bounds,corner,corner},b.Get());
    }
};
inline Rect fit(Pt center,float maxW,float maxH,float w,float h,float factor=1){
    float k=min(maxW/max(w,1.f),maxH/max(h,1.f))*.5f*factor;
    return {center.x-w*k,center.y-h*k,center.x+w*k,center.y+h*k};
}
struct Palette {
    bool dark;
    UINT paper=dark?0x252628u:0xf8f9fau, ink=dark?0xf1f3f4u:0x232628u;
    UINT muted=dark?0xb9bdbfu:0x60676au, accent=dark?0x8adac8u:0x176f63u;
    UINT field=dark?0x181b1du:0xffffffu, danger=dark?0xffaaa3u:0xb43430u;
    void toggle(Canvas& c,float right,float y,bool on,bool hot)const{
        Rect track{right-36,y-10,right,y+10};
        if(on)c.fill(track,10,accent);
        else c.border(track,10,muted,.9f);
        float x=right-(on?10:26),r=hot?6.8f:6.f;
        c.fill({x-r,y-r,x+r,y+r},r,on?paper:muted);
    }
};
