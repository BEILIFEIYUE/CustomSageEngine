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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DGameFont.cpp //////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  W3DGameFont.cpp
//
// Created:    Colin Day, June 2001
//
// Desc:       W3D implementation for managing font definitions
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <stdlib.h>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/Debug.h"
#include "W3DDevice/GameClient/W3DGameFont.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/render2dsentence.h"
#include "GameClient/GlobalLanguage.h"
#include "Common/GlobalData.h"

#include <windows.h>
#include <map>
#include <string>
#include <vector>

namespace
{
std::vector<FontCharsClass *> s_standaloneFontChars;

FontCharsClass *getOrCreateFontChars(const char *name, int pointSize, bool isBold)
{
	if (WW3DAssetManager *am = WW3DAssetManager::Get_Instance())
		return am->Get_FontChars(name, pointSize, isBold);

	for (FontCharsClass *existing : s_standaloneFontChars)
	{
		if (existing->Is_Font(name, pointSize, isBold))
		{
			existing->Add_Ref();
			return existing;
		}
	}

	FontCharsClass *font = NEW_REF(FontCharsClass, ());
	if (font->Initialize_GDI_Font(name, pointSize, isBold))
	{
		font->Add_Ref();
		s_standaloneFontChars.push_back(font);
		return font;
	}

	font->Release_Ref();
	return nullptr;
}
/// (R10.7) whether a font (as GDI makes it from its name) has its own glyphs for Chinese, Japanese and Korean text:
/// then the font draws them itself, not the language's Unicode font
bool hasOwnCJK(const char *face, bool bold)
{
	static std::map<std::string, bool> known;
	const std::string key = std::string(face) + (bold ? "|b" : "|");
	const std::map<std::string, bool>::const_iterator it = known.find(key);
	if (it != known.end())
		return it->second;
	bool has = false;
	HDC dc = CreateCompatibleDC(nullptr);
	HFONT f = CreateFontA(-16, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
	                      CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, face);
	if (dc && f)
	{
		HGDIOBJ old = SelectObject(dc, f);
		WORD glyph = 0xFFFF;
		const WCHAR zhong = 0x4E2D;	// (CJK: U+4E2D)
		// (a font GDI has no glyph for it in -- the font itself, or whatever stands in for it -- keeps the Unicode font;
		// the face's name is not compared: GDI gives a Chinese font's own name in Chinese on a Chinese system)
		if (GetGlyphIndicesW(dc, &zhong, 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR)
			has = glyph != 0xFFFF;
		SelectObject(dc, old);
	}
	if (f)
		DeleteObject(f);
	if (dc)
		DeleteDC(dc);
	known[key] = has;
	return has;
}
} // namespace

// DEFINES ////////////////////////////////////////////////////////////////////

// PRIVATE TYPES //////////////////////////////////////////////////////////////

// PRIVATE DATA ///////////////////////////////////////////////////////////////

// PUBLIC DATA ////////////////////////////////////////////////////////////////

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

// W3DFontLibrary::loadFontData ===============================================
/** Load a font */
//=============================================================================
Bool W3DFontLibrary::loadFontData( GameFont *font )
{
	// sanity
	if( font == nullptr )
		return FALSE;

	const char* name = font->nameString.str();
	const Int size = font->pointSize;
	const Bool bold = font->bold;

	// get the font data from the asset manager (or standalone GDI glyph cache in SAGE 2.0)
	FontCharsClass *fontChar = getOrCreateFontChars( name, size, bold != FALSE );

	if( fontChar == nullptr )
	{
		DEBUG_CRASH(( "Unable to find font '%s' in Asset Manager", name ));
		return FALSE;
	}

	// assign font data
	font->fontData = fontChar;
	font->height = fontChar->Get_Char_Height();

	// load Unicode of same point size
	// (R10.7) not in Red Alert 3 mode for a font with Chinese of its own (the Chinese data's AR Heiti, which its
	// FontSubstitution puts for the interface's fonts: RA3AptRender)
	if (TheGlobalData && TheGlobalData->m_ra3Only && hasOwnCJK(name, bold != FALSE))
		return TRUE;
	name = TheGlobalLanguageData ? TheGlobalLanguageData->m_unicodeFontName.str() : "Arial Unicode MS";
	fontChar->AlternateUnicodeFont = getOrCreateFontChars( name, size, bold != FALSE );

	return TRUE;
}

// W3DFontLibrary::releaseFontData ============================================
/** Release font data */
//=============================================================================
void W3DFontLibrary::releaseFontData( GameFont *font )
{

	// presently we don't need to do anything because fonts are handled in
	// the W3D asset manager which is all taken for of us
	if (font && font->fontData)
	{
		if(((FontCharsClass *)(font->fontData))->AlternateUnicodeFont)
			((FontCharsClass *)(font->fontData))->AlternateUnicodeFont->Release_Ref();
		((FontCharsClass *)(font->fontData))->Release_Ref();

		font->fontData = nullptr;
	}

}

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
void W3DFontLibrary::freeAllGlyphCaches()
{
	if (WW3DAssetManager *am = WW3DAssetManager::Get_Instance())
		am->Free_All_FontChars_Glyph_Caches();
	for (FontCharsClass *f : s_standaloneFontChars)
		f->Free_Glyph_Cache();
}

void W3DFontLibrary::releaseAllFontChars()
{
	while (!s_standaloneFontChars.empty())
	{
		FontCharsClass *f = s_standaloneFontChars.back();
		s_standaloneFontChars.pop_back();
		f->Release_Ref();
	}
}

