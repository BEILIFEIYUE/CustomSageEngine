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
// KWMetaGameModules.h -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// isolated strategic GameObject modules & weapon effect nugget:
//   - KWMetaBaseBody (0x1425AB30, VFT 0x00A82F0C)
//   - KWMetaCityBody (0x33D5AD32, VFT 0x00A6F2D4, 0x005EC098 / 0x005FCD7B)
//   - KWMetaSFBody (0x19A2807B, VFT 0x00A73934)
//   - KWMetaTiberiumBody (0xBAFB2887, VFT 0x00A6F7F4, 0x005EC19B)
//   - KWMetaICMUMOBody (0x78A29647, VFT 0x00A6F564)
//   - KWMetaGameLifetimeUpdate (0x4899B6CD, VFT 0x00A7C254)
//   - KWMetaGameStratButtonInfo (0x68651C22, VFT 0x00A5F5FC)
//   - KWMetaUpgradeAuraBehavior (0x47D32CF8, VFT 0x00A5F754)
//   - KWMetaSpecialAbilityUpdate (0x0ED97172, inherits RA3SpecialAbilityUpdate)
//   - KWMetaGameAIUpdate (0xF715F3A3, VFT 0x00A86F2C, inherits CC3AIUpdateInterface)
//   - KWMetaGameOperationNugget (0x04055958, VFT 0x00A7299C, 0x0062DB3A / 0x0062DC27)
// Strictly gated on Sage::kwMetaGameWorldOn(); zero effect on non-KW or non-MetaGame modes.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CC3ActiveBody.h"
#include "GameLogic/Module/CC3AIUpdateInterface.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3ObjectFilter.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

#include <string>
#include <vector>

namespace Sage
{
struct BinaryModuleSpec;
class TokenObject;
}

// ---------------------------------------------------------------------------
// Common base data for all 5 KW Meta*Body modules (+108..+135 on ActiveBodyModuleData)
// ---------------------------------------------------------------------------
class KWMetaBodyCommonData : public RA3ActiveBodyModuleData
{
public:
	Real m_influenceRadius = 0.0f;				// +108
	Real m_tiberiumInfluence = 0.0f;			// +112
	Real m_populationInfluence = 0.0f;			// +116
	Real m_unrestInfluence = 0.0f;				// +120
	Real m_influenceDecayWithRange = 0.0f;		// +124
	Real m_dollarsPerTiberiumDamage = 0.0f;		// +128
	Real m_dollarsPerPopulationDamage = 0.0f;	// +132
};

// ---------------------------------------------------------------------------
// 1. KWMetaBaseBody (MetaBaseBody, 0x1425AB30, 296B, VFT 0x00A82F0C)
// ---------------------------------------------------------------------------
class KWMetaBaseBodyModuleData : public KWMetaBodyCommonData
{
public:
	UnsignedInt m_tier1TiberiumProduction = 0;	// +136
	UnsignedInt m_tier2TiberiumProduction = 0;	// +140
	Real m_tier2TiberiumInfluence = 0.0f;		// +144
	Real m_tier2PopulationInfluence = 0.0f;		// +148
	Real m_tier2UnrestInfluence = 0.0f;			// +152
	UnsignedInt m_tier3TiberiumProduction = 0;	// +156
	Real m_tier3TiberiumInfluence = 0.0f;		// +160
	Real m_tier3PopulationInfluence = 0.0f;		// +164
	Real m_tier3UnrestInfluence = 0.0f;			// +168
	Int m_startingTier = 1;						// +172
	Int m_startWithStratBuilding = 0;			// +176
	Real m_influenceRadiusTier2 = 0.0f;			// +180
	Real m_influenceRadiusTier3 = 0.0f;			// +184
	AsciiString m_baseStratUpgrade[5];			// +188..+204
	std::vector<AsciiString> m_tierBase[3];		// +208, +216, +224
	std::vector<AsciiString> m_upgradeBasePower;// +232
	std::vector<AsciiString> m_tierBaseDefense[3]; // +240, +248, +256
	AsciiString m_upgradeBaseStrat[5];			// +264..+280
	std::vector<AsciiString> m_startingBase;	// +284
	Bool m_startWithDefenses = FALSE;			// +292
	Bool m_startWithPowerPlants = FALSE;		// +293
	Bool m_startDamaged = FALSE;				// +294
	Bool m_specialTiberiumInfluence = FALSE;	// +295
};

class KWMetaBaseBody : public CC3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaBaseBody, "KWMetaBaseBody")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaBaseBody, KWMetaBaseBodyModuleData)

public:
	KWMetaBaseBody(Thing *thing, const ModuleData *moduleData);

	const KWMetaBaseBodyModuleData *bodyData() const { return getKWMetaBaseBodyModuleData(); }
	Real getInfluenceRadiusForTier(Int tier) const;
	Real getTiberiumInfluenceForTier(Int tier) const;
	Real getPopulationInfluenceForTier(Int tier) const;
	Real getUnrestInfluenceForTier(Int tier) const;
	UnsignedInt getTiberiumProductionForTier(Int tier) const;

	static const KWMetaBaseBody *of(const Object *obj);
	static KWMetaBaseBody *of(Object *obj);
};

// ---------------------------------------------------------------------------
// 2. KWMetaCityBody (MetaCityBody, 0x33D5AD32, 184B, VFT 0x00A6F2D4)
// ---------------------------------------------------------------------------
class KWMetaCityBodyModuleData : public KWMetaBodyCommonData
{
public:
	Real m_slightlyLowPopulationPct = 0.75f;	// +136
	Real m_lowPopulationPct = 0.50f;			// +140
	Real m_reallyLowPopulationPct = 0.25f;		// +144
	Real m_maxUnrest = 100.0f;					// +148
	Real m_slightlyLowUnrestPct = 0.75f;		// +152
	Real m_lowUnrestPct = 0.50f;				// +156
	Real m_reallyLowUnrestPct = 0.25f;			// +160
	Real m_initialUnrest = 0.0f;				// +164
	Int m_minHumanCityTiberiumBonus = 0;		// +168
	Int m_maxHumanCityTiberiumBonus = 0;		// +172
	Int m_alienCityTiberiumBonusPop = 0;		// +176
	Real m_alienCityTiberiumBonusPopThreshold = 0.0f; // +180
};

class KWMetaCityBody : public CC3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaCityBody, "KWMetaCityBody")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaCityBody, KWMetaCityBodyModuleData)

public:
	KWMetaCityBody(Thing *thing, const ModuleData *moduleData);

	const KWMetaCityBodyModuleData *bodyData() const { return getKWMetaCityBodyModuleData(); }
	virtual void onObjectCreated() override;

	// Population (stored in health/maxHealth + m_prevTurnPopulation at +320) & Unrest (+332..+340)
	Real getPopulation() const { return getHealth(); }
	Real getMaxPopulation() const { return getMaxHealth(); }
	Real getPopulationFraction() const;			// 0x004B681A
	Real getUnrest() const { return m_unrest; }
	Real getMaxUnrest() const { return m_maxUnrest; }
	Real getUnrestFraction() const;				// 0x004B672A
	Bool isAtFullUnrest() const { return m_maxUnrest > 0.0f && m_unrest >= m_maxUnrest; } // slot[39] 0x005FCD66

	void modifyPopulation(Real delta);			// 0x005EC098 DamageType 34
	void setPopulation(Real value);
	void modifyUnrest(Real delta);				// 0x005EC098 DamageType 35
	void setUnrest(Real value);
	void recordTurnStartPopulation();
	void syncVisualModelConditions();

	// AOI control refcount by parent faction 0..2 (slot[40]/[41] 0x00651681 / 0x006516E2)
	void setControllingParentFactionMask(UnsignedInt mask);
	UnsignedInt getControllingParentFactionMask() const { return m_controlMask; }

	// slot[47] 0x005FCD7B: exact per-turn city Tiberium income for subfaction 0..8
	Int computeTurnIncomeForSubfaction(Int subfaction) const;

	static const KWMetaCityBody *of(const Object *obj);
	static KWMetaCityBody *of(Object *obj);

private:
	Real m_prevTurnPopulation = 0.0f;			// +320 (used by Scrin income 0x005FCD7B)
	Real m_unrest = 0.0f;						// +332
	Real m_maxUnrest = 100.0f;					// +340
	UnsignedInt m_controlMask = 0;				// +356
	Bool m_cityInitialized = FALSE;
};

// ---------------------------------------------------------------------------
// 3. KWMetaSFBody (MetaSFBody, 0x19A2807B, 136B, VFT 0x00A73934)
// ---------------------------------------------------------------------------
class KWMetaSFBodyModuleData : public KWMetaBodyCommonData
{
};

class KWMetaSFBody : public CC3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaSFBody, "KWMetaSFBody")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaSFBody, KWMetaSFBodyModuleData)

public:
	KWMetaSFBody(Thing *thing, const ModuleData *moduleData);

	const KWMetaSFBodyModuleData *bodyData() const { return getKWMetaSFBodyModuleData(); }
	static const KWMetaSFBody *of(const Object *obj);
	static KWMetaSFBody *of(Object *obj);
};

// ---------------------------------------------------------------------------
// 4. KWMetaTiberiumBody (MetaTiberiumBody, 0xBAFB2887, 148B, VFT 0x00A6F7F4)
// ---------------------------------------------------------------------------
class KWMetaTiberiumBodyModuleData : public KWMetaBodyCommonData
{
public:
	Real m_slightlyLowTiberiumPct = 0.75f;		// +136
	Real m_lowTiberiumPct = 0.50f;				// +140
	Real m_reallyLowTiberiumPct = 0.25f;		// +144
};

class KWMetaTiberiumBody : public CC3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaTiberiumBody, "KWMetaTiberiumBody")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaTiberiumBody, KWMetaTiberiumBodyModuleData)

public:
	KWMetaTiberiumBody(Thing *thing, const ModuleData *moduleData);

	const KWMetaTiberiumBodyModuleData *bodyData() const { return getKWMetaTiberiumBodyModuleData(); }
	virtual void onObjectCreated() override;

	Real getTiberiumAmount() const { return getHealth(); }
	Real getMaxTiberiumAmount() const { return getMaxHealth(); }
	Real getTiberiumFraction() const;			// 0x004B681A
	void modifyTiberiumAmount(Real delta);		// 0x005EC19B DamageType 36
	void setTiberiumAmount(Real value);
	void syncVisualModelConditions();

	void setControllingParentFactionMask(UnsignedInt mask); // 0x0065189A / 0x006518FB
	UnsignedInt getControllingParentFactionMask() const { return m_controlMask; }

	static const KWMetaTiberiumBody *of(const Object *obj);
	static KWMetaTiberiumBody *of(Object *obj);

private:
	UnsignedInt m_controlMask = 0;				// +336
	Bool m_tibInitialized = FALSE;
};

// ---------------------------------------------------------------------------
// 5. KWMetaICMUMOBody (MetaICMUMOBody, 0x78A29647, 136B, VFT 0x00A6F564)
// ---------------------------------------------------------------------------
class KWMetaICMUMOBodyModuleData : public KWMetaBodyCommonData
{
};

class KWMetaICMUMOBody : public CC3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaICMUMOBody, "KWMetaICMUMOBody")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaICMUMOBody, KWMetaICMUMOBodyModuleData)

public:
	KWMetaICMUMOBody(Thing *thing, const ModuleData *moduleData);

	const KWMetaICMUMOBodyModuleData *bodyData() const { return getKWMetaICMUMOBodyModuleData(); }
	static const KWMetaICMUMOBody *of(const Object *obj);
	static KWMetaICMUMOBody *of(Object *obj);
};

// ---------------------------------------------------------------------------
// 6. KWMetaGameLifetimeUpdate (MetaGameLifetimeUpdate, 0x4899B6CD, VFT 0x00A7C254)
//    Counts strategic turns (NOT logic frames) and destroys temporary objects (wormholes, storms, beacons).
// ---------------------------------------------------------------------------
class KWMetaGameLifetimeUpdateModuleData : public UpdateModuleData
{
public:
	Int m_lifeTimeTurns = 1;					// +8
};

class KWMetaGameLifetimeUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaGameLifetimeUpdate, "KWMetaGameLifetimeUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaGameLifetimeUpdate, KWMetaGameLifetimeUpdateModuleData)

public:
	KWMetaGameLifetimeUpdate(Thing *thing, const ModuleData *moduleData);

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	// Called by TheMetaGameLogic during UPKEEP turn advance
	Bool onStrategicTurnAdvance(Int currentTurn);
	Int getRemainingTurns() const { return m_remainingTurns; }
	void setRemainingTurns(Int turns) { m_remainingTurns = turns; }

	static KWMetaGameLifetimeUpdate *of(Object *obj);

private:
	Int m_spawnTurn = 0;
	Int m_remainingTurns = 1;
};

// ---------------------------------------------------------------------------
// 7. KWMetaGameStratButtonInfo (MetaGameStratButtonInfo, 0x68651C22, VFT 0x00A5F5FC)
// ---------------------------------------------------------------------------
class KWMetaGameStratButtonInfoModuleData : public BehaviorModuleData
{
public:
	struct PowerEntry
	{
		AsciiString image;
		AsciiString title;
		AsciiString description;
		AsciiString typeDescription;
		Int metaGameOp = -1;
	};
	AsciiString m_metaGameDescription;			// +8
	AsciiString m_metaGameTypeDescription;		// +16
	std::vector<PowerEntry> m_powers;			// +24
};

class KWMetaGameStratButtonInfo : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaGameStratButtonInfo, "KWMetaGameStratButtonInfo")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaGameStratButtonInfo, KWMetaGameStratButtonInfoModuleData)

public:
	KWMetaGameStratButtonInfo(Thing *thing, const ModuleData *moduleData);
	static Int getInterfaceMask() { return 0; }

	static const KWMetaGameStratButtonInfoModuleData *dataOf(const ThingTemplate *tt);
	static const KWMetaGameStratButtonInfo *of(const Object *obj);
};

// ---------------------------------------------------------------------------
// 8. KWMetaUpgradeAuraBehavior (MetaUpgradeAuraBehavior, 0x47D32CF8, VFT 0x00A5F754)
// ---------------------------------------------------------------------------
class KWMetaUpgradeAuraBehaviorModuleData : public UpdateModuleData
{
public:
	struct AuraEntry
	{
		Real radius = 0.0f;
		std::vector<AsciiString> statusToSet;
		std::vector<AsciiString> statusToClear;
		RA3ObjectFilter filter;
		std::vector<AsciiString> requiredUpgrades;
	};
	std::vector<AuraEntry> m_auras;
};

class KWMetaUpgradeAuraBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaUpgradeAuraBehavior, "KWMetaUpgradeAuraBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaUpgradeAuraBehavior, KWMetaUpgradeAuraBehaviorModuleData)

public:
	KWMetaUpgradeAuraBehavior(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
	void evaluateStrategicAura();

	static KWMetaUpgradeAuraBehavior *of(Object *obj);
};

// ---------------------------------------------------------------------------
// 9. KWMetaSpecialAbilityUpdate (MetaSpecialAbilityUpdate, 0x0ED97172)
// ---------------------------------------------------------------------------
class KWMetaSpecialAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	std::vector<AsciiString> m_targetKindOf;	// +236
	std::vector<Int> m_metaGameOpToUse;			// +272
	std::vector<AsciiString> m_upgradeToWatchFor; // +280
	std::vector<Real> m_radiusOfDropZone;		// +288
	std::vector<RA3ObjectFilter> m_objectFilters; // +296
	Bool m_targetSelf = FALSE;					// +304
	Bool m_specialMove = FALSE;					// +305
};

class KWMetaSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaSpecialAbilityUpdate, "KWMetaSpecialAbilityUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaSpecialAbilityUpdate, KWMetaSpecialAbilityUpdateModuleData)

public:
	KWMetaSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData);

	Int resolveMetaGameOpForOwner(const Object *owner, Real *outDropRadius = nullptr) const;
};

// ---------------------------------------------------------------------------
// 10. KWMetaGameAIUpdate (MetaGameAIUpdate, 0xF715F3A3, VFT 0x00A86F2C)
// ---------------------------------------------------------------------------
class KWMetaGameAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	Real m_engageRadius = 0.0f;					// +92
};

class KWMetaGameAIUpdate : public CC3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KWMetaGameAIUpdate, "KWMetaGameAIUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(KWMetaGameAIUpdate, KWMetaGameAIUpdateModuleData)

public:
	KWMetaGameAIUpdate(Thing *thing, const ModuleData *moduleData);

	Real getEngageRadius() const { return getKWMetaGameAIUpdateModuleData()->m_engageRadius; }
	static const KWMetaGameAIUpdate *of(const Object *obj);
};

// ---------------------------------------------------------------------------
// 11. KWMetaGameOperationNugget (MetaGameOperationNuggetType, 0x04055958, VFT 0x00A7299C)
//     0x0062DC27 (strikeObject) / 0x0062DB3A (executeOnImpact) -> MSG 1485 enqueue operation
// ---------------------------------------------------------------------------
class KWMetaGameOperationNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "MetaGameOperation"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool countsAsAttack() const override { return FALSE; }

private:
	Int m_operationToFire = -1;					// +248
	AsciiString m_specialPowerName;				// +252
	UnsignedInt m_specialPowerId = 0;
};

// ---------------------------------------------------------------------------
// Binary import/bind helpers (called from SageObjectImport.cpp & SageBinaryBinder.cpp
// strictly when Sage::kwMetaGameWorldOn() is true; zero INI snippet fallback).
// ---------------------------------------------------------------------------
namespace KWMetaGameModules
{

const char *mapMetaBodyClassName(const Sage::TokenObject &b);
void collectMetaBodySpec(const Sage::TokenObject &b, Sage::BinaryModuleSpec &bm);
void bindMetaBodyModuleData(const Sage::BinaryModuleSpec &ms, ModuleData *md);

bool collectMetaBehaviorModule(const Sage::TokenObject &m, const std::string &specialPowerName,
	const std::vector<std::string> &filterStrings, const std::vector<std::string> &upgradeNames,
	Sage::BinaryModuleSpec &outSpec);
void bindMetaBehaviorModuleData(const Sage::BinaryModuleSpec &ms, ModuleData *md);

} // namespace KWMetaGameModules
