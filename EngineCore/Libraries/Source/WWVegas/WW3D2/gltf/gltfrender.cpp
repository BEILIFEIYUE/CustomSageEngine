// SPDX-License-Identifier: GPL-3.0-only
#include "gltfrender.h"
#include "gltfshaders.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

namespace Gltf
{
namespace
{
unsigned address(int mode) { return mode == 33071 ? 3 : mode == 33648 ? 2 : 1; }
unsigned filter(int mode) { return mode == 9728 || mode == 9984 || mode == 9986 ? 1 : 2; }
float determinant(const Matrix &m)
{
	const auto &a=m.v;
	return a[0]*(a[5]*a[10]-a[9]*a[6])-a[4]*(a[1]*a[10]-a[9]*a[2])+a[8]*(a[1]*a[6]-a[5]*a[2]);
}
}
Renderer::Renderer(std::shared_ptr<const Scene> value) : scene(std::move(value)) {}
Renderer::~Renderer() { release(); }
void Renderer::release()
{
	if (device && device->IsReady())
	{
		for (auto image : images) if (image) device->DestroyTexture(image);
		if (program) device->DestroyProgram(program);
	}
	images.clear(); program=0; device=nullptr;
}
bool Renderer::prepare(const VK8_ProgramApi *api, std::string &error)
{
	if (!api || !api->IsReady()) { error="glTF renderer: graphics device is not ready"; return false; }
	if (device==api && program) return true;
	release(); device=api;
	const unsigned kinds[5]={};
	program=device->CreateProgram(gltf_vert,sizeof(gltf_vert),gltf_frag,sizeof(gltf_frag),5,kinds);
	if (!program) { error="glTF shader: "+std::string(device->LastError()); release(); return false; }
	for (const auto &image : scene->images)
	{
		int w=0,h=0,channels=0;
		if (image.bytes.size()>size_t(std::numeric_limits<int>::max()) ||
		    !stbi_info_from_memory(image.bytes.data(),int(image.bytes.size()),&w,&h,&channels) ||
		    w<=0 || h<=0 || w>16384 || h>16384 || uint64_t(w)*h>64u*1024u*1024u)
		{ error="invalid or oversized glTF PNG/JPEG image: "+image.name; release(); return false; }
		unsigned char *pixels=stbi_load_from_memory(image.bytes.data(),int(image.bytes.size()),&w,&h,&channels,4);
		if (!pixels) { error="cannot decode glTF image: "+image.name; release(); return false; }
		for (size_t p=0;p<size_t(w)*h*4;p+=4) std::swap(pixels[p],pixels[p+2]); // API BGRA8
		VK8_Texture texture=device->CreateTexture(unsigned(w),unsigned(h),1,1);
		const bool ok=texture && device->UploadTexture(texture,0,pixels,size_t(w)*h*4);
		stbi_image_free(pixels);
		images.push_back(texture);
		if (!ok) { error="cannot upload glTF image: "+image.name; release(); return false; }
	}
	return true;
}
bool Renderer::draw(const VK8_ProgramApi *api, const Pose &pose, const DrawContext &ctx, std::string &error)
{
	error.clear();
	if (!prepare(api,error)) return false;
	if (pose.world.size()!=scene->nodes.size()) { error="glTF pose does not match the model"; return false; }
	if ((ctx.pass&8) && (!ctx.outline || ctx.opacity<0.999f)) return true;
	struct Item { unsigned node,part; const Primitive *primitive; const Material *material; float depth; bool blend; };
	std::vector<Item> items;
	const Material fallback;
	unsigned part=0;
	for (unsigned node : scene->drawNodes)
		for (const auto &primitive : scene->meshes[scene->nodes[node].mesh].primitives)
		{
			unsigned id=part++;
			if (ctx.hiddenParts && id<ctx.hiddenParts->size() && (*ctx.hiddenParts)[id]) continue;
			const Material &mat=primitive.material<0 ? fallback : scene->materials[primitive.material];
			bool blend=mat.alpha==Material::ALPHA_BLEND || ctx.opacity<0.999f;
			if ((ctx.pass&12) ? blend : !(ctx.pass&(blend?2:1))) continue;
			Vec3 center=ctx.world.point(enginePosition(pose.world[node].point({0,0,0})));
			float depth=0; for (unsigned k=0;k<3;++k) depth+=(center[k]-ctx.eye[k])*(center[k]-ctx.eye[k]);
			items.push_back({node,id,&primitive,&mat,depth,blend});
		}
	std::stable_sort(items.begin(),items.end(),[](const Item &a,const Item &b) {
		return a.blend!=b.blend ? !a.blend : a.blend && a.depth>b.depth;
	});
	std::vector<Vertex> vertices;
	for (const Item &item : items)
	{
		const Material &mat=*item.material;
		deform(*scene,item.node,*item.primitive,pose,vertices);
		float regs[28][4]={};
		std::memcpy(regs,ctx.viewProjection.v.data(),64);
		std::memcpy(regs+4,ctx.world.v.data(),64);
		std::copy(ctx.eye.begin(),ctx.eye.end(),regs[8]); regs[8][3]=ctx.gammaOutput?1.0f:0.0f;
		std::copy(mat.baseColor.begin(),mat.baseColor.end(),regs[9]);
		std::copy(mat.emissive.begin(),mat.emissive.end(),regs[10]); regs[10][3]=mat.roughness;
		regs[11][0]=mat.metallic; regs[11][1]=mat.normalScale; regs[11][2]=mat.occlusionStrength; regs[11][3]=mat.alphaCutoff;
		regs[12][1]=mat.unlit?1.0f:0.0f; regs[12][2]=float(mat.alpha); regs[12][3]=float(ctx.pass);
		std::copy(ctx.ambient.begin(),ctx.ambient.end(),regs[13]);
		std::copy(ctx.lightDirection.begin(),ctx.lightDirection.end(),regs[14]);
		std::copy(ctx.lightColor.begin(),ctx.lightColor.end(),regs[15]);
		regs[26][0]=ctx.opacity; regs[26][1]=mat.doubleSided?1.0f:0.0f;
		regs[26][3]=item.primitive->hasTangents?1.0f:0.0f;
		const bool mirrored=determinant(ctx.world)*determinant(pose.world[item.node])<0;
		regs[26][2]=mirrored?1.0f:0.0f;
		VK8_ProgramDraw draw={};
		draw.program=program; draw.topology=VK8_TOPOLOGY_TRIANGLE_LIST;
		draw.stride=sizeof(Vertex); draw.attributeCount=6;
		draw.attributes[0]={0,VK8_ATTR_FLOAT3,unsigned(offsetof(Vertex,position))};
		draw.attributes[1]={1,VK8_ATTR_FLOAT3,unsigned(offsetof(Vertex,normal))};
		draw.attributes[2]={2,VK8_ATTR_FLOAT4,unsigned(offsetof(Vertex,color))};
		draw.attributes[3]={3,VK8_ATTR_FLOAT2,unsigned(offsetof(Vertex,uv))};
		draw.attributes[4]={4,VK8_ATTR_FLOAT2,unsigned(offsetof(Vertex,uv)+sizeof(Vec2))};
		draw.attributes[5]={5,VK8_ATTR_FLOAT4,unsigned(offsetof(Vertex,tangent))};
		draw.vertices=vertices.data(); draw.vertexCount=unsigned(vertices.size());
		draw.indices=item.primitive->indices.data(); draw.indexCount=unsigned(item.primitive->indices.size()); draw.indexSize=4;
		draw.registers=&regs[0][0]; draw.registerCount=28; draw.viewport=ctx.viewport;
		const TextureView *views[]={&mat.colorTexture,&mat.metalRoughTexture,&mat.normalTexture,&mat.occlusionTexture,&mat.emissiveTexture};
		unsigned flags=0;
		for (unsigned slot=0;slot<5;++slot)
		{
			const auto &view=*views[slot];
			if (view.texture<0) continue;
			const auto &tex=scene->textures[view.texture];
			if (tex.image<0) continue;
			flags|=1u<<slot;
			auto &sampler=draw.samplers[slot]; sampler.texture=images[tex.image];
			sampler.addressU=address(tex.wrapS); sampler.addressV=address(tex.wrapT); sampler.addressW=1;
			sampler.magFilter=filter(tex.magFilter); sampler.minFilter=filter(tex.minFilter); sampler.mipFilter=0;
			float *a=regs[16+slot*2],*b=regs[17+slot*2];
			a[0]=view.offset[0]; a[1]=view.offset[1]; a[2]=view.scale[0]; a[3]=view.scale[1];
			b[0]=std::cos(view.rotation); b[1]=std::sin(view.rotation); b[2]=float(view.texcoord);
		}
		regs[12][0]=float(flags);
		auto &state=draw.state;
		state.cullMode=mat.doubleSided?VK8_CULL_NONE:mirrored?VK8_CULL_CCW:VK8_CULL_CW;
		state.fillMode=3; state.zEnable=1; state.zFunc=4; state.zWriteEnable=item.blend?0:1;
		state.colorWriteMask=15; state.alphaBlendEnable=item.blend?1:0;
		state.srcBlend=5; state.destBlend=6; state.blendOp=1;
		if (ctx.pass&8)
		{
			state.colorWriteMask=0; state.zWriteEnable=0; state.stencilEnable=1; state.stencilFunc=8;
			state.stencilRef=ctx.outline; state.stencilMask=255; state.stencilWriteMask=255;
			state.stencilFail=1; state.stencilZFail=1; state.stencilPass=3;
		}
		if (!device->DrawProgram(&draw)) { error="glTF draw: "+std::string(device->LastError()); return false; }
	}
	return true;
}
}
