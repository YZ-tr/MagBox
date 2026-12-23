#pragma once
#include "platform.hpp"

inline wstring boxName(wstring name){
    for(auto& ch:name)if(ch<32)ch=L' ';
    auto first=name.find_first_not_of(L" \t\u3000");
    if(first==wstring::npos)return {};
    name=name.substr(first,name.find_last_not_of(L" \t\u3000")-first+1);
    if(name.size()>32)name.resize(32);
    if(!name.empty()&&IS_HIGH_SURROGATE(name.back()))name.pop_back();
    return name;
}
inline wstring nextName(const std::set<wstring,LessPath>& taken){
    for(unsigned n=1;;++n){
        auto name=L"文件盒 "+std::to_wstring(n);
        if(!taken.contains(name))return name;
    }
}
struct State {
    wstring name=L"文件盒 1";
    bool showName=false;
    vector<wstring> paths;
    int x=INT_MIN,y=INT_MIN;
    float w=280,h=280;
    int theme=0,transparency=24,size=44;
    bool names=true,locked=false,pinned=false;
    bool dark()const {return theme==2 || (theme==0 && !preference(L"AppsUseLightTheme",true));}
    vector<wstring> unique(const vector<wstring>& incoming)const{
        std::set<wstring,LessPath> seen(paths.begin(),paths.end());
        vector<wstring> out;
        for(auto& item:incoming){
            auto p=cleanPath(item);
            if(!p.empty() && seen.insert(p).second)out.push_back(std::move(p));
        }
        return out;
    }
    void move(int a,int b){
        auto p=std::move(paths[a]);
        paths.erase(paths.begin()+a);
        paths.insert(paths.begin()+b,std::move(p));
    }
};
struct Grid {
    int cols;
    float step,row,view,top;
    explicit Grid(const State& s) {
        float inner=max(1.f,s.w-32);
        cols=max(1,int((inner+3)/(s.size+(s.names?28.f:20.f))));
        step=inner/cols;top=s.showName?34.f:16.f;
        view=max(1.f,s.h-top-16);
        row=s.size+(s.names?38.f:22.f);
        if(s.showName)row-=6;
    }
    float limit(int count)const{return max(0.f,((count+cols-1)/cols)*row-view);}
    Pt center(int i,float scroll)const{
        return {16+(i%cols+.5f)*step,top+(i/cols+.5f)*row-scroll};
    }
    int slot(Pt p,float scroll,int count)const{
        int i=int(floorf((p.y-top+scroll)/row))*cols+clamp(int((p.x-16)/step),0,cols-1);
        return clamp(i,0,count);
    }
};
struct Store {
    using Json=winrt::Windows::Data::Json::JsonObject;
    wstring file,legacy;
    bool recovered=false;
    explicit Store(wstring dir){
        CreateDirectoryW(dir.c_str(),nullptr);
        file=dir+L"\\boxes.json";legacy=dir+L"\\settings.json";
    }
    static wstring directory(){
        wstring path(32768,0);
        DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path.data(),DWORD(path.size()));
        if(n && n<path.size()){path.resize(n);return path+L"\\MagBox";}
        PWSTR raw=nullptr;
        winrt::check_hresult(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw));
        path=raw;CoTaskMemFree(raw);return path+L"\\MagBox";
    }
    static bool read(const wstring& path,vector<State>& states,bool single=false){
        using namespace winrt::Windows::Data::Json;
        winrt::handle h{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr)};
        if(!h)return false;
        LARGE_INTEGER len{};
        if(!GetFileSizeEx(h.get(),&len)||len.QuadPart<2||len.QuadPart>32*1024*1024)return false;
        std::string utf8(size_t(len.QuadPart),0);
        DWORD read=0;
        if(!ReadFile(h.get(),utf8.data(),DWORD(utf8.size()),&read,nullptr)||read!=utf8.size())return false;
        if(utf8.starts_with("\xef\xbb\xbf"))utf8.erase(0,3);
        try{
            JsonObject j=JsonObject::Parse(winrt::to_hstring(utf8));
            vector<State> out;
            std::set<wstring,LessPath> taken;
            auto append=[&](const Json& obj){
                if(!obj.HasKey(L"Paths"))throw winrt::hresult_invalid_argument();
                State s=decode(obj);
                if(s.name.empty()||taken.contains(s.name))s.name=nextName(taken);
                taken.insert(s.name);out.push_back(std::move(s));
            };
            if(single)append(j);
            else for(auto const& value:j.GetNamedArray(L"Boxes"))append(value.GetObject());
            if(out.empty())return false;
            states=std::move(out);return true;
        }catch(...){return false;}
    }
    static State decode(const Json& j){
            using namespace winrt::Windows::Data::Json;
            State s;
            s.name=boxName(wstring(j.GetNamedString(L"Name",L"")));
            s.showName=j.GetNamedBoolean(L"ShowName",false);
            vector<wstring> items;
            if(j.HasKey(L"Paths")){
                auto arr=j.GetNamedArray(L"Paths");
                for(auto const& v:arr)if(v.ValueType()==JsonValueType::String)items.emplace_back(v.GetString());
            }
            s.paths=s.unique(items);
            auto num=[&](PCWSTR key,double fallback,double lo,double hi){
                return clamp(j.GetNamedNumber(key,fallback),lo,hi);
            };
            s.x=int(num(L"X",INT_MIN,INT_MIN,INT_MAX));s.y=int(num(L"Y",INT_MIN,INT_MIN,INT_MAX));
            s.w=float(num(L"Width",280,160,16384));s.h=float(num(L"Height",280,160,16384));
            s.theme=int(num(L"Theme",0,0,2));s.transparency=int(num(L"Transparency",24,0,55));
            s.size=int(num(L"Size",44,32,56));
            s.names=j.GetNamedBoolean(L"Names",true);s.pinned=j.GetNamedBoolean(L"Pinned",false);
            s.locked=j.GetNamedBoolean(L"Locked",false);
            return s;
    }
    vector<State> load(){
        vector<State> states;
        recovered=false;
        if(read(file,states))return states;
        recovered=true;
        if(read(file+L".bak",states)||read(file+L".tmp",states))return states;
        // Import the old single box once. Never overwrite the old configuration.
        if(read(legacy,states,true)||read(legacy+L".bak",states,true)||read(legacy+L".tmp",states,true))return states;
        return {State{}};
    }
    static Json encode(const State& s){
        using namespace winrt::Windows::Data::Json;
        JsonObject j;
        JsonArray arr;
        for(auto& p:s.paths)arr.Append(JsonValue::CreateStringValue(p));
        j.SetNamedValue(L"Paths",arr);
        auto number=[&](PCWSTR k,double v){j.SetNamedValue(k,JsonValue::CreateNumberValue(v));};
        auto flag=[&](PCWSTR k,bool v){j.SetNamedValue(k,JsonValue::CreateBooleanValue(v));};
        if(s.x!=INT_MIN)number(L"X",s.x);
        if(s.y!=INT_MIN)number(L"Y",s.y);
        number(L"Width",s.w);number(L"Height",s.h);number(L"Theme",s.theme);
        number(L"Transparency",s.transparency);number(L"Size",s.size);
        flag(L"Names",s.names);flag(L"Locked",s.locked);flag(L"Pinned",s.pinned);
        j.SetNamedValue(L"Name",JsonValue::CreateStringValue(s.name));
        flag(L"ShowName",s.showName);
        return j;
    }
    bool save(const vector<State>& states)try{
        using namespace winrt::Windows::Data::Json;
        if(states.empty())return false;
        JsonObject j;JsonArray boxes;
        for(auto& state:states)boxes.Append(encode(state));
        j.SetNamedValue(L"Boxes",boxes);
        j.SetNamedValue(L"Version",JsonValue::CreateNumberValue(1));
        auto data=winrt::to_string(j.Stringify());
        if(data.size()>32*1024*1024)return false;
        auto temp=file+L".tmp",backup=file+L".bak";
        winrt::handle h{CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr)};
        DWORD n=0;
        if(!h||!WriteFile(h.get(),data.data(),DWORD(data.size()),&n,nullptr)||n!=data.size()||!FlushFileBuffers(h.get()))return false;
        h.close();
        if(!recovered && GetFileAttributesW(file.c_str())!=INVALID_FILE_ATTRIBUTES){
            if(!ReplaceFileW(file.c_str(),temp.c_str(),backup.c_str(),0,nullptr,nullptr))return false;
        }else if(!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
        recovered=false;
        CopyFileW(file.c_str(),backup.c_str(),TRUE);
        return true;
    }catch(...){return false;}
};
inline constexpr PCWSTR runKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline wstring startupCommand(){return L"\""+exePath()+L"\"";}
inline bool startup(){
    wchar_t val[32768]{};DWORD bytes=sizeof(val);
    return !RegGetValueW(HKEY_CURRENT_USER,runKey,L"MagBox",RRF_RT_REG_SZ,nullptr,val,&bytes)
        && equalPath(val,startupCommand());
}
inline bool toggleStartup(){
    if(startup())return RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,L"MagBox")==ERROR_SUCCESS;
    auto val=startupCommand();
    return !RegSetKeyValueW(HKEY_CURRENT_USER,runKey,L"MagBox",REG_SZ,val.c_str(),DWORD((val.size()+1)*sizeof(wchar_t)));
}
