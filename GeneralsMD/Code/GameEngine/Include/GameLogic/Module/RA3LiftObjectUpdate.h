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
// RA3LiftObjectUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's LiftObjectUpdate (Yuriko's psychic crush). Her
// weapon's LiftObject effect (ActivateLiftObjectNugget) takes hold of its target for Lifetime, renewed by every shot:
// held (it cannot move nor fire) and raised at LiftVelocity (a Red Alert 3 frame's, half of it each of ours), for at
// most MaxTimeLifted; when she lets go it comes down as fast, unhurt (her SoftLandingWeapon's modifier: landing safely).
// Ours goes no higher than 25 over the ground (Red Alert 3: MaxElevationFromGround, 200): above its locomotor's
// AirborneTargetingHeight (30) it would be an air target, which her weapon does not take. One at a time.
// (P2, the ballistic flight: claude/P2 ballistic motion spec sec. 2) LiftVelocity each logic frame, up to MaxElevationFromGround; each
// hold adds TimeIncrement to how long it is held (MaxTimeLifted at most: the original's counter); let go, it is thrown
// with no velocity (PhysicsBehavior::ra3LaunchWithVelocity: straight down, turning to a random heading). Lifting one in
// flight takes it out of its flight. CSE_RA3_BALLISTIC_OLD=1 (or CSE_RA3_LIFT_OLD=1): as before
//
//   Behavior = RA3LiftObjectUpdate ModuleTag_RA3Lift
//     LiftVelocity = 4
//     MaxElevation = 200
//     MaxTimeLifted = 8000
//     TimeIncrement = 500
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3LiftObjectUpdateModuleData : public UpdateModuleData
{
public:
	struct ModelStateEntry
	{
		ModelConditionFlagType m_condition = MODELCONDITION_INVALID;
		WeaponObjectFilter m_filter;
	};
	Int m_linkId = 0;                   ///< CustomSageEngine (RAU 0x006E9D70, +8 LiftObjectLinkID)
	Real m_liftVelocity = 4.0f;         ///< per Red Alert 3 frame
	Real m_maxElevation = 200.0f;
	UnsignedInt m_maxTimeLifted = 240;  ///< frames
	Real m_timeIncrement = 0.0f;        ///< (P2) frames (Real) each hold adds
	Bool m_crusherModifiesVelocity = TRUE; ///< CustomSageEngine (RAU +72 CrusherModifiesVelocity)
	Real m_maxStructureShakeVelocity = 0.0f; ///< CustomSageEngine (RAU +28 MaxStructureShakeVelocity)
	const WeaponTemplate *m_airplaneCrashWeapon = nullptr; ///< CustomSageEngine (RAU +32 AirplaneCrashWeapon)
	const WeaponTemplate *m_softLandingWeapon = nullptr;   ///< CustomSageEngine (RAU +36 SoftLandingWeapon)
	Real m_shakeIntensity = 0.0f;       ///< CustomSageEngine (RAU +48 ShakeIntensity)
	Real m_shakeRadius = -1.0f;         ///< CustomSageEngine (RAU +52 ShakeRadius)
	Real m_rotationSpeed = 1.0f;        ///< (Uprising +40 RotationSpeed) the most its draws for the turning come to
	std::vector<ModelStateEntry> m_modelStates; ///< CustomSageEngine (RAU +64 ModelStateObjectFilters)

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseModelStateFilter(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3LiftObjectUpdate : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LiftObjectUpdate, "RA3LiftObjectUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LiftObjectUpdate, RA3LiftObjectUpdateModuleData )

public:
	RA3LiftObjectUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's lift module, if it has one
	static RA3LiftObjectUpdate *of(const Object *obj);
	/// the object's lift module matching LiftObjectLinkID (or first lift module if none matches)
	static RA3LiftObjectUpdate *ofLink(const Object *obj, Int linkId);

	/// takes hold of it (or keeps holding it) for that many frames more (the LiftObject effect)
	void lift(Object *victim, UnsignedInt lifetime);
	/// adds a victim from AddObjectsToLiftUpdateSpecialPower (multi-target list, held up to MaxTimeLifted)
	void addAreaLifted(Object *victim);
	/// (Uprising 0x7EF430) one of addAreaLifted's no longer held; drop: it falls. FALSE: not held
	Bool takeLifted(ObjectID id, Bool drop);
	ObjectID getLifted() const { return m_victim; }
	Int getLinkId() const { return getRA3LiftObjectUpdateModuleData()->m_linkId; }
	/// CustomSageEngine (Empire Playtest-2 E4, IDA 0x007D6100 / JapanCommandoTech1.xml:577-591 AirborneKiller): TRUE while obj is an airborne
	/// target currently being pulled down into the ground by RA3LiftObjectUpdate (freezes AI & locomotor lift until crash detonation).
	static Bool isCrashingAirborne(const Object *obj);

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;
	virtual DieModuleInterface *getDie() override { return this; }
	/// (7DDB40, by 79ECB0) its holder dies: all are let go
	virtual void onDie(const DamageInfo *damageInfo) override;
	/// (7DDB50, by 6DD630) its holder is disabled, whatever by: all are let go
	virtual void onDisabledEdge(Bool nowDisabled) override;

private:
	/// (the 44 bytes 7CD840 makes) one it holds
	struct Held
	{
		ObjectID id = INVALID_ID;
		UnsignedInt left = 0;		///< the frames it is held on
		Real turn[3] = { 0, 0, 0 };	///< how much it turns about each axis of the world a frame, at the top
		Coord3D at = { 0, 0, 0 };	///< where it was taken
		Bool thrown = FALSE;		///< in the air when it was taken: thrown down at once
		Bool stays = FALSE;			///< (Uprising) it is shaken where it stands
	};
	static Bool holdsMany();
	void hold(Object *victim);
	void throwDown(Object *victim);
	Bool raise(Held &held, Object *victim);
	Bool shake(Held &held, Object *victim);
	void letDown(Held &held, Object *victim);
	void showEntry(Int entry);
	Bool takeHeld(ObjectID id, Bool drop);
	Int m_shown = -1;			///< (Uprising +64) the entry of ModelStateObjectFilters its holder shows
	void letAllDown();
	void stepHeld();

	struct AreaLiftedEntry
	{
		ObjectID id = INVALID_ID;
		UnsignedInt untilFrame = 0;
	};
	void letGo(Object *victim);
	void applyModelStateForVictim(const Object *victim, Bool on);

	ObjectID m_victim;
	UnsignedInt m_until;        ///< it holds it till then
	UnsignedInt m_started;      ///< since then (MaxTimeLifted)
	ObjectID m_lowering;        ///< the one it let go, coming down
	Real m_fallSpeed;           ///< (2026-10-30) how fast that one falls (per logic frame)
	Real m_holdLeft;            ///< (P2) the frames it is held still (TimeIncrement a hold)
	UnsignedInt m_holds;        ///< (P2) the holds since it took it (the log)
	Bool m_victimIsAirborneCrash = FALSE; ///< (E4) latched when lift() grabs a true airborne unit (stays TRUE even below z=30)
	std::vector<Held> m_held;	///< (+44) in the order they were taken
	std::vector<AreaLiftedEntry> m_areaVictims; ///< (Uprising 0x007D5FC0) multi-target Psychic Slam list
};
