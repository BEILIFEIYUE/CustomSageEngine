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
// KWMetaGameModules.cpp -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// isolated strategic GameObject modules & weapon effect nugget:
//   - KWMetaBaseBody (0x1425AB30, VFT 0x00A82F0C)
//   - KWMetaCityBody (0x33D5AD32, VFT 0x00A6F2D4, 0x005EC098 / 0x005FCD7B)
//   - KWMetaSFBody (0x19A2807B, VFT 0x00A73934)
//   - KWMetaTiberiumBody (0xBAFB2887, VFT 0x00A6F7F4, 0x005EC19B)
//   - KWMetaICMUMOBody (0x78A29647, VFT 0x00A6F564)
//   - KWMetaGameLifetimeUpdate (0x4899B6CD, VFT 0x00A7C254)
//   - KWMetaGameStratButtonInfo (0x68651C22, VFT 0x00A5F5FC)
//   - KWMetaUpgradeAuraBehavior (0x47D32CF8, VFT 0x00A5F754)
//   - KWMetaSpecialAbilityUpdate (0x0ED97172)
//   - KWMetaGameAIUpdate (0xF715F3A3, VFT 0x00A86F2C)
//   - KWMetaGameOperationNugget (0x04055958, VFT 0x00A7299C, 0x0062DB3A / 0x0062DC27)
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/KWMetaGameModules.h"

#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/KWMetaGameData.h"
#include "GameLogic/KWMetaGameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{

void copyCommonMetaBodyFields(const Sage::TokenObject &b, Sage::BinaryKWMetaBodySpec &dst)
{
	dst.influenceRadius = b.getFloat("InfluenceRadius", 0.0f);
	dst.tiberiumInfluence = b.getFloat("TiberiumInfluence", 0.0f);
	dst.populationInfluence = b.getFloat("PopulationInfluence", 0.0f);
	dst.unrestInfluence = b.getFloat("UnrestInfluence", 0.0f);
	dst.influenceDecayWithRange = b.getFloat("InfluenceDecayWithRange", 0.0f);
	dst.dollarsPerTiberiumDamage = b.getFloat("DollarsPerTiberiumDamage", 0.0f);
	dst.dollarsPerPopulationDamage = b.getFloat("DollarsPerPopulationDamage", 0.0f);
}

void bindCommonMetaBodyData(const Sage::BinaryKWMetaBodySpec &src, KWMetaBodyCommonData *dst)
{
	dst->m_influenceRadius = src.influenceRadius;
	dst->m_tiberiumInfluence = src.tiberiumInfluence;
	dst->m_populationInfluence = src.populationInfluence;
	dst->m_unrestInfluence = src.unrestInfluence;
	dst->m_influenceDecayWithRange = src.influenceDecayWithRange;
	dst->m_dollarsPerTiberiumDamage = src.dollarsPerTiberiumDamage;
	dst->m_dollarsPerPopulationDamage = src.dollarsPerPopulationDamage;
}

void setExclusive5TierCondition(Object *obj, ModelConditionFlagType fullFlag, ModelConditionFlagType slightlyLowFlag,
	ModelConditionFlagType lowFlag, ModelConditionFlagType reallyLowFlag, ModelConditionFlagType zeroFlag,
	Real fraction, Real slightlyLowPct, Real lowPct, Real reallyLowPct)
{
	if (!obj)
		return;
	ModelConditionFlags clearMask;
	clearMask.set(fullFlag);
	clearMask.set(slightlyLowFlag);
	clearMask.set(lowFlag);
	clearMask.set(reallyLowFlag);
	clearMask.set(zeroFlag);

	ModelConditionFlagType chosen = zeroFlag;
	if (fraction <= 0.0001f)
		chosen = zeroFlag;
	else if (fraction <= reallyLowPct)
		chosen = reallyLowFlag;
	else if (fraction <= lowPct)
		chosen = lowFlag;
	else if (fraction <= slightlyLowPct)
		chosen = slightlyLowFlag;
	else
		chosen = fullFlag;

	ModelConditionFlags setMask;
	setMask.set(chosen);
	obj->clearAndSetModelConditionFlags(clearMask, setMask);
}

Bool objectOrPlayerHasUpgradeName(const Object *obj, const AsciiString &upgName)
{
	if (!obj || upgName.isEmpty() || !TheRA3UpgradeCenter)
		return FALSE;
	const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(upgName.str());
	if (!ut)
		return FALSE;
	if (RA3ObjectExtension::hasUpgrade(obj, ut))
		return TRUE;
	const RA3Player *rp = RA3Player::of(obj->getControllingPlayer());
	return rp && rp->hasRA3UpgradeComplete(ut) ? TRUE : FALSE;
}

} // namespace

// ===========================================================================
// 1. KWMetaBaseBody (0x1425AB30, VFT 0x00A82F0C)
// ===========================================================================
KWMetaBaseBody::KWMetaBaseBody(Thing *thing, const ModuleData *moduleData)
	: CC3ActiveBody(thing, moduleData)
{
}

KWMetaBaseBody::~KWMetaBaseBody() = default;

Real KWMetaBaseBody::getInfluenceRadiusForTier(Int tier) const
{
	const KWMetaBaseBodyModuleData *d = getKWMetaBaseBodyModuleData();
	if (tier >= 3 && d->m_influenceRadiusTier3 > 0.0f)
		return d->m_influenceRadiusTier3;
	if (tier == 2 && d->m_influenceRadiusTier2 > 0.0f)
		return d->m_influenceRadiusTier2;
	return d->m_influenceRadius;
}

Real KWMetaBaseBody::getTiberiumInfluenceForTier(Int tier) const
{
	const KWMetaBaseBodyModuleData *d = getKWMetaBaseBodyModuleData();
	if (tier >= 3) return d->m_tier3TiberiumInfluence;
	if (tier == 2) return d->m_tier2TiberiumInfluence;
	return d->m_tiberiumInfluence;
}

Real KWMetaBaseBody::getPopulationInfluenceForTier(Int tier) const
{
	const KWMetaBaseBodyModuleData *d = getKWMetaBaseBodyModuleData();
	if (tier >= 3) return d->m_tier3PopulationInfluence;
	if (tier == 2) return d->m_tier2PopulationInfluence;
	return d->m_populationInfluence;
}

Real KWMetaBaseBody::getUnrestInfluenceForTier(Int tier) const
{
	const KWMetaBaseBodyModuleData *d = getKWMetaBaseBodyModuleData();
	if (tier >= 3) return d->m_tier3UnrestInfluence;
	if (tier == 2) return d->m_tier2UnrestInfluence;
	return d->m_unrestInfluence;
}

UnsignedInt KWMetaBaseBody::getTiberiumProductionForTier(Int tier) const
{
	const KWMetaBaseBodyModuleData *d = getKWMetaBaseBodyModuleData();
	if (tier >= 3) return d->m_tier3TiberiumProduction;
	if (tier == 2) return d->m_tier2TiberiumProduction;
	return d->m_tier1TiberiumProduction;
}

const KWMetaBaseBody *KWMetaBaseBody::of(const Object *obj)
{
	return obj ? dynamic_cast<const KWMetaBaseBody *>(obj->getBodyModule()) : nullptr;
}

KWMetaBaseBody *KWMetaBaseBody::of(Object *obj)
{
	return obj ? dynamic_cast<KWMetaBaseBody *>(obj->getBodyModule()) : nullptr;
}

void KWMetaBaseBody::crc(Xfer *xfer) { CC3ActiveBody::crc(xfer); }
void KWMetaBaseBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CC3ActiveBody::xfer(xfer);
}
void KWMetaBaseBody::loadPostProcess() { CC3ActiveBody::loadPostProcess(); }

// ===========================================================================
// 2. KWMetaCityBody (0x33D5AD32, VFT 0x00A6F2D4, 0x005EC098 / 0x005FCD7B)
// ===========================================================================
KWMetaCityBody::KWMetaCityBody(Thing *thing, const ModuleData *moduleData)
	: CC3ActiveBody(thing, moduleData)
{
	const KWMetaCityBodyModuleData *d = getKWMetaCityBodyModuleData();
	m_maxUnrest = d->m_maxUnrest > 0.0f ? d->m_maxUnrest : 100.0f;
	m_unrest = std::max(0.0f, std::min(m_maxUnrest, d->m_initialUnrest));
	m_prevTurnPopulation = d->m_initialHealth > 0.0f ? d->m_initialHealth : d->m_maxHealth;
}

KWMetaCityBody::~KWMetaCityBody() = default;

void KWMetaCityBody::onObjectCreated()
{
	CC3ActiveBody::onObjectCreated();
	// Cities never die from 0 population on the world map (0x005EC098 clamps population >= 0 without killing object)
	setIndestructible(TRUE);
	if (!m_cityInitialized)
	{
		m_prevTurnPopulation = getHealth();
		m_cityInitialized = TRUE;
	}
	syncVisualModelConditions();
}

Real KWMetaCityBody::getPopulationFraction() const
{
	const Real mx = getMaxHealth();
	return mx > 0.0f ? std::max(0.0f, std::min(1.0f, getHealth() / mx)) : 0.0f;
}

Real KWMetaCityBody::getUnrestFraction() const
{
	return m_maxUnrest > 0.0f ? std::max(0.0f, std::min(1.0f, m_unrest / m_maxUnrest)) : 0.0f;
}

void KWMetaCityBody::setPopulation(Real value)
{
	const Real mx = getMaxHealth();
	const Real clamped = std::max(0.0f, std::min(mx, value));
	const Real cur = getHealth();
	if (std::fabs(clamped - cur) > 1e-4f)
		internalChangeHealth(clamped - cur);
	syncVisualModelConditions();
}

void KWMetaCityBody::modifyPopulation(Real delta)
{
	setPopulation(getHealth() + delta);
}

void KWMetaCityBody::setUnrest(Real value)
{
	m_unrest = std::max(0.0f, std::min(m_maxUnrest, value));
	syncVisualModelConditions();
}

void KWMetaCityBody::modifyUnrest(Real delta)
{
	setUnrest(m_unrest + delta);
}

void KWMetaCityBody::recordTurnStartPopulation()
{
	m_prevTurnPopulation = getHealth();
}

void KWMetaCityBody::syncVisualModelConditions()
{
	Object *obj = getObject();
	if (!obj)
		return;
	const KWMetaCityBodyModuleData *d = getKWMetaCityBodyModuleData();
	setExclusive5TierCondition(obj,
		MODELCONDITION_POPULATION_FULL,
		MODELCONDITION_POPULATION_SLIGHTLY_LOW,
		MODELCONDITION_POPULATION_LOW,
		MODELCONDITION_POPULATION_REALLY_LOW,
		MODELCONDITION_POPULATION_ZERO,
		getPopulationFraction(),
		d->m_slightlyLowPopulationPct, d->m_lowPopulationPct, d->m_reallyLowPopulationPct);

	setExclusive5TierCondition(obj,
		MODELCONDITION_UNREST_FULL,
		MODELCONDITION_UNREST_SLIGHTLY_LOW,
		MODELCONDITION_UNREST_LOW,
		MODELCONDITION_UNREST_REALLY_LOW,
		MODELCONDITION_UNREST_ZERO,
		getUnrestFraction(),
		d->m_slightlyLowUnrestPct, d->m_lowUnrestPct, d->m_reallyLowUnrestPct);
}

void KWMetaCityBody::setControllingParentFactionMask(UnsignedInt mask)
{
	m_controlMask = mask;
}

// IDA 0x005FCD7B (MetaCityBody::vslot_47): exact per-turn city Tiberium income formula
Int KWMetaCityBody::computeTurnIncomeForSubfaction(Int subfaction) const
{
	const KWMetaCityBodyModuleData *d = getKWMetaCityBodyModuleData();
	switch (KWMetaGame::parentFactionOf(subfaction))
	{
		case KWMetaGame::PARENT_FACTION_GDI:
		{
			// GDI / SteelTalons / ZOCOM: MinBonus + (MaxBonus - MinBonus) * (1.0 - UnrestFrac) * PopFrac
			const Real scale = (1.0f - getUnrestFraction()) * getPopulationFraction();
			const Real bonus = static_cast<Real>(d->m_minHumanCityTiberiumBonus)
				+ static_cast<Real>(d->m_maxHumanCityTiberiumBonus - d->m_minHumanCityTiberiumBonus) * scale;
			return static_cast<Int>(bonus);
		}
		case KWMetaGame::PARENT_FACTION_NOD:
		{
			// Nod / BlackHand / MarkedOfKane: MinBonus + (MaxBonus - MinBonus) * UnrestFrac * PopFrac
			const Real scale = getUnrestFraction() * getPopulationFraction();
			const Real bonus = static_cast<Real>(d->m_minHumanCityTiberiumBonus)
				+ static_cast<Real>(d->m_maxHumanCityTiberiumBonus - d->m_minHumanCityTiberiumBonus) * scale;
			return static_cast<Int>(bonus);
		}
		case KWMetaGame::PARENT_FACTION_ALIEN:
		{
			// Alien / Reaper17 / Traveler59: ALIENCityTiberiumBonusPop if prevTurnPop - curPop > threshold * maxPop
			const Real popLoss = m_prevTurnPopulation - getHealth();
			const Real reqLoss = d->m_alienCityTiberiumBonusPopThreshold * getMaxHealth();
			return (popLoss > reqLoss && reqLoss >= 0.0f && popLoss > 0.0f) ? d->m_alienCityTiberiumBonusPop : 0;
		}
		default:
			return 0;
	}
}

const KWMetaCityBody *KWMetaCityBody::of(const Object *obj)
{
	return obj ? dynamic_cast<const KWMetaCityBody *>(obj->getBodyModule()) : nullptr;
}

KWMetaCityBody *KWMetaCityBody::of(Object *obj)
{
	return obj ? dynamic_cast<KWMetaCityBody *>(obj->getBodyModule()) : nullptr;
}

void KWMetaCityBody::crc(Xfer *xfer)
{
	CC3ActiveBody::crc(xfer);
	xfer->xferReal(&m_unrest);
	xfer->xferUnsignedInt(&m_controlMask);
}

void KWMetaCityBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CC3ActiveBody::xfer(xfer);
	xfer->xferReal(&m_prevTurnPopulation);
	xfer->xferReal(&m_unrest);
	xfer->xferReal(&m_maxUnrest);
	xfer->xferUnsignedInt(&m_controlMask);
	xfer->xferBool(&m_cityInitialized);
}

void KWMetaCityBody::loadPostProcess()
{
	CC3ActiveBody::loadPostProcess();
	syncVisualModelConditions();
}

// ===========================================================================
// 3. KWMetaSFBody (0x19A2807B, VFT 0x00A73934)
// ===========================================================================
KWMetaSFBody::KWMetaSFBody(Thing *thing, const ModuleData *moduleData)
	: CC3ActiveBody(thing, moduleData)
{
}

KWMetaSFBody::~KWMetaSFBody() = default;

const KWMetaSFBody *KWMetaSFBody::of(const Object *obj)
{
	return obj ? dynamic_cast<const KWMetaSFBody *>(obj->getBodyModule()) : nullptr;
}

KWMetaSFBody *KWMetaSFBody::of(Object *obj)
{
	return obj ? dynamic_cast<KWMetaSFBody *>(obj->getBodyModule()) : nullptr;
}

void KWMetaSFBody::crc(Xfer *xfer) { CC3ActiveBody::crc(xfer); }
void KWMetaSFBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CC3ActiveBody::xfer(xfer);
}
void KWMetaSFBody::loadPostProcess() { CC3ActiveBody::loadPostProcess(); }

// ===========================================================================
// 4. KWMetaTiberiumBody (0xBAFB2887, VFT 0x00A6F7F4, 0x005EC19B)
// ===========================================================================
KWMetaTiberiumBody::KWMetaTiberiumBody(Thing *thing, const ModuleData *moduleData)
	: CC3ActiveBody(thing, moduleData)
{
}

KWMetaTiberiumBody::~KWMetaTiberiumBody() = default;

void KWMetaTiberiumBody::onObjectCreated()
{
	CC3ActiveBody::onObjectCreated();
	// Strategic Tiberium nodes remain on the world grid even at 0 (TIBERIUM_ZERO visual state) so they can regrow
	setIndestructible(TRUE);
	m_tibInitialized = TRUE;
	syncVisualModelConditions();
}

Real KWMetaTiberiumBody::getTiberiumFraction() const
{
	const Real mx = getMaxHealth();
	return mx > 0.0f ? std::max(0.0f, std::min(1.0f, getHealth() / mx)) : 0.0f;
}

void KWMetaTiberiumBody::setTiberiumAmount(Real value)
{
	const Real mx = getMaxHealth();
	const Real clamped = std::max(0.0f, std::min(mx, value));
	const Real cur = getHealth();
	if (std::fabs(clamped - cur) > 1e-4f)
		internalChangeHealth(clamped - cur);
	syncVisualModelConditions();
}

void KWMetaTiberiumBody::modifyTiberiumAmount(Real delta)
{
	setTiberiumAmount(getHealth() + delta);
}

void KWMetaTiberiumBody::syncVisualModelConditions()
{
	Object *obj = getObject();
	if (!obj)
		return;
	const KWMetaTiberiumBodyModuleData *d = getKWMetaTiberiumBodyModuleData();
	setExclusive5TierCondition(obj,
		MODELCONDITION_TIBERIUM_FULL,
		MODELCONDITION_TIBERIUM_SLIGHTLY_LOW,
		MODELCONDITION_TIBERIUM_LOW,
		MODELCONDITION_TIBERIUM_REALLY_LOW,
		MODELCONDITION_TIBERIUM_ZERO,
		getTiberiumFraction(),
		d->m_slightlyLowTiberiumPct, d->m_lowTiberiumPct, d->m_reallyLowTiberiumPct);
}

void KWMetaTiberiumBody::setControllingParentFactionMask(UnsignedInt mask)
{
	m_controlMask = mask;
}

const KWMetaTiberiumBody *KWMetaTiberiumBody::of(const Object *obj)
{
	return obj ? dynamic_cast<const KWMetaTiberiumBody *>(obj->getBodyModule()) : nullptr;
}

KWMetaTiberiumBody *KWMetaTiberiumBody::of(Object *obj)
{
	return obj ? dynamic_cast<KWMetaTiberiumBody *>(obj->getBodyModule()) : nullptr;
}

void KWMetaTiberiumBody::crc(Xfer *xfer)
{
	CC3ActiveBody::crc(xfer);
	xfer->xferUnsignedInt(&m_controlMask);
}

void KWMetaTiberiumBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CC3ActiveBody::xfer(xfer);
	xfer->xferUnsignedInt(&m_controlMask);
	xfer->xferBool(&m_tibInitialized);
}

void KWMetaTiberiumBody::loadPostProcess()
{
	CC3ActiveBody::loadPostProcess();
	syncVisualModelConditions();
}

// ===========================================================================
// 5. KWMetaICMUMOBody (0x78A29647, VFT 0x00A6F564 -- Naval Port)
// ===========================================================================
KWMetaICMUMOBody::KWMetaICMUMOBody(Thing *thing, const ModuleData *moduleData)
	: CC3ActiveBody(thing, moduleData)
{
}

KWMetaICMUMOBody::~KWMetaICMUMOBody() = default;

const KWMetaICMUMOBody *KWMetaICMUMOBody::of(const Object *obj)
{
	return obj ? dynamic_cast<const KWMetaICMUMOBody *>(obj->getBodyModule()) : nullptr;
}

KWMetaICMUMOBody *KWMetaICMUMOBody::of(Object *obj)
{
	return obj ? dynamic_cast<KWMetaICMUMOBody *>(obj->getBodyModule()) : nullptr;
}

void KWMetaICMUMOBody::crc(Xfer *xfer) { CC3ActiveBody::crc(xfer); }
void KWMetaICMUMOBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CC3ActiveBody::xfer(xfer);
}
void KWMetaICMUMOBody::loadPostProcess() { CC3ActiveBody::loadPostProcess(); }

// ===========================================================================
// 6. KWMetaGameLifetimeUpdate (0x4899B6CD, VFT 0x00A7C254)
//    Turn-counted lifetime (NOT logic frames!) for temporary strategic pawns.
// ===========================================================================
KWMetaGameLifetimeUpdate::KWMetaGameLifetimeUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	m_remainingTurns = std::max(1, getKWMetaGameLifetimeUpdateModuleData()->m_lifeTimeTurns);
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

KWMetaGameLifetimeUpdate::~KWMetaGameLifetimeUpdate() = default;

void KWMetaGameLifetimeUpdate::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	m_spawnTurn = KWMetaGame::TheKWMetaGameLogic().currentTurn();
	m_remainingTurns = std::max(1, getKWMetaGameLifetimeUpdateModuleData()->m_lifeTimeTurns);
}

UpdateSleepTime KWMetaGameLifetimeUpdate::update()
{
	return UPDATE_SLEEP_FOREVER;
}

Bool KWMetaGameLifetimeUpdate::onStrategicTurnAdvance(Int currentTurn)
{
	(void)currentTurn;
	--m_remainingTurns;
	if (m_remainingTurns <= 0)
	{
		if (Object *obj = getObject())
			if (TheGameLogic)
				TheGameLogic->destroyObject(obj);
		return TRUE;
	}
	return FALSE;
}

KWMetaGameLifetimeUpdate *KWMetaGameLifetimeUpdate::of(Object *obj)
{
	if (!obj)
		return nullptr;
	for (BehaviorModule **bm = obj->getBehaviorModules(); bm && *bm; ++bm)
		if (KWMetaGameLifetimeUpdate *lu = dynamic_cast<KWMetaGameLifetimeUpdate *>(*bm))
			return lu;
	return nullptr;
}

void KWMetaGameLifetimeUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferInt(&m_remainingTurns);
}

void KWMetaGameLifetimeUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xfer->xferInt(&m_spawnTurn);
	xfer->xferInt(&m_remainingTurns);
}

void KWMetaGameLifetimeUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ===========================================================================
// 7. KWMetaGameStratButtonInfo (0x68651C22, VFT 0x00A5F5FC)
// ===========================================================================
KWMetaGameStratButtonInfo::KWMetaGameStratButtonInfo(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
}

KWMetaGameStratButtonInfo::~KWMetaGameStratButtonInfo() = default;

const KWMetaGameStratButtonInfoModuleData *KWMetaGameStratButtonInfo::dataOf(const ThingTemplate *tt)
{
	if (!tt)
		return nullptr;
	const ModuleInfo &mi = tt->getBehaviorModuleInfo();
	for (UnsignedInt i = 0; i < mi.getCount(); ++i)
		if (const KWMetaGameStratButtonInfoModuleData *d = dynamic_cast<const KWMetaGameStratButtonInfoModuleData *>(mi.getNthData(i)))
			return d;
	return nullptr;
}

const KWMetaGameStratButtonInfo *KWMetaGameStratButtonInfo::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	for (BehaviorModule **bm = obj->getBehaviorModules(); bm && *bm; ++bm)
		if (const KWMetaGameStratButtonInfo *sb = dynamic_cast<const KWMetaGameStratButtonInfo *>(*bm))
			return sb;
	return nullptr;
}

void KWMetaGameStratButtonInfo::crc(Xfer *xfer) { BehaviorModule::crc(xfer); }
void KWMetaGameStratButtonInfo::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
}
void KWMetaGameStratButtonInfo::loadPostProcess() { BehaviorModule::loadPostProcess(); }

// ===========================================================================
// 8. KWMetaUpgradeAuraBehavior (0x47D32CF8, VFT 0x00A5F754)
// ===========================================================================
KWMetaUpgradeAuraBehavior::KWMetaUpgradeAuraBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP(15));
}

KWMetaUpgradeAuraBehavior::~KWMetaUpgradeAuraBehavior() = default;

UpdateSleepTime KWMetaUpgradeAuraBehavior::update()
{
	if (Sage::kwMetaGameWorldOn() && KWMetaGame::TheKWMetaGameLogic().isStrategicActive())
		evaluateStrategicAura();
	return UPDATE_SLEEP(15);
}

void KWMetaUpgradeAuraBehavior::evaluateStrategicAura()
{
	Object *self = getObject();
	if (!self || self->isEffectivelyDead() || !ThePartitionManager)
		return;
	const KWMetaUpgradeAuraBehaviorModuleData *d = getKWMetaUpgradeAuraBehaviorModuleData();
	for (const KWMetaUpgradeAuraBehaviorModuleData::AuraEntry &aura : d->m_auras)
	{
		if (aura.radius <= 0.0f)
			continue;
		bool upgradesMet = true;
		for (const AsciiString &reqUpg : aura.requiredUpgrades)
		{
			if (!objectOrPlayerHasUpgradeName(self, reqUpg))
			{
				upgradesMet = false;
				break;
			}
		}
		if (!upgradesMet)
			continue;

		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
			self->getPosition(), aura.radius, FROM_CENTER_2D, nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *other = iter ? iter->first() : nullptr; other; other = iter->next())
		{
			if (other == self || other->isEffectivelyDead())
				continue;
			if (!aura.filter.matches(other, self))
				continue;
			for (const AsciiString &st : aura.statusToSet)
				RA3WeaponStatuses::setByData(other, st.str(), TRUE);
			for (const AsciiString &st : aura.statusToClear)
				RA3WeaponStatuses::setByData(other, st.str(), FALSE);
		}
	}
}

KWMetaUpgradeAuraBehavior *KWMetaUpgradeAuraBehavior::of(Object *obj)
{
	if (!obj)
		return nullptr;
	for (BehaviorModule **bm = obj->getBehaviorModules(); bm && *bm; ++bm)
		if (KWMetaUpgradeAuraBehavior *ab = dynamic_cast<KWMetaUpgradeAuraBehavior *>(*bm))
			return ab;
	return nullptr;
}

void KWMetaUpgradeAuraBehavior::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void KWMetaUpgradeAuraBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
}
void KWMetaUpgradeAuraBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }

// ===========================================================================
// 9. KWMetaSpecialAbilityUpdate (0x0ED97172)
// ===========================================================================
KWMetaSpecialAbilityUpdate::KWMetaSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3SpecialAbilityUpdate(thing, moduleData)
{
}

KWMetaSpecialAbilityUpdate::~KWMetaSpecialAbilityUpdate() = default;

Int KWMetaSpecialAbilityUpdate::resolveMetaGameOpForOwner(const Object *owner, Real *outDropRadius) const
{
	const KWMetaSpecialAbilityUpdateModuleData *d = getKWMetaSpecialAbilityUpdateModuleData();
	if (d->m_metaGameOpToUse.empty())
		return KWMetaGame::MGOP_INVALID;
	size_t picked = 0;
	for (size_t i = 0; i < d->m_upgradeToWatchFor.size() && i < d->m_metaGameOpToUse.size(); ++i)
	{
		if (objectOrPlayerHasUpgradeName(owner ? owner : getObject(), d->m_upgradeToWatchFor[i]))
			picked = i;
	}
	if (outDropRadius)
		*outDropRadius = picked < d->m_radiusOfDropZone.size() ? d->m_radiusOfDropZone[picked] : 0.0f;
	return d->m_metaGameOpToUse[picked];
}

void KWMetaSpecialAbilityUpdate::crc(Xfer *xfer) { RA3SpecialAbilityUpdate::crc(xfer); }
void KWMetaSpecialAbilityUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3SpecialAbilityUpdate::xfer(xfer);
}
void KWMetaSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }

// ===========================================================================
// 10. KWMetaGameAIUpdate (0xF715F3A3, VFT 0x00A86F2C)
// ===========================================================================
KWMetaGameAIUpdate::KWMetaGameAIUpdate(Thing *thing, const ModuleData *moduleData)
	: CC3AIUpdateInterface(thing, moduleData)
{
}

KWMetaGameAIUpdate::~KWMetaGameAIUpdate() = default;

const KWMetaGameAIUpdate *KWMetaGameAIUpdate::of(const Object *obj)
{
	return obj ? dynamic_cast<const KWMetaGameAIUpdate *>(obj->getAIUpdateInterface()) : nullptr;
}

void KWMetaGameAIUpdate::crc(Xfer *xfer) { CC3AIUpdateInterface::crc(xfer); }
void KWMetaGameAIUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CC3AIUpdateInterface::xfer(xfer);
}
void KWMetaGameAIUpdate::loadPostProcess() { CC3AIUpdateInterface::loadPostProcess(); }

// ===========================================================================
// 11. KWMetaGameOperationNugget (0x04055958, VFT 0x00A7299C)
//     IDA 0x0062DC27 (strikeObject) / 0x0062DB3A (executeOnImpact)
// ===========================================================================
void KWMetaGameOperationNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_operationToFire = spec.damageSubType;
	if (!spec.targetName.empty())
		m_specialPowerName = spec.targetName.c_str();
}

void KWMetaGameOperationNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (!Sage::kwMetaGameWorldOn() || !Sage::kwMetaGameOpsOn() || m_operationToFire < 0 || !TheGameLogic)
		return;
	KWMetaGame::Logic &mg = KWMetaGame::TheKWMetaGameLogic();
	if (!mg.isStrategicActive())
		return;
	const Object *source = RA3WeaponEffectNugget::attackerOf(hit);
	if (!source && hit.sourceID != INVALID_ID)
		source = TheGameLogic->findObjectByID(hit.sourceID);
	const Player *ownerPlayer = source ? source->getControllingPlayer() : nullptr;
	const int slot = mg.slotForEnginePlayer(ownerPlayer);
	if (slot < 0)
		return;
	const Coord3D fallbackPos = {0.0f, 0.0f, 0.0f};
	const Coord3D pos = victim ? *victim->getPosition() : (hit.impactPos ? *hit.impactPos : fallbackPos);
	mg.enqueueOperation(slot, m_operationToFire, source ? source->getID() : INVALID_ID,
		victim ? victim->getID() : INVALID_ID, pos);
}

void KWMetaGameOperationNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!Sage::kwMetaGameWorldOn() || !Sage::kwMetaGameOpsOn() || m_operationToFire < 0 || !TheGameLogic)
		return;
	if (hit.primaryVictimID != INVALID_ID)
		return; // Handled by strikeObject on direct object hit (0x0062DC27 vs 0x0062DB3A)
	KWMetaGame::Logic &mg = KWMetaGame::TheKWMetaGameLogic();
	if (!mg.isStrategicActive())
		return;
	const Object *source = RA3WeaponEffectNugget::attackerOf(hit);
	if (!source && hit.sourceID != INVALID_ID)
		source = TheGameLogic->findObjectByID(hit.sourceID);
	const Player *ownerPlayer = source ? source->getControllingPlayer() : nullptr;
	const int slot = mg.slotForEnginePlayer(ownerPlayer);
	if (slot < 0)
		return;
	const Coord3D fallbackPos = {0.0f, 0.0f, 0.0f};
	mg.enqueueOperation(slot, m_operationToFire, source ? source->getID() : INVALID_ID,
		INVALID_ID, hit.impactPos ? *hit.impactPos : fallbackPos);
}

// ===========================================================================
// Binary Import & Bind Helpers (Zero INI Snippet Fallback)
// ===========================================================================
namespace KWMetaGameModules
{

const char *mapMetaBodyClassName(const Sage::TokenObject &b)
{
	if (!Sage::kwMetaGameWorldOn())
		return nullptr;
	if (b.isType("MetaBaseBody")) return "KWMetaBaseBody";
	if (b.isType("MetaCityBody")) return "KWMetaCityBody";
	if (b.isType("MetaSFBody")) return "KWMetaSFBody";
	if (b.isType("MetaTiberiumBody")) return "KWMetaTiberiumBody";
	if (b.isType("MetaICMUMOBody")) return "KWMetaICMUMOBody";
	return nullptr;
}

void collectMetaBodySpec(const Sage::TokenObject &b, Sage::BinaryModuleSpec &bm)
{
	if (!Sage::kwMetaGameWorldOn())
		return;
	auto kw = std::make_shared<Sage::BinaryKWMetaBodySpec>();
	copyCommonMetaBodyFields(b, *kw);

	if (b.isType("MetaBaseBody"))
	{
		kw->kind = Sage::BinaryKWMetaBodySpec::KW_BODY_BASE;
		kw->tier1TiberiumProduction = b.getU32("Tier1TiberiumProduction", 0u);
		kw->tier2TiberiumProduction = b.getU32("Tier2TiberiumProduction", 0u);
		kw->tier2TiberiumInfluence = b.getFloat("Tier2TiberiumInfluence", kw->tiberiumInfluence);
		kw->tier2PopulationInfluence = b.getFloat("Tier2PopulationInfluence", kw->populationInfluence);
		kw->tier2UnrestInfluence = b.getFloat("Tier2UnrestInfluence", kw->unrestInfluence);
		kw->tier3TiberiumProduction = b.getU32("Tier3TiberiumProduction", 0u);
		kw->tier3TiberiumInfluence = b.getFloat("Tier3TiberiumInfluence", kw->tier2TiberiumInfluence);
		kw->tier3PopulationInfluence = b.getFloat("Tier3PopulationInfluence", kw->tier2PopulationInfluence);
		kw->tier3UnrestInfluence = b.getFloat("Tier3UnrestInfluence", kw->tier2UnrestInfluence);
		kw->startingTier = b.getInt("StartingTier", 1);
		kw->startWithStratBuilding = b.getInt("StartWithStratBuilding", 0);
		kw->influenceRadiusTier2 = b.getFloat("InfluenceRadiusTier2", kw->influenceRadius);
		kw->influenceRadiusTier3 = b.getFloat("InfluenceRadiusTier3", kw->influenceRadiusTier2);
		kw->startWithDefenses = b.getBool("StartWithDefenses", false);
		kw->startWithPowerPlants = b.getBool("StartWithPowerPlants", false);
		kw->startDamaged = b.getBool("StartDamaged", false);
		kw->specialTiberiumInfluence = b.getBool("SpecialTiberiumInfluence", false);
	}
	else if (b.isType("MetaCityBody"))
	{
		kw->kind = Sage::BinaryKWMetaBodySpec::KW_BODY_CITY;
		kw->slightlyLowPopulationPct = b.getFloat("SlightlyLowPopulationPercentage", 0.75f);
		kw->lowPopulationPct = b.getFloat("LowPopulationPercentage", 0.50f);
		kw->reallyLowPopulationPct = b.getFloat("ReallyLowPopulationPercentage", 0.25f);
		kw->maxUnrest = b.getFloat("MaxUnrest", 100.0f);
		kw->slightlyLowUnrestPct = b.getFloat("SlightlyLowUnrestPercentage", 0.75f);
		kw->lowUnrestPct = b.getFloat("LowUnrestPercentage", 0.50f);
		kw->reallyLowUnrestPct = b.getFloat("ReallyLowUnrestPercentage", 0.25f);
		kw->initialUnrest = b.getFloat("InitialUnrest", 0.0f);
		kw->minHumanCityTiberiumBonus = b.getInt("MinHumanCityTiberiumBonus", 0);
		kw->maxHumanCityTiberiumBonus = b.getInt("MaxHumanCityTiberiumBonus", 0);
		kw->alienCityTiberiumBonusPop = b.getInt("ALIENCityTiberiumBonusPop", 0);
		kw->alienCityTiberiumBonusPopThreshold = b.getFloat("ALIENCityTiberiumBonusPopTHRESHOLD", 0.0f);
	}
	else if (b.isType("MetaTiberiumBody"))
	{
		kw->kind = Sage::BinaryKWMetaBodySpec::KW_BODY_TIBERIUM;
		kw->slightlyLowTiberiumPct = b.getFloat("SlightlyLowTiberiumPercentage", 0.75f);
		kw->lowTiberiumPct = b.getFloat("LowTiberiumPercentage", 0.50f);
		kw->reallyLowTiberiumPct = b.getFloat("ReallyLowTiberiumPercentage", 0.25f);
	}
	else if (b.isType("MetaICMUMOBody"))
	{
		kw->kind = Sage::BinaryKWMetaBodySpec::KW_BODY_ICMUMO;
	}
	else
	{
		kw->kind = Sage::BinaryKWMetaBodySpec::KW_BODY_SF;
	}
	bm.body.kwMeta = std::move(kw);
}

void bindMetaBodyModuleData(const Sage::BinaryModuleSpec &ms, ModuleData *md)
{
	if (!md || !ms.body.kwMeta)
		return;
	const Sage::BinaryKWMetaBodySpec &src = *ms.body.kwMeta;
	KWMetaBodyCommonData *common = static_cast<KWMetaBodyCommonData *>(md);
	bindCommonMetaBodyData(src, common);

	switch (src.kind)
	{
		case Sage::BinaryKWMetaBodySpec::KW_BODY_BASE:
		{
			KWMetaBaseBodyModuleData *d = static_cast<KWMetaBaseBodyModuleData *>(md);
			d->m_tier1TiberiumProduction = src.tier1TiberiumProduction;
			d->m_tier2TiberiumProduction = src.tier2TiberiumProduction;
			d->m_tier2TiberiumInfluence = src.tier2TiberiumInfluence;
			d->m_tier2PopulationInfluence = src.tier2PopulationInfluence;
			d->m_tier2UnrestInfluence = src.tier2UnrestInfluence;
			d->m_tier3TiberiumProduction = src.tier3TiberiumProduction;
			d->m_tier3TiberiumInfluence = src.tier3TiberiumInfluence;
			d->m_tier3PopulationInfluence = src.tier3PopulationInfluence;
			d->m_tier3UnrestInfluence = src.tier3UnrestInfluence;
			d->m_startingTier = src.startingTier;
			d->m_startWithStratBuilding = src.startWithStratBuilding;
			d->m_influenceRadiusTier2 = src.influenceRadiusTier2;
			d->m_influenceRadiusTier3 = src.influenceRadiusTier3;
			d->m_startWithDefenses = src.startWithDefenses ? TRUE : FALSE;
			d->m_startWithPowerPlants = src.startWithPowerPlants ? TRUE : FALSE;
			d->m_startDamaged = src.startDamaged ? TRUE : FALSE;
			d->m_specialTiberiumInfluence = src.specialTiberiumInfluence ? TRUE : FALSE;
			break;
		}
		case Sage::BinaryKWMetaBodySpec::KW_BODY_CITY:
		{
			KWMetaCityBodyModuleData *d = static_cast<KWMetaCityBodyModuleData *>(md);
			d->m_slightlyLowPopulationPct = src.slightlyLowPopulationPct;
			d->m_lowPopulationPct = src.lowPopulationPct;
			d->m_reallyLowPopulationPct = src.reallyLowPopulationPct;
			d->m_maxUnrest = src.maxUnrest;
			d->m_slightlyLowUnrestPct = src.slightlyLowUnrestPct;
			d->m_lowUnrestPct = src.lowUnrestPct;
			d->m_reallyLowUnrestPct = src.reallyLowUnrestPct;
			d->m_initialUnrest = src.initialUnrest;
			d->m_minHumanCityTiberiumBonus = src.minHumanCityTiberiumBonus;
			d->m_maxHumanCityTiberiumBonus = src.maxHumanCityTiberiumBonus;
			d->m_alienCityTiberiumBonusPop = src.alienCityTiberiumBonusPop;
			d->m_alienCityTiberiumBonusPopThreshold = src.alienCityTiberiumBonusPopThreshold;
			break;
		}
		case Sage::BinaryKWMetaBodySpec::KW_BODY_TIBERIUM:
		{
			KWMetaTiberiumBodyModuleData *d = static_cast<KWMetaTiberiumBodyModuleData *>(md);
			d->m_slightlyLowTiberiumPct = src.slightlyLowTiberiumPct;
			d->m_lowTiberiumPct = src.lowTiberiumPct;
			d->m_reallyLowTiberiumPct = src.reallyLowTiberiumPct;
			break;
		}
		default:
			break;
	}
}

void bindMetaBehaviorModuleData(const Sage::BinaryModuleSpec &ms, ModuleData *md)
{
	if (!md || !ms.ext)
		return;
	const Sage::BinaryKWMetaModuleSpec &src = *static_cast<const Sage::BinaryKWMetaModuleSpec *>(ms.ext.get());
	switch (src.subKind)
	{
		case Sage::BinaryKWMetaModuleSpec::KW_MOD_LIFETIME_TURNS:
		{
			KWMetaGameLifetimeUpdateModuleData *d = static_cast<KWMetaGameLifetimeUpdateModuleData *>(md);
			d->m_lifeTimeTurns = std::max(1, src.lifeTimeTurns);
			break;
		}
		case Sage::BinaryKWMetaModuleSpec::KW_MOD_STRAT_BUTTON_INFO:
		{
			KWMetaGameStratButtonInfoModuleData *d = static_cast<KWMetaGameStratButtonInfoModuleData *>(md);
			d->m_metaGameDescription = src.metaGameDescription.c_str();
			d->m_metaGameTypeDescription = src.metaGameTypeDescription.c_str();
			for (const auto &pe : src.powers)
			{
				KWMetaGameStratButtonInfoModuleData::PowerEntry dst;
				dst.image = pe.image.c_str();
				dst.title = pe.title.c_str();
				dst.description = pe.description.c_str();
				dst.typeDescription = pe.typeDescription.c_str();
				dst.metaGameOp = pe.metaGameOp;
				d->m_powers.push_back(std::move(dst));
			}
			break;
		}
		case Sage::BinaryKWMetaModuleSpec::KW_MOD_UPGRADE_AURA:
		{
			KWMetaUpgradeAuraBehaviorModuleData *d = static_cast<KWMetaUpgradeAuraBehaviorModuleData *>(md);
			for (const auto &ae : src.auras)
			{
				KWMetaUpgradeAuraBehaviorModuleData::AuraEntry dst;
				dst.radius = ae.radius;
				for (const std::string &s : ae.statusToSet)
					dst.statusToSet.push_back(AsciiString(s.c_str()));
				for (const std::string &s : ae.statusToClear)
					dst.statusToClear.push_back(AsciiString(s.c_str()));
				if (!ae.filter.empty())
					dst.filter.parseString(ae.filter.c_str());
				for (const std::string &u : ae.upgrades)
					dst.requiredUpgrades.push_back(AsciiString(u.c_str()));
				d->m_auras.push_back(std::move(dst));
			}
			break;
		}
	}
}

} // namespace KWMetaGameModules
