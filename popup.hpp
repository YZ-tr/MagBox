#pragma once
#include "box.hpp"

// The popup lives on the caller's stack. Keep dispatching the UI thread's
// messages while tracking so preview decoding and deferred saves continue.
class Popup {
    struct Row {
        int id;
        wstring label;
        wchar_t icon;
        bool checked,enabled,danger;
        float y,h;
    };
    vector<Row> rows;
    Palette t;
    Canvas c{desktop->graphics};
    HWND win=nullptr;
    float dpi=1,width=208,height=0,total=0,scroll=0;
    static constexpr float inset=7,row=32;
    int hot=-1,pressed=-1,result=0;
    bool done=false,keyboard=false;
    uint64 opened=0;
    float direction=1;
    POINT keyCursor{};
    void draw(){
        if(!c.begin(px((width+2*pad)*dpi),px((height+2*pad)*dpi),dpi,pad)){finish();return;}
        float animPhase=motion::phase(tick(),opened,165);
        if(animPhase<1){
            float shift=direction*px(5*dpi*(1-motion::pop(animPhase,1.85f)))/dpi;
            c.rt->SetTransform(D2D1::Matrix3x2F::Translation(pad,pad+shift));
        }else if(opened){
            KillTimer(win,Frame);opened=0;
        }
        for(int i=10;i>0;--i){
            float d=float(i);
            c.fill({-d,2-d,width+d,height+2+d},13+d,0x000000,(11-i)*.003f);
        }
        c.fill({0,0,width,height},13,t.paper);
        c.border({.5f,.5f,width-.5f,height-.5f},12.5f,t.ink,.13f);
        c.rt->PushAxisAlignedClip({0,inset,width,height-inset},D2D1_ANTIALIAS_MODE_ALIASED);
        for(int i=0;i<int(rows.size());++i){
            auto& r=rows[i];
            float y=inset+r.y-scroll,b=y+r.h,mid=(y+b)/2;
            if(b<=inset||y>=height-inset)continue;
            if(r.label.empty()){
                c.line({16,mid},{width-16,mid},t.ink,.11f);continue;
            }
            if(!r.id){
                c.text(r.label,{17,y,width-16,b},t.muted,12,1,-1,1);continue;
            }
            float opacity=r.enabled?1.f:.38f;
            UINT ink=r.danger?t.danger:t.ink;
            if(i==hot)c.fill({inset,y,width-inset,b},7,r.danger?t.danger:t.accent,
                (i==pressed?.17f:.095f)+(t.dark?.04f:0));
            UINT icon=r.danger?t.danger:i==hot||r.checked?t.accent:t.muted;
            c.text(wstring(1,r.icon),{12,y,37,b},icon,15,opacity,0,2);
            c.text(r.label,{43,y,width-(r.checked?38:16),b},ink,13,opacity,-1);
            if(r.checked)c.text(L"\xe73e",{width-37,y,width-12,b},t.accent,14,1,0,2);
        }
        c.rt->PopAxisAlignedClip();
        float view=height-inset*2;
        if(total>view){
            float len=max(16.f,view*view/total),y=inset+(view-len)*scroll/(total-view);
            c.fill({width-5,y,width-2,y+len},1.5f,t.muted,.5f);
        }
        BYTE opacity=BYTE(255-94*(1-min(1.f,animPhase*2.4f)));
        if(!c.end()||!c.present(win,opacity))finish();
    }
    int hit(float x,float y)const{
        if(x<inset||x>=width-inset||y<inset||y>=height-inset)return -1;
        y+=scroll-inset;
        for(int i=0;i<int(rows.size());++i){
            auto& r=rows[i];
            if(r.enabled&&y>=r.y&&y<r.y+r.h)return i;
        }
        return -1;
    }
    void finish(int id=0){
        if(done)return;
        result=id;done=true;
        PostMessageW(win,WM_NULL,0,0);
    }
    void navigate(int direction,bool restart){
        keyboard=GetCursorPos(&keyCursor)!=FALSE;
        int n=int(rows.size()),i=hot;
        if(restart||i<0)i=direction>0?n-1:0;
        for(int j=0;j<n;++j){
            i=(i+direction+n)%n;
            if(!rows[i].enabled)continue;
            hot=i;
            scroll=clamp(scroll,max(0.f,rows[i].y+row-height+2*inset),rows[i].y);
            draw();return;
        }
    }
    LRESULT message(UINT m,WPARAM w,LPARAM l){
        float x=GET_X_LPARAM(l)/dpi-pad,y=GET_Y_LPARAM(l)/dpi-pad;
        switch(m){
        case WM_TIMER:if(w==Frame)draw();return 0;
        case WM_SETTINGCHANGE:if(!animationEnabled()){KillTimer(win,Frame);opened=0;draw();}break;
        case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:
        case WM_CLOSE:case WM_DISPLAYCHANGE:case WM_DESTROY:case WM_MBUTTONDOWN:
            finish();return 0;
        case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE)finish();break;
        case WM_MOUSEMOVE:{
            // Layered-window updates can generate a mouse move even if the
            // pointer hasn't moved. Keep the keyboard selection in that case.
            POINT cursor{};
            if(keyboard&&GetCursorPos(&cursor)&&cursor.x==keyCursor.x&&cursor.y==keyCursor.y)return 0;
            keyboard=false;
            int i=hit(x,y);
            if(hot!=i){hot=i;draw();}
            return 0;}
        case WM_RBUTTONDOWN:case WM_LBUTTONDOWN:
            if(opened){KillTimer(win,Frame);opened=0;}
            keyboard=false;
            if(x<0||x>=width||y<0||y>=height)finish();
            else{hot=pressed=hit(x,y);draw();}
            return 0;
        case WM_RBUTTONUP:case WM_LBUTTONUP:
            if(pressed>=0&&pressed==hit(x,y))finish(rows[pressed].id);
            else{pressed=-1;draw();}
            return 0;
        case WM_MOUSEWHEEL:
            keyboard=false;
            scroll=clamp(scroll-row*3*GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA,0.f,max(0.f,total-height+2*inset));
            hot=pressed=-1;draw();return 0;
        case WM_SYSKEYDOWN:finish();return 0;
        case WM_KEYDOWN:
            if(w==VK_ESCAPE)finish();
            else if(w==VK_DOWN||w==VK_HOME)navigate(1,w==VK_HOME);
            else if(w==VK_UP||w==VK_END)navigate(-1,w==VK_END);
            else if((w==VK_RETURN||w==VK_SPACE)&&hot>=0)finish(rows[hot].id);
            return 0;
        }
        return DefWindowProcW(win,m,w,l);
    }
public:
    explicit Popup(bool dark,float w=208):t{dark},width(w){}
    void add(int id,const wstring& label,wchar_t icon,bool checked=false,bool enabled=true,bool danger=false){
        float h=label.empty()?11.f:row;
        rows.push_back({id,label,icon,checked,enabled&&id!=0,danger,total,h});total+=h;
    }
    void gap(){add(0,L"",0);}
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        auto self=reinterpret_cast<Popup*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!self)return DefWindowProcW(h,m,w,l);
        try{return self->message(m,w,l);}
        catch(...){self->finish();return 0;}
    }
    int run(HWND owner,POINT pt){
        auto monitor=MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST);
        auto work=workArea(monitor);
        dpi=monitorScale(monitor);
        // Size to actual box names so equally prefixed names stay distinguishable.
        for(auto& r:rows){
            if(r.id>=BoxBase)width=max(width,60+c.textWidth(r.label,13));
            if(!r.id&&!r.label.empty())width=max(width,34+c.textWidth(r.label,12,1));
        }
        width=min(width,(work.right-work.left)/dpi-8);
        height=min(total+2*inset,max(row+2*inset,(work.bottom-work.top)/dpi-8));
        int w=px(width*dpi),h=px(height*dpi),margin=px(4*dpi);
        int x=pt.x,y=pt.y;
        if(x+w>work.right-margin)x-=w;
        if(y+h>work.bottom-margin&&y-h>=work.top+margin)y-=h;
        x=max(work.left+margin,min(work.right-margin-w,LONG(x)));
        y=max(work.top+margin,min(work.bottom-margin-h,LONG(y)));
        win=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"MagBox.Menu",L"MagBox",WS_POPUP,
            x-px(pad*dpi),y-px(pad*dpi),1,1,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!win)return 0;
        SetWindowLongPtrW(win,GWLP_USERDATA,LONG_PTR(this));
        try{
            direction=pt.y>y+h/2?1.f:-1.f;
            if(animationEnabled()&&SetTimer(win,Frame,15,nullptr))opened=tick();
            draw();
            if(done){DestroyWindow(win);return 0;}
            ShowWindow(win,SW_SHOW);
            SetForegroundWindow(win);SetFocus(win);SetCapture(win);
            MSG msg{};
            while(!done){
                int status=GetMessageW(&msg,nullptr,0,0);
                if(status<=0){if(!status)PostQuitMessage(int(msg.wParam));break;}
                if(msg.hwnd==owner&&msg.message==WM_CANCELMODE)finish();
                if(msg.hwnd!=win&&(msg.message==WM_LBUTTONDOWN||msg.message==WM_RBUTTONDOWN))finish();
                if(!done){TranslateMessage(&msg);DispatchMessageW(&msg);}
            }
        }catch(...){result=0;}
        if(GetCapture()==win)ReleaseCapture();
        DestroyWindow(win);
        return result;
    }
};
