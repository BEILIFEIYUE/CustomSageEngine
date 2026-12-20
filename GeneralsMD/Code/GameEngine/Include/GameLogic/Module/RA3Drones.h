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
// RA3Drones.h -- OpenCNC (Red Alert 3, R6.6): drones, the objects that live on what made them.
//
// RA3DieOnProducerDeath (Red Alert 3's DieOnProducerDeathUpdate: the Aircraft carrier's drones): the object dies when
// what made it (its producer: the carrier, whose weapon's OCL made it) is gone or dead, or, with DieOnProducerDisabled,
// disabled. An object that nothing made (put down by a script) lives on.
//
//   Behavior = RA3DieOnProducerDeath ModuleTag_RA3DieOnProducerDeath
//     DieOnProducerDisabled = Yes
//   End
//
// RA3SlavedUpdate (Red Alert 3's SlavedUpdate, R6.6 (3): the drone a Hammer tank gets from leeching an Aircraft
// carrier, the factories' repair drones): the object serves a master, the one that made it (an engine SpawnBehavior
// tells it, or else its producer: an ObjectCreationUpgrade's). With AttackRange, it attacks what its master attacks
// when that is within AttackRange of the master; it keeps within LeashRange (else GuardMaxRange) of its master, and,
// with nothing to do, within GuardWanderRange of it; DieOnMastersDeath: it dies with its master. While attached
// (RA3AttachUpdate: a repair drone on a vehicle) its attach module leads it.
//
//   Behavior = RA3SlavedUpdate ModuleTag_RA3Slaved
//     LeashRange = 300
//     GuardMaxRange = 300
//     GuardWanderRange = 50
//     AttackRange = 300
//     DieOnMastersDeath = Yes
//   End
//
// RA3SlaveWatcher (Red Alert 3's SlaveWatcherBehavior: the Hammer tank's): when a slave of its object dies, the object
// loses RemoveUpgrade (and so can get it, and the slave it gives, again).
//
//   Behavior = RA3SlaveWatcher ModuleTag_RA3SlaveWatcher
//     RemoveUpgrade = RA3_Leech_AircraftCarrier_Upgrade
//   End
//
// RA3PassiveAreaEffect (Red Alert 3's PassiveAreaEffectBehavior, R6.6 (3): the repair drones' welding, the Allied
// engineer's medical tent): while the object has all of RequiredStatus and none of ForbiddenStatus, it heals
// HealingPointsPerSecond plus HealingPercentPerSecond of their full health a second the objects within EffectRadius
// that Filter takes (AffectWoundedOnly: the damaged ones; at most MaxBeneficiaries, the nearest) and, with
// AffectAttached, the one it is attached to (RA3AttachUpdate); HealFX on them now and then.
// (R6.9 (4)) EffectRadius below 0: the whole map (the tech buildings: the hospital heals its owner's and his allies'
// infantry everywhere, 2% a second), every half second and only while a player has it (not the neutral one); with
// AffectContained also the ones inside what ContainerFilter takes (infantry in an IFV or a garrison). NonStackable: an
// object is healed by one of them at a time (two hospitals heal as much as one). (R6.10 (2)) Not the ones hurt in the
// last 3 s (under attack), unless AffectUnderAttack (the tech buildings).
//
//   Behavior = RA3PassiveAreaEffect ModuleTag_RA3PassiveAreaEffect
//     EffectRadius = 0
//     HealingPointsPerSecond = 20
//     HealingPercentPerSecond = 0%
//     AffectAttached = Yes
//     Filter = ANY ALLIES +VEHICLE +AIRCRAFT +HUGE_VEHICLE
//     HealFX = RA3FX_FX_Repair
//     NonStackable = No
//     AffectContained = No
//     AffectUnderAttack = No
//     ContainerFilter = ANY ALLIES +VEHICLE +STRUCTURE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class FXList;

//-------------------------------------------------------------------------------------------------
class RA3DieOnProducerDeathModuleData : public UpdateModuleData
{
public:
	Bool m_dieOnProducerDisabled = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DieOnProducerDeath : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DieOnProducerDeath, "RA3DieOnProducerDeath" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DieOnProducerDeath, RA3DieOnProducerDeathModuleData )

public:
	RA3DieOnProducerDeath( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
};

//-------------------------------------------------------------------------------------------------
class RA3SlavedUpdateModuleData : public UpdateModuleData
{
public:
	Real m_leashRange = 0.0f;
	Real m_guardMaxRange = 0.0f;
	Real m_guardWanderRange = 0.0f;
	Real m_attackRange = 0.0f;
	Bool m_dieOnMastersDeath = FALSE;
	Bool m_spawnedSlave = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SlavedUpdate : public UpdateModule, public SlavedUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SlavedUpdate, "RA3SlavedUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SlavedUpdate, RA3SlavedUpdateModuleData )

public:
	RA3SlavedUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's slaved module, if it has one
	static RA3SlavedUpdate *of(const Object *obj);

	virtual SlavedUpdateInterface* getSlavedUpdateInterface() override { return this; }
	virtual ObjectID getSlaverID() const override { return m_master; }
	virtual void onEnslave( const Object *slaver ) override;
	virtual void onSlaverDie( const DamageInfo *info ) override {}
	virtual void onSlaverDamage( const DamageInfo *info ) override {}
	virtual Bool isSelfTasking() const override { return FALSE; }

	virtual UpdateSleepTime update() override;

private:
	ObjectID m_master;
	Bool m_registered;	///< told its master's RA3SlaveWatcher
};

//-------------------------------------------------------------------------------------------------
class RA3SlaveWatcherModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_removeUpgrades;
	Bool m_letSlaveLive = TRUE;
	Bool m_forceSameTeam = FALSE;
	Bool m_watchingSpawnedSlave = FALSE;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	Bool m_ra3LetSlaveLive = TRUE;		///< (Route 1 R1-1 SLAVE_WATCHER_RA3: 0x7A29D0 +17) RA3 1.12 LetSlaveLive (Hammer Tank false)
	Bool m_ra3ShareUpgrades = FALSE;	///< (Route 1 R1-1 SLAVE_WATCHER_RA3: 0x77C980/0x77CA90 +16) RA3 1.12 ShareUpgrades
	std::vector<AsciiString> m_ra3GrantUpgrades; ///< (Route 1 R1-1 SLAVE_WATCHER_RA3: 0x77C980 +8) RA3 1.12 GrantUpgrade

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SlaveWatcher : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SlaveWatcher, "RA3SlaveWatcher" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SlaveWatcher, RA3SlaveWatcherModuleData )

public:
	RA3SlaveWatcher( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's slave watcher, if it has one
	static RA3SlaveWatcher *of(const Object *obj);

	/// a slave of its object (its RA3SlavedUpdate tells it)
	void addSlave(ObjectID slave);
	const std::vector<ObjectID> &slaves() const { return m_slaves; }
	Bool isWatchingSpawnedSlave() const { return getRA3SlaveWatcherModuleData()->m_watchingSpawnedSlave; }

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete( void ) override;

private:
	std::vector<ObjectID> m_slaves;
};

//-------------------------------------------------------------------------------------------------
class RA3PassiveAreaEffectModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	Real m_pointsPerSecond = 0.0f;
	Real m_percentPerSecond = 0.0f;
	Real m_ra3PercentRaw = -1.0f;	///< OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) RA3HealingPercentRaw, below 0 none
	UnsignedInt m_maxBeneficiaries = 0;
	Bool m_affectAttached = FALSE;
	Bool m_woundedOnly = FALSE;
	Bool m_nonStackable = FALSE;      ///< (R6.9 (4))
	Bool m_affectContained = FALSE;   ///< (R6.9 (4))
	Bool m_affectUnderAttack = FALSE; ///< (R6.10 (2)) else not the ones hurt in the last 3 s
	WeaponObjectFilter m_filter;
	WeaponObjectFilter m_containerFilter;   ///< (R6.9 (4))
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	const FXList *m_healFX = nullptr;
	DisabledMaskType m_disabledTypesToProcess;	///< (the engineer's tent: HELD, it is held while the tent is up)
	UnsignedInt m_surveyDelayFrames = 20;	///< (rules 4, M-36) SurveyDelayFrames: how often a local one heals (GGC_RA3_PASSIVE_PULSE_OLD)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3PassiveAreaEffect : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PassiveAreaEffect, "RA3PassiveAreaEffect" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PassiveAreaEffect, RA3PassiveAreaEffectModuleData )

public:
	RA3PassiveAreaEffect( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return getRA3PassiveAreaEffectModuleData()->m_disabledTypesToProcess; }
	virtual UpdateSleepTime update() override;
};
