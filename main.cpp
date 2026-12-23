#include "window.hpp"

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
    // Allow the desktop test harness to coexist with a running 1.x. The
    // isolated harness uses a temporary LOCALAPPDATA and a separate reveal message.
    bool testing=GetEnvironmentVariableW(L"MAGBOX_UI_TEST",nullptr,0)>0 &&
        Store::directory().find(L"\\.build\\run-")!=wstring::npos;
    if(testing)showMessage=RegisterWindowMessageW(L"MagBox.2.UITest.Show");
    auto id=testing?L"Local\\MagBox.2.UITest":L"Local\\MagBox.9082648d-9aef-4087-88cc-d587f8d412c9";
    winrt::handle single{CreateMutexW(nullptr,TRUE,id)};
    if(!single)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        PostMessageW(HWND_BROADCAST,showMessage,0,0);
        return 0;
    }
    if(FAILED(OleInitialize(nullptr)))return 1;
    int result=1;
    try{
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_WIN95_CLASSES};
        InitCommonControlsEx(&controls);
        {Desktop session;desktop=&session;result=session.run(instance);desktop=nullptr;}
        winrt::uninit_apartment();
    }catch(...){
        notice(nullptr,L"MagBox 初始化失败。请检查 Windows 系统组件与本地配置目录。");
    }
    OleUninitialize();
    return result;
}
