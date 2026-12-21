#pragma once
#include "wild.hpp"
namespace lab {
// Perspective thin lens. Focus plane chosen through the leading drupelets.
// Units: 1 model unit is 12.5 mm. The extra random dimensions do not reuse
// sample 0/1 (image plane), or 4..9 (ambient and panels).
struct Portrait {
  const Mesh& mesh;
  WildStudio studio;
  float aperture,focus;
  bool botanical;
  Portrait(const Mesh& m,float angle,float a=.061f,float f=.60f,bool b=false)
    :mesh(m),studio(m,angle),aperture(a),focus(f),botanical(b) {
    if(botanical) {
      auto &panel=studio.base.lights[0];
      panel.width=2.87f; panel.height=3.27f; panel.reflection=3.31f;
      studio.base.lights[1].reflection=1.23f;
    }
  }
  Ray primary(Ray frame,const Samples& s) const {
    constexpr float distance=9.f;
    const float r=aperture*sqrtf(s.at(2)),phi=tau*s.at(3);
    const V origin={r*cosf(phi),r*sinf(phi),distance};
    const V point={frame.o.x*(distance-focus)/distance,frame.o.y*(distance-focus)/distance,focus};
    return {origin,unit(point-origin)};
  }
  V trace(Ray ray, Hit hit,const Samples& s,V bg) const {
    if(hit.id<0) return studio.trace(ray,hit,s,bg);
    V color=studio.trace(ray,hit,s,bg);
    if(!botanical || mesh.faces[hit.id].kind!=Gel)return color;
    auto v=mesh.sample(hit);
    // Approximate single transmission toward a rear diffuser. Reject occluded
    // exits; intersecting drupelets are not a watertight homogeneous medium.
    V back=unit(V(-2.28f,1.45f+2.33f*(s.at(10)-.5f),-2.f+2.23f*(s.at(11)-.5f))-v.p);
    float cosIn=sat(-dot(v.n,back)), trans=0;
    if(cosIn>0){
      auto origin=v.p+back*.00034f;
      Hit exit=mesh.trace({origin,back},1u<<Gel,.52f);
      if(exit.id>=0 && dot(mesh.normal(exit),back)>0 &&
          mesh.trace<true>({origin+back*(exit.t+.0004f),back},1u<<Gel,2.f).id<0)
        trans=cosIn*expf(-5.4f*exit.t);
    }
    const float crown=ease(.20f,.64f,v.p.y-.23f*v.p.x);
    const float low=ease(.32f,-.29f,v.p.y);
    const float light=sat(dot(v.n,unit(V(-.35f,1,.45f))));
    const float reflectance=ease(.003f,.065f,color.y);
    const float variation=noise(v.local*17)*.14f+noise(v.local*159)*.17f;
    V result=color*mix(V(1.13f,.91f,.88f),V(.76f,.42f,.47f),low)*
             (1+variation);
    result+=V(1,.014,.004)*(.96f*trans+.012f*light*(1-crown)+.057f*crown);
    result+=V(1,.84,.79)*(.08f*crown*(.32f+light)*(.02f+.98f*reflectance));
    return result;
  }
};
}
