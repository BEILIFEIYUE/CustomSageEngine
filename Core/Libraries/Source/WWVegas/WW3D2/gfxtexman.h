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
 *                 Project Name : DX8 Texture Manager                                          *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/dx8texman.h                            $*
 *                                                                                             *
 *              Original Author:: Hector Yee                                                   *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/27/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 * 06/27/02 KM Texture class abstraction																			*
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "texture.h"
#include "gfxwrapper.h"
#include "ww3dformat.h"
#include "gfxlist.h"
#include "WWLib/multilist.h"

class GfxTextureManagerClass;

class TextureTrackerClass : public MultiListObjectClass
{
public:
	TextureTrackerClass
	(
		unsigned int w,
		unsigned int h,
		MipCountType count,
		TextureBaseClass *tex
	)
	: Width(w),
	  Height(h),
	  Mip_level_count(count),
	  Texture(tex)
	{
	}

	virtual void Recreate() const =0;

	void Release()
	{
		Texture->Set_Gfx_Base_Texture(nullptr);
	}

	TextureBaseClass* Get_Texture() const { return Texture; }


protected:

	unsigned int Width;
	unsigned int Height;
	MipCountType Mip_level_count;
	TextureBaseClass *Texture;
};

class GfxTextureTrackerClass : public TextureTrackerClass
{
public:
	GfxTextureTrackerClass
	(
		unsigned int w,
		unsigned int h,
		WW3DFormat format,
		MipCountType count,
		TextureBaseClass *tex,
		bool rt
	)
	: TextureTrackerClass(w,h,count,tex), Format(format), RenderTarget(rt)
	{
	}

	virtual void Recreate() const override
	{
		WWASSERT(Texture->Peek_Gfx_Base_Texture()==nullptr);
		Texture->Poke_Texture
		(
			GfxWrapper::_Create_Gfx_Texture
			(
				Width,
				Height,
				Format,
				Mip_level_count,
				GFXPOOL_DEFAULT,
				RenderTarget
			)
		);
	}

private:
	WW3DFormat Format;
	bool RenderTarget;
};

class GfxZTextureTrackerClass : public TextureTrackerClass
{
public:
	GfxZTextureTrackerClass
	(
		unsigned int w,
		unsigned int h,
		WW3DZFormat zformat,
		MipCountType count,
		TextureBaseClass* tex
	)
	: TextureTrackerClass(w,h,count,tex), ZFormat(zformat)
	{
	}

	virtual void Recreate() const override
	{
		WWASSERT(Texture->Peek_Gfx_Base_Texture()==nullptr);
		Texture->Poke_Texture
		(
			GfxWrapper::_Create_Gfx_ZTexture
			(
				Width,
				Height,
				ZFormat,
				Mip_level_count,
				GFXPOOL_DEFAULT
			)
		);
	}


private:
	WW3DZFormat ZFormat;
};


class GfxTextureManagerClass
{
public:
	static void Shutdown();
	static void Add(TextureTrackerClass *track);
	static void Remove(TextureBaseClass *tex);
	static void Release_Textures();
	static void Recreate_Textures();
private:
	static TextureTrackerList Managed_Textures;
};
