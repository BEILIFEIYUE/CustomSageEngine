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

// W3DWorldExtension.h -- CustomSageEngine: what a game draws of the world itself, beside or in the place of the engine's W3D scene, and what it
// reads of its maps. The class itself is Zero Hour's way: each hook here does and changes nothing.

#pragma once

#include "Common/AsciiString.h"
#include "Lib/BaseType.h"
#include "GameLogic/GhostObject.h"

#include <cstdint>
#include <vector>

class CameraClass;
class DataChunkInput;
class Drawable;
class RenderInfoClass;
class W3DShroud;
class WorldHeightMap;

//-------------------------------------------------------------------------------------------------
/** what a player last saw of a drawable that is no render object: drawn in its place while it is in the fog */
class ClientGhostSnapshot
{
public:
	virtual ~ClientGhostSnapshot() { }
	virtual void setShown(Bool shown) = 0;			///< (for the local player) instead of the drawable, or not
	virtual Bool isShown() const = 0;
	virtual UnsignedInt color() const = 0;			///< the object's colour then
	virtual Bool wasNeutral() const = 0;			///< to the player who saw it
	virtual const GhostClientInfo &info() const = 0;	///< all it recorded of the object then
};

//-------------------------------------------------------------------------------------------------
class W3DWorldExtension
{
public:
	virtual ~W3DWorldExtension() { }
	static W3DWorldExtension &get();		///< the current game's

	// ---- a map's file (WorldHeightMap)
	virtual void beginLogicalLoad(DataChunkInput &file) const { }		///< its parsers of the logic's part
	virtual void finishLogicalLoad() const { }
	virtual void beginLoad(DataChunkInput &file) const { }				///< its parsers of the drawing's part
	virtual void onMapBorders(const std::vector<IRegion2D> &borders) const { }
	virtual Bool hasMapTextures() const { return FALSE; }				///< a texture that is no TerrainType is the game's own
	virtual Bool readMapTexture(const AsciiString &name, Int size, std::vector<uint8_t> &pixels) const { return FALSE; }
	virtual Bool readsFineHeights() const { return FALSE; }				///< (the logic, now) a 16-bit map's samples as they are

	// ---- a frame, in this order
	virtual Bool usesFloatScene() const { return FALSE; }				///< the scene in linear colours of 16-bit floats
	virtual void beforeTerrain(RenderInfoClass &rinfo, W3DShroud *shroud, Bool textured) const { }
	virtual Bool drawTerrain(WorldHeightMap *map, CameraClass &camera) const { return FALSE; }		///< TRUE: drawn, not the engine's
	virtual Bool drawWater(CameraClass &camera) const { return FALSE; }								///< TRUE: drawn, not the engine's
	virtual void drawOpaque(CameraClass &camera) const { }				///< with the rest of the opaque scene
	virtual void drawBlended(CameraClass &camera, Bool wholeScene) const { }
	virtual void drawOutlines(CameraClass &camera) const { }
	virtual void drawInterface(Int width, Int height) const { }
	virtual void drawOverAll(Int width, Int height) const { }

	virtual ClientGhostSnapshot *captureGhost(Drawable *draw, Int playerIndex) const { return nullptr; }	///< (NEW, the caller's)
	virtual void styleDragBox(Real &width, UnsignedInt &color) const { }
	virtual AsciiString getMoveHintModel() const { return AsciiString::TheEmptyString; }	///< empty: the engine's
	virtual void getPlannedLines(std::vector<std::vector<Coord3D> > &lines) const { }
	virtual Bool skipsFallbackUnicodeFontForOwnCJK() const { return FALSE; }
	virtual Bool hasFrontEndShellMap() const { return TRUE; }
	virtual Real minLetterBoxFraction() const { return 0.0f; }
	virtual Bool fadesBottomLetterBoxBar() const { return FALSE; }
	virtual Bool drawsTerrainBibs() const { return TRUE; }
	virtual Bool createsDrawablesForNonW3DProps() const { return FALSE; }
	virtual Int getShroudTexelsPerCell(Int smoothDefault) const { return 1; }
	virtual Int getShroudDumpFrame() const { return -1; }
	virtual Bool drawsDashedRallyLines() const { return FALSE; }
	virtual Bool drawsOrderFeedback() const { return FALSE; }
	virtual Bool drawsPlacementGrid() const { return FALSE; }
	virtual Bool picksWaterSurface() const { return FALSE; }

	// ---- scene lighting, post-processing grade & shader color space
	virtual void buildEnvironmentLights(void * /*outEnv*/) const { }
	virtual void applyPostEffectsGrade(const void * /*lookupAsset*/, const void * /*mapPostFx*/, UnsignedInt /*defaultCurve*/, Real /*exposure*/) const { }
	virtual Real decalChannelToScene(Real srgb01) const { return srgb01; }
	virtual Bool usesObjectLightsForTrackMarks() const { return FALSE; }
	virtual Bool usesTerrainGammaLightsForEffect(const void * /*effect*/) const { return FALSE; }
	virtual Bool overridesPassGammaOutput(const void * /*effect*/, Bool /*gammaOut*/, Bool & /*outConvertToGamma*/) const { return FALSE; }
	virtual const float *getTerrainNoCloudMultiplier() const { return nullptr; }
};
