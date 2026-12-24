#pragma once
#include "state.hpp"
#include "drawing.hpp"
#include "motion.hpp"

enum Timer:UINT_PTR { Frame=1,Save,Scroll,DesktopDelay,Screen,Bar,Tip };
struct Asset {
    int index=-1;
    ComPtr<ID2D1Bitmap> bitmap;
    uint64 serial=0,stamp=0,checked=0;
    UINT originalW=0,originalH=0,edge=0;
    bool missing=false,photo=false,pending=false;
    motion::Spring zoom;
    uint64 arrived=0;
    bool ripple=false;
    Pt from{},to{};
    uint64 moving=0;
    bool placed=false;
    Pt position(uint64 now)const {
        return moving?motion::slide(from,to,motion::phase(now,moving,motion::shiftMs)):to;
    }
};
struct Preview {
    int index=-1;
    uint64 serial=0,opened=0;
    ComPtr<ID2D1Bitmap> bitmap;
    float zoom=1;
    Pt offset{};
};
struct App;
struct Desktop {
    Store store{Store::directory()};
    Graphics graphics;
    Media media;
    vector<std::shared_ptr<App>> boxes;
    HWINEVENTHOOK hook=nullptr;
    App* source=nullptr;
    App* target=nullptr;
    bool copying=false,dirty=false,saveError=false,closing=false,modal=false;
    uint64 serial=0;
    bool save();
    void changed();
    void revealAll();
    void edit(App& owner,bool create);
    void erase(App& owner);
    void quit();
    bool spawn(State state,bool newlyCreated);
    int run(HINSTANCE instance);
};
inline Desktop* desktop=nullptr;
enum MenuId:UINT { NewBox=20,RenameBox,ShowName,DeleteBox,ShowAll,BoxBase=100 };
inline UINT showMessage=RegisterWindowMessageW(L"MagBox.Show.9082648d-9aef-4087-88cc-d587f8d412c9");
inline UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
struct DropTarget final:IDropTarget {
    App* app;
    explicit DropTarget(App* box):app(box){}
    ULONG refs=1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out)override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(id!=IID_IUnknown && id!=IID_IDropTarget)return E_NOINTERFACE;
        *out=static_cast<IDropTarget*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{return --refs;}
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*,DWORD,POINTL,DWORD*)override;
    HRESULT STDMETHODCALLTYPE DragOver(DWORD,POINTL,DWORD*)override;
    HRESULT STDMETHODCALLTYPE DragLeave()override;
    HRESULT STDMETHODCALLTYPE Drop(IDataObject*,DWORD,POINTL,DWORD*)override;
};
struct App:std::enable_shared_from_this<App> {
    State s;
    Canvas draw{desktop->graphics},settingsDraw{desktop->graphics};
    Backdrop backdrop{desktop->graphics};
    explicit App(State state):s(std::move(state)){}
    HWND hwnd=nullptr,settings=nullptr,tooltip=nullptr;
    NOTIFYICONDATAW ni{};
    DropTarget drop{this};
    std::map<wstring,Asset,LessPath> assets;
    Preview preview;
    Asset leaving;
    uint64 removed=0,lastFrame=0;
    bool animate=animationEnabled(),dark=s.dark(),desktopRaised=false,ready=false;
    bool tracking=false,activeDrag=false,receiving=false,pressPreview=false,pan=false;
    bool menuOpen=false,frameRunning=false,dragged=false;
    float dpi=1,scroll=0,hot=0,barAlpha=0;
    int hover=-1,pressed=-1,drag=-1,gap=-1,edgeScroll=0,resize=0;
    int settingsHot=-1,settingsPress=-1,settingsFocus=0;
    vector<wstring> incoming;
    POINT down{};
    RECT start{};
    Pt mouse{},panStart{},dropAt{};
    wstring tipText;
    int count()const{return int(s.paths.size());}
    bool valid(int i)const{return i>=0 && i<count();}
    int total()const{return count()+((gap>=0 && drag<0)?int(incoming.size()):0);}
    Asset* asset(int i){
        if(!valid(i))return nullptr;
        auto it=assets.find(s.paths[i]);return it==assets.end()?nullptr:&it->second;
    }
    Pt local(POINT p)const{return {p.x/dpi-pad,p.y/dpi-pad};}
    Pt screen(POINT p)const{ScreenToClient(hwnd,&p);return local(p);}
    int hit(Pt p)const{
        if(p.x<16 || p.x>s.w-16 || p.y<Grid(s).top || p.y>s.h-16)return -1;
        Grid g(s);int i=g.slot(p,scroll,count());
        if(i>=count())return -1;
        auto center=g.center(i,scroll);
        return fabsf(p.x-center.x)<g.step/2-3 && fabsf(p.y-center.y)<g.row/2-3?i:-1;
    }
    Rect expandButton(int i)const{
        Grid g(s);auto c=g.center(i,scroll);
        float x=c.x+g.step*.5f-15,y=c.y-g.row*.5f+15;
        return {x-10,y-10,x+10,y+10};
    }
    Rect closeButton()const{return {s.w-39,9,s.w-9,39};}
    bool expandable(int i) {
        auto a=asset(i);return a && a->photo && !a->missing;
    }
    void redraw(){InvalidateRect(hwnd,nullptr,FALSE);}
    void frame(){
        redraw();
        if(animate && !frameRunning){lastFrame=tick();frameRunning=true;SetTimer(hwnd,Frame,15,nullptr);}
    }
    void changed(){desktop->changed();}
    void save(){desktop->save();}
    void layout(bool motion=false,bool refresh=false);
    void receive();
    void paint();
    void paintPreview(float phase);
    void paintItem(Asset& a,Pt c,int index,float opacity,float zoom,float lift=0);
    void land(Asset& a,uint64 start,bool ripple);
    void previewImage(int i);
    void closePreview();
    void constrainPan();
    void scrollBy(float amount);
    void add(vector<wstring> paths,int where);
    void remove(int i);
    void open(int i,bool locate=false);
    void pick(bool folder,int replace=-1);
    void menu(POINT pt,int index,bool tray=false);
    void toggle(int index);
    void tray(bool show);
    void tip(int i);
    void cancelTip();
    void showSettings();
    void paintSettings();
    LRESULT preferences(HWND,UINT,WPARAM,LPARAM);
    void apply();
    void reveal();
    void place(bool initial);
    void geometry();
    void startDrag(int i);
    void resetDrop();
    void updateDrop(Pt point);
    int edge(Pt p)const;
    void motion(POINT client);
    void button(bool down,POINT client);
    LRESULT message(UINT,WPARAM,LPARAM);
    bool createWindow(bool newlyCreated);
};
