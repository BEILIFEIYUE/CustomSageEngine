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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ArmorTemplate.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, November 2001
// Desc:   ArmorTemplate descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/INI.h"
#include "Common/ThingFactory.h"
#include "GameLogic/Armor.h"
#include "GameLogic/Damage.h"
#include "Common/GlobalData.h"		// OpenCNC (rules 4, E95 11-30, the armor package)
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
ArmorStore* TheArmorStore = nullptr;					///< the ArmorTemplate store definition

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
ArmorTemplate::ArmorTemplate()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void ArmorTemplate::clear()
{
	for (int i = 0; i < DAMAGE_NUM_TYPES; i++)
	{
		m_damageCoefficient[i] = 1.0f;
	}
	m_damageScalar = 1.0f;
	m_sideScalar = 1.0f;
	m_rearScalar = 1.0f;
	m_ra3Entries.clear();
	m_ra3DefaultRaw = 1.0f;
	m_ra3DefaultPct = 1.0f;
	m_ra3Table = false;
}

//-------------------------------------------------------------------------------------------------
Real ArmorTemplate::directionalScalar(const Coord3D& victimPos, Real victimAngle, const Coord3D& attackerPos) const
{
	// where the attacker is, seen from the victim: in front (within 45 degrees of its facing),
	// behind (within 45 degrees of its back) or at its side (R5.5: Red Alert 3's sectors, per the
	// code audit; the data does not show them)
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
		return m_rearScalar;
	return m_sideScalar;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E95 11-30, the armor package; r42 result B part 2 six-3 B; claude_docs/armorpkg_1130.md) a part of it on:
	a Red Alert 3 game under rules 4 and its _OLD switch not 1 */
static Bool ra3ArmorPart( const char *old )
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Real ArmorTemplate::ra3Coefficient(DamageType t, Bool firstMatch, Bool raw) const
{
	const Int n = (Int)m_ra3Entries.size();
	for (Int k = 0; k < n; ++k)
	{
		const RA3Entry &e = m_ra3Entries[firstMatch ? k : n - 1 - k];
		if (e.type == (Int)t)
			return raw ? e.raw : e.pct;
	}
	return raw ? m_ra3DefaultRaw : m_ra3DefaultPct;
}

//-------------------------------------------------------------------------------------------------
Real ArmorTemplate::adjustDamage(DamageType t, Real damage) const
{
	if (t == DAMAGE_UNRESISTABLE)
		return damage;
	if (t == DAMAGE_SUBDUAL_UNRESISTABLE)
		return damage;

	// OpenCNC (rules 4, E95 11-30, the armor package: AR-4 / AR-2; 6FA100, E1 + E2) an imported Red Alert 3 armor's coefficient
	// as the original finds it: the first entry of the type in the compiled order (the Bonsai armor's MELEE 100%, not its later
	// 50%; GGC_RA3_ARMOR_FIRSTMATCH_OLD=1: the last, as the INI's later line overwrites), its value as the data holds it (20% is
	// 20 x 0.01f = 0.199999988; GGC_RA3_ARMOR_RAWPCT_OLD=1: the nearest float to 0.2, as read from "20%")
	Real coefficient = m_damageCoefficient[t];
	if (m_ra3Table)
	{
		const Bool firstMatch = ra3ArmorPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_FIRSTMATCH_OLD"));
		const Bool raw = ra3ArmorPart(GGC_LOGIC_ENV("GGC_RA3_ARMOR_RAWPCT_OLD"));
		if (firstMatch || raw)
			coefficient = ra3Coefficient(t, firstMatch, raw);
	}
	damage *= coefficient;
	if (m_damageScalar != 1.0f)
		damage *= m_damageScalar;

	if (damage < 0.0f)
		damage = 0.0f;

	return damage;
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void ArmorTemplate::parseArmorCoefficients( INI* ini, void *instance, void* /* store */, const void* userData )
{
	ArmorTemplate* self = (ArmorTemplate*) instance;

	const char* damageName = ini->getNextToken();
	Real pct = INI::scanPercentToReal(ini->getNextToken());

	if (stricmp(damageName, "Default") == 0)
	{
		for (Int i = 0; i < DAMAGE_NUM_TYPES; i++)
		{
			self->m_damageCoefficient[i] = pct;
		}
		return;
	}

	DamageType dt = (DamageType)INI::scanIndexList(damageName, DamageTypeFlags::getBitNames());
	self->m_damageCoefficient[dt] = pct;
}

//-------------------------------------------------------------------------------------------Static
/** OpenCNC (rules 4, E95 11-30, the armor package) "RA3Armor = <type> <value as the data holds it> <percentage>": the importer's,
	one an entry in the compiled order (repeats kept); read only under rules 4 (ra3Coefficient) */
/*static*/ void ArmorTemplate::parseRA3Armor( INI* ini, void *instance, void* /* store */, const void* /* userData */ )
{
	ArmorTemplate* self = (ArmorTemplate*) instance;
	RA3Entry e;
	e.type = INI::scanIndexList(ini->getNextToken(), DamageTypeFlags::getBitNames());
	e.raw = INI::scanReal(ini->getNextToken());
	e.pct = INI::scanPercentToReal(ini->getNextToken());
	self->m_ra3Entries.push_back(e);
	self->m_ra3Table = true;
}

//-------------------------------------------------------------------------------------------Static
/** OpenCNC (rules 4, E95 11-30, the armor package) "RA3ArmorDefault = <value as the data holds it> <percentage>" */
/*static*/ void ArmorTemplate::parseRA3ArmorDefault( INI* ini, void *instance, void* /* store */, const void* /* userData */ )
{
	ArmorTemplate* self = (ArmorTemplate*) instance;
	self->m_ra3DefaultRaw = INI::scanReal(ini->getNextToken());
	self->m_ra3DefaultPct = INI::scanPercentToReal(ini->getNextToken());
	self->m_ra3Table = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ArmorStore::ArmorStore()
{
	m_armorTemplates.clear();
}

//-------------------------------------------------------------------------------------------------
ArmorStore::~ArmorStore()
{
	m_armorTemplates.clear();
}

//-------------------------------------------------------------------------------------------------
const ArmorTemplate* ArmorStore::findArmorTemplate(NameKeyType namekey) const
{
	ArmorTemplateMap::const_iterator it = m_armorTemplates.find(namekey);
	if (it == m_armorTemplates.end())
	{
		return nullptr;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
const ArmorTemplate* ArmorStore::findArmorTemplate(const AsciiString& name) const
{
	return findArmorTemplate(TheNameKeyGenerator->nameToKey(name));
}

//-------------------------------------------------------------------------------------------------
const ArmorTemplate* ArmorStore::findArmorTemplate(const char* name) const
{
	return findArmorTemplate(TheNameKeyGenerator->nameToKey(name));
}

//-------------------------------------------------------------------------------------------------
/*static */ void ArmorStore::parseArmorDefinition(INI *ini)
{
	static const FieldParse myFieldParse[] =
	{
		{ "Armor", ArmorTemplate::parseArmorCoefficients, nullptr, 0 },
		// Red Alert 3 armor (imported RA3 objects; 100% when absent)
		{ "DamageScalar", INI::parsePercentToReal, nullptr, offsetof(ArmorTemplate, m_damageScalar) },
		{ "SideDamageScalar", INI::parsePercentToReal, nullptr, offsetof(ArmorTemplate, m_sideScalar) },
		{ "RearDamageScalar", INI::parsePercentToReal, nullptr, offsetof(ArmorTemplate, m_rearScalar) },
		// OpenCNC (rules 4, E95 11-30, the armor package) Red Alert 3's own table, read only under rules 4 (ra3Coefficient)
		{ "RA3ArmorDefault", ArmorTemplate::parseRA3ArmorDefault, nullptr, 0 },
		{ "RA3Armor", ArmorTemplate::parseRA3Armor, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};

	const char *c = ini->getNextToken();
	NameKeyType key = TheNameKeyGenerator->nameToKey(c);
	ArmorTemplate& armorTmpl = TheArmorStore->m_armorTemplates[key];
	armorTmpl.clear();
	ini->initFromINI(&armorTmpl, myFieldParse);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseArmorDefinition(INI *ini)
{
	ArmorStore::parseArmorDefinition(ini);
}

