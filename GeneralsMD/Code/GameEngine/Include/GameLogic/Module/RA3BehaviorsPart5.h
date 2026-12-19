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
// RA3BehaviorsPart5.h -- OpenCNC (Red Alert 3 & Uprising Behaviors Audit, Part 5):
// IDA-verified runtime implementations for Uprising 1.0 & Red Alert 3 1.12
// <Behaviors> modules registered in GgcPoolTable.inl:
//   - RA3AddToLiftSpecialPower     (AddObjectsToLiftUpdateSpecialPower, RAU 0x007D9010)
//   - RA3FlingStoredSpecialPower   (FlingStoredObjectsSpecialPower, RAU 0x007F3F60)
//   - RA3LureObjectsUpdate         (LureObjectsUpdate, RAU 0x007FA1C0 / 0x007FA460 / 0x007F9150)
//   - RA3AddToLureSpecialPower     (AddObjectsToLureUpdateSpecialPower, RAU 0x007FA760)
//   - RA3ReactionFXOnDamage        (ReactionFXOnDamage, RAU 0x007AAF80 / 0x007AB070 / 0x006E6630)
//   - RA3GateOpenAndCloseBehavior  (GateOpenAndCloseBehavior, RAU 0x006F3330 / 0x00776920 / 0x007407D0)
//   - RA3DynamicsCollideBehavior   (DamageDynamicsCollide 0x007E8CB0, AudioDynamicsCollide 0x00718060, EnableDynamicsCollide 0x007900A0)
//   - RA3AttributeCrateCollide     (AttributeCrateCollide 0x00731AA0, RandomCrateCollide 0x007E8BC0, CrateCollide 0x007E8B30)
//   - RA3SpawnCrateUpdate          (SpawnCrateUpdate, RAU 0x00784600 / 0x007849C0)
//   - RA3DistributeEnergyBehavior  (DistributeEnergyToAlliesBehavior, RAU 0x007C18C0 / 0x006E39B0)
//   - RA3EnergyDisablingBehavior   (EnergyDisablingBehavior, RAU 0x006F2700)
//   - RA3SelectiveVisibilityBehavior (SelectiveVisibilityBehavior, RAU 0x00730750 / 0x00716E90)
//   - RA3UnitVisionBehavior        (UnitVisionBehavior, RAU 0x007435B0)
//   - RA3AudioLoopUpgrade          (AudioLoopUpgrade, RAU 0x006EB1C0 / 0x006EB2C0)
//   - RA3ActivatePowerOnCreate     (ActivateSpecialPowerOnCreate, RAU 0x007200D0)
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class FXList;
class ObjectCreationList;
class Team;

// =================================================================================================
// 1. RA3AddToLiftSpecialPower (AddObjectsToLiftUpdateSpecialPower, RAU 0x007D9010)
// =================================================================================================
class RA3AddToLiftSpecialPowerModuleData : public SpecialPowerModuleData
{
public:
	Int m_liftLinkId = 0;
	Int m_storeLinkId = 0;
	Real m_radius = 100.0f;
	WeaponObjectFilter m_filter;
	const ObjectCreationList *m_ocl = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AddToLiftSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AddToLiftSpecialPower, "RA3AddToLiftSpecialPower")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AddToLiftSpecialPower, RA3AddToLiftSpecialPowerModuleData)

public:
	RA3AddToLiftSpecialPower(Thing *thing, const ModuleData *moduleData);

	virtual void doSpecialPower(UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions) override;

private:
	void executeAt(const Coord3D &center);
};

// =================================================================================================
// 2. RA3FlingStoredSpecialPower (FlingStoredObjectsSpecialPower, RAU 0x007F3F60)
// =================================================================================================
class RA3FlingStoredSpecialPowerModuleData : public SpecialPowerModuleData
{
public:
	Int m_liftLinkId = 0;
	Int m_storeLinkId = 0;
	Real m_minVelocity = 800.0f;
	Real m_maxVelocity = 800.0f;
	std::vector<std::pair<AsciiString, AsciiString> > m_objectMap;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseObjectMap(INI *ini, void *instance, void *store, const void *userData);
};

class RA3FlingStoredSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3FlingStoredSpecialPower, "RA3FlingStoredSpecialPower")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3FlingStoredSpecialPower, RA3FlingStoredSpecialPowerModuleData)

public:
	RA3FlingStoredSpecialPower(Thing *thing, const ModuleData *moduleData);

	Int getLiftLinkId() const { return getRA3FlingStoredSpecialPowerModuleData()->m_liftLinkId; }
	Int getStoreLinkId() const { return getRA3FlingStoredSpecialPowerModuleData()->m_storeLinkId; }

	virtual void doSpecialPower(UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions) override;

private:
	void flingAllTo(const Coord3D &targetPos);
};

// =================================================================================================
// 3. RA3LureObjectsUpdate (LureObjectsUpdate, RAU 0x007FA1C0 / 0x007FA460 / 0x007F9150)
// =================================================================================================
class RA3LureObjectsUpdateModuleData : public UpdateModuleData
{
public:
	Int m_linkId = 0;
	Real m_guardRadiusMaxSqr = 40000.0f;
	Real m_guardAttackRange = 175.0f;
	UnsignedInt m_updateRate = 4;
	std::vector<AsciiString> m_guardStatus;
	AsciiString m_guardMarkerObject;
	std::vector<Coord3D> m_guardOffsets;
	DisabledMaskType m_disabledTypesToProcess;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseGuardOffset(INI *ini, void *instance, void *store, const void *userData);
};

class RA3LureObjectsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3LureObjectsUpdate, "RA3LureObjectsUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3LureObjectsUpdate, RA3LureObjectsUpdateModuleData)

public:
	RA3LureObjectsUpdate(Thing *thing, const ModuleData *moduleData);

	static RA3LureObjectsUpdate *ofLink(const Object *obj, Int linkId);
	Int getLinkId() const { return getRA3LureObjectsUpdateModuleData()->m_linkId; }

	Bool addLuredVictim(Object *victim);
	void releaseAll();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	struct LuredEntry
	{
		ObjectID victimId = INVALID_ID;
		ObjectID markerId = INVALID_ID;
		Team *origTeam = nullptr;
	};
	void releaseEntry(LuredEntry &e);
	std::vector<LuredEntry> m_lured;
};

// =================================================================================================
// 4. RA3AddToLureSpecialPower (AddObjectsToLureUpdateSpecialPower, RAU 0x007FA760)
// =================================================================================================
class RA3AddToLureSpecialPowerModuleData : public SpecialPowerModuleData
{
public:
	Int m_lureLinkId = 0;
	Real m_radius = 100.0f;
	WeaponObjectFilter m_filter;
	const ObjectCreationList *m_ocl = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AddToLureSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AddToLureSpecialPower, "RA3AddToLureSpecialPower")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AddToLureSpecialPower, RA3AddToLureSpecialPowerModuleData)

public:
	RA3AddToLureSpecialPower(Thing *thing, const ModuleData *moduleData);

	virtual void doSpecialPower(UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions) override;

private:
	void executeAt(const Coord3D &center, Object *explicitTarget);
};

// =================================================================================================
// 5. RA3ReactionFXOnDamage (ReactionFXOnDamage, RAU 0x007AAF80 / 0x007AB070 / 0x006E6630)
// =================================================================================================
class RA3ReactionFXOnDamageModuleData : public DamageModuleData
{
public:
	struct TriggerEntry
	{
		Bool isHealing = FALSE;
		Real percentDamagedThreshold = 0.0f; ///< 0..1 ratio (100% -> 1.0)
		UnsignedInt cooldownFrames = 0;
		Bool resetTimerWhenBlocked = FALSE;
		AsciiString voiceName;
		AsciiString soundName;
		WeaponObjectFilter sourceFilter;
	};
	std::vector<TriggerEntry> m_triggers;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseTrigger(INI *ini, void *instance, void *store, const void *userData);
};

class RA3ReactionFXOnDamage : public DamageModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ReactionFXOnDamage, "RA3ReactionFXOnDamage")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ReactionFXOnDamage, RA3ReactionFXOnDamageModuleData)

public:
	RA3ReactionFXOnDamage(Thing *thing, const ModuleData *moduleData);

	virtual void onDamage(DamageInfo *damageInfo) override;
	virtual void onHealing(DamageInfo *damageInfo) override;
	virtual void onBodyDamageStateChange(const DamageInfo *, BodyDamageType, BodyDamageType) override {}

private:
	void evaluate(Bool healing, const DamageInfo *damageInfo);
	std::vector<UnsignedInt> m_readyFrames;
};

// =================================================================================================
// 6. RA3GateOpenAndCloseBehavior (GateOpenAndCloseBehavior, RAU 0x006F3330 / 0x00776920 / 0x007407D0)
// =================================================================================================
class RA3GateOpenAndCloseBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_resetFrames = 30;
	Real m_percentOpenForPathing = 50.0f;
	Bool m_openByDefault = FALSE;
	Bool m_repelCollidingUnits = TRUE;
	AsciiString m_soundOpeningLoop;
	AsciiString m_soundClosingLoop;
	AsciiString m_soundFinishedOpen;
	AsciiString m_soundFinishedClose;
	std::vector<AsciiString> m_geometriesForOpen;
	std::vector<AsciiString> m_geometriesForClosed;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3GateOpenAndCloseBehavior : public UpdateModule, public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3GateOpenAndCloseBehavior, "RA3GateOpenAndCloseBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3GateOpenAndCloseBehavior, RA3GateOpenAndCloseBehaviorModuleData)

public:
	RA3GateOpenAndCloseBehavior(Thing *thing, const ModuleData *moduleData);

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_COLLIDE; }
	virtual CollideModuleInterface *getCollide() override { return this; }

	void setGateWantOpen(Bool wantOpen);
	Bool isGatePassable() const { return m_passable; }

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	// CollideModuleInterface
	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;
	virtual Bool wouldLikeToCollideWith(const Object *) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

private:
	void applyPassableState(Bool passable);
	void playSound(const AsciiString &sndName);

	Real m_openPercent = 0.0f;
	Bool m_wantOpen = FALSE;
	Bool m_passable = FALSE;
	UnsignedInt m_autoCloseFrame = 0;
};

// =================================================================================================
// 7. RA3DynamicsCollideBehavior (DamageDynamicsCollide, AudioDynamicsCollide, EnableDynamicsCollide)
// =================================================================================================
class RA3DynamicsCollideBehaviorModuleData : public CollideModuleData
{
public:
	struct SoundBand
	{
		Real minMagSqr = 0.0f;
		Real maxMagSqr = 1e12f;
		AsciiString soundName;
	};
	Bool m_hasDamage = FALSE;
	Real m_maxMagnitude = 200.0f;
	Real m_damageAmount = 0.0f;
	Real m_damageRadius = 0.0f;
	DamageType m_damageType = DAMAGE_CRUSH;
	DeathType m_deathType = DEATH_CRUSHED;
	Bool m_killSelfOnImpact = FALSE;
	WeaponObjectFilter m_damageFilter;

	Bool m_hasAudio = FALSE;
	Real m_minImpactVelocity = 5.0f;
	std::vector<SoundBand> m_soundBands;

	Bool m_enableDynamicsOnCollide = FALSE;
	Real m_weight = 100.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseSoundBand(INI *ini, void *instance, void *store, const void *userData);
};

class RA3DynamicsCollideBehavior : public CollideModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3DynamicsCollideBehavior, "RA3DynamicsCollideBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3DynamicsCollideBehavior, RA3DynamicsCollideBehaviorModuleData)

public:
	RA3DynamicsCollideBehavior(Thing *thing, const ModuleData *moduleData);

	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;

private:
	UnsignedInt m_lastImpactFrame = 0;
};

// =================================================================================================
// 8. RA3AttributeCrateCollide (AttributeCrateCollide, RandomCrateCollide, base CrateCollide)
// =================================================================================================
class RA3AttributeCrateCollideModuleData : public CrateCollideModuleData
{
public:
	enum Mode
	{
		MODE_BASE_CRATE = 0,
		MODE_ATTRIBUTE_CRATE = 1,
		MODE_RANDOM_CRATE = 2,
	};
	Int m_mode = MODE_BASE_CRATE;
	AsciiString m_attributeModifier;
	Bool m_applyToSelf = FALSE;
	Bool m_allowAIPickup = TRUE;
	Real m_attrChance = 0.0f;
	Real m_unitChance = 0.0f;
	Real m_bombChance = 0.0f;
	Real m_healChance = 0.0f;
	Real m_moneyChance = 0.0f;
	Real m_shroudChance = 0.0f;
	Real m_vetChance = 0.0f;
	std::vector<AsciiString> m_randomTemplates; ///< 7 crate template names in order

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AttributeCrateCollide : public CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AttributeCrateCollide, "RA3AttributeCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AttributeCrateCollide, RA3AttributeCrateCollideModuleData)

public:
	RA3AttributeCrateCollide(Thing *thing, const ModuleData *moduleData);

protected:
	virtual Bool isValidToExecute(const Object *other) const override;
	virtual Bool executeCrateBehavior(Object *other) override;
};

// =================================================================================================
// 9. RA3SpawnCrateUpdate (SpawnCrateUpdate, RAU 0x00784600 / 0x007849C0)
// =================================================================================================
class RA3SpawnCrateUpdateModuleData : public UpdateModuleData
{
public:
	Int m_maxCrates = 10;
	UnsignedInt m_createFrequency = 90;
	UnsignedInt m_crateLifetime = 3600;
	Real m_mapExclusionMargin = 50.0f;
	Real m_blockingUnitRange = 100.0f;
	Real m_blockingStartRange = 200.0f;
	Bool m_deleteExpiredCrates = FALSE;
	std::vector<AsciiString> m_crateList;
	WeaponObjectFilter m_blockingFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3SpawnCrateUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SpawnCrateUpdate, "RA3SpawnCrateUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SpawnCrateUpdate, RA3SpawnCrateUpdateModuleData)

public:
	RA3SpawnCrateUpdate(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;

private:
	struct SpawnedCrate
	{
		ObjectID id = INVALID_ID;
		UnsignedInt expireFrame = 0;
	};
	std::vector<SpawnedCrate> m_crates;
};

// =================================================================================================
// 10. RA3DistributeEnergyBehavior (DistributeEnergyToAlliesBehavior, RAU 0x007C18C0 / 0x006E39B0)
// =================================================================================================
class RA3DistributeEnergyBehaviorModuleData : public CreateModuleData
{
public:
	Real m_comradePercentage = 1.0f; ///< 100% -> 1.0

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3DistributeEnergyBehavior : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3DistributeEnergyBehavior, "RA3DistributeEnergyBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3DistributeEnergyBehavior, RA3DistributeEnergyBehaviorModuleData)

public:
	RA3DistributeEnergyBehavior(Thing *thing, const ModuleData *moduleData);

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual void onDelete() override;
	virtual void onCapture(Player *oldOwner, Player *newOwner) override;

private:
	void grantToAlliesOf(Player *owner);
	void revokeAll();
	std::vector<std::pair<Int, Int> > m_granted; ///< (playerIndex, deltaPower)
};

// =================================================================================================
// 11. RA3EnergyDisablingBehavior (EnergyDisablingBehavior, RAU 0x006F2700)
// =================================================================================================
class RA3EnergyDisablingBehaviorModuleData : public CreateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { CreateModuleData::buildFieldParse(p); }
};

class RA3EnergyDisablingBehavior : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3EnergyDisablingBehavior, "RA3EnergyDisablingBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3EnergyDisablingBehavior, RA3EnergyDisablingBehaviorModuleData)

public:
	RA3EnergyDisablingBehavior(Thing *thing, const ModuleData *moduleData);

	virtual void onCreate() override;
	virtual void onBuildComplete() override;
	virtual void onDelete() override;
	virtual void onCapture(Player *oldOwner, Player *newOwner) override;

private:
	void applyDisable(Player *p, Bool disable);
	Int m_disabledPlayerIdx = -1;
};

// =================================================================================================
// 12. RA3SelectiveVisibilityBehavior (SelectiveVisibilityBehavior, RAU 0x00730750 / 0x00716E90)
// =================================================================================================
class RA3SelectiveVisibilityBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_allowedMask = 0xFFFFFFFFu; ///< bit 0 ALLIES, bit 1 ENEMIES, bit 2 NEUTRAL, bit 3 SAME_PLAYER
	UnsignedInt m_updateRate = 15;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3SelectiveVisibilityBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SelectiveVisibilityBehavior, "RA3SelectiveVisibilityBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SelectiveVisibilityBehavior, RA3SelectiveVisibilityBehaviorModuleData)

public:
	RA3SelectiveVisibilityBehavior(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
};

// =================================================================================================
// 13. RA3UnitVisionBehavior (UnitVisionBehavior, RAU 0x007435B0)
// =================================================================================================
class RA3UnitVisionBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_updateRate = 15;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3UnitVisionBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3UnitVisionBehavior, "RA3UnitVisionBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3UnitVisionBehavior, RA3UnitVisionBehaviorModuleData)

public:
	RA3UnitVisionBehavior(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void clearSpied();
	Int m_spiedForPlayer = -1;
	std::vector<ObjectID> m_spied;
};

// =================================================================================================
// 14. RA3AudioLoopUpgrade (AudioLoopUpgrade, RAU 0x006EB1C0 / 0x006EB2C0)
// =================================================================================================
class RA3AudioLoopUpgradeModuleData : public UpgradeModuleData
{
public:
	AsciiString m_soundToPlay;
	UnsignedInt m_killAfterMS = 0;
	Bool m_killOnDeath = TRUE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AudioLoopUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AudioLoopUpgrade, "RA3AudioLoopUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AudioLoopUpgrade, RA3AudioLoopUpgradeModuleData)

public:
	RA3AudioLoopUpgrade(Thing *thing, const ModuleData *moduleData);

	virtual void onDelete() override;
	virtual void ra3UndoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }

private:
	void stopSound();
	AudioHandle m_playingHandle = 0;
};

// =================================================================================================
// 15. RA3ActivatePowerOnCreate (ActivateSpecialPowerOnCreate, RAU 0x007200D0)
// =================================================================================================
class RA3ActivatePowerOnCreateModuleData : public CreateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ActivatePowerOnCreate : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ActivatePowerOnCreate, "RA3ActivatePowerOnCreate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ActivatePowerOnCreate, RA3ActivatePowerOnCreateModuleData)

public:
	RA3ActivatePowerOnCreate(Thing *thing, const ModuleData *moduleData);

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual void onCapture(Player *, Player *) override {}
};
