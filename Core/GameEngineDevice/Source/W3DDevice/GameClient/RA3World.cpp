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

// RA3World.cpp -- Red Alert 3's world on the screen, and what its maps hold for it (W3DWorldExtension).

#include <cstdlib>

#include "Common/DataChunk.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfStats.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Plan.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/Module/RA3LaserDraw.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/Module/RA3TracerDraw.h"
#include "W3DDevice/GameClient/RA3/RA3AptRender.h"
#include "W3DDevice/GameClient/RA3/RA3ModelPreview.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Shadows.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "W3DDevice/GameClient/RA3/RA3WaterRender.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/camera.h"
#include "WW3D2/rinfo.h"

//-------------------------------------------------------------------------------------------------
/**
* OpenCNC: Red Alert 3's EnvironmentData chunk (version 5 in the original maps): water max alpha depth
* and deep water alpha (version 3 on), a "macro texture stretched" flag (before version 5), the macro
* and cloud texture names, then the environment cube map's name (version 4 on).
*/
/// (R10.5) A Red Alert 3 map's PostEffectsChunk (version 2): a count, then each effect: its name, a count of parameters,
/// each a name, a type name ("Float", "Float4", "Texture", ...) and its value. The engine takes "LookupTable"
/// (BlendFactor, LookupTexture) and "Bloom" (Intensity); the others (Distortion) are skipped.
static Bool ParseRA3PostEffectsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	RA3Terrain::MapPostEffects fx;
	if (info->version < 2)
		return true;	// (an older layout; none of Red Alert 3's maps)
	const Int effects = file.readInt();
	for (Int e = 0; e < effects && e < 64 && !file.atEndOfChunk(); ++e)
	{
		const AsciiString effect = file.readAsciiString();
		const Int params = file.readInt();
		if (effect.compareNoCase("LookupTable") == 0)
			fx.lookupTable = true;
		else if (effect.compareNoCase("Bloom") == 0)
			fx.bloom = true;
		for (Int i = 0; i < params && i < 64; ++i)
		{
			const AsciiString name = file.readAsciiString();
			const AsciiString type = file.readAsciiString();
			Real values[4] = {0, 0, 0, 0};
			AsciiString text;
			if (type.compareNoCase("Float") == 0 || type.compareNoCase("Float2") == 0 || type.compareNoCase("Float3") == 0 ||
			    type.compareNoCase("Float4") == 0)
			{
				const Int n = type.getLength() > 5 ? type.getCharAt(5) - '0' : 1;
				for (Int k = 0; k < n && k < 4; ++k)
					values[k] = file.readReal();
			}
			else if (type.compareNoCase("Int") == 0)
				values[0] = (Real)file.readInt();
			else if (type.compareNoCase("Bool") == 0)
				values[0] = file.readByte() ? 1.0f : 0.0f;
			else if (type.compareNoCase("Texture") == 0)
				text = file.readAsciiString();
			else
			{
				DEBUG_LOG(("PostEffectsChunk: %s.%s of type %s is not known; the rest is skipped", effect.str(), name.str(), type.str()));
				RA3Terrain::mapPostEffects() = fx;
				return true;
			}
			if (effect.compareNoCase("LookupTable") == 0 && name.compareNoCase("BlendFactor") == 0)
				fx.lookupBlend = values[0];
			else if (effect.compareNoCase("LookupTable") == 0 && name.compareNoCase("LookupTexture") == 0)
				fx.lookupTexture = text.str();
			else if (effect.compareNoCase("Bloom") == 0 && name.compareNoCase("Intensity") == 0)
				fx.bloomIntensity = values[0];
		}
	}
	fx.valid = true;
	RA3Terrain::mapPostEffects() = fx;
	return true;
}

static Bool ParseRA3EnvironmentDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	RA3Terrain::MapEnvironment env;
	if (info->version >= 3) {
		env.waterMaxAlphaDepth = file.readReal();
		env.deepWaterAlpha = file.readReal();
	}
	if (info->version < 5)
		file.readByte();
	env.macroTexture = file.readAsciiString().str();
	env.cloudTexture = file.readAsciiString().str();
	if (info->version >= 4)
		env.environmentMap = file.readAsciiString().str();
	env.valid = true;
	RA3Terrain::mapEnvironment() = env;
	return true;
}

/// CC3 1.9 0x75EDDB -> 0x7489CB: GlobalWaterSettings (version 1): Int reflectionOn (0x47003D), Real reflectionHeight (0x47004E).
static Bool ParseRA3GlobalWaterSettingsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	RA3Terrain::MapWaterSettings ws;
	if (info->version == 1)
	{
		ws.reflection = file.readInt() != 0;
		ws.reflectionHeight = file.readReal();
		ws.valid = true;
	}
	RA3Terrain::mapWaterSettings() = ws;
	return true;
}

// OpenCNC: the terrain's height for RA3Shadows (where the view meets the ground)
static float groundHeight(float x, float y)
{
	return TheTerrainRenderObject ? TheTerrainRenderObject->getHeightMapHeight(x, y, nullptr) : 0.0f;
}

// OpenCNC (rules 4, P-E PF-11; IDA round 33 R33-10 (4), r33_results_C.md 1-4 / 6, E2 8ED070 8ED111-8ED199 + E3): the original's
// logic heights are the map's 16-bit samples x 0.0390625 (= MAP_HEIGHT_SCALE / 16) on the cell's triangle; ours were rounded
// to MAP_HEIGHT_SCALE (0.625) when the map was read (WorldHeightMap readHeightSamples): a vertex at 199.73-199.88 was 200.0,
// and three shore cells of powers4's map dry (R33-10 (4)). Rules 4 (RA3Pathfinder::ra3Rules4Game), a map with 16-bit samples:
// (the coordinator 11-18, (c)) only the original's 85A780 / 85A7E0 (TerrainLogic::isUnderwater's ground height, the water
// depth of 6891F0's cells: R33-10's E3) take the samples as read: getHeightMapHeight (with its off-map clip) while
// g_fineHeightScope > 0; every other reader rounded, as before (STAND-IN: e6pe1, full precision everywhere took
// t20_f2's extends off the original's at the 8th; which of the route step's readers the original reads otherwise --
// 6A5550, 68D0F0 -- is round 35's question); the samples as read: WorldHeightMap::getFineDataPtr. The normal and the
// drawing as before. STAND-IN: the interpolation's order of operations is Generals' (8ED111-8ED199 not compared term
// by term). GGC_RA3_HEIGHT_FINE_OLD=1: as before
extern Int g_fineHeightScope;	// (TerrainLogic.cpp: > 0 while isUnderwater reads the ground)

//-------------------------------------------------------------------------------------------------
class RA3World : public W3DWorldExtension
{
public:
	virtual void beginLogicalLoad(DataChunkInput &file) const override
	{
		RA3Scripts::beginLogicalMapLoad();
		file.registerParser("PlayerScriptsList", AsciiString::TheEmptyString, RA3Scripts::ParseTopLevelPlayerScriptsChunk );
		file.registerParser("LibraryMapLists", AsciiString::TheEmptyString, RA3Scripts::ParseLibraryMapListsChunk );
		file.registerParser("MissionObjectives", AsciiString::TheEmptyString, RA3Scripts::ParseMissionObjectivesChunk );
		file.registerParser("MissionHotSpots", AsciiString::TheEmptyString, RA3Scripts::ParseMissionHotSpotsChunk );
		file.registerParser("NamedCameras", AsciiString::TheEmptyString, RA3Scripts::ParseNamedCamerasChunk );
	}
	virtual void finishLogicalLoad() const override { RA3Scripts::finishLogicalMapLoad(); }
	virtual void beginLoad(DataChunkInput &file) const override
	{
		// OpenCNC: a Red Alert 3 map's environment textures (RA3/RA3Terrain.h)
		RA3Terrain::reset();
		RA3TerrainRender::reset();
		RA3Particles::reset();
		RA3WaterRender::reset();
		RA3Shadows::reset();
		file.registerParser( "EnvironmentData", AsciiString::TheEmptyString, ParseRA3EnvironmentDataChunk );
		file.registerParser( "PostEffectsChunk", AsciiString::TheEmptyString, ParseRA3PostEffectsChunk );
		static const bool cc3WaterOld = getenv("GGC_CC3_WATER_RENDER_OLD") && getenv("GGC_CC3_WATER_RENDER_OLD")[0] == '1';
		if (!cc3WaterOld)
			file.registerParser( "GlobalWaterSettings", AsciiString::TheEmptyString, ParseRA3GlobalWaterSettingsChunk );
	}
	virtual void onMapBorders(const std::vector<IRegion2D> &borders) const override { RA3Scripts::setMapBorders(borders); }
	virtual Bool hasMapTextures() const override { return TRUE; }
	/// the pictures are in the map's atlas (W3DDevice/GameClient/RA3/RA3Terrain.h)
	virtual Bool readMapTexture(const AsciiString &name, Int size, std::vector<uint8_t> &pixels) const override
	{
		return RA3Terrain::texturePixels(name.str(), size, pixels);
	}
	/// (P-E PF-11, above) only inside TerrainLogic::isUnderwater's ground height (85A780 / 85A7E0)
	virtual Bool readsFineHeights() const override
	{
		if (!RA3Pathfinder::ra3Rules4Game() || g_fineHeightScope <= 0)
			return FALSE;
		const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_FINE_OLD");
		return !(old != nullptr && old[0] == '1');
	}

	/// OpenCNC (R11): as its HDR frame target (GGC_RA3_HDR_OLD=1: the window's format with the screen's colours, as before)
	virtual Bool usesFloatScene() const override { return !(getenv("GGC_RA3_HDR_OLD") && getenv("GGC_RA3_HDR_OLD")[0] == '1'); }

	virtual void beforeTerrain(RenderInfoClass &rinfo, W3DShroud *shroud, Bool textured) const override
	{
		// the effects darken with the shroud themselves (Terrain.Shroud): the engine's shroud texture, laid as the engine's shroud
		// pass lays it (ShroudTextureShader)
		unsigned long long shroudTexture = 0;
		float shroudUV[4] = {1, 1, 0, 0};
		if (shroud && rinfo.Additional_Pass_Count() && shroud->getShroudTexture() &&
		    shroud->getTextureWidth() > 0 && shroud->getTextureHeight() > 0)
		{
			const Real cellW = shroud->getTextureCellWidth(), cellH = shroud->getTextureCellHeight();
			shroudUV[0] = 1.0f / (cellW * shroud->getTextureWidth());
			shroudUV[1] = 1.0f / (cellH * shroud->getTextureHeight());
			shroudUV[2] = -shroud->getDrawOriginX() + cellW;
			shroudUV[3] = -shroud->getDrawOriginY() + cellH;
			shroudTexture = RA3Render::engineTexture(shroud->getShroudTexture());
		}
		RA3Render::setShroud(shroudTexture, shroudUV);

		// the sun's shadows (RA3/RA3Shadows.h): the terrain and the models in view draw their depth from the sun into the shadow
		// map before they are drawn; the effects take it
		if (textured)
		{
			PerfStats::PartScope perf(PerfStats::PART_SHADOWS);	// (R7.8 (4) -perfReport)
			RA3Shadows::render(&rinfo.Camera, groundHeight);
		}
	}
	/// with the game's own terrain shader (RA3/RA3TerrainRender.h): its tiles, blends, normal maps and lights
	virtual Bool drawTerrain(WorldHeightMap *map, CameraClass &camera) const override
	{
		PerfStats::PartScope perf(PerfStats::PART_TERRAIN);
		return RA3TerrainRender::draw(map, &camera);
	}
	/// the map's water areas, with the game's water effect
	virtual Bool drawWater(CameraClass &camera) const override
	{
		PerfStats::PartScope perf(PerfStats::PART_WATER);	// (R7.8 (4) -perfReport)
		return RA3WaterRender::draw(&camera);
	}
	virtual void drawOpaque(CameraClass &camera) const override
	{
		PerfStats::PartScope perf(PerfStats::PART_MODELS);	// (R7.8 (4) -perfReport)
		RA3ModelDraw::renderPass(&camera, RA3ModelDraw::RENDER_OPAQUE);
	}
	virtual void drawBlended(CameraClass &camera, Bool wholeScene) const override
	{
		// (R10.12) the placement grid on the ground and the sea, under the building being placed
		// (R10.15) and the radius cursor of a power being aimed, under the mouse
		if (wholeScene)
		{
			RA3ModelDraw::renderPlacementGrid(&camera);
			RA3ModelDraw::renderRadiusCursor(&camera);
		}
		// the models' blended parts, before the sorted translucent polygons drawn over them
		{
			PerfStats::PartScope perf(PerfStats::PART_BLENDED);
			RA3ModelDraw::renderPass(&camera, RA3ModelDraw::RENDER_BLENDED);
		}
		// and the particles (GPU particles: client only), their beams and tracers (R5.3)
		if (wholeScene)
		{
			PerfStats::PartScope perf(PerfStats::PART_PARTICLES);	// (with the beams and tracers)
			RA3Particles::render(&camera);
			RA3LaserDraw::renderAll(&camera);
			RA3TracerDraw::renderAll(&camera);
		}
	}
	virtual void drawOverAll(Int width, Int height) const override { RA3ModelPreview::render(width, height); }	///< (-ra3view) the model preview
	virtual void drawInterface(Int width, Int height) const override { RA3AptRender::draw(width, height); }	///< the interface movies (R7.3, R7.7)

	/// GGC_RA3_GHOSTS_OLD=1: none, the building itself drawn in the fog as before (R10.10)
	virtual ClientGhostSnapshot *captureGhost(Drawable *draw, Int playerIndex) const override
	{
		const Bool old = GGC_LOGIC_ENV("GGC_RA3_GHOSTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_GHOSTS_OLD")[0] == '1';
		return old ? nullptr : RA3GhostSnapshot::capture(draw, playerIndex);
	}
	virtual void styleDragBox(Real &width, UnsignedInt &color) const override
	{
		// CC3 1.9 IDA 0x007D4CC5 (E2): 2.0f width, 0xBB3FF336 translucent green drag-selection rectangle.
		const char *cc3SelOld = getenv("GGC_CC3_SELECTION_FEEDBACK_OLD");
		if (Sage::tiberiumGame() && !(cc3SelOld != nullptr && cc3SelOld[0] == '1'))
		{
			width = 2.0f;
			color = 0xBB3FF336u;
			return;
		}
		if (!RA3TacticalUIData::tacticalUIDataOn() || !RA3TacticalUIData::dragSelection().valid)
			return;
		width = RA3TacticalUIData::dragSelection().boxEdgeWidth;
		color = RA3TacticalUIData::dragSelection().boxColorARGB;
	}
	virtual AsciiString getMoveHintModel() const override
	{
		if (!RA3TacticalUIData::tacticalUIDataOn() || !RA3TacticalUIData::destinationMarker().valid)
			return AsciiString::TheEmptyString;
		return AsciiString(RA3TacticalUIData::destinationMarker().defaultRender.model.c_str());
	}
	/// (R11.3) the planning mode's (GameClient/RA3Plan.h; how the original draws a plan has not been checked). (S3-1) The orders kept
	/// in the logic's chains, planned or queued, whenever there are any
	virtual void getPlannedLines(std::vector<std::vector<Coord3D> > &lines) const override
	{
		if (RA3Plan::planning() || RA3Plan::executing() || RA3Plan::chainMode())
			RA3Plan::lines(lines);
	}
	virtual Bool skipsFallbackUnicodeFontForOwnCJK() const override { return TRUE; }
	virtual Bool hasFrontEndShellMap() const override { return FALSE; }
	virtual Real minLetterBoxFraction() const override { return 0.12f; }
	virtual Bool fadesBottomLetterBoxBar() const override { return TRUE; }
	virtual Bool drawsTerrainBibs() const override { return FALSE; }
	virtual Bool createsDrawablesForNonW3DProps() const override { return TRUE; }
	virtual Int getShroudTexelsPerCell(Int smoothDefault) const override
	{
		const char *t = getenv("GGC_RA3_SHROUD_TEXELS");
		Int texels = t ? atoi(t) : smoothDefault;
		if (texels < 1)
			texels = 1;
		if (texels > 8)
			texels = 8;
		return texels;
	}
	virtual Int getShroudDumpFrame() const override
	{
		static const char *at = getenv("GGC_RA3_SHROUD_DUMP");
		return at ? atoi(at) : -1;
	}
	virtual Bool drawsDashedRallyLines() const override { return TRUE; }
};

//-------------------------------------------------------------------------------------------------
/// -ra3view's model preview runs without a Red Alert 3 game too
class ZeroHourWorld : public W3DWorldExtension
{
public:
	virtual void drawOverAll(Int width, Int height) const override { RA3ModelPreview::render(width, height); }
	virtual Int getShroudDumpFrame() const override
	{
		static const char *at = getenv("GGC_RA3_SHROUD_DUMP");
		return at ? atoi(at) : -1;
	}
};

W3DWorldExtension &W3DWorldExtension::get()
{
	static ZeroHourWorld s_zeroHour;
	static RA3World s_ra3;
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return s_ra3;
	return s_zeroHour;
}
