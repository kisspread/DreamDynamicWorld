// S,Y in metres. Flow contains the longitudinal and lateral velocity in m/s.
// Hydraulics = (shed foam, time-of-flight distance). Section = (depth, contact).
struct DRNoise
{
    float hash(float2 x) {
        float3 p=frac(float3(x.xyx)*float3(.1031,.1030,.0973));
        p+=dot(p,p.yzx+33.33);
        return frac((p.x+p.y)*p.z);
    }
    float noise(float2 p){
        float2 i=floor(p), f=frac(p); f=f*f*(3.-2.*f);
        return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1),f.x),f.y);
    }
    float fb(float2 p){
        float a=noise(p);
        float b=noise(p*2.17+float2(12.,3.)+a*.74);
        return .49*a+.30*b+.15*noise(p*5.23+b)+.06*noise(p*13.6);
    }
    float streak(float2 p) {
        float a=fb(p*float2(1.82,4.36));
        return .65*a+.35*fb(p*float2(5.8,14.8)+a*3.6);
    }
};
DRNoise n;
float2 v=Flow;
float speed=length(v);
float energy=smoothstep(.06,1.3,speed);
float depth=max(Section.x,0.);
float shore=smoothstep(0.,.12,depth);
float contact=Section.y;
float t=Clock;
float2 p=Chart;
float p0=frac(t*.83), p1=frac(p0+.5);
float2 warp=v/.83;
float trail=lerp(n.streak(p-(p0-.5)*warp),n.streak(p-(p1-.5)*warp),abs(p0*2.-1.));
float2 q=float2(Hydraulics.y-t*.52,p.y+.066*sin(3.*p.x+5.*p.y+trail));
float ribbon=n.fb(q*float2(3.2,5.1)+trail*1.74);
float lace=n.fb(q*float2(13.2,23.6)+ribbon*2.2);
float seed=saturate(Hydraulics.x*1.14+contact*.89+.34*energy*energy+.13*abs(v.y));
float air=smoothstep(.90,1.38,seed*.77+trail*.98+ribbon*.53+lace*.39-.54);
air*=saturate(energy*3.+contact)*shore;
float2 ripples=float2(n.fb(q*float2(4.,8.)+trail),n.fb(q*float2(6.,5.)+9.1+trail))-.5;
float2 facets=ripples*(.43+energy*.38)+float2(ribbon-.5,trail-.5)*.35;
WaveNormal=normalize(float3(-facets,1.));
SurfaceRoughness=lerp(.16+.084*trail,.53,air);
float3 sky=lerp(float3(.025,.093,.101),float3(.24,.39,.45),smoothstep(.22,.85,trail));
float grazing=pow(saturate(1-abs(Eye.z+facets.x*.52)),3.8);
float3 deep=lerp(float3(.006,.089,.094),float3(.098,.073,.031),Mud);
float3 col=lerp(deep,sky,.11+.7*grazing);
float3 white=float3(.82,.94,.96)*(.68+.42*lace);
float trans=1.-exp(-depth*(.78+Mud*2.7)/max(.22,abs(Eye.z)));
Coverage=saturate(lerp(.09+trans*.66+.25*grazing,.93,air))*shore;
Glow=lerp(col*(.50+.21*grazing),white*.18,air);
return lerp(col,white,air);
