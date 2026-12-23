#pragma once
#include "popup.hpp"

struct BoxDialog {
    App& owner;
    MenuId action;
    wstring name=owner.s.name;
    bool show=action!=NewBox&&owner.s.showName;
    std::set<wstring,LessPath> taken;
    Palette t{owner.dark};
    Canvas canvas{desktop->graphics};
    float scale=1;
    float width=340;
    float height=action==DeleteBox?178.f:211.f;
    HWND dlg=nullptr,input=nullptr,hover=nullptr;
    HFONT font=nullptr;
    HBRUSH background=nullptr;
    wstring issue;
    BoxDialog(App& app,MenuId command):owner(app),action(command){}
    ~BoxDialog(){DeleteObject(font);DeleteObject(background);}
    static COLORREF rgb(UINT v){return RGB(v>>16,(v>>8)&255,v&255);}
    PCWSTR title()const{return action==NewBox?L"新建文件盒":action==RenameBox?L"重命名文件盒":L"删除文件盒";}
    PCWSTR accept()const{return action==NewBox?L"创建":action==RenameBox?L"保存":L"删除";}
    void layout(POINT pos){
        scale=GetDpiForWindow(dlg)/96.f;
        auto put=[&](int id,float x,float y,float w,float h){
            SetWindowPos(GetDlgItem(dlg,id),nullptr,px(x*scale),px(y*scale),px(w*scale),px(h*scale),SWP_NOZORDER|SWP_NOACTIVATE);
        };
        SetWindowPos(dlg,nullptr,pos.x,pos.y,px(width*scale),px(height*scale),SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
        if(action!=DeleteBox){
            HFONT next=CreateFontW(-px(14*scale),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
            SendMessageW(input,WM_SETFONT,WPARAM(next),FALSE);
            DeleteObject(font);font=next;
            SendMessageW(input,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
            put(1001,32,60,width-64,21);
            put(1002,18,104,width-36,36);
        }
        put(IDCANCEL,width-184,height-57,78,38);
        put(IDOK,width-98,height-57,78,38);
        RedrawWindow(dlg,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void validate(){
        wchar_t buf[33]{};GetWindowTextW(input,buf,33);
        name=boxName(buf);
        issue=name.empty()?L"请输入文件盒名称":taken.contains(name)?L"已有同名文件盒":L"";
        EnableWindow(GetDlgItem(dlg,IDOK),issue.empty());
        InvalidateRect(dlg,nullptr,FALSE);
    }
    void paint(HWND h){
        RECT r{};GetClientRect(h,&r);
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
        auto& c=canvas;
        if(c.begin(r.right,r.bottom,scale)){
            float w=r.right/scale,b=r.bottom/scale;
            c.rt->Clear(D2D1::ColorF(t.paper));
            if(h==dlg){
                c.text(title(),{22,15,width-22,41},t.ink,16,1,-1,1);
                if(action==DeleteBox){
                    c.text(L"确认删除“"+name+L"”？",{22,48,width-22,73},t.ink,14,1,-1);
                    c.text(L"将移除 "+std::to_wstring(owner.count())+L" 个引用，原文件会保留。",{22,74,width-22,99},t.muted,13,1,-1);
                }else{
                    bool focused=GetFocus()==input;
                    Rect field{22,51,width-22,90};
                    c.fill(field,8,t.field);
                    c.border(field,8,!issue.empty()?t.danger:focused?t.accent:t.ink,focused||!issue.empty()?1.f:.2f,focused?1.5f:1);
                    c.text(issue,{154,15,width-22,41},t.danger,12,1,1);
                }
            }else{
                int id=GetDlgCtrlID(h);
                bool hot=hover==h,down=SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED;
                bool focus=GetFocus()==h&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);
                Rect area{2,2,w-2,b-2};
                if(id==1002){
                    c.text(L"在文件盒上显示名称",{4,0,w-54,b},t.ink,13,1,-1);
                    t.toggle(c,w-5,b/2,SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED,hot);
                }else{
                    bool primary=id==IDOK,enabled=IsWindowEnabled(h);
                    UINT fill=action==DeleteBox?t.danger:t.accent;
                    if(primary&&enabled)c.fill(area,7,fill,down?.74f:hot?.89f:1.f);
                    else{
                        c.fill(area,7,t.ink,down?.125f:hot?.09f:.05f);
                        c.border(area,7,t.ink,.1f);
                    }
                    c.text(primary?accept():L"取消",area,primary&&enabled?t.paper:t.ink,13,enabled?1.f:.38f);
                }
                if(focus)c.border({.5f,.5f,w-.5f,b-.5f},8,t.accent,.85f);
            }
            if(c.end())BitBlt(dc,0,0,r.right,r.bottom,c.dc,0,0,SRCCOPY);
        }
        EndPaint(h,&ps);
    }
    void editMenu(POINT pt){
        if(pt.x==-1&&pt.y==-1){GetCaretPos(&pt);pt.y+=px(20*scale);ClientToScreen(input,&pt);}
        DWORD a=0,b=0;
        SendMessageW(input,EM_GETSEL,WPARAM(&a),LPARAM(&b));
        Popup menu(t.dark,154);
        menu.add(WM_UNDO,L"撤销",0xe7a7,false,SendMessageW(input,EM_CANUNDO,0,0)!=0);
        menu.gap();
        menu.add(WM_CUT,L"剪切",0xe8c6,false,a!=b);
        menu.add(WM_COPY,L"复制",0xe8c8,false,a!=b);
        menu.add(WM_PASTE,L"粘贴",0xe77f,false,IsClipboardFormatAvailable(CF_UNICODETEXT));
        menu.add(WM_CLEAR,L"删除",0xe74d,false,a!=b);
        menu.gap();
        menu.add(EM_SETSEL,L"全选",0xe8b3,false,GetWindowTextLengthW(input)>0);
        int command=menu.run(dlg,pt);
        if(GetActiveWindow()==dlg)SetFocus(input);
        if(command)SendMessageW(input,command,0,command==EM_SETSEL?-1:0);
    }
    static LRESULT CALLBACK button(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref){
        auto& d=*reinterpret_cast<BoxDialog*>(ref);
        switch(m){
        case WM_ERASEBKGND:return TRUE;
        case WM_PAINT:d.paint(h);return 0;
        case WM_SETCURSOR:SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;
        case WM_MOUSEMOVE:
            if(d.hover!=h){
                TRACKMOUSEEVENT e{sizeof(e),TME_LEAVE,h,0};TrackMouseEvent(&e);
                d.hover=h;InvalidateRect(h,nullptr,FALSE);
            }
            break;
        case WM_MOUSELEAVE:if(d.hover==h)d.hover=nullptr;InvalidateRect(h,nullptr,FALSE);break;
        case WM_ENABLE:case WM_SETFOCUS:case WM_KILLFOCUS:case WM_UPDATEUISTATE:
        case BM_SETSTATE:case BM_SETCHECK:case BM_SETSTYLE:{
            auto result=DefSubclassProc(h,m,w,l);
            InvalidateRect(h,nullptr,FALSE);return result;}
        }
        return DefSubclassProc(h,m,w,l);
    }
    static LRESULT CALLBACK editProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref){
        if(m==WM_CONTEXTMENU){
            reinterpret_cast<BoxDialog*>(ref)->editMenu({GET_X_LPARAM(l),GET_Y_LPARAM(l)});return 0;
        }
        return DefSubclassProc(h,m,w,l);
    }
    void init(){
        SetDialogDpiChangeBehavior(dlg,DDC_DISABLE_ALL,DDC_DISABLE_ALL);
        BOOL dark=t.dark;
        DwmSetWindowAttribute(dlg,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
        DWM_WINDOW_CORNER_PREFERENCE corner=DWMWCP_ROUND;
        DwmSetWindowAttribute(dlg,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof(corner));
        MARGINS shadow{1,1,1,1};DwmExtendFrameIntoClientArea(dlg,&shadow);
        SetWindowTextW(dlg,title());
        SetDlgItemTextW(dlg,IDOK,accept());
        for(int id:{IDOK,IDCANCEL,1002})SetWindowSubclass(GetDlgItem(dlg,id),button,1,DWORD_PTR(this));
        input=GetDlgItem(dlg,1001);
        if(action==DeleteBox){
            ShowWindow(input,SW_HIDE);ShowWindow(GetDlgItem(dlg,1002),SW_HIDE);
            SendMessageW(dlg,DM_SETDEFID,IDCANCEL,0);
        }else{
            background=CreateSolidBrush(rgb(t.field));
            SetWindowSubclass(input,editProc,1,DWORD_PTR(this));
            SendMessageW(input,EM_SETLIMITTEXT,32,0);
            SetWindowTextW(input,name.c_str());
            CheckDlgButton(dlg,1002,show?BST_CHECKED:BST_UNCHECKED);
            validate();
        }
        RECT parent{};GetWindowRect(owner.hwnd,&parent);
        auto work=workArea(MonitorFromWindow(owner.hwnd,MONITOR_DEFAULTTONEAREST));
        if(action==DeleteBox)width=min((work.right-work.left)/owner.dpi,
            max(width,46+canvas.textWidth(L"确认删除“"+name+L"”？",14)));
        int w=px(width*owner.dpi),h=px(height*owner.dpi);
        LONG x=max(work.left,min(work.right-w,(parent.left+parent.right-w)/2));
        LONG y=max(work.top,min(work.bottom-h,(parent.top+parent.bottom-h)/2));
        SetWindowPos(dlg,HWND_TOP,x,y,w,h,SWP_NOACTIVATE|SWP_FRAMECHANGED);
        layout({x,y});
        if(action==DeleteBox)SetFocus(GetDlgItem(dlg,IDCANCEL));
        else{SetFocus(input);SendMessageW(input,EM_SETSEL,0,-1);}
    }
    INT_PTR handle(UINT m,WPARAM w,LPARAM l){
        switch(m){
        case WM_NCCALCSIZE:SetWindowLongPtrW(dlg,DWLP_MSGRESULT,0);return TRUE;
        case WM_NCHITTEST:{
            POINT pt{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(dlg,&pt);
            SetWindowLongPtrW(dlg,DWLP_MSGRESULT,pt.y<px(44*scale)?HTCAPTION:HTCLIENT);return TRUE;}
        case WM_NCLBUTTONDBLCLK:case WM_NCRBUTTONUP:return TRUE;
        case WM_DPICHANGED:{auto r=reinterpret_cast<RECT*>(l);layout({r->left,r->top});return TRUE;}
        case WM_ERASEBKGND:return TRUE;
        case WM_PAINT:paint(dlg);return TRUE;
        case WM_CTLCOLOREDIT:
            SetBkColor(HDC(w),rgb(t.field));SetTextColor(HDC(w),rgb(t.ink));return INT_PTR(background);
        case WM_CLOSE:EndDialog(dlg,IDCANCEL);return TRUE;
        case WM_COMMAND:
            if(LOWORD(w)==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
            if(LOWORD(w)==IDOK){
                if(action!=DeleteBox){
                    validate();if(!issue.empty())return TRUE;
                    show=IsDlgButtonChecked(dlg,1002)==BST_CHECKED;
                }
                EndDialog(dlg,IDOK);return TRUE;
            }
            if(LOWORD(w)==1001){
                if(HIWORD(w)==EN_CHANGE)validate();
                if(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS)InvalidateRect(dlg,nullptr,FALSE);
            }
            break;
        }
        return FALSE;
    }
    static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        auto model=reinterpret_cast<BoxDialog*>(GetWindowLongPtrW(h,DWLP_USER));
        try{
            if(m==WM_INITDIALOG){
                model=reinterpret_cast<BoxDialog*>(l);
                SetWindowLongPtrW(h,DWLP_USER,l);model->dlg=h;model->init();return FALSE;
            }
            return model?model->handle(m,w,l):FALSE;
        }catch(...){EndDialog(h,-1);return TRUE;}
    }
    bool run(){
        desktop->modal=true;
        auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),owner.hwnd,proc,LPARAM(this));
        desktop->modal=false;
        if(result==-1)notice(owner.hwnd,L"无法打开文件盒操作窗口。");
        return result==IDOK;
    }
};
