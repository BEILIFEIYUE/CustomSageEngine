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
// RA3SweepDamageUpdate.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's LinearDamageUpdate and CircularDamageUpdate. A
// weapon's ActivateLinearDamageNugget / ActivateCircularDamageNugget (the ActivateSweep effect) starts the shooter's
// sweep, for Lifetime; SweepWeapon hits each object the sweep passes, once:
//   - LINE (the Dolphin's sonar): from StartOffset in front of the shooter, towards where it fired, a front going
//     Speed (a second) to Length; what is within Radius of its path (and not an
//     ally of the shooter) is hit;
//   - CIRCLE (the Stingray's Tesla nova): a ring around the shooter growing to MaxRadius over Lifetime; what Filter takes
//     is hit; OnlyOnWater: only while the shooter is on the water.
// SweepWeapon is fired at each one (only at what its anti-masks take). With RequiredStatus / ForbiddenStatus (Red Alert
// 3's statuses) an object may have more than one (the Dolphin's heroic one): the first whose statuses fit runs.
//
//   Behavior = RA3SweepDamageUpdate ModuleTag_RA3Sweep1
//     Shape = LINE
//     StartOffset = 20
//     Radius = 10
//     Length = 150
//     Speed = 170
//     SweepWeapon = RA3_AlliedAntiNavalScoutSonarSweepWeapon
//     SweepFX = FX_DolphinSonarWave
//     ForbiddenStatus = WEAPON_UPGRADED_02
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class FXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SweepDamageUpdateModuleData : public UpdateModuleData
{
public:
	Bool m_circle = FALSE;
	Bool m_laserSweep = FALSE;          ///< Uprising SweepingLaserState with SweepWeapon (Giga-Fortress God's Breath)
	Bool m_sphere = FALSE;              ///< Uprising DamageSphereUpdate (Future Tank X-1 Neutron Scrambler node)
	Int m_laserId = 0;
	UnsignedInt m_sweepOptions = 2;     ///< SweepingLaserOptions bitmask (1=HORIZONTAL, 2=VERTICAL, 4=BACK_AND_FORTH, 8=FROM_SOURCE_ON_ANGLE)
	Real m_sweepAngle = 0.0f;           ///< radians
	Real m_rawSpeed = 0.0f;             ///< binary Velocity (units per 5-Hz tick = 0x7053F0's [eax+1Ch]); >0 uses 0x7053F0's min(lifetime, ceil(Length/rawSpeed))
	Real m_startOffset = 0.0f;
	Real m_radius = 10.0f;
	Real m_length = 100.0f;
	Real m_speed = 1.0f;                ///< per frame (INI: a second)
	Real m_maxRadius = 100.0f;
	Real m_arcDistance = 10.0f;         ///< (a circle) the SweepFX's spacing round the ring
	UnsignedInt m_fxTimeout = 0;        ///< (a circle) frames between the rings of SweepFX (0: only at the centre, at the start)
	UnsignedInt m_sphereUnpackTime = 0; ///< (a sphere) frames before active expansion/scans start
	UnsignedInt m_sphereDuration = 0;   ///< (a sphere) active duration frames
	UnsignedInt m_sphereScanInterval = 15; ///< (a sphere) frames between partition scans
	Real m_sphereExpansionPerSec = 0.0f;   ///< (a sphere) radius expansion per second
	ModelConditionFlags m_sphereUnpackConditions;
	ModelConditionFlags m_sphereActiveConditions;
	std::vector<AsciiString> m_sphereUnpackStatus;
	std::vector<AsciiString> m_sphereActiveStatus;
	Bool m_onlyOnWater = FALSE;
	Bool m_followTerrain = TRUE;        ///< (2026-10-29, a line) its front's SweepFX on the ground (else at the start's height)
	const WeaponTemplate *m_sweepWeapon = nullptr;
	const FXList *m_sweepFX = nullptr;
	WeaponObjectFilter m_filter;
	WeaponObjectFilter m_blockingFilter; ///< Uprising LinearDamageUpdate BlockingObjectFilter (0x7C8010)
	Bool m_locomotorNoWater = FALSE;     ///< Uprising LinearDamageUpdate Locomotor lacks WATER / DEEP_WATER (0x7C7D50 / 0x724250)
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SweepDamageUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SweepDamageUpdate, "RA3SweepDamageUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SweepDamageUpdate, RA3SweepDamageUpdateModuleData )

public:
	RA3SweepDamageUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// starts the sweep of the object's first sweep module of that shape whose statuses fit (the ActivateSweep effect):
	/// towards `at` (a line), for `lifetime` frames
	static void activate(Object *shooter, Bool circle, const Coord3D *at, UnsignedInt lifetime);
	/// Uprising SweepingLaserStateModule (0x7CE640): starts matching LaserId sweep with SweepWeapon for lifetime frames
	static void activateLaser(Object *shooter, Int laserId, const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive = FALSE);

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

private:
	Bool statusesFit() const;
	void start(const Coord3D *at, UnsignedInt lifetime);
	void startLaser(const Coord3D &target, UnsignedInt lifetime);
	void hit(Object *victim);
	void playRing(Real radius) const;
	/// (2026-10-29) a line's SweepFX at its front now (the Dolphin's sonar wave going out to the target)
	void playFront(Real reach) const;
	static Bool sweepFXOld();

	Bool m_active;
	Bool m_sphereUnpacked = FALSE;
	Coord3D m_origin;
	Coord3D m_dir;                      ///< (a line) unit, on the ground plane; (a laser sweep) sweep end point
	UnsignedInt m_startFrame;
	UnsignedInt m_endFrame;
	UnsignedInt m_lastLaserFireFrame = ~0u;
	Real m_done;                        ///< how far it has gone (the front, the ring's radius)
	Real m_maxBlockDist = 0.0f;         ///< Uprising 0x00782280 (+84 / sec+68): >0 stops LinearDamageUpdate wave at blocker
	std::vector<ObjectID> m_hit;
};
