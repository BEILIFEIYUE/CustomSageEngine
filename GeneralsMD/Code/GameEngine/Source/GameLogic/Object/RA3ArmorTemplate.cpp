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
// RA3ArmorTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising ArmorTemplate
// & Store (retail 0x006FA100).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3ArmorTemplate.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cmath>
#include <cstdio>
#include <cstring>

const RA3DamageHitScope *RA3DamageHitScope::s_current = nullptr;
RA3ArmorTemplateStore *TheRA3ArmorTemplateStore = nullptr;

namespace
{

Bool ra3ArmorPart(const char *old)
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Real quantizePercent(Real raw)
{
	char buf[64];
	snprintf(buf, sizeof(buf), "%.4g%%", (double)(raw * 100.0f));
	char *pctSign = strchr(buf, '%');
	if (pctSign)
		*pctSign = '\0';
	Real val = 0.0f;
	sscanf(buf, "%f", &val);
	return val / 100.0f;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3ArmorTemplate::RA3ArmorTemplate()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplate::clear()
{
	m_defaultRaw = 1.0f;
	m_defaultPct = 1.0f;
	m_damageScalar = 1.0f;
	m_sideDamageScalar = 1.0f;
	m_rearDamageScalar = 1.0f;
	m_flankedPenalty = 1.0f;
	m_rawScalars[WHOLE] = m_rawScalars[SIDE] = m_rawScalars[REAR] = 1.0f;
	m_entries.clear();
}

//-------------------------------------------------------------------------------------------------
Int RA3ArmorTemplate::mapDamageNameToRA3(const char *name)
{
	if (!name || !name[0])
		return -1;
	for (const Sage::EnumName *e = Sage::Enums::Uprising::DamageTypeNames; e->name; ++e)
		if (_stricmp(e->name, name) == 0 && e->value >= 0 && e->value < (Int)RA3_DAMAGE_NUM_TYPES)
			return e->value;
	// Engine damage names that map to RA3 damage names
	if (_stricmp(name, "EXPLOSION") == 0)
		return RA3_DAMAGE_EXPLOSIVE;
	if (_stricmp(name, "SMALL_ARMS") == 0 || _stricmp(name, "GATTLING") == 0)
		return RA3_DAMAGE_GUN;
	if (_stricmp(name, "ARMOR_PIERCING") == 0)
		return RA3_DAMAGE_CANNON;
	if (_stricmp(name, "JET_MISSILES") == 0 || _stricmp(name, "COMANCHE_VULCAN") == 0)
		return RA3_DAMAGE_ROCKET;
	return -1;
}

//-------------------------------------------------------------------------------------------------
Int RA3ArmorTemplate::mapEngineDamageToRA3(DamageType t)
{
	switch (t)
	{
		case DAMAGE_FORCE:        return RA3_DAMAGE_FORCE;
		case DAMAGE_CRUSH:            return RA3_DAMAGE_CRUSH;
		case DAMAGE_SLASH:        return RA3_DAMAGE_SLASH;
		case DAMAGE_PIERCE:       return RA3_DAMAGE_PIERCE;
		case DAMAGE_FLAME:            return RA3_DAMAGE_FLAME;
		case DAMAGE_HEALING:          return RA3_DAMAGE_HEALING;
		case DAMAGE_UNRESISTABLE:     return RA3_DAMAGE_UNRESISTABLE;
		case DAMAGE_WATER:            return RA3_DAMAGE_WATER;
		case DAMAGE_PENALTY:          return RA3_DAMAGE_PENALTY;
		case DAMAGE_FALLING:          return RA3_DAMAGE_FALLING;
		case DAMAGE_BLAST:        return RA3_DAMAGE_BLAST;
		case DAMAGE_REFLECTED:    return RA3_DAMAGE_REFLECTED;
		case DAMAGE_PASSENGER:    return RA3_DAMAGE_PASSENGER;
		case DAMAGE_MAGIC:        return RA3_DAMAGE_MAGIC;
		case DAMAGE_UNDEFINED:    return RA3_DAMAGE_UNDEFINED;
		case DAMAGE_LOGICAL_FIRE: return RA3_DAMAGE_LOGICAL_FIRE;
		case DAMAGE_POISON:           return RA3_DAMAGE_POISON;
		case DAMAGE_LASER:            return RA3_DAMAGE_LASER;
		case DAMAGE_PLASMA:       return RA3_DAMAGE_PLASMA;
		case DAMAGE_FIRE:         return RA3_DAMAGE_FIRE;
		case DAMAGE_ROCKET:       return RA3_DAMAGE_ROCKET;
		case DAMAGE_GUN:          return RA3_DAMAGE_GUN;
		case DAMAGE_CANNON:       return RA3_DAMAGE_CANNON;
		case DAMAGE_GRENADE:      return RA3_DAMAGE_GRENADE;
		case DAMAGE_SNIPER:           return RA3_DAMAGE_SNIPER;
		case DAMAGE_MINE:         return RA3_DAMAGE_MINE;
		case DAMAGE_TIBERIUM:     return RA3_DAMAGE_TIBERIUM;
		case DAMAGE_STORM_SHIELD: return RA3_DAMAGE_STORM_SHIELD;
		case DAMAGE_MELEE:            return RA3_DAMAGE_MELEE;
		case DAMAGE_AUTO_CANNON:  return RA3_DAMAGE_AUTO_CANNON;
		case DAMAGE_IMPACT:       return RA3_DAMAGE_IMPACT;
		case DAMAGE_EXPLOSIVE:    return RA3_DAMAGE_EXPLOSIVE;
		case DAMAGE_CONCUSSIVE:   return RA3_DAMAGE_CONCUSSIVE;
		case DAMAGE_FLAK:         return RA3_DAMAGE_FLAK;
		case DAMAGE_PRISM:        return RA3_DAMAGE_PRISM;
		case DAMAGE_TESLA:        return RA3_DAMAGE_TESLA;
		case DAMAGE_KI:           return RA3_DAMAGE_KI;
		case DAMAGE_RADIATION:        return RA3_DAMAGE_RADIATION;
		default:                      return -1;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game)
{
	clear();
	if (!asset.data)
		return;
	const Sage::TokenObject t = Sage::TokenObject::root(asset);
	const Sage::EnumName *damageNames =
		(game == Sage::Game::Uprising) ? Sage::Enums::Uprising::DamageTypeNames
		: (game == Sage::Game::RedAlert3) ? Sage::Enums::RedAlert3::DamageTypeNames
		: (game == Sage::Game::TiberianTwilight) ? Sage::Enums::TiberianTwilight::DamageTypeNames
		: (Sage::sage2PathsOn() && game == Sage::Game::TiberiumWars) ? Sage::Enums::TiberiumWars::DamageTypeNames
		: (Sage::sage2PathsOn() && game == Sage::Game::KanesWrath) ? Sage::Enums::KanesWrath::DamageTypeNames
		: Sage::DamageTypeNames;
	m_defaultRaw = t.getFloat("Default", 1.0f);
	m_defaultPct = quantizePercent(m_defaultRaw);

	m_rawScalars[WHOLE] = t.getFloat("DamageScalar", 1.0f);
	m_rawScalars[SIDE] = t.getFloat("SideDamageScalar", 1.0f);
	m_rawScalars[REAR] = t.getFloat("RearDamageScalar", 1.0f);
	if (t.getFloat("DamageScalar", 1.0f) != 1.0f)
		m_damageScalar = quantizePercent(t.getFloat("DamageScalar", 1.0f));
	if (t.getFloat("SideDamageScalar", 1.0f) != 1.0f)
		m_sideDamageScalar = quantizePercent(t.getFloat("SideDamageScalar", 1.0f));
	if (t.getFloat("RearDamageScalar", 1.0f) != 1.0f)
		m_rearDamageScalar = quantizePercent(t.getFloat("RearDamageScalar", 1.0f));
	if (t.has("FlankedPenalty"))
		m_flankedPenalty = t.getFloat("FlankedPenalty", 1.0f);

	for (const Sage::TokenObject &e : t.list("Armor"))
	{
		const Int gameDmg = e.getInt("Damage", -1);
		const char *dmgName = Sage::enumName(damageNames, gameDmg);
		const Int ra3Dmg = dmgName ? mapDamageNameToRA3(dmgName) : -1;
		if (ra3Dmg < 0 || ra3Dmg >= (Int)RA3_DAMAGE_NUM_TYPES)
			continue;
		Entry entry;
		entry.damageType = ra3Dmg;
		entry.raw = e.getFloat("Percent", 1.0f);
		entry.pct = quantizePercent(entry.raw);
		m_entries.push_back(entry);
	}
}

//-------------------------------------------------------------------------------------------------
/** (6FA100, E1) the first entry of the type, else Default. GGC_RA3_ARMOR_FIRSTMATCH_OLD=1: the last one */
Real RA3ArmorTemplate::coefficientForRA3Type(Int ra3DamageType, Bool firstMatch, Bool raw) const
{
	const Entry *found = nullptr;
	for (const Entry &entry : m_entries)
		if (entry.damageType == ra3DamageType)
		{
			found = &entry;
			if (firstMatch)
				break;
		}
	if (found == nullptr)
		return raw ? m_defaultRaw : m_defaultPct;
	return raw ? found->raw : found->pct;
}

//-------------------------------------------------------------------------------------------------
/** (75BF70, E1) UNRESISTABLE: all of it; else times the entry. (DamageScalar comes before it there, with the direction; no data has one.)
	* GGC_RA3_ARMOR_RAWPCT_OLD=1: the percent as it is written */
Real RA3ArmorTemplate::adjustRA3Damage(Int ra3DamageType, Real damage) const
{
	if (ra3DamageType == (Int)RA3_DAMAGE_UNRESISTABLE)
		return damage;
	const Bool raw = rawOn();
	const Real left = damage * coefficientForRA3Type(ra3DamageType, ra3ArmorPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_FIRSTMATCH_OLD")), raw) *
		(raw && sidesOn() ? m_rawScalars[WHOLE] : m_damageScalar);
	return left < 0.0f && !sidesOn() ? 0.0f : left;
}

/// GGC_RA3_ARMOR_SIDE_OLD=1: the sides' and the whole's percent as they are written, just 135 degrees is the rear, the front already from a
/// thousandth away, nothing below 0
Bool RA3ArmorTemplate::sidesOn()
{
	return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_ARMOR_SIDE_OLD"));
}

Bool RA3ArmorTemplate::rawOn()
{
	return ra3ArmorPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_RAWPCT_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// (the data's type of the shot that hits, when it is known: the engine's own has fewer)
Real RA3ArmorTemplate::adjustDamage(DamageType engineType, Real damage) const
{
	if (engineType == DAMAGE_UNRESISTABLE || engineType == DAMAGE_SUBDUAL_UNRESISTABLE)
		return damage;
	const Int native = RA3DamageHitScope::currentRA3DamageType();
	return adjustRA3Damage(native >= 0 ? native : mapEngineDamageToRA3(engineType), damage);
}

//-------------------------------------------------------------------------------------------------
/** (6FD230, 6DCC10, E1) by the angle the attacker is seen at: more than 135 degrees off its front the rear's, more than 45 the side's; right over
	* it the front */
Real RA3ArmorTemplate::directionalScalar(const Coord3D &victimPos, Real victimAngle, const Coord3D &attackerPos) const
{
	const Real dx = attackerPos.x - victimPos.x, dy = attackerPos.y - victimPos.y;
	const Real away = sqrtf(dx * dx + dy * dy);
	if (away == 0.0f || (away < 0.001f && !sidesOn()))
		return 1.0f;
	const Real COS_45 = 0.70710678f;
	const Real ahead = (dx * Cos(victimAngle) + dy * Sin(victimAngle)) / away;
	if (ahead >= COS_45)
		return 1.0f;
	const Bool rear = ahead < -COS_45 || (ahead == -COS_45 && !sidesOn());
	return rawOn() && sidesOn() ? m_rawScalars[rear ? REAR : SIDE] : rear ? m_rearDamageScalar : m_sideDamageScalar;
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplate::parseINIEntry(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3ArmorTemplate *self = static_cast<RA3ArmorTemplate *>(instance);
	const char *damageName = ini->getNextToken();
	const Real pct = INI::scanPercentToReal(ini->getNextToken());
	if (stricmp(damageName, "Default") == 0)
	{
		self->m_defaultPct = pct;
		self->m_defaultRaw = pct;
		return;
	}
	const Int ra3Dmg = mapDamageNameToRA3(damageName);
	if (ra3Dmg >= 0)
	{
		Entry e;
		e.damageType = ra3Dmg;
		e.raw = pct;
		e.pct = pct;
		self->m_entries.push_back(e);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplate::parseINIRawEntry(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3ArmorTemplate *self = static_cast<RA3ArmorTemplate *>(instance);
	const char *damageName = ini->getNextToken();
	const Real raw = INI::scanReal(ini->getNextToken());
	const Real pct = INI::scanPercentToReal(ini->getNextToken());
	const Int ra3Dmg = mapDamageNameToRA3(damageName);
	if (ra3Dmg >= 0)
	{
		Entry e;
		e.damageType = ra3Dmg;
		e.raw = raw;
		e.pct = pct;
		self->m_entries.push_back(e);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplate::parseINIRawDefault(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3ArmorTemplate *self = static_cast<RA3ArmorTemplate *>(instance);
	self->m_defaultRaw = INI::scanReal(ini->getNextToken());
	self->m_defaultPct = INI::scanPercentToReal(ini->getNextToken());
	self->m_entries.clear();
}

//-------------------------------------------------------------------------------------------------
RA3ArmorTemplateStore::RA3ArmorTemplateStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3ArmorTemplateStore::~RA3ArmorTemplateStore()
{
	m_templates.clear();
	m_objectArmorSets.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateStore::init()
{
	m_templates.clear();
	m_objectArmorSets.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateStore::reset()
{
}

//-------------------------------------------------------------------------------------------------
RA3ArmorTemplate &RA3ArmorTemplateStore::createOrReplace(NameKeyType key)
{
	RA3ArmorTemplate &tmpl = m_templates[key];
	tmpl.clear();
	return tmpl;
}

//-------------------------------------------------------------------------------------------------
RA3ArmorTemplate &RA3ArmorTemplateStore::createOrReplace(const char *name)
{
	const NameKeyType key = TheNameKeyGenerator->nameToKey(name);
	return createOrReplace(key);
}

//-------------------------------------------------------------------------------------------------
const RA3ArmorTemplate *RA3ArmorTemplateStore::findArmorTemplate(NameKeyType key) const
{
	std::map<NameKeyType, RA3ArmorTemplate>::const_iterator it = m_templates.find(key);
	return it != m_templates.end() ? &it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3ArmorTemplate *RA3ArmorTemplateStore::findArmorTemplate(const AsciiString &name) const
{
	return TheNameKeyGenerator ? findArmorTemplate(TheNameKeyGenerator->nameToKey(name)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3ArmorTemplate *RA3ArmorTemplateStore::findArmorTemplate(const char *name) const
{
	return (name && name[0] && TheNameKeyGenerator) ? findArmorTemplate(TheNameKeyGenerator->nameToKey(name)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateStore::clearTemplateArmorSets(NameKeyType templateKey)
{
	TemplateArmorTable &tbl = m_objectArmorSets[templateKey];
	tbl.sets.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateStore::addTemplateArmorSet(NameKeyType templateKey, const RA3ArmorTemplateSet &set)
{
	TemplateArmorTable &tbl = m_objectArmorSets[templateKey];
	tbl.sets.push_back(set);
}

//-------------------------------------------------------------------------------------------------
/** (7E3F10, E1) of the template's sets the one with the most of its Conditions met; of equal ones the one with the fewest not met; of equal ones the
	* first */
const RA3ArmorTemplateSet *RA3ArmorTemplateStore::findArmorTemplateSet(const ThingTemplate *tmpl, const RA3ArmorSetFlags &flags) const
{
	if (!tmpl || !TheNameKeyGenerator)
		return &m_emptyArmorSet;
	const std::map<NameKeyType, TemplateArmorTable>::const_iterator table = m_objectArmorSets.find(TheNameKeyGenerator->nameToKey(tmpl->getName()));
	const RA3ArmorTemplateSet *best = nullptr;
	Int most = 0, fewest = 999;
	if (table != m_objectArmorSets.end())
		for (const RA3ArmorTemplateSet &set : table->second.sets)
		{
			const RA3ArmorSetFlags &conditions = set.getConditions();
			const Int met = flags.countIntersection(conditions), unmet = flags.countInverseIntersection(conditions);
			if (met > most || (met == most && unmet < fewest))
			{
				best = &set;
				most = met;
				fewest = unmet;
			}
		}
	return best != nullptr ? best : &m_emptyArmorSet;
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateStore::parseArmorDefinitionINI(INI *ini)
{
	if (!TheRA3ArmorTemplateStore || !TheNameKeyGenerator)
		return;
	static const FieldParse myFieldParse[] =
	{
		{ "Armor", RA3ArmorTemplate::parseINIEntry, nullptr, 0 },
		{ "DamageScalar", INI::parsePercentToReal, nullptr, offsetof(RA3ArmorTemplate, m_damageScalar) },
		{ "SideDamageScalar", INI::parsePercentToReal, nullptr, offsetof(RA3ArmorTemplate, m_sideDamageScalar) },
		{ "RearDamageScalar", INI::parsePercentToReal, nullptr, offsetof(RA3ArmorTemplate, m_rearDamageScalar) },
		{ "FlankedPenalty", INI::parsePercentToReal, nullptr, offsetof(RA3ArmorTemplate, m_flankedPenalty) },
		{ "RA3ArmorDefault", RA3ArmorTemplate::parseINIRawDefault, nullptr, 0 },
		{ "RA3Armor", RA3ArmorTemplate::parseINIRawEntry, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	const char *name = ini->getNextToken();
	RA3ArmorTemplate &tmpl = TheRA3ArmorTemplateStore->createOrReplace(name);
	ini->initFromINI(&tmpl, myFieldParse);
}
