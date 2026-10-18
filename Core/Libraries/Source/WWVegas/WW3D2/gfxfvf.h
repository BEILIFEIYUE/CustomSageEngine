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
 *                 Project Name : ww3d                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/dx8fvf.h                               $*
 *                                                                                             *
 *              Original Author:: Jani Penttinen                                               *
 *                                                                                             *
 *                      $Author:: Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/26/02 5:06p                                             $*
 *                                                                                             *
 *                    $Revision:: 7                                                          $*
 *                                                                                             *
 * 06/26/02 KM VB Vertex format update for shaders                                       *
 * 07/17/02 KM VB Vertex format update for displacement mapping                               *
 * 08/01/02 KM VB Vertex format update for cube mapping                               *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "gfx.h"
#include "WWDebug/wwdebug.h"

class StringClass;

enum {
	GFX_FVF_XYZ				= GFXFVF_XYZ,
	GFX_FVF_XYZN			= GFXFVF_XYZ|GFXFVF_NORMAL,
	GFX_FVF_XYZNUV1		= GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_TEX1,
	GFX_FVF_XYZNUV2		= GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_TEX2,
	GFX_FVF_XYZNDUV1		= GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_TEX1|GFXFVF_DIFFUSE,
	GFX_FVF_XYZNDUV2		= GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_TEX2|GFXFVF_DIFFUSE,
	GFX_FVF_XYZDUV1		= GFXFVF_XYZ|GFXFVF_TEX1|GFXFVF_DIFFUSE,
	GFX_FVF_XYZDUV2		= GFXFVF_XYZ|GFXFVF_TEX2|GFXFVF_DIFFUSE,
	GFX_FVF_XYZUV1			= GFXFVF_XYZ|GFXFVF_TEX1,
	GFX_FVF_XYZUV2			= GFXFVF_XYZ|GFXFVF_TEX2,
 	GFX_FVF_XYZNDUV1TG3	= (GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_DIFFUSE|GFXFVF_TEX4|GFXFVF_TEXCOORDSIZE2(0)|GFXFVF_TEXCOORDSIZE3(1)|GFXFVF_TEXCOORDSIZE3(2)|GFXFVF_TEXCOORDSIZE3(3)),
 	GFX_FVF_XYZNUV2DMAP	= (GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_TEX3 | GFXFVF_TEXCOORDSIZE1(0) | GFXFVF_TEXCOORDSIZE4(1) | GFXFVF_TEXCOORDSIZE2(2) ),
	GFX_FVF_XYZNDCUBEMAP	= GFXFVF_XYZ|GFXFVF_NORMAL|GFXFVF_DIFFUSE, //|GFXFVF_TEX1|GFXFVF_TEXCOORDSIZE3(0)
	// Skin vertex for GPU skinning: one blend matrix index (byte 0 of the DWORD after the position)
	GFX_FVF_XYZBNDUV2		= GFXFVF_XYZB1|GFXFVF_LASTBETA_UBYTE4|GFXFVF_NORMAL|GFXFVF_TEX2|GFXFVF_DIFFUSE
};

// ----------------------------------------------------------------------------
//
// Util structures for vertex buffer handling. Cast the void pointer returned
// by the vertex buffer to one of these structures.
//
// ----------------------------------------------------------------------------

struct VertexFormatXYZ
{
	float x;
	float y;
	float z;
};

struct VertexFormatXYZNUV1
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	float u1;
	float v1;
};

struct VertexFormatXYZNUV2
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	float u1;
	float v1;
	float u2;
	float v2;
};

struct VertexFormatXYZN
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
};

struct VertexFormatXYZNDUV1
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	unsigned diffuse;
	float u1;
	float v1;
};

struct VertexFormatXYZNDUV2
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	unsigned diffuse;
	float u1;
	float v1;
	float u2;
	float v2;
};

struct VertexFormatXYZBNDUV2
{
	float x;
	float y;
	float z;
	unsigned blend_index;	// byte 0: the bone (GFXTS_WORLDMATRIX index)
	float nx;
	float ny;
	float nz;
	unsigned diffuse;
	float u1;
	float v1;
	float u2;
	float v2;
};

struct VertexFormatXYZDUV1
{
	float x;
	float y;
	float z;
	unsigned diffuse;
	float u1;
	float v1;
};

struct VertexFormatXYZDUV2
{
	float x;
	float y;
	float z;
	unsigned diffuse;
	float u1;
	float v1;
	float u2;
	float v2;
};

struct VertexFormatXYZUV1
{
	float x;
	float y;
	float z;
	float u1;
	float v1;
};

struct VertexFormatXYZUV2
{
	float x;
	float y;
	float z;
	float u1;
	float v1;
	float u2;
	float v2;
};

// todo KJM compress
struct VertexFormatXYZNDUV1TG3
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	unsigned diffuse;
	float u1;
	float v1;
	float Sx;
	float Sy;
	float Sz;
	float Tx;
	float Ty;
	float Tz;
	float SxTx;
	float SxTy;
	float SxTz;
};


// displacement mapping format
struct VertexFormatXYZNUV2DMAP
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	float T1x;
	float T1y;
	float T1z;
	float T1w;
	float T2x;
	float T2y;
};

// cube map format (texcoords are normally generated)
struct VertexFormatXYZNDCUBEMAP
{
	float x;
	float y;
	float z;
	float nx;
	float ny;
	float nz;
	unsigned diffuse;
//	float u1;
//	float v1;
//	float w1;
};

// FVF info class can be created for any legal FVF. It constructs information
// of offsets to various elements in the vertex buffer.

class FVFInfoClass
{
	W3DMPO_CODE(FVFInfoClass)

	mutable unsigned						FVF;
	mutable unsigned						fvf_size;

	unsigned							location_offset;
	unsigned							normal_offset;
	unsigned							blend_offset;
	unsigned							texcoord_offset[GFXDP_MAXTEXCOORD];
	unsigned							diffuse_offset;
	unsigned							specular_offset;
public:
	FVFInfoClass(unsigned FVF);

	unsigned Get_Location_Offset() const { return location_offset; }
	unsigned Get_Normal_Offset() const { return normal_offset; }
	unsigned Get_Tex_Offset(unsigned int n) const { WWASSERT(n<GFXDP_MAXTEXCOORD); return texcoord_offset[n]; }

	unsigned Get_Diffuse_Offset() const { return diffuse_offset; }
	unsigned Get_Specular_Offset() const { return specular_offset; }
	unsigned Get_FVF() const { return FVF; }
	unsigned Get_FVF_Size() const { return fvf_size; }

	void Get_FVF_Name(StringClass& fvfname) const;	// For debug purposes

	// for enabling vertex shaders
	void Set_FVF(unsigned fvf) const { FVF=fvf; }
	void Set_FVF_Size(unsigned size) const { fvf_size=size; }
};
