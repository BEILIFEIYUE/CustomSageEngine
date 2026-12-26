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

// RA3View.h -- Red Alert 3's view: its field of view, its camera's height, pitch and limits, what it draws and how.

#pragma once

#include "W3DDevice/GameClient/W3DView.h"

class RA3View : public W3DView
{
public:
	virtual Bool isUserScrollLocked() const override;
	virtual Bool isUserCameraLocked() const override;
	virtual void scrollBy(const Coord2D *delta) override;
	virtual void getScrollStops(Bool &inX, Bool &inY) const override { inX = m_stopsInX; inY = m_stopsInY; }
	virtual void getLocation(ViewLocation *location) override;
	virtual void setAngle(Real radians) override;
	virtual void setHeightAboveGround(Real z) override;
	virtual void setBloomIntensity(Real intensity) override;
	virtual void setLookupTexture(const AsciiString &name) override;
	virtual void setCameraLock(ObjectID id) override;
	virtual void followAtHeight(Real height) override;
	virtual void setFarClipScale(Real scale) override { m_farClipScale = scale; }
	virtual Bool pickRemembered(const ICoord2D *screen, ObjectID &object, GhostClientInfo &seen) override;

protected:
	virtual Real getHeightAroundPos(Real x, Real y, Real terrainSampleSize) const override;
	virtual void applyFieldOfView() override;
	virtual Real getTetherEase() const override;
	virtual void onLockedTo(const Coord3D &pos, Bool atOnce) override;
	virtual Bool turnsWithAircraft() const override;
	virtual Bool isKeptOnMap(Bool scriptedMovement) const override;
	virtual Real getFarClip(Real farZ) const override;
	virtual Real getDefaultPitch() const override;
	virtual Bool canConstrainCamera() const override;
	virtual void measureCameraArea(const Region3D &mapRegion) override;
	virtual void constrainCameraArea(const Region3D &mapRegion, Real offset) override;
	virtual void widenViewRegion(const Region3D &mapExtent, Region3D &region) override;
	virtual void drawDrawablesIn(Region3D &region) override;
	virtual void renderScene() override;
	virtual Drawable *pickOther(const Vector3 &rayStart, const Vector3 &rayEnd, PickType pickType, Real &fraction) override;

private:
	Bool calcCameraAreaOnMap(Region3D &out);
	static void logViewRegion(const Region3D &zeroHour, const Region3D &region);	///< (R10.11) GGC_RA3_VIEWREGION_LOG

	Real m_followHeight = 0.0f;		///< (+108) over the object it follows, where the scripts say so
	Real m_followHeightNow = 0.0f;	///< (+112) on its way there
	Real m_farClipScale = 1.0f;
	Bool m_stopsInX = FALSE;		///< (getScrollStops)
	Bool m_stopsInY = FALSE;
	Bool m_retailArea = FALSE;		///< (measureCameraArea) the original's constraint, with m_retailMargin
	Real m_retailMargin = 0.0f;
	Bool m_areaOnMapKnown = FALSE;	///< (measureCameraArea) else m_areaOnMap, if known
	Region3D m_areaOnMap;
	Region3D m_innerRegion;			///< (R10.11) Zero Hour's part of the last region (getAxisAlignedViewRegion)
};
