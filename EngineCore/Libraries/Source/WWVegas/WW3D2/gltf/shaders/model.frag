#version 450
layout(set=0,binding=0,std140) uniform Registers { vec4 r[28]; } u;
layout(set=0,binding=1) uniform sampler2D baseMap;
layout(set=0,binding=2) uniform sampler2D metalMap;
layout(set=0,binding=3) uniform sampler2D normalMap;
layout(set=0,binding=4) uniform sampler2D occlusionMap;
layout(set=0,binding=5) uniform sampler2D emissiveMap;
layout(location=0) in vec3 worldPosition;
layout(location=1) in vec3 worldNormal;
layout(location=2) in vec4 vertexColor;
layout(location=3) in vec2 texcoord0;
layout(location=4) in vec2 texcoord1;
layout(location=5) in vec4 worldTangent;
layout(location=0) out vec4 outputColor;
vec3 linearColor(vec3 c) { return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(0.04045))); }
vec3 displayColor(vec3 c) { return mix(c*12.92,1.055*pow(max(c,vec3(0)),vec3(1.0/2.4))-0.055,greaterThan(c,vec3(0.0031308))); }
vec2 uv(int slot)
{
    vec4 a=u.r[16+slot*2],b=u.r[17+slot*2];
    vec2 t=(b.z>0.5?texcoord1:texcoord0)*a.zw;
    return a.xy+mat2(b.x,b.y,-b.y,b.x)*t;
}
void main()
{
    int flags=int(u.r[12].x);
    vec4 base=u.r[9]*vertexColor;
    if((flags&1)!=0) { vec4 t=texture(baseMap,uv(0)); base*=vec4(linearColor(t.rgb),t.a); }
    int alphaMode=int(u.r[12].z);
    if(alphaMode==1 && base.a<u.r[11].w) discard;
    if(alphaMode!=2) base.a=1;
    base.a*=u.r[26].x;
    if(u.r[12].w>3.5) { outputColor=vec4(vec3(gl_FragCoord.z),1); return; }
    vec3 result=base.rgb;
    if(u.r[12].y<0.5)
    {
        float metallic=u.r[11].x,roughness=u.r[10].w;
        if((flags&2)!=0) { vec4 t=texture(metalMap,uv(1)); roughness*=t.g; metallic*=t.b; }
        roughness=clamp(roughness,0.045,1); metallic=clamp(metallic,0,1);
        vec3 n=normalize(worldNormal);
        // The backend defines clockwise as its front. This sign is supplied
        // for glTF's CCW winding, including a mirrored node.
        if(u.r[26].y>0.5 && (gl_FrontFacing != (u.r[26].z>0.5))) n=-n;
        if((flags&4)!=0)
        {
            vec2 t=uv(2),dx=dFdx(t),dy=dFdy(t);
            vec3 px=dFdx(worldPosition),py=dFdy(worldPosition);
            float det=dx.x*dy.y-dx.y*dy.x;
            if(u.r[26].w>0.5)
            {
                vec3 tangent=normalize(worldTangent.xyz-n*dot(n,worldTangent.xyz));
                vec3 sampled=texture(normalMap,t).xyz*2-1;
                sampled.xy*=u.r[11].y;
                n=normalize(mat3(tangent,cross(n,tangent)*worldTangent.w,n)*sampled);
            }
            else if(abs(det)>1e-10)
            {
                vec3 tangent=normalize((px*dy.y-py*dx.y)/det);
                tangent=normalize(tangent-n*dot(n,tangent));
                vec3 bitangent=cross(n,tangent)*sign(det)*sign(dot(cross(px,py),n));
                vec3 sampled=texture(normalMap,t).xyz*2-1;
                sampled.xy*=u.r[11].y;
                n=normalize(mat3(tangent,bitangent,n)*sampled);
            }
        }
        vec3 v=normalize(u.r[8].xyz-worldPosition),l=normalize(u.r[14].xyz),h=normalize(v+l);
        float nl=max(dot(n,l),0),nv=max(dot(n,v),0.001),nh=max(dot(n,h),0),vh=max(dot(v,h),0);
        float a=roughness*roughness,a2=a*a;
        float den=nh*nh*(a2-1)+1;
        float d=a2/(3.14159265*den*den);
        float g=2*nl/(nl+sqrt(a2+(1-a2)*nl*nl)+0.0001)*2*nv/(nv+sqrt(a2+(1-a2)*nv*nv));
        vec3 f0=mix(vec3(0.04),base.rgb,metallic),f=f0+(1-f0)*pow(1-vh,5);
        float ao=1;
        if((flags&8)!=0) ao=mix(1,texture(occlusionMap,uv(3)).r,u.r[11].z);
        result=((1-f)*(1-metallic)*base.rgb/3.14159265+d*g*f/max(4*nl*nv,0.0001))*u.r[15].rgb*nl;
        result+=u.r[13].rgb*(base.rgb*(1-metallic)+f0)*ao;
    }
    vec3 emissive=u.r[10].rgb;
    if((flags&16)!=0) emissive*=linearColor(texture(emissiveMap,uv(4)).rgb);
    result+=emissive;
    if(u.r[8].w>0.5) result=displayColor(result);
    outputColor=vec4(result,base.a);
}
