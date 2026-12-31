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

// ---------------------------------------------------------------------------
// RA3OrderFeedbackRender.cpp -- Renders SAGE 2.0 order streak lines
// (OrdersManager 0x005DACC0 / 0x005BF9E0 / 0x009A8D90 / 0x005FC660),
// order node decals (0x005F0970 / 0x005EA110), and UIDecalDestinationMarker
// (0x00A9D1C0 / 0x00A90DE0 / 0x00A846E0 / 0x008E5230) through RA3Render +
// SageW3D without WW3DAssetManager.
// ---------------------------------------------------------------------------

#include <windows.h>

#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/RA3/RA3OrderFeedbackRender.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageAssetManager.h"
#include "Common/SageW3D.h"
#include "GameClient/RA3OrderFeedback.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "WW3D2/camera.h"
#include "gfxprogram.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

struct StreakVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

static const RA3Render::Attribute STREAK_ATTRS[] = {
	{"POSITION0", VK8_ATTR_FLOAT3, offsetof(StreakVertex, position)},
	{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(StreakVertex, uv)},
	{"COLOR0", VK8_ATTR_FLOAT4, offsetof(StreakVertex, color)},
};

/// Smooth client animation clock for active destination marker (reset per spawnCount)
UnsignedInt s_lastMarkerSpawnCount = 0;
double s_lastMarkerSpawnSec = 0.0;

bool orderLineDashOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ORDER_LINE_DASH_OLD");
	return !(old != nullptr && old[0] == '1');
}

unsigned packMarkerColorRGB(const float c[3])
{
	float r = c[0] > 1.001f ? c[0] / 255.0f : c[0];
	float g = c[1] > 1.001f ? c[1] / 255.0f : c[1];
	float b = c[2] > 1.001f ? c[2] / 255.0f : c[2];
	r = std::max(0.0f, std::min(1.0f, r));
	g = std::max(0.0f, std::min(1.0f, g));
	b = std::max(0.0f, std::min(1.0f, b));
	const unsigned rb = static_cast<unsigned>(r * 255.0f + 0.5f) & 0xFFu;
	const unsigned gb = static_cast<unsigned>(g * 255.0f + 0.5f) & 0xFFu;
	const unsigned bb = static_cast<unsigned>(b * 255.0f + 0.5f) & 0xFFu;
	return (rb << 16) | (gb << 8) | bb;
}

/// 0x00A90DE0 + 0x00A846E0 + 0x00A847B0 + 0x008E5230 (E1): SCMoveHint destination confirmation arrow
void renderDestinationMarker(const RA3Render::View &view)
{
	const RA3OrderFeedback::DestinationMarkerState &mk = RA3OrderFeedback::destinationMarker();
	if (!mk.active || !RA3TacticalUIData::tacticalUIDataOn())
		return;
	const RA3TacticalUIData::DestinationMarkerData &dm = RA3TacticalUIData::destinationMarker();
	if (!dm.valid)
		return;

	const auto it = dm.byType.find(mk.type);
	const RA3TacticalUIData::DestinationMarkerRenderData &rd = (it != dm.byType.end()) ? it->second : dm.defaultRender;
	const std::string &modelName = !rd.model.empty() ? rd.model : dm.defaultRender.model;
	if (modelName.empty())
		return;

	const RA3Render::Model *model = RA3Render::model(modelName.c_str());
	if (!model)
		return;

	float ageSec = 0.0f;
	if (RA3OrderFeedback::orderLineFadeOn())
	{
		ageSec = std::max(0.0f, std::min(1.5f, RA3OrderFeedback::destinationMarkerAgeSeconds()));
	}
	else
	{
		const double nowSec = RA3Render::clientSeconds();
		if (mk.spawnCount != s_lastMarkerSpawnCount)
		{
			s_lastMarkerSpawnCount = mk.spawnCount;
			s_lastMarkerSpawnSec = nowSec - static_cast<double>(RA3OrderFeedback::destinationMarkerAgeSeconds());
		}
		ageSec = static_cast<float>(std::max(0.0, std::min(1.5, nowSec - s_lastMarkerSpawnSec)));
	}

	const std::vector<const Sage::W3DAnimationData *> anims = RA3Render::animationsFor(*model);
	const Sage::W3DAnimationData *anim = anims.empty() ? nullptr : anims[0];
	float animFrame = 0.0f;
	if (anim && anim->frameCount > 1)
	{
		const float fps = anim->frameRate > 0 ? static_cast<float>(anim->frameRate) : 30.0f;
		// 0x00A90DE0: Fade_clamp(..., 0.0, 2) -> ANIM_MODE_ONCE clamped to [0, frameCount - 1]
		animFrame = std::min(static_cast<float>(anim->frameCount - 1), ageSec * fps);
	}

	RA3Render::Xform worldXf;
	worldXf.t[0] = mk.pos.x;
	worldXf.t[1] = mk.pos.y;
	worldXf.t[2] = mk.pos.z + rd.zBias;

	static RA3Render::Pose pose;
	RA3Render::pose(*model, worldXf, anim, animFrame, nullptr, 0, pose);

	RA3Render::View modelView = view;
	modelView.time = RA3Render::effectTime();
	const unsigned teamRGB = packMarkerColorRGB(rd.color);
	RA3Render::draw(*model, pose, modelView, teamRGB, false, RA3Render::ALL_PARTS, nullptr);
}

void buildCameraRibbonQuad(const float a[3], const float b[3], float width, const float eye[3], float out[4][3])
{
	const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
	const float m[3] = {(a[0] + b[0]) * 0.5f - eye[0], (a[1] + b[1]) * 0.5f - eye[1], (a[2] + b[2]) * 0.5f - eye[2]};
	float s[3] = {
		d[1] * m[2] - d[2] * m[1],
		d[2] * m[0] - d[0] * m[2],
		d[0] * m[1] - d[1] * m[0]
	};
	float len = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
	if (len < 1e-6f)
	{
		s[0] = -d[1];
		s[1] = d[0];
		s[2] = 0.0f;
		len = sqrtf(s[0] * s[0] + s[1] * s[1]);
		if (len < 1e-6f)
		{
			s[0] = 1.0f;
			s[1] = 0.0f;
			len = 1.0f;
		}
	}
	const float scale = (width * 0.5f) / len;
	for (int k = 0; k < 3; ++k)
	{
		const float off = s[k] * scale;
		out[0][k] = a[k] - off;
		out[1][k] = a[k] + off;
		out[2][k] = b[k] + off;
		out[3][k] = b[k] - off;
	}
}

/// 0x005F0970 (E1): node decal type 0..3 -> OrdersManagerData::shadows[3, 2, 1, 0]
const RA3GlobalSettings1C::ShadowInfoData *nodeShadowForType(const RA3GlobalSettings1C::OrdersManagerData &oms, Int decalType)
{
	switch (decalType)
	{
		case RA3OrderFeedback::NODE_PENDING_START: return &oms.shadows[3];
		case RA3OrderFeedback::NODE_PENDING_NODE:  return &oms.shadows[2];
		case RA3OrderFeedback::NODE_PATROL_START:  return &oms.shadows[1];
		case RA3OrderFeedback::NODE_PATROL_NODE:   return &oms.shadows[0];
		default: return nullptr;
	}
}

void renderNodeDecalList(const RA3Render::View &view, const RA3GlobalSettings1C::OrdersManagerData &oms,
                         const std::vector<RA3OrderFeedback::OrderNodeDecal> &decals, float linR, float linG, float linB)
{
	if (decals.empty() || !TheTerrainLogic)
		return;
	static std::vector<StreakVertex> verts;
	static std::vector<uint16_t> indices;
	const int kSteps = 4;

	for (const RA3OrderFeedback::OrderNodeDecal &nd : decals)
	{
		const RA3GlobalSettings1C::ShadowInfoData *sh = nodeShadowForType(oms, nd.decalType);
		if (!sh || !sh->present || sh->texture.isEmpty())
			continue;
		const float opacity = std::max(0.0f, std::min(1.0f, sh->opacityPeak * nd.alpha));
		if (opacity <= 0.001f)
			continue;
		const Sage::Asset *texAsset = SageAssetManager::findAny("Texture", sh->texture.str());
		const unsigned long long vkTex = texAsset ? RA3Render::assetTexture(texAsset) : 0;
		if (!vkTex)
			continue;

		const float halfX = (sh->sizeX > 0.1f ? sh->sizeX : 12.0f) * 0.5f;
		const float halfY = (sh->sizeY > 0.1f ? sh->sizeY : halfX * 2.0f) * 0.5f;
		const bool isAdd = (sh->type == 4 || sh->type == 6); // ADDITIVE_DECAL / ADDITIVE_DECAL_DYNAMIC
		const float cr = sh->useHouseColor ? linR : 1.0f;
		const float cg = sh->useHouseColor ? linG : 1.0f;
		const float cb = sh->useHouseColor ? linB : 1.0f;
		const float rgbMul = isAdd ? opacity : 1.0f;

		verts.clear();
		indices.clear();
		for (int j = 0; j <= kSteps; ++j)
		{
			for (int i = 0; i <= kSteps; ++i)
			{
				const float u = static_cast<float>(i) / static_cast<float>(kSteps);
				const float w = static_cast<float>(j) / static_cast<float>(kSteps);
				const float wx = nd.pos.x + sh->offsetX + (u * 2.0f - 1.0f) * halfX;
				const float wy = nd.pos.y + sh->offsetY + (w * 2.0f - 1.0f) * halfY;
				Real wz = TheTerrainLogic->getGroundHeight(wx, wy);
				Real seaZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(wx, wy, &seaZ) && seaZ > wz)
					wz = seaZ;
				StreakVertex sv;
				sv.position[0] = wx;
				sv.position[1] = wy;
				sv.position[2] = wz + 0.55f;
				sv.uv[0] = u;
				sv.uv[1] = 1.0f - w;
				sv.color[0] = cr * rgbMul;
				sv.color[1] = cg * rgbMul;
				sv.color[2] = cb * rgbMul;
				sv.color[3] = opacity;
				verts.push_back(sv);
			}
		}
		for (int j = 0; j < kSteps; ++j)
		{
			for (int i = 0; i < kSteps; ++i)
			{
				const uint16_t a = static_cast<uint16_t>(j * (kSteps + 1) + i);
				const uint16_t b = static_cast<uint16_t>(a + 1);
				const uint16_t d = static_cast<uint16_t>(a + kSteps + 1);
				const uint16_t e = static_cast<uint16_t>(d + 1);
				const uint16_t quad[6] = {a, b, e, a, e, d};
				indices.insert(indices.end(), quad, quad + 6);
			}
		}

		RA3Render::EffectDraw fx;
		if (fx.begin("Decal", isAdd ? "Add" : "Alpha", view))
		{
			fx.setMatrix("World", RA3Render::Mat::identity(), 3);
			fx.setMatrix("WorldViewProjection", view.viewProj, 4);
			fx.texture("BaseSampler", vkTex);
			fx.drawClient(STREAK_ATTRS, 3, sizeof(StreakVertex), verts.data(),
			              static_cast<unsigned>(verts.size()), indices.data(),
			              static_cast<unsigned>(indices.size()), 2);
		}
	}
}

/// 0x005DACC0 + 0x009B0F50 (RAU 0x009C4AF0) + 0x005BF9E0 + 0x009A8D90 + 0x005FC660 + 0x005EA080 (E1/E2):
/// LineRenderers rawShader = 6 (dword_D0786C[6] = "AlphaNoDepthTest"), width = ls.width,
/// tileCount = length / ls.textureTileSize, vScrollRate = ls.vOffsetRate / sec.
void renderOrderLinesAndDecals(const RA3Render::View &view)
{
	const RA3GlobalSettings1C::OrdersManagerData &oms = RA3GlobalSettings1C::ordersManagerData();
	if (!oms.loaded)
		return;

	const std::vector<RA3OrderFeedback::OrderNodeDecal> &actDecals = RA3OrderFeedback::activeNodeDecals();
	const std::vector<RA3OrderFeedback::OrderNodeDecal> &fadDecals = RA3OrderFeedback::fadingNodeDecals();
	if (!actDecals.empty() || !fadDecals.empty())
	{
		float linR = 1.0f, linG = 1.0f, linB = 1.0f;
		if (const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr)
		{
			const unsigned house = static_cast<unsigned>(me->getPlayerColor()) & 0xFFFFFFu;
			const W3DWorldExtension &world = W3DWorldExtension::get();
			linR = world.decalChannelToScene(((house >> 16) & 0xFFu) / 255.0f);
			linG = world.decalChannelToScene(((house >> 8) & 0xFFu) / 255.0f);
			linB = world.decalChannelToScene((house & 0xFFu) / 255.0f);
		}
		renderNodeDecalList(view, oms, fadDecals, linR, linG, linB);
		renderNodeDecalList(view, oms, actDecals, linR, linG, linB);
	}

	const std::vector<RA3OrderFeedback::OrderLineSegment> &fading = RA3OrderFeedback::fadingLines();
	const std::vector<RA3OrderFeedback::OrderLineSegment> &pending = RA3OrderFeedback::pendingNewLines();
	const std::vector<RA3OrderFeedback::OrderLineSegment> &active = RA3OrderFeedback::activeLines();
	if (fading.empty() && pending.empty() && active.empty())
		return;

	const bool dashOn = orderLineDashOn();
	const double nowSec = RA3Render::clientSeconds();
	static std::vector<StreakVertex> verts;
	static std::vector<uint32_t> indices;

	for (Int lt = 0; lt < RA3OrderFeedback::LINE_TYPE_COUNT; ++lt)
	{
		const RA3GlobalSettings1C::LineSettingData &ls = oms.lines[lt];
		if (ls.texture.isEmpty() || ls.width <= 0.01f)
			continue;

		verts.clear();
		indices.clear();
		const float tileSize = ls.textureTileSize > 0.01f ? ls.textureTileSize : 1.0f;
		float vScroll = static_cast<float>(fmod(nowSec * static_cast<double>(ls.vOffsetRate), 1.0));
		if (vScroll < 0.0f)
			vScroll += 1.0f;

		auto appendList = [&](const std::vector<RA3OrderFeedback::OrderLineSegment> &list, bool forceFullAlpha)
		{
			for (const RA3OrderFeedback::OrderLineSegment &seg : list)
			{
				if (seg.lineType != lt)
					continue;
				const float alpha = forceFullAlpha ? 1.0f : std::max(0.0f, std::min(1.0f, seg.alpha));
				if (alpha <= 0.001f)
					continue;
				const float a[3] = {seg.start.x, seg.start.y, seg.start.z};
				const float b[3] = {seg.target.x, seg.target.y, seg.target.z};
				const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
				const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
				if (dist < 0.5f)
					continue;

				float corners[4][3];
				buildCameraRibbonQuad(a, b, ls.width, view.eye, corners);
				// 0x005F0C80 + 0x005FC330 + 0x009A8D90 (E1): point 0 is target (V = vScroll), point 1 is start (V = vScroll + dist / tileSize)
				const float v0 = dashOn ? (vScroll + dist / tileSize) : (-vScroll);
				const float v1 = dashOn ? vScroll : (v0 + dist / tileSize);
				const float uvs[4][2] = {{0.0f, v0}, {1.0f, v0}, {1.0f, v1}, {0.0f, v1}};
				// 0x009A5DD0 + 0x005BF9E0 (E1): streak RGB defaults to 1.0f and +24 sets vertex alpha for AlphaNoDepthTest
				const float rgb = dashOn ? 1.0f : alpha;

				const uint32_t base = static_cast<uint32_t>(verts.size());
				for (int c = 0; c < 4; ++c)
				{
					StreakVertex sv;
					sv.position[0] = corners[c][0];
					sv.position[1] = corners[c][1];
					sv.position[2] = corners[c][2];
					sv.uv[0] = uvs[c][0];
					sv.uv[1] = uvs[c][1];
					sv.color[0] = rgb;
					sv.color[1] = rgb;
					sv.color[2] = rgb;
					sv.color[3] = alpha;
					verts.push_back(sv);
				}
				const uint32_t quad[6] = {base, base + 1, base + 2, base, base + 2, base + 3};
				indices.insert(indices.end(), quad, quad + 6);
			}
		};

		appendList(fading, false);
		appendList(pending, true);
		appendList(active, true);
		if (indices.empty())
			continue;

		const Sage::Asset *texAsset = SageAssetManager::findAny("Texture", ls.texture.str());
		const unsigned long long vkTex = texAsset ? RA3Render::assetTexture(texAsset) : 0;
		if (!vkTex)
			continue;

		RA3Render::View lineView = view;
		lineView.time = RA3Render::effectTime();
		RA3Render::EffectDraw fx;
		// 0x005DACC0 + 0x009B0F50 (E1/E2): v2[1] = 6 -> dword_D0786C[6] = "AlphaNoDepthTest"
		if (!fx.begin("LineRenderers", dashOn ? "AlphaNoDepthTest" : "AdditiveNoDepthTest", lineView))
			continue;
		fx.setMatrix("Projection", view.viewProj, 4);
		fx.texture("WW3D.MiscTexture", vkTex);
		fx.drawClient(STREAK_ATTRS, 3, sizeof(StreakVertex), verts.data(),
		              static_cast<unsigned>(verts.size()), indices.data(),
		              static_cast<unsigned>(indices.size()), 4);
	}
}

} // namespace

namespace RA3OrderFeedbackRender
{

void reset()
{
	s_lastMarkerSpawnCount = 0;
	s_lastMarkerSpawnSec = 0.0;
	RA3OrderFeedback::reset();
}

void render(CameraClass *camera)
{
	if (!camera || !RA3Render::ready() || !RA3OrderFeedback::orderFeedbackOn())
		return;

	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);

	renderDestinationMarker(view);
	renderOrderLinesAndDecals(view);
}

} // namespace RA3OrderFeedbackRender
