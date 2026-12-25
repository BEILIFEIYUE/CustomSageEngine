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
#include "Common/BitFlagsIO.h"
#include "Common/CRCDebug.h"
#include "Common/DamageFX.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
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
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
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
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
constexpr Real kYellowDamagePercent = 0.25f;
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

void ra3Retaliate(Object *obj, Object *damager)
{
	if (damager == nullptr || obj->isEffectivelyDead())
		return;
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || !ai->isIdle())
		return;
	if (!RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() || RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() != RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
		return;
	const CanAttackResult r = obj->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, damager, CMD_FROM_PLAYER);
	if (r != ATTACKRESULT_POSSIBLE && r != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		return;
	RA3AIUpdateInterface::Ra3DupOrderScope ra3DupScope(!(GGC_LOGIC_ENV("GGC_RA3_DUPCMD_MOD_RETAL_OLD") &&
		GGC_LOGIC_ENV("GGC_RA3_DUPCMD_MOD_RETAL_OLD")[0] == '1'));
	ai->aiAttackObject(damager, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
}

Bool shouldRetaliateAgainstAggressorFallback(Object *obj, Object *damager)
{
	if (damager == nullptr)
		return FALSE;
	if (damager->isAirborneTarget())
		return FALSE;
	if (damager->getRelationship(obj) != ENEMIES)
		return FALSE;
	const Real distSqr = ThePartitionManager->getDistanceSquared(obj, damager, FROM_BOUNDINGSPHERE_2D);
	if (distSqr > sqr(TheAI->getAiData()->m_maxRetaliateDistance))
		return FALSE;
	if (obj->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;
	if (obj->isKindOf(KINDOF_DRONE))
		return FALSE;
	return TRUE;
}

Bool shouldRetaliateFallback(Object *obj)
{
	if (obj->isKindOf(KINDOF_CANNOT_RETALIATE) || obj->isKindOf(KINDOF_IMMOBILE) || obj->isKindOf(KINDOF_DRONE))
		return FALSE;
	AIUpdateInterface *ai = obj->getAI();
	if (!ai || !ai->isIdle())
		return FALSE;
	if (TheGlobalData->m_ra3Only && (RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE ||
	                                 RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION))
		return FALSE;
	if (obj->getStatusBits().test(OBJECT_STATUS_STEALTHED) && !obj->getStatusBits().test(OBJECT_STATUS_DETECTED))
		return FALSE;
	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return FALSE;
	return TRUE;
}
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
void RA3ActiveBody::applyStructureRubbleTransition(Object *obj)
{
	if (!obj || !obj->isKindOf(KINDOF_STRUCTURE))
		return;
	Real rubbleHeight = obj->getTemplate()->getStructureRubbleHeight();
	if (rubbleHeight <= 0.0f)
		rubbleHeight = SageUnitAISettings::get().m_defaultStructureRubbleHeight;
	obj->setGeometryInfoZ(rubbleHeight);
	if (!RA3BuildabilityGrid::keepsClassifiedWhenDead(obj))
	{
		TheAI->pathfinder()->removeObjectFromPathfindMap(obj);
		TheAI->pathfinder()->addObjectToPathfindMap(obj);
	}
	if (ra3RubbleResetOn())
		if (RA3ExperienceTracker *xp = RA3ObjectExtension::experienceTracker(obj))
			xp->resetToRankOne();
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
void RA3ActiveBody::playGroundDamageFX(Int fxType, Real amount, const Object *source, const Coord3D &pos)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GROUND_DAMAGE_FX_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	if (!TheSageAssetManager || fxType < 0)
		return;
	SageAssetManager *mgr = source ? SageAssetManager::forEngineName(source->getTemplate()->getName().str()) : nullptr;
	if (!mgr)
		mgr = TheSageAssetManager;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const Sage::Asset *dfxAsset = mgr->find(Sage::hash("DamageFX"), Sage::hash("GroundDamageFX"));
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
		if (type == 0 && !fallback.valid())
			fallback = g;
	}
	if (!group.valid())
		group = fallback;
	if (!group.valid())
		return;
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
	m_nextDamageFXTime(0),
	m_lastDamageFXDone((DamageType)-1),
	m_nextRA3DamageFXFrame(0),
	m_lastRA3DamageFXType(-1),
	m_lastDamageTimestamp(kInvalidBodyTimestamp),
	m_lastHealingTimestamp(kInvalidBodyTimestamp),
	m_frontCrushed(FALSE),
	m_backCrushed(FALSE),
	m_lastDamageCleared(FALSE),
	m_indestructible(FALSE),
	m_curArmorSet(nullptr),
	m_curDamageFX(nullptr)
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
void RA3ActiveBody::onDelete()
{
	deleteAllParticleSystems();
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
void RA3ActiveBody::setCorrectDamageState()
{
	m_curDamageState = calcBodyDamageState(m_currentHealth, m_maxHealth);
	if (m_curDamageState == BODY_RUBBLE && getObject()->isKindOf(KINDOF_STRUCTURE))
		applyStructureRubbleTransition(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::setDamageState(BodyDamageType newState)
{
	Real ratio = 1.0f;
	if (newState == BODY_PRISTINE)
		ratio = 1.0f;
	else if (newState == BODY_DAMAGED)
		ratio = TheGlobalData->m_unitDamagedThresh;
	else if (newState == BODY_REALLYDAMAGED)
		ratio = TheGlobalData->m_unitReallyDamagedThresh;
	else if (newState == BODY_RUBBLE)
		ratio = 0.0f;
	Real desiredHealth = m_maxHealth * ratio - 1.0f;
	desiredHealth = max(desiredHealth, 0.0f);
	internalChangeHealth(desiredHealth - m_currentHealth);
	setCorrectDamageState();
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::validateArmorAndDamageFX() const
{
	const RA3ArmorTemplateSet *set = TheRA3ArmorTemplateStore
		? TheRA3ArmorTemplateStore->findArmorTemplateSet(getObject()->getTemplate(), m_curArmorSetFlags)
		: nullptr;
	if (set && set != m_curArmorSet)
	{
		if (set->getArmorTemplate() && TheRA3ArmorTemplateStore)
			m_curArmor = TheRA3ArmorTemplateStore->makeArmor(set->getArmorTemplate());
		else
			m_curArmor.clear();
		m_curDamageFX = nullptr;
		m_curArmorSet = set;
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::ra3ArmorStep(const DamageInfoInput &in, Bool estimate) const
{
	validateArmorAndDamageFX();
	return computeArmorStep(getObject(), m_curArmor, in, estimate);
}

//-------------------------------------------------------------------------------------------------
Real RA3ActiveBody::estimateDamage(DamageInfoInput &damageInfo) const
{
	validateArmorAndDamageFX();

	if (RA3BridgeBuilderBehavior::takesNoDamage(getObject()))
		return 0.0f;

	if (damageInfo.m_damageType == DAMAGE_KILL_GARRISONED)
	{
		ContainModuleInterface *contain = getObject()->getContain();
		return (contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks()) ? 1.0f : 0.0f;
	}

	if (damageInfo.m_damageType == DAMAGE_SNIPER)
	{
		if (getObject()->isKindOf(KINDOF_STRUCTURE) && getObject()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return 0.0f;
	}

	if (healNoArmorOn())
	{
		if (damageInfo.m_damageType == DAMAGE_HEALING && m_currentHealth >= m_maxHealth)
			return 0.0f;
		return ra3ArmorStep(damageInfo, TRUE);
	}
	return m_curArmor.adjustDamage(damageInfo.m_damageType, damageInfo.m_amount);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::doDamageFX(const DamageInfo *damageInfo)
{
	const Int hitFXType = RA3DamageHitScope::currentDamageFXType();
	if (TheGlobalData->m_ra3Only && hitFXType >= 0 && m_curArmorSet && m_curArmorSet->getDamageFX())
	{
		Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		Coord3D hitPt;
		const Coord3D *fallbackHit = nullptr;
		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (!source && RA3Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1') &&
		    RA3BuildingDestruction::HitScope::hitPointFor(damageInfo, hitPt))
		{
			fallbackHit = &hitPt;
		}
		playObjectDamageFX(m_curArmorSet->getDamageFX(), hitFXType, damageInfo->out.m_actualDamageDealt, source,
			getObject(), m_nextRA3DamageFXFrame, m_lastRA3DamageFXType, fallbackHit);
	}

	DamageType damageTypeToUse = damageInfo->in.m_damageType;
	if (damageInfo->in.m_damageFXOverride != DAMAGE_UNRESISTABLE)
		damageTypeToUse = damageInfo->in.m_damageFXOverride;

	if (m_curDamageFX)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (damageTypeToUse == m_lastDamageFXDone && m_nextDamageFXTime > now)
			return;
		Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		m_lastDamageFXDone = damageTypeToUse;
		m_nextDamageFXTime = now + m_curDamageFX->getDamageFXThrottleTime(damageTypeToUse, source);
		m_curDamageFX->doDamageFX(damageTypeToUse, damageInfo->out.m_actualDamageDealt, source, getObject());
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::attemptDamage(DamageInfo *damageInfo)
{
	validateArmorAndDamageFX();

	// (0x7D2310, E1) damage nothing resists hurts what the scripts made indestructible, too
	if (damageInfo == nullptr || (m_indestructible && !(damageInfo->in.m_damageType == DAMAGE_UNRESISTABLE && RA3Scripts::checkedOpsOn())))
		return;

	if (RA3BridgeBuilderBehavior::passDamage(getObject(), damageInfo))
		return;

	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;

	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;

	Object *damager = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	if (damager)
		damageInfo->in.m_sourceTemplate = damager->getTemplate();

	Bool alreadyHandled = FALSE;
	Bool allowModifier = TRUE;
	Real amount = m_curArmor.adjustDamage(damageInfo->in.m_damageType, damageInfo->in.m_amount);
	if (damager && amount > 0.0f && damageInfo->in.m_damageType != DAMAGE_HEALING && !ra3AirSource(damager))
		amount *= m_curArmor.directionalScalar(*getObject()->getPosition(), getObject()->getOrientation(), *damager->getPosition());
	if (SageAttributeModifierPool::armorStepOn())
		amount = ra3ArmorStep(damageInfo->in, FALSE);

	switch (damageInfo->in.m_damageType)
	{
		case DAMAGE_HEALING:
		{
			if (!damageInfo->in.m_kill)
				attemptHealing(damageInfo);
			return;
		}
		case DAMAGE_KILL_GARRISONED:
		{
			const Int killsToMake = REAL_TO_INT_FLOOR(damageInfo->in.m_amount);
			ContainModuleInterface *contain = obj->getContain();
			if (contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks())
			{
				Int numKilled = 0;
				const ContainedItemsList *items = contain->getContainedItemsList();
				if (items)
				{
					for (ContainedItemsList::const_iterator it = items->begin(); (it != items->end()) && (numKilled < killsToMake); ++it)
					{
						Object *thingToKill = *it;
						if (!thingToKill->isEffectivelyDead())
						{
							if (damager)
								damager->scoreTheKill(thingToKill);
							thingToKill->kill();
							++numKilled;
							thingToKill->getControllingPlayer()->getAcademyStats()->recordClearedGarrisonedBuilding();
						}
					}
				}
			}
			alreadyHandled = TRUE;
			allowModifier = FALSE;
			break;
		}
		case DAMAGE_STATUS:
		{
			const Real realFramesToStatusFor = ConvertDurationFromMsecsToFrames(amount);
			obj->doStatusDamage(damageInfo->in.m_damageStatusType, REAL_TO_INT_CEIL(realFramesToStatusFor));
			alreadyHandled = TRUE;
			allowModifier = FALSE;
			break;
		}
		default:
			break;
	}

	if (allowModifier && damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE)
		amount *= m_damageScalar;

	Bool damageFxDone = FALSE;
	if (amount > 0.0f || damageInfo->in.m_kill)
	{
		const BodyDamageType oldState = m_curDamageState;
		if (damageInfo->in.m_kill)
			amount = m_currentHealth;

		if (!alreadyHandled)
			internalChangeHealth(-absorbDamage(damageInfo, amount));

		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;

		if (m_lastDamageTimestamp != TheGameLogic->getFrame() && m_lastDamageTimestamp != TheGameLogic->getFrame() - 1)
		{
			m_lastDamageInfo = *damageInfo;
			m_lastDamageCleared = FALSE;
			m_lastDamageTimestamp = TheGameLogic->getFrame();
		}
		else
		{
			Object *srcObj1 = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID);
			Object *srcObj2 = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
			if (srcObj2)
			{
				if (srcObj1)
				{
					if (srcObj2->isKindOf(KINDOF_VEHICLE) || srcObj2->isKindOf(KINDOF_INFANTRY) || srcObj2->isFactionStructure())
					{
						m_lastDamageInfo = *damageInfo;
						m_lastDamageCleared = FALSE;
						m_lastDamageTimestamp = TheGameLogic->getFrame();
					}
				}
				else
				{
					m_lastDamageInfo = *damageInfo;
					m_lastDamageCleared = FALSE;
					m_lastDamageTimestamp = TheGameLogic->getFrame();
				}
			}
		}

		if (m_lastDamageInfo.in.m_sourceID != INVALID_ID)
		{
			if (Object *srcObj = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID))
			{
				Player *srcPlayer = srcObj->getControllingPlayer();
				obj->getControllingPlayer()->setAttackedBy(srcPlayer->getPlayerIndex());
				RA3Commander::noteHit(obj, srcPlayer, m_currentHealth <= 0.0f);
			}
		}

		if (m_currentHealth < m_prevHealth)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			{
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onDamage(damageInfo);
			}
			RA3HitReactionBehavior::ra3HitReaction(obj, damageInfo);
		}

		if (m_curDamageState != oldState)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			{
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onBodyDamageStateChange(damageInfo, oldState, m_curDamageState);
			}

			if (m_curDamageState == BODY_DAMAGED)
			{
				AudioEventRTS damaged = *obj->getTemplate()->getSoundOnDamaged();
				damaged.setObjectID(obj->getID());
				TheAudio->addAudioEvent(&damaged);
			}
			else if (m_curDamageState == BODY_REALLYDAMAGED)
			{
				AudioEventRTS reallyDamaged = *obj->getTemplate()->getSoundOnReallyDamaged();
				reallyDamaged.setObjectID(obj->getID());
				TheAudio->addAudioEvent(&reallyDamaged);
			}
		}

		if (m_maxHealth > 0.0f &&
		    (m_prevHealth / m_maxHealth) > kYellowDamagePercent &&
		    (m_currentHealth / m_maxHealth) < kYellowDamagePercent &&
		    (m_currentHealth > 0.0f))
		{
			if (GameLogicRandomValue(0, 99) < 25)
			{
				AudioEventRTS fearSound = *obj->getTemplate()->getVoiceFear();
				fearSound.setPosition(obj->getPosition());
				fearSound.setPlayerIndex(obj->getControllingPlayer()->getPlayerIndex());
				TheAudio->addAudioEvent(&fearSound);
			}
		}

		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1'))
		{
			doDamageFX(damageInfo);
			damageFxDone = TRUE;
		}

		if (m_currentHealth <= 0.0f && m_prevHealth > 0.0f)
		{
			if (damager)
				damager->scoreTheKill(obj);
			obj->onDie(damageInfo);
		}
	}

	if (!damageFxDone)
		doDamageFX(damageInfo);

	if (TheAI->getAiData()->m_enableRepulsors && obj->isKindOf(KINDOF_CAN_BE_REPULSED))
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_REPULSOR));

	const Bool ra3Retaliation = ra3RetaliateOn();
	if (ra3Retaliation)
		ra3Retaliate(obj, damager);

	Player *controllingPlayer = obj->getControllingPlayer();
	if (!ra3Retaliation && controllingPlayer && controllingPlayer->isLogicalRetaliationModeEnabled() && controllingPlayer->getPlayerType() == PLAYER_HUMAN)
	{
		if (shouldRetaliateAgainstAggressorFallback(obj, damager))
		{
			PartitionFilterPlayerAffiliation f1(controllingPlayer, ALLOW_ALLIES, true);
			PartitionFilterOnMap filterMapStatus;
			PartitionFilter *filters[] = { &f1, &filterMapStatus, nullptr };

			const Real distance = TheAI->getAiData()->m_retaliateFriendsRadius + obj->getGeometryInfo().getBoundingCircleRadius();
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), distance, FROM_CENTER_2D, filters, ITER_FASTEST);
			MemoryPoolObjectHolder hold(iter);
			for (Object *them = iter->first(); them; them = iter->next())
			{
				if (!shouldRetaliateFallback(them))
					continue;
				AIUpdateInterface *ai = them->getAI();
				if (ai == nullptr || them->isKindOf(KINDOF_IMMOBILE))
					continue;
				const CanAttackResult result = them->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, damager, CMD_FROM_AI);
				if (result == ATTACKRESULT_POSSIBLE_AFTER_MOVING || result == ATTACKRESULT_POSSIBLE)
				{
					if (RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() && RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
					{
						RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry(RA3AIUpdateInterface::ra3DupModuleOn("GGC_RA3_DUPCMD_MOD_RETAL_OLD"));
						ai->aiAttackObject(damager, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					}
					else
					{
						ai->aiGuardRetaliate(damager, them->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					}
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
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

	if (RA3BridgeBuilderBehavior::passDamage(getObject(), damageInfo))
		return;

	Object *obj = getObject();
	if (obj->isKindOf(KINDOF_BRIDGE) == FALSE &&
	    obj->isKindOf(KINDOF_BRIDGE_TOWER) == FALSE &&
	    obj->isEffectivelyDead())
		return;

	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;

	const Real amount = healNoArmorOn() ? damageInfo->in.m_amount :
		m_curArmor.adjustDamage(damageInfo->in.m_damageType, damageInfo->in.m_amount);

	if (amount > 0.0f)
	{
		const BodyDamageType oldState = m_curDamageState;
		internalChangeHealth(amount);

		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;

		m_lastDamageInfo = *damageInfo;
		m_lastDamageCleared = FALSE;
#if RETAIL_COMPATIBLE_CRC || PRESERVE_STRUCTURE_STEALTH_DURING_REPAIR
		m_lastDamageTimestamp = TheGameLogic->getFrame();
#endif
		m_lastHealingTimestamp = TheGameLogic->getFrame();

		if (m_currentHealth > m_prevHealth)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onHealing(damageInfo);
			if (TheRA3DOTManager)
				TheRA3DOTManager->onHealed(obj);	// (764E20)
		}

		if (m_curDamageState != oldState)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onBodyDamageStateChange(damageInfo, oldState, m_curDamageState);
		}
	}

	doDamageFX(damageInfo);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::setInitialHealth(Int initialPercent)
{
	m_prevHealth = m_currentHealth;
	const Real factor = initialPercent / 100.0f;
	const Real newHealth = factor * m_initialHealth;
	internalChangeHealth(newHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::setMaxHealth(Real maxHealth, MaxHealthChangeType healthChangeType)
{
	const Real prevMaxHealth = m_maxHealth;
	m_maxHealth = maxHealth;
	m_initialHealth = maxHealth;

	switch (healthChangeType)
	{
		case PRESERVE_RATIO:
		{
			const Real ratio = prevMaxHealth > 0.0f ? m_currentHealth / prevMaxHealth : 1.0f;
			const Real newHealth = maxHealth * ratio;
			internalChangeHealth(newHealth - m_currentHealth);
			break;
		}
		case ADD_CURRENT_HEALTH_TOO:
			internalChangeHealth(maxHealth - prevMaxHealth);
			break;
		case SAME_CURRENTHEALTH:
			break;
		case FULLY_HEAL:
			internalChangeHealth(m_maxHealth - m_currentHealth);
			break;
		default:
			break;
	}

	if (m_currentHealth > maxHealth)
		internalChangeHealth(maxHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::evaluateVisualCondition()
{
	if (Drawable *draw = getObject()->getDrawable())
		draw->reactToBodyDamageStateChange(m_curDamageState);
	updateBodyParticleSystems();
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::createParticleSystems(const AsciiString &boneBaseName, const ParticleSystemTemplate *systemTemplate, Int maxSystems)
{
	if (systemTemplate == nullptr)
		return;
	Object *us = getObject();
	enum { MAX_BONES = 16 };
	Coord3D bonePositions[MAX_BONES];
	const Int numBones = us->getMultiLogicalBonePosition(boneBaseName.str(), MAX_BONES, bonePositions, nullptr, FALSE);
	if (numBones == 0)
		return;
	if (numBones < maxSystems)
		maxSystems = numBones;
	Bool usedBoneIndices[MAX_BONES] = { FALSE };
	const Coord3D *pos = nullptr;
	for (Int i = 0; i < maxSystems; ++i)
	{
		const Int boneIndex = GameClientRandomValue(0, maxSystems - i - 1);
		Int count = 0;
		Int j = 0;
		for (; j < numBones; ++j)
		{
			if (usedBoneIndices[j] == TRUE)
				continue;
			if (count == boneIndex)
			{
				pos = &bonePositions[j];
				usedBoneIndices[j] = TRUE;
				break;
			}
			++count;
		}
		DEBUG_ASSERTCRASH(j != numBones, ("RA3ActiveBody::createParticleSystems, Unable to select particle system index"));
		if (ParticleSystem *particleSystem = TheParticleSystemManager->createParticleSystem(systemTemplate))
		{
			particleSystem->setPosition(pos);
			particleSystem->attachToObject(us);
			m_particleSystems.push_back(particleSystem->getSystemID());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::deleteAllParticleSystems()
{
	for (ParticleSystemID id : m_particleSystems)
	{
		if (ParticleSystem *ps = TheParticleSystemManager->findParticleSystem(id))
			ps->destroy();
	}
	m_particleSystems.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::updateBodyParticleSystems()
{
	static const ParticleSystemTemplate *fireSmallTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoFireParticleSmallSystem);
	static const ParticleSystemTemplate *fireMediumTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoFireParticleMediumSystem);
	static const ParticleSystemTemplate *fireLargeTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoFireParticleLargeSystem);
	static const ParticleSystemTemplate *smokeSmallTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoSmokeParticleSmallSystem);
	static const ParticleSystemTemplate *smokeMediumTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoSmokeParticleMediumSystem);
	static const ParticleSystemTemplate *smokeLargeTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoSmokeParticleLargeSystem);
	static const ParticleSystemTemplate *aflameTemplate = TheParticleSystemManager->findTemplate(TheGlobalData->m_autoAflameParticleSystem);

	const ParticleSystemTemplate *fireSmall;
	const ParticleSystemTemplate *fireMedium;
	const ParticleSystemTemplate *fireLarge;
	const ParticleSystemTemplate *smokeSmall;
	const ParticleSystemTemplate *smokeMedium;
	const ParticleSystemTemplate *smokeLarge;
	Int countModifier;

	if (getObject()->testStatus(OBJECT_STATUS_AFLAME))
	{
		fireSmall = fireMediumTemplate;
		fireMedium = fireLargeTemplate;
		fireLarge = fireLargeTemplate;
		smokeSmall = fireSmallTemplate;
		smokeMedium = fireSmallTemplate;
		smokeLarge = fireSmallTemplate;
		countModifier = 2;
	}
	else
	{
		fireSmall = fireSmallTemplate;
		fireMedium = fireMediumTemplate;
		fireLarge = fireLargeTemplate;
		smokeSmall = smokeSmallTemplate;
		smokeMedium = smokeMediumTemplate;
		smokeLarge = smokeLargeTemplate;
		countModifier = 1;
	}

	deleteAllParticleSystems();

	createParticleSystems(TheGlobalData->m_autoFireParticleSmallPrefix, fireSmall, TheGlobalData->m_autoFireParticleSmallMax * countModifier);
	createParticleSystems(TheGlobalData->m_autoFireParticleMediumPrefix, fireMedium, TheGlobalData->m_autoFireParticleMediumMax * countModifier);
	createParticleSystems(TheGlobalData->m_autoFireParticleLargePrefix, fireLarge, TheGlobalData->m_autoFireParticleLargeMax * countModifier);
	createParticleSystems(TheGlobalData->m_autoSmokeParticleSmallPrefix, smokeSmall, TheGlobalData->m_autoSmokeParticleSmallMax * countModifier);
	createParticleSystems(TheGlobalData->m_autoSmokeParticleMediumPrefix, smokeMedium, TheGlobalData->m_autoSmokeParticleMediumMax * countModifier);
	createParticleSystems(TheGlobalData->m_autoSmokeParticleLargePrefix, smokeLarge, TheGlobalData->m_autoSmokeParticleLargeMax * countModifier);

	if (getObject()->testStatus(OBJECT_STATUS_AFLAME))
		createParticleSystems(TheGlobalData->m_autoAflameParticlePrefix, aflameTemplate, TheGlobalData->m_autoAflameParticleMax * countModifier);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::internalChangeHealth(Real delta)
{
	m_prevHealth = m_currentHealth;
	m_currentHealth += delta;

	if (m_currentHealth > m_maxHealth)
		m_currentHealth = m_maxHealth;
	if (m_currentHealth < 0.0f)
		m_currentHealth = 0.0f;

	const BodyDamageType oldState = m_curDamageState;
	setCorrectDamageState();

	if (m_curDamageState != oldState)
	{
		if (!getObject()->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
			evaluateVisualCondition();
	}

	getObject()->setEffectivelyDead(m_currentHealth <= 0.0f);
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
	if (oldLevel == newLevel)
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
void RA3ActiveBody::setAflame(Bool)
{
	updateBodyParticleSystems();
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::crc(Xfer *xfer)
{
	BodyModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	BodyModule::xfer(xfer);

	xfer->xferReal(&m_currentHealth);
	xfer->xferReal(&m_prevHealth);
	xfer->xferReal(&m_maxHealth);
	xfer->xferReal(&m_initialHealth);
	xfer->xferUser(&m_curDamageState, sizeof(BodyDamageType));
	xfer->xferUnsignedInt(&m_nextDamageFXTime);
	xfer->xferUser(&m_lastDamageFXDone, sizeof(DamageType));
	xfer->xferSnapshot(&m_lastDamageInfo);
	xfer->xferUnsignedInt(&m_lastDamageTimestamp);
	xfer->xferUnsignedInt(&m_lastHealingTimestamp);
	xfer->xferBool(&m_frontCrushed);
	xfer->xferBool(&m_backCrushed);
	xfer->xferBool(&m_lastDamageCleared);
	xfer->xferBool(&m_indestructible);

	UnsignedShort particleSystemCount = (UnsignedShort)m_particleSystems.size();
	xfer->xferUnsignedShort(&particleSystemCount);
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (ParticleSystemID id : m_particleSystems)
		{
			ParticleSystemID tmp = id;
			xfer->xferUser(&tmp, sizeof(ParticleSystemID));
		}
	}
	else
	{
		m_particleSystems.clear();
		for (UnsignedShort i = 0; i < particleSystemCount; ++i)
		{
			ParticleSystemID id;
			xfer->xferUser(&id, sizeof(ParticleSystemID));
			m_particleSystems.push_back(id);
		}
	}

	m_curArmorSetFlags.xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ActiveBody::loadPostProcess()
{
	BodyModule::loadPostProcess();
}
