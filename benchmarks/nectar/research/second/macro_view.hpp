#pragma once
#include "../lens.hpp"

namespace lab {
// Integer ABI shared by the CLI and the browser. Optical distances and
// offsets are in thousandths of one model unit, not f-stops or SI units.
struct Framing {
  int elevation=0,zoom=100,x=0,y=0,focus=640,aperture=36;
  bool valid() const {
    return elevation>=-82 && elevation<=82 && zoom>=50 && zoom<=500 &&
           x>=-1100 && x<=1100 && y>=-1100 && y<=1100 &&
           focus>=-1200 && focus<=1200 && aperture>=0 && aperture<=120;
  }
};

// The same physical lens and pose are used for the empirical response and
// the volume control. Film offsets are applied before generating the ray.
// No image data is scaled, warped, refocused or reprojected here.
struct MacroView {
  float sine=0,cosine=1,dx=0,dy=0,scale=1;
  void set(Portrait& lens,Framing f) {
    const double a=f.elevation*(3.14159265358979323846/180.);
    sine=float(std::sin(a));cosine=float(std::cos(a));
    dx=f.x/1000.f;dy=f.y/1000.f;scale=100.f/f.zoom;
    lens.aperture=f.aperture/1000.f;lens.focus=f.focus/1000.f;
  }
  V world(V v)const {
    constexpr float pitch=.017f,roll=.011f;
    const float x=v.x*cosf(roll)+v.y*sinf(roll);
    const float y=v.y*cosf(roll)-v.x*sinf(roll);
    const float c=y*cosf(pitch)+v.z*sinf(pitch),d=v.z*cosf(pitch)-y*sinf(pitch);
    return {x,c*cosine+d*sine,d*cosine-c*sine};
  }
  Ray primary(const Portrait& lens,Ray frame,const Samples& s)const {
    frame.o.x=frame.o.x*scale+dx+.014f;
    frame.o.y=frame.o.y*scale+dy+.017f;
    const Ray q=lens.primary(frame,s);
    return {world(q.o),world(q.d)};
  }
  float backdrop(const Ray& r)const {
    // Keep the paper sweep behind the fruit even at the elevation stops.
    const auto undo=[this](V v){return V{v.x,v.y*cosine-v.z*sine,v.z*cosine+v.y*sine};};
    const Ray q={undo(r.o),undo(r.d)};
    return q.at(-q.o.z/q.d.z).y;
  }
};
}
