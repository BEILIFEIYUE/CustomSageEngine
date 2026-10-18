/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : WW3D                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/dx8wrapper.cpp                         $*
 *                                                                                             *
 *              Original Author:: Jani Penttinen                                               *
 *                                                                                             *
 *                      $Author:: Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 08/05/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 170                                                         $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * 06/27/02 KM Render to shadow buffer texture support														*
 * 06/27/02 KM Shader system updates																				*
 * 08/05/02 KM Texture class redesign
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   DX8Wrapper::_Update_Texture -- Copies a texture from system memory to video memory        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

//#define CREATE_DX8_MULTI_THREADED
//#define CREATE_DX8_FPU_PRESERVE
#define WW3D_DEVTYPE GFXDEVTYPE_HAL

#if !defined(WINVER) || WINVER < 0x0500
#undef WINVER
#define WINVER 0x0500 // Required to access GetMonitorInfo in VC6.
#endif

#include "dx8wrapper.h"
#include "dx8webbrowser.h"
#include "dx8fvf.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "dx8renderer.h"
#include "ww3d.h"
#include "camera.h"
#include "WWLib/wwstring.h"
#include "WWMath/matrix4.h"
#include "vertmaterial.h"
#include "rddesc.h"
#include "lightenvironment.h"
#include "statistics.h"
#include "WWLib/registry.h"
#include "boxrobj.h"
#include "pointgr.h"
#include "render2d.h"
#include "sortingrenderer.h"
#include "shattersystem.h"
#include "light.h"
#include "assetmgr.h"
#include "textureloader.h"
#include "missingtexture.h"
#include "WWLib/thread.h"
#include "gfxx.h"
#include "WWMath/pot.h"
#include "WWDebug/wwprofile.h"
#include "WWLib/ffactory.h"
#include "dx8caps.h"
#include "formconv.h"
#include "dx8texman.h"
#include "WWLib/bound.h"
#include "DbgHelpGuard.h"

#include "shdlib.h"

const int DEFAULT_RESOLUTION_WIDTH = 640;
const int DEFAULT_RESOLUTION_HEIGHT = 480;
const int DEFAULT_BIT_DEPTH = 32;
const int DEFAULT_TEXTURE_BIT_DEPTH = 16;
const GFXMULTISAMPLE_TYPE DEFAULT_MSAA = GFXMULTISAMPLE_NONE;

DX8FrameStatistics DX8Wrapper::FrameStatistics;
static DX8FrameStatistics LastFrameStatistics;

bool DX8Wrapper_IsWindowed = true;

// FPU_PRESERVE
int DX8Wrapper_PreserveFPU = 0;

/***********************************************************************************
**
** DX8Wrapper Static Variables
**
***********************************************************************************/

static HWND						_Hwnd															= nullptr;
bool								DX8Wrapper::IsInitted									= false;
bool								DX8Wrapper::_EnableTriangleDraw						= true;

int								DX8Wrapper::CurRenderDevice							= -1;
int								DX8Wrapper::ResolutionWidth							= DEFAULT_RESOLUTION_WIDTH;
int								DX8Wrapper::ResolutionHeight							= DEFAULT_RESOLUTION_HEIGHT;
int								DX8Wrapper::BitDepth										= DEFAULT_BIT_DEPTH;
int								DX8Wrapper::TextureBitDepth							= DEFAULT_TEXTURE_BIT_DEPTH;
bool								DX8Wrapper::IsWindowed									= false;
GFXFORMAT					DX8Wrapper::DisplayFormat	= GFXFMT_UNKNOWN;
GFXMULTISAMPLE_TYPE DX8Wrapper::MultiSampleAntiAliasing	= DEFAULT_MSAA;

// shader system additions KJM v
DWORD								DX8Wrapper::Vertex_Shader								= 0;
DWORD								DX8Wrapper::Pixel_Shader								= 0;

Vector4							DX8Wrapper::Vertex_Shader_Constants[MAX_VERTEX_SHADER_CONSTANTS];
Vector4							DX8Wrapper::Pixel_Shader_Constants[MAX_PIXEL_SHADER_CONSTANTS];

LightEnvironmentClass*		DX8Wrapper::Light_Environment							= nullptr;

DWORD								DX8Wrapper::Vertex_Processing_Behavior				= 0;
ZTextureClass*					DX8Wrapper::Shadow_Map[MAX_SHADOW_MAPS];

Vector3							DX8Wrapper::Ambient_Color;
// shader system additions KJM ^

bool								DX8Wrapper::world_identity;
unsigned							DX8Wrapper::RenderStates[256];
unsigned							DX8Wrapper::TextureStageStates[MAX_TEXTURE_STAGES][32];
GfxBaseTexture *		DX8Wrapper::Textures[MAX_TEXTURE_STAGES];
RenderStateStruct				DX8Wrapper::render_state;
unsigned							DX8Wrapper::render_state_changed;

bool								DX8Wrapper::FogEnable									= false;
GFXCOLOR							DX8Wrapper::FogColor										= 0;

GfxAdapter *					DX8Wrapper::D3DInterface								= nullptr;
GfxDevice *			DX8Wrapper::D3DDevice									= nullptr;
GfxSurface *			DX8Wrapper::CurrentRenderTarget						= nullptr;
GfxSurface *			DX8Wrapper::CurrentDepthBuffer						= nullptr;
GfxSurface *			DX8Wrapper::DefaultRenderTarget						= nullptr;
GfxSurface *			DX8Wrapper::DefaultDepthBuffer						= nullptr;
bool								DX8Wrapper::IsRenderToTexture							= false;

unsigned							DX8Wrapper::_MainThreadID								= 0;
bool								DX8Wrapper::CurrentDX8LightEnables[4];
bool								DX8Wrapper::IsDeviceLost;
int								DX8Wrapper::ZBias;
float								DX8Wrapper::ZNear;
float								DX8Wrapper::ZFar;
GFXMATRIX						DX8Wrapper::ProjectionMatrix;
GFXMATRIX						DX8Wrapper::DX8Transforms[GFXTS_WORLD+1];

DX8Caps*							DX8Wrapper::CurrentCaps = nullptr;

// Hack test... this disables rendering of batches of too few polygons.
unsigned							DX8Wrapper::DrawPolygonLowBoundLimit=0;

GFXADAPTER_IDENTIFIER		DX8Wrapper::CurrentAdapterIdentifier;

unsigned long DX8Wrapper::FrameCount = 0;

bool								_DX8SingleThreaded										= false;

static GFXPRESENT_PARAMETERS								_PresentParameters;
static DynamicVectorClass<StringClass>					_RenderDeviceNameTable;
static DynamicVectorClass<StringClass>					_RenderDeviceShortNameTable;
static DynamicVectorClass<RenderDeviceDescClass>	_RenderDeviceDescriptionTable;


DX8_CleanupHook	 *DX8Wrapper::m_pCleanupHook=nullptr;
#ifdef EXTENDED_STATS
DX8_Stats	 DX8Wrapper::stats;
#endif
/***********************************************************************************
**
** DX8Wrapper Implementation
**
***********************************************************************************/

void Log_DX8_ErrorCode(unsigned res)
{
	char tmp[256]="";

	HRESULT new_res=GfxGetErrorStringA(
		res,
		tmp,
		sizeof(tmp));

	if (new_res==GFX_OK) {
		WWDEBUG_SAY((tmp));
	}

	WWASSERT(0);
}

void Non_Fatal_Log_DX8_ErrorCode(unsigned res,const char * file,int line)
{
	char tmp[256]="";

	HRESULT new_res=GfxGetErrorStringA(
		res,
		tmp,
		sizeof(tmp));

	if (new_res==GFX_OK) {
		WWDEBUG_SAY(("DX8 Error: %s, File: %s, Line: %d",tmp,file,line));
	}
}

// TheSuperHackers @info helmutbuhler 14/04/2025
// Helper function that moves x and y such that the inner rect fits into the outer rect.
// If the inner rect already is in the outer rect, then this does nothing.
// If the inner rect is larger than the outer rect, then the inner rect will be aligned to the top left of the outer rect.
void MoveRectIntoOtherRect(const RECT& inner, const RECT& outer, int* x, int* y)
{
	int dx = 0;
	if (inner.right > outer.right)
		dx = outer.right-inner.right;
	if (inner.left < outer.left)
		dx = outer.left-inner.left;

	int dy = 0;
	if (inner.bottom > outer.bottom)
		dy = outer.bottom-inner.bottom;
	if (inner.top < outer.top)
		dy = outer.top-inner.top;

	*x += dx;
	*y += dy;
}


bool DX8Wrapper::Init(void * hwnd, bool lite)
{
	WWASSERT(!IsInitted);

	// zero memory
	memset(Textures,0,sizeof(GfxBaseTexture*)*MAX_TEXTURE_STAGES);
	memset(RenderStates,0,sizeof(unsigned)*256);
	memset(TextureStageStates,0,sizeof(unsigned)*32*MAX_TEXTURE_STAGES);
	memset(Vertex_Shader_Constants,0,sizeof(Vector4)*MAX_VERTEX_SHADER_CONSTANTS);
	memset(Pixel_Shader_Constants,0,sizeof(Vector4)*MAX_PIXEL_SHADER_CONSTANTS);
	memset(&render_state,0,sizeof(RenderStateStruct));
	memset(Shadow_Map,0,sizeof(ZTextureClass*)*MAX_SHADOW_MAPS);

	/*
	** Initialize all variables!
	*/
	_Hwnd = (HWND)hwnd;
	_MainThreadID=ThreadClass::_Get_Current_Thread_ID();
	WWDEBUG_SAY(("DX8Wrapper main thread: 0x%x",_MainThreadID));
	CurRenderDevice = -1;
	ResolutionWidth = DEFAULT_RESOLUTION_WIDTH;
	ResolutionHeight = DEFAULT_RESOLUTION_HEIGHT;
	// Initialize Render2DClass Screen Resolution
	Render2DClass::Set_Screen_Resolution( RectClass( 0, 0, ResolutionWidth, ResolutionHeight ) );
	BitDepth = DEFAULT_BIT_DEPTH;
	IsWindowed = false;
	DX8Wrapper_IsWindowed = false;

	for (int light=0;light<4;++light) CurrentDX8LightEnables[light]=false;

	//old_vertex_shader; TODO
	//old_sr_shader;
	//current_shader;

	//world_identity;
	//CurrentFogColor;

	D3DInterface = nullptr;
	D3DDevice = nullptr;

	WWDEBUG_SAY(("Reset DX8Wrapper statistics"));
	Reset_Statistics();

	Invalidate_Cached_Render_States();

	if (!lite) {
		/*
		** Create the adapter object (the Vulkan renderer, gfx/gfx.h)
		*/
		WWDEBUG_SAY(("Create the render adapter"));
		{
			// TheSuperHackers @bugfix xezon 13/06/2025 Front load the system dbghelp.dll to prevent
			// the graphics driver from potentially loading the old game dbghelp.dll and then crashing the game process.
			DbgHelpGuard dbgHelpGuard;

			D3DInterface = GfxCreateAdapter();
		}
		if (D3DInterface == nullptr) {
			Shutdown();
			return(false);
		}
		IsInitted = true;

		/*
		** Enumerate the available devices
		*/
		WWDEBUG_SAY(("Enumerate devices"));
		Enumerate_Devices();
		WWDEBUG_SAY(("DX8Wrapper Init completed"));
	}

	return(true);
}

void DX8Wrapper::Shutdown()
{
	if (D3DDevice) {

		Set_Render_Target ((GfxSurface *)nullptr);
		Release_Device();
	}

	if (D3DInterface) {
		D3DInterface->Release();
		D3DInterface=nullptr;

	}

	if (CurrentCaps)
	{
		int max=CurrentCaps->Get_Max_Textures_Per_Pass();
		for (int i = 0; i < max; i++)
		{
			if (Textures[i])
			{
				Textures[i]->Release();
				Textures[i] = nullptr;
			}
		}
	}

	_RenderDeviceNameTable.Clear();		 // note - Delete_All() resizes the vector, causing a reallocation.  Clear is better. jba.
	_RenderDeviceShortNameTable.Clear();
	_RenderDeviceDescriptionTable.Clear();

	DX8Caps::Shutdown();
	IsInitted = false;		// 010803 srj
}

void DX8Wrapper::Do_Onetime_Device_Dependent_Inits()
{
	/*
	** Set Global render states (some of which depend on caps)
	*/
	Compute_Caps(D3DFormat_To_WW3DFormat(DisplayFormat));

   /*
	** Initialize any other subsystems inside of WW3D
	*/
	MissingTexture::_Init();
	TextureFilterClass::_Init_Filters(
		(TextureFilterClass::TextureFilterMode)WW3D::Get_Texture_Filter(),
		(TextureFilterClass::AnisotropicFilterMode)WW3D::Get_Anisotropy_Level()
	);
	TheDX8MeshRenderer.Init();
	SHD_INIT;
	BoxRenderObjClass::Init();
	VertexMaterialClass::Init();
	PointGroupClass::_Init(); // This needs the VertexMaterialClass to be initted
	ShatterSystem::Init();
	TextureLoader::Init();

	Set_Default_Global_Render_States();
}

void DX8Wrapper::Set_Default_Global_Render_States()
{
	DX8_THREAD_ASSERT();
	const GFXCAPS &caps = Get_Current_Caps()->Get_DX8_Caps();

	Set_DX8_Render_State(GFXRS_RANGEFOGENABLE, (caps.RasterCaps & GFXPRASTERCAPS_FOGRANGE) ? TRUE : FALSE);
	Set_DX8_Render_State(GFXRS_FOGTABLEMODE, GFXFOG_NONE);
	Set_DX8_Render_State(GFXRS_FOGVERTEXMODE, GFXFOG_LINEAR);
	Set_DX8_Render_State(GFXRS_SPECULARMATERIALSOURCE, GFXMCS_MATERIAL);
	Set_DX8_Render_State(GFXRS_COLORVERTEX, TRUE);
	Set_DX8_Render_State(GFXRS_ZBIAS,0);
	Set_DX8_Texture_Stage_State(1, GFXTSS_BUMPENVLSCALE, F2DW(1.0f));
	Set_DX8_Texture_Stage_State(1, GFXTSS_BUMPENVLOFFSET, F2DW(0.0f));
	Set_DX8_Texture_Stage_State(0, GFXTSS_BUMPENVMAT00,F2DW(1.0f));
	Set_DX8_Texture_Stage_State(0, GFXTSS_BUMPENVMAT01,F2DW(0.0f));
	Set_DX8_Texture_Stage_State(0, GFXTSS_BUMPENVMAT10,F2DW(0.0f));
	Set_DX8_Texture_Stage_State(0, GFXTSS_BUMPENVMAT11,F2DW(1.0f));

//	Set_DX8_Render_State(GFXRS_CULLMODE, GFXCULL_CW);
	// Set dither mode here?
}

void DX8Wrapper::Invalidate_Cached_Render_States()
{
	render_state_changed=0;

	int a;
	for (a=0;a<sizeof(RenderStates)/sizeof(unsigned);++a) {
		RenderStates[a]=0x12345678;
	}
	for (a=0;a<MAX_TEXTURE_STAGES;++a)
	{
		for (int b=0; b<32;b++)
		{
			TextureStageStates[a][b]=0x12345678;
		}
		//Need to explicitly set texture to null, otherwise app will not be able to
		//set it to null because of redundant state checker. MW
		if (_Get_D3D_Device8())
			_Get_D3D_Device8()->SetTexture(a,nullptr);
		if (Textures[a] != nullptr) {
			Textures[a]->Release();
		}
		Textures[a]=nullptr;
	}

	ShaderClass::Invalidate();

	//Need to explicitly set render_state texture pointers to null. MW
	Release_Render_State();

	// (gth) clear the matrix shadows too
	memset(&DX8Transforms, 0, sizeof(DX8Transforms));
}

void DX8Wrapper::Do_Onetime_Device_Dependent_Shutdowns()
{
	/*
	** Shutdown ww3d systems
	*/
	int i;
	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		if (render_state.vertex_buffers[i]) render_state.vertex_buffers[i]->Release_Engine_Ref();
		REF_PTR_RELEASE(render_state.vertex_buffers[i]);
	}
	if (render_state.index_buffer) render_state.index_buffer->Release_Engine_Ref();
	REF_PTR_RELEASE(render_state.index_buffer);
	REF_PTR_RELEASE(render_state.material);
	for (i=0;i<CurrentCaps->Get_Max_Textures_Per_Pass();++i) REF_PTR_RELEASE(render_state.Textures[i]);


	TextureLoader::Deinit();
	SortingRendererClass::Deinit();
	DynamicVBAccessClass::_Deinit();
	DynamicIBAccessClass::_Deinit();
	ShatterSystem::Shutdown();
	PointGroupClass::_Shutdown();
	VertexMaterialClass::Shutdown();
	BoxRenderObjClass::Shutdown();
	SHD_SHUTDOWN;
	TheDX8MeshRenderer.Shutdown();
	MissingTexture::_Deinit();

	delete CurrentCaps;
	CurrentCaps=nullptr;

}


bool DX8Wrapper::Create_Device()
{
	WWASSERT(D3DDevice==nullptr);	// for now, once you've created a device, you're stuck with it!

	GFXCAPS caps;
	if
	(
		FAILED
		(
			D3DInterface->GetDeviceCaps
			(
				CurRenderDevice,
				WW3D_DEVTYPE,
				&caps
			)
		)
	)
	{
		return false;
	}

	::ZeroMemory(&CurrentAdapterIdentifier, sizeof(GFXADAPTER_IDENTIFIER));

	if
	(
		FAILED
		(
			D3DInterface->GetAdapterIdentifier
			(
				CurRenderDevice,
				GFXENUM_NO_WHQL_LEVEL,
				&CurrentAdapterIdentifier
			)
			)
	)
	{
		return false;
	}

	Vertex_Processing_Behavior=(caps.DevCaps&GFXDEVCAPS_HWTRANSFORMANDLIGHT) ?
		GFXCREATE_MIXED_VERTEXPROCESSING : GFXCREATE_SOFTWARE_VERTEXPROCESSING;

	// enable this when all 'get' dx calls are removed KJM
	/*if (caps.DevCaps&GFXDEVCAPS_PUREDEVICE)
	{
		Vertex_Processing_Behavior|=GFXCREATE_PUREDEVICE;
	}*/

#ifdef CREATE_DX8_MULTI_THREADED
	Vertex_Processing_Behavior|=GFXCREATE_MULTITHREADED;
	_DX8SingleThreaded=false;
#else
	_DX8SingleThreaded=true;
#endif

	if (DX8Wrapper_PreserveFPU)
		Vertex_Processing_Behavior |= GFXCREATE_FPU_PRESERVE;

#ifdef CREATE_DX8_FPU_PRESERVE
	Vertex_Processing_Behavior|=GFXCREATE_FPU_PRESERVE;
#endif

	// TheSuperHackers @bugfix xezon 13/06/2025 Front load the system dbghelp.dll to prevent
	// the graphics driver from potentially loading the old game dbghelp.dll and then crashing the game process.
	DbgHelpGuard dbgHelpGuard;

	HRESULT hr=D3DInterface->CreateDevice
	(
		CurRenderDevice,
		WW3D_DEVTYPE,
		_Hwnd,
		Vertex_Processing_Behavior,
		&_PresentParameters,
		&D3DDevice
	);

	if (FAILED(hr))
	{
		// The device selection may fail because the device lied that it supports 32 bit zbuffer with 16 bit
		// display. This happens at least on Voodoo2.

		if ((_PresentParameters.BackBufferFormat==GFXFMT_R5G6B5 ||
			_PresentParameters.BackBufferFormat==GFXFMT_X1R5G5B5 ||
			_PresentParameters.BackBufferFormat==GFXFMT_A1R5G5B5) &&
			(_PresentParameters.AutoDepthStencilFormat==GFXFMT_D32 ||
			_PresentParameters.AutoDepthStencilFormat==GFXFMT_D24S8 ||
			_PresentParameters.AutoDepthStencilFormat==GFXFMT_D24X8))
		{
			_PresentParameters.AutoDepthStencilFormat=GFXFMT_D16;
			hr = D3DInterface->CreateDevice
			(
				CurRenderDevice,
				WW3D_DEVTYPE,
				_Hwnd,
				Vertex_Processing_Behavior,
				&_PresentParameters,
				&D3DDevice
			);

			if (FAILED(hr))
			{
				return false;
			}
        }
		else
		{
				return false;
		}
	}

	dbgHelpGuard.deactivate();

	/*
	** Initialize all subsystems
	*/
	Do_Onetime_Device_Dependent_Inits();
	return true;
}

bool DX8Wrapper::Reset_Device(bool reload_assets)
{
	WWDEBUG_SAY(("Resetting device."));
	DX8_THREAD_ASSERT();
	if ((IsInitted) && (D3DDevice != nullptr)) {
		// Release all non-MANAGED stuff
		WW3D::_Invalidate_Textures();

		for (unsigned i=0;i<MAX_VERTEX_STREAMS;++i)
		{
			Set_Vertex_Buffer (nullptr,i);
		}
		Set_Index_Buffer (nullptr, 0);
		if (m_pCleanupHook) {
			m_pCleanupHook->ReleaseResources();
		}
		DynamicVBAccessClass::_Deinit();
		DynamicIBAccessClass::_Deinit();
		DX8TextureManagerClass::Release_Textures();
		SHD_SHUTDOWN_SHADERS;

		// Reset frame count to reflect the flipping chain being reset by Reset()
		FrameCount = 0;

		memset(Vertex_Shader_Constants,0,sizeof(Vector4)*MAX_VERTEX_SHADER_CONSTANTS);
		memset(Pixel_Shader_Constants,0,sizeof(Vector4)*MAX_PIXEL_SHADER_CONSTANTS);

		HRESULT hr=_Get_D3D_Device8()->TestCooperativeLevel();
		if (hr != GFXERR_DEVICELOST )
		{	DX8CALL_HRES(Reset(&_PresentParameters),hr)
			if (hr != GFX_OK)
				return false;	//reset failed.
		}
		else
			return false;	//device is lost and can't be reset.

		if (reload_assets)
		{
			DX8TextureManagerClass::Recreate_Textures();
			if (m_pCleanupHook) {
				m_pCleanupHook->ReAcquireResources();
			}
		}
		Invalidate_Cached_Render_States();
		Set_Default_Global_Render_States();
		SHD_INIT_SHADERS;
		WWDEBUG_SAY(("Device reset completed"));
		return true;
	}
	WWDEBUG_SAY(("Device reset failed"));
	return false;
}

void DX8Wrapper::Release_Device()
{
	if (D3DDevice) {

		for (int a=0;a<MAX_TEXTURE_STAGES;++a)
		{
			//release references to any textures that were used in last rendering call
			DX8CALL(SetTexture(a,nullptr));
		}

		DX8CALL(SetStreamSource(0, nullptr, 0));	//release reference count on last rendered vertex buffer
		DX8CALL(SetIndices(nullptr,0));	//release reference count on last rendered index buffer


		/*
		** Release the current vertex and index buffers
		*/
		for (unsigned i=0;i<MAX_VERTEX_STREAMS;++i)
		{
			if (render_state.vertex_buffers[i]) render_state.vertex_buffers[i]->Release_Engine_Ref();
			REF_PTR_RELEASE(render_state.vertex_buffers[i]);
		}
		if (render_state.index_buffer) render_state.index_buffer->Release_Engine_Ref();
		REF_PTR_RELEASE(render_state.index_buffer);

		/*
		** Shutdown all subsystems
		*/
		Do_Onetime_Device_Dependent_Shutdowns();

		/*
		** Release the device
		*/

		D3DDevice->Release();
		D3DDevice=nullptr;
	}
}

void DX8Wrapper::Enumerate_Devices()
{
	DX8_Assert();

	int adapter_count = D3DInterface->GetAdapterCount();
	for (int adapter_index=0; adapter_index<adapter_count; adapter_index++) {

		GFXADAPTER_IDENTIFIER id;
		::ZeroMemory(&id, sizeof(GFXADAPTER_IDENTIFIER));
		HRESULT res = D3DInterface->GetAdapterIdentifier(adapter_index,GFXENUM_NO_WHQL_LEVEL,&id);

		if (res == GFX_OK) {

			/*
			** Set up the render device description
			** TODO: Fill in more fields of the render device description?  (need some lookup tables)
			*/
			RenderDeviceDescClass desc;
			desc.set_device_name(id.Description);
			desc.set_driver_name(id.Driver);

			char buf[64];
			sprintf(buf,"%d.%d.%d.%d", //"%04x.%04x.%04x.%04x",
				HIWORD(id.DriverVersion.HighPart),
				LOWORD(id.DriverVersion.HighPart),
				HIWORD(id.DriverVersion.LowPart),
				LOWORD(id.DriverVersion.LowPart));

			desc.set_driver_version(buf);

			D3DInterface->GetDeviceCaps(adapter_index,WW3D_DEVTYPE,&desc.Caps);
			D3DInterface->GetAdapterIdentifier(adapter_index,GFXENUM_NO_WHQL_LEVEL,&desc.AdapterIdentifier);

			DX8Caps dx8caps(D3DInterface,desc.Caps,WW3D_FORMAT_UNKNOWN,desc.AdapterIdentifier);

			/*
			** Enumerate the resolutions
			*/
			desc.reset_resolution_list();
			int mode_count = D3DInterface->GetAdapterModeCount(adapter_index);
			for (int mode_index=0; mode_index<mode_count; mode_index++) {
				GFXDISPLAYMODE d3dmode;
				::ZeroMemory(&d3dmode, sizeof(GFXDISPLAYMODE));
				HRESULT res = D3DInterface->EnumAdapterModes(adapter_index,mode_index,&d3dmode);

				if (res == GFX_OK) {
					int bits = 0;
					switch (d3dmode.Format)
					{
						case GFXFMT_R8G8B8:
						case GFXFMT_A8R8G8B8:
						case GFXFMT_X8R8G8B8:		bits = 32; break;

						case GFXFMT_R5G6B5:
						case GFXFMT_X1R5G5B5:		bits = 16; break;
					}

					// Some cards fail in certain modes, DX8Caps keeps list of those.
					if (!dx8caps.Is_Valid_Display_Format(d3dmode.Width,d3dmode.Height,D3DFormat_To_WW3DFormat(d3dmode.Format))) {
						bits=0;
					}

					/*
					** If we recognize the format, add it to the list
					** TODO: should we handle more formats?  will any cards report more than 24 or 16 bit?
					*/
					if (bits != 0) {
						desc.add_resolution(d3dmode.Width,d3dmode.Height,bits);
					}
				}
			}

			// IML: If the device has one or more valid resolutions add it to the device list.
			// NOTE: Testing has shown that there are drivers with zero resolutions.
			if (desc.Enumerate_Resolutions().Count() > 0) {

				/*
				** Set up the device name
				*/
				StringClass device_name(id.Description,true);
				_RenderDeviceNameTable.Add(device_name);
				_RenderDeviceShortNameTable.Add(device_name);	// for now, just add the same name to the "pretty name table"

				/*
				** Add the render device to our table
				*/
				_RenderDeviceDescriptionTable.Add(desc);
			}
		}
	}
}

bool DX8Wrapper::Set_Any_Render_Device()
{
	// Try fullscreen first
	int dev_number = 0;
	for (; dev_number < _RenderDeviceNameTable.Count(); dev_number++) {
		if (Set_Render_Device(dev_number,-1,-1,-1,0,false)) {
			return true;
		}
	}

	// Then windowed
	for (dev_number = 0; dev_number < _RenderDeviceNameTable.Count(); dev_number++) {
		if (Set_Render_Device(dev_number,-1,-1,-1,1,false)) {
			return true;
		}
	}

	return false;
}

bool DX8Wrapper::Set_Render_Device
(
	const char * dev_name,
	int width,
	int height,
	int bits,
	int windowed,
	bool resize_window
)
{
	for ( int dev_number = 0; dev_number < _RenderDeviceNameTable.Count(); dev_number++) {
		if ( strcmp( dev_name, _RenderDeviceNameTable[dev_number]) == 0) {
			return Set_Render_Device( dev_number, width, height, bits, windowed, resize_window );
		}

		if ( strcmp( dev_name, _RenderDeviceShortNameTable[dev_number]) == 0) {
			return Set_Render_Device( dev_number, width, height, bits, windowed, resize_window );
		}
	}
	return false;
}

void DX8Wrapper::Get_Format_Name(unsigned int format, StringClass *tex_format)
{
		*tex_format="Unknown";
		switch (format) {
		case GFXFMT_A8R8G8B8: *tex_format="GFXFMT_A8R8G8B8"; break;
		case GFXFMT_R8G8B8: *tex_format="GFXFMT_R8G8B8"; break;
		case GFXFMT_A4R4G4B4: *tex_format="GFXFMT_A4R4G4B4"; break;
		case GFXFMT_A1R5G5B5: *tex_format="GFXFMT_A1R5G5B5"; break;
		case GFXFMT_R5G6B5: *tex_format="GFXFMT_R5G6B5"; break;
		case GFXFMT_L8: *tex_format="GFXFMT_L8"; break;
		case GFXFMT_A8: *tex_format="GFXFMT_A8"; break;
		case GFXFMT_P8: *tex_format="GFXFMT_P8"; break;
		case GFXFMT_X8R8G8B8: *tex_format="GFXFMT_X8R8G8B8"; break;
		case GFXFMT_X1R5G5B5: *tex_format="GFXFMT_X1R5G5B5"; break;
		case GFXFMT_R3G3B2: *tex_format="GFXFMT_R3G3B2"; break;
		case GFXFMT_A8R3G3B2: *tex_format="GFXFMT_A8R3G3B2"; break;
		case GFXFMT_X4R4G4B4: *tex_format="GFXFMT_X4R4G4B4"; break;
		case GFXFMT_A8P8: *tex_format="GFXFMT_A8P8"; break;
		case GFXFMT_A8L8: *tex_format="GFXFMT_A8L8"; break;
		case GFXFMT_A4L4: *tex_format="GFXFMT_A4L4"; break;
		case GFXFMT_V8U8: *tex_format="GFXFMT_V8U8"; break;
		case GFXFMT_L6V5U5: *tex_format="GFXFMT_L6V5U5"; break;
		case GFXFMT_X8L8V8U8: *tex_format="GFXFMT_X8L8V8U8"; break;
		case GFXFMT_Q8W8V8U8: *tex_format="GFXFMT_Q8W8V8U8"; break;
		case GFXFMT_V16U16: *tex_format="GFXFMT_V16U16"; break;
		case GFXFMT_W11V11U10: *tex_format="GFXFMT_W11V11U10"; break;
		case GFXFMT_UYVY: *tex_format="GFXFMT_UYVY"; break;
		case GFXFMT_YUY2: *tex_format="GFXFMT_YUY2"; break;
		case GFXFMT_DXT1: *tex_format="GFXFMT_DXT1"; break;
		case GFXFMT_DXT2: *tex_format="GFXFMT_DXT2"; break;
		case GFXFMT_DXT3: *tex_format="GFXFMT_DXT3"; break;
		case GFXFMT_DXT4: *tex_format="GFXFMT_DXT4"; break;
		case GFXFMT_DXT5: *tex_format="GFXFMT_DXT5"; break;
		case GFXFMT_D16_LOCKABLE: *tex_format="GFXFMT_D16_LOCKABLE"; break;
		case GFXFMT_D32: *tex_format="GFXFMT_D32"; break;
		case GFXFMT_D15S1: *tex_format="GFXFMT_D15S1"; break;
		case GFXFMT_D24S8: *tex_format="GFXFMT_D24S8"; break;
		case GFXFMT_D16: *tex_format="GFXFMT_D16"; break;
		case GFXFMT_D24X8: *tex_format="GFXFMT_D24X8"; break;
		case GFXFMT_D24X4S4: *tex_format="GFXFMT_D24X4S4"; break;
		default:	break;
		}
}

void DX8Wrapper::Resize_And_Position_Window()
{
	// Get the current dimensions of the 'render area' of the window
	RECT rect = { 0 };
	::GetClientRect (_Hwnd, &rect);

	// Is the window the correct size for this resolution?
	if ((rect.right-rect.left) != ResolutionWidth ||
			(rect.bottom-rect.top) != ResolutionHeight) {

		// Calculate what the main window's bounding rectangle should be to
		// accommodate this resolution
		rect.left = 0;
		rect.top = 0;
		rect.right = ResolutionWidth;
		rect.bottom = ResolutionHeight;
		DWORD dwstyle = ::GetWindowLong (_Hwnd, GWL_STYLE);
		AdjustWindowRect (&rect, dwstyle, FALSE);
		int width = rect.right-rect.left;
		int height = rect.bottom-rect.top;

		// Resize the window to fit this resolution
		if (!IsWindowed)
		{
			::SetWindowPos(_Hwnd, HWND_TOPMOST, 0, 0, width, height, 0);

			DEBUG_LOG(("Window resized to w:%d h:%d", width, height));
		}
		else
		{
			// TheSuperHackers @feature helmutbuhler 14/04/2025
			// Center the window in the workarea of the monitor it is on.
			MONITORINFO mi = {sizeof(MONITORINFO)};
			GetMonitorInfo(MonitorFromWindow(_Hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
			int left = (mi.rcWork.left + mi.rcWork.right - width) / 2;
			int top  = (mi.rcWork.top + mi.rcWork.bottom - height) / 2;

			// TheSuperHackers @feature helmutbuhler 14/04/2025
			// Move the window to try fit it into the monitor area, if one of its dimensions is larger than the work area.
			// Otherwise align the window to the top left edges, if it is even larger than the monitor area.
			RECT rectClient;
			rectClient.left = left - rect.left;
			rectClient.top = top - rect.top;
			rectClient.right = rectClient.left + ResolutionWidth;
			rectClient.bottom = rectClient.top + ResolutionHeight;
			MoveRectIntoOtherRect(rectClient, mi.rcMonitor, &left, &top);

			::SetWindowPos (_Hwnd, nullptr, left, top, width, height, SWP_NOZORDER);

			DEBUG_LOG(("Window positioned to x:%d y:%d, resized to w:%d h:%d", left, top, width, height));
		}
	}
}

bool DX8Wrapper::Set_Render_Device(int dev, int width, int height, int bits, int windowed,
								   bool resize_window,bool reset_device, bool restore_assets)
{
	WWASSERT(IsInitted);
	WWASSERT(dev >= -1);
	WWASSERT(dev < _RenderDeviceNameTable.Count());

	/*
	** If user has never selected a render device, start out with device 0
	*/
	if ((CurRenderDevice == -1) && (dev == -1)) {
		CurRenderDevice = 0;
	} else if (dev != -1) {
		CurRenderDevice = dev;
	}

	/*
	** If user doesn't want to change res, set the res variables to match the
	** current resolution
	*/
	if (width != -1)		ResolutionWidth = width;
	if (height != -1)		ResolutionHeight = height;

	if (bits != -1)		BitDepth = bits;
	if (windowed != -1)	IsWindowed = (windowed != 0);
	DX8Wrapper_IsWindowed = IsWindowed;

	WWDEBUG_SAY(("Attempting Set_Render_Device: name: %s (%s:%s), width: %d, height: %d, windowed: %d",
		_RenderDeviceNameTable[CurRenderDevice].str(),_RenderDeviceDescriptionTable[CurRenderDevice].Get_Driver_Name(),
		_RenderDeviceDescriptionTable[CurRenderDevice].Get_Driver_Version(),ResolutionWidth,ResolutionHeight,(IsWindowed ? 1 : 0)));

#ifdef _WIN32
	// PWG 4/13/2000 - changed so that if you say to resize the window it resizes
	// regardless of whether its windowed or not as OpenGL resizes its self around
	// the caption and edges of the window type you provide, so its important to
	// push the client area to be the size you really want.
	// if ( resize_window && windowed ) {
	if (resize_window) {
		Resize_And_Position_Window();
	}
#endif
	//must be either resetting existing device or creating a new one.
	WWASSERT(reset_device || D3DDevice == nullptr);

	/*
	** Initialize values for GFXPRESENT_PARAMETERS members.
	*/
	::ZeroMemory(&_PresentParameters, sizeof(GFXPRESENT_PARAMETERS));

	_PresentParameters.BackBufferWidth = ResolutionWidth;
	_PresentParameters.BackBufferHeight = ResolutionHeight;
	_PresentParameters.BackBufferCount = IsWindowed ? 1 : 2;

	//I changed this to discard all the time (even when full-screen) since that the most efficient. 07-16-03 MW:
	_PresentParameters.SwapEffect = GFXSWAPEFFECT_DISCARD;//IsWindowed ? GFXSWAPEFFECT_DISCARD : GFXSWAPEFFECT_FLIP;		// Shouldn't this be GFXSWAPEFFECT_FLIP?
	_PresentParameters.hDeviceWindow = _Hwnd;
	_PresentParameters.Windowed = IsWindowed;

	_PresentParameters.EnableAutoDepthStencil = TRUE;				// Driver will attempt to match Z-buffer depth
	_PresentParameters.Flags=0;											// We're not going to lock the backbuffer

	_PresentParameters.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_DEFAULT;
	_PresentParameters.FullScreen_RefreshRateInHz = GFXPRESENT_RATE_DEFAULT;

	/*
	** Set up the buffer formats.  Several issues here:
	** - if in windowed mode, the backbuffer must use the current display format.
	** - the depth buffer must use
	*/
	if (IsWindowed) {

		GFXDISPLAYMODE desktop_mode;
		::ZeroMemory(&desktop_mode, sizeof(GFXDISPLAYMODE));
		D3DInterface->GetAdapterDisplayMode( CurRenderDevice, &desktop_mode );

		DisplayFormat=_PresentParameters.BackBufferFormat = desktop_mode.Format;

		// In windowed mode, define the bitdepth from desktop mode (as it can't be changed)
		switch (_PresentParameters.BackBufferFormat) {
		case GFXFMT_X8R8G8B8:
		case GFXFMT_A8R8G8B8:
		case GFXFMT_R8G8B8: BitDepth=32; break;
		case GFXFMT_A4R4G4B4:
		case GFXFMT_A1R5G5B5:
		case GFXFMT_R5G6B5: BitDepth=16; break;
		case GFXFMT_L8:
		case GFXFMT_A8:
		case GFXFMT_P8: BitDepth=8; break;
		default:
			// Unknown backbuffer format probably means the device can't do windowed
			return false;
		}

		if (BitDepth==32 && D3DInterface->CheckDeviceType(0,GFXDEVTYPE_HAL,desktop_mode.Format,GFXFMT_A8R8G8B8, TRUE) == GFX_OK)
		{
			//promote 32-bit modes to include destination alpha
			_PresentParameters.BackBufferFormat = GFXFMT_A8R8G8B8;
		}

		/*
		** Find a appropriate Z buffer
		*/
		if (!Find_Z_Mode(DisplayFormat,_PresentParameters.BackBufferFormat,&_PresentParameters.AutoDepthStencilFormat))
		{
			// If opening 32 bit mode failed, try 16 bit, even if the desktop happens to be 32 bit
			if (BitDepth==32) {
				BitDepth=16;
				_PresentParameters.BackBufferFormat=GFXFMT_R5G6B5;
				if (!Find_Z_Mode(_PresentParameters.BackBufferFormat,_PresentParameters.BackBufferFormat,&_PresentParameters.AutoDepthStencilFormat)) {
					_PresentParameters.AutoDepthStencilFormat=GFXFMT_UNKNOWN;
				}
			}
			else {
				_PresentParameters.AutoDepthStencilFormat=GFXFMT_UNKNOWN;
			}
		}

	} else {

		/*
		** Try to find a mode that matches the user's desired bit-depth.
		*/
		Find_Color_And_Z_Mode(ResolutionWidth,ResolutionHeight,BitDepth,&DisplayFormat,
			&_PresentParameters.BackBufferFormat,&_PresentParameters.AutoDepthStencilFormat);
	}

	/*
	** Set default for depth stencil format if auto Z buffer failed.
	*/
	if (_PresentParameters.AutoDepthStencilFormat==GFXFMT_UNKNOWN) {
		if (BitDepth==32) {
			_PresentParameters.AutoDepthStencilFormat=GFXFMT_D32;
		}
		else {
			_PresentParameters.AutoDepthStencilFormat=GFXFMT_D16;
		}
	}

	/*
	** Check the devices support for the requested MSAA mode then setup the multi sample type
	*/
	if (MultiSampleAntiAliasing > GFXMULTISAMPLE_NONE) {

		HRESULT hrBack = D3DInterface->CheckDeviceMultiSampleType(
			CurRenderDevice,
			GFXDEVTYPE_HAL,
			_PresentParameters.BackBufferFormat,
			IsWindowed,
			MultiSampleAntiAliasing
		);

		HRESULT hrDepth = D3DInterface->CheckDeviceMultiSampleType(
			CurRenderDevice,
			GFXDEVTYPE_HAL,
			_PresentParameters.AutoDepthStencilFormat,
			IsWindowed,
			MultiSampleAntiAliasing
		);

		if (FAILED(hrBack) || FAILED(hrDepth)) {
			// IF we fail then disable MSAA entirely.
			// External code needs to retrieve the configured MSAA mode after device creation
			WWDEBUG_SAY(("Requested MSAA Mode Not Supported"));
			MultiSampleAntiAliasing = GFXMULTISAMPLE_NONE;
		}
	}

	_PresentParameters.MultiSampleType = MultiSampleAntiAliasing;

	/*
	** Time to actually create the device.
	*/
	StringClass displayFormat;
	StringClass backbufferFormat;

	Get_Format_Name(DisplayFormat,&displayFormat);
	Get_Format_Name(_PresentParameters.BackBufferFormat,&backbufferFormat);

	WWDEBUG_SAY(("Using Display/BackBuffer Formats: %s/%s",displayFormat.str(),backbufferFormat.str()));

	bool ret;

	if (reset_device)
	{
		WWDEBUG_SAY(("DX8Wrapper::Set_Render_Device is resetting the device."));
		ret = Reset_Device(restore_assets);	//reset device without restoring data - we're likely switching out of the app.
	}
	else
		ret = Create_Device();

	WWDEBUG_SAY(("Reset/Create_Device done, reset_device=%d, restore_assets=%d", reset_device, restore_assets));

	if (ret)
	{
		Render2DClass::Set_Screen_Resolution( RectClass( 0, 0, ResolutionWidth, ResolutionHeight ) );
	}

	return ret;
}

bool DX8Wrapper::Set_Next_Render_Device()
{
	int new_dev = (CurRenderDevice + 1) % _RenderDeviceNameTable.Count();
	return Set_Render_Device(new_dev);
}

bool DX8Wrapper::Toggle_Windowed()
{
#ifdef WW3D_DX8
	// State OK?
	assert (IsInitted);
	if (IsInitted) {

		// Get information about the current render device's resolutions
		const RenderDeviceDescClass &render_device = Get_Render_Device_Desc ();
		const DynamicVectorClass<ResolutionDescClass> &resolutions = render_device.Enumerate_Resolutions ();

		// Loop through all the resolutions supported by the current device.
		// If we aren't currently running under one of these resolutions,
		// then we should probably		 to the closest resolution before
		// toggling the windowed state.
		int curr_res = -1;
		for (int res = 0;
		     (res < resolutions.Count ()) && (curr_res == -1);
			  res ++) {

			// Is this the resolution we are looking for?
			if ((resolutions[res].Width == ResolutionWidth) &&
				 (resolutions[res].Height == ResolutionHeight) &&
				 (resolutions[res].BitDepth == BitDepth)) {
				curr_res = res;
			}
		}

		if (curr_res == -1) {

			// We don't match any of the standard resolutions,
			// so set the first resolution and toggle the windowed state.
			return Set_Device_Resolution (resolutions[0].Width,
								 resolutions[0].Height,
								 resolutions[0].BitDepth,
								 !IsWindowed, true);
		} else {

			// Toggle the windowed state
			return Set_Device_Resolution (-1, -1, -1, !IsWindowed, true);
		}
	}
#endif //WW3D_DX8

	return false;
}

void DX8Wrapper::Set_Swap_Interval(int swap)
{
	switch (swap) {
		case 0: _PresentParameters.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_IMMEDIATE; break;
		case 1: _PresentParameters.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_ONE ; break;
		case 2: _PresentParameters.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_TWO; break;
		case 3: _PresentParameters.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_THREE; break;
		default: _PresentParameters.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_ONE ; break;
	}

	WWDEBUG_SAY(("DX8Wrapper::Set_Swap_Interval is resetting the device."));
	Reset_Device();
}

int DX8Wrapper::Get_Swap_Interval()
{
	return _PresentParameters.FullScreen_PresentationInterval;
}

bool DX8Wrapper::Has_Stencil()
{
	bool has_stencil = (_PresentParameters.AutoDepthStencilFormat == GFXFMT_D24S8 ||
						_PresentParameters.AutoDepthStencilFormat == GFXFMT_D24X4S4);
	return has_stencil;
}

int DX8Wrapper::Get_Render_Device_Count()
{
	return _RenderDeviceNameTable.Count();

}
int DX8Wrapper::Get_Render_Device()
{
	assert(IsInitted);
	return CurRenderDevice;
}

const RenderDeviceDescClass & DX8Wrapper::Get_Render_Device_Desc(int deviceidx)
{
	WWASSERT(IsInitted);

	if ((deviceidx == -1) && (CurRenderDevice == -1)) {
		CurRenderDevice = 0;
	}

	// if the device index is -1 then we want the current device
	if (deviceidx == -1) {
		WWASSERT(CurRenderDevice >= 0);
		WWASSERT(CurRenderDevice < _RenderDeviceNameTable.Count());
		return _RenderDeviceDescriptionTable[CurRenderDevice];
	}

	// We can only ask for multiple device information if the devices
	// have been detected.
	WWASSERT(deviceidx >= 0);
	WWASSERT(deviceidx < _RenderDeviceNameTable.Count());
	return _RenderDeviceDescriptionTable[deviceidx];
}

const char * DX8Wrapper::Get_Render_Device_Name(int device_index)
{
	device_index = device_index % _RenderDeviceShortNameTable.Count();
	return _RenderDeviceShortNameTable[device_index];
}

bool DX8Wrapper::Set_Device_Resolution(int width,int height,int bits,int windowed, bool resize_window)
{
	if (D3DDevice != nullptr) {

		if (width != -1) {
			_PresentParameters.BackBufferWidth = ResolutionWidth = width;
		}
		if (height != -1) {
			_PresentParameters.BackBufferHeight = ResolutionHeight = height;
		}
		if (resize_window)
		{
			Resize_And_Position_Window();
		}
#pragma message("TODO: support changing windowed status and changing the bit depth")
		WWDEBUG_SAY(("DX8Wrapper::Set_Device_Resolution is resetting the device."));
		return Reset_Device();
	} else {
		return false;
	}
}

void DX8Wrapper::Get_Device_Resolution(int & set_w,int & set_h,int & set_bits,bool & set_windowed)
{
	WWASSERT(IsInitted);

	set_w = ResolutionWidth;
	set_h = ResolutionHeight;
	set_bits = BitDepth;
	set_windowed = IsWindowed;
}

void DX8Wrapper::Get_Render_Target_Resolution(int & set_w,int & set_h,int & set_bits,bool & set_windowed)
{
	WWASSERT(IsInitted);

	if (CurrentRenderTarget != nullptr) {
		GFXSURFACE_DESC info;
		CurrentRenderTarget->GetDesc (&info);

		set_w				= info.Width;
		set_h				= info.Height;
		set_bits			= BitDepth;		// should we get the actual bit depth of the target?
		set_windowed	= IsWindowed;	// this doesn't really make sense for render targets (shouldn't matter)...

	} else {
		Get_Device_Resolution (set_w, set_h, set_bits, set_windowed);
	}
}

bool DX8Wrapper::Registry_Save_Render_Device( const char * sub_key )
{
	int	width, height, depth;
	bool	windowed;
	Get_Device_Resolution(width, height, depth, windowed);
	return Registry_Save_Render_Device(sub_key, CurRenderDevice, ResolutionWidth, ResolutionHeight, BitDepth, IsWindowed, TextureBitDepth);
}

bool DX8Wrapper::Registry_Save_Render_Device( const char *sub_key, int device, int width, int height, int depth, bool windowed, int texture_depth)
{
	RegistryClass * registry = W3DNEW RegistryClass( sub_key );
	WWASSERT( registry );

	if ( !registry->Is_Valid() ) {
		delete registry;
		WWDEBUG_SAY(( "Error getting Registry" ));
		return false;
	}

	registry->Set_String( VALUE_NAME_RENDER_DEVICE_NAME,
		_RenderDeviceShortNameTable[device] );
	registry->Set_Int( VALUE_NAME_RENDER_DEVICE_WIDTH,	width );
	registry->Set_Int( VALUE_NAME_RENDER_DEVICE_HEIGHT, height );
	registry->Set_Int( VALUE_NAME_RENDER_DEVICE_DEPTH, depth );
	registry->Set_Int( VALUE_NAME_RENDER_DEVICE_WINDOWED, windowed );
	registry->Set_Int( VALUE_NAME_RENDER_DEVICE_TEXTURE_DEPTH, texture_depth );

	delete registry;
	return true;
}

bool DX8Wrapper::Registry_Load_Render_Device( const char * sub_key, bool resize_window )
{
	char	name[ 200 ];
	int	width,height,depth,windowed;

	if (	Registry_Load_Render_Device(	sub_key,
													name,
													sizeof(name),
													width,
													height,
													depth,
													windowed,
													TextureBitDepth) &&
			(*name != 0))
	{
		WWDEBUG_SAY(( "Device %s (%d X %d) %d bit windowed:%d", name,width,height,depth,windowed));

		if (TextureBitDepth==16 || TextureBitDepth==32) {
//			WWDEBUG_SAY(( "Texture depth %d", TextureBitDepth));
		} else {
			WWDEBUG_SAY(( "Invalid texture depth %d, switching to 16 bits", TextureBitDepth));
			TextureBitDepth=16;
		}

		if ( Set_Render_Device( name, width,height,depth,windowed, resize_window ) != true) {
			if (depth==16) depth=32;
			else depth=16;
			if ( Set_Render_Device( name, width,height,depth,windowed, resize_window ) == true) {
				return true;
			}
			if (depth==16) depth=32;
			else depth=16;
			// we'll test resolutions down, so if start is 640, increase to begin with...
			if (width==640) {
				width=1024;
				height=768;
			}
			for(;;) {
				if (width>2048) {
					width=2048;
					height=1536;
				}
				else if (width>1920) {
					width=1920;
					height=1440;
				}
				else if (width>1600) {
					width=1600;
					height=1200;
				}
				else if (width>1280) {
					width=1280;
					height=1024;
				}
				else if (width>1024) {
					width=1024;
					height=768;
				}
				else if (width>800) {
					width=800;
					height=600;
				}
				else if (width!=640) {
					width=640;
					height=480;
				}
				else {
					return Set_Any_Render_Device();
				}
				for (int i=0;i<2;++i) {
					if ( Set_Render_Device( name, width,height,depth,windowed, resize_window ) == true) {
						return true;
					}
					if (depth==16) depth=32;
					else depth=16;
				}
			}
		}

		return true;
	}

	WWDEBUG_SAY(( "Error getting Registry" ));

	return Set_Any_Render_Device();
}

bool DX8Wrapper::Registry_Load_Render_Device( const char * sub_key, char *device, int device_len, int &width, int &height, int &depth, int &windowed, int &texture_depth)
{
	RegistryClass registry( sub_key );

	if ( registry.Is_Valid() ) {
		registry.Get_String( VALUE_NAME_RENDER_DEVICE_NAME,
			device, device_len);

		width =		registry.Get_Int( VALUE_NAME_RENDER_DEVICE_WIDTH, -1 );
		height =		registry.Get_Int( VALUE_NAME_RENDER_DEVICE_HEIGHT, -1 );
		depth =		registry.Get_Int( VALUE_NAME_RENDER_DEVICE_DEPTH, -1 );
		windowed =	registry.Get_Int( VALUE_NAME_RENDER_DEVICE_WINDOWED, -1 );
		texture_depth = registry.Get_Int( VALUE_NAME_RENDER_DEVICE_TEXTURE_DEPTH, -1 );
		return true;
	}
	*device=0;
	width=-1;
	height=-1;
	depth=-1;
	windowed=-1;
	texture_depth=-1;
	return false;
}


bool DX8Wrapper::Find_Color_And_Z_Mode(int resx,int resy,int bitdepth,GFXFORMAT * set_colorbuffer,GFXFORMAT * set_backbuffer,GFXFORMAT * set_zmode)
{
	static GFXFORMAT _formats16[] =
	{
		GFXFMT_R5G6B5,
		GFXFMT_X1R5G5B5,
		GFXFMT_A1R5G5B5
	};

	static GFXFORMAT _formats32[] =
	{
		GFXFMT_A8R8G8B8,
		GFXFMT_X8R8G8B8,
		GFXFMT_R8G8B8,
	};

	/*
	** Select the table that we're going to use to search for a valid backbuffer format
	*/
	GFXFORMAT * format_table = nullptr;
	int format_count = 0;

	if (BitDepth == 16) {
		format_table = _formats16;
		format_count = sizeof(_formats16) / sizeof(GFXFORMAT);
	} else {
		format_table = _formats32;
		format_count = sizeof(_formats32) / sizeof(GFXFORMAT);
	}

	/*
	** now search for a valid format
	*/
	bool found = false;
	unsigned int mode = 0;

	int format_index=0;
	for (; format_index < format_count; format_index++) {
		found |= Find_Color_Mode(format_table[format_index],resx,resy,&mode);
		if (found) break;
	}

	if (!found) {
		return false;
	} else {
		*set_backbuffer=*set_colorbuffer = format_table[format_index];
	}

	if (bitdepth==32 && *set_colorbuffer == GFXFMT_X8R8G8B8 && D3DInterface->CheckDeviceType(0,GFXDEVTYPE_HAL,*set_colorbuffer,GFXFMT_A8R8G8B8, TRUE) == GFX_OK)
	{
		//promote 32-bit modes to include destination alpha when supported
		*set_backbuffer = GFXFMT_A8R8G8B8;
	}

	/*
	** We found a backbuffer format, now find a zbuffer format
	*/
	return Find_Z_Mode(*set_colorbuffer,*set_backbuffer, set_zmode);
};


// find the resolution mode with at least resx,resy with the highest supported
// refresh rate
bool DX8Wrapper::Find_Color_Mode(GFXFORMAT colorbuffer, int resx, int resy, UINT *mode)
{
	UINT i,j,modemax;
	UINT rx,ry;
	GFXDISPLAYMODE dmode;
	::ZeroMemory(&dmode, sizeof(GFXDISPLAYMODE));

	rx=(unsigned int) resx;
	ry=(unsigned int) resy;

	bool found=false;

	modemax=D3DInterface->GetAdapterModeCount(GFXADAPTER_DEFAULT);

	i=0;

	while (i<modemax && !found)
	{
		D3DInterface->EnumAdapterModes(GFXADAPTER_DEFAULT, i, &dmode);
		if (dmode.Width==rx && dmode.Height==ry && dmode.Format==colorbuffer) {
			WWDEBUG_SAY(("Found valid color mode.  Width = %d Height = %d Format = %d",dmode.Width,dmode.Height,dmode.Format));
			found=true;
		}
		i++;
	}

	i--; // this is the first valid mode

	// no match
	if (!found) {
		WWDEBUG_SAY(("Failed to find a valid color mode"));
		return false;
	}

	// go to the highest refresh rate in this mode
	bool stillok=true;

	j=i;
	while (j<modemax && stillok)
	{
		D3DInterface->EnumAdapterModes(GFXADAPTER_DEFAULT, j, &dmode);
		if (dmode.Width==rx && dmode.Height==ry && dmode.Format==colorbuffer)
			stillok=true; else stillok=false;
		j++;
	}

	if (stillok==false) *mode=j-2;
	else *mode=i;

	return true;
}

// Helper function to find a Z buffer mode for the colorbuffer
// Will look for greatest Z precision
bool DX8Wrapper::Find_Z_Mode(GFXFORMAT colorbuffer,GFXFORMAT backbuffer, GFXFORMAT *zmode)
{
	//MW: Swapped the next 2 tests so that Stencil modes get tested first.
	if (Test_Z_Mode(colorbuffer,backbuffer,GFXFMT_D24S8))
	{
		*zmode=GFXFMT_D24S8;
		WWDEBUG_SAY(("Found zbuffer mode GFXFMT_D24S8"));
		return true;
	}

	if (Test_Z_Mode(colorbuffer,backbuffer,GFXFMT_D32))
	{
		*zmode=GFXFMT_D32;
		WWDEBUG_SAY(("Found zbuffer mode GFXFMT_D32"));
		return true;
	}

	if (Test_Z_Mode(colorbuffer,backbuffer,GFXFMT_D24X8))
	{
		*zmode=GFXFMT_D24X8;
		WWDEBUG_SAY(("Found zbuffer mode GFXFMT_D24X8"));
		return true;
	}

	if (Test_Z_Mode(colorbuffer,backbuffer,GFXFMT_D24X4S4))
	{
		*zmode=GFXFMT_D24X4S4;
		WWDEBUG_SAY(("Found zbuffer mode GFXFMT_D24X4S4"));
		return true;
	}

	if (Test_Z_Mode(colorbuffer,backbuffer,GFXFMT_D16))
	{
		*zmode=GFXFMT_D16;
		WWDEBUG_SAY(("Found zbuffer mode GFXFMT_D16"));
		return true;
	}

	if (Test_Z_Mode(colorbuffer,backbuffer,GFXFMT_D15S1))
	{
		*zmode=GFXFMT_D15S1;
		WWDEBUG_SAY(("Found zbuffer mode GFXFMT_D15S1"));
		return true;
	}

	// can't find a match
	WWDEBUG_SAY(("Failed to find a valid zbuffer mode"));
	return false;
}

bool DX8Wrapper::Test_Z_Mode(GFXFORMAT colorbuffer,GFXFORMAT backbuffer, GFXFORMAT zmode)
{
	// See if we have this mode first
	if (FAILED(D3DInterface->CheckDeviceFormat(GFXADAPTER_DEFAULT,WW3D_DEVTYPE,
		colorbuffer,GFXUSAGE_DEPTHSTENCIL,GFXRTYPE_SURFACE,zmode)))
	{
		WWDEBUG_SAY(("CheckDeviceFormat failed.  Colorbuffer format = %d  Zbufferformat = %d",colorbuffer,zmode));
		return false;
	}

	// Then see if it matches the color buffer
	if(FAILED(D3DInterface->CheckDepthStencilMatch(GFXADAPTER_DEFAULT, WW3D_DEVTYPE,
		colorbuffer,backbuffer,zmode)))
	{
		WWDEBUG_SAY(("CheckDepthStencilMatch failed.  Colorbuffer format = %d  Backbuffer format = %d Zbufferformat = %d",colorbuffer,backbuffer,zmode));
		return false;
	}
	return true;
}


void DX8Wrapper::Reset_Statistics()
{
	FrameStatistics = DX8FrameStatistics();
	LastFrameStatistics = DX8FrameStatistics();
}

void DX8Wrapper::Begin_Statistics()
{
	FrameStatistics = DX8FrameStatistics();
}

void DX8Wrapper::End_Statistics()
{
	LastFrameStatistics = FrameStatistics;
}

const DX8FrameStatistics& DX8Wrapper::Get_Last_Frame_Statistics()
{
	return LastFrameStatistics;
}

unsigned long DX8Wrapper::Get_FrameCount() {return FrameCount;}

void DX8_Assert()
{
	WWASSERT(DX8Wrapper::_Get_D3D8());
	DX8_THREAD_ASSERT();
}

void DX8Wrapper::Begin_Scene()
{
	DX8_THREAD_ASSERT();

#if ENABLE_EMBEDDED_BROWSER
	DX8WebBrowser::Update();
#endif

	DX8CALL(BeginScene());

	DX8WebBrowser::Update();
}

void DX8Wrapper::End_Scene(bool flip_frames)
{
	DX8_THREAD_ASSERT();
	DX8CALL(EndScene());

	DX8WebBrowser::Render(0);

	if (flip_frames) {
		DX8_Assert();
		HRESULT hr;
		{
			WWPROFILE("DX8Device::Present()");
			hr=_Get_D3D_Device8()->Present(nullptr, nullptr, nullptr, nullptr);
		}

		DX8_RECORD_DX8_CALLS();

		if (SUCCEEDED(hr)) {
#ifdef EXTENDED_STATS
			if (stats.m_sleepTime) {
				::Sleep(stats.m_sleepTime);
			}
#endif
			IsDeviceLost=false;
			FrameCount++;
		}
		else {
			IsDeviceLost=true;
		}

		// If the device was lost we need to check for cooperative level and possibly reset the device
		if (hr==GFXERR_DEVICELOST) {
			hr=_Get_D3D_Device8()->TestCooperativeLevel();
			if (hr==GFXERR_DEVICENOTRESET) {
				WWDEBUG_SAY(("DX8Wrapper::End_Scene is resetting the device."));
				Reset_Device();
			}
			else {
				// Sleep it not active
				ThreadClass::Sleep_Ms(200);
			}
		}
		else {
			DX8_ErrorCode(hr);
		}
	}

	// Each frame, release all of the buffers and textures.
	Set_Vertex_Buffer(nullptr);
	Set_Index_Buffer(nullptr,0);
	for (int i=0;i<CurrentCaps->Get_Max_Textures_Per_Pass();++i) Set_Texture(i,nullptr);
	Set_Material(nullptr);
}


void DX8Wrapper::Flip_To_Primary()
{
	// If we are fullscreen and the current frame is odd then we need
	// to force a page flip to ensure that the first buffer in the flipping
	// chain is the one visible.
	if (!IsWindowed) {
		DX8_Assert();

		int numBuffers = (_PresentParameters.BackBufferCount + 1);
		int visibleBuffer = (FrameCount % numBuffers);
		int flipCount = ((numBuffers - visibleBuffer) % numBuffers);
		int resetAttempts = 0;

		while ((flipCount > 0) && (resetAttempts < 3)) {
			HRESULT hr = _Get_D3D_Device8()->TestCooperativeLevel();

			if (FAILED(hr)) {
				WWDEBUG_SAY(("TestCooperativeLevel Failed!"));

				if (GFXERR_DEVICELOST == hr) {
					IsDeviceLost=true;
					WWDEBUG_SAY(("DEVICELOST: Cannot flip to primary."));
					return;
				}
				IsDeviceLost=false;

				if (GFXERR_DEVICENOTRESET == hr) {
					WWDEBUG_SAY(("DEVICENOTRESET"));
					Reset_Device();
					resetAttempts++;
				}
			} else {
				WWDEBUG_SAY(("Flipping: %ld", FrameCount));
				hr = _Get_D3D_Device8()->Present(nullptr, nullptr, nullptr, nullptr);

				if (SUCCEEDED(hr)) {
					IsDeviceLost=false;
					FrameCount++;
					WWDEBUG_SAY(("Flip to primary succeeded %ld", FrameCount));
				}
				else {
					IsDeviceLost=true;
				}
			}

			--flipCount;
		}
	}
}


//**********************************************************************************************
//! Clear current render device
/*! KM
/* 5/17/02 KM Fixed support for render to texture with depth/stencil buffers
*/
void DX8Wrapper::Clear(bool clear_color, bool clear_z_stencil, const Vector3 &color, float dest_alpha, float z, unsigned int stencil)
{
	DX8_THREAD_ASSERT();

	// If we try to clear a stencil buffer which is not there, the entire call will fail
	// KJM fixed this to get format from back buffer (incase render to texture is used)
	/*bool has_stencil = (	_PresentParameters.AutoDepthStencilFormat == GFXFMT_D15S1 ||
								_PresentParameters.AutoDepthStencilFormat == GFXFMT_D24S8 ||
								_PresentParameters.AutoDepthStencilFormat == GFXFMT_D24X4S4);*/
	bool has_stencil=false;
	GfxSurface* depthbuffer;

	_Get_D3D_Device8()->GetDepthStencilSurface(&depthbuffer);
	DX8_RECORD_DX8_CALLS();

	if (depthbuffer)
	{
		GFXSURFACE_DESC desc;
		depthbuffer->GetDesc(&desc);
		has_stencil=
		(
			desc.Format==GFXFMT_D15S1 ||
			desc.Format==GFXFMT_D24S8 ||
			desc.Format==GFXFMT_D24X4S4
		);

		// release ref
		depthbuffer->Release();
	}

	DWORD flags = 0;
	if (clear_color) flags |= GFXCLEAR_TARGET;
	if (clear_z_stencil) flags |= GFXCLEAR_ZBUFFER;
	if (clear_z_stencil && has_stencil) flags |= GFXCLEAR_STENCIL;
	if (flags)
	{
		DX8CALL(Clear(0, nullptr, flags, Convert_Color(color,dest_alpha), z, stencil));
	}
}

void DX8Wrapper::Set_Viewport(CONST GFXVIEWPORT* pViewport)
{
	DX8_THREAD_ASSERT();
	DX8CALL(SetViewport(pViewport));
}

// ----------------------------------------------------------------------------
//
// Set vertex buffer. A reference to previous vertex buffer is released and
// this one is assigned the current vertex buffer. The DX8 vertex buffer will
// actually be set in Apply() which is called by Draw_Indexed_Triangles().
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Set_Vertex_Buffer(const VertexBufferClass* vb, unsigned stream)
{
	render_state.vba_offset=0;
	render_state.vba_count=0;
	if (render_state.vertex_buffers[stream]) {
		render_state.vertex_buffers[stream]->Release_Engine_Ref();
	}
	REF_PTR_SET(render_state.vertex_buffers[stream],const_cast<VertexBufferClass*>(vb));
	if (vb) {
		vb->Add_Engine_Ref();
		render_state.vertex_buffer_types[stream]=vb->Type();
	}
	else {
		render_state.vertex_buffer_types[stream]=BUFFER_TYPE_INVALID;
	}
	render_state_changed|=VERTEX_BUFFER_CHANGED;
}

// ----------------------------------------------------------------------------
//
// Set index buffer. A reference to previous index buffer is released and
// this one is assigned the current index buffer. The DX8 index buffer will
// actually be set in Apply() which is called by Draw_Indexed_Triangles().
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Set_Index_Buffer(const IndexBufferClass* ib,unsigned short index_base_offset)
{
	render_state.iba_offset=0;
	if (render_state.index_buffer) {
		render_state.index_buffer->Release_Engine_Ref();
	}
	REF_PTR_SET(render_state.index_buffer,const_cast<IndexBufferClass*>(ib));
	render_state.index_base_offset=index_base_offset;
	if (ib) {
		ib->Add_Engine_Ref();
		render_state.index_buffer_type=ib->Type();
	}
	else {
		render_state.index_buffer_type=BUFFER_TYPE_INVALID;
	}
	render_state_changed|=INDEX_BUFFER_CHANGED;
}

// ----------------------------------------------------------------------------
//
// Set vertex buffer using dynamic access object.
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Set_Vertex_Buffer(const DynamicVBAccessClass& vba_)
{
	// Release all streams (only one stream allowed in the legacy pipeline)
	for (int i=1;i<MAX_VERTEX_STREAMS;++i) {
		DX8Wrapper::Set_Vertex_Buffer(nullptr, i);
	}

	if (render_state.vertex_buffers[0]) render_state.vertex_buffers[0]->Release_Engine_Ref();
	DynamicVBAccessClass& vba=const_cast<DynamicVBAccessClass&>(vba_);
	render_state.vertex_buffer_types[0]=vba.Get_Type();
	render_state.vba_offset=vba.VertexBufferOffset;
	render_state.vba_count=vba.Get_Vertex_Count();
	REF_PTR_SET(render_state.vertex_buffers[0],vba.VertexBuffer);
	render_state.vertex_buffers[0]->Add_Engine_Ref();
	render_state_changed|=VERTEX_BUFFER_CHANGED;
	render_state_changed|=INDEX_BUFFER_CHANGED;		// vba_offset changes so index buffer needs to be reset as well.
}

// ----------------------------------------------------------------------------
//
// Set index buffer using dynamic access object.
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Set_Index_Buffer(const DynamicIBAccessClass& iba_,unsigned short index_base_offset)
{
	if (render_state.index_buffer) render_state.index_buffer->Release_Engine_Ref();

	DynamicIBAccessClass& iba=const_cast<DynamicIBAccessClass&>(iba_);
	render_state.index_base_offset=index_base_offset;
	render_state.index_buffer_type=iba.Get_Type();
	render_state.iba_offset=iba.IndexBufferOffset;
	REF_PTR_SET(render_state.index_buffer,iba.IndexBuffer);
	render_state.index_buffer->Add_Engine_Ref();
	render_state_changed|=INDEX_BUFFER_CHANGED;
}

// ----------------------------------------------------------------------------
//
// Private function for the special case of rendering polygons from sorting
// index and vertex buffers.
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Draw_Sorting_IB_VB(
	unsigned primitive_type,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	WWASSERT(render_state.vertex_buffer_types[0]==BUFFER_TYPE_SORTING || render_state.vertex_buffer_types[0]==BUFFER_TYPE_DYNAMIC_SORTING);
	WWASSERT(render_state.index_buffer_type==BUFFER_TYPE_SORTING || render_state.index_buffer_type==BUFFER_TYPE_DYNAMIC_SORTING);

	// Fill dynamic vertex buffer with sorting vertex buffer vertices
	DynamicVBAccessClass dyn_vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,vertex_count);
	{
		DynamicVBAccessClass::WriteLockClass lock(&dyn_vb_access);
		VertexFormatXYZNDUV2* src = static_cast<SortingVertexBufferClass*>(render_state.vertex_buffers[0])->VertexBuffer;
		VertexFormatXYZNDUV2* dest= lock.Get_Formatted_Vertex_Array();
		src += render_state.vba_offset + render_state.index_base_offset + min_vertex_index;
		unsigned  size = dyn_vb_access.FVF_Info().Get_FVF_Size()*vertex_count/sizeof(unsigned);
		unsigned *dest_u =(unsigned*) dest;
		unsigned *src_u = (unsigned*) src;

		for (unsigned i=0;i<size;++i) {
			*dest_u++=*src_u++;
		}
	}

	DX8CALL(SetStreamSource(
		0,
		static_cast<DX8VertexBufferClass*>(dyn_vb_access.VertexBuffer)->Get_DX8_Vertex_Buffer(),
		dyn_vb_access.FVF_Info().Get_FVF_Size()));
	// If using FVF format VB, set the FVF as vertex shader (may not be needed here KM)
	unsigned fvf=dyn_vb_access.FVF_Info().Get_FVF();
	if (fvf!=0) {
		DX8CALL(SetVertexShader(fvf));
	}
	DX8_RECORD_VERTEX_BUFFER_CHANGE();

	unsigned index_count=0;
	switch (primitive_type) {
	case GFXPT_TRIANGLELIST: index_count=polygon_count*3; break;
	case GFXPT_TRIANGLESTRIP: index_count=polygon_count+2; break;
	case GFXPT_TRIANGLEFAN: index_count=polygon_count+2; break;
	default: WWASSERT(0); break; // Unsupported primitive type
	}

	// Fill dynamic index buffer with sorting index buffer vertices
	DynamicIBAccessClass dyn_ib_access(BUFFER_TYPE_DYNAMIC_DX8,index_count);
	{
		DynamicIBAccessClass::WriteLockClass lock(&dyn_ib_access);
		unsigned short* dest=lock.Get_Index_Array();
		unsigned short* src=nullptr;
		src=static_cast<SortingIndexBufferClass*>(render_state.index_buffer)->index_buffer;
		src+=render_state.iba_offset+start_index;

		for (unsigned short i=0;i<index_count;++i) {
			unsigned short index=*src++;
			index-=min_vertex_index;
			WWASSERT(index<vertex_count);
			*dest++=index;
		}
	}

	DX8CALL(SetIndices(
		static_cast<DX8IndexBufferClass*>(dyn_ib_access.IndexBuffer)->Get_DX8_Index_Buffer(),
		dyn_vb_access.VertexBufferOffset));
	DX8_RECORD_INDEX_BUFFER_CHANGE();

	DX8_RECORD_DRAW_CALLS();
	DX8CALL(DrawIndexedPrimitive(
		GFXPT_TRIANGLELIST,
		0,		// start vertex
		vertex_count,
		dyn_ib_access.IndexBufferOffset,
		polygon_count));

	DX8_RECORD_RENDER(polygon_count,vertex_count,render_state.shader);
}

// ----------------------------------------------------------------------------
//
//
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Draw(
	unsigned primitive_type,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	if (DrawPolygonLowBoundLimit && DrawPolygonLowBoundLimit>=polygon_count) return;

	DX8_THREAD_ASSERT();
	SNAPSHOT_SAY(("DX8 - draw"));

	Apply_Render_State_Changes();

	// Debug feature to disable triangle drawing...
	if (!_Is_Triangle_Draw_Enabled()) return;

#ifdef DEBUG_LOGGING
	if (WW3D::Is_Snapshot_Activated()) {
		unsigned long passes=0;
		SNAPSHOT_SAY(("ValidateDevice:"));
		HRESULT res=D3DDevice->ValidateDevice(&passes);
		switch (res) {
		case GFX_OK:
			SNAPSHOT_SAY(("OK"));
			break;

		case GFXERR_CONFLICTINGTEXTUREFILTER:
			SNAPSHOT_SAY(("GFXERR_CONFLICTINGTEXTUREFILTER"));
			break;
		case GFXERR_CONFLICTINGTEXTUREPALETTE:
			SNAPSHOT_SAY(("GFXERR_CONFLICTINGTEXTUREPALETTE"));
			break;
		case GFXERR_DEVICELOST:
			SNAPSHOT_SAY(("GFXERR_DEVICELOST"));
			break;
		case GFXERR_TOOMANYOPERATIONS:
			SNAPSHOT_SAY(("GFXERR_TOOMANYOPERATIONS"));
			break;
		case GFXERR_UNSUPPORTEDALPHAARG:
			SNAPSHOT_SAY(("GFXERR_UNSUPPORTEDALPHAARG"));
			break;
		case GFXERR_UNSUPPORTEDALPHAOPERATION:
			SNAPSHOT_SAY(("GFXERR_UNSUPPORTEDALPHAOPERATION"));
			break;
		case GFXERR_UNSUPPORTEDCOLORARG:
			SNAPSHOT_SAY(("GFXERR_UNSUPPORTEDCOLORARG"));
			break;
		case GFXERR_UNSUPPORTEDCOLOROPERATION:
			SNAPSHOT_SAY(("GFXERR_UNSUPPORTEDCOLOROPERATION"));
			break;
		case GFXERR_UNSUPPORTEDFACTORVALUE:
			SNAPSHOT_SAY(("GFXERR_UNSUPPORTEDFACTORVALUE"));
			break;
		case GFXERR_UNSUPPORTEDTEXTUREFILTER:
			SNAPSHOT_SAY(("GFXERR_UNSUPPORTEDTEXTUREFILTER"));
			break;
		case GFXERR_WRONGTEXTUREFORMAT:
			SNAPSHOT_SAY(("GFXERR_WRONGTEXTUREFORMAT"));
			break;
		default:
			SNAPSHOT_SAY(("UNKNOWN Error"));
			break;
		}
	}

	SNAPSHOT_SAY(("DX8 - draw %d polygons (%d vertices)",polygon_count,vertex_count));
#endif

	if (vertex_count<3) {
		min_vertex_index=0;
		switch (render_state.vertex_buffer_types[0]) {
		case BUFFER_TYPE_DX8:
		case BUFFER_TYPE_SORTING:
			vertex_count=render_state.vertex_buffers[0]->Get_Vertex_Count()-render_state.index_base_offset-render_state.vba_offset-min_vertex_index;
			break;
		case BUFFER_TYPE_DYNAMIC_DX8:
		case BUFFER_TYPE_DYNAMIC_SORTING:
			vertex_count=render_state.vba_count;
			break;
		}
	}

	switch (render_state.vertex_buffer_types[0]) {
	case BUFFER_TYPE_DX8:
	case BUFFER_TYPE_DYNAMIC_DX8:
		switch (render_state.index_buffer_type) {
		case BUFFER_TYPE_DX8:
		case BUFFER_TYPE_DYNAMIC_DX8:
			{
/*				if ((start_index+render_state.iba_offset+polygon_count*3) > render_state.index_buffer->Get_Index_Count())
				{	WWASSERT_PRINT(0,"OVERFLOWING INDEX BUFFER");
					///@todo: MUST FIND OUT WHY THIS HAPPENS WITH LOTS OF PARTICLES ON BIG FIGHT!  -MW
					break;
				}*/
				DX8_RECORD_RENDER(polygon_count,vertex_count,render_state.shader);
				DX8_RECORD_DRAW_CALLS();
				DX8CALL(DrawIndexedPrimitive(
					(GFXPRIMITIVETYPE)primitive_type,
					min_vertex_index,
					vertex_count,
					start_index+render_state.iba_offset,
					polygon_count));
			}
			break;
		case BUFFER_TYPE_SORTING:
		case BUFFER_TYPE_DYNAMIC_SORTING:
			WWASSERT_PRINT(0,"VB and IB must of same type (sorting or dx8)");
			break;
		case BUFFER_TYPE_INVALID:
			WWASSERT(0);
			break;
		}
		break;
	case BUFFER_TYPE_SORTING:
	case BUFFER_TYPE_DYNAMIC_SORTING:
		switch (render_state.index_buffer_type) {
		case BUFFER_TYPE_DX8:
		case BUFFER_TYPE_DYNAMIC_DX8:
			WWASSERT_PRINT(0,"VB and IB must of same type (sorting or dx8)");
			break;
		case BUFFER_TYPE_SORTING:
		case BUFFER_TYPE_DYNAMIC_SORTING:
			Draw_Sorting_IB_VB(primitive_type,start_index,polygon_count,min_vertex_index,vertex_count);
			break;
		case BUFFER_TYPE_INVALID:
			WWASSERT(0);
			break;
		}
		break;
	case BUFFER_TYPE_INVALID:
		WWASSERT(0);
		break;
	}
}

// ----------------------------------------------------------------------------
//
//
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Draw_Triangles(
	unsigned buffer_type,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	if (buffer_type==BUFFER_TYPE_SORTING || buffer_type==BUFFER_TYPE_DYNAMIC_SORTING) {
		SortingRendererClass::Insert_Triangles(start_index,polygon_count,min_vertex_index,vertex_count);
	}
	else {
		Draw(GFXPT_TRIANGLELIST,start_index,polygon_count,min_vertex_index,vertex_count);
	}
}

// ----------------------------------------------------------------------------
//
//
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Draw_Triangles(
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	Draw(GFXPT_TRIANGLELIST,start_index,polygon_count,min_vertex_index,vertex_count);
}

// ----------------------------------------------------------------------------
//
//
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Draw_Strip(
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	Draw(GFXPT_TRIANGLESTRIP,start_index,polygon_count,min_vertex_index,vertex_count);
}

// ----------------------------------------------------------------------------
//
//
//
// ----------------------------------------------------------------------------

void DX8Wrapper::Apply_Render_State_Changes()
{
	SNAPSHOT_SAY(("DX8Wrapper::Apply_Render_State_Changes()"));

	if (!render_state_changed) return;
	if (render_state_changed&SHADER_CHANGED) {
		SNAPSHOT_SAY(("DX8 - apply shader"));
		render_state.shader.Apply();
	}

	unsigned mask=TEXTURE0_CHANGED;
	int i=0;
	for (;i<CurrentCaps->Get_Max_Textures_Per_Pass();++i,mask<<=1)
	{
		if (render_state_changed&mask)
		{
			SNAPSHOT_SAY(("DX8 - apply texture %d (%s)",i,render_state.Textures[i] ? render_state.Textures[i]->Get_Full_Path().str() : "null"));

			if (render_state.Textures[i])
			{
				render_state.Textures[i]->Apply(i);
			}
			else
			{
				TextureBaseClass::Apply_Null(i);
			}
		}
	}

	if (render_state_changed&MATERIAL_CHANGED)
	{
		SNAPSHOT_SAY(("DX8 - apply material"));
		VertexMaterialClass* material=const_cast<VertexMaterialClass*>(render_state.material);
		if (material)
		{
			material->Apply();
		}
		else VertexMaterialClass::Apply_Null();
	}

	if (render_state_changed&LIGHTS_CHANGED)
	{
		unsigned mask=LIGHT0_CHANGED;
		for (unsigned index=0;index<4;++index,mask<<=1) {
			if (render_state_changed&mask) {
				SNAPSHOT_SAY(("DX8 - apply light %d",index));
				if (render_state.LightEnable[index]) {
#if defined(DEBUG_CRASHING) || defined(DEBUG_LOGGING)
					if ( WW3D::Is_Snapshot_Activated() ) {
						GFXLIGHT * light = &(render_state.Lights[index]);
						static const char * _light_types[] = { "Unknown", "Point","Spot", "Directional" };
						WWASSERT((light->Type >= 0) && (light->Type <= 3));

						SNAPSHOT_SAY((" type = %s amb = %4.2f,%4.2f,%4.2f  diff = %4.2f,%4.2f,%4.2f spec = %4.2f, %4.2f, %4.2f",
							_light_types[light->Type],
							light->Ambient.r,light->Ambient.g,light->Ambient.b,
							light->Diffuse.r,light->Diffuse.g,light->Diffuse.b,
							light->Specular.r,light->Specular.g,light->Specular.b ));
						SNAPSHOT_SAY((" pos = %f, %f, %f  dir = %f, %f, %f",
							light->Position.x, light->Position.y, light->Position.z,
							light->Direction.x, light->Direction.y, light->Direction.z ));
					}
#endif

					Set_DX8_Light(index,&render_state.Lights[index]);
				}
				else {
					Set_DX8_Light(index,nullptr);
					SNAPSHOT_SAY((" clearing light to null"));
				}
			}
		}
	}

	if (render_state_changed&WORLD_CHANGED) {
		SNAPSHOT_SAY(("DX8 - apply world matrix"));
		_Set_DX8_Transform(GFXTS_WORLD,render_state.world);
	}
	if (render_state_changed&VIEW_CHANGED) {
		SNAPSHOT_SAY(("DX8 - apply view matrix"));
		_Set_DX8_Transform(GFXTS_VIEW,render_state.view);
	}
	if (render_state_changed&VERTEX_BUFFER_CHANGED) {
		SNAPSHOT_SAY(("DX8 - apply vb change"));
		for (i=0;i<MAX_VERTEX_STREAMS;++i) {
			if (render_state.vertex_buffers[i]) {
				switch (render_state.vertex_buffer_types[i]) {
					//->Type()) {
				case BUFFER_TYPE_DX8:
				case BUFFER_TYPE_DYNAMIC_DX8:
					DX8CALL(SetStreamSource(
						i,
						static_cast<DX8VertexBufferClass*>(render_state.vertex_buffers[i])->Get_DX8_Vertex_Buffer(),
						render_state.vertex_buffers[i]->FVF_Info().Get_FVF_Size()));
					DX8_RECORD_VERTEX_BUFFER_CHANGE();
					{
						// If the VB format is FVF, set the FVF as a vertex shader
						unsigned fvf=render_state.vertex_buffers[i]->FVF_Info().Get_FVF();
						if (fvf!=0) {
							Set_Vertex_Shader(fvf);
						}
					}
					break;
				case BUFFER_TYPE_SORTING:
				case BUFFER_TYPE_DYNAMIC_SORTING:
					break;
				default:
					WWASSERT(0);
				}
			} else {
				DX8CALL(SetStreamSource(i,nullptr,0));
				DX8_RECORD_VERTEX_BUFFER_CHANGE();
			}
		}
	}
	if (render_state_changed&INDEX_BUFFER_CHANGED) {
		SNAPSHOT_SAY(("DX8 - apply ib change"));
		if (render_state.index_buffer) {
			switch (render_state.index_buffer_type) {
				//->Type()) {
			case BUFFER_TYPE_DX8:
			case BUFFER_TYPE_DYNAMIC_DX8:
				DX8CALL(SetIndices(
					static_cast<DX8IndexBufferClass*>(render_state.index_buffer)->Get_DX8_Index_Buffer(),
					render_state.index_base_offset+render_state.vba_offset));
				DX8_RECORD_INDEX_BUFFER_CHANGE();
				break;
			case BUFFER_TYPE_SORTING:
			case BUFFER_TYPE_DYNAMIC_SORTING:
				break;
			default:
				WWASSERT(0);
			}
		}
		else {
			DX8CALL(SetIndices(
				nullptr,
				0));
			DX8_RECORD_INDEX_BUFFER_CHANGE();
		}
	}

	render_state_changed&=((unsigned)WORLD_IDENTITY|(unsigned)VIEW_IDENTITY);

	SNAPSHOT_SAY(("DX8Wrapper::Apply_Render_State_Changes() - finished"));
}

GfxTexture * DX8Wrapper::_Create_DX8_Texture
(
	unsigned int width,
	unsigned int height,
	WW3DFormat format,
	MipCountType mip_level_count,
	GFXPOOL pool,
	bool rendertarget
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	GfxTexture *texture = nullptr;

	// Paletted textures not supported!
	WWASSERT(format!=GFXFMT_P8);

	// NOTE: If 'format' is not supported as a texture format, this function will find the closest
	// format that is supported and use that instead.

	// Render target may return NOTAVAILABLE, in
	// which case we return null.
	if (rendertarget) {
		unsigned ret=GfxCreateTexture(
			DX8Wrapper::_Get_D3D_Device8(),
			width,
			height,
			mip_level_count,
			GFXUSAGE_RENDERTARGET,
			WW3DFormat_To_D3DFormat(format),
			pool,
			&texture);

		if (ret==GFXERR_NOTAVAILABLE) {
			Non_Fatal_Log_DX8_ErrorCode(ret,__FILE__,__LINE__);
			return nullptr;
		}

		// If ran out of texture ram, try invalidating some textures and mesh cache.
		if (ret==GFXERR_OUTOFVIDEOMEMORY) {
			WWDEBUG_SAY(("Error: Out of memory while creating render target. Trying to release assets..."));
			// Free all textures that haven't been used in the last 5 seconds
			TextureClass::Invalidate_Old_Unused_Textures(5000);

			// Invalidate the mesh cache
			WW3D::_Invalidate_Mesh_Cache();

			ret=GfxCreateTexture(
				DX8Wrapper::_Get_D3D_Device8(),
				width,
				height,
				mip_level_count,
				GFXUSAGE_RENDERTARGET,
				WW3DFormat_To_D3DFormat(format),
				pool,
				&texture);

			if (SUCCEEDED(ret)) {
				WWDEBUG_SAY(("...Render target creation successful."));
			}
			else {
				WWDEBUG_SAY(("...Render target creation failed."));
			}
			if (ret==GFXERR_OUTOFVIDEOMEMORY) {
				Non_Fatal_Log_DX8_ErrorCode(ret,__FILE__,__LINE__);
				return nullptr;
			}
		}

		DX8_ErrorCode(ret);
		// Just return the texture, no reduction
		// allowed for render targets.
		return texture;
	}

	// We should never run out of video memory when allocating a non-rendertarget texture.
	// However, it seems to happen sometimes when there are a lot of textures in memory and so
	// if it happens we'll release assets and try again (anything is better than crashing).
	unsigned ret=GfxCreateTexture(
		DX8Wrapper::_Get_D3D_Device8(),
		width,
		height,
		mip_level_count,
		0,
		WW3DFormat_To_D3DFormat(format),
		pool,
		&texture);

	// If ran out of texture ram, try invalidating some textures and mesh cache.
	if (ret==GFXERR_OUTOFVIDEOMEMORY) {
		WWDEBUG_SAY(("Error: Out of memory while creating texture. Trying to release assets..."));
		// Free all textures that haven't been used in the last 5 seconds
		TextureClass::Invalidate_Old_Unused_Textures(5000);

		// Invalidate the mesh cache
		WW3D::_Invalidate_Mesh_Cache();

		ret=GfxCreateTexture(
			DX8Wrapper::_Get_D3D_Device8(),
			width,
			height,
			mip_level_count,
			0,
			WW3DFormat_To_D3DFormat(format),
			pool,
			&texture);
		if (SUCCEEDED(ret)) {
			WWDEBUG_SAY(("...Texture creation successful."));
		}
		else {
			StringClass format_name(0,true);
			Get_WW3D_Format_Name(format, format_name);
			WWDEBUG_SAY(("...Texture creation failed. (%d x %d, format: %s, mips: %d",width,height,format_name.str(),mip_level_count));
		}

	}
	DX8_ErrorCode(ret);

	return texture;
}

GfxTexture * DX8Wrapper::_Create_DX8_Texture
(
	const char *filename,
	MipCountType mip_level_count
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	GfxTexture *texture = nullptr;

	// NOTE: If the original image format is not supported as a texture format, it will
	// automatically be converted to an appropriate format.
	// NOTE: It is possible to get the size and format of the original image file from this
	// function as well, so if we later want to second-guess D3DX's format conversion decisions
	// we can do so after this function is called..
	unsigned result = GfxCreateTextureFromFileExA(
		_Get_D3D_Device8(),
		filename,
		GFX_DEFAULT,
		GFX_DEFAULT,
		mip_level_count,//create_mipmaps ? 0 : 1,
		0,
		GFXFMT_UNKNOWN,
		GFXPOOL_MANAGED,
		GFX_FILTER_BOX,
		GFX_FILTER_BOX,
		0,
		nullptr,
		nullptr,
		&texture);

	if (result != GFX_OK) {
		return MissingTexture::_Get_Missing_Texture();
	}

	// Make sure texture wasn't paletted!
	GFXSURFACE_DESC desc;
	texture->GetLevelDesc(0,&desc);
	if (desc.Format==GFXFMT_P8) {
		texture->Release();
		return MissingTexture::_Get_Missing_Texture();
	}
	return texture;
}

GfxTexture * DX8Wrapper::_Create_DX8_Texture
(
	GfxSurface *surface,
	MipCountType mip_level_count
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	GfxTexture *texture = nullptr;

	GFXSURFACE_DESC surface_desc;
	::ZeroMemory(&surface_desc, sizeof(GFXSURFACE_DESC));
	surface->GetDesc(&surface_desc);

	// This function will create a texture with a different (but similar) format if the surface is
	// not in a supported texture format.
	WW3DFormat format=D3DFormat_To_WW3DFormat(surface_desc.Format);
	texture = _Create_DX8_Texture(surface_desc.Width, surface_desc.Height, format, mip_level_count);

	// Copy the surface to the texture
	GfxSurface *tex_surface = nullptr;
	texture->GetSurfaceLevel(0, &tex_surface);
	DX8_ErrorCode(GfxLoadSurfaceFromSurface(tex_surface, nullptr, nullptr, surface, nullptr, nullptr, GFX_FILTER_BOX, 0));
	tex_surface->Release();

	// Create mipmaps if needed
	if (mip_level_count!=MIP_LEVELS_1)
	{
		DX8_ErrorCode(GfxFilterTexture(texture, nullptr, 0, GFX_FILTER_BOX));
	}

	return texture;

}

/*!
 * KJM create depth stencil texture
 */
GfxTexture * DX8Wrapper::_Create_DX8_ZTexture
(
	unsigned int width,
	unsigned int height,
	WW3DZFormat zformat,
	MipCountType mip_level_count,
	GFXPOOL pool
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	GfxTexture* texture = nullptr;

	GFXFORMAT zfmt=WW3DZFormat_To_D3DFormat(zformat);

	unsigned ret=DX8Wrapper::_Get_D3D_Device8()->CreateTexture
	(
		width,
		height,
		mip_level_count,
		GFXUSAGE_DEPTHSTENCIL,
		zfmt,
		pool,
		&texture
	);

	if (ret==GFXERR_NOTAVAILABLE)
	{
		Non_Fatal_Log_DX8_ErrorCode(ret,__FILE__,__LINE__);
		return nullptr;
	}

	// If ran out of texture ram, try invalidating some textures and mesh cache.
	if (ret==GFXERR_OUTOFVIDEOMEMORY)
	{
		WWDEBUG_SAY(("Error: Out of memory while creating render target. Trying to release assets..."));
		// Free all textures that haven't been used in the last 5 seconds
		TextureClass::Invalidate_Old_Unused_Textures(5000);

		// Invalidate the mesh cache
		WW3D::_Invalidate_Mesh_Cache();

		ret=DX8Wrapper::_Get_D3D_Device8()->CreateTexture
		(
			width,
			height,
			mip_level_count,
			GFXUSAGE_DEPTHSTENCIL,
			zfmt,
			pool,
			&texture
		);

		if (SUCCEEDED(ret))
		{
			WWDEBUG_SAY(("...Render target creation successful."));
		}
		else
		{
			WWDEBUG_SAY(("...Render target creation failed."));
		}
		if (ret==GFXERR_OUTOFVIDEOMEMORY)
		{
			Non_Fatal_Log_DX8_ErrorCode(ret,__FILE__,__LINE__);
			return nullptr;
		}
	}

	DX8_ErrorCode(ret);

	texture->AddRef(); // don't release this texture

	// Just return the texture, no reduction
	// allowed for render targets.

	return texture;
}

/*!
 * KJM create cube map texture
 */
GfxCubeTexture* DX8Wrapper::_Create_DX8_Cube_Texture
(
	unsigned int width,
	unsigned int height,
	WW3DFormat format,
	MipCountType mip_level_count,
	GFXPOOL pool,
	bool rendertarget
)
{
	WWASSERT(width==height);
	DX8_THREAD_ASSERT();
	DX8_Assert();
	GfxCubeTexture* texture=nullptr;

	// Paletted textures not supported!
	WWASSERT(format!=GFXFMT_P8);

	// NOTE: If 'format' is not supported as a texture format, this function will find the closest
	// format that is supported and use that instead.

	// Render target may return NOTAVAILABLE, in
	// which case we return null.
	if (rendertarget)
	{
		unsigned ret=GfxCreateCubeTexture
		(
			DX8Wrapper::_Get_D3D_Device8(),
			width,
			mip_level_count,
			GFXUSAGE_RENDERTARGET,
			WW3DFormat_To_D3DFormat(format),
			pool,
			&texture
		);

		if (ret==GFXERR_NOTAVAILABLE)
		{
			Non_Fatal_Log_DX8_ErrorCode(ret,__FILE__,__LINE__);
			return nullptr;
		}

		// If ran out of texture ram, try invalidating some textures and mesh cache.
		if (ret==GFXERR_OUTOFVIDEOMEMORY)
		{
			WWDEBUG_SAY(("Error: Out of memory while creating render target. Trying to release assets..."));
			// Free all textures that haven't been used in the last 5 seconds
			TextureClass::Invalidate_Old_Unused_Textures(5000);

			// Invalidate the mesh cache
			WW3D::_Invalidate_Mesh_Cache();

			ret=GfxCreateCubeTexture
			(
				DX8Wrapper::_Get_D3D_Device8(),
				width,
				mip_level_count,
				GFXUSAGE_RENDERTARGET,
				WW3DFormat_To_D3DFormat(format),
				pool,
				&texture
			);

			if (SUCCEEDED(ret))
			{
				WWDEBUG_SAY(("...Render target creation successful."));
			}
			else
			{
				WWDEBUG_SAY(("...Render target creation failed."));
			}
			if (ret==GFXERR_OUTOFVIDEOMEMORY)
			{
				Non_Fatal_Log_DX8_ErrorCode(ret,__FILE__,__LINE__);
				return nullptr;
			}
		}

		DX8_ErrorCode(ret);
		// Just return the texture, no reduction
		// allowed for render targets.
		return texture;
	}

	// We should never run out of video memory when allocating a non-rendertarget texture.
	// However, it seems to happen sometimes when there are a lot of textures in memory and so
	// if it happens we'll release assets and try again (anything is better than crashing).
	unsigned ret=GfxCreateCubeTexture
	(
		DX8Wrapper::_Get_D3D_Device8(),
		width,
		mip_level_count,
		0,
		WW3DFormat_To_D3DFormat(format),
		pool,
		&texture
	);

	// If ran out of texture ram, try invalidating some textures and mesh cache.
	if (ret==GFXERR_OUTOFVIDEOMEMORY)
	{
		WWDEBUG_SAY(("Error: Out of memory while creating texture. Trying to release assets..."));
		// Free all textures that haven't been used in the last 5 seconds
		TextureClass::Invalidate_Old_Unused_Textures(5000);

		// Invalidate the mesh cache
		WW3D::_Invalidate_Mesh_Cache();

		ret=GfxCreateCubeTexture
		(
			DX8Wrapper::_Get_D3D_Device8(),
			width,
			mip_level_count,
			0,
			WW3DFormat_To_D3DFormat(format),
			pool,
			&texture
		);
		if (SUCCEEDED(ret))
		{
			WWDEBUG_SAY(("...Texture creation successful."));
		}
		else
		{
			StringClass format_name(0,true);
			Get_WW3D_Format_Name(format, format_name);
			WWDEBUG_SAY(("...Texture creation failed. (%d x %d, format: %s, mips: %d",width,height,format_name.str(),mip_level_count));
		}

	}
	DX8_ErrorCode(ret);

	return texture;
}

/*!
 * KJM create volume texture
 */
GfxVolumeTexture* DX8Wrapper::_Create_DX8_Volume_Texture
(
	unsigned int width,
	unsigned int height,
	unsigned int depth,
	WW3DFormat format,
	MipCountType mip_level_count,
	GFXPOOL pool
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	GfxVolumeTexture* texture=nullptr;

	// Paletted textures not supported!
	WWASSERT(format!=GFXFMT_P8);

	// NOTE: If 'format' is not supported as a texture format, this function will find the closest
	// format that is supported and use that instead.


	// We should never run out of video memory when allocating a non-rendertarget texture.
	// However, it seems to happen sometimes when there are a lot of textures in memory and so
	// if it happens we'll release assets and try again (anything is better than crashing).
	unsigned ret=GfxCreateVolumeTexture
	(
		DX8Wrapper::_Get_D3D_Device8(),
		width,
		height,
		depth,
		mip_level_count,
		0,
		WW3DFormat_To_D3DFormat(format),
		pool,
		&texture
	);

	// If ran out of texture ram, try invalidating some textures and mesh cache.
	if (ret==GFXERR_OUTOFVIDEOMEMORY)
	{
		WWDEBUG_SAY(("Error: Out of memory while creating texture. Trying to release assets..."));
		// Free all textures that haven't been used in the last 5 seconds
		TextureClass::Invalidate_Old_Unused_Textures(5000);

		// Invalidate the mesh cache
		WW3D::_Invalidate_Mesh_Cache();

		ret=GfxCreateVolumeTexture
		(
			DX8Wrapper::_Get_D3D_Device8(),
			width,
			height,
			depth,
			mip_level_count,
			0,
			WW3DFormat_To_D3DFormat(format),
			pool,
			&texture
		);
		if (SUCCEEDED(ret))
		{
			WWDEBUG_SAY(("...Texture creation successful."));
		}
		else
		{
			StringClass format_name(0,true);
			Get_WW3D_Format_Name(format, format_name);
			WWDEBUG_SAY(("...Texture creation failed. (%d x %d, format: %s, mips: %d",width,height,format_name.str(),mip_level_count));
		}

	}
	DX8_ErrorCode(ret);

	return texture;
}


GfxSurface * DX8Wrapper::_Create_DX8_Surface(unsigned int width, unsigned int height, WW3DFormat format)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();

	GfxSurface *surface = nullptr;

	// Paletted surfaces not supported!
	WWASSERT(format!=GFXFMT_P8);

	DX8CALL(CreateImageSurface(width, height, WW3DFormat_To_D3DFormat(format), &surface));

	return surface;
}

GfxSurface * DX8Wrapper::_Create_DX8_Surface(const char *filename_)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();

	// Note: Since there is no "GfxCreateSurfaceFromFile" and no "GetSurfaceInfoFromFile" (the
	// latter is supposed to be added to D3DX in a future version), we create a texture from the
	// file (w/o mipmaps), check that its surface is equal to the original file data (which it
	// will not be if the file is not in a texture-supported format or size). If so, copy its
	// surface (we might be able to just get its surface and add a ref to it but I'm not sure so
	// I'm not going to risk it) and release the texture. If not, create a surface according to
	// the file data and use GfxLoadSurfaceFromFile. This is a horrible hack, but it saves us
	// having to write file loaders. Will fix this when D3DX provides us with the right functions.
	// Create a surface the size of the file image data
	GfxSurface *surface = nullptr;

	{

		file_auto_ptr myfile(_TheFileFactory,filename_);
		// If file not found, create a surface with missing texture in it

		if (!myfile->Is_Available()) {
			// If file not found, try the dds format
			// else create a surface with missing texture in it
			char compressed_name[200];
			strlcpy(compressed_name,filename_, sizeof(compressed_name));
			char *ext = strstr(compressed_name, ".");
			if ( ext && (strlen(ext)==4) &&
				  ( (ext[1] == 't') || (ext[1] == 'T') ) &&
				  ( (ext[2] == 'g') || (ext[2] == 'G') ) &&
				  ( (ext[3] == 'a') || (ext[3] == 'A') ) ) {
				ext[1]='d';
				ext[2]='d';
				ext[3]='s';
			}
			file_auto_ptr myfile2(_TheFileFactory,compressed_name);
			if (!myfile2->Is_Available())
				return MissingTexture::_Create_Missing_Surface();
		}
	}

	StringClass filename_string(filename_,true);
	surface=TextureLoader::Load_Surface_Immediate(
		filename_string,
		WW3D_FORMAT_UNKNOWN,
		true);
	return surface;
}


/***********************************************************************************************
 * DX8Wrapper::_Update_Texture -- Copies a texture from system memory to video memory          *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   4/26/2001  hy : Created.                                                                  *
 *=============================================================================================*/
void DX8Wrapper::_Update_Texture(TextureClass *system, TextureClass *video)
{
	WWASSERT(system);
	WWASSERT(video);
	WWASSERT(system->Get_Pool()==TextureClass::POOL_SYSTEMMEM);
	WWASSERT(video->Get_Pool()==TextureClass::POOL_DEFAULT);
	DX8CALL(UpdateTexture(system->Peek_D3D_Base_Texture(),video->Peek_D3D_Base_Texture()));
}

void DX8Wrapper::Compute_Caps(WW3DFormat display_format)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	delete CurrentCaps;
	CurrentCaps=new DX8Caps(_Get_D3D8(),D3DDevice,display_format,Get_Current_Adapter_Identifier());
}


void DX8Wrapper::Set_Light(unsigned index, const GFXLIGHT* light)
{
	if (light) {
		render_state.Lights[index]=*light;
		render_state.LightEnable[index]=true;
	}
	else {
		render_state.LightEnable[index]=false;
	}
	render_state_changed|=(LIGHT0_CHANGED<<index);
}

void DX8Wrapper::Set_Light(unsigned index,const LightClass &light)
{
	GFXLIGHT dlight;
	Vector3 temp;
	memset(&dlight,0,sizeof(GFXLIGHT));

	switch (light.Get_Type())
	{
	case LightClass::POINT:
		{
			dlight.Type=GFXLIGHT_POINT;
		}
		break;
	case LightClass::DIRECTIONAL:
		{
			dlight.Type=GFXLIGHT_DIRECTIONAL;
		}
		break;
	case LightClass::SPOT:
		{
			dlight.Type=GFXLIGHT_SPOT;
		}
		break;
	}

	light.Get_Diffuse(&temp);
	temp*=light.Get_Intensity();
	dlight.Diffuse.r=temp.X;
	dlight.Diffuse.g=temp.Y;
	dlight.Diffuse.b=temp.Z;
	dlight.Diffuse.a=1.0f;

	light.Get_Specular(&temp);
	temp*=light.Get_Intensity();
	dlight.Specular.r=temp.X;
	dlight.Specular.g=temp.Y;
	dlight.Specular.b=temp.Z;
	dlight.Specular.a=1.0f;

	light.Get_Ambient(&temp);
	temp*=light.Get_Intensity();
	dlight.Ambient.r=temp.X;
	dlight.Ambient.g=temp.Y;
	dlight.Ambient.b=temp.Z;
	dlight.Ambient.a=1.0f;

	temp=light.Get_Position();
	dlight.Position=*(GFXVECTOR*) &temp;

	light.Get_Spot_Direction(temp);
	dlight.Direction=*(GFXVECTOR*) &temp;

	dlight.Range=light.Get_Attenuation_Range();
	dlight.Falloff=light.Get_Spot_Exponent();
	dlight.Theta=light.Get_Spot_Angle();
	dlight.Phi=light.Get_Spot_Angle();

	// Inverse linear light 1/(1+D)
	double a,b;
	light.Get_Far_Attenuation_Range(a,b);
	dlight.Attenuation0=1.0f;
	if (fabs(a-b)<1e-5)
		// if the attenuation range is too small assume uniform with cutoff
		dlight.Attenuation1=0.0f;
	else
		// this will cause the light to drop to half intensity at the first far attenuation
		dlight.Attenuation1=(float) 1.0/a;
	dlight.Attenuation2=0.0f;

	Set_Light(index,&dlight);
}

//**********************************************************************************************
//! Set the light environment. This is a lighting model which used up to four
//! directional lights to produce the lighting.
/*! 5/27/02 KJM Added shader light environment support
*/
void DX8Wrapper::Set_Light_Environment(LightEnvironmentClass* light_env)
{
	// Shader light environment support															*
	Light_Environment=light_env;

	if (light_env)
	{
		int light_count = light_env->Get_Light_Count();
		unsigned int color=Convert_Color(light_env->Get_Equivalent_Ambient(),0.0f);
		if (RenderStates[GFXRS_AMBIENT]!=color)
		{
			Set_DX8_Render_State(GFXRS_AMBIENT,color);
//buggy Radeon 9700 driver doesn't apply new ambient unless the material also changes.
#if 1
			render_state_changed|=MATERIAL_CHANGED;
#endif
		}

		GFXLIGHT light;
		int l=0;
		for (;l<light_count;++l) {

			::ZeroMemory(&light, sizeof(GFXLIGHT));

			light.Type=GFXLIGHT_DIRECTIONAL;
			(Vector3&)light.Diffuse=light_env->Get_Light_Diffuse(l);
			Vector3 dir=-light_env->Get_Light_Direction(l);
			light.Direction=(const GFXVECTOR&)(dir);

			// (gth) TODO: put specular into LightEnvironment?  Much work to be done on lights :-)'
			if (l==0) {
				light.Specular.r = light.Specular.g = light.Specular.b = 1.0f;
			}

			if (light_env->isPointLight(l)) {
				light.Type = GFXLIGHT_POINT;
				(Vector3&)light.Diffuse=light_env->getPointDiffuse(l);
				(Vector3&)light.Ambient=light_env->getPointAmbient(l);
				light.Position = (const GFXVECTOR&)light_env->getPointCenter(l);
				light.Range = light_env->getPointOrad(l);

				// Inverse linear light 1/(1+D)
				double a,b;
				b = light_env->getPointOrad(l);
				a = light_env->getPointIrad(l);

//(gth) CNC3 Generals code for the attenuation factors is causing the lights to over-brighten
//I'm changing the Attenuation0 parameter to 1.0 to avoid this problem.
#if 0
				light.Attenuation0=0.01f;
#else
				light.Attenuation0=1.0f;
#endif
				if (fabs(a-b)<1e-5)
					// if the attenuation range is too small assume uniform with cutoff
					light.Attenuation1=0.0f;
				else
					// this will cause the light to drop to half intensity at the first far attenuation
					light.Attenuation1=(float) 0.1/a;

				light.Attenuation2=8.0f/(b*b);
			}

			Set_Light(l,&light);
		}

		for (;l<4;++l) {
			Set_Light(l,nullptr);
		}
	}
/*	else {
		for (int l=0;l<4;++l) {
			Set_Light(l,nullptr);
		}
	}
*/
}

GfxSurface * DX8Wrapper::_Get_DX8_Front_Buffer()
{
	DX8_THREAD_ASSERT();
	GFXDISPLAYMODE mode;

	DX8CALL(GetDisplayMode(&mode));

	GfxSurface * fb=nullptr;

	DX8CALL(CreateImageSurface(mode.Width,mode.Height,GFXFMT_A8R8G8B8,&fb));

	DX8CALL(GetFrontBuffer(fb));
	return fb;
}

SurfaceClass * DX8Wrapper::_Get_DX8_Back_Buffer(unsigned int num)
{
	DX8_THREAD_ASSERT();

	GfxSurface * bb;
	SurfaceClass *surf=nullptr;
	DX8CALL(GetBackBuffer(num,GFXBACKBUFFER_TYPE_MONO,&bb));
	if (bb)
	{
		surf=NEW_REF(SurfaceClass,(bb));
		bb->Release();
	}

	return surf;
}


TextureClass *
DX8Wrapper::Create_Render_Target (int width, int height, WW3DFormat format)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	DX8_RECORD_DX8_CALLS();

	// Use the current display format if format isn't specified
	if (format==WW3D_FORMAT_UNKNOWN) {
		GFXDISPLAYMODE mode;
		DX8CALL(GetDisplayMode(&mode));
		format=D3DFormat_To_WW3DFormat(mode.Format);
	}

	// If render target format isn't supported return null
	if (!Get_Current_Caps()->Support_Render_To_Texture_Format(format)) {
		WWDEBUG_SAY(("DX8Wrapper - Render target format is not supported"));
		return nullptr;
	}

	//
	//	Note: We're going to force the width and height to be powers of two and equal
	//
	const GFXCAPS& dx8caps=Get_Current_Caps()->Get_DX8_Caps();
	float poweroftwosize = width;
	if (height > 0 && height < width) {
		poweroftwosize = height;
	}
	poweroftwosize = ::Find_POT (poweroftwosize);

	if (poweroftwosize>dx8caps.MaxTextureWidth) {
		poweroftwosize=dx8caps.MaxTextureWidth;
	}
	if (poweroftwosize>dx8caps.MaxTextureHeight) {
		poweroftwosize=dx8caps.MaxTextureHeight;
	}

	width = height = poweroftwosize;

	//
	//	Attempt to create the render target
	//
	TextureClass * tex = NEW_REF(TextureClass,(width,height,format,MIP_LEVELS_1,TextureClass::POOL_DEFAULT,true));

	// 3dfx drivers are lying in the CheckDeviceFormat call and claiming
	// that they support render targets!
	if (tex->Peek_D3D_Base_Texture() == nullptr)
	{
		WWDEBUG_SAY(("DX8Wrapper - Render target creation failed!"));
		REF_PTR_RELEASE(tex);
	}

	return tex;
}

//**********************************************************************************************
//! Create render target with associated depth stencil buffer
/*! KJM
*/
void DX8Wrapper::Create_Render_Target
(
	int width,
	int height,
	WW3DFormat format,
	WW3DZFormat zformat,
	TextureClass** target,
	ZTextureClass** depth_buffer
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();
	DX8_RECORD_DX8_CALLS();

	// Use the current display format if format isn't specified
	if (format==WW3D_FORMAT_UNKNOWN)
	{
		*target=nullptr;
		*depth_buffer=nullptr;
		return;
/*		GFXDISPLAYMODE mode;
		DX8CALL(GetDisplayMode(&mode));
		format=D3DFormat_To_WW3DFormat(mode.Format);*/
	}

	// If render target format isn't supported return null
	if (!Get_Current_Caps()->Support_Render_To_Texture_Format(format) ||
		 !Get_Current_Caps()->Support_Depth_Stencil_Format(zformat))
	{
		WWDEBUG_SAY(("DX8Wrapper - Render target with depth format is not supported"));
		return;
	}

	//	Note: We're going to force the width and height to be powers of two and equal
	const GFXCAPS& dx8caps=Get_Current_Caps()->Get_DX8_Caps();
	float poweroftwosize = width;
	if (height > 0 && height < width)
	{
		poweroftwosize = height;
	}
	poweroftwosize = ::Find_POT (poweroftwosize);

	if (poweroftwosize>dx8caps.MaxTextureWidth)
	{
		poweroftwosize=dx8caps.MaxTextureWidth;
	}

	if (poweroftwosize>dx8caps.MaxTextureHeight)
	{
		poweroftwosize=dx8caps.MaxTextureHeight;
	}

	width = height = poweroftwosize;

	//	Attempt to create the render target
	TextureClass* tex=NEW_REF(TextureClass,(width,height,format,MIP_LEVELS_1,TextureClass::POOL_DEFAULT,true));

	// 3dfx drivers are lying in the CheckDeviceFormat call and claiming
	// that they support render targets!
	if (tex->Peek_D3D_Base_Texture() == nullptr)
	{
		WWDEBUG_SAY(("DX8Wrapper - Render target creation failed!"));
		REF_PTR_RELEASE(tex);
	}

	*target=tex;

	// attempt to create the depth stencil buffer
	*depth_buffer=NEW_REF
	(
		ZTextureClass,
		(
			width,
			height,
			zformat,
			MIP_LEVELS_1,
			TextureClass::POOL_DEFAULT
		)
	);
}

/*!
 * Set render target
 * KM Added optional custom z target
 */
void DX8Wrapper::Set_Render_Target_With_Z
(
	TextureClass* texture,
	ZTextureClass* ztexture
)
{
	WWASSERT(texture!=nullptr);
	GfxSurface * d3d_surf = texture->Get_D3D_Surface_Level();
	WWASSERT(d3d_surf != nullptr);

	GfxSurface* d3d_zbuf=nullptr;
	if (ztexture!=nullptr)
	{

		d3d_zbuf=ztexture->Get_D3D_Surface_Level();
		WWASSERT(d3d_zbuf!=nullptr);
		Set_Render_Target(d3d_surf,d3d_zbuf);
		d3d_zbuf->Release();
	}
	else
	{
		Set_Render_Target(d3d_surf,true);
	}
	d3d_surf->Release();

	IsRenderToTexture = true;
}

void
DX8Wrapper::Set_Render_Target(GfxSwapChain *swap_chain)
{
	DX8_THREAD_ASSERT();
	WWASSERT (swap_chain != nullptr);

	//
	//	Get the back buffer for the swap chain
	//
	GfxSurface* render_target = nullptr;
	swap_chain->GetBackBuffer (0, GFXBACKBUFFER_TYPE_MONO, &render_target);

	//
	//	Set this back buffer as the render target
	//
	Set_Render_Target (render_target, true);

	//
	//	Release our hold on the back buffer
	//
	if (render_target != nullptr) {
		render_target->Release ();
		render_target = nullptr;
	}

	IsRenderToTexture = false;
}

void
DX8Wrapper::Set_Render_Target(GfxSurface *render_target, bool use_default_depth_buffer)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();

	//
	//	Should we restore the default render target set a new one?
	//
	if (render_target == nullptr || render_target == DefaultRenderTarget)
	{
		// If there is currently a custom render target, default must NOT be null.
		if (CurrentRenderTarget)
		{
			WWASSERT(DefaultRenderTarget!=nullptr);
		}

		//
		//	Restore the default render target
		//
		if (DefaultRenderTarget != nullptr)
		{
			DX8CALL(SetRenderTarget (DefaultRenderTarget, DefaultDepthBuffer));
			DefaultRenderTarget->Release ();
			DefaultRenderTarget = nullptr;
			if (DefaultDepthBuffer)
			{
				DefaultDepthBuffer->Release ();
				DefaultDepthBuffer = nullptr;
			}
		}

		//
		//	Release our hold on the "current" render target
		//
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->Release ();
			CurrentRenderTarget = nullptr;
		}

		if (CurrentDepthBuffer!=nullptr)
		{
			CurrentDepthBuffer->Release();
			CurrentDepthBuffer=nullptr;
		}

	}
	else if (render_target != CurrentRenderTarget)
	{
		WWASSERT(DefaultRenderTarget==nullptr);

		//
		//	We'll need the depth buffer later...
		//
		if (DefaultDepthBuffer == nullptr)
		{
//		GfxSurface *depth_buffer = nullptr;
			DX8CALL(GetDepthStencilSurface (&DefaultDepthBuffer));
		}

		//
		//	Get a pointer to the default render target (if necessary)
		//
		if (DefaultRenderTarget == nullptr)
		{
			DX8CALL(GetRenderTarget (&DefaultRenderTarget));
		}

		//
		//	Release our hold on the old "current" render target
		//
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->Release ();
			CurrentRenderTarget = nullptr;
		}

		if (CurrentDepthBuffer!=nullptr)
		{
			CurrentDepthBuffer->Release();
			CurrentDepthBuffer=nullptr;
		}

		//
		//	Keep a copy of the current render target (for housekeeping)
		//
		CurrentRenderTarget = render_target;
		WWASSERT (CurrentRenderTarget != nullptr);
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->AddRef ();

			//
			//	Switch render targets
			//
			if (use_default_depth_buffer)
			{
				DX8CALL(SetRenderTarget (CurrentRenderTarget, DefaultDepthBuffer));
			}
			else
			{
				DX8CALL(SetRenderTarget (CurrentRenderTarget, nullptr));
			}
		}
	}

	//
	//	Free our hold on the depth buffer
	//
//	if (depth_buffer != nullptr) {
//		depth_buffer->Release ();
//		depth_buffer = nullptr;
//	}

	IsRenderToTexture = false;
}


//**********************************************************************************************
//! Set render target with depth stencil buffer
/*! KJM
*/
void DX8Wrapper::Set_Render_Target
(
	GfxSurface* render_target,
	GfxSurface* depth_buffer
)
{
	DX8_THREAD_ASSERT();
	DX8_Assert();

	//
	//	Should we restore the default render target set a new one?
	//
	if (render_target == nullptr || render_target == DefaultRenderTarget)
	{
		// If there is currently a custom render target, default must NOT be null.
		if (CurrentRenderTarget)
		{
			WWASSERT(DefaultRenderTarget!=nullptr);
		}

		//
		//	Restore the default render target
		//
		if (DefaultRenderTarget != nullptr)
		{
			DX8CALL(SetRenderTarget (DefaultRenderTarget, DefaultDepthBuffer));
			DefaultRenderTarget->Release ();
			DefaultRenderTarget = nullptr;
			if (DefaultDepthBuffer)
			{
				DefaultDepthBuffer->Release ();
				DefaultDepthBuffer = nullptr;
			}
		}

		//
		//	Release our hold on the "current" render target
		//
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->Release ();
			CurrentRenderTarget = nullptr;
		}

		if (CurrentDepthBuffer!=nullptr)
		{
			CurrentDepthBuffer->Release();
			CurrentDepthBuffer=nullptr;
		}
	}
	else if (render_target != CurrentRenderTarget)
	{
		WWASSERT(DefaultRenderTarget==nullptr);

		//
		//	We'll need the depth buffer later...
		//
		if (DefaultDepthBuffer == nullptr)
		{
//		GfxSurface *depth_buffer = nullptr;
			DX8CALL(GetDepthStencilSurface (&DefaultDepthBuffer));
		}

		//
		//	Get a pointer to the default render target (if necessary)
		//
		if (DefaultRenderTarget == nullptr)
		{
			DX8CALL(GetRenderTarget (&DefaultRenderTarget));
		}

		//
		//	Release our hold on the old "current" render target
		//
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->Release ();
			CurrentRenderTarget = nullptr;
		}

		if (CurrentDepthBuffer!=nullptr)
		{
			CurrentDepthBuffer->Release();
			CurrentDepthBuffer=nullptr;
		}

		//
		//	Keep a copy of the current render target (for housekeeping)
		//
		CurrentRenderTarget = render_target;
		CurrentDepthBuffer = depth_buffer;
		WWASSERT (CurrentRenderTarget != nullptr);
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->AddRef ();
			CurrentDepthBuffer->AddRef();

			//
			//	Switch render targets
			//
			DX8CALL(SetRenderTarget (CurrentRenderTarget, CurrentDepthBuffer));
		}
	}

	IsRenderToTexture=true;
}


GfxSwapChain *
DX8Wrapper::Create_Additional_Swap_Chain (HWND render_window)
{
	DX8_Assert();

	//
	//	Configure the presentation parameters for a windowed render target
	//
	GFXPRESENT_PARAMETERS params				= { 0 };
	params.BackBufferFormat						= _PresentParameters.BackBufferFormat;
	params.BackBufferCount						= 1;
	params.MultiSampleType						= GFXMULTISAMPLE_NONE;
	params.SwapEffect								= GFXSWAPEFFECT_COPY_VSYNC;
	params.hDeviceWindow							= render_window;
	params.Windowed								= TRUE;
	params.EnableAutoDepthStencil				= TRUE;
	params.AutoDepthStencilFormat				= _PresentParameters.AutoDepthStencilFormat;
	params.Flags									= 0;
	params.FullScreen_RefreshRateInHz		= GFXPRESENT_RATE_DEFAULT;
	params.FullScreen_PresentationInterval	= GFXPRESENT_INTERVAL_DEFAULT;

	//
	//	Create the swap chain
	//
	GfxSwapChain *swap_chain = nullptr;
	DX8CALL(CreateAdditionalSwapChain(&params, &swap_chain));
	return swap_chain;
}

void DX8Wrapper::Flush_DX8_Resource_Manager(unsigned int bytes)
{
	DX8_Assert();
	DX8CALL(ResourceManagerDiscardBytes(bytes));
}

unsigned int DX8Wrapper::Get_Free_Texture_RAM()
{
	DX8_Assert();
	DX8_RECORD_DX8_CALLS();
	return DX8Wrapper::_Get_D3D_Device8()->GetAvailableTextureMem();
}

// Converts a linear gamma ramp to one that is controlled by:
// Gamma - controls the curvature of the middle of the curve
// Bright - controls the minimum value of the curve
// Contrast - controls the difference between the maximum and the minimum of the curve
void DX8Wrapper::Set_Gamma(float gamma,float bright,float contrast,bool calibrate,bool uselimit)
{
	gamma=Bound(gamma,0.6f,6.0f);
	bright=Bound(bright,-0.5f,0.5f);
	contrast=Bound(contrast,0.5f,2.0f);
	float oo_gamma=1.0f/gamma;

	DX8_Assert();
	DX8_RECORD_DX8_CALLS();

	DWORD flag=(calibrate?GFXSGR_CALIBRATE:GFXSGR_NO_CALIBRATION);

	GFXGAMMARAMP ramp;
	float			 limit;

	// IML: I'm not really sure what the intent of the 'limit' variable is. It does not produce useful results for my purposes.
	if (uselimit) {
		limit=(contrast-1)/2*contrast;
	} else {
		limit = 0.0f;
	}

	// HY - arrived at this equation after much trial and error.
	for (int i=0; i<256; i++) {
		float in,out;
		in=i/256.0f;
		float x=in-limit;
		x=Bound(x,0.0f,1.0f);
		x=powf(x,oo_gamma);
		out=contrast*x+bright;
		out=Bound(out,0.0f,1.0f);
		ramp.red[i]=(WORD) (out*65535);
		ramp.green[i]=(WORD) (out*65535);
		ramp.blue[i]=(WORD) (out*65535);
	}

	if (Get_Current_Caps()->Support_Gamma())	{
		DX8Wrapper::_Get_D3D_Device8()->SetGammaRamp(flag,&ramp);
	} else {
		HWND hwnd = GetDesktopWindow();
		HDC hdc = GetDC(hwnd);
		if (hdc)
		{
			SetDeviceGammaRamp (hdc, &ramp);
			ReleaseDC (hwnd, hdc);
		}
	}
}

namespace wrapper
{
void D3DMatrixIdentity(GFXMATRIX* dxm)
{
	memset(dxm, 0, sizeof(*dxm));
	dxm->_11 = 1.0f;
	dxm->_22 = 1.0f;
	dxm->_33 = 1.0f;
	dxm->_44 = 1.0f;
}
} // namespace wrapper

void DX8Wrapper::Set_World_Identity()
{
	if (render_state_changed&(unsigned)WORLD_IDENTITY)
		return;
	wrapper::D3DMatrixIdentity(&render_state.world);
	render_state_changed|=(unsigned)WORLD_CHANGED|(unsigned)WORLD_IDENTITY;
}

void DX8Wrapper::Set_View_Identity()
{
	if (render_state_changed&(unsigned)VIEW_IDENTITY)
		return;
	wrapper::D3DMatrixIdentity(&render_state.view);
	render_state_changed|=(unsigned)VIEW_CHANGED|(unsigned)VIEW_IDENTITY;
}

//**********************************************************************************************
//! Resets render device to default state
/*!
*/
void DX8Wrapper::Apply_Default_State()
{
	SNAPSHOT_SAY(("DX8Wrapper::Apply_Default_State()"));

	// only set states used in game
	Set_DX8_Render_State(GFXRS_ZENABLE, TRUE);
//	Set_DX8_Render_State(GFXRS_FILLMODE, GFXFILL_SOLID);
	Set_DX8_Render_State(GFXRS_SHADEMODE, GFXSHADE_GOURAUD);
	//Set_DX8_Render_State(GFXRS_LINEPATTERN, 0);
	Set_DX8_Render_State(GFXRS_ZWRITEENABLE, TRUE);
	Set_DX8_Render_State(GFXRS_ALPHATESTENABLE, FALSE);
	//Set_DX8_Render_State(GFXRS_LASTPIXEL, FALSE);
	Set_DX8_Render_State(GFXRS_SRCBLEND, GFXBLEND_ONE);
	Set_DX8_Render_State(GFXRS_DESTBLEND, GFXBLEND_ZERO);
	Set_DX8_Render_State(GFXRS_CULLMODE, GFXCULL_CW);
	Set_DX8_Render_State(GFXRS_ZFUNC, GFXCMP_LESSEQUAL);
	Set_DX8_Render_State(GFXRS_ALPHAREF, 0);
	Set_DX8_Render_State(GFXRS_ALPHAFUNC, GFXCMP_LESSEQUAL);
	Set_DX8_Render_State(GFXRS_DITHERENABLE, FALSE);
	Set_DX8_Render_State(GFXRS_ALPHABLENDENABLE, FALSE);
	Set_DX8_Render_State(GFXRS_FOGENABLE, FALSE);
	Set_DX8_Render_State(GFXRS_SPECULARENABLE, FALSE);
//	Set_DX8_Render_State(GFXRS_ZVISIBLE, FALSE);
//	Set_DX8_Render_State(GFXRS_FOGCOLOR, 0);
//	Set_DX8_Render_State(GFXRS_FOGTABLEMODE, GFXFOG_NONE);
//	Set_DX8_Render_State(GFXRS_FOGSTART, 0);

//	Set_DX8_Render_State(GFXRS_FOGEND, WWMath::Float_As_Int(1.0f));
//	Set_DX8_Render_State(GFXRS_FOGDENSITY, WWMath::Float_As_Int(1.0f));

	//Set_DX8_Render_State(GFXRS_EDGEANTIALIAS, FALSE);
	Set_DX8_Render_State(GFXRS_ZBIAS, 0);
//	Set_DX8_Render_State(GFXRS_RANGEFOGENABLE, FALSE);
	Set_DX8_Render_State(GFXRS_STENCILENABLE, FALSE);
	Set_DX8_Render_State(GFXRS_STENCILFAIL, GFXSTENCILOP_KEEP);
	Set_DX8_Render_State(GFXRS_STENCILZFAIL, GFXSTENCILOP_KEEP);
	Set_DX8_Render_State(GFXRS_STENCILPASS, GFXSTENCILOP_KEEP);
	Set_DX8_Render_State(GFXRS_STENCILFUNC, GFXCMP_ALWAYS);
	Set_DX8_Render_State(GFXRS_STENCILREF, 0);
	Set_DX8_Render_State(GFXRS_STENCILMASK, 0xffffffff);
	Set_DX8_Render_State(GFXRS_STENCILWRITEMASK, 0xffffffff);
	Set_DX8_Render_State(GFXRS_TEXTUREFACTOR, 0);
/*	Set_DX8_Render_State(GFXRS_WRAP0, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP1, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP2, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP3, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP4, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP5, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP6, GFXWRAP_U| GFXWRAP_V);
	Set_DX8_Render_State(GFXRS_WRAP7, GFXWRAP_U| GFXWRAP_V);*/
	Set_DX8_Render_State(GFXRS_CLIPPING, TRUE);
	Set_DX8_Render_State(GFXRS_LIGHTING, FALSE);
	//Set_DX8_Render_State(GFXRS_AMBIENT, 0);
//	Set_DX8_Render_State(GFXRS_FOGVERTEXMODE, GFXFOG_NONE);
	Set_DX8_Render_State(GFXRS_COLORVERTEX, TRUE);
/*	Set_DX8_Render_State(GFXRS_LOCALVIEWER, TRUE);
	Set_DX8_Render_State(GFXRS_NORMALIZENORMALS, FALSE);
	Set_DX8_Render_State(GFXRS_DIFFUSEMATERIALSOURCE, GFXMCS_COLOR1);
	Set_DX8_Render_State(GFXRS_SPECULARMATERIALSOURCE, GFXMCS_COLOR2);
	Set_DX8_Render_State(GFXRS_AMBIENTMATERIALSOURCE, GFXMCS_MATERIAL);
	Set_DX8_Render_State(GFXRS_EMISSIVEMATERIALSOURCE, GFXMCS_MATERIAL);
	Set_DX8_Render_State(GFXRS_VERTEXBLEND, GFXVBF_DISABLE);*/
	//Set_DX8_Render_State(GFXRS_CLIPPLANEENABLE, 0);
	Set_DX8_Render_State(GFXRS_SOFTWAREVERTEXPROCESSING, FALSE);
	//Set_DX8_Render_State(GFXRS_POINTSIZE, 0x3f800000);
	//Set_DX8_Render_State(GFXRS_POINTSIZE_MIN, 0);
	//Set_DX8_Render_State(GFXRS_POINTSPRITEENABLE, FALSE);
	//Set_DX8_Render_State(GFXRS_POINTSCALEENABLE, FALSE);
	//Set_DX8_Render_State(GFXRS_POINTSCALE_A, 0);
	//Set_DX8_Render_State(GFXRS_POINTSCALE_B, 0);
	//Set_DX8_Render_State(GFXRS_POINTSCALE_C, 0);
	//Set_DX8_Render_State(GFXRS_MULTISAMPLEANTIALIAS, TRUE);
	//Set_DX8_Render_State(GFXRS_MULTISAMPLEMASK, 0xffffffff);
	//Set_DX8_Render_State(GFXRS_PATCHEDGESTYLE, GFXPATCHEDGE_DISCRETE);
	//Set_DX8_Render_State(GFXRS_PATCHSEGMENTS, 0x3f800000);
	//Set_DX8_Render_State(GFXRS_DEBUGMONITORTOKEN, GFXDMT_ENABLE);
	//Set_DX8_Render_State(GFXRS_POINTSIZE_MAX, Float_At_Int(64.0f));
	//Set_DX8_Render_State(GFXRS_INDEXEDVERTEXBLENDENABLE, FALSE);
	Set_DX8_Render_State(GFXRS_COLORWRITEENABLE, 0x0000000f);
	//Set_DX8_Render_State(GFXRS_TWEENFACTOR, 0);
	Set_DX8_Render_State(GFXRS_BLENDOP, GFXBLENDOP_ADD);
	//Set_DX8_Render_State(GFXRS_POSITIONORDER, GFXORDER_CUBIC);
	//Set_DX8_Render_State(GFXRS_NORMALORDER, GFXORDER_LINEAR);

	// disable TSS stages
	int i;
	for (i=0; i<CurrentCaps->Get_Max_Textures_Per_Pass(); i++)
	{
		Set_DX8_Texture_Stage_State(i, GFXTSS_COLOROP, GFXTOP_DISABLE);
		Set_DX8_Texture_Stage_State(i, GFXTSS_COLORARG1, GFXTA_TEXTURE);
		Set_DX8_Texture_Stage_State(i, GFXTSS_COLORARG2, GFXTA_DIFFUSE);

		Set_DX8_Texture_Stage_State(i, GFXTSS_ALPHAOP, GFXTOP_DISABLE);
		Set_DX8_Texture_Stage_State(i, GFXTSS_ALPHAARG1, GFXTA_TEXTURE);
		Set_DX8_Texture_Stage_State(i, GFXTSS_ALPHAARG2, GFXTA_DIFFUSE);

		/*Set_DX8_Texture_Stage_State(i, GFXTSS_BUMPENVMAT00, 0);
		Set_DX8_Texture_Stage_State(i, GFXTSS_BUMPENVMAT01, 0);
		Set_DX8_Texture_Stage_State(i, GFXTSS_BUMPENVMAT10, 0);
		Set_DX8_Texture_Stage_State(i, GFXTSS_BUMPENVMAT11, 0);
		Set_DX8_Texture_Stage_State(i, GFXTSS_BUMPENVLSCALE, 0);
		Set_DX8_Texture_Stage_State(i, GFXTSS_BUMPENVLOFFSET, 0);*/

		Set_DX8_Texture_Stage_State(i, GFXTSS_TEXCOORDINDEX, i);


		Set_DX8_Texture_Stage_State(i, GFXTSS_ADDRESSU, GFXTADDRESS_WRAP);
		Set_DX8_Texture_Stage_State(i, GFXTSS_ADDRESSV, GFXTADDRESS_WRAP);
		Set_DX8_Texture_Stage_State(i, GFXTSS_BORDERCOLOR, 0);
//		Set_DX8_Texture_Stage_State(i, GFXTSS_MAGFILTER, GFXTEXF_LINEAR);
//		Set_DX8_Texture_Stage_State(i, GFXTSS_MINFILTER, GFXTEXF_LINEAR);
//		Set_DX8_Texture_Stage_State(i, GFXTSS_MIPFILTER, GFXTEXF_LINEAR);
//		Set_DX8_Texture_Stage_State(i, GFXTSS_MIPMAPLODBIAS, 0);
//		Set_DX8_Texture_Stage_State(i, GFXTSS_MAXMIPLEVEL, 0);
//		Set_DX8_Texture_Stage_State(i, GFXTSS_MAXANISOTROPY, 1);
		//Set_DX8_Texture_Stage_State(i, GFXTSS_ADDRESSW, GFXTADDRESS_WRAP);
		//Set_DX8_Texture_Stage_State(i, GFXTSS_COLORARG0, GFXTA_CURRENT);
		//Set_DX8_Texture_Stage_State(i, GFXTSS_ALPHAARG0, GFXTA_CURRENT);
		//Set_DX8_Texture_Stage_State(i, GFXTSS_RESULTARG, GFXTA_CURRENT);

		Set_DX8_Texture_Stage_State(i, GFXTSS_TEXTURETRANSFORMFLAGS, GFXTTFF_DISABLE);
		Set_Texture(i,nullptr);
	}

//	DX8Wrapper::Set_Material(nullptr);
	VertexMaterialClass::Apply_Null();

	for (unsigned index=0;index<4;++index) {
		SNAPSHOT_SAY(("Clearing light %d to null",index));
		Set_DX8_Light(index,nullptr);
	}

	// set up simple default TSS
	Vector4 vconst[MAX_VERTEX_SHADER_CONSTANTS];
	memset(vconst,0,sizeof(Vector4)*MAX_VERTEX_SHADER_CONSTANTS);
	Set_Vertex_Shader_Constant(0, vconst, MAX_VERTEX_SHADER_CONSTANTS);

	Vector4 pconst[MAX_PIXEL_SHADER_CONSTANTS];
	memset(pconst,0,sizeof(Vector4)*MAX_PIXEL_SHADER_CONSTANTS);
	Set_Pixel_Shader_Constant(0, pconst, MAX_PIXEL_SHADER_CONSTANTS);

	Set_Vertex_Shader(DX8_FVF_XYZNDUV2);
	Set_Pixel_Shader(0);

	ShaderClass::Invalidate();
}

const char* DX8Wrapper::Get_DX8_Render_State_Name(GFXRENDERSTATETYPE state)
{
	switch (state) {
	case GFXRS_ZENABLE                       : return "GFXRS_ZENABLE";
	case GFXRS_FILLMODE                      : return "GFXRS_FILLMODE";
	case GFXRS_SHADEMODE                     : return "GFXRS_SHADEMODE";
	case GFXRS_LINEPATTERN                   : return "GFXRS_LINEPATTERN";
	case GFXRS_ZWRITEENABLE                  : return "GFXRS_ZWRITEENABLE";
	case GFXRS_ALPHATESTENABLE               : return "GFXRS_ALPHATESTENABLE";
	case GFXRS_LASTPIXEL                     : return "GFXRS_LASTPIXEL";
	case GFXRS_SRCBLEND                      : return "GFXRS_SRCBLEND";
	case GFXRS_DESTBLEND                     : return "GFXRS_DESTBLEND";
	case GFXRS_CULLMODE                      : return "GFXRS_CULLMODE";
	case GFXRS_ZFUNC                         : return "GFXRS_ZFUNC";
	case GFXRS_ALPHAREF                      : return "GFXRS_ALPHAREF";
	case GFXRS_ALPHAFUNC                     : return "GFXRS_ALPHAFUNC";
	case GFXRS_DITHERENABLE                  : return "GFXRS_DITHERENABLE";
	case GFXRS_ALPHABLENDENABLE              : return "GFXRS_ALPHABLENDENABLE";
	case GFXRS_FOGENABLE                     : return "GFXRS_FOGENABLE";
	case GFXRS_SPECULARENABLE                : return "GFXRS_SPECULARENABLE";
	case GFXRS_ZVISIBLE                      : return "GFXRS_ZVISIBLE";
	case GFXRS_FOGCOLOR                      : return "GFXRS_FOGCOLOR";
	case GFXRS_FOGTABLEMODE                  : return "GFXRS_FOGTABLEMODE";
	case GFXRS_FOGSTART                      : return "GFXRS_FOGSTART";
	case GFXRS_FOGEND                        : return "GFXRS_FOGEND";
	case GFXRS_FOGDENSITY                    : return "GFXRS_FOGDENSITY";
	case GFXRS_EDGEANTIALIAS                 : return "GFXRS_EDGEANTIALIAS";
	case GFXRS_ZBIAS                         : return "GFXRS_ZBIAS";
	case GFXRS_RANGEFOGENABLE                : return "GFXRS_RANGEFOGENABLE";
	case GFXRS_STENCILENABLE                 : return "GFXRS_STENCILENABLE";
	case GFXRS_STENCILFAIL                   : return "GFXRS_STENCILFAIL";
	case GFXRS_STENCILZFAIL                  : return "GFXRS_STENCILZFAIL";
	case GFXRS_STENCILPASS                   : return "GFXRS_STENCILPASS";
	case GFXRS_STENCILFUNC                   : return "GFXRS_STENCILFUNC";
	case GFXRS_STENCILREF                    : return "GFXRS_STENCILREF";
	case GFXRS_STENCILMASK                   : return "GFXRS_STENCILMASK";
	case GFXRS_STENCILWRITEMASK              : return "GFXRS_STENCILWRITEMASK";
	case GFXRS_TEXTUREFACTOR                 : return "GFXRS_TEXTUREFACTOR";
	case GFXRS_WRAP0                         : return "GFXRS_WRAP0";
	case GFXRS_WRAP1                         : return "GFXRS_WRAP1";
	case GFXRS_WRAP2                         : return "GFXRS_WRAP2";
	case GFXRS_WRAP3                         : return "GFXRS_WRAP3";
	case GFXRS_WRAP4                         : return "GFXRS_WRAP4";
	case GFXRS_WRAP5                         : return "GFXRS_WRAP5";
	case GFXRS_WRAP6                         : return "GFXRS_WRAP6";
	case GFXRS_WRAP7                         : return "GFXRS_WRAP7";
	case GFXRS_CLIPPING                      : return "GFXRS_CLIPPING";
	case GFXRS_LIGHTING                      : return "GFXRS_LIGHTING";
	case GFXRS_AMBIENT                       : return "GFXRS_AMBIENT";
	case GFXRS_FOGVERTEXMODE                 : return "GFXRS_FOGVERTEXMODE";
	case GFXRS_COLORVERTEX                   : return "GFXRS_COLORVERTEX";
	case GFXRS_LOCALVIEWER                   : return "GFXRS_LOCALVIEWER";
	case GFXRS_NORMALIZENORMALS              : return "GFXRS_NORMALIZENORMALS";
	case GFXRS_DIFFUSEMATERIALSOURCE         : return "GFXRS_DIFFUSEMATERIALSOURCE";
	case GFXRS_SPECULARMATERIALSOURCE        : return "GFXRS_SPECULARMATERIALSOURCE";
	case GFXRS_AMBIENTMATERIALSOURCE         : return "GFXRS_AMBIENTMATERIALSOURCE";
	case GFXRS_EMISSIVEMATERIALSOURCE        : return "GFXRS_EMISSIVEMATERIALSOURCE";
	case GFXRS_VERTEXBLEND                   : return "GFXRS_VERTEXBLEND";
	case GFXRS_CLIPPLANEENABLE               : return "GFXRS_CLIPPLANEENABLE";
	case GFXRS_SOFTWAREVERTEXPROCESSING      : return "GFXRS_SOFTWAREVERTEXPROCESSING";
	case GFXRS_POINTSIZE                     : return "GFXRS_POINTSIZE";
	case GFXRS_POINTSIZE_MIN                 : return "GFXRS_POINTSIZE_MIN";
	case GFXRS_POINTSPRITEENABLE             : return "GFXRS_POINTSPRITEENABLE";
	case GFXRS_POINTSCALEENABLE              : return "GFXRS_POINTSCALEENABLE";
	case GFXRS_POINTSCALE_A                  : return "GFXRS_POINTSCALE_A";
	case GFXRS_POINTSCALE_B                  : return "GFXRS_POINTSCALE_B";
	case GFXRS_POINTSCALE_C                  : return "GFXRS_POINTSCALE_C";
	case GFXRS_MULTISAMPLEANTIALIAS          : return "GFXRS_MULTISAMPLEANTIALIAS";
	case GFXRS_MULTISAMPLEMASK               : return "GFXRS_MULTISAMPLEMASK";
	case GFXRS_PATCHEDGESTYLE                : return "GFXRS_PATCHEDGESTYLE";
	case GFXRS_PATCHSEGMENTS                 : return "GFXRS_PATCHSEGMENTS";
	case GFXRS_DEBUGMONITORTOKEN             : return "GFXRS_DEBUGMONITORTOKEN";
	case GFXRS_POINTSIZE_MAX                 : return "GFXRS_POINTSIZE_MAX";
	case GFXRS_INDEXEDVERTEXBLENDENABLE      : return "GFXRS_INDEXEDVERTEXBLENDENABLE";
	case GFXRS_COLORWRITEENABLE              : return "GFXRS_COLORWRITEENABLE";
	case GFXRS_TWEENFACTOR                   : return "GFXRS_TWEENFACTOR";
	case GFXRS_BLENDOP                       : return "GFXRS_BLENDOP";
//	case GFXRS_POSITIONORDER                 : return "GFXRS_POSITIONORDER";
//	case GFXRS_NORMALORDER                   : return "GFXRS_NORMALORDER";
	default											  : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Texture_Stage_State_Name(GFXTEXTURESTAGESTATETYPE state)
{
	switch (state) {
	case GFXTSS_COLOROP                   : return "GFXTSS_COLOROP";
	case GFXTSS_COLORARG1                 : return "GFXTSS_COLORARG1";
	case GFXTSS_COLORARG2                 : return "GFXTSS_COLORARG2";
	case GFXTSS_ALPHAOP                   : return "GFXTSS_ALPHAOP";
	case GFXTSS_ALPHAARG1                 : return "GFXTSS_ALPHAARG1";
	case GFXTSS_ALPHAARG2                 : return "GFXTSS_ALPHAARG2";
	case GFXTSS_BUMPENVMAT00              : return "GFXTSS_BUMPENVMAT00";
	case GFXTSS_BUMPENVMAT01              : return "GFXTSS_BUMPENVMAT01";
	case GFXTSS_BUMPENVMAT10              : return "GFXTSS_BUMPENVMAT10";
	case GFXTSS_BUMPENVMAT11              : return "GFXTSS_BUMPENVMAT11";
	case GFXTSS_TEXCOORDINDEX             : return "GFXTSS_TEXCOORDINDEX";
	case GFXTSS_ADDRESSU                  : return "GFXTSS_ADDRESSU";
	case GFXTSS_ADDRESSV                  : return "GFXTSS_ADDRESSV";
	case GFXTSS_BORDERCOLOR               : return "GFXTSS_BORDERCOLOR";
	case GFXTSS_MAGFILTER                 : return "GFXTSS_MAGFILTER";
	case GFXTSS_MINFILTER                 : return "GFXTSS_MINFILTER";
	case GFXTSS_MIPFILTER                 : return "GFXTSS_MIPFILTER";
	case GFXTSS_MIPMAPLODBIAS             : return "GFXTSS_MIPMAPLODBIAS";
	case GFXTSS_MAXMIPLEVEL               : return "GFXTSS_MAXMIPLEVEL";
	case GFXTSS_MAXANISOTROPY             : return "GFXTSS_MAXANISOTROPY";
	case GFXTSS_BUMPENVLSCALE             : return "GFXTSS_BUMPENVLSCALE";
	case GFXTSS_BUMPENVLOFFSET            : return "GFXTSS_BUMPENVLOFFSET";
	case GFXTSS_TEXTURETRANSFORMFLAGS     : return "GFXTSS_TEXTURETRANSFORMFLAGS";
	case GFXTSS_ADDRESSW                  : return "GFXTSS_ADDRESSW";
	case GFXTSS_COLORARG0                 : return "GFXTSS_COLORARG0";
	case GFXTSS_ALPHAARG0                 : return "GFXTSS_ALPHAARG0";
	case GFXTSS_RESULTARG                 : return "GFXTSS_RESULTARG";
	default										  : return "UNKNOWN";
	}
}

void DX8Wrapper::Get_DX8_Render_State_Value_Name(StringClass& name, GFXRENDERSTATETYPE state, unsigned value)
{
	switch (state) {
	case GFXRS_ZENABLE:
		name=Get_DX8_ZBuffer_Type_Name(value);
		break;

	case GFXRS_FILLMODE:
		name=Get_DX8_Fill_Mode_Name(value);
		break;

	case GFXRS_SHADEMODE:
		name=Get_DX8_Shade_Mode_Name(value);
		break;

	case GFXRS_LINEPATTERN:
	case GFXRS_FOGCOLOR:
	case GFXRS_ALPHAREF:
	case GFXRS_STENCILMASK:
	case GFXRS_STENCILWRITEMASK:
	case GFXRS_TEXTUREFACTOR:
	case GFXRS_AMBIENT:
	case GFXRS_CLIPPLANEENABLE:
	case GFXRS_MULTISAMPLEMASK:
		name.Format("0x%x",value);
		break;

	case GFXRS_ZWRITEENABLE:
	case GFXRS_ALPHATESTENABLE:
	case GFXRS_LASTPIXEL:
	case GFXRS_DITHERENABLE:
	case GFXRS_ALPHABLENDENABLE:
	case GFXRS_FOGENABLE:
	case GFXRS_SPECULARENABLE:
	case GFXRS_STENCILENABLE:
	case GFXRS_RANGEFOGENABLE:
	case GFXRS_EDGEANTIALIAS:
	case GFXRS_CLIPPING:
	case GFXRS_LIGHTING:
	case GFXRS_COLORVERTEX:
	case GFXRS_LOCALVIEWER:
	case GFXRS_NORMALIZENORMALS:
	case GFXRS_SOFTWAREVERTEXPROCESSING:
	case GFXRS_POINTSPRITEENABLE:
	case GFXRS_POINTSCALEENABLE:
	case GFXRS_MULTISAMPLEANTIALIAS:
	case GFXRS_INDEXEDVERTEXBLENDENABLE:
		name=value ? "TRUE" : "FALSE";
		break;

	case GFXRS_SRCBLEND:
	case GFXRS_DESTBLEND:
		name=Get_DX8_Blend_Name(value);
		break;

	case GFXRS_CULLMODE:
		name=Get_DX8_Cull_Mode_Name(value);
		break;

	case GFXRS_ZFUNC:
	case GFXRS_ALPHAFUNC:
	case GFXRS_STENCILFUNC:
		name=Get_DX8_Cmp_Func_Name(value);
		break;

	case GFXRS_ZVISIBLE:
		name="NOTSUPPORTED";
		break;

	case GFXRS_FOGTABLEMODE:
	case GFXRS_FOGVERTEXMODE:
		name=Get_DX8_Fog_Mode_Name(value);
		break;

	case GFXRS_FOGSTART:
	case GFXRS_FOGEND:
	case GFXRS_FOGDENSITY:
	case GFXRS_POINTSIZE:
	case GFXRS_POINTSIZE_MIN:
	case GFXRS_POINTSCALE_A:
	case GFXRS_POINTSCALE_B:
	case GFXRS_POINTSCALE_C:
	case GFXRS_PATCHSEGMENTS:
	case GFXRS_POINTSIZE_MAX:
	case GFXRS_TWEENFACTOR:
		name.Format("%f",*(float*)&value);
		break;

	case GFXRS_ZBIAS:
	case GFXRS_STENCILREF:
		name.Format("%d",value);
		break;

	case GFXRS_STENCILFAIL:
	case GFXRS_STENCILZFAIL:
	case GFXRS_STENCILPASS:
		name=Get_DX8_Stencil_Op_Name(value);
		break;

	case GFXRS_WRAP0:
	case GFXRS_WRAP1:
	case GFXRS_WRAP2:
	case GFXRS_WRAP3:
	case GFXRS_WRAP4:
	case GFXRS_WRAP5:
	case GFXRS_WRAP6:
	case GFXRS_WRAP7:
		name="0";
		if (value&GFXWRAP_U) name+="|GFXWRAP_U";
		if (value&GFXWRAP_V) name+="|GFXWRAP_V";
		if (value&GFXWRAP_W) name+="|GFXWRAP_W";
		break;

	case GFXRS_DIFFUSEMATERIALSOURCE:
	case GFXRS_SPECULARMATERIALSOURCE:
	case GFXRS_AMBIENTMATERIALSOURCE:
	case GFXRS_EMISSIVEMATERIALSOURCE:
		name=Get_DX8_Material_Source_Name(value);
		break;

	case GFXRS_VERTEXBLEND:
		name=Get_DX8_Vertex_Blend_Flag_Name(value);
		break;

	case GFXRS_PATCHEDGESTYLE:
		name=Get_DX8_Patch_Edge_Style_Name(value);
		break;

	case GFXRS_DEBUGMONITORTOKEN:
		name=Get_DX8_Debug_Monitor_Token_Name(value);
		break;

	case GFXRS_COLORWRITEENABLE:
		name="0";
		if (value&GFXCOLORWRITEENABLE_RED) name+="|GFXCOLORWRITEENABLE_RED";
		if (value&GFXCOLORWRITEENABLE_GREEN) name+="|GFXCOLORWRITEENABLE_GREEN";
		if (value&GFXCOLORWRITEENABLE_BLUE) name+="|GFXCOLORWRITEENABLE_BLUE";
		if (value&GFXCOLORWRITEENABLE_ALPHA) name+="|GFXCOLORWRITEENABLE_ALPHA";
		break;
	case GFXRS_BLENDOP:
		name=Get_DX8_Blend_Op_Name(value);
		break;
	default:
		name.Format("UNKNOWN (%d)",value);
		break;
	}
}

void DX8Wrapper::Get_DX8_Texture_Stage_State_Value_Name(StringClass& name, GFXTEXTURESTAGESTATETYPE state, unsigned value)
{
	switch (state) {
	case GFXTSS_COLOROP:
	case GFXTSS_ALPHAOP:
		name=Get_DX8_Texture_Op_Name(value);
		break;

	case GFXTSS_COLORARG0:
	case GFXTSS_COLORARG1:
	case GFXTSS_COLORARG2:
	case GFXTSS_ALPHAARG0:
	case GFXTSS_ALPHAARG1:
	case GFXTSS_ALPHAARG2:
	case GFXTSS_RESULTARG:
		name=Get_DX8_Texture_Arg_Name(value);
		break;

	case GFXTSS_ADDRESSU:
	case GFXTSS_ADDRESSV:
	case GFXTSS_ADDRESSW:
		name=Get_DX8_Texture_Address_Name(value);
		break;

	case GFXTSS_MAGFILTER:
	case GFXTSS_MINFILTER:
	case GFXTSS_MIPFILTER:
		name=Get_DX8_Texture_Filter_Name(value);
		break;

	case GFXTSS_TEXTURETRANSFORMFLAGS:
		name=Get_DX8_Texture_Transform_Flag_Name(value);
		break;

	// Floating point values
	case GFXTSS_MIPMAPLODBIAS:
	case GFXTSS_BUMPENVMAT00:
	case GFXTSS_BUMPENVMAT01:
	case GFXTSS_BUMPENVMAT10:
	case GFXTSS_BUMPENVMAT11:
	case GFXTSS_BUMPENVLSCALE:
	case GFXTSS_BUMPENVLOFFSET:
		name.Format("%f",*(float*)&value);
		break;

	case GFXTSS_TEXCOORDINDEX:
		if ((value&0xffff0000)==GFXTSS_TCI_CAMERASPACENORMAL) {
			name.Format("GFXTSS_TCI_CAMERASPACENORMAL|%d",value&0xffff);
		}
		else if ((value&0xffff0000)==GFXTSS_TCI_CAMERASPACEPOSITION) {
			name.Format("GFXTSS_TCI_CAMERASPACEPOSITION|%d",value&0xffff);
		}
		else if ((value&0xffff0000)==GFXTSS_TCI_CAMERASPACEREFLECTIONVECTOR) {
			name.Format("GFXTSS_TCI_CAMERASPACEREFLECTIONVECTOR|%d",value&0xffff);
		}
		else {
			name.Format("%d",value);
		}
		break;

	// Integer value
	case GFXTSS_MAXMIPLEVEL:
	case GFXTSS_MAXANISOTROPY:
		name.Format("%d",value);
		break;
	// Hex values
	case GFXTSS_BORDERCOLOR:
		name.Format("0x%x",value);
		break;

	default:
		name.Format("UNKNOWN (%d)",value);
		break;
	}
}

const char* DX8Wrapper::Get_DX8_Texture_Op_Name(unsigned value)
{
	switch (value) {
	case GFXTOP_DISABLE                      : return "GFXTOP_DISABLE";
	case GFXTOP_SELECTARG1                   : return "GFXTOP_SELECTARG1";
	case GFXTOP_SELECTARG2                   : return "GFXTOP_SELECTARG2";
	case GFXTOP_MODULATE                     : return "GFXTOP_MODULATE";
	case GFXTOP_MODULATE2X                   : return "GFXTOP_MODULATE2X";
	case GFXTOP_MODULATE4X                   : return "GFXTOP_MODULATE4X";
	case GFXTOP_ADD                          : return "GFXTOP_ADD";
	case GFXTOP_ADDSIGNED                    : return "GFXTOP_ADDSIGNED";
	case GFXTOP_ADDSIGNED2X                  : return "GFXTOP_ADDSIGNED2X";
	case GFXTOP_SUBTRACT                     : return "GFXTOP_SUBTRACT";
	case GFXTOP_ADDSMOOTH                    : return "GFXTOP_ADDSMOOTH";
	case GFXTOP_BLENDDIFFUSEALPHA            : return "GFXTOP_BLENDDIFFUSEALPHA";
	case GFXTOP_BLENDTEXTUREALPHA            : return "GFXTOP_BLENDTEXTUREALPHA";
	case GFXTOP_BLENDFACTORALPHA             : return "GFXTOP_BLENDFACTORALPHA";
	case GFXTOP_BLENDTEXTUREALPHAPM          : return "GFXTOP_BLENDTEXTUREALPHAPM";
	case GFXTOP_BLENDCURRENTALPHA            : return "GFXTOP_BLENDCURRENTALPHA";
	case GFXTOP_PREMODULATE                  : return "GFXTOP_PREMODULATE";
	case GFXTOP_MODULATEALPHA_ADDCOLOR       : return "GFXTOP_MODULATEALPHA_ADDCOLOR";
	case GFXTOP_MODULATECOLOR_ADDALPHA       : return "GFXTOP_MODULATECOLOR_ADDALPHA";
	case GFXTOP_MODULATEINVALPHA_ADDCOLOR    : return "GFXTOP_MODULATEINVALPHA_ADDCOLOR";
	case GFXTOP_MODULATEINVCOLOR_ADDALPHA    : return "GFXTOP_MODULATEINVCOLOR_ADDALPHA";
	case GFXTOP_BUMPENVMAP                   : return "GFXTOP_BUMPENVMAP";
	case GFXTOP_BUMPENVMAPLUMINANCE          : return "GFXTOP_BUMPENVMAPLUMINANCE";
	case GFXTOP_DOTPRODUCT3                  : return "GFXTOP_DOTPRODUCT3";
	case GFXTOP_MULTIPLYADD                  : return "GFXTOP_MULTIPLYADD";
	case GFXTOP_LERP                         : return "GFXTOP_LERP";
	default										     : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Texture_Arg_Name(unsigned value)
{
	switch (value) {
	case GFXTA_CURRENT			: return "GFXTA_CURRENT";
	case GFXTA_DIFFUSE			: return "GFXTA_DIFFUSE";
	case GFXTA_SELECTMASK		: return "GFXTA_SELECTMASK";
	case GFXTA_SPECULAR			: return "GFXTA_SPECULAR";
	case GFXTA_TEMP				: return "GFXTA_TEMP";
	case GFXTA_TEXTURE			: return "GFXTA_TEXTURE";
	case GFXTA_TFACTOR			: return "GFXTA_TFACTOR";
	case GFXTA_ALPHAREPLICATE	: return "GFXTA_ALPHAREPLICATE";
	case GFXTA_COMPLEMENT		: return "GFXTA_COMPLEMENT";
	default					      : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Texture_Filter_Name(unsigned value)
{
	switch (value) {
	case GFXTEXF_NONE				: return "GFXTEXF_NONE";
	case GFXTEXF_POINT			: return "GFXTEXF_POINT";
	case GFXTEXF_LINEAR			: return "GFXTEXF_LINEAR";
	case GFXTEXF_ANISOTROPIC	: return "GFXTEXF_ANISOTROPIC";
	case GFXTEXF_FLATCUBIC		: return "GFXTEXF_FLATCUBIC";
	case GFXTEXF_GAUSSIANCUBIC	: return "GFXTEXF_GAUSSIANCUBIC";
	default					      : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Texture_Address_Name(unsigned value)
{
	switch (value) {
	case GFXTADDRESS_WRAP		: return "GFXTADDRESS_WRAP";
	case GFXTADDRESS_MIRROR		: return "GFXTADDRESS_MIRROR";
	case GFXTADDRESS_CLAMP		: return "GFXTADDRESS_CLAMP";
	case GFXTADDRESS_BORDER		: return "GFXTADDRESS_BORDER";
	case GFXTADDRESS_MIRRORONCE: return "GFXTADDRESS_MIRRORONCE";
	default					      : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Texture_Transform_Flag_Name(unsigned value)
{
	switch (value) {
	case GFXTTFF_DISABLE			: return "GFXTTFF_DISABLE";
	case GFXTTFF_COUNT1			: return "GFXTTFF_COUNT1";
	case GFXTTFF_COUNT2			: return "GFXTTFF_COUNT2";
	case GFXTTFF_COUNT3			: return "GFXTTFF_COUNT3";
	case GFXTTFF_COUNT4			: return "GFXTTFF_COUNT4";
	case GFXTTFF_PROJECTED		: return "GFXTTFF_PROJECTED";
	default					      : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_ZBuffer_Type_Name(unsigned value)
{
	switch (value) {
	case GFXZB_FALSE				: return "GFXZB_FALSE";
	case GFXZB_TRUE				: return "GFXZB_TRUE";
	case GFXZB_USEW				: return "GFXZB_USEW";
	default					      : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Fill_Mode_Name(unsigned value)
{
	switch (value) {
	case GFXFILL_POINT			: return "GFXFILL_POINT";
	case GFXFILL_WIREFRAME		: return "GFXFILL_WIREFRAME";
	case GFXFILL_SOLID			: return "GFXFILL_SOLID";
	default					      : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Shade_Mode_Name(unsigned value)
{
	switch (value) {
	case GFXSHADE_FLAT			: return "GFXSHADE_FLAT";
	case GFXSHADE_GOURAUD		: return "GFXSHADE_GOURAUD";
	case GFXSHADE_PHONG			: return "GFXSHADE_PHONG";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Blend_Name(unsigned value)
{
	switch (value) {
	case GFXBLEND_ZERO                : return "GFXBLEND_ZERO";
	case GFXBLEND_ONE                 : return "GFXBLEND_ONE";
	case GFXBLEND_SRCCOLOR            : return "GFXBLEND_SRCCOLOR";
	case GFXBLEND_INVSRCCOLOR         : return "GFXBLEND_INVSRCCOLOR";
	case GFXBLEND_SRCALPHA            : return "GFXBLEND_SRCALPHA";
	case GFXBLEND_INVSRCALPHA         : return "GFXBLEND_INVSRCALPHA";
	case GFXBLEND_DESTALPHA           : return "GFXBLEND_DESTALPHA";
	case GFXBLEND_INVDESTALPHA        : return "GFXBLEND_INVDESTALPHA";
	case GFXBLEND_DESTCOLOR           : return "GFXBLEND_DESTCOLOR";
	case GFXBLEND_INVDESTCOLOR        : return "GFXBLEND_INVDESTCOLOR";
	case GFXBLEND_SRCALPHASAT         : return "GFXBLEND_SRCALPHASAT";
	case GFXBLEND_BOTHSRCALPHA        : return "GFXBLEND_BOTHSRCALPHA";
	case GFXBLEND_BOTHINVSRCALPHA     : return "GFXBLEND_BOTHINVSRCALPHA";
	default									 : return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Cull_Mode_Name(unsigned value)
{
	switch (value) {
	case GFXCULL_NONE				: return "GFXCULL_NONE";
	case GFXCULL_CW				: return "GFXCULL_CW";
	case GFXCULL_CCW				: return "GFXCULL_CCW";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Cmp_Func_Name(unsigned value)
{
	switch (value) {
	case GFXCMP_NEVER          : return "GFXCMP_NEVER";
	case GFXCMP_LESS           : return "GFXCMP_LESS";
	case GFXCMP_EQUAL          : return "GFXCMP_EQUAL";
	case GFXCMP_LESSEQUAL      : return "GFXCMP_LESSEQUAL";
	case GFXCMP_GREATER        : return "GFXCMP_GREATER";
	case GFXCMP_NOTEQUAL       : return "GFXCMP_NOTEQUAL";
	case GFXCMP_GREATEREQUAL   : return "GFXCMP_GREATEREQUAL";
	case GFXCMP_ALWAYS         : return "GFXCMP_ALWAYS";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Fog_Mode_Name(unsigned value)
{
	switch (value) {
	case GFXFOG_NONE				: return "GFXFOG_NONE";
	case GFXFOG_EXP				: return "GFXFOG_EXP";
	case GFXFOG_EXP2				: return "GFXFOG_EXP2";
	case GFXFOG_LINEAR			: return "GFXFOG_LINEAR";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Stencil_Op_Name(unsigned value)
{
	switch (value) {
	case GFXSTENCILOP_KEEP		: return "GFXSTENCILOP_KEEP";
	case GFXSTENCILOP_ZERO		: return "GFXSTENCILOP_ZERO";
	case GFXSTENCILOP_REPLACE	: return "GFXSTENCILOP_REPLACE";
	case GFXSTENCILOP_INCRSAT	: return "GFXSTENCILOP_INCRSAT";
	case GFXSTENCILOP_DECRSAT	: return "GFXSTENCILOP_DECRSAT";
	case GFXSTENCILOP_INVERT	: return "GFXSTENCILOP_INVERT";
	case GFXSTENCILOP_INCR		: return "GFXSTENCILOP_INCR";
	case GFXSTENCILOP_DECR		: return "GFXSTENCILOP_DECR";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Material_Source_Name(unsigned value)
{
	switch (value) {
	case GFXMCS_MATERIAL			: return "GFXMCS_MATERIAL";
	case GFXMCS_COLOR1			: return "GFXMCS_COLOR1";
	case GFXMCS_COLOR2			: return "GFXMCS_COLOR2";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Vertex_Blend_Flag_Name(unsigned value)
{
	switch (value) {
	case GFXVBF_DISABLE			: return "GFXVBF_DISABLE";
	case GFXVBF_1WEIGHTS			: return "GFXVBF_1WEIGHTS";
	case GFXVBF_2WEIGHTS			: return "GFXVBF_2WEIGHTS";
	case GFXVBF_3WEIGHTS			: return "GFXVBF_3WEIGHTS";
	case GFXVBF_TWEENING			: return "GFXVBF_TWEENING";
	case GFXVBF_0WEIGHTS			: return "GFXVBF_0WEIGHTS";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Patch_Edge_Style_Name(unsigned value)
{
	switch (value) {
	case GFXPATCHEDGE_DISCRETE	: return "GFXPATCHEDGE_DISCRETE";
   case GFXPATCHEDGE_CONTINUOUS:return "GFXPATCHEDGE_CONTINUOUS";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Debug_Monitor_Token_Name(unsigned value)
{
	switch (value) {
	case GFXDMT_ENABLE			: return "GFXDMT_ENABLE";
	case GFXDMT_DISABLE			: return "GFXDMT_DISABLE";
	default							: return "UNKNOWN";
	}
}

const char* DX8Wrapper::Get_DX8_Blend_Op_Name(unsigned value)
{
	switch (value) {
	case GFXBLENDOP_ADD			: return "GFXBLENDOP_ADD";
	case GFXBLENDOP_SUBTRACT	: return "GFXBLENDOP_SUBTRACT";
	case GFXBLENDOP_REVSUBTRACT: return "GFXBLENDOP_REVSUBTRACT";
	case GFXBLENDOP_MIN			: return "GFXBLENDOP_MIN";
	case GFXBLENDOP_MAX			: return "GFXBLENDOP_MAX";
	default							: return "UNKNOWN";
	}
}


//============================================================================
// DX8Wrapper::getBackBufferFormat
//============================================================================

WW3DFormat	DX8Wrapper::getBackBufferFormat()
{
	return D3DFormat_To_WW3DFormat( _PresentParameters.BackBufferFormat );
}
