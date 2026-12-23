#pragma once
#include "box.hpp"

// Materialize one extra row on either side. Slots are computed independently
// of file metadata so scrolling and reordering never wait for disk access.
inline void App::layout(bool motion,bool refresh){
    Grid g(s);
    scroll=clamp(scroll,0.f,g.limit(total()));
    int first=max(0,(int(scroll/g.row)-1)*g.cols);
    int last=min(total(),(int((scroll+g.view)/g.row)+2)*g.cols);
    auto now=tick();
    std::set<wstring,LessPath> visible;
    std::set<uint64> wanted;
    vector<Job> requests;
    auto request=[&](int i,int slot){
        if(!valid(i))return;
        auto& path=s.paths[i];visible.insert(path);
        auto& a=assets[path];
        a.index=i;
        Pt pos=g.center(slot,scroll);
        if(!motion || !animate || !a.placed){a.moving=0;a.to=pos;}
        else if(a.to.x!=pos.x || a.to.y!=pos.y){
            a.from=a.position(now);a.to=pos;a.moving=now;
        }
        a.placed=true;
        UINT edge=UINT(clamp(px((s.size+18)*dpi),48,256));
        bool resizeEdge=a.edge!=edge;
        if(resizeEdge || (!a.pending && (!a.checked || (refresh && now-a.checked>3000)))){
            a.pending=true;a.edge=edge;a.serial=++desktop->serial;
            requests.push_back({path,edge,a.serial,false,resizeEdge?0:a.stamp});
        }
        if(a.pending)wanted.insert(a.serial);
    };
    for(int slot=first;slot<last;++slot){
        if(gap<0)request(slot,slot);
        else if(drag<0){
            if(slot<gap)request(slot,slot);
            else if(slot>=gap+int(incoming.size()))request(slot-int(incoming.size()),slot);
        }else if(slot==gap)request(drag,slot);
        else {
            int n=slot-(slot>gap?1:0);
            request(n+(n>=drag?1:0),slot);
        }
    }
    if(valid(preview.index)){
        visible.insert(s.paths[preview.index]);
        wanted.insert(preview.serial);
    }
    std::erase_if(assets,[&](auto& pair){return !visible.contains(pair.first);});
    desktop->media.prune(hwnd,wanted);
    for(auto& j:requests)desktop->media.post(hwnd,std::move(j));
    if(motion)frame();else redraw();
}
inline void App::receive(){
    for(auto& result:desktop->media.take(hwnd)){
        auto& job=result.job;auto& pic=result.image;
        auto it=assets.find(job.path);if(it==assets.end())continue;
        auto& a=it->second;
        if(job.large){
            if(job.serial==preview.serial && valid(preview.index)){
                if(pic.photo)preview.bitmap=draw.bitmap(pic);
                else if(pic.missing){a.missing=true;closePreview();}
            }
        }else if(job.serial==a.serial){
            a.pending=false;a.checked=tick();
            if(result.unchanged)continue;
            a.stamp=pic.stamp;a.missing=pic.missing;
            if(!pic.missing || !a.bitmap){
                a.bitmap=draw.bitmap(pic);a.photo=pic.photo;
                a.originalW=pic.originalW;a.originalH=pic.originalH;
            }
            if(a.missing && valid(preview.index) && s.paths[preview.index]==job.path)closePreview();
        }
    }
    redraw();
}
inline void App::previewImage(int i){
    if(!expandable(i))return;
    cancelTip();preview={};preview.index=i;preview.serial=++desktop->serial;
    desktop->media.post(hwnd,{s.paths[i],UINT(clamp(px(max(s.w,s.h)*dpi*2.4f),720,1800)),preview.serial,true});
    redraw();
}
inline void App::closePreview(){
    preview={};pan=false;hover=-1;layout(false,true);
}
inline void App::constrainPan(){
    auto a=asset(preview.index);if(!a)return;
    auto r=fit({0,0},s.w-28,s.h-76,float(a->originalW),float(a->originalH),preview.zoom);
    float x=max(0.f,r.right-(s.w-28)/2),y=max(0.f,r.bottom-(s.h-76)/2);
    preview.offset.x=clamp(preview.offset.x,-x,x);preview.offset.y=clamp(preview.offset.y,-y,y);
}
inline void App::paintPreview(){
    auto a=asset(preview.index);if(!a)return;
    UINT ink=dark?0xF5F6F7:0x202427;
    auto close=closeButton();
    draw.text(filename(s.paths[preview.index]),{17,9,s.w-42,38},ink,12,1,-1);
    if(contains(close,mouse))draw.fill(close,15,ink,.09f);
    float x=s.w-24,y=24;
    draw.line({x-4,y-4},{x+4,y+4},ink,.85f,1.35f);draw.line({x+4,y-4},{x-4,y+4},ink,.85f,1.35f);
    auto bm=preview.bitmap?preview.bitmap.Get():a->bitmap.Get();
    if(bm){
        auto dest=fit({s.w/2+preview.offset.x,s.h/2+4+preview.offset.y},s.w-28,s.h-76,
            float(a->originalW),float(a->originalH),preview.zoom);
        draw.rt->PushAxisAlignedClip({14,42,s.w-14,s.h-34},D2D1_ANTIALIAS_MODE_ALIASED);
        draw.image(bm,dest,1,preview.zoom==1?5.f:0.f);
        draw.rt->PopAxisAlignedClip();
    }
    auto dims=std::to_wstring(a->originalW)+L" × "+std::to_wstring(a->originalH);
    if(preview.zoom>1.01f)dims+=L"   ·   "+std::to_wstring(px(preview.zoom*100))+L"%";
    draw.text(dims,{10,s.h-33,s.w-10,s.h-6},ink,11,.72f);
}
inline void App::paintItem(Asset& a,Pt c,int index,float opacity,float zoom){
    Grid g(s);
    float size=float(s.size);
    Pt center{c.x,c.y-(s.names?10.f:0.f)};
    auto ink=dark?0xf6f6f6u:0x202328u;
    float alpha=opacity*(a.missing?.44f:1.f);
    if(a.bitmap){
        auto bm=a.bitmap.Get();auto sz=bm->GetSize();
        float width=a.photo?min(g.step-13,size+18):size;
        float height=a.photo?size+5:size;
        Rect dest=fit(center,width,height,sz.width,sz.height,zoom);
        draw.image(bm,dest,alpha,a.photo?4.4f:0);
        if(a.photo)draw.border(dest,4.4f,ink,.105f*alpha,.7f);
    }
    if(a.missing){
        float x=center.x+size*.38f,y=center.y+size*.36f;
        draw.fill({x-6,y-6,x+6,y+6},6,0xb46336,opacity);
        draw.text(L"!",{x-6,y-7,x+6,y+6},0xffffff,10,opacity);
    }
    if(index>=0 && s.names){
        float top=center.y+size/2+3;
        draw.text(titleOf(s.paths[index]),{c.x-g.step/2+3,top,c.x+g.step/2-3,top+19},ink,12,alpha);
    }
    if(index>=0 && index==hover && a.photo && !a.missing && !receiving && !activeDrag){
        auto r=expandButton(index);
        float x=r.left+9,y=r.top+9;
        draw.fill(r,10,0x16191c,contains(r,mouse)?.94f:.76f);
        draw.border({x-4,y-4,x+4,y+4},4,0xffffff,1,1.2f);
        draw.line({x+3,y+3},{x+7,y+7},0xffffff,1,1.45f);
        draw.line({x-2,y},{x+2,y},0xffffff,1,1);
        draw.line({x,y-2},{x,y+2},0xffffff,1,1);
    }
}
inline void App::paint(){
    RECT r{};GetClientRect(hwnd,&r);
    if(!draw.begin(r.right,r.bottom,dpi,pad))return;
    uint64 now=tick();
    float dt=lastFrame?clamp(float(now-lastFrame),1.f,45.f):16.f;
    lastFrame=now;
    bool more=false;
    auto ease=[&](float& value,float target,float time){
        if(!animate||fabsf(value-target)<.002f)value=target;
        else {value+=(target-value)*min(1.f,dt*2.7f/time);more=true;}
    };
    ease(hot,receiving?1.f:0.f,175);
    UINT ink=dark?0xffffff:0x151e24;
    for(int i=1;i<=10;++i){
        float b=float(i);
        draw.border({-b,2-b,s.w+b,s.h+2+b},22+b,0x000000,.048f*(1-b/11)*(1-b/11),1.6f);
    }
    draw.fill({0,0,s.w,s.h},22,dark?0x222428:0xf5f7f9,1-s.transparency*.01f+hot*.08f);
    draw.border({.5f,.5f,s.w-.5f,s.h-.5f},21.5f,ink,(dark?.17f:.12f)+.19f*hot);
    if(s.showName&&!valid(preview.index)){
        draw.text(s.name,{19,8,s.w-19,32},ink,13,.83f,-1);
    }
    if(valid(preview.index))paintPreview();
    else if(!count()&&!receiving){
        draw.line({s.w/2-11,s.h/2},{s.w/2+11,s.h/2},ink,.41f,1.45f);
        draw.line({s.w/2,s.h/2-11},{s.w/2,s.h/2+11},ink,.41f,1.45f);
    }else{
        Grid g(s);
        draw.rt->PushAxisAlignedClip({14,g.top,s.w-14,s.h-16},D2D1_ANTIALIAS_MODE_ALIASED);
        for(auto& entry:assets){
            auto a=&entry.second;
            int i=a->index;
            if(!a->placed||!valid(i))continue;
            auto center=a->position(now);
            if(now<a->moving+195 && a->moving)more=true;
            if(center.y+g.row/2<g.top || center.y-g.row/2>s.h-16)continue;
            float target=i==pressed?.96f:(hover==i && !receiving?1.045f:1.f);
            ease(a->zoom,target,95);
            float zoom=a->zoom,alpha=i==drag?(desktop->copying?.82f:.26f):1.f;
            if(animate&&a->arrived && now-a->arrived<185){
                float t=(now-a->arrived)/185.f;
                zoom*=1-.09f*(1-t)+.045f*sinf(3.14159f*t);
                alpha*=min(1.f,t*2);more=true;
            }
            paintItem(*a,center,i,alpha,zoom);
        }
        if(removed && now-removed<150 && animate){
            float t=(now-removed)/150.f;
            paintItem(leaving,leaving.to,-1,1-t,1-.09f*t);more=true;
        }else leaving={};
        draw.rt->PopAxisAlignedClip();
        float limit=g.limit(total());
        if(limit>0 && barAlpha>0){
            float height=max(18.f,g.view*g.view/(g.view+limit));
            float y=g.top+(g.view-height)*scroll/limit;
            draw.fill({s.w-8,y,s.w-5,y+height},1.5f,ink,.47f*barAlpha);
        }
    }
    if(draw.end())draw.present(hwnd);
    else {assets.clear();preview={};draw.init();layout();}
    if(!more && frameRunning){KillTimer(hwnd,Frame);frameRunning=false;}
}
inline void App::scrollBy(float amount){
    float next=clamp(scroll+amount,0.f,Grid(s).limit(total()));
    if(next==scroll)return;
    scroll=next;hover=-1;cancelTip();barAlpha=1;SetTimer(hwnd,Bar,720,nullptr);layout();
}
inline void App::add(vector<wstring> paths,int where){
    auto unique=s.unique(paths);if(unique.empty())return;
    where=clamp(where,0,count());
    s.paths.insert(s.paths.begin()+where,unique.begin(),unique.end());
    Grid g(s);float y=(where/g.cols)*g.row;
    if(y<scroll)scroll=y;else if(y+g.row>scroll+g.view)scroll=y+g.row-g.view;
    preview={};hover=-1;layout(true);
    for(auto& p:unique){auto it=assets.find(p);if(it!=assets.end())it->second.arrived=tick();}
    changed();
}
inline void App::remove(int i){
    if(!valid(i))return;
    if(auto a=asset(i)){leaving=*a;removed=tick();}
    assets.erase(s.paths[i]);s.paths.erase(s.paths.begin()+i);preview={};hover=-1;cancelTip();
    layout(true);changed();
}
