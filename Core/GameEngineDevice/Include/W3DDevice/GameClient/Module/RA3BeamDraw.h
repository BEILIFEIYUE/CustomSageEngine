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
// RA3BeamDraw.h -- draw modules for Red Alert 3's beams and tracers (R5.3): one
// per LaserDraw / TracerModelDraw of the RA3 GameObject, read from it at run time.
//
//   Draw = RA3LaserDraw ModuleTag_RA3Draw3     ; the GameObject's draw module 3, a LaserDraw
//     GameObject = #A834DE42
//     DrawModule = 3
//     WeaponSlots = 1 0                        ; as RA3ModelDraw: the RA3 weapon of each engine slot
//   End
//   Draw = RA3TracerDraw ModuleTag_RA3Draw4    ; a TracerModelDraw (the same fields)
//
// RA3LaserDraw: a weapon's ActivateLaserNugget (the WeaponEffect Laser) lights the beam whose
// LaserStateID it names, for its Lifetime: a strip from the weapon's bone (the LaserState's
// OriginBoneName, else the weapon's WeaponFireFXBone) to the target (and OverShoot beyond),
// LaserWidth wide and turned to the camera, drawn with the LaserDraw's FXShader (Laser.fx: two
// textures scrolling along it, ColorEmissive), fading in and out (FadeInTime, FadeOutTime). The
// LaserState's LaserEndParticleSystems burn at the target, its LaserStartParticleSystems at the
// bone, while it lasts. A Prism node (RA3ScatterUpdate) lights one beam to each target it fires at
// (laserId -1), all at once.
//
// RA3TracerDraw: each shot of the weapon of its WeaponSlotType / WeaponSlotID sends a streak from the
// weapon's bone towards the target, and more while it keeps firing (MinTracersPerFrame ..
// MaxTracersPerFrame a frame); each flies MinSpeed .. MaxSpeed a frame within SpreadAngle degrees,
// MinLength .. MaxLength long and Width wide, for FrameLifeTime frames or until it reaches the target,
// drawn with Tracer.fx (Texture, HeadColor to TailColor; Additive with UseAdditiveBlending, else
// Alpha). Frames are 1/30 s.
//
// Both draw after the particles of the frame (W3DScene, renderAll). Client only: nothing here
// reaches the game logic.
// ---------------------------------------------------------------------------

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

class RA3TracerDraw : public DrawModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TracerDraw, "RA3TracerDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TracerDraw, RA3ModelDrawModuleData )

public:
	RA3TracerDraw( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doDrawModule(const Matrix3D *transformMtx) override;
	virtual void setShadowsEnabled(Bool enable) override {}
	virtual void releaseShadows() override {}
	virtual void allocateShadows() override {}
	virtual void setFullyObscuredByShroud(Bool fullyObscured) override { m_obscured = fullyObscured; }
	virtual void reactToTransformChange(const Matrix3D *oldMtx, const Coord3D *oldPos, Real oldAngle) override {}
	virtual void reactToGeometryChange() override {}

	/// moves, makes and draws the tracers (from the scene's flush, after the particles)
	static void renderAll(CameraClass *camera);

private:
	Bool m_obscured;
	void *m_state;                   ///< the TracerModelDraw read from the GameObject, the streaks in flight
	RA3TracerDraw *m_next;
	RA3TracerDraw *m_prev;
};
