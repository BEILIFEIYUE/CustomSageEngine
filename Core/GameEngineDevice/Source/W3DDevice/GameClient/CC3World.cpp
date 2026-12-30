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

// CC3World.cpp -- Command & Conquer 3 / Kane's Wrath world rendering extension (CC3World.h).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>

#include "Common/DataChunk.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceLevelTemplate.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/CC3World.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3EffectData.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "WW3D2/camera.h"
#include "gfxprogram.h"

namespace
{

Bool cc3SelectionFeedbackOn()
{
	const char *v = getenv("GGC_CC3_SELECTION_FEEDBACK_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool cc3WaterRenderOn()
{
	static const bool old = getenv("GGC_CC3_WATER_RENDER_OLD") && getenv("GGC_CC3_WATER_RENDER_OLD")[0] == '1';
	return !old;
}

Bool cc3BuildPlacementOn()
{
	const char *v = getenv("GGC_CC3_BUILD_PLACEMENT_OLD");
	return Sage::tiberiumGame() && !(v != nullptr && v[0] == '1');
}

bool s_isRenderingOverbright = false;
float s_noCloudMultiplier[3] = {1.0f, 1.0f, 1.0f};

/// CC3 1.9 IDA 0x00748400..0x007489CB (E1 + E2): GlobalLighting chunk (versions 1..9):
/// timeOfDay, 4 ToDs x (terrain 3 lights, object 3 lights, v>=4 infantry 3 lights),
/// v>=5 IsRenderingOverbright (byte_BBFAC8 = overbright > 1.0f), v6..v8 legacy fields,
/// shadowColor, v>=8 NoCloudMultiplier (3 floats at +2404..+2412).
Bool ParseCC3GlobalLightingChunk(DataChunkInput &file, DataChunkInfo *info, void * /*userData*/)
{
	Int timeOfDay = file.readInt();
	if (timeOfDay < TIME_OF_DAY_FIRST || timeOfDay >= TIME_OF_DAY_COUNT)
		timeOfDay = TIME_OF_DAY_AFTERNOON;
	TheWritableGlobalData->m_timeOfDay = static_cast<TimeOfDay>(timeOfDay);

	const GlobalData::TerrainLighting initLightValues = {{0, 0, 0}, {0, 0, 0}, {0, 0, -1.0f}};
	for (Int i = 0; i < 4; ++i)
	{
		for (Int j = 0; j < MAX_GLOBAL_LIGHTS; ++j)
		{
			TheWritableGlobalData->m_terrainObjectsLighting[i + TIME_OF_DAY_FIRST][j] = initLightValues;
			TheWritableGlobalData->m_terrainLighting[i + TIME_OF_DAY_FIRST][j] = initLightValues;
		}
	}

	auto readLight = [&file](GlobalData::TerrainLighting &dst) {
		dst.ambient.red = file.readReal();
		dst.ambient.green = file.readReal();
		dst.ambient.blue = file.readReal();
		dst.diffuse.red = file.readReal();
		dst.diffuse.green = file.readReal();
		dst.diffuse.blue = file.readReal();
		dst.lightPos.x = file.readReal();
		dst.lightPos.y = file.readReal();
		dst.lightPos.z = file.readReal();
	};

	for (Int i = 0; i < 4; ++i)
	{
		const Int tod = i + TIME_OF_DAY_FIRST;
		readLight(TheWritableGlobalData->m_terrainLighting[tod][0]);
		readLight(TheWritableGlobalData->m_terrainObjectsLighting[tod][0]);
		if (info->version >= 2)
		{
			for (Int j = 1; j < 3; ++j)
				readLight(TheWritableGlobalData->m_terrainObjectsLighting[tod][j]);
		}
		if (info->version >= 3)
		{
			for (Int j = 1; j < 3; ++j)
				readLight(TheWritableGlobalData->m_terrainLighting[tod][j]);
		}
		if (info->version >= 4)
		{
			GlobalData::TerrainLighting infantryDummy;
			for (Int j = 0; j < 3; ++j)
				readLight(infantryDummy);
		}
	}

	if (info->version >= 5)
	{
		const Real overbright = file.readReal();
		s_isRenderingOverbright = (overbright > 1.0f);
	}
	else
	{
		s_isRenderingOverbright = false;
	}

	if (info->version >= 6 && info->version < 9)
	{
		file.readInt();
		file.readReal();
		file.readReal();
		file.readReal();
	}
	if (info->version >= 7 && info->version < 9)
	{
		for (Int k = 0; k < 6; ++k)
			file.readReal();
	}

	if (!file.atEndOfChunk())
	{
		const UnsignedInt shadowColor = static_cast<UnsignedInt>(file.readInt());
		if (TheW3DShadowManager)
			TheW3DShadowManager->setShadowColor(shadowColor);
	}

	if (info->version >= 8 && !file.atEndOfChunk())
	{
		s_noCloudMultiplier[0] = file.readReal();
		s_noCloudMultiplier[1] = file.readReal();
		s_noCloudMultiplier[2] = file.readReal();
	}
	else
	{
		s_noCloudMultiplier[0] = 1.0f;
		s_noCloudMultiplier[1] = 1.0f;
		s_noCloudMultiplier[2] = 1.0f;
	}
	return true;
}

/// CC3 1.9 IDA 0x00778438..0x007787F1 & 0x0077318C (E1 + E2): PostEffectsChunk (v1 & v>=2):
/// effect names "LookupTablePostEffect" / "LookupTable" (BlendFactor, LookupTexture) and
/// "BloomPostEffect" / "Bloom" (BloomIntensity / Intensity).
Bool ParseCC3PostEffectsChunk(DataChunkInput &file, DataChunkInfo *info, void * /*userData*/)
{
	RA3Terrain::MapPostEffects fx;
	if (info->version == 1)
	{
		if (file.readByte() != 0)
		{
			const AsciiString effect = file.readAsciiString();
			const bool isLut = effect.compareNoCase("LookupTable") == 0 ||
			                   effect.compareNoCase("LookupTablePostEffect") == 0;
			if (isLut && !file.atEndOfChunk())
			{
				fx.lookupTable = true;
				fx.lookupBlend = file.readReal();
				fx.lookupTexture = file.readAsciiString().str();
				fx.valid = true;
			}
		}
		RA3Terrain::mapPostEffects() = fx;
		return true;
	}
	if (info->version < 2)
		return true;

	const Int effects = file.readInt();
	for (Int e = 0; e < effects && e < 64 && !file.atEndOfChunk(); ++e)
	{
		const AsciiString effect = file.readAsciiString();
		const Int params = file.readInt();
		const bool isLut = effect.compareNoCase("LookupTable") == 0 ||
		                   effect.compareNoCase("LookupTablePostEffect") == 0;
		const bool isBloom = effect.compareNoCase("Bloom") == 0 ||
		                     effect.compareNoCase("BloomPostEffect") == 0;
		if (isLut)
		{
			fx.lookupTable = true;
			fx.lookupBlend = 1.0f;
			fx.lookupTexture = "LUGrayscale_Vol";
		}
		else if (isBloom)
		{
			fx.bloom = true;
		}
		for (Int i = 0; i < params && i < 64 && !file.atEndOfChunk(); ++i)
		{
			const AsciiString name = file.readAsciiString();
			const AsciiString type = file.readAsciiString();
			Real values[4] = {0, 0, 0, 0};
			AsciiString text;
			if (type.compareNoCase("Float") == 0 || type.compareNoCase("Float2") == 0 ||
			    type.compareNoCase("Float3") == 0 || type.compareNoCase("Float4") == 0)
			{
				const Int n = type.getLength() > 5 ? type.getCharAt(5) - '0' : 1;
				for (Int k = 0; k < n && k < 4; ++k)
					values[k] = file.readReal();
			}
			else if (type.compareNoCase("Int") == 0)
			{
				values[0] = static_cast<Real>(file.readInt());
			}
			else if (type.compareNoCase("Bool") == 0)
			{
				values[0] = file.readByte() ? 1.0f : 0.0f;
			}
			else if (type.compareNoCase("Texture") == 0)
			{
				text = file.readAsciiString();
			}
			else
			{
				RA3Terrain::mapPostEffects() = fx;
				return true;
			}
			if (isLut && name.compareNoCase("BlendFactor") == 0)
				fx.lookupBlend = values[0];
			else if (isLut && name.compareNoCase("LookupTexture") == 0)
				fx.lookupTexture = text.str();
			else if (isBloom && (name.compareNoCase("BloomIntensity") == 0 || name.compareNoCase("Intensity") == 0))
				fx.bloomIntensity = values[0];
		}
	}
	fx.valid = true;
	RA3Terrain::mapPostEffects() = fx;
	return true;
}

/// CC3 1.9 0x75EDDB -> 0x7489CB: GlobalWaterSettings (version 1): Int reflectionOn (0x47003D), Real reflectionHeight (0x47004E).
Bool ParseCC3GlobalWaterSettingsChunk(DataChunkInput &file, DataChunkInfo *info, void * /*userData*/)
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

struct CC3GridVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

struct CC3MergeBatch
{
	const Sage::Asset *maskTex = nullptr;
	const Sage::Asset *baseTex = nullptr;
	std::vector<CC3GridVertex> verts;
	std::vector<uint16_t> idx;
};

struct CC3VisibleCollector
{
	std::set<const Drawable *> seen;
	std::vector<const Drawable *> list;
};

void collectVisibleDrawable(const Drawable *draw, void *userData)
{
	if (!draw || draw->isDrawableEffectivelyHidden())
		return;
	CC3VisibleCollector *col = static_cast<CC3VisibleCollector *>(userData);
	if (col->seen.insert(draw).second)
		col->list.push_back(draw);
}

// CC3 1.9 IDA 0x00785155, 0x0077C69B, 0x005F9C5D, 0x0047A6A1, 0x0046F484, 0x004755F5, 0x00787516 (E1 + E2):
// Locally controlled selected objects (and individual squad members when UseSimpleHordeDecals is false) render
// their current ExperienceLevelTemplate <Decal> on the ground with Decal.fx Merge two-pass stencil blending.
void renderCC3SelectionDecals(CameraClass *camera)
{
	if (!camera || !TheTerrainLogic || !RA3Render::ready() || !TheRA3ExperienceLevelStore)
		return;
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!local)
		return;

	CC3VisibleCollector vis;
	RA3ModelDraw::forEachVisibleDrawable(&collectVisibleDrawable, &vis);
	if (vis.list.empty())
		return;

	const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
	const double nowSec = RA3Render::clientSeconds();
	RA3Render::View cc3DecalView;
	RA3ModelDraw::buildRenderView(camera, &cc3DecalView);
	static const RA3Render::Attribute CC3_DECAL_ATTRS[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(CC3GridVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(CC3GridVertex, uv)},
		{"COLOR0", VK8_ATTR_FLOAT4, offsetof(CC3GridVertex, color)},
	};
	static std::vector<CC3MergeBatch> mergeBatches;
	static std::vector<CC3GridVertex> singleVerts;
	static std::vector<uint16_t> singleIdx;
	mergeBatches.clear();
	const int CC3_STEPS = 12;

	for (const Drawable *draw : vis.list)
	{
		const Object *obj = draw->getObject();
		if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != local)
			continue;
		// 0x005F9C5D: parent HORDE container does not draw a decal when UseSimpleHordeDecals == false
		if (RA3HordeContain::of(obj) != nullptr)
			continue;
		const Object *squad = RA3HordeMemberUpdate::squadOf(obj);
		const Bool selected = draw->isSelected() || (squad && squad->getDrawable() && squad->getDrawable()->isSelected());
		if (!selected)
			continue;
		const Object *rankObj = squad ? squad : obj;
		Int rank = static_cast<Int>(rankObj->getVeterancyLevel()) + 1;
		if (const RA3ExperienceTracker *rxp = RA3ObjectExtension::experienceTracker(const_cast<Object *>(rankObj)))
			if (rxp->getCurrentRank() > rank)
				rank = rxp->getCurrentRank();
		if (rank < 1)
			rank = 1;

		const RA3ExperienceLevelTemplate *lvl = TheRA3ExperienceLevelStore->findLevelByRank(obj->getTemplate(), rank, isSP);
		if (!lvl && rank != 1)
			lvl = TheRA3ExperienceLevelStore->findLevelByRank(obj->getTemplate(), 1, isSP);
		if (!lvl && squad)
		{
			lvl = TheRA3ExperienceLevelStore->findLevelByRank(squad->getTemplate(), rank, isSP);
			if (!lvl && rank != 1)
				lvl = TheRA3ExperienceLevelStore->findLevelByRank(squad->getTemplate(), 1, isSP);
		}
		if (!lvl || (!lvl->hasDecal() && !lvl->hasSelectionDecal()))
			continue;
		const RA3ExperienceLevelTemplate::DecalInfo &dec = lvl->hasDecal() ? lvl->getDecal() : lvl->getSelectionDecal();
		const Real size = dec.minRadius > 0.0f ? dec.minRadius : dec.sizeX;
		if (size <= 0.0f || dec.texture.isEmpty())
			continue;
		const Sage::Asset *tex1 = SageAssetManager::findAny("Texture", dec.texture.str());
		if (!tex1)
			continue;
		const bool isMerge = (dec.styleEnum == 7 || strcmp(dec.style.str(), "MERGE_DECAL") == 0) && !dec.texture2.isEmpty();
		const Sage::Asset *tex2 = isMerge ? SageAssetManager::findAny("Texture", dec.texture2.str()) : nullptr;

		// 0x004755F5: sine opacity throb over OpacityThrobTime (ms, default 1000)
		const double periodMs = dec.opacityThrobTime > 0.0f ? static_cast<double>(dec.opacityThrobTime) : 1000.0;
		const double phase = fmod(nowSec * 1000.0, periodMs) / periodMs;
		const float throbT = (sinf(static_cast<float>(phase * 6.283185307179586)) + 1.0f) * 0.5f;
		const float curOpacity = dec.opacityMin + (dec.opacityMax - dec.opacityMin) * throbT;
		if (curOpacity <= 0.001f)
			continue;

		// 0x0047A6A1 + 0x004755F5: non-rotating (angle = 0) unless RotationsPerMinute != 0
		const float angle = dec.rotationsPerMinute != 0.0f
			? static_cast<float>(nowSec * static_cast<double>(dec.rotationsPerMinute) * (6.283185307179586 / 60.0))
			: 0.0f;
		const float dc = cosf(angle), ds = sinf(angle);
		const float half = size * 0.5f;

		// 0x00785155 -> 0x005EE476: house color tint (gamma-space in CC3 render parity; linear in legacy mode)
		const unsigned house = ((unsigned)obj->getIndicatorColor() & 0xFFFFFFu);
		const bool gammaDecal = CC3World::renderParityOn();
		const float r01 = ((house >> 16) & 0xFFu) / 255.0f;
		const float g01 = ((house >> 8) & 0xFFu) / 255.0f;
		const float b01 = (house & 0xFFu) / 255.0f;
		const float linR = gammaDecal ? r01 : powf(r01, 2.2f);
		const float linG = gammaDecal ? g01 : powf(g01, 2.2f);
		const float linB = gammaDecal ? b01 : powf(b01, 2.2f);
		const bool isAdd = (dec.styleEnum == 4 || dec.styleEnum == 6 ||
		                    strcmp(dec.style.str(), "ADDITIVE_DECAL") == 0 ||
		                    strcmp(dec.style.str(), "ADDITIVE_DECAL_DYNAMIC") == 0);
		const float rgbMul = isAdd ? curOpacity : 1.0f;

		Coord3D interpPos;
		draw->getInterpolatedPosition(&interpPos);

		std::vector<CC3GridVertex> *dstV = &singleVerts;
		std::vector<uint16_t> *dstI = &singleIdx;
		if (isMerge && tex2)
		{
			CC3MergeBatch *found = nullptr;
			for (CC3MergeBatch &b : mergeBatches)
				if (b.maskTex == tex1 && b.baseTex == tex2 && b.verts.size() + (CC3_STEPS + 1) * (CC3_STEPS + 1) <= 65535)
				{
					found = &b;
					break;
				}
			if (!found)
			{
				mergeBatches.push_back(CC3MergeBatch());
				found = &mergeBatches.back();
				found->maskTex = tex1;
				found->baseTex = tex2;
			}
			dstV = &found->verts;
			dstI = &found->idx;
		}
		else
		{
			singleVerts.clear();
			singleIdx.clear();
		}

		const uint16_t base = static_cast<uint16_t>(dstV->size());
		for (int j = 0; j <= CC3_STEPS; ++j)
		{
			for (int i = 0; i <= CC3_STEPS; ++i)
			{
				CC3GridVertex gv;
				const float u = static_cast<float>(i) / CC3_STEPS;
				const float w = static_cast<float>(j) / CC3_STEPS;
				const float lx = (u * 2.0f - 1.0f) * half;
				const float ly = (w * 2.0f - 1.0f) * half;
				const Real wx = interpPos.x + lx * dc - ly * ds;
				const Real wy = interpPos.y + lx * ds + ly * dc;
				Real wz = TheTerrainLogic->getGroundHeight(wx, wy), seaZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(wx, wy, &seaZ) && seaZ > wz)
					wz = seaZ;
				gv.position[0] = wx;
				gv.position[1] = wy;
				gv.position[2] = wz + 0.6f;
				gv.uv[0] = u;
				gv.uv[1] = 1.0f - w;
				gv.color[0] = linR * rgbMul;
				gv.color[1] = linG * rgbMul;
				gv.color[2] = linB * rgbMul;
				gv.color[3] = curOpacity;
				dstV->push_back(gv);
			}
		}
		for (int j = 0; j < CC3_STEPS; ++j)
		{
			for (int i = 0; i < CC3_STEPS; ++i)
			{
				const uint16_t a = static_cast<uint16_t>(base + j * (CC3_STEPS + 1) + i);
				const uint16_t b = static_cast<uint16_t>(a + 1);
				const uint16_t d = static_cast<uint16_t>(a + CC3_STEPS + 1);
				const uint16_t e = static_cast<uint16_t>(d + 1);
				const uint16_t quad[6] = {a, b, e, a, e, d};
				dstI->insert(dstI->end(), quad, quad + 6);
			}
		}

		if (!(isMerge && tex2) && !singleIdx.empty())
		{
			RA3Render::EffectDraw fx;
			if (fx.begin("Decal", isAdd ? "Add" : "Alpha", cc3DecalView))
			{
				fx.setMatrix("World", RA3Render::Mat::identity(), 3);
				fx.setMatrix("WorldViewProjection", cc3DecalView.viewProj, 4);
				const unsigned long long t1 = RA3Render::assetTexture(tex1);
				fx.texture("BaseSampler", t1 ? t1 : RA3Render::solidTexture(0xFFFFFFFF));
				fx.drawClient(CC3_DECAL_ATTRS, 3, sizeof(CC3GridVertex), singleVerts.data(),
				              (unsigned)singleVerts.size(), singleIdx.data(), (unsigned)singleIdx.size(), 2);
			}
		}
	}

	// 0x00787516 + Decal.fx technique Merge:
	// Pass P0 stamps stencil bit 0x20 over all selected units' interior MaskTexture (Texture, AlphaRef 0x60, ColorWrite 0);
	// Pass P1 renders all outer house-colored rings BaseTexture (Texture2, AlphaRef 0x60) where (stencil & 0x20) == 0.
	if (!mergeBatches.empty())
	{
		const unsigned kMergeBit = 0x20u; // orthogonal to VK8_OUTLINE_MASK (0xC0u)
		for (const CC3MergeBatch &b : mergeBatches)
		{
			if (b.idx.empty())
				continue;
			RA3Render::EffectDraw fx0;
			if (!fx0.begin("Decal", "Alpha", cc3DecalView))
				continue;
			fx0.setMatrix("World", RA3Render::Mat::identity(), 3);
			fx0.setMatrix("WorldViewProjection", cc3DecalView.viewProj, 4);
			const unsigned long long tm = RA3Render::assetTexture(b.maskTex);
			fx0.texture("BaseSampler", tm ? tm : RA3Render::solidTexture(0xFFFFFFFF));
			fx0.setColorWrite(0u);
			fx0.setAlphaTest(true, 7u /*GreaterEqual*/, 0x60u);
			fx0.setStencil(true, 8u /*Always*/, 3u /*Replace*/, kMergeBit, kMergeBit, kMergeBit);
			fx0.drawClient(CC3_DECAL_ATTRS, 3, sizeof(CC3GridVertex), b.verts.data(),
			               (unsigned)b.verts.size(), b.idx.data(), (unsigned)b.idx.size(), 2);
		}
		for (const CC3MergeBatch &b : mergeBatches)
		{
			if (b.idx.empty())
				continue;
			RA3Render::EffectDraw fx1;
			if (!fx1.begin("Decal", "Alpha", cc3DecalView))
				continue;
			fx1.setMatrix("World", RA3Render::Mat::identity(), 3);
			fx1.setMatrix("WorldViewProjection", cc3DecalView.viewProj, 4);
			const unsigned long long tb = RA3Render::assetTexture(b.baseTex);
			fx1.texture("BaseSampler", tb ? tb : RA3Render::solidTexture(0xFFFFFFFF));
			fx1.setColorWrite(15u);
			fx1.setAlphaTest(true, 7u /*GreaterEqual*/, 0x60u);
			fx1.setStencil(true, 6u /*NotEqual*/, 1u /*Keep*/, kMergeBit, kMergeBit, 0u);
			fx1.drawClient(CC3_DECAL_ATTRS, 3, sizeof(CC3GridVertex), b.verts.data(),
			               (unsigned)b.verts.size(), b.idx.data(), (unsigned)b.idx.size(), 2);
		}
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool CC3World::isActive()
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
	       TheSageAssetManager != nullptr && Sage::structuredGame(TheSageAssetManager->game());
}

Bool CC3World::renderParityOn()
{
	static const bool old = getenv("GGC_CC3_RENDER_PARITY_OLD") && getenv("GGC_CC3_RENDER_PARITY_OLD")[0] == '1';
	return !old;
}

Bool CC3World::isRenderingOverbright()
{
	return s_isRenderingOverbright ? TRUE : FALSE;
}

const float *CC3World::noCloudMultiplier()
{
	return s_noCloudMultiplier;
}

CC3World &CC3World::instance()
{
	static CC3World s_cc3;
	return s_cc3;
}

void CC3World::beginLoad(DataChunkInput &file) const
{
	RA3World::beginLoad(file);
	if (cc3WaterRenderOn())
		file.registerParser("GlobalWaterSettings", AsciiString::TheEmptyString, ParseCC3GlobalWaterSettingsChunk);
	if (renderParityOn())
	{
		s_isRenderingOverbright = false;
		s_noCloudMultiplier[0] = s_noCloudMultiplier[1] = s_noCloudMultiplier[2] = 1.0f;
		file.registerParser("GlobalLighting", AsciiString::TheEmptyString, ParseCC3GlobalLightingChunk);
		file.registerParser("PostEffectsChunk", AsciiString::TheEmptyString, ParseCC3PostEffectsChunk);
	}
}

Bool CC3World::usesFloatScene() const
{
	// CC3 1.9 IDA 0x0077318C (D3DFMT_A8R8G8B8 = 21): CC3 renders into an 8-bit [0,1] clamped gamma framebuffer.
	if (renderParityOn())
		return FALSE;
	return RA3World::usesFloatScene();
}

Bool CC3World::drawsPlacementGrid() const
{
	// CC3 1.9 IDA 0x7DEFEC / 0x7DDE79: CC3 & KW have no 30x30 placement grid tiles; buildability uses circular DecalCloud.
	if (cc3BuildPlacementOn())
		return FALSE;
	return RA3World::drawsPlacementGrid();
}

void CC3World::drawBlended(CameraClass &camera, Bool wholeScene) const
{
	if (wholeScene && cc3SelectionFeedbackOn())
		renderCC3SelectionDecals(&camera);
	RA3World::drawBlended(camera, wholeScene);
}

void CC3World::drawOutlines(CameraClass &camera) const
{
	// CC3 1.9 IDA 0x00BE19A8 / 0x00470ECB / 0x00470EE3 (E1 + E2): Tiberium series has zero 3D post-FX
	// silhouette outlines on hover or selection (hover only triggers the overhead health bar).
	if (cc3SelectionFeedbackOn())
		return;
	RA3World::drawOutlines(camera);
}

void CC3World::styleDragBox(Real &width, UnsignedInt &color) const
{
	// CC3 1.9 IDA 0x007D4CC5 (E2): 2.0f width, 0xBB3FF336 translucent green drag-selection rectangle.
	if (cc3SelectionFeedbackOn())
	{
		width = 2.0f;
		color = 0xBB3FF336u;
		return;
	}
	RA3World::styleDragBox(width, color);
}

void CC3World::buildEnvironmentLights(void *outEnv) const
{
	if (!renderParityOn())
	{
		RA3World::buildEnvironmentLights(outEnv);
		return;
	}
	if (!outEnv)
		return;
	RA3Render::Environment &env = *static_cast<RA3Render::Environment *>(outEnv);
	env.objects.count = env.terrain.count = env.terrainGamma.count = 0;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only ||
	    TheGlobalData->m_timeOfDay < TIME_OF_DAY_FIRST || TheGlobalData->m_timeOfDay >= TIME_OF_DAY_COUNT)
		return;
	// CC3 1.9 IDA 0x007488B1, 0x0081FD4D, 0x0081FE25 (E1 + E2): IsRenderingOverbright doubles light color in gamma space.
	const float overbright = isRenderingOverbright() ? 2.0f : 1.0f;
	auto lights = [overbright](const GlobalData::TerrainLighting *l, RA3Render::Lights &out, bool isTerrainLinear)
	{
		auto xform = [overbright, isTerrainLinear](Real c) -> float {
			if (c <= 0.0f)
				return 0.0f;
			const float scaled = c * overbright;
			return isTerrainLinear ? powf(scaled, 2.2f) : scaled;
		};
		out.ambient[0] = xform(l[0].ambient.red);
		out.ambient[1] = xform(l[0].ambient.green);
		out.ambient[2] = xform(l[0].ambient.blue);
		for (int i = 0; i < 3 && i < MAX_GLOBAL_LIGHTS; ++i)
		{
			out.color[i][0] = xform(l[i].diffuse.red);
			out.color[i][1] = xform(l[i].diffuse.green);
			out.color[i][2] = xform(l[i].diffuse.blue);
			const Real x = -l[i].lightPos.x, y = -l[i].lightPos.y, z = -l[i].lightPos.z;
			const Real len = sqrtf(x * x + y * y + z * z);
			out.direction[i][0] = len > 0 ? x / len : 0;
			out.direction[i][1] = len > 0 ? y / len : 0;
			out.direction[i][2] = len > 0 ? z / len : 1;
		}
		out.count = 3;
	};
	lights(TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay], env.objects, false);
	lights(TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay], env.terrain, true);
	lights(TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay], env.terrainGamma, false);
	if (RA3VisualSettings6::visualSettingsOn())
	{
		auto isZeroRig = [](const RA3Render::Lights &l) -> bool
		{
			float s = l.ambient[0] + l.ambient[1] + l.ambient[2];
			for (int i = 0; i < 3; ++i)
				s += l.color[i][0] + l.color[i][1] + l.color[i][2];
			return s <= 1e-5f;
		};
		auto applyRig = [overbright](const RA3VisualSettings6::LightingTimeGroupSpec &grp, RA3Render::Lights &out, bool isTerrainLinear)
		{
			if (grp.lights.empty())
				return;
			auto xform = [overbright, isTerrainLinear](float c) -> float {
				if (c <= 0.0f)
					return 0.0f;
				const float scaled = c * overbright;
				return isTerrainLinear ? powf(scaled, 2.2f) : scaled;
			};
			out.ambient[0] = xform(grp.lights[0].ambient[0]);
			out.ambient[1] = xform(grp.lights[0].ambient[1]);
			out.ambient[2] = xform(grp.lights[0].ambient[2]);
			for (int i = 0; i < 3; ++i)
			{
				if (i < (int)grp.lights.size())
				{
					const auto &src = grp.lights[i];
					out.color[i][0] = xform(src.diffuse[0]);
					out.color[i][1] = xform(src.diffuse[1]);
					out.color[i][2] = xform(src.diffuse[2]);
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
				applyRig(ls.currentObjectLighting, env.objects, false);
			if (isZeroRig(env.terrain) && !ls.terrainLightingGroups.empty())
				applyRig(ls.terrainLightingGroups[0], env.terrain, true);
		}
	}
}

void CC3World::applyPostEffectsGrade(const void *lookupAsset, const void *mapPostFx, UnsignedInt defaultCurve, Real exposure) const
{
	if (!renderParityOn())
	{
		RA3World::applyPostEffectsGrade(lookupAsset, mapPostFx, defaultCurve, exposure);
		return;
	}
	if (!mapPostFx)
		return;
	const RA3Terrain::MapPostEffects &fx = *static_cast<const RA3Terrain::MapPostEffects *>(mapPostFx);
	const Sage::Asset *lookup = static_cast<const Sage::Asset *>(lookupAsset);
	const UnsignedInt useCurve = getenv("GGC_RA3_CURVE") ? defaultCurve : RA3Render::CURVE_GAMMA;
	const float rawBloom = fx.valid && fx.bloom ? fx.bloomIntensity : 0.0f;
	// CC3 1.9 PostFX_Bloom.fx multiplies by BloomIntensity in both BlurU and BlurV (BloomIntensity^2) on a single
	// 256x256 A8R8G8B8 buffer (vs OpenCNC's 3 summed mip octaves H1 + M1 + L1).
	const float useBloom = (rawBloom * rawBloom) / 3.0f;
	RA3Render::setSceneGrade(lookup, fx.valid && fx.lookupTable ? fx.lookupBlend : 0.0f,
	                         useBloom, useCurve, exposure);
}

Real CC3World::decalChannelToScene(Real srgb01) const
{
	return renderParityOn() ? srgb01 : RA3World::decalChannelToScene(srgb01);
}

Bool CC3World::usesObjectLightsForTrackMarks() const
{
	return renderParityOn();
}

Bool CC3World::usesTerrainGammaLightsForEffect(const void *effect) const
{
	if (!renderParityOn() || !effect)
		return FALSE;
	const RA3FX::Effect *e = static_cast<const RA3FX::Effect *>(effect);
	for (unsigned i = 0; i < RA3FX::effectCountCC3; ++i)
		if (RA3FX::effectsCC3[i] == e)
			return TRUE;
	for (unsigned i = 0; i < RA3FX::effectCountKW; ++i)
		if (RA3FX::effectsKW[i] == e)
			return TRUE;
	return FALSE;
}

Bool CC3World::overridesPassGammaOutput(const void *effect, Bool gammaOut, Bool &outConvertToGamma) const
{
	if (!renderParityOn())
		return FALSE;
	bool nativeGamma = usesTerrainGammaLightsForEffect(effect) != FALSE;
	if (!nativeGamma && effect)
	{
		const RA3FX::Effect *e = static_cast<const RA3FX::Effect *>(effect);
		if (e->name)
		{
			for (const char *n : {"Decal", "CC3TiberiumRoot", "GPUParticleNormalMap", "GpuParticlePerpendicularBottom",
			                      "GpuParticlePerpendicularCenter", "Trail", "SwarmParticle"})
			{
				if (_stricmp(e->name, n) == 0)
				{
					nativeGamma = true;
					break;
				}
			}
		}
	}
	outConvertToGamma = (gammaOut && !nativeGamma) ? TRUE : FALSE;
	return TRUE;
}

const float *CC3World::getTerrainNoCloudMultiplier() const
{
	return renderParityOn() ? noCloudMultiplier() : nullptr;
}
