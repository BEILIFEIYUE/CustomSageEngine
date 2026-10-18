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
// RA3ModelDraw.h -- draw module for imported Red Alert 3 objects: draws the
// RA3 model (W3DContainer) with the RA3 shaders (RA3Render), turning the turret
// and gun bones with the object's turret, playing the move animation while the
// object moves and showing the muzzle flash while it fires.
//
//   Draw = RA3ModelDraw ModuleTag_x
//     Model = #A834DE42            ; W3DContainer (instance id or name)
//     TurretBone = Bone_Turret      ; optional: turns with the turret
//     TurretPitchBone = Bone_turret_pitch
//     MoveAnimation = #3B17DF42     ; optional: W3DAnimation played while MOVING
//     IdleAnimation = ...
//   End
//
// The models are not W3D render objects, so they are drawn after the 3D scene
// (renderAll, from W3DView::draw) and picked with their geometry (pick).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/DrawModule.h"
#include "WWMath/matrix3d.h"

class CameraClass;
class Drawable;
class Vector3;

class RA3ModelDrawModuleData : public ModuleData
{
public:
	AsciiString m_model;
	AsciiString m_turretBone;
	AsciiString m_turretPitchBone;
	AsciiString m_moveAnimation;
	AsciiString m_idleAnimation;

	RA3ModelDrawModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ModelDraw : public DrawModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ModelDraw, "RA3ModelDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ModelDraw, RA3ModelDrawModuleData )

public:
	RA3ModelDraw( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doDrawModule(const Matrix3D *transformMtx) override;
	virtual void setShadowsEnabled(Bool enable) override {}
	virtual void releaseShadows() override {}
	virtual void allocateShadows() override {}
	virtual void setFullyObscuredByShroud(Bool fullyObscured) override { m_obscured = fullyObscured; }
	virtual void reactToTransformChange(const Matrix3D *oldMtx, const Coord3D *oldPos, Real oldAngle) override {}
	virtual void reactToGeometryChange() override {}
	virtual Bool isVisible() const override { return m_visibleFrame != 0; }

	/// draws every RA3 model that was in view this frame (call after the 3D scene)
	static void renderAll(CameraClass *camera);
	/// the RA3-drawn drawable hit by a ray (start..end), nearest first; fraction along the ray
	static Drawable *pick(const Vector3 &start, const Vector3 &end, Real *fraction);

private:
	void render(const void *view);

	Matrix3D m_transform;
	UnsignedInt m_visibleFrame;      ///< render frame it was last in view (0 = never)
	Bool m_obscured;
	Bool m_resolved;
	const void *m_model;             ///< RA3Render::Model
	const void *m_moveAnim;          ///< Sage::W3DAnimationData
	const void *m_idleAnim;
	Int m_turretPivot;
	Int m_pitchPivot;
	Real m_animTime;                 ///< seconds into the current animation
	const void *m_currentAnim;
	UnsignedInt m_lastRenderTime;    ///< ms
	RA3ModelDraw *m_nextDraw;        ///< all RA3 draw modules, for renderAll and pick
	RA3ModelDraw *m_prevDraw;
};
