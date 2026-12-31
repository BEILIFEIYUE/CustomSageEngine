// SPDX-License-Identifier: GPL-3.0-only
// TheSuperHackers @feature A small model viewer and GPU regression runner using
// exactly the glTF renderer used by the game, not a second rendering backend.
#define NOMINMAX
#include <windows.h>
#include "gltfrender.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>

using namespace Gltf;
static bool quit=false;
static LRESULT CALLBACK windowProc(HWND w,UINT m,WPARAM a,LPARAM b)
{
	if(m==WM_CLOSE) { quit=true; return 0; }
	if(m==WM_KEYDOWN && a==VK_ESCAPE) { quit=true; return 0; }
	return DefWindowProcW(w,m,a,b);
}
static Vec3 unit(Vec3 p) { float d=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]); for(float &x:p)x/=d; return p; }
static Vec3 cross(Vec3 a,Vec3 b) { return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}; }
static Matrix camera(Vec3 eye,Vec3 center,float r)
{
	Vec3 z=unit({eye[0]-center[0],eye[1]-center[1],eye[2]-center[2]});
	Vec3 x=unit(cross({0,0,1},z)),y=cross(z,x);
	Matrix view; for(unsigned k=0;k<3;++k) {view.v[k*4]=x[k];view.v[k*4+1]=y[k];view.v[k*4+2]=z[k];}
	for(unsigned k=0;k<3;++k) view.v[12+k]=-(view.v[k]*eye[0]+view.v[4+k]*eye[1]+view.v[8+k]*eye[2]);
	Matrix projection; projection.v.fill(0);
	const float n=r*0.02f,f=r*20,scale=1/std::tan(0.4f);
	projection.v[0]=scale*0.75f; projection.v[5]=scale; projection.v[10]=f/(n-f); projection.v[11]=-1; projection.v[14]=n*f/(n-f);
	return projection*view;
}
int main(int argc,char **argv)
{
	HWND window=nullptr;
	try
	{
		if(argc<2) { std::fprintf(stderr,"usage: gltf_viewer model.gltf|model.glb [--clip name] [--time seconds] [--frames N] [--capture file.bmp] [--hidden]\n"); return 2; }
		unsigned frames=0; float time=-1; bool hidden=false; std::string capture,clip;
		for(int i=2;i<argc;++i)
		{
			std::string arg=argv[i];
			if(arg=="--hidden") hidden=true;
			else if(i+1<argc && arg=="--frames") frames=unsigned(std::stoul(argv[++i]));
			else if(i+1<argc && arg=="--time") time=std::stof(argv[++i]);
			else if(i+1<argc && arg=="--clip") clip=argv[++i];
			else if(i+1<argc && arg=="--capture") capture=argv[++i];
			else throw std::runtime_error("unknown or incomplete argument: "+arg);
		}
		if(hidden && !frames) frames=3;
		std::string captureName;
		if(!capture.empty())
		{
			auto path=std::filesystem::absolute(std::filesystem::u8path(capture));
			std::filesystem::create_directories(path.parent_path());
			SetEnvironmentVariableA("VK8_DUMP_DIR",path.parent_path().string().c_str());
			captureName=path.stem().string();
			if(!frames) frames=3;
		}
		auto scene=std::make_shared<Scene>(); std::string error;
		std::fprintf(stderr,"[gltf] loading %s\n",argv[1]); std::fflush(stderr);
		if(!load(argv[1],*scene,error)) throw std::runtime_error(error);
		int selected=clip.empty() ? (scene->animations.empty()?-1:0) : animationIndex(*scene,clip);
		if(!clip.empty()&&selected<0) throw std::runtime_error("animation not found: "+clip);
		auto b=bounds(*scene,sample(*scene,-1,0));
		Vec3 center,extent; float r=0;
		for(unsigned k=0;k<3;++k) {center[k]=(b.min[k]+b.max[k])*0.5f;extent[k]=(b.max[k]-b.min[k])*0.5f;r+=extent[k]*extent[k];}
		r=std::max(std::sqrt(r),0.01f);
		std::fprintf(stderr,"[gltf] loaded, radius %.3f; creating Vulkan device\n",r); std::fflush(stderr);
		WNDCLASSW wc={}; wc.lpfnWndProc=windowProc; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=L"CustomSageEngine_glTF";
		wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)); RegisterClassW(&wc);
		RECT rect={0,0,800,600}; AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
		window=CreateWindowW(wc.lpszClassName,L"CustomSageEngine glTF / GLB viewer",WS_OVERLAPPEDWINDOW,100,100,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,nullptr);
		if(!window || !VK8_Init(window,800,600,VK8_FORMAT_BGRA8)) throw std::runtime_error(VK8_LastError());
		std::fprintf(stderr,"[gltf] Vulkan ready\n"); std::fflush(stderr);
		if(!hidden) ShowWindow(window,SW_SHOW);
		DrawContext context; context.viewport={0,0,800,600,0,1};
		context.eye={center[0]+r*0.65f,center[1]-r*3.0f,center[2]+r*0.7f};
		context.viewProjection=camera(context.eye,center,r);
		VK8_DisplayInfo display={}; VK8_GetDisplayInfo(&display);
		context.gammaOutput=display.sceneFormat!=43 && display.sceneFormat!=50 && display.sceneFormat!=97;
		{
			Renderer renderer(scene);
			unsigned frame=0; const ULONGLONG start=GetTickCount64();
			while(!quit && (!frames || frame<frames))
			{
				MSG msg; while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {TranslateMessage(&msg);DispatchMessageW(&msg);}
				float at=time>=0?time:frames?float(frame)/30.0f:float(GetTickCount64()-start)/1000.0f;
				VK8_Clear(3,0xff182028,1,0,nullptr,0);
				if(!frame) { std::fprintf(stderr,"[gltf] drawing first frame\n"); std::fflush(stderr); }
				if(!renderer.draw(VK8_GetProgramApi(),sample(*scene,selected,at),context,error)) throw std::runtime_error(error);
				if(frames && frame+1==frames) { VK8_RequestCapture(); if(!captureName.empty()) VK8_DumpNextFrame(captureName.c_str()); }
				if(!VK8_Present()) throw std::runtime_error(VK8_LastError());
				++frame;
			}
			if(frames)
			{
				unsigned changed=0,pixel=0,background=0;
				if(!VK8_ReadCapturedPixel(0,0,&background)) throw std::runtime_error("GPU capture unavailable");
				for(unsigned y=0;y<600;y+=4) for(unsigned x=0;x<800;x+=4)
					if(VK8_ReadCapturedPixel(x,y,&pixel) && (pixel&0xffffff)!=(background&0xffffff)) ++changed;
				std::printf("glTF GPU: %u visible samples; %zu meshes, %zu nodes, %zu animations; %u frames\n",changed,scene->meshes.size(),scene->nodes.size(),scene->animations.size(),frame);
				if(!changed) throw std::runtime_error("model produced no visible pixels");
			}
		}
		VK8_Shutdown(); DestroyWindow(window); return 0;
	}
	catch(const std::exception &e) {std::fprintf(stderr,"glTF: %s\n",e.what());VK8_Shutdown();if(window)DestroyWindow(window);return 1;}
}
