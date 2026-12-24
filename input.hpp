#pragma once
#include "box.hpp"

struct Source final:IDropSource{
    ULONG refs=1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** p)override{
        if(!p)return E_POINTER;*p=nullptr;
        if(id!=IID_IUnknown&&id!=IID_IDropSource)return E_NOINTERFACE;
        *p=static_cast<IDropSource*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{return --refs;}
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape,DWORD keys)override{
        if(escape || (keys&MK_RBUTTON))return DRAGDROP_S_CANCEL;
        return (keys&MK_LBUTTON)?S_OK:DRAGDROP_S_DROP;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD)override{return DRAGDROP_S_USEDEFAULTCURSORS;}
};
inline HRESULT setBlock(IDataObject* object,CLIPFORMAT type,HGLOBAL mem){
    if(!mem)return E_OUTOFMEMORY;
    FORMATETC fmt{type,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM st{};st.tymed=TYMED_HGLOBAL;st.hGlobal=mem;
    HRESULT hr=object->SetData(&fmt,&st,TRUE);
    if(FAILED(hr))GlobalFree(mem);
    return hr;
}
inline ComPtr<IDataObject> fileData(const wstring& path){
    ComPtr<IDataObject> object;
    if(FAILED(SHCreateDataObject(nullptr,0,nullptr,nullptr,IID_PPV_ARGS(&object))))return {};
    size_t bytes=(path.size()+2)*sizeof(wchar_t);
    auto mem=GlobalAlloc(GHND,sizeof(DROPFILES)+bytes);
    auto block=static_cast<DROPFILES*>(GlobalLock(mem));
    if(!block){GlobalFree(mem);return {};}
    block->pFiles=sizeof(DROPFILES);block->fWide=TRUE;
    memcpy(block+1,path.c_str(),bytes-sizeof(wchar_t));
    GlobalUnlock(mem);
    if(FAILED(setBlock(object.Get(),CF_HDROP,mem)))return {};
    auto pref=GlobalAlloc(GHND,sizeof(DWORD));
    auto p=static_cast<DWORD*>(GlobalLock(pref));
    if(!p){GlobalFree(pref);return {};}
    *p=DROPEFFECT_COPY;GlobalUnlock(pref);
    if(FAILED(setBlock(object.Get(),CLIPFORMAT(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT)),pref)))return {};
    return object;
}
inline vector<wstring> getFiles(IDataObject* object){
    FORMATETC fmt{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM st{};vector<wstring> result;
    if(SUCCEEDED(object->GetData(&fmt,&st))){
        auto handle=static_cast<HDROP>(st.hGlobal);
        UINT n=DragQueryFileW(handle,0xffffffff,nullptr,0);
        for(UINT i=0;i<n;++i){
            UINT size=DragQueryFileW(handle,i,nullptr,0);
            if(!size||size>32766)continue;
            wstring path(size+1,0);
            if(DragQueryFileW(handle,i,path.data(),size+1)==size){path.resize(size);result.push_back(std::move(path));}
        }
        ReleaseStgMedium(&st);
    }
    return result;
}
inline void App::resetDrop(){
    if(desktop->target==this){
        desktop->target=nullptr;desktop->copying=false;
        if(desktop->source)desktop->source->frame();
    }
    KillTimer(hwnd,Scroll);edgeScroll=0;gap=-1;receiving=false;incoming.clear();
    layout(true);
}
inline void App::updateDrop(Pt point){
    dropAt=point;
    int dir=point.y<Grid(s).top+16?-1:point.y>s.h-32?1:0;
    if(edgeScroll!=dir){
        edgeScroll=dir;
        if(dir)SetTimer(hwnd,Scroll,50,nullptr);else KillTimer(hwnd,Scroll);
    }
    int target=Grid(s).slot(point,scroll,max(0,count()-(drag>=0?1:0)));
    if(target!=gap){gap=target;layout(true);}
}
inline HRESULT DropTarget::DragEnter(IDataObject* data,DWORD keys,POINTL pt,DWORD* effect){
    app->cancelTip();
    if(!app->activeDrag)app->incoming=app->s.unique(getFiles(data));
    if(app->activeDrag || !app->incoming.empty()){
        if(app->preview.index>=0)app->closePreview();
        app->receiving=true;app->hover=-1;desktop->target=app;
    }
    return DragOver(keys,pt,effect);
}
inline HRESULT DropTarget::DragOver(DWORD keys,POINTL pt,DWORD* effect){
    DWORD allowed=*effect;
    *effect=DROPEFFECT_NONE;
    if(!app->receiving)return S_OK;
    bool copy=desktop->source&&desktop->source!=app&&(keys&MK_CONTROL);
    if(copy!=desktop->copying){
        desktop->copying=copy;
        if(desktop->source)desktop->source->frame();
    }
    if(!app->activeDrag && (allowed&DROPEFFECT_LINK))*effect=DROPEFFECT_LINK;
    else if(allowed&DROPEFFECT_COPY)*effect=DROPEFFECT_COPY;
    if(*effect)app->updateDrop(app->screen({pt.x,pt.y}));
    return S_OK;
}
inline HRESULT DropTarget::DragLeave(){app->resetDrop();return S_OK;}
inline HRESULT DropTarget::Drop(IDataObject*,DWORD keys,POINTL pt,DWORD* effect){
    DragOver(keys,pt,effect);
    int at=app->gap;app->gap=-1;
    if(*effect && at>=0){
        if(app->valid(app->drag)){
            app->s.move(app->drag,at);app->drag=at;app->changed();
            if(auto a=app->asset(at))app->land(*a,tick(),true);
        }else{
            auto source=desktop->source;
            // Only commit a move after a new reference was actually inserted.
            // Shell targets always receive COPY, even for a cross-box drag.
            int before=app->count();
            app->add(std::move(app->incoming),at);
            if(source && source!=app && !(keys&MK_CONTROL) && app->count()==before+1 &&
               source->valid(source->drag) && equalPath(app->s.paths[at],source->s.paths[source->drag])){
                int index=source->drag;source->drag=-1;source->remove(index);
            }
            if(source)desktop->save();
        }
    }
    app->resetDrop();return S_OK;
}
inline void App::startDrag(int i){
    if(!valid(i)||desktop->source||desktop->modal)return;
    auto data=fileData(s.paths[i]);if(!data){notice(hwnd,L"无法创建系统文件拖放对象。");return;}
    desktop->source=this;cancelTip();activeDrag=true;hover=-1;drag=i;frame();
    Source source;DWORD effect=0;
    DoDragDrop(data.Get(),&source,DROPEFFECT_COPY,&effect);
    desktop->source=nullptr;desktop->copying=false;drag=-1;activeDrag=false;resetDrop();
}
inline int App::edge(Pt p)const{
    if(s.locked)return 0;
    float corner=(p.x<20||p.x>s.w-20)&&(p.y<20||p.y>s.h-20)?14.f:6.f;
    return (p.x<corner?1:p.x>s.w-corner?2:0)|(p.y<corner?4:p.y>s.h-corner?8:0);
}
inline void App::motion(POINT client){
    if(activeDrag)return;
    POINT here=client;ClientToScreen(hwnd,&here);mouse=local(client);
    if(!tracking){
        TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);tracking=true;
        if(!receiving)layout(false,true);
        if(!valid(hit(mouse))&&!s.showName)SetTimer(hwnd,Tip,680,nullptr);
    }
    if(GetCapture()==hwnd){
        int dx=here.x-down.x,dy=here.y-down.y;
        if(std::abs(dx)>=GetSystemMetricsForDpi(SM_CXDRAG,GetDpiForWindow(hwnd)) ||
           std::abs(dy)>=GetSystemMetricsForDpi(SM_CYDRAG,GetDpiForWindow(hwnd)))dragged=true;
        if(!dragged)return;
        if(pan){
            preview.offset={panStart.x+dx/dpi,panStart.y+dy/dpi};constrainPan();redraw();return;
        }
        if(pressed>=0){
            int i=pressed;pressed=-1;ReleaseCapture();
            if(auto a=asset(i);a&&!a->missing)startDrag(i);
            return;
        }
        if(resize<0||s.locked)return;
        if(!resize){
            SetWindowPos(hwnd,nullptr,start.left+dx,start.top+dy,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
        }else{
            RECT r=start;int limit=px((160+2*pad)*dpi);
            if(resize&1)r.left=min(r.left+dx,r.right-limit);
            if(resize&2)r.right=max(r.right+dx,r.left+limit);
            if(resize&4)r.top=min(r.top+dy,r.bottom-limit);
            if(resize&8)r.bottom=max(r.bottom+dy,r.top+limit);
            SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_NOZORDER);
        }
        return;
    }
    if(preview.index>=0){redraw();return;}
    int next=hit(mouse);
    if(next!=hover){
        cancelTip();hover=next;frame();
        if(valid(hover)||!s.showName)SetTimer(hwnd,Tip,630,nullptr);
    }else if(expandable(hover))redraw();
}
inline void App::button(bool push,POINT client){
    if(activeDrag)return;
    mouse=local(client);POINT pt=client;ClientToScreen(hwnd,&pt);
    cancelTip();
    if(push){
        down=pt;dragged=false;pan=false;pressPreview=false;
        GetWindowRect(hwnd,&start);resize=edge(mouse);
        if(!resize && valid(preview.index)){
            resize=-1;pan=!contains(closeButton(),mouse);panStart=preview.offset;
        }else if(!resize && (pressed=hit(mouse))>=0){
            pressPreview=expandable(pressed)&&contains(expandButton(pressed),mouse);
        }else if(s.locked)return;
        SetCapture(hwnd);frame();
    }else if(GetCapture()==hwnd){
        int i=pressed;
        bool clicked=!dragged && std::abs(pt.x-down.x)<GetSystemMetricsForDpi(SM_CXDRAG,GetDpiForWindow(hwnd))
            && std::abs(pt.y-down.y)<GetSystemMetricsForDpi(SM_CYDRAG,GetDpiForWindow(hwnd));
        bool inPreview=preview.index>=0 && resize==-1;
        bool action=pressPreview;
        pressed=-1;pan=false;resize=0;ReleaseCapture();frame();
        if(!clicked)return;
        if(inPreview){
            if(contains(closeButton(),mouse))closePreview();
            return;
        }
        if(valid(i)&&hit(mouse)==i){
            // Very short taps may arrive between two paints.
            if(animate)if(auto a=asset(i);a&&a->zoom.value>.979f)a->zoom={.979f,0};
            if(action)previewImage(i);else open(i);
        }
    }
}
