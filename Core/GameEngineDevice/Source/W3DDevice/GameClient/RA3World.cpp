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
#include "GameClient/RA3OrderFeedback.h"
#include "GameClient/RA3Plan.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3VisualSettings6.h"
#include <cmath>
#include <cstring>
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/CC3World.h"
#include "W3DDevice/GameClient/Module/RA3LaserDraw.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/Module/RA3TracerDraw.h"
#include "W3DDevice/GameClient/RA3/RA3AptRender.h"
#include "W3DDevice/GameClient/RA3/RA3ModelPreview.h"
#include "W3DDevice/GameClient/RA3/RA3OrderFeedbackRender.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Shadows.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "W3DDevice/GameClient/RA3/RA3WaterRender.h"
#include "W3DDevice/GameClient/RA3World.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/camera.h"
#include "WW3D2/rinfo.h"

//-------------------------------------------------------------------------------------------------
/**
* CustomSageEngine: Red Alert 3's EnvironmentData chunk (version 5 in the original maps): water max alpha depth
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

// CustomSageEngine: the terrain's height for RA3Shadows (where the view meets the ground)
static float groundHeight(float x, float y)
{
	return TheTerrainRenderObject ? TheTerrainRenderObject->getHeightMapHeight(x, y, nullptr) : 0.0f;
}

// CustomSageEngine (rules 4, P-E PF-11; IDA round 33 R33-10 (4), r33_results_C.md 1-4 / 6, E2 8ED070 8ED111-8ED199 + E3): the original's
// logic heights are the map's 16-bit samples x 0.0390625 (= MAP_HEIGHT_SCALE / 16) on the cell's triangle; ours were rounded
// to MAP_HEIGHT_SCALE (0.625) when the map was read (WorldHeightMap readHeightSamples): a vertex at 199.73-199.88 was 200.0,
// and three shore cells of powers4's map dry (R33-10 (4)). Rules 4 (RA3Pathfinder::ra3Rules4Game), a map with 16-bit samples:
// (the coordinator 11-18, (c)) only the original's 85A780 / 85A7E0 (TerrainLogic::isUnderwater's ground height, the water
// depth of 6891F0's cells: R33-10's E3) take the samples as read: getHeightMapHeight (with its off-map clip) while
// g_fineHeightScope > 0; every other reader rounded, as before (STAND-IN: e6pe1, full precision everywhere took
// t20_f2's extends off the original's at the 8th; which of the route step's readers the original reads otherwise --
// 6A5550, 68D0F0 -- is round 35's question); the samples as read: WorldHeightMap::getFineDataPtr. The normal and the
// drawing as before. STAND-IN: the interpolation's order of operations is Generals' (8ED111-8ED199 not compared term
// by term). CSE_RA3_HEIGHT_FINE_OLD=1: as before
extern Int g_fineHeightScope;	// (TerrainLogic.cpp: > 0 while isUnderwater reads the ground)

//-------------------------------------------------------------------------------------------------
void RA3World::beginLogicalLoad(DataChunkInput &file) const
{
	RA3Scripts::beginLogicalMapLoad();
	file.registerParser("PlayerScriptsList", AsciiString::TheEmptyString, RA3Scripts::ParseTopLevelPlayerScriptsChunk );
	file.registerParser("LibraryMapLists", AsciiString::TheEmptyString, RA3Scripts::ParseLibraryMapListsChunk );
	file.registerParser("MissionObjectives", AsciiString::TheEmptyString, RA3Scripts::ParseMissionObjectivesChunk );
	file.registerParser("MissionHotSpots", AsciiString::TheEmptyString, RA3Scripts::ParseMissionHotSpotsChunk );
	file.registerParser("NamedCameras", AsciiString::TheEmptyString, RA3Scripts::ParseNamedCamerasChunk );
}

void RA3World::finishLogicalLoad() const
{
	RA3Scripts::finishLogicalMapLoad();
}

void RA3World::beginLoad(DataChunkInput &file) const
{
	// CustomSageEngine: a Red Alert 3 map's environment textures (RA3/RA3Terrain.h)
	RA3Terrain::reset();
	RA3TerrainRender::reset();
	RA3Particles::reset();
	RA3WaterRender::reset();
	RA3Shadows::reset();
	RA3OrderFeedbackRender::reset();
	file.registerParser( "EnvironmentData", AsciiString::TheEmptyString, ParseRA3EnvironmentDataChunk );
	file.registerParser( "PostEffectsChunk", AsciiString::TheEmptyString, ParseRA3PostEffectsChunk );
}

void RA3World::onMapBorders(const std::vector<IRegion2D> &borders) const
{
	RA3Scripts::setMapBorders(borders);
}

Bool RA3World::hasMapTextures() const
{
	return TRUE;
}

Bool RA3World::readMapTexture(const AsciiString &name, Int size, std::vector<uint8_t> &pixels) const
{
	return RA3Terrain::texturePixels(name.str(), size, pixels);
}

Bool RA3World::readsFineHeights() const
{
	if (!RA3Pathfinder::ra3Rules4Game() || g_fineHeightScope <= 0)
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_FINE_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3World::usesFloatScene() const
{
	return !(getenv("CSE_RA3_HDR_OLD") && getenv("CSE_RA3_HDR_OLD")[0] == '1');
}

void RA3World::beforeTerrain(RenderInfoClass &rinfo, W3DShroud *shroud, Bool textured) const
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

Bool RA3World::drawTerrain(WorldHeightMap *map, CameraClass &camera) const
{
	PerfStats::PartScope perf(PerfStats::PART_TERRAIN);
	return RA3TerrainRender::draw(map, &camera);
}

Bool RA3World::drawWater(CameraClass &camera) const
{
	PerfStats::PartScope perf(PerfStats::PART_WATER);	// (R7.8 (4) -perfReport)
	return RA3WaterRender::draw(&camera);
}

void RA3World::drawOpaque(CameraClass &camera) const
{
	PerfStats::PartScope perf(PerfStats::PART_MODELS);	// (R7.8 (4) -perfReport)
	RA3ModelDraw::renderPass(&camera, RA3ModelDraw::RENDER_OPAQUE);
}

void RA3World::drawBlended(CameraClass &camera, Bool wholeScene) const
{
	// (R10.12) the placement grid on the ground and the sea, under the building being placed
	// (R10.15) and the radius cursor of a power being aimed, under the mouse
	if (wholeScene)
	{
		if (drawsPlacementGrid())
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
		RA3OrderFeedbackRender::render(&camera);
	}
}

void RA3World::drawOutlines(CameraClass &camera) const
{
	RA3ModelDraw::renderOutlines(&camera);
}

void RA3World::drawOverAll(Int width, Int height) const
{
	RA3ModelPreview::render(width, height);
}

void RA3World::drawInterface(Int width, Int height) const
{
	RA3AptRender::draw(width, height);
}

ClientGhostSnapshot *RA3World::captureGhost(Drawable *draw, Int playerIndex) const
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GHOSTS_OLD") && CSE_LOGIC_ENV("CSE_RA3_GHOSTS_OLD")[0] == '1';
	return old ? nullptr : RA3GhostSnapshot::capture(draw, playerIndex);
}

void RA3World::styleDragBox(Real &width, UnsignedInt &color) const
{
	if (!RA3TacticalUIData::tacticalUIDataOn() || !RA3TacticalUIData::dragSelection().valid)
		return;
	width = RA3TacticalUIData::dragSelection().boxEdgeWidth;
	color = RA3TacticalUIData::dragSelection().boxColorARGB;
}

AsciiString RA3World::getMoveHintModel() const
{
	if (!RA3TacticalUIData::tacticalUIDataOn() || !RA3TacticalUIData::destinationMarker().valid)
		return AsciiString::TheEmptyString;
	return AsciiString(RA3TacticalUIData::destinationMarker().defaultRender.model.c_str());
}

void RA3World::getPlannedLines(std::vector<std::vector<Coord3D> > &lines) const
{
	if (RA3OrderFeedback::orderFeedbackOn())
		return;
	if (RA3Plan::planning() || RA3Plan::executing() || RA3Plan::chainMode())
		RA3Plan::lines(lines);
}

Bool RA3World::skipsFallbackUnicodeFontForOwnCJK() const
{
	return TRUE;
}

Bool RA3World::hasFrontEndShellMap() const
{
	return FALSE;
}

Real RA3World::minLetterBoxFraction() const
{
	return 0.12f;
}

Bool RA3World::fadesBottomLetterBoxBar() const
{
	return TRUE;
}

Bool RA3World::drawsTerrainBibs() const
{
	return FALSE;
}

Bool RA3World::createsDrawablesForNonW3DProps() const
{
	return TRUE;
}

Int RA3World::getShroudTexelsPerCell(Int smoothDefault) const
{
	const char *t = getenv("CSE_RA3_SHROUD_TEXELS");
	Int texels = t ? atoi(t) : smoothDefault;
	if (texels < 1)
		texels = 1;
	if (texels > 8)
		texels = 8;
	return texels;
}

Int RA3World::getShroudDumpFrame() const
{
	static const char *at = getenv("CSE_RA3_SHROUD_DUMP");
	return at ? atoi(at) : -1;
}

Bool RA3World::drawsDashedRallyLines() const
{
	return TRUE;
}

void RA3World::buildEnvironmentLights(void *outEnv) const
{
	if (!outEnv)
		return;
	RA3Render::Environment &env = *static_cast<RA3Render::Environment *>(outEnv);
	env.objects.count = env.terrain.count = env.terrainGamma.count = 0;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only ||
	    TheGlobalData->m_timeOfDay < TIME_OF_DAY_FIRST || TheGlobalData->m_timeOfDay >= TIME_OF_DAY_COUNT)
		return;
	auto lights = [](const GlobalData::TerrainLighting *l, RA3Render::Lights &out)
	{
		auto linear = [](Real c) { return c > 0 ? powf(c, 2.2f) : 0.0f; };
		out.ambient[0] = linear(l[0].ambient.red);
		out.ambient[1] = linear(l[0].ambient.green);
		out.ambient[2] = linear(l[0].ambient.blue);
		for (int i = 0; i < 3 && i < MAX_GLOBAL_LIGHTS; ++i)
		{
			out.color[i][0] = linear(l[i].diffuse.red);
			out.color[i][1] = linear(l[i].diffuse.green);
			out.color[i][2] = linear(l[i].diffuse.blue);
			const Real x = -l[i].lightPos.x, y = -l[i].lightPos.y, z = -l[i].lightPos.z;
			const Real len = sqrtf(x * x + y * y + z * z);
			out.direction[i][0] = len > 0 ? x / len : 0;
			out.direction[i][1] = len > 0 ? y / len : 0;
			out.direction[i][2] = len > 0 ? z / len : 1;
		}
		out.count = 3;
	};
	lights(TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay], env.objects);
	lights(TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay], env.terrain);
	if (RA3VisualSettings6::visualSettingsOn())
	{
		auto isZeroRig = [](const RA3Render::Lights &l) -> bool
		{
			float s = l.ambient[0] + l.ambient[1] + l.ambient[2];
			for (int i = 0; i < 3; ++i)
				s += l.color[i][0] + l.color[i][1] + l.color[i][2];
			return s <= 1e-5f;
		};
		auto applyRig = [](const RA3VisualSettings6::LightingTimeGroupSpec &grp, RA3Render::Lights &out)
		{
			if (grp.lights.empty())
				return;
			auto linear = [](float c) { return c > 0.0f ? powf(c, 2.2f) : 0.0f; };
			out.ambient[0] = linear(grp.lights[0].ambient[0]);
			out.ambient[1] = linear(grp.lights[0].ambient[1]);
			out.ambient[2] = linear(grp.lights[0].ambient[2]);
			for (int i = 0; i < 3; ++i)
			{
				if (i < (int)grp.lights.size())
				{
					const auto &src = grp.lights[i];
					out.color[i][0] = linear(src.diffuse[0]);
					out.color[i][1] = linear(src.diffuse[1]);
					out.color[i][2] = linear(src.diffuse[2]);
					const float x = -src.lightPos[0], y = -src.lightPos[1], z = -src.lightPos[2];
					const float len = sqrtf(x * x + y * y + z * z);
					out.direction[i][0] = len > 0.0f ? x / len : 0.0f;
					out.direction[i][1] = len > 0.0f ? y / len : 0.0f;
					out.direction[i][2] = len > 0.0f ? z / len : 1.0f;
				}
				else
				{
					out.color[i][0] = out.color[i][1] = out.color[i][2] = 0.0f;
					out.direction[i][0] = out.direction[i][1] = 0.0f;
					out.direction[i][2] = 1.0f;
				}
			}
			out.count = 3;
		};
		const RA3VisualSettings6::LightingSettingsSpec &ls = RA3VisualSettings6::lightingSettings();
		if (ls.valid)
		{
			if (isZeroRig(env.objects))
				applyRig(ls.currentObjectLighting, env.objects);
			if (isZeroRig(env.terrain) && !ls.terrainLightingGroups.empty())
				applyRig(ls.terrainLightingGroups[0], env.terrain);
		}
	}
}

void RA3World::applyPostEffectsGrade(const void *lookupAsset, const void *mapPostFx, UnsignedInt defaultCurve, Real exposure) const
{
	if (!mapPostFx)
		return;
	const RA3Terrain::MapPostEffects &fx = *static_cast<const RA3Terrain::MapPostEffects *>(mapPostFx);
	const Sage::Asset *lookup = static_cast<const Sage::Asset *>(lookupAsset);
	RA3Render::setSceneGrade(lookup, fx.valid && fx.lookupTable ? fx.lookupBlend : 0.0f,
	                         fx.valid && fx.bloom ? fx.bloomIntensity : 0.0f, defaultCurve, exposure);
}

Real RA3World::decalChannelToScene(Real srgb01) const
{
	return srgb01 > 0.0f ? powf(srgb01, 2.2f) : 0.0f;
}

Bool RA3World::drawsOrderFeedback() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ORDER_LINE_DASH_OLD");
	return RA3OrderFeedback::orderFeedbackOn() && !(old != nullptr && old[0] == '1');
}

Bool RA3World::drawsPlacementGrid() const
{
	return TRUE;
}

Bool RA3World::picksWaterSurface() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SCREEN_TO_TERRAIN_WATER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// -ra3view's model preview runs without a Red Alert 3 game too
class ZeroHourWorld : public W3DWorldExtension
{
public:
	virtual void drawOverAll(Int width, Int height) const override { RA3ModelPreview::render(width, height); }
	virtual Int getShroudDumpFrame() const override
	{
		static const char *at = getenv("CSE_RA3_SHROUD_DUMP");
		return at ? atoi(at) : -1;
	}
};

W3DWorldExtension &W3DWorldExtension::get()
{
	static ZeroHourWorld s_zeroHour;
	static RA3World s_ra3;
	if (TheGlobalData && TheGlobalData->m_ra3Only)
	{
		if (CC3World::isActive())
			return CC3World::instance();
		return s_ra3;
	}
	return s_zeroHour;
}
