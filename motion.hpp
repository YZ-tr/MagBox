#pragma once
#include "platform.hpp"

namespace motion {
// Timeline in milliseconds. A delayed start is used for a small batch of drops.
inline float phase(uint64 now,uint64 start,unsigned duration){
    if(!start)return 1;
    if(now<=start)return 0;
    return min(1.f,float(now-start)/duration);
}
// Cubic with an adjustable overshoot and zero velocity at rest.
inline float pop(float t,float spring){
    float u=1-t;
    return 1+u*u*(spring-(1+spring)*u);
}
constexpr unsigned shiftMs=215,landMs=255,rippleMs=310,previewMs=245;
inline Pt slide(Pt from,Pt to,float t){
    float dx=to.x-from.x,dy=to.y-from.y;
    float factor=pop(t,1.25f);
    // Crossing a row can be much longer than moving by one cell.
    if(factor>1)factor=min(factor,1+3.f/max(1.f,max(fabsf(dx),fabsf(dy))));
    return {from.x+dx*factor,from.y+dy*factor};
}
struct Spring {
    float value=1,velocity=0;
    // Exact damped oscillator step. Keep velocity when the pointer changes
    // direction so fast sweeps and repeated presses don't restart a tween.
    bool step(float target,float ms,bool enabled){
        if(!enabled||ms>=350){value=target;velocity=0;return false;}
        if(value==target&&velocity==0)return false;
        float t=ms*.001f,k=target<1?37.f:24.f,w=target<1?32.f:30.f;
        float x=value-target,v=velocity;
        float decay=expf(-k*t),cosine=cosf(w*t),sine=sinf(w*t)/w;
        value=target+decay*(x*cosine+(v+k*x)*sine);
        velocity=decay*(v*cosine-(k*v+(k*k+w*w)*x)*sine);
        if(fabsf(value-target)<.0008f&&fabsf(velocity)<.04f){
            value=target;velocity=0;return false;
        }
        return true;
    }
};
}
