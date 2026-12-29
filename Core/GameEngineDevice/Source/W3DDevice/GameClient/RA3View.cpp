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

// RA3View.cpp -- see RA3View.h.

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "Common/RA3Tutorial.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3ViewControls.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3View.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/camera.h"

//-------------------------------------------------------------------------------------------------
W3DView *W3DView::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3View;
	return NEW W3DView;
}

//-------------------------------------------------------------------------------------------------
/// (Uprising 0x587640, 0x58F8F0: nothing on a map without the effect)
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

//-------------------------------------------------------------------------------------------------
/// (520490, E1: the drawable's +316 0x10, each client frame by 53FB50) shown, or one inside a garrison, and its ball, 25 larger, reaches
/// into the four sides of the view. (Not here: 51F4C0 makes the ball larger by the largest thing attached to it)
static bool isInView(const Drawable *draw)
{
	static const Int s_garrisoned = RA3WeaponStatuses::statusIndex("INSIDE_GARRISON");
	const Object *obj = draw->getObject();
	const W3DView *view = static_cast<const W3DView *>(TheTacticalView);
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

static const bool s_inViewKnown = (RA3AudioSettings4::setOnScreenQuery(isInView), true);

//-------------------------------------------------------------------------------------------------
Bool RA3View::isUserScrollLocked() const
{
	return W3DView::isUserScrollLocked() || RA3Scripts::isCameraScrollLocked();
}

/// 5EC230, 5EC4E0, 5EC730, 5EC840 (E1): LOCK_CAMERA holds the way, the angle, the zoom and the pitch
Bool RA3View::isUserCameraLocked() const
{
	return RA3Scripts::isCameraLocked();
}

//-------------------------------------------------------------------------------------------------
/// 5EC230: how far it is to go counts, whether the map ends before or not (it is held back later, 5C30A0)
void RA3View::scrollBy(const Coord2D *delta)
{
	const Coord2D from = getPosition2D();
	m_stopsInX = m_stopsInY = FALSE;
	if (RA3ViewControls::scrollOn())
	{
		// (E1, E2) the higher the eye is over the sea, the farther: by the square of its part of the greatest height. The height goes on
		// settling meanwhile: nothing reads the ScrollAmountCutoff
		m_scrollAmount.x = m_scrollAmount.y = 0.0f;
		if (delta != nullptr && (delta->x != 0.0f || delta->y != 0.0f))
		{
			const Real part = getCameraOffsetZ() * m_zoom / TheGlobalData->m_maxCameraHeight;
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
			endScriptedRotation();
			m_recalcCamera = true;
		}
	}
	else
		W3DView::scrollBy(delta);
	const Coord2D to = getPosition2D();
	RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_SCROLLED, std::sqrt((to.x - from.x) * (to.x - from.x) + (to.y - from.y) * (to.y - from.y)));
}

//-------------------------------------------------------------------------------------------------
/// 523810 (E1): with the height the player chose (setZoom takes it as a part of the greatest), not where the camera is on its way there
void RA3View::getLocation(ViewLocation *location)
{
	W3DView::getLocation(location);
	if (RA3ViewControls::savesHeight() && m_maxHeightAboveGround > 0.0f)
		location->init(getPosition(), getAngle(), getPitch(), m_heightAboveGround / m_maxHeightAboveGround);
}

//-------------------------------------------------------------------------------------------------
/// 5EC4E0: from one angle to the other as the numbers are, so that a turn over the back counts a whole one; not while the bars are up
void RA3View::setAngle(Real radians)
{
	const Real from = getAngle();
	W3DView::setAngle(radians);
	if (!RA3Tutorial::state().letterbox)
		RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_TURNED, std::fabs(getAngle() - from));
}

//-------------------------------------------------------------------------------------------------
/// 5EC730: how far up or down it is to go counts, though it is held between its lowest and its highest
void RA3View::setHeightAboveGround(Real z)
{
	RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_RAISED, std::fabs(z - getHeightAboveGround()));
	W3DView::setHeightAboveGround(z);
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_CAMERA_OLD=1: the engine's camera
static Bool cameraOld()
{
	static const Bool old = getenv("GGC_RA3_CAMERA_OLD") && getenv("GGC_RA3_CAMERA_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Real RA3View::getHeightAroundPos(Real x, Real y, Real terrainSampleSize) const
{
	// OpenCNC (V2 of the comparison with the original): 10 over the sea's surface where there is water
	// (the original's test2 replay: its eye stays at 760 over the sea, as over the beach at 210 -- not lower over the sea's
	// floor, nor 550 over the water at 200; V2 took the surface itself, the eye 10 too low there). GGC_RA3_CAMERA_OLD=1:
	// the ground's
	if (!cameraOld())
	{
		auto at = [](Real px, Real py)
		{
			Real ground = TheTerrainLogic->getGroundHeight(px, py), water = 0.0f;
			if (TheTerrainLogic->isUnderwater(px, py, &water) && water + 10.0f > ground)
				ground = water + 10.0f;
			return ground;
		};
		return (at(x, y) + at(x + terrainSampleSize, y - terrainSampleSize) + at(x - terrainSampleSize, y - terrainSampleSize) +
		        at(x + terrainSampleSize, y + terrainSampleSize) + at(x - terrainSampleSize, y + terrainSampleSize)) / 5.0f;
	}
	return W3DView::getHeightAroundPos(x, y, terrainSampleSize);
}

//-------------------------------------------------------------------------------------------------
/** 5EB2F0, 5EC690 (E1): 50 degrees across; 1.33 times that on a display wider than 4:3 (525740). Up and down by the view's shape (99D480,
	* 99D3D0): 40.5 at 16:9, as the comparison with test2's video had it (E3). GGC_RA3_CAMERA_FOV_OLD=1: 40.5 up and down whatever the shape;
	* GGC_RA3_CAMERA_OLD=1: the engine's */
//-------------------------------------------------------------------------------------------------
void RA3View::applyFieldOfView()
{
	if (cameraOld() || getHeight() <= 0 || getWidth() <= 0)
		return;
	const Real aspect = (Real)getWidth() / (Real)getHeight();
	const char *old = getenv("GGC_RA3_CAMERA_FOV_OLD");
	if ((old != nullptr && old[0] == '1') || Sage::tiberiumGame())
	{
		m_3DCamera->Set_View_Plane(2.0f * atanf(0.3687f * aspect), -1);   // (tan 20.24 degrees: half the height)
		return;
	}
	const Bool wide = TheDisplay != nullptr && TheDisplay->getHeight() * 4 < TheDisplay->getWidth() * 3;
	const Real across = 0.87266463f * (wide ? 1.33f : 1.0f);
	m_3DCamera->Set_View_Plane(across, 2.0f * atanf(tanf(across * 0.5f) / aspect));
}

//-------------------------------------------------------------------------------------------------
/// 5EB7D0: CameraEaseFactor of the way left outside the tether's length
Real RA3View::getTetherEase() const
{
	const Real ease = SageCameraSettings::get().m_easeFactor;
	return !cameraOld() && ease >= 0.0f ? ease : W3DView::getTetherEase();
}

//-------------------------------------------------------------------------------------------------
/// 5EB7D0, 5C3130: the camera is CameraLockHeightDelta over what it is locked to, or on its way to the height the scripts gave
void RA3View::onLockedTo(const Coord3D &pos, Bool atOnce)
{
	Real delta = SageCameraSettings::get().m_lockHeightDelta;
	if (m_followHeight > 0.0f)
	{
		if (atOnce)
			m_followHeightNow = m_followHeight;
		else if (m_lockType != LOCK_TETHER)
			m_followHeightNow += (m_followHeight - m_followHeightNow) * m_followFactor;
		delta = m_followHeightNow;
	}
	if (!cameraOld() && delta >= 0.0f && getCameraOffsetZ() > 0.0f)
		m_zoom = (pos.z + delta) / getCameraOffsetZ();
}

//-------------------------------------------------------------------------------------------------
/// 5D3ED0: what was said of the one it followed goes with it
void RA3View::setCameraLock(ObjectID id)
{
	W3DView::setCameraLock(id);
	if (id == INVALID_ID)
		m_followHeight = m_followHeightNow = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// 51C960, 5B9590
void RA3View::followAtHeight(Real height)
{
	m_followHeightNow = m_followHeight == 0.0f ? m_heightAboveGround : m_followHeight;
	m_followHeight = height;
	m_followFactor = -1.0f;
}

//-------------------------------------------------------------------------------------------------
/// 5EB7D0 turns with nothing it follows
Bool RA3View::turnsWithAircraft() const
{
	return !RA3Scripts::checkedOpsOn();
}

//-------------------------------------------------------------------------------------------------
/// 5EB2F0: wherever the camera is sent, but not while the bars are up (577700, 577760: +72)
Bool RA3View::isKeptOnMap(Bool scriptedMovement) const
{
	if (!RA3Scripts::checkedOpsOn() || !RA3Scripts::hasRA3Scripts())
		return W3DView::isKeptOnMap(scriptedMovement);
	return !RA3Tutorial::state().letterbox;
}

//-------------------------------------------------------------------------------------------------
/// 5EB2F0: 1800 times what the scripts say; ours ends with the ground that is drawn while they say nothing
Real RA3View::getFarClip(Real farZ) const
{
	return m_farClipScale == 1.0f ? farZ : 1800.0f * m_farClipScale;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (V2): its own default pitch (52.5 degrees), so that the camera is its height (550) over the ground there, as the
/// original's (its test2 replay); the engine's 37.5 put it 717 high
Real RA3View::getDefaultPitch() const
{
	return !cameraOld() && TheGlobalData->m_cameraPitch > 1.0f ? DEG_TO_RADF(TheGlobalData->m_cameraPitch) : W3DView::getDefaultPitch();
}

//-------------------------------------------------------------------------------------------------
/// the view is kept on the map's terrain (calcCameraAreaOnMap): not before there is one
Bool RA3View::canConstrainCamera() const
{
	return TheTerrainRenderObject && TheTerrainRenderObject->getMap();
}

//-------------------------------------------------------------------------------------------------
void RA3View::measureCameraArea(const Region3D &mapRegion)
{
	// OpenCNC: Red Alert 3's camera constraint (IDA 0x005DF7C0, GGC_RA3_UI_INPUT_CAM_LETTERBOX_OLD):
	// queries TheTerrainLogic->getExtent(&mapRegion), projects screen center (0.5w, 0.5h) and 95% bottom
	// (0.5w, 0.95h) onto z = m_pos.z, sets uniform margin = hypot(cx - bx, cy - by) (0 if NaN or > 0.25 * hi.x).
	const char *camOld = GGC_LOGIC_ENV("GGC_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
	m_retailArea = RA3Pathfinder::ra3Rules4Game() &&
		!(camOld != nullptr && camOld[0] == '1');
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

	m_areaOnMapKnown = !m_retailArea && calcCameraAreaOnMap(m_areaOnMap);
}

//-------------------------------------------------------------------------------------------------
void RA3View::constrainCameraArea(const Region3D &mapRegion, Real offset)
{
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
		W3DView::constrainCameraArea(mapRegion, offset);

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
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: where the view's pivot may go so that what it shows stays on the map, border included (the
	camera transform is the one built for the pivot). Beyond the edge of the map there is no terrain: a
	ray from the camera finds none when it reaches the height of the ground at the edge outside the map.
	So each corner of the view is followed down to the lowest and to the highest ground along the
	map's edge, and all eight points must lie on the map. False when a corner looks at or above the
	horizon. */
Bool RA3View::calcCameraAreaOnMap(Region3D &out)
{
	WorldHeightMap *map = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
	if (!map)
		return false;	// (no map loaded yet)
	// the lowest and the highest ground along the edge (once per map)
	static WorldHeightMap *s_map = nullptr;
	static Int s_mapWidth = 0, s_mapHeight = 0;
	static Real s_edgeLow = 0, s_edgeHigh = 0;
	if (map != s_map || map->getXExtent() != s_mapWidth || map->getYExtent() != s_mapHeight)
	{
		s_map = map;
		s_mapWidth = map->getXExtent();
		s_mapHeight = map->getYExtent();
		s_edgeLow = 1e9f;
		s_edgeHigh = -1e9f;
		for (Int i = 0; i < s_mapWidth || i < s_mapHeight; ++i)
		{
			const Int points[4][2] = {{i, 0}, {i, s_mapHeight - 1}, {0, i}, {s_mapWidth - 1, i}};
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
			s_edgeLow = s_edgeHigh = 0;
	}
	Region3D full;
	TheTerrainLogic->getExtentIncludingBorder(&full);
	Real minDX = 0, maxDX = 0, minDY = 0, maxDY = 0;
	for (Int k = 0; k < 4; ++k)
	{
		ICoord2D screen;
		screen.x = ((k & 1) ? getWidth() : 0) + m_originX;
		screen.y = ((k & 2) ? getHeight() : 0) + m_originY;
		Vector3 rayStart, rayEnd;
		getPickRay(&screen, &rayStart, &rayEnd);
		if (rayStart.Z - rayEnd.Z < 1.0f)
			return false;
		for (Real groundZ : {s_edgeLow, s_edgeHigh})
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
	// a map smaller than the view: its middle
	if (out.lo.x > out.hi.x)
		out.lo.x = out.hi.x = (full.lo.x + full.hi.x) / 2;
	if (out.lo.y > out.hi.y)
		out.lo.y = out.hi.y = (full.lo.y + full.hi.y) / 2;
	return true;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (R10.11): Red Alert 3's (widenViewRegion; GGC_RA3_OVERSCAN: another, for tests)
static Real drawableOverscan()
{
	static const Real overscan = [] {
		const char *e = getenv("GGC_RA3_OVERSCAN");
		return e ? (Real)atof(e) : 150.0f;
	}();
	return overscan;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (R10.11): GGC_RA3_VIEWREGION (default on)
static Bool viewRegionWanted()
{
	static const Int wanted = [] {
		const char *e = getenv("GGC_RA3_VIEWREGION");
		return (e && e[0] == '0') ? 0 : 1;
	}();
	return wanted != 0;
}

//-------------------------------------------------------------------------------------------------
void RA3View::widenViewRegion(const Region3D &mapExtent, Region3D &region)
{
	// OpenCNC (R10.11): Red Alert 3's ground is far from z = 0 (plateaus hundreds of units high) and its scenery is
	// large (the cliffs' rock faces are models placed at their foot, as wide as a few cells): what the view shows of
	// a plateau at its lower edge lies nearer than the screen's corners at z = 0, and a rock face whose foot is a
	// little off the screen covers what is on it. So the corners at the lowest and at the highest ground both count,
	// and the overscan is wider (drawableOverscan, 150: the rock faces' bounds reach 118 from their middle). Of
	// what lies in it beyond Zero Hour's region (m_innerRegion), drawDrawablesIn draws what may show in the view
	// (RA3ModelDraw::mayShow: the models' bounds). GGC_RA3_VIEWREGION=0: as Zero Hour's (tools/ra3/scenarios/cliffs.txt
	// with GGC_RA3_VIEWREGION_LOG=1 counts the models in the view that were left out: RA3ModelDraw::renderPass).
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

//-------------------------------------------------------------------------------------------------
/** OpenCNC (R10.11): GGC_RA3_VIEWREGION_LOG=1: the drawables this view's region draws that Zero Hour's would not (each template
	once, with how far outside the old region it was) */
//-------------------------------------------------------------------------------------------------
void RA3View::logViewRegion(const Region3D &zeroHour, const Region3D &region)
{
	static const Bool wanted = getenv("GGC_RA3_VIEWREGION_LOG") != nullptr;
	if (!wanted || !TheGameClient)
		return;
	static std::map<std::string, Real> seen;
	for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
	{
		const Coord3D &p = *d->getPosition();
		const Bool inNew = p.x >= region.lo.x && p.x <= region.hi.x && p.y >= region.lo.y && p.y <= region.hi.y;
		const Bool inOld = p.x >= zeroHour.lo.x && p.x <= zeroHour.hi.x && p.y >= zeroHour.lo.y && p.y <= zeroHour.hi.y;
		if (!inNew || inOld)
			continue;
		const Real out = std::max(std::max(zeroHour.lo.x - p.x, p.x - zeroHour.hi.x), std::max(zeroHour.lo.y - p.y, p.y - zeroHour.hi.y));
		const std::string name = d->getTemplate()->getName().str();
		auto it = seen.find(name);
		if (it != seen.end() && it->second >= out - 1)
			continue;
		seen[name] = out;
		fprintf(stderr, "[ra3view] %s at %.0f %.0f %.0f: %.0f outside (view %.0f..%.0f x %.0f..%.0f, was %.0f..%.0f x %.0f..%.0f)\n",
		        name.c_str(), p.x, p.y, p.z, out, region.lo.x, region.hi.x, region.lo.y, region.hi.y,
		        zeroHour.lo.x, zeroHour.hi.x, zeroHour.lo.y, zeroHour.hi.y);
		fflush(stderr);
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (R10.11): the region beyond Zero Hour's: a drawable there is drawn when its models may show in the camera's view
struct RA3ViewRing
{
	Region3D inner;
	const CameraClass *camera;
};

static void drawInRing(Drawable *draw, void *userData)
{
	const RA3ViewRing &ring = *static_cast<const RA3ViewRing *>(userData);
	const Coord3D &p = *draw->getPosition();
	const Bool inner = p.x >= ring.inner.lo.x && p.x <= ring.inner.hi.x && p.y >= ring.inner.lo.y && p.y <= ring.inner.hi.y;
	if (inner || RA3ModelDraw::mayShow(draw, *ring.camera))
		draw->draw();
}

void RA3View::drawDrawablesIn(Region3D &region)
{
	if (!viewRegionWanted() || !m_3DCamera)
	{
		W3DView::drawDrawablesIn(region);
		return;
	}
	RA3ViewRing ring = { m_innerRegion, m_3DCamera };
	TheGameClient->iterateDrawablesInRegion(&region, drawInRing, &ring);
}

//-------------------------------------------------------------------------------------------------
void RA3View::renderScene()
{
	RA3ModelDraw::beginScene();	// (R11) the world in linear colours into the scene of floats
	W3DView::renderScene();		// draws the models too (RTS3DScene::Flush)
	if ( m_3DCamera != nullptr )
		W3DWorldExtension::get().drawOutlines( *m_3DCamera );	// (R10.4) the outlines of what is selected / under the mouse
	RA3ModelDraw::applyPostEffects();	// (R10.5) the post effects (bloom, resolve curve, lookup table)
	RA3ModelDraw::endFrame();
}

//-------------------------------------------------------------------------------------------------
/// (as pickDrawable: nothing under a window)
Bool RA3View::pickRemembered(const ICoord2D *screen, ObjectID &object, GhostClientInfo &seen)
{
	if (screen == nullptr || !RA3GhostSnapshot::anyShown())
		return FALSE;
	for (GameWindow *window = TheWindowManager ? TheWindowManager->getWindowUnderCursor(screen->x, screen->y) : nullptr; window; window = window->winGetParent())
		if (!BitIsSet(window->winGetStatus(), WIN_STATUS_SEE_THRU))
			return FALSE;
	Vector3 start, end;
	getPickRay(screen, &start, &end);
	return RA3GhostSnapshot::pickGone(start, end - start, object, seen);
}

//-------------------------------------------------------------------------------------------------
/// its models are not W3D render objects: their geometry is tested
Drawable *RA3View::pickOther(const Vector3 &rayStart, const Vector3 &rayEnd, PickType pickType, Real &fraction)
{
	return RA3ModelDraw::pick( rayStart, rayEnd, &fraction, (UnsignedInt)pickType );
}
