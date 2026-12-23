#pragma once
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <windows.ui.composition.interop.h>
#include <DispatcherQueue.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <vector>
#include <string>
#include <optional>
#include <set>
#include <map>
#include <atomic>
#include <utility>
#pragma comment(lib,"user32")
#pragma comment(lib,"gdi32")
#pragma comment(lib,"ole32")
#pragma comment(lib,"oleaut32")
#pragma comment(lib,"shell32")
#pragma comment(lib,"shlwapi")
#pragma comment(lib,"windowscodecs")
#pragma comment(lib,"uuid")
#pragma comment(lib,"d2d1")
#pragma comment(lib,"dwrite")
#pragma comment(lib,"advapi32")
#pragma comment(lib,"comctl32")
#pragma comment(lib,"dwmapi")
#pragma comment(lib,"shcore")
#pragma comment(lib,"windowsapp")
#pragma comment(lib,"CoreMessaging")
using Microsoft::WRL::ComPtr;
using std::wstring;
using std::vector;
using std::min;
using std::max;
using std::clamp;
using uint64 = unsigned long long;
using Pt = D2D1_POINT_2F;
using Rect = D2D1_RECT_F;
inline int px(float f) {return static_cast<int>(std::lround(f));}
inline bool contains(Rect r,Pt p){return p.x>=r.left && p.x<r.right && p.y>=r.top && p.y<r.bottom;}
inline uint64 tick(){return GetTickCount64();}
inline wstring exePath(){
    wstring s(32768,0);
    auto n=GetModuleFileNameW(nullptr,s.data(),static_cast<DWORD>(s.size()));
    s.resize(n);return s;
}
inline wstring filename(const wstring& p){
    size_t i=p.find_last_of(L"\\/");
    return i==wstring::npos || i+1==p.size()?p:p.substr(i+1);
}
inline wstring titleOf(const wstring& p){
    auto name=filename(p);
    if (name.size()>4 && !_wcsicmp(name.c_str()+name.size()-4,L".lnk")) name.resize(name.size()-4);
    return name;
}
inline bool equalPath(const wstring& a,const wstring& b){
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
}
struct LessPath {
    bool operator()(const wstring& a,const wstring& b) const {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    }
};
inline wstring cleanPath(wstring p){
    if (p.empty() || p.size()>32766 || p.find(L'\0')!=wstring::npos) return {};
    std::replace(p.begin(),p.end(),L'/',L'\\');
    if (!p.starts_with(L"\\\\") && !(p.size()>2 && p[1]==L':' && p[2]==L'\\')) return {};
    wstring buf(32768,0);
    auto n=GetFullPathNameW(p.c_str(),static_cast<DWORD>(buf.size()),buf.data(),nullptr);
    if (!n || n>=buf.size()) return {};
    buf.resize(n);
    while(buf.size()>3 && buf.back()==L'\\' && !PathIsRootW(buf.c_str()))buf.pop_back();
    return buf;
}
inline bool preference(PCWSTR name,bool fallback){
    DWORD value=0,size=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        name,RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS ? value!=0 : fallback;
}
inline bool animationEnabled(){
    BOOL on=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&on,0);return on!=FALSE;
}
inline bool isDesktop(){
    wchar_t name[64]{};
    GetClassNameW(GetForegroundWindow(),name,64);
    return !wcscmp(name,L"Progman") || !wcscmp(name,L"WorkerW");
}
inline float monitorScale(HMONITOR mon){
    UINT x=96,y=96;GetDpiForMonitor(mon,MDT_EFFECTIVE_DPI,&x,&y);return x/96.f;
}
inline RECT workArea(HMONITOR mon){
    MONITORINFO m{};m.cbSize=sizeof(m);GetMonitorInfoW(mon,&m);return m.rcWork;
}
inline void notice(HWND window,PCWSTR text){
    MessageBoxW(window,text,L"MagBox",MB_OK|MB_ICONINFORMATION);
}
inline constexpr UINT mediaMessage=WM_APP+7, trayMessage=WM_APP+8, desktopMessage=WM_APP+9;
inline constexpr int pad=12;
