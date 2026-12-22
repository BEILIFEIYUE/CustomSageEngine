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
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"

#define DEFINE_DEATH_NAMES

#include "GameLogic/WeaponEffect.h"

#include "Common/INI.h"
#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3CircularDamageUpdate.h"
#include "GameLogic/Module/RA3LaserStateModule.h"
#include "GameLogic/Module/RA3LinearDamageUpdate.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3WeaponScatterEffectUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"	// (rules 4, E258 12-14, under SHOCK_ARC) RA3BezierProjectileUpdate::ra3FlightAxis
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3AIData.h"	// (E132 12-01, NBM-5 / NUG-7) the incoming and taken damage the computer's powers read
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Object.h"
#include "GameLogic/AIPathfind.h"	// (base package 2a M-09) Pathfinder::ra3Rules4Game
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/Weapon.h"
#include "Common/SageAssetManager.h"	// OpenCNC (rules 4, E145 12-04, K-3) a victim's ShockwaveResistance, from its GameObject
#include "Common/SageTokenized.h"

#include <cmath>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <functional>	// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: forEachVictim's recording)
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

//-------------------------------------------------------------------------------------------------
WeaponObjectFilter::WeaponObjectFilter() : m_set(FALSE), m_rule(RULE_ALL), m_relationships(0)
{
}

//-------------------------------------------------------------------------------------------------
void WeaponObjectFilter::parse(INI *ini)
{
	(void)ini;
	std::string text;
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (!text.empty())
			text += ' ';
		text += token;
	}
	parseString(text.c_str());
}

void WeaponObjectFilter::parseString(const char *text)
{
	m_set = TRUE;
	if (!text)
		return;
	std::string copy(text);
	size_t pos = 0;
	while (pos < copy.size())
	{
		while (pos < copy.size() && (copy[pos] == ' ' || copy[pos] == '\t'))
			++pos;
		if (pos >= copy.size())
			break;
		size_t end = pos;
		while (end < copy.size() && copy[end] != ' ' && copy[end] != '\t')
			++end;
		copy[end] = '\0';
		const char *token = copy.c_str() + pos;
		pos = end + 1;
		if (stricmp(token, "ALL") == 0)
			m_rule = RULE_ALL;
		else if (stricmp(token, "ANY") == 0)
			m_rule = RULE_ANY;
		else if (stricmp(token, "NONE") == 0)
			m_rule = RULE_NONE;
		else if (stricmp(token, "UNPARSED") == 0)
			m_rule = RULE_UNPARSED;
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
				else if (RA3WeaponStatuses::statusIndex(name + 7) >= 0)
					(minus ? m_ra3StatusExclude : m_ra3Status).push_back(AsciiString(name + 7));
			}
			else if (strnicmp(name, "THING:", 6) == 0)
				(minus ? m_excludeThings : m_includeThings).push_back(AsciiString(name + 6));
			else if (strnicmp(name, "THINGHASH:", 10) == 0)
				(minus ? m_excludeThingHashes : m_includeThingHashes).push_back((UnsignedInt)strtoul(name + 10, nullptr, 0));
			else if (strnicmp(name, "CONDITION:", 10) == 0)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(name + 10);
				if (bit >= 0)
					(minus ? m_conditionsExclude : m_conditions).push_back(bit);
			}
			else
			{
				const Int bit = KindOfMaskType::getSingleBitFromName(name);
				if (bit >= 0)
					(minus ? m_exclude : m_include).set(bit);
				// (base package 2a M-09) every KindOf by Red Alert 3's bit too, the ones the engine has not got as well
				const Int ra3 = ThingTemplate::ra3KindOfBit(name);
				if (ra3 >= 0)
					(minus ? m_ra3Exclude : m_ra3Include).push_back(ra3);
				else
					m_ra3KindsKnown = FALSE;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::relationshipAllows(const Object *victim, const Object *source) const
{
	if (!m_relationships || !source)
		return TRUE;
	const Relationship r = source->getRelationship(victim);
	UnsignedInt bits = r == ALLIES ? 1u : r == ENEMIES ? 2u : 4u;
	if (source->getControllingPlayer() && source->getControllingPlayer() == victim->getControllingPlayer())
		bits |= 8u;
	return (m_relationships & bits) != 0;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::relationshipAllowsPlayer(const Object *victim, const Player *sourcePlayer) const
{
	if (!m_relationships || !sourcePlayer)
		return TRUE;
	const Team *vt = victim ? victim->getTeam() : nullptr;
	const Relationship r = vt ? sourcePlayer->getRelationship(vt) : NEUTRAL;
	UnsignedInt bits = r == ALLIES ? 1u : r == ENEMIES ? 2u : 4u;
	if (victim && sourcePlayer == victim->getControllingPlayer())
		bits |= 8u;
	return (m_relationships & bits) != 0;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::conditionsAllow(const Object *victim) const
{
	if (m_conditions.empty() && m_conditionsExclude.empty())
		return TRUE;
	// (without a drawable it shows none)
	const Drawable *d = victim->getDrawable();
	if (!d)
		return m_conditions.empty();
	const ModelConditionFlags &flags = d->getModelConditionFlags();
	for (Int bit : m_conditions)
		if (!flags.test(bit))
			return FALSE;
	for (Int bit : m_conditionsExclude)
		if (flags.test(bit))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (4)) whether +THING names the victim's thing, or one it is equivalent to (the original: 0x7E43F0) */
//-------------------------------------------------------------------------------------------------
static Bool sameFilterThingName(const AsciiString &filterThing, const AsciiString &victimName)
{
	if (filterThing.compareNoCase(victimName) == 0)
		return TRUE;
	if (!Sage::isDualRauMode())
		return FALSE;
	const std::string a = Sage::dataObjectName(filterThing.str());
	const std::string b = Sage::dataObjectName(victimName.str());
	return _stricmp(a.c_str(), b.c_str()) == 0;
}

static Bool matchesFilterThingHash(const std::vector<UnsignedInt> &hashes, const AsciiString &victimName)
{
	if (hashes.empty())
		return FALSE;
	const std::string raw = Sage::dataObjectName(victimName.str());
	const UnsignedInt h = Sage::instanceHash(raw.c_str());
	for (UnsignedInt x : hashes)
		if (x == h)
			return TRUE;
	return FALSE;
}

Bool WeaponObjectFilter::includesThingTemplate(const ThingTemplate *tmpl) const
{
	if (!tmpl || (m_includeThings.empty() && m_includeThingHashes.empty()))
		return FALSE;
	const AsciiString &name = tmpl->getName();
	if (matchesFilterThingHash(m_includeThingHashes, name))
		return TRUE;
	for (const AsciiString &t : m_includeThings)
		if (sameFilterThingName(t, name))
			return TRUE;
	if (!m_includeTemplatesResolved && TheThingFactory)
	{
		m_includeTemplatesResolved = TRUE;
		for (const AsciiString &t : m_includeThings)
			if (const ThingTemplate *tt = TheThingFactory->findTemplate(t, FALSE))
				m_includeTemplates.push_back(tt);
	}
	for (const ThingTemplate *tt : m_includeTemplates)
		if (tmpl->isEquivalentTo(tt))
			return TRUE;
	return FALSE;
}

Bool WeaponObjectFilter::includesThing(const Object *victim) const
{
	return victim ? includesThingTemplate(victim->getTemplate()) : FALSE;
}

static Bool ra3KindOfNew();

Bool WeaponObjectFilter::matchesTemplate(const ThingTemplate *vt, const Player *victimPlayer, const Object *source) const
{
	if (!m_set)
		return TRUE;
	if (!vt)
		return FALSE;
	if (m_relationships)
	{
		if (!source || !source->getControllingPlayer() || !victimPlayer)
			return FALSE;
		const Relationship r = source->getControllingPlayer()->getRelationship(victimPlayer->getDefaultTeam());
		UnsignedInt bits = r == ALLIES ? 1u : r == ENEMIES ? 2u : 4u;
		if (source->getControllingPlayer() == victimPlayer)
			bits |= 8u;
		if ((m_relationships & bits) == 0)
			return FALSE;
	}
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD")[0] == '1';
	const AsciiString &name = vt->getName();
	if (old2)
	{
		for (const AsciiString &t : m_includeThings)
			if (sameFilterThingName(t, name))
				return TRUE;
	}
	else if (includesThingTemplate(vt))
	{
		return TRUE;
	}
	for (const AsciiString &t : m_excludeThings)
		if (sameFilterThingName(t, name))
			return FALSE;
	if (matchesFilterThingHash(m_excludeThingHashes, name))
		return FALSE;
	const Bool ra3Kinds = m_ra3KindsKnown && vt->hasRA3KindOf() && (m_ra3KindsAlways || ra3KindOfNew());
	if (ra3Kinds)
		return ra3KindsPass(vt, old2);
	if (m_exclude.any() && vt->isAnyKindOf(m_exclude))
		return FALSE;
	switch (m_rule)
	{
		case RULE_ALL:
			return TRUE;
		case RULE_UNPARSED:
			return FALSE;
		case RULE_NONE:
			if (!old2)
				return m_include.any() && vt->isKindOfMulti(m_include, KINDOFMASK_NONE);
			// fall through
		case RULE_ANY:
		default:
			return m_include.any() && vt->isAnyKindOf(m_include);
	}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, base package 2a M-09) steps 4 and 5 by Red Alert 3's KindOfs (GGC_RA3_KINDOF_OLD=1: not, as before) */
//-------------------------------------------------------------------------------------------------
static Bool ra3KindOfNew()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_KINDOF_OLD") && GGC_LOGIC_ENV("GGC_RA3_KINDOF_OLD")[0] == '1';
	return !old && Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, base package 2a M-09; R11.2 (4), E2: 4E39C0's steps 4 and 5) by the object's Red Alert 3 KindOfs: an excluded one
	* rejects; ALL goes on, UNPARSED rejects, ANY needs one of the included ones, NONE all of them (GGC_RA3_FILTER2_OLD=1: one of
	* them, as matchesRA3's); none included: rejects */
//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::ra3KindsPass(const ThingTemplate *vt, Bool old2) const
{
	for (Int bit : m_ra3Exclude)
		if (vt->hasRA3KindOfBit(bit))
			return FALSE;
	if (m_rule == RULE_ALL)
		return TRUE;
	if (m_rule == RULE_UNPARSED || m_ra3Include.empty())
		return FALSE;
	const Bool every = m_rule == RULE_NONE && !old2;
	for (Int bit : m_ra3Include)
		if (vt->hasRA3KindOfBit(bit) != every)
			return !every;
	return every;
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (1)) The original's seven steps (WeaponEffect.h); (R11.2 (4)) as the original's code has them */
//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::matchesRA3(const Object *victim, const Object *source, Bool ignoreRelationship) const
{
	// (R11.2 (4)) GGC_RA3_FILTER2_OLD=1: as R11.2 (1)
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD")[0] == '1';
	// 1 the relationships (0x78CDE0: bypassed when forced and m_relationships != 0)
	if (!ignoreRelationship && !relationshipAllows(victim, source))
		return FALSE;
	// 2 +THING accepts (the original: the thing test is passed, the statuses still count), 3 -THING rejects
	const AsciiString &name = victim->getTemplate()->getName();
	Bool named = FALSE;
	if (old2)
	{
		for (const AsciiString &t : m_includeThings)
			if (sameFilterThingName(t, name))
				return TRUE;
	}
	else
		named = includesThing(victim);
	if (!named)
	{
		for (const AsciiString &t : m_excludeThings)
			if (sameFilterThingName(t, name))
				return FALSE;
		if (matchesFilterThingHash(m_excludeThingHashes, name))
			return FALSE;
		// (rules 4, base package 2a M-09; R11.2 (4), E2: 4E39C0) steps 4 and 5 by the object's every Red Alert 3 KindOf (RA3KindOf)
		// and every KindOf the filter names (ra3KindsPass); GGC_RA3_KINDOF_OLD=1 (the victory filters: always), an object without
		// RA3KindOf, or a name the game's table has not got: by the engine's, below (as before)
		const ThingTemplate *vt = victim->getTemplate();
		const Bool ra3Kinds = m_ra3KindsKnown && vt->hasRA3KindOf() && (m_ra3KindsAlways || ra3KindOfNew());
		if (ra3Kinds && !ra3KindsPass(vt, old2))
			return FALSE;
		// 4 an excluded KindOf rejects
		if (!ra3Kinds && m_exclude.any() && victim->isAnyKindOf(m_exclude))
			return FALSE;
		// 5 the included KindOfs by the rule
		switch (ra3Kinds ? RULE_ALL : m_rule)	// (base package 2a M-09: by Red Alert 3's KindOfs above)
		{
			case RULE_ALL:
				break;
			case RULE_UNPARSED:
				return FALSE;
			case RULE_NONE:
				// (R11.2 (4)) all of them (the original: 0x4DC740); GGC_RA3_FILTER2_OLD=1: one of them, as ANY
				if (!old2)
				{
					if (!m_include.any() || !victim->isKindOfMulti(m_include, KINDOFMASK_NONE))
						return FALSE;
					break;
				}
				// fall through
			case RULE_ANY:
			default:
				if (!m_include.any() || !victim->isAnyKindOf(m_include))
					return FALSE;
				// (R11.1) Rule NONE with included KindOfs: kept as "one of them" until the original's code shows its rule
				if (m_rule == RULE_NONE && RA3Game::gapLogging())
					RA3Game::gapNote("rule", "ObjectFilter Rule=NONE with Include taken as any of them", victim->getTemplate()->getName().str());
				break;
		}
	}
	// 6 +STATUS: one of them (the engine's or Red Alert 3's)
	if (m_status.any() || !m_ra3Status.empty())
	{
		Bool any = m_status.any() && victim->getStatusBits().testForAny(m_status);
		for (size_t i = 0; !any && i < m_ra3Status.size(); ++i)
			any = RA3WeaponStatuses::isOn(victim, m_ra3Status[i].str());
		if (!any)
			return FALSE;
	}
	// 7 -STATUS: any rejects
	if (m_statusExclude.any() && victim->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	for (const AsciiString &st : m_ra3StatusExclude)
		if (RA3WeaponStatuses::isOn(victim, st.str()))
			return FALSE;
	return conditionsAllow(victim);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::matches(const Object *victim, const Object *source, Bool ignoreRelationship) const
{
	if (!m_set)
		return TRUE;
	if (!victim)
		return FALSE;
	// (R11.2 (1)) Red Alert 3 and Uprising: the original's seven steps; GGC_RA3_FILTER_OLD=1: as before
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD")[0] == '1';
	if (!old && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
		return matchesRA3(victim, source, ignoreRelationship);
	const AsciiString &name = victim->getTemplate()->getName();
	for (const AsciiString &t : m_excludeThings)
		if (sameFilterThingName(t, name))
			return FALSE;
	// (R5.8) the relationships first: +THING takes those things among them (a base defense's RepairAllies
	// EngineerContain: the allies' engineers, not the enemy's)
	if (!ignoreRelationship && !relationshipAllows(victim, source))
		return FALSE;
	for (const AsciiString &t : m_includeThings)
		if (sameFilterThingName(t, name))
			return TRUE;
	if (m_status.any() && !victim->getStatusBits().testForAll(m_status))
		return FALSE;
	if (m_statusExclude.any() && victim->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	for (const AsciiString &st : m_ra3Status)
		if (!RA3WeaponStatuses::isOn(victim, st.str()))
			return FALSE;
	for (const AsciiString &st : m_ra3StatusExclude)
		if (RA3WeaponStatuses::isOn(victim, st.str()))
			return FALSE;
	if (!conditionsAllow(victim))
		return FALSE;
	if (m_exclude.any() && victim->isAnyKindOf(m_exclude))
		return FALSE;
	if (m_include.any())
		return victim->isAnyKindOf(m_include);
	return m_rule != RULE_NONE && m_rule != RULE_UNPARSED;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::matchesRA3Player(const Object *victim, const Player *sourcePlayer) const
{
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD")[0] == '1';
	if (!relationshipAllowsPlayer(victim, sourcePlayer))
		return FALSE;
	const AsciiString &name = victim->getTemplate()->getName();
	Bool named = FALSE;
	if (old2)
	{
		for (const AsciiString &t : m_includeThings)
			if (sameFilterThingName(t, name))
				return TRUE;
	}
	else
		named = includesThing(victim);
	if (!named)
	{
		for (const AsciiString &t : m_excludeThings)
			if (sameFilterThingName(t, name))
				return FALSE;
		if (matchesFilterThingHash(m_excludeThingHashes, name))
			return FALSE;
		const ThingTemplate *vt = victim->getTemplate();
		const Bool ra3Kinds = m_ra3KindsKnown && vt->hasRA3KindOf() && (m_ra3KindsAlways || ra3KindOfNew());
		if (ra3Kinds && !ra3KindsPass(vt, old2))
			return FALSE;
		if (!ra3Kinds && m_exclude.any() && victim->isAnyKindOf(m_exclude))
			return FALSE;
		switch (ra3Kinds ? RULE_ALL : m_rule)
		{
			case RULE_ALL:
				break;
			case RULE_UNPARSED:
				return FALSE;
			case RULE_NONE:
				if (!old2)
				{
					if (!m_include.any() || !victim->isKindOfMulti(m_include, KINDOFMASK_NONE))
						return FALSE;
					break;
				}
				// fall through
			case RULE_ANY:
			default:
				if (!m_include.any() || !victim->isAnyKindOf(m_include))
					return FALSE;
				break;
		}
	}
	if (m_status.any() || !m_ra3Status.empty())
	{
		Bool any = m_status.any() && victim->getStatusBits().testForAny(m_status);
		for (size_t i = 0; !any && i < m_ra3Status.size(); ++i)
			any = RA3WeaponStatuses::isOn(victim, m_ra3Status[i].str());
		if (!any)
			return FALSE;
	}
	if (m_statusExclude.any() && victim->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	for (const AsciiString &st : m_ra3StatusExclude)
		if (RA3WeaponStatuses::isOn(victim, st.str()))
			return FALSE;
	return conditionsAllow(victim);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponObjectFilter::matchesForPlayer(const Object *victim, const Player *sourcePlayer) const
{
	if (!m_set)
		return TRUE;
	if (!victim)
		return FALSE;
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD")[0] == '1';
	if (!old && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
		return matchesRA3Player(victim, sourcePlayer);
	const AsciiString &name = victim->getTemplate()->getName();
	for (const AsciiString &t : m_excludeThings)
		if (sameFilterThingName(t, name))
			return FALSE;
	if (!relationshipAllowsPlayer(victim, sourcePlayer))
		return FALSE;
	for (const AsciiString &t : m_includeThings)
		if (sameFilterThingName(t, name))
			return TRUE;
	if (m_status.any() && !victim->getStatusBits().testForAll(m_status))
		return FALSE;
	if (m_statusExclude.any() && victim->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	for (const AsciiString &st : m_ra3Status)
		if (!RA3WeaponStatuses::isOn(victim, st.str()))
			return FALSE;
	for (const AsciiString &st : m_ra3StatusExclude)
		if (RA3WeaponStatuses::isOn(victim, st.str()))
			return FALSE;
	if (!conditionsAllow(victim))
		return FALSE;
	if (m_exclude.any() && victim->isAnyKindOf(m_exclude))
		return FALSE;
	if (m_include.any())
		return victim->isAnyKindOf(m_include);
	return m_rule != RULE_NONE && m_rule != RULE_UNPARSED;
}

//-------------------------------------------------------------------------------------------------
WeaponEffect::Say WeaponEffect::byFilter(const WeaponObjectFilter &filter, const Object *victim, const Object *source)
{
	return filter.isSet() && !filter.matches(victim, source) ? SAY_REFUSES : SAY_ACCEPTS;
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (3)) Red Alert 3 (and Uprising): a weapon cannot target what all of its effects that have a say refuse (the
	dogs' bite at a vehicle or a building, Tanya's pistols at a building, the sniper's rifle at a vehicle); an effect that
	acts on it, or has no filter, is enough. GGC_RA3_REACH_OLD=1, and the other games: never refused (as before).
	(R11.2 (4)) a weapon with the importer's RA3Nuggets: refused when none of its nuggets is legal against it and counts
	as an attack (WeaponNuggetCheck, the original's rule); GGC_RA3_LEGAL_OLD=1: by its effects, as R11.2 (3) */
Bool WeaponTemplate::ra3EffectsRefuse(const Object *victim, const Object *source, Int depth, Bool isForced) const
{
	const Bool legalOld = GGC_LOGIC_ENV("GGC_RA3_LEGAL_OLD") && GGC_LOGIC_ENV("GGC_RA3_LEGAL_OLD")[0] == '1';
	// (R11.2 (5)) and before the nuggets, whom the weapon affects (its RadiusDamageAffects, the original's 0x713950): not
	// itself without SELF; an enemy only with ENEMIES; one like the shooter among its allies not with NOT_SIMILAR; one in
	// the air not with NOT_AIRBORNE (the Spectrum tower's link at an enemy). GGC_RA3_AFFECTS_OLD=1: not looked at
	const Bool affectsOld = GGC_LOGIC_ENV("GGC_RA3_AFFECTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_AFFECTS_OLD")[0] == '1';
	const Bool hoverClickGate = WeaponSet::ra3ForceAttackHoverClickOn() && !(source != nullptr && source->isKindOf(KINDOF_PROJECTILE));
	const Bool forced = hoverClickGate ? (WeaponSet::ra3ForceAttackFriendOn() && isForced)
	                                   : WeaponSet::ra3IsSourceForceAttacking(source, isForced);
	if (m_ra3NuggetsGiven && !legalOld && victim && depth <= 8 && !WeaponSet::ra3ReachOld() &&
	    TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
	{
		if (!affectsOld && depth == 0 && source)
		{
			const Int affects = getAffectsMask();
			if (source == victim && !(affects & WEAPON_AFFECTS_SELF))
				return TRUE;
			const Relationship r = source->getRelationship(victim);
			// OpenCNC (rules 4, Allies Playtest #4, GGC_RA3_FORCE_ATTACK_FRIEND_OLD: 0x713950 -> 0x6F9410 Mask_byCompare, E2)
			// when forced (lv1 & 1), Mask_byCompare returns true immediately, bypassing ALLIES / ENEMIES / NEUTRALS bits while
			// preserving SELF, NOT_SIMILAR, and NOT_AIRBORNE checks.
			if (!forced && r == ENEMIES && !(affects & WEAPON_AFFECTS_ENEMIES))
				return TRUE;
			// OpenCNC (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-16, 713950 -> 6F9410, E2) an ally (other than self, handled
			// above) needs ALLIES in RadiusDamageAffects, so normal enemy-only weapons never get an attack cursor on friendlies
			if (!forced && source != victim && r == ALLIES && !(affects & WEAPON_AFFECTS_ALLIES) && WeaponSet::ra3FriendWeaponTargetOn())
				return TRUE;
			if (r == ALLIES && (affects & WEAPON_DOESNT_AFFECT_SIMILAR) && source->getTemplate()->isEquivalentTo(victim->getTemplate()))
				return TRUE;
			if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->isAirborneTarget())
				return TRUE;
		}
		return !ra3NuggetsAllow(victim, source, depth, forced);
	}
	if (!victim || m_effects.empty() || depth > 8 || WeaponSet::ra3ReachOld())
		return FALSE;
	if (!TheGlobalData->m_ra3Only || !Sage::isRedAlert3Family())
		return FALSE;
	Bool refused = FALSE;
	for (const WeaponEffect *e : m_effects)
	{
		if (e->ra3Inactive())	// OpenCNC (rules 4, E204 12-08, 8f-1) another way's effect (RA3Switch)
			continue;
		const WeaponEffect::Say say = e->sayAbout(victim, source, depth);
		if (say == WeaponEffect::SAY_ACCEPTS)
			return FALSE;
		if (say == WeaponEffect::SAY_REFUSES)
			refused = TRUE;
	}
	return refused;
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (4)) whether one of its nuggets is legal against `victim` and counts as an attack (none: it can) */
//-------------------------------------------------------------------------------------------------
Bool WeaponTemplate::ra3NuggetsAllow(const Object *victim, const Object *source, Int depth, Bool isForced) const
{
	if (m_ra3Nuggets.empty())
		return TRUE;
	for (const WeaponNuggetCheck *n : m_ra3Nuggets)
		if (n->legalAttack(victim, source, depth, isForced))
			return TRUE;
	return FALSE;
}

// (R11.2 (8)) the projectile going off
const RA3ProjectileEnd *RA3ProjectileEnd::s_current = nullptr;
const WeaponTemplate *RA3DamageWeaponScope::s_current = nullptr;

// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM): see the header
Bool RA3ProjectileEnd::ra3BridgePartDirect( const Object *victim )
{
	if (victim == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_PART_VICTIM_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	return victim->isKindOf(KINDOF_BRIDGE) || victim->isKindOf(KINDOF_BRIDGE_SEGMENT) || victim->isKindOf(KINDOF_BRIDGE_ENDCAP)
		|| victim->isKindOf(KINDOF_BRIDGE_GATEHOUSE);
}

// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: SHOCK_TARGET_GATE): see the header
ObjectID RA3StraightShot::s_target = INVALID_ID;
Bool RA3StraightShot::gateOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_TARGET_GATE_OLD");
	return !(old != nullptr && old[0] == '1');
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

std::vector<WeaponNuggetCheck *> &allNuggetChecks()
{
	static std::vector<WeaponNuggetCheck *> s_all;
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

// --- where a shot lands: who it reaches ------------------------------------------------------------
/// damage done by a projectile counts as done by its launcher (as for the engine's weapons)
ObjectID creditOf(Object *source, ObjectID sourceID)
{
	if (source && source->isKindOf(KINDOF_PROJECTILE))
	{
		for (BehaviorModule **u = source->getBehaviorModules(); *u; ++u)
		{
			ProjectileUpdateInterface *pui = (*u)->getProjectileUpdateInterface();
			if (pui)
				return pui->projectileGetLauncherID();
		}
	}
	return sourceID;
}

/// whether the victim is within `arc` degrees about the shooter's facing (Red Alert 3's DamageArc, ShockWaveArc, EffectArc)
Bool inArc(const Object *source, const Object *victim, Real arc, Bool inverted)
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
Bool weaponAffects(const WeaponHit &hit, const Object *source, const Object *victim, const Object *primaryVictim)
{
	if (!source || victim == primaryVictim)
		return TRUE;
	const Int affects = hit.weapon->getAffectsMask();
	const Bool sameProducerSelf = WeaponSet::ra3ForceAttackFriendOn()
		? (source->isKindOf(KINDOF_PROJECTILE) && source->getProducerID() == victim->getID())
		: (source->getProducerID() == victim->getID());
	if (victim == source || sameProducerSelf)
		return (affects & WEAPON_AFFECTS_SELF) != 0;
	if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->getID() != hit.victimID && victim->isAirborneTarget())
		return FALSE;
	const Relationship r = victim->getRelationship(source);
	if (r == ALLIES && (affects & WEAPON_DOESNT_AFFECT_SIMILAR) && source->getTemplate()->isEquivalentTo(victim->getTemplate()))
		return FALSE;
	if (hit.forced)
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

static Real ra3ShapeDistSqr( const Object *victim, const Coord3D *pos, Real distSqr )
{
	const GeometryInfo &g = victim->getGeometryInfo();
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
	// (rules 4, round 25 D section 8 (b) step 1, with the contact points) a victim that takes contact points (a STRUCTURE,
	// IMMOBILE, or one with points: ra3PickContactPoint) is also measured to its shapes themselves (a box's or a
	// cylinder's nearest point, a sphere's surface) and the nearer of that and the spheres about their middles counts: a
	// shot that ends 1 inside its roof is within its own blast (antimask: the bombing run's 5 on the power plant's
	// cylinder top was 5.1 out); elsewhere the spheres as before (mirv's barracks). STAND-IN: the original's measure for
	// such victims is not exported (r27 ask). GGC_RA3_CONTACT_POINT_OLD=1: the spheres only, as before
	const Bool contactOld = GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD") && GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD")[0] == '1';
	if ( !contactOld && ( victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE ) ||
		!victim->getTemplate()->getRA3ContactPoints().empty() ) )
	{
		Real best = -1.0f;
		if ( shapes != nullptr && !shapes->empty() )
		{
			for ( size_t i = 0; i < shapes->size(); ++i )
			{
				const GeometryInfo::RA3Shape &s = (*shapes)[i];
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
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
	Real best = -1.0f;
	GeometryInfo geom = g;
	for ( size_t i = 0; i < shapes->size(); ++i )
	{
		Coord3D at;
		g.getRA3Shape( i, *victim->getPosition(), victim->getOrientation(), geom, at );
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
static Bool ra3DamageRules4()
{
	if (!TheGlobalData->m_ra3Only || !Sage::isRedAlert3Family())
		return FALSE;
	return OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
}
static Bool ra3TaperNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TAPER_OLD");
	return !(v != nullptr && v[0] == '1');
}
static Bool ra3RadiusTestNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RADIUS_TEST_OLD");
	return !(v != nullptr && v[0] == '1');
}
static Bool ra3DamageArcNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DAMAGEARC_OLD");
	return !(v != nullptr && v[0] == '1');
}
/// (e13_dmgc) LineDamage as the original's (726090); (e17_dmgdef) by default, GGC_RA3_LINEDMG_OLD=1 as before
static Bool ra3LineDamageNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LINEDMG_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// what the Damage effect hands forEachVictim of the original's ways (rules 4)
struct RA3DamageWays
{
	Bool radiusNew = FALSE;   ///< GGC_RA3_RADIUS_TEST_OLD=0: ra3BlastVictims
	Bool arcNew = FALSE;      ///< GGC_RA3_DAMAGEARC_OLD=0: ra3DamageInArc
	Real radius = 0.0f;       ///< the blast's radius (ra3BlastRadius)
	Real minRadius = 0.0f;
	Int testType = 4;         ///< PartitionFilterTestType (4: EXTENTS_3D)
	const WeaponObjectFilter *invalidStatus = nullptr;	///< InvalidTargetStatus ("ALL -STATUS:...")
	Real maxHeight = -1.0f;              ///< (e13_dmgc) DamageMaxHeight (-1: none)
	Real maxHeightAboveTerrain = -1.0f;  ///< (e13_dmgc) DamageMaxHeightAboveTerrain (-1: none)
};

/// (e13_dmgc; IDA round 29 C 29.3.1 7146E0, round 30 C 7BE800, round 31 C 726090, E1) DamageMaxHeight / AboveTerrain: when
/// not -1, the victim at most that far above the request's source (req[1]: the shooter firing straight, the projectile
/// for a warhead) / at most that high above the ground
static Bool ra3HeightsAllow(Real maxHeight, Real maxAboveTerrain, const Object *source, const Object *victim)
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
/// data: no effect, round 31 C p2 2)
static Real ra3BlastRadius(const WeaponHit &hit, Real radius)
{
	const Object *owner = TheGameLogic->findObjectByID(hit.sourceID);
	const RA3AttributeModifierPool *pool = owner ? RA3AttributeModifierPool::of(owner) : nullptr;
	if (pool == nullptr)
		return radius;
	Real r = radius * pool->multiplier(RA3AttributeModifierPool::AREA_OF_EFFECT);
	if (hit.weapon && hit.weapon->getDamageDealtAtSelfPosition())
		r *= pool->multiplier(RA3AttributeModifierPool::RANGE);
	return r;
}

/// (IDA round 30 C 30.4.1, E1 nu30 96-183, E2 dm29.asm 75B4F4-75B57A and nu30.asm 6F9FC0-6FA08A) 75B330's damage for one
/// victim: Damage when DamageTaperOff is -1 (BE6778; only -1, not any below 0) or the hit is direct (7BE800's target:
/// its point is 0); else 6F9FC0: d = the victim's centre's 2-D distance from the point less its bounding circle (the
/// geometry's +16, 987FE0's formula = getBoundingCircleRadius), at least 0, held to [MinRadius, R]; then Damage - (Damage
/// - DamageTaperOff) x (d - MinRadius) / (R - MinRadius), Damage when R - MinRadius < 1e-4 (C1C6F8). R: ra3BlastRadius
static Real ra3TaperedDamage(Real damage, Real taperOff, Real minRadius, Real r, const Object *victim, const Coord3D *at, Bool direct)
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
/// source and the point on one spot (a weapon with DamageDealtAtSelfPosition): the original's next way (req[11] less the
/// source) is not mapped (STAND-IN), its last one, the source's facing, is taken. No source: in
static Bool ra3DamageInArc(const Object *source, const Coord3D *at, const Object *victim, Real arc, Bool inverted)
{
	if (arc >= 0.99f * 360.0f)
		return TRUE;
	const Coord3D *v = victim->getPosition();
	const Real vx = v->x - at->x, vy = v->y - at->y;
	if (vx * vx + vy * vy <= 1e-4f)
		return TRUE;
	if (source == nullptr)
		return TRUE;
	Real rx = at->x - source->getPosition()->x, ry = at->y - source->getPosition()->y;
	if (fabs(rx) <= 1.19e-7f && fabs(ry) <= 1.19e-7f)
	{
		const Coord3D *dir = source->getUnitDirectionVector2D();
		rx = dir->x;
		ry = dir->y;
	}
	const Real dot = rx * vx + ry * vy;
	const Real lengths = (Real)sqrt((rx * rx + ry * ry) * (vx * vx + vy * vy));
	const Bool inside = dot >= lengths * DETMATH_cosf(arc * PI / 180.0f);
	return inside != inverted;
}

/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: NUGGET_TESTTYPE; NUG-15) the PartitionFilterTestType the next forEachVictim
/// measures by (ra3BlastReaches; -1: its own ways, as before): AttributeModifier's / FireOnObjects' RA3TestType while the switch is in force;
/// taken by the first forEachVictim after and cleared then (what runs inside for its victims does not see it)
static Int s_ra3VictimTestType = -1;
struct RA3VictimTestScope
{
	explicit RA3VictimTestScope(Int testType) { s_ra3VictimTestType = testType >= 0 && WeaponEffect::ra3NuggetTestTypeOn() ? testType : -1; }
	~RA3VictimTestScope() { s_ra3VictimTestType = -1; }
};

/// OpenCNC (rules 4, E244 12-13, the third cycle's group 2 no. 19 SHOCK_CENTRE: t50e K = R50T-1 / R50T-2, E3; 7BEF50's one centre, E1) the
/// place the next forEachVictim searches about instead of where it hit (ShockEffect::apply: its shooter's), each victim's centre within the
/// radius in 3-D (ra3BlastReaches' CENTER_3D); taken by the first forEachVictim after and cleared then (what runs inside for its victims
/// does not see it); used only when it is not where it hit and the weapon is not centred on its shooter (atSelf)
static Bool s_ra3VictimCentreSet = FALSE;
static Coord3D s_ra3VictimCentreAt;
struct RA3VictimCentreScope
{
	explicit RA3VictimCentreScope(const Coord3D *at) { s_ra3VictimCentreSet = at != nullptr; if (at != nullptr) s_ra3VictimCentreAt = *at; }
	~RA3VictimCentreScope() { s_ra3VictimCentreSet = FALSE; }
};

/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SHOCK_QUERY: R51-68 = R51C-68-3, 7BEEF0 puts the target's place at the record's +8,
/// 7BEF50 queries about it by kind 3, E2; R51-44 = R51D-9: kind 3 = 994770, the 3-D distance less the candidate's bounding sphere, E2) the
/// next forEachVictim about where it hit by the SPHERE test (ra3BlastReaches 3), whatever NUGGET_TESTTYPE's way; taken once as
/// RA3VictimTestScope's
struct RA3VictimQueryScope
{
	explicit RA3VictimQueryScope(Bool on) : m_on(on) { if (on) s_ra3VictimTestType = 3; }
	~RA3VictimQueryScope() { if (m_on) s_ra3VictimTestType = -1; }
	const Bool m_on;
};

/// (IDA round 29 C 29.3.1, E1 dm29.c 297-550, the distance table CB85E0 = bridge20.c 21685-21823) 9970F0's five ways, by
/// the nugget's PartitionFilterTestType (+4): whether a blast of radius r at `at` reaches the victim
static Bool ra3BlastReaches(Int testType, const Object *victim, const Coord3D &at, Real r)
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
	* without RadiusAffectsBridges: in deal (RA3BridgeBuilderBehavior::splashSpares, the same four kinds). Not mapped:
	* DamageRadiusMinimumForSplash (Red Alert 3's UnitAISettings leave it 0: always all). Unsorted, as 9970F0. The distance
	* handed on is forEachVictim's (the taper of before, GGC_RA3_TAPER_OLD unset / 1); the new taper measures from the point
	* itself (ra3TaperedDamage). (e13_dmgc, IDA round 31 C p2 6 / 7) DamageMaxHeight / AboveTerrain for the target and the
	* blast (ra3HeightsAllow); after a direct hit the blast only with a Radius (7BE800: data +16 > 0); without a target
	* (a warhead: its request has no req[7]) a blast however small its Radius, at least 1 (7BE8D0), not the nearest object
	* touched within 5 */
template <class F>
void ra3BlastVictims(const WeaponHit &hit, const WeaponObjectFilter &filter, Real arc, Bool arcInverted, const RA3DamageWays &ways, F f)
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
	const Coord3D *pos = primaryVictim ? primaryVictim->getPosition() : hit.pos;
	if (pos == nullptr)
		return;
	const ObjectID creditID = creditOf(source, hit.sourceID);
	const Object *intended = primaryVictim ? primaryVictim : hit.intendedID ? TheGameLogic->findObjectByID(hit.intendedID) : nullptr;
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
	auto inTheArc = [&](const Object *victim) -> Bool
	{
		return ways.arcNew ? ra3DamageInArc(source, pos, victim, arc, arcInverted) : inArc(source, victim, arc, arcInverted);
	};
	if (logVictims)
		fprintf(stderr, "[ra3effects] %s: blast %.1f (test %d) at %.1f %.1f %.1f%s\n", hit.weapon ? hit.weapon->getName().str() : "?",
		        ways.radius, ways.testType, pos->x, pos->y, pos->z, primaryVictim ? " (a target)" : "");
	const Bool ignoreRel = hit.forced && WeaponSet::ra3ForceAttackFriendOn() && filter.getRA3Relationships() != 0;
	if (primaryVictim)
	{
		const Bool matches = filter.matches(primaryVictim, source, ignoreRel);
		const Bool heights = ra3HeightsAllow(ways.maxHeight, ways.maxHeightAboveTerrain, source, primaryVictim);
		const Bool ok = matches && heights && inTheArc(primaryVictim);
		if (logVictims)
			fprintf(stderr, "[ra3effects]   %s %u, the target: %s\n", primaryVictim->getTemplate()->getName().str(),
			        (unsigned)primaryVictim->getID(), !matches ? "filtered out" : !heights ? "too high" : !ok ? "outside the arc" : "reached");
		if (ok)
			f(primaryVictim, oldDist(primaryVictim), source, creditID, pos);
	}
	// 7BE800: after a direct hit (or a target gone) the blast only with a Radius
	if (hit.victimID != INVALID_ID && ways.radius <= 0.0f)
		return;
	const Real r = ways.radius < 1.0f ? 1.0f : ways.radius;
	const Real SEARCH_MARGIN = 100.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(pos, r + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *victim = iter->first(); victim; victim = iter->next())
	{
		if (victim == primaryVictim)
			continue;
		const char *why = nullptr;
		if (victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
			why = "UNATTACKABLE / INERT";
		else if (ways.invalidStatus && ways.invalidStatus->isSet() && !ways.invalidStatus->matches(victim, source))
			why = "InvalidTargetStatus";
		else if (!ra3BlastReaches(ways.testType, victim, *pos, r))
			why = "out of reach";
		else if (ways.minRadius > 0.0f)
		{
			const Real dx = victim->getPosition()->x - pos->x, dy = victim->getPosition()->y - pos->y;
			if (dx * dx + dy * dy < ways.minRadius * ways.minRadius)
				why = "within MinRadius";
		}
		if (why == nullptr && !ra3HeightsAllow(ways.maxHeight, ways.maxHeightAboveTerrain, source, victim))
			why = "too high";
		if (why == nullptr)
		{
			if (!weaponAffects(hit, source, victim, intended))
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
			f(victim, oldDist(victim), source, creditID, pos);
	}
}

/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS; E204-NF1 / R44C-15: 742E30 / 74310F put a MetaImpact's delayed
/// record whole into each victim's event queue at the hit, E1 + E2; 75B330 gives a DamageNugget's victims each a delay of its own, E1) a
/// Delayed effect's weapon has its victims fixed at the hit: its effects that can (ra3FixesVictims) run their forEachVictim then with a
/// recorder (s_ra3FixOut: a mark for the effect, then who, the distance and the point handed on), and at the frame (WeaponStore::update,
/// s_ra3FixIn) such a forEachVictim hands on the ones recorded that still are (gone: skipped) instead of looking again. STAND-INs: the
/// amount, the taper, the push and the callbacks' own tests (the Shock arc, kill filter, resist draw) at the frame, not at the hit (the
/// original's record is whole then); DamageSpeed's distance delay (the campaign's one) not added; not saved, as the WeaponStore's delayed
/// damage is not; the other effects of the delayed weapon run at the frame as before
static const WeaponEffect *s_ra3FixEffect = nullptr;
static std::vector<RA3FixedVictim> *s_ra3FixOut = nullptr;
static const std::vector<RA3FixedVictim> *s_ra3FixIn = nullptr;
static Bool s_ra3FixInner = FALSE;
struct RA3FixRecorder
{
	std::vector<RA3FixedVictim> *out;
	const WeaponEffect *effect;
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
static Bool s_ra3DealScaled = FALSE;
static RA3FixedVictim *ra3RecordingNow()
{
	return s_ra3RecSlot;
}
static const RA3FixedVictim *ra3TakePlaying()
{
	const RA3FixedVictim *p = s_ra3PlaySlot;
	s_ra3PlaySlot = nullptr;
	return p;
}
/// (E222, DELAY_RECORD) GGC_RA3_DELAY_RECORD_LOG=1: [delayrec] lines (prints only)
static Bool ra3DelayRecordLog()
{
	static const Bool on = getenv("GGC_RA3_DELAY_RECORD_LOG") != nullptr && getenv("GGC_RA3_DELAY_RECORD_LOG")[0] == '1';
	return on;
}

/** The objects an effect reaches where a shot lands, and their distance from it: those within `radius` of the hit (from
	* their bounding spheres, as the engine's weapons), or without a radius the targeted object (a projectile's warhead: the
	* nearest object it touches, the launcher and the projectile excepted). Then by the weapon's RadiusDamageAffects (the
	* targeted object always), the filter and the arc about the shooter's facing. (rules 4, e11_dmg) `ways`: the Damage
	* effect's; with GGC_RA3_RADIUS_TEST_OLD=0 ra3BlastVictims instead (e13_dmgc: also without a radius, the direct hit and
	* the point hit of 7BE800 / 7BE8D0), with GGC_RA3_DAMAGEARC_OLD=0 the arc ra3DamageInArc */
template <class F>
void forEachVictim(const WeaponHit &hit, Real radius, const WeaponObjectFilter &filter, Real arc, Bool arcInverted, F f,
	const RA3DamageWays *ways = nullptr)
{
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) a delayed run's victims: recorded at the hit; handed on from
	// the record at the frame (the effect marked: no new search)
	if (s_ra3FixEffect != nullptr && !s_ra3FixInner)
	{
		const WeaponEffect *const fixFor = s_ra3FixEffect;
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
			// (one std::function type: forEachVictim instantiated for it once)
			if (WeaponEffect::ra3DelayRecordOn() && fixFor->ra3RecordsWhole())
			{
				const std::function<void(Object *, Real, Object *, ObjectID, const Coord3D *)> whole =
					[&](Object *victim, Real dist, Object *src, ObjectID credit, const Coord3D *at)
				{
					rec(victim, dist, src, credit, at);
					s_ra3RecSlot = &s_ra3FixOut->back();
					s_ra3RecSlot->rec = RA3FixedVictim::REC_REFUSED;
					f(victim, dist, src, credit, at);
					s_ra3RecSlot = nullptr;
				};
				forEachVictim(hit, radius, filter, arc, arcInverted, whole, ways);
			}
			else
				forEachVictim(hit, radius, filter, arc, arcInverted, rec, ways);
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
							f(victim, v.dist, source, creditID, v.hasAt ? &v.at : hit.pos);
							s_ra3PlaySlot = nullptr;
						}
				return;
			}
		}
	}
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
	Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
	const Coord3D *pos = primaryVictim ? primaryVictim->getPosition() : hit.pos;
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
	// the place handed on to the callback is still where it hit. STAND-IN: the measure (7BEF50's query type 3, E0: f4923's 1038, 79.0 from
	// the King Oni, not thrown, its blast's 80 reached by the DamageNugget's spheres)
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
	const Object *intended = primaryVictim ? primaryVictim : hit.intendedID ? TheGameLogic->findObjectByID(hit.intendedID) : nullptr;
	const Bool ignoreRel = hit.forced && WeaponSet::ra3ForceAttackFriendOn() && filter.getRA3Relationships() != 0;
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

// --- Damage: Red Alert 3 DamageNugget; LineDamage: its LineDamageNugget ---------------------------------
/// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) GGC_RA3_RAWPCT_SCALAR_OLD (=1: as before)
static Bool ra3RawScalarOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAWPCT_SCALAR_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

struct DamageScalar
{
	Real scalar;
	Real ra3Raw = -1.0f;	///< OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) RA3ScalarRaw: as the data holds it; below 0 none
	WeaponObjectFilter filter;
};

class DamageEffect : public WeaponEffect
{
public:
	Real m_amount = 0;
	Real m_radius = 0;        ///< (LineDamage: the line's length, when not Dynamic)
	Real m_minRadius = 0;     ///< full damage this close
	Real m_taperOff = -1;     ///< the damage at the edge of the radius (Red Alert 3's DamageTaperOff); < 0 = none
	Real m_arc = 360;         ///< degrees about the shooter's facing it hurts in (Red Alert 3's DamageArc)
	Bool m_arcInverted = FALSE;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Int m_damageFXType = -1;        ///< (R10.16) Red Alert 3's DamageFXType: the victim's DamageFX shows it (ActiveBody::doDamageFX)
	WeaponObjectFilter m_filter;
	std::vector<DamageScalar> m_scalars;
	Real m_maxHealthFraction = 0;   ///< (R5.10, StripMaxHealthPercentNugget) a part of the victim's full health instead of Amount
	Real m_healShooter = 0;         ///< (R5.10, LeechHealthDamageNugget) the shooter heals this part of what it takes away
	Real m_ra3HealMaxHealth = 0;    ///< (rules 4, E154 12-05, B2: NUG-3, 7BEEB0) the shooter heals this part of the victim's full health
	Bool m_ra3LeechCrush = FALSE;   ///< (B2) a LeechPercentMaxHealthDamageNugget's (Crush Puppies): only under GGC_RA3_LEECHCRUSH_OLD's new way
	Bool m_notifyOnKill = FALSE;    ///< (R5.10, NotifyOwnerOnVictimDeath) the shooter's RA3KillListener hears of what it kills
	Bool m_killShooter = FALSE;     ///< (R5.13, OnlyKillOwnerWhenTriggered) it kills the shooter instead (the Burst drone's bomb)
	Bool m_radiusAffectsBridges = FALSE;	///< (rules 4, r26 D S-8, RadiusAffectsBridges) its blast hurts a bridge's parts too
	Bool m_forceFXToVictim = FALSE;	///< (rules 4, R40D-11, ForceFXPositionToVictim) another victim of its blast hit at its own position
	Bool m_notifyPreDamagePos = FALSE;	///< (rules 4, Phase 1B-2) NotifyObserversOnPreDamageEffectPosition
	Int m_testType = 4;                   ///< (rules 4, r29 C 29.3.1) PartitionFilterTestType: how its blast measures whom it reaches (4: EXTENTS_3D)
	Real m_maxHeight = -1;                ///< (rules 4, e13_dmgc) DamageMaxHeight: not above its source by more (-1: none)
	Real m_maxHeightAboveTerrain = -1;    ///< (rules 4, e13_dmgc) DamageMaxHeightAboveTerrain (-1: none)
	WeaponObjectFilter m_invalidStatus;   ///< (rules 4, r29 C 29.3.1) InvalidTargetStatus: whom its blast never reaches ("ALL -STATUS:...")
	// LineDamage
	Bool m_line = FALSE;
	Real m_width = 0;         ///< the line's width
	Bool m_dynamic = FALSE;   ///< as long as the distance to the target (and OverShoot beyond); else Radius long
	Real m_overShoot = 0;
	Real m_offsetAngle = 0;   ///< degrees, turning the line away from the target
	Real m_leadIn = 0;        ///< how far behind the shooter it starts
	Real m_leadOut = 0;       ///< how much longer it is

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	/// (rules 4, E153 12-05, package 9B: ARP-8) RA3ScalarRaw: the raw value of the Scalar before it
	static void parseScalarRaw(INI *ini, void *instance, void *store, const void *)
	{
		std::vector<DamageScalar> *v = static_cast<std::vector<DamageScalar> *>(store);
		const Real raw = INI::scanReal(ini->getNextToken());
		if (!v->empty())
			v->back().ra3Raw = raw;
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
			{ "DamageFXType", INI::parseInt,                          nullptr,       offsetof( DamageEffect, m_damageFXType ) },
			{ "Filter",      parseFilter,                             nullptr,       offsetof( DamageEffect, m_filter ) },
			{ "Scalar",      parseScalar,                             nullptr,       offsetof( DamageEffect, m_scalars ) },
			{ "RA3ScalarRaw", parseScalarRaw,                         nullptr,       offsetof( DamageEffect, m_scalars ) },	// (E153 12-05, ARP-8)
			{ "Width",       INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_width ) },
			{ "Dynamic",     INI::parseBool,                          nullptr,       offsetof( DamageEffect, m_dynamic ) },
			{ "OverShoot",   INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_overShoot ) },
			{ "OffsetAngle", INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_offsetAngle ) },
			{ "LeadIn",      INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_leadIn ) },
			{ "LeadOut",     INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_leadOut ) },
			{ "MaxHealthPercent", INI::parsePercentToReal,            nullptr,       offsetof( DamageEffect, m_maxHealthFraction ) },
			{ "HealShooter", INI::parsePercentToReal,                 nullptr,       offsetof( DamageEffect, m_healShooter ) },
			{ "RA3HealShooterMaxHealth", INI::parsePercentToReal,     nullptr,       offsetof( DamageEffect, m_ra3HealMaxHealth ) },
			{ "RA3LeechCrush", INI::parseBool,                        nullptr,       offsetof( DamageEffect, m_ra3LeechCrush ) },
			{ "NotifyOnKill", INI::parseBool,                         nullptr,       offsetof( DamageEffect, m_notifyOnKill ) },
			{ "KillShooter", INI::parseBool,                          nullptr,       offsetof( DamageEffect, m_killShooter ) },
			{ "RadiusAffectsBridges", INI::parseBool,                 nullptr,       offsetof( DamageEffect, m_radiusAffectsBridges ) },
			{ "ForceFXPosition", INI::parseBool,                      nullptr,       offsetof( DamageEffect, m_forceFXToVictim ) },
			{ "NotifyPreDamagePos", INI::parseBool,                   nullptr,       offsetof( DamageEffect, m_notifyPreDamagePos ) },
			{ "TestType",    INI::parseInt,                           nullptr,       offsetof( DamageEffect, m_testType ) },
			{ "MaxHeight",   INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_maxHeight ) },
			{ "MaxHeightAboveTerrain", INI::parseReal,                nullptr,       offsetof( DamageEffect, m_maxHeightAboveTerrain ) },
			{ "InvalidStatus", parseFilter,                           nullptr,       offsetof( DamageEffect, m_invalidStatus ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return m_line ? "LineDamage" : "Damage"; }
	virtual Bool ra3FixesVictims() const override { return !m_killShooter && !m_line; }	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS)
	virtual Bool ra3RecordsWhole() const override { return TRUE; }	// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD)
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }

	void deal(const WeaponHit &hit, Object *victim, Real amount, Real dist, Object *source, ObjectID creditID, Bool spareBridges = TRUE) const
	{
		// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD) a record's amount handed on (its multipliers in) / one being recorded (kept, not
		// dealt): taken now, so what this damage sets off runs as itself
		const Bool ra3Scaled = s_ra3DealScaled;
		s_ra3DealScaled = FALSE;
		RA3FixedVictim *const ra3Rec = ra3RecordingNow();
		// OpenCNC (Red Alert 3, bridges, commit 4b; test15's C2, E3): a Red Alert 3 bridge's part is hurt only as the shot's
		// target, not by another's blast (RA3BridgeBuilderBehavior::splashSpares; GGC_RA3_BRIDGE_SPLASH_ON=1: as before).
		// (e13_dmgc) not for the original's LineDamage (726090 spares none of them: spareBridges FALSE)
		if (spareBridges && RA3BridgeBuilderBehavior::splashSpares(victim, hit.victimID, hit.intendedID, m_damageType == DAMAGE_HEALING))
		{
			// OpenCNC (rules 4, round 26 D S-8, E1: 483DC0 10264 / 10294-10300; test16-8 A-C, E3; user 11-10: rules 4 only)
			// a blast whose nugget has RadiusAffectsBridges (+151) hurts a bridge's part too (the four bridge kinds, 75A5D0's
			// mask); without it the parts are spared, as before. Its readers are 7BE8D0 / 75B0F0 (IDA round 29 C 29.3.1, E1):
			// without it their blast's filter chain leaves out KindOf BRIDGE, BRIDGE_ENDCAP, BRIDGE_GATEHOUSE, BRIDGE_SEGMENT
			// (BEC7B0 + 5476F0, 7192F0's mask); here, where our blasts spare them. GGC_RA3_RADIUS_BRIDGES_OLD=1: always spared
			const Bool radiusOld = GGC_LOGIC_ENV("GGC_RA3_RADIUS_BRIDGES_OLD") && GGC_LOGIC_ENV("GGC_RA3_RADIUS_BRIDGES_OLD")[0] == '1';
			const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
			if (radiusOld || !rules4 || !m_radiusAffectsBridges)
				return;
		}
		const Real ra3Unscaled = amount;	// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD) (a record handed on: kept as it is)
		// (R11.2 (4)) the first DamageScalarDetails that takes it (the original: 0x75B330); GGC_RA3_SCALAR_OLD=1: all
		// that take it, one after the other
		const Bool scalarOld = GGC_LOGIC_ENV("GGC_RA3_SCALAR_OLD") && GGC_LOGIC_ENV("GGC_RA3_SCALAR_OLD")[0] == '1';
		for (const DamageScalar &d : m_scalars)
			if (d.filter.matches(victim, source))
			{
				// (rules 4, E153 12-05, package 9B: ARP-8) the Scalar as the data holds it (the compiled n x 0.01f, 75B330's);
				// GGC_RA3_RAWPCT_SCALAR_OLD=1: the percent read back, as before
				amount *= (d.ra3Raw >= 0.0f && ra3RawScalarOn()) ? d.ra3Raw : d.scalar;
				if (!scalarOld)
					break;
			}
		// the shooter's damage bonus (Red Alert 3: its DAMAGE_MULT attribute modifiers, Weapon::computeBonus); a
		// projectile's: its launcher's
		if (hit.bonus)
			amount *= hit.bonus->getField(WeaponBonus::DAMAGE);
		// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; 7AD680, R45C-4, E2) the shot's damage multiplier (a premature
		// discharge's progress, an overcharge's charge: Weapon::ra3FireScalarNow, 1 otherwise), not on healing
		if (m_damageType != DAMAGE_HEALING)
			amount *= Weapon::ra3FireScalarNow();
		if (source && source->isKindOf(KINDOF_PROJECTILE) && creditID != hit.sourceID)
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(TheGameLogic->findObjectByID(creditID)))
				amount *= pool->multiplier(RA3AttributeModifierPool::DAMAGE_MULT);
		// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 75B330 fills the amount whole at the hit, the armour at the frame (the
		// body's vt+16), E1) a record handed on: its amount as fixed; one being recorded: the amount kept, nothing dealt now
		if (ra3Scaled)
			amount = ra3Unscaled;
		if (ra3Rec != nullptr)
		{
			ra3Rec->rec = RA3FixedVictim::REC_DAMAGE;
			ra3Rec->amount = amount;
			return;
		}
		// OpenCNC (Soviet Playtest-20 S3: retail 0x0079C1F0 CrushDamageNugget::canAffect):
		// SovietHarpoonCrushWeapon (DelayTimeSeconds="1s", Damage=999999 CRUSH) cancels its delayed crush if the
		// Apocalypse Tank released, died, got EMP'd, or switched targets before the 1.0s grinder delay completes!
		if (m_damageType == DAMAGE_CRUSH && hit.weapon != nullptr &&
		    strstr(hit.weapon->getName().str(), "HarpoonCrush") != nullptr)
		{
			const char *apocOld = GGC_LOGIC_ENV("GGC_RA3_APOC_HARPOON_REWRITE_OLD");
			if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			    !(apocOld != nullptr && apocOld[0] == '1'))
			{
				const Object *crushOwner = TheGameLogic->findObjectByID(creditID);
				const RA3GrapplingHookUpdate *gh = crushOwner ? RA3GrapplingHookUpdate::of(crushOwner) : nullptr;
				if (!gh || gh->getHooked() != victim->getID())
					return;
			}
		}
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = m_damageType;
		damageInfo.in.m_deathType = m_deathType;
		damageInfo.in.m_ra3DamageFXType = m_damageFXType;
		damageInfo.in.m_sourceID = creditID;
		damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
		damageInfo.in.m_amount = amount;
		const Bool wasAlive = !victim->isEffectivelyDead();
		// (rules 4, E154 12-05, B2: NUG-3) the victim's full health before the damage (7BEEB0's body vt+72)
		const Real ra3VictimMaxHealth = m_ra3HealMaxHealth > 0.0f && victim->getBodyModule() ? victim->getBodyModule()->getMaxHealth() : 0.0f;
		// OpenCNC (rules 4, E48 11-27, M-31; R39-01 (a), E1: 75B330, which fills every weapon damage nugget's DamageInfo, writes
		// its hit point +0x24 from the weapon's target (6FEDD0): on the object fired at, its point on that object (t22g-2, E3:
		// all 233 shotgun hits on a building at the building's position); a point fired at, that point; another object the
		// blast hurts: its own position when the weapon template's +150 says so, else the caller's point) where the damage
		// lands, for the building's pieces (RA3BuildingDestruction::onDamage): the object fired at (the target, or the intended
		// one of a shot centred on the shooter) at its position; any other victim, and a shot at the ground, at the hit's point
		// (STAND-IN: +150 not named; the hit's point for the point fired at). Read only by that module, under rules 4
		Coord3D hitAt;
		hitAt.zero();
		ObjectID aimedID = hit.victimID != INVALID_ID ? hit.victimID : hit.intendedID;
		if (aimedID == INVALID_ID)
			aimedID = RA3BuildingDestruction::AimScope::aimedFor(hit.weapon, hit.sourceID);
		if (aimedID != INVALID_ID && victim->getID() == aimedID)
			hitAt = *victim->getPosition();
		// OpenCNC (rules 4, R40D-11; r40 D-cont 5, E1: 75B330's `victim && *(BYTE *)(nugget data + 0x96)`, by the XSD's order
		// ForceFXPositionToVictim (the name E0; E2: only GlobalData/Weapon.xml's SovietVacuumBomb / VacuumBombIncrementalWeapon set
		// it): another victim of its blast at its own position, not the hit's point. GGC_RA3_HIT_FORCEFX_OLD=1: as before
		else if (m_forceFXToVictim && Pathfinder::ra3Rules4Game() &&
		         !(GGC_LOGIC_ENV("GGC_RA3_HIT_FORCEFX_OLD") && GGC_LOGIC_ENV("GGC_RA3_HIT_FORCEFX_OLD")[0] == '1'))
			hitAt = *victim->getPosition();
		else if (hit.pos)
			hitAt = *hit.pos;
		RA3BuildingDestruction::HitScope hitScope(&damageInfo, hitAt);
		RA3DamageWeaponScope weaponScope(hit.weapon);
		victim->attemptDamage(&damageInfo);
		// OpenCNC (rules 4, E132 12-01, NBM-5; GGC_RA3_INFORM_TARGET_OLD) TrackIncomingWeaponFireBehavior's hit (74D930: that shooter's
		// incoming record off) and TrackDamage's (768FF0: the damage kept; STAND-IN: a damage nugget's only, "instant" = not a
		// projectile's detonation)
		if (RA3AI::informTargetNew())
			RA3AI::noteDamage(victim, creditID, damageInfo.out.m_actualDamageDealt, !hit.isProjectileDetonation);
		// (R5.10) the Hammer tank's leech beam: the shooter heals by what it took, and hears of what it killed
		if ((m_healShooter > 0.0f || m_notifyOnKill) && creditID != INVALID_ID)
		{
			Object *shooter = TheGameLogic->findObjectByID(creditID);
			if (shooter && !shooter->isEffectivelyDead())
			{
				if (m_healShooter > 0.0f && damageInfo.out.m_actualDamageDealt > 0.0f)
					shooter->attemptHealing(damageInfo.out.m_actualDamageDealt * m_healShooter, shooter);
				if (m_notifyOnKill && wasAlive && victim->isEffectivelyDead())
					RA3SecondaryObjectListenerModule::notifyKill(shooter, victim);
			}
		}
		// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3 / M-47; 7BEEB0, E1 r30 C p1 + the XSD) a LeechPercentMaxHealthDamageNugget
		// (Crush Puppies' crush): after the damage the shooter gets the victim's full health times PercentMaxHealthToTake. STAND-IN: healed
		// as attemptHealing heals (its HEALING armour step), each victim, dead or alive (7BEEB0 asks neither, E1). Only under
		// GGC_RA3_LEECHCRUSH_OLD's new way (apply)
		if (m_ra3HealMaxHealth > 0.0f && creditID != INVALID_ID && ra3VictimMaxHealth > 0.0f)
			if (Object *shooter = TheGameLogic->findObjectByID(creditID))
				if (!shooter->isEffectivelyDead())
					shooter->attemptHealing(ra3VictimMaxHealth * m_ra3HealMaxHealth, shooter);
		if (logDamage())
		{
			fprintf(stderr, "[ra3damage] frame %u %s: %s %.0f at %.1f from the %s, %.1f dealt\n", TheGameLogic->getFrame(),
			        hit.weapon->getName().str(), victim->getTemplate()->getName().str(), amount, dist, m_line ? "line" : "hit",
			        damageInfo.out.m_actualDamageDealt);
			fflush(stderr);
		}
	}

	virtual void apply(const WeaponHit &hit) const override
	{
		// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3) Crush Puppies' LeechPercentMaxHealthDamageNugget: nothing with
		// GGC_RA3_LEECHCRUSH_OLD=1 (or not rules 4), as before (the nugget was not read)
		if (m_ra3LeechCrush && !WeaponEffect::ra3LeechCrushOn())
			return;
		if (m_killShooter)
		{
			Object *shooter = TheGameLogic->findObjectByID(hit.sourceID);
			if (shooter && !shooter->isEffectivelyDead())
				shooter->kill(m_damageType, m_deathType);
			return;
		}
		if (m_line)
		{
			// (e13_dmgc) the original's LineDamage, its dynamic length (all three of Red Alert 3's): GGC_RA3_LINEDMG_OLD=0,
			// rules 4; the fixed length (7262D0) no data uses: as before
			if (m_dynamic && ra3DamageRules4() && ra3LineDamageNew())
				applyLineRA3(hit);
			else
				applyLine(hit);
			return;
		}
		// (R11.2 (6)) Red Alert 3: only what the weapon can target (its RequiredAntiMask and ForbiddenAntiMask; the
		// original's DamageNugget, 0x7BE800 / 0x7BE8D0, asks each one what its 0x79C150 asks of a target, 0x7138F0 among
		// it): a bomb on the ground does not hurt what flies over it, the Desolator's radiation not a submerged
		// submarine. GGC_RA3_AREAANTI_OLD=1: everyone in its radius, as before
		const Bool areaAntiOld = GGC_LOGIC_ENV("GGC_RA3_AREAANTI_OLD") && GGC_LOGIC_ENV("GGC_RA3_AREAANTI_OLD")[0] == '1';
		const Bool byAnti = !areaAntiOld && hit.weapon && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family();
		// (rules 4, e11_dmg) the original's DamageNugget's ways (RA3DamageWays, ra3TaperedDamage)
		RA3DamageWays ways;
		const Bool rules4 = ra3DamageRules4();
		const Bool taperNew = rules4 && ra3TaperNew();
		Real blastRadius = m_radius;
		if (rules4)
		{
			blastRadius = ra3BlastRadius(hit, m_radius);
			ways.radiusNew = ra3RadiusTestNew();
			ways.arcNew = ra3DamageArcNew();
			ways.radius = blastRadius;
			ways.minRadius = m_minRadius;
			ways.testType = m_testType;
			ways.invalidStatus = &m_invalidStatus;
			ways.maxHeight = m_maxHeight;
			ways.maxHeightAboveTerrain = m_maxHeightAboveTerrain;
		}
		forEachVictim(hit, m_radius, m_filter, m_arc, m_arcInverted,
		              [&](Object *victim, Real dist, Object *source, ObjectID creditID, const Coord3D *at)
		{
			// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, the record whole at the hit, at the frame only the body's damage, E1)
			// a record handed on: its amount as fixed at the hit (refused then: nothing)
			if (const RA3FixedVictim *play = ra3TakePlaying())
			{
				if (play->rec == RA3FixedVictim::REC_DAMAGE)
				{
					s_ra3DealScaled = TRUE;
					deal(hit, victim, play->amount, dist, source, creditID);
					s_ra3DealScaled = FALSE;
				}
				return;
			}
			if (byAnti && !WeaponSet::antiMaskTakes(hit.weapon->getAntiMask(), victim, hit.weapon->getForbiddenAntiMask()))
			{
				if (logDamage())
					fprintf(stderr, "[ra3damage] frame %u %s: not %s (what it can target)\n", TheGameLogic->getFrame(),
					        hit.weapon->getName().str(), victim->getTemplate()->getName().str());
				return;
			}
			// falling linearly from Amount at MinRadius to TaperOff at Radius; or a part of its full health (Yuriko's
			// psychic crush, 4%)
			Real amount = m_amount;
			if (m_maxHealthFraction > 0.0f)
				amount = victim->getBodyModule() ? victim->getBodyModule()->getMaxHealth() * m_maxHealthFraction : 0.0f;
			else if (taperNew)
				amount = ra3TaperedDamage(m_amount, m_taperOff, m_minRadius, blastRadius, victim, at, victim->getID() == hit.victimID);
			else if (m_radius > 0.0f && m_taperOff >= 0.0f)
			{
				Real f = m_radius > m_minRadius ? (dist - m_minRadius) / (m_radius - m_minRadius) : 0.0f;
				f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
				amount += (m_taperOff - m_amount) * f;
			}
			deal(hit, victim, amount, dist, source, creditID);
		}, rules4 ? &ways : nullptr);
		if (hit.victimID == INVALID_ID && hit.pos != nullptr && m_damageFXType >= 0)
			RA3ActiveBody::playGroundDamageFX(m_damageFXType, m_amount, TheGameLogic->findObjectByID(hit.sourceID), *hit.pos);
	}

	/** (rules 4, e13_dmgc; IDA round 31 C p1 4 / 4.1, E2: 742CE0 / 726090 / 9974A0 / 994920 / 996D30; GGC_RA3_LINEDMG_OLD=0)
		* the original's LineDamage of a dynamic length: a segment in 3-D from the shooter's position (no shooter: nothing) to
		* the target point (a target: its position, 6F9EB0), OverShoot further along it when OverShoot > 0 and the two are
		* more than 1 apart; each object about it measured at its projection on the segment (clamped to its ends; a segment
		* shorter than 1: its start) by the nugget's PartitionFilterTestType within Width / 2 (ra3BlastReaches); left out:
		* the shooter (whatever SELF), KindOf UNATTACKABLE and INERT; then 79C150 (RadiusDamageAffects with no target let
		* through, the filter, what the weapon can target), the heights (ra3HeightsAllow), MinRadius from the original target
		* point (XY); each one's damage 75B330's, its point the original target point (ra3TaperedDamage: no TaperOff in the
		* data, so in full). Not used: OffsetAngle, LeadIn / LeadOut, DamageArc, InvalidTargetStatus; bridge parts not spared;
		* no "the target always", no "what flies only when targeted". Unsorted, as the partition gives them */
	void applyLineRA3(const WeaponHit &hit) const
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (source == nullptr)
			return;
		Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if (primaryVictim == nullptr && (hit.victimID != INVALID_ID || hit.pos == nullptr))
			return;
		const Coord3D target = primaryVictim ? *primaryVictim->getPosition() : *hit.pos;
		const Coord3D start = *source->getPosition();
		Coord3D end = target;
		{
			const Real dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
			const Real len2 = dx * dx + dy * dy + dz * dz;
			if (m_overShoot > 0.0f && len2 > 1.0f)
			{
				const Real k = m_overShoot / (Real)sqrt(len2);
				end.x += dx * k;
				end.y += dy * k;
				end.z += dz * k;
			}
		}
		const Real dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
		const Real len2 = dx * dx + dy * dy + dz * dz;
		const Real chargeWidthScale = (Weapon::ra3ChargeScalarOn() && m_damageType != DAMAGE_HEALING) ? Weapon::ra3FireScalarNow() : 1.0f;
		const Real w2 = m_width * 0.5f * chargeWidthScale;
		const ObjectID creditID = creditOf(source, hit.sourceID);
		const Bool areaAntiOld = GGC_LOGIC_ENV("GGC_RA3_AREAANTI_OLD") && GGC_LOGIC_ENV("GGC_RA3_AREAANTI_OLD")[0] == '1';
		const Bool byAnti = !areaAntiOld && hit.weapon && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family();
		const Real blastRadius = ra3BlastRadius(hit, m_radius);
		static const bool logVictims = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '2';
		Coord3D mid;
		mid.x = (start.x + end.x) * 0.5f;
		mid.y = (start.y + end.y) * 0.5f;
		mid.z = (start.z + end.z) * 0.5f;
		const Real SEARCH_MARGIN = 100.0f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, (Real)sqrt(len2) * 0.5f + w2 + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
		MemoryPoolObjectHolder hold(iter);
		if (logVictims)
			fprintf(stderr, "[ra3effects] %s: line from %.1f %.1f %.1f to %.1f %.1f %.1f, width %.1f (test %d)\n", hit.weapon ? hit.weapon->getName().str() : "?",
			        start.x, start.y, start.z, end.x, end.y, end.z, m_width, m_testType);
		for (Object *victim = iter->first(); victim; victim = iter->next())
		{
			if (victim == source)
				continue;
			const char *why = nullptr;
			if (victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
				why = "UNATTACKABLE / INERT";
			else
			{
				// 994920: its position's projection on the segment
				const Coord3D *v = victim->getPosition();
				Coord3D at = start;
				if (len2 >= 1.0f)
				{
					Real u = ((v->x - start.x) * dx + (v->y - start.y) * dy + (v->z - start.z) * dz) / len2;
					u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
					at.x = start.x + dx * u;
					at.y = start.y + dy * u;
					at.z = start.z + dz * u;
				}
				if (!ra3BlastReaches(m_testType, victim, at, w2))
					why = "out of reach";
				else if (!weaponAffects(hit, source, victim, nullptr))
					why = "not affected (RadiusDamageAffects)";
				else if (!m_filter.matches(victim, source))
					why = "filtered out";
				else if (byAnti && !WeaponSet::antiMaskTakes(hit.weapon->getAntiMask(), victim, hit.weapon->getForbiddenAntiMask()))
					why = "not what it can target";
				else if (!ra3HeightsAllow(m_maxHeight, m_maxHeightAboveTerrain, source, victim))
					why = "too high";
				else if (m_minRadius > 0.0f)
				{
					const Real mx = v->x - target.x, my = v->y - target.y;
					if (mx * mx + my * my < m_minRadius * m_minRadius)
						why = "within MinRadius";
				}
			}
			if (logVictims)
				fprintf(stderr, "[ra3effects]   %s %u: %s\n", victim->getTemplate()->getName().str(), (unsigned)victim->getID(), why ? why : "reached");
			if (why != nullptr)
				continue;
			const Real amount = ra3TaperedDamage(m_amount, m_taperOff, m_minRadius, blastRadius, victim, &target, FALSE);
			deal(hit, victim, amount, 0.0f, source, creditID, FALSE);
		}
	}

	/// LineDamage: everything within Width / 2 of a line from the shooter towards the target (by its bounding circle,
	/// on the ground: what flies is hit only when targeted), by the weapon's RadiusDamageAffects and the filter
	void applyLine(const WeaponHit &hit) const
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		const Coord3D *end = primaryVictim ? primaryVictim->getPosition() : hit.pos;
		if (!source || !end)
			return;
		const ObjectID creditID = creditOf(source, hit.sourceID);
		const Coord3D *start = source->getPosition();
		Real dx = end->x - start->x, dy = end->y - start->y;
		const Real toTarget = sqrtf(dx * dx + dy * dy);
		if (toTarget > 0.01f)
		{
			dx /= toTarget;
			dy /= toTarget;
		}
		else
		{
			dx = source->getUnitDirectionVector2D()->x;
			dy = source->getUnitDirectionVector2D()->y;
		}
		if (m_offsetAngle != 0.0f)
		{
			const Real a = m_offsetAngle * PI / 180.0f, c = DETMATH_cosf(a), s = DETMATH_sinf(a);
			const Real rx = dx * c - dy * s;
			dy = dx * s + dy * c;
			dx = rx;
		}
		const Real from = -m_leadIn;
		const Real to = (m_dynamic ? toTarget + m_overShoot : m_radius) + m_leadOut;
		if (to <= from)
			return;
		Coord3D mid;
		mid.x = start->x + dx * (from + to) * 0.5f;
		mid.y = start->y + dy * (from + to) * 0.5f;
		mid.z = start->z;
		const Real halfWidth = m_width * 0.5f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, (to - from) * 0.5f + halfWidth, FROM_BOUNDINGSPHERE_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *victim = iter->first(); victim; victim = iter->next())
		{
			if (victim != primaryVictim && (victim == source || victim->isAirborneTarget()))
				continue;
			if (!weaponAffects(hit, source, victim, primaryVictim) || !m_filter.matches(victim, source))
				continue;
			// the distance of its centre from the line, less its size
			const Real px = victim->getPosition()->x - start->x, py = victim->getPosition()->y - start->y;
			Real along = px * dx + py * dy;
			along = along < from ? from : along > to ? to : along;
			const Real ox = px - dx * along, oy = py - dy * along;
			const Real off = sqrtf(ox * ox + oy * oy) - victim->getGeometryInfo().getBoundingCircleRadius();
			if (victim != primaryVictim && off > halfWidth)
				continue;
			deal(hit, victim, m_amount, along, source, creditID);
		}
	}
};

// OpenCNC (rules 4, E145 12-04, the weapon package one: the shock wave's K-1..K-4; claude_docs/wpnpkg_1204.md; r46_result_B 3-(4),
// r45_result_C-cont 8.3) each part with its _OLD switch (=1: as before)
static Bool ra3ShockKindsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_KINDS_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3ShockSourceOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_SOURCE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3ShockResistOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_RESIST_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3ShockFaceOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_FACE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// (rules 4, E154 12-05, the package 10 B4: NUG-11 / R44C-14; 7BEF50) GGC_RA3_SHOCK_ARC_OLD=1: the arc about the shooter's facing, as before
static Bool ra3ShockArcOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_ARC_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// OpenCNC (rules 4, E244 12-13, the third cycle's group 2 no. 19 SHOCK_CENTRE: R50T-2) GGC_RA3_SHOCK_CENTRE_OLD=1: a MetaImpact fired straight
/// takes its victims about where it hit, as before
static Bool ra3ShockCentreOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_CENTRE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SHOCK_QUERY: R51-68) under SHOCK_CENTRE's new way, GGC_RA3_SHOCK_QUERY_OLD=1: the
/// victims about the shooter alone, as SHOCK_CENTRE before
static Bool ra3ShockQueryOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_QUERY_OLD");
	return ra3ShockCentreOn() && !(old != nullptr && old[0] == '1');
}
/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 under SHOCK_ARC: R51-61) SHOCK_ARC's new way, GGC_RA3_SHOCK_ARC_AXIS_OLD=1: on the
/// hit, the 2-D facing, as SHOCK_ARC before
static Bool ra3ShockArcAxisOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_ARC_AXIS_OLD");
	return ra3ShockArcOn() && !(old != nullptr && old[0] == '1');
}
/// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 under SHOCK_ARC_AXIS: R52-24 = R52B-22, 7BEF50's axis = the record's +8 less the
/// +4 object's place, the kamikaze's +8 its own place on a unit as at a place, E2; R51TE-9's 10 / 10, E3) SHOCK_ARC_AXIS's new way,
/// GGC_RA3_SHOCK_ARC_SELF_OLD=1: a flyer's arc on a unit with its vertex at the unit, its axis from the flyer to it, as before
static Bool ra3ShockArcSelfOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOCK_ARC_SELF_OLD");
	return ra3ShockArcAxisOn() && !(old != nullptr && old[0] == '1');
}
/// (E258) GGC_RA3_SHOCK_CENTRE_LOG=1: SHOCK_QUERY's shooter circle too (prints only, an existing name)
static Bool ra3ShockCentreLog()
{
	static const Bool on = getenv("GGC_RA3_SHOCK_CENTRE_LOG") != nullptr && getenv("GGC_RA3_SHOCK_CENTRE_LOG")[0] == '1';
	return on;
}
/// OpenCNC (rules 4, E258 12-14, under SHOCK_ARC: R51-61 = R51E-97, 7BEF50 with the axis 0 takes the +4 object's matrix column 0, E1 (cp27 /
/// phy44, r50_result_D-cont R50-43); the data: JapanFinalSquadronAircraft's BezierProjectile ORIENT_TO_FLIGHT_PATH, E2) source's 3-D X axis
/// (unit length): a ProjectileSelf flyer that orients to its flight its last step's way (its nose: the Final Squadron's dive, nose down;
/// RA3SelfProjectileUpdate::ra3FlightAxis), else its matrix's X column. STAND-IN: the nose taken as the last step's way (the original's
/// matrix along its curve, the setter E0)
static Bool ra3SourceXAxis(const Object *source, Coord3D &axis)
{
	if (source == nullptr)
		return FALSE;
	if (RA3BezierProjectileUpdate::ra3FlightAxis(source, axis))
		return TRUE;
	const Vector3 x = source->getTransformMatrix()->Get_X_Vector();
	const Real l2 = x.X * x.X + x.Y * x.Y + x.Z * x.Z;
	if (l2 <= 1e-8f)
		return FALSE;
	const Real l = sqrtf(l2);
	axis.x = x.X / l;
	axis.y = x.Y / l;
	axis.z = x.Z / l;
	return TRUE;
}
/// (E145 12-04) GGC_RA3_EFFECTS=2: each throw's numbers too (prints only)
static Bool ra3ShockLog()
{
	static const Bool on = getenv("GGC_RA3_EFFECTS") != nullptr && getenv("GGC_RA3_EFFECTS")[0] == '2';
	return on;
}
/// (rules 4, E145 12-04, K-3; GOA-2 / G2-2: the GameObject's +0xE0, 778D00 / 7175A0 E1) the object's ShockwaveResistance (the
/// schema's default 0; the data: 90 for 70 objects, 120 for the 6 repair drones), from its GameObject (each template once)
static Real ra3ShockResistanceOf(const Object *obj)
{
	if (obj == nullptr || TheSageAssetManager == nullptr)
		return 0.0f;
	struct Known
	{
		AsciiString name;
		Real value;
	};
	static std::map<const ThingTemplate *, Known> s_known;
	const ThingTemplate *t = obj->getTemplate();
	const std::map<const ThingTemplate *, Known>::const_iterator it = s_known.find(t);
	if (it != s_known.end() && it->second.name == t->getName())
		return it->second.value;
	Real value = 0.0f;
	SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str());
	if (mgr != nullptr)
	{
		Sage::ScopedGame sg(mgr->game());
		Sage::AssetDatabase &db = mgr->database();
		const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str());
		const Sage::Asset *go = listed != nullptr ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (go != nullptr && db.ensureData(go))
			value = Sage::TokenObject::root(*go).getNumber("ShockwaveResistance");
	}
	Known &k = s_known[t];
	k.name = t->getName();
	k.value = value;
	return value;
}
/// (rules 4, E145 12-04, K-3) the attribute type RESIST_KNOCKBACK (the schema's order, E2)
static const Int RA3_RESIST_KNOCKBACK = 10;

/// OpenCNC (rules 4, E252 12-14, the fourth cycle's no. 2 DELAY_THROWGATE: R51-40 = R51D-4, r51_result_D 3: 78E360 gives the body its damage
/// only while +0x471 bit 0 (counted dead) is not set, then calls 778D00 when it still is not set or the record's push (+0x58) is above 0
/// (78E3A1-78E3D6, BE8B30 = 0.0), E2; 778D00 asks the push, +0x5C and the physics, the heavy branch (7175A0) and RESIST_KNOCKBACK, no
/// container, air nor dead gate, E1) under DELAY_RECORD, GGC_RA3_DELAY_THROWGATE_OLD not 1: a recorded throw at its frame throws one dead
/// (the record's own damage too) as any other (ShockEffect::ra3ThrowRecorded); without physics none, as before. (E274 12-18, R52-45 =
/// R52A-40, 771430-7714A0, E2: 771420 does not throw riders of a non-HORDE outermost container either -- promoted final, Red Alert 3 has no
/// HORDE)
static Bool ra3DelayThrowGateOn()
{
	if (!WeaponEffect::ra3DelayRecordOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DELAY_THROWGATE_OLD");
	return !(old != nullptr && old[0] == '1');
}

// --- Shock: Red Alert 3 MetaImpactNugget: a shock wave that throws infantry down -------------------------
class ShockEffect : public WeaponEffect
{
public:
	Real m_amount = 0;            ///< the push at the centre, distance a second
	Real m_radius = 0;
	Real m_taperOff = 0;          ///< what is left of the push at the edge, a fraction (Red Alert 3's ShockWaveTaperOff)
	Real m_arc = 360;
	Bool m_arcInverted = FALSE;
	Real m_zMult = 1;             ///< the upward push, times the outward one
	Bool m_skipStunned = FALSE;   ///< not those already thrown down (ForbiddenTargetModelCondition STUNNED...)
	// (E252 12-14, R51-05 = R51A-20, r51_result_A-cont 4-2 (d): 7CE130 / 7D64E0 / 757A10, the parser 42B3C8 / 42B21D / 42B320, E2) the
	// original's thrown one lies, once landed, Rand_rangeInt(trunc(ShockStunnedTimeLow x k), trunc(High x k)) (a logic draw) when Low != High,
	// else trunc(Low x k), then gets up trunc(ShockStandingTime x k), k = frames a millisecond: the victim's PhysicsBehavior data, 1 s / 1 s /
	// 1.5 s, which no Red Alert 3 data changes: 15 lying (no draw), 22 getting up = ours below (E2 now; the comment only). Its direct
	// knock-down (757A10: lying ShockStandingTime, 22) is 778D00's heavy branch (ShockwaveResistance >= 100 with the record's +0x7C, 7175A0 ->
	// 7DF6C0, E1): ours throws none of those (apply's ShockwaveResistance gate below), so none lies 22 there: round 52's question
	UnsignedInt m_stunTime = LOGICFRAMES_PER_SECOND;            ///< lying, once landed (Red Alert 3 ShockStunnedTime: 1 s)
	UnsignedInt m_standTime = LOGICFRAMES_PER_SECOND * 3 / 2;   ///< getting up (ShockStandingTime: 1.5 s)
	WeaponObjectFilter m_filter;
	WeaponObjectFilter m_killFilter;   ///< (rules 4, E145 12-04, K-3) KillObjectFilter: those it kills, not throws (the data: none)

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount",      INI::parseReal,                 nullptr, offsetof( ShockEffect, m_amount ) },
			{ "Radius",      INI::parseReal,                 nullptr, offsetof( ShockEffect, m_radius ) },
			{ "TaperOff",    INI::parseReal,                 nullptr, offsetof( ShockEffect, m_taperOff ) },
			{ "Arc",         INI::parseReal,                 nullptr, offsetof( ShockEffect, m_arc ) },
			{ "ArcInverted", INI::parseBool,                 nullptr, offsetof( ShockEffect, m_arcInverted ) },
			{ "ZMult",       INI::parseReal,                 nullptr, offsetof( ShockEffect, m_zMult ) },
			{ "SkipStunned", INI::parseBool,                 nullptr, offsetof( ShockEffect, m_skipStunned ) },
			{ "StunTime",    INI::parseDurationUnsignedInt,  nullptr, offsetof( ShockEffect, m_stunTime ) },
			{ "StandTime",   INI::parseDurationUnsignedInt,  nullptr, offsetof( ShockEffect, m_standTime ) },
			{ "Filter",      parseFilter,                    nullptr, offsetof( ShockEffect, m_filter ) },
			{ "KillFilter",  parseFilter,                    nullptr, offsetof( ShockEffect, m_killFilter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Shock"; }
	virtual Bool ra3FixesVictims() const override { return TRUE; }	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS)
	virtual Bool ra3RecordsWhole() const override { return TRUE; }	// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD)
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }

	/// OpenCNC (rules 4, E154 12-05, the package 10 B4: NUG-11 / R44C-14; 7BEF50, E1 + E2: [CB1660] = 2 pi) whether its arc takes the
	/// victim: the vertex where it hit, the axis from the shooter to there (on it: the shooter's facing, "its X axis"), the half angle
	/// Arc (ours before: the whole arc about the shooter's facing): Arc 0.99 of a turn or more, the victim on the hit point (1e-4), or
	/// dot(the axis, the hit -> the victim) >= cos(Arc); ArcInverted the other way. STAND-IN: the shooter is forEachVictim's source
	/// (the record's +24 source: a warhead's projectile, E0)
	/// (E258 12-14: R51-61 = R51E-96 / -97, 7B0420 fills +4 with the producer, 0 for the Final Squadron's planes, then the Bezier module's
	/// launcher, a ProjectileSelf flyer itself, E2 + E1; R51TE-9, the kamikaze's +4 the plane, 10 / 10, E3: our source, the plane, the
	/// original's; made final for it, the comment only; another warhead's source still E0)
	Bool ra3ArcTakes(const Object *victim, const Object *source, const Coord3D *at) const
	{
		const Real arc = m_arc * PI / 180.0f;
		if (at == nullptr || arc >= 0.99f * 2.0f * PI)
			return TRUE;
		// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 SHOCK_ARC_SELF: R52-24 = R52B-22, E2 + E3) the source a ProjectileSelf
		// flyer going off (the Final Squadron's plane): the vertex is the flyer's own place, on a unit as at a place, so the axis is
		// its nose (below: the two the same -> ra3SourceXAxis). (R52B-21: 7B08D0 writes the nose from the step before, P(k-1) - P(k-2);
		// ours the last step's, a frame's bend apart, nothing on the straight dive: E258-D6's "the setter E0" closed, STAND-IN for
		// that one frame.) STAND-IN: the victims are still asked about where it hit (the record's +8 as the query's centre not
		// changed here). GGC_RA3_SHOCK_ARC_SELF_OLD=1: the vertex where it hit, as before
		if (source != nullptr && RA3BezierProjectileUpdate::isDetonating() && RA3BezierProjectileUpdate::of(source) != nullptr && ra3ShockArcSelfOn())
			at = source->getPosition();
		const Real vx = victim->getPosition()->x - at->x, vy = victim->getPosition()->y - at->y, vz = victim->getPosition()->z - at->z;
		const Real v2 = vx * vx + vy * vy + vz * vz;
		if (v2 <= 1e-4f)
			return TRUE;
		Real ux = 0.0f, uy = 0.0f, uz = 0.0f, u2 = 0.0f;
		if (source != nullptr)
		{
			ux = at->x - source->getPosition()->x;
			uy = at->y - source->getPosition()->y;
			uz = at->z - source->getPosition()->z;
			u2 = ux * ux + uy * uy + uz * uz;
		}
		// OpenCNC (rules 4, E258 12-14, SHOCK_ARC_AXIS under SHOCK_ARC: R51-61, E1) on the hit: the source's 3-D X axis (ra3SourceXAxis), not
		// its 2-D facing. GGC_RA3_SHOCK_ARC_AXIS_OLD=1: the 2-D facing, as before
		Coord3D ra3Axis;
		if (u2 <= 1e-8f && ra3ShockArcAxisOn() && ra3SourceXAxis(source, ra3Axis))
		{
			ux = ra3Axis.x;
			uy = ra3Axis.y;
			uz = ra3Axis.z;
			u2 = 1.0f;
		}
		else if (u2 <= 1e-8f)
		{
			const Coord3D *f = source != nullptr ? source->getUnitDirectionVector2D() : victim->getUnitDirectionVector2D();
			ux = f->x;
			uy = f->y;
			uz = 0.0f;
			u2 = 1.0f;
		}
		const Bool in = (ux * vx + uy * vy + uz * vz) >= sqrtf(u2 * v2) * DETMATH_cosf(arc);
		return m_arcInverted ? !in : in;
	}

	/// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 78E360 hands the record to the body, then 778D00 throws it with what the
	/// hit fixed, E1) the throw fixed at the hit, now: its way (infantry turns back to it, K-4) and velocity; then down, lying and getting up
	/// as apply's (its tail, kept alike). One without physics now is not thrown (778D00, E1). (E252 12-14, DELAY_THROWGATE: R51-40, 78E360 E2 +
	/// 778D00 E1) one dead is (ra3DelayThrowGateOn; =1: not, the HEAD's STAND-IN). STAND-IN: one inside something now is not (771420 with
	/// a rider E0; ours launches none)
	void ra3ThrowRecorded(Object *victim, const RA3FixedVictim &r) const
	{
		PhysicsBehavior *physics = victim->getPhysics();
		const Bool ra3ThrowAll = ra3DelayThrowGateOn();	// (E252 12-14, DELAY_THROWGATE)
		if (physics == nullptr || victim->getContainedBy() != nullptr || (!ra3ThrowAll && victim->isEffectivelyDead()))
			return;
		if (ra3DelayRecordLog() && victim->isEffectivelyDead())	// (E252: prints only)
			fprintf(stderr, "[delayrec] f%u throw %s %u: dead, thrown all the same (DELAY_THROWGATE)\n", TheGameLogic->getFrame(),
				victim->getTemplate()->getName().str(), (unsigned)victim->getID());
		if (victim->isKindOf(KINDOF_INFANTRY) && ra3ShockFaceOn())
			victim->setOrientation(atan2f(-r.wayY, -r.wayX));
		Coord3D v = r.vel;
		UnsignedInt flight = 0;
		RA3PhysicsBehavior *ra3Phys = RA3PhysicsBehavior::of(victim);
		if (r.ballistic && ra3Phys != nullptr)
		{
			ra3Phys->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
			flight = ra3Phys->ra3FlightFramesLeft();
		}
		else
		{
			physics->addVelocityTo(&v);
			Coord3D none;
			none.zero();
			physics->applyForce(&none);   // (wakes it)
			physics->setAllowToFall(TRUE);
			const Real gravity = fabsf(TheGlobalData->m_gravity);
			flight = gravity > 0.0f && v.z > 0.0f ? (UnsignedInt)ceilf(2.0f * v.z / gravity) : 0;
		}
		// (apply's tail: flailing, then StunTime lying and StandTime getting up)
		physics->setStunned(TRUE);
		victim->clearModelConditionState(MODELCONDITION_STUNNED);
		victim->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		const UnsignedInt until = TheGameLogic->getFrame() + flight + m_stunTime + m_standTime;
		const Bool wasDisabled = victim->isDisabled();
		if (!Object::ra3KnockNoDisableOn() && victim->getDisabledUntil(DISABLED_PARALYZED) < until)
			victim->setDisabledUntil(DISABLED_PARALYZED, until);
		victim->setRA3StandUpFrame(until > m_standTime ? until - m_standTime : until);
		victim->setRA3KnockdownUntil(until);
		if (ra3DelayRecordLog())
			fprintf(stderr, "[delayrec] f%u throw %s %u: velocity %.3f %.3f %.3f (fixed at the hit)%s, in the air %u, up at %u\n",
				TheGameLogic->getFrame(), victim->getTemplate()->getName().str(), (unsigned)victim->getID(), v.x, v.y, v.z,
				r.ballistic ? " along its curve" : "", flight, until);
		if (!wasDisabled && victim->getDrawable())
			victim->getDrawable()->clearTintStatus(TINT_STATUS_DISABLED);
	}

	virtual void apply(const WeaponHit &hit) const override
	{
		// OpenCNC (rules 4, E154 12-05, the package 10 B4: NUG-11) the arc as the original's (ra3ArcTakes) under GGC_RA3_SHOCK_ARC_OLD's
		// new way: none asked of forEachVictim then
		const Bool ra3ArcOn = ra3ShockArcOn();
		// OpenCNC (rules 4, E244 12-13, the third cycle's group 2 no. 19 SHOCK_CENTRE: t50e K = R50T-1 / R50T-2, E3: the King Oni's three rushes
		// threw the 10 within 68.9 of it, not the 17 within 75 of the target but 79-116 from it; 7BEF50 queries about one centre, the record's
		// +8, E1) the victims about the place of the shooter firing straight at a unit (the King Oni's rush weapon: the data's one in
		// skirmish), not about where it hit (forEachVictim, RA3VictimCentreScope: only where the two differ); a projectile's warhead (its
		// source the projectile there), a weapon centred on its shooter and a shot at a place as before. STAND-IN: why the record's +8 is
		// the shooter's place E0 (R51); a shot at a place (none in the data: Yuriko's blast is fired at her own place) left as it was.
		// GGC_RA3_SHOCK_CENTRE_OLD=1: about where it hit, as before
		const Object *ra3Shooter = ra3ShockCentreOn() && !hit.isProjectileDetonation && hit.victimID != INVALID_ID
			? TheGameLogic->findObjectByID(hit.sourceID) : nullptr;
		// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SHOCK_QUERY: R51-68 = R51C-68-3, E2: 790F30 leaves +8 0, 7BEEF0 puts the target's
		// place there and 7BEF50 queries about it (kind 3, ShockWaveRadius), each candidate then through 79C240: its centre within
		// ShockWaveRadius of the record's +0xC projectile, else its +4 shooter, in 3-D (79C29D-79C2CA); t50e K's E3 = the two circles' meet,
		// the overview's section 6) the victims about where it hit by SPHERE (RA3VictimQueryScope), each then within the radius of the
		// shooter's centre in 3-D (the callback): E244-D1's "about the shooter" made the two circles, E244-D2's CENTER_3D (the shooter's
		// circle) final. STAND-IN: kind 3's dz with the geometry's +0x20 as our sphere's centre (R51-44, its name E0); the shooter's place as
		// it is now (790F30's +4 the shooter itself). GGC_RA3_SHOCK_QUERY_OLD=1: about the shooter alone, as SHOCK_CENTRE before
		const Bool ra3Query = ra3Shooter != nullptr && !ra3Shooter->isKindOf(KINDOF_PROJECTILE) && ra3ShockQueryOn();
		const RA3VictimCentreScope ra3Centre(!ra3Query && ra3Shooter != nullptr && !ra3Shooter->isKindOf(KINDOF_PROJECTILE) ? ra3Shooter->getPosition() : nullptr);
		const RA3VictimQueryScope ra3QueryScope(ra3Query);
		Coord3D ra3ShooterAt;
		ra3ShooterAt.zero();
		if (ra3Query)
			ra3ShooterAt = *ra3Shooter->getPosition();
		forEachVictim(hit, m_radius, m_filter, ra3ArcOn ? 360.0f : m_arc, ra3ArcOn ? FALSE : m_arcInverted,
		              [&](Object *victim, Real dist, Object *source, ObjectID, const Coord3D *pos)
		{
			// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 742E30 fills the throw at the hit, 778D00 throws at the frame, E1) a
			// record handed on: only its throw now (refused or killed at the hit: nothing)
			if (const RA3FixedVictim *play = ra3TakePlaying())
			{
				if (play->rec == RA3FixedVictim::REC_THROW)
					ra3ThrowRecorded(victim, *play);
				return;
			}
			// OpenCNC (rules 4, E258 12-14, SHOCK_QUERY: 79C240, E2) within ShockWaveRadius of the shooter's centre in 3-D, or not taken
			if (ra3Query)
			{
				const Real qx = victim->getPosition()->x - ra3ShooterAt.x, qy = victim->getPosition()->y - ra3ShooterAt.y;
				const Real qz = victim->getPosition()->z - ra3ShooterAt.z;
				const Bool ra3Out = qx * qx + qy * qy + qz * qz > m_radius * m_radius;
				if (ra3ShockCentreLog())
					fprintf(stderr, "[shockcentre] f%u %s %u: %.1f from its shooter: %s (SHOCK_QUERY)\n", TheGameLogic->getFrame(),
						victim->getTemplate()->getName().str(), (unsigned)victim->getID(), sqrtf(qx * qx + qy * qy + qz * qz), ra3Out ? "out" : "in");
				if (ra3Out)
					return;
			}
			if (ra3ArcOn && !ra3ArcTakes(victim, source, pos))	// (rules 4, E154 12-05, B4: NUG-11; 7BEF50)
				return;
			// OpenCNC (rules 4, E145 12-04, the weapon package one: K-3; R46B-7, r44 C 8.11: 7ADC50 E1) first its KillObjectFilter (the
			// data: none): one that passes it (against the source's player) is killed (79EA50: UNRESISTABLE, NORMAL), not thrown; then
			// RESIST_KNOCKBACK (attribute 10; the data: none) on it draws Rand(0, 0.999) (600B10): r or less, not thrown.
			// GGC_RA3_SHOCK_RESIST_OLD=1: neither
			const Bool ra3ResistOn = ra3ShockResistOn();
			Real ra3Resist = 0.0f;
			if (ra3ResistOn)
			{
				if (m_killFilter.isSet() && source != nullptr && m_killFilter.matches(victim, source))
				{
					// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 7ADC50 kills it at the hit, not delayed, E1) being recorded: killed
					// at the hit, after the records (DelayedEffect::ra3FixVictimsNow; STAND-IN: 7ADC50 in its loop)
					if (RA3FixedVictim *rec = ra3RecordingNow())
					{
						rec->rec = RA3FixedVictim::REC_KILL;
						return;
					}
					if (!victim->isEffectivelyDead())
						victim->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
					return;
				}
				Real fold = 0.0f;
				if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(victim))
					if (pool->fold(RA3_RESIST_KNOCKBACK, fold))
					{
						ra3Resist = fold;
						if (GameLogicRandomValueReal(0.0f, 0.999f) <= ra3Resist)
							return;
					}
			}
			// infantry is thrown; vehicles and buildings stand (what flies, the dead and projectiles too)
			// OpenCNC (rules 4, E145 12-04, the weapon package one: K-1; R46B-6: 778D00 / 771420 do not look at INFANTRY, E1; the user's
			// test in the original 12-01, E3: vehicles are thrown) any kind it reaches (its filters say whom: the King Oni's blows only
			// infantry, the magnetic singularity no infantry nor aircraft) is thrown the same way: only an aircraft off the ground and
			// one inside something stand (and, ours, projectiles and the dead). Nor (STAND-IN, round 47's question) a building (ours
			// have physics: the shotguns' blasts threw the barracks and the power plant of debris_t22g2; the original's t22g-2, E3: the
			// buildings broke and their debris lay as with infantry only thrown) nor KindOf UNATTACKABLE / INERT (the query's, E0 for
			// MetaImpact's own 7BEF50: as the DamageNugget's blast 7BE8D0 / 9970F0, E1). GGC_RA3_SHOCK_KINDS_OLD=1: infantry only
			if (ra3ShockKindsOn())
			{
				if ((victim->isKindOf(KINDOF_AIRCRAFT) && (victim->isAirborneTarget() || victim->isSignificantlyAboveTerrain())) ||
					victim->getContainedBy() != nullptr || victim->isKindOf(KINDOF_PROJECTILE) || victim->isEffectivelyDead() ||
					victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
					return;
			}
			else if (!victim->isKindOf(KINDOF_INFANTRY) || victim->isAirborneTarget() || victim->isKindOf(KINDOF_PROJECTILE) ||
				victim->isEffectivelyDead())
				return;
			PhysicsBehavior *physics = victim->getPhysics();
			if (!physics)
				return;
			// ForbiddenTargetModelCondition STUNNED_FLAILING (the Peacekeeper's shotgun, the King Oni): not one in the air,
			// being thrown. (test9) The original throws one lying down or getting up again (test9.3: hit again 21 frames
			// after the first, while getting up); GGC_RA3_SHOCK_RESTUN_OLD=1: none already down, as before
			const Bool restunOld = GGC_LOGIC_ENV("GGC_RA3_SHOCK_RESTUN_OLD") && GGC_LOGIC_ENV("GGC_RA3_SHOCK_RESTUN_OLD")[0] == '1';
			if (m_skipStunned && restunOld && (physics->getIsStunned() || victim->isDisabledByType(DISABLED_PARALYZED)))
				return;
			RA3PhysicsBehavior *ra3Phys = RA3PhysicsBehavior::of(victim);
			if (m_skipStunned && !restunOld &&
			    ((ra3Phys && ra3Phys->ra3InFlight()) || (physics->getIsStunned() && victim->isSignificantlyAboveTerrain())))
				return;
			// OpenCNC (rules 4, E145 12-04: K-3; r45 C 8.3-2 / 3: 778D00 E1, the GameObject's +0xE0) ShockwaveResistance 100 or more
			// (its own or its container's: the repair drones' 120) not thrown; RESIST_KNOCKBACK r 1 or more: not either.
			// (Playtest-19 #38, GGC_RA3_SHOCK_RESIST_THRESHOLD_OLD: IDA 0x0079C240 line 37, E1 + E2) MetaImpactWeaponNugget::testTarget
			// also rejects any victim whose ShockwaveResistance (+224) > ShockWaveAmount (+40) (e.g. BaseVehicle 90 > Bomb 50..89).
			if (ra3ResistOn && (ra3ShockResistanceOf(victim) >= 100.0f || ra3Resist >= 1.0f ||
				(victim->getContainedBy() != nullptr && ra3ShockResistanceOf(victim->getContainedBy()) >= 100.0f)))
				return;
			const char *shockThreshOld = GGC_LOGIC_ENV("GGC_RA3_SHOCK_RESIST_THRESHOLD_OLD");
			if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			    !(shockThreshOld != nullptr && shockThreshOld[0] == '1') &&
			    (ra3ShockResistanceOf(victim) > m_amount ||
			     (victim->getContainedBy() != nullptr && ra3ShockResistanceOf(victim->getContainedBy()) > m_amount)))
				return;
			// OpenCNC (rules 4, E145 12-04, the weapon package one: K-2; R46B-5: 7ADC50 / 742E30 E1) the taper's distance and the
			// push's way from its source (the firing Weapon's owner: a weapon of the shooter's own its shooter as it is now, a
			// projectile's warhead the projectile at its detonation, a death / collision / ability weapon's its object), not from where
			// it hit: they differ for a weapon fired straight that does not hit at the shooter (the King Oni's rush, Yuriko's blast at
			// a target), the distance then the positions' (778D00) and the taper without its lower bound (push <= 0: nothing; (E244 12-13,
			// R50T-1, t50e K, E3) made final: no pull in the original, its victims within ShockWaveRadius of the source (SHOCK_CENTRE), the
			// taper TaperOff or more; ours meets push <= 0 only about where it hit, GGC_RA3_SHOCK_CENTRE_OLD=1). Where the source is
			// where it hit (shotguns, warheads, death weapons) as before. Without the source (gone): from the hit (STAND-IN: the
			// original's 7ADC50 throws none then, but ours runs a delayed throw later, the source maybe gone by then).
			// GGC_RA3_SHOCK_SOURCE_OLD=1: from the hit, as before
			const Coord3D *from = pos;
			Bool fromSource = FALSE;
			if (source != nullptr && source != victim && ra3ShockSourceOn())
			{
				const Coord3D *sp = source->getPosition();
				if (sp->x != pos->x || sp->y != pos->y || sp->z != pos->z)
				{
					const Real sx = victim->getPosition()->x - sp->x, sy = victim->getPosition()->y - sp->y, sz = victim->getPosition()->z - sp->z;
					dist = sqrtf(sx * sx + sy * sy + sz * sz);
					from = sp;
					fromSource = TRUE;
				}
			}
			// as the engine's shock waves: weaker towards the edge, down to TaperOff. (P2, the ballistic flight: 778D00's
			// min(1, 1 - dist / Radius + TaperOff))
			const Bool ballistic = ra3Phys != nullptr && RA3PhysicsBehavior::ra3Ballistic(victim);
			Real f = m_radius > 0.0f ? dist / m_radius : 0.0f;
			f = f > 1.0f ? 1.0f : f;
			Real taper = 1.0f - f * (1.0f - m_taperOff);
			if (ballistic)
			{
				taper = 1.0f - f + m_taperOff;
				if (fromSource)	// (E145 12-04, K-2: 778D00's min(1, 1 - dist / Radius + TaperOff), no lower bound)
					taper = 1.0f - (m_radius > 0.0f ? dist / m_radius : 0.0f) + m_taperOff;
				taper = taper > 1.0f ? 1.0f : taper;
			}
			if (ra3ResistOn && ra3Resist > 0.0f)
				taper *= 1.0f - ra3Resist;	// (E145 12-04, K-3: 778D00's (1 - r) x strength x taper)
			const Real push = m_amount * taper / LOGICFRAMES_PER_SECOND;
			if (push <= 0.0f)
				return;
			// away from where it hit (from the shooter when it hit there: shotguns), else the way the shooter faces
			Real dx = victim->getPosition()->x - pos->x, dy = victim->getPosition()->y - pos->y;
			if (fromSource)	// (E145 12-04, K-2) away from its source
			{
				dx = victim->getPosition()->x - from->x;
				dy = victim->getPosition()->y - from->y;
			}
			Real len = sqrtf(dx * dx + dy * dy);
			if (len < 0.01f && source && source != victim)
			{
				dx = victim->getPosition()->x - source->getPosition()->x;
				dy = victim->getPosition()->y - source->getPosition()->y;
				len = sqrtf(dx * dx + dy * dy);
			}
			if (len < 0.01f)
			{
				const Coord3D *facing = source ? source->getUnitDirectionVector2D() : victim->getUnitDirectionVector2D();
				dx = facing->x;
				dy = facing->y;
				len = 1.0f;
			}
			// OpenCNC (rules 4, E145 12-04, the weapon package one: K-4; r45 C 8.3-4: 778D00 E1) infantry turns to face where it is
			// thrown from before it is thrown (atan2 of the way back); a vehicle does not. GGC_RA3_SHOCK_FACE_OLD=1: not
			// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD) not while recorded at the hit (its way kept: it turns when thrown)
			if (victim->isKindOf(KINDOF_INFANTRY) && ra3ShockFaceOn() && ra3RecordingNow() == nullptr)
				victim->setOrientation(atan2f(-dy, -dx));
			if (ra3ShockLog())
				fprintf(stderr, "[ra3effects]   shock %s %u from %s %u%s: dist %.2f taper %.3f push %.3f r %.2f\n", victim->getTemplate()->getName().str(),
				  (unsigned)victim->getID(), source ? source->getTemplate()->getName().str() : "(none)", source ? (unsigned)source->getID() : 0u,
				  fromSource ? " (its place)" : "", dist, taper, push, ra3Resist);
			Coord3D v;
			v.x = dx / len * push;
			v.y = dy / len * push;
			v.z = push * m_zMult;
			UnsignedInt flight = 0;
			if (ballistic)
			{
				// (P2, 778D00 -> 771420: claude/P2弹道运动规格.md §2) along the curve its velocity makes: v the push along the
				// way from where it hit to its middle (742E30: half its height up), the upward part times ZMult; no random
				// heading. Its flight's length is known: down for that, then lying and getting up
				const Real mid = victim->getPosition()->z + victim->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
				Real fromZ = pos->z;
				const Real hx = victim->getPosition()->x - pos->x, hy = victim->getPosition()->y - pos->y;
				if (hx * hx + hy * hy < 0.0001f)
					fromZ = source && source != victim ? source->getPosition()->z + source->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f : mid;
				if (fromSource)
					fromZ = from->z;	// (E145 12-04, K-2: its middle less the source's position)
				const Real dz = mid - fromZ;
				const Real len3 = sqrtf(len * len + dz * dz);
				v.x = dx / len3 * push;
				v.y = dy / len3 * push;
				v.z = m_zMult * (dz / len3 * push);
				// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 742E30's way, height and speed at the hit, E1) being recorded: the
				// throw kept (ShockEffect::ra3ThrowRecorded at the frame)
				if (RA3FixedVictim *rec = ra3RecordingNow())
				{
					rec->rec = RA3FixedVictim::REC_THROW;
					rec->vel = v;
					rec->wayX = dx;
					rec->wayY = dy;
					rec->ballistic = TRUE;
					return;
				}
				ra3Phys->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
				flight = ra3Phys->ra3FlightFramesLeft();
			}
			else
			{
				// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 742E30's way, height and speed at the hit, E1) being recorded: the
				// throw kept (ShockEffect::ra3ThrowRecorded at the frame)
				if (RA3FixedVictim *rec = ra3RecordingNow())
				{
					rec->rec = RA3FixedVictim::REC_THROW;
					rec->vel = v;
					rec->wayX = dx;
					rec->wayY = dy;
					rec->ballistic = FALSE;
					return;
				}
				physics->addVelocityTo(&v);
				Coord3D none;
				none.zero();
				physics->applyForce(&none);   // (wakes it)
				physics->setAllowToFall(TRUE);
			}
			physics->setStunned(TRUE);
			// (test9) thrown again while lying or getting up: flailing again, the rest of before gone
			victim->clearModelConditionState(MODELCONDITION_STUNNED);
			victim->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
			victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			// down for the flight, StunTime lying and StandTime getting up: it does nothing (moves, fights) meanwhile
			const Real gravity = fabsf(TheGlobalData->m_gravity);
			if (!ballistic)
				flight = gravity > 0.0f && v.z > 0.0f ? (UnsignedInt)ceilf(2.0f * v.z / gravity) : 0;
			const UnsignedInt until = TheGameLogic->getFrame() + flight + m_stunTime + m_standTime;
			const Bool wasDisabled = victim->isDisabled();
			// OpenCNC (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE; R49-10: the original's knock-down puts no disable,
			// its look only, E1 + E2 + E3) no PARALYZED: its commands run meanwhile, its AI runs once it is down (not in the air:
			// ra3InFlightNow), its powers are not paused, no status 145; the look on its own frames (Object::checkDisabledStatus).
			// GGC_RA3_KNOCKDOWN_NODISABLE_OLD=1: PARALYZED till it is up, as before
			// (E252 12-14, R51-05 = R51A-17 / -18, 759DF0 / 7A9870, E2: but no fire request while it is thrown or lies, and its AI's machine not
			// updated once it is down: Object::ra3KnockHoldsFire / ra3KnockFreezesAi, GGC_RA3_KNOCK_NOFIRE_OLD / GGC_RA3_KNOCK_AI_FREEZE_OLD)
			if (!Object::ra3KnockNoDisableOn() && victim->getDisabledUntil(DISABLED_PARALYZED) < until)
				victim->setDisabledUntil(DISABLED_PARALYZED, until);
			// (R5.7) it lies there until it gets up for StandTime (STUNNED, then STUNNED_STANDING_UP)
			victim->setRA3StandUpFrame(until > m_standTime ? until - m_standTime : until);
			victim->setRA3KnockdownUntil(until);
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
				ai->ra3KnockWake();	// (E274 12-18, KNOCK_AI_WAKE: R52A-14 = R52-06, 778D00 -> 6EF560, E2)
			if (getenv("GGC_RA3_KNOCK_LOG") != nullptr && getenv("GGC_RA3_KNOCK_LOG")[0] == '1')	// (E226 12-11: prints only)
				fprintf(stderr, "[ra3knock] frame %u %s %u: knocked down: in the air %u, standing up from %u, up at %u%s\n",
					TheGameLogic->getFrame(), victim->getTemplate()->getName().str(), (unsigned)victim->getID(), flight,
					victim->getRA3StandUpFrame(), until, Object::ra3KnockNoDisableOn() ? " (no disable)" : " (PARALYZED)");
			// (not darkened as when paralysed by other means)
			if (!wasDisabled && victim->getDrawable())
				victim->getDrawable()->clearTintStatus(TINT_STATUS_DISABLED);
		});
	}
};

// --- Paralyze: Red Alert 3 ParalyzeNugget: disabled for a while (or no longer) --------------------------
class ParalyzeEffect : public WeaponEffect
{
public:
	Real m_radius = 0;
	Real m_arc = 360;
	UnsignedInt m_duration = 0;    ///< logic frames
	static const Int kTypeTemporarilyBusy = -2;
	Int m_type = -1;               ///< DisabledType (EMP, PARALYZED, UNMANNED, HELD), kTypeTemporarilyBusy (-2), or -1 none
	Int m_remove = -1;             ///< the DisabledType (or kTypeTemporarilyBusy) it ends instead
	const FXList *m_fx = nullptr;  ///< on each one it paralyses
	WeaponObjectFilter m_filter;
	Int m_ra3DurationFrames = -1;	///< OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES) RA3DurationFrames: trunc(15 x s) (7CFA60); -1 none
	Bool m_onlyAffectOwner = FALSE;	///< OpenCNC (Uprising RU1-12, Grinder): ParalyzeNugget OnlyAffectOwnerWhenTriggered="true"
	/// (8f-1: NUGGET_FRAMES) its frames: RA3DurationFrames under the new way, else Duration's (its milliseconds rounded up)
	UnsignedInt ra3Duration() const { return m_ra3DurationFrames >= 0 && ra3NuggetFramesOn() ? (UnsignedInt)m_ra3DurationFrames : m_duration; }

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	/// EMP or DISABLED_EMP, ...; NONE
	static void parseType(INI *ini, void *instance, void *store, const void *)
	{
		const char *token = ini->getNextToken();
		Int bit = -1;
		if (stricmp(token, "TEMPORARILY_BUSY") == 0)
		{
			*static_cast<Int *>(store) = kTypeTemporarilyBusy;
			return;
		}
		if (stricmp(token, "NONE") != 0)
		{
			bit = DisabledMaskType::getSingleBitFromName(token);
			if (bit < 0)
			{
				AsciiString full;
				full.format("DISABLED_%s", token);
				bit = DisabledMaskType::getSingleBitFromName(full.str());
			}
			if (bit < 0)
				DEBUG_CRASH(("unknown disabled type '%s'", token));
		}
		*static_cast<Int *>(store) = bit;
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",   INI::parseReal,                nullptr, offsetof( ParalyzeEffect, m_radius ) },
			{ "Arc",      INI::parseReal,                nullptr, offsetof( ParalyzeEffect, m_arc ) },
			{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof( ParalyzeEffect, m_duration ) },
			{ "Type",     parseType,                     nullptr, offsetof( ParalyzeEffect, m_type ) },
			{ "Remove",   parseType,                     nullptr, offsetof( ParalyzeEffect, m_remove ) },
			{ "FX",       INI::parseFXList,              nullptr, offsetof( ParalyzeEffect, m_fx ) },
			{ "Filter",   parseFilter,                   nullptr, offsetof( ParalyzeEffect, m_filter ) },
			{ "RA3DurationFrames", INI::parseInt,  nullptr, offsetof( ParalyzeEffect, m_ra3DurationFrames ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
			{ "OnlyAffectOwner", INI::parseBool,   nullptr, offsetof( ParalyzeEffect, m_onlyAffectOwner ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Paralyze"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }

	virtual void apply(const WeaponHit &hit) const override
	{
		auto applyTo = [&](Object *victim)
		{
			if (!victim || victim->isEffectivelyDead())
				return;
			if (m_remove == kTypeTemporarilyBusy)
			{
				if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
					ai->ra3ClearFreeze();
			}
			else if (m_remove >= 0 && victim->isDisabledByType((DisabledType)m_remove))
				victim->clearDisabled((DisabledType)m_remove);
			if (m_type == kTypeTemporarilyBusy)
			{
				const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				const char *busyOld = GGC_LOGIC_ENV("GGC_RAU_PARALYZE_BUSY_OLD");
				if (!(compatOld && compatOld[0] == '1') && !(busyOld && busyOld[0] == '1') && ra3Duration() > 0)
				{
					const UnsignedInt until = TheGameLogic->getFrame() + ra3Duration();
					if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
						ai->ra3StartFreeze(until);
					if (m_fx)
						FXList::doFXObj(m_fx, victim);
				}
				return;
			}
			if (m_type == DISABLED_UNMANNED && m_duration == 0)
			{
				// (R5.9) the pilot sniped (Natasha's pilot snipe): for good, the vehicle empty and neutral, as the
				// engine's sniped vehicles
				if (!victim->isDisabledByType(DISABLED_UNMANNED))
				{
					victim->setDisabled(DISABLED_UNMANNED);
					TheGameLogic->deselectObject(victim, PLAYERMASK_ALL, TRUE);
					if (victim->getAI())
						victim->getAI()->aiIdle(CMD_FROM_AI);
					victim->setTeam(ThePlayerList->getNeutralPlayer()->getDefaultTeam());
				}
				if (m_fx)
					FXList::doFXObj(m_fx, victim);
				return;
			}
			if (m_type < 0 || m_duration == 0)
				return;
			// OpenCNC (rules 4, E92 11-30, AM-12; R42B-22: 7CFA60, E1) an EMP does nothing (no disable, no FX) to one whose
			// RESIST_EMP fold is over 0 (the Nanoswarm Hive's 100 %). GGC_RA3_ATTRMOD_RESIST_EMP_OLD=1: disabled, as before
			if (m_type == DISABLED_EMP && RA3AttributeModifierPool::resistEmpOn())
				if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(victim))
				{
					Real fold = 0.0f;
					if (pool->fold(RA3AttributeModifierPool::RESIST_EMP, fold) && fold > 0.0f)
						return;
				}
			// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; NUG-2, 7CFA60 E1) trunc(15 x DurationSeconds) frames (ra3Duration)
			const UnsignedInt until = TheGameLogic->getFrame() + ra3Duration();
			if (ra3NuggetLog())
				fprintf(stderr, "[nugget] frame %u paralyse %s %u for %u frames\n", TheGameLogic->getFrame(), victim->getTemplate()->getName().str(),
						(unsigned)victim->getID(), ra3Duration());
			if (victim->getDisabledUntil((DisabledType)m_type) < until)
				victim->setDisabledUntil((DisabledType)m_type, until);
			if (m_fx)
				FXList::doFXObj(m_fx, victim);
		};
		if (m_onlyAffectOwner)
		{
			const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
			if (!(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
			{
				Bool triggered = FALSE;
				forEachVictim(hit, m_radius, m_filter, m_arc, FALSE,
				              [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
				{
					if (!victim->isEffectivelyDead())
						triggered = TRUE;
				});
				if (triggered)
					applyTo(TheGameLogic->findObjectByID(hit.sourceID));
			}
			return;
		}
		forEachVictim(hit, m_radius, m_filter, m_arc, FALSE,
		              [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			applyTo(victim);
		});
	}
};

// --- AttributeModifier: Red Alert 3 AttributeModifierNugget: modifiers for a while ------------------------
class AttributeModifierEffect : public WeaponEffect
{
public:
	AsciiString m_modifier;        ///< on each object it reaches (RA3AttributeModifierPool)
	AsciiString m_ownerModifier;   ///< on the shooter, once a hit
	Real m_radius = 0;
	Real m_arc = 360;
	WeaponObjectFilter m_filter;
	Int m_ra3TestType = -1;	///< OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) RA3TestType: its PartitionFilterTestType; -1 none
	Int m_damageFXType = -1;

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Modifier",      INI::parseAsciiString, nullptr, offsetof( AttributeModifierEffect, m_modifier ) },
			{ "OwnerModifier", INI::parseAsciiString, nullptr, offsetof( AttributeModifierEffect, m_ownerModifier ) },
			{ "Radius",        INI::parseReal,        nullptr, offsetof( AttributeModifierEffect, m_radius ) },
			{ "Arc",           INI::parseReal,        nullptr, offsetof( AttributeModifierEffect, m_arc ) },
			{ "Filter",        parseFilter,           nullptr, offsetof( AttributeModifierEffect, m_filter ) },
			{ "RA3TestType",   INI::parseInt,     nullptr, offsetof( AttributeModifierEffect, m_ra3TestType ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
			{ "DamageFXType",  INI::parseInt,     nullptr, offsetof( AttributeModifierEffect, m_damageFXType ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "AttributeModifier"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }

	virtual void apply(const WeaponHit &hit) const override
	{
		Bool any = FALSE;
		RA3VictimTestScope ra3Test(m_ra3TestType);	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) by its test type
		if (m_modifier.isNotEmpty())
			forEachVictim(hit, m_radius, m_filter, m_arc, FALSE,
			              [&](Object *victim, Real, Object *source, ObjectID, const Coord3D *)
			{
				if (victim->isEffectivelyDead())
					return;
				if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(victim))
					any |= pool->add(m_modifier);
				if (m_damageFXType >= 0 && victim->getBodyModule())
				{
					DamageInfo di;
					di.in.m_sourceID = source ? source->getID() : hit.sourceID;
					di.in.m_damageType = DAMAGE_UNRESISTABLE;
					di.in.m_amount = 0.0f;
					di.in.m_ra3DamageFXType = m_damageFXType;
					victim->attemptDamage(&di);
				}
			});
		if (hit.victimID == INVALID_ID && hit.pos != nullptr && m_damageFXType >= 0)
			RA3ActiveBody::playGroundDamageFX(m_damageFXType, 0.0f, TheGameLogic->findObjectByID(hit.sourceID), *hit.pos);
		// the shooter's own (the dog holding on, the drone in the tank): when it reached one
		if (m_ownerModifier.isNotEmpty() && (any || m_modifier.isEmpty()))
			if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(TheGameLogic->findObjectByID(hit.sourceID)))
				pool->add(m_ownerModifier);
	}
};

// --- OCL: Red Alert 3 WeaponOCLNugget: objects made where the shot lands, or at the shooter ---------------
class OCLEffect : public WeaponEffect
{
public:
	AsciiString m_oclName;
	mutable const ObjectCreationList *m_ocl = nullptr;
	Bool m_atTarget = FALSE;   ///< where the shot lands (the target's middle), not at the shooter (Red Alert 3 CREATE_AT_TARGET)
	Bool m_attackVictim = FALSE;   ///< (R6.6) what it makes attacks the shot's victim (ISSUE_ATTACK_AFTER_CREATION)
	Bool m_returnToSource = FALSE; ///< (R6.6) then comes back to the shooter and goes in (RETURN_TO_SOURCE: the carrier's drones)
	/// (R6.7) the victim is the list's primary object (TargetAsPrimaryObject): the objects are its player's, made at it
	Bool m_primaryIsVictim = FALSE;
	Bool m_attachToPrimary = FALSE;   ///< (R6.7) what it makes attaches to the primary object (ATTACH_TO_SOURCE: its AttachUpdate)
	Bool m_ownedBySecondary = FALSE;  ///< (R6.7) ... and is the shooter's (OWNED_BY_SECONDARY_OBJECT)
	Bool m_reflectToSource = FALSE;   ///< (Uprising) CREATE_AT_SOURCE_IF_TARGET_REFLECTS: create at source if victim has REFLECTING

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "OCL",      INI::parseAsciiString, nullptr, offsetof( OCLEffect, m_oclName ) },
			{ "AtTarget", INI::parseBool,        nullptr, offsetof( OCLEffect, m_atTarget ) },
			{ "AttackVictim",   INI::parseBool,  nullptr, offsetof( OCLEffect, m_attackVictim ) },
			{ "ReturnToSource", INI::parseBool,  nullptr, offsetof( OCLEffect, m_returnToSource ) },
			{ "PrimaryIsVictim",  INI::parseBool, nullptr, offsetof( OCLEffect, m_primaryIsVictim ) },
			{ "AttachToPrimary",  INI::parseBool, nullptr, offsetof( OCLEffect, m_attachToPrimary ) },
			{ "OwnedBySecondary", INI::parseBool, nullptr, offsetof( OCLEffect, m_ownedBySecondary ) },
			{ "ReflectToSource",  INI::parseBool, nullptr, offsetof( OCLEffect, m_reflectToSource ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "OCL"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_ocl && TheObjectCreationListStore)
			m_ocl = TheObjectCreationListStore->findObjectCreationList(m_oclName.str());
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!m_ocl || !source)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		const Bool reflectToSource = m_reflectToSource && victim != nullptr && RA3WeaponStatuses::isOn(victim, "REFLECTING");
		// (R6.7) the victim as the primary object: the objects are made at it, for its player
		Object *primary = (m_primaryIsVictim && !reflectToSource) ? victim : source;
		if (!primary)
			return;
		Coord3D pos;
		if (m_primaryIsVictim && !reflectToSource)
			pos = *victim->getPosition();
		else if (!m_atTarget || reflectToSource)
			pos = *source->getPosition();
		else if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), pos);
		else if (hit.pos)
			pos = *hit.pos;
		else
			return;
		// (R6.8) where the shot goes, for the nuggets that make things there wherever the list is made (FlingObject: the
		// Proton Collider's beams thrown at its target from the sky)
		Coord3D target = pos;
		if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		else if (hit.pos)
			target = *hit.pos;
		Object *made = ObjectCreationList::create(m_ocl, primary, &pos, &target, primary->getOrientation());
		if (!made)
			return;
		if (m_ownedBySecondary && primary != source && source->getControllingPlayer())
			made->setTeam(source->getControllingPlayer()->getDefaultTeam());
		if (m_attachToPrimary)
			if (RA3AttachUpdate *attach = RA3AttachUpdate::of(made))
				attach->attachTo(primary);
		// what it makes earns its maker experience (Red Alert 3's PASS_EXPERIENCE_TO_PRODUCER)
		if (ExperienceTracker *xp = made->getExperienceTracker())
			xp->setExperienceSink(creditOf(source, hit.sourceID));
		// (R6.6) told to attack the victim (or where the shot went), then to come back (the Aircraft carrier's drones:
		// aircraft, which take the attack at their first update, when their weapons are there)
		if (AIUpdateInterface *ai = made->getAI())
		{
			if (RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI(ai))
			{
				if (m_returnToSource)
					jet->ra3SetReturnTo(source->getID());
				if (m_attackVictim)
				{
					Coord3D at = pos;
					if (victim)
						at = *victim->getPosition();
					else if (hit.pos)
						at = *hit.pos;
					const AIUpdateInterface *sourceAI = source->getAI();
					jet->ra3SetAttackAfterCreation(victim ? victim->getID() : INVALID_ID, at,
					                               sourceAI ? sourceAI->getLastCommandSource() : CMD_FROM_AI);
				}
			}
		}
		// a Prism node does not fire again at what the shot hit
		if (victim)
			if (RA3WeaponScatterEffectUpdate *scatter = RA3WeaponScatterEffectUpdate::of(made))
				scatter->setExcluded(victim->getID());
	}
};

// --- FireOnObjects: Red Alert 3's FireOnObjectsNugget: another weapon fired at each object around (R6.7: the player powers
// that do something to every unit in an area: Emperor's Rage, Point Defense Drones, Production Kickbacks) ------------------
class FireOnObjectsEffect : public WeaponEffect
{
public:
	Real m_radius = 0.0f;
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	WeaponObjectFilter m_filter;
	Bool m_aliveOnly = TRUE;   ///< (VictimMustBeAlive)
	Bool m_fireOnVictimObject = TRUE; ///< (Phase 1B-2: FireOnObjectsNugget::FireOnVictimObject, 0x7ADB90, E1)
	Int m_ra3TestType = -1;	///< OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) RA3TestType: its PartitionFilterTestType; -1 none

	static Bool ra3FireOnVictimObjOn()
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_FIREON_VICTIM_OBJ_OLD");
		return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
	}

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",    INI::parseReal,        nullptr, offsetof( FireOnObjectsEffect, m_radius ) },
			{ "Weapon",    INI::parseAsciiString, nullptr, offsetof( FireOnObjectsEffect, m_weaponName ) },
			{ "Filter",    parseFilter,           nullptr, offsetof( FireOnObjectsEffect, m_filter ) },
			{ "AliveOnly", INI::parseBool,        nullptr, offsetof( FireOnObjectsEffect, m_aliveOnly ) },
			{ "FireOnVictimObject", INI::parseBool, nullptr, offsetof( FireOnObjectsEffect, m_fireOnVictimObject ) },
			{ "RA3TestType", INI::parseInt,       nullptr, offsetof( FireOnObjectsEffect, m_ra3TestType ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "FireOnObjects"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		// (the objects first: what the weapon does may make or kill some)
		std::vector<ObjectID> victims;
		RA3VictimTestScope ra3Test(m_ra3TestType);	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) by its test type
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			if (!m_aliveOnly || !victim->isEffectivelyDead())
				victims.push_back(victim->getID());
		});
		const Bool useVictimFlag = ra3FireOnVictimObjOn();
		for (ObjectID id : victims)
		{
			const Object *victim = TheGameLogic->findObjectByID(id);
			if (!victim)
				continue;
			WeaponHit inner = hit;
			inner.weapon = m_weapon;
			inner.victimID = (!useVictimFlag || m_fireOnVictimObject) ? id : INVALID_ID;
			inner.pos = victim->getPosition();
			inner.depth = hit.depth + 1;
			inner.isProjectileDetonation = FALSE;
			m_weapon->applyEffects(inner);
		}
	}
};

// --- DOT: Red Alert 3's DOTNugget: damage over time on what it hits (its RA3AttributeModifierPool keeps it, R6.7: the
// Irradiate Target protocol) --------------------------------------------------------------------------------------
class DOTEffect : public WeaponEffect
{
public:
	Real m_damage = 0.0f;
	Real m_radius = 0.0f;
	UnsignedInt m_interval = 1;    ///< logic frames
	UnsignedInt m_duration = 0;    ///< logic frames; 0: until healed or dead
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Bool m_removeIfHealed = FALSE;
	Int m_ra3IntervalFrames = -1;	///< OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES) RA3IntervalFrames / RA3DurationFrames: trunc(15 x s); -1 none
	Int m_ra3DurationFrames = -1;
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Damage",         INI::parseReal,                          nullptr,       offsetof( DOTEffect, m_damage ) },
			{ "Radius",         INI::parseReal,                          nullptr,       offsetof( DOTEffect, m_radius ) },
			{ "Interval",       INI::parseDurationUnsignedInt,           nullptr,       offsetof( DOTEffect, m_interval ) },
			{ "Duration",       INI::parseDurationUnsignedInt,           nullptr,       offsetof( DOTEffect, m_duration ) },
			{ "DamageType",     DamageTypeFlags::parseSingleBitFromINI,  nullptr,       offsetof( DOTEffect, m_damageType ) },
			{ "DeathType",      INI::parseIndexList,                     TheDeathNames, offsetof( DOTEffect, m_deathType ) },
			{ "RemoveIfHealed", INI::parseBool,                          nullptr,       offsetof( DOTEffect, m_removeIfHealed ) },
			{ "Filter",         parseFilter,                             nullptr,       offsetof( DOTEffect, m_filter ) },
			{ "RA3IntervalFrames", INI::parseInt,                        nullptr,       offsetof( DOTEffect, m_ra3IntervalFrames ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
			{ "RA3DurationFrames", INI::parseInt,                        nullptr,       offsetof( DOTEffect, m_ra3DurationFrames ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "DOT"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }

	virtual void apply(const WeaponHit &hit) const override
	{
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID creditID, const Coord3D *)
		{
			if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(victim))
			{
				// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; R44C-16, 7ADAAF / 7ADB0F E2) its frames truncated (0.1 s: 1, before 2)
				const Bool r4 = ra3NuggetFramesOn();
				const UnsignedInt interval = r4 && m_ra3IntervalFrames > 0 ? (UnsignedInt)m_ra3IntervalFrames : m_interval;
				const UnsignedInt duration = r4 && m_ra3DurationFrames >= 0 ? (UnsignedInt)m_ra3DurationFrames : m_duration;
				if (ra3NuggetLog())
					fprintf(stderr, "[nugget] frame %u DOT on %s %u: every %u frames for %u\n", TheGameLogic->getFrame(),
							victim->getTemplate()->getName().str(), (unsigned)victim->getID(), interval, duration);
				pool->addDamageOverTime(m_damage, interval, duration, creditID, (Int)m_damageType, (Int)m_deathType, m_removeIfHealed);
			}
		});
	}
};

// --- Delayed: another weapon's effects at the same place later (Red Alert 3's DelayTimeSeconds) -----
class DelayedEffect : public WeaponEffect
{
public:
	UnsignedInt m_delay = 0;       ///< logic frames
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	Int m_ra3DelayFrames = -1;	///< OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES) RA3DelayFrames: the original's frames; -1 none

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Delay",  INI::parseDurationUnsignedInt, nullptr, offsetof( DelayedEffect, m_delay ) },
			{ "Weapon", INI::parseAsciiString,         nullptr, offsetof( DelayedEffect, m_weaponName ) },
			{ "RA3DelayFrames", INI::parseInt,     nullptr, offsetof( DelayedEffect, m_ra3DelayFrames ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Delayed"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int depth) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		return m_weapon && m_weapon->ra3EffectsRefuse(victim, source, depth + 1) ? SAY_REFUSES : SAY_ACCEPTS;
	}

	/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) the delayed damage just set (setDelayedDamage): whom its
	/// weapon's effects reach, fixed now (as WeaponStore::update will run it: no intended object, not forced)
	void ra3FixVictimsNow(const WeaponHit &hit, const Coord3D &pos) const
	{
		if (!ra3DelayVictimsOn())
			return;
		WeaponHit at;
		at.weapon = m_weapon;
		at.sourceID = hit.sourceID;
		at.victimID = hit.victimID;
		at.intendedID = INVALID_ID;
		at.forced = FALSE;
		at.pos = &pos;
		at.bonus = hit.bonus;
		at.isProjectileDetonation = FALSE;
		at.depth = 0;
		std::vector<RA3FixedVictim> fixed;
		m_weapon->ra3CaptureVictims(at, fixed);
		TheWeaponStore->ra3FixLastDelayed(fixed);
		// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, E1; t50e LD, E3) the records whole: delivered at F+T+1's segment 1
		// (WeaponStore::ra3DeliverRecords; GGC_RA3_DELAY_RECORD_PHASE_OLD=1: at F+T's end); a KillObjectFilter's victims killed now (7ADC50;
		// STAND-IN: after all are recorded)
		if (ra3DelayRecordOn())
		{
			if (ra3DelayRecordPhaseOn())
				TheWeaponStore->ra3MarkLastRecord();
			if (ra3DelayRecordLog())
				for (const RA3FixedVictim &v : fixed)
					if (v.id != INVALID_ID)
						fprintf(stderr, "[delayrec] f%u record %s at the hit: victim %u %s, amount %.2f, throw %.3f %.3f %.3f\n",
							TheGameLogic->getFrame(), m_weapon->getName().str(), (unsigned)v.id,
							v.rec == RA3FixedVictim::REC_DAMAGE ? "damage" : v.rec == RA3FixedVictim::REC_THROW ? "throw" :
							v.rec == RA3FixedVictim::REC_KILL ? "killed now" : v.rec == RA3FixedVictim::REC_REFUSED ? "refused" : "who only",
							v.amount, v.vel.x, v.vel.y, v.vel.z);
			for (const RA3FixedVictim &v : fixed)
				if (v.rec == RA3FixedVictim::REC_KILL)
					if (Object *victim = TheGameLogic->findObjectByID(v.id))
						if (!victim->isEffectivelyDead())
							victim->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		}
		if (ra3NuggetLog())
		{
			Int n = 0;
			for (const RA3FixedVictim &v : fixed)
				n += v.id != INVALID_ID ? 1 : 0;
			fprintf(stderr, "[nugget] frame %u delayed %s: %d victims fixed (%d effects)\n", TheGameLogic->getFrame(), m_weapon->getName().str(),
					(int)n, (int)(fixed.size() - n));
		}
	}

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
		// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: NUGGET_FRAMES; NUG-2 / R44C-15) the original's frames (RA3DelayFrames: a
		// DamageNugget's trunc(15 x s), 75B78B E2; a MetaImpact's ceil, 74310F E1 + E2); 0: at once (75B78B: none later).
		// GGC_RA3_NUGGET_FRAMES_OLD=1 or not rules 4: Delay (its milliseconds rounded up), as before
		if (m_ra3DelayFrames >= 0 && ra3NuggetFramesOn())
		{
			if (ra3NuggetLog())
				fprintf(stderr, "[nugget] frame %u delayed %s: %d frames%s\n", TheGameLogic->getFrame(), m_weapon->getName().str(), m_ra3DelayFrames,
						m_ra3DelayFrames == 0 ? " (at once)" : "");
			if (m_ra3DelayFrames == 0)
				m_weapon->ra3DealNow(hit.sourceID, hit.victimID, &pos, *hit.bonus);
			else
				TheWeaponStore->setDelayedDamage(m_weapon, &pos, TheGameLogic->getFrame() + (UnsignedInt)m_ra3DelayFrames, hit.sourceID,
												 hit.victimID, *hit.bonus);
			if (m_ra3DelayFrames != 0)	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) (the one just set)
				ra3FixVictimsNow(hit, pos);
			return;
		}
		if (ra3NuggetLog())
			fprintf(stderr, "[nugget] frame %u delayed %s: %u frames (Delay)\n", TheGameLogic->getFrame(), m_weapon->getName().str(),
					m_delay ? m_delay : 1);
		TheWeaponStore->setDelayedDamage(m_weapon, &pos, TheGameLogic->getFrame() + (m_delay ? m_delay : 1), hit.sourceID,
		                                 hit.victimID, *hit.bonus);
		ra3FixVictimsNow(hit, pos);	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS)
	}
};

// --- Warhead: another weapon's effects at the same place -----------------------------------------
class WarheadEffect : public WeaponEffect
{
public:
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	WeaponObjectFilter m_filter;   ///< (Red Alert 3: the ProjectileNugget's) only against a targeted object it takes

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Weapon", INI::parseAsciiString, nullptr, offsetof( WarheadEffect, m_weaponName ) },
			{ "Filter", parseFilter,           nullptr, offsetof( WarheadEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Warhead"; }
	// (its filter, then the warhead weapon's effects)
	virtual Say sayAbout(const Object *victim, const Object *source, Int depth) const override
	{
		if (byFilter(m_filter, victim, source) == SAY_REFUSES)
			return SAY_REFUSES;
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		return m_weapon && m_weapon->ra3EffectsRefuse(victim, source, depth + 1) ? SAY_REFUSES : SAY_ACCEPTS;
	}

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		if (m_filter.isSet() && hit.victimID != INVALID_ID)
		{
			const Object *victim = TheGameLogic->findObjectByID(hit.victimID);
			if (!victim || !m_filter.matches(victim, TheGameLogic->findObjectByID(hit.sourceID)))
				return;
		}
		WeaponHit inner = hit;
		inner.weapon = m_weapon;
		inner.depth = hit.depth + 1;
		inner.isProjectileDetonation = TRUE;   // the warhead lands where the shot did
		// (R11.2 (8)) at a projectile's end, the weapon it carries: its warhead on the target it was fired at
		// (HitStoredTarget), or where the projectile is (RA3ProjectileEnd)
		const Bool hitStoredOld = (GGC_LOGIC_ENV("GGC_RA3_HITSTORED_OLD") && GGC_LOGIC_ENV("GGC_RA3_HITSTORED_OLD")[0] == '1');
		const RA3ProjectileEnd *end = hit.depth == 0 ? RA3ProjectileEnd::current() : nullptr;
		if (end && !hitStoredOld && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
		{
			Object *stored = end->m_storedTarget != INVALID_ID ? TheGameLogic->findObjectByID(end->m_storedTarget) : nullptr;
			if (stored && stored->isEffectivelyDead())
				stored = nullptr;
			const WeaponObjectFilter *storedFilter = m_weapon->getRA3HitStoredFilter();
			if (stored && m_weapon->isRA3HitStoredTarget() &&
			    (!storedFilter || !storedFilter->isSet() || storedFilter->matches(stored, TheGameLogic->findObjectByID(hit.sourceID))))
			{
				inner.victimID = stored->getID();
				inner.pos = stored->getPosition();
			}
			// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM; R52A-1 / -2, r52_result_A 1: 7ABC50 / 7B0420 write
			// the projectile's victim into the request's +0x1C when it passes 7192F0 (a bridge's part), 75A5D0 then moves the request
			// to the victim's place and 7BE800 hits it with no distance or shape test, E2; E251-D9: ours blasted where the shell was
			// with a radius of 1 and reached no part) the stored target a bridge's part of a shot counted direct (m_direct: fired at
			// it; scattered or missed too, Weapon.cpp): the warhead on it, at its place. GGC_RA3_BRIDGE_PART_VICTIM_OLD=1: where the
			// projectile is, as before
			else if (stored && end->m_direct && RA3ProjectileEnd::ra3BridgePartDirect(stored))
			{
				inner.victimID = stored->getID();
				inner.pos = stored->getPosition();
			}
			else if (end->m_at)
			{
				inner.victimID = INVALID_ID;
				inner.pos = end->m_at;
			}
			static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
			if (logEffects)
				fprintf(stderr, "[ra3effects] frame %u warhead %s at a projectile's end: %s\n", TheGameLogic->getFrame(),
				        m_weapon->getName().str(), inner.victimID != INVALID_ID ? "on its stored target" : "where it is");
		}
		m_weapon->applyEffects(inner);
	}
};

// --- Upgraded: another weapon's effects, if the shooter has an upgrade (Red Alert 3's RequiredUpgrade on a nugget:
// the protocols' weapon upgrades), R6.7 (6) ------------------------------------------------------------
class UpgradedEffect : public WeaponEffect
{
public:
	std::vector<AsciiString> m_upgradeNames;   ///< any of them (its own, or its player's)
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	mutable std::vector<const UpgradeTemplate *> m_upgrades;
	mutable Bool m_resolved = FALSE;

	static void parseNames(INI *ini, void *, void *store, const void *)
	{
		std::vector<AsciiString> *names = static_cast<std::vector<AsciiString> *>(store);
		for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
			names->push_back(AsciiString(token));
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Upgrade", parseNames,               nullptr, offsetof( UpgradedEffect, m_upgradeNames ) },
			{ "Weapon",  INI::parseAsciiString,    nullptr, offsetof( UpgradedEffect, m_weaponName ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Upgraded"; }
	// (only with an upgrade: no say)
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_resolved)
		{
			m_resolved = TRUE;
			if (TheWeaponStore)
				m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
			for (const AsciiString &n : m_upgradeNames)
				if (const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(n) : nullptr)
					m_upgrades.push_back(u);
		}
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		const Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source)
			return;
		const Player *player = source->getControllingPlayer();
		Bool has = FALSE;
		for (const UpgradeTemplate *u : m_upgrades)
			has |= source->hasUpgrade(u) || (player && player->hasUpgradeComplete(u));
		if (!has)
			return;
		WeaponHit inner = hit;
		inner.weapon = m_weapon;
		inner.depth = hit.depth + 1;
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
	// (for the eye, or a notice: no say in what it can target)
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }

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
	Bool m_onlyIfInactive = FALSE;  ///< Uprising ActivateLaserNugget OnlyIfInactive (RU1-09)
	const FXList *m_hitGroundFX = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "LaserId",        INI::parseInt,                 nullptr, offsetof( LaserEffect, m_laserId ) },
			{ "Lifetime",       INI::parseDurationUnsignedInt, nullptr, offsetof( LaserEffect, m_lifetime ) },
			{ "OverShoot",      INI::parseReal,                nullptr, offsetof( LaserEffect, m_overShoot ) },
			{ "OnlyIfInactive", INI::parseBool,                nullptr, offsetof( LaserEffect, m_onlyIfInactive ) },
			{ "HitGroundFX",    INI::parseFXList,              nullptr, offsetof( LaserEffect, m_hitGroundFX ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Laser"; }
	// (for the eye, or a notice: no say in what it can target)
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }

	// (an effect for the eye: the shooter's draw modules show the beam; no game state changes)
	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		const char *laserOrdOld = GGC_LOGIC_ENV("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD");
		const Bool laserTargetNew = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(laserOrdOld != nullptr && laserOrdOld[0] == '1');
		const char *targetBone = nullptr;
		Coord3D localTarget = {0.0f, 0.0f, 0.0f};
		Bool hasLocalTarget = FALSE;
		Coord3D target;
		if (victim)
		{
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
			if (laserTargetNew)
			{
				if (hit.weapon && hit.weapon->getRA3PreferredTargetBone().isNotEmpty())
				{
					targetBone = hit.weapon->getRA3PreferredTargetBone().str();
					Coord3D bonePos;
					if (victim->getSingleLogicalBonePosition(targetBone, &bonePos, nullptr))
						target = bonePos;
				}
				const Weapon *firing = Weapon::ra3FiringNow();
				Coord3D keptLocal;
				Bool keptFixed = FALSE;
				if (targetBone == nullptr && firing != nullptr && firing->getTemplate() == hit.weapon &&
					firing->ra3TakeAim(victim, keptLocal, keptFixed))
				{
					ra3ContactLocalToWorld(victim, keptLocal, target);
					localTarget = keptLocal;
					hasLocalTarget = TRUE;
				}
				else
				{
					Vector3 vLocal;
					Matrix3D::Inverse_Transform_Vector(*victim->getTransformMatrix(), Vector3(target.x, target.y, target.z), &vLocal);
					localTarget.x = vLocal.X;
					localTarget.y = vLocal.Y;
					localTarget.z = vLocal.Z;
					hasLocalTarget = TRUE;
				}
			}
		}
		else if (hit.pos)
		{
			target = *hit.pos;
			if (m_hitGroundFX)
				FXList::doFXPos(m_hitGroundFX, hit.pos);
		}
		else
			return;
		// Uprising SweepingLaserStateModule (0x7CE640): run SweepWeapon logic even in headless mode
		RA3LaserStateModule::activateLaser(source, m_laserId, target, m_lifetime, m_onlyIfInactive);
		Drawable *draw = source->getDrawable();
		if (!draw)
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
		const Real widthScalar = Weapon::ra3ChargeScalarOn() ? Weapon::ra3FireScalarNow() : 1.0f;
		for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				li->activateLaser(m_laserId, wslot, victim ? victim->getID() : INVALID_ID, target, m_lifetime, m_overShoot,
					m_onlyIfInactive, targetBone, hasLocalTarget ? &localTarget : nullptr, widthScalar);
	}
};

// --- Stream: Uprising ActivateStreamNugget (0x758EC0): lights the shooter's StreamDraw tube ----------
class StreamEffect : public WeaponEffect
{
public:
	Int m_streamId = 0;
	UnsignedInt m_lifetime = 0;
	WeaponObjectFilter m_filter;

	static void parseStreamFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "StreamId", INI::parseInt,                 nullptr, offsetof( StreamEffect, m_streamId ) },
			{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( StreamEffect, m_lifetime ) },
			{ "Filter",   parseStreamFilter,             nullptr, offsetof( StreamEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Stream"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }

	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if (victim && m_filter.isSet() && !m_filter.matches(victim, source))
			return;
		Coord3D target;
		if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		else if (hit.pos)
			target = *hit.pos;
		else
			return;
		ObjectID streamVictimID = victim ? victim->getID() : INVALID_ID;
		const Bool rauStreamSlave = !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
			!(GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD") && GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD")[0] == '1');
		if (rauStreamSlave)
		{
			// RAU 1.0 E2 StreamStateModule::activate (0x00763B00): when owner's SlaveWatcherBehavior has
			// WatchingSpawnedSlave, the stream endpoint tracks the watched spawned slave (DesolatorSprayDamageTrail).
			if (const RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(source))
			{
				if (watcher->isWatchingSpawnedSlave())
				{
					Object *watched = nullptr;
					for (ObjectID sid : watcher->slaves())
					{
						Object *s = TheGameLogic->findObjectByID(sid);
						if (s && !s->isEffectivelyDead())
						{
							watched = s;
							break;
						}
					}
					if (!watched)
					{
						std::vector<ObjectID> spawned;
						RA3SpawnBehavior::slavesOf(source, spawned);
						for (ObjectID sid : spawned)
						{
							Object *s = TheGameLogic->findObjectByID(sid);
							if (s && !s->isEffectivelyDead())
							{
								watched = s;
								break;
							}
						}
					}
					if (watched)
					{
						streamVictimID = watched->getID();
						watched->getGeometryInfo().getCenterPosition(*watched->getPosition(), target);
					}
				}
			}
		}
		Drawable *draw = source->getDrawable();
		if (!draw)
			return;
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
				li->activateLaser(m_streamId, wslot, streamVictimID, target, m_lifetime, 0.0f);
	}
};

// --- SlavesAttack: Uprising SlavesAttackNugget (0x70B950): sends the shooter's slaves to attack ------
class SlavesAttackEffect : public WeaponEffect
{
public:
	WeaponObjectFilter m_filter;

	static void parseSlavesFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Filter", parseSlavesFilter, nullptr, offsetof( SlavesAttackEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "SlavesAttack"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override
	{
		return byFilter(m_filter, victim, source);
	}

	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source || source->isEffectivelyDead())
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if (victim && m_filter.isSet() && !m_filter.matches(victim, source))
			return;
		if (!victim && !hit.pos)
			return;
		std::vector<ObjectID> slaveIds;
		RA3SpawnBehavior::slavesOf(source, slaveIds);
		if (const RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(source))
			for (ObjectID sid : watcher->slaves())
				if (std::find(slaveIds.begin(), slaveIds.end(), sid) == slaveIds.end())
					slaveIds.push_back(sid);
		for (ObjectID sid : slaveIds)
		{
			Object *slave = TheGameLogic->findObjectByID(sid);
			if (!slave || slave->isEffectivelyDead())
				continue;
			if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
				if (att->getParentID() != INVALID_ID && (!victim || att->getParentID() != victim->getID()))
					att->forceDetach();
			AIUpdateInterface *slaveAI = slave->getAI();
			if (!slaveAI)
				continue;
			if (victim && !victim->isEffectivelyDead())
			{
				if (slaveAI->getGoalObject() != victim || slaveAI->isIdle())
					RA3Orders::aiAttackObject(slaveAI, RA3Orders::ORIGIN_SLAVE, victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
			else if (hit.pos)
			{
				RA3Orders::aiAttackMoveToPosition(slaveAI, RA3Orders::ORIGIN_SLAVE, hit.pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
		}
	}
};

// --- Suppression: the SuppressionNugget: fire that pins infantry down (multi-game 1.3.14) ----------------
class SuppressionEffect : public WeaponEffect
{
public:
	Real m_radius = 0;
	Real m_amount = 0;
	Real m_duration = 0;            ///< seconds
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",   INI::parseReal, nullptr, offsetof( SuppressionEffect, m_radius ) },
			{ "Amount",   INI::parseReal, nullptr, offsetof( SuppressionEffect, m_amount ) },
			{ "Duration", INI::parseReal, nullptr, offsetof( SuppressionEffect, m_duration ) },
			{ "Filter",   parseFilter,    nullptr, offsetof( SuppressionEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "Suppression"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	// Amount for Duration to the CC3SuppressionUpdate of each one it reaches (those without one: nothing)
	virtual void apply(const WeaponHit &hit) const override
	{
		// OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1: 6F9D90, E2) Red Alert 3's: an entry for the firer's player where it hits
		// (RA3Suppression), no one reached here. GGC_RA3_SUPPRESSION_OLD=1: as below, as before
		if (RA3Suppression::on())
		{
			if (hit.pos != nullptr)
				RA3Suppression::addEntry(TheGameLogic->findObjectByID(hit.sourceID), *hit.pos, m_radius, m_amount, m_duration);
			return;
		}
		if (m_amount <= 0.0f || m_duration <= 0.0f)
			return;
		const Int f = (Int)ceilf(m_duration * LOGICFRAMES_PER_SECOND - 0.001f);
		const UnsignedInt frames = f > 0 ? (UnsignedInt)f : 1u;
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			if (CC3SuppressionUpdate *s = CC3SuppressionUpdate::of(victim))
				s->suppress(m_amount, frames);
			else if (RA3SuppressionUpdate *rs = RA3SuppressionUpdate::of(victim))
				rs->suppress(m_amount, frames);
		});
	}
};

// --- SpecialPower: Command & Conquer 3's SpecialPowerNugget: the shooter uses its power at what it hits (multi-game 1.3.17b:
// the Mastermind told to attack takes the unit over; the commandos' satchel charges) --------------------------------
class SpecialPowerEffect : public WeaponEffect
{
public:
	AsciiString m_powerName;
	WeaponObjectFilter m_filter;    ///< the power's targets (its template's ObjectFilter)
	mutable const SpecialPowerTemplate *m_power = nullptr;
	mutable Bool m_looked = FALSE;
	Bool m_ra3NuggetPower = FALSE;	///< OpenCNC (rules 4, E204 12-08, 8f-1: POWER_NUGGET) RA3NuggetPower: a Red Alert 3 SpecialPowerNugget's

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Power",  INI::parseAsciiString, nullptr, offsetof( SpecialPowerEffect, m_powerName ) },
			{ "Filter", parseFilter,           nullptr, offsetof( SpecialPowerEffect, m_filter ) },
			{ "RA3NuggetPower", INI::parseBool,    nullptr, offsetof( SpecialPowerEffect, m_ra3NuggetPower ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "SpecialPower"; }
	// (OpenCNC, rules 4, E204 12-08, 8f-1: POWER_NUGGET) a Red Alert 3 nugget's (RA3NuggetPower): no say (the nugget checks choose)
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return m_ra3NuggetPower ? SAY_NEUTRAL : byFilter(m_filter, victim, source); }
	// at a unit its filter takes, the shooter's power of that name, if it is ready (then as if told to use it)
	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_looked)
		{
			m_power = TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(m_powerName) : nullptr;
			m_looked = TRUE;
		}
		// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: POWER_NUGGET; NUG-6 / R44C-12 / R45C-12 / R46B-17: 726AB0 / 726AF0 ->
		// 7176C0(shooter, power, 0x400, ...), E1 + E2) a Red Alert 3 SpecialPowerNugget of the shooter's own power (RA3NuggetPower: the
		// Guardian's target painter, the Hydrofoil's scrambler, the Burst Drone's attach dummy): the shooter's module for it used at what it
		// hits (an object, else the place), its charge not asked (7176C0 asks the disabled types and the conditions, 83FA00: the module's
		// own checks); with no update module it triggers at once (76B600: SelfAttributeModifier, IdleWhenStartingPower, the recharge).
		// Option 0x400: no reader (R46B-17), not modelled. GGC_RA3_POWER_NUGGET_OLD=1 or not rules 4: nothing, as before
		if (m_ra3NuggetPower)
		{
			if (!m_power || !ra3PowerNuggetOn())
				return;
			Object *shooter = TheGameLogic->findObjectByID(hit.sourceID);
			Object *at = hit.victimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
			if (!shooter || shooter->isEffectivelyDead())
				return;
			if (at && (at->isEffectivelyDead() || (m_filter.isSet() && !m_filter.matches(at, shooter))))
				return;
			SpecialPowerModuleInterface *spm = shooter->getSpecialPowerModule(m_power);
			if (ra3NuggetLog())
				fprintf(stderr, "[nugget] frame %u power %s of %s %u at %s: %s\n", TheGameLogic->getFrame(), m_powerName.str(),
						shooter->getTemplate()->getName().str(), (unsigned)shooter->getID(), at ? at->getTemplate()->getName().str() : "a place",
						spm ? "its module used" : "no module");
			if (!spm)
				return;
			if (at)
				spm->doSpecialPowerAtObject(at, 0);
			else if (hit.pos)
				spm->doSpecialPowerAtLocation(hit.pos, INVALID_ANGLE, 0);
			return;
		}
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		Object *victim = hit.victimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if (!m_power || !source || !victim || source->isEffectivelyDead() || victim->isEffectivelyDead())
			return;
		if (m_filter.isSet() && !m_filter.matches(victim, source))
			return;
		SpecialPowerModuleInterface *spm = source->getSpecialPowerModule(m_power);
		if (!spm || !spm->isReady())
			return;
		source->doSpecialPowerAtObject(m_power, victim, 0);
	}
};

// --- read but not acted on yet --------------------------------------------------------------------

// OpenCNC (rules 4, E132 12-01, NBM-5 / NUG-7: r44_result_C 3-(a), E1: 75BD90 (its nugget's call as its weapon fires) -> 742B60,
// 6DCA80, 75BC70; GGC_RA3_INFORM_TARGET_OLD) Red Alert 3's InformTargetNugget tells its target, and those round where it goes,
// what is coming, as its weapon fires (WeaponTemplate::fireWeaponTemplate -> WeaponEffect::ra3InformAtFire; at its impact
// nothing): the time to impact t = |shooter -> point| / WeaponSpeed (a frame's: our logic's frame is the original's; 0 for a
// speed under 1e-4), arriving from now + (Int)(MinFudge x t) till now + (Int)(t x MaxFudge + 0.99), the damage its weapon would do
// (an estimate for each); only those with TrackIncomingWeaponFireBehavior keep it (RA3AI::informTarget).
// OpenCNC (rules 4, Route 1 R1-2 INFORM_TARGET_EXACT: 0x75BD90 vt 0xC2DAA0 -> 0x743400 -> 0x75BC70, E1 + E2):
// requires victim != nullptr, informs victim unconditionally, then queries nugget's own Radius (+16) scaled by source's
// AREA_OF_EFFECT (32) (and RANGE when DamageDealtAtSelfPosition) in 3D sphere excluding victim, dead, and KINDOF_INERT (89).
// GGC_RA3_INFORM_TARGET_EXACT_OLD=1: old primaryDamageRadius & damage > 1e-4 stand-in.
static Bool ra3InformTargetExactOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INFORM_TARGET_EXACT_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

class InformTargetEffect : public WeaponEffect
{
public:
	Real m_radius = 0.0f;
	Real m_minFudge = 0.85f;
	Real m_maxFudge = 1.15f;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius", INI::parseReal, nullptr, offsetof( InformTargetEffect, m_radius ) },
			{ "MinFudge", INI::parseReal, nullptr, offsetof( InformTargetEffect, m_minFudge ) },
			{ "MaxFudge", INI::parseReal, nullptr, offsetof( InformTargetEffect, m_maxFudge ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "InformTarget"; }
	// (for the eye, or a notice: no say in what it can target)
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual void apply(const WeaponHit &) const override {}   // (E132 12-01: told as it fires, informAtFire)
	void informAtFire(const WeaponTemplate *w, const Object *source, Object *victim, const Coord3D *pos, const WeaponBonus &bonus) const
	{
		const Bool exact = ra3InformTargetExactOn();
		if (exact)
		{
			if (source == nullptr || victim == nullptr)
				return;
		}
		else if (victim == nullptr && pos == nullptr)
			return;
		const Coord3D point = victim != nullptr ? *victim->getPosition() : *pos;
		const Real speed = w->getWeaponSpeed();
		Real t = 0.0f;
		if (speed >= 1.0e-4f)
		{
			const Real dx = point.x - source->getPosition()->x, dy = point.y - source->getPosition()->y,
					   dz = point.z - source->getPosition()->z;
			t = sqrtf(dx * dx + dy * dy + dz * dz) / speed;
		}
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt earliest = now + static_cast<UnsignedInt>(static_cast<Int>(m_minFudge * t));
		const UnsignedInt latest = now + static_cast<UnsignedInt>(static_cast<Int>(t * m_maxFudge + 0.99f));
		Real damage = 0.0f;
		if (victim != nullptr)
		{
			damage = w->estimateWeaponTemplateDamage(source, victim, nullptr, bonus);
			RA3AI::informTarget(victim, source->getID(), w, damage, earliest, latest);
		}
		Real radius = 0.0f;
		if (exact)
		{
			radius = m_radius;
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(source))
			{
				radius *= pool->multiplier(RA3AttributeModifierPool::AREA_OF_EFFECT);
				if (w->getDamageDealtAtSelfPosition())
					radius *= pool->multiplier(RA3AttributeModifierPool::RANGE);
			}
			if (radius <= 1.0e-4f)
				return;
		}
		else
		{
			radius = w->getPrimaryDamageRadius(bonus);
			if ((victim != nullptr && damage <= 1.0e-4f) || radius <= 0.0f)
				return;
		}
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&point, radius, FROM_BOUNDINGSPHERE_3D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o != nullptr; o = iter->next())
			if (o != victim && !o->isEffectivelyDead() && (!exact || !o->isKindOf(KINDOF_INERT)))
				RA3AI::informTarget(o, source->getID(), w, w->estimateWeaponTemplateDamage(source, o, nullptr, bonus), earliest, latest);
	}
};

// --- DamageContained: Red Alert 3's DamageContainedNugget: those inside what it hits (the molotov in a garrison) --
class DamageContainedEffect : public WeaponEffect
{
public:
	Real m_amount = 0;
	Real m_radius = 0;
	Int m_maxUnits = 100;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	WeaponObjectFilter m_filter;       ///< which containers
	WeaponObjectFilter m_inside;       ///< which of those inside (DamageObjectFilter)

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount",     INI::parseReal,                         nullptr,       offsetof( DamageContainedEffect, m_amount ) },
			{ "Radius",     INI::parseReal,                         nullptr,       offsetof( DamageContainedEffect, m_radius ) },
			{ "MaxUnits",   INI::parseInt,                          nullptr,       offsetof( DamageContainedEffect, m_maxUnits ) },
			{ "DamageType", DamageTypeFlags::parseSingleBitFromINI, nullptr,       offsetof( DamageContainedEffect, m_damageType ) },
			{ "DeathType",  INI::parseIndexList,                    TheDeathNames, offsetof( DamageContainedEffect, m_deathType ) },
			{ "Filter",     parseFilter,                            nullptr,       offsetof( DamageContainedEffect, m_filter ) },
			{ "Inside",     parseFilter,                            nullptr,       offsetof( DamageContainedEffect, m_inside ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "DamageContained"; }
	virtual Bool ra3FixesVictims() const override { return TRUE; }	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS)
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	virtual void apply(const WeaponHit &hit) const override
	{
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *container, Real, Object *source, ObjectID creditID, const Coord3D *)
		{
			ContainModuleInterface *contain = container->getContain();
			const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
			if (!items)
				return;
			std::vector<Object *> hurt;
			for (Object *o : *items)
				if ((Int)hurt.size() < m_maxUnits && !o->isEffectivelyDead() && m_inside.matches(o, source))
					hurt.push_back(o);
			for (Object *o : hurt)
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = m_damageType;
				damageInfo.in.m_deathType = m_deathType;
				damageInfo.in.m_sourceID = creditID;
				damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
				damageInfo.in.m_amount = m_amount * (hit.bonus ? hit.bonus->getField(WeaponBonus::DAMAGE) : 1.0f);
				RA3DamageWeaponScope weaponScope(hit.weapon);
				o->attemptDamage(&damageInfo);
			}
		});
	}
};

// --- LiftObject: Red Alert 3's ActivateLiftObjectNugget: the shooter's RA3LiftObjectUpdate takes hold of the target --
class LiftObjectEffect : public WeaponEffect
{
public:
	UnsignedInt m_lifetime = 30;
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( LiftObjectEffect, m_lifetime ) },
			{ "Filter",   parseFilter,                   nullptr, offsetof( LiftObjectEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "LiftObject"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	virtual void apply(const WeaponHit &hit) const override
	{
		RA3LiftObjectUpdate *lift = RA3LiftObjectUpdate::of(TheGameLogic->findObjectByID(hit.sourceID));
		if (!lift)
			return;
		forEachVictim(hit, 0.0f, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			lift->lift(victim, m_lifetime + 1);
		});
	}
};

// --- GrapplingHook: Red Alert 3's GrapplingHookNugget: the shooter's RA3GrapplingHookUpdate hooks the target ------
class GrapplingHookEffect : public WeaponEffect
{
public:
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Filter", parseFilter, nullptr, offsetof( GrapplingHookEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "GrapplingHook"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	virtual void apply(const WeaponHit &hit) const override
	{
		RA3GrapplingHookUpdate *hook = RA3GrapplingHookUpdate::of(TheGameLogic->findObjectByID(hit.sourceID));
		if (!hook)
			return;
		forEachVictim(hit, 0.0f, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			hook->hook(victim);
		});
	}
};

// --- ActivateSweep: Red Alert 3's ActivateLinearDamageNugget / ActivateCircularDamageNugget: the shooter's sweep ----
class ActivateSweepEffect : public WeaponEffect
{
public:
	UnsignedInt m_lifetime = 30;
	Bool m_circle = FALSE;
	WeaponObjectFilter m_filter;   ///< (R11.2 (3)) only at a targeted object it takes (GGC_RA3_REACH_OLD=1: at any)

	static void parseShape(INI *ini, void *, void *store, const void *)
	{
		*static_cast<Bool *>(store) = stricmp(ini->getNextToken(), "CIRCLE") == 0;
	}
	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( ActivateSweepEffect, m_lifetime ) },
			{ "Shape",    parseShape,                    nullptr, offsetof( ActivateSweepEffect, m_circle ) },
			{ "Filter",   parseFilter,                   nullptr, offsetof( ActivateSweepEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "ActivateSweep"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	virtual void apply(const WeaponHit &hit) const override
	{
		if (m_filter.isSet() && hit.victimID != INVALID_ID && !WeaponSet::ra3ReachOld())
		{
			const Object *victim = TheGameLogic->findObjectByID(hit.victimID);
			if (victim && !m_filter.matches(victim, TheGameLogic->findObjectByID(hit.sourceID)))
				return;
		}
		Object *src = TheGameLogic->findObjectByID(hit.sourceID);
		if (m_circle)
			RA3CircularDamageUpdate::activate(src, hit.pos, m_lifetime);
		else
			RA3LinearDamageUpdate::activate(src, hit.pos, m_lifetime);
	}
};

// --- Attach: Red Alert 3's AttachNugget: the shooter onto the one it hits (its RA3AttachUpdate) -----------------
class AttachEffect : public WeaponEffect
{
public:
	WeaponObjectFilter m_filter;
	Real m_radius = 0.0f;   ///< fired at a place: onto the nearest within this that the filter takes (R5.10)
	AsciiString m_attachModuleId; ///< (Phase 1B-2) AttachNugget::AttachModuleId

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Filter", parseFilter, nullptr, offsetof( AttachEffect, m_filter ) },
			{ "Radius", INI::parseReal, nullptr, offsetof( AttachEffect, m_radius ) },
			{ "AttachModuleId", INI::parseAsciiString, nullptr, offsetof( AttachEffect, m_attachModuleId ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "Attach"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		RA3AttachUpdate *attach = RA3AttachUpdate::ofId(source, m_attachModuleId);
		// GGC_RA3_ATTACH=1: every Attach effect in the log
		static const bool log = getenv("GGC_RA3_ATTACH") && getenv("GGC_RA3_ATTACH")[0] == '1';
		if (log)
			fprintf(stderr, "[ra3attach] frame %u source %u (%s) victim %u: %s\n", TheGameLogic->getFrame(), (unsigned)hit.sourceID,
				source ? source->getTemplate()->getName().str() : "-", (unsigned)hit.victimID, attach ? "has AttachUpdate" : "no AttachUpdate");
		if (!attach)
			return;
		// (R5.10) fired at a place (the flak trooper's magnetic bomb: its FireWeaponUpdate's weapon, where it lies):
		// onto the nearest the filter takes within the Radius
		if (hit.victimID == INVALID_ID && m_radius > 0.0f && hit.pos)
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(hit.pos, m_radius, FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder hold(iter);
			for (Object *o = iter->first(); o; o = iter->next())
			{
				if (o == source || o->isEffectivelyDead() || !m_filter.matches(o, source))
					continue;
				const Bool ok = attach->attachTo(o);
				if (log)
					fprintf(stderr, "[ra3attach]   onto %s (within %.0f): %s\n", o->getTemplate()->getName().str(), m_radius, ok ? "attached" : "refused");
				if (ok)
					break;
			}
			return;
		}
		forEachVictim(hit, 0.0f, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			const Bool ok = attach->attachTo(victim);
			if (log)
				fprintf(stderr, "[ra3attach]   onto %s: %s\n", victim->getTemplate()->getName().str(), ok ? "attached" : "refused");
		});
	}
};

// --- SecondaryDamage: Red Alert 3's SecondaryDamageNugget: cold into what it hits (RA3SecondaryDamageTracker, R5.10) --
class SecondaryDamageEffect : public WeaponEffect
{
public:
	Real m_amount = 0;
	Real m_radius = 0;
	Real m_taperOff = -1;     ///< at the edge of the radius; < 0 = none
	Real m_arc = 360.0f;      ///< Uprising SecondaryDamageNugget::Arc (full cone angle in degrees; 0x7F9A5E uses cos(0.5 * Arc))
	Bool m_arcInverted = FALSE;
	WeaponObjectFilter m_filter;
	Int m_testType = 4;                   ///< (rules 4, e13_dmgc) PartitionFilterTestType (4: EXTENTS_3D)
	WeaponObjectFilter m_invalidStatus;   ///< (rules 4, e13_dmgc) 7DADD0's fixed statuses ("ALL -STATUS:...")

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount", INI::parseReal, nullptr, offsetof( SecondaryDamageEffect, m_amount ) },
			{ "Radius", INI::parseReal, nullptr, offsetof( SecondaryDamageEffect, m_radius ) },
			{ "TaperOff", INI::parseReal, nullptr, offsetof( SecondaryDamageEffect, m_taperOff ) },
			{ "Arc", INI::parseReal, nullptr, offsetof( SecondaryDamageEffect, m_arc ) },
			{ "ArcInverted", INI::parseBool, nullptr, offsetof( SecondaryDamageEffect, m_arcInverted ) },
			{ "Filter", parseFilter, nullptr, offsetof( SecondaryDamageEffect, m_filter ) },
			{ "TestType", INI::parseInt, nullptr, offsetof( SecondaryDamageEffect, m_testType ) },
			{ "InvalidStatus", parseFilter, nullptr, offsetof( SecondaryDamageEffect, m_invalidStatus ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "SecondaryDamage"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return byFilter(m_filter, victim, source); }
	virtual void apply(const WeaponHit &hit) const override
	{
		// (rules 4, e11_dmg / e13_dmgc; IDA round 31 C p1 1-3, E2: 7DADD0 / 7DACC0, SecondaryDamageNugget) GGC_RA3_TAPER_OLD=0:
		// the taper of 7DADD0: 6F9FC0 with MinRadius 0 and R' = max(Radius x the source's AREA_OF_EFFECT (743400), 1), the
		// amount added as an integer (toward 0); the target of a direct hit in full (7DACC0). GGC_RA3_RADIUS_TEST_OLD=0: whom
		// it reaches (ra3SecondaryVictims). STAND-INs: the direct hit's exception for an IN_SHIELD_SPHERE target (7245A0's
		// table) and the 0-damage DamageInfo 778D00 gives each victim with a source are not mapped (DEFERRED)
		const Bool rules4 = ra3DamageRules4();
		const Bool taperNew = rules4 && ra3TaperNew();
		Real rr = m_radius;
		if (rules4)
		{
			rr = ra3BlastRadius(hit, m_radius);
			rr = rr > 1.0f ? rr : 1.0f;
		}
		if (rules4 && ra3RadiusTestNew())
		{
			ra3SecondaryVictims(hit, rr, taperNew);
			return;
		}
		// (E265M 12-16) no Arc given (360, every Red Alert 3 weapon): everyone, as before the Uprising merge (the angle here is a
		// whole one: 0.5 x 360 hit the shooter's front half only); an Arc given: as the merge passes it
		forEachVictim(hit, m_radius, m_filter, m_arc >= 0.99f * 360.0f ? 360.0f : 0.5f * m_arc, m_arcInverted, [&](Object *victim, Real dist, Object *, ObjectID, const Coord3D *at)
		{
			Real amount = m_amount;
			if (taperNew)
				amount = (Real)(Int)ra3TaperedDamage(m_amount, m_taperOff, 0.0f, rr, victim, at, victim->getID() == hit.victimID);
			else if (m_radius > 0.0f && m_taperOff >= 0.0f)
			{
				const Real f = dist <= 0.0f ? 0.0f : dist >= m_radius ? 1.0f : dist / m_radius;
				amount += (m_taperOff - m_amount) * f;
			}
			RA3SecondaryDamageTracker::add(victim, amount);
		});
	}

	/** (rules 4, e13_dmgc; IDA round 31 C p1 2 / 3, E2; GGC_RA3_RADIUS_TEST_OLD=0) whom SecondaryDamageNugget reaches. A target
		* (7DACC0, the request's req[7]): the target alone, Amount in full whatever the Radius (by 78CDE0: the filter). No
		* target (7DADD0: a warhead's request has none): a blast at the point, R' (ra3BlastRadius, at least 1), the objects
		* the nugget's PartitionFilterTestType takes (9970F0), less KindOf UNATTACKABLE and INERT and the statuses
		* INSIDE_GARRISON, UNATTACKABLE, IN_SHIELD_SPHERE (a fixed mask, not data: the importer writes it); then 78CDE0
		* (RadiusDamageAffects: the shooter only with SELF; the filter). No arc, MinRadius, heights; bridge parts not left
		* out (they have no tracker). Each: Amount, tapered by 6F9FC0 (taperNew: R', MinRadius 0, to an integer) or as before
		* (the old distance), none when Amount is 0. Unsorted */
	void ra3SecondaryVictims(const WeaponHit &hit, Real rr, Bool taperNew) const
	{
		if (m_amount == 0.0f)
			return;
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (hit.victimID != INVALID_ID)
		{
			Object *target = TheGameLogic->findObjectByID(hit.victimID);
			if (target && m_filter.matches(target, source))
				RA3SecondaryDamageTracker::add(target, m_amount);
			return;
		}
		const Coord3D *pos = hit.pos;
		if (pos == nullptr)
			return;
		const Object *intended = hit.intendedID ? TheGameLogic->findObjectByID(hit.intendedID) : nullptr;
		const Real SEARCH_MARGIN = 100.0f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(pos, rr + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *victim = iter->first(); victim; victim = iter->next())
		{
			if (victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
				continue;
			if (m_invalidStatus.isSet() && !m_invalidStatus.matches(victim, source))
				continue;
			if (!ra3BlastReaches(m_testType, victim, *pos, rr))
				continue;
			if (m_arc < 0.99f * 360.0f && !ra3DamageInArc(source, pos, victim, 0.5f * m_arc, m_arcInverted))
				continue;
			if (!weaponAffects(hit, source, victim, intended) || !m_filter.matches(victim, source))
				continue;
			Real amount = m_amount;
			if (taperNew)
				amount = (Real)(Int)ra3TaperedDamage(m_amount, m_taperOff, 0.0f, rr, victim, pos, FALSE);
			else if (m_radius > 0.0f && m_taperOff >= 0.0f)
			{
				// the distance of before (forEachVictim's)
				Real d2 = ThePartitionManager->getDistanceSquared(victim, pos, FROM_BOUNDINGSPHERE_3D);
				if (ra3V4AimOn())
					d2 = ra3ShapeDistSqr(victim, pos, d2);
				const Real dist = (Real)sqrt(d2);
				const Real f = dist <= 0.0f ? 0.0f : dist >= m_radius ? 1.0f : dist / m_radius;
				amount += (m_taperOff - m_amount) * f;
			}
			RA3SecondaryDamageTracker::add(victim, amount);
		}
	}
};

// --- TintObjects: Red Alert 3's TintObjectsNugget (0x00469300 -> 0x00714890 -> 0x006DCAE0 -> 0x0052E280) ----------
class TintObjectsEffect : public WeaponEffect
{
public:
	WeaponObjectFilter m_filter;
	Real m_radius = 0.0f;
	Real m_preColorSec = 2.0f;
	Real m_postColorSec = 2.0f;
	Real m_sustainedColorSec = 1.0f;
	Real m_frequency = 1.0f;
	Real m_amplitude = 1.0f;
	RGBColor m_tintColor = {0.5f, 0.0f, 0.5f};

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static void parseTintColorFloats(INI *ini, void *, void *store, const void *)
	{
		RGBColor *c = static_cast<RGBColor *>(store);
		for (Int i = 0; i < 3; ++i)
		{
			const char *tok = ini->getNextTokenOrNull();
			if (!tok)
				break;
			if ((tok[0] == 'R' || tok[0] == 'r') && tok[1] == ':')
				c->red = (Real)atof(tok + 2);
			else if ((tok[0] == 'G' || tok[0] == 'g') && tok[1] == ':')
				c->green = (Real)atof(tok + 2);
			else if ((tok[0] == 'B' || tok[0] == 'b') && tok[1] == ':')
				c->blue = (Real)atof(tok + 2);
		}
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Filter", parseFilter, nullptr, offsetof( TintObjectsEffect, m_filter ) },
			{ "Radius", INI::parseReal, nullptr, offsetof( TintObjectsEffect, m_radius ) },
			{ "PreColorTime", INI::parseReal, nullptr, offsetof( TintObjectsEffect, m_preColorSec ) },
			{ "PostColorTime", INI::parseReal, nullptr, offsetof( TintObjectsEffect, m_postColorSec ) },
			{ "SustainedColorTime", INI::parseReal, nullptr, offsetof( TintObjectsEffect, m_sustainedColorSec ) },
			{ "Frequency", INI::parseReal, nullptr, offsetof( TintObjectsEffect, m_frequency ) },
			{ "Amplitude", INI::parseReal, nullptr, offsetof( TintObjectsEffect, m_amplitude ) },
			{ "TintColor", parseTintColorFloats, nullptr, offsetof( TintObjectsEffect, m_tintColor ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "TintObjects"; }
	virtual void apply(const WeaponHit &hit) const override
	{
		const char *tintOld = GGC_LOGIC_ENV("GGC_RA3_TINTOBJECTS_NUGGET_OLD");
		if (!TheGlobalData || !TheGlobalData->m_ra3Only || (tintOld != nullptr && tintOld[0] == '1'))
			return;
		if (ra3ForbiddenFor(hit))
			return;
		auto tintOne = [&](Object *v, Object *src)
		{
			if (!v || v->isEffectivelyDead())
				return;
			if (m_filter.isSet() && !m_filter.matches(v, src))
				return;
			if (Drawable *dr = v->getDrawable())
				dr->playRA3CustomTint(&m_tintColor, m_preColorSec, m_postColorSec, m_sustainedColorSec, m_frequency, m_amplitude);
			if (const ContainModuleInterface *contain = v->getContain())
			{
				if (const ContainedItemsList *items = contain->getContainedItemsList())
				{
					for (Object *rider : *items)
					{
						if (!rider || rider->isEffectivelyDead())
							continue;
						if (m_filter.isSet() && !m_filter.matches(rider, src))
							continue;
						if (Drawable *rdr = rider->getDrawable())
							rdr->playRA3CustomTint(&m_tintColor, m_preColorSec, m_postColorSec, m_sustainedColorSec, m_frequency, m_amplitude);
					}
				}
			}
		};
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *src, ObjectID, const Coord3D *)
		{
			tintOne(victim, src);
		});
	}
};

/// (XSD fixes package 1, M-14) "RA3ForbiddenUpgrade = <upgrade> ..." in any effect's block: WeaponEffect::ra3AddForbidden
template <class T>
void parseRA3Forbidden(INI *ini, void *instance, void *, const void *)
{
	WeaponEffect *self = static_cast<T *>(instance);
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		self->ra3AddForbidden(AsciiString(token));
}

/// (rules 4, E154 12-05, the package 10 B2: NUG-3) "RA3ForbiddenLeechHeld = Yes": WeaponEffect::ra3SetLeechHeld
template <class T>
void parseRA3LeechHeld(INI *ini, void *instance, void *, const void *)
{
	ini->getNextTokenOrNull();
	WeaponEffect *self = static_cast<T *>(instance);
	self->ra3SetLeechHeld();
}

/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1) "RA3Switch = <NUGGET_FRAMES | UPGNUG_ORDER> <NEW | OLD>": WeaponEffect::ra3SetSwitch
template <class T>
void parseRA3Switch(INI *ini, void *instance, void *, const void *)
{
	const char *which = ini->getNextToken();
	const char *way = ini->getNextToken();
	WeaponEffect *self = static_cast<T *>(instance);
	const Int w = stricmp(which, "NUGGET_FRAMES") == 0 ? (Int)WeaponEffect::RA3_SWITCH_NUGGET_FRAMES :
				  stricmp(which, "UPGNUG_ORDER") == 0 ? (Int)WeaponEffect::RA3_SWITCH_UPGNUG_ORDER : (Int)WeaponEffect::RA3_SWITCH_NONE;
	DEBUG_ASSERTCRASH(w != WeaponEffect::RA3_SWITCH_NONE, ("unknown RA3Switch '%s'", which));
	self->ra3SetSwitch(w, stricmp(way, "NEW") == 0);
}

template <class T>
const FieldParse *ra3ForbiddenFieldParse()
{
	static const FieldParse table[] =
	{
		{ "RA3ForbiddenUpgrade", parseRA3Forbidden<T>, nullptr, 0 },
		{ "RA3ForbiddenLeechHeld", parseRA3LeechHeld<T>, nullptr, 0 },	// (rules 4, E154 12-05, B2)
		{ "RA3Switch", parseRA3Switch<T>, nullptr, 0 },	// OpenCNC (rules 4, E204 12-08, 8f-1)
		{ nullptr, nullptr, nullptr, 0 }
	};
	return table;
}

template <class T>
WeaponEffect *parseInto(INI *ini)
{
	T *e = new T;
	allEffects().push_back(e);
	// (XSD fixes package 1, M-14) its own fields, then RA3ForbiddenUpgrade
	MultiIniFieldParse p;
	p.add(T::fieldParse());
	p.add(ra3ForbiddenFieldParse<T>());
	ini->initFromINIMulti(e, p);
	return e;
}

} // namespace

void WeaponEffect::ra3InformAtFire(const WeaponTemplate *w, const std::vector<const WeaponEffect *> &effects, const Object *source,
								   Object *victim, const Coord3D *pos, const WeaponBonus &bonus)
{
	if (w == nullptr || source == nullptr)
		return;
	const char *laserOrdOld = GGC_LOGIC_ENV("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	const Bool laserAtFire = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(laserOrdOld != nullptr && laserOrdOld[0] == '1') && w->getProjectileTemplate() != nullptr;
	if (laserAtFire)
	{
		WeaponHit hit;
		hit.weapon = w;
		hit.sourceID = source->getID();
		hit.victimID = victim ? victim->getID() : INVALID_ID;
		hit.pos = pos;
		hit.bonus = &bonus;
		hit.isProjectileDetonation = FALSE;
		hit.depth = 0;
		for (const WeaponEffect *e : effects)
			if (const LaserEffect *le = dynamic_cast<const LaserEffect *>(e))
				le->apply(hit);
	}
	if (!RA3AI::informTargetNew())
		return;
	for (const WeaponEffect *e : effects)
		if (const InformTargetEffect *it = dynamic_cast<const InformTargetEffect *>(e))
			it->informAtFire(w, source, victim, pos, bonus);
}

WeaponEffect *WeaponEffect::parse(INI *ini)
{
	const char *type = ini->getNextToken();
	if (stricmp(type, "Damage") == 0)
		return parseInto<DamageEffect>(ini);
	if (stricmp(type, "Warhead") == 0)
		return parseInto<WarheadEffect>(ini);
	if (stricmp(type, "Suppression") == 0)
		return parseInto<SuppressionEffect>(ini);
	if (stricmp(type, "SpecialPower") == 0)
		return parseInto<SpecialPowerEffect>(ini);
	if (stricmp(type, "FX") == 0)
		return parseInto<FXEffect>(ini);
	if (stricmp(type, "InformTarget") == 0)
		return parseInto<InformTargetEffect>(ini);
	if (stricmp(type, "Laser") == 0)
		return parseInto<LaserEffect>(ini);
	if (stricmp(type, "Stream") == 0)
		return parseInto<StreamEffect>(ini);
	if (stricmp(type, "SlavesAttack") == 0)
		return parseInto<SlavesAttackEffect>(ini);
	if (stricmp(type, "Delayed") == 0)
		return parseInto<DelayedEffect>(ini);
	if (stricmp(type, "Upgraded") == 0)
		return parseInto<UpgradedEffect>(ini);
	if (stricmp(type, "OCL") == 0)
		return parseInto<OCLEffect>(ini);
	if (stricmp(type, "FireOnObjects") == 0)
		return parseInto<FireOnObjectsEffect>(ini);
	if (stricmp(type, "DOT") == 0)
		return parseInto<DOTEffect>(ini);
	if (stricmp(type, "AttributeModifier") == 0)
		return parseInto<AttributeModifierEffect>(ini);
	if (stricmp(type, "Shock") == 0)
		return parseInto<ShockEffect>(ini);
	if (stricmp(type, "Paralyze") == 0)
		return parseInto<ParalyzeEffect>(ini);
	if (stricmp(type, "Attach") == 0)
		return parseInto<AttachEffect>(ini);
	if (stricmp(type, "SecondaryDamage") == 0)
		return parseInto<SecondaryDamageEffect>(ini);
	if (stricmp(type, "DamageContained") == 0)
		return parseInto<DamageContainedEffect>(ini);
	if (stricmp(type, "TintObjects") == 0)
		return parseInto<TintObjectsEffect>(ini);
	if (stricmp(type, "LiftObject") == 0)
		return parseInto<LiftObjectEffect>(ini);
	if (stricmp(type, "GrapplingHook") == 0)
		return parseInto<GrapplingHookEffect>(ini);
	if (stricmp(type, "ActivateSweep") == 0)
		return parseInto<ActivateSweepEffect>(ini);
	if (stricmp(type, "LineDamage") == 0)
	{
		DamageEffect *e = new DamageEffect;
		e->m_line = TRUE;
		allEffects().push_back(e);
		MultiIniFieldParse p;	// (XSD fixes package 1, M-14) and RA3ForbiddenUpgrade
		p.add(DamageEffect::fieldParse());
		p.add(ra3ForbiddenFieldParse<DamageEffect>());
		ini->initFromINIMulti(e, p);
		return e;
	}
	if (stricmp(type, "Standard") == 0)
	{
		static const FieldParse none[] = { { nullptr, nullptr, nullptr, 0 } };
		ini->initFromINI(nullptr, none);
		return const_cast<WeaponEffect *>(standard());
	}
	DEBUG_CRASH(("unknown weapon effect type '%s'", type));
	throw INI_INVALID_DATA;
}

// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: the 12-07 survey's 8f, its first half) see the header
static Bool ra3Switch8f1(const char *old)
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
Bool WeaponEffect::ra3NuggetFramesOn() { return ra3Switch8f1(GGC_LOGIC_ENV("GGC_RA3_NUGGET_FRAMES_OLD")); }
Bool WeaponEffect::ra3UpgNugOrderOn() { return ra3Switch8f1(GGC_LOGIC_ENV("GGC_RA3_UPGNUG_ORDER_OLD")); }
Bool WeaponEffect::ra3NuggetTestTypeOn() { return ra3Switch8f1(GGC_LOGIC_ENV("GGC_RA3_NUGGET_TESTTYPE_OLD")); }
Bool WeaponEffect::ra3PowerNuggetOn() { return ra3Switch8f1(GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD")); }
Bool WeaponEffect::ra3NuggetLog()
{
	static const Bool on = getenv("GGC_RA3_NUGGET_LOG") != nullptr && getenv("GGC_RA3_NUGGET_LOG")[0] == '1';
	return on;
}
// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) see the header and forEachVictim
Bool WeaponEffect::ra3DelayVictimsOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DELAY_VICTIMS_OLD");
	return !(old != nullptr && old[0] == '1');
}
// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD) see the header and forEachVictim
Bool WeaponEffect::ra3DelayRecordOn()
{
	if (!ra3DelayVictimsOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DELAY_RECORD_OLD");
	return !(old != nullptr && old[0] == '1');
}
Bool WeaponEffect::ra3DelayRecordPhaseOn()
{
	if (!ra3DelayRecordOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DELAY_RECORD_PHASE_OLD");
	return !(old != nullptr && old[0] == '1');
}
void WeaponEffect::ra3FixNote(const WeaponEffect *e)
{
	if (s_ra3FixIn != nullptr)
		s_ra3FixEffect = e;
}
void WeaponEffect::ra3FixReplay(const std::vector<RA3FixedVictim> *fixed)
{
	s_ra3FixIn = fixed;
	s_ra3FixEffect = nullptr;
}
/// (8f-2: DELAY_VICTIMS) whom the effects that can fix theirs reach now (WeaponEffect.cpp forEachVictim records them into `out`); the
/// others do nothing now (they run at the frame); an effect of the way not in force (RA3Switch) not either
void WeaponTemplate::ra3CaptureVictims(const WeaponHit &hit, std::vector<RA3FixedVictim> &out) const
{
	const WeaponEffect *wasEffect = s_ra3FixEffect;
	std::vector<RA3FixedVictim> *wasOut = s_ra3FixOut;
	s_ra3FixOut = &out;
	for (const WeaponEffect *e : m_effects)
	{
		if (e->ra3Inactive() || !e->ra3FixesVictims())
			continue;
		s_ra3FixEffect = e;
		e->apply(hit);
	}
	s_ra3FixOut = wasOut;
	s_ra3FixEffect = wasEffect;
}

Bool WeaponEffect::ra3Inactive() const
{
	if (m_ra3Switch == RA3_SWITCH_NONE)
		return FALSE;
	const Bool newWay = m_ra3Switch == RA3_SWITCH_NUGGET_FRAMES ? ra3NuggetFramesOn() : ra3UpgNugOrderOn();
	return newWay != m_ra3SwitchNew;
}

// (XSD fixes package 1, M-14) whether the shooter or its player has one of the upgrades that forbid this effect (as
// UpgradedEffect asks for its RequiredUpgrade); no shooter: no. An upgrade the game has not got never forbids
Bool WeaponEffect::ra3ForbiddenFor(const WeaponHit &hit) const
{
	// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3) forbidden by Crush Puppies only when its leech nugget runs
	if (m_ra3LeechHeld && !ra3LeechCrushOn())
		return FALSE;
	if (!m_ra3ForbiddenResolved)
	{
		m_ra3ForbiddenResolved = TRUE;
		for (const AsciiString &n : m_ra3ForbiddenNames)
		{
			const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(n) : nullptr;
			if (u)
				m_ra3Forbidden.push_back(u);
			else if (getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1')
				fprintf(stderr, "[ra3effects] RA3ForbiddenUpgrade %s: no such upgrade (it forbids nothing)\n", n.str());
		}
	}
	const Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (!source)
		return FALSE;
	const Player *player = source->getControllingPlayer();
	for (const UpgradeTemplate *u : m_ra3Forbidden)
		if (source->hasUpgrade(u) || (player && player->hasUpgradeComplete(u)))
			return TRUE;
	return FALSE;
}

/// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3 / M-47; claude_docs/pkg10_1205.md) see the header
Bool WeaponEffect::ra3LeechCrushOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LEECHCRUSH_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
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

const WeaponObjectFilter *WeaponEffect::createFilterFromSageString(const char *text)
{
	WeaponObjectFilter *f = new WeaponObjectFilter;
	allFilters().push_back(f);
	if (text && *text)
		f->parseString(text);
	return f;
}

namespace
{

void bindDamageTypeFromName(const std::string &name, DamageType &dst)
{
	if (name.empty())
		return;
	const Int bit = DamageTypeFlags::getSingleBitFromName(name.c_str());
	if (bit >= 0)
		dst = (DamageType)bit;
}

void bindDeathTypeFromName(const std::string &name, DeathType &dst)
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

Int bindParalyzeTypeFromName(const std::string &name)
{
	if (name.empty() || stricmp(name.c_str(), "NONE") == 0)
		return -1;
	if (stricmp(name.c_str(), "TEMPORARILY_BUSY") == 0)
		return ParalyzeEffect::kTypeTemporarilyBusy;
	Int bit = DisabledMaskType::getSingleBitFromName(name.c_str());
	if (bit < 0)
	{
		AsciiString full;
		full.format("DISABLED_%s", name.c_str());
		bit = DisabledMaskType::getSingleBitFromName(full.str());
	}
	return bit;
}

} // namespace

WeaponEffect *WeaponEffect::createFromSageBinary(const Sage::BinaryWeaponEffectSpec &spec)
{
	WeaponEffect *created = nullptr;
	switch (spec.type)
	{
	case Sage::BinaryWeaponEffectSpec::EFF_DAMAGE:
	case Sage::BinaryWeaponEffectSpec::EFF_LINEDAMAGE:
	{
		DamageEffect *e = new DamageEffect;
		e->m_line = (spec.type == Sage::BinaryWeaponEffectSpec::EFF_LINEDAMAGE) ? TRUE : FALSE;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (e->m_line)
		{
			e->m_width = SageBinaryBinder::iniQuantizeNum(spec.width);
			e->m_dynamic = spec.dynamic ? TRUE : FALSE;
			if (spec.overShoot != 0.0f)
				e->m_overShoot = SageBinaryBinder::iniQuantizeNum(spec.overShoot);
			if (spec.offsetAngleDeg != 0.0f)
				e->m_offsetAngle = SageBinaryBinder::iniQuantizeNum(spec.offsetAngleDeg);
			if (spec.leadIn != 0.0f)
				e->m_leadIn = SageBinaryBinder::iniQuantizeNum(spec.leadIn);
			if (spec.leadOut != 0.0f)
				e->m_leadOut = SageBinaryBinder::iniQuantizeNum(spec.leadOut);
		}
		else
		{
			if (spec.minRadius > 0.0f)
				e->m_minRadius = SageBinaryBinder::iniQuantizeNum(spec.minRadius);
			e->m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.taperOff);
			if (spec.hasArc)
			{
				e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
				e->m_arcInverted = spec.arcInverted ? TRUE : FALSE;
			}
			if (!spec.secondFilter.empty())
				e->m_invalidStatus.parseString(spec.secondFilter.c_str());
		}
		if (spec.hasTestType)
			e->m_testType = spec.testType;
		if (spec.hasMaxHeight)
			e->m_maxHeight = SageBinaryBinder::iniQuantizeNum(spec.maxHeight);
		if (spec.hasMaxHeightAboveTerrain)
			e->m_maxHeightAboveTerrain = SageBinaryBinder::iniQuantizeNum(spec.maxHeightAboveTerrain);
		bindDamageTypeFromName(spec.damageType, e->m_damageType);
		bindDeathTypeFromName(spec.deathType, e->m_deathType);
		if (spec.hasDamageFXType)
			e->m_damageFXType = spec.damageFXType;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		if (spec.hasMaxHealthPercent)
			e->m_maxHealthFraction = SageBinaryBinder::percentToReal(spec.maxHealthFraction);
		if (spec.hasHealShooter)
			e->m_healShooter = SageBinaryBinder::percentToReal(spec.healShooterFraction);
		if (spec.ra3LeechCrush)
		{
			e->m_ra3HealMaxHealth = SageBinaryBinder::percentToReal(spec.ra3HealMaxHealthFraction);
			e->m_ra3LeechCrush = TRUE;
		}
		if (spec.notifyOnKill)
			e->m_notifyOnKill = TRUE;
		if (spec.killShooter)
			e->m_killShooter = TRUE;
		if (spec.radiusAffectsBridges)
			e->m_radiusAffectsBridges = TRUE;
		if (spec.forceFXPosition)
			e->m_forceFXToVictim = TRUE;
		if (spec.notifyPreDamagePos)
			e->m_notifyPreDamagePos = TRUE;
		for (const Sage::BinaryWeaponDamageScalarSpec &sc : spec.scalars)
		{
			DamageScalar ds;
			ds.scalar = SageBinaryBinder::percentToReal(sc.scalarFraction);
			if (sc.hasRaw)
				ds.ra3Raw = sc.ra3Raw;
			ds.filter.parseString(sc.filter.c_str());
			e->m_scalars.push_back(std::move(ds));
		}
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_WARHEAD:
	{
		WarheadEffect *e = new WarheadEffect;
		e->m_weaponName.set(spec.targetName.c_str());
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SUPPRESSION:
	{
		SuppressionEffect *e = new SuppressionEffect;
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_duration = SageBinaryBinder::iniQuantizeNum(spec.suppressionDurationSec);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SPECIALPOWER:
	{
		SpecialPowerEffect *e = new SpecialPowerEffect;
		e->m_powerName.set(spec.targetName.c_str());
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		e->m_ra3NuggetPower = spec.ra3NuggetPower ? TRUE : FALSE;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_FX:
	{
		FXEffect *e = new FXEffect;
		if (!spec.targetName.empty())
			e->m_fx = TheFXListStore ? TheFXListStore->findFXList(spec.targetName.c_str()) : nullptr;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_INFORMTARGET:
	{
		InformTargetEffect *e = new InformTargetEffect;
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_minFudge = SageBinaryBinder::iniQuantizeNum(spec.minFudge);
		e->m_maxFudge = SageBinaryBinder::iniQuantizeNum(spec.maxFudge);
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_LASER:
	{
		LaserEffect *e = new LaserEffect;
		e->m_laserId = spec.beamId;
		e->m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (spec.overShoot != 0.0f)
			e->m_overShoot = SageBinaryBinder::iniQuantizeNum(spec.overShoot);
		e->m_onlyIfInactive = spec.onlyIfInactive ? TRUE : FALSE;
		if (!spec.hitGroundFX.empty())
			e->m_hitGroundFX = TheFXListStore ? TheFXListStore->findFXList(spec.hitGroundFX.c_str()) : nullptr;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_STREAM:
	{
		StreamEffect *e = new StreamEffect;
		e->m_streamId = spec.beamId;
		e->m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SLAVESATTACK:
	{
		SlavesAttackEffect *e = new SlavesAttackEffect;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_DELAYED:
	{
		DelayedEffect *e = new DelayedEffect;
		e->m_delay = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		e->m_weaponName.set(spec.targetName.c_str());
		e->m_ra3DelayFrames = spec.ra3Frames1;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_UPGRADED:
	{
		UpgradedEffect *e = new UpgradedEffect;
		for (const std::string &un : spec.upgradeNames)
			e->m_upgradeNames.push_back(AsciiString(un.c_str()));
		e->m_weaponName.set(spec.targetName.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_OCL:
	{
		OCLEffect *e = new OCLEffect;
		e->m_oclName.set(spec.targetName.c_str());
		e->m_atTarget = spec.atTarget ? TRUE : FALSE;
		e->m_attackVictim = spec.attackVictim ? TRUE : FALSE;
		e->m_returnToSource = spec.returnToSource ? TRUE : FALSE;
		e->m_primaryIsVictim = spec.primaryIsVictim ? TRUE : FALSE;
		e->m_attachToPrimary = spec.attachToPrimary ? TRUE : FALSE;
		e->m_ownedBySecondary = spec.ownedBySecondary ? TRUE : FALSE;
		e->m_reflectToSource = spec.reflectToSource ? TRUE : FALSE;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_FIREONOBJECTS:
	{
		FireOnObjectsEffect *e = new FireOnObjectsEffect;
		e->m_weaponName.set(spec.targetName.c_str());
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (spec.hasTestType)
			e->m_ra3TestType = spec.testType;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		e->m_aliveOnly = spec.aliveOnly ? TRUE : FALSE;
		if (spec.hasFireOnVictimObject)
			e->m_fireOnVictimObject = spec.fireOnVictimObject ? TRUE : FALSE;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_DOT:
	{
		DOTEffect *e = new DOTEffect;
		e->m_damage = SageBinaryBinder::iniQuantizeNum(spec.amount);
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_interval = SageBinaryBinder::msToFramesDuration(spec.intervalMs);
		if (spec.ra3Frames1 >= 0)
			e->m_ra3IntervalFrames = spec.ra3Frames1;
		if (spec.hasDuration)
			e->m_duration = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (spec.ra3Frames2 >= 0)
			e->m_ra3DurationFrames = spec.ra3Frames2;
		bindDamageTypeFromName(spec.damageType, e->m_damageType);
		bindDeathTypeFromName(spec.deathType, e->m_deathType);
		e->m_removeIfHealed = spec.removeIfHealed ? TRUE : FALSE;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_ATTRIBUTEMODIFIER:
	{
		AttributeModifierEffect *e = new AttributeModifierEffect;
		if (!spec.targetName.empty())
			e->m_modifier.set(spec.targetName.c_str());
		if (!spec.secondName.empty())
			e->m_ownerModifier.set(spec.secondName.c_str());
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (spec.hasTestType)
			e->m_ra3TestType = spec.testType;
		if (spec.hasArc)
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		if (spec.hasDamageFXType)
			e->m_damageFXType = spec.damageFXType;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SHOCK:
	{
		ShockEffect *e = new ShockEffect;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.shockTaperOff);
		if (spec.hasArc)
		{
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
			e->m_arcInverted = spec.arcInverted ? TRUE : FALSE;
		}
		e->m_zMult = SageBinaryBinder::iniQuantizeNum(spec.zMult);
		e->m_skipStunned = spec.skipStunned ? TRUE : FALSE;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		if (!spec.secondFilter.empty())
			e->m_killFilter.parseString(spec.secondFilter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_PARALYZE:
	{
		ParalyzeEffect *e = new ParalyzeEffect;
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (spec.hasArc)
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		e->m_duration = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (spec.ra3Frames1 >= 0)
			e->m_ra3DurationFrames = spec.ra3Frames1;
		e->m_type = bindParalyzeTypeFromName(spec.paralyzeType);
		e->m_remove = bindParalyzeTypeFromName(spec.removeParalyzeType);
		e->m_onlyAffectOwner = spec.onlyAffectOwner ? TRUE : FALSE;
		if (!spec.targetName.empty())
			e->m_fx = TheFXListStore ? TheFXListStore->findFXList(spec.targetName.c_str()) : nullptr;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_ATTACH:
	{
		AttachEffect *e = new AttachEffect;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (!spec.attachModuleId.empty())
			e->m_attachModuleId.set(spec.attachModuleId.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SECONDARYDAMAGE:
	{
		SecondaryDamageEffect *e = new SecondaryDamageEffect;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		if (spec.radius > 0.0f)
		{
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
			e->m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.taperOff);
		}
		if (spec.hasArc)
		{
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
			e->m_arcInverted = spec.arcInverted ? TRUE : FALSE;
		}
		if (spec.hasTestType)
			e->m_testType = spec.testType;
		if (!spec.secondFilter.empty())
			e->m_invalidStatus.parseString(spec.secondFilter.c_str());
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_DAMAGECONTAINED:
	{
		DamageContainedEffect *e = new DamageContainedEffect;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_maxUnits = spec.maxUnits;
		bindDamageTypeFromName(spec.damageType, e->m_damageType);
		bindDeathTypeFromName(spec.deathType, e->m_deathType);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		if (!spec.secondFilter.empty())
			e->m_inside.parseString(spec.secondFilter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_LIFTOBJECT:
	{
		LiftObjectEffect *e = new LiftObjectEffect;
		e->m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_GRAPPLINGHOOK:
	{
		GrapplingHookEffect *e = new GrapplingHookEffect;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_ACTIVATESWEEP:
	{
		ActivateSweepEffect *e = new ActivateSweepEffect;
		e->m_circle = spec.circle ? TRUE : FALSE;
		e->m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_TINTOBJECTS:
	{
		TintObjectsEffect *e = new TintObjectsEffect;
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_preColorSec = SageBinaryBinder::iniQuantizeNum(spec.preColorSec);
		e->m_postColorSec = SageBinaryBinder::iniQuantizeNum(spec.postColorSec);
		e->m_sustainedColorSec = SageBinaryBinder::iniQuantizeNum(spec.sustainedColorSec);
		e->m_frequency = SageBinaryBinder::iniQuantizeNum(spec.frequency);
		e->m_amplitude = SageBinaryBinder::iniQuantizeNum(spec.amplitude);
		e->m_tintColor.red = SageBinaryBinder::iniQuantizeNum(spec.tintR);
		e->m_tintColor.green = SageBinaryBinder::iniQuantizeNum(spec.tintG);
		e->m_tintColor.blue = SageBinaryBinder::iniQuantizeNum(spec.tintB);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	}
	if (!created)
		return const_cast<WeaponEffect *>(standard());
	allEffects().push_back(created);
	for (const std::string &fu : spec.ra3ForbiddenUpgrades)
		created->ra3AddForbidden(AsciiString(fu.c_str()));
	if (spec.ra3ForbiddenLeechHeld)
		created->ra3SetLeechHeld();
	if (spec.ra3Switch != 0)
		created->ra3SetSwitch(spec.ra3Switch, spec.ra3SwitchNew ? TRUE : FALSE);
	return created;
}

void WeaponEffect::deleteAll()
{
	for (WeaponEffect *e : allEffects())
		delete e;
	allEffects().clear();
	for (WeaponNuggetCheck *n : allNuggetChecks())
		delete n;
	allNuggetChecks().clear();
	for (WeaponObjectFilter *f : allFilters())
		delete f;
	allFilters().clear();
}

//-------------------------------------------------------------------------------------------------
// (R11.2 (4)) WeaponNuggetCheck
//-------------------------------------------------------------------------------------------------
namespace
{

void parseCheckNames(INI *ini, void *, void *store, const void *)
{
	std::vector<AsciiString> *names = static_cast<std::vector<AsciiString> *>(store);
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		names->push_back(AsciiString(token));
}

void parseCheckFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

void parseCheckScalar(INI *ini, void *, void *store, const void *)
{
	std::pair<Real, WeaponObjectFilter> d;
	d.first = INI::scanPercentToReal(ini->getNextToken());
	d.second.parse(ini);
	static_cast<std::vector<std::pair<Real, WeaponObjectFilter> > *>(store)->push_back(d);
}

const FieldParse *nuggetCheckFieldParse()
{
	static const FieldParse table[] =
	{
		{ "Upgrade",    parseCheckNames,                         nullptr, offsetof( WeaponNuggetCheck, m_upgradeNames ) },
		{ "Filter",     parseCheckFilter,                        nullptr, offsetof( WeaponNuggetCheck, m_filter ) },
		{ "Amount",     INI::parseReal,                          nullptr, offsetof( WeaponNuggetCheck, m_amount ) },
		{ "DamageType", DamageTypeFlags::parseSingleBitFromINI,  nullptr, offsetof( WeaponNuggetCheck, m_damageType ) },
		{ "Scalar",     parseCheckScalar,                        nullptr, offsetof( WeaponNuggetCheck, m_scalars ) },
		{ "Warhead",    INI::parseAsciiString,                   nullptr, offsetof( WeaponNuggetCheck, m_warheadName ) },
		{ "Inside",     parseCheckFilter,                        nullptr, offsetof( WeaponNuggetCheck, m_inside ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	return table;
}

} // namespace

//-------------------------------------------------------------------------------------------------
WeaponNuggetCheck *WeaponNuggetCheck::parse(INI *ini)
{
	static const char *const KINDS[] = { "ATTACK", "DAMAGE", "PROJECTILE", "CONTAINED", "ALWAYS", "NOT_ATTACK" };
	const char *kind = ini->getNextToken();
	WeaponNuggetCheck *n = new WeaponNuggetCheck;
	allNuggetChecks().push_back(n);
	Bool known = FALSE;
	for (Int i = 0; i < (Int)ARRAY_SIZE(KINDS); ++i)
		if (stricmp(kind, KINDS[i]) == 0)
		{
			n->m_kind = (Kind)i;
			known = TRUE;
		}
	DEBUG_ASSERTCRASH(known, ("unknown RA3Nugget kind '%s'", kind));
	ini->initFromINI(n, nuggetCheckFieldParse());
	return n;
}

//-------------------------------------------------------------------------------------------------
WeaponNuggetCheck *WeaponNuggetCheck::createFromSageBinary(const Sage::BinaryWeaponNuggetCheckSpec &spec)
{
	WeaponNuggetCheck *n = new WeaponNuggetCheck;
	allNuggetChecks().push_back(n);
	n->m_kind = (Kind)(Int)spec.kind;
	for (const std::string &un : spec.upgradeNames)
		n->m_upgradeNames.push_back(AsciiString(un.c_str()));
	if (!spec.filter.empty())
		n->m_filter.parseString(spec.filter.c_str());
	if (n->m_kind == KIND_DAMAGE)
	{
		n->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		bindDamageTypeFromName(spec.damageType, n->m_damageType);
		for (const auto &sc : spec.scalars)
		{
			std::pair<Real, WeaponObjectFilter> d;
			d.first = SageBinaryBinder::percentToReal(sc.first);
			d.second.parseString(sc.second.c_str());
			n->m_scalars.push_back(std::move(d));
		}
	}
	else if (n->m_kind == KIND_PROJECTILE)
	{
		if (!spec.warheadName.empty())
			n->m_warheadName.set(spec.warheadName.c_str());
	}
	else if (n->m_kind == KIND_CONTAINED)
	{
		if (!spec.insideFilter.empty())
			n->m_inside.parseString(spec.insideFilter.c_str());
	}
	return n;
}

//-------------------------------------------------------------------------------------------------
void WeaponNuggetCheck::resolve() const
{
	if (m_resolved)
		return;
	m_resolved = TRUE;
	if (!m_warheadName.isEmpty() && TheWeaponStore)
		m_warhead = TheWeaponStore->findWeaponTemplate(m_warheadName);
	for (const AsciiString &u : m_upgradeNames)
		if (const UpgradeTemplate *t = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(u) : nullptr)
			m_upgrades.push_back(t);
}

//-------------------------------------------------------------------------------------------------
/** WeaponEffect.h; the original: 0x747260, 0x78CDE0 and each kind's own check */
//-------------------------------------------------------------------------------------------------
Bool WeaponNuggetCheck::legalAttack(const Object *victim, const Object *source, Int depth, Bool isForced) const
{
	if (m_kind == KIND_NOT_ATTACK)
		return FALSE;
	if (m_kind == KIND_ALWAYS)
		return TRUE;
	resolve();
	// the shooter, or its player, has one of its upgrades (no shooter: not legal)
	if (!m_upgradeNames.empty())
	{
		if (!source)
			return FALSE;
		const Player *player = source->getControllingPlayer();
		Bool has = FALSE;
		for (const UpgradeTemplate *u : m_upgrades)
			has |= source->hasUpgrade(u) || (player && player->hasUpgradeComplete(u));
		if (!has)
			return FALSE;
	}
	// no shooter: legal
	if (!source)
		return TRUE;
	const Bool ignoreRel = isForced && WeaponSet::ra3ForceAttackFriendOn() && m_filter.getRA3Relationships() != 0;
	if (m_filter.isSet() && !m_filter.matches(victim, source, ignoreRel))
		return FALSE;
	switch (m_kind)
	{
		case KIND_DAMAGE:
		{
			// what it would do there: Amount, times the first Scalar that takes it, by the victim's armour (0x75B330,
			// ActiveBody 0x764DD0: healing one at full health is nothing)
			Real amount = m_amount;
			for (const auto &d : m_scalars)
				if (d.second.matches(victim, source))
				{
					amount *= d.first;
					break;
				}
			if (amount <= 0.0f)
				return FALSE;
			if (m_damageType == DAMAGE_HEALING)
			{
				const BodyModuleInterface *body = victim->getBodyModule();
				if (body && body->getHealth() >= body->getMaxHealth())
					return FALSE;
			}
			DamageInfoInput info;
			info.m_damageType = m_damageType;
			info.m_deathType = DEATH_NORMAL;
			info.m_sourceID = source->getID();
			info.m_amount = amount;
			return victim->estimateDamage(info) > 0.0f;
		}
		case KIND_PROJECTILE:
			// its warhead's classes, and what the warhead can target
			if (!m_warhead)
				return TRUE;
			if (!WeaponSet::antiMaskTakes(m_warhead->getAntiMask(), victim, m_warhead->getForbiddenAntiMask()))
				return FALSE;
			return depth >= MAX_WARHEAD_DEPTH || !m_warhead->hasRA3Nuggets() || m_warhead->ra3NuggetsAllow(victim, source, depth + 1, isForced);
		case KIND_CONTAINED:
		{
			// one of those inside it passes Inside
			const ContainModuleInterface *contain = victim->getContain();
			if (!contain)
				return FALSE;
			const ContainedItemsList *items = contain->getContainedItemsList();
			if (!items)
				return FALSE;
			for (const Object *in : *items)
				if (in && (!m_inside.isSet() || m_inside.matches(in, source)))
					return TRUE;
			return FALSE;
		}
		default:
			return TRUE;
	}
}
