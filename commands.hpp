#pragma once
#include "popup.hpp"

inline void App::cancelTip(){
    KillTimer(hwnd,Tip);
    if(!tooltip||tipText.empty())return;
    TOOLINFOW t{};t.cbSize=sizeof(t);t.hwnd=hwnd;t.uId=1;
    SendMessageW(tooltip,TTM_TRACKACTIVATE,FALSE,LPARAM(&t));tipText.clear();
}
inline void App::tip(int i){
    cancelTip();
    if((!valid(i)&&s.showName)||activeDrag||receiving||menuOpen||preview.index>=0||GetCapture())return;
    if(!tooltip){
        tooltip=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,TOOLTIPS_CLASSW,nullptr,
            WS_POPUP|TTS_NOPREFIX|TTS_ALWAYSTIP,0,0,0,0,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(tooltip,TTM_SETMAXTIPWIDTH,0,px(380*dpi));
    }
    TOOLINFOW t{};t.cbSize=sizeof(t);t.hwnd=hwnd;t.uId=1;t.uFlags=TTF_TRACK|TTF_ABSOLUTE;
    auto a=asset(i);
    tipText=!valid(i)?s.name:(a&&a->missing?L"原位置不可用 · 右键重新关联\n":L"")+filename(s.paths[i])+L"\n"+s.paths[i];
    if(expandable(i))tipText+=L"\n单击放大镜或按鼠标中键预览";
    t.lpszText=tipText.data();
    SendMessageW(tooltip,TTM_DELTOOLW,0,LPARAM(&t));SendMessageW(tooltip,TTM_ADDTOOLW,0,LPARAM(&t));
    POINT pt{};GetCursorPos(&pt);
    auto area=workArea(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST));
    auto size=SendMessageW(tooltip,TTM_GETBUBBLESIZE,0,LPARAM(&t));
    pt.x=min(pt.x,area.right-int(LOWORD(size))-6);
    pt.y=(pt.y+px(26*dpi)+HIWORD(size)>area.bottom)?pt.y-HIWORD(size)-8:pt.y+px(22*dpi);
    SendMessageW(tooltip,TTM_TRACKPOSITION,0,MAKELPARAM(pt.x,pt.y));SendMessageW(tooltip,TTM_TRACKACTIVATE,TRUE,LPARAM(&t));
}
inline void App::tray(bool show){
    ni.cbSize=sizeof(ni);ni.hWnd=hwnd;ni.uID=1;
    ni.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;ni.uCallbackMessage=trayMessage;
    ni.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));wcscpy_s(ni.szTip,L"MagBox");
    Shell_NotifyIconW(show?NIM_ADD:NIM_DELETE,&ni);
}
inline void App::open(int i,bool locate){
    if(!valid(i))return;
    auto path=s.paths[i];
    if(auto a=asset(i);a&&a->missing){
        POINT pt{};GetCursorPos(&pt);menu(pt,i);return;
    }
    HRESULT hr=E_FAIL;
    if(locate){
        PIDLIST_ABSOLUTE pidl=nullptr;
        if(SUCCEEDED(SHParseDisplayName(path.c_str(),nullptr,&pidl,0,nullptr))){
            hr=SHOpenFolderAndSelectItems(pidl,0,nullptr,0);CoTaskMemFree(pidl);
        }
    }else{
        SHELLEXECUTEINFOW se{ };se.cbSize=sizeof(se);se.hwnd=hwnd;
        se.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_ASYNCOK;se.lpFile=path.c_str();se.nShow=SW_SHOWNORMAL;
        auto dir=path.substr(0,path.find_last_of(L"\\/")+1);se.lpDirectory=dir.c_str();
        if(ShellExecuteExW(&se))hr=S_OK;
    }
    if(FAILED(hr)){
        if(auto a=asset(i))a->checked=0;
        layout(false,true);notice(hwnd,L"无法打开，请检查文件位置、访问权限和默认应用。");
    }
}
inline void App::pick(bool folder,int replace){
    ComPtr<IFileOpenDialog> picker;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))))return;
    DWORD options=0;picker->GetOptions(&options);
    options|=FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_FILEMUSTEXIST|FOS_NODEREFERENCELINKS|FOS_DONTADDTORECENT;
    if(folder)options|=FOS_PICKFOLDERS;
    if(replace<0)options|=FOS_ALLOWMULTISELECT;
    picker->SetOptions(options);
    picker->SetTitle(replace>=0?L"重新关联":folder?L"添加文件夹":L"添加文件");
    if(FAILED(picker->Show(hwnd)))return;
    ComPtr<IShellItemArray> results;
    if(FAILED(picker->GetResults(&results)))return;
    DWORD n=0;results->GetCount(&n);vector<wstring> paths;
    for(DWORD i=0;i<n;++i){
        ComPtr<IShellItem> item;PWSTR raw=nullptr;
        if(SUCCEEDED(results->GetItemAt(i,&item))&&SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&raw))){
            paths.emplace_back(raw);CoTaskMemFree(raw);
        }
    }
    if(paths.empty())return;
    if(valid(replace)){
        auto path=cleanPath(paths[0]);
        if(path.empty())return;
        if(!equalPath(path,s.paths[replace]) && s.unique({path}).empty()){notice(hwnd,L"这个路径已经在文件盒里。");return;}
        assets.erase(s.paths[replace]);s.paths[replace]=path;preview={};layout();changed();
    }else add(std::move(paths),count());
}
inline bool copyPath(HWND hwnd,const wstring& path){
    SIZE_T bytes=(path.size()+1)*sizeof(wchar_t);
    auto mem=GlobalAlloc(GMEM_MOVEABLE,bytes);auto p=GlobalLock(mem);
    if(!p){GlobalFree(mem);return false;}
    memcpy(p,path.c_str(),bytes);GlobalUnlock(mem);
    bool ok=false;
    if(OpenClipboard(hwnd)){
        if(EmptyClipboard())ok=SetClipboardData(CF_UNICODETEXT,mem)!=nullptr;
        CloseClipboard();
    }
    if(!ok)GlobalFree(mem);return ok;
}
inline void App::toggle(int index){
    switch(index){
    case 3:s.names=!s.names;break;
    case 4:s.locked=!s.locked;break;
    case 5:s.pinned=!s.pinned;break;
    case 6:if(!toggleStartup())notice(settings?settings:hwnd,L"未能更改开机自启动设置。");break;
    }
    apply();changed();
}
inline void App::menu(POINT pt,int index,bool fromTray){
    if(menuOpen||desktop->source||desktop->modal)return;
    cancelTip();
    Popup popup(dark,fromTray?228.f:208.f);
    if(fromTray){
        popup.add(ShowAll,L"显示全部文件盒",0xe8a9);
        popup.gap();
        int id=BoxBase;
        for(auto& box:desktop->boxes)popup.add(id++,box->s.name,0xe7b8);
        popup.gap();
        popup.add(NewBox,L"新建文件盒…",0xe710);
        popup.add(15,L"开机自启动",0xe916,startup());
        popup.add(16,L"退出 MagBox",0xe7e8);
    }else if(valid(index)){
        auto a=asset(index);bool ok=!a||!a->missing;
        if(index==preview.index)popup.add(13,L"返回文件盒",0xe72b);
        else if(expandable(index))popup.add(12,L"盒内预览",0xe890);
        popup.add(1,L"打开",0xe8a7,false,ok);
        popup.add(2,L"打开文件所在位置",0xe838,false,ok);
        popup.add(3,L"复制文件路径",0xe8c8);
        if(!ok){
            popup.gap();
            popup.add(5,L"重新关联文件",0xe71b);
            popup.add(6,L"重新关联文件夹",0xe8b7);
        }
        popup.gap();
        popup.add(4,L"移除",0xe738,false,true,true);
    }else{
        popup.add(0,s.name,0);
        popup.add(8,L"添加文件",0xe8a5);
        popup.add(9,L"添加文件夹",0xe8b7);
        popup.gap();
        popup.add(NewBox,L"新建文件盒…",0xe710);
        popup.add(RenameBox,L"重命名文件盒…",0xe70f);
        popup.add(DeleteBox,L"删除文件盒…",0xe74d,false,desktop->boxes.size()>1,true);
        popup.gap();
        popup.add(ShowName,L"显示文件盒名称",0xe8ec,s.showName);
        popup.add(10,L"显示文件名",0xe8fd,s.names);
        popup.add(11,L"锁定位置",0xe72e,s.locked);
        popup.add(14,L"外观设置",0xe790);
        popup.gap();
        popup.add(15,L"开机自启动",0xe916,startup());
        popup.add(16,L"退出 MagBox",0xe7e8);
    }
    menuOpen=desktop->modal=true;
    SetForegroundWindow(hwnd);
    int command=popup.run(hwnd,pt);
    menuOpen=desktop->modal=false;hover=-1;frame();
    if(command>=int(BoxBase)){
        size_t i=command-BoxBase;
        if(i<desktop->boxes.size())desktop->boxes[i]->reveal();
        return;
    }
    switch(command){
    case 1:open(index);break;
    case 2:open(index,true);break;
    case 3:if(valid(index)&&!copyPath(hwnd,s.paths[index]))notice(hwnd,L"剪贴板正忙，请稍后重试。");break;
    case 4:remove(index);break;
    case 5:case 6:pick(command==6,index);break;
    case ShowAll:desktop->revealAll();break;
    case 8:case 9:pick(command==9);break;
    case 10:toggle(3);break;
    case 11:toggle(4);break;
    case 12:previewImage(index);break;
    case 13:closePreview();break;
    case NewBox:case RenameBox:case ShowName:case DeleteBox:case 14:PostMessageW(hwnd,WM_COMMAND,command,0);break;
    case 15:toggle(6);break;
    case 16:PostMessageW(hwnd,WM_CLOSE,0,0);break;
    }
}
