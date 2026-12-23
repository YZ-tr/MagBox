#pragma once
#include "box.hpp"
constexpr float sw=320, sh=362;
inline int settingsHit(Pt p){
    if(p.x<19||p.x>sw-19)return -1;
    if(p.y>=18&&p.y<=54)return 0;
    if(p.y>=89&&p.y<122)return 1;
    if(p.y>=145&&p.y<179)return 2;
    if(p.y>=188&&p.y<348)return 3+int((p.y-188)/40);
    return -1;
}
inline void App::paintSettings(){
    PAINTSTRUCT ps{};HDC dc=BeginPaint(settings,&ps);
    RECT bounds{};GetClientRect(settings,&bounds);float scale=GetDpiForWindow(settings)/96.f;
    auto& c=settingsDraw;
    if(c.begin(bounds.right,bounds.bottom,scale)){
        Palette theme{dark};
        auto paper=theme.paper,ink=theme.ink,muted=theme.muted,accent=theme.accent;
        c.rt->Clear(D2D1::ColorF(paper));
        c.fill({20,18,sw-20,54},7,ink,.065f);
        constexpr PCWSTR modes[]={L"跟随系统",L"浅色",L"深色"};
        for(int i=0;i<3;++i){
            float step=(sw-40)/3,x=20+step*i;
            Rect r{x+3,21,x+step-3,51};
            if(i==s.theme)c.fill(r,5,dark?0x494b4e:0xffffff);
            c.text(modes[i],r,ink,13);
        }
        auto slider=[&](float y,PCWSTR label,const wstring& value,float t){
            c.text(label,{21,y-37,175,y-14},ink,13,1,-1);
            c.text(value,{174,y-37,sw-21,y-14},muted,13,1,1);
            float x=27+(sw-54)*t;
            c.fill({22,y-1.5f,sw-22,y+1.5f},1.5f,ink,.2f);
            c.fill({22,y-1.5f,x,y+1.5f},1.5f,accent);
            c.fill({x-8,y-8,x+8,y+8},8,paper);c.border({x-8,y-8,x+8,y+8},8,ink,.14f);
            c.fill({x-5.6f,y-5.6f,x+5.6f,y+5.6f},5.6f,accent);
        };
        slider(105,L"背景透明度",std::to_wstring(s.transparency)+L"%",s.transparency/55.f);
        slider(162,L"图标大小",std::to_wstring(s.size)+L" DIP",(s.size-32)/24.f);
        bool checks[]={s.names,s.locked,s.pinned,startup()};
        constexpr PCWSTR labels[]={L"显示文件名",L"锁定位置",L"始终置顶",L"开机自启动"};
        for(int i=0;i<4;++i){
            float y=208.f+i*40;bool on=checks[i];
            c.text(labels[i],{21,y-15,204,y+15},ink,13,1,-1);
            theme.toggle(c,sw-22,y,on,settingsHot==i+3);
        }
        if(settingsFocus>=0){
            float y=settingsFocus==0?36.f:settingsFocus==1?105.f:settingsFocus==2?162.f:208.f+(settingsFocus-3)*40;
            c.border({16,y-19,sw-16,y+19},6,accent,.75f);
        }
        if(c.end())BitBlt(dc,0,0,bounds.right,bounds.bottom,c.dc,0,0,SRCCOPY);
    }
    EndPaint(settings,&ps);
}
inline LRESULT App::preferences(HWND win,UINT msg,WPARAM wp,LPARAM lp){
    float scale=GetDpiForWindow(win)/96.f;
    Pt p{GET_X_LPARAM(lp)/scale,GET_Y_LPARAM(lp)/scale};
    auto slider=[&]{
        float frac=clamp((p.x-27)/(sw-54),0.f,1.f);
        if(settingsPress==1)s.transparency=px(frac*55);
        else s.size=32+px(frac*24);
        changed();layout();InvalidateRect(win,nullptr,FALSE);
    };
    switch(msg){
    case WM_PAINT:if(settings){paintSettings();return 0;}break;
    case WM_ERASEBKGND:return TRUE;
    case WM_CLOSE:DestroyWindow(win);return 0;
    case WM_DESTROY:
        settings=nullptr;settingsDraw.freeDib();settingsDraw.rt.Reset();settingsDraw.brush.Reset();save();return 0;
    case WM_DPICHANGED:{
        auto r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(win,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);
        return 0;}
    case WM_MOUSEMOVE:{
        int i=settingsHit(p);
        if(i!=settingsHot){settingsHot=i;InvalidateRect(win,nullptr,FALSE);}
        if(i>=0)SetCursor(LoadCursorW(nullptr,IDC_HAND));
        if(settingsPress==1||settingsPress==2)slider();
        return 0;}
    case WM_LBUTTONDOWN:
        settingsFocus=-1;settingsPress=settingsHit(p);
        if(settingsPress>=0)SetCapture(win);
        if(settingsPress==1||settingsPress==2)slider();
        InvalidateRect(win,nullptr,FALSE);return 0;
    case WM_LBUTTONUP:{
        int i=settingsPress;settingsPress=-1;ReleaseCapture();
        if(i==settingsHit(p)&&i>=0){
            if(!i){s.theme=clamp(int((p.x-20)*3/(sw-40)),0,2);apply();changed();}
            else if(i>=3)toggle(i);
        }
        return 0;}
    case WM_CAPTURECHANGED:settingsPress=-1;return 0;
    case WM_KEYDOWN:{
        int sign=wp==VK_LEFT||wp==VK_DOWN?-1:1;
        if(wp==VK_ESCAPE){DestroyWindow(win);return 0;}
        if(wp==VK_TAB)settingsFocus=settingsFocus<0?0:(settingsFocus+(GetKeyState(VK_SHIFT)<0?6:1))%7;
        else if((wp==VK_SPACE||wp==VK_RETURN)&&settingsFocus>=3)toggle(settingsFocus);
        else if(wp==VK_LEFT||wp==VK_RIGHT||wp==VK_DOWN||wp==VK_UP){
            if(settingsFocus==0)s.theme=(s.theme+sign+3)%3;
            else if(settingsFocus==1)s.transparency=clamp(s.transparency+sign,0,55);
            else if(settingsFocus==2)s.size=clamp(s.size+sign,32,56);
            apply();changed();
        }
        InvalidateRect(win,nullptr,FALSE);return 0;}
    }
    return DefWindowProcW(win,msg,wp,lp);
}
inline void App::showSettings(){
    if(settings){SetForegroundWindow(settings);return;}
    RECT r{};GetWindowRect(hwnd,&r);
    auto area=workArea(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST));
    DWORD style=WS_CAPTION|WS_SYSMENU;
    RECT size{0,0,px(sw*dpi),px(sh*dpi)};
    AdjustWindowRectExForDpi(&size,style,FALSE,0,GetDpiForWindow(hwnd));
    int width=size.right-size.left,height=size.bottom-size.top;
    int x=max(area.left,min(area.right-width,(r.left+r.right-width)/2));
    int y=max(area.top,min(area.bottom-height,(r.top+r.bottom-height)/2));
    settingsFocus=-1;
    auto caption=s.name+L" · 外观设置";
    settings=CreateWindowExW(0,L"MagBox.Options",caption.c_str(),style,x,y,width,height,hwnd,
        nullptr,GetModuleHandleW(nullptr),this);
    if(!settings)return;
    BOOL on=dark;DwmSetWindowAttribute(settings,DWMWA_USE_IMMERSIVE_DARK_MODE,&on,sizeof(on));
    ShowWindow(settings,SW_SHOW);SetForegroundWindow(settings);
}
