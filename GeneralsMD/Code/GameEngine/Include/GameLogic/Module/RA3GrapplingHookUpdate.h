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
// RA3GrapplingHookUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's GrapplingHookUpdate (the Apocalypse tank's
// harpoon). Its harpoon's GrapplingHook effect (GrapplingHookNugget) hooks the vehicle it hits, while the tank has one of
// RequiredStatus (its harpoon toggle's GENERIC_TOGGLE_STATE): the vehicle is held and pulled to it at PullRate a second;
// once there it fires SingleFireWeapon at it (the crush) and ContinuousFireWeapon every ContinuousFireWeaponDelay (the
// grinder) until it is dead. It lets go when the tank dies or no longer has the status. One at a time. (Not here, in no data:
// CollidingPullRateFactor, ContinuousFireWeaponBlocked.)
//
//   Behavior = RA3GrapplingHookUpdate ModuleTag_RA3GrapplingHook
//     PullRate = 40
//     SingleFireWeapon = RA3_SovietHarpoonCrushWeapon
//     ContinuousFireWeapon = RA3_SovietHarpoonGrindWeapon
//     ContinuousFireWeaponDelay = 250
//     RequiredStatus = GENERIC_TOGGLE_STATE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3GrapplingHookUpdateModuleData : public UpdateModuleData
{
public:
	Real m_pullRate = 40.0f;                    ///< a second
	const WeaponTemplate *m_singleFire = nullptr;
	const WeaponTemplate *m_continuousFire = nullptr;
	UnsignedInt m_continuousDelay = 15;         ///< frames
	std::vector<AsciiString> m_requiredStatus;  ///< Red Alert 3's (RA3WeaponStatuses)
	WeaponObjectFilter m_keepAliveFilter;       ///< KeepAliveObjectFilter (0x76F7F0)
	Real m_minBounceDelay = 0.0f;               ///< MinBounceDelay, seconds (0-CRC visual bounce)
	Real m_maxBounceDelay = 0.0f;               ///< MaxBounceDelay, seconds (0-CRC visual bounce)
	Real m_bouncePercentage = 0.0f;             ///< BouncePercentage, fraction (0-CRC visual bounce)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3GrapplingHookUpdate : public UpdateModule, public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GrapplingHookUpdate, "RA3GrapplingHookUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GrapplingHookUpdate, RA3GrapplingHookUpdateModuleData )

public:
	RA3GrapplingHookUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's grappling hook, if it has one
	static RA3GrapplingHookUpdate *of(const Object *obj);

	/// hooks it (the GrapplingHook effect), if it may
	void hook(Object *victim);
	static void ra3NoteDisabled(Object *obj, DisabledType type);	///< (7CD790) obj is disabled by that from now on
	ObjectID getHooked() const { return m_victim; }
	/// (6DA0F0) how fast it pulls, a frame: PullRate, or, up against something, CollidingPullRateFactor of it (0 %, the XSD's; the data sets none)
	Real getPullSpeed() const { return m_arrived ? 0.0f : getRA3GrapplingHookUpdateModuleData()->m_pullRate / LOGICFRAMES_PER_SECONDS_REAL; }

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_COLLIDE; }
	virtual CollideModuleInterface *getCollide() override { return this; }
	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;		///< (7CD250)
	virtual Bool wouldLikeToCollideWith(const Object *) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

private:
	Bool allowed() const;
	void release(Object *victim);
	UpdateSleepTime pull(Object *victim);								///< (7D5BD0) a frame of it, till it is at something
	Bool pullIn(Object *victim, const Coord3D &to);						///< (7CD500)
	Bool pullItself(Object *victim, const Coord3D &to);					///< (7CD620)
	void shakeVictim(Object *victim);									///< (73CA90)

	ObjectID m_victim;
	Bool m_arrived;             ///< pulled in: the crush fired / front-hull contact active
	ObjectID m_at = INVALID_ID; ///< (+52) what it is at: the one hooked, or a building in its way
	UnsignedInt m_nextGrind;
	UnsignedInt m_nextVisualBounce = 0; ///< 0-CRC client visual bounce timer (not in crc/xfer)
};
