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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: SpawnBehavior.h //////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, January 2002
//				 Colin Day, October 2002
// Desc:	 Behavior will create and monitor a group of spawned units and replace as needed
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#define SPAWN_UPDATE_RATE ((Int)(LOGICFRAMES_PER_SECOND/2)) ///< This is a low priority module that only needs to be called every this many frames

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/INI.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/DamageModule.h"

//-------------------------------------------------------------------------------------------------
class ThingTemplate;
enum CanAttackResult CPP_11(: Int);

//-------------------------------------------------------------------------------------------------
class SpawnBehaviorModuleData : public BehaviorModuleData
{
public:
	Int m_spawnNumberData;								///< How many spawn I maintain
	Int m_spawnStartNumberData;				  	///< How many spawn I start with
	Int m_spawnReplaceDelayData;					///< After this many frames, I can replace one
	Int m_initialBurst;						        ///< How many should I make immediately, ignoring the delay?
	Bool m_isOneShotData;									///< Do I just spawn once and go dormant?
	Bool m_canReclaimOrphans;							///< Can I reclaim orphans for purposes of spawning
	Bool m_aggregateHealth;								///< should I calc an offset for the healthbox, averaging all my spawn
	Bool m_exitByBudding;									///< do I create each new spawn atop an existing one?
	Bool m_spawnedRequireSpawner;					///< Spawned objects can only exist while the spawner (us) is alive and present
	Bool m_ra3SpawnInsideBuilding;				///< OpenCNC (rules 4, SM-14 E3): Red Alert 3's SpawnInsideBuilding: made at the building's origin
	Bool m_ra3SpawnOnUnpack;					///< OpenCNC (rules 4, MR-12): Red Alert 3's SpawnOnUnpack: woken as its building is up (ra3WakeOnUnpack)
	Bool m_ra3KillOnDisabled;					///< OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL): Red Alert 3's KillSpawnsOnDisabled (+86): its slaves killed while it is EMPed / underpowered
	Bool m_ra3KillOnCaptured;					///< OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL): Red Alert 3's KillSpawnsOnCaptured (+88): its slaves killed when another player takes it
	Bool m_ra3KillWhenInvalid;					///< OpenCNC (Uprising RU1-24): KillSpawnsWhenObjectInvalid: kills active slaves when ObjectStatusValidation fails
	std::vector<AsciiString> m_ra3RequiredStatus;
	std::vector<AsciiString> m_ra3ForbiddenStatus;
	Bool m_ra3SetPurchasePrice;					///< OpenCNC (rules 4, Phase 1B-1 PURCHASE_PRICE: 0x77CC40 +90, E1 + E2)
	UnsignedInt m_ra3FadeInFrames;				///< OpenCNC (rules 4, Phase 1B-1 SPAWN_PRODUCE_FADE: 0x77CC40 +56, E1 + E2)
	Bool m_slavesHaveFreeWill;						///< Slaves with free will don't attack when parent attacks.
	DamageTypeFlags m_damageTypesToPropagateToSlaves;
	std::vector<AsciiString> m_spawnTemplateNameData;
	DieMuxData m_dieMuxData;

	SpawnBehaviorModuleData()
	{
		m_spawnNumberData = 0;
		m_spawnReplaceDelayData = 0;
		m_spawnStartNumberData = 0;
		m_initialBurst = 0;
		m_isOneShotData = FALSE;
		m_canReclaimOrphans = FALSE;
		m_aggregateHealth = FALSE;
		m_exitByBudding = FALSE;
		m_spawnTemplateNameData.clear();
		m_spawnedRequireSpawner = FALSE;
		m_ra3SpawnInsideBuilding = FALSE;
		m_ra3SpawnOnUnpack = FALSE;
		m_ra3KillOnDisabled = FALSE;
		m_ra3KillOnCaptured = FALSE;
		m_ra3KillWhenInvalid = FALSE;
		m_ra3SetPurchasePrice = FALSE;
		m_ra3FadeInFrames = 0;
		m_slavesHaveFreeWill = FALSE;
	}

	static void buildFieldParse(MultiIniFieldParse& p)
	{
    BehaviorModuleData::buildFieldParse(p);
		static const FieldParse dataFieldParse[] =
		{
			{ "SpawnNumber",							INI::parseInt,										nullptr, offsetof( SpawnBehaviorModuleData, m_spawnNumberData ) },
			{ "SpawnReplaceDelay",				INI::parseDurationUnsignedInt,		nullptr, offsetof( SpawnBehaviorModuleData, m_spawnReplaceDelayData ) },
			{ "OneShot",									INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_isOneShotData ) },
			{ "CanReclaimOrphans",				INI::parseBool,										nullptr,	offsetof( SpawnBehaviorModuleData, m_canReclaimOrphans ) },
			{ "AggregateHealth",  				INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_aggregateHealth ) },
			{ "ExitByBudding",    				INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_exitByBudding ) },
			{ "SpawnTemplateName",				INI::parseAsciiStringVectorAppend,nullptr, offsetof( SpawnBehaviorModuleData, m_spawnTemplateNameData ) },
			{ "SpawnedRequireSpawner",		INI::parseBool,										nullptr,	offsetof( SpawnBehaviorModuleData, m_spawnedRequireSpawner ) },
			{ "PropagateDamageTypesToSlavesWhenExisting",   INI::parseDamageTypeFlags, nullptr, offsetof( SpawnBehaviorModuleData, m_damageTypesToPropagateToSlaves ) },
			{ "InitialBurst",				      INI::parseInt,						        nullptr, offsetof( SpawnBehaviorModuleData, m_initialBurst ) },
			{ "RA3SpawnInsideBuilding",		INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_ra3SpawnInsideBuilding ) },
			{ "RA3SpawnOnUnpack",			INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_ra3SpawnOnUnpack ) },
			{ "RA3KillOnDisabled",			INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_ra3KillOnDisabled ) },
			{ "RA3KillOnCaptured",			INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_ra3KillOnCaptured ) },
			{ "RA3KillWhenInvalid",			INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_ra3KillWhenInvalid ) },
			{ "RA3RequiredStatus",			INI::parseAsciiStringVectorAppend,nullptr, offsetof( SpawnBehaviorModuleData, m_ra3RequiredStatus ) },
			{ "RA3ForbiddenStatus",			INI::parseAsciiStringVectorAppend,nullptr, offsetof( SpawnBehaviorModuleData, m_ra3ForbiddenStatus ) },
			{ "RA3SetPurchasePrice",		INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_ra3SetPurchasePrice ) },
			{ "RA3FadeInTime",				INI::parseDurationUnsignedInt,		nullptr, offsetof( SpawnBehaviorModuleData, m_ra3FadeInFrames ) },
			{ "SlavesHaveFreeWill",				INI::parseBool,										nullptr, offsetof( SpawnBehaviorModuleData, m_slavesHaveFreeWill ) },
			{ nullptr, nullptr, nullptr, 0 }

		};
    p.add(dataFieldParse);
		p.add(DieMuxData::getFieldParse(), offsetof( SpawnBehaviorModuleData, m_dieMuxData ));
	}
};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class SpawnBehaviorInterface
{

public:

	virtual Bool maySpawnSelfTaskAI( Real maxSelfTaskersRatio ) = 0;
	virtual void onSpawnDeath( ObjectID deadSpawn, DamageInfo *damageInfo ) = 0;
	virtual Object* getClosestSlave( const Coord3D *pos ) = 0;
	virtual void orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource ) = 0;
	virtual void orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) = 0;
	virtual CanAttackResult getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource ) = 0;
	virtual CanAttackResult getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource ) = 0;
	virtual Bool canAnySlavesAttack() = 0;
	virtual void orderSlavesToGoIdle( CommandSourceType cmdSource ) = 0;
	virtual void orderSlavesDisabledUntil( DisabledType type, UnsignedInt frame ) = 0;
	virtual void orderSlavesToClearDisabled( DisabledType type ) = 0;
	virtual void giveSlavesStealthUpgrade( Bool grantStealth ) = 0;
	virtual Bool areAllSlavesStealthed() const = 0;
	virtual void revealSlaves() = 0;
	virtual Bool doSlavesHaveFreedom() const = 0;
	virtual Int getSlaveCount() const = 0;
};

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SpawnBehavior : public UpdateModule,
											public SpawnBehaviorInterface,
											public DieModuleInterface,
											public DamageModuleInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SpawnBehavior, "SpawnBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SpawnBehavior, SpawnBehaviorModuleData )

public:

	SpawnBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	// module methods
	static Int getInterfaceMask() { return (MODULEINTERFACE_UPDATE) | (MODULEINTERFACE_DIE) | (MODULEINTERFACE_DAMAGE); }
	virtual void onDelete() override;
	virtual UpdateModuleInterface *getUpdate() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual DamageModuleInterface *getDamage() override { return this; }
	virtual SpawnBehaviorInterface* getSpawnBehaviorInterface() override { return this; }

	// update methods
	virtual UpdateSleepTime update() override;
	/// OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL: R48B-3 2; its update interface's mask 71D390 = 0x44, E2) run while its object is
	/// EMPed or underpowered (only those), under no other disabled type; GGC_RA3_SPAWN_KILL_OLD=1 or not rules 4: none (as before)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	// die methods
	virtual void onDie( const DamageInfo *damageInfo ) override;
	/// OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL: R48B-3 3; 7A3060, the module's slot 10, E1) another player has it: with
	/// KillSpawnsOnCaptured each living slave killed and its spawning on (the new player's come as they are due). STAND-IN: the caller
	/// of the slot (vt+0x28) E0: ours is Object::onCapture's module loop, and only when the player changes
	/// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-04 = r50_result_B R50B-1, E2: 779710 Object::onCapture calls each module's
	/// slot 10 (vt+0x28), its one caller setTeam 78DBB0; t50a c+-4 = R50TC-7, E3: 7AEDB0 -> 779710 -> 7A3060 kills the slaves in the
	/// list's order in the capture's frame) the caller the original's: no longer a STAND-IN (the comment only)
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	// damage methods
	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo *damageInfo ) override { }
	virtual void onBodyDamageStateChange( const DamageInfo* damageInfo,
																				BodyDamageType oldState,
																				BodyDamageType newState) override { }

	// SpawnBehaviorInterface methods
	virtual Bool maySpawnSelfTaskAI( Real maxSelfTaskersRatio ) override;
	virtual void onSpawnDeath( ObjectID deadSpawn, DamageInfo *damageInfo ) override;	///< Something we spawned and set up to tell us it died just died.
	virtual Object* getClosestSlave( const Coord3D *pos ) override;
	virtual void orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual CanAttackResult getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource ) override;
	virtual CanAttackResult getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual Bool canAnySlavesAttack() override;
	virtual void orderSlavesToGoIdle( CommandSourceType cmdSource ) override;
	virtual void orderSlavesDisabledUntil( DisabledType type, UnsignedInt frame ) override;
	virtual void orderSlavesToClearDisabled( DisabledType type ) override;
	virtual void giveSlavesStealthUpgrade( Bool grantStealth ) override;
	virtual Bool areAllSlavesStealthed() const override;
	virtual void revealSlaves() override;
	virtual Bool doSlavesHaveFreedom() const override { return getSpawnBehaviorModuleData()->m_slavesHaveFreeWill; }
	/// OpenCNC (rules 4, MR-12; IDA round 38 R38-03 (b): 6FB280 -> 6E5470, the build interface's third slot, sets a SpawnOnUnpack
	/// spawner's wake to now + InitialDelay (0 for the refineries); 7B1AC0's first run checks at once, R37C (e), E1) a
	/// SpawnOnUnpack spawner checks at once, not at the next of its 7-frame polls. MR-12b (the coordinator 11-23; R38A: 775270
	/// -> 6FB280 -> 6E5470 -> 7B1AC0 in the same frame, E1 + E3): the check is run here, as update()'s poll (its next poll 7
	/// frames on), not left to its next update (m2d1 / m2d2: 985 +301 / +300, as the modules' order in the frame fell); before
	/// its first update (the times not set up): only woken
	void ra3WakeOnUnpack( UnsignedInt now )
	{
		if ( !getSpawnBehaviorModuleData()->m_ra3SpawnOnUnpack )
			return;
		m_framesToWait = 0;
		if ( !m_initialBurstTimesInited )
			return;
		m_framesToWait = SPAWN_UPDATE_RATE;
		if ( !shouldTryToSpawn() )
			return;
		for ( intListIterator it = m_replacementTimes.begin(); it != m_replacementTimes.end(); )
		{
			if ( now > (UnsignedInt)*it && createSpawn() )
				it = m_replacementTimes.erase( it );
			else
				++it;
		}
		if ( getSpawnBehaviorModuleData()->m_isOneShotData && m_oneShotCountdown <= 0 )
			stopSpawning();
	}
	/// OpenCNC (rules 4, E207 12-08, 9-6 LOADED_FROM_MAP: R48C-20; 6E53B0, the build interface's second slot, which 727270 runs for
	/// each module as the object is made: SpawnOnUnpack and status 134 -> woken at now + trunc(15 x InitialDelay), E1) an object with
	/// LOADED_FROM_MAP on (GameLogic's ra3LoadedFromMap, which alone calls it, under its gate): its SpawnOnUnpack spawners woken now
	/// (ra3WakeOnUnpack). STAND-IN: InitialDelay not imported (no SpawnBehavior of the data gives one: 0, E2). Made before their first
	/// update: woken as that update has it already (no change)
	static void ra3WakeLoadedFromMap( Object *obj, UnsignedInt now );
	/// OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL) a Red Alert 3 game of rules 4 and GGC_RA3_SPAWN_KILL_OLD not 1
	static Bool ra3KillOn();
	/// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 1; 6DDDA0 -> the spawn interface's vt+0x34, E1) the slaves of the object's
	/// first SpawnBehavior, a copy in its list's order; none: empty (RA3AssignSlavesPower)
	static void ra3SlavesOf( const Object *obj, std::vector<ObjectID> &out );
	virtual Int getSlaveCount() const override { return m_spawnCount; }

	// **********************************************************************************************
	// our own methods
	void stopSpawning();	///< Whoever owns this module may want to turn it off
	void startSpawning();	///< Whoever owns this module may want to turn it on

	void computeAggregateStates();
//	void notifySelfTasking( Bool isSelfTasking );

private:

	Bool shouldTryToSpawn(); ///< For my own use, should I even think of spawning
	Bool createSpawn();										///< Actual work of creating a guy
	void ra3KillSlaves( const char *why );	///< OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL: 7A2F90, E1) each living slave killed (NORMAL), in its list's order

	const ThingTemplate* m_spawnTemplate;	///< What it is I spawn
	Int m_oneShotCountdown;						///< and if so, this is what "once" entails
	Int m_framesToWait;
	Int m_firstBatchCount;   ///<how many to start off with on the first Update();

	/// @todo Make sure the allocator for std::list<> is a good one.  Otherwise override it.
	typedef std::list<Int> intList;
	typedef std::list<Int>::iterator intListIterator;
	typedef std::list<Int>::reverse_iterator intListReverseIterator;
	typedef std::list<ObjectID> objectIDList;
	typedef std::list<ObjectID>::iterator objectIDListIterator;
	typedef std::list<ObjectID>::reverse_iterator objectIDListReverseIterator;

	intList m_replacementTimes;			///< A list of frame times that I need to create new spawns
	objectIDList m_spawnIDs;				///< My darling little spawns.  I need to keep track of them explicitly for the Slave type stuff
	Bool m_active;									///< Am I currently turned on


	Object *reclaimOrphanSpawn();		///< find existing orphaned spawn object if present

	Bool m_aggregateHealth;			///< should I calc an offset for the healthbox, averaging all my spawn
	Bool m_initialBurstTimesInited;
	Int m_spawnCount;						///< so I can track for zero = kill; (aggregate)
	UnsignedInt m_selfTaskingSpawnCount;		///< How many of my spawn have I authorized to do their own thing?

	UnsignedInt m_initialBurstCountdown;

	std::vector<AsciiString>::const_iterator m_templateNameIterator;

};
