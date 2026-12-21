import * as T from "three";
import { studioUniforms, studioGLSL } from "./studio.js";
const gelStudio = `
${studioGLSL}
// Two coloured strip lights reflected by a polished, nonmetallic skin.
// h is a view-space half vector. The cards bend around each lobe, not the viewport.
vec3 lacquer(vec3 c,vec3 n,vec3 axis,vec3 p,float seed,float broad){
 vec2 h=n.xy+.053*axis.xy+.019*vec2(sin(seed*14.),cos(seed*5.));
 h+=.009*sin(p.xy*.083+p.yx*.035)+.018*sin(6.*h.yx+seed);
 float r=length(h);
 float lip=1.-smoothstep(.04-.023*broad,.099-.021*broad,abs(r-.837));
 float left=lip*(1.-smoothstep(.318,.52,abs(h.y+.195+.04*cos(seed))))*step(h.x,0.);
 float arc=(1.-smoothstep(.021,.061,abs(r-.821)))*(1.-smoothstep(.212,.397,abs(h.x-.336)))*step(0.,h.y);
 float power=mix(.12,1.,smoothstep(-.23,.62,axis.x+axis.y));
 float neon=max(left*(1.-.36*smoothstep(.22,.74,axis.x)),arc*power);
 vec3 tint=vec3(.985,.208,.844)+vec3(.018,.047,.049)*sin(4.*h.y+seed);
 // Combine in approximately linear light; retain surface structure under each reflection.
 c=sqrt(mix(c*c,tint*tint,neon*(.91+.06*sin(5.*h.x+seed))));
 float grazing=pow(1.-clamp(n.z,0.,1.),5.);
 c=mix(c,vec3(1.,.675,.61),.49*grazing);
 float key=exp(-dot((h-vec2(.716,.185))/vec2(.06,.082),(h-vec2(.716,.185))/vec2(.06,.082)));
 float strip=(1.-smoothstep(.011,.049,abs(r-.911)))*(1.-smoothstep(.098,.306,abs(h.y-.293)))*step(.3,h.x);
 float strength=(.49+.49*smoothstep(-.56,.44,axis.x))*(.75*key+.48*strip);
 c=sqrt(mix(c*c,vec3(1.,.91,.85),strength));
 vec2 d=(h-vec2(.721,.188))/vec2(.033,.048);
 c+=vec3(.069,.135,.159)*exp(-dot(d,d));
 return c;
}
`;
const studio = `
${gelStudio}
 varying vec3 P,N,D,B;
 float sq(float x){return x*x;}
 float spot(vec2 p,vec2 r){p/=r;return exp(-dot(p,p));}
 float panel(vec2 p, vec2 r,float feather){
  vec2 d=abs(p/r);return 1.-smoothstep(1.-feather,1.+feather,length(d*d));
 }
 void main(){
  vec3 n=normalize(N);if(n.z<0.)n=-n;
  vec3 key=normalize(vec3(-.62,.76,.59));
  float light=dot(n,key);
  vec3 col;
  #if KIND==0
   vec3 b=normalize(B);
   float l=dot(b,key);
   vec3 q=P/266.;
   float z=clamp(b.z,0.,1.);
   float edge=pow(1.-z,2.);
   float cavity=1.-smoothstep(.016,.18,length(n-b));
   // Deep cherry absorption under a luminous, translucent red shell.
   col=mix(vec3(.671,.001,.004),vec3(.792,.008,.011),smoothstep(-.59,.62,l));
   col+=vec3(.084,.008,.005)*spot(q.xy-vec2(.08,-.49),vec2(.58,.41));
   col+=vec3(.116,.014,.017)*smoothstep(.48,.82,b.x);
   col*=.91+.09*cavity;
   vec3 slope=n-b;
   float wall=dot(slope,vec3(-.73,.62,.12));
   col*=1.+.52*min(0.,wall);
   col+=vec3(.45,.31,.36)*max(0.,wall);
   col+=vec3(.27,.32,.39)*smoothstep(.25,.45,wall);
   col+=vec3(.13,.09,.17)*smoothstep(.32,.44,-slope.x);
   col+=vec3(.16,.1,.14)*smoothstep(.31,.42,slope.y);
   col+=vec3(.054,.012,.029)*spot(q.xy-vec2(-.21,-.22),vec2(.52,.55));
   col*=1.-.37*spot(q.xy-vec2(0.,.72),vec2(.45,.12));
   // The clear coat bridges the recesses, the inner layer follows each dimple.
   vec3 h=normalize(mix(b,n,.31));
   vec2 f=h.xy;
   // Large, faint second reflection curved around the inner shell.
   vec2 inner=mat2(.916,-.401,.401,.916)*(q.xy+.29*f+.044*sin(7.*f.yx)+.008*sin(14.*q.yx)-vec2(.075,.027));
   float pane=panel(inner,vec2(.736,.396),.138);
   float bars=1.-.66*panel(vec2(mod(inner.x+.112,.224)-.112,0.),vec2(.015,1.),.97);
   bars*=1.-.19*panel(vec2(0.,inner.y-.043),vec2(1.,.016),.96);
   col+=vec3(.102,.248,.338)*pane*bars*(.25+.41*z+.17*f.x);
   col+=vec3(.135,.17,.22)*spot(f-vec2(.28,.21),vec2(.33,.34));
   vec2 bent=f+.13*sin(f.yx*5.)+.035*sin(f*7.);
   col+=vec3(.12,.18,.22)*panel(bent-vec2(.53,-.22),vec2(.14,.25),.13);
   col+=vec3(.1,.13,.22)*panel(vec2(length(f)-.674,f.y+.48),vec2(.024,.22),.54)*smoothstep(.06,.4,f.x);
   col+=vec3(.1,.18,.27)*panel(vec2(length(f)-.739,f.x+.49),vec2(.046,.17),.4)*smoothstep(.07,.4,-f.y);
   col+=vec3(.15,.23,.31)*spot(f-vec2(-.18,-.54),vec2(.145,.055));
   // Soft upper card and the under-skin return light.
   col+=vec3(.125,.225,.315)*panel(f-vec2(-.38,.48),vec2(.25,.119),.76);
   col+=vec3(.098,.046,.045)*spot(f-vec2(-.36,-.52),vec2(.39,.29));
   col+=vec3(.129,.108,.12)*edge;
   col+=vec3(.125,.16,.21)*exp(-sq((z-.39)/.071))*(.53+.39*sin(6.*f.x));
   col+=vec3(.23,.32,.31)*spot(n.xy-vec2(.64,.28),vec2(.071,.091));
   col+=vec3(.23,.35,.43)*spot(n.xy-vec2(-.41,.53),vec2(.055,.07));
   col+=vec3(.046,.045,.046)*spot(q.xy-vec2(.08,-.44),vec2(.39,.2));
   col*=1.-.19*spot(q.xy-vec2(.02,.73),vec2(.49,.13));
   col=max(col-vec3(.035,.046,.056),vec3(.711,.007,.007));
   col=studioLight(col,normalize(mix(b,n,.24)),vec3(.79,.05,.09),.25);
   col=lacquer(col,normalize(mix(b,n,.18)),normalize(P),P,1.1,1.);
   // Light gathers beneath the curved skin and on the lips of the pips.
   float rimLine=exp(-sq((z-.293)/.097));
   float rimWidth=exp(-sq((z-.39)/.204));
   col+=vec3(.113,.206,.214)*rimLine*(.71+.29*cos(12.*f.x+3.*f.y));
   col+=vec3(.064,.139,.155)*rimWidth*smoothstep(.22,.82,-b.y);
   col+=vec3(.087,.186,.216)*panel(vec2(length(f)-.899,f.y+.268),vec2(.013,.274),.63)*step(f.x,0.);
   col+=vec3(.219,.43,.47)*spot(f-vec2(.61,.33),vec2(.026,.093));
   col+=vec3(.26,.45,.49)*spot(f-vec2(-.41,.492),vec2(.074,.036));
   col+=vec3(.106,.22,.27)*panel(vec2(length(f)-.71,f.x+.4),vec2(.024,.22),.46)*step(0.,f.y);
   col+=vec3(.135,.224,.237)*smoothstep(.25,.46,wall);
   col+=vec3(.18,.24,.36)*spot(n.xy-vec2(.46,.43),vec2(.055,.051));
  #elif KIND==1
   light=useStudio?light*.64+.12:light;
   col=mix(vec3(.58,.035,.018),vec3(1.,.62,.12),smoothstep(-.75,.82,light));
   col+=vec3(.2,.29,.07)*smoothstep(.1,.88,-D.x);
   col+=vec3(.64,.76,.73)*spot(n.xy-vec2(-.32,.46),vec2(.275,.26));
   col+=vec3(.23,.22,.12)*pow(1.-n.z,2.);
  #else
   light=useStudio?light*.68+.12:light;
   col=mix(vec3(.005,.12,.045),vec3(.14,.54,.039),smoothstep(-.75,1.,light));
   col*=.56+.44*smoothstep(.0,.58,D.y);
   col+=vec3(.14,.12,.02)*exp(-sq(D.x/.083));
   col+=vec3(.51,.56,.52)*spot(n.xy-vec2(-.38,.48),vec2(.19,.27));
   col+=vec3(.21,.24,.12)*pow(1.-n.z,2.);
   col+=vec3(.34,.38,.23)*panel(n.xy-vec2(.43,.74),vec2(.24,.067),.43);
   col+=vec3(.26,.33,.17)*spot(n.xy-vec2(-.31,.84),vec2(.14,.1));
   col+=vec3(.13,.16,.08)*pow(abs(D.x),5.);
   col+=vec3(.31,.37,.27)*spot(n.xy-vec2(.1,.86),vec2(.29,.103));
   col+=vec3(.19,.24,.13)*panel(vec2(D.x-.37,D.y-.49),vec2(.16,.24),.85);
   col+=vec3(.25,.26,.14)*spot(n.xy-vec2(-.61,.15),vec2(.085,.26));
  #endif
  #if KIND!=0
   col=studioLight(col,n,col,0.);
  #endif
  vec3 excess=max(col-.925,vec3(0.));
  gl_FragColor=vec4(min(col,vec3(.925))+.074*(1.-exp(-excess/.074)),1.);
 }`;

export function strawberryMaterial(kind) {
  return new T.ShaderMaterial({
    uniforms: studioUniforms,
    side: T.DoubleSide,
    defines: { KIND: kind },
    vertexShader: `
   attribute vec3 detail;
   varying vec3 P,N,D,B;
   void main(){
    N=normalMatrix*normal;
    D=detail;
    B=normalMatrix*detail;
    P=mat3(modelViewMatrix)*position;
    gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
   }`,
    fragmentShader: studio,
  });
}
export function raspberryMaterial() {
  return new T.ShaderMaterial({
    uniforms: studioUniforms,
    vertexShader: `
 varying vec3 N,V;
 varying float seed;
 attribute float cell;
 void main(){
  seed=cell; N=normalMatrix*normal;
  vec4 v=modelViewMatrix*vec4(position,1.);
  V=v.xyz+vec3(11.,2.5,1100.);
  gl_Position=projectionMatrix*v;
 }`,
    fragmentShader: `
 varying vec3 N,V;
 varying float seed;
 float box(vec2 p,vec2 r,float blur){
   vec2 d=abs(p)-r;
   return 1.-smoothstep(-blur,blur,max(d.x,d.y));
 }
 ${gelStudio}
 float sq(float x){return x*x;}
 float spot(vec2 p,vec2 size){p/=size;return exp(-dot(p,p));}
 void main(){
   vec3 n=normalize(N+.013*sin(V*.167+V.yzx*.124)+.009*cos(V.zxy*.24-V*.126));
   vec3 g=normalize(V);
   vec3 q=V/270.;
   float z=clamp(n.z,0.,1.);
   float rim=pow(1.-z,3.);
   float edge=pow(1.-max(g.z,0.),2.);
   // The gel absorbs blue/green quickly; retain red in the deep cells.
   float red=.787+.026*sin(seed*8.3)+.026*g.x+.021*n.y;
   vec3 col=vec3(red,.012,.024)+vec3(.019,.004,.002)*max(0.,n.x);
   col+=vec3(.027,.067,.045)*smoothstep(.36,1.,n.y);
   col+=vec3(.017,.052,.067)*edge*edge;
   col+=vec3(.045,.078,.066)*rim;
   // A broad, refracted studio window spans several lobes.
   vec2 uv=q.xy+vec2(n.x*.14,n.y*.184);
   uv+=.039*sin(uv.yx*11.+seed)+.012*sin(V.xy*.081+V.yx*.046);
   uv=mat2(.89,-.456,.456,.89)*uv;
   uv+=vec2(-.024,.016);
   uv.y+=.055*sin(seed*8.1);
   float pane=box(uv,vec2(.648,.34),.034);
   float grid=1.-.77*box(vec2(mod(uv.x+.068,.19)-.095,0.),vec2(.017,1.),.021);
   grid*=1.-.28*box(vec2(0.,uv.y+.093),vec2(1.,.022),.019);
   col+=vec3(.104,.264,.386)*pane*grid*(.54+.4*z)*(.72+.28*smoothstep(-.62,.03,q.x))*(1.-.93*smoothstep(.10,.29,q.y)*smoothstep(.19,.31,q.x));
   // Reflection cards in the studio, in half-vector space.
   vec2 h=n.xy+.066*g.xy;
   h+=.037*vec2(sin(seed*14.),cos(seed*5.));
   h.y-=.044*sin(h.x*6.+seed)*sin(seed);
   h.x+=.031*sin(h.y*8.+seed);

   h+=.013*sin(V.xy*.12+V.yx*.04);
   float key=spot(h-vec2(.71,.252),vec2(.119,.21));
   float slab=box(h-vec2(-.11,.237),vec2(.36,.26),.072);
   float top=spot(h-vec2(-.23,.52),vec2(.172,.092));
   col+=vec3(.16,.22,.21)*(.65*key)*(.74+.74*g.x);
   col+=vec3(.101,.16,.175)*(slab+.72*top)*(.15+.24*g.y+.1*sin(seed)+1.96*spot(q.xy-vec2(.31,.45),vec2(.19,.21)));
   col+=vec3(.071,.091,.08)*spot(h-vec2(-.23,-.455),vec2(.222,.129));
   // Narrow reflected light just inside the shell.
   col+=vec3(.115,.192,.159)*exp(-sq((z-.32)/.106))*(.6+.48*sin(seed*3.+n.y*7.));
   col+=vec3(.059,.136,.142)*smoothstep(.75,.99,g.x);
   float arc=exp(-sq((z-.435-.05*sin(seed))/.043));
   col+=vec3(.093,.142,.142)*arc*(.55+.45*sin(8.*n.x+seed));
   col+=vec3(.102,.206,.239)*spot(h-vec2(.41,.41),vec2(.315,.379))*smoothstep(.41,.85,g.x);
   col+=vec3(.145,.317,.33)*spot(h-vec2(.83,.14),vec2(.04,.344))*smoothstep(.25,.74,g.x);
   col+=vec3(.08,.12,.095)*spot(h-vec2(-.42,.68),vec2(.145,.092));
   // Secondary internal reflections from the curved inner wall.
   vec2 f=reflect(vec3(0.,0.,-1.),n).xy;
   vec2 k=f+.17*sin(4.*q.yx+seed)+.086*sin(6.*f.yx+seed);
   float flare=smoothstep(.01,.79,g.x+.34*g.y);
   col+=vec3(.154,.282,.264)*box(k-vec2(.579,.43),vec2(.091,.32),.092)*(.16+.84*flare);
   col+=vec3(.142,.191,.225)*box(k-vec2(-.687,-.261),vec2(.141,.328),.132)*(.41-.23*g.y);
   col+=vec3(.039,.075,.069)*spot(k-vec2(-.33,.68),vec2(.243,.138));
   col+=vec3(.048,.075,.073)*spot(k-vec2(.323,-.704),vec2(.164,.207));
   float rimLight=pow(1.-z,1.45);
   col+=vec3(.13,.22,.16)*rimLight*(.5+.5*cos(9.*h.y+seed))*(.37+.63*edge);
   col+=vec3(.109,.248,.262)*spot(h-vec2(.48,.45),vec2(.45,.46))*flare;
   col*=1.-.096*exp(-sq((z-.24)/.093));
   float inside=1.-smoothstep(.82,1.,length(q.xy));
   float line=exp(-sq((z-.38)/.075));
   col=mix(col,vec3(.784,.013,.038)+.06*max(n.y,0.),inside*(.56*line+.45*rim));
   col+=vec3(.11,.204,.213)*exp(-sq((z-.276)/.025))*(.5+.49*sin(h.y*12.+seed));
   col+=vec3(.17,.30,.31)*box(h-vec2(.785,.249),vec2(.021,.163),.023)*(.66+.32*g.x);
   col+=vec3(.105,.128,.189)*box(k-vec2(.63,-.58),vec2(.228,.168),.043)*(.58+.42*sin(seed*2.));
   col+=vec3(.07,.097,.147)*box(vec2(length(h)-.853,h.y+.122),vec2(.079,.318),.05)*step(h.x,0.);
   // Curved rays grazing the meniscus between two neighboring cells.
   vec2 bent=uv+.065*k;
   float caustic=box(bent-vec2(-.48,-.238),vec2(.138,.364),.025)
                 +box(bent-vec2(.642,.006),vec2(.123,.251),.025);
   col+=vec3(.078,.156,.227)*caustic;
   col+=vec3(.023,.044,.064)*box(k-vec2(-.227,-.84),vec2(.298,.08),.036);
   float groove=inside*(1.-smoothstep(.25,.65,z));
   col=mix(col,vec3(.734,.003,.012),groove*.78);
   col+=vec3(.159,.247,.218)*exp(-sq((z-.469)/.046))*(.56+.44*cos(9.*n.y+seed));
   col+=vec3(.141,.196,.256)*spot(h-vec2(.21,.77),vec2(.48,.083))*smoothstep(.19,.84,g.y);
   col+=vec3(.11,.16,.21)*spot(h-vec2(.39,.49),vec2(.33,.38))*smoothstep(.76,1.,g.y+.47*g.x);
   col+=vec3(.083,.112,.108)*pow(1.-z,2.)*smoothstep(.45,.95,length(q.xy));
   col.gb*=vec2(.915,.938);
   col-=vec3(.004,.013,.014);
   col=max(col,vec3(.54,.003,.006));
   col=studioLight(col,n,vec3(.79,.05,.09),.22);
   col=lacquer(col,n,g,V,seed,0.);
   float shoulder=useStudio?.921:.971;
   float range=useStudio?.074:.029;
   vec3 excess=max(col-shoulder,vec3(0.));
   col=min(col,vec3(shoulder))+range*(1.-exp(-excess/range));
   gl_FragColor=vec4(col,1.);
 }
`,
  });
}
