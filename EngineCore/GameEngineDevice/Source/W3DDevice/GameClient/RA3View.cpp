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

// RA3View.cpp -- Standalone SAGE 2.0 tactical view and Red Alert 3 (1.12) IDA camera engine.
// Completely decoupled from Generals Zero Hour's W3DView.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <windows.h>

#include "Lib/BaseType.h"

#include "Common/AudioEventInfo.h"
#include "Common/BuildAssistant.h"
#include "Common/Dict.h"
#include "Common/FramePacer.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Module.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Tutorial.h"
#include "Common/Radar.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "Common/ThingSort.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"

#include "GameClient/ClientRandomValue.h"
#include "GameClient/Color.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Line2D.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3ViewControls.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/Shell.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"

#include "W3DDevice/Common/W3DConvert.h"
#include "W3DDevice/GameClient/CameraShakeSystem.h"
#include "W3DDevice/GameClient/CC3View.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3View.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"

#include "WW3D2/Renderer.h"
#include "WW3D2/camera.h"
#include "WW3D2/gfxrenderer.h"
#include "WW3D2/light.h"
#include "WW3D2/predlod.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/ww3d.h"
#include "WWMath/quat.h"
#include "gfxprogram.h"
#include "gfxx.h"

extern Real TheW3DFrameLengthInMsec;

namespace
{

constexpr Real kLegacyDrawableOverscan = 75.0f;
constexpr Real kLegacyTerrainSampleSize = MAP_XY_FACTOR * 4.0f;
constexpr Real kLegacyNearZ = MAP_XY_FACTOR;
constexpr Real kRA3NearZ112 = 10.0f; // 0x5EB2F0: NearZ = 10.0f
constexpr Real kRA3PitchDeltaLimitRad112 = 0.62831855f; // 0x51CA20: +-36 deg (PI/5)
constexpr Real kRA3DegToRad112 = 0.017453292f; // 0x5BCB90 / 0x5B99A0
constexpr Real kRA3DefaultFovRad112 = 0.87266463f; // 0x523690 / 0x5EC690: 50 deg
constexpr Real kRA3OffsetDistFactor112 = 1.642665f; // 0x5BCB90: maxHeight * 1.642665

void normAngle112(Real &angle)
{
	// 0x5B94A0 / 0x5EC4E0: out of [-10*PI, +10*PI] resets to 0.0, else wraps into [-PI, +PI].
	if (angle < -31.415928f || angle > 31.415928f)
	{
		angle = 0.0f;
		return;
	}
	while (angle < -3.1415927f)
		angle += 6.2831855f;
	while (angle > 3.1415927f)
		angle -= 6.2831855f;
}

Bool readWorldDictReal(const char *keyName, Real &outVal)
{
	Dict *wd = MapObject::getWorldDict();
	if (!wd || !TheNameKeyGenerator)
		return FALSE;
	Bool exists = FALSE;
	const NameKeyType k = TheNameKeyGenerator->nameToKey(keyName);
	const Real val = wd->getReal(k, &exists);
	if (exists)
		outVal = val;
	return exists;
}

/// CSE_RA3_CAMERA_OLD=1: legacy pre-V2 camera toggle preserved for o-mode compatibility.
Bool cameraOldEnv()
{
	const char *e = CSE_LOGIC_ENV("CSE_RA3_CAMERA_OLD");
	return e != nullptr && e[0] == '1';
}

Real drawableOverscan()
{
	static const Real s_overscan = [] {
		const char *e = getenv("CSE_RA3_OVERSCAN");
		return e ? static_cast<Real>(atof(e)) : 150.0f;
	}();
	return s_overscan;
}

Bool viewRegionWanted()
{
	static const Int s_wanted = [] {
		const char *e = getenv("CSE_RA3_VIEWREGION");
		return (e && e[0] == '0') ? 0 : 1;
	}();
	return s_wanted != 0;
}

// 2D segment intersection for 0x85CAE0 polygon camera constraint clamping.
Bool intersectSegments2D(const Coord2D &p0, const Coord2D &p1,
                         const Coord2D &q0, const Coord2D &q1,
                         Coord2D &outHit)
{
	const Real rX = p1.x - p0.x;
	const Real rY = p1.y - p0.y;
	const Real sX = q1.x - q0.x;
	const Real sY = q1.y - q0.y;
	const Real denom = rX * sY - rY * sX;
	if (std::fabs(denom) < 1e-6f)
		return FALSE;
	const Real qpX = q0.x - p0.x;
	const Real qpY = q0.y - p0.y;
	const Real t = (qpX * sY - qpY * sX) / denom;
	const Real u = (qpX * rY - qpY * rX) / denom;
	if (t < 0.0f || t > 1.0f || u < 0.0f || u > 1.0f)
		return FALSE;
	outHit.x = p0.x + t * rX;
	outHit.y = p0.y + t * rY;
	return TRUE;
}

Bool pointInTriggerFloat(const PolygonTrigger *trig, Real x, Real y)
{
	if (!trig)
		return TRUE;
	ICoord3D pt;
	pt.x = REAL_TO_INT_FLOOR(x + 0.5f);
	pt.y = REAL_TO_INT_FLOOR(y + 0.5f);
	pt.z = 0;
	return trig->pointInTrigger(pt);
}

void drawDrawableCallback(Drawable *draw, void *)
{
	draw->draw();
}

struct RA3ViewRing
{
	Region3D inner;
	const CameraClass *camera;
};

void drawInRingCallback(Drawable *draw, void *userData)
{
	const RA3ViewRing &ring = *static_cast<const RA3ViewRing *>(userData);
	const Coord3D &p = *draw->getPosition();
	const Bool inner = p.x >= ring.inner.lo.x && p.x <= ring.inner.hi.x &&
	                   p.y >= ring.inner.lo.y && p.y <= ring.inner.hi.y;
	if (inner || RA3ModelDraw::mayShow(draw, *ring.camera))
		draw->draw();
}

void drawTerrainNormalOverlay(Drawable *draw)
{
	if (!TheTerrainLogic || !TheTacticalView || !TheDisplay)
		return;
	const UnsignedInt color = GameMakeColor(255, 255, 0, 255);
	Coord3D pos = *draw->getPosition();
	Coord3D normal;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y, &normal);
	constexpr Real kNormLen = 20.0f;
	normal.x = pos.x + normal.x * kNormLen;
	normal.y = pos.y + normal.y * kNormLen;
	normal.z = pos.z + normal.z * kNormLen;
	ICoord2D start, end;
	TheTacticalView->worldToScreen(&pos, &start);
	TheTacticalView->worldToScreen(&normal, &end);
	TheDisplay->drawLine(start.x, start.y, end.x, end.y, 1.0f, color);
}

void drawablePostDrawCallback(Drawable *draw, void *)
{
	if (!TheTacticalView || !TheGameClient)
		return;
	const Real fxPitch = TheTacticalView->getFXPitch();
	if (draw->isDrawableEffectivelyHidden() || fxPitch < 0.0f)
		return;

	Object *obj = draw->getObject();
	const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();
#if ENABLE_CONFIGURABLE_SHROUD
	const ObjectShroudStatus ss = (!obj || !TheGlobalData->m_shroudOn)
		? OBJECTSHROUD_CLEAR
		: obj->getShroudedStatus(localPlayerIndex);
#else
	const ObjectShroudStatus ss = (!obj) ? OBJECTSHROUD_CLEAR : obj->getShroudedStatus(localPlayerIndex);
#endif
	if (ss > OBJECTSHROUD_PARTIAL_CLEAR)
		return;

	draw->drawIconUI();

	if (TheGlobalData && TheGlobalData->m_showTerrainNormals)
		drawTerrainNormalOverlay(draw);

	TheGameClient->incrementRenderedObjectCount();
}

/// 0x520490 (E1): on-screen visibility query using neutral View::get3DCamera().
bool isInView(const Drawable *draw)
{
	static const Int s_garrisoned = RA3WeaponStatuses::statusIndex("INSIDE_GARRISON");
	const Object *obj = draw->getObject();
	const View *view = TheTacticalView;
	if (obj == nullptr || view == nullptr || view->get3DCamera() == nullptr)
		return false;
	if (draw->isDrawableEffectivelyHidden() && !(s_garrisoned >= 0 && RA3WeaponStatuses::isOn(obj, s_garrisoned)))
		return false;
	const Coord3D *at = draw->getPosition();
	const Vector3 centre(at->x, at->y, at->z);
	const Real reach = obj->getGeometryInfo().getBoundingSphereRadius() + 25.0f;
	const FrustumClass &frustum = view->get3DCamera()->Get_Frustum();
	for (int side = 1; side <= 4; ++side)
		if (Vector3::Dot_Product(frustum.Planes[side].N, centre) - frustum.Planes[side].D >= reach)
			return false;
	return true;
}

const bool s_inViewKnown = (RA3AudioSettings4::setOnScreenQuery(isInView), true);

} // namespace

// =================================================================================================
// RA3View::CameraMapConfig112 (IDA 0xC0A1F8: 0x5B7140..0x5B7280, 0x5BCB90, 0x5BCC50, 0x5BCDE0)
// =================================================================================================

void RA3View::CameraMapConfig112::refresh()
{
	const SageCameraSettings &cam = SageCameraSettings::get();
	const Bool hasSettings = cam.isLoaded();

	m_minHeight = hasSettings ? cam.m_minHeight : (TheGlobalData ? TheGlobalData->m_minCameraHeight : 350.0f);
	m_maxHeight = hasSettings ? cam.m_maxHeight : (TheGlobalData ? TheGlobalData->m_maxCameraHeight : 550.0f);
	m_pitchAngle = hasSettings ? cam.m_pitchAngle : (TheGlobalData ? TheGlobalData->m_cameraPitch : 52.5f);
	m_yawAngle = hasSettings ? cam.m_yawAngle : (TheGlobalData ? TheGlobalData->m_cameraYaw : 0.0f);
	m_scrollSpeedScalar = hasSettings ? cam.m_scrollSpeedScalar : 1.0f;

	// 0x5B7140..0x5B7240: per-map WorldInfo overrides ("cameraMinHeight", "cameraMaxHeight",
	// "cameraPitchAngle", "cameraYawAngle", "cameraScrollSpeedScalar").
	readWorldDictReal("cameraMinHeight", m_minHeight);
	readWorldDictReal("cameraMaxHeight", m_maxHeight);
	readWorldDictReal("cameraPitchAngle", m_pitchAngle);
	readWorldDictReal("cameraYawAngle", m_yawAngle);
	readWorldDictReal("cameraScrollSpeedScalar", m_scrollSpeedScalar);

	// Optional test harness override RA3_CAMERA=<pitch>,<maxHeight>.
	if (const char *envCam = getenv("RA3_CAMERA"))
	{
		Real envPitch = 0.0f, envHeight = 0.0f;
		if (sscanf(envCam, "%f,%f", &envPitch, &envHeight) == 2 && envPitch > 1.0f && envHeight > 10.0f)
		{
			m_pitchAngle = envPitch;
			m_maxHeight = envHeight;
			if (m_minHeight > m_maxHeight)
				m_minHeight = m_maxHeight;
		}
	}

	// 0x5B7280: useNewPitchMath is FALSE only for exact legacy Generals tuple (37.5, 0.0, 120.0, 300.0).
	m_useNewPitchMath = !(m_pitchAngle == 37.5f &&
	                      m_yawAngle == 0.0f &&
	                      m_minHeight == 120.0f &&
	                      m_maxHeight == 300.0f);
}

void RA3View::CameraMapConfig112::computeCameraOffset(Coord3D *outOffset, Real *outDefaultAngle) const
{
	// 0x5BCB90:
	if (m_useNewPitchMath)
	{
		if (outOffset)
		{
			const double dist = static_cast<double>(m_maxHeight) * static_cast<double>(kRA3OffsetDistFactor112);
			const Real pitchRad = m_pitchAngle * kRA3DegToRad112;
			outOffset->x = 0.0f;
			outOffset->y = static_cast<Real>(-(std::cos(pitchRad) * dist));
			outOffset->z = static_cast<Real>(dist * std::sin(pitchRad));
		}
		if (outDefaultAngle)
			*outDefaultAngle = m_yawAngle * kRA3DegToRad112;
	}
	else
	{
		if (outOffset)
		{
			constexpr double kDegToRad64 = 0.01745329300562541;
			outOffset->z = m_maxHeight;
			const double offY = -(static_cast<double>(m_maxHeight) / std::tan(static_cast<double>(m_pitchAngle) * kDegToRad64));
			outOffset->y = static_cast<Real>(offY);
			outOffset->x = static_cast<Real>(-(offY * std::tan(kDegToRad64 * static_cast<double>(m_yawAngle))));
		}
		if (outDefaultAngle)
			*outDefaultAngle = 0.0f;
	}
}

Bool RA3View::CameraMapConfig112::bindPolygonConstraint(const AsciiString &triggerName, Coord3D *ioPos)
{
	// 0x5BCC50: look up polygon trigger by name; if ioPos is outside, seed m_lastValidPos from trigger center and clamp.
	m_polyTrigger = TheTerrainLogic ? TheTerrainLogic->getTriggerAreaByName(triggerName) : PolygonTrigger::getPolygonTriggerByName(triggerName);
	if (!m_polyTrigger || !ioPos)
		return FALSE;

	if (pointInTriggerFloat(m_polyTrigger, ioPos->x, ioPos->y))
	{
		m_lastValidPos = *ioPos;
		return FALSE;
	}

	m_polyTrigger->getCenterPoint(&m_lastValidPos);
	clampToPolygonConstraint(ioPos);
	return TRUE;
}

Bool RA3View::CameraMapConfig112::clampToPolygonConstraint(Coord3D *ioPos)
{
	// 0x5BCDE0 + 0x85CAE0: clamp segment from m_lastValidPos -> *ioPos against polygon edges with 0.1 inward nudge + 0.4 slide.
	if (!m_polyTrigger || !ioPos)
		return FALSE;

	const Int nPts = m_polyTrigger->getNumPoints();
	if (nPts < 3)
		return FALSE;

	if (pointInTriggerFloat(m_polyTrigger, ioPos->x, ioPos->y))
	{
		m_lastValidPos = *ioPos;
		return TRUE;
	}

	if (!pointInTriggerFloat(m_polyTrigger, m_lastValidPos.x, m_lastValidPos.y))
	{
		*ioPos = m_lastValidPos;
		return FALSE;
	}

	const Coord2D from = { m_lastValidPos.x, m_lastValidPos.y };
	const Coord2D to = { ioPos->x, ioPos->y };
	const Real moveDX = to.x - from.x;
	const Real moveDY = to.y - from.y;

	Coord2D hit = { 0.0f, 0.0f };
	Coord2D edgeA = { 0.0f, 0.0f };
	Coord2D edgeB = { 0.0f, 0.0f };
	Bool foundHit = FALSE;
	Real bestDistSqr = 1e30f;

	for (Int i = 0; i < nPts; ++i)
	{
		const Int prev = (i == 0) ? (nPts - 1) : (i - 1);
		const ICoord3D *pi = m_polyTrigger->getPoint(i);
		const ICoord3D *pp = m_polyTrigger->getPoint(prev);
		const Coord2D a = { static_cast<Real>(pi->x), static_cast<Real>(pi->y) };
		const Coord2D b = { static_cast<Real>(pp->x), static_cast<Real>(pp->y) };
		Coord2D candHit;
		if (intersectSegments2D(a, b, from, to, candHit))
		{
			const Real d2 = sqr(candHit.x - from.x) + sqr(candHit.y - from.y);
			if (!foundHit || d2 < bestDistSqr)
			{
				foundHit = TRUE;
				bestDistSqr = d2;
				hit = candHit;
				edgeA = a;
				edgeB = b;
			}
		}
	}

	if (!foundHit)
	{
		*ioPos = m_lastValidPos;
		return FALSE;
	}

	const Real eX = edgeB.x - edgeA.x;
	const Real eY = edgeB.y - edgeA.y;
	Real nX = eY;
	Real nY = -eX;
	const Real nLenSqr = nX * nX + nY * nY;
	if (nLenSqr > 0.0f)
	{
		const Real invN = 1.0f / std::sqrt(nLenSqr);
		nX *= invN;
		nY *= invN;
	}
	const Real side = (from.y - edgeA.y) * eX - eY * (from.x - edgeA.x);
	if (side > 0.0f)
	{
		nX = -nX;
		nY = -nY;
	}

	Coord3D nudged = { hit.x + nX * 0.1f, hit.y + nY * 0.1f, ioPos->z };
	if (!pointInTriggerFloat(m_polyTrigger, nudged.x, nudged.y))
	{
		*ioPos = m_lastValidPos;
		return FALSE;
	}

	// 0x85CAE0 (a5 == 1): slide 0.4 * remaining distance along the edge if still inside polygon.
	Real slideX = eX;
	Real slideY = eY;
	if (slideX * moveDX + slideY * moveDY < 0.0f)
	{
		slideX = -slideX;
		slideY = -slideY;
	}
	const Real slideLen = std::sqrt(slideX * slideX + slideY * slideY);
	const Real totalDist = std::sqrt(moveDX * moveDX + moveDY * moveDY);
	const Real hitDist = std::sqrt(sqr(nudged.x - from.x) + sqr(nudged.y - from.y));
	const Real remDist = totalDist - hitDist;
	if (slideLen > 1e-5f && remDist > 0.1f)
	{
		const Real step = remDist * 0.40000001f / slideLen;
		const Coord3D slid = { nudged.x + slideX * step, nudged.y + slideY * step, ioPos->z };
		if (pointInTriggerFloat(m_polyTrigger, slid.x, slid.y))
			nudged = slid;
	}

	*ioPos = nudged;
	m_lastValidPos = nudged;
	return TRUE;
}

// =================================================================================================
// RA3View::SmoothedHeightMap112 (IDA 0x540860 + 0x522AB0 + 0x85B9D0)
// =================================================================================================

void RA3View::SmoothedHeightMap112::clear()
{
	m_cells.clear();
	m_gridW = 0;
	m_gridH = 0;
	m_cellSize = 40.0f;
	m_borderWorld = 0.0f;
	m_ready = FALSE;
}

void RA3View::SmoothedHeightMap112::buildForCurrentMap(const RA3View *owner)
{
	clear();
	WorldHeightMap *map = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
	if (!map || !TheTerrainLogic)
		return;

	Real smoothness = SageCameraSettings::get().isLoaded()
		? SageCameraSettings::get().m_heightMapSmoothnessScalar
		: 1.0f;
	readWorldDictReal("cameraMapHeightSmoothnessScalar", smoothness);

	// 0x540860: smoothness == 0.0 disables smoothed camera heightmap (falls back to 5-pt max 0x5C2930).
	if (smoothness == 0.0f)
		return;

	Real minClamp = -9999999.0f;
	Real maxClamp = 9999999.0f;
	readWorldDictReal("cameraGroundMinHeight", minClamp);
	readWorldDictReal("cameraGroundMaxHeight", maxClamp);
	if (minClamp > maxClamp)
		std::swap(minClamp, maxClamp);

	const Int mapW = map->getXExtent();
	const Int mapH = map->getYExtent();
	const Int border = map->getBorderSizeInline();
	if (mapW <= 0 || mapH <= 0)
		return;

	m_gridW = (mapW + 3) / 4;
	m_gridH = (mapH + 3) / 4;
	m_cellSize = 40.0f;
	m_borderWorld = static_cast<Real>(border) * 10.0f;
	m_cells.assign(static_cast<size_t>(m_gridW * m_gridH), 0.0f);

	for (Int gy = 0; gy < m_gridH; ++gy)
	{
		for (Int gx = 0; gx < m_gridW; ++gx)
		{
			Real cellMax = 0.0f; // 0x540860: v17 initialized to 0.0f
			for (Int dy = 0; dy < 4; ++dy)
			{
				const Int iy = gy * 4 + dy;
				if (iy >= mapH)
					break;
				const Real wy = static_cast<Real>(iy - border) * 10.0f;
				for (Int dx = 0; dx < 4; ++dx)
				{
					const Int ix = gx * 4 + dx;
					if (ix >= mapW)
						break;
					const Real wx = static_cast<Real>(ix - border) * 10.0f;
					Real h = owner ? owner->sampleCameraSurfaceHeight(wx, wy) : RA3View::sampleSurfaceHeight112(wx, wy);
					if (h < minClamp)
						h = minClamp;
					else if (h > maxClamp)
						h = maxClamp;
					if (h > cellMax)
						cellMax = h;
				}
			}
			m_cells[static_cast<size_t>(gx + gy * m_gridW)] = cellMax;
		}
	}

	// 0x540860: iterative 8-neighbor slope relaxation (cardinal drop = 0.6 * cellSize * smoothness,
	// diagonal drop = 1.4 * cardinal), up to max(gridW, gridH) passes while any cell rises.
	const Int maxPasses = std::max(m_gridW, m_gridH);
	const Real baseDrop = (m_cellSize * smoothness) * 0.60000002f;
	for (Int pass = 0; pass < maxPasses; ++pass)
	{
		Bool changed = FALSE;
		for (Int x = 0; x < m_gridW; ++x)
		{
			for (Int y = 0; y < m_gridH; ++y)
			{
				Real &dst = m_cells[static_cast<size_t>(x + y * m_gridW)];
				for (Int nx = x - 1; nx <= x + 1; ++nx)
				{
					if (nx < 0 || nx >= m_gridW)
						continue;
					for (Int ny = y - 1; ny <= y + 1; ++ny)
					{
						if (ny < 0 || ny >= m_gridH)
							continue;
						const Real drop = (nx != x && ny != y) ? (baseDrop * 1.4f) : baseDrop;
						const Real cand = m_cells[static_cast<size_t>(nx + ny * m_gridW)] - drop;
						if (cand > dst)
						{
							dst = cand;
							changed = TRUE;
						}
					}
				}
			}
		}
		if (!changed)
			break;
	}

	m_ready = TRUE;
}

Real RA3View::SmoothedHeightMap112::sample(Real x, Real y) const
{
	// 0x522AB0: triangle-split interpolation over the 40-unit smoothed grid.
	if (!m_ready || m_gridW <= 0 || m_gridH <= 0 || m_cells.empty())
		return 0.0f;

	const Real u = (m_borderWorld + x) / m_cellSize;
	const Real v = (m_borderWorld + y) / m_cellSize;
	Int ix = static_cast<Int>(u);
	Int iy = static_cast<Int>(v);
	const Real fu = u - static_cast<Real>(ix);
	const Real fv = v - static_cast<Real>(iy);

	if (ix < 0)
		ix = 0;
	if (iy < 0)
		iy = 0;
	if (ix > m_gridW - 1)
		ix = m_gridW - 1;
	if (iy > m_gridH - 1)
		iy = m_gridH - 1;

	if (ix > m_gridW - 2 || iy > m_gridH - 2)
		return m_cells[static_cast<size_t>(ix + iy * m_gridW)];

	const Int idx = ix + iy * m_gridW;
	const Real c00 = m_cells[static_cast<size_t>(idx)];
	const Real c11 = m_cells[static_cast<size_t>(idx + m_gridW + 1)];
	Real cMid = 0.0f;
	Real w0 = 0.0f;
	Real w1 = 0.0f;
	if (fv <= fu)
	{
		cMid = m_cells[static_cast<size_t>(idx + 1)];
		w0 = 1.0f - fu;
		w1 = fv;
	}
	else
	{
		cMid = m_cells[static_cast<size_t>(idx + m_gridW)];
		w0 = 1.0f - fv;
		w1 = fu;
	}
	return ((c00 - cMid) * w0 + (c11 - cMid) * w1) + cMid;
}

// =================================================================================================
// RA3View construction / destruction / init / reset
// =================================================================================================

RA3View::RA3View()
	: m_viewFilterMode(FM_VIEW_DEFAULT)
	, m_viewFilter(FT_VIEW_DEFAULT)
{
	m_cameraAreaConstraints.zero();
	m_areaOnMap.zero();
	m_innerRegion.zero();
}

RA3View::~RA3View()
{
	REF_PTR_RELEASE(m_2DCamera);
	REF_PTR_RELEASE(m_3DCamera);
}

Bool RA3View::isUsingDecoupled112Camera() const
{
	return RA3CameraEngine::shouldUseDecoupledCamera();
}

Real RA3View::sampleCameraSurfaceHeight(Real x, Real y) const
{
	return sampleSurfaceHeight112(x, y);
}

Real RA3View::sample5PtMaxCameraHeight(Real x, Real y) const
{
	// RA3 1.12 0x5C2930 / CC3 1.9 0x7460A3: max of center and 4 diagonal neighbors at +-CameraTerrainSampleRadiusForHeight.
	const Real r = SageCameraSettings::get().isLoaded()
		? SageCameraSettings::get().m_terrainSampleRadiusForHeight
		: 1.0f;
	Real h = sampleCameraSurfaceHeight(x, y);
	h = std::max(h, sampleCameraSurfaceHeight(x + r, y + r));
	h = std::max(h, sampleCameraSurfaceHeight(x - r, y + r));
	h = std::max(h, sampleCameraSurfaceHeight(x + r, y - r));
	h = std::max(h, sampleCameraSurfaceHeight(x - r, y - r));
	return h;
}

void RA3View::getAltCameraOverrides(Real &outPitch, Real &outZoom) const
{
	const SageAIDataSettings &aiData = SageAIDataSettings::get();
	outPitch = aiData.m_altCameraPitchOverride;
	outZoom = aiData.m_altCameraZoomOverride;
}

Real RA3View::sampleSurfaceHeight112(Real x, Real y)
{
	// 0x85B9D0: max(groundHeight(x, y), waterZ).
	if (!TheTerrainLogic)
		return 0.0f;
	Real h = TheTerrainLogic->getGroundHeight(x, y);
	Real waterZ = 0.0f;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ) && waterZ > h)
		h = waterZ;
	return h;
}

Real RA3View::sample5PtMaxHeight112(Real x, Real y)
{
	// 0x5C2930: maximum of center and 4 diagonal neighbors at +-CameraTerrainSampleRadiusForHeight (1.0f).
	const Real r = SageCameraSettings::get().isLoaded()
		? SageCameraSettings::get().m_terrainSampleRadiusForHeight
		: 1.0f;
	Real h = sampleSurfaceHeight112(x, y);
	h = std::max(h, sampleSurfaceHeight112(x + r, y + r));
	h = std::max(h, sampleSurfaceHeight112(x - r, y + r));
	h = std::max(h, sampleSurfaceHeight112(x + r, y - r));
	h = std::max(h, sampleSurfaceHeight112(x - r, y - r));
	return h;
}

Real RA3View::queryCameraTerrainHeight112(Real x, Real y) const
{
	if (m_smoothedHeightMap.m_ready)
		return m_smoothedHeightMap.sample(x, y);
	return sample5PtMaxCameraHeight(x, y);
}

Real RA3View::calcZoomForWorldHeight112(Real worldZ) const
{
	// 0x5C3130:
	if (m_mapConfig.m_maxHeight <= 1.0f || m_cameraOffset.z <= 0.0f)
		return 1.0f;
	return worldZ / m_cameraOffset.z;
}

void RA3View::init()
{
	View::init();
	setName("RA3View");

	REF_PTR_RELEASE(m_3DCamera);
	REF_PTR_RELEASE(m_2DCamera);
	m_3DCamera = NEW_REF(CameraClass, ());
	m_2DCamera = NEW_REF(CameraClass, ());
	m_2DCamera->Set_Position(Vector3(0.0f, 0.0f, 1.0f));
	m_2DCamera->Set_View_Plane(Vector2(-1.0f, -0.75f), Vector2(1.0f, 0.75f));
	m_2DCamera->Set_Clip_Planes(0.995f, 2.0f);

	m_scrollAmountCutoffSqr = TheGlobalData ? sqr(TheGlobalData->m_scrollAmountCutoff) : 2500.0f;
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCameraConstraintsAfterScrolling = FALSE;
	m_recalcCamera = TRUE;
	m_farClipScale = 1.0f;
	m_roll = 0.0f;
	m_FXPitch = 1.0f;
	m_scrollPitchOffset = 0.0f;
	m_altCameraTrigger = nullptr;
	m_inAltCameraZone = FALSE;
	m_targetAltCamPitch = 1.0f;
	m_curAltCamPitch = 1.0f;
	m_targetAltCamZoom = 1.0f;
	m_curAltCamZoom = 1.0f;
	m_followFactor = -1.0f;
	m_followHeight = 0.0f;
	m_followHeightNow = 0.0f;

	if (isUsingDecoupled112Camera())
	{
		// 0x5EB500 + 0x523690: default pos (872.0, 772.0, 0.0), delta pitch 0.0, FOV 50 deg.
		Coord3D pos = { 872.0f, 772.0f, 0.0f };
		setPosition(pos);
		m_pitch = 0.0f;
		m_defaultPitch = 0.0f;
		m_FOV = kRA3DefaultFovRad112;
		m_mapConfig.refresh();
		m_minHeightAboveGround = m_mapConfig.m_minHeight;
		m_maxHeightAboveGround = m_mapConfig.m_maxHeight;
		m_heightAboveGround = m_mapConfig.m_maxHeight;
		m_mapConfig.computeCameraOffset(&m_cameraOffset, &m_defaultAngle);
		m_angle = m_defaultAngle;
		m_terrainHeightAtPivot = 10.0f;
		m_zoom = calcZoomForWorldHeight112(m_heightAboveGround + m_terrainHeightAtPivot);
		recalcCameraTransformAndClamp112();
		m_cameraAreaConstraintsValid = FALSE;
	}
	else
	{
		Coord3D pos = { 87.0f * MAP_XY_FACTOR, 77.0f * MAP_XY_FACTOR, 10.0f };
		setPosition(pos);
	}
}

void RA3View::reset()
{
	View::reset();
	setTimeMultiplier(1);
	stopDoingScriptedCamera();
	setUserControlled(TRUE);

	m_followFactor = -1.0f;
	m_followHeight = 0.0f;
	m_followHeightNow = 0.0f;
	m_farClipScale = 1.0f;
	m_roll = 0.0f;
	m_FXPitch = 1.0f;
	m_scrollPitchOffset = 0.0f;
	m_altCameraTrigger = nullptr;
	m_inAltCameraZone = FALSE;
	m_targetAltCamPitch = 1.0f;
	m_curAltCamPitch = 1.0f;
	m_targetAltCamZoom = 1.0f;
	m_curAltCamZoom = 1.0f;
	m_mapConfig.clearPolygonConstraint();
	m_smoothedHeightMap.clear();

	Coord3D arbitraryPos = { 0.0f, 0.0f, 0.0f };
	setPosition(arbitraryPos);

	if (isUsingDecoupled112Camera())
	{
		// 0x5C2F30: View::reset + refresh mapConfig + reset default angle/pitch/zoom.
		m_mapConfig.refresh();
		m_minHeightAboveGround = m_mapConfig.m_minHeight;
		m_maxHeightAboveGround = m_mapConfig.m_maxHeight;
		m_heightAboveGround = m_mapConfig.m_maxHeight;
		m_defaultPitch = 0.0f;
		m_pitch = 0.0f;
		m_mapConfig.computeCameraOffset(&m_cameraOffset, &m_defaultAngle);
		m_angle = m_defaultAngle;
		m_terrainHeightAtPivot = 10.0f;
		m_zoom = calcZoomForWorldHeight112(m_heightAboveGround + m_terrainHeightAtPivot);
	}
	else
	{
		setAngleToDefault();
		setPitchToDefault();
		setZoomToDefault();
	}

	setViewFilter(FT_VIEW_DEFAULT);
	Coord2D gb = { 0.0f, 0.0f };
	setGuardBandBias(&gb);
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCameraConstraintsAfterScrolling = FALSE;
}

// =================================================================================================
// Viewport & Field of View (IDA 0x5C2C00, 0x5C2B40, 0x5C2D50, 0x5EB2F0, 0x5EC690)
// =================================================================================================

void RA3View::applyFieldOfView()
{
	if (!m_3DCamera || getHeight() <= 0 || getWidth() <= 0)
		return;
	if (!isUsingDecoupled112Camera() && cameraOldEnv())
		return;

	const Real aspect = static_cast<Real>(getWidth()) / static_cast<Real>(getHeight());
	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const bool fovOld = getenv("CSE_RA3_CAMERA_FOV_OLD") != nullptr && getenv("CSE_RA3_CAMERA_FOV_OLD")[0] == '1';
	if (!isUsingDecoupled112Camera() && (fovOld || Sage::tiberiumGame()))
	{
		m_3DCamera->Set_View_Plane(2.0f * std::atan(0.3687f * aspect), -1);
		return;
	}

	// 0x5EB2F0 / 0x525740 / 0x99D3D0: 50 deg horizontal (x1.33 when display is wider than 4:3).
	Bool wide = FALSE;
	if (TheDisplay != nullptr && TheDisplay->getHeight() > 0 && TheDisplay->getWidth() > 0)
		wide = (TheDisplay->getHeight() * 4 < TheDisplay->getWidth() * 3);
	else
		wide = (getHeight() * 4 < getWidth() * 3);

	const Real baseFov = isUsingDecoupled112Camera() ? m_FOV : kRA3DefaultFovRad112;
	const Real across = baseFov * (wide ? 1.33f : 1.0f);
	m_3DCamera->Set_View_Plane(across, 2.0f * std::atan(std::tan(across * 0.5f) / aspect));
}

void RA3View::setHeight(Int height)
{
	View::setHeight(height);
	if (!m_3DCamera || height <= 0)
		return;

	const Int dispH = (TheDisplay && TheDisplay->getHeight() > 0) ? TheDisplay->getHeight() : height;
	Vector2 vMin, vMax;
	if (getWidth() > 0)
		m_3DCamera->Set_Aspect_Ratio(static_cast<Real>(getWidth()) / static_cast<Real>(height));
	m_3DCamera->Get_Viewport(vMin, vMax);
	vMax.Y = static_cast<Real>(m_originY + height) / static_cast<Real>(dispH);
	m_3DCamera->Set_Viewport(vMin, vMax);

	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
	m_lastScreenToTerrainValid = FALSE;
	applyFieldOfView();
	if (isUsingDecoupled112Camera())
		recalcCameraTransformAndClamp112();
}

void RA3View::setWidth(Int width)
{
	View::setWidth(width);
	if (!m_3DCamera || width <= 0)
		return;

	const Int dispW = (TheDisplay && TheDisplay->getWidth() > 0) ? TheDisplay->getWidth() : width;
	Vector2 vMin, vMax;
	if (getHeight() > 0)
		m_3DCamera->Set_Aspect_Ratio(static_cast<Real>(width) / static_cast<Real>(getHeight()));
	m_3DCamera->Get_Viewport(vMin, vMax);
	vMax.X = static_cast<Real>(m_originX + width) / static_cast<Real>(dispW);
	m_3DCamera->Set_Viewport(vMin, vMax);

	m_3DCamera->Set_View_Plane(static_cast<Real>(width) / static_cast<Real>(dispW) * DEG_TO_RADF(50.0f), -1);
	applyFieldOfView();

	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
	m_lastScreenToTerrainValid = FALSE;
	if (isUsingDecoupled112Camera())
		recalcCameraTransformAndClamp112();
}

void RA3View::setOrigin(Int x, Int y)
{
	View::setOrigin(x, y);
	if (!m_3DCamera)
		return;

	const Int dispW = (TheDisplay && TheDisplay->getWidth() > 0) ? TheDisplay->getWidth() : std::max(1, m_width);
	const Int dispH = (TheDisplay && TheDisplay->getHeight() > 0) ? TheDisplay->getHeight() : std::max(1, m_height);
	Vector2 vMin, vMax;
	m_3DCamera->Get_Viewport(vMin, vMax);
	vMin.X = static_cast<Real>(x) / static_cast<Real>(dispW);
	vMin.Y = static_cast<Real>(y) / static_cast<Real>(dispH);
	m_3DCamera->Set_Viewport(vMin, vMax);

	setWidth(m_width);
	setHeight(m_height);
}

void RA3View::forceRedraw()
{
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
	if (isUsingDecoupled112Camera())
		recalcCameraTransformAndClamp112();
}

// =================================================================================================
// 1.12 IDA Decoupled Camera Core (0x5C3000, 0x5DF7C0, 0x5EAE20, 0x5E8F40, 0x5EB2F0, 0x5EB7D0)
// =================================================================================================

Bool RA3View::isKeptOnMap112() const
{
	// 0x5EB2F0 + 0x577700/0x577760: kept within map constraints unless letterbox cinematic bars are active
	// or zoomLimited is explicitly disabled.
	if (!m_zoomLimited)
		return FALSE;
	if (RA3Scripts::checkedOpsOn() && RA3Scripts::hasRA3Scripts() && RA3Tutorial::state().letterbox)
		return FALSE;
	return TRUE;
}

void RA3View::updateScrollPitchOffset112()
{
	// 0x5C3000: m_scrollPitchOffset = (1.0 - clamp((currentHeight - minH)/(maxH - minH), 0, 1)) * ScrollPitchMultiplier.
	const Real minH = m_mapConfig.m_minHeight;
	const Real maxH = m_mapConfig.m_maxHeight;
	const Real span = maxH - minH;
	if (span > 0.0f)
	{
		Real t = (m_currentHeightAboveGround - minH) / span;
		if (t <= 0.0f)
			t = 0.0f;
		else if (t > 1.0f)
			t = 1.0f;
		const Real mult = SageCameraSettings::get().isLoaded()
			? SageCameraSettings::get().m_scrollPitchMultiplier
			: 0.2f;
		m_scrollPitchOffset = (1.0f - t) * mult;
	}
	else
	{
		m_scrollPitchOffset = 0.0f;
	}
}

void RA3View::calcCameraAreaConstraints112()
{
	// 0x5DF7C0: projects screen center (0.5w, 0.5h) and 95% bottom (0.5w, 0.94999999h) onto
	// plane z = m_terrainHeightAtPivot (this + 9788), computes margin = hypot(cx - bx, cy - by),
	// sets margin = 0 if NaN or > 0.25 * mapRegion.hi.x, and shrinks mapRegion symmetrically.
	if (!TheTerrainLogic || !m_3DCamera || getWidth() <= 0 || getHeight() <= 0)
		return;

	Region3D mapRegion;
	TheTerrainLogic->getExtent(&mapRegion);

	const Real groundZ = m_terrainHeightAtPivot;
	ICoord2D sc;
	sc.x = static_cast<Int>(0.5f * static_cast<Real>(getWidth()) + static_cast<Real>(m_originX));
	sc.y = static_cast<Int>(0.5f * static_cast<Real>(getHeight()) + static_cast<Real>(m_originY));

	Vector3 r0, r1;
	getPickRay(&sc, &r0, &r1);
	Real cx = 0.0f, cy = 0.0f;
	if (r0.Z != r1.Z)
	{
		cx = ((r1.X - r0.X) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.X;
		cy = ((r1.Y - r0.Y) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.Y;
	}

	sc.y = static_cast<Int>(0.94999999f * static_cast<Real>(getHeight()) + static_cast<Real>(m_originY));
	getPickRay(&sc, &r0, &r1);
	Real bx = 0.0f, by = 0.0f;
	if (r0.Z != r1.Z)
	{
		bx = ((r1.X - r0.X) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.X;
		by = ((r1.Y - r0.Y) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.Y;
	}

	const double d = std::sqrt(static_cast<double>(cx - bx) * static_cast<double>(cx - bx) +
	                           static_cast<double>(cy - by) * static_cast<double>(cy - by));
	Real margin = std::isnan(d) ? 0.0f : static_cast<Real>(d);
	if (margin > mapRegion.hi.x * 0.25f)
		margin = 0.0f;

	m_cameraAreaConstraints.lo.x = mapRegion.lo.x + margin;
	m_cameraAreaConstraints.hi.x = mapRegion.hi.x - margin;
	m_cameraAreaConstraints.lo.y = mapRegion.lo.y + margin;
	m_cameraAreaConstraints.hi.y = mapRegion.hi.y - margin;
	if (m_cameraAreaConstraints.lo.x > m_cameraAreaConstraints.hi.x)
		m_cameraAreaConstraints.lo.x = m_cameraAreaConstraints.hi.x = (mapRegion.lo.x + mapRegion.hi.x) * 0.5f;
	if (m_cameraAreaConstraints.lo.y > m_cameraAreaConstraints.hi.y)
		m_cameraAreaConstraints.lo.y = m_cameraAreaConstraints.hi.y = (mapRegion.lo.y + mapRegion.hi.y) * 0.5f;

	m_cameraAreaConstraintsValid = TRUE;
}

void RA3View::buildCameraMatrix112(Matrix3D *outTransform, Bool applyAreaClamp)
{
	// 0x5EAE20 + 0x5E8F40:
	if (!outTransform)
		return;

	if (hasScriptedState(Scripted_ResetSlerp) && m_3DCamera)
	{
		*outTransform = m_3DCamera->Get_Transform();
		return;
	}

	Coord3D pos = m_pos;
	pos.x += m_shakeOffset.x;
	pos.y += m_shakeOffset.y;

	if (applyAreaClamp && m_cameraAreaConstraintsValid && isKeptOnMap112())
	{
		pos.x = clamp(m_cameraAreaConstraints.lo.x, pos.x, m_cameraAreaConstraints.hi.x);
		pos.y = clamp(m_cameraAreaConstraints.lo.y, pos.y, m_cameraAreaConstraints.hi.y);
	}

	const Real effectiveZoom = m_zoom * m_curAltCamZoom; // 0x5B9520: m_curAltCamZoom * m_zoom
	const Real angle = getAngle();
	const Real pitchTotal = getPitch() + m_scrollPitchOffset; // 0x5EAE20: v66[14] = getPitch() + m_scrollPitchOffset
	const Real roll = m_roll;

	Vector3 offsetVec(m_cameraOffset.x * effectiveZoom,
	                  m_cameraOffset.y * effectiveZoom,
	                  m_cameraOffset.z * effectiveZoom);

	const Object *lockObj = (m_cameraLock != INVALID_ID && TheGameLogic)
		? TheGameLogic->findObjectByID(m_cameraLock)
		: nullptr;
	if (lockObj != nullptr)
		offsetVec.Z = (lockObj->getPosition()->z + m_cameraOffset.z) * effectiveZoom;

	const Real heightScale = (offsetVec.Z <= 0.0f)
		? 1.0f
		: (1.0f - (m_terrainHeightAtPivot / offsetVec.Z));

	// 0x5E8F40 lines 3364-3368: pitch around (+1, 0, 0), then yaw around (0, 0, +1).
	const Matrix3D pitchMat(Vector3(1.0f, 0.0f, 0.0f), pitchTotal);
	const Matrix3D yawMat(Vector3(0.0f, 0.0f, 1.0f), angle);
	Vector3 rotated = offsetVec;
	pitchMat.mulVector3(rotated);
	yawMat.mulVector3(rotated);
	rotated *= heightScale;

	Vector3 sourcePos(pos.x + rotated.X, pos.y + rotated.Y, m_terrainHeightAtPivot + rotated.Z);
	Vector3 targetPos(pos.x, pos.y, m_terrainHeightAtPivot);

	if (lockObj != nullptr && lockObj->isKindOf(KINDOF_AIRCRAFT))
	{
		// 0x5E8F40 lines 3417-3442: aircraft lock re-applies yaw->pitch around current pos.
		Vector3 airVec(sourcePos.X, sourcePos.Y, rotated.Z);
		pitchMat.mulVector3(airVec);
		yawMat.mulVector3(airVec);
		sourcePos.Set(pos.x + airVec.X, pos.y + airVec.Y, pos.z + airVec.Z);
		targetPos.Set(pos.x, pos.y, pos.z);
	}

	if (m_FXPitch <= 1.0f)
	{
		if (m_cameraLock == INVALID_ID)
			targetPos.Z = sourcePos.Z - ((sourcePos.Z - targetPos.Z) * m_FXPitch);
		else
		{
			const Real horiz = std::sqrt(sqr(targetPos.X - sourcePos.X) + sqr(targetPos.Y - sourcePos.Y));
			targetPos.Z = sourcePos.Z - horiz * std::tan(m_FXPitch);
		}
	}
	else if (m_cameraLock == INVALID_ID)
	{
		sourcePos.X = targetPos.X + ((sourcePos.X - targetPos.X) / m_FXPitch);
		sourcePos.Y = targetPos.Y + ((sourcePos.Y - targetPos.Y) / m_FXPitch);
	}

	// If rotating toward a tracked object (0x5EAE20 lines 9730-9760), aim directly at tracked target when active.
	if (hasScriptedState(Scripted_Rotate) && m_rcInfo.trackObject && m_rcInfo.targetObjectID != INVALID_ID && TheGameLogic)
	{
		if (const Object *tracked = TheGameLogic->findObjectByID(m_rcInfo.targetObjectID))
			targetPos.Set(tracked->getPosition()->x, tracked->getPosition()->y, tracked->getPosition()->z);
	}

	outTransform->Make_Identity();
	outTransform->Look_At(sourcePos, targetPos, roll);

	// 0x5E8F40 lines 3638-3644: apply 3D CameraShakerSystem angles.
	CameraShakerSystem.Timestep(m_cpuOnlyProbe ? MSEC_PER_LOGICFRAME_REAL : (TheFramePacer ? TheFramePacer->getLogicTimeStepMilliseconds() : MSEC_PER_LOGICFRAME_REAL));
	CameraShakerSystem.Update_Camera_Shaker(sourcePos, &m_shakerAngles);
	outTransform->Rotate_X(m_shakerAngles.X);
	outTransform->Rotate_Y(m_shakerAngles.Y);
	outTransform->Rotate_Z(m_shakerAngles.Z);

	if (m_isCameraSlaved && TheScriptEngine)
	{
		if (Object *obj = TheScriptEngine->getUnitNamed(m_cameraSlaveObjectName))
		{
			if (Drawable *draw = obj->getDrawable())
			{
				for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
				{
					if (const ObjectDrawInterface *di = (*dm)->getObjectDrawInterface())
					{
						Matrix3D tm;
						di->clientOnly_getRenderObjBoneTransform(m_cameraSlaveObjectBoneName, &tm);
						*outTransform = tm;
						const Vector3 p = outTransform->Get_Translation();
						const Coord2D c = { p.X, p.Y };
						View::setPosition2D(c);
						break;
					}
				}
			}
			else
				m_isCameraSlaved = FALSE;
		}
		else
			m_isCameraSlaved = FALSE;
	}
}

void RA3View::recalcCameraTransformAndClamp112()
{
	// 0x5EB2F0:
	if (!m_3DCamera)
		return;

	Matrix3D m(true);
	if (TheTerrainLogic)
	{
		if (!m_cameraAreaConstraintsValid)
		{
			buildCameraMatrix112(&m, FALSE);
			m_3DCamera->Set_Transform(m);
			applyFieldOfView();
			calcCameraAreaConstraints112();
		}
		if (m_cameraAreaConstraintsValid && isKeptOnMap112())
		{
			m_pos.x = clamp(m_cameraAreaConstraints.lo.x, m_pos.x, m_cameraAreaConstraints.hi.x);
			m_pos.y = clamp(m_cameraAreaConstraints.lo.y, m_pos.y, m_cameraAreaConstraints.hi.y);
		}
	}

	applyFieldOfView();
	buildCameraMatrix112(&m, TRUE);
	setCameraTransform(m);
	m_recalcCamera = FALSE;
}

void RA3View::update112()
{
	// 0x5EB7D0:
	const Bool canRender = !m_cpuOnlyProbe && !(TheGlobalData && TheGlobalData->m_headless);
	if (canRender && TheTerrainRenderObject && TheTerrainRenderObject->doesNeedFullUpdate())
		updateTerrain();

	Bool didScriptedMovement = m_syncHeightAfterInstantZoom112;
	m_syncHeightAfterInstantZoom112 = FALSE;
	Bool needsRecalc = m_recalcCamera;

	ObjectID cameraLock = getCameraLock();
	if (cameraLock == INVALID_ID)
	{
		m_followFactor = -1.0f;
	}
	else
	{
		removeScriptedState(Scripted_MoveOnWaypointPath);
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;

		Object *cameraLockObj = TheGameLogic ? TheGameLogic->findObjectByID(cameraLock) : nullptr;
		if (cameraLockObj == nullptr)
		{
			setCameraLock(INVALID_ID);
			setCameraLockDrawable(nullptr);
			m_followFactor = -1.0f;
		}
		else
		{
			if (m_followFactor < 0.0f)
				m_followFactor = 0.05f;
			else
				m_followFactor = std::min(1.0f, m_followFactor + 0.05f);

			Coord3D objpos = *cameraLockObj->getPosition();
			if (canRender)
			{
				if (const Drawable *lockDraw = cameraLockObj->getDrawable())
					lockDraw->getInterpolatedPosition(&objpos);
			}

			Coord3D curpos = getPosition();
			const Real cellSize = TheGlobalData ? TheGlobalData->m_partitionCellSize : 10.0f;
			const Real snapThreshSqr = sqr(cellSize);
			const Real curDistSqr = sqr(curpos.x - objpos.x) + sqr(curpos.y - objpos.y);

			if (m_snapImmediate)
			{
				curpos.x = objpos.x;
				curpos.y = objpos.y;
			}
			else
			{
				const Real dx = objpos.x - curpos.x;
				const Real dy = objpos.y - curpos.y;
				if (m_lockType == LOCK_TETHER)
				{
					const Real ease = (SageCameraSettings::get().isLoaded() && SageCameraSettings::get().m_easeFactor >= 0.0f)
						? SageCameraSettings::get().m_easeFactor
						: 0.2f;
					if (curDistSqr >= snapThreshSqr && curDistSqr > 0.0f)
					{
						const Real ratio = 1.0f - snapThreshSqr / curDistSqr;
						curpos.x += dx * ratio * ease;
						curpos.y += dy * ratio * ease;
					}
					else
					{
						const Real ratio = 0.01f * m_lockDist;
						curpos.x += dx * ratio;
						curpos.y += dy * ratio;
					}
				}
				else
				{
					curpos.x += dx * m_followFactor;
					curpos.y += dy * m_followFactor;
					if (m_followHeight > 0.0f)
						m_followHeightNow += (m_followHeight - m_followHeightNow) * m_followFactor;
				}
			}

			if (m_snapImmediate)
			{
				if (m_followHeight > 0.0f)
					m_followHeightNow = m_followHeight;
				m_snapImmediate = FALSE;
			}

			m_previousLookAtPosition = getPosition();
			curpos.z = 0.0f;
			setPosition(curpos);
			// 0x5EB7D0: RA3 camera NEVER auto-rotates yaw with aircraft!
			didScriptedMovement = TRUE;
			needsRecalc = TRUE;
		}
	}

	const Bool debugFrozen = TheScriptEngine && TheScriptEngine->isTimeFrozenDebug();
	const Bool gamePaused = TheGameLogic && TheGameLogic->isGamePaused();
	if (!debugFrozen && !gamePaused)
	{
		if (updateCameraMovements())
		{
			didScriptedMovement = TRUE;
			needsRecalc = TRUE;
		}
	}
	else if (isDoingScriptedCamera())
	{
		didScriptedMovement = TRUE;
	}

	if (m_shakeIntensity > 0.01f || CameraShakerSystem.IsCameraShaking())
		needsRecalc = TRUE;

	// 0x5EB7D0 lines 10343-10415: terrain height sample + zoom settling (NO Generals movePivotToGround lateral drift!).
	const Real prevTerrainH = m_terrainHeightAtPivot;
	m_terrainHeightAtPivot = queryCameraTerrainHeight112(m_pos.x, m_pos.y);
	if (m_terrainHeightAtPivot != prevTerrainH)
	{
		m_cameraAreaConstraintsValid = FALSE;
		needsRecalc = TRUE;
	}

	if (getCameraLock() != INVALID_ID && m_lockType == LOCK_FOLLOW)
	{
		if (const Object *lockObj = TheGameLogic ? TheGameLogic->findObjectByID(getCameraLock()) : nullptr)
		{
			const Real defaultDelta = (SageCameraSettings::get().isLoaded() && SageCameraSettings::get().m_lockHeightDelta >= 0.0f)
				? SageCameraSettings::get().m_lockHeightDelta
				: 350.0f;
			const Real delta = (m_followHeight > 0.0f) ? m_followHeightNow : defaultDelta;
			m_zoom = calcZoomForWorldHeight112(lockObj->getPosition()->z + delta);
			m_currentHeightAboveGround = m_zoom * m_cameraOffset.z - m_terrainHeightAtPivot;
			m_heightAboveGround = m_currentHeightAboveGround;
			needsRecalc = TRUE;
		}
	}
	else
	{
		if (getCameraLock() != INVALID_ID && m_lockType == LOCK_TETHER)
		{
			if (const Object *lockObj = TheGameLogic ? TheGameLogic->findObjectByID(getCameraLock()) : nullptr)
			{
				const Real defaultDelta = (SageCameraSettings::get().isLoaded() && SageCameraSettings::get().m_lockHeightDelta >= 0.0f)
					? SageCameraSettings::get().m_lockHeightDelta
					: 350.0f;
				const Real delta = (m_followHeight > 0.0f) ? m_followHeightNow : defaultDelta;
				const Real minWanted = lockObj->getPosition()->z + delta;
				if (minWanted > m_heightAboveGround)
				{
					m_heightAboveGround = minWanted;
					needsRecalc = TRUE;
				}
			}
		}

		m_currentHeightAboveGround = m_zoom * m_cameraOffset.z - m_terrainHeightAtPivot;
		if (m_okToAdjustHeight && m_cameraOffset.z > 0.0f)
		{
			if (didScriptedMovement)
			{
				m_heightAboveGround = m_currentHeightAboveGround;
			}
			else
			{
				const Real targetZoom = (m_heightAboveGround + m_terrainHeightAtPivot) / m_cameraOffset.z;
				const Real baseRate = (SageCameraSettings::get().isLoaded() && SageCameraSettings::get().m_adjustSpeed > 0.0f)
					? SageCameraSettings::get().m_adjustSpeed
					: 0.3f;
				const Real fpsRatio = (m_cpuOnlyProbe || !TheFramePacer) ? 1.0f : TheFramePacer->getBaseOverUpdateFpsRatio();
				const Real rate = std::min(baseRate * fpsRatio, 1.0f);
				const Real step = (m_zoom - targetZoom) * rate;
				if (std::fabs(step) >= 0.0001f)
				{
					m_zoom -= step;
					m_currentHeightAboveGround = m_zoom * m_cameraOffset.z - m_terrainHeightAtPivot;
					m_cameraAreaConstraintsValid = FALSE;
					needsRecalc = TRUE;
				}
			}
		}
	}

	// 0x5C3000: update zoom-in pitch flattening offset.
	const Real prevScrollPitch = m_scrollPitchOffset;
	updateScrollPitchOffset112();
	if (std::fabs(m_scrollPitchOffset - prevScrollPitch) > 1e-6f)
		needsRecalc = TRUE;

	// 0x5EB7D0 / CC3 0x76C339: "AltCamera" trigger zone pitch/zoom override lerp (0.08 rate, 0.01 min step).
	if (m_altCameraTrigger != nullptr && pointInTriggerFloat(m_altCameraTrigger, m_pos.x, m_pos.y))
	{
		if (!m_inAltCameraZone)
		{
			Real altPitch = 1.0f;
			Real altZoom = 1.0f;
			getAltCameraOverrides(altPitch, altZoom);
			m_targetAltCamPitch = std::max(0.0001f, altPitch);
			m_targetAltCamZoom = altZoom;
			m_inAltCameraZone = TRUE;
		}
	}
	else if (m_inAltCameraZone)
	{
		m_targetAltCamPitch = 1.0f;
		m_targetAltCamZoom = 1.0f;
		m_inAltCameraZone = FALSE;
	}

	if (m_targetAltCamPitch < 0.0001f)
		m_targetAltCamPitch = 0.0001f;

	const Real diffPitch = m_targetAltCamPitch - m_curAltCamPitch;
	const Real diffZoom = m_targetAltCamZoom - m_curAltCamZoom;
	if (std::fabs(diffPitch) >= 0.01f || std::fabs(diffZoom) >= 0.01f)
	{
		Real fracPitch = 1.0f;
		if (std::fabs(diffPitch) >= 0.01f)
		{
			Real s = diffPitch * 0.08f;
			if (std::fabs(s) < 0.01f)
				s = (s <= 0.0f) ? -0.01f : 0.01f;
			fracPitch = std::fabs(s / diffPitch);
		}
		Real fracZoom = 1.0f;
		if (std::fabs(diffZoom) >= 0.01f)
		{
			Real s = diffZoom * 0.08f;
			if (std::fabs(s) < 0.01f)
				s = (s <= 0.0f) ? -0.01f : 0.01f;
			fracZoom = std::fabs(s / diffZoom);
		}
		const Real syncFrac = std::min(1.0f, std::min(fracPitch, fracZoom));
		m_curAltCamPitch += diffPitch * syncFrac;
		m_curAltCamZoom += diffZoom * syncFrac;
		m_mapConfig.computeCameraOffset(&m_cameraOffset, nullptr);
		m_cameraOffset.x *= m_curAltCamPitch;
		m_cameraOffset.y *= m_curAltCamPitch;
		m_cameraAreaConstraintsValid = FALSE;
		needsRecalc = TRUE;
	}
	else if (m_curAltCamPitch != m_targetAltCamPitch || m_curAltCamZoom != m_targetAltCamZoom)
	{
		m_curAltCamPitch = m_targetAltCamPitch;
		m_curAltCamZoom = m_targetAltCamZoom;
		m_mapConfig.computeCameraOffset(&m_cameraOffset, nullptr);
		m_cameraOffset.x *= m_curAltCamPitch;
		m_cameraOffset.y *= m_curAltCamPitch;
		needsRecalc = TRUE;
	}

	if (TheScriptEngine && TheScriptEngine->isTimeFast())
		return;

	if (needsRecalc || m_isCameraSlaved || !m_cameraAreaConstraintsValid)
		recalcCameraTransformAndClamp112();

	if (canRender)
	{
		Region3D axisAlignedRegion;
		getAxisAlignedViewRegion(axisAlignedRegion);
		drawDrawablesIn(axisAlignedRegion);
	}
}

// =================================================================================================
// User Controls, Scrolling, Bookmarks, LookAt (IDA 0x5EC230..0x5ECE20, 0x523810, 0x51CA60)
// =================================================================================================

Bool RA3View::isUserScrollLocked() const
{
	return View::isUserScrollLocked() || RA3Scripts::isCameraScrollLocked();
}

Bool RA3View::isUserCameraLocked() const
{
	return RA3Scripts::isCameraLocked();
}

void RA3View::setUserControlled(Bool value)
{
	if (m_isUserControlled != value)
	{
		m_isUserControlled = value;
		if (!isUsingDecoupled112Camera())
			m_zoom = getDesiredZoomLegacy(m_pos.x, m_pos.y);
	}
}

void RA3View::scrollBy(const Coord2D *delta)
{
	const Coord2D from = getPosition2D();
	m_stopsInX = m_stopsInY = FALSE;

	if (isUsingDecoupled112Camera())
	{
		// 0x5EC230:
		m_scrollAmount.x = m_scrollAmount.y = 0.0f;
		if (delta != nullptr && (delta->x != 0.0f || delta->y != 0.0f) && m_3DCamera != nullptr)
		{
			const Real scale = m_mapConfig.m_scrollSpeedScalar * (m_zoom * m_zoom);
			Vector3 way(delta->x * scale, -delta->y * scale, 0.0f);
			way.Rotate_Z(m_3DCamera->Get_Transform().Get_Z_Rotation());

			// 0x5EC230 records requested scroll distance before border clamping.
			RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_SCROLLED,
			                            std::sqrt(way.X * way.X + way.Y * way.Y));

			Coord3D nextPos = m_pos;
			nextPos.x += way.X;
			nextPos.y += way.Y;

			// 0x5C30A0: optional polygon constraint clamp with 0.25*(eye - pivot) offset.
			if (m_zoomLimited && m_mapConfig.m_polyTrigger != nullptr)
			{
				const Vector3 camEye = m_3DCamera->Get_Position();
				const Real offX = (camEye.X - m_pos.x) * 0.25f;
				const Real offY = (camEye.Y - m_pos.y) * 0.25f;
				Coord3D shifted = { nextPos.x + offX, nextPos.y + offY, nextPos.z };
				m_mapConfig.clampToPolygonConstraint(&shifted);
				nextPos.x = shifted.x - offX;
				nextPos.y = shifted.y - offY;
			}

			setPosition2D(nextPos.asCoord2D());
			if (m_cameraAreaConstraintsValid && isKeptOnMap112())
			{
				m_stopsInX = nextPos.x < m_cameraAreaConstraints.lo.x || nextPos.x > m_cameraAreaConstraints.hi.x;
				m_stopsInY = nextPos.y < m_cameraAreaConstraints.lo.y || nextPos.y > m_cameraAreaConstraints.hi.y;
			}

			removeScriptedState(Scripted_Rotate);
			recalcCameraTransformAndClamp112();
		}
		return;
	}

	// Legacy HEAD fallback (CSE_RA3_CAMERA_ENGINE_OLD=1 or Tiberium family):
	if (RA3ViewControls::scrollOn())
	{
		m_scrollAmount.x = m_scrollAmount.y = 0.0f;
		if (delta != nullptr && (delta->x != 0.0f || delta->y != 0.0f) && m_3DCamera != nullptr)
		{
			const Real part = getCameraOffsetZLegacy() * m_zoom / TheGlobalData->m_maxCameraHeight;
			Vector3 way(delta->x * part * part, -delta->y * part * part, 0.0f);
			way.Rotate_Z(m_3DCamera->Get_Transform().Get_Z_Rotation());
			Coord2D pos = from;
			pos.x += way.X;
			pos.y += way.Y;
			setPosition2D(pos);
			if (m_cameraAreaConstraintsValid)
			{
				m_stopsInX = pos.x < m_cameraAreaConstraints.lo.x || pos.x > m_cameraAreaConstraints.hi.x;
				m_stopsInY = pos.y < m_cameraAreaConstraints.lo.y || pos.y > m_cameraAreaConstraints.hi.y;
			}
			removeScriptedState(Scripted_Rotate);
			m_recalcCamera = TRUE;
		}
	}
	else if (delta != nullptr && (delta->x != 0.0f || delta->y != 0.0f) && m_3DCamera != nullptr)
	{
		constexpr Real kScrollResolution = 250.0f;
		Vector3 worldStart, worldEnd;
		m_scrollAmount = *delta;
		const Vector2 start(static_cast<Real>(getWidth()), static_cast<Real>(getHeight()));
		const Vector2 end(start.X + delta->x * kScrollResolution, start.Y + delta->y * kScrollResolution);
		m_3DCamera->Device_To_View_Space(start, &worldStart);
		m_3DCamera->Device_To_View_Space(end, &worldEnd);
		const Real zRot = m_3DCamera->Get_Transform().Get_Z_Rotation();
		worldStart.Rotate_Z(zRot);
		worldEnd.Rotate_Z(zRot);
		Coord2D pos = getPosition2D();
		pos.x += worldEnd.X - worldStart.X;
		pos.y += worldEnd.Y - worldStart.Y;
		setPosition2D(pos);
		removeScriptedState(Scripted_Rotate);
		m_recalcCamera = TRUE;
	}
	else
	{
		m_scrollAmount.x = m_scrollAmount.y = 0.0f;
	}

	const Coord2D to = getPosition2D();
	RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_SCROLLED,
	                            std::sqrt(sqr(to.x - from.x) + sqr(to.y - from.y)));
}

void RA3View::lookAt(const Coord3D *o)
{
	if (!o)
		return;

	if (isUsingDecoupled112Camera())
	{
		// 0x5ECA50:
		Coord3D target = *o;
		if (m_zoomLimited && m_mapConfig.m_polyTrigger != nullptr && m_3DCamera != nullptr)
		{
			const Vector3 camEye = m_3DCamera->Get_Position();
			const Real offX = (camEye.X - m_pos.x) * 0.25f;
			const Real offY = (camEye.Y - m_pos.y) * 0.25f;
			Coord3D shifted = { target.x + offX, target.y + offY, target.z };
			m_mapConfig.clampToPolygonConstraint(&shifted);
			target.x = shifted.x - offX;
			target.y = shifted.y - offY;
		}

		const Bool canCastRay = !m_cpuOnlyProbe && !(TheGlobalData && TheGlobalData->m_headless) &&
		                        TheTerrainRenderObject != nullptr && m_3DCamera != nullptr;
		if (canCastRay && o->z > sampleCameraSurfaceHeight(target.x, target.y) + 20.0f)
		{
			Vector3 rayStart = m_3DCamera->Get_Position();
			Vector3 rayEnd;
			m_3DCamera->Un_Project(rayEnd, Vector2(0.0f, 0.0f));
			rayEnd -= rayStart;
			rayEnd.Normalize();
			rayEnd *= m_3DCamera->Get_Depth() * 2.0f;
			rayStart.Set(target.x, target.y, target.z);
			rayEnd += rayStart;

			LineSegClass lineseg;
			lineseg.Set(rayStart, rayEnd);
			CastResultStruct result;
			RayCollisionTestClass raytest(lineseg, &result);
			if (TheTerrainRenderObject->Cast_Ray(raytest))
			{
				target.x = result.ContactPoint.X;
				target.y = result.ContactPoint.Y;
			}
		}

		m_pos.x = target.x;
		m_pos.y = target.y;
		m_pos.z = 0.0f;

		stopDoingScriptedCamera();
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;
		m_cameraLock = INVALID_ID;
		m_cameraLockDrawable = nullptr;
		m_followHeight = 0.0f;
		m_followHeightNow = 0.0f;

		const Real newTerrainH = queryCameraTerrainHeight112(m_pos.x, m_pos.y);
		if (newTerrainH != m_terrainHeightAtPivot)
		{
			m_terrainHeightAtPivot = newTerrainH;
			m_cameraAreaConstraintsValid = FALSE;
		}
		recalcCameraTransformAndClamp112();
		return;
	}

	// Legacy HEAD fallback:
	Coord3D pos = *o;
	if (TheTerrainLogic && m_3DCamera && TheTerrainRenderObject &&
	    !(TheGlobalData && TheGlobalData->m_headless) && !m_cpuOnlyProbe &&
	    o->z > PATHFIND_CELL_SIZE_F + TheTerrainLogic->getGroundHeight(pos.x, pos.y))
	{
		Vector3 rayStart = m_3DCamera->Get_Position();
		Vector3 rayEnd;
		m_3DCamera->Un_Project(rayEnd, Vector2(0.0f, 0.0f));
		rayEnd -= rayStart;
		rayEnd.Normalize();
		rayEnd *= m_3DCamera->Get_Depth() * 2.0f;
		rayStart.Set(pos.x, pos.y, pos.z);
		rayEnd += rayStart;
		LineSegClass lineseg;
		lineseg.Set(rayStart, rayEnd);
		CastResultStruct result;
		RayCollisionTestClass raytest(lineseg, &result);
		if (TheTerrainRenderObject->Cast_Ray(raytest))
		{
			pos.x = result.ContactPoint.X;
			pos.y = result.ContactPoint.Y;
		}
	}

	setPosition2D(pos.asCoord2D());
	resetPivotToGround();
	if (!m_isUserControlled)
		m_zoom = getDesiredZoomLegacy(m_pos.x, m_pos.y);

	removeScriptedState(Scripted_Rotate | Scripted_CameraLock | Scripted_MoveOnWaypointPath);
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::initHeightForMap()
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5ECE20 / CC3 0x76D566:
		m_smoothedHeightMap.buildForCurrentMap(this);
		Real h = sampleCameraSurfaceHeight(m_pos.x, m_pos.y);
		if (h > 700.0f)
			h = 700.0f;
		m_terrainHeightAtPivot = m_smoothedHeightMap.m_ready
			? m_smoothedHeightMap.sample(m_pos.x, m_pos.y)
			: h;

		m_mapConfig.refresh();
		m_minHeightAboveGround = m_mapConfig.m_minHeight;
		m_maxHeightAboveGround = m_mapConfig.m_maxHeight;
		m_heightAboveGround = m_mapConfig.m_maxHeight;
		m_defaultPitch = 0.0f;
		m_pitch = 0.0f;
		m_roll = 0.0f;
		m_FXPitch = 1.0f;
		m_curAltCamPitch = 1.0f;
		m_targetAltCamPitch = 1.0f;
		m_curAltCamZoom = 1.0f;
		m_targetAltCamZoom = 1.0f;
		m_inAltCameraZone = FALSE;

		m_mapConfig.computeCameraOffset(&m_cameraOffset, &m_angle);
		m_defaultAngle = m_angle;
		m_cameraOffset.x *= m_curAltCamPitch;
		m_cameraOffset.y *= m_curAltCamPitch;

		m_pos.z = 0.0f;
		m_zoom = calcZoomForWorldHeight112(m_heightAboveGround + m_terrainHeightAtPivot);
		m_currentHeightAboveGround = m_heightAboveGround;
		updateScrollPitchOffset112();

		m_altCameraTrigger = TheTerrainLogic
			? TheTerrainLogic->getTriggerAreaByName(AsciiString("AltCamera"))
			: PolygonTrigger::getPolygonTriggerByName(AsciiString("AltCamera"));
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	constexpr Real kMaxGroundLevel = 120.0f;
	const Real accurateGroundLevel = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(m_pos.x, m_pos.y) : 0.0f;
	m_initialGroundLevel = std::min(kMaxGroundLevel, accurateGroundLevel);
	resetPivotToGround();
}

void RA3View::resetPivotToGround()
{
	if (isUsingDecoupled112Camera())
	{
		m_pos.z = 0.0f;
		m_terrainHeightAtPivot = queryCameraTerrainHeight112(m_pos.x, m_pos.y);
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	if (!m_isUserControlled)
	{
		m_pos.z = m_initialGroundLevel;
		m_cameraAreaConstraintsValid = FALSE;
		m_recalcCamera = TRUE;
		return;
	}
	m_pos.z = getHeightAroundPosLegacy(m_pos.x, m_pos.y, kLegacyTerrainSampleSize);
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::setAngle(Real radians)
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5EC4E0:
		Real wrapped = radians;
		normAngle112(wrapped);
		const Real from = getAngle();
		if (!RA3Tutorial::state().letterbox)
			RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_TURNED, std::fabs(wrapped - from));
		m_angle = wrapped;
		stopDoingScriptedCamera();
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;
		recalcCameraTransformAndClamp112();
		if (m_zoomLimited && m_mapConfig.m_polyTrigger != nullptr && m_3DCamera != nullptr)
		{
			const Vector3 camEye = m_3DCamera->Get_Position();
			const Real offX = (camEye.X - m_pos.x) * 0.25f;
			const Real offY = (camEye.Y - m_pos.y) * 0.25f;
			Coord3D shifted = { m_pos.x + offX, m_pos.y + offY, m_pos.z };
			m_mapConfig.clampToPolygonConstraint(&shifted);
			m_pos.x = shifted.x - offX;
			m_pos.y = shifted.y - offY;
		}
		return;
	}

	const Real from = getAngle();
	View::setAngle(radians);
	stopDoingScriptedCamera();
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	m_recalcCamera = TRUE;
	if (!RA3Tutorial::state().letterbox)
		RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_TURNED, std::fabs(getAngle() - from));
}

void RA3View::setPitch(Real radians)
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5EC610 + 0x51CA20: delta pitch clamped to [-0.62831855, +0.62831855] (+-36 deg).
		m_pitch = clamp(-kRA3PitchDeltaLimitRad112, radians, kRA3PitchDeltaLimitRad112);
		stopDoingScriptedCamera();
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	View::setPitch(radians);
	stopDoingScriptedCamera();
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::setDefaultPitch(Real radians)
{
	if (isUsingDecoupled112Camera())
	{
		m_defaultPitch = clamp(-kRA3PitchDeltaLimitRad112, radians, kRA3PitchDeltaLimitRad112);
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	View::setDefaultPitch(radians);
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

Real RA3View::getDefaultPitch()
{
	if (isUsingDecoupled112Camera())
		return m_defaultPitch;
	return getDefaultPitchLegacy();
}

void RA3View::setRoll112(Real radians)
{
	// 0x5EC650:
	m_roll = radians;
	stopDoingScriptedCamera();
	if (isUsingDecoupled112Camera())
		recalcCameraTransformAndClamp112();
	else
		m_recalcCamera = TRUE;
}

void RA3View::setAngleToDefault()
{
	if (isUsingDecoupled112Camera())
	{
		m_mapConfig.computeCameraOffset(&m_cameraOffset, &m_angle);
		m_defaultAngle = m_angle;
		m_cameraOffset.x *= m_curAltCamPitch;
		m_cameraOffset.y *= m_curAltCamPitch;
		recalcCameraTransformAndClamp112();
		return;
	}

	View::setAngleToDefault();
	m_recalcCamera = TRUE;
}

void RA3View::setPitchToDefault()
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5EC690: resets delta pitch to 0, FXPitch to 1, FOV to 50 deg.
		m_defaultPitch = 0.0f;
		m_pitch = 0.0f;
		m_FXPitch = 1.0f;
		m_FOV = kRA3DefaultFovRad112;
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	View::setPitchToDefault();
	m_FXPitch = 1.0f;
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::setDefaultView(Real pitch, Real angle, Real maxHeight)
{
	(void)angle;
	if (isUsingDecoupled112Camera())
	{
		// In 1.12, base pitch (52.5 deg) lives in m_mapConfig / m_cameraOffset; m_defaultPitch is 0.0 delta!
		m_mapConfig.refresh();
		m_defaultPitch = 0.0f;
		m_pitch = 0.0f;
		m_minHeightAboveGround = m_mapConfig.m_minHeight;
		m_maxHeightAboveGround = m_mapConfig.m_maxHeight * maxHeight;
		if (m_minHeightAboveGround > m_maxHeightAboveGround)
			m_maxHeightAboveGround = m_minHeightAboveGround;
		m_heightAboveGround = m_maxHeightAboveGround;
		m_mapConfig.computeCameraOffset(&m_cameraOffset, &m_defaultAngle);
		m_angle = m_defaultAngle;
		m_zoom = calcZoomForWorldHeight112(m_heightAboveGround + m_terrainHeightAtPivot);
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	setDefaultPitch(pitch);
	m_maxHeightAboveGround = (TheGlobalData ? TheGlobalData->m_maxCameraHeight : 550.0f) * maxHeight;
	if (m_minHeightAboveGround > m_maxHeightAboveGround)
		m_maxHeightAboveGround = m_minHeightAboveGround;
}

void RA3View::setHeightAboveGround(Real z)
{
	RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_RAISED, std::fabs(z - getHeightAboveGround()));

	if (isUsingDecoupled112Camera())
	{
		// 0x5EC730: clamp to [mapConfig.minHeight, mapConfig.maxHeight] when m_zoomLimited; zoom settles in update112().
		if (isDoingScriptedCamera())
			return;
		m_heightAboveGround = m_zoomLimited
			? clamp(m_mapConfig.m_minHeight, z, m_mapConfig.m_maxHeight)
			: z;
		stopDoingScriptedCamera();
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	View::setHeightAboveGround(z);
	stopDoingScriptedCamera();
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::setZoom(Real z)
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5EC840: sets m_zoom directly and syncs desired height so test/script snaps hold across ticks.
		if (isDoingScriptedCamera())
			return;
		m_zoom = (m_zoomLimited && z < 0.2f) ? 0.2f : z;
		m_currentHeightAboveGround = m_zoom * m_cameraOffset.z - m_terrainHeightAtPivot;
		m_heightAboveGround = m_currentHeightAboveGround;
		updateScrollPitchOffset112();
		stopDoingScriptedCamera();
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	m_heightAboveGround = m_maxHeightAboveGround * z;
	m_zoom = getDesiredZoomLegacy(m_pos.x, m_pos.y);
	stopDoingScriptedCamera();
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::setZoomToDefault()
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5EC900:
		if (isDoingScriptedCamera())
			return;
		const Real terrainH = queryCameraTerrainHeight112(m_pos.x, m_pos.y);
		m_terrainHeightAtPivot = terrainH;
		m_heightAboveGround = m_mapConfig.m_maxHeight;
		m_zoom = (m_cameraOffset.z <= 0.0f) ? 1.0f : ((m_mapConfig.m_maxHeight + terrainH) / m_cameraOffset.z);
		m_currentHeightAboveGround = m_heightAboveGround;
		updateScrollPitchOffset112();
		stopDoingScriptedCamera();
		m_cameraAreaConstraintsValid = FALSE;
		recalcCameraTransformAndClamp112();
		return;
	}

	m_heightAboveGround = m_maxHeightAboveGround;
	m_zoom = getMaxZoomLegacy(m_pos.x, m_pos.y);
	stopDoingScriptedCamera();
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
}

void RA3View::setFieldOfView(Real angle)
{
	View::setFieldOfView(angle);
	m_cameraAreaConstraintsValid = FALSE;
	m_recalcCamera = TRUE;
	if (isUsingDecoupled112Camera())
		recalcCameraTransformAndClamp112();
}

void RA3View::getLocation(ViewLocation *location)
{
	if (!location)
		return;

	if (isUsingDecoupled112Camera())
	{
		// 0x523810: stores m_heightAboveGround directly in ViewLocation's 4th float!
		location->init(getPosition(), getAngle(), getPitch(), getHeightAboveGround());
		return;
	}

	View::getLocation(location);
	if (RA3ViewControls::savesHeight() && m_maxHeightAboveGround > 0.0f)
		location->init(getPosition(), getAngle(), getPitch(), m_heightAboveGround / m_maxHeightAboveGround);
}

void RA3View::setLocation(const ViewLocation *location)
{
	if (!location || !location->isValid())
		return;

	if (isUsingDecoupled112Camera())
	{
		// 0x51CA60: lookAt + setAngle + setPitch + setHeightAboveGround + forceRedraw!
		lookAt(&location->getPosition());
		setAngle(location->getAngle());
		setPitch(location->getPitch());
		setHeightAboveGround(location->getZoom());
		forceRedraw();
		return;
	}

	View::setLocation(location);
}

Bool RA3View::setPolygonCameraConstraint112(const AsciiString &triggerName)
{
	if (triggerName.isEmpty())
	{
		m_mapConfig.clearPolygonConstraint();
		return FALSE;
	}
	const Bool clamped = m_mapConfig.bindPolygonConstraint(triggerName, &m_pos);
	if (isUsingDecoupled112Camera())
		recalcCameraTransformAndClamp112();
	return clamped;
}

// =================================================================================================
// 3D Camera Accessors, Camera Lock, Shake, Post Effects
// =================================================================================================

Coord3D RA3View::get3DCameraPosition() const
{
	if (!m_3DCamera)
		return Coord3D{ 0.0f, 0.0f, 0.0f };
	const Vector3 p = m_3DCamera->Get_Position();
	return Coord3D{ p.X, p.Y, p.Z };
}

Coord3D RA3View::get3DCameraDirection() const
{
	if (!m_3DCamera)
		return Coord3D{ 0.0f, 0.0f, 0.0f };
	const Vector3 f = m_3DCamera->Get_Forward_Dir();
	return Coord3D{ f.X, f.Y, f.Z };
}

void RA3View::set3DCameraLookAt(const Coord3D &pos, const Coord3D &dir, Real roll)
{
	if (!m_3DCamera)
		return;
	Matrix3D transform;
	transform.Look_At_Dir(Vector3(pos.x, pos.y, pos.z), Vector3(dir.x, dir.y, dir.z), roll);
	setCameraTransform(transform);
	m_recalcCamera = FALSE;
}

void RA3View::setCameraLock(ObjectID id)
{
	if (TheGlobalData && TheGlobalData->m_disableCameraMovement && id != INVALID_ID)
		return;
	View::setCameraLock(id);
	removeScriptedState(Scripted_CameraLock);
	if (id == INVALID_ID)
	{
		m_followHeight = 0.0f;
		m_followHeightNow = 0.0f;
		m_followFactor = -1.0f;
	}
}

void RA3View::setSnapMode(CameraLockType lockType, Real lockDist)
{
	View::setSnapMode(lockType, lockDist);
	if (lockType != LOCK_TETHER)
	{
		addScriptedState(Scripted_CameraLock);
		m_followFactor = -1.0f;
	}
}

void RA3View::followAtHeight(Real height)
{
	// 0x51C960:
	m_followHeightNow = (m_followHeight == 0.0f) ? m_heightAboveGround : m_followHeight;
	m_followHeight = height;
	m_followFactor = -1.0f;
}

void RA3View::setBloomIntensity(Real intensity)
{
	RA3Terrain::MapPostEffects &fx = RA3Terrain::mapPostEffects();
	if (fx.bloom)
		fx.bloomIntensity = intensity;
}

void RA3View::setLookupTexture(const AsciiString &name)
{
	RA3Terrain::MapPostEffects &fx = RA3Terrain::mapPostEffects();
	if (fx.lookupTable)
		fx.lookupTexture = name.str();
}

void RA3View::Add_Camera_Shake(const Coord3D &position, float radius, float duration, float power)
{
	CameraShakerSystem.Add_Camera_Shake(Vector3(position.x, position.y, position.z), radius, duration, power);
}

void RA3View::shake(const Coord3D *epicenter, CameraShakeType shakeType)
{
	if (!epicenter)
		return;

	const Real angle = GameClientRandomValueReal(0.0f, 2.0f * PI);
	m_shakeAngleCos = std::cos(angle);
	m_shakeAngleSin = std::sin(angle);

	if (isUsingDecoupled112Camera())
	{
		// 0x5C42B0: reads Settings_Camera (+40..+68) directly and clamps strictly to MaxShakeIntensity (2.0f).
		const SageCameraSettings &cam = SageCameraSettings::get();
		Real intensity = 0.0f;
		if (shakeType >= SHAKE_SUBTLE && shakeType < SHAKE_COUNT)
			intensity = cam.isLoaded() ? cam.m_shake[shakeType] : 0.0f;

		const Real maxRange = (cam.isLoaded() && cam.m_maxShakeRange > 0.0f)
			? cam.m_maxShakeRange
			: (TheGlobalData ? TheGlobalData->m_maxShakeRange : 100.0f);
		const Real maxIntensity = (cam.isLoaded() && cam.m_maxShakeIntensity > 0.0f)
			? cam.m_maxShakeIntensity
			: (TheGlobalData ? TheGlobalData->m_maxShakeIntensity : 2.0f);

		const Real dx = epicenter->x - m_pos.x;
		const Real dy = epicenter->y - m_pos.y;
		const Real dist = std::sqrt(dx * dx + dy * dy);
		if (dist <= maxRange && maxRange > 0.0f)
		{
			m_shakeIntensity += (1.0f - (dist / maxRange)) * intensity;
			if (m_shakeIntensity > maxIntensity)
				m_shakeIntensity = maxIntensity;
		}
		return;
	}

	// Legacy HEAD fallback:
	Real intensity = 0.0f;
	if (TheGlobalData)
	{
		switch (shakeType)
		{
			case SHAKE_SUBTLE:       intensity = TheGlobalData->m_shakeSubtleIntensity; break;
			case SHAKE_NORMAL:       intensity = TheGlobalData->m_shakeNormalIntensity; break;
			case SHAKE_STRONG:       intensity = TheGlobalData->m_shakeStrongIntensity; break;
			case SHAKE_SEVERE:       intensity = TheGlobalData->m_shakeSevereIntensity; break;
			case SHAKE_CINE_EXTREME: intensity = TheGlobalData->m_shakeCineExtremeIntensity; break;
			case SHAKE_CINE_INSANE:  intensity = TheGlobalData->m_shakeCineInsaneIntensity; break;
			default: break;
		}
		const Coord2D viewPos = getPosition2D();
		const Real dist = std::sqrt(sqr(epicenter->x - viewPos.x) + sqr(epicenter->y - viewPos.y));
		if (dist > TheGlobalData->m_maxShakeRange || TheGlobalData->m_maxShakeRange <= 0.0f)
			return;
		intensity *= 1.0f - (dist / TheGlobalData->m_maxShakeRange);
		m_shakeIntensity += intensity;
		if (m_shakeIntensity > TheGlobalData->m_maxShakeIntensity)
			m_shakeIntensity = 3.0f;
	}
}

void RA3View::stepView()
{
	if (m_shakeIntensity > 0.01f)
	{
		m_shakeOffset.x = m_shakeIntensity * m_shakeAngleCos;
		m_shakeOffset.y = m_shakeIntensity * m_shakeAngleSin;
		m_shakeIntensity *= 0.75f;
		m_shakeAngleCos = -m_shakeAngleCos;
		m_shakeAngleSin = -m_shakeAngleSin;
	}
	else
	{
		m_shakeIntensity = 0.0f;
		m_shakeOffset.x = 0.0f;
		m_shakeOffset.y = 0.0f;
	}
}

void RA3View::updateView()
{
	UPDATE();
}

void RA3View::update()
{
	if (isUsingDecoupled112Camera())
		update112();
	else
		updateLegacy();
}

// =================================================================================================
// Scripted Camera Movements (IDA 0x5E5510, 0x5C3890, 0x5ECF00, 0x5C3980, 0x5B95F0..0x5C3700)
// =================================================================================================

Bool RA3View::isDoingScriptedCamera()
{
	return m_scriptedState != 0;
}

void RA3View::stopDoingScriptedCamera()
{
	m_scriptedState = 0;
}

void RA3View::addScriptedState(ScriptedState state)
{
	m_scriptedState |= state;
	setUserControlled(FALSE);
}

Bool RA3View::updateCameraMovements()
{
	Bool didUpdate = FALSE;

	if (hasScriptedState(Scripted_Zoom))
	{
		zoomCameraOneFrame();
		didUpdate = TRUE;
	}
	if (hasScriptedState(Scripted_Fov))
	{
		fovCameraOneFrame();
		didUpdate = TRUE;
	}
	if (hasScriptedState(Scripted_Pitch))
	{
		pitchCameraOneFrame();
		didUpdate = TRUE;
	}
	if (hasScriptedState(Scripted_Roll))
	{
		rollCameraOneFrame();
		didUpdate = TRUE;
	}
	if (hasScriptedState(Scripted_ResetSlerp))
	{
		resetSlerpOneFrame();
		didUpdate = TRUE;
	}
	if (hasScriptedState(Scripted_Rotate))
	{
		m_previousLookAtPosition = getPosition();
		rotateCameraOneFrame();
		didUpdate = TRUE;
	}
	else if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		m_previousLookAtPosition = getPosition();
		const Real dtMs = (m_cpuOnlyProbe || !TheFramePacer)
			? MSEC_PER_LOGICFRAME_REAL
			: TheFramePacer->getLogicTimeStepMilliseconds(FramePacer::IgnoreFrozenTime);
		moveAlongWaypointPath(dtMs);
		didUpdate = TRUE;
	}
	if (hasScriptedState(Scripted_CameraLock))
		didUpdate = TRUE;

	return didUpdate;
}

void RA3View::moveCameraTo(const Coord3D *o, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut)
{
	(void)shutter;
	if (!o)
		return;

	m_mcwpInfo.waypoints[0] = getPosition();
	m_mcwpInfo.cameraAngle[0] = getAngle();
	m_mcwpInfo.waySegLength[0] = 0.0f;

	m_mcwpInfo.waypoints[1] = getPosition();
	m_mcwpInfo.waySegLength[1] = 0.0f;

	m_mcwpInfo.waypoints[2] = *o;
	m_mcwpInfo.waySegLength[2] = 0.0f;

	m_mcwpInfo.numWaypoints = 2;
	if (milliseconds < 1)
		milliseconds = 1;
	m_mcwpInfo.totalTimeMilliseconds = static_cast<Real>(milliseconds);
	m_mcwpInfo.shutter = 1;
	m_mcwpInfo.ease.setEaseTimes(easeIn / static_cast<Real>(milliseconds), easeOut / static_cast<Real>(milliseconds));
	m_mcwpInfo.curSegment = 1;
	m_mcwpInfo.curSegDistance = 0.0f;
	m_mcwpInfo.totalDistance = 0.0f;

	setupWaypointPath(orient);
	if (m_mcwpInfo.totalTimeMilliseconds == 1.0f)
	{
		moveAlongWaypointPath(1.0f);
		addScriptedState(Scripted_MoveOnWaypointPath);
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	}
}

void RA3View::moveCameraAlongWaypointPath(Waypoint *pWay, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut)
{
	constexpr Real kMinDelta = MAP_XY_FACTOR;

	m_mcwpInfo.waypoints[0] = getPosition();
	m_mcwpInfo.cameraAngle[0] = getAngle();
	m_mcwpInfo.waySegLength[0] = 0.0f;
	m_mcwpInfo.waypoints[1] = getPosition();
	m_mcwpInfo.numWaypoints = 1;
	if (milliseconds < 1)
		milliseconds = 1;
	m_mcwpInfo.totalTimeMilliseconds = static_cast<Real>(milliseconds);
	m_mcwpInfo.shutter = static_cast<Int>(shutter / MSEC_PER_LOGICFRAME_REAL);
	if (m_mcwpInfo.shutter < 1)
		m_mcwpInfo.shutter = 1;
	m_mcwpInfo.ease.setEaseTimes(easeIn / static_cast<Real>(milliseconds), easeOut / static_cast<Real>(milliseconds));

	while (pWay && m_mcwpInfo.numWaypoints < RA3_MAX_WAYPOINTS)
	{
		m_mcwpInfo.numWaypoints++;
		m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints] = *pWay->getLocation();
		pWay = (pWay->getNumLinks() > 0) ? pWay->getLink(0) : nullptr;

		const Vector2 dir(
			m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints].x - m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints - 1].x,
			m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints].y - m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints - 1].y);
		if (dir.Length() < kMinDelta)
		{
			if (pWay)
				m_mcwpInfo.numWaypoints--;
			else
			{
				m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints - 1] = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
				m_mcwpInfo.numWaypoints--;
			}
		}
	}
	setupWaypointPath(orient);
}

void RA3View::setupWaypointPath(Bool orient)
{
	m_mcwpInfo.curSegment = 1;
	m_mcwpInfo.curSegDistance = 0.0f;
	m_mcwpInfo.totalDistance = 0.0f;
	m_mcwpInfo.rollingAverageFrames = 1;
	Real angle = getAngle();

	for (Int i = 1; i < m_mcwpInfo.numWaypoints; ++i)
	{
		const Vector2 dir(m_mcwpInfo.waypoints[i + 1].x - m_mcwpInfo.waypoints[i].x,
		                  m_mcwpInfo.waypoints[i + 1].y - m_mcwpInfo.waypoints[i].y);
		const Real dirLength = dir.Length();
		m_mcwpInfo.waySegLength[i] = dirLength;
		m_mcwpInfo.totalDistance += dirLength;
		if (orient && dirLength >= 0.1f)
		{
			angle = WWMath::Acos(clamp(-1.0f, dir.X / dirLength, 1.0f));
			if (dir.Y < 0.0f)
				angle = -angle;
			angle -= PI / 2.0f;
			normAngle112(angle);
		}
		m_mcwpInfo.cameraAngle[i] = angle;
	}

	m_mcwpInfo.cameraAngle[1] = getAngle();
	m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints] = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints - 1];
	for (Int i = m_mcwpInfo.numWaypoints - 1; i > 1; --i)
		m_mcwpInfo.cameraAngle[i] = (m_mcwpInfo.cameraAngle[i] + m_mcwpInfo.cameraAngle[i - 1]) * 0.5f;
	m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints + 1] = m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints];

	if (m_mcwpInfo.totalDistance < 1.0f)
	{
		m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints - 1] += 1.0f - m_mcwpInfo.totalDistance;
		m_mcwpInfo.totalDistance = 1.0f;
	}

	const Coord3D finalPos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	const Real newGround = isUsingDecoupled112Camera()
		? 0.0f
		: (TheTerrainLogic ? TheTerrainLogic->getGroundHeight(finalPos.x, finalPos.y) : 0.0f);
	Real curDistance = 0.0f;
	for (Int i = 0; i <= m_mcwpInfo.numWaypoints + 1; ++i)
	{
		const Real factor2 = curDistance / m_mcwpInfo.totalDistance;
		const Real factor1 = 1.0f - factor2;
		m_mcwpInfo.timeMultiplier[i] = m_timeMultiplier;
		m_mcwpInfo.waypoints[i].z = isUsingDecoupled112Camera() ? 0.0f : (m_pos.z * factor1 + newGround * factor2);
		curDistance += m_mcwpInfo.waySegLength[i];
	}

	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints + 1] = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Coord3D cur = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Coord3D prev = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints - 1];
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints + 1].x += cur.x - prev.x;
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints + 1].y += cur.y - prev.y;
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints + 1].z = newGround;
	m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints + 1] = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints];

	cur = m_mcwpInfo.waypoints[2];
	prev = m_mcwpInfo.waypoints[1];
	m_mcwpInfo.waypoints[0].x -= cur.x - prev.x;
	m_mcwpInfo.waypoints[0].y -= cur.y - prev.y;

	if (m_mcwpInfo.numWaypoints > 1)
		addScriptedState(Scripted_MoveOnWaypointPath);
	else
		removeScriptedState(Scripted_MoveOnWaypointPath);

	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	removeScriptedState(Scripted_Rotate | Scripted_ResetSlerp);
	m_mcwpInfo.elapsedTimeMilliseconds = 0.0f;
	m_mcwpInfo.curShutter = m_mcwpInfo.shutter;
}

void RA3View::moveAlongWaypointPath(Real milliseconds)
{
	m_mcwpInfo.elapsedTimeMilliseconds += milliseconds;
	if (TheGlobalData && TheGlobalData->m_disableCameraMovement)
	{
		if (m_mcwpInfo.elapsedTimeMilliseconds > m_mcwpInfo.totalTimeMilliseconds)
		{
			removeScriptedState(Scripted_MoveOnWaypointPath);
			m_freezeTimeForCameraMovement = FALSE;
		}
		return;
	}

	if (m_mcwpInfo.elapsedTimeMilliseconds > m_mcwpInfo.totalTimeMilliseconds)
	{
		removeScriptedState(Scripted_MoveOnWaypointPath);
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;
		m_freezeTimeForCameraMovement = FALSE;
		View::setAngle(m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints]);

		Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		if (isUsingDecoupled112Camera())
		{
			pos.z = 0.0f;
			setPosition(pos);
			m_terrainHeightAtPivot = queryCameraTerrainHeight112(pos.x, pos.y);
			m_cameraAreaConstraints.lo.x = std::min(m_cameraAreaConstraints.lo.x, pos.x);
			m_cameraAreaConstraints.hi.x = std::max(m_cameraAreaConstraints.hi.x, pos.x);
			m_cameraAreaConstraints.lo.y = std::min(m_cameraAreaConstraints.lo.y, pos.y);
			m_cameraAreaConstraints.hi.y = std::max(m_cameraAreaConstraints.hi.y, pos.y);
		}
		else
		{
			setPosition(pos);
			m_cameraAreaConstraints.lo.x = std::min(m_cameraAreaConstraints.lo.x, pos.x);
			m_cameraAreaConstraints.hi.x = std::max(m_cameraAreaConstraints.hi.x, pos.x);
			m_cameraAreaConstraints.lo.y = std::min(m_cameraAreaConstraints.lo.y, pos.y);
			m_cameraAreaConstraints.hi.y = std::max(m_cameraAreaConstraints.hi.y, pos.y);
		}
		return;
	}

	const Real totalTime = m_mcwpInfo.totalTimeMilliseconds;
	const Real deltaTime = m_mcwpInfo.ease(m_mcwpInfo.elapsedTimeMilliseconds / totalTime) -
	                       m_mcwpInfo.ease((m_mcwpInfo.elapsedTimeMilliseconds - milliseconds) / totalTime);
	m_mcwpInfo.curSegDistance += deltaTime * m_mcwpInfo.totalDistance;

	while (m_mcwpInfo.curSegDistance >= m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment])
	{
		if (hasScriptedState(Scripted_MoveOnWaypointPath))
			m_cameraArrivedAtWaypointOnPathFlag = TRUE;
		m_mcwpInfo.curSegDistance -= m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment];
		m_mcwpInfo.curSegment++;
		if (m_mcwpInfo.curSegment >= m_mcwpInfo.numWaypoints)
		{
			m_mcwpInfo.totalTimeMilliseconds = 0.0f;
			return;
		}
	}

	Real avgFactor = 1.0f / static_cast<Real>(std::max(1, m_mcwpInfo.rollingAverageFrames));
	m_mcwpInfo.curShutter--;
	if (m_mcwpInfo.curShutter > 0)
		return;
	m_mcwpInfo.curShutter = m_mcwpInfo.shutter;

	Real factor = m_mcwpInfo.curSegDistance / m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment];
	if (m_mcwpInfo.curSegment == m_mcwpInfo.numWaypoints - 1)
		avgFactor = avgFactor + (1.0f - avgFactor) * factor;

	const Real factor1 = 1.0f - factor;
	const Real factor2 = 1.0f - factor1;
	Real angle1 = m_mcwpInfo.cameraAngle[m_mcwpInfo.curSegment];
	const Real angle2 = m_mcwpInfo.cameraAngle[m_mcwpInfo.curSegment + 1];
	if (angle2 - angle1 > PI)
		angle1 += 2.0f * PI;
	if (angle2 - angle1 < -PI)
		angle1 -= 2.0f * PI;
	Real angle = angle1 * factor1 + angle2 * factor2;
	normAngle112(angle);
	Real deltaAngle = angle - m_angle;
	normAngle112(deltaAngle);
	View::setAngle(m_angle + avgFactor * deltaAngle);

	const Real tm = m_mcwpInfo.timeMultiplier[m_mcwpInfo.curSegment] * factor1 +
	                m_mcwpInfo.timeMultiplier[m_mcwpInfo.curSegment + 1] * factor2;
	m_timeMultiplier = REAL_TO_INT_FLOOR(0.5f + tm);

	Coord3D start, mid, end;
	if (factor < 0.5f)
	{
		start = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment - 1];
		start.x = (start.x + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].x) * 0.5f;
		start.y = (start.y + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].y) * 0.5f;
		mid = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		end = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		end.x = (end.x + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1].x) * 0.5f;
		end.y = (end.y + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1].y) * 0.5f;
		factor += 0.5f;
	}
	else
	{
		start = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		start.x = (start.x + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1].x) * 0.5f;
		start.y = (start.y + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1].y) * 0.5f;
		mid = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1];
		end = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1];
		end.x = (end.x + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 2].x) * 0.5f;
		end.y = (end.y + m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 2].y) * 0.5f;
		factor -= 0.5f;
	}

	Coord3D result = start;
	result.x += factor * (end.x - start.x) + (1.0f - factor) * factor * (mid.x - end.x + mid.x - start.x);
	result.y += factor * (end.y - start.y) + (1.0f - factor) * factor * (mid.y - end.y + mid.y - start.y);
	result.z = isUsingDecoupled112Camera()
		? 0.0f
		: (m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].z * factor1 +
		   m_mcwpInfo.waypoints[m_mcwpInfo.curSegment + 1].z * factor2);

	setPosition(result);
	m_cameraAreaConstraints.lo.x = std::min(m_cameraAreaConstraints.lo.x, result.x);
	m_cameraAreaConstraints.hi.x = std::max(m_cameraAreaConstraints.hi.x, result.x);
	m_cameraAreaConstraints.lo.y = std::min(m_cameraAreaConstraints.lo.y, result.y);
	m_cameraAreaConstraints.hi.y = std::max(m_cameraAreaConstraints.hi.y, result.y);
}

void RA3View::resetCamera(const Coord3D *location, Int milliseconds, Real easeIn, Real easeOut)
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5ECF00 + 0x5C3980:
		m_mapConfig.refresh();
		Matrix3D startMat(true);
		buildCameraMatrix112(&startMat, TRUE);

		stopDoingScriptedCamera();
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;
		m_cameraLock = INVALID_ID;
		m_cameraLockDrawable = nullptr;
		m_followHeight = 0.0f;
		m_followHeightNow = 0.0f;
		m_followFactor = -1.0f;

		if (location)
		{
			m_pos.x = location->x;
			m_pos.y = location->y;
		}
		m_pos.z = 0.0f;

		const Real newTerrainH = queryCameraTerrainHeight112(m_pos.x, m_pos.y);
		if (newTerrainH != m_terrainHeightAtPivot)
		{
			m_terrainHeightAtPivot = newTerrainH;
			m_cameraAreaConstraintsValid = FALSE;
		}

		m_minHeightAboveGround = m_mapConfig.m_minHeight;
		m_maxHeightAboveGround = m_mapConfig.m_maxHeight;
		m_heightAboveGround = m_mapConfig.m_maxHeight;
		m_mapConfig.computeCameraOffset(&m_cameraOffset, &m_angle);
		m_defaultAngle = m_angle;
		m_defaultPitch = 0.0f;
		m_pitch = 0.0f;
		m_roll = 0.0f;
		m_FXPitch = 1.0f;
		m_FOV = kRA3DefaultFovRad112;
		m_curAltCamPitch = 1.0f;
		m_targetAltCamPitch = 1.0f;
		m_curAltCamZoom = 1.0f;
		m_targetAltCamZoom = 1.0f;
		m_inAltCameraZone = FALSE;
		m_zoom = (m_cameraOffset.z <= 0.0f) ? 1.0f : ((m_heightAboveGround + m_terrainHeightAtPivot) / m_cameraOffset.z);
		m_currentHeightAboveGround = m_heightAboveGround;
		updateScrollPitchOffset112();

		recalcCameraTransformAndClamp112();
		if (milliseconds > 1 && m_3DCamera)
		{
			m_resetSlerpInfo.startTransform = startMat;
			m_resetSlerpInfo.endTransform = m_3DCamera->Get_Transform();
			m_resetSlerpInfo.numFrames = std::max(1, static_cast<Int>(milliseconds / MSEC_PER_LOGICFRAME_REAL));
			m_resetSlerpInfo.curFrame = 0;
			m_resetSlerpInfo.ease.setEaseTimes(easeIn / static_cast<Real>(milliseconds),
			                                   easeOut / static_cast<Real>(milliseconds));
			addScriptedState(Scripted_ResetSlerp);
			setCameraTransform(startMat);
		}
		return;
	}

	// Legacy HEAD fallback:
	if (!location)
		return;
	moveCameraTo(location, milliseconds, 0, FALSE, easeIn, easeOut);
	m_mcwpInfo.cameraAngle[2] = 0.0f;
	View::setAngle(m_mcwpInfo.cameraAngle[0]);
	zoomCamera(getMaxZoomLegacy(location->x, location->y), milliseconds, easeIn, easeOut);
	pitchCamera(1.0f, milliseconds, easeIn, easeOut);
}

void RA3View::resetSlerpOneFrame()
{
	// 0x5C3980: matrix quaternion slerp + translation lerp from startTransform to endTransform.
	if (m_resetSlerpInfo.curFrame <= m_resetSlerpInfo.numFrames && m_resetSlerpInfo.numFrames > 0)
	{
		const Real t = m_resetSlerpInfo.ease(static_cast<Real>(m_resetSlerpInfo.curFrame) /
		                                     static_cast<Real>(m_resetSlerpInfo.numFrames));
		const Quaternion q0 = Build_Quaternion(m_resetSlerpInfo.startTransform);
		const Quaternion q1 = Build_Quaternion(m_resetSlerpInfo.endTransform);
		Quaternion qInterp;
		Slerp(qInterp, q0, q1, t);

		Matrix3D blended(true);
		Build_Matrix3D(qInterp, blended);
		const Vector3 p0 = m_resetSlerpInfo.startTransform.Get_Translation();
		const Vector3 p1 = m_resetSlerpInfo.endTransform.Get_Translation();
		Vector3 pInterp;
		Vector3::Lerp(p0, p1, t, &pInterp);
		blended.Set_Translation(pInterp);
		setCameraTransform(blended);
		m_resetSlerpInfo.curFrame++;
	}
	if (m_resetSlerpInfo.curFrame >= m_resetSlerpInfo.numFrames)
	{
		removeScriptedState(Scripted_ResetSlerp);
		setCameraTransform(m_resetSlerpInfo.endTransform);
	}
}

void RA3View::rotateCamera(Real rotations, Int milliseconds, Real easeIn, Real easeOut)
{
	// 0x5B95F0:
	m_rcInfo.numHoldFrames = 0;
	m_rcInfo.trackObject = FALSE;
	if (milliseconds < 1)
		milliseconds = 1;
	m_rcInfo.numFrames = std::max(1, static_cast<Int>(milliseconds / MSEC_PER_LOGICFRAME_REAL));
	m_rcInfo.curFrame = 0;
	addScriptedState(Scripted_Rotate);
	m_rcInfo.startAngle = m_angle;
	m_rcInfo.endAngle = m_angle + 2.0f * PI * rotations;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn / static_cast<Real>(milliseconds), easeOut / static_cast<Real>(milliseconds));

	removeScriptedState(Scripted_MoveOnWaypointPath | Scripted_ResetSlerp);
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
}

void RA3View::rotateCameraTowardObject(ObjectID id, Int milliseconds, Int holdMilliseconds, Real easeIn, Real easeOut)
{
	// 0x5B96B0:
	m_rcInfo.trackObject = TRUE;
	if (holdMilliseconds < 1)
		holdMilliseconds = 0;
	m_rcInfo.numHoldFrames = static_cast<Int>(holdMilliseconds / MSEC_PER_LOGICFRAME_REAL);
	if (m_rcInfo.numHoldFrames < 1)
		m_rcInfo.numHoldFrames = 0;

	if (milliseconds < 1)
		milliseconds = 1;
	m_rcInfo.numFrames = std::max(1, static_cast<Int>(milliseconds / MSEC_PER_LOGICFRAME_REAL));
	m_rcInfo.curFrame = 0;
	addScriptedState(Scripted_Rotate);
	m_rcInfo.targetObjectID = id;
	if (const Object *obj = (id != INVALID_ID && TheGameLogic) ? TheGameLogic->findObjectByID(id) : nullptr)
		m_rcInfo.targetObjectPos = *obj->getPosition();
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn / static_cast<Real>(milliseconds), easeOut / static_cast<Real>(milliseconds));

	removeScriptedState(Scripted_MoveOnWaypointPath | Scripted_ResetSlerp);
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
}

void RA3View::rotateCameraTowardPosition(const Coord3D *pLoc, Int milliseconds, Real easeIn, Real easeOut, Bool reverseRotation)
{
	// 0x5C3160:
	if (!pLoc)
		return;
	m_rcInfo.numHoldFrames = 0;
	m_rcInfo.trackObject = FALSE;
	if (milliseconds < 1)
		milliseconds = 1;
	m_rcInfo.numFrames = std::max(1, static_cast<Int>(milliseconds / MSEC_PER_LOGICFRAME_REAL));

	const Coord2D curPos = getPosition2D();
	const Vector2 dir(pLoc->x - curPos.x, pLoc->y - curPos.y);
	const Real dirLength = dir.Length();
	if (dirLength < 0.1f)
		return;

	Real angle = WWMath::Acos(clamp(-1.0f, dir.X / dirLength, 1.0f));
	if (dir.Y < 0.0f)
		angle = -angle;
	angle -= PI / 2.0f;
	normAngle112(angle);

	if (reverseRotation)
		angle += (m_angle < angle) ? (-2.0f * WWMATH_PI) : (2.0f * WWMATH_PI);

	m_rcInfo.curFrame = 0;
	addScriptedState(Scripted_Rotate);
	m_rcInfo.startAngle = m_angle;
	m_rcInfo.endAngle = angle;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn / static_cast<Real>(milliseconds), easeOut / static_cast<Real>(milliseconds));

	removeScriptedState(Scripted_MoveOnWaypointPath | Scripted_ResetSlerp);
	m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	if (milliseconds == 1)
		rotateCameraOneFrame();
}

void RA3View::zoomCamera(Real finalZoom, Int milliseconds, Real easeIn, Real easeOut)
{
	// 0x5C3320:
	const Int clampedMs = (milliseconds < 1) ? 1 : milliseconds;
	m_zcInfo.numFrames = std::max(1, static_cast<Int>(clampedMs / MSEC_PER_LOGICFRAME_REAL));
	m_zcInfo.curFrame = 0;
	addScriptedState(Scripted_Zoom);
	m_zcInfo.startVal = m_zoom;
	m_zcInfo.endVal = finalZoom;
	m_zcInfo.startTimeMultiplier = m_timeMultiplier;
	m_zcInfo.endTimeMultiplier = m_timeMultiplier;
	m_zcInfo.ease.setEaseTimes(easeIn / static_cast<Real>(clampedMs), easeOut / static_cast<Real>(clampedMs));
	if (clampedMs == 1)
	{
		zoomCameraOneFrame();
		if (isUsingDecoupled112Camera())
		{
			m_syncHeightAfterInstantZoom112 = TRUE;
			m_currentHeightAboveGround = m_zoom * m_cameraOffset.z - m_terrainHeightAtPivot;
			m_heightAboveGround = m_currentHeightAboveGround;
			recalcCameraTransformAndClamp112();
		}
	}
}

void RA3View::pitchCamera(Real finalPitch, Int milliseconds, Real easeIn, Real easeOut)
{
	// 0x5C3480:
	const Int clampedMs = (milliseconds < 1) ? 1 : milliseconds;
	m_pcInfo.numFrames = std::max(1, static_cast<Int>(clampedMs / MSEC_PER_LOGICFRAME_REAL));
	m_pcInfo.curFrame = 0;
	addScriptedState(Scripted_Pitch);
	m_pcInfo.startVal = m_FXPitch;
	m_pcInfo.endVal = finalPitch;
	m_pcInfo.startTimeMultiplier = m_timeMultiplier;
	m_pcInfo.endTimeMultiplier = m_timeMultiplier;
	m_pcInfo.ease.setEaseTimes(easeIn / static_cast<Real>(clampedMs), easeOut / static_cast<Real>(clampedMs));
	if (clampedMs == 1)
	{
		pitchCameraOneFrame();
		if (isUsingDecoupled112Camera())
			recalcCameraTransformAndClamp112();
	}
}

void RA3View::rotateCameraOneFrame()
{
	// 0x5E5910:
	m_rcInfo.curFrame++;
	if (TheGlobalData && TheGlobalData->m_disableCameraMovement)
	{
		if (m_rcInfo.curFrame >= m_rcInfo.numFrames + m_rcInfo.numHoldFrames)
		{
			removeScriptedState(Scripted_Rotate);
			m_freezeTimeForCameraMovement = FALSE;
		}
		return;
	}

	if (m_rcInfo.trackObject)
	{
		if (m_rcInfo.curFrame <= m_rcInfo.numFrames + m_rcInfo.numHoldFrames)
		{
			if (const Object *obj = TheGameLogic ? TheGameLogic->findObjectByID(m_rcInfo.targetObjectID) : nullptr)
				m_rcInfo.targetObjectPos = *obj->getPosition();

			const Vector2 dir(m_rcInfo.targetObjectPos.x - m_pos.x, m_rcInfo.targetObjectPos.y - m_pos.y);
			const Real dirLength = dir.Length();
			if (dirLength >= 0.1f)
			{
				Real angle = WWMath::Acos(clamp(-1.0f, dir.X / dirLength, 1.0f));
				if (dir.Y < 0.0f)
					angle = -angle;
				angle -= PI / 2.0f;
				normAngle112(angle);

				if (m_rcInfo.curFrame <= m_rcInfo.numFrames)
				{
					const Real factor = m_rcInfo.ease(static_cast<Real>(m_rcInfo.curFrame) / static_cast<Real>(m_rcInfo.numFrames));
					Real angleDiff = angle - m_angle;
					normAngle112(angleDiff);
					View::setAngle(m_angle + angleDiff * factor);
					m_timeMultiplier = m_rcInfo.startTimeMultiplier +
						REAL_TO_INT_FLOOR(0.5f + (m_rcInfo.endTimeMultiplier - m_rcInfo.startTimeMultiplier) * factor);
				}
				else
				{
					View::setAngle(angle);
				}
			}
		}
	}
	else if (m_rcInfo.curFrame <= m_rcInfo.numFrames)
	{
		const Real factor = m_rcInfo.ease(static_cast<Real>(m_rcInfo.curFrame) / static_cast<Real>(m_rcInfo.numFrames));
		const Real angle = WWMath::Lerp(m_rcInfo.startAngle, m_rcInfo.endAngle, factor);
		View::setAngle(angle);
		m_timeMultiplier = m_rcInfo.startTimeMultiplier +
			REAL_TO_INT_FLOOR(0.5f + (m_rcInfo.endTimeMultiplier - m_rcInfo.startTimeMultiplier) * factor);
	}

	if (m_rcInfo.curFrame >= m_rcInfo.numFrames + m_rcInfo.numHoldFrames)
	{
		removeScriptedState(Scripted_Rotate);
		m_freezeTimeForCameraMovement = FALSE;
		if (!m_rcInfo.trackObject)
			View::setAngle(m_rcInfo.endAngle);
	}
}

void RA3View::zoomCameraOneFrame()
{
	// 0x5B9920:
	m_zcInfo.curFrame++;
	if (TheGlobalData && TheGlobalData->m_disableCameraMovement)
	{
		if (m_zcInfo.curFrame >= m_zcInfo.numFrames)
			removeScriptedState(Scripted_Zoom);
		return;
	}
	if (m_zcInfo.curFrame <= m_zcInfo.numFrames)
	{
		const Real factor = m_zcInfo.ease(static_cast<Real>(m_zcInfo.curFrame) / static_cast<Real>(m_zcInfo.numFrames));
		m_zoom = WWMath::Lerp(m_zcInfo.startVal, m_zcInfo.endVal, factor);
	}
	if (m_zcInfo.curFrame >= m_zcInfo.numFrames)
	{
		removeScriptedState(Scripted_Zoom);
		m_zoom = m_zcInfo.endVal;
	}
}

void RA3View::pitchCameraOneFrame()
{
	// 0x5B9A40:
	m_pcInfo.curFrame++;
	if (TheGlobalData && TheGlobalData->m_disableCameraMovement)
	{
		if (m_pcInfo.curFrame >= m_pcInfo.numFrames)
			removeScriptedState(Scripted_Pitch);
		return;
	}
	if (m_pcInfo.curFrame <= m_pcInfo.numFrames)
	{
		const Real factor = m_pcInfo.ease(static_cast<Real>(m_pcInfo.curFrame) / static_cast<Real>(m_pcInfo.numFrames));
		m_FXPitch = WWMath::Lerp(m_pcInfo.startVal, m_pcInfo.endVal, factor);
	}
	if (m_pcInfo.curFrame >= m_pcInfo.numFrames)
	{
		removeScriptedState(Scripted_Pitch);
		m_FXPitch = m_pcInfo.endVal;
	}
}

void RA3View::rollCameraOneFrame()
{
	// 0x5B9AC0:
	m_rollInfo.curFrame++;
	if (m_rollInfo.curFrame <= m_rollInfo.numFrames)
	{
		const Real factor = m_rollInfo.ease(static_cast<Real>(m_rollInfo.curFrame) / static_cast<Real>(m_rollInfo.numFrames));
		m_roll = WWMath::Lerp(m_rollInfo.startVal, m_rollInfo.endVal, factor);
	}
	if (m_rollInfo.curFrame >= m_rollInfo.numFrames)
	{
		removeScriptedState(Scripted_Roll);
		m_roll = m_rollInfo.endVal;
	}
}

void RA3View::fovCameraOneFrame()
{
	// 0x5B99A0:
	m_fovInfo.curFrame++;
	if (m_fovInfo.curFrame <= m_fovInfo.numFrames)
	{
		const Real factor = m_fovInfo.ease(static_cast<Real>(m_fovInfo.curFrame) / static_cast<Real>(m_fovInfo.numFrames));
		m_FOV = WWMath::Lerp(m_fovInfo.startVal, m_fovInfo.endVal, factor) * kRA3DegToRad112;
	}
	if (m_fovInfo.curFrame >= m_fovInfo.numFrames)
	{
		removeScriptedState(Scripted_Fov);
		m_FOV = m_fovInfo.endVal * kRA3DegToRad112;
	}
}

Bool RA3View::isCameraMovementFinished()
{
	if (m_viewFilter == FT_VIEW_MOTION_BLUR_FILTER)
	{
		if (m_viewFilterMode == FM_VIEW_MB_IN_AND_OUT_ALPHA ||
		    m_viewFilterMode == FM_VIEW_MB_IN_AND_OUT_SATURATE ||
		    m_viewFilterMode == FM_VIEW_MB_IN_ALPHA ||
		    m_viewFilterMode == FM_VIEW_MB_OUT_ALPHA ||
		    m_viewFilterMode == FM_VIEW_MB_IN_SATURATE ||
		    m_viewFilterMode == FM_VIEW_MB_OUT_SATURATE)
			return TRUE;
	}

	// 0x5B9840: idle when all scripted movements and camera locks are clear.
	if (isUsingDecoupled112Camera())
	{
		return !hasScriptedState(Scripted_Rotate | Scripted_Pitch | Scripted_Zoom |
		                         Scripted_Roll | Scripted_Fov | Scripted_ResetSlerp |
		                         Scripted_MoveOnWaypointPath) &&
		       m_cameraLock == INVALID_ID && m_cameraLockDrawable == nullptr;
	}

	return !hasScriptedState(Scripted_Rotate | Scripted_Pitch | Scripted_Zoom | Scripted_MoveOnWaypointPath);
}

void RA3View::cameraModFinalZoom(Real finalZoom, Real easeIn, Real easeOut)
{
	if (isUsingDecoupled112Camera())
	{
		// 0x5C35A0: targetZoom = ((maxHeight + sample5PtMax(x, y)) / m_cameraOffset.z) * finalZoom.
		const Real maxH = m_mapConfig.m_maxHeight;
		const Real offZ = (m_cameraOffset.z > 0.0f) ? m_cameraOffset.z : 1.0f;
		if (hasScriptedState(Scripted_Rotate))
		{
			const Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame) * TheW3DFrameLengthInMsec;
			const Real targetZoom = ((maxH + sample5PtMaxCameraHeight(m_pos.x, m_pos.y)) / offZ) * finalZoom;
			zoomCamera(targetZoom, static_cast<Int>(time), time * easeIn, time * easeOut);
		}
		if (hasScriptedState(Scripted_MoveOnWaypointPath))
		{
			const Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
			const Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
			const Real targetZoom = ((maxH + sample5PtMaxCameraHeight(pos.x, pos.y)) / offZ) * finalZoom;
			zoomCamera(targetZoom, static_cast<Int>(time), time * easeIn, time * easeOut);
		}
		return;
	}

	if (hasScriptedState(Scripted_Rotate))
	{
		const Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame) * TheW3DFrameLengthInMsec;
		zoomCamera(finalZoom * getMaxZoomLegacy(m_pos.x, m_pos.y), static_cast<Int>(time), time * easeIn, time * easeOut);
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		const Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		const Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
		zoomCamera(finalZoom * getMaxZoomLegacy(pos.x, pos.y), static_cast<Int>(time), time * easeIn, time * easeOut);
	}
}

void RA3View::cameraModFinalPitch(Real finalPitch, Real easeIn, Real easeOut)
{
	// 0x5B9780:
	if (hasScriptedState(Scripted_Rotate))
	{
		const Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame) * TheW3DFrameLengthInMsec;
		pitchCamera(finalPitch, static_cast<Int>(time), time * easeIn, time * easeOut);
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		const Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
		pitchCamera(finalPitch, static_cast<Int>(time), time * easeIn, time * easeOut);
	}
}

void RA3View::cameraModFreezeAngle()
{
	if (hasScriptedState(Scripted_Rotate))
	{
		if (m_rcInfo.trackObject)
			m_rcInfo.targetObjectID = INVALID_ID;
		else
			m_rcInfo.startAngle = m_rcInfo.endAngle = m_angle;
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		for (Int i = 0; i < m_mcwpInfo.numWaypoints; ++i)
			m_mcwpInfo.cameraAngle[i + 1] = m_mcwpInfo.cameraAngle[0];
	}
}

void RA3View::cameraModLookToward(Coord3D *pLoc)
{
	if (!pLoc || hasScriptedState(Scripted_Rotate))
		return;
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		for (Int i = 2; i <= m_mcwpInfo.numWaypoints; ++i)
		{
			Coord3D start = m_mcwpInfo.waypoints[i - 1];
			start.x = (start.x + m_mcwpInfo.waypoints[i].x) * 0.5f;
			start.y = (start.y + m_mcwpInfo.waypoints[i].y) * 0.5f;
			const Coord3D mid = m_mcwpInfo.waypoints[i];
			Coord3D end = m_mcwpInfo.waypoints[i];
			end.x = (end.x + m_mcwpInfo.waypoints[i + 1].x) * 0.5f;
			end.y = (end.y + m_mcwpInfo.waypoints[i + 1].y) * 0.5f;

			constexpr Real kFactor = 0.5f;
			Coord3D result = start;
			result.x += kFactor * (end.x - start.x) + (1.0f - kFactor) * kFactor * (mid.x - end.x + mid.x - start.x);
			result.y += kFactor * (end.y - start.y) + (1.0f - kFactor) * kFactor * (mid.y - end.y + mid.y - start.y);

			const Vector2 dir(pLoc->x - result.x, pLoc->y - result.y);
			const Real dirLength = dir.Length();
			if (dirLength < 0.1f)
				continue;
			Real angle = WWMath::Acos(clamp(-1.0f, dir.X / dirLength, 1.0f));
			if (dir.Y < 0.0f)
				angle = -angle;
			angle -= PI / 2.0f;
			normAngle112(angle);
			m_mcwpInfo.cameraAngle[i] = angle;
		}
		if (m_mcwpInfo.totalTimeMilliseconds == 1.0f)
		{
			moveAlongWaypointPath(1.0f);
			addScriptedState(Scripted_MoveOnWaypointPath);
			m_cameraArrivedAtWaypointOnPathFlag = FALSE;
		}
	}
}

void RA3View::cameraModFinalLookToward(Coord3D *pLoc)
{
	if (!pLoc || hasScriptedState(Scripted_Rotate))
		return;
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		const Int minIdx = std::max(2, m_mcwpInfo.numWaypoints - 1);
		for (Int i = minIdx; i <= m_mcwpInfo.numWaypoints; ++i)
		{
			Coord3D start = m_mcwpInfo.waypoints[i - 1];
			start.x = (start.x + m_mcwpInfo.waypoints[i].x) * 0.5f;
			start.y = (start.y + m_mcwpInfo.waypoints[i].y) * 0.5f;
			const Coord3D mid = m_mcwpInfo.waypoints[i];
			Coord3D end = m_mcwpInfo.waypoints[i];
			end.x = (end.x + m_mcwpInfo.waypoints[i + 1].x) * 0.5f;
			end.y = (end.y + m_mcwpInfo.waypoints[i + 1].y) * 0.5f;

			constexpr Real kFactor = 0.5f;
			Coord3D result = start;
			result.x += kFactor * (end.x - start.x) + (1.0f - kFactor) * kFactor * (mid.x - end.x + mid.x - start.x);
			result.y += kFactor * (end.y - start.y) + (1.0f - kFactor) * kFactor * (mid.y - end.y + mid.y - start.y);

			const Vector2 dir(pLoc->x - result.x, pLoc->y - result.y);
			const Real dirLength = dir.Length();
			if (dirLength < 0.1f)
				continue;
			Real angle = WWMath::Acos(clamp(-1.0f, dir.X / dirLength, 1.0f));
			if (dir.Y < 0.0f)
				angle = -angle;
			angle -= PI / 2.0f;
			normAngle112(angle);

			if (i == m_mcwpInfo.numWaypoints)
				m_mcwpInfo.cameraAngle[i] = angle;
			else
			{
				Real deltaAngle = angle - m_mcwpInfo.cameraAngle[i];
				normAngle112(deltaAngle);
				angle = m_mcwpInfo.cameraAngle[i] + deltaAngle * 0.5f;
				normAngle112(angle);
				m_mcwpInfo.cameraAngle[i] = angle;
			}
		}
	}
}

void RA3View::cameraModFinalMoveTo(Coord3D *pLoc)
{
	// 0x5C3700:
	if (!pLoc || hasScriptedState(Scripted_Rotate))
		return;
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		const Coord3D start = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		const Real dx = pLoc->x - start.x;
		const Real dy = pLoc->y - start.y;
		for (Int i = 2; i <= m_mcwpInfo.numWaypoints; ++i)
		{
			m_mcwpInfo.waypoints[i].x += dx;
			m_mcwpInfo.waypoints[i].y += dy;
		}
	}
}

void RA3View::cameraModFinalTimeMultiplier(Int finalMultiplier)
{
	if (hasScriptedState(Scripted_Zoom))
		m_zcInfo.endTimeMultiplier = finalMultiplier;
	if (hasScriptedState(Scripted_Pitch))
		m_pcInfo.endTimeMultiplier = finalMultiplier;
	if (hasScriptedState(Scripted_Rotate))
		m_rcInfo.endTimeMultiplier = finalMultiplier;
	else if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Real curDistance = 0.0f;
		for (Int i = 0; i < m_mcwpInfo.numWaypoints; ++i)
		{
			curDistance += m_mcwpInfo.waySegLength[i];
			const Real factor2 = curDistance / m_mcwpInfo.totalDistance;
			const Real factor1 = 1.0f - factor2;
			m_mcwpInfo.timeMultiplier[i + 1] = REAL_TO_INT_FLOOR(
				0.5f + m_mcwpInfo.timeMultiplier[i + 1] * factor1 + finalMultiplier * factor2);
		}
	}
	else
	{
		m_timeMultiplier = finalMultiplier;
	}
}

void RA3View::cameraModRollingAverage(Int framesToAverage)
{
	m_mcwpInfo.rollingAverageFrames = std::max(1, framesToAverage);
}

void RA3View::cameraEnableSlaveMode(const AsciiString &thingtemplateName, const AsciiString &boneName)
{
	m_isCameraSlaved = TRUE;
	m_cameraSlaveObjectName = thingtemplateName;
	m_cameraSlaveObjectBoneName = boneName;
}

void RA3View::cameraDisableSlaveMode()
{
	m_isCameraSlaved = FALSE;
}

// =================================================================================================
// Picking, Ray Projection, View Region, Scene Rendering (0x5ED250, 0x5ED4A0, 0x5D4530)
// =================================================================================================

void RA3View::getPickRay(const ICoord2D *screen, Vector3 *rayStart, Vector3 *rayEnd) const
{
	if (!screen || !rayStart || !rayEnd || !m_3DCamera)
		return;
	Real logX = 0.0f, logY = 0.0f;
	const Real screenX = static_cast<Real>(screen->x - m_originX);
	const Real screenY = static_cast<Real>(screen->y - m_originY);
	PixelScreenToW3DLogicalScreen(screenX, screenY, &logX, &logY, m_width, m_height);

	*rayStart = m_3DCamera->Get_Position();
	m_3DCamera->Un_Project(*rayEnd, Vector2(logX, logY));
	*rayEnd -= *rayStart;
	rayEnd->Normalize();
	*rayEnd *= m_3DCamera->Get_Depth() * 2.0f;
	*rayEnd += *rayStart;
}

View::WorldToScreenReturn RA3View::worldToScreenTriReturn(const Coord3D *w, ICoord2D *s)
{
	if (w == nullptr || s == nullptr || m_3DCamera == nullptr)
		return WTS_INVALID;

	const Vector3 world(w->x, w->y, w->z);
	Vector3 screen;
	const CameraClass::ProjectionResType projection = m_3DCamera->Project(screen, world);
	if (projection != CameraClass::INSIDE_FRUSTUM && projection != CameraClass::OUTSIDE_FRUSTUM)
	{
		s->x = 0;
		s->y = 0;
		return WTS_INVALID;
	}

	W3DLogicalScreenToPixelScreen(screen.X, screen.Y, &s->x, &s->y, getWidth(), getHeight());
	s->x += m_originX;
	s->y += m_originY;
	return (projection == CameraClass::INSIDE_FRUSTUM) ? WTS_INSIDE_FRUSTUM : WTS_OUTSIDE_FRUSTUM;
}

PlaneClass::IntersectionResType RA3View::screenToWorldAtZ(const ICoord2D *screen, Coord3D *world, Real z)
{
	if (!screen || !world || !m_3DCamera)
		return PlaneClass::NO_INTERSECTION;

	Vector3 rayStart, rayEnd;
	getPickRay(screen, &rayStart, &rayEnd);

	PlaneClass plane;
	plane.N = Vector3(0.0f, 0.0f, 1.0f);
	plane.D = z;
	float t = 0.0f;
	const PlaneClass::IntersectionResType res = plane.Compute_Intersection(rayStart, rayEnd, &t);
	if (res != PlaneClass::NO_INTERSECTION)
	{
		const Vector3 hit = rayStart + (rayEnd - rayStart) * t;
		world->x = hit.X;
		world->y = hit.Y;
		world->z = z;
	}
	return res;
}

Bool RA3View::screenToTerrain(const ICoord2D *screen, Coord3D *world)
{
	if (screen == nullptr || world == nullptr || TheTerrainRenderObject == nullptr || m_3DCamera == nullptr)
		return FALSE;

	if (m_lastScreenToTerrainValid &&
	    m_lastScreenToTerrainScreen.x == screen->x &&
	    m_lastScreenToTerrainScreen.y == screen->y)
	{
		*world = m_lastScreenToTerrainWorld;
		return TRUE;
	}

	Vector3 rayStart, rayEnd;
	getPickRay(screen, &rayStart, &rayEnd);

	LineSegClass lineseg;
	lineseg.Set(rayStart, rayEnd);
	CastResultStruct result;
	RayCollisionTestClass raytest(lineseg, &result);

	const Bool pickWaterSurface = W3DWorldExtension::get().picksWaterSurface();

	Vector3 intersection(0.0f, 0.0f, 0.0f);
	Bool hasIntersection = FALSE;
	if (TheTerrainRenderObject->Cast_Ray(raytest))
	{
		intersection = result.ContactPoint;
		hasIntersection = TRUE;

		// RA3 1.12 0x005ED4A0 -> 0x0085A780 + 0x008601E0 (E1): when the terrain hit lies underwater,
		// intersect [rayStart, terrainHit] with the water surface plane before checking bridges.
		Real waterZ = 0.0f;
		if (pickWaterSurface && TheTerrainLogic &&
		    TheTerrainLogic->isUnderwater(intersection.X, intersection.Y, &waterZ))
		{
			const Real dz = intersection.Z - rayStart.Z;
			if (dz != 0.0f)
			{
				const Real t = (waterZ - rayStart.Z) / dz;
				if (t >= 0.0f && t <= 1.0f)
				{
					const Real wx = rayStart.X + (intersection.X - rayStart.X) * t;
					const Real wy = rayStart.Y + (intersection.Y - rayStart.Y) * t;
					Real hitWaterZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(wx, wy, &hitWaterZ))
					{
						intersection.Set(wx, wy, hitWaterZ);
					}
				}
			}
		}
	}

	// Pick bridges (0x005ED4A0 -> 0x0085FE30 E1: bridge above terrain/water wins).
	if (TheTerrainLogic)
	{
		Vector3 bridgePt;
		if (Drawable *bridge = TheTerrainLogic->pickBridge(rayStart, rayEnd, &bridgePt))
		{
			(void)bridge;
			if (!hasIntersection || bridgePt.Z > intersection.Z)
			{
				intersection = bridgePt;
				hasIntersection = TRUE;
			}
		}
	}

	if (!hasIntersection)
		return FALSE;

	world->x = intersection.X;
	world->y = intersection.Y;
	world->z = intersection.Z;

	m_lastScreenToTerrainScreen = *screen;
	m_lastScreenToTerrainWorld = *world;
	m_lastScreenToTerrainValid = TRUE;
	return TRUE;
}

Drawable *RA3View::pickDrawable(const ICoord2D *screen, Bool forceAttack, PickType pickType)
{
	if (screen == nullptr || m_3DCamera == nullptr)
		return nullptr;

	GameWindow *window = TheWindowManager ? TheWindowManager->getWindowUnderCursor(screen->x, screen->y) : nullptr;
	while (window)
	{
		if (!BitIsSet(window->winGetStatus(), WIN_STATUS_SEE_THRU))
			return nullptr;
		window = window->winGetParent();
	}

	Vector3 rayStart, rayEnd;
	getPickRay(screen, &rayStart, &rayEnd);

	LineSegClass lineseg;
	lineseg.Set(rayStart, rayEnd);
	CastResultStruct result;
	if (forceAttack)
		result.ComputeContactPoint = true;

	RenderObjClass *renderObj = nullptr;
	RayCollisionTestClass raytest(lineseg, &result, COLL_TYPE_ALL, false, false);
	if (W3DDisplay::m_3DScene && W3DDisplay::m_3DScene->castRay(raytest, false, static_cast<Int>(pickType)))
		renderObj = raytest.CollidedRenderObj;

	Real otherFraction = 1.0f;
	if (Drawable *other = RA3ModelDraw::pick(rayStart, rayEnd, &otherFraction, static_cast<UnsignedInt>(pickType)))
	{
		if (renderObj == nullptr || otherFraction < result.Fraction)
			return other;
	}

	if (renderObj)
	{
		if (DrawableInfo *drawInfo = static_cast<DrawableInfo *>(renderObj->Get_User_Data()))
			return drawInfo->m_drawable;
	}
	return nullptr;
}

Bool RA3View::pickRemembered(const ICoord2D *screen, ObjectID &object, GhostClientInfo &seen)
{
	if (screen == nullptr || !RA3GhostSnapshot::anyShown())
		return FALSE;
	for (GameWindow *window = TheWindowManager ? TheWindowManager->getWindowUnderCursor(screen->x, screen->y) : nullptr;
	     window;
	     window = window->winGetParent())
	{
		if (!BitIsSet(window->winGetStatus(), WIN_STATUS_SEE_THRU))
			return FALSE;
	}
	Vector3 start, end;
	getPickRay(screen, &start, &end);
	return RA3GhostSnapshot::pickGone(start, end - start, object, seen);
}

Int RA3View::iterateDrawablesInRegion(IRegion2D *screenRegion,
                                      Bool (*callback)(Drawable *draw, void *userData),
                                      void *userData)
{
	if (!TheGameClient || !m_3DCamera)
		return 0;

	Bool regionIsPoint = FALSE;
	Region2D normalizedRegion;
	if (screenRegion)
	{
		if (screenRegion->height() == 0 && screenRegion->width() == 0)
			regionIsPoint = TRUE;
		normalizedRegion.lo.x = (static_cast<Real>(screenRegion->lo.x - m_originX) / static_cast<Real>(getWidth())) * 2.0f - 1.0f;
		normalizedRegion.lo.y = -((static_cast<Real>(screenRegion->hi.y - m_originY) / static_cast<Real>(getHeight())) * 2.0f - 1.0f);
		normalizedRegion.hi.x = (static_cast<Real>(screenRegion->hi.x - m_originX) / static_cast<Real>(getWidth())) * 2.0f - 1.0f;
		normalizedRegion.hi.y = -((static_cast<Real>(screenRegion->lo.y - m_originY) / static_cast<Real>(getHeight())) * 2.0f - 1.0f);
	}

	Drawable *onlyDrawableToTest = nullptr;
	if (regionIsPoint)
	{
		const PickType pt = static_cast<PickType>(getPickTypesForContext(TheInGameUI ? TheInGameUI->isInForceAttackMode() : FALSE));
		onlyDrawableToTest = pickDrawable(&screenRegion->lo, TRUE, pt);
		if (onlyDrawableToTest == nullptr)
			return 0;
	}

	Int count = 0;
	for (Drawable *draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable())
	{
		Bool inside = FALSE;
		if (onlyDrawableToTest)
		{
			draw = onlyDrawableToTest;
			inside = TRUE;
		}
		else if (screenRegion == nullptr)
		{
			inside = TRUE;
		}
		else
		{
			const Coord3D pos = *draw->getPosition();
			Vector3 screen;
			if (m_3DCamera->Project(screen, Vector3(pos.x, pos.y, pos.z)) == CameraClass::INSIDE_FRUSTUM &&
			    screen.X >= normalizedRegion.lo.x && screen.X <= normalizedRegion.hi.x &&
			    screen.Y >= normalizedRegion.lo.y && screen.Y <= normalizedRegion.hi.y)
			{
				inside = TRUE;
			}
		}

		if (inside && callback(draw, userData))
			++count;
		if (onlyDrawableToTest != nullptr)
			break;
	}
	return count;
}

void RA3View::getAxisAlignedViewRegion(Region3D &axisAlignedRegion)
{
	Region3D mapExtent;
	if (TheTerrainLogic)
		TheTerrainLogic->getExtent(&mapExtent);
	else
		mapExtent.zero();

	Coord3D box[4];
	if (getScreenCornerWorldPointsAtZ(&box[0], &box[1], &box[2], &box[3], 0.0f) == PlaneClass::INSIDE_SEGMENT)
	{
		axisAlignedRegion.setXYFromPoints(box, ARRAY_SIZE(box));
	}
	else if (WorldHeightMap *heightMap = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr)
	{
		axisAlignedRegion.setXY(heightMap->getDrawRegion2D());
	}
	else
	{
		axisAlignedRegion = mapExtent;
	}

	constexpr Real kSafeValue = 999999.0f;
	axisAlignedRegion.lo.z = mapExtent.lo.z - kSafeValue;
	axisAlignedRegion.hi.z = mapExtent.hi.z + kSafeValue;

	axisAlignedRegion.lo.x -= (kLegacyDrawableOverscan + m_guardBandBias.x);
	axisAlignedRegion.lo.y -= (kLegacyDrawableOverscan + m_guardBandBias.y + 60.0f);
	axisAlignedRegion.hi.x += (kLegacyDrawableOverscan + m_guardBandBias.x);
	axisAlignedRegion.hi.y += (kLegacyDrawableOverscan + m_guardBandBias.y);

	widenViewRegion(mapExtent, axisAlignedRegion);
}

void RA3View::widenViewRegion(const Region3D &mapExtent, Region3D &region)
{
	m_innerRegion = region;
	if (viewRegionWanted())
	{
		Coord3D low[4], high[4];
		if (getScreenCornerWorldPointsAtZ(&low[0], &low[1], &low[2], &low[3], mapExtent.lo.z) == PlaneClass::INSIDE_SEGMENT &&
		    getScreenCornerWorldPointsAtZ(&high[0], &high[1], &high[2], &high[3], mapExtent.hi.z) == PlaneClass::INSIDE_SEGMENT)
		{
			Coord3D all[8];
			for (Int i = 0; i < 4; ++i)
			{
				all[i] = low[i];
				all[4 + i] = high[i];
			}
			const Region3D zeroHour = region;
			m_innerRegion = zeroHour;
			region.setXYFromPoints(all, ARRAY_SIZE(all));
			region.lo.x = std::min(region.lo.x - drawableOverscan(), zeroHour.lo.x);
			region.lo.y = std::min(region.lo.y - drawableOverscan(), zeroHour.lo.y);
			region.hi.x = std::max(region.hi.x + drawableOverscan(), zeroHour.hi.x);
			region.hi.y = std::max(region.hi.y + drawableOverscan(), zeroHour.hi.y);
			region.lo.z = zeroHour.lo.z;
			region.hi.z = zeroHour.hi.z;
			logViewRegion(zeroHour, region);
		}
	}
}

void RA3View::logViewRegion(const Region3D &zeroHour, const Region3D &region)
{
	static const Bool s_wanted = getenv("CSE_RA3_VIEWREGION_LOG") != nullptr;
	if (!s_wanted || !TheGameClient)
		return;
	static std::map<std::string, Real> s_seen;
	for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
	{
		const Coord3D &p = *d->getPosition();
		const Bool inNew = p.x >= region.lo.x && p.x <= region.hi.x && p.y >= region.lo.y && p.y <= region.hi.y;
		const Bool inOld = p.x >= zeroHour.lo.x && p.x <= zeroHour.hi.x && p.y >= zeroHour.lo.y && p.y <= zeroHour.hi.y;
		if (!inNew || inOld)
			continue;
		const Real out = std::max(std::max(zeroHour.lo.x - p.x, p.x - zeroHour.hi.x),
		                          std::max(zeroHour.lo.y - p.y, p.y - zeroHour.hi.y));
		const std::string name = d->getTemplate()->getName().str();
		auto it = s_seen.find(name);
		if (it != s_seen.end() && it->second >= out - 1.0f)
			continue;
		s_seen[name] = out;
		fprintf(stderr, "[ra3view] %s at %.0f %.0f %.0f: %.0f outside (view %.0f..%.0f x %.0f..%.0f, was %.0f..%.0f x %.0f..%.0f)\n",
		        name.c_str(), p.x, p.y, p.z, out, region.lo.x, region.hi.x, region.lo.y, region.hi.y,
		        zeroHour.lo.x, zeroHour.hi.x, zeroHour.lo.y, zeroHour.hi.y);
		fflush(stderr);
	}
}

void RA3View::drawDrawablesIn(Region3D &region)
{
	if (!TheGameClient)
		return;
	if (!viewRegionWanted() || !m_3DCamera)
	{
		TheGameClient->iterateDrawablesInRegion(&region, drawDrawableCallback, nullptr);
		return;
	}
	RA3ViewRing ring = { m_innerRegion, m_3DCamera };
	TheGameClient->iterateDrawablesInRegion(&region, drawInRingCallback, &ring);
}

void RA3View::renderScene()
{
	RA3ModelDraw::beginScene();
	if (W3DDisplay::m_3DScene)
		W3DDisplay::m_3DScene->doRender(m_3DCamera);
	if (m_3DCamera != nullptr)
		W3DWorldExtension::get().drawOutlines(*m_3DCamera);
	RA3ModelDraw::applyPostEffects();
	RA3ModelDraw::endFrame();
}

void RA3View::updateCameraClipPlanes(const Matrix3D &transform)
{
	if (!m_3DCamera)
		return;

	Real farZ = 0.0f;
	if (TheGlobalData && TheGlobalData->m_drawEntireTerrain)
	{
		farZ = 100000.0f;
	}
	else if (TheTerrainRenderObject && TheTerrainRenderObject->getMap())
	{
		WorldHeightMap *heightMap = TheTerrainRenderObject->getMap();
		const Vector3 camPos = transform.Get_Translation();
		const Vector3 camDir = -transform.Get_Z_Vector();
		const Region2D region = heightMap->getDrawRegion2D();
		const Real minZ = TheTerrainRenderObject->getMinHeight();

		const Vector3 center((region.lo.x + region.hi.x) * 0.5f,
		                     (region.lo.y + region.hi.y) * 0.5f,
		                     minZ - 1.0f);
		const Real dx = (region.hi.x - region.lo.x) * 0.5f;
		const Real dy = (region.hi.y - region.lo.y) * 0.5f;
		const Vector3 v = center - camPos;
		const Real projDist = std::fabs(Vector3::Dot_Product(v, camDir));
		const Real projRadius = std::fabs(dx * camDir.X) + std::fabs(dy * camDir.Y);
		farZ = std::max(projDist + projRadius, 0.0f);
	}
	else
	{
		farZ = WorldHeightMap::NORMAL_DRAW_WIDTH * MAP_XY_FACTOR;
	}

	if (m_FXPitch < 0.95f)
		farZ *= 10.0f;

	// 0x5EB2F0: when scripts override m_farClipScale, retail uses 1800.0f * m_farClipScale (NearZ = 10.0f).
	const Real nearPlane = isUsingDecoupled112Camera() ? kRA3NearZ112 : kLegacyNearZ;
	const Real finalFar = (m_farClipScale == 1.0f) ? std::max(farZ, 1800.0f) : (1800.0f * m_farClipScale);
	m_3DCamera->Set_Clip_Planes(nearPlane, finalFar);
}

void RA3View::setCameraTransform(const Matrix3D &transform)
{
	if (!m_3DCamera)
		return;

	m_lastScreenToTerrainValid = FALSE;
	m_3DCamera->Set_Transform(transform);

	const Bool canRender = !m_cpuOnlyProbe && !(TheGlobalData && TheGlobalData->m_headless);
	if (canRender && TheTerrainRenderObject)
		updateTerrain();

	updateCameraClipPlanes(transform);

	if (canRender && TheRadar)
		TheRadar->notifyViewChanged();
}

bool RA3View::getDesiredTerrainDrawSize(ICoord2D &dimensions) const
{
	if (TheGlobalData && TheGlobalData->m_drawEntireTerrain)
	{
		if (const WorldHeightMap *heightMap = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr)
		{
			dimensions.x = heightMap->getXExtent();
			dimensions.y = heightMap->getYExtent();
			return true;
		}
		return false;
	}

	const Real cameraPitch = m_3DCamera ? std::asin(clamp(0.0f, std::fabs(m_3DCamera->Get_Forward_Dir().Z), 1.0f)) : ViewDefaultPitchRadians;
	if (cameraPitch > ViewDefaultLowPitchRadians || !m_isUserControlled)
	{
		dimensions.x = WorldHeightMap::NORMAL_DRAW_WIDTH;
		dimensions.y = WorldHeightMap::NORMAL_DRAW_HEIGHT;
		return true;
	}
	dimensions.x = WorldHeightMap::LOW_ANGLE_DRAW_WIDTH;
	dimensions.y = WorldHeightMap::LOW_ANGLE_DRAW_HEIGHT;
	return true;
}

void RA3View::updateTerrain()
{
	if (!TheTerrainRenderObject || !m_3DCamera)
		return;

	ICoord2D drawSize;
	if (getDesiredTerrainDrawSize(drawSize))
		TheTerrainRenderObject->setTerrainDrawSize(drawSize.x, drawSize.y);

	RefRenderObjListIterator *it = W3DDisplay::m_3DScene ? W3DDisplay::m_3DScene->createLightsIterator() : nullptr;
	const Real pivotZ = isUsingDecoupled112Camera() ? m_terrainHeightAtPivot : m_pos.z;
	const Vector3 cameraPivot(m_pos.x, m_pos.y, pivotZ);
	TheTerrainRenderObject->updateCenter(m_3DCamera, &cameraPivot, it);
	if (it && W3DDisplay::m_3DScene)
		W3DDisplay::m_3DScene->destroyLightsIterator(it);
}

void RA3View::setFadeParameters(Int fadeFrames, Int direction)
{
	ScreenBWFilter::setFadeParameters(fadeFrames, direction);
	ScreenCrossFadeFilter::setFadeParameters(fadeFrames, direction);
}

void RA3View::setViewFilterPos(const Coord3D *pos)
{
	ScreenMotionBlurFilter::setZoomToPos(pos);
}

Bool RA3View::setViewFilterMode(FilterModes filterMode)
{
	const FilterModes oldMode = m_viewFilterMode;
	m_viewFilterMode = filterMode;
	if (m_viewFilterMode != FM_NULL_MODE && m_viewFilter != FT_NULL_FILTER)
	{
		if (!W3DShaderManager::filterSetup(m_viewFilter, m_viewFilterMode))
		{
			m_viewFilterMode = oldMode;
			return FALSE;
		}
	}
	return TRUE;
}

Bool RA3View::setViewFilter(FilterTypes filter)
{
	const FilterTypes oldFilter = m_viewFilter;
	m_viewFilter = filter;
	if (m_viewFilterMode != FM_NULL_MODE && m_viewFilter != FT_NULL_FILTER)
	{
		if (!W3DShaderManager::filterSetup(m_viewFilter, m_viewFilterMode))
		{
			m_viewFilter = oldFilter;
			return FALSE;
		}
	}
	return TRUE;
}

void RA3View::calcDeltaScroll(Coord2D &screenDelta)
{
	screenDelta.x = 0.0f;
	screenDelta.y = 0.0f;
	if (!m_3DCamera)
		return;
	const Real pivotZ = isUsingDecoupled112Camera() ? m_terrainHeightAtPivot : m_pos.z;
	Vector3 prevScreen, curScreen;
	if (m_3DCamera->Project(prevScreen, Vector3(m_previousLookAtPosition.x, m_previousLookAtPosition.y, pivotZ)) != CameraClass::INSIDE_FRUSTUM)
		return;
	if (m_3DCamera->Project(curScreen, Vector3(m_pos.x, m_pos.y, pivotZ)) != CameraClass::INSIDE_FRUSTUM)
		return;
	screenDelta.x = curScreen.X - prevScreen.X;
	screenDelta.y = curScreen.Y - prevScreen.Y;
}

void RA3View::drawView()
{
	DRAW();
}

void RA3View::draw()
{
	if (m_cpuOnlyProbe || (TheGlobalData && TheGlobalData->m_headless) || !m_3DCamera)
		return;

	Bool skipRender = FALSE;
	Bool doExtraRender = FALSE;
	CustomScenePassModes customScenePassMode = SCENE_PASS_DEFAULT;
	Bool preRenderResult = FALSE;

	if (m_viewFilterMode && m_viewFilter > FT_NULL_FILTER && m_viewFilter < FT_MAX)
	{
		preRenderResult = W3DShaderManager::filterPreRender(m_viewFilter, skipRender, customScenePassMode);
		if (!skipRender && getCameraLock() && TheGameLogic)
		{
			if (Object *cameraLockObj = TheGameLogic->findObjectByID(getCameraLock()))
			{
				if (Drawable *drawable = cameraLockObj->getDrawable())
					drawable->setDrawableHidden(TRUE);
			}
		}
	}

	if (!skipRender)
	{
		{
			Matrix3D viewMatrix;
			Matrix4x4 projectionMatrix;
			m_3DCamera->Get_View_Matrix(&viewMatrix);
			m_3DCamera->Get_Gfx_Projection_Matrix(&projectionMatrix);
			const GFXMATRIX view = To_GFXMATRIX(viewMatrix);
			const GFXMATRIX projection = To_GFXMATRIX(projectionMatrix);
			int targetWidth = 0, targetHeight = 0, targetBits = 0;
			bool targetWindowed = false;
			WW3D::Get_Render_Target_Resolution(targetWidth, targetHeight, targetBits, targetWindowed);
			Vector2 viewportMin, viewportMax;
			m_3DCamera->Get_Viewport(viewportMin, viewportMax);
			const int vx = static_cast<int>(static_cast<unsigned int>(viewportMin.X * static_cast<float>(targetWidth)));
			const int vy = static_cast<int>(static_cast<unsigned int>(viewportMin.Y * static_cast<float>(targetHeight)));
			const int vw = static_cast<int>(static_cast<unsigned int>((viewportMax.X - viewportMin.X) * static_cast<float>(targetWidth)));
			const int vh = static_cast<int>(static_cast<unsigned int>((viewportMax.Y - viewportMin.Y) * static_cast<float>(targetHeight)));
			GfxSetSceneCamera(&view.m[0][0], &projection.m[0][0], vx, vy, vw, vh);
		}

		if (W3DDisplay::m_3DScene)
		{
			W3DDisplay::m_3DScene->setCustomPassMode(customScenePassMode);
			if (m_isWireFrameEnabled)
				W3DDisplay::m_3DScene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_CLEAR_LINE);
			renderScene();
			W3DDisplay::m_3DScene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_DISABLE);
		}
		m_isWireFrameEnabled = m_nextWireFrameEnabled;
	}

	if (m_viewFilterMode && m_viewFilter > FT_NULL_FILTER && m_viewFilter < FT_MAX)
	{
		Coord2D deltaScroll;
		calcDeltaScroll(deltaScroll);
		Bool continueTheEffect = FALSE;
		if (preRenderResult)
			continueTheEffect = W3DShaderManager::filterPostRender(m_viewFilter, m_viewFilterMode, deltaScroll, doExtraRender);
		if (!skipRender && getCameraLock() && TheGameLogic)
		{
			if (Object *cameraLockObj = TheGameLogic->findObjectByID(getCameraLock()))
			{
				if (Drawable *drawable = cameraLockObj->getDrawable())
				{
					drawable->setDrawableHidden(FALSE);
					RenderInfoClass rinfo(*m_3DCamera);
					m_3DCamera->Apply();
					TheGfxMeshRenderer.Set_Camera(&rinfo.Camera);
					if (W3DDisplay::m_3DScene)
						W3DDisplay::m_3DScene->renderSpecificDrawables(rinfo, 1, &drawable);
					WW3D::Flush(rinfo);
				}
			}
		}
		if (!continueTheEffect)
		{
			m_viewFilter = FT_VIEW_DEFAULT;
			m_viewFilterMode = FM_VIEW_DEFAULT;
		}
	}

	if (doExtraRender && W3DDisplay::m_3DScene)
	{
		Renderer::Clear(false, true, Vector3(0.0f, 0.0f, 0.0f),
		                TheWaterTransparency ? TheWaterTransparency->m_minWaterOpacity : 1.0f);
		W3DDisplay::m_3DScene->setCustomPassMode(SCENE_PASS_DEFAULT);
		W3DDisplay::m_3DScene->doRender(m_3DCamera);
		Coord2D deltaScroll = { 0.0f, 0.0f };
		W3DShaderManager::filterPostRender(m_viewFilter, m_viewFilterMode, deltaScroll, doExtraRender);
	}

	SortingRendererClass::Flush();
	GfxEndScene();

	Region3D axisAlignedRegion;
	getAxisAlignedViewRegion(axisAlignedRegion);

	if (TheGameClient && TheDisplay)
	{
		TheGameClient->resetRenderedObjectCount();
		TheDisplay->beginBatch();
		TheGameClient->iterateDrawablesInRegion(&axisAlignedRegion, drawablePostDrawCallback, this);
		TheDisplay->endBatch();
		TheGameClient->flushTextBearingDrawables();
	}

	if (W3DDisplay::m_2DScene && m_2DCamera)
		W3DDisplay::m_2DScene->doRender(m_2DCamera);
}

// =================================================================================================
// Legacy HEAD Camera Fallback (CSE_RA3_CAMERA_ENGINE_OLD=1 or Tiberium family)
// =================================================================================================

Real RA3View::getHeightAroundPosLegacy(Real x, Real y, Real terrainSampleSize) const
{
	if (!TheTerrainLogic)
		return 0.0f;
	if (!cameraOldEnv())
	{
		auto at = [](Real px, Real py) {
			Real ground = TheTerrainLogic->getGroundHeight(px, py);
			Real water = 0.0f;
			if (TheTerrainLogic->isUnderwater(px, py, &water) && water + 10.0f > ground)
				ground = water + 10.0f;
			return ground;
		};
		return (at(x, y) +
		        at(x + terrainSampleSize, y - terrainSampleSize) +
		        at(x - terrainSampleSize, y - terrainSampleSize) +
		        at(x + terrainSampleSize, y + terrainSampleSize) +
		        at(x - terrainSampleSize, y + terrainSampleSize)) / 5.0f;
	}

	Real terrainHeight = TheTerrainLogic->getGroundHeight(x, y);
	if (m_isUserControlled)
	{
		terrainHeight += TheTerrainLogic->getGroundHeight(x + terrainSampleSize, y - terrainSampleSize);
		terrainHeight += TheTerrainLogic->getGroundHeight(x - terrainSampleSize, y - terrainSampleSize);
		terrainHeight += TheTerrainLogic->getGroundHeight(x + terrainSampleSize, y + terrainSampleSize);
		terrainHeight += TheTerrainLogic->getGroundHeight(x - terrainSampleSize, y + terrainSampleSize);
		terrainHeight /= 5.0f;
	}
	else
	{
		terrainHeight = std::max(terrainHeight, TheTerrainLogic->getGroundHeight(x + terrainSampleSize, y - terrainSampleSize));
		terrainHeight = std::max(terrainHeight, TheTerrainLogic->getGroundHeight(x - terrainSampleSize, y - terrainSampleSize));
		terrainHeight = std::max(terrainHeight, TheTerrainLogic->getGroundHeight(x + terrainSampleSize, y + terrainSampleSize));
		terrainHeight = std::max(terrainHeight, TheTerrainLogic->getGroundHeight(x - terrainSampleSize, y + terrainSampleSize));
	}
	return terrainHeight;
}

Real RA3View::getDefaultPitchLegacy() const
{
	return (!cameraOldEnv() && TheGlobalData && TheGlobalData->m_cameraPitch > 1.0f)
		? DEG_TO_RADF(TheGlobalData->m_cameraPitch)
		: ViewDefaultPitchRadians;
}

Real RA3View::getCameraOffsetZLegacy() const
{
	if (!m_isUserControlled)
		return m_initialGroundLevel + (TheGlobalData ? TheGlobalData->m_cameraHeight : 550.0f);
	return m_pos.z + (TheGlobalData ? TheGlobalData->m_maxCameraHeight : 550.0f);
}

Real RA3View::getDesiredHeightLegacy(Real x, Real y) const
{
	if (!m_isUserControlled)
		return getHeightAroundPosLegacy(x, y, kLegacyTerrainSampleSize) + m_heightAboveGround;
	return m_pos.z + m_heightAboveGround;
}

Real RA3View::getMaxHeightLegacy(Real x, Real y) const
{
	if (!m_isUserControlled)
		return getHeightAroundPosLegacy(x, y, kLegacyTerrainSampleSize) + m_maxHeightAboveGround;
	return m_pos.z + m_maxHeightAboveGround;
}

Real RA3View::getDesiredZoomLegacy(Real x, Real y) const
{
	return getDesiredHeightLegacy(x, y) / getCameraOffsetZLegacy();
}

Real RA3View::getMaxZoomLegacy(Real x, Real y) const
{
	return getMaxHeightLegacy(x, y) / getCameraOffsetZLegacy();
}

void RA3View::buildCameraPositionLegacy(Vector3 &sourcePos, Vector3 &targetPos)
{
	const Real zoom = getZoom();
	const Real angle = getAngle();
	const Real pitch = getPitch();
	Coord3D pos = getPosition();
	pos.x += m_shakeOffset.x;
	pos.y += m_shakeOffset.y;

	const Real defaultPitch = getDefaultPitchLegacy();
	sourcePos.Z = getCameraOffsetZLegacy();
	sourcePos.Y = -(sourcePos.Z / std::tan(defaultPitch));
	sourcePos.X = -(sourcePos.Y * std::tan(ViewDefaultYawRadians));

	sourcePos.X *= zoom;
	sourcePos.Y *= zoom;
	sourcePos.Z *= zoom;

	const Real heightScale = 1.0f - (pos.z / sourcePos.Z);
	const Matrix3D angleTransform(Vector3(0.0f, 0.0f, 1.0f), angle - ViewDefaultYawRadians);
	const Matrix3D pitchTransform(Vector3(-1.0f, 0.0f, 0.0f), pitch - defaultPitch);
	pitchTransform.mulVector3(sourcePos);
	angleTransform.mulVector3(sourcePos);
	sourcePos *= heightScale;

	targetPos.Set(pos.x, pos.y, pos.z);
	sourcePos += targetPos;

	if (m_FXPitch <= 1.0f)
		targetPos.Z = sourcePos.Z - ((sourcePos.Z - targetPos.Z) * m_FXPitch);
	else
	{
		sourcePos.X = targetPos.X + ((sourcePos.X - targetPos.X) / m_FXPitch);
		sourcePos.Y = targetPos.Y + ((sourcePos.Y - targetPos.Y) / m_FXPitch);
	}
}

void RA3View::buildCameraTransformLegacy(Matrix3D *transform, const Vector3 &sourcePos, const Vector3 &targetPos)
{
	transform->Make_Identity();
	transform->Look_At(sourcePos, targetPos, 0.0f);

	CameraShakerSystem.Timestep(m_cpuOnlyProbe ? MSEC_PER_LOGICFRAME_REAL : (TheFramePacer ? TheFramePacer->getLogicTimeStepMilliseconds() : MSEC_PER_LOGICFRAME_REAL));
	CameraShakerSystem.Update_Camera_Shaker(sourcePos, &m_shakerAngles);
	transform->Rotate_X(m_shakerAngles.X);
	transform->Rotate_Y(m_shakerAngles.Y);
	transform->Rotate_Z(m_shakerAngles.Z);
}

void RA3View::updateCameraTransformLegacy()
{
	if (!m_cpuOnlyProbe && TheGlobalData && TheGlobalData->m_headless)
		return;

	Vector3 sourcePos, targetPos;
	buildCameraPositionLegacy(sourcePos, targetPos);

	if (m_isUserControlled)
	{
		const Real minAcceptable = getHeightAroundPosLegacy(sourcePos.X, sourcePos.Y, MAP_XY_FACTOR) + kLegacyNearZ;
		if (sourcePos.Z < minAcceptable)
		{
			const Real dz = minAcceptable - sourcePos.Z;
			sourcePos.Z += dz;
			targetPos.Z += dz;
		}
	}

	Matrix3D cameraTransform;
	buildCameraTransformLegacy(&cameraTransform, sourcePos, targetPos);
	setCameraTransform(cameraTransform);
}

Bool RA3View::zoomCameraToDesiredHeightLegacy()
{
	const Real desiredZoom = getDesiredZoomLegacy(m_pos.x, m_pos.y);
	const Real adjustZoom = desiredZoom - m_zoom;
	if (std::fabs(adjustZoom) >= 0.001f)
	{
		const Real fpsRatio = (m_cpuOnlyProbe || !TheFramePacer) ? 1.0f : TheFramePacer->getBaseOverUpdateFpsRatio();
		const Real adjustFactor = std::min((TheGlobalData ? TheGlobalData->m_cameraAdjustSpeed : 0.3f) * fpsRatio, 1.0f);
		m_zoom += adjustZoom * adjustFactor;
		return TRUE;
	}
	return FALSE;
}

Bool RA3View::movePivotToGroundLegacy()
{
	const Real groundLevel = m_pos.z;
	const Real groundLevelDiff = m_terrainHeightAtPivot - groundLevel;
	if (std::fabs(groundLevelDiff) > 0.1f)
	{
		const Real fpsRatio = (m_cpuOnlyProbe || !TheFramePacer) ? 1.0f : TheFramePacer->getBaseOverUpdateFpsRatio();
		const Real adjustFactor = std::min((TheGlobalData ? TheGlobalData->m_cameraAdjustSpeed : 0.3f) * fpsRatio, 1.0f);
		m_pos.z += groundLevelDiff * adjustFactor;

		Vector3 sourcePos, targetPos;
		buildCameraPositionLegacy(sourcePos, targetPos);
		const Vector3 delta = targetPos - sourcePos;
		if (std::fabs(delta.Z) > 0.1f)
		{
			Vector2 groundLevelCenter, terrainHeightCenter;
			groundLevelCenter.X = Vector3::Find_X_At_Z(groundLevel, sourcePos, targetPos);
			groundLevelCenter.Y = Vector3::Find_Y_At_Z(groundLevel, sourcePos, targetPos);
			terrainHeightCenter.X = Vector3::Find_X_At_Z(m_terrainHeightAtPivot, sourcePos, targetPos);
			terrainHeightCenter.Y = Vector3::Find_Y_At_Z(m_terrainHeightAtPivot, sourcePos, targetPos);
			Vector2 posDiff = terrainHeightCenter - groundLevelCenter;

			const Real pitch = std::asin(std::fabs(delta.Z) / delta.Length());
			Real strength = WWMath::Inverse_Lerp(DEG_TO_RADF(15.0f), DEG_TO_RADF(30.0f), pitch);
			strength = WWMath::Clamp(strength, 0.0f, 1.0f);
			posDiff *= strength;

			Coord2D pos = getPosition2D();
			pos.x += posDiff.X * adjustFactor;
			pos.y += posDiff.Y * adjustFactor;
			setPosition2D(pos);
		}
		return TRUE;
	}
	return FALSE;
}

Bool RA3View::isWithinCameraAreaConstraintsLegacy() const
{
	return m_cameraAreaConstraints.containsWithin(m_pos.x, m_pos.y);
}

Bool RA3View::isWithinCameraHeightConstraintsLegacy() const
{
	const Bool aboveMin = m_currentHeightAboveGround >= m_minHeightAboveGround;
	const Bool belowMax = m_currentHeightAboveGround <= m_maxHeightAboveGround;
	return aboveMin && (belowMax || !TheGlobalData || !TheGlobalData->m_enforceMaxCameraHeight);
}

void RA3View::clipCameraIntoAreaConstraintsLegacy()
{
	constexpr Real eps = 0.1f;
	Coord2D pos = getPosition2D();
	pos.x = clamp(m_cameraAreaConstraints.lo.x + eps, pos.x, m_cameraAreaConstraints.hi.x - eps);
	pos.y = clamp(m_cameraAreaConstraints.lo.y + eps, pos.y, m_cameraAreaConstraints.hi.y - eps);
	setPosition2D(pos);
}

Real RA3View::calcCameraAreaOffsetLegacy(Real maxEdgeZ)
{
	ICoord2D screen;
	Vector3 rayStart, rayEnd;
	screen.x = static_cast<Int>(0.5f * getWidth() + m_originX);
	screen.y = static_cast<Int>(0.5f * getHeight() + m_originY);
	getPickRay(&screen, &rayStart, &rayEnd);
	if (std::fabs(rayStart.Z - rayEnd.Z) < 1.0f)
		return 1e6f;

	Coord2D center;
	center.x = Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd);
	center.y = Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd);

	const Bool lookingDown = rayStart.Z >= rayEnd.Z;
	screen.y = static_cast<Int>((lookingDown ? getHeight() : 0.0f) + m_originY);
	getPickRay(&screen, &rayStart, &rayEnd);
	center.x -= Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd);
	center.y -= Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd);

	Real offset = center.length() * 0.85f;
	if (TheGlobalData && TheGlobalData->m_debugAI)
		offset -= 1000.0f;
	return offset;
}

Bool RA3View::calcCameraAreaOnMapLegacy(Region3D &out)
{
	WorldHeightMap *map = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
	if (!map || !TheTerrainLogic)
		return FALSE;

	static WorldHeightMap *s_map = nullptr;
	static Int s_mapWidth = 0, s_mapHeight = 0;
	static Real s_edgeLow = 0.0f, s_edgeHigh = 0.0f;
	if (map != s_map || map->getXExtent() != s_mapWidth || map->getYExtent() != s_mapHeight)
	{
		s_map = map;
		s_mapWidth = map->getXExtent();
		s_mapHeight = map->getYExtent();
		s_edgeLow = 1e9f;
		s_edgeHigh = -1e9f;
		for (Int i = 0; i < s_mapWidth || i < s_mapHeight; ++i)
		{
			const Int points[4][2] = { { i, 0 }, { i, s_mapHeight - 1 }, { 0, i }, { s_mapWidth - 1, i } };
			for (const Int *p : points)
			{
				if (p[0] < 0 || p[0] >= s_mapWidth || p[1] < 0 || p[1] >= s_mapHeight)
					continue;
				const Real z = map->getHeight(p[0], p[1]) * MAP_HEIGHT_SCALE;
				s_edgeLow = std::min(s_edgeLow, z);
				s_edgeHigh = std::max(s_edgeHigh, z);
			}
		}
		if (s_edgeLow > s_edgeHigh)
			s_edgeLow = s_edgeHigh = 0.0f;
	}

	Region3D full;
	TheTerrainLogic->getExtentIncludingBorder(&full);
	Real minDX = 0.0f, maxDX = 0.0f, minDY = 0.0f, maxDY = 0.0f;
	for (Int k = 0; k < 4; ++k)
	{
		ICoord2D screen;
		screen.x = ((k & 1) ? getWidth() : 0) + m_originX;
		screen.y = ((k & 2) ? getHeight() : 0) + m_originY;
		Vector3 rayStart, rayEnd;
		getPickRay(&screen, &rayStart, &rayEnd);
		if (rayStart.Z - rayEnd.Z < 1.0f)
			return FALSE;
		for (Real groundZ : { s_edgeLow, s_edgeHigh })
		{
			const Real dx = Vector3::Find_X_At_Z(groundZ, rayStart, rayEnd) - m_pos.x;
			const Real dy = Vector3::Find_Y_At_Z(groundZ, rayStart, rayEnd) - m_pos.y;
			minDX = std::min(minDX, dx);
			maxDX = std::max(maxDX, dx);
			minDY = std::min(minDY, dy);
			maxDY = std::max(maxDY, dy);
		}
	}
	out.lo.x = full.lo.x - minDX;
	out.hi.x = full.hi.x - maxDX;
	out.lo.y = full.lo.y - minDY;
	out.hi.y = full.hi.y - maxDY;
	if (out.lo.x > out.hi.x)
		out.lo.x = out.hi.x = (full.lo.x + full.hi.x) * 0.5f;
	if (out.lo.y > out.hi.y)
		out.lo.y = out.hi.y = (full.lo.y + full.hi.y) * 0.5f;
	return TRUE;
}

void RA3View::calcCameraAreaConstraintsLegacy()
{
	if (!TheTerrainLogic || !TheTerrainRenderObject || !TheTerrainRenderObject->getMap() || !m_3DCamera)
		return;

	Region3D mapRegion;
	TheTerrainLogic->getExtent(&mapRegion);

	Vector3 sourcePos, targetPos;
	buildCameraPositionLegacy(sourcePos, targetPos);
	Matrix3D cameraTransform;
	buildCameraTransformLegacy(&cameraTransform, sourcePos, targetPos);
	const Matrix3D prevTransform = m_3DCamera->Get_Transform();
	m_3DCamera->Set_Transform(cameraTransform);

	Real offset = calcCameraAreaOffsetLegacy(m_pos.z);
	offset = std::min(offset, (mapRegion.hi.x - mapRegion.lo.x) * 0.5f);
	offset = std::min(offset, (mapRegion.hi.y - mapRegion.lo.y) * 0.5f);

	const char *camOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
	m_retailArea = RA3Pathfinder::ra3Rules4Game() && !(camOld != nullptr && camOld[0] == '1');
	m_retailMargin = 0.0f;
	if (m_retailArea)
	{
		const Real groundZ = m_pos.z;
		ICoord2D sc;
		sc.x = static_cast<Int>(0.5f * static_cast<Real>(getWidth()) + static_cast<Real>(m_originX));
		sc.y = static_cast<Int>(0.5f * static_cast<Real>(getHeight()) + static_cast<Real>(m_originY));
		Vector3 r0, r1;
		getPickRay(&sc, &r0, &r1);
		Real cx = 0.0f, cy = 0.0f;
		if (r0.Z != r1.Z)
		{
			cx = ((r1.X - r0.X) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.X;
			cy = ((r1.Y - r0.Y) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.Y;
		}
		sc.y = static_cast<Int>(0.94999999f * static_cast<Real>(getHeight()) + static_cast<Real>(m_originY));
		getPickRay(&sc, &r0, &r1);
		Real bx = 0.0f, by = 0.0f;
		if (r0.Z != r1.Z)
		{
			bx = ((r1.X - r0.X) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.X;
			by = ((r1.Y - r0.Y) / (r1.Z - r0.Z)) * (groundZ - r0.Z) + r0.Y;
		}
		const double d = std::sqrt(static_cast<double>(cx - bx) * static_cast<double>(cx - bx) +
		                           static_cast<double>(cy - by) * static_cast<double>(cy - by));
		m_retailMargin = std::isnan(d) ? 0.0f : static_cast<Real>(d);
		if (m_retailMargin > mapRegion.hi.x * 0.25f)
			m_retailMargin = 0.0f;
	}
	m_areaOnMapKnown = !m_retailArea && calcCameraAreaOnMapLegacy(m_areaOnMap);

	m_3DCamera->Set_Transform(prevTransform);

	if (m_retailArea)
	{
		m_cameraAreaConstraints.lo.x = mapRegion.lo.x + m_retailMargin;
		m_cameraAreaConstraints.hi.x = mapRegion.hi.x - m_retailMargin;
		m_cameraAreaConstraints.lo.y = mapRegion.lo.y + m_retailMargin;
		m_cameraAreaConstraints.hi.y = mapRegion.hi.y - m_retailMargin;
		if (m_cameraAreaConstraints.lo.x > m_cameraAreaConstraints.hi.x)
			m_cameraAreaConstraints.lo.x = m_cameraAreaConstraints.hi.x = (mapRegion.lo.x + mapRegion.hi.x) * 0.5f;
		if (m_cameraAreaConstraints.lo.y > m_cameraAreaConstraints.hi.y)
			m_cameraAreaConstraints.lo.y = m_cameraAreaConstraints.hi.y = (mapRegion.lo.y + mapRegion.hi.y) * 0.5f;
	}
	else if (m_areaOnMapKnown)
	{
		m_cameraAreaConstraints.lo.x = m_areaOnMap.lo.x;
		m_cameraAreaConstraints.hi.x = m_areaOnMap.hi.x;
		m_cameraAreaConstraints.lo.y = m_areaOnMap.lo.y;
		m_cameraAreaConstraints.hi.y = m_areaOnMap.hi.y;
	}
	else
	{
		m_cameraAreaConstraints.lo.x = mapRegion.lo.x + offset;
		m_cameraAreaConstraints.hi.x = mapRegion.hi.x - offset;
		m_cameraAreaConstraints.lo.y = mapRegion.lo.y + offset;
		m_cameraAreaConstraints.hi.y = mapRegion.hi.y - offset;
	}

	Region3D subBorder;
	if (RA3Scripts::activeMapBorderWorldRegion(subBorder))
	{
		m_cameraAreaConstraints.lo.x = std::max(m_cameraAreaConstraints.lo.x, subBorder.lo.x);
		m_cameraAreaConstraints.hi.x = std::min(m_cameraAreaConstraints.hi.x, subBorder.hi.x);
		m_cameraAreaConstraints.lo.y = std::max(m_cameraAreaConstraints.lo.y, subBorder.lo.y);
		m_cameraAreaConstraints.hi.y = std::min(m_cameraAreaConstraints.hi.y, subBorder.hi.y);
		if (m_cameraAreaConstraints.lo.x > m_cameraAreaConstraints.hi.x)
			m_cameraAreaConstraints.lo.x = m_cameraAreaConstraints.hi.x = (subBorder.lo.x + subBorder.hi.x) * 0.5f;
		if (m_cameraAreaConstraints.lo.y > m_cameraAreaConstraints.hi.y)
			m_cameraAreaConstraints.lo.y = m_cameraAreaConstraints.hi.y = (subBorder.lo.y + subBorder.hi.y) * 0.5f;
	}

	m_cameraAreaConstraintsValid = TRUE;
}

void RA3View::updateCameraAreaConstraintsLegacy()
{
#if defined(RTS_DEBUG)
	if (TheGlobalData && !TheGlobalData->m_useCameraConstraints)
		return;
#endif
	if (!m_cameraAreaConstraintsValid)
		calcCameraAreaConstraintsLegacy();
	if (m_cameraAreaConstraintsValid && !isWithinCameraAreaConstraintsLegacy())
	{
		clipCameraIntoAreaConstraintsLegacy();
		m_recalcCamera = TRUE;
	}
}

Bool RA3View::isKeptOnMapLegacy(Bool scriptedMovement) const
{
	if (!RA3Scripts::checkedOpsOn() || !RA3Scripts::hasRA3Scripts())
		return !scriptedMovement;
	return !RA3Tutorial::state().letterbox;
}

void RA3View::updateLegacy()
{
	Bool didScriptedMovement = FALSE;
	const Bool canRender = !m_cpuOnlyProbe && !(TheGlobalData && TheGlobalData->m_headless);

	if (canRender && TheTerrainRenderObject && TheTerrainRenderObject->doesNeedFullUpdate())
		updateTerrain();

	ObjectID cameraLock = getCameraLock();
	if (cameraLock == INVALID_ID)
		m_followFactor = -1.0f;
	if (cameraLock != INVALID_ID)
	{
		removeScriptedState(Scripted_MoveOnWaypointPath);
		m_cameraArrivedAtWaypointOnPathFlag = FALSE;
		Object *cameraLockObj = TheGameLogic ? TheGameLogic->findObjectByID(cameraLock) : nullptr;
		if (cameraLockObj == nullptr)
		{
			setCameraLock(INVALID_ID);
			setCameraLockDrawable(nullptr);
			m_followFactor = -1.0f;
		}
		else
		{
			if (m_followFactor < 0.0f)
				m_followFactor = 0.05f;
			else
				m_followFactor = std::min(1.0f, m_followFactor + 0.05f);

			Coord3D objpos = *cameraLockObj->getPosition();
			if (canRender)
			{
				if (const Drawable *lockDraw = cameraLockObj->getDrawable())
					lockDraw->getInterpolatedPosition(&objpos);
			}
			Coord3D curpos = getPosition();
			const Real snapThreshSqr = sqr(TheGlobalData ? TheGlobalData->m_partitionCellSize : 10.0f);
			const Real curDistSqr = sqr(curpos.x - objpos.x) + sqr(curpos.y - objpos.y);
			if (m_snapImmediate)
			{
				curpos.x = objpos.x;
				curpos.y = objpos.y;
			}
			else
			{
				const Real dx = objpos.x - curpos.x;
				const Real dy = objpos.y - curpos.y;
				if (m_lockType == LOCK_TETHER)
				{
					const Real ease = (!cameraOldEnv() && SageCameraSettings::get().m_easeFactor >= 0.0f)
						? SageCameraSettings::get().m_easeFactor
						: 0.5f;
					if (curDistSqr >= snapThreshSqr && curDistSqr > 0.0f)
					{
						const Real ratio = 1.0f - snapThreshSqr / curDistSqr;
						curpos.x += dx * ratio * ease;
						curpos.y += dy * ratio * ease;
					}
					else
					{
						const Real ratio = 0.01f * m_lockDist;
						curpos.x += dx * ratio;
						curpos.y += dy * ratio;
					}
				}
				else
				{
					curpos.x += dx * m_followFactor;
					curpos.y += dy * m_followFactor;
				}
			}

			m_previousLookAtPosition = getPosition();
			setPosition(curpos);

			if (m_lockType == LOCK_FOLLOW && !RA3Scripts::checkedOpsOn() &&
			    cameraLockObj->isUsingAirborneLocomotor() && cameraLockObj->isAboveTerrainOrWater())
			{
				Real idealZRot = cameraLockObj->getOrientation() - M_PI_2;
				if (m_snapImmediate)
					View::setAngle(idealZRot);
				else
				{
					normAngle112(idealZRot);
					Real oldZRot = m_angle;
					normAngle112(oldZRot);
					Real diffRot = idealZRot - oldZRot;
					normAngle112(diffRot);
					View::setAngle(m_angle + diffRot * 0.1f);
				}
			}

			const Bool atOnce = m_snapImmediate;
			if (m_snapImmediate)
				m_snapImmediate = FALSE;
			m_pos.z = objpos.z;

			Real delta = SageCameraSettings::get().m_lockHeightDelta;
			if (m_followHeight > 0.0f)
			{
				if (atOnce)
					m_followHeightNow = m_followHeight;
				else if (m_lockType != LOCK_TETHER)
					m_followHeightNow += (m_followHeight - m_followHeightNow) * m_followFactor;
				delta = m_followHeightNow;
			}
			if (!cameraOldEnv() && delta >= 0.0f && getCameraOffsetZLegacy() > 0.0f)
				m_zoom = (objpos.z + delta) / getCameraOffsetZLegacy();

			didScriptedMovement = TRUE;
			m_recalcCamera = TRUE;
		}
	}

	if (!(TheScriptEngine && TheScriptEngine->isTimeFrozenDebug()) && !(TheGameLogic && TheGameLogic->isGamePaused()))
	{
		if (updateCameraMovements())
		{
			didScriptedMovement = TRUE;
			m_recalcCamera = TRUE;
		}
	}
	else if (isDoingScriptedCamera())
	{
		didScriptedMovement = TRUE;
	}

	if (!m_isUserControlled)
		didScriptedMovement = TRUE;

	if (m_shakeIntensity > 0.01f || CameraShakerSystem.IsCameraShaking())
		m_recalcCamera = TRUE;

	m_terrainHeightAtPivot = getHeightAroundPosLegacy(m_pos.x, m_pos.y, kLegacyTerrainSampleSize);
	m_currentHeightAboveGround = getCameraOffsetZLegacy() * m_zoom - m_terrainHeightAtPivot;

	if (m_okToAdjustHeight)
	{
		if (didScriptedMovement)
			m_heightAboveGround = m_currentHeightAboveGround;

		const Real scrollLenSqr = m_scrollAmount.lengthSqr();
		const Bool isScrolling = scrollLenSqr > FLT_EPSILON;
		const Bool isScrollingTooFast = scrollLenSqr >= m_scrollAmountCutoffSqr;
		const Bool withinHeight = isWithinCameraHeightConstraintsLegacy();
		const Bool adjustWhileScrolling = isScrolling && (!isScrollingTooFast || !withinHeight);
		const Bool adjustWhenStopped = !isScrolling && !didScriptedMovement;

		if (adjustWhileScrolling || adjustWhenStopped)
		{
			Bool moved = FALSE;
			if (zoomCameraToDesiredHeightLegacy())
				moved = TRUE;
			if (movePivotToGroundLegacy())
				moved = TRUE;
			if (moved)
			{
				m_recalcCamera = TRUE;
				if (isScrolling)
					m_recalcCameraConstraintsAfterScrolling = TRUE;
				else
					m_cameraAreaConstraintsValid = FALSE;
			}
		}

		if (m_recalcCameraConstraintsAfterScrolling && !isScrolling)
		{
			m_recalcCameraConstraintsAfterScrolling = FALSE;
			m_cameraAreaConstraintsValid = FALSE;
		}
	}

	if (TheScriptEngine && TheScriptEngine->isTimeFast())
		return;

	if (isKeptOnMapLegacy(didScriptedMovement))
		updateCameraAreaConstraintsLegacy();

	if (m_recalcCamera || m_isCameraSlaved)
	{
		updateCameraTransformLegacy();
		m_recalcCamera = FALSE;
	}

	if (canRender)
	{
		Region3D axisAlignedRegion;
		getAxisAlignedViewRegion(axisAlignedRegion);
		drawDrawablesIn(axisAlignedRegion);
	}
}

// =================================================================================================
// RA3CameraEngine Scenario Probe & Diagnostics Bridge
// =================================================================================================

namespace RA3CameraEngine
{
namespace
{
RA3View *s_probeView = nullptr;
ViewLocation s_probeBookmark;
PolygonTrigger *s_synthPolyTrigger = nullptr;
PolygonTrigger *s_synthAltTrigger = nullptr;

void clearSynthTrigger(PolygonTrigger *&trig)
{
	if (trig != nullptr)
	{
		PolygonTrigger::removePolygonTrigger(trig);
		deleteInstance(trig);
		trig = nullptr;
	}
}

PolygonTrigger *makeBoxTrigger(const char *name, Real cx, Real cy, Real halfExt)
{
	PolygonTrigger *trig = newInstance(PolygonTrigger)(4);
	trig->setTriggerName(AsciiString(name));
	const Int x0 = REAL_TO_INT_FLOOR(cx - halfExt);
	const Int x1 = REAL_TO_INT_FLOOR(cx + halfExt);
	const Int y0 = REAL_TO_INT_FLOOR(cy - halfExt);
	const Int y1 = REAL_TO_INT_FLOOR(cy + halfExt);
	trig->addPoint(ICoord3D{ x0, y0, 0 });
	trig->addPoint(ICoord3D{ x1, y0, 0 });
	trig->addPoint(ICoord3D{ x1, y1, 0 });
	trig->addPoint(ICoord3D{ x0, y1, 0 });
	PolygonTrigger::addPolygonTrigger(trig);
	return trig;
}

RA3View *activeTargetView()
{
	if (s_probeView != nullptr)
		return s_probeView;
	return dynamic_cast<RA3View *>(TheTacticalView);
}
} // namespace

void probeCommand(const char *op, const Real *args, Int numArgs, const char *strArg, ObjectID objArg)
{
	if (!op)
		return;

	if (std::strcmp(op, "destroy") == 0)
	{
		clearSynthTrigger(s_synthPolyTrigger);
		clearSynthTrigger(s_synthAltTrigger);
		delete s_probeView;
		s_probeView = nullptr;
		s_probeBookmark = ViewLocation();
		return;
	}

	if (std::strcmp(op, "init") == 0)
	{
		clearSynthTrigger(s_synthPolyTrigger);
		clearSynthTrigger(s_synthAltTrigger);
		delete s_probeView;
		s_probeView = Sage::tiberiumGame() ? static_cast<RA3View *>(NEW CC3View) : NEW RA3View;
		s_probeView->setCpuOnlyProbe(TRUE);
		s_probeView->init();
		const Int w = (numArgs >= 1 && args[0] > 0.0f) ? static_cast<Int>(args[0]) : 1280;
		const Int h = (numArgs >= 2 && args[1] > 0.0f) ? static_cast<Int>(args[1]) : 720;
		s_probeView->setWidth(w);
		s_probeView->setHeight(h);
		const Real defPitch = TheGlobalData ? DEG_TO_RADF(TheGlobalData->m_cameraPitch) : DEG_TO_RADF(52.5f);
		const Real defYaw = TheGlobalData ? DEG_TO_RADF(TheGlobalData->m_cameraYaw) : 0.0f;
		s_probeView->setDefaultView(defPitch, defYaw, 1.0f);
		s_probeView->initHeightForMap();
		s_probeView->setOkToAdjustHeight(TRUE);
		return;
	}

	RA3View *v = activeTargetView();
	if (!v)
		return;

	if (std::strcmp(op, "lookat") == 0 && numArgs >= 2)
	{
		const Real z = (numArgs >= 3) ? args[2] : (TheTerrainLogic ? TheTerrainLogic->getGroundHeight(args[0], args[1]) : 0.0f);
		const Coord3D at = { args[0], args[1], z };
		v->lookAt(&at);
	}
	else if (std::strcmp(op, "scroll") == 0 && numArgs >= 2)
	{
		const Coord2D d = { args[0], args[1] };
		v->scrollBy(&d);
	}
	else if (std::strcmp(op, "setheight") == 0 && numArgs >= 1)
	{
		v->setHeightAboveGround(args[0]);
	}
	else if (std::strcmp(op, "setzoom") == 0 && numArgs >= 1)
	{
		v->setZoom(args[0]);
	}
	else if (std::strcmp(op, "defaultzoom") == 0)
	{
		v->setZoomToDefault();
	}
	else if (std::strcmp(op, "setangle") == 0 && numArgs >= 1)
	{
		v->setAngle(DEG_TO_RADF(args[0]));
	}
	else if (std::strcmp(op, "setpitch") == 0 && numArgs >= 1)
	{
		v->setPitch(DEG_TO_RADF(args[0]));
	}
	else if (std::strcmp(op, "defaultpitch") == 0)
	{
		v->setPitchToDefault();
	}
	else if (std::strcmp(op, "tick") == 0)
	{
		const Int count = (numArgs >= 1 && args[0] >= 1.0f) ? static_cast<Int>(args[0]) : 1;
		for (Int i = 0; i < count; ++i)
		{
			v->stepView();
			v->updateView();
		}
	}
	else if (std::strcmp(op, "bookmark_save") == 0)
	{
		v->getLocation(&s_probeBookmark);
	}
	else if (std::strcmp(op, "bookmark_load") == 0)
	{
		v->setLocation(&s_probeBookmark);
	}
	else if (std::strcmp(op, "follow") == 0)
	{
		v->setCameraLock(objArg);
		v->setSnapMode(View::LOCK_FOLLOW, 0.0f);
		if (numArgs >= 1 && args[0] > 0.0f)
			v->followAtHeight(args[0]);
	}
	else if (std::strcmp(op, "tether") == 0)
	{
		const Real dist = (numArgs >= 1) ? args[0] : 0.0f;
		v->setCameraLock(objArg);
		v->setSnapMode(View::LOCK_TETHER, dist);
	}
	else if (std::strcmp(op, "unlock") == 0)
	{
		v->setCameraLock(INVALID_ID);
		v->setCameraLockDrawable(nullptr);
	}
	else if (std::strcmp(op, "moveto") == 0 && numArgs >= 3)
	{
		const Coord3D dst = { args[0], args[1], TheTerrainLogic ? TheTerrainLogic->getGroundHeight(args[0], args[1]) : 0.0f };
		const Real easeIn = (numArgs >= 4) ? args[3] : 0.0f;
		const Real easeOut = (numArgs >= 5) ? args[4] : 0.0f;
		v->moveCameraTo(&dst, static_cast<Int>(args[2]), 0, FALSE, easeIn, easeOut);
	}
	else if (std::strcmp(op, "zoomcam") == 0 && numArgs >= 2)
	{
		v->zoomCamera(args[0], static_cast<Int>(args[1]), 0.0f, 0.0f);
	}
	else if (std::strcmp(op, "pitchcam") == 0 && numArgs >= 2)
	{
		v->pitchCamera(args[0], static_cast<Int>(args[1]), 0.0f, 0.0f);
	}
	else if (std::strcmp(op, "modfinalzoom") == 0 && numArgs >= 1)
	{
		v->cameraModFinalZoom(args[0], 0.0f, 0.0f);
	}
	else if (std::strcmp(op, "resetcam") == 0 && numArgs >= 3)
	{
		const Coord3D dst = { args[0], args[1], 0.0f };
		v->resetCamera(&dst, static_cast<Int>(args[2]), 0.0f, 0.0f);
	}
	else if (std::strcmp(op, "shake") == 0 && numArgs >= 3)
	{
		const Coord3D ep = { args[0], args[1], 0.0f };
		const Int st = clamp(0, static_cast<Int>(args[2]), static_cast<Int>(View::SHAKE_COUNT) - 1);
		v->shake(&ep, static_cast<View::CameraShakeType>(st));
	}
	else if (std::strcmp(op, "poly_box") == 0 && numArgs >= 3)
	{
		clearSynthTrigger(s_synthPolyTrigger);
		s_synthPolyTrigger = makeBoxTrigger("__RA3CamProbePoly", args[0], args[1], args[2]);
		v->setPolygonCameraConstraint112(AsciiString("__RA3CamProbePoly"));
	}
	else if (std::strcmp(op, "poly_clear") == 0)
	{
		v->clearPolygonCameraConstraint112();
		clearSynthTrigger(s_synthPolyTrigger);
	}
	else if (std::strcmp(op, "altcam_box") == 0 && numArgs >= 3)
	{
		clearSynthTrigger(s_synthAltTrigger);
		s_synthAltTrigger = makeBoxTrigger("AltCamera", args[0], args[1], args[2]);
		v->initHeightForMap();
	}
	else if (std::strcmp(op, "altcam_clear") == 0)
	{
		clearSynthTrigger(s_synthAltTrigger);
		v->initHeightForMap();
	}
	else if (std::strcmp(op, "poly_name") == 0 && strArg != nullptr)
	{
		v->setPolygonCameraConstraint112(AsciiString(strArg));
	}
}

Diagnostics getDiagnostics()
{
	Diagnostics d;
	RA3View *v = activeTargetView();
	d.m_decoupled = v
		? v->isUsingDecoupled112Camera()
		: (Sage::tiberiumGame() ? CC3CameraEngine::shouldUseDecoupledCamera() : shouldUseDecoupledCamera());
	d.m_hasRA3View = (v != nullptr);
	d.m_hasCC3View = (dynamic_cast<CC3View *>(v) != nullptr);
	d.m_bookmarkZoom = s_probeBookmark.isValid() ? s_probeBookmark.getZoom() : 0.0f;
	if (!v)
		return d;

	d.m_pos = v->getPosition();
	d.m_eye = v->get3DCameraPosition();
	d.m_dir = v->get3DCameraDirection();
	d.m_offset = v->getCameraOffset112();
	d.m_eyePitchDeg = std::asin(clamp(-1.0f, -d.m_dir.z, 1.0f)) * (180.0f / PI);
	d.m_zoom = v->getZoom();
	d.m_heightWanted = v->getHeightAboveGround();
	d.m_heightCur = v->getCurrentHeightAboveGround();
	d.m_terrainPivot = v->getTerrainHeightAtPivot();
	d.m_angleDeg = v->getAngle() * (180.0f / PI);
	d.m_pitchDeg = v->getPitch() * (180.0f / PI);
	d.m_defaultPitchDeg = v->getDefaultPitch() * (180.0f / PI);
	d.m_fxPitch = v->getFXPitch();
	d.m_fovDeg = v->getFieldOfView() * (180.0f / PI);
	d.m_camHorizFovDeg = v->get3DCamera() ? (v->get3DCamera()->Get_Horizontal_FOV() * (180.0f / PI)) : 0.0f;
	d.m_scrollPitchDeg = v->getScrollPitchOffset112() * (180.0f / PI);
	d.m_altPitch = v->getCurAltCamPitch112();
	d.m_altZoom = v->getCurAltCamZoom112();
	d.m_smoothReady = v->isSmoothedHeightMapReady112();
	d.m_smoothAtPos = d.m_smoothReady ? v->sampleSmoothedHeight112(d.m_pos.x, d.m_pos.y) : 0.0f;
	d.m_fivePtAtPos = v->sample5PtMaxCameraHeight(d.m_pos.x, d.m_pos.y);

	const Region2D &area = v->getCameraAreaConstraints();
	d.m_areaLoX = area.lo.x;
	d.m_areaHiX = area.hi.x;
	d.m_areaLoY = area.lo.y;
	d.m_areaHiY = area.hi.y;
	v->getScrollStops(d.m_stopX, d.m_stopY);
	d.m_shakeIntensity = v->getShakeIntensity();
	d.m_scriptedActive = v->isDoingScriptedCamera();
	return d;
}
} // namespace RA3CameraEngine
