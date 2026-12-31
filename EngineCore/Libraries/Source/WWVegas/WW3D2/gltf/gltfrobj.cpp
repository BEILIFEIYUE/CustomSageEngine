// SPDX-License-Identifier: GPL-3.0-only
#include "gltfrobj.h"
#include "gltfrender.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/proto.h"
#include "WW3D2/camera.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/hanim.h"
#include "WWMath/aabox.h"
#include "WWMath/sphere.h"
#include "gfxprogram.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace
{
Gltf::Matrix matrixOf(const Matrix3D &m)
{
	Gltf::Matrix result;
	for(unsigned row=0;row<3;++row) for(unsigned col=0;col<4;++col) result.v[col*4+row]=m[row][col];
	return result;
}
class GltfRenderObj final : public RenderObjClass
{
	std::string name;
	std::shared_ptr<Gltf::Scene> scene;
	std::shared_ptr<Gltf::Renderer> renderer;
	Gltf::Bounds bounds;
	Gltf::Vec3 scale={1,1,1};
	unsigned start=WW3D::Get_Sync_Time();
	int clip=-1,mode=ANIM_MODE_LOOP;
	float frame=0;
	std::vector<Gltf::Matrix> controls;
	std::vector<uint8_t> captured;
	std::vector<Matrix3D> bones;
	bool logged=false;
	Gltf::Pose currentPose() const
	{
		float seconds=frame/30.0f;
		if(mode!=ANIM_MODE_MANUAL) seconds+=float(WW3D::Get_Sync_Time()-start)/1000.0f;
		return Gltf::sample(*scene,clip,seconds,mode==ANIM_MODE_LOOP,&controls);
	}
	Gltf::Matrix world() const { return matrixOf(Get_Transform())*Gltf::Matrix::trs({0,0,0},{0,0,0,1},scale); }
public:
	GltfRenderObj(std::string path,std::shared_ptr<Gltf::Scene> data) : name(std::move(path)),scene(std::move(data)),renderer(new Gltf::Renderer(scene))
	{
		bounds=Gltf::bounds(*scene,Gltf::sample(*scene,-1,0));
		if(!scene->animations.empty()) clip=0;
		controls.resize(scene->nodes.size()); captured.resize(scene->nodes.size()); bones.resize(scene->nodes.size()+1);
	}
	GltfRenderObj(const GltfRenderObj &other) : RenderObjClass(other),name(other.name),scene(other.scene),renderer(other.renderer),bounds(other.bounds),scale(other.scale),clip(other.clip),mode(other.mode),frame(other.frame),controls(other.controls),captured(other.captured),bones(other.bones) {}
	RenderObjClass *Clone() const override { return new GltfRenderObj(*this); }
	int Class_ID() const override { return 0x10001; }
	const char *Get_Name() const override { return name.c_str(); }
	void Set_Name(const char *value) override { name=value?value:""; }
	int Get_Num_Polys() const override
	{
		size_t count=0; for(unsigned n:scene->drawNodes) for(const auto &p:scene->meshes[scene->nodes[n].mesh].primitives) count+=p.indices.size()/3;
		return int(count);
	}
	void Scale(float value) override { Scale(value,value,value); }
	void Scale(float x,float y,float z) override { scale[0]*=x;scale[1]*=y;scale[2]*=z;Invalidate_Cached_Bounding_Volumes(); }
	void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override
	{
		for(unsigned k=0;k<3;++k) { box.Center[k]=(bounds.min[k]+bounds.max[k])*0.5f*scale[k];box.Extent[k]=(bounds.max[k]-bounds.min[k])*0.5f*std::abs(scale[k]); }
	}
	void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override
	{
		AABoxClass box; Get_Obj_Space_Bounding_Box(box);sphere.Center=box.Center;sphere.Radius=std::sqrt(box.Extent.Length2());
	}
	void Set_Animation() override { clip=-1;mode=ANIM_MODE_MANUAL;frame=0; }
	void Set_Animation(HAnimClass *motion,float at,int playback) override
	{
		clip=motion?Gltf::animationIndex(*scene,motion->Get_Name()):-1;frame=at;mode=playback;start=WW3D::Get_Sync_Time();
	}
	int Get_Num_Bones() override { return int(bones.size()); }
	const char *Get_Bone_Name(int index) override { return index>0&&size_t(index)<=scene->nodes.size()?scene->nodes[index-1].name.c_str():"ROOTTRANSFORM"; }
	int Get_Bone_Index(const char *value) override
	{
		if(value) for(size_t i=0;i<scene->nodes.size();++i) if(_stricmp(value,scene->nodes[i].name.c_str())==0) return int(i+1);
		return 0;
	}
	const Matrix3D &Get_Bone_Transform(const char *value) override { return Get_Bone_Transform(Get_Bone_Index(value)); }
	const Matrix3D &Get_Bone_Transform(int index) override
	{
		if(index<=0 || size_t(index)>=bones.size()) return Get_Transform();
		const auto pose=currentPose(); const auto m=world()*Gltf::engineMatrix(pose.world[index-1]);
		for(unsigned row=0;row<3;++row) for(unsigned col=0;col<4;++col) bones[index][row][col]=m.v[col*4+row];
		return bones[index];
	}
	void Capture_Bone(int index) override { if(index>0&&size_t(index)<=captured.size())captured[index-1]=1; }
	void Release_Bone(int index) override { if(index>0&&size_t(index)<=captured.size()){captured[index-1]=0;controls[index-1]=Gltf::Matrix();} }
	bool Is_Bone_Captured(int index) const override { return index>0&&size_t(index)<=captured.size()&&captured[index-1]; }
	void Control_Bone(int index,const Matrix3D &value,bool worldSpace) override
	{
		if(!Is_Bone_Captured(index) || worldSpace) return;
		Gltf::Matrix basis,inverse;
		basis.v={1,0,0,0,0,0,1,0,0,-1,0,0,0,0,0,1}; inverse.v={1,0,0,0,0,0,-1,0,0,1,0,0,0,0,0,1};
		controls[index-1]=inverse*matrixOf(value)*basis;
	}
	void Render(RenderInfoClass &info) override
	{
		const auto *api=GfxGetProgramApi(); if(!api || !api->IsReady() || !GfxDrawingToBackBuffer()) return;
		Gltf::DrawContext context; context.world=world();
		Matrix4x4 projection; info.Camera.Get_Gfx_Projection_Matrix(&projection);
		Gltf::Matrix p; for(unsigned row=0;row<4;++row) for(unsigned col=0;col<4;++col)p.v[col*4+row]=projection[row][col];
		context.viewProjection=p*matrixOf(info.Camera.Get_View_Matrix());
		const auto &eye=info.Camera.Get_Transform(); for(unsigned k=0;k<3;++k)context.eye[k]=eye[k][3];
		VK8_DisplayInfo display={}; api->GetDisplayInfo(&display);
		Vector2 lo,hi; info.Camera.Get_Viewport(lo,hi);
		context.viewport={unsigned(lo.X*display.width),unsigned(lo.Y*display.height),unsigned((hi.X-lo.X)*display.width),unsigned((hi.Y-lo.Y)*display.height),0,1};
		context.gammaOutput=display.sceneFormat!=43 && display.sceneFormat!=50 && display.sceneFormat!=97;
		context.opacity=info.alphaOverride;
		std::string error;
		if(!renderer->draw(api,currentPose(),context,error) && !logged) { std::fprintf(stderr,"[gltf] %s\n",error.c_str());logged=true; }
	}
};
}
PrototypeClass *CreateGltfPrototype(const char *name,std::string &error)
{
	auto scene=std::make_shared<Gltf::Scene>();
	std::filesystem::path file=std::filesystem::u8path(name);
	if(!std::filesystem::exists(file) && std::filesystem::exists(std::filesystem::path("Art/W3D")/file)) file=std::filesystem::path("Art/W3D")/file;
	if(!Gltf::load(file.string(),*scene,error)) return nullptr;
	RenderObjClass *object=new GltfRenderObj(name,scene);
	PrototypeClass *prototype=new PrimitivePrototypeClass(object);
	object->Release_Ref();
	return prototype;
}
