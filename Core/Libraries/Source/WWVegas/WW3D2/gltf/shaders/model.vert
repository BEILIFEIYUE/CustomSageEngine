#version 450
layout(set=0,binding=0,std140) uniform Registers { vec4 r[28]; } u;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
layout(location=3) in vec2 uv0;
layout(location=4) in vec2 uv1;
layout(location=5) in vec4 tangent;
layout(location=0) out vec3 worldPosition;
layout(location=1) out vec3 worldNormal;
layout(location=2) out vec4 vertexColor;
layout(location=3) out vec2 texcoord0;
layout(location=4) out vec2 texcoord1;
layout(location=5) out vec4 worldTangent;
void main()
{
    mat4 vp=mat4(u.r[0],u.r[1],u.r[2],u.r[3]);
    mat4 world=mat4(u.r[4],u.r[5],u.r[6],u.r[7]);
    vec4 p=world*vec4(position,1);
    worldPosition=p.xyz;
    worldNormal=transpose(inverse(mat3(world)))*normal;
    worldTangent=vec4(mat3(world)*tangent.xyz,tangent.w*sign(determinant(mat3(world))));
    vertexColor=color;
    texcoord0=uv0; texcoord1=uv1;
    gl_Position=vp*p;
    gl_Position.y=-gl_Position.y;
}
