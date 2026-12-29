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

// FILE: RA3ActiveBody.cpp ////////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ActiveBody module (ActiveBody.xsd).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/ActionManager.h"
#include "Common/BitFlagsIO.h"
#include "Common/CRCDebug.h"
#include "Common/DamageFX.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ScoreKeeper.h"
#include "Common/SageAssetManager.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/SageXmlView.h"
#include "Common/Team.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/Module/CC3ActiveBody.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3Commander.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BridgeBehavior.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3TrackDamage.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"
#include "GameLogic/RA3Weapon/RA3DamageNugget.h"
#include "GameLogic/RA3AIData.h"
#include "Common/SageGame.h"
#include "WWMath/DetMath.h"

namespace
{
constexpr Real kFearHealth = 0.35f;		// (7D2310) below it the unit says VoiceFear
constexpr Real kFearHealthOld = 0.25f;
constexpr Real kLeastHealth = 0.0001f;	// (765190) less is none
constexpr UnsignedInt kInvalidBodyTimestamp = ~0u;

Bool ra3DamageStatePctOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DAMAGE_STATE_PCT_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3RubbleResetOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_VET_RUBBLE_RESET_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3ArmorPkgPart(const char *old)
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3AirSource(const Object *source)
{
	static const Int s_airborne = RA3WeaponStatuses::statusIndex("AIRBORNE_TARGET");
	return ra3ArmorPkgPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_AIRSRC_OLD")) &&
	       (source->isAirborneTarget() || RA3WeaponStatuses::isOn(source, s_airborne));
}

Bool ra3RetaliateOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RETALIATE_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (7D2310's end, E1) an idle one whose stance is AGGRESSIVE attacks who hurt it, if it can (83AEE0): the player's own order.
/// One the hit killed gives none (the original's would not run)
void ra3Retaliate(Object *obj, Object *damager)
{
	AIUpdateInterface *ai = obj->isEffectivelyDead() ? nullptr : obj->getAI();
	if (!ai || !ai->isIdle())
		return;
	const RA3AIUpdateInterface *stances = RA3AIUpdateInterface::fromAI(ai);
	if (!stances->ra3StancesApply() || stances->getRA3Stance() != RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE || !damager)
		return;
	switch (RA3WeaponSet::ra3AbleSetGateOn() ? TheActionManager->getCanAttackObject(obj, damager, CMD_FROM_PLAYER, ATTACK_NEW_TARGET)
		: obj->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, damager, CMD_FROM_PLAYER))
	{
		case ATTACKRESULT_POSSIBLE:
		case ATTACKRESULT_POSSIBLE_AFTER_MOVING:
		{
			const char *old = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_MOD_RETAL_OLD");
			RA3AIUpdateInterface::Ra3DupOrderScope once(!(old && old[0] == '1'));
			ai->aiAttackObject(damager, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
			break;
		}
		default:
			break;
	}
}

#include "RA3ActiveBodyOld.inl"
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ActiveBodyModuleData::parseDamageRangeModifier(INI *ini, void *, void *store, const void *)
{
	const char *minTok = ini->getNextToken();
	const char *maxTok = ini->getNextToken();
	const char *modTok = ini->getNextToken();
	if (!minTok || !maxTok || !modTok)
		return;
	RA3ActiveBodyDamageRangeModifier entry;
	entry.m_min = (Real)atof(minTok);
	entry.m_max = (Real)atof(maxTok);
	entry.m_attributeModifier = modTok;
	static_cast<std::vector<RA3ActiveBodyDamageRangeModifier> *>(store)->push_back(entry);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBodyModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BodyModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "MaxHealth", INI::parseReal, nullptr, offsetof(RA3ActiveBodyModuleData, m_maxHealth) },
		{ "InitialHealth", INI::parseReal, nullptr, offsetof(RA3ActiveBodyModuleData, m_initialHealth) },
		{ "MaxHealthDamagedPercentage", INI::parsePercentToReal, nullptr, offsetof(RA3ActiveBodyModuleData, m_maxHealthDamagedPercentage) },
		{ "MaxHealthReallyDamagedPercentage", INI::parsePercentToReal, nullptr, offsetof(RA3ActiveBodyModuleData, m_maxHealthReallyDamagedPercentage) },
		{ "DamageRangeModifier", RA3ActiveBodyModuleData::parseDamageRangeModifier, nullptr, offsetof(RA3ActiveBodyModuleData, m_damageRangeModifiers) },
		{ "DodgePercent", INI::parseReal, nullptr, offsetof(RA3ActiveBodyModuleData, m_dodgePercent) },
		{ "EnteringDamagedTransitionTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ActiveBodyModuleData, m_enteringDamagedTransitionTime) },
		{ "EnteringReallyDamagedTransitionTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ActiveBodyModuleData, m_enteringReallyDamagedTransitionTime) },
		{ "GrabObject", INI::parseAsciiString, nullptr, offsetof(RA3ActiveBodyModuleData, m_grabObject) },
		{ "HealingBuffFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ActiveBodyModuleData, m_healingBuffFX) },
		{ "DamagedAttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3ActiveBodyModuleData, m_damagedAttributeModifier) },
		{ "ReallyDamagedAttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3ActiveBodyModuleData, m_reallyDamagedAttributeModifier) },
		{ "CheerRadius", INI::parseReal, nullptr, offsetof(RA3ActiveBodyModuleData, m_cheerRadius) },
		{ "RemoveUpgradesOnDeath", INI::parseBool, nullptr, offsetof(RA3ActiveBodyModuleData, m_removeUpgradesOnDeath) },
		{ "BurningDeathBehavior", INI::parseBool, nullptr, offsetof(RA3ActiveBodyModuleData, m_burningDeathBehavior) },
		{ "BurningDeathFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ActiveBodyModuleData, m_burningDeathFX) },
		{ "SecondChanceUpgrade", INI::parseAsciiString, nullptr, offsetof(RA3ActiveBodyModuleData, m_secondChanceUpgrade) },
		{ "SecondChanceHeal", INI::parseUnsignedInt, nullptr, offsetof(RA3ActiveBodyModuleData, m_secondChanceHeal) },
		{ "KWDamageTrigger", CC3KWBodyFilterExtensions::parseDamageTriggerINI, nullptr, offsetof(RA3ActiveBodyModuleData, m_kwDamageTriggers) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActiveBody::healNoArmorOn()
{
	return ra3ArmorPkgPart(GGC_LOGIC_ENV("GGC_RA3_HEAL_NOARMOR_OLD"));
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::computeArmorStep(const Object *obj, const RA3Armor &curArmor, const DamageInfoInput &in, Bool estimate)
{
	if (in.m_damageType == DAMAGE_HEALING)
		return in.m_amount;
	Real x = in.m_amount;
	if (!estimate && x > 0.0f)
		if (const Object *source = TheGameLogic->findObjectByID(in.m_sourceID))
			if (!ra3AirSource(source))
				x *= curArmor.directionalScalar(*obj->getPosition(), obj->getOrientation(), *source->getPosition());
	if (in.m_damageType != DAMAGE_UNRESISTABLE)
	{
		const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj);
		static const Int s_ironCurtain = RA3WeaponStatuses::statusIndex("UNDER_IRON_CURTAIN");
		if (pool && pool->has(SageAttributeModifierPool::INVULNERABLE) && RA3WeaponStatuses::isOn(obj, s_ironCurtain))
			x = 0.0001f;
		const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *rauRadOld = GGC_LOGIC_ENV("GGC_RAU_RADIATION_ARMOR_OLD");
		Real radArmor = 1.0f;
		if (in.m_damageType == DAMAGE_RADIATION && !(rauCompatOld && rauCompatOld[0] == '1') && !(rauRadOld && rauRadOld[0] == '1')
		    && pool && pool->fold(SageAttributeModifierPool::RADIATION_ARMOR, radArmor))
			x = (radArmor == 0.0f ? 0.0001f : radArmor) * x;
		else
			x = curArmor.adjustDamage(in.m_damageType, x);
		Real armor = 1.0f;
		if (!estimate && in.m_damageType != DAMAGE_FORCE && pool && pool->fold(SageAttributeModifierPool::ARMOR, armor))
			x = (armor == 0.0f ? 0.0001f : armor) * x;
	}
	return x;
}

//-------------------------------------------------------------------------------------------------
/// the height a building has as rubble
static void lowerToRubble(Object *obj)
{
	if (!obj->isKindOf(KINDOF_STRUCTURE))
		return;
	const Real own = obj->getTemplate()->getStructureRubbleHeight();
	obj->setGeometryInfoZ(own > 0.0f ? own : SageUnitAISettings::get().m_defaultStructureRubbleHeight);
}

//-------------------------------------------------------------------------------------------------
/** (77DE00, 77DD90, E1) a building that is rubble: its height, its place on the path grid, what it had learned, and nothing
	* collides with it. Again each time its health changes while it is rubble */
void RA3ActiveBody::applyStructureRubbleTransition(Object *obj)
{
	if (!obj || !obj->isKindOf(KINDOF_STRUCTURE))
		return;
	lowerToRubble(obj);
	if (!RA3BuildabilityGrid::keepsClassifiedWhenDead(obj))
	{
		Pathfinder *grid = TheAI->pathfinder();
		grid->removeObjectFromPathfindMap(obj);
		grid->addObjectToPathfindMap(obj);
	}
	RA3ExperienceTracker *learned = ra3RubbleResetOn() ? RA3ObjectExtension::experienceTracker(obj) : nullptr;
	if (learned)
		learned->resetToRankOne();
	SageAttributeModifierPool::forgetAll(obj);		// (77DD90 -> 779840)
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::playObjectDamageFX(UnsignedInt damageFX, Int fxType, Real amount, const Object *source,
	const Object *victim, UnsignedInt &nextFrame, Int &lastType, const Coord3D *fallbackHitPos)
{
	if (!TheSageAssetManager || !victim)
		return;
	SageAssetManager *mgr = SageAssetManager::forEngineName(victim->getTemplate()->getName().str());
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const Sage::XmlView fx = Sage::XmlView::of(mgr->find(Sage::hash("DamageFX"), damageFX), *layout);
	if (!fx.valid())
		return;
	Sage::XmlView group, fallback;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int type = g.integer("Type");
		if (type == fxType && !group.valid())
			group = g;
		if (type == 0 && !fallback.valid())
			fallback = g;
	}
	if (!group.valid())
		group = fallback;
	if (!group.valid())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (fxType == lastType && now < nextFrame)
		return;
	lastType = fxType;
	nextFrame = now + (UnsignedInt)ceilf(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);

	const Coord3D *at = victim->getPosition();
	Real dx = 0.0f, dy = 0.0f, dz = 0.0f;
	if (source && source != victim)
	{
		dx = source->getPosition()->x - at->x;
		dy = source->getPosition()->y - at->y;
		dz = source->getPosition()->z - at->z;
	}
	else if (fallbackHitPos)
	{
		dx = fallbackHitPos->x - at->x;
		dy = fallbackHitPos->y - at->y;
		dz = fallbackHitPos->z - at->z;
	}
	const Real flat = sqrtf(dx * dx + dy * dy);
	const char *side = nullptr;
	if (flat > 0.01f)
	{
		const Real facing = victim->getOrientation();
		const Real ahead = (dx * DETMATH_cosf(facing) + dy * DETMATH_sinf(facing)) / flat;
		if (dz > flat)
			side = "TopFX";
		else if (ahead < -0.7071f)
			side = "RearFX";
		else if (ahead < 0.7071f)
			side = "SideFX";
	}
	const Bool veteran = source && source->getVeterancyLevel() >= LEVEL_VETERAN;
	auto pick = [&](const char *field) -> UnsignedInt
	{
		if (veteran)
		{
			const std::string v = std::string("Veteran") + field;
			if (const UnsignedInt id = group.id(v.c_str()))
				return id;
		}
		return group.id(field);
	};
	UnsignedInt id = side ? pick(side) : 0;
	const char *which = side;
	if (!id)
	{
		which = amount >= group.real("Amount") ? "MajorFX" : "MinorFX";
		id = pick(which);
	}
	static const Bool log = getenv("GGC_RA3_DAMAGEFX") != nullptr;
	if (log)
	{
		const Sage::Asset *list = TheSageAssetManager->find(Sage::hash("FXList"), id);
		fprintf(stderr, "[ra3damagefx] frame %u %s hit (type %d, %.0f) from %s: %s %s\n", now, victim->getTemplate()->getName().str(),
			(int)fxType, amount, source ? source->getTemplate()->getName().str() : "-", which, list ? list->instanceName() : "-");
		fflush(stderr);
	}
	if (!id)
		return;
	const GeometryInfo &geom = victim->getGeometryInfo();
	Coord3D pos = *at;
	Real angle = victim->getOrientation();
	const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
	const Bool exactSurface = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hammerMgOld != nullptr && hammerMgOld[0] == '1');
	if (exactSurface)
		geom.getCenterPosition(*at, pos);
	else
		pos.z += geom.getMaxHeightAbovePosition() * 0.5f;
	if (flat > 0.01f)
	{
		const Real ux = dx / flat, uy = dy / flat;
		Real r = geom.getBoundingCircleRadius() * 0.6f;
		if (exactSurface)
		{
			if (geom.getGeomType() == GEOMETRY_BOX)
			{
				const Real c = Cos(victim->getOrientation()), sn = Sin(victim->getOrientation());
				const Real lx = fabsf(ux * c + uy * sn);
				const Real ly = fabsf(-ux * sn + uy * c);
				const Real tx = lx > 1e-4f ? geom.getMajorRadius() / lx : 1e9f;
				const Real ty = ly > 1e-4f ? geom.getMinorRadius() / ly : 1e9f;
				r = (tx < ty ? tx : ty) + 1.0f;
			}
			else
			{
				r = geom.getMajorRadius() + 1.0f;
			}
		}
		pos.x += ux * r;
		pos.y += uy * r;
		angle = DETMATH_atan2f(dy, dx);
	}
	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
	Coord3D fallbackTarget;
	const Coord3D *targetPtr = nullptr;
	if (!source && flat > 0.01f)
	{
		fallbackTarget.set(pos.x + (dx / flat) * 10.0f, pos.y + (dy / flat) * 10.0f, pos.z);
		targetPtr = &fallbackTarget;
	}
	SageFXListStore::playFXListById(id, &pos, &mtx, victim, targetPtr, source);
}

//-------------------------------------------------------------------------------------------------
/// (6024E0, E1) the number of DamageFXType DEFAULT. GGC_RA3_HURT_DEFAULT_OLD=1, and the other games: 0
static Int defaultHurtType()
{
	static const char *const old = getenv("GGC_RA3_HURT_DEFAULT_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') ? -1 : 0;
}

Bool RA3ActiveBody::ownHurtFX()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HURT_FX_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

namespace
{
/// the group of that DamageFXType, else the DEFAULT one
Sage::XmlView hurtGroup(const Sage::XmlView &fx, Int type)
{
	Sage::XmlView any;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int its = g.integer("Type");
		if (its == type)
			return g;
		if (its == defaultHurtType() && !any.valid())
			any = g;
	}
	return any;
}

/** 602540 (E2): nothing for a hit that dealt nothing. From an attacker on the ground, by the angle between where the victim faces and the
	* attacker: over 135 degrees RearFX, over 45 SideFX; else MajorFX from Amount on, else MinorFX. What a group lacks is passed over. An
	* attacker of the highest rank looks among the Veteran ones first. (Retail reads TopFX nowhere) */
UnsignedInt hurtList(const Sage::XmlView &group, Real dealt, const Object *attacker, const Object *victim)
{
	if (dealt == 0.0f)
		return 0;
	const char *side = nullptr;
	static const Int s_airborne = RA3WeaponStatuses::statusIndex("AIRBORNE_TARGET");
	if (attacker != nullptr && victim != nullptr && !attacker->isAirborneTarget() && !RA3WeaponStatuses::isOn(attacker, s_airborne))
	{
		const Real dx = attacker->getPosition()->x - victim->getPosition()->x, dy = attacker->getPosition()->y - victim->getPosition()->y;
		const Real turn = dx == 0.0f && dy == 0.0f ? 0.0f : fabsf(normalizeAngle(DETMATH_atan2f(dy, dx) - victim->getOrientation()));
		side = turn > 0.75f * PI ? "RearFX" : turn > 0.25f * PI ? "SideFX" : nullptr;
	}
	const RA3ExperienceTracker *rank = attacker != nullptr ? RA3ObjectExtension::experienceTracker(attacker) : nullptr;
	const Int HIGHEST = 4;
	const Bool major = dealt >= group.real("Amount");
	for (Int veteran = rank != nullptr && rank->getCurrentRank() == HIGHEST ? 1 : 0; veteran >= 0; --veteran)
		for (const char *field : { side, major ? "MajorFX" : nullptr, "MinorFX" })
			if (field != nullptr)
				if (const UnsignedInt id = group.id((std::string(veteran ? "Veteran" : "") + field).c_str()))
					return id;
	return 0;
}

/// at a place, facing the way the hit goes
void showHurt(UnsignedInt list, const Coord3D &from, const Coord3D &to, const Coord3D &at)
{
	Matrix3D turned(true);
	turned.Rotate_Z(DETMATH_atan2f(to.y - from.y, to.x - from.x));
	turned.Set_Translation(Vector3(at.x, at.y, at.z));
	SageFXListStore::playFXListById(list, &at, &turned, nullptr, nullptr, nullptr);
}
}

/** 72F410, 60F310 (E1): not the same type again before its ThrottleTime is over. A shot's hit is shown where the shot is, facing the victim
	* (nowhere when the shot is gone); another's at the hit's point, facing from the attacker to it; without a point or an attacker on the
	* victim itself. (Not here: 60F310 marks the shot's module, +153, which nothing in 1.12 was found to read) */
void RA3ActiveBody::playHurtFX(UnsignedInt damageFX, Real dealt, const Object *attacker, const Object *victim, UnsignedInt &nextFrame, Int &lastType)
{
	const Int type = RA3DamageHitScope::currentDamageFXType();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (type == lastType && now < nextFrame)
		return;
	SageAssetManager *mgr = TheSageAssetManager ? SageAssetManager::forEngineName(victim->getTemplate()->getName().str()) : nullptr;
	if (mgr == nullptr)
		return;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	const Sage::XmlView fx = layout != nullptr ? Sage::XmlView::of(mgr->find(Sage::hash("DamageFX"), damageFX), *layout) : Sage::XmlView();
	const Sage::XmlView group = fx.valid() ? hurtGroup(fx, type) : Sage::XmlView();
	const UnsignedInt list = group.valid() ? hurtList(group, dealt, attacker, victim) : 0;
	if (list == 0)
		return;
	lastType = type;
	nextFrame = now + (UnsignedInt)(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);
	const ObjectID shotID = RA3DamageHitScope::currentShot();
	const Coord3D *point = RA3DamageHitScope::currentPoint();
	const char *how = "on it";
	if (attacker != nullptr && (shotID != INVALID_ID || attacker->isKindOf(KINDOF_PROJECTILE)))
	{
		const Object *shot = shotID != INVALID_ID ? TheGameLogic->findObjectByID(shotID) : attacker;
		how = shot != nullptr ? "at the shot" : "nowhere";
		if (shot != nullptr)
			showHurt(list, *shot->getPosition(), *victim->getPosition(), *shot->getPosition());
	}
	else if (attacker != nullptr && point != nullptr && (point->x != 0.0f || point->y != 0.0f || point->z != 0.0f))
	{
		how = "at the point";
		showHurt(list, *attacker->getPosition(), *point, *point);
	}
	else
		SageFXListStore::playFXListById(list, victim->getPosition(), victim->getTransformMatrix(), victim, nullptr, attacker);
	static const Bool log = getenv("GGC_RA3_DAMAGEFX") != nullptr;
	if (log)
	{
		const Sage::Asset *its = TheSageAssetManager->find(Sage::hash("FXList"), list);
		fprintf(stderr, "[ra3damagefx] frame %u %s hurt (type %d, %.0f) by %s: %s %s\n", now, victim->getTemplate()->getName().str(), (int)type,
			dealt, attacker ? attacker->getTemplate()->getName().str() : "-", its ? its->instanceName() : "-", how);
	}
}

//-------------------------------------------------------------------------------------------------
/** (6F98D0 is told by RA3DamageNugget::showBlast) the DamageFX that DamageFXSettings names (CE2F68, type 04878391, E2: VehicleDamageFX in Red Alert
	* 3's data, GroundDamageFX in Uprising's) counts as a hit that dealt 1, at the hit's point, facing from the shooter to it, each time: it has no
	* throttle. GGC_RA3_HURT_FX_OLD=1: by the nugget's Damage, turned back to the shooter, throttled */
void RA3ActiveBody::playGroundDamageFX(Int fxType, Real amount, const Object *source, const Coord3D &pos)
{
	if (CC3ActiveBody::tryPlayGroundDamageFX(fxType, amount, source, pos))
		return;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GROUND_DAMAGE_FX_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	if (!TheSageAssetManager || fxType < 0)
		return;
	const Bool own = ownHurtFX();
	if (own && source == nullptr)
		return;
	SageAssetManager *mgr = source ? SageAssetManager::forEngineName(source->getTemplate()->getName().str()) : nullptr;
	if (!mgr)
		mgr = TheSageAssetManager;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const UnsignedInt named = own && RA3VisualSettings6::visualSettingsOn() ? RA3VisualSettings6::damageFXSettings().groundDamageFXId : 0;
	const Sage::Asset *dfxAsset = mgr->find(Sage::hash("DamageFX"), named != 0 ? named : Sage::hash("GroundDamageFX"));
	const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
	if (!dfxAsset && !(hammerMgOld != nullptr && hammerMgOld[0] == '1'))
		dfxAsset = mgr->find(Sage::hash("DamageFX"), Sage::hash("VehicleDamageFX"));
	const Sage::XmlView fx = Sage::XmlView::of(dfxAsset, *layout);
	if (!fx.valid())
		return;
	Sage::XmlView group, fallback;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int type = g.integer("Type");
		if (type == fxType && !group.valid())
			group = g;
		if (type == defaultHurtType() && !fallback.valid())
			fallback = g;
	}
	if (!group.valid())
		group = fallback;
	if (!group.valid())
		return;
	if (own)
	{
		if (const UnsignedInt list = hurtList(group, 1.0f, source, nullptr))
			showHurt(list, *source->getPosition(), pos, pos);
		return;
	}
	static UnsignedInt s_nextGroundFXFrame = 0;
	static Int s_lastGroundFXType = -1;
	static ObjectID s_lastGroundFXSource = INVALID_ID;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const ObjectID srcId = source ? source->getID() : INVALID_ID;
	if (fxType == s_lastGroundFXType && srcId == s_lastGroundFXSource && now < s_nextGroundFXFrame)
		return;
	s_lastGroundFXType = fxType;
	s_lastGroundFXSource = srcId;
	s_nextGroundFXFrame = now + (UnsignedInt)ceilf(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);

	const Bool veteran = source && source->getVeterancyLevel() >= LEVEL_VETERAN;
	auto pick = [&](const char *field) -> UnsignedInt
	{
		if (veteran)
		{
			const std::string v = std::string("Veteran") + field;
			if (const UnsignedInt id = group.id(v.c_str()))
				return id;
		}
		return group.id(field);
	};
	const char *which = amount >= group.real("Amount") ? "MajorFX" : "MinorFX";
	UnsignedInt id = pick(which);
	if (!id)
		id = pick(amount >= group.real("Amount") ? "MinorFX" : "MajorFX");
	if (!id)
		return;
	Real angle = 0.0f;
	if (source)
	{
		const Real dx = source->getPosition()->x - pos.x;
		const Real dy = source->getPosition()->y - pos.y;
		if (dx * dx + dy * dy > 0.0001f)
			angle = DETMATH_atan2f(dy, dx);
		else
			angle = source->getOrientation();
	}
	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
	SageFXListStore::playFXListById(id, &pos, &mtx, nullptr, nullptr, source);
}

//-------------------------------------------------------------------------------------------------
RA3ActiveBody::RA3ActiveBody(Thing *thing, const ModuleData *moduleData) :
	BodyModule(thing, moduleData),
	m_curDamageState(BODY_PRISTINE),
	m_nextRA3DamageFXFrame(0),
	m_lastRA3DamageFXType(-1),
	m_lastDamageTimestamp(kInvalidBodyTimestamp),
	m_lastHealingTimestamp(kInvalidBodyTimestamp),
	m_frontCrushed(FALSE),
	m_backCrushed(FALSE),
	m_lastDamageCleared(FALSE),
	m_indestructible(FALSE),
	m_curArmorSet(nullptr),
	m_armorValid(FALSE)
{
	const RA3ActiveBodyModuleData *d = getRA3ActiveBodyModuleData();
	m_maxHealth = d->m_maxHealth;
	m_initialHealth = d->m_initialHealth > 0.0f ? d->m_initialHealth : m_maxHealth;
	m_currentHealth = m_initialHealth;
	m_prevHealth = m_initialHealth;

	validateArmorAndDamageFX();
	setCorrectDamageState();
}

//-------------------------------------------------------------------------------------------------
RA3ActiveBody::~RA3ActiveBody()
{
}

//-------------------------------------------------------------------------------------------------
BodyDamageType RA3ActiveBody::calcBodyDamageState(Real health, Real maxHealth) const
{
	if (!TheGlobalData)
		return BODY_PRISTINE;
	if (ra3DamageStatePctOn())
	{
		const RA3ActiveBodyModuleData *d = getRA3ActiveBodyModuleData();
		const Real ra3Damaged = d->m_maxHealthDamagedPercentage;
		const Real ra3Really = d->m_maxHealthReallyDamagedPercentage;
		if (health <= 0.0f)
			return BODY_RUBBLE;
		if (ra3Really * maxHealth >= health)
			return BODY_REALLYDAMAGED;
		if (ra3Damaged * maxHealth >= health)
			return BODY_DAMAGED;
		return BODY_PRISTINE;
	}

	const Real ratio = maxHealth > 0.0f ? health / maxHealth : 0.0f;
	if (ratio > TheGlobalData->m_unitDamagedThresh)
		return BODY_PRISTINE;
	if (ratio > TheGlobalData->m_unitReallyDamagedThresh)
		return BODY_DAMAGED;
	if (ratio > 0.0f)
		return BODY_REALLYDAMAGED;
	return BODY_RUBBLE;
}

//-------------------------------------------------------------------------------------------------
/** (77DE00, E1) */
/** (77DE00, E1) a building that has health again: its own height, its place on the path grid, and things collide with it */
static void backFromRubble(Object *obj)
{
	if (!obj->isKindOf(KINDOF_STRUCTURE) || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RUBBLE_BACK_OLD")))
		return;
	obj->setGeometryInfoZ(obj->getTemplate()->getTemplateGeometryInfo().getMaxHeightAbovePosition());
	TheAI->pathfinder()->addObjectToPathfindMap(obj);
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
}

//-------------------------------------------------------------------------------------------------
/** (77DE00, E1) */
void RA3ActiveBody::setCorrectDamageState()
{
	const BodyDamageType before = m_curDamageState;
	m_curDamageState = calcBodyDamageState(m_currentHealth, m_maxHealth);
	if (m_curDamageState == BODY_RUBBLE && before == BODY_RUBBLE && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RUBBLE_ONCE_OLD")))
		lowerToRubble(getObject());		// (the rest of it was done as it became rubble)
	else if (m_curDamageState == BODY_RUBBLE)
		applyStructureRubbleTransition(getObject());	// (a building only)
	else if (before == BODY_RUBBLE)
		backFromRubble(getObject());
}

//-------------------------------------------------------------------------------------------------
/** (6D5A00, E1) the health that a state begins at, by the module's own percentages; then the state from it */
void RA3ActiveBody::setDamageState(BodyDamageType newState)
{
	const RA3ActiveBodyModuleData *d = getRA3ActiveBodyModuleData();
	const Bool own = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_SET_DAMAGE_STATE_OLD"));
	Real part = 1.0f;
	switch (newState)
	{
		case BODY_DAMAGED: part = own ? d->m_maxHealthDamagedPercentage : TheGlobalData->m_unitDamagedThresh; break;
		case BODY_REALLYDAMAGED: part = own ? d->m_maxHealthReallyDamagedPercentage : TheGlobalData->m_unitReallyDamagedThresh; break;
		case BODY_RUBBLE: part = 0.0f; break;
		default: break;
	}
	const Real goal = own ? part * m_maxHealth : max(m_maxHealth * part - 1.0f, 0.0f);
	internalChangeHealth(goal - m_currentHealth);
	setCorrectDamageState();
}

//-------------------------------------------------------------------------------------------------
/** (6E6AE0, E1) which of the template's armors its flags pick: looked for once after they change (71DE50, 71DE80) */
void RA3ActiveBody::validateArmorAndDamageFX() const
{
	if (m_armorValid || !TheRA3ArmorTemplateStore)
		return;
	const RA3ArmorTemplateSet *found = TheRA3ArmorTemplateStore->findArmorTemplateSet(getObject()->getTemplate(), m_curArmorSetFlags);
	if (found && found != m_curArmorSet)
	{
		m_curArmorSet = found;
		if (found->getArmorTemplate())
			m_curArmor = TheRA3ArmorTemplateStore->makeArmor(found->getArmorTemplate());
		else
			m_curArmor.clear();
	}
	m_armorValid = TRUE;
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::ra3ArmorStep(const DamageInfoInput &in, Bool estimate) const
{
	validateArmorAndDamageFX();
	return computeArmorStep(getObject(), m_curArmor, in, estimate);
}

//-------------------------------------------------------------------------------------------------
/** (764DD0, E1) healing is worth nothing to one with all its health; the rest is what its armor leaves (75BF70, an estimate) */
Real RA3ActiveBody::estimateDamage(DamageInfoInput &damageInfo) const
{
	validateArmorAndDamageFX();
	if (RA3BridgeBuilderBehavior::takesNoDamage(getObject()))
		return 0.0f;	// (a bridge's parts: ManagerBody's)
	if (damageInfo.m_damageType == DAMAGE_SNIPER && !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_EST_SNIPER_OLD")) &&
	    getObject()->isKindOf(KINDOF_STRUCTURE) && getObject()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return 0.0f;
	if (!healNoArmorOn())
		return m_curArmor.adjustDamage(damageInfo.m_damageType, damageInfo.m_amount);
	const Bool full = m_currentHealth >= m_maxHealth;
	return full && damageInfo.m_damageType == DAMAGE_HEALING ? 0.0f : ra3ArmorStep(damageInfo, TRUE);
}

//-------------------------------------------------------------------------------------------------
/** (72F410, E1) the DamageFX of its armor set, by the hit's DamageFXType; not the same type again before its throttle time
	* is over (playObjectDamageFX) */
void RA3ActiveBody::doDamageFX(const DamageInfo *damageInfo)
{
	const Int type = RA3DamageHitScope::currentDamageFXType();
	const UnsignedInt effects = m_curArmorSet ? m_curArmorSet->getDamageFX() : 0;
	if (type < 0 || !effects || !TheGlobalData->m_ra3Only)
		return;
	const Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	if (ownHurtFX())
	{
		playHurtFX(effects, damageInfo->out.m_actualDamageDealt, source, getObject(), m_nextRA3DamageFXFrame, m_lastRA3DamageFXType);
		return;
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	Coord3D where;
	const Bool placed = !source && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1') &&
		RA3BuildingDestruction::HitScope::hitPointFor(damageInfo, where);
	playObjectDamageFX(effects, type, damageInfo->out.m_actualDamageDealt, source, getObject(), m_nextRA3DamageFXFrame,
		m_lastRA3DamageFXType, placed ? &where : nullptr);
}

//-------------------------------------------------------------------------------------------------
/** (72F570, E1) who hurt it last. Within a frame of the last one a new hit takes its place only from a source that is still
	* there, and, while the last one's is too, only from infantry, a vehicle or a side's building */
void RA3ActiveBody::noteHit(const DamageInfo &hit)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastDamageTimestamp == now || m_lastDamageTimestamp == now - 1)
	{
		const Object *by = TheGameLogic->findObjectByID(hit.in.m_sourceID);
		if (!by)
			return;
		const Bool counts = by->isKindOf(KINDOF_VEHICLE) || by->isKindOf(KINDOF_INFANTRY) || by->isFactionStructure();
		if (!counts && TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID))
			return;
	}
	m_lastDamageInfo = hit;
	m_lastDamageCleared = FALSE;
	m_lastDamageTimestamp = now;
}

//-------------------------------------------------------------------------------------------------
/** (7D2310, 6FBA90, 992EC0, E1) an attacker that the victim's player does not see: the fog opens around him for a moment, half
	* his radius wide */
static void showAttacker(const Object *source, const Player *to)
{
	if (!source || !to || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HIT_REVEAL_OLD")))
		return;
	switch (source->getShroudedStatus(to->getPlayerIndex()))
	{
		case OBJECTSHROUD_INVALID:
		case OBJECTSHROUD_CLEAR:
		case OBJECTSHROUD_PARTIAL_CLEAR:
			return;
		default:
			break;
	}
	const Coord3D *at = source->getPosition();
	const Real range = max(1.0f, source->getGeometryInfo().getBoundingCircleRadius() * 0.5f);
	ThePartitionManager->doShroudReveal(at->x, at->y, range, to->getPlayerMask());
	ThePartitionManager->queueUndoShroudReveal(at->x, at->y, range, to->getPlayerMask());
}

//-------------------------------------------------------------------------------------------------
/** (7D2310, E1) its damage modules hear of a new state, in their order */
void RA3ActiveBody::tellNewState(const DamageInfo *damageInfo, BodyDamageType oldState)
{
	for (BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m)
		if (DamageModuleInterface *d = (*m)->getDamage())
			d->onBodyDamageStateChange(damageInfo, oldState, m_curDamageState);
}

//-------------------------------------------------------------------------------------------------
/** (7D2310, E1) SoundOnDamaged and SoundOnReallyDamaged, where the hit led to those states */
static void soundOfState(const Object *obj, BodyDamageType state)
{
	if (state != BODY_DAMAGED && state != BODY_REALLYDAMAGED)
		return;
	const ThingTemplate *tt = obj->getTemplate();
	AudioEventRTS sound = state == BODY_DAMAGED ? *tt->getSoundOnDamaged() : *tt->getSoundOnReallyDamaged();
	sound.setObjectID(obj->getID());
	TheAudio->addAudioEvent(&sound);
}

//-------------------------------------------------------------------------------------------------
/** (7D2310, 87C1D0's 20, E1) VoiceFear when a hit takes it below 35% of its health and leaves it alive */
void RA3ActiveBody::voiceOfFear() const
{
	const Bool always = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_FEAR_VOICE_OLD"));
	if (m_currentHealth <= 0.0f || m_maxHealth <= 0.0f)
		return;
	const Real before = m_prevHealth / m_maxHealth, after = m_currentHealth / m_maxHealth;
	if (always ? (before < kFearHealth || after >= kFearHealth) : (before <= kFearHealthOld || after >= kFearHealthOld))
		return;
	if (!always && GameLogicRandomValue(0, 99) >= 25)
		return;
	const Object *obj = getObject();
	AudioEventRTS voice = *obj->getTemplate()->getVoiceFear();
	voice.setPosition(obj->getPosition());
	voice.setPlayerIndex(obj->getControllingPlayer()->getPlayerIndex());
	TheAudio->addAudioEvent(&voice);
}

//-------------------------------------------------------------------------------------------------
// VIRTUAL_DAMAGE, KILL_NOTICE
//-------------------------------------------------------------------------------------------------
ObjectID RA3ActiveBody::s_tellOfDeath = INVALID_ID;

static Bool ra3OwnRule(const char *old)
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3ActiveBody::ra3VirtualDamageOn() { return ra3OwnRule(GGC_LOGIC_ENV("GGC_RA3_VIRTUAL_DAMAGE_OLD")); }
Bool RA3ActiveBody::ra3KillNoticeOn() { return ra3OwnRule(GGC_LOGIC_ENV("GGC_RA3_KILL_NOTICE_OLD")); }

RA3ActiveBody *RA3ActiveBody::ra3Of(const Object *obj)
{
	return obj != nullptr ? dynamic_cast<RA3ActiveBody *>(obj->getBodyModule()) : nullptr;
}

/// (74DC10)
void RA3ActiveBody::ra3DropDueHits()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	std::erase_if(m_ra3OnItsWay, [now](const OnItsWay &h) { return now >= h.goneAt; });
}

/// (765270) as its armor lets it through; not while something leeches the damage off it
void RA3ActiveBody::ra3ExpectHit(ObjectID shot, const DamageInfoInput &hit)
{
	const std::vector<ObjectID> *leechers = RA3WeaponStatuses::ra3Leechers(getObject());
	if (!ra3VirtualDamageOn() || (leechers != nullptr && !leechers->empty()))
		return;
	ra3DropDueHits();
	validateArmorAndDamageFX();
	const OnItsWay h = { hit.m_sourceID, shot, ra3ArmorStep(hit, FALSE), TheGameLogic->getFrame() + 10 * LOGICFRAMES_PER_SECOND };
	m_ra3OnItsWay.push_back(h);
}

/// (765360) never of one that is being repaired
Bool RA3ActiveBody::ra3IsAsGoodAsDead(ObjectID by, Bool fromAll)
{
	if (m_ra3OnItsWay.empty() || !ra3VirtualDamageOn() || RA3WeaponStatuses::isOn(getObject(), "UNDERGOING_REPAIR"))
		return FALSE;
	ra3DropDueHits();
	Real all = 0.0f;
	for (const OnItsWay &h : m_ra3OnItsWay)
		if (fromAll || h.by == by)
			all += h.amount;
	return !m_ra3OnItsWay.empty() && all >= getHealth();
}

/// (74DB30)
void RA3ActiveBody::ra3ForgetHitsOf(ObjectID by)
{
	std::erase_if(m_ra3OnItsWay, [by](const OnItsWay &h) { return h.by == by; });
}

/// (74DB90) the first of its shooter's that is of the same projectile, or just as much
void RA3ActiveBody::ra3SettleHit(Real delta)
{
	if (m_ra3HitNow == nullptr || delta >= 0.0f || m_ra3OnItsWay.empty())
		return;
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	const ObjectID shot = end != nullptr ? end->m_ra3Shot : INVALID_ID, by = m_ra3HitNow->in.m_sourceID;
	for (auto h = m_ra3OnItsWay.begin(); h != m_ra3OnItsWay.end(); ++h)
		if (h->by == by && (h->shot == shot || h->amount == -delta))
		{
			m_ra3OnItsWay.erase(h);
			return;
		}
}

//-------------------------------------------------------------------------------------------------
/** (7D2310, E1 and E2) a hit, in the original's order: the bridges' parts; the indestructible, which show the effect alone; healing; its armor; the
	* fog around the attacker; the health; who did it; the modules; the state; the voice; the kill and the death; the effect; the attacker answered.
	* FLAME's burning death (BurningDeathBehavior) and the two transition times have no data. One that is dead is not hit at all: whoever deals a hit
	* goes through 78E2F0 (or 78E360 for one kept), which asks its body only while it lives (E1; the callers of the body's +16 are those two, the
	* bridge's 7D3170, which asks too, 756E70 and 6F36D0). GGC_RA3_DEAD_NO_BODY_OLD=1: a dead one shows the effect */
void RA3ActiveBody::attemptDamage(DamageInfo *damageInfo)
{
	if (damageInfo == nullptr)
		return;
	Object *obj = getObject();
	const DamageType type = damageInfo->in.m_damageType;
	const Bool kill = damageInfo->in.m_kill;
	if (obj->isEffectivelyDead() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DEAD_NO_BODY_OLD")))
	{
		damageInfo->out.m_actualDamageDealt = 0.0f;
		damageInfo->out.m_actualDamageClipped = 0.0f;
		return;
	}
	const Bool effectOnTheDead = type != DAMAGE_UNRESISTABLE && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DEAD_HIT_FX_OLD"));

	validateArmorAndDamageFX();
	// UNRESISTABLE hurts what the scripts made indestructible, too
	const Bool untouched = m_indestructible && !(type == DAMAGE_UNRESISTABLE && RA3Scripts::checkedOpsOn());
	if (untouched && !RA3BridgeBuilderBehavior::asksPartsFirst() ? !effectOnTheDead
		: RA3BridgeBuilderBehavior::passDamage(obj, damageInfo) || (untouched && !effectOnTheDead))
		return;
	const Bool spared = untouched || obj->isEffectivelyDead();
	if (spared && effectOnTheDead)
	{
		damageInfo->out.m_actualDamageDealt = damageInfo->in.m_amount;
		doDamageFX(damageInfo);
	}
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;
	if (spared)
		return;

	Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	if (source)
		damageInfo->in.m_sourceTemplate = source->getTemplate();
	if (type == DAMAGE_HEALING)
	{
		if (!kill)
			attemptHealing(damageInfo);
		return;
	}

	Real amount;
	if (SageAttributeModifierPool::armorStepOn())
		amount = ra3ArmorStep(damageInfo->in, FALSE);
	else
	{
		amount = m_curArmor.adjustDamage(type, damageInfo->in.m_amount);
		if (source && amount > 0.0f && !ra3AirSource(source))
			amount *= m_curArmor.directionalScalar(*obj->getPosition(), obj->getOrientation(), *source->getPosition());
	}
	showAttacker(source, obj->getControllingPlayer());

	const BodyDamageType oldState = m_curDamageState;
	const Bool counts = kill || amount > 0.0f || RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_ZERO_HIT_OLD"));
	const char *lifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool effectFirst = counts && !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HIT_FX_LAST_OLD")) &&
		TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(lifeOld && lifeOld[0] == '1');
	if (counts)
	{
		if (kill)
			amount = m_currentHealth;
		if (s_tellOfDeath != INVALID_ID)
			m_ra3TellDeathTo = s_tellOfDeath;
		m_ra3HitNow = damageInfo;
		Real postShield = absorbDamage(damageInfo, amount);
		const RA3ActiveBodyModuleData *kwData = getRA3ActiveBodyModuleData();
		CC3KWBodyFilterExtensions::trySecondChance(obj, kwData->m_secondChanceUpgrade, kwData->m_secondChanceHeal, m_currentHealth, postShield);
		internalChangeHealth(-postShield);
		m_ra3HitNow = nullptr;
		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;
		noteHit(*damageInfo);
		if (const Object *by = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID))
		{
			obj->getControllingPlayer()->setAttackedBy(by->getControllingPlayer()->getPlayerIndex());
			RA3Commander::noteHit(obj, by->getControllingPlayer(), m_currentHealth <= 0.0f);
		}

		if (m_prevHealth > m_currentHealth)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onDamage(damageInfo);
			// (768FF0, 74D930, E1) the trackers are damage modules too: the amount sent, before the armor
			if (RA3AI::trackAnyDamage() && RA3TrackDamage::knowsShots())
				RA3AI::noteDamage(obj, damageInfo->in.m_sourceID, RA3DamageWeaponScope::current(), damageInfo->in.m_amount,
					RA3DamageWeaponScope::isInstant(damageInfo), RA3DamageWeaponScope::current() != nullptr, RA3DamageWeaponScope::firedOf(damageInfo));
			else if (RA3AI::trackAnyDamage())
			{
				// (74D930, E1) by the weapon too; of a projectile that lands only the warhead is known here: any of that shooter's
				const Bool landed = RA3DamageNugget::isOfALandedShot(damageInfo);
				RA3AI::noteDamage(obj, damageInfo->in.m_sourceID, landed ? nullptr : RA3DamageWeaponScope::current(), damageInfo->in.m_amount, !landed,
					landed || RA3DamageWeaponScope::current() != nullptr);
			}
			RA3HitReactionBehavior::ra3HitReaction(obj, damageInfo);
		}
		if (m_curDamageState != oldState)
		{
			tellNewState(damageInfo, oldState);
			soundOfState(obj, m_curDamageState);
		}
		voiceOfFear();

		if (effectFirst)
			doDamageFX(damageInfo);
		if (m_prevHealth > 0.0f && m_currentHealth <= 0.0f)
		{
			if (source)
				source->scoreTheKill(obj);	// (75D230)
			else if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_LOSS_UNSCORED_OLD")))
				obj->getControllingPlayer()->getScoreKeeper()->addObjectLost(obj);	// (84DF90)
			Object *told = m_ra3TellDeathTo != INVALID_ID ? TheGameLogic->findObjectByID(m_ra3TellDeathTo) : nullptr;
			if (told != nullptr && !told->isEffectivelyDead())
				RA3SecondaryObjectListenerModule::notifyKill(told, obj);	// (7B1A00)
			if (RA3EjectPassengersUpdate::ra3FallToDeath(obj))	// (nothing else of the hit then: no effect, no answer)
			{
				m_currentHealth = 1.0f;
				return;
			}
			obj->onDie(damageInfo);	// (79ECB0)
		}
	}
	if (!effectFirst)
		doDamageFX(damageInfo);

	if (TheAI->getAiData()->m_enableRepulsors && obj->isKindOf(KINDOF_CAN_BE_REPULSED))
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_REPULSOR));
	if (ra3RetaliateOn())
		ra3Retaliate(obj, source);
	else
		retaliateOld(obj, source);
}

//-------------------------------------------------------------------------------------------------
/** (764E20, E1) health back, no armor in between: the frame it was healed, the damage modules, the damage over time that
	* healing ends, a new state. Not written down as a hit, and without a hit effect. HealingBuffFX has no data. The hits on their way to it count no
	* more (its +44, 74DAF0): it is shot at again. GGC_RA3_HEAL_HITS_OLD=1: they do */
void RA3ActiveBody::attemptHealing(DamageInfo *damageInfo)
{
	validateArmorAndDamageFX();
	if (damageInfo == nullptr)
		return;
	if (damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		attemptDamage(damageInfo);
		return;
	}
	Object *obj = getObject();
	if (RA3BridgeBuilderBehavior::passDamage(obj, damageInfo))
		return;
	if (obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_BRIDGE) && !obj->isKindOf(KINDOF_BRIDGE_TOWER))
		return;

	const Bool record = !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_RECORD_OLD"));
	const Real amount = healNoArmorOn() ? damageInfo->in.m_amount : m_curArmor.adjustDamage(DAMAGE_HEALING, damageInfo->in.m_amount);
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;
	if (amount > 0.0f)
	{
		const BodyDamageType oldState = m_curDamageState;
		internalChangeHealth(amount);
		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;
		m_lastHealingTimestamp = TheGameLogic->getFrame();
		if (record)
		{
			m_lastDamageInfo = *damageInfo;
			m_lastDamageCleared = FALSE;
#if RETAIL_COMPATIBLE_CRC || PRESERVE_STRUCTURE_STEALTH_DURING_REPAIR
			m_lastDamageTimestamp = m_lastHealingTimestamp;
#endif
		}
		if (m_currentHealth > m_prevHealth)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onHealing(damageInfo);
			// (764E20, 75B330, E1) only healing by a nugget with NotifyOwnerOnVictimDeath ends the damage over time that has RemoveIfHealed: no
			// data has such a one (the original's own). GGC_RA3_DOT_HEAL_OLD=1: any healing does
			if (TheRA3DOTManager && !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DOT_HEAL_OLD")))
				TheRA3DOTManager->onHealed(obj);
			if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_HITS_OLD")))
				ra3ForgetAllHits();
		}
		if (m_curDamageState != oldState)
			tellNewState(damageInfo, oldState);
	}
	if (record)
		doDamageFX(damageInfo);
}

//-------------------------------------------------------------------------------------------------
/** (6D5AC0, E1) a share of its first health; more than all of it raises the most it can have as well */
void RA3ActiveBody::setInitialHealth(Int initialPercent)
{
	const Real share = initialPercent / 100.0f;
	if (share > 1.0f && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_INIT_HEALTH_MAX_OLD")))
		m_maxHealth *= share;
	internalChangeHealth(share * m_initialHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
/** (6D5B00, E1) kinds 1 and 2: the same share, or the difference on top; then never more than the most. FULLY_HEAL is ours
	* (the scripts' SET_MAX_HEALTH) */
void RA3ActiveBody::setMaxHealth(Real maxHealth, MaxHealthChangeType healthChangeType)
{
	const Real before = m_maxHealth;
	m_maxHealth = maxHealth;
	m_initialHealth = maxHealth;
	if (healthChangeType == PRESERVE_RATIO)
		internalChangeHealth(maxHealth * (before > 0.0f ? m_currentHealth / before : 1.0f) - m_currentHealth);
	else if (healthChangeType == ADD_CURRENT_HEALTH_TOO)
		internalChangeHealth(maxHealth - before);
	else if (healthChangeType == FULLY_HEAL)
		internalChangeHealth(maxHealth - m_currentHealth);
	if (maxHealth < m_currentHealth)
		internalChangeHealth(maxHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
/** (765180, 75CEA0, E1) the model's condition for its state. No fire or smoke of the body's own: the draw modules have it */
/** (765180, 75CEA0, E1) the model's condition for its state; one brought down while it was being built shows that for 3
	* seconds. No fire or smoke of the body's own: the draw modules have it */
void RA3ActiveBody::evaluateVisualCondition()
{
	Object *obj = getObject();
	Drawable *draw = obj->getDrawable();
	if (!draw)
		return;
	draw->reactToBodyDamageStateChange(m_curDamageState);
	if (m_curDamageState != BODY_RUBBLE || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HALFBUILT_LOOK_OLD")))
		return;
	static const Int fallen = ModelConditionFlags::getSingleBitFromName("DESTROYED_WHILST_BEING_CONSTRUCTED");
	if (fallen >= 0 && draw->getModelConditionFlags().test(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED))
		obj->setSpecialModelConditionState((ModelConditionFlagType)fallen, 3 * LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
/** (765190, E1) between none and the most it can have, less than 0.0001 being none; the state; its look, if that changed and
	* it is not being built (or is dead); whether it is dead */
void RA3ActiveBody::internalChangeHealth(Real delta)
{
	const Real least = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEALTH_DUST_OLD")) ? kLeastHealth : 0.0f;
	m_prevHealth = m_currentHealth;
	m_currentHealth = m_prevHealth + delta;
	ra3SettleHit(delta);
	if (m_currentHealth > m_maxHealth)
		m_currentHealth = m_maxHealth;
	if (m_currentHealth < least)
		m_currentHealth = 0.0f;

	const Bool dead = m_currentHealth <= 0.0f;
	const BodyDamageType oldState = m_curDamageState;
	setCorrectDamageState();
	CC3KWBodyFilterExtensions::evaluateDamageTriggers(
		getObject(), m_prevHealth, m_currentHealth, m_maxHealth, getRA3ActiveBodyModuleData()->m_kwDamageTriggers);
	if (m_curDamageState != oldState && (!getObject()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
	    (dead && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RUBBLE_LOOK_OLD")))))
		evaluateVisualCondition();
	getObject()->setEffectivelyDead(dead);
}

//-------------------------------------------------------------------------------------------------
const UnsignedInt *RA3ActiveBody::getLastDamageTimestamp() const
{
#if RETAIL_COMPATIBLE_CRC
	return &m_lastDamageTimestamp;
#else
	return m_lastDamageTimestamp != kInvalidBodyTimestamp ? &m_lastDamageTimestamp : nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
const UnsignedInt *RA3ActiveBody::getLastHealingTimestamp() const
{
#if RETAIL_COMPATIBLE_CRC
	return &m_lastHealingTimestamp;
#else
	return m_lastHealingTimestamp != kInvalidBodyTimestamp ? &m_lastHealingTimestamp : nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::getHealth() const
{
	return m_currentHealth;
}

//-------------------------------------------------------------------------------------------------
BodyDamageType RA3ActiveBody::getDamageState() const
{
	return m_curDamageState;
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::getMaxHealth() const
{
	return m_maxHealth;
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::getInitialHealth() const
{
	return m_initialHealth;
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::setIndestructible(Bool indestructible)
{
	m_indestructible = indestructible;
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::onVeterancyLevelChanged(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback)
{
	// (75C270, 7437E0, E1) 1.12's level change asks nothing of the body: no armor of a level, no sound of one, no health; no
	// data for them either. The rest is Command & Conquer 3's
	if (oldLevel == newLevel || RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_LEVEL_BODY_OLD")))
		return;

	if (oldLevel < newLevel)
	{
		if (provideFeedback)
		{
			AudioEventRTS veterancyChanged;
			switch (newLevel)
			{
				case LEVEL_VETERAN:
					veterancyChanged = *getObject()->getTemplate()->getSoundPromotedVeteran();
					break;
				case LEVEL_ELITE:
					veterancyChanged = *getObject()->getTemplate()->getSoundPromotedElite();
					break;
				case LEVEL_HEROIC:
					veterancyChanged = *getObject()->getTemplate()->getSoundPromotedHero();
					break;
				default:
					break;
			}
			veterancyChanged.setObjectID(getObject()->getID());
			TheAudio->addAudioEvent(&veterancyChanged);
		}

		Object *obj = getObject();
		if (Drawable *draw = TheInGameUI->getFirstSelectedDrawable())
		{
			Object *checkOwner = draw->getObject();
			if (checkOwner == obj)
			{
				TheControlBar->markUIDirty();
			}
			else
			{
				const Object *containedBy = obj->getContainedBy();
				if (containedBy && TheInGameUI->getSelectCount() == 1 && checkOwner == containedBy)
					TheControlBar->markUIDirty();
			}
		}
	}

	const Real oldBonus = TheGlobalData->m_healthBonus[oldLevel];
	const Real newBonus = TheGlobalData->m_healthBonus[newLevel];
	const Real mult = newBonus / oldBonus;
	setMaxHealth(m_maxHealth * mult, PRESERVE_RATIO);

	switch (newLevel)
	{
		case LEVEL_REGULAR:
			setRA3ArmorSetFlag(RA3_ARMORSET_VETERAN, FALSE);
			setRA3ArmorSetFlag(RA3_ARMORSET_ELITE, FALSE);
			setRA3ArmorSetFlag(RA3_ARMORSET_HERO, FALSE);
			break;
		case LEVEL_VETERAN:
			setRA3ArmorSetFlag(RA3_ARMORSET_VETERAN, TRUE);
			setRA3ArmorSetFlag(RA3_ARMORSET_ELITE, FALSE);
			setRA3ArmorSetFlag(RA3_ARMORSET_HERO, FALSE);
			break;
		case LEVEL_ELITE:
			setRA3ArmorSetFlag(RA3_ARMORSET_VETERAN, FALSE);
			setRA3ArmorSetFlag(RA3_ARMORSET_ELITE, TRUE);
			setRA3ArmorSetFlag(RA3_ARMORSET_HERO, FALSE);
			break;
		case LEVEL_HEROIC:
			setRA3ArmorSetFlag(RA3_ARMORSET_VETERAN, FALSE);
			setRA3ArmorSetFlag(RA3_ARMORSET_ELITE, FALSE);
			setRA3ArmorSetFlag(RA3_ARMORSET_HERO, TRUE);
			break;
		default:
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::crc(Xfer *xfer)
{
	BodyModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/** (765500, E1: the same things in the same order) version 2: the effect it played last, not Zero Hour's; no particle systems */
void RA3ActiveBody::xfer(Xfer *xfer)
{
	// version 3: the hits on their way to it, and who is told of its death
	const XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	BodyModule::xfer(xfer);

	if (version >= 3)
	{
		UnsignedShort hits = (UnsignedShort)m_ra3OnItsWay.size();
		xfer->xferUnsignedShort(&hits);
		m_ra3OnItsWay.resize(hits);
		for (OnItsWay &h : m_ra3OnItsWay)
		{
			xfer->xferObjectID(&h.by);
			xfer->xferObjectID(&h.shot);
			xfer->xferReal(&h.amount);
			xfer->xferUnsignedInt(&h.goneAt);
		}
		xfer->xferObjectID(&m_ra3TellDeathTo);
	}

	xfer->xferReal(&m_currentHealth);
	xfer->xferReal(&m_prevHealth);
	xfer->xferReal(&m_maxHealth);
	xfer->xferReal(&m_initialHealth);
	xfer->xferUser(&m_curDamageState, sizeof(BodyDamageType));
	if (version >= 2)
	{
		xfer->xferUnsignedInt(&m_nextRA3DamageFXFrame);
		xfer->xferInt(&m_lastRA3DamageFXType);
	}
	else
	{
		UnsignedInt nextOld = 0;
		DamageType lastOld = (DamageType)-1;
		xfer->xferUnsignedInt(&nextOld);
		xfer->xferUser(&lastOld, sizeof(DamageType));
	}
	xfer->xferSnapshot(&m_lastDamageInfo);
	xfer->xferUnsignedInt(&m_lastDamageTimestamp);
	xfer->xferUnsignedInt(&m_lastHealingTimestamp);
	xfer->xferBool(&m_frontCrushed);
	xfer->xferBool(&m_backCrushed);
	xfer->xferBool(&m_lastDamageCleared);
	xfer->xferBool(&m_indestructible);

	if (version < 2)
	{
		UnsignedShort systems = 0;
		xfer->xferUnsignedShort(&systems);
		for (ParticleSystemID gone; systems > 0; --systems)
			xfer->xferUser(&gone, sizeof(gone));
	}

	m_curArmorSetFlags.xfer(xfer);
	m_armorValid = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::loadPostProcess()
{
	BodyModule::loadPostProcess();
}
