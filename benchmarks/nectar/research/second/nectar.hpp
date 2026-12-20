#pragma once
#include "macro_view.hpp"
#include "light_frame.hpp"
namespace lab {
// H: art-directed studio portrait. In addition to sampled emitters,
// the field, grazing lights, reflected panels and the fill are fitted.
// They are not a transport solution; see PulpVolume for the control.
struct Nectar {
  Portrait lens;
  LightFrame lighting;
  MacroView view;
  void camera(Framing frame) { view.set(lens,frame); }
  void light(int degrees,int percent) { lighting.set(lens.studio.base,degrees,percent); }
  float rotation;
  Nectar(const Mesh& mesh,float yaw)
      :lens(mesh,yaw,.036f,.64f),rotation(yaw) {
    auto& rig=lens.studio;
    rig.coating=WildStudio::Coat::Contact;
    rig.base.lights[0]=Softbox({-.62f,2.56f,3.3f},{},{1,.83f,.81f},2.59f,2.91f,19.1f,1.28f,0);
    rig.base.lights[1]=Softbox({-2.62f,2.34f,-1.75f},{},{1,.86f,.86f},2.26f,1.59f,19.6f,1.28f,.1f);
    lighting.bind(rig.base);
  }
  Ray primary(Ray frame,const Samples& s) const {
    return view.primary(lens,frame,s);
  }
  V skin(Ray r,Hit hit,const Samples& s,V bg) const {
    const auto& mesh=lens.mesh;
    const auto& rig=lens.studio;
    if(hit.id<0){
      const float h=view.backdrop(r);
      return (bg*(.90f-.10f*h)+V(.29,.39,.58)*ease(.1f,-1.f,h))*(V(1.14f,1.03f,.962f));
    }
    const auto v=mesh.sample(hit);
    const auto& p=v.local;
    // Only tissue detail stays in object coordinates. All fitted strips,
    // fill and rim directions move with the panels, not with the camera.
    const V point=lighting.local(v.p);
    const float height=point.y-.174f*point.x;
    const float power=.5f*(rig.base.lights[0].power/19.1f+rig.base.lights[1].power/19.6f);
    if(power<=0)return {};
    const float tip=ease(.282f,.817f,height);
    const float sun=ease(-.245f,.459f,height);
    const float left=ease(.32f,-.60f,point.x);
    const V worldN=dot(v.n,r.d)<0 ? v.n:-v.n;
    if(mesh.faces[hit.id].kind!=Gel){
      return rig.base.trace(r,hit,s,bg)*V(3.30f,2.85f,1.8f)*(.27f+.59f*sun+.49f*left)*(.78f+.67f*noise(p*14))+
             V(.118f,.0457f,.011f)*(.127f+.736f*sun+.441f*left)*max(0.f,.59f+1.03f*noise(p*69))*power;
    }
    const Field pore=field(p*V(430,554,489));
    const float grain=noise(p*817)+.81f*pore.value;
    const float dew=sat(.42f+.62f*grain);
    const float rim=sq(sat(1+dot(worldN,r.d)));
    const V grad=turn(
          pore.grad*.038f+field(p*167).grad*.016f+field(p*35).grad*.023f+field(p*86).grad*.012f,rotation);
    const V worldMicro=unit(worldN+grad-worldN*dot(grad,worldN));
    const V worldRefl=reflect(r.d,worldMicro);
    const V origin=v.p+worldN*.00032f;
    // One visibility sample per panel. No nearest-material query is
    // needed here. The rear panel can exit the closed drupe once.
    float direct=0,through=0;
    for(int j=0;j<2;j++) {
      const auto& box=rig.base.lights[j];
      const V delta=box.sample(s.at(6+2*j),s.at(7+2*j))-v.p;
      const float dist=length(delta);
      const V light=delta/dist;
      const float flux=box.power*sat(-dot(light,box.normal))/sq(dist);
      const float cosine=dot(worldN,light);
      if(cosine>0){
        const Ray sh={origin,light};
        if(mesh.trace<true>(sh,visible,dist).id<0){
          float mask=rig.coating==WildStudio::Coat::Contact &&
            rig.down.trace<true>(sh,visible,dist).id>=0 ? .49f:1.f;
          direct+=flux*sat((dot(worldMicro,light)+.28f)/1.28f)*mask;
        }
      } else if(j==1){
        Ray path={v.p-worldN*.00024f,light};
        const auto exit=mesh.trace(path,1u<<Gel,.6f);
        if(exit.id>=0 && dot(mesh.normal(exit),light)>0 &&
           mesh.trace<true>({path.at(exit.t+.00018f),light},visible,dist-exit.t).id<0)
          through+=flux*(-cosine)*expf(-6.1f*exit.t);
      }
    }
    // Cosine-weighted near contact, not an energy-conserving volume solver.
    const float phi=tau*s.at(4),rho=sqrtf(s.at(5));
    const V a=perp(worldN);
    const V dir=worldN*sqrtf(1-rho*rho)+(a*cosf(phi)+cross(worldN,a)*sinf(phi))*rho;
    const auto h=mesh.trace({origin,dir},1u<<Gel,.16f);
    // Sampled terms already include panel power; evaluate the empirical
    // response at unit power, then scale once, in linear light.
    direct/=power; through/=power;
    const V ng=lighting.local(worldN),n=lighting.local(worldMicro);
    const V eye=lighting.local(r.d),refl=lighting.local(worldRefl);
    // Warm, empirical return between neighbouring drupelets.
    const float ao=h.id<0?1:1-.51f*sq(1.f-h.t/.16f);
    const float key=sat(dot(n,unit(V(-.47f,.84f,.27f))));
    const float ripe=noise(p*9)+.43f*noise(p*26);
    const float material=1+.29f*ripe+.263f*grain;
    const float core=ease(-.55f,.74f,height);
    const float fill=.0079f+.358f*sq(sun)*(.54f+.18f*key+.22f*left)+.197f*sq(core);
    const float diffuse=.062f*direct*(.32f+.79f*sun)+.55f*through;
    const float edge=.005f*key*left+.0097f*left+.001f*sun*left;
    V c=V(1.01f,.00016f,.00049f)*((fill+diffuse)*(.105f+.679f*ease(.469f,.104f,point.x)+1.127f*tip*(1-left))+edge)*material+V(.00106f,.00081f,.00259f)*(1-sun);
    c+=V(.063f,.0003f,.0004f)*rim*(.16f+.36f*left)*(.31f+.54f*dew);
    c*=ao;
    if(h.id>=0) {
      const float gap=ease(.095f,.001f,h.t);
      const float facing=sat(-dot(mesh.normal(h),dir));
      c+=V(.416f,.00039f,.00048f)*gap*facing*sq(.15f+.85f*sun+.18f*left);
      const float glow=powf(sat(gap+.34f),2)*sat(.5f-ng.y)*sat(.64f+ng.x)*ease(-.57f,.04f,height);
      c+=V(.173f,.0004f,.0003f)*glow;
    }
    c+=V(.36f,.0021f,.0009f)*sat(-ng.y)*sq(sat(dot(ng,V(-.83f,-.63f,.25f))))*ao*core*sun;
    const float sky=sat(dot(ng,unit(V(-.26f,.94f,-.28f))));
    const float cloud=sat(dot(ng,unit(V(-.92f,.41f,-.33f))));
    const float contour=sat(.83f+dot(ng,eye));
    const float lace=powf(sat(.36f+1.46f*grain),1.71f);
    c+=V(1,.685f,.642f)*sq(sky)*(.19f+1.67f*contour)*lace*ao*(.001f+.86f*tip);
    c+=V(1,.602f,.516f)*sq(cloud)*(.22f+1.13f*contour)*lace*ao*(.002f+tip*.89f+left*.011f)*(.15f+.96f*sun);
    c+=V(.157f,.0004f,.0011f)*sq(cloud)*(.11f+.27f*left)*ao;
    c+=V(.039f,.0008f,.0006f)*sq(sky)*(1-sun)*ao;
    const float waxEdge=sat(.24f-.89f*dot(ng,unit(V(.92f,-.18f,-.37f))));
    const float viewFade=sat(2.15f+2.48f*dot(ng,eye));
    const float returnLight=powf(sat(.06f+.77f*left+.21f*key),2.5f);
    const float rimRed=returnLight*(.11f+.46f*sun)*sq(waxEdge)*sq(viewFade);
    c+=V(.096f,.0004f,.0005f)*rimRed*(.31f+ao);
    const float slope=sat((.3f-ng.y)*1.32f);
    const float film=ease(-.89f,-.42f,height)*ease(.76f,.04f,height);
    const float vessel=sat(.27f+noise(p*V(171,131,93))+.64f*grain);
    c+=V(.244f,.00016f,.00023f)*powf(sat(dot(n,unit(V(-.44f,-.86f,-.14f)))),3.4f)*
       (.14f+.27f*left+.43f*core)*film*(.14f+.86f*vessel)*ao;
    c+=V(.016f,.0001f,.0001f)*sq(slope)*core*(1.06f-left)*film*(.1f+vessel);
    c*=.51f+.48f*ease(-.581f,.46f,height)+.127f*grain;
    const float scatter=ease(-.619f,.54f,height)*(.48f+.48f*left);
    const float redLobe=sq(sat(dot(ng,unit(V(-.46f,-.653f,-.32f)))));
    c+=V(.141f,.00017f,.00024f)*scatter*sq(slope)*ao*(.25f+redLobe)*(.85f+.37f*vessel);
    c+=V(.089f,.00014f,.00051f)*sq(film)*powf(sat(dot(ng,unit(V(-.77f,-.411f,.189f)))),6)*sq(ao)*(.17f+.72f*vessel);
    c+=V(.082f,.00016f,.00031f)*sq(rim)*sq(film)*sq(ao)*(.56f+vessel);

    c+=V(.028f,.00018f,.00047f)*sq(film)*sat(dot(ng,unit(V(-.39f,.71f,.41f))))*ao*(.43f+.89f*vessel);
    c+=V(.216f,.0003f,.0011f)*sq(film)*powf(sat(dot(ng,unit(V(-.72f,-.62f,-.22f)))),4)*ao*(.23f+.95f*vessel);
    c+=V(.0006f,.0005f,.0013f)*(1-sun);
    const float flag=powf(sat(dot(ng,unit(V(-.83f,-.369f,-.28f)))),3.4f);
    c+=V(.11f,.00026f,.00033f)*film*left*flag*sq(ao)*(.38f+.531f*grain);
    c+=V(.056f,.000073f,.0002f)*film*sq(left)*sq(slope)*sq(ao)*vessel;
    const float half=sat(.67f+1.64f*ng.y);
    c+=V(.022f,.00019f,.00039f)*core*sq(half)*key*film*ao*(.26f+vessel);
    c+=V(.062f,.00019f,.00031f)*sq(rim)*sq(film)*core*(.29f+vessel);
    c+=V(.132f,.0004f,.0003f)*sq(sat(-ng.y))*sq(core)*ao*sat(.49f+grain);

    c+=V(.42f,.063f,.044f)*rimRed*(.09f+.51f*lace)*ao;
    c+=V(.015f,.00017f,.00019f)*(.13f+.92f*core)*sq(sat(1.16f-.71f*ng.y))*ease(.55f,-.19f,point.x);

    const float velvet=sq(ease(-.23f,.66f,grain))*(.52f+.48f*key);
    c+=V(.056f,.00022f,.00015f)*velvet*(.16f+rim+.27f*left)*ao;
    c+=V(.22f,.012f,.007f)*velvet*rim*ao;
    c+=V(.091f,.00027f,.00041f)*ease(-.49f,.12f,height)*ease(.6f,-.21f,height)*key*ao;
    // Two finite, reflected panels. Shape lives in light space.
    if(refl.z>.025f && dot(refl,ng)>0){
      const float t=(3.48f-point.z)/refl.z;
      const V p1=point+refl*t;
      const float dx=abs(p1.x+.273f+.158f*p1.y),dy=abs(p1.y-1.951f);
      const float arc=ease(.252f,.477f,height);
      const float q=max(dx/(.711f+1.383f*arc),dy/(.777f+2.481f*arc));
      const float feather=.155f+.14f*dew;
      const float q1=sqrtf(sq(dx/(.791f+1.49f*arc))+sq(dy/(1.1f+2.511f*arc)));
      const float box=ease(1+feather,1-feather,.47f*q+.53f*q1);
      const V pos=point+refl*((3.f-point.z)/refl.z);
      const float bead=sat(1.12f-max(abs(pos.x+.124f)/.869f,abs(pos.y-.547f)/.626f));
      if((box+bead)>0 && mesh.trace<true>({origin,worldRefl},visible,t).id<0){
        const float wax=sat(.58f+.48f*noise(p*51)+.52f*grain);
        const float shine=(box*(.05f+.439f*sun+.119f*tip)+1.26f*bead*sat(1.0f-.91f*arc)*(.393f+.843f*sun))*(.19f+1.04f*wax)*(.279f+1.01f*left);
        c+=V(1,.613f,.579f)*shine;
      }
    }
    c+=V(.51f,.23f,.21f)*(.84f*rim+.027f*sq(key))*sq(tip)*(.07f+1.29f*dew)*ao;
    // The fibres stand out on shoulders that face the upper rim.
    const float bounce=sat(dot(ng,unit(V(-.45f,.88f,-.51f))));
    const float back=sat(.71f-dot(ng,-eye));
    const float bloom=powf(sat(.34f+1.22f*grain),2.2f);
    const float fine=sq(sat(dot(ng,unit(V(-.83f,.57f,-.25f)))));
    const float veil=(.085f*powf(sat(back*2),1.9f)+1.68f*bounce*bounce+.78f*fine*back)*bloom;
    c+=V(1,.578f,.52f)*veil*ao*(.003f+.39f*tip+.006f*left);
    c+=V(.19f,.0003f,.0006f)*sq(sat(.66f-dot(ng,-eye)))*left*sq(ao);
    c+=V(.34f,.0013f,.0018f)*ease(-.47f,.48f,height)*sat(-ng.y)*core*(.44f+.3f*grain)*ao;
    c+=V(.042f,.032f,.029f)*sq(sq(dew))*tip*(.14f+key)*ao;
    const V rake=unit(V(-2.7f,.21f,-.82f)-point);
    const float graze=sat(dot(n,rake))*left;
    if(graze>0 && mesh.trace<true>({origin,lighting.world(rake)},visible,2.83f).id<0)
      c+=V(.816f,.36f,.32f)*graze*(.001f+sq(sq(rim)))*(.035f+1.4f*dew);
    return vmax(c*V(1,.94f,.972f),0)*power;
  }
  V trace(Ray ray,Hit hit,const Samples& s,V bg) const {
    const V under=skin(ray,hit,s,bg);
    const auto& rig=lens.studio;
    if(rig.coating==WildStudio::Coat::Off)return under;
    const auto h=rig.down.trace(ray,visible,hit.t);
    if(h.id<0)return under;
    const auto hair=rig.down.sample(h);
    const auto scatter=relight(rig.base,lens.mesh,rig.down,hair,ray,s,rig.coating==WildStudio::Coat::Contact);
    const float side=1-sat(abs(dot(hair.n,ray.d)));
    const float exposure=ease(.071f,.72f,hair.p.y-.046f*lighting.local(hair.p).x);
    const float gain=.026f+1.86f*sq(exposure)+1.594f*sq(side);
    return under*.842f+scatter*V(.89f,.78f,.74f)*gain;
  }
};
}
