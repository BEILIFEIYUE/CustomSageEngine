// SPDX-License-Identifier: GPL-3.0-only
#include "WW3D2/assetmgr.h"
#include "WW3D2/rendobj.h"
#include "WWMath/aabox.h"
#include "WW3D2/camera.h"
#include "WW3D2/rinfo.h"
#include "vk8_core.h"
#include <cstdio>
#include <cmath>
int main(int argc,char **argv)
{
	if(argc<3) { std::fprintf(stderr,"usage: ww3d_model_test model.glb native.w3d [--render]\n"); return 2; }
	WW3DAssetManager assets;
	assets.Set_WW3D_Load_On_Demand(true);
	RenderObjClass *model=assets.Create_Render_Obj(argv[1]);
	if(!model || model->Get_Num_Polys()<=0) { std::fprintf(stderr,"FAIL WW3D glTF load\n"); return 1; }
	RenderObjClass *clone=model->Clone();
	AABoxClass original,scaled;
	model->Get_Obj_Space_Bounding_Box(original);clone->Scale(2);clone->Get_Obj_Space_Bounding_Box(scaled);
	bool ok=std::fabs(scaled.Extent.Length2()-original.Extent.Length2()*4)<0.001f;
	std::printf("WW3D glTF: %s, %d triangles, %d bones, clone scale %s\n",model->Get_Name(),model->Get_Num_Polys(),model->Get_Num_Bones(),ok?"PASS":"FAIL");
	if(argc>3)
	{
		WNDCLASSW wc={};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"WW3D_glTF_test";RegisterClassW(&wc);
		HWND window=CreateWindowW(wc.lpszClassName,L"WW3D glTF test",WS_OVERLAPPEDWINDOW,0,0,800,600,nullptr,nullptr,wc.hInstance,nullptr);
		if(!window || !VK8_Init(window,800,600,VK8_FORMAT_BGRA8)){std::fprintf(stderr,"FAIL graphics: %s\n",VK8_LastError());return 1;}
		const float radius=std::max(std::sqrt(original.Extent.Length2()),0.01f);
		CameraClass camera;
		Matrix3D cameraMatrix;cameraMatrix.Look_At(original.Center+Vector3(radius*0.65f,-radius*3,radius*0.7f),original.Center,0);
		camera.Set_Transform(cameraMatrix);camera.Set_View_Plane(1.0f);camera.Set_Clip_Planes(radius*0.02f,radius*20);
		RenderInfoClass info(camera);
		for(int frame=0;frame<3;++frame)
		{
			VK8_Clear(3,0xff182028,1,0,nullptr,0);model->Render(info);
			if(frame==2){VK8_RequestCapture();VK8_DumpNextFrame("ww3d-gltf");}
			if(!VK8_Present()){std::fprintf(stderr,"FAIL present\n");return 1;}
		}
		unsigned changed=0,pixel=0,background=0;VK8_ReadCapturedPixel(0,0,&background);
		for(unsigned y=0;y<600;y+=4)for(unsigned x=0;x<800;x+=4)
			if(VK8_ReadCapturedPixel(x,y,&pixel)&&(pixel&0xffffff)!=(background&0xffffff))++changed;
		ok=ok&&changed;std::printf("WW3D glTF Render: %u visible samples\n",changed);
		// Models and their shared resources are released before the device.
		clone->Release_Ref();model->Release_Ref();assets.Free_Assets();
		VK8_Shutdown();DestroyWindow(window);clone=nullptr;model=nullptr;
	}
	if(clone)clone->Release_Ref();if(model)model->Release_Ref();
	if(!assets.Load_3D_Assets(argv[2])) {std::fprintf(stderr,"FAIL native W3D load\n");return 1;}
	unsigned native=0;
	RenderObjIterator *iterator=assets.Create_Render_Obj_Iterator();
	for(iterator->First();!iterator->Is_Done();iterator->Next())
	{
		if(iterator->Current_Item_Class_ID()==0x10001)continue;
		RenderObjClass *object=assets.Create_Render_Obj(iterator->Current_Item_Name());
		if(object){std::printf("Native W3D: %s, class %d, %d triangles\n",object->Get_Name(),object->Class_ID(),object->Get_Num_Polys());++native;object->Release_Ref();}
	}
	assets.Release_Render_Obj_Iterator(iterator);
	std::printf("%s WW3D/glTF coexistence (%u native prototypes)\n",ok&&native?"PASS":"FAIL",native);
	return ok&&native?0:1;
}
