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

// WeaponEffect.cpp -- see WeaponEffect.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES

#include "GameLogic/WeaponEffect.h"

#include "Common/INI.h"
#include "Common/DrawModule.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

//-------------------------------------------------------------------------------------------------
WeaponObjectFilter::WeaponObjectFilter() : m_set(FALSE), m_rule(RULE_ALL), m_relationships(0)
{
}

//-------------------------------------------------------------------------------------------------
void WeaponObjectFilter::parse(INI *ini)
{
	m_set = TRUE;
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (stricmp(token, "ALL") == 0)
			m_rule = RULE_ALL;
		else if (stricmp(token, "ANY") == 0)
			m_rule = RULE_ANY;
		else if (stricmp(token, "NONE") == 0)
			m_rule = RULE_NONE;
		else if (stricmp(token, "ALLIES") == 0)
			m_relationships |= 1;
		else if (stricmp(token, "ENEMIES") == 0)
			m_relationships |= 2;
		else if (stricmp(token, "NEUTRAL") == 0)
			m_relationships |= 4;
		else if (stricmp(token, "SAME_PLAYER") == 0)
			m_relationships |= 8;
		else
		{
			const Bool minus = token[0] == '-';
			const char *name = token[0] == '-' || token[0] == '+' ? token + 1 : token;
			if (strnicmp(name, "STATUS:", 7) == 0)
			{
				const Int bit = ObjectStatusMaskType::getSingleBitFromName(name + 7);
				if (bit >= 0)
					(minus ? m_statusExclude : m_status).set(bit);
			}
			else if (strnicmp(name, "THING:", 6) == 0)
				(minus ? m_excludeThings : m_includeThings).push_back(AsciiString(name + 6));
			else
			{
				const Int bit = KindOfMaskType::getSingleBitFromName(name);
				if (bit >= 0)
					(minus ? m_exclude : m_include).set(bit);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::matches(const Object *victim, const Object *source) const
{
	if (!m_set)
		return TRUE;
	if (!victim)
		return FALSE;
	const AsciiString &name = victim->getTemplate()->getName();
	for (const AsciiString &t : m_excludeThings)
		if (t.compareNoCase(name) == 0)
			return FALSE;
	for (const AsciiString &t : m_includeThings)
		if (t.compareNoCase(name) == 0)
			return TRUE;
	if (m_relationships && source)
	{
		const Relationship r = source->getRelationship(victim);
		UnsignedInt bits = r == ALLIES ? 1u : r == ENEMIES ? 2u : 4u;
		if (source->getControllingPlayer() && source->getControllingPlayer() == victim->getControllingPlayer())
			bits |= 8u;
		if ((m_relationships & bits) == 0)
			return FALSE;
	}
	if (m_status.any() && !victim->getStatusBits().testForAll(m_status))
		return FALSE;
	if (m_statusExclude.any() && victim->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	if (m_exclude.any() && victim->isAnyKindOf(m_exclude))
		return FALSE;
	if (m_include.any())
		return victim->isAnyKindOf(m_include);
	return m_rule != RULE_NONE;
}

namespace
{

const Int MAX_WARHEAD_DEPTH = 8;

bool logDamage()
{
	// GGC_RA3_DAMAGE=1: every hit of the Damage effect in the log
	static const bool on = getenv("GGC_RA3_DAMAGE") && getenv("GGC_RA3_DAMAGE")[0] == '1';
	return on;
}

std::vector<WeaponEffect *> &allEffects()
{
	static std::vector<WeaponEffect *> s_all;
	return s_all;
}

std::vector<WeaponObjectFilter *> &allFilters()
{
	static std::vector<WeaponObjectFilter *> s_all;
	return s_all;
}

// --- Standard: the engine weapon's own fields --------------------------------------------------
class StandardEffect : public WeaponEffect
{
public:
	virtual void apply(const WeaponHit &hit) const override
	{
		hit.weapon->dealStandardDamage(hit.sourceID, hit.victimID, hit.pos, *hit.bonus, hit.isProjectileDetonation);
	}
	virtual const char *getTypeName() const override { return "Standard"; }
};

// --- Damage: Red Alert 3 DamageNugget ------------------------------------------------------------
struct DamageScalar
{
	Real scalar;
	WeaponObjectFilter filter;
};

class DamageEffect : public WeaponEffect
{
public:
	Real m_amount = 0;
	Real m_radius = 0;
	Real m_minRadius = 0;     ///< full damage this close
	Real m_taperOff = -1;     ///< the damage at the edge of the radius (Red Alert 3's DamageTaperOff); < 0 = none
	Real m_arc = 360;         ///< degrees about the shooter's facing it hurts in (Red Alert 3's DamageArc)
	Bool m_arcInverted = FALSE;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	WeaponObjectFilter m_filter;
	std::vector<DamageScalar> m_scalars;

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static void parseScalar(INI *ini, void *instance, void *store, const void *)
	{
		DamageScalar d;
		d.scalar = INI::scanPercentToReal(ini->getNextToken());
		d.filter.parse(ini);
		static_cast<std::vector<DamageScalar> *>(store)->push_back(d);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount",      INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_amount ) },
			{ "Radius",      INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_radius ) },
			{ "MinRadius",   INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_minRadius ) },
			{ "TaperOff",    INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_taperOff ) },
			{ "Arc",         INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_arc ) },
			{ "ArcInverted", INI::parseBool,                          nullptr,       offsetof( DamageEffect, m_arcInverted ) },
			{ "DamageType",  DamageTypeFlags::parseSingleBitFromINI,  nullptr,       offsetof( DamageEffect, m_damageType ) },
			{ "DeathType",   INI::parseIndexList,                     TheDeathNames, offsetof( DamageEffect, m_deathType ) },
			{ "Filter",      parseFilter,                             nullptr,       offsetof( DamageEffect, m_filter ) },
			{ "Scalar",      parseScalar,                             nullptr,       offsetof( DamageEffect, m_scalars ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	/// whether the victim is within the arc about the shooter's facing
	Bool inArc(const Object *source, const Object *victim) const
	{
		if (m_arc >= 360.0f || !source)
			return TRUE;
		Coord3D d;
		d.x = victim->getPosition()->x - source->getPosition()->x;
		d.y = victim->getPosition()->y - source->getPosition()->y;
		if (d.x * d.x + d.y * d.y < 1e-6f)
			return !m_arcInverted;
		Real off = atan2f(d.y, d.x) - source->getOrientation();
		while (off > PI)
			off -= 2 * PI;
		while (off < -PI)
			off += 2 * PI;
		const Bool inside = fabsf(off) * 180.0f / PI <= m_arc * 0.5f;
		return inside != m_arcInverted;
	}

	virtual const char *getTypeName() const override { return "Damage"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		const Coord3D *pos = primaryVictim ? primaryVictim->getPosition() : hit.pos;
		if (pos == nullptr)
			return;

		// damage done by a projectile counts as done by its launcher (as for the engine's weapons)
		ObjectID creditID = hit.sourceID;
		if (source && source->isKindOf(KINDOF_PROJECTILE))
		{
			for (BehaviorModule **u = source->getBehaviorModules(); *u; ++u)
			{
				ProjectileUpdateInterface *pui = (*u)->getProjectileUpdateInterface();
				if (pui)
				{
					creditID = pui->projectileGetLauncherID();
					break;
				}
			}
		}

		const Int affects = hit.weapon->getAffectsMask();
		SimpleObjectIterator *iter = nullptr;
		Object *victim;
		Real distSqr;
		if (m_radius > 0.0f)
		{
			iter = ThePartitionManager->iterateObjectsInRange(pos, m_radius, FROM_BOUNDINGSPHERE_3D);   // as the engine's weapons
			victim = iter->firstWithNumeric(&distSqr);
		}
		else
		{
			victim = primaryVictim;
			distSqr = 0;
			// a projectile's warhead without a radius hits what the projectile hit: the nearest
			// object whose bounds it touches (the launcher and the projectile excepted)
			if (victim == nullptr && hit.isProjectileDetonation)
			{
				const Real TOUCH = 5.0f;
				SimpleObjectIterator *touching = ThePartitionManager->iterateObjectsInRange(pos, TOUCH, FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR);
				MemoryPoolObjectHolder holdTouching(touching);
				for (Object *o = touching->first(); o; o = touching->next())
				{
					if (o == source || o->getID() == creditID || o->isKindOf(KINDOF_PROJECTILE) || o->isEffectivelyDead())
						continue;
					victim = o;
					break;
				}
			}
		}
		MemoryPoolObjectHolder hold(iter);
		for (; victim != nullptr; victim = iter ? iter->nextWithNumeric(&distSqr) : nullptr)
		{
			// the direct target is always hit; others by the weapon's RadiusDamageAffects
			if (source && victim != primaryVictim)
			{
				if (victim == source || source->getProducerID() == victim->getID())
				{
					if ((affects & WEAPON_AFFECTS_SELF) == 0)
						continue;
				}
				else
				{
					const Relationship r = victim->getRelationship(source);
					const Int required = r == ALLIES ? WEAPON_AFFECTS_ALLIES : r == ENEMIES ? WEAPON_AFFECTS_ENEMIES : WEAPON_AFFECTS_NEUTRALS;
					if ((affects & required) == 0)
						continue;
				}
			}
			if (!m_filter.matches(victim, source) || !inArc(source, victim))
				continue;
			// falling linearly from Amount at MinRadius to TaperOff at Radius
			Real amount = m_amount;
			if (m_radius > 0.0f && m_taperOff >= 0.0f)
			{
				const Real dist = sqrtf(distSqr);
				Real f = m_radius > m_minRadius ? (dist - m_minRadius) / (m_radius - m_minRadius) : 0.0f;
				f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
				amount += (m_taperOff - m_amount) * f;
			}
			for (const DamageScalar &d : m_scalars)
				if (d.filter.matches(victim, source))
					amount *= d.scalar;
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = m_damageType;
			damageInfo.in.m_deathType = m_deathType;
			damageInfo.in.m_sourceID = creditID;
			damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
			damageInfo.in.m_amount = amount;
			victim->attemptDamage(&damageInfo);
			if (logDamage())
			{
				fprintf(stderr, "[ra3damage] frame %u %s: %s %.0f at %.1f from the hit, %.1f dealt\n", TheGameLogic->getFrame(),
				        hit.weapon->getName().str(), victim->getTemplate()->getName().str(), amount, sqrtf(distSqr),
				        damageInfo.out.m_actualDamageDealt);
				fflush(stderr);
			}
		}
	}
};

// --- Delayed: another weapon's effects at the same place later (Red Alert 3's DelayTimeSeconds) -----
class DelayedEffect : public WeaponEffect
{
public:
	UnsignedInt m_delay = 0;       ///< logic frames
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Delay",  INI::parseDurationUnsignedInt, nullptr, offsetof( DelayedEffect, m_delay ) },
			{ "Weapon", INI::parseAsciiString,         nullptr, offsetof( DelayedEffect, m_weaponName ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Delayed"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || !TheWeaponStore)
			return;
		Coord3D pos;
		if (hit.pos)
			pos = *hit.pos;
		else if (const Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr)
			pos = *victim->getPosition();
		else
			return;
		TheWeaponStore->setDelayedDamage(m_weapon, &pos, TheGameLogic->getFrame() + (m_delay ? m_delay : 1), hit.sourceID,
		                                 hit.victimID, *hit.bonus);
	}
};

// --- Warhead: another weapon's effects at the same place -----------------------------------------
class WarheadEffect : public WeaponEffect
{
public:
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Weapon", INI::parseAsciiString, nullptr, offsetof( WarheadEffect, m_weaponName ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Warhead"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		WeaponHit inner = hit;
		inner.weapon = m_weapon;
		inner.depth = hit.depth + 1;
		inner.isProjectileDetonation = TRUE;   // the warhead lands where the shot did
		m_weapon->applyEffects(inner);
	}
};

// --- FX: an FXList where the shot lands (a Red Alert 3 warhead's FireFX: the impact) -------------
class FXEffect : public WeaponEffect
{
public:
	const FXList *m_fx = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "FXList", INI::parseFXList, nullptr, offsetof( FXEffect, m_fx ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "FX"; }

	// (an effect for the eye: no game state changes)
	virtual void apply(const WeaponHit &hit) const override
	{
		if (m_fx && hit.pos)
			FXList::doFXPos(m_fx, hit.pos);
	}
};

// --- Laser: Red Alert 3 ActivateLaserNugget: the shooter's beam of that id, to the target ----------
class LaserEffect : public WeaponEffect
{
public:
	Int m_laserId = 0;
	UnsignedInt m_lifetime = 0;     ///< logic frames
	Real m_overShoot = 0;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "LaserId",   INI::parseInt,                    nullptr, offsetof( LaserEffect, m_laserId ) },
			{ "Lifetime",  INI::parseDurationUnsignedInt,    nullptr, offsetof( LaserEffect, m_lifetime ) },
			{ "OverShoot", INI::parseReal,                   nullptr, offsetof( LaserEffect, m_overShoot ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Laser"; }

	// (an effect for the eye: the shooter's draw modules show the beam; no game state changes)
	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		Drawable *draw = source ? source->getDrawable() : nullptr;
		if (!draw)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		Coord3D target;
		if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		else if (hit.pos)
			target = *hit.pos;
		else
			return;
		// the slot of the weapon that fired (the beam starts at its bone)
		WeaponSlotType wslot = PRIMARY_WEAPON;
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *w = source->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (w && w->getTemplate() == hit.weapon)
			{
				wslot = (WeaponSlotType)i;
				break;
			}
		}
		for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				li->activateLaser(m_laserId, wslot, victim ? victim->getID() : INVALID_ID, target, m_lifetime, m_overShoot);
	}
};

// --- read but not acted on yet --------------------------------------------------------------------
class SuppressionEffect : public WeaponEffect
{
public:
	Real m_radius = 0;
	Real m_amount = 0;
	Real m_duration = 0;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",   INI::parseReal, nullptr, offsetof( SuppressionEffect, m_radius ) },
			{ "Amount",   INI::parseReal, nullptr, offsetof( SuppressionEffect, m_amount ) },
			{ "Duration", INI::parseReal, nullptr, offsetof( SuppressionEffect, m_duration ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "Suppression"; }
	virtual void apply(const WeaponHit &) const override {}   // the engine has no suppression yet
};

class InformTargetEffect : public WeaponEffect
{
public:
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] = { { nullptr, nullptr, nullptr, 0 } };
		return table;
	}
	virtual const char *getTypeName() const override { return "InformTarget"; }
	virtual void apply(const WeaponHit &) const override {}   // nothing reacts to incoming shots yet
};

template <class T>
WeaponEffect *parseInto(INI *ini)
{
	T *e = new T;
	allEffects().push_back(e);
	ini->initFromINI(e, T::fieldParse());
	return e;
}

} // namespace

WeaponEffect *WeaponEffect::parse(INI *ini)
{
	const char *type = ini->getNextToken();
	if (stricmp(type, "Damage") == 0)
		return parseInto<DamageEffect>(ini);
	if (stricmp(type, "Warhead") == 0)
		return parseInto<WarheadEffect>(ini);
	if (stricmp(type, "Suppression") == 0)
		return parseInto<SuppressionEffect>(ini);
	if (stricmp(type, "FX") == 0)
		return parseInto<FXEffect>(ini);
	if (stricmp(type, "InformTarget") == 0)
		return parseInto<InformTargetEffect>(ini);
	if (stricmp(type, "Laser") == 0)
		return parseInto<LaserEffect>(ini);
	if (stricmp(type, "Delayed") == 0)
		return parseInto<DelayedEffect>(ini);
	if (stricmp(type, "Standard") == 0)
	{
		static const FieldParse none[] = { { nullptr, nullptr, nullptr, 0 } };
		ini->initFromINI(nullptr, none);
		return const_cast<WeaponEffect *>(standard());
	}
	DEBUG_CRASH(("unknown weapon effect type '%s'", type));
	throw INI_INVALID_DATA;
}

const WeaponEffect *WeaponEffect::standard()
{
	static StandardEffect s_standard;
	return &s_standard;
}

const WeaponObjectFilter *WeaponEffect::parseFilter(INI *ini)
{
	WeaponObjectFilter *f = new WeaponObjectFilter;
	allFilters().push_back(f);
	f->parse(ini);
	return f;
}

void WeaponEffect::deleteAll()
{
	for (WeaponEffect *e : allEffects())
		delete e;
	allEffects().clear();
	for (WeaponObjectFilter *f : allFilters())
		delete f;
	allFilters().clear();
}
