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

// FILE: RA3Radar.h
// Desc: Red Alert 3's radar: the map's picture, squares for the objects, icons for the special ones

#pragma once

#include <set>
#include <vector>
#include "W3DDevice/Common/W3DRadar.h"

//-------------------------------------------------------------------------------------------------
class RA3Radar : public W3DRadar
{
public:
	RA3Radar();
	virtual ~RA3Radar() override;

	virtual void reset() override;
	virtual void newMap( TerrainLogic *terrain ) override;
	virtual void refreshTerrain( TerrainLogic *terrain ) override;
	virtual void refreshObjects() override;
	virtual void draw( Int pixelX, Int pixelY, Int width, Int height ) override;
	virtual const std::vector<Picture> *pictures() const override;	///< OpenCNC (Red Alert 3, R10.8)

protected:
	virtual void deleteResources() override;
	virtual void loadMapPicture( TerrainLogic *terrain ) override;
	virtual Bool drawOwnLook( const ICoord2D &ul, const ICoord2D &lr ) override;
	void releaseArt();
	void ra3PlacePicture( TerrainLogic *terrain );
	const Sage::Asset *borderPicture() const;	///< the map's own picture (RadarTerrainImage) for what is played in now
	void ra3MakePicture( Int w, Int h, const std::vector<UnsignedInt> &argb, const char *what );

	// CC3 1.9 IDA retail minimap / radar layers (GGC_CC3_RADAR_OLD):
	// Terrain (0x007E9B01 / 0x00A15D75 / 0x00A0F53A), 128x128 ObjectsTexture (0x00A19DAC / 0x00A19C38 / 0x00A18A03 / 0x00A199B4),
	// Shroud (0x007E9796), Ping (0x007E7837), RadarViewBoxEdge mitered trapezoid (0x007E8A02 / 0x007E8820 / 0x007E854E),
	// and jammed TV static scanlines (0x007D32C1 / 0x007E8319).
	void cc3BuildTerrainTexture( TerrainLogic *terrain );
	void cc3UpdateObjectsTexture();
	void cc3DrawViewBox( const ICoord2D &ul, Int width, Int height );
	void cc3DrawStatic( const ICoord2D &ul, Int width, Int height, Int jamSeverity );
	Bool cc3DrawOwnLook( const ICoord2D &ul, const ICoord2D &lr );

	// OpenCNC (Red Alert 3, R10.8): Red Alert 3's own look. The map's picture (<map>_art.tga) is the terrain; the
	// objects are squares at the window's resolution (UIRadarObjectsLayer: structures at least 5 pixels, units 3, a
	// black edge; the selected white, a structure in brackets) under the fog (half as bright); ore mines and tech buildings are
	// its special icons (pictures() for the interface to draw); the view's box an orange-yellow line
	void ra3DrawObjects( const ICoord2D &ul, Int width, Int height );
	void ra3DrawEvents( const ICoord2D &ul, Int width, Int height );
	void ra3DrawViewBox( const ICoord2D &ul, Int width, Int height );
	void ra3FindSpecial();									///< the objects shown by an icon (every so often)
	void ra3PixelOf( const Coord3D *world, const ICoord2D &ul, Int width, Int height, Real &x, Real &y ) const;
	Bool ra3InArea( const Coord3D &pos ) const;
	TextureClass *m_ra3ArtTexture;							///< the map's picture
	Image *m_ra3ArtImage;
	AsciiString m_ra3ArtMap;								///< the map it is of
	const Sage::Asset *m_ra3Border = nullptr;				///< the RadarTerrainImage it is (nullptr: the map's _art.tga)
	std::vector<UnsignedInt> m_ra3Special;					///< ObjectIDs of the objects shown by an icon
	UnsignedInt m_ra3SpecialFrame;							///< (client frame) when they were last looked for
	UnsignedInt m_cc3ObjectsFrame = ~0u;					///< (logic frame) last 6-frame ObjectsTexture refresh (0x00A19DAC)
	struct Dot { Int x, y, w, h; Color color; };
	std::vector<Dot> m_ra3Dots;							///< the objects as last drawn, from the map's corner: they stay there while it is hacked (B198A0)
	std::vector<Picture> m_ra3Pictures;						///< where draw() last put the icons
	std::set<UnsignedInt> m_ra3Seen;						///< ObjectIDs of the objects the player has seen
};
