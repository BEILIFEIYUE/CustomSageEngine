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
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceLevelTemplate.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/CC3World.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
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

		// 0x00785155 -> 0x005EE476: house color tint
		const unsigned house = ((unsigned)obj->getIndicatorColor() & 0xFFFFFFu);
		const float linR = powf(((house >> 16) & 0xFFu) / 255.0f, 2.2f);
		const float linG = powf(((house >> 8) & 0xFFu) / 255.0f, 2.2f);
		const float linB = powf((house & 0xFFu) / 255.0f, 2.2f);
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
