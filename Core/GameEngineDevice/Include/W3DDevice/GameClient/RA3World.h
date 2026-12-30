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

// RA3World.h -- Red Alert 3's world extension (W3DWorldExtension).

#pragma once

#include "W3DDevice/GameClient/W3DWorldExtension.h"

class RA3World : public W3DWorldExtension
{
public:
	virtual void beginLogicalLoad(DataChunkInput &file) const override;
	virtual void finishLogicalLoad() const override;
	virtual void beginLoad(DataChunkInput &file) const override;
	virtual void onMapBorders(const std::vector<IRegion2D> &borders) const override;
	virtual Bool hasMapTextures() const override;
	virtual Bool readMapTexture(const AsciiString &name, Int size, std::vector<uint8_t> &pixels) const override;
	virtual Bool readsFineHeights() const override;
	virtual Bool usesFloatScene() const override;
	virtual void beforeTerrain(RenderInfoClass &rinfo, W3DShroud *shroud, Bool textured) const override;
	virtual Bool drawTerrain(WorldHeightMap *map, CameraClass &camera) const override;
	virtual Bool drawWater(CameraClass &camera) const override;
	virtual void drawOpaque(CameraClass &camera) const override;
	virtual void drawBlended(CameraClass &camera, Bool wholeScene) const override;
	virtual void drawOutlines(CameraClass &camera) const override;
	virtual void drawOverAll(Int width, Int height) const override;
	virtual void drawInterface(Int width, Int height) const override;
	virtual ClientGhostSnapshot *captureGhost(Drawable *draw, Int playerIndex) const override;
	virtual void styleDragBox(Real &width, UnsignedInt &color) const override;
	virtual AsciiString getMoveHintModel() const override;
	virtual void getPlannedLines(std::vector<std::vector<Coord3D> > &lines) const override;
	virtual Bool skipsFallbackUnicodeFontForOwnCJK() const override;
	virtual Bool hasFrontEndShellMap() const override;
	virtual Real minLetterBoxFraction() const override;
	virtual Bool fadesBottomLetterBoxBar() const override;
	virtual Bool drawsTerrainBibs() const override;
	virtual Bool createsDrawablesForNonW3DProps() const override;
	virtual Int getShroudTexelsPerCell(Int smoothDefault) const override;
	virtual Int getShroudDumpFrame() const override;
	virtual Bool drawsDashedRallyLines() const override;
	virtual Bool drawsOrderFeedback() const override;
	virtual Bool drawsPlacementGrid() const override;
	virtual Bool picksWaterSurface() const override;
	virtual void buildEnvironmentLights(void *outEnv) const override;
	virtual void applyPostEffectsGrade(const void *lookupAsset, const void *mapPostFx, UnsignedInt defaultCurve, Real exposure) const override;
	virtual Real decalChannelToScene(Real srgb01) const override;
};
