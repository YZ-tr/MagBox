#pragma once
#include "view.hpp"
#include "input.hpp"
#include "commands.hpp"
#include "preferences.hpp"

inline void App::apply(){
    animate=animationEnabled();dark=s.dark();
    backdrop.setup();
    SetWindowPos(hwnd,s.pinned||desktopRaised?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,
        SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE);
    backdrop.sync(hwnd,dpi);
    hover=-1;layout();
    if(settings){
        BOOL on=dark;DwmSetWindowAttribute(settings,DWMWA_USE_IMMERSIVE_DARK_MODE,&on,sizeof(on));
        InvalidateRect(settings,nullptr,FALSE);
    }
}
inline void App::reveal(){
    if(IsIconic(hwnd))ShowWindow(hwnd,SW_SHOWNOACTIVATE);
    SetWindowPos(hwnd,s.pinned||desktopRaised?HWND_TOPMOST:HWND_TOP,0,0,0,0,
        SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    backdrop.sync(hwnd,dpi);layout(false,true);
}
inline void App::place(bool initial){
    auto mon=MonitorFromPoint({s.x,s.y},MONITOR_DEFAULTTONEAREST);
    if(s.x==INT_MIN||s.y==INT_MIN)mon=MonitorFromPoint({},MONITOR_DEFAULTTOPRIMARY);
    RECT work=workArea(mon);
    dpi=monitorScale(mon);
    int width=min(int(work.right-work.left),px(s.w*dpi));
    int height=min(int(work.bottom-work.top),px(s.h*dpi));
    int x=clamp(s.x==INT_MIN?int(work.right)-width-px(32*dpi):s.x,int(work.left),int(work.right)-width);
    int y=clamp(s.y==INT_MIN?int(work.top)+px(48*dpi):s.y,int(work.top),int(work.bottom)-height);
    int b=px(pad*dpi);
    SetWindowPos(hwnd,s.pinned?HWND_TOPMOST:HWND_BOTTOM,x-b,y-b,width+2*b,height+2*b,
        SWP_NOACTIVATE|(initial?0:SWP_NOZORDER));
    geometry();
}
inline void App::geometry(){
    if(IsIconic(hwnd))return;
    RECT r{};GetWindowRect(hwnd,&r);
    int b=px(pad*dpi);
    s.x=r.left+b;s.y=r.top+b;
    float w=max(160.f,(r.right-r.left-2*b)/dpi),h=max(160.f,(r.bottom-r.top-2*b)/dpi);
    if(s.w!=w||s.h!=h){
        s.w=w;s.h=h;layout();constrainPan();
    }
    if(ready)changed();
}
inline LRESULT App::message(UINT msg,WPARAM wp,LPARAM lp){
    if(msg==showMessage){reveal();return 0;}
    if(msg==taskbarCreated){if(desktop->boxes.front().get()==this)tray(true);SetTimer(hwnd,DesktopDelay,180,nullptr);return 0;}
    POINT client{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    switch(msg){
    case WM_COMMAND:
        if(desktop->source||desktop->modal||receiving||desktop->closing)return 0;
        switch(LOWORD(wp)){
        case 14:showSettings();break;
        case NewBox:case RenameBox:desktop->edit(*this,LOWORD(wp)==NewBox);break;
        case ShowName:s.showName=!s.showName;cancelTip();hover=-1;layout();changed();break;
        case DeleteBox:desktop->erase(*this);break;
        }
        return 0;
    case WM_CANCELMODE:
        if(menuOpen&&GetCapture()&&GetCapture()!=hwnd)PostMessageW(GetCapture(),WM_CANCELMODE,0,0);
        break;
    case WM_ERASEBKGND:return TRUE;
    case WM_PAINT:
        ValidateRect(hwnd,nullptr);
        if(ready&&!IsIconic(hwnd))paint();
        return 0;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_NCHITTEST:{
        auto p=screen(client);
        float dx=max({22.f-p.x,p.x-s.w+22,0.f}),dy=max({22.f-p.y,p.y-s.h+22,0.f});
        return dx*dx+dy*dy>24*24?HTTRANSPARENT:HTCLIENT;}
    case WM_SETCURSOR:{
        POINT pt{};GetCursorPos(&pt);auto p=screen(pt);
        int side=GetCapture()==hwnd?resize:edge(p);
        auto icon=IDC_ARROW;
        if(side==1||side==2)icon=IDC_SIZEWE;
        else if(side==4||side==8)icon=IDC_SIZENS;
        else if(side==5||side==10)icon=IDC_SIZENWSE;
        else if(side==6||side==9)icon=IDC_SIZENESW;
        else if(preview.index>=0){
            if(contains(closeButton(),p))icon=IDC_HAND;
            else if(preview.zoom>1)icon=IDC_SIZEALL;
        }else if(hit(p)>=0)icon=IDC_HAND;
        SetCursor(LoadCursorW(nullptr,icon));return TRUE;}
    case WM_MOUSEMOVE:motion(client);return 0;
    case WM_MOUSELEAVE:tracking=false;hover=-1;cancelTip();frame();return 0;
    case WM_LBUTTONDOWN:button(true,client);return 0;
    case WM_LBUTTONUP:button(false,client);return 0;
    case WM_CAPTURECHANGED:pressed=-1;pan=false;resize=0;frame();return 0;
    case WM_MBUTTONUP:
        if(preview.index>=0)closePreview();else previewImage(hit(local(client)));
        return 0;
    case WM_RBUTTONUP: {
        int i=valid(preview.index)?preview.index:hit(local(client));
        ClientToScreen(hwnd,&client);menu(client,i);return 0;}
    case WM_MOUSEWHEEL:{
        float steps=GET_WHEEL_DELTA_WPARAM(wp)/float(WHEEL_DELTA);
        if(valid(preview.index)){
            preview.opened=0;
            float prev=preview.zoom;preview.zoom=clamp(prev*powf(1.22f,steps),1.f,5.f);
            Pt p=screen(client);
            float t=preview.zoom/prev;
            preview.offset={(p.x-s.w/2)*(1-t)+preview.offset.x*t,(p.y-s.h/2-4)*(1-t)+preview.offset.y*t};
            constrainPan();redraw();
        }else scrollBy(-steps*Grid(s).row);
        return 0;}
    case WM_KEYDOWN:if(wp==VK_ESCAPE && valid(preview.index))closePreview();return 0;
    case WM_WINDOWPOSCHANGED:
        if(ready){
            auto p=reinterpret_cast<WINDOWPOS*>(lp);
            if(!(p->flags&SWP_NOMOVE)||!(p->flags&SWP_NOSIZE))geometry();
            backdrop.sync(hwnd,dpi);
        }
        break;
    case WM_DPICHANGED:{
        dpi=HIWORD(wp)/96.f;
        auto r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);
        layout();return 0;}
    case WM_DISPLAYCHANGE:SetTimer(hwnd,Screen,400,nullptr);return 0;
    case WM_SETTINGCHANGE:
        if(wp==SPI_SETWORKAREA)SetTimer(hwnd,Screen,400,nullptr);
        [[fallthrough]];
    case WM_THEMECHANGED:case WM_DWMCOMPOSITIONCHANGED:if(ready)apply();return 0;
    case desktopMessage:
        if(isDesktop())SetTimer(hwnd,DesktopDelay,170,nullptr);
        else if(desktopRaised && GetForegroundWindow()!=hwnd){
            desktopRaised=false;
            if(!s.pinned){
                SetWindowPos(hwnd,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                if(GetForegroundWindow()!=settings)
                    SetWindowPos(hwnd,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            }
        }
        return 0;
    case mediaMessage:receive();return 0;
    case trayMessage:{
        POINT pt{};GetCursorPos(&pt);
        if(lp==WM_LBUTTONUP)desktop->revealAll();
        if(lp==WM_RBUTTONUP)menu(pt,-1,true);
        return 0;}
    case WM_TIMER:
        switch(wp){
        case Frame:redraw();break;
        case Save:save();break;
        case Bar:KillTimer(hwnd,Bar);barAlpha=0;redraw();break;
        case DesktopDelay:
            KillTimer(hwnd,DesktopDelay);
            if(isDesktop()){desktopRaised=true;reveal();}
            break;
        case Screen:KillTimer(hwnd,Screen);place(false);layout();break;
        case Scroll:if(receiving){scrollBy(edgeScroll*12.f);updateDrop(dropAt);}break;
        case Tip:tip(hover);break;
        }
        return 0;
    case WM_QUERYENDSESSION:save();return TRUE;
    case WM_ENDSESSION:if(wp)save();return 0;
    case WM_CLOSE:desktop->quit();return 0;
    case WM_DESTROY:
        ready=false;
        RevokeDragDrop(hwnd);desktop->media.detach(hwnd);backdrop.clear();return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
inline App* ownerOf(HWND h,UINT msg,LPARAM lp){
    if(msg==WM_NCCREATE){
        auto data=reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(data->lpCreateParams));
    }
    return reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
}
inline LRESULT CALLBACK boxProc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto raw=ownerOf(h,m,l);
    if(!raw||!raw->hwnd)return DefWindowProcW(h,m,w,l);
    auto app=raw->shared_from_this();
    try{return app->message(m,w,l);}
    catch(...){return DefWindowProcW(h,m,w,l);}
}
inline LRESULT CALLBACK settingsProc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto raw=ownerOf(h,m,l);
    if(!raw)return DefWindowProcW(h,m,w,l);
    auto app=raw->shared_from_this();
    try{return app->preferences(h,m,w,l);}
    catch(...){return DefWindowProcW(h,m,w,l);}
}
inline void CALLBACK foreground(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD){
    if(desktop&&!desktop->closing)for(auto& box:desktop->boxes)
        if(box->ready)PostMessageW(box->hwnd,desktopMessage,0,0);
}
inline int Desktop::run(HINSTANCE instance){
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"MagBox.Native";wc.lpfnWndProc=boxProc;
    if(!RegisterClassExW(&wc))return 1;
    wc.lpszClassName=L"MagBox.Options";wc.lpfnWndProc=settingsProc;
    if(!RegisterClassExW(&wc))return 1;
    wc.lpszClassName=L"MagBox.Menu";wc.lpfnWndProc=Popup::proc;
    if(!RegisterClassExW(&wc))return 1;
    media.start();
    auto states=store.load();
    for(auto& state:states)if(!spawn(std::move(state),false)){
        dirty=false;quit();return 1;
    }
    boxes.front()->tray(true);
    hook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foreground,0,0,WINEVENT_OUTOFCONTEXT);
    if(store.recovered){changed();save();}
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return int(msg.wParam);
}
inline bool App::createWindow(bool newlyCreated){
    auto instance=GetModuleHandleW(nullptr);
    hwnd=CreateWindowExW((s.pinned?WS_EX_TOPMOST:0)|WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"MagBox.Native",s.name.c_str(),WS_POPUP,
        0,0,1,1,nullptr,nullptr,instance,this);
    if(!hwnd)return false;
    draw.init();desktop->media.attach(hwnd);
    place(true);ready=true;
    backdrop.setup();layout();paint();
    if(FAILED(RegisterDragDrop(hwnd,&drop)))notice(hwnd,L"Windows 未能注册拖放，请退出后以普通用户身份重新启动。");
    ShowWindow(hwnd,SW_SHOWNOACTIVATE);
    SetWindowPos(hwnd,s.pinned?HWND_TOPMOST:HWND_BOTTOM,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_SHOWWINDOW|SWP_NOACTIVATE);
    backdrop.sync(hwnd,dpi);
    if(isDesktop())SetTimer(hwnd,DesktopDelay,170,nullptr);
    if(newlyCreated)reveal();
    return true;
}
#include "desktop.hpp"
