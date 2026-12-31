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

#include "Common/INI.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/SpawnBehavior.h"

//-------------------------------------------------------------------------------------------------
// RA3SpawnBehavior -- standalone 1:1 module for SpawnBehavior.xsd (IDA 0x0077CC40 / 0x007B1AC0)
//-------------------------------------------------------------------------------------------------
class RA3SpawnBehaviorModuleData : public BehaviorModuleData
{
public:
	Int m_spawnNumberData;
	Int m_spawnStartNumberData;
	Int m_spawnReplaceDelayData;
	Int m_initialBurst;
	Bool m_isOneShotData;
	Bool m_canReclaimOrphans;
	Bool m_aggregateHealth;
	Bool m_exitByBudding;
	Bool m_spawnedRequireSpawner;
	Bool m_spawnInsideBuilding;
	Bool m_spawnOnUnpack;
	Bool m_killOnDisabled;
	Bool m_killOnCaptured;
	Bool m_killWhenInvalid;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	Bool m_setPurchasePrice;
	UnsignedInt m_fadeInFrames;
	Bool m_slavesHaveFreeWill;
	Bool m_combineOnCreate;
	Bool m_passExperienceToSpawned;
	DamageTypeFlags m_damageTypesToPropagateToSlaves;
	std::vector<AsciiString> m_spawnTemplateNameData;
	RA3DieMuxData m_dieMuxData;

	RA3SpawnBehaviorModuleData()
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
		m_spawnInsideBuilding = FALSE;
		m_spawnOnUnpack = FALSE;
		m_killOnDisabled = FALSE;
		m_killOnCaptured = FALSE;
		m_killWhenInvalid = FALSE;
		m_setPurchasePrice = FALSE;
		m_fadeInFrames = 0;
		m_slavesHaveFreeWill = FALSE;
		m_combineOnCreate = FALSE;
		m_passExperienceToSpawned = FALSE;
	}

	static void buildFieldParse( MultiIniFieldParse &p )
	{
		BehaviorModuleData::buildFieldParse( p );
		static const FieldParse dataFieldParse[] =
		{
			{ "SpawnNumber",                             INI::parseInt,                     nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnNumberData ) },
			{ "SpawnReplaceDelay",                       INI::parseDurationUnsignedInt,     nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnReplaceDelayData ) },
			{ "OneShot",                                 INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_isOneShotData ) },
			{ "CanReclaimOrphans",                       INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_canReclaimOrphans ) },
			{ "AggregateHealth",                         INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_aggregateHealth ) },
			{ "ExitByBudding",                           INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_exitByBudding ) },
			{ "SpawnTemplateName",                       INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnTemplateNameData ) },
			{ "SpawnedRequireSpawner",                   INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnedRequireSpawner ) },
			{ "PropagateDamageTypesToSlavesWhenExisting",INI::parseDamageTypeFlags,         nullptr, offsetof( RA3SpawnBehaviorModuleData, m_damageTypesToPropagateToSlaves ) },
			{ "InitialBurst",                            INI::parseInt,                     nullptr, offsetof( RA3SpawnBehaviorModuleData, m_initialBurst ) },
			{ "SpawnInsideBuilding",                     INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnInsideBuilding ) },
			{ "RA3SpawnInsideBuilding",                  INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnInsideBuilding ) },
			{ "SpawnOnUnpack",                           INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnOnUnpack ) },
			{ "RA3SpawnOnUnpack",                        INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_spawnOnUnpack ) },
			{ "KillSpawnsOnDisabled",                    INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_killOnDisabled ) },
			{ "RA3KillOnDisabled",                       INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_killOnDisabled ) },
			{ "KillSpawnsOnCaptured",                    INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_killOnCaptured ) },
			{ "RA3KillOnCaptured",                       INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_killOnCaptured ) },
			{ "KillSpawnsWhenObjectInvalid",             INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_killWhenInvalid ) },
			{ "RA3KillWhenInvalid",                      INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_killWhenInvalid ) },
			{ "RequiredStatus",                          INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3SpawnBehaviorModuleData, m_requiredStatus ) },
			{ "RA3RequiredStatus",                       INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3SpawnBehaviorModuleData, m_requiredStatus ) },
			{ "ForbiddenStatus",                         INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3SpawnBehaviorModuleData, m_forbiddenStatus ) },
			{ "RA3ForbiddenStatus",                      INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3SpawnBehaviorModuleData, m_forbiddenStatus ) },
			{ "SetPurchasePrice",                        INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_setPurchasePrice ) },
			{ "RA3SetPurchasePrice",                     INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_setPurchasePrice ) },
			{ "FadeInTime",                              INI::parseDurationUnsignedInt,     nullptr, offsetof( RA3SpawnBehaviorModuleData, m_fadeInFrames ) },
			{ "RA3FadeInTime",                           INI::parseDurationUnsignedInt,     nullptr, offsetof( RA3SpawnBehaviorModuleData, m_fadeInFrames ) },
			{ "SlavesHaveFreeWill",                      INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_slavesHaveFreeWill ) },
			{ "CombineOnCreate",                         INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_combineOnCreate ) },
			{ "PassExperienceToSpawned",                 INI::parseBool,                    nullptr, offsetof( RA3SpawnBehaviorModuleData, m_passExperienceToSpawned ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add( dataFieldParse );
		p.add( RA3DieMuxData::getFieldParse(), offsetof( RA3SpawnBehaviorModuleData, m_dieMuxData ) );
	}
};

//-------------------------------------------------------------------------------------------------
class RA3SpawnBehavior : public UpdateModule,
                         public SpawnBehaviorInterface,
                         public DieModuleInterface,
                         public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpawnBehavior, "RA3SpawnBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpawnBehavior, RA3SpawnBehaviorModuleData )

public:
	RA3SpawnBehavior( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return (MODULEINTERFACE_UPDATE) | (MODULEINTERFACE_DIE) | (MODULEINTERFACE_DAMAGE); }
	virtual void onDelete() override;
	virtual UpdateModuleInterface *getUpdate() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual DamageModuleInterface *getDamage() override { return this; }
	virtual SpawnBehaviorInterface *getSpawnBehaviorInterface() override { return this; }

	// UpdateModule
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	// DieModuleInterface
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	// DamageModuleInterface
	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo *damageInfo ) override {}
	virtual void onBodyDamageStateChange( const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState ) override {}

	// SpawnBehaviorInterface
	virtual Bool maySpawnSelfTaskAI( Real maxSelfTaskersRatio ) override;
	virtual void onSpawnDeath( ObjectID deadSpawn, DamageInfo *damageInfo ) override;
	virtual Object *getClosestSlave( const Coord3D *pos ) override;
	virtual void orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual CanAttackResult getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource ) override;
	virtual CanAttackResult getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual Bool canAnySlavesAttack() override;
	virtual void orderSlavesToGoIdle( CommandSourceType cmdSource ) override;
	// (Generals' building whose spawns are its weapons. The original's interface, C37C38, has none of these five, and nothing of ours asks them
	// of a Red Alert 3 or a Command & Conquer 3 object: no SPAWNS_ARE_THE_WEAPONS, no StealthUpdate)
	virtual void orderSlavesDisabledUntil( DisabledType, UnsignedInt ) override {}
	virtual void orderSlavesToClearDisabled( DisabledType ) override {}
	virtual void giveSlavesStealthUpgrade( Bool ) override {}
	virtual Bool areAllSlavesStealthed() const override { return TRUE; }
	virtual void revealSlaves() override {}
	virtual Bool doSlavesHaveFreedom() const override { return getRA3SpawnBehaviorModuleData()->m_slavesHaveFreeWill; }
	virtual Int getSlaveCount() const override { return m_spawnCount; }

	void wakeOnUnpack( UnsignedInt now );
	static void wakeLoadedFromMap( Object *obj, UnsignedInt now );
	static Bool killOn();
	static void slavesOf( const Object *obj, std::vector<ObjectID> &out );

	void stopSpawning();
	void startSpawning();

private:
	Bool shouldTryToSpawn();
	Bool createSpawn();
	void killSlaves( const char *why );
	template <class F> void eachSlave( F f ) const;
	template <class F> CanAttackResult askSlaves( F ask ) const;
	Bool statusAllows() const;
	void planFirstSpawns( UnsignedInt now );

	// RA3SpawnBehaviorOld.inl
	UpdateSleepTime updateOld();
	Bool shouldTryToSpawnOld();
	Bool createSpawnOld();
	Object *reclaimOrphanSpawn();
	void computeAggregateStates();

	const ThingTemplate *m_spawnTemplate;
	Int m_oneShotCountdown;
	Int m_framesToWait;
	Int m_firstBatchCount;

	typedef std::list<Int> intList;
	typedef std::list<Int>::iterator intListIterator;
	typedef std::list<ObjectID> objectIDList;
	typedef std::list<ObjectID>::iterator objectIDListIterator;

	intList m_replacementTimes;
	objectIDList m_spawnIDs;
	Bool m_active;

	Bool m_aggregateHealth;
	Bool m_initialBurstTimesInited;
	Int m_spawnCount;
	UnsignedInt m_selfTaskingSpawnCount;
	UnsignedInt m_initialBurstCountdown;
	std::vector<AsciiString>::const_iterator m_templateNameIterator;
};
