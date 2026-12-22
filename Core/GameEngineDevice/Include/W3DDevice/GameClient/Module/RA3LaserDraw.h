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

#pragma once

#include "Common/DrawModule.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"

class CameraClass;

class RA3LaserDraw : public DrawModule, public LaserBeamDrawInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LaserDraw, "RA3LaserDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LaserDraw, RA3ModelDrawModuleData )

public:
	RA3LaserDraw( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doDrawModule(const Matrix3D *transformMtx) override;
	virtual void setShadowsEnabled(Bool enable) override {}
	virtual void releaseShadows() override {}
	virtual void allocateShadows() override {}
	virtual void setFullyObscuredByShroud(Bool fullyObscured) override { m_obscured = fullyObscured; }
	virtual void reactToTransformChange(const Matrix3D *oldMtx, const Coord3D *oldPos, Real oldAngle) override {}
	virtual void reactToGeometryChange() override {}

	virtual LaserBeamDrawInterface* getLaserBeamDrawInterface() override { return this; }
	virtual void activateLaser(Int laserId, WeaponSlotType wslot, ObjectID victim, const Coord3D& target, UnsignedInt frames, Real overShoot, Bool onlyIfInactive = FALSE, const char* targetBone = nullptr, const Coord3D* localTarget = nullptr, Real widthScalar = 1.0f) override;
	virtual Bool getActiveLaserTarget(Int laserId, Coord3D& outTarget) const override;

	/// draws the beams alight this frame (from the scene's flush, after the particles)
	static void renderAll(CameraClass *camera);

private:
	Bool m_obscured;
	void *m_state;                   ///< the LaserDraw read from the GameObject, the beam (RA3BeamDraw.cpp)
	RA3LaserDraw *m_next;            ///< all of them, for renderAll
	RA3LaserDraw *m_prev;
};
