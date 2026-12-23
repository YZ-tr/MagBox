#include "../window.hpp"
#include <cstdio>
#include <stdexcept>
void check(bool pass,const char* name){
    printf("%s %s\n",pass?"PASS":"FAIL",name);if(!pass)throw std::runtime_error(name);
}
int main(){
    OleInitialize(nullptr);winrt::init_apartment(winrt::apartment_type::single_threaded);
    int result=0;
    try{
        Store store(L".build\\core-"+std::to_wstring(tick()));
        State s;
        s.paths=s.unique({L"C:\\a\\demo.png",L"C:\\a\\.\\DEMO.PNG",L"invalid",L"D:\\学习\\笔记.txt",L"C:\\a\\"});
        check(s.paths.size()==3,"normalize & de-duplicate");
        Grid grid(s);
        check(grid.cols==3&&grid.limit(9)==0&&grid.limit(10)>0&&grid.slot({130,130},0,9)==4,"3x3 / overflow / insert");
        s.move(0,1);s.x=-1810;s.theme=2;s.names=false;s.size=49;s.pinned=true;
        auto json=winrt::to_string(Store::encode(s).Stringify());
        FILE* legacy=nullptr;_wfopen_s(&legacy,store.legacy.c_str(),L"wb");
        if(legacy){fwrite(json.data(),1,json.size(),legacy);fclose(legacy);}
        auto imported=store.load();
        check(imported.size()==1&&imported[0].paths==s.paths,"read legacy file");
        State second;second.name=L"图集";second.showName=true;second.theme=1;
        check(store.save({s,second}),"write multi-box JSON");
        auto boxes=store.load();
        check(boxes.size()==2&&boxes[1].name==L"图集"&&boxes[1].showName&&boxes[1].theme==1,"separate box settings");
        State loaded=boxes.at(0);
        check(boxName(L"  资料　")==L"资料"&&boxName(L"　 ").empty(),"trim name");
        check(nextName({L"文件盒 1",L"文件盒 3"})==L"文件盒 2","next unused name");
        Grid titled(second);
        check(titled.limit(9)==0 && titled.slot(titled.center(4,0),0,9)==4,"named hit targets and viewport");
        check(loaded.paths==s.paths&&loaded.x==-1810&&!loaded.names&&loaded.theme==2&&loaded.size==49&&loaded.pinned,"round trip");
        FILE* f=nullptr;_wfopen_s(&f,store.file.c_str(),L"wb");
        if(f){fputs("{",f);fclose(f);}
        check(store.load().at(0).paths==s.paths && store.recovered,"backup recovery");
        auto file=cleanPath(exePath());
        auto data=fileData(file);
        check(bool(data),"create OLE object");
        check(getFiles(data.Get())==vector<wstring>{file},"CF_HDROP path");
        FORMATETC fmt{CLIPFORMAT(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT)),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
        STGMEDIUM st{};
        check(SUCCEEDED(data->GetData(&fmt,&st)),"drop preference format");
        auto pref=static_cast<DWORD*>(GlobalLock(st.hGlobal));
        check(pref&&*pref==DROPEFFECT_COPY,"copy only");GlobalUnlock(st.hGlobal);ReleaseStgMedium(&st);
        ComPtr<IWICImagingFactory> factory;
        winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
        auto jpg=L"C:\\Windows\\Web\\Wallpaper\\Windows\\img0.jpg";
        Pixels thumb,large,fail,icon;
        check(decode(factory.Get(),jpg,90,thumb)&&max(thumb.width,thumb.height)==90,"scaled JPEG");
        check(decode(factory.Get(),jpg,1080,large)&&max(large.width,large.height)==1080&&large.originalW==thumb.originalW,"larger preview");
        check(!decode(factory.Get(),file,512,fail),"reject non-image");
        shellIcon(factory.Get(),file,72,icon);check(!icon.bytes.empty(),"Shell icon");
        check(imageType(L"test.PNG")&&!imageType(L"image.jpg.lnk"),"image extension handling");
        auto rect=fit({0,0},240,185,600,300);
        check(rect.right==120&&rect.bottom==60,"aspect ratio fit");
    }catch(...){result=1;}
    winrt::uninit_apartment();OleUninitialize();return result;
}
