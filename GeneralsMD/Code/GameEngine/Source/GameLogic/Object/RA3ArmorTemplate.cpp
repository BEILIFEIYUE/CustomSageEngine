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
#include "GameLogic/AIPathfind.h"

#include <cmath>
#include <cstdio>
#include <cstring>

const RA3DamageHitScope *RA3DamageHitScope::s_current = nullptr;
RA3ArmorTemplateStore *TheRA3ArmorTemplateStore = nullptr;

namespace
{

Bool ra3ArmorPart(const char *old)
{
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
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
		case DAMAGE_RA3_FORCE:        return RA3_DAMAGE_FORCE;
		case DAMAGE_CRUSH:            return RA3_DAMAGE_CRUSH;
		case DAMAGE_RA3_SLASH:        return RA3_DAMAGE_SLASH;
		case DAMAGE_RA3_PIERCE:       return RA3_DAMAGE_PIERCE;
		case DAMAGE_FLAME:            return RA3_DAMAGE_FLAME;
		case DAMAGE_HEALING:          return RA3_DAMAGE_HEALING;
		case DAMAGE_UNRESISTABLE:     return RA3_DAMAGE_UNRESISTABLE;
		case DAMAGE_WATER:            return RA3_DAMAGE_WATER;
		case DAMAGE_PENALTY:          return RA3_DAMAGE_PENALTY;
		case DAMAGE_FALLING:          return RA3_DAMAGE_FALLING;
		case DAMAGE_RA3_BLAST:        return RA3_DAMAGE_BLAST;
		case DAMAGE_RA3_REFLECTED:    return RA3_DAMAGE_REFLECTED;
		case DAMAGE_RA3_PASSENGER:    return RA3_DAMAGE_PASSENGER;
		case DAMAGE_RA3_MAGIC:        return RA3_DAMAGE_MAGIC;
		case DAMAGE_RA3_UNDEFINED:    return RA3_DAMAGE_UNDEFINED;
		case DAMAGE_RA3_LOGICAL_FIRE: return RA3_DAMAGE_LOGICAL_FIRE;
		case DAMAGE_POISON:           return RA3_DAMAGE_POISON;
		case DAMAGE_LASER:            return RA3_DAMAGE_LASER;
		case DAMAGE_RA3_PLASMA:       return RA3_DAMAGE_PLASMA;
		case DAMAGE_RA3_FIRE:         return RA3_DAMAGE_FIRE;
		case DAMAGE_RA3_ROCKET:       return RA3_DAMAGE_ROCKET;
		case DAMAGE_RA3_GUN:          return RA3_DAMAGE_GUN;
		case DAMAGE_RA3_CANNON:       return RA3_DAMAGE_CANNON;
		case DAMAGE_RA3_GRENADE:      return RA3_DAMAGE_GRENADE;
		case DAMAGE_SNIPER:           return RA3_DAMAGE_SNIPER;
		case DAMAGE_RA3_MINE:         return RA3_DAMAGE_MINE;
		case DAMAGE_RA3_TIBERIUM:     return RA3_DAMAGE_TIBERIUM;
		case DAMAGE_RA3_STORM_SHIELD: return RA3_DAMAGE_STORM_SHIELD;
		case DAMAGE_MELEE:            return RA3_DAMAGE_MELEE;
		case DAMAGE_RA3_AUTO_CANNON:  return RA3_DAMAGE_AUTO_CANNON;
		case DAMAGE_RA3_IMPACT:       return RA3_DAMAGE_IMPACT;
		case DAMAGE_RA3_EXPLOSIVE:    return RA3_DAMAGE_EXPLOSIVE;
		case DAMAGE_RA3_CONCUSSIVE:   return RA3_DAMAGE_CONCUSSIVE;
		case DAMAGE_RA3_FLAK:         return RA3_DAMAGE_FLAK;
		case DAMAGE_RA3_PRISM:        return RA3_DAMAGE_PRISM;
		case DAMAGE_RA3_TESLA:        return RA3_DAMAGE_TESLA;
		case DAMAGE_RA3_KI:           return RA3_DAMAGE_KI;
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
		: Sage::DamageTypeNames;
	m_defaultRaw = t.getFloat("Default", 1.0f);
	m_defaultPct = quantizePercent(m_defaultRaw);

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
Real RA3ArmorTemplate::coefficientForRA3Type(Int ra3DamageType, Bool firstMatch, Bool raw) const
{
	const Int n = (Int)m_entries.size();
	for (Int k = 0; k < n; ++k)
	{
		const Entry &e = m_entries[firstMatch ? k : (n - 1 - k)];
		if (e.damageType == ra3DamageType)
			return raw ? e.raw : e.pct;
	}
	return raw ? m_defaultRaw : m_defaultPct;
}

//-------------------------------------------------------------------------------------------------
Real RA3ArmorTemplate::adjustRA3Damage(Int ra3DamageType, Real damage) const
{
	if (ra3DamageType == (Int)RA3_DAMAGE_UNRESISTABLE)
		return damage;

	const Bool firstMatch = ra3ArmorPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_FIRSTMATCH_OLD"));
	const Bool raw = ra3ArmorPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_RAWPCT_OLD"));
	const Real coefficient = (ra3DamageType >= 0)
		? coefficientForRA3Type(ra3DamageType, firstMatch, raw)
		: (raw ? m_defaultRaw : m_defaultPct);

	damage *= coefficient;
	if (m_damageScalar != 1.0f)
		damage *= m_damageScalar;
	if (damage < 0.0f)
		damage = 0.0f;
	return damage;
}

//-------------------------------------------------------------------------------------------------
Real RA3ArmorTemplate::adjustDamage(DamageType engineType, Real damage) const
{
	if (engineType == DAMAGE_UNRESISTABLE || engineType == DAMAGE_SUBDUAL_UNRESISTABLE)
		return damage;
	const Int scopedNative = RA3DamageHitScope::currentRA3DamageType();
	const Int ra3Type = (scopedNative >= 0) ? scopedNative : mapEngineDamageToRA3(engineType);
	return adjustRA3Damage(ra3Type, damage);
}

//-------------------------------------------------------------------------------------------------
Real RA3ArmorTemplate::directionalScalar(const Coord3D &victimPos, Real victimAngle, const Coord3D &attackerPos) const
{
	const Real dx = attackerPos.x - victimPos.x;
	const Real dy = attackerPos.y - victimPos.y;
	const Real len = sqrtf(dx * dx + dy * dy);
	if (len < 0.001f)
		return 1.0f;
	const Real COS_45 = 0.70710678f;
	const Real c = (dx * Cos(victimAngle) + dy * Sin(victimAngle)) / len;
	if (c >= COS_45)
		return 1.0f;
	if (c <= -COS_45)
		return m_rearDamageScalar;
	return m_sideDamageScalar;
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
	tbl.finder.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateStore::addTemplateArmorSet(NameKeyType templateKey, const RA3ArmorTemplateSet &set)
{
	TemplateArmorTable &tbl = m_objectArmorSets[templateKey];
	tbl.sets.push_back(set);
	tbl.finder.clear();
}

//-------------------------------------------------------------------------------------------------
const RA3ArmorTemplateSet *RA3ArmorTemplateStore::findArmorTemplateSet(const ThingTemplate *tmpl, const RA3ArmorSetFlags &flags) const
{
	if (!tmpl || !TheNameKeyGenerator)
		return &m_emptyArmorSet;
	const NameKeyType key = TheNameKeyGenerator->nameToKey(tmpl->getName());
	std::map<NameKeyType, TemplateArmorTable>::const_iterator it = m_objectArmorSets.find(key);
	if (it == m_objectArmorSets.end() || it->second.sets.empty())
		return &m_emptyArmorSet;
	const RA3ArmorTemplateSet *found = it->second.finder.findBestInfo(it->second.sets, flags);
	return found ? found : &m_emptyArmorSet;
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
