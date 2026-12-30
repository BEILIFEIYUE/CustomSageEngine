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


// RA3WeaponEffectNugget.cpp -- see RA3WeaponEffectNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#define DEFINE_DEATH_NAMES
#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingTemplate.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Weapon/CC3SpendStolenTiberiumNugget.h"
#include "GameLogic/RA3Weapon/CC3WeaponNuggets.h"
#include "GameLogic/RA3Weapon/RA3ActivateCircularDamageNugget.h"
#include "GameLogic/RA3Weapon/RA3ActivateLaserNugget.h"
#include "GameLogic/RA3Weapon/RA3ActivateLiftObjectNugget.h"
#include "GameLogic/RA3Weapon/RA3ActivateLinearDamageNugget.h"
#include "GameLogic/RA3Weapon/RA3ActivateStreamNugget.h"
#include "GameLogic/RA3Weapon/RA3AttachNugget.h"
#include "GameLogic/RA3Weapon/RA3AttributeModifierNugget.h"
#include "GameLogic/RA3Weapon/RA3DOTNugget.h"
#include "GameLogic/RA3Weapon/RA3DamageContainedNugget.h"
#include "GameLogic/RA3Weapon/RA3DamageNugget.h"
#include "GameLogic/RA3Weapon/RA3FireOnObjectsNugget.h"
#include "GameLogic/RA3Weapon/RA3GrapplingHookNugget.h"
#include "GameLogic/RA3Weapon/RA3InformTargetNugget.h"
#include "GameLogic/RA3Weapon/RA3LeechHealthDamageNugget.h"
#include "GameLogic/RA3Weapon/RA3LeechPercentMaxHealthDamageNugget.h"
#include "GameLogic/RA3Weapon/RA3LineDamageNugget.h"
#include "GameLogic/RA3Weapon/RA3MetaImpactNugget.h"
#include "GameLogic/RA3Weapon/RA3ParalyzeNugget.h"
#include "GameLogic/RA3Weapon/RA3ProjectileNugget.h"
#include "GameLogic/RA3Weapon/RA3ReportWeaponFiredStatNugget.h"
#include "GameLogic/RA3Weapon/RA3SecondaryDamageNugget.h"
#include "GameLogic/RA3Weapon/RA3SlavesAttackNugget.h"
#include "GameLogic/RA3Weapon/RA3SpecialPowerNugget.h"
#include "GameLogic/RA3Weapon/RA3StripMaxHealthPercentNugget.h"
#include "GameLogic/RA3Weapon/RA3SuppressionNugget.h"
#include "GameLogic/RA3Weapon/RA3TintObjectsNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponOCLNugget.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

/// (DELAY_VICTIMS) the nugget whose victims are being fixed (s_ra3FixOut) or handed on (s_ra3FixIn)
static const RA3WeaponEffectNugget *s_ra3FixNugget = nullptr;
static std::vector<RA3FixedVictim> *s_ra3FixOut = nullptr;
static const std::vector<RA3FixedVictim> *s_ra3FixIn = nullptr;

//-------------------------------------------------------------------------------------------------
// the switches of the nuggets' ways
//-------------------------------------------------------------------------------------------------
static Bool switchOn(const char *old)
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// a Red Alert 3 game of rules 4 with GGC_RA3_NUGGET_FRAMES_OLD not 1: the nuggets' times as the original's frames
Bool RA3WeaponEffectNugget::nuggetFramesOn() { return switchOn(GGC_LOGIC_ENV("GGC_RA3_NUGGET_FRAMES_OLD")); }
Bool RA3WeaponEffectNugget::testTypeOn() { return switchOn(GGC_LOGIC_ENV("GGC_RA3_NUGGET_TESTTYPE_OLD")); }
Bool RA3WeaponEffectNugget::powerNuggetOn() { return switchOn(GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD")); }
/// (NUG-3 / M-47) Crush Puppies' LeechPercentMaxHealthDamageNugget runs
Bool RA3WeaponEffectNugget::leechCrushOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LEECHCRUSH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
Bool RA3WeaponEffectNugget::forbiddenUpgradesOn() { return switchOn(GGC_LOGIC_ENV("GGC_RA3_FORBIDDEN_UPG_OLD")); }
/// (DELAY_VICTIMS) a delayed nugget's victims are fixed at the hit
Bool RA3WeaponEffectNugget::delayVictimsOn() { return switchOn(GGC_LOGIC_ENV("GGC_RA3_DELAY_VICTIMS_OLD")); }
/// (DELAY_RECORD) and their records whole (the amount, the throw; a KillObjectFilter's kill then)
Bool RA3WeaponEffectNugget::delayRecordOn() { return delayVictimsOn() && switchOn(GGC_LOGIC_ENV("GGC_RA3_DELAY_RECORD_OLD")); }
/// (DELAY_RECORD_PHASE) delivered at F+T+1's segment 1 (RA3WeaponTemplateStore::ra3DeliverRecords), not at F+T's end
Bool RA3WeaponEffectNugget::delayRecordPhaseOn() { return delayRecordOn() && switchOn(GGC_LOGIC_ENV("GGC_RA3_DELAY_RECORD_PHASE_OLD")); }
Bool RA3WeaponEffectNugget::nuggetLog()
{
	static const Bool on = getenv("GGC_RA3_NUGGET_LOG") != nullptr && getenv("GGC_RA3_NUGGET_LOG")[0] == '1';
	return on;
}

static bool logEffects()
{
	// GGC_RA3_EFFECTS=1: every weapon that runs its nuggets, in the log
	static const bool on = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
// made from the compiled data
//-------------------------------------------------------------------------------------------------
static std::vector<RA3WeaponEffectNugget *> &allNuggets()
{
	static std::vector<RA3WeaponEffectNugget *> s_all;
	return s_all;
}

/// the original's factory table (0x78BD70 / 0x7A1450): the nuggets the games' data uses. The others it knows (DamageAndSpawn,
/// ContainedObjectAttack, InformationWarfare, LuaEvent, ScatterProjectile, SeedTiberium, TerrainCrater), and any it does not, are
/// a bare nugget: it does nothing, but still counts when targets are chosen
static RA3WeaponEffectNugget *newNugget(UnsignedInt typeId)
{
	switch (typeId)
	{
		case 0xC0F53E99u: return new RA3DamageNugget;
		case 0x87C7BDCCu: return new RA3ProjectileNugget;
		case 0xF4A6ADA7u: return new RA3SuppressionNugget;
		case 0x4280E5F8u: return new RA3InformTargetNugget;
		case 0xAF4289FBu: return new RA3MetaImpactNugget;
		case 0xC6067C3Fu: return new RA3WeaponOCLNugget;
		case 0xE96034A2u: return new RA3ActivateLaserNugget;
		case 0xE3C2D15Bu: return new RA3AttributeModifierNugget;
		case 0x0A19EADBu: return new RA3ParalyzeNugget;
		case 0xDA74D739u: return new RA3TintObjectsNugget;
		case 0x5BE957A9u: return new RA3SpecialPowerNugget;
		case 0x938727A3u: return new RA3SecondaryDamageNugget;
		case 0x7814DAF0u: return new RA3FireOnObjectsNugget;
		case 0xEFAF6340u: return new RA3LineDamageNugget;
		case 0x2255AED4u: return new RA3AttachNugget;
		case 0x929B5398u: return new RA3DamageContainedNugget;
		case 0xA514E7A2u: return new RA3ActivateLiftObjectNugget;
		case 0x36EFB80Fu: return new RA3LeechPercentMaxHealthDamageNugget;
		case 0xDC3BAC7Fu: return new RA3ActivateLinearDamageNugget;
		case 0x63D90F36u: return new RA3ReportWeaponFiredStatNugget;
		case 0x80BA8A54u: return new RA3ActivateStreamNugget;
		case 0xB976DC1Fu: return new RA3SlavesAttackNugget;
		case 0x60AF0859u: return new RA3StripMaxHealthPercentNugget;
		case 0x8CAB3F5Bu: return new RA3ActivateCircularDamageNugget;
		case 0xEF267A3Eu: return new RA3LeechHealthDamageNugget;
		case 0x4127F7E0u: return new RA3GrapplingHookNugget;
		case 0xEFBB5226u: return new RA3DOTNugget;
		case 0xFF7B0869u: return new CC3SpendStolenTiberiumNugget;
		case 0x24575E0Bu: return new CC3ContainedObjectAttackNugget;
		case 0xF64222BEu: return new CC3ScatterProjectileNugget;
		case 0x3A4D3175u: return new CC3InformationWarfareNugget;
		case 0x04055958u: return Sage::kwMetaGameWorldOn() ? new KWMetaGameOperationNugget : new RA3WeaponEffectNugget;
		default: return new RA3WeaponEffectNugget;
	}
}

RA3WeaponEffectNugget *RA3WeaponEffectNugget::create(const Sage::BinaryRA3NuggetSpec &spec)
{
	RA3WeaponEffectNugget *n = newNugget(spec.typeId);
	allNuggets().push_back(n);
	n->m_acts = spec.acts ? TRUE : FALSE;
	n->m_alwaysLegal = spec.alwaysLegal ? TRUE : FALSE;
	n->m_requiresUpgrade = spec.requiresUpgrade ? TRUE : FALSE;
	for (const std::string &name : spec.requiredUpgrades)
		n->m_requiredUpgradeNames.push_back(AsciiString(name.c_str()));
	for (const std::string &name : spec.requiredStatuses)
		n->m_requiredStatuses.push_back(AsciiString(name.c_str()));
	for (const std::string &name : spec.forbiddenUpgrades)
		n->m_forbiddenUpgradeNames.push_back(AsciiString(name.c_str()));
	n->m_forbiddenLeechHeld = spec.forbiddenLeechHeld ? TRUE : FALSE;
	if (!spec.filter.empty())
		n->m_specialObjectFilter.parseString(spec.filter.c_str());
	if (spec.effect.hasTestType)
	{
		n->m_hasPartitionFilterTestType = TRUE;
		n->m_partitionFilterTestType = spec.effect.testType;
	}
	if (spec.delayMs > 0)
	{
		n->m_delay = SageBinaryBinder::msToFramesDuration((UnsignedInt)spec.delayMs);
		if (n->m_delay == 0)
			n->m_delay = 1;
		n->m_delayFrames = spec.delayFrames;
	}
	n->m_damageSpeed = spec.damageSpeed;
	n->bind(spec.effect);
	return n;
}

void RA3WeaponEffectNugget::deleteAll()
{
	for (RA3WeaponEffectNugget *n : allNuggets())
		delete n;
	allNuggets().clear();
}

void RA3WeaponEffectNugget::bindDamageType(const std::string &name, DamageType &dst)
{
	if (name.empty())
		return;
	const Int bit = DamageTypeFlags::getSingleBitFromName(name.c_str());
	if (bit >= 0)
		dst = (DamageType)bit;
}

void RA3WeaponEffectNugget::bindDeathType(const std::string &name, DeathType &dst)
{
	if (name.empty())
		return;
	for (Int i = 0; TheDeathNames[i] != nullptr; ++i)
	{
		if (stricmp(name.c_str(), TheDeathNames[i]) == 0)
		{
			dst = (DeathType)i;
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// its upgrades
//-------------------------------------------------------------------------------------------------
void RA3WeaponEffectNugget::resolveUpgrades() const
{
	if (m_upgradesResolved)
		return;
	m_upgradesResolved = TRUE;
	for (const AsciiString &name : m_requiredUpgradeNames)
		if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr)
			m_requiredUpgrades.push_back(u);
	for (const AsciiString &name : m_forbiddenUpgradeNames)
	{
		if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr)
			m_forbiddenUpgrades.push_back(u);
		else if (logEffects())
			fprintf(stderr, "[ra3effects] ForbiddenUpgrade %s: no such upgrade (it forbids nothing)\n", name.str());
	}
}

/// whether the object, or its player, has one of them; no object: no
static Bool holdsOne(const std::vector<const RA3UpgradeTemplate *> &upgrades, const Object *source)
{
	if (source == nullptr)
		return FALSE;
	const Player *player = source->getControllingPlayer();
	for (const RA3UpgradeTemplate *u : upgrades)
		if (RA3ObjectExtension::hasUpgrade(source, u) || (player != nullptr && RA3Player::of(player)->hasRA3UpgradeComplete(u)))
			return TRUE;
	return FALSE;
}

Bool RA3WeaponEffectNugget::requiredUpgradeHeld(const Object *source) const
{
	// (Kane's Wrath 1.2: 637503, +116, 4B9B3C) the shooter, if there is one, has every status of RequiredObjectStatus
	if (source != nullptr)
		for (const AsciiString &status : m_requiredStatuses)
			if (!RA3WeaponStatuses::isOn(source, status.str()))
				return FALSE;
	if (!m_requiresUpgrade)
		return TRUE;
	resolveUpgrades();
	return holdsOne(m_requiredUpgrades, source);
}

Bool RA3WeaponEffectNugget::forbiddenUpgradeHeld(const Object *source) const
{
	if (m_forbiddenUpgradeNames.empty() || !forbiddenUpgradesOn() || (m_forbiddenLeechHeld && !leechCrushOn()))
		return FALSE;
	resolveUpgrades();
	return holdsOne(m_forbiddenUpgrades, source);
}

Bool RA3WeaponEffectNugget::antiMaskTakes(const RA3WeaponTemplate *weapon, const Object *victim) const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UPGNUG_ANTI_OLD");
	if (m_requiresUpgrade && m_delay == 0 && old != nullptr && old[0] == '1')
		return RA3WeaponSet::antiMaskTakes(WEAPON_ANTI_GROUND, victim, 0);
	return RA3WeaponSet::antiMaskTakes(weapon->getAntiMask(), victim, weapon->getForbiddenAntiMask());
}

//-------------------------------------------------------------------------------------------------
// whom it may target
//-------------------------------------------------------------------------------------------------
RA3WeaponEffectNugget::Say RA3WeaponEffectNugget::byFilter(const RA3ObjectFilter &filter, const Object *victim, const Object *source)
{
	return filter.isSet() && !filter.matches(victim, source) ? SAY_REFUSES : SAY_ACCEPTS;
}

//-------------------------------------------------------------------------------------------------
// Red Alert 3's landing
//-------------------------------------------------------------------------------------------------
Bool RA3WeaponEffectNugget::landsOwn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NUGGET_LAND_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

Bool RA3WeaponEffectNugget::givesWordBack()
{
	return Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RAU_VICTIM_WORD_OLD"));
}

Bool RA3WeaponEffectNugget::keepsWord()
{
	return landsOwn() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_REQUEST_VICTIM_OLD")) && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_SHOT_WORD_OLD"));
}

/// 75BA40, 725BA0 (E1): the request's word for how it is asked: 1 a forced attack, 3 an estimate. Both pass over the weapon's RadiusDamageAffects
/// (6F9410, bit 0), only 1 over the relationships of a nugget's filter (78CDE0). GGC_RA3_ESTIMATE_SIDES_OLD=1: an estimate as a forced attack
static Bool s_estimates = FALSE;
struct EstimateScope
{
	const Bool before;
	EstimateScope() : before(s_estimates) { s_estimates = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_ESTIMATE_SIDES_OLD")); }
	~EstimateScope() { s_estimates = before; }
};

const Object *RA3WeaponEffectNugget::attackerOf(const RA3WeaponHitContext &hit)
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	const Object *shooter = TheGameLogic->findObjectByID(RA3WeaponVictims::creditOf(source, hit.sourceID));
	return shooter != nullptr ? shooter : source;
}

/** 777200, 71A110 (E1): of its upgrades and its player's none is forbidden and every one of RequiredUpgrade is there; with either list no
	* one's shot has them */
Bool RA3WeaponEffectNugget::upgradesHeld(const Object *source) const
{
	if (forbiddenUpgradeHeld(source) || !requiredUpgradeHeld(source))
		return FALSE;
	for (const RA3UpgradeTemplate *u : m_requiredUpgrades)
		if (!holdsOne(std::vector<const RA3UpgradeTemplate *>(1, u), source))
			return FALSE;
	return TRUE;
}

/** 713950 (E1): not itself without SELF; none like it on its side with NOT_SIMILAR; a projectile only with PROJECTILES (0x80; no weapon of
	* the data has it: no blast hurts a shot); nothing in the air with NOT_AIRBORNE. Then a mine that stands there, a TARGETABLE thing and,
	* for a weapon with IGNORE_WALL_RELATIONSHIP, a wall; any other by its side, unless it is a forced attack. (Not here: 0x100
	* SAME_HEIGHT_ONLY, not in the data.) SCRIPT_TARGETABLE: what a map's script made targetable too (the object's +1136, 75CC80: bit 0x10; E1 +
	* E2). GGC_RA3_SCRIPT_TARGETABLE_OLD=1: not */
Bool RA3WeaponEffectNugget::weaponTakes(const RA3WeaponTemplate &weapon, const Object *source, const Object *victim, Bool forced)
{
	const Int affects = weapon.getAffectsMask();
	if (source == victim && !(affects & WEAPON_AFFECTS_SELF))
		return FALSE;
	const Relationship side = source->getRelationship(victim);
	if ((affects & WEAPON_DOESNT_AFFECT_SIMILAR) && side == ALLIES && source->getTemplate()->isEquivalentTo(victim->getTemplate()))
		return FALSE;
	const Int PROJECTILES = 0x80;
	if (victim->isKindOf(KINDOF_PROJECTILE) && !(affects & PROJECTILES))
		return FALSE;
	if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->isAirborneTarget())
		return FALSE;
	if (forced || (victim->isKindOf(KINDOF_MINE) && victim->isKindOf(KINDOF_IMMOBILE)))
		return TRUE;
	const char *scriptOld = GGC_LOGIC_ENV("GGC_RA3_SCRIPT_TARGETABLE_OLD");
	if (victim->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE) && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() &&
			!(scriptOld != nullptr && scriptOld[0] == '1'))
		return TRUE;
	static const Int s_targetable = RA3GameObjectTemplate::kindOfBit("TARGETABLE");
	const RA3GameObjectTemplate &its = RA3GameObjectTemplate::of(victim->getTemplate());
	if (its.hasKindOfBit(s_targetable) || (weapon.isRA3IgnoreWallRelationship() &&
			(its.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_PIECE) || its.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_HUB))))
		return TRUE;
	return (affects & (side == ALLIES ? WEAPON_AFFECTS_ALLIES : side == ENEMIES ? WEAPON_AFFECTS_ENEMIES : WEAPON_AFFECTS_NEUTRALS)) != 0;
}

/// (6E6BE0, E1 + E2: C24238's +208) a prop's body has no dome's number but 999999 of its own. GGC_RA3_PROP_DOME_OLD=1, and the other games: it is as
/// any other
static Bool standsApart(const Object *obj)
{
	return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_PROP_DOME_OLD")) && dynamic_cast<const RA3PropBody *>(obj->getBodyModule()) != nullptr;
}

/// 6E24C0 (E1): a dome is between them. Never for a prop that does the harm; and whoever else does it, always for a prop that is hit, its number being
/// nobody's, dome or not. GGC_RA3_PROP_NEVER_HIT_OLD=1: that one as any other
static Bool domeBetween(const Object *shooter, const Object *victim)
{
	if (!standsApart(shooter) && standsApart(victim) && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_PROP_NEVER_HIT_OLD")))
		return TRUE;
	return !standsApart(shooter) && RA3EncloseUpdate::zonesOn() && RA3EncloseUpdate::zoneOf(shooter) != RA3EncloseUpdate::zoneOf(victim);
}

/** 78CDE0 (E1), then the kind's own: its upgrades; no shooter: anyone; its SpecialObjectFilter, ForbiddenTargetObjectStatus and
	* ForbiddenTargetModelCondition (one filter here); not one in another dome's zone than the shooter (6E24C0); what the weapon can target
	* (7138F0) and whom it affects */
Bool RA3WeaponEffectNugget::takes(const RA3WeaponHitContext &hit, const Object *victim) const
{
	const Object *shooter = attackerOf(hit);
	if (victim == nullptr || !upgradesHeld(shooter))
		return FALSE;
	if (shooter == nullptr)
		return TRUE;
	const Bool ignoreRel = hit.isForcedAttack && !s_estimates && RA3WeaponSet::ra3ForceAttackFriendOn() && m_specialObjectFilter.getRA3Relationships() != 0;
	if (m_specialObjectFilter.isSet() && !m_specialObjectFilter.matches(victim, shooter, ignoreRel))
		return FALSE;
	if (domeBetween(shooter, victim))
		return FALSE;
	const char *antiOld = GGC_LOGIC_ENV("GGC_RA3_AREAANTI_OLD");
	if (hit.weapon != nullptr && ((!(antiOld != nullptr && antiOld[0] == '1') && !RA3DrawnShot::isOf(hit.weapon) && !antiMaskTakes(hit.weapon, victim)) ||
			!weaponTakes(*hit.weapon, shooter, victim, hit.isForcedAttack)))
		return FALSE;
	const RA3DrawnShot::Asks asks(RA3DrawnShot::isOf(hit.weapon));
	return legalAgainst(shooter, victim, hit.warheadDepth, hit.isForcedAttack);
}

/// 7D7B30, 7D1670 (E1): not a place in another dome's zone than the shooter, unless the weapon has IGNORE_ENCLOSURE_CHECK, or a prop does it; and its
/// upgrades
Bool RA3WeaponEffectNugget::takesPlace(const RA3WeaponHitContext &hit) const
{
	const Object *shooter = attackerOf(hit);
	if (shooter == nullptr)
		return TRUE;
	if (hit.impactPos != nullptr && !(hit.weapon != nullptr && hit.weapon->isRA3IgnoreEnclosure()) && RA3EncloseUpdate::zonesOn() &&
			!standsApart(shooter) && RA3EncloseUpdate::placeInOtherZone(shooter, *hit.impactPos))
		return FALSE;
	return upgradesHeld(shooter);
}

void RA3WeaponEffectNugget::land(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (m_delay != 0 || spreads())
	{
		queue(hit);
		if (victim != nullptr)
			afterStrike(hit, victim);
		return;
	}
	if (s_ra3FixIn != nullptr)	// (a delayed nugget is handing on its victims: this one is another's)
		s_ra3FixNugget = this;
	if (victim != nullptr)
	{
		strikeObject(hit, victim);
		afterStrike(hit, victim);
	}
	else
		strikePlace(hit);
}

Real RA3WeaponEffectNugget::estimateAll(const RA3WeaponTemplate *weapon, const std::vector<const RA3WeaponEffectNugget *> &nuggets,
	const Object *source, const Object *victim, const WeaponBonus &bonus)
{
	RA3WeaponHitContext hit;
	hit.weapon = weapon;
	hit.sourceID = source != nullptr ? source->getID() : INVALID_ID;
	hit.primaryVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
	hit.isForcedAttack = TRUE;
	hit.impactPos = victim != nullptr ? victim->getPosition() : nullptr;
	hit.bonus = &bonus;
	const EstimateScope estimates;
	Real all = 0.0f;
	if (victim != nullptr)
		for (const RA3WeaponEffectNugget *n : nuggets)
			all += n->estimate(hit, victim);
	return all;
}

RA3NuggetTargetVerdict RA3WeaponEffectNugget::evaluateTarget(const Object *source, const Object *victim, Int depth, Bool isForced) const
{
	if (!countsAsAttack())
		return RA3_NUGGET_NOT_ATTACK;
	if (m_alwaysLegal)
		return RA3_NUGGET_LEGAL;
	// the shooter, or its player, has its upgrades (no shooter: not legal), and (NUG-10: 777200) none it forbids
	if (landsOwn() ? !upgradesHeld(source) : !requiredUpgradeHeld(source))
		return RA3_NUGGET_ILLEGAL;
	// no shooter: legal
	if (source == nullptr)
		return RA3_NUGGET_LEGAL;
	const Bool ignoreRel = isForced && !s_estimates && RA3WeaponSet::ra3ForceAttackFriendOn() && m_specialObjectFilter.getRA3Relationships() != 0;
	if (m_specialObjectFilter.isSet() && !m_specialObjectFilter.matches(victim, source, ignoreRel))
		return RA3_NUGGET_ILLEGAL;
	return legalAgainst(source, victim, depth, isForced) && targetsFrom(source, victim) ? RA3_NUGGET_LEGAL : RA3_NUGGET_ILLEGAL;
}

//-------------------------------------------------------------------------------------------------
// the shot lands
//-------------------------------------------------------------------------------------------------
Bool RA3WeaponEffectNugget::allowTarget(const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *victim, const Object *source,
	Int depth, Bool isForced)
{
	if (nuggets.empty())
		return TRUE;
	for (const RA3WeaponEffectNugget *n : nuggets)
		if (n->evaluateTarget(source, victim, depth, isForced) == RA3_NUGGET_LEGAL)
			return TRUE;
	return FALSE;
}

Bool RA3WeaponEffectNugget::allowEstimated(const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *victim, const Object *source)
{
	if (nuggets.empty())
		return TRUE;
	if (victim == nullptr || (source != nullptr && domeBetween(source, victim)))
		return FALSE;
	const Bool before = s_estimates;
	s_estimates = TRUE;
	const Bool allowed = allowTarget(nuggets, victim, source, 0, TRUE);
	s_estimates = before;
	return allowed;
}

Bool RA3WeaponEffectNugget::allRefuse(const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *victim, const Object *source, Int depth)
{
	Bool refused = FALSE;
	for (const RA3WeaponEffectNugget *n : nuggets)
	{
		if (!n->m_acts || n->m_requiresUpgrade)
			continue;
		const Say say = n->sayAbout(victim, source, depth);
		if (say == SAY_ACCEPTS)
			return FALSE;
		refused |= say == SAY_REFUSES;
	}
	return refused;
}

/** (BITE_SPLIT) in the data (SDK XML, E2): the dog's AlliedScoutInfantryMaul (Paralyze, Damage 1.0 BITTEN, AttributeModifier + its
	* warhead), the Terror Drone's SovietScoutVehicleAntiInfantryWeapon (Paralyze, a Damage of 0.5 s, AttributeModifier + its warhead:
	* the same way, 75A5D0 runs a weapon's nuggets as it is fired and asks nothing of which weapon it is, E1); the other ProjectileSelf weapons have a warhead (and InformTarget) alone */
Bool RA3WeaponEffectNugget::splits(const std::vector<const RA3WeaponEffectNugget *> &nuggets)
{
	Bool warhead = FALSE, other = FALSE;
	for (const RA3WeaponEffectNugget *n : nuggets)
	{
		if (!n->m_acts)
			continue;
		if (n->isProjectile())
			warhead = TRUE;
		else if (!n->isInformTarget())
			other = TRUE;
	}
	return warhead && other;
}

Bool &RA3WeaponEffectNugget::largeBlastSeen()
{
	static Bool s_seen = FALSE;
	return s_seen;
}

/// each shot has a request of its own
struct LargeBlastScope
{
	const Bool before;
	LargeBlastScope() : before(RA3WeaponEffectNugget::largeBlastSeen()) { RA3WeaponEffectNugget::largeBlastSeen() = FALSE; }
	~LargeBlastScope() { RA3WeaponEffectNugget::largeBlastSeen() = before; }
};

Bool RA3WeaponEffectNugget::runAll(const RA3WeaponTemplate *weapon, const std::vector<const RA3WeaponEffectNugget *> &nuggets, const SageFXList *impactFX,
	const RA3WeaponHitContext &hit)
{
	if (impactFX == nullptr && std::none_of(nuggets.begin(), nuggets.end(), [](const RA3WeaponEffectNugget *n) { return n->m_acts != FALSE; }))
		return FALSE;
	if (logEffects())
		fprintf(stderr, "[ra3effects] frame %u %s: source %u victim %u depth %d, %d nuggets\n", TheGameLogic->getFrame(),
			weapon->getName().str(), (unsigned)hit.sourceID, (unsigned)hit.primaryVictimID, hit.warheadDepth, (int)nuggets.size());
	// (BITE_SPLIT) a ProjectileSelf weapon's split flight: at the fire its nuggets but the ProjectileNuggets (1), at the landing
	// those alone (2); this weapon's own run only (depth 0, taken once)
	const Int split = hit.warheadDepth == 0 ? RA3BezierProjectileUpdate::ra3TakeSplitPhase(weapon) : 0;
	// 75A5D0, 714170 (E1): on the object the weapon affects, each of its nuggets that takes it; what the weapon does not affect, or no
	// object, is a shot at the place. (Its other steps, the FX, the scatter and the ones that lose their target, are the weapon's)
	RA3WeaponHitContext at = hit;
	Object *target = nullptr;
	Coord3D where;
	const LargeBlastScope blastScope;
	const Bool own = landsOwn();
	// 75AB30 to 75AB7A, 75AB94 to 75ABC9 (E2): the word is read anew for each nugget, so after a damage nugget with a Radius those behind it act on the
	// last one its blast came to, not on the target; at a place the next blast passes that one over. The original's, kept. 714170 (a straight shot)
	// names its target anew each time. GGC_RA3_REQUEST_VICTIM_OLD=1: each on the target
	ObjectID mine = hit.primaryVictimID;
	ObjectID &named = hit.victimWord != nullptr ? *hit.victimWord : mine;		// (SHOT_WORD: the shot's, when it hands its nuggets over one by one)
	at.victimWord = own && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_REQUEST_VICTIM_OLD")) ? &named : nullptr;
	const Bool straight = hit.primaryVictimID != INVALID_ID && RA3StraightShot::target() == hit.primaryVictimID;
	if (own)
	{
		const Object *shooter = attackerOf(hit);
		if (shooter == nullptr)
			return TRUE;
		target = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
		if (at.impactPos == nullptr && target != nullptr)
		{
			where = *target->getPosition();
			at.impactPos = &where;
		}
		if (target != nullptr && !weaponTakes(*weapon, shooter, target, hit.isForcedAttack))
			target = nullptr;
		// RAM_REFUSED (714170, E1 + E2: 7141A9) a straight shot at one the weapon does not affect does nothing at all. (Red Alert 3's data: the Emperor's
		// rush alone affects ENEMIES only.) GGC_RA3_RAM_REFUSED_OLD=1: it was a shot at the place
		if (target == nullptr && straight && hit.warheadDepth == 0 && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RAM_REFUSED_OLD")))
			return TRUE;
		if (target == nullptr)
			at.primaryVictimID = INVALID_ID;
	}
	const Bool onObject = target != nullptr;
	for (const RA3WeaponEffectNugget *n : nuggets)
	{
		if (!n->m_acts)
			continue;
		if (split != 0 && (split == 1) == (n->isProjectile() != FALSE))
			continue;
		if (own && !n->isProjectile())
		{
			if (onObject && straight)
				named = hit.primaryVictimID;
			else if (onObject && at.victimWord != nullptr && named != at.primaryVictimID)
			{
				target = TheGameLogic->findObjectByID(named);
				at.primaryVictimID = named;
			}
			if (onObject && target == nullptr)
				continue;
			if (target != nullptr ? n->takes(at, target) : n->takesPlace(at))
				n->land(at, target);
			else if (logEffects())
				fprintf(stderr, "[ra3effects] frame %u %s: its %s nugget does not take %s\n", TheGameLogic->getFrame(),
					weapon->getName().str(), n->getTypeName(), target != nullptr ? target->getTemplate()->getName().str() : "the place");
			continue;
		}
		const Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (n->forbiddenUpgradeHeld(source))
		{
			if (logEffects())
				fprintf(stderr, "[ra3effects] frame %u %s: its %s nugget is forbidden by an upgrade\n", TheGameLogic->getFrame(),
					weapon->getName().str(), n->getTypeName());
			continue;
		}
		if (!n->requiredUpgradeHeld(source))
			continue;
		// (SHOCK_TARGET_GATE; R52TC-4, 714170 / 7141CC, E3 + E2) a straight shot at an object (RA3StraightShot: the ram's first
		// contact): a nugget that refuses the direct target is not run at all, so the King Oni ramming a vehicle throws no
		// infantry beside it (its MetaImpact takes INFANTRY alone). GGC_RA3_SHOCK_TARGET_GATE_OLD=1: run, as before
		if (hit.warheadDepth == 0 && hit.primaryVictimID != INVALID_ID && RA3StraightShot::target() == hit.primaryVictimID && RA3StraightShot::gateOn())
		{
			const Object *direct = TheGameLogic->findObjectByID(hit.primaryVictimID);
			if (direct != nullptr && !n->m_requiresUpgrade && n->sayAbout(direct, source, 0) == SAY_REFUSES)
			{
				if (logEffects())
					fprintf(stderr, "[ra3effects] frame %u %s: its %s nugget refuses the straight shot's target %u: not run (714170)\n",
						TheGameLogic->getFrame(), weapon->getName().str(), n->getTypeName(), (unsigned)hit.primaryVictimID);
				continue;
			}
		}
		n->run(hit);
	}
	if (impactFX != nullptr && split != 2 && hit.impactPos != nullptr)
		SageFXList::doFXPos(impactFX, hit.impactPos);
	return TRUE;
}

void RA3WeaponEffectNugget::fireAll(const RA3WeaponTemplate *weapon, const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *source,
	Object *victim, const Coord3D *targetPos, const WeaponBonus &bonus)
{
	if (weapon == nullptr || source == nullptr)
		return;
	for (const RA3WeaponEffectNugget *n : nuggets)
		if (n->m_acts && !n->forbiddenUpgradeHeld(source) && n->requiredUpgradeHeld(source))
			n->onWeaponFired(weapon, source, victim, targetPos, bonus);
}

void RA3WeaponEffectNugget::run(const RA3WeaponHitContext &hit) const
{
	if (m_delay != 0 || spreads())
	{
		queue(hit);
		return;
	}
	if (s_ra3FixIn != nullptr)	// (a delayed nugget is handing on its victims: this one is another's)
		s_ra3FixNugget = this;
	executeOnImpact(hit);
}

//-------------------------------------------------------------------------------------------------
// its delay (DelayTimeSeconds, ShockwaveDelaySeconds)
//-------------------------------------------------------------------------------------------------
/// the hit as a delayed nugget sees it: no intended object, no warhead nesting
static RA3WeaponHitContext delayedHit(const RA3WeaponHitContext &hit, const Coord3D *pos)
{
	RA3WeaponHitContext at;
	at.weapon = hit.weapon;
	at.firedWeapon = hit.firedWeapon;
	at.sourceID = hit.sourceID;
	at.primaryVictimID = hit.primaryVictimID;
	at.impactPos = pos;
	at.bonus = hit.bonus;
	at.isForcedAttack = RA3WeaponEffectNugget::landsOwn() && hit.isForcedAttack;
	at.victimWord = hit.victimWord;
	return at;
}

/** (75B78B: a DamageNugget's trunc(15 x s) frames; 74310F: a MetaImpact's ceil) its record in the WeaponStore's queue; 0 frames: at
	* once. GGC_RA3_NUGGET_FRAMES_OLD=1 or not rules 4: its milliseconds rounded up, as before */
void RA3WeaponEffectNugget::queue(const RA3WeaponHitContext &hit) const
{
	Coord3D pos;
	if (hit.impactPos)
		pos = *hit.impactPos;
	else if (const Object *victim = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr)
		pos = *victim->getPosition();
	else
		return;
	const UnsignedInt frames = m_delayFrames >= 0 && nuggetFramesOn() ? (UnsignedInt)m_delayFrames : m_delay;
	if (nuggetLog())
		fprintf(stderr, "[nugget] frame %u delayed %s of %s: %u frames%s\n", TheGameLogic->getFrame(), getTypeName(), hit.weapon->getName().str(),
			frames, frames == 0 ? " (at once)" : "");
	if (frames == 0 && !spreads())
	{
		if (hit.sourceID != INVALID_ID)
			executeOnImpact(delayedHit(hit, &pos));
		return;
	}
	TheWeaponStore->setDelayedDamage(hit.weapon, &pos, TheGameLogic->getFrame() + frames, hit.sourceID, hit.primaryVictimID, *hit.bonus);
	TheRA3WeaponStore->ra3SetLastDelayedNugget(this, hit.firedWeapon);
	fixVictims(hit, pos);
	if (spreads())
		TheRA3WeaponStore->ra3SpreadLastRecord([&](const RA3FixedVictim &victim) { return spreadOf(hit, victim, frames); });
}

/// GGC_RA3_DAMAGE_SPEED_OLD=1: all at once. (It is by the records of their bodies: with one of the DELAY_RECORD switches at 1 too, all at once)
Bool RA3WeaponEffectNugget::spreads() const
{
	return m_damageSpeed > 0.0f && fixesVictims() && delayRecordPhaseOn() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DAMAGE_SPEED_OLD"));
}

/** 75B330 (75B81A to 75B87B, E1 + E2): how many whole frames after `frames` its record is due: its way from the shooter through DamageSpeed is added
	* to the frames of its delay. The original's oddity, kept: every other speed is made one of a frame first, this one is not, so 800 a second is 800
	* a frame there, and all within 800 have it in the frame after the hit (78E360 deals no record in its own) */
UnsignedInt RA3WeaponEffectNugget::spreadOf(const RA3WeaponHitContext &hit, const RA3FixedVictim &victim, UnsignedInt frames) const
{
	const Object *shooter = attackerOf(hit), *its = TheGameLogic->findObjectByID(victim.id);
	if (shooter == nullptr || its == nullptr)
		return 0;
	Coord3D way = *its->getPosition();
	way.sub(*shooter->getPosition());
	const Real due = static_cast<Real>(frames) + way.length() / m_damageSpeed;
	return static_cast<UnsignedInt>(due) - frames;
}

/// (DELAY_VICTIMS, DELAY_RECORD) whom the record just queued reaches, fixed now
void RA3WeaponEffectNugget::fixVictims(const RA3WeaponHitContext &hit, const Coord3D &pos) const
{
	if (!delayVictimsOn())
		return;
	std::vector<RA3FixedVictim> fixed;
	if (fixesVictims())
	{
		const RA3WeaponEffectNugget *wasNugget = s_ra3FixNugget;
		std::vector<RA3FixedVictim> *wasOut = s_ra3FixOut;
		s_ra3FixOut = &fixed;
		s_ra3FixNugget = this;
		executeOnImpact(delayedHit(hit, &pos));
		s_ra3FixOut = wasOut;
		s_ra3FixNugget = wasNugget;
	}
	TheRA3WeaponStore->ra3FixLastDelayed(fixed);
	// the records whole: delivered at F+T+1's segment 1 (RA3WeaponTemplateStore::ra3DeliverRecords); a KillObjectFilter's victims are killed as
	// they are met (7ADC50, E1: RA3MetaImpactNugget::hitBy); here, after all are recorded, only with GGC_RA3_SHOCK_WAVE_OLD=1
	if (delayRecordOn())
	{
		if (delayRecordPhaseOn())
			TheRA3WeaponStore->ra3MarkLastRecord();
		if (RA3WeaponVictims::ra3DelayRecordLog())
			for (const RA3FixedVictim &v : fixed)
				if (v.id != INVALID_ID)
					fprintf(stderr, "[delayrec] f%u record %s at the hit: victim %u %s, amount %.2f, throw %.3f %.3f %.3f\n",
						TheGameLogic->getFrame(), hit.weapon->getName().str(), (unsigned)v.id,
						v.rec == RA3FixedVictim::REC_DAMAGE ? "damage" : v.rec == RA3FixedVictim::REC_THROW ? "throw" :
						v.rec == RA3FixedVictim::REC_KILL ? "killed now" : v.rec == RA3FixedVictim::REC_REFUSED ? "refused" : "who only",
						v.amount, v.vel.x, v.vel.y, v.vel.z);
		for (const RA3FixedVictim &v : fixed)
			if (v.rec == RA3FixedVictim::REC_KILL)
				if (Object *victim = TheGameLogic->findObjectByID(v.id))
					if (!victim->isEffectivelyDead())
						victim->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	}
	if (nuggetLog())
	{
		Int n = 0;
		for (const RA3FixedVictim &v : fixed)
			n += v.id != INVALID_ID ? 1 : 0;
		fprintf(stderr, "[nugget] frame %u delayed %s of %s: %d victims fixed\n", TheGameLogic->getFrame(), getTypeName(), hit.weapon->getName().str(), (int)n);
	}
}

Bool RA3WeaponEffectNugget::isDelivering()
{
	return s_ra3FixIn != nullptr;
}

void RA3WeaponEffectNugget::deliver(const RA3WeaponHitContext &hit, const std::vector<RA3FixedVictim> *fixed) const
{
	if (hit.sourceID == INVALID_ID)	// must have a source
		return;
	s_ra3FixIn = fixed;
	s_ra3FixNugget = fixed != nullptr ? this : nullptr;
	executeOnImpact(hit);
	s_ra3FixIn = nullptr;
	s_ra3FixNugget = nullptr;
}

//-------------------------------------------------------------------------------------------------
// whom a landing shot reaches
//-------------------------------------------------------------------------------------------------
namespace RA3WeaponVictims
{

/** whose damage it is that a projectile does where it goes off (the request's second word, E1): of one on a curve (7B0420) its producer's,
	* else whose it was at the launch; of a bomb or a shell (7ABC50) the latter's; with him gone the projectile's own.
	* GGC_RA3_PROJECTILE_CREDIT_OLD=1, Command & Conquer 3: who launched it, gone or not */
ObjectID creditOf(Object *source, ObjectID sourceID)
{
	if (source == nullptr || !source->isKindOf(KINDOF_PROJECTILE))
		return sourceID;
	ProjectileUpdateInterface *flight = nullptr;
	for (BehaviorModule **module = source->getBehaviorModules(); *module != nullptr && flight == nullptr; ++module)
		flight = (*module)->getProjectileUpdateInterface();
	if (flight == nullptr)
		return sourceID;
	const ObjectID shooter = flight->projectileGetLauncherID();
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJECTILE_CREDIT_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return shooter;
	const ObjectID maker = source->getProducerID();
	if (RA3BezierProjectileUpdate::of(source) != nullptr && TheGameLogic->findObjectByID(maker) != nullptr)
		return maker;
	return TheGameLogic->findObjectByID(shooter) != nullptr ? shooter : sourceID;
}

/// whether the victim is within `arc` degrees about the shooter's facing (Red Alert 3's DamageArc, ShockWaveArc, EffectArc)
static Bool inArc(const Object *source, const Object *victim, Real arc, Bool inverted)
{
	if (arc >= 360.0f || !source)
		return TRUE;
	Coord3D d;
	d.x = victim->getPosition()->x - source->getPosition()->x;
	d.y = victim->getPosition()->y - source->getPosition()->y;
	if (d.x * d.x + d.y * d.y < 1e-6f)
		return !inverted;
	Real off = DETMATH_atan2f(d.y, d.x) - source->getOrientation();
	while (off > PI)
		off -= 2 * PI;
	while (off < -PI)
		off += 2 * PI;
	const Bool inside = fabsf(off) * 180.0f / PI <= arc * 0.5f;
	return inside != inverted;
}

/// whether the weapon's RadiusDamageAffects lets it reach `victim` (the targeted object always)
Bool weaponAffects(const RA3WeaponHitContext &hit, const Object *source, const Object *victim, const Object *primaryVictim)
{
	if (!source || victim == primaryVictim)
		return TRUE;
	const Int affects = hit.weapon->getAffectsMask();
	const Bool sameProducerSelf = RA3WeaponSet::ra3ForceAttackFriendOn()
		? (source->isKindOf(KINDOF_PROJECTILE) && source->getProducerID() == victim->getID())
		: (source->getProducerID() == victim->getID());
	if (victim == source || sameProducerSelf)
		return (affects & WEAPON_AFFECTS_SELF) != 0;
	if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->getID() != hit.primaryVictimID && victim->isAirborneTarget())
		return FALSE;
	const Relationship r = victim->getRelationship(source);
	if (r == ALLIES && (affects & WEAPON_DOESNT_AFFECT_SIMILAR) && source->getTemplate()->isEquivalentTo(victim->getTemplate()))
		return FALSE;
	if (hit.isForcedAttack)
		return TRUE;
	const Int required = r == ALLIES ? WEAPON_AFFECTS_ALLIES : r == ENEMIES ? WEAPON_AFFECTS_ENEMIES : WEAPON_AFFECTS_NEUTRALS;
	return (affects & required) != 0;
}

/// (rules 4, round 24 D 24.8 (b) change 3) how far a point is from an object with Red Alert 3 shapes: from its nearest
/// shape's bounding sphere, each shape where it is (its offset turning with its object); without shapes distSqr as it
/// came (the partition's, from its bounding sphere)
static Real ra3ShapeExactDist( GeometryType type, Real height, Real major, Real minor, Real ox, Real oy, Real oz,
	const Object *victim, const Coord3D *pos );
static Real ra3ShapeSpheresDistSqr( const Object *victim, const Coord3D *pos );

Real ra3ShapeDistSqr( const Object *victim, const Coord3D *pos, Real distSqr )
{
	const GeometryInfo &g = victim->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	// (rules 4, round 25 D section 8 (b) step 1, with the contact points) a victim that takes contact points (a STRUCTURE,
	// IMMOBILE, or one with points: ra3PickContactPoint) is also measured to its shapes themselves (a box's or a
	// cylinder's nearest point, a sphere's surface) and the nearer of that and the spheres about their middles counts: a
	// shot that ends 1 inside its roof is within its own blast (antimask: the bombing run's 5 on the power plant's
	// cylinder top was 5.1 out); elsewhere the spheres as before (mirv's barracks). Red Alert 3 takes no victim and no amount by
	// this: whom it reaches is 9970F0's tests (ra3BlastReaches), the taper 6F9FC0's own measure (ra3TaperedDamage); it counts only with
	// GGC_RA3_RADIUS_TEST_OLD=1 or GGC_RA3_TAPER_OLD=1. GGC_RA3_CONTACT_POINT_OLD=1: the spheres only, as before
	const Bool contactOld = GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD") && GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD")[0] == '1';
	if ( !contactOld && ( victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE ) ||
		!RA3GeometryInfo::of(victim->getTemplate()).getContactPoints().empty() ) )
	{
		Real best = -1.0f;
		if ( shapes != nullptr && !shapes->empty() )
		{
			for ( size_t i = 0; i < shapes->size(); ++i )
			{
				const RA3GeometryShape &s = (*shapes)[i];
				const Real d = ra3ShapeExactDist( s.type, s.height, s.majorRadius, s.minorRadius, s.x, s.y, s.z, victim, pos );
				if ( best < 0.0f || d < best )
					best = d;
			}
		}
		else
		{
			best = ra3ShapeExactDist( g.getGeomType(), g.getMaxHeightAbovePosition(), g.getMajorRadius(), g.getMinorRadius(),
				0.0f, 0.0f, 0.0f, victim, pos );
			return best * best < distSqr ? best * best : distSqr;
		}
		const Real exactSqr = best * best;
		const Real spheresSqr = ra3ShapeSpheresDistSqr( victim, pos );
		return exactSqr < spheresSqr ? exactSqr : spheresSqr;
	}
	if ( shapes == nullptr || shapes->empty() )
		return distSqr;
	return ra3ShapeSpheresDistSqr( victim, pos );
}

/// (rules 4, round 24 D 24.8 (b) change 3) from its nearest shape's bounding sphere about its middle
static Real ra3ShapeSpheresDistSqr( const Object *victim, const Coord3D *pos )
{
	const GeometryInfo &g = victim->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	Real best = -1.0f;
	GeometryInfo geom = g;
	for ( size_t i = 0; i < shapes->size(); ++i )
	{
		Coord3D at;
		RA3GeometryInfo::placeShape(g, i, *victim->getPosition(), victim->getOrientation(), geom, at );
		at.z += 0.5f * geom.getMaxHeightAbovePosition();
		const Real dx = pos->x - at.x, dy = pos->y - at.y, dz = pos->z - at.z;
		Real d = sqrtf( dx * dx + dy * dy + dz * dz ) - geom.getBoundingSphereRadius();
		if ( d < 0.0f )
			d = 0.0f;
		if ( best < 0.0f || d < best )
			best = d;
	}
	return best * best;
}

/// (rules 4, round 25 D section 8 (b) step 1) a point's distance from one shape itself, the shape where it is (its offset
/// turning with its object): a box / cylinder from its nearest point (z from its offset to its height), a sphere from
/// its surface (its centre at its offset); 0 inside
static Real ra3ShapeExactDist( GeometryType type, Real height, Real major, Real minor, Real ox, Real oy, Real oz,
	const Object *victim, const Coord3D *pos )
{
	const Coord3D *at = victim->getPosition();
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	const Real wx = pos->x - at->x, wy = pos->y - at->y;
	const Real lx = wx * c + wy * sn - ox, ly = -wx * sn + wy * c - oy, lz = pos->z - at->z - oz;
	if ( type == GEOMETRY_SPHERE )
	{
		const Real d = sqrtf( lx * lx + ly * ly + lz * lz ) - major;
		return d > 0.0f ? d : 0.0f;
	}
	const Real dz = lz < 0.0f ? -lz : ( lz > height ? lz - height : 0.0f );
	Real dxy;
	if ( type == GEOMETRY_BOX )
	{
		const Real ex = fabs( lx ) - major, ey = fabs( ly ) - minor;
		const Real qx = ex > 0.0f ? ex : 0.0f, qy = ey > 0.0f ? ey : 0.0f;
		dxy = sqrtf( qx * qx + qy * qy );
	}
	else
	{
		const Real r = sqrtf( lx * lx + ly * ly ) - major;
		dxy = r > 0.0f ? r : 0.0f;
	}
	return sqrtf( dxy * dxy + dz * dz );
}

// --- OpenCNC (rules 4, e11_dmg): the Damage effect as the original's DamageNugget (IDA round 29 C 29.3.1, round 30 C
// 30.4.1 - 30.4.2). Red Alert 3's data with the physics or the state machine of rules 4; each way has its switch:
// GGC_RA3_TAPER_OLD (6F9FC0's damage over the distance), GGC_RA3_RADIUS_TEST_OLD (7BE800 / 7BE8D0 / 9970F0: whom a blast
// reaches), GGC_RA3_DAMAGEARC_OLD (7BE8D0's arc), GGC_RA3_LINEDMG_OLD (726090's LineDamage). (e17_dmgdef, the
// coordinator 11-14) The original's by default now (the ai6v6 perf game with them passed 4 times out of 4: 17.79 / 22.12 /
// 18.41 / 23.72 ms, game 777f4b7b); =1 the way before (until e17 the default, and =0 the original's)
Bool ra3DamageRules4()
{
	if (!TheGlobalData->m_ra3Only)
		return FALSE;
	return OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
}
Bool ra3TaperNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TAPER_OLD");
	return !(v != nullptr && v[0] == '1');
}
Bool ra3RadiusTestNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RADIUS_TEST_OLD");
	return !(v != nullptr && v[0] == '1');
}
Bool ra3DamageArcNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DAMAGEARC_OLD");
	return !(v != nullptr && v[0] == '1');
}
/// (e13_dmgc) LineDamage as the original's (726090); (e17_dmgdef) by default, GGC_RA3_LINEDMG_OLD=1 as before
Bool ra3LineDamageNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LINEDMG_OLD");
	return !(v != nullptr && v[0] == '1');
}


/// (e13_dmgc; IDA round 29 C 29.3.1 7146E0, round 30 C 7BE800, round 31 C 726090, E1) DamageMaxHeight / AboveTerrain: when
/// not -1, the victim at most that far above the request's source (7BE8D0: its projectile, +12, when it is a warhead's; 7BE800, a target:
/// its shooter all the same, +4) / at most that high above the ground
Bool ra3HeightsAllow(Real maxHeight, Real maxAboveTerrain, const Object *source, const Object *victim)
{
	if (maxHeight != -1.0f && source != nullptr && victim->getPosition()->z - source->getPosition()->z > maxHeight)
		return FALSE;
	if (maxAboveTerrain != -1.0f && victim->getHeightAboveTerrain() > maxAboveTerrain)
		return FALSE;
	return TRUE;
}

/// (IDA round 30 C 30.4.1, E1 nu30 1253-1326) 743400: the blast's radius, Radius times the AREA_OF_EFFECT (32) of the
/// object whose ID the request carries (req[6] +12 = the Weapon's +12: the source of the shot, IDA round 31 C p2 1, E1 +
/// E2: a warhead's projectile itself, which has no attribute pool, so the bare Radius; the shooter firing straight; none
/// found: the bare Radius); a weapon with DamageDealtAtSelfPosition (+300) times that object's RANGE (7) as well (6F9260;
/// its global factor is UnitAISettings' GarrisonedRangeMultiplier for an object INSIDE_GARRISON, 1.0 in Red Alert 3's
/// data, round 31 C p2 2: garrisonedRange)
Real ra3BlastRadius(const RA3WeaponHitContext &hit, Real radius)
{
	const Object *owner = TheGameLogic->findObjectByID(hit.sourceID);
	const SageAttributeModifierPool *pool = owner ? SageAttributeModifierPool::of(owner) : nullptr;
	if (pool == nullptr)
		return radius;
	Real r = radius * pool->multiplier(SageAttributeModifierPool::AREA_OF_EFFECT);
	if (hit.weapon && hit.weapon->getDamageDealtAtSelfPosition())
		r *= pool->multiplier(SageAttributeModifierPool::RANGE) * SageUnitAISettings::get().garrisonedRange(owner);
	return r;
}

/// (IDA round 30 C 30.4.1, E1 nu30 96-183, E2 dm29.asm 75B4F4-75B57A and nu30.asm 6F9FC0-6FA08A) 75B330's damage for one
/// victim: Damage when DamageTaperOff is -1 (BE6778; only -1, not any below 0) or the hit is direct (7BE800's target:
/// its point is 0); else 6F9FC0: d = the victim's centre's 2-D distance from the point less its bounding circle (the
/// geometry's +16, 987FE0's formula = getBoundingCircleRadius), at least 0, held to [MinRadius, R]; then Damage - (Damage
/// - DamageTaperOff) x (d - MinRadius) / (R - MinRadius), Damage when R - MinRadius < 1e-4 (C1C6F8). R: ra3BlastRadius
Real ra3TaperedDamage(Real damage, Real taperOff, Real minRadius, Real r, const Object *victim, const Coord3D *at, Bool direct)
{
	if (taperOff == -1.0f || direct || at == nullptr)
		return damage;
	const Coord3D *v = victim->getPosition();
	const Real dx = v->x - at->x, dy = v->y - at->y;
	Real d = (Real)sqrt(dx * dx + dy * dy) - victim->getGeometryInfo().getBoundingCircleRadius();
	if (d < 0.0f)
		d = 0.0f;
	if (minRadius > d)
		d = minRadius;
	else if (d > r)
		d = r;
	const Real span = r - minRadius;
	if (span < 1e-4f)
		return damage;
	return damage - (damage - taperOff) * (d - minRadius) / span;
}

/// (IDA round 29 C 29.3.1 step 8, E1 dm29.c 551-792) 7BE8D0's DamageArc: a half angle (radians in the data, degrees here)
/// about the way from the source to the point, its apex the point. A victim on the point (XY squared within 1e-4) always;
/// else in when cos(its angle) >= cos(DamageArc), DamageArcInverted the other way round; 0.99 x 360 or more: no arc. The
/// source and the point on one spot (a weapon with DamageDealtAtSelfPosition): the way to what it aims at (req[11]), when that is known;
/// else the source's facing. No source: in
Bool ra3DamageInArc(const Object *source, const Coord3D *at, const Object *victim, Real arc, Bool inverted, const Coord3D *aim)
{
	if (arc >= 0.99f * 360.0f)
		return TRUE;
	const Coord3D *v = victim->getPosition();
	const Real vx = v->x - at->x, vy = v->y - at->y;
	if (vx * vx + vy * vy <= 1e-4f)
		return TRUE;
	if (source == nullptr)
		return TRUE;
	Real rx = at->x - source->getPosition()->x, ry = at->y - source->getPosition()->y, rz = 0.0f;
	if (fabs(rx) <= 1.19e-7f && fabs(ry) <= 1.19e-7f && aim != nullptr)
	{
		rx = aim->x - source->getPosition()->x;
		ry = aim->y - source->getPosition()->y;
	}
	if (fabs(rx) <= 1.19e-7f && fabs(ry) <= 1.19e-7f)
	{
		// (7BE8D0, E1) his nose, as it points up or down. GGC_RA3_ARC_FRONT_OLD=1: flat
		const char *frontOld = GGC_LOGIC_ENV("GGC_RA3_ARC_FRONT_OLD");
		if (Sage::isRedAlert3Family() && !(frontOld != nullptr && frontOld[0] == '1'))
		{
			const Vector3 front = source->getTransformMatrix()->Get_X_Vector();
			rx = front.X;
			ry = front.Y;
			rz = front.Z;
		}
		else
		{
			const Coord3D *dir = source->getUnitDirectionVector2D();
			rx = dir->x;
			ry = dir->y;
		}
	}
	const Real dot = rx * vx + ry * vy;
	const Real lengths = (Real)sqrt((rx * rx + ry * ry + rz * rz) * (vx * vx + vy * vy));
	const Bool inside = dot >= lengths * DETMATH_cosf(arc * PI / 180.0f);
	return inside != inverted;
}

/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: NUGGET_TESTTYPE; NUG-15) the PartitionFilterTestType the next forEachVictim
/// measures by (ra3BlastReaches; -1: its own ways, as before): AttributeModifier's / FireOnObjects' RA3TestType while the switch is in force;
/// taken by the first forEachVictim after and cleared then (what runs inside for its victims does not see it)
static Int s_ra3VictimTestType = -1;
RA3VictimTestScope::RA3VictimTestScope(Int testType)
{ s_ra3VictimTestType = testType >= 0 && RA3WeaponEffectNugget::testTypeOn() ? testType : -1; }
RA3VictimTestScope::~RA3VictimTestScope()
{ s_ra3VictimTestType = -1; }

/// OpenCNC (rules 4, E244 12-13, the third cycle's group 2 no. 19 SHOCK_CENTRE: t50e K = R50T-1 / R50T-2, E3; 7BEF50's one centre, E1) the
/// place the next forEachVictim searches about instead of where it hit (ShockEffect::apply: its shooter's), each victim's centre within the
/// radius in 3-D (ra3BlastReaches' CENTER_3D); taken by the first forEachVictim after and cleared then (what runs inside for its victims
/// does not see it); used only when it is not where it hit and the weapon is not centred on its shooter (atSelf)
static Bool s_ra3VictimCentreSet = FALSE;
static Coord3D s_ra3VictimCentreAt;
RA3VictimCentreScope::RA3VictimCentreScope(const Coord3D *at)
{ s_ra3VictimCentreSet = at != nullptr; if (at != nullptr) s_ra3VictimCentreAt = *at; }
RA3VictimCentreScope::~RA3VictimCentreScope()
{ s_ra3VictimCentreSet = FALSE; }

/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SHOCK_QUERY: R51-68 = R51C-68-3, 7BEEF0 puts the target's place at the record's +8,
/// 7BEF50 queries about it by kind 3, E2; R51-44 = R51D-9: kind 3 = 994770, the 3-D distance less the candidate's bounding sphere, E2) the
/// next forEachVictim about where it hit by the SPHERE test (ra3BlastReaches 3), whatever NUGGET_TESTTYPE's way; taken once as
/// RA3VictimTestScope's
RA3VictimQueryScope::RA3VictimQueryScope(Bool on) : m_on(on)
{ if (on) s_ra3VictimTestType = 3; }
RA3VictimQueryScope::~RA3VictimQueryScope()
{ if (m_on) s_ra3VictimTestType = -1; }

/// (IDA round 29 C 29.3.1, E1 dm29.c 297-550, the distance table CB85E0 = bridge20.c 21685-21823) 9970F0's five ways, by
/// the nugget's PartitionFilterTestType (+4): whether a blast of radius r at `at` reaches the victim
std::vector<Object *> ra3AllWithin(const Coord3D &at, Real r, Int testType)
{
	std::vector<Object *> all;
	const Real SEARCH_MARGIN = 100.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&at, r + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
		if (ra3BlastReaches(testType, o, at, r))
			all.push_back(o);
	return all;
}

Bool ra3InFrontOf(const Object *source, const Object *victim, Real arc)
{
	if (arc >= 0.99f * 360.0f || source == nullptr)
		return TRUE;
	Vector3 front = source->getTransformMatrix()->Get_X_Vector();
	const Coord3D &to = *victim->getPosition(), &from = *source->getPosition();
	Vector3 way(to.x - from.x, to.y - from.y, to.z - from.z);
	front.Normalize();
	way.Normalize();
	return DETMATH_cosf(arc * PI / 180.0f) <= way.Z * front.Z + way.Y * front.Y + way.X * front.X;
}

Bool ra3BlastReaches(Int testType, const Object *victim, const Coord3D &at, Real r)
{
	const Coord3D *v = victim->getPosition();
	const Real dx = v->x - at.x, dy = v->y - at.y, dz = v->z - at.z;
	switch (testType)
	{
		case 0:	// CENTER_2D (994690): its centre in XY
			return dx * dx + dy * dy <= r * r;
		case 1:	// CIRCLE (9946B0): its bounding circle (the geometry's +16)
		{
			const Real reach = r + victim->getGeometryInfo().getBoundingCircleRadius();
			return dx * dx + dy * dy <= reach * reach;
		}
		case 2:	// CENTER_3D (994740): its centre
			return dx * dx + dy * dy + dz * dz <= r * r;
		case 3:	// SPHERE (994770): its bounding sphere
			return RA3ShapeTest::sphereTest(victim, at, r);
		default:	// EXTENTS_3D (9969C0, the schema's default): its bounding sphere, then its shapes against the blast (9881D0)
			return RA3ShapeTest::extentsTest(victim, at, r);
	}
}

/** (rules 4, IDA round 29 C 29.3.1, round 30 C 30.4.1; GGC_RA3_RADIUS_TEST_OLD=0; a Radius) whom the original's
	* DamageNugget reaches. A direct hit (7BE800, a target): the target, by the filter (and the arc: on the point it is
	* always in the new one). Then the blast (7BE8D0, its vt+32 with req[2] = the target's position after a direct hit)
	* about the point: the objects about it, by the radius but at least 1, that the nugget's PartitionFilterTestType
	* takes (9970F0; EXTENTS_3D by 9881D0: RA3ShapeTest), less the target (it had its hit), KindOf UNATTACKABLE and INERT,
	* those with an InvalidTargetStatus, those whose centre is within MinRadius of the point in XY (7146E0); then, as
	* before, RadiusDamageAffects (weaponAffects: the shooter only with SELF), the filter and the arc. The bridge parts
	* without RadiusAffectsBridges: in deal (RA3BridgeBuilderBehavior::splashSpares, the same four kinds). A radius of no more
	* than DamageRadiusMinimumForSplash (Red Alert 3's data: 0) one object only. Unsorted, as 9970F0. The distance
	* handed on is forEachVictim's (the taper of before, GGC_RA3_TAPER_OLD unset / 1); the new taper measures from the point
	* itself (ra3TaperedDamage). (e13_dmgc, IDA round 31 C p2 6 / 7) DamageMaxHeight / AboveTerrain for the target and the
	* blast (ra3HeightsAllow); after a direct hit the blast only with a Radius (7BE800: data +16 > 0); without a target
	* (a warhead: its request has no req[7]) a blast however small its Radius, at least 1 (7BE8D0), not the nearest object
	* touched within 5 */
static void ra3BlastVictims(const RA3WeaponHitContext &hit, const RA3ObjectFilter &filter, Real arc, Bool arcInverted, const RA3DamageWays &ways, const Callback &f)
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	Object *primaryVictim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const Coord3D *pos = primaryVictim ? primaryVictim->getPosition() : hit.impactPos;
	if (pos == nullptr)
		return;
	const ObjectID creditID = creditOf(source, hit.sourceID);
	const Object *intended = primaryVictim ? primaryVictim : hit.intendedVictimID ? TheGameLogic->findObjectByID(hit.intendedVictimID) : nullptr;
	const Bool atSelf = source && !primaryVictim && hit.weapon && hit.weapon->getDamageDealtAtSelfPosition();
	static const bool logVictims = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '2';
	auto oldDist = [&](Object *victim) -> Real
	{
		if (atSelf)
			return sqrtf(ThePartitionManager->getDistanceSquared(source, victim, FROM_BOUNDINGSPHERE_2D));
		Real d2 = ThePartitionManager->getDistanceSquared(victim, pos, FROM_BOUNDINGSPHERE_3D);
		if (ra3V4AimOn())
			d2 = ra3ShapeDistSqr(victim, pos, d2);
		return sqrtf(d2);
	};
	// (7BE8D0: req[11], what a weapon that hurts round its shooter was fired at) GGC_RA3_ARC_AIM_OLD=1: the way he faces, as before
	const char *aimOld = GGC_LOGIC_ENV("GGC_RA3_ARC_AIM_OLD");
	const Bool aims = atSelf && intended != nullptr && RA3WeaponEffectNugget::landsOwn() && !(aimOld != nullptr && aimOld[0] == '1');
	const Coord3D *aim = aims ? intended->getPosition() : nullptr;
	auto inTheArc = [&](const Object *victim) -> Bool
	{
		return ways.arcNew ? ra3DamageInArc(source, pos, victim, arc, arcInverted, aim) : inArc(source, victim, arc, arcInverted);
	};
	if (logVictims)
		fprintf(stderr, "[ra3effects] %s: blast %.1f (test %d) at %.1f %.1f %.1f%s\n", hit.weapon ? hit.weapon->getName().str() : "?",
		        ways.radius, ways.testType, pos->x, pos->y, pos->z, primaryVictim ? " (a target)" : "");
	const Bool ignoreRel = hit.isForcedAttack && RA3WeaponSet::ra3ForceAttackFriendOn() && filter.getRA3Relationships() != 0;
	if (primaryVictim)
	{
		const Bool matches = filter.matches(primaryVictim, source, ignoreRel);
		const Bool heights = ra3HeightsAllow(ways.maxHeight, ways.maxHeightAboveTerrain,
			RA3WeaponEffectNugget::landsOwn() ? RA3WeaponEffectNugget::attackerOf(hit) : source, primaryVictim);
		const Bool ok = matches && heights && inTheArc(primaryVictim);
		if (logVictims)
			fprintf(stderr, "[ra3effects]   %s %u, the target: %s\n", primaryVictim->getTemplate()->getName().str(),
			        (unsigned)primaryVictim->getID(), !matches ? "filtered out" : !heights ? "too high" : !ok ? "outside the arc" : "reached");
		if (ok)
			f(primaryVictim, oldDist(primaryVictim), source, creditID, pos);
	}
	// 7BE800: after a direct hit (or a target gone) the blast only with a Radius
	if (hit.primaryVictimID != INVALID_ID && ways.radius <= 0.0f)
		return;
	const Real r = ways.radius < 1.0f ? 1.0f : ways.radius;
	if (ways.shieldOwner != nullptr)	// (742A60, E1) a shield caught the shot: its owner has it, whatever the nugget takes, and nobody round it
	{
		f(ways.shieldOwner, oldDist(ways.shieldOwner), source, creditID, pos);
		return;
	}
	// (7BE8D0) its query passes over who the request names, and the shooter without SELF, and a bridge's part without RadiusAffectsBridges
	const ObjectID passedOver = primaryVictim == nullptr && hit.victimWord != nullptr ? *hit.victimWord : INVALID_ID;
	struct GivenBack
	{
		ObjectID *word;
		const ObjectID was;
		~GivenBack() { if (word != nullptr) *word = was; }
	};
	const GivenBack givenBack = { RA3WeaponEffectNugget::givesWordBack() ? hit.victimWord : nullptr, hit.victimWord != nullptr ? *hit.victimWord : INVALID_ID };
	const Object *const shooter = RA3WeaponEffectNugget::attackerOf(hit);
	const Bool self = hit.weapon != nullptr && (hit.weapon->getAffectsMask() & WEAPON_AFFECTS_SELF) != 0;
	const Real SEARCH_MARGIN = 100.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(pos, r + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *victim = iter->first(); victim; victim = iter->next())
	{
		if (victim == primaryVictim || (passedOver != INVALID_ID && victim->getID() == passedOver))
			continue;
		const char *why = nullptr;
		if (victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
			why = "UNATTACKABLE / INERT";
		else if (ways.invalidStatus && ways.invalidStatus->isSet() && !ways.invalidStatus->matches(victim, source))
			why = "InvalidTargetStatus";
		else if (!ra3BlastReaches(ways.testType, victim, *pos, r))
			why = "out of reach";
		// (7BEDC6) whoever its query and its arc let through is named now, whether the nugget takes it after that or not
		if (why == nullptr && hit.victimWord != nullptr && (victim != shooter || self) && inTheArc(victim) &&
				(ways.bridgesToo || !RA3BridgeBuilderBehavior::splashSpares(victim, INVALID_ID, INVALID_ID, FALSE)))
			*hit.victimWord = victim->getID();
		if (why == nullptr && ways.minRadius > 0.0f)
		{
			const Real dx = victim->getPosition()->x - pos->x, dy = victim->getPosition()->y - pos->y;
			if (dx * dx + dy * dy < ways.minRadius * ways.minRadius)
				why = "within MinRadius";
		}
		if (why == nullptr && !ra3HeightsAllow(ways.maxHeight, ways.maxHeightAboveTerrain, source, victim))
			why = "too high";
		if (why == nullptr)
		{
			if (!RA3WeaponEffectNugget::landsOwn() && !weaponAffects(hit, source, victim, intended))	// (else takes, for each)
				why = "not affected (RadiusDamageAffects)";
			else if (!filter.matches(victim, source, ignoreRel))
				why = "filtered out";
			else if (!inTheArc(victim))
				why = "outside the arc";
		}
		if (logVictims)
			fprintf(stderr, "[ra3effects]   %s %u: %s\n", victim->getTemplate()->getName().str(), (unsigned)victim->getID(),
			        why ? why : "reached");
		if (why == nullptr)
		{
			f(victim, oldDist(victim), source, creditID, pos);
			// 7BE8D0, 7262D0: a radius of no more than DamageRadiusMinimumForSplash reaches one object only
			if (SageUnitAISettings::get().m_damageRadiusMinimumForSplash >= r)
				break;
		}
	}
}

/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS; E204-NF1 / R44C-15: 742E30 / 74310F put a MetaImpact's delayed
/// record whole into each victim's event queue at the hit, E1 + E2; 75B330 gives a DamageNugget's victims each a delay of its own, E1) a
/// Delayed effect's weapon has its victims fixed at the hit: its effects that can (fixesVictims) run their forEachVictim then with a
/// recorder (s_ra3FixOut: a mark for the effect, then who, the distance and the point handed on), and at the frame (WeaponStore::update,
/// s_ra3FixIn) such a forEachVictim hands on the ones recorded that still are (gone: skipped) instead of looking again. The record is whole at
/// the hit, as the original's (75B330, 742E30, E1): the amount with its taper, the push, what the callbacks ask (the arc, the kill filter, the
/// draw), DamageSpeed's delay; it is saved (RA3WeaponTemplateStore::ra3XferDelayed). GGC_RA3_DELAY_RECORD_OLD=1: only who, the rest at the frame



static Bool s_ra3FixInner = FALSE;
struct RA3FixRecorder
{
	std::vector<RA3FixedVictim> *out;
	const RA3WeaponEffectNugget *effect;
	void operator()(Object *victim, Real dist, Object *, ObjectID, const Coord3D *at) const
	{
		RA3FixedVictim v;
		v.effect = effect;
		v.id = victim->getID();
		v.dist = dist;
		v.hasAt = at != nullptr;
		if (at != nullptr)
			v.at = *at;
		else
			v.at.zero();
		out->push_back(v);
	}
};
/// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, the record filled whole at the hit, E1) the record a callback fills now
/// (forEachVictim's recording: nothing done to the victim then, its KillObjectFilter's kill after) and the one it hands on at the frame
/// (taken once: whatever the damage sets off runs as itself); DamageEffect::deal: the amount handed has its multipliers in
static RA3FixedVictim *s_ra3RecSlot = nullptr;
static const RA3FixedVictim *s_ra3PlaySlot = nullptr;
RA3FixedVictim *ra3RecordingNow()
{
	return s_ra3RecSlot;
}
const RA3FixedVictim *ra3TakePlaying()
{
	const RA3FixedVictim *p = s_ra3PlaySlot;
	s_ra3PlaySlot = nullptr;
	return p;
}
/// (E222, DELAY_RECORD) GGC_RA3_DELAY_RECORD_LOG=1: [delayrec] lines (prints only)
Bool ra3DelayRecordLog()
{
	static const Bool on = getenv("GGC_RA3_DELAY_RECORD_LOG") != nullptr && getenv("GGC_RA3_DELAY_RECORD_LOG")[0] == '1';
	return on;
}

static void reachAll(const RA3WeaponHitContext &hit, Real radius, const RA3ObjectFilter &filter, Real arc, Bool arcInverted, const Callback &f,
	const RA3DamageWays *ways);

void reachEach(const RA3WeaponHitContext &hit, const std::function<void(const Callback &)> &gather, const Callback &f)
{
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) a delayed run's victims: recorded at the hit; handed on from
	// the record at the frame (the effect marked: no new search)
	if (s_ra3FixNugget != nullptr && !s_ra3FixInner)
	{
		const RA3WeaponEffectNugget *const fixFor = s_ra3FixNugget;
		if (s_ra3FixOut != nullptr)
		{
			RA3FixedVictim mark;
			mark.effect = fixFor;
			mark.id = INVALID_ID;
			mark.dist = 0.0f;
			mark.at.zero();
			mark.hasAt = FALSE;
			s_ra3FixOut->push_back(mark);
			const RA3FixRecorder rec = { s_ra3FixOut, fixFor };
			s_ra3FixInner = TRUE;
			// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 75B330 / 7ADC50 / 742E30 fill each victim's record whole at the hit, E1)
			// and the record whole: the effect's own callback on it, in its recording way (ra3RecordingNow: refused at the hit -> nothing at the
			// frame). GGC_RA3_DELAY_RECORD_OLD=1: who only, as before
			
			if (RA3WeaponEffectNugget::delayRecordOn() && fixFor->recordsWhole())
			{
				const Callback whole =
					[&](Object *victim, Real dist, Object *src, ObjectID credit, const Coord3D *at)
				{
					rec(victim, dist, src, credit, at);
					s_ra3RecSlot = &s_ra3FixOut->back();
					s_ra3RecSlot->rec = RA3FixedVictim::REC_REFUSED;
					f(victim, dist, src, credit, at);
					s_ra3RecSlot = nullptr;
				};
				gather(whole);
			}
			else
				gather(rec);
			s_ra3FixInner = FALSE;
			return;
		}
		if (s_ra3FixIn != nullptr)
		{
			Bool marked = FALSE;
			for (const RA3FixedVictim &v : *s_ra3FixIn)
				marked = marked || (v.effect == fixFor && v.id == INVALID_ID);
			if (marked)
			{
				Object *source = TheGameLogic->findObjectByID(hit.sourceID);
				const ObjectID creditID = creditOf(source, hit.sourceID);
				for (const RA3FixedVictim &v : *s_ra3FixIn)
					if (v.effect == fixFor && v.id != INVALID_ID)
						if (Object *victim = TheGameLogic->findObjectByID(v.id))
						{
							// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD) a record whole: handed to the callback (ra3TakePlaying)
							s_ra3PlaySlot = v.rec != RA3FixedVictim::REC_NONE ? &v : nullptr;
							f(victim, v.dist, source, creditID, v.hasAt ? &v.at : hit.impactPos);
							s_ra3PlaySlot = nullptr;
						}
				return;
			}
		}
	}
	gather(f);
}

/** The objects an effect reaches where a shot lands, and their distance from it: those within `radius` of the hit (from
	* their bounding spheres, as the engine's weapons), or without a radius the targeted object (a projectile's warhead: the
	* nearest object it touches, the launcher and the projectile excepted). Then by the weapon's RadiusDamageAffects (the
	* targeted object always), the filter and the arc about the shooter's facing. (rules 4, e11_dmg) `ways`: the Damage
	* effect's; with GGC_RA3_RADIUS_TEST_OLD=0 ra3BlastVictims instead (e13_dmgc: also without a radius, the direct hit and
	* the point hit of 7BE800 / 7BE8D0), with GGC_RA3_DAMAGEARC_OLD=0 the arc ra3DamageInArc */
void forEachVictim(const RA3WeaponHitContext &hit, Real radius, const RA3ObjectFilter &filter, Real arc, Bool arcInverted, const Callback &f,
	const RA3DamageWays *ways)
{
	reachEach(hit, [&](const Callback &each) { reachAll(hit, radius, filter, arc, arcInverted, each, ways); }, f);
}

static void reachAll(const RA3WeaponHitContext &hit, Real radius, const RA3ObjectFilter &filter, Real arc, Bool arcInverted, const Callback &f,
	const RA3DamageWays *ways)
{
	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) the test type handed (RA3VictimTestScope), taken once
	const Int ra3TestType = s_ra3VictimTestType;
	s_ra3VictimTestType = -1;
	// OpenCNC (rules 4, E244 12-13, SHOCK_CENTRE) the centre handed (RA3VictimCentreScope), taken once
	const Bool ra3Centred = s_ra3VictimCentreSet;
	const Coord3D ra3CentreAt = s_ra3VictimCentreAt;
	s_ra3VictimCentreSet = FALSE;
	if (ways != nullptr && ways->radiusNew)
	{
		ra3BlastVictims(hit, filter, arc, arcInverted, *ways, f);
		return;
	}
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	Object *primaryVictim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const Coord3D *pos = primaryVictim ? primaryVictim->getPosition() : hit.impactPos;
	if (pos == nullptr)
		return;
	const ObjectID creditID = creditOf(source, hit.sourceID);

	SimpleObjectIterator *iter = nullptr;
	Object *victim;
	Real distSqr;
	// (rules 4, round 24 D 24.8 (b) change 3, data E2 + test16-8 case D E3) a victim with Red Alert 3 shapes is as far
	// as its nearest shape, each where it is (the gatehouse's kiosk, 105 off its position): the search goes
	// SEARCH_MARGIN further and that distance decides (ra3ShapeDistSqr). GGC_RA3_V4AIM_OLD=1: its bounding sphere
	const Bool ra3Shapes = radius > 0.0f && ra3V4AimOn();
	// (R5.13) the damage of a weapon centred on its shooter (DamageDealtAtSelfPosition: the Peacekeeper's shotgun, the
	// King Oni's blows) reaches as its range does, from the shooter's bounding circle to the victims' (a Peacekeeper at
	// the end of its range, 150, reaches a building with its 155; from its centre it fell 2 short)
	// The partition finds an object by the cells its footprint covers (a box: to its sides), but measures from its
	// bounding circle (to the box's corners, further out): from a point, an object whose circle is in range but whose
	// box is not is missed. A square building's corner is 41% further than its side: the search goes 100 further, the
	// distance decides.
	const Bool atSelf = source && !primaryVictim && hit.weapon && hit.weapon->getDamageDealtAtSelfPosition();
	const Real SEARCH_MARGIN = 100.0f;
	// OpenCNC (rules 4, E244 12-13, SHOCK_CENTRE: R50T-2, t50e K E3; 7BEF50 E1) a centre handed that is not where it hit (a weapon not centred
	// on its shooter): the search about it, SEARCH_MARGIN further in 2D, each victim by its centre's 3-D distance from it (CENTER_3D, below);
	// the place handed on to the callback is still where it hit. Only for GGC_RA3_SHOCK_WAVE_OLD=1 (RA3MetaImpactNuggetOld.inl): the wave asks
	// by the bounding sphere and by the shooter's distance itself (7BEF50, 79C240, E1: RA3MetaImpactNugget::executeOnImpact, takes)
	// (E258 12-14: R51-44 = R51D-9, CB85E0, E2: 7BEF50's kind 3 = the 3-D distance less the candidate's bounding sphere; R51-68 = R51C-68-3,
	// 79C240, E2: the query is about the target, the shooter's circle its centre's 3-D distance: this centre is SHOCK_QUERY's =1 way only,
	// its new way hands the SPHERE test about where it hit and the shooter's circle to the effect, ShockEffect::apply)
	const Bool ra3AtCentre = ra3Centred && radius > 0.0f && !atSelf
		&& (ra3CentreAt.x != pos->x || ra3CentreAt.y != pos->y || ra3CentreAt.z != pos->z);
	const Coord3D *const ra3SearchAt = ra3AtCentre ? &ra3CentreAt : pos;
	const Int ra3Test = ra3AtCentre ? 2 : ra3TestType;
	if (ra3AtCentre)
	{
		static const Bool s_centreLog = getenv("GGC_RA3_SHOCK_CENTRE_LOG") != nullptr && getenv("GGC_RA3_SHOCK_CENTRE_LOG")[0] == '1';
		if (s_centreLog)    // (GGC_RA3_SHOCK_CENTRE_LOG=1: prints only)
			fprintf(stderr, "[shockcentre] f%u %s from %s %u: about its source at %.2f %.2f %.2f (the hit at %.2f %.2f %.2f), radius %.1f\n",
				TheGameLogic->getFrame(), hit.weapon ? hit.weapon->getName().str() : "?", source ? source->getTemplate()->getName().str() : "(none)",
				source ? (unsigned)source->getID() : 0u, ra3CentreAt.x, ra3CentreAt.y, ra3CentreAt.z, pos->x, pos->y, pos->z, radius);
	}
	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE; NUG-15: 75B055 reads the nugget's +4, E2) a test type: about the hit SEARCH_MARGIN
	// further in 2D, ra3BlastReaches decides below (the Nanoswarm Hive's SPHERE, the player powers' CIRCLE)
	if (ra3Test >= 0 && radius > 0.0f && !atSelf)    // (E244 12-13, SHOCK_CENTRE: ra3Test, ra3SearchAt)
	{
		iter = ThePartitionManager->iterateObjectsInRange(ra3SearchAt, radius + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
		victim = iter->firstWithNumeric(&distSqr);
	}
	else
	if (radius > 0.0f)
	{
		iter = atSelf ? ThePartitionManager->iterateObjectsInRange(source, radius + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D)
		              : ThePartitionManager->iterateObjectsInRange(pos, ra3Shapes ? radius + SEARCH_MARGIN : radius, FROM_BOUNDINGSPHERE_3D);   // as the engine's weapons
		victim = iter->firstWithNumeric(&distSqr);
	}
	else
	{
		victim = primaryVictim;
		distSqr = 0;
		if (victim == nullptr && hit.isProjectileDetonation)
		{
			const Real TOUCH = 5.0f;
			// (rules 4, round 24 D 24.8 (b) change 3) an object with Red Alert 3 shapes touches the end by its nearest
			// shape (the gatehouse by its kiosk): the search goes SEARCH_MARGIN further, the nearest within TOUCH by
			// that distance is the one (ra3ShapeDistSqr). GGC_RA3_V4AIM_OLD=1: the first by its bounding sphere
			const Bool shapesTouch = ra3V4AimOn();
			SimpleObjectIterator *touching = ThePartitionManager->iterateObjectsInRange(pos, shapesTouch ? TOUCH + SEARCH_MARGIN : TOUCH,
				FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder holdTouching(touching);
			Real bestD2 = TOUCH * TOUCH;
			Real d2 = 0.0f;
			for (Object *o = touching->firstWithNumeric(&d2); o; o = touching->nextWithNumeric(&d2))
			{
				if (o == source || o->getID() == creditID || o->isKindOf(KINDOF_PROJECTILE) || o->isEffectivelyDead())
					continue;
				if (!shapesTouch)
				{
					victim = o;
					break;
				}
				const Real s2 = ra3ShapeDistSqr(o, pos, d2);
				if (s2 <= bestD2 && (victim == nullptr || s2 < bestD2))
				{
					victim = o;
					bestD2 = s2;
				}
			}
		}
	}
	MemoryPoolObjectHolder hold(iter);
	// (GGC_RA3_EFFECTS=2: who each effect reaches, and why not)
	static const bool logVictims = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '2';
	if (logVictims)
	{
		fprintf(stderr, "[ra3effects] %s: radius %.1f from %s at %.1f %.1f%s, first %s\n", hit.weapon ? hit.weapon->getName().str() : "?", radius,
		        atSelf ? "the shooter" : "the hit", pos->x, pos->y, primaryVictim ? " (a target)" : "", victim ? victim->getTemplate()->getName().str() : "none");
		// (what is near, further)
		SimpleObjectIterator *around = atSelf ? ThePartitionManager->iterateObjectsInRange(source, 400, FROM_BOUNDINGSPHERE_2D)
		                                    : ThePartitionManager->iterateObjectsInRange(pos, 400, FROM_BOUNDINGSPHERE_3D);
		MemoryPoolObjectHolder holdAround(around);
		Real d2;
		for (Object *o = around->firstWithNumeric(&d2); o; o = around->nextWithNumeric(&d2))
			fprintf(stderr, "[ra3effects]   near: %s at %.1f (bounding circle %.1f, sphere %.1f)\n", o->getTemplate()->getName().str(), sqrtf(d2),
			        o->getGeometryInfo().getBoundingCircleRadius(), o->getGeometryInfo().getBoundingSphereRadius());
	}
	// (test9) centred on the shooter: the object fired at is still the one RadiusDamageAffects always lets through
	const Object *intended = primaryVictim ? primaryVictim : hit.intendedVictimID ? TheGameLogic->findObjectByID(hit.intendedVictimID) : nullptr;
	const Bool ignoreRel = hit.isForcedAttack && RA3WeaponSet::ra3ForceAttackFriendOn() && filter.getRA3Relationships() != 0;
	for (; victim != nullptr; victim = iter ? iter->nextWithNumeric(&distSqr) : nullptr)
	{
		if (atSelf && distSqr > radius * radius)
			continue;
		// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) by its test type
		if (ra3Test >= 0 && radius > 0.0f && !atSelf)    // (E244 12-13, SHOCK_CENTRE: ra3Test, ra3SearchAt)
		{
			if (!ra3BlastReaches(ra3Test, victim, *ra3SearchAt, radius))
				continue;
		}
		else
		if (ra3Shapes && !atSelf && iter)
		{
			distSqr = ra3ShapeDistSqr(victim, pos, distSqr);
			if (distSqr > radius * radius)
				continue;
		}
		const Bool affects = weaponAffects(hit, source, victim, intended);
		const Bool matches = affects && filter.matches(victim, source, ignoreRel);
		const Bool arcOk = matches && (ways != nullptr && ways->arcNew ? ra3DamageInArc(source, pos, victim, arc, arcInverted)
		                                                               : inArc(source, victim, arc, arcInverted));
		if (logVictims)
			fprintf(stderr, "[ra3effects]   %s %u at %.1f: %s\n", victim->getTemplate()->getName().str(), (unsigned)victim->getID(),
			        sqrtf(distSqr), !affects ? "not affected (RadiusDamageAffects)" : !matches ? "filtered out" : !arcOk ? "outside the arc" : "reached");
		if (!arcOk)
			continue;
		f(victim, sqrtf(distSqr), source, creditID, pos);
	}
}

} // namespace RA3WeaponVictims

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponEffectNugget::widthByOwner()
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_WIDTH_OWNER_OLD"));
}

/// 6DCBF0 -> 6F9F60 (E1): its Radius times the owner's AREA_OF_EFFECT, nothing else
Real RA3WeaponEffectNugget::reachAround(const RA3WeaponTemplate &weapon, const Object *owner) const
{
	if (widthByOwner())
	{
		const SageAttributeModifierPool *pool = owner != nullptr ? SageAttributeModifierPool::of(owner) : nullptr;
		return pool != nullptr ? m_radius * pool->multiplier(SageAttributeModifierPool::AREA_OF_EFFECT) : m_radius;
	}
	RA3WeaponHitContext hit;
	hit.weapon = &weapon;
	hit.sourceID = owner ? owner->getID() : INVALID_ID;
	return RA3WeaponVictims::ra3BlastRadius(hit, m_radius);
}
