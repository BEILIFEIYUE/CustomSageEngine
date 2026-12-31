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

// FILE: CC3Radar.h
// Desc: Command & Conquer 3 / Kane's Wrath 5-layer minimap radar (CC3 1.9 IDA 0x007D32C1)

#pragma once

#include "W3DDevice/Common/RA3Radar.h"

//-------------------------------------------------------------------------------------------------
class CC3Radar : public RA3Radar
{
public:
	static Bool radarOn();

	CC3Radar();
	virtual ~CC3Radar() override;

	virtual void reset() override;
	virtual void newMap( TerrainLogic *terrain ) override;
	virtual void refreshTerrain( TerrainLogic *terrain ) override;
	virtual void refreshObjects() override;
	virtual void draw( Int pixelX, Int pixelY, Int width, Int height ) override;
	virtual const std::vector<Picture> *pictures() const override;

protected:
	virtual void ra3PlacePicture( TerrainLogic *terrain ) override;
	virtual Bool drawOwnLook( const ICoord2D &ul, const ICoord2D &lr ) override;

private:
	// CC3 1.9 IDA retail minimap / radar layers (CSE_CC3_RADAR_OLD):
	// Terrain (0x007E9B01 / 0x00A15D75 / 0x00A0F53A), 128x128 ObjectsTexture (0x00A19DAC / 0x00A19C38 / 0x00A18A03 / 0x00A199B4),
	// Shroud (0x007E9796), Ping (0x007E7837), RadarViewBoxEdge mitered trapezoid (0x007E8A02 / 0x007E8820 / 0x007E854E),
	// and jammed TV static scanlines (0x007D32C1 / 0x007E8319).
	void buildTerrainTexture( TerrainLogic *terrain );
	void updateObjectsTexture();
	void drawViewBox( const ICoord2D &ul, Int width, Int height );
	void drawStatic( const ICoord2D &ul, Int width, Int height, Int jamSeverity );

	UnsignedInt m_objectsFrame = ~0u;	///< (logic frame) last 6-frame ObjectsTexture refresh (0x00A19DAC)
};
