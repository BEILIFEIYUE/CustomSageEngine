// SPDX-License-Identifier: GPL-3.0-only
#include "gltfmodel.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
static unsigned checks=0;
static void check(bool condition,const char *message) { ++checks; if (!condition) throw std::runtime_error(message); }
static bool near(float a,float b) { return std::abs(a-b)<0.0001f; }
int main(int argc,char **argv)
{
	try
	{
		if (argc!=2) { std::fprintf(stderr,"usage: gltf_test fixture-directory\n"); return 2; }
		const std::string root=std::string(argv[1])+"/";
		Gltf::Scene s; std::string error;
		auto load=[&](const char *name) { if(!Gltf::load(root+name,s,error)) throw std::runtime_error(error); ++checks; };
		std::vector<Gltf::Vertex> v;
		auto deform=[&](int clip,float t) { Gltf::deform(s,0,s.meshes[0].primitives[0],Gltf::sample(s,clip,t,false),v); };
		for (const char *file : {"triangle.gltf","triangle.glb","external.gltf","sparse.gltf"})
		{
			load(file); check(s.drawNodes.size()==1,"scene mesh selection");
			deform(-1,0); check(near(v[0].position[0],-1)&&near(v[2].position[2],2),"Y-up to Z-up conversion");
			check(near(v[0].normal[1],-1),"normal conversion");
			deform(0,0.5f); check(near(v[0].position[0],-0.5f),"linear translation animation");
		}
		load("transform.gltf"); deform(-1,0);
		check(near(v[1].position[0],4)&&near(v[1].position[1],-4)&&near(v[1].position[2],3),"nonuniform scale and translation");
		for(const char *file : {"skin.gltf","skin.glb"})
		{
			load(file); deform(-1,0); check(near(v[2].position[2],2),"inverse bind pose");
			deform(0,0.5f); check(near(v[2].position[2],2.5f)&&near(v[0].position[2],0),"two-joint animated skin");
		}
		load("morph.gltf"); deform(0,0.5f); check(near(v[1].position[1],-1),"animated morph weights");
		load("triangle.gltf");
		s.animations[0].channels[0].interpolation=Gltf::Channel::STEP;
		deform(0,0.75f);check(near(v[0].position[0],-1),"STEP holds previous key");
		s.animations[0].channels[0].interpolation=Gltf::Channel::CUBIC;
		s.animations[0].channels[0].times={0,2};
		// Incoming tangent, value, outgoing tangent per key; outgoing slope 2/s.
		s.animations[0].channels[0].values={0,0,0, 0,0,0, 2,0,0, 0,0,0, 2,0,0, 0,0,0};
		deform(0,1);check(near(v[0].position[0],0.5f),"CUBICSPLINE tangents scale by key interval");
		load("triangle.gltf");
		auto &rotation=s.animations[0].channels[0];rotation.path=Gltf::Channel::ROTATION;rotation.components=4;
		rotation.times={0,2};rotation.values={0,0,0,1,0,0,1,0};
		deform(0,1);check(near(v[0].position[0],0)&&near(v[0].position[2],-1),"quaternion spherical interpolation");
		const auto first=Gltf::sample(s,0,0,false);const auto second=Gltf::sample(s,0,1,false);
		check(near(first.world[0].v[0],1)&&near(second.world[0].v[0],0),"instance poses remain independent");
		const auto n=Gltf::Matrix::trs({0,0,0},{0,0,0,1},{2,3,4}).normal({1,1,0});
		check(near(n[0],0.8320503f)&&near(n[1],0.5547002f),"inverse transpose normal under nonuniform scale");
		load("flat.gltf");deform(-1,0);
		check(v.size()==6,"missing normals split shared triangle vertices");
		check(near(v[0].normal[1],-1)&&near(v[3].normal[0],1),"missing normals retain hard face edges");
		check(!Gltf::load(root+"unsupported.gltf",s,error)&&error.find("KHR_draco")!=std::string::npos,"required extension diagnostic");
		check(s.nodes.empty(),"failed load clears output");
		check(!Gltf::load(root+"missing.gltf",s,error),"missing buffer rejected");
		check(Gltf::isModelPath("folder/MODEL.GLB")&&!Gltf::isModelPath("model.w3d"),"format routing preserves W3D");
		std::printf("PASS %u glTF checks\n",checks); return 0;
	}
	catch(const std::exception &e) { std::fprintf(stderr,"FAIL after %u checks: %s\n",checks,e.what()); return 1; }
}
