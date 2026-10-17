///////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) Microsoft Corporation.  All Rights Reserved.
//
//  File:       d3dx8.h
//  Content:    D3DX utility library
//
///////////////////////////////////////////////////////////////////////////

#ifndef __D3DX8_H__
#define __D3DX8_H__

#include "d3d8.h"
#include <limits.h>

#ifndef D3DXINLINE
#ifdef _MSC_VER
  #if (_MSC_VER >= 1200)
  #define D3DXINLINE __forceinline
  #else
  #define D3DXINLINE __inline
  #endif
#else
  #ifdef __cplusplus
  #define D3DXINLINE inline
  #else
  #define D3DXINLINE
  #endif
#endif
#endif


#define D3DX_DEFAULT ULONG_MAX
#define D3DX_DEFAULT_FLOAT FLT_MAX

#include "d3dx8math.h"
#include "d3dx8core.h"
#include "d3dx8tex.h"
// OpenCNC: d3dx8mesh.h, d3dx8shape.h and d3dx8effect.h (and dxfile.h) were removed;
// the engine uses none of the D3DX mesh, shape or effect APIs. The one function it
// does use from d3dx8mesh.h is declared here (implemented in vulkan/d3dx8_compat.cpp).
#ifdef __cplusplus
extern "C" {
#endif
UINT WINAPI
    D3DXGetFVFVertexSize(DWORD FVF);
#ifdef __cplusplus
}
#endif


#endif //__D3DX8_H__

