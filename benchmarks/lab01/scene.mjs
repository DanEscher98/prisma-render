// Y up; +Z faces the orthographic camera. No renderer or filesystem dependencies.
const {sin,cos,sqrt,PI,abs,pow}=Math, TAU=2*PI;
const norm=p=>{const r=Math.hypot(...p)||1;return p.map(v=>v/r)};
const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=([a,b,c],[x,y,z])=>[b*z-c*y,c*x-a*z,a*y-b*x];
const rotX=([x,y,z],a)=>[x,y*cos(a)-z*sin(a),y*sin(a)+z*cos(a)];
const rotZ=([x,y,z],a)=>[x*cos(a)-y*sin(a),x*sin(a)+y*cos(a),z];
function random(seed){return ()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)}
export function model(id,detail=1) {
  const rng=random(1924), parts=[];
  function surface(material,n,m,point){
    let part=parts.find(p=>p.material===material);
    if(!part){part={material,P:[],N:[],F:[]};parts.push(part)}
    const {P,N,F}=part,base=P.length/3;
    for(let j=0;j<=m;j++)for(let i=0;i<n;i++){
      const u=i*TAU/n,t=j/m,h=.00012;
      const a=sub(point(u+h,t),point(u-h,t)),b=sub(point(u,Math.min(1,t+h)),point(u,Math.max(0,t-h)));
      P.push(...point(u,t));N.push(...norm(cross(a,b)));
      const k=base+j*n+i,l=base+j*n+(i+1)%n;
      if(j<m)F.push(k,l,k+n,k+n,l,l+n);
    }
    for(let i=1;i<n-1;i++)F.push(base,base+i+1,base+i,base+m*n,base+m*n+i,base+m*n+i+1);
  }
  if(id===0){
    const tilt=p=>rotZ(rotX(p,.29),-.089).map((v,i)=>.934*v-(i===1?.062:0));
    const radii=[.552,.633,.61,.556,.492,.409,.294,.146,0];
    const counts=[13,15,14,13,12,10,7,4,1];
    const ys=[.767,.546,.318,.08,-.15,-.373,-.581,-.736,-.818];
    for(let j=0;j<counts.length;j++)for(let k=0;k<counts[j];k++){
      const a=(k+(j%2)*.45+rng()*.13)*TAU/counts[j],r=radii[j]+.029*(rng()-.5);
      const y=ys[j]+.038*(rng()-.5)+.026*sin(3*a+.7*j);
      const w=(.184+.033*(rng()-.5))*(1-.034*j),v=.173+.049*rng()-.005*j,d=.198+.03*rng()-.005*j;
      const local=(x,b,z)=>tilt([(r+z)*sin(a)+x*cos(a),y+b,(r+z)*cos(a)-x*sin(a)]);
      const seed=rng()*6;
      surface(0,detail*24,detail*16,(u,t)=>{
        const f=(t-.5)*(PI-.003),q=pow(cos(f),.86)*(1+.031*sin(3*u+seed)*cos(f)+.024*cos(4*u+f));
        return local(w*q*cos(u)+.017*sin(2*f+seed),v*sin(f),-d*q*sin(u)+.028*sin(f+seed));
      });
      if(rng()<.69){
        const side=(rng()-.5)*.18,len=.10+.13*rng();
        surface(1,6,10,(u,t)=>{
          const b=.0032*(1-.55*t)+.005*pow(t,20);
          return local(side*t*t+b*cos(u),.026-len*t+b*sin(u),d*.86+.094*(1-Math.exp(-5*t))+.038*t*t);
        });
      }
    }
  } else {
    for(const [j,angle] of [-.85,.82,-.76].entries()){
      const place=p=>{const [x,y,z]=rotZ(rotX(p,j===1?1.04:.96),angle);return [x+(j-1)*.021,y+(1-j)*.689,z]};
      surface(2,128*detail,48,(u,t)=>{
        const s=t*2-1,q=abs(s);
        const f=Math.max(0,(q-.65)/.35)*PI*.5;
        const radius=q<.65?.343+.002*cos(s/.65*PI):.341*cos(f)+.0001;
        const z=Math.sign(s)*(.045*Math.min(q/.55,1)+.014*Math.min(1,Math.max(0,(q-.55)/.1))+.024*sin(f));
        return place([radius*cos(u),radius*sin(u),z]);
      });
    }
  }
  return parts;
}
// Fixed particle identities. Compose shear maps, not independent noise per frame.
export function flow(id,n,time,out=new Float32Array(n*3),seedOnly=false){
  const rng=random(811),photo=id===2;
  for(let i=0;i<n;i++){
    const h=rng()*2-1,a=rng()*TAU;
    const r=(photo?.55:.766)*(1-.12*pow(rng(),4)+.17*(rng()-.5)*pow(rng(),3));
    const b=sqrt(1-h*h)*r;
    let x=b*cos(a),y=h*r,z=b*sin(a);
    if(seedOnly){out[3*i]=x;out[3*i+1]=y;out[3*i+2]=z;continue}
    const phase=time*(photo?1.55:2.6);
    for(let k=0;k<4;k++){
      const f=(photo?5.6:3.55)+2.24*k,w=(photo?.116:.158)/(1+.83*k);
      x+=w*sin(f*y+phase+k)*cos(f*z-1.3*k);
      y+=w*sin(f*z-1.17*phase+k+1.8)*cos(f*x+1.9*k);
      z+=w*sin(f*x+phase*.84+k)*cos(f*y+1.17*k);
    }
    const s=sin(phase+.58*y),c=cos(phase+.58*y);
    out[3*i]=x*c+z*s;out[3*i+1]=y;out[3*i+2]=z*c-x*s;
  }
  return out;
}
export const yaw=(id,t)=>t*(id===0?.80:.55);
