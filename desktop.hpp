#pragma once
#include "dialog.hpp"

// A single UI-thread transaction covers every box, including both sides of
// a drag. The first live window supplies the timer and the tray callback.
inline void Desktop::changed(){
    if(closing||boxes.empty())return;
    dirty=true;
    SetTimer(boxes.front()->hwnd,Save,450,nullptr);
}
inline bool Desktop::save(){
    if(!boxes.empty())KillTimer(boxes.front()->hwnd,Save);
    if(!dirty)return true;
    vector<State> snapshot;
    snapshot.reserve(boxes.size());
    for(auto& b:boxes)snapshot.push_back(b->s);
    if(store.save(snapshot)){dirty=saveError=false;return true;}
    if(!saveError){
        saveError=true;
        notice(boxes.front()->hwnd,L"未能保存文件盒，请检查 AppData 权限和可用空间。");
    }
    return false;
}
inline bool Desktop::spawn(State state,bool newlyCreated){
    auto box=std::make_shared<App>(std::move(state));
    boxes.push_back(box);
    try{
        if(box->createWindow(newlyCreated))return true;
    }catch(...){}
    if(box->hwnd)DestroyWindow(box->hwnd);
    boxes.pop_back();
    return false;
}
inline void Desktop::quit(){
    if(closing||modal||source)return;
    for(auto& b:boxes)if(b->receiving||b->menuOpen)return;
    closing=true;
    save();
    if(hook)UnhookWinEvent(hook);
    if(!boxes.empty())boxes.front()->tray(false);
    for(auto& box:boxes)DestroyWindow(box->hwnd);
    media.quit();
    PostQuitMessage(0);
}
inline void Desktop::revealAll(){
    for(auto& box:boxes)box->reveal();
}
inline void Desktop::erase(App& owner){
    if(boxes.size()<2||modal||source)return;
    if(!BoxDialog(owner,DeleteBox).run())return;
    auto at=std::find_if(boxes.begin(),boxes.end(),[&](auto& b){return b.get()==&owner;});
    if(at==boxes.end())return;
    bool primary=at==boxes.begin();
    auto removed=*at;
    auto index=at-boxes.begin();
    boxes.erase(at);
    dirty=true;
    if(!save()){
        boxes.insert(boxes.begin()+index,removed);
        changed();return;
    }
    if(primary)owner.tray(false);
    DestroyWindow(owner.hwnd);
    if(primary)boxes.front()->tray(true);
}

// Prefer free space near the originating box on the same monitor. When
// crowded, minimize overlap instead of creating an inaccessible duplicate.
inline POINT freePosition(const App& owner,const State& state,const vector<std::shared_ptr<App>>& boxes){
    RECT work=workArea(MonitorFromWindow(owner.hwnd,MONITOR_DEFAULTTONEAREST));
    int gap=px(16*owner.dpi),width=px(state.w*owner.dpi),height=px(state.h*owner.dpi);
    vector<RECT> occupied;
    vector<LONG> xs{owner.s.x,work.left+gap,work.right-width-gap},ys{owner.s.y,work.top+gap,work.bottom-height-gap};
    for(auto& box:boxes){
        RECT r{};GetWindowRect(box->hwnd,&r);
        InflateRect(&r,gap-px(pad*box->dpi),gap-px(pad*box->dpi));
        occupied.push_back(r);
        xs.push_back(r.right);xs.push_back(r.left-width);
        ys.push_back(r.bottom);ys.push_back(r.top-height);
    }
    POINT best{work.left,work.top};double cost=1e100;
    for(auto u:xs)for(auto v:ys){
        LONG x=max(work.left,min(u,work.right-width)),y=max(work.top,min(v,work.bottom-height));
        RECT candidate{x,y,x+width,y+height},overlap{};
        double score=std::hypot(double(x-owner.s.x),double(y-owner.s.y));
        for(auto r:occupied)if(IntersectRect(&overlap,&candidate,&r))
            score+=1e6*(overlap.right-overlap.left)*(overlap.bottom-overlap.top);
        if(score<cost || (score==cost && y==owner.s.y && x>owner.s.x)){best={x,y};cost=score;}
    }
    return best;
}
inline void Desktop::edit(App& owner,bool create){
    if(modal||source)return;
    BoxDialog model(owner,create?NewBox:RenameBox);
    for(auto& item:boxes)if(create||item.get()!=&owner)model.taken.insert(item->s.name);
    if(create)model.name=nextName(model.taken);
    if(!model.run())return;
    if(create){
        State next;
        next.name=model.name;next.showName=model.show;
        next.pinned=owner.s.pinned;
        next.theme=owner.s.theme;next.transparency=owner.s.transparency;
        next.size=owner.s.size;next.names=owner.s.names;
        auto pos=freePosition(owner,next,boxes);next.x=pos.x;next.y=pos.y;
        if(!spawn(std::move(next),true)){notice(owner.hwnd,L"创建文件盒失败。");return;}
    }else{
        owner.s.name=model.name;owner.s.showName=model.show;
        SetWindowTextW(owner.hwnd,model.name.c_str());
        if(owner.settings)SetWindowTextW(owner.settings,(model.name+L" · 外观设置").c_str());
        owner.cancelTip();owner.layout();
    }
    changed();save();
}
