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

// CC3View.cpp -- Command & Conquer 3 / Kane's Wrath (1.9 IDA) tactical view and camera engine.
// Backed by cnc3_1.9.analysis.exe.i64 E1/E2:
//   - W3DView vtable 0xAAFBFC / 0xAAFBC0 (init 0x76BFF4, initHeightForMap 0x76D566,
//     update 0x76C339, scrollBy 0x76CBCD, lookAt 0x76D30A, resetCamera 0x76D65D, shake 0x746F31)
//   - CameraPrimaryAttributes vtable 0xAADE94 (0x73E341..0x73E4D9, 0x73E59E, 0x74AB7B)
//   - SmoothedHeightMap 0x48ABA7 (ground-only 4x4 cell max + 8-neighbor relaxation) + 0x47A9E9

#include <algorithm>
#include <cmath>

#include "Lib/BaseType.h"

#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/CC3View.h"

void CC3View::init()
{
	RA3View::init();
	setName("CC3View");
}

Bool CC3View::isUsingDecoupled112Camera() const
{
	return CC3CameraEngine::shouldUseDecoupledCamera();
}

Real CC3View::sampleCameraSurfaceHeight(Real x, Real y) const
{
	// CC3 1.9 0x48ABA7 ((float)*v16 * 0.0390625) & 0x76D566 (TerrainLogic::getGroundHeight):
	// CC3's camera smoothed heightmap and pivot height query pure ground height without clamping up to water.
	return TheTerrainLogic ? TheTerrainLogic->getGroundHeight(x, y) : 0.0f;
}

void CC3View::getAltCameraOverrides(Real &outPitch, Real &outZoom) const
{
	// CC3 1.9 0x76C339 + AIData ctor 0xA6CAD0:
	//   +0xC0 AltCameraZoomOverride  = 1.4f
	//   +0xC4 AltCameraPitchOverride = 0.5f
	const SageAIDataSettings &aiData = SageAIDataSettings::get();
	if (aiData.isLoaded())
	{
		outPitch = aiData.m_altCameraPitchOverride;
		outZoom = aiData.m_altCameraZoomOverride;
		return;
	}
	outPitch = 0.5f;
	outZoom = 1.4f;
}

void CC3View::scrollBy(const Coord2D *delta)
{
	if (!isUsingDecoupled112Camera())
	{
		RA3View::scrollBy(delta);
		return;
	}

	// CC3 1.9 W3DView::scrollBy 0x76CBCD (E1 + E2):
	m_stopsInX = FALSE;
	m_stopsInY = FALSE;
	m_scrollAmount.x = 0.0f;
	m_scrollAmount.y = 0.0f;

	if (delta == nullptr || (delta->x == 0.0f && delta->y == 0.0f) || m_3DCamera == nullptr)
		return;

	m_scrollAmount = *delta;

	const Int w = std::max(1, getWidth());
	const Int h = std::max(1, getHeight());
	const Real aspectInt = static_cast<Real>(w / h); // 0x76CBCD: v35 = (float)(v10 / v9)

	ICoord2D centerScreen;
	centerScreen.x = m_originX + (w / 2);
	centerScreen.y = m_originY + (h / 2);
	Vector3 rayStart, rayEnd;
	getPickRay(&centerScreen, &rayStart, &rayEnd);

	Vector3 fwd(rayEnd.X - rayStart.X, rayEnd.Y - rayStart.Y, 0.0f);
	if (fwd.Length2() > 1e-12f)
	{
		fwd.Normalize();
	}
	else
	{
		const Real zRot = m_3DCamera->Get_Transform().Get_Z_Rotation();
		fwd.Set(-std::sin(zRot), std::cos(zRot), 0.0f);
	}

	const Real scale = m_mapConfig.m_scrollSpeedScalar * (m_zoom * 0.25f);
	const Real wayX = (-delta->y * fwd.X + delta->x * fwd.Y) * scale;
	const Real wayY = (-delta->x * fwd.X * aspectInt - delta->y * fwd.Y) * scale;

	RA3Scripts::noteCameraMoved(RA3Scripts::CAMERA_SCROLLED,
	                            std::sqrt(wayX * wayX + wayY * wayY));

	Coord3D nextPos = m_pos;
	nextPos.x += wayX;
	nextPos.y += wayY;

	// 0x7463EB: polygon camera constraint clamp with 0.25*(eye - pivot) offset.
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
