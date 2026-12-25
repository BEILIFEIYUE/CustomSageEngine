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
// RA3ObjectFilter.cpp -- Standalone 1:1 Red Alert 3 / Uprising ObjectFilter
// (retail 0x004E39C0 / 0x004DFF50 / 0x004DC740).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3ObjectFilter.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/Player.h"
#include "Common/RA3Game.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace
{

Bool sameFilterThingName(const AsciiString &filterThing, const AsciiString &victimName)
{
	if (filterThing.compareNoCase(victimName) == 0)
		return TRUE;
	if (!Sage::isDualMode())
		return FALSE;
	const std::string a = Sage::dataObjectName(filterThing.str());
	const std::string b = Sage::dataObjectName(victimName.str());
	return _stricmp(a.c_str(), b.c_str()) == 0;
}

Bool matchesFilterThingHash(const std::vector<UnsignedInt> &hashes, const AsciiString &victimName)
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

Bool ra3KindOfNew()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_KINDOF_OLD") && GGC_LOGIC_ENV("GGC_RA3_KINDOF_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game();
}

void resolveHashTemplates(const std::vector<UnsignedInt> &hashes,
	const std::vector<AsciiString> &names,
	std::vector<const ThingTemplate *> &out)
{
	if (!TheThingFactory)
		return;
	for (const AsciiString &t : names)
		if (const ThingTemplate *tt = TheThingFactory->findTemplate(t, FALSE))
			out.push_back(tt);
	if (hashes.empty())
		return;
	SageAssetManager *mgrs[2] = { TheSageAssetManager, TheRauAssetManager };
	for (UnsignedInt h : hashes)
	{
		if (!h)
			continue;
		for (SageAssetManager *mgr : mgrs)
		{
			if (!mgr)
				continue;
			const Sage::Asset *a = mgr->find(Sage::hash("GameObject"), h);
			if (!a)
				continue;
			Sage::ScopedGame sg(mgr->game());
			const std::string engName = Sage::objectName(a->instanceName());
			if (const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(engName.c_str()), FALSE))
				out.push_back(tt);
		}
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3ObjectFilter::RA3ObjectFilter()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilter::clear()
{
	m_set = FALSE;
	m_rule = RULE_ALL;
	m_alignment = ALIGNMENT_NONE;
	m_include.clear();
	m_exclude.clear();
	m_status.clear();
	m_statusExclude.clear();
	m_relationships = 0;
	m_includeThings.clear();
	m_excludeThings.clear();
	m_includeThingHashes.clear();
	m_excludeThingHashes.clear();
	m_ra3Status.clear();
	m_ra3StatusExclude.clear();
	m_conditions.clear();
	m_conditionsExclude.clear();
	m_includeTemplates.clear();
	m_excludeTemplates.clear();
	m_includeTemplatesResolved = FALSE;
	m_excludeTemplatesResolved = FALSE;
	m_ra3Include.clear();
	m_ra3Exclude.clear();
	m_ra3KindsKnown = TRUE;
	m_ra3KindsAlways = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilter::initFromTokenObject(const Sage::TokenObject &tok, Sage::Game game)
{
	clear();
	if (!tok.valid())
		return;

	Sage::ScopedGame sg(game);
	m_set = TRUE;

	// Retail binary Rule enum (0x004DC740): 0 = UNPARSED, 1 = ALL, 2 = ANY, 3 = NONE (default NONE = 3)
	const Int rawRule = tok.has("Rule") ? tok.getInt("Rule", 3) : 3;
	switch (rawRule)
	{
		case 1: m_rule = RULE_ALL; break;
		case 2: m_rule = RULE_ANY; break;
		case 3: m_rule = RULE_NONE; break;
		case 0:
		default: m_rule = RULE_UNPARSED; break;
	}

	const std::vector<uint32_t> relWords = tok.getFlags("Relationship", 1);
	m_relationships = relWords.empty() ? 0u : (UnsignedInt)relWords[0];

	const Int align = tok.has("Alignment") ? tok.getInt("Alignment", 0) : 0;
	if (align == 1)
		m_alignment = ALIGNMENT_EVIL;
	else if (align == 2)
		m_alignment = ALIGNMENT_GOOD;
	else
		m_alignment = ALIGNMENT_NONE;

	auto loadKinds = [&](const char *field, KindOfMaskType &engMask, std::vector<Int> &ra3Bits)
	{
		const std::vector<uint32_t> words = tok.getFlags(field, Sage::KindOfWords);
		for (size_t w = 0; w < words.size(); ++w)
		{
			if (!words[w])
				continue;
			for (Int b = 0; b < 32; ++b)
			{
				if (!((words[w] >> b) & 1u))
					continue;
				const Int bitIdx = (Int)(w * 32 + b);
				const char *kname = Sage::enumName(Sage::KindOfNames, bitIdx);
				if (kname)
				{
					const Int engBit = KindOfMaskType::getSingleBitFromName(kname);
					if (engBit >= 0)
						engMask.set(engBit);
					const Int ra3Bit = RA3GameObjectTemplate::kindOfBit(kname);
					if (ra3Bit >= 0)
						ra3Bits.push_back(ra3Bit);
					else
						ra3Bits.push_back(bitIdx);
				}
				else
				{
					ra3Bits.push_back(bitIdx);
				}
			}
		}
	};
	loadKinds("Include", m_include, m_ra3Include);
	loadKinds("Exclude", m_exclude, m_ra3Exclude);

	auto loadStatuses = [&](const char *field, ObjectStatusMaskType &engMask, std::vector<AsciiString> &ra3List)
	{
		const std::vector<uint32_t> words = tok.getFlags(field, Sage::ObjectStatusWords);
		for (size_t w = 0; w < words.size(); ++w)
		{
			if (!words[w])
				continue;
			for (Int b = 0; b < 32; ++b)
			{
				if (!((words[w] >> b) & 1u))
					continue;
				const Int bitIdx = (Int)(w * 32 + b);
				const char *sname = Sage::enumName(Sage::ObjectStatusNames, bitIdx);
				if (!sname)
					continue;
				const Int engBit = ObjectStatusMaskType::getSingleBitFromName(sname);
				if (engBit >= 0)
					engMask.set(engBit);
				else if (RA3WeaponStatuses::statusIndex(sname) >= 0)
					ra3List.push_back(AsciiString(sname));
			}
		}
	};
	loadStatuses("StatusBitFlags", m_status, m_ra3Status);
	loadStatuses("StatusBitFlagsExclude", m_statusExclude, m_ra3StatusExclude);

	for (uint32_t id : tok.ids("IncludeThing"))
		if (id)
			m_includeThingHashes.push_back((UnsignedInt)id);
	for (uint32_t id : tok.ids("ExcludeThing"))
		if (id)
			m_excludeThingHashes.push_back((UnsignedInt)id);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilter::parse(INI *ini)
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

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilter::parseString(const char *text)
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
			m_relationships |= 1u;
		else if (stricmp(token, "ENEMIES") == 0)
			m_relationships |= 2u;
		else if (stricmp(token, "NEUTRAL") == 0)
			m_relationships |= 4u;
		else if (stricmp(token, "SAME_PLAYER") == 0)
			m_relationships |= 8u;
		else
		{
			const Bool minus = token[0] == '-';
			const char *name = token[0] == '-' || token[0] == '+' ? token + 1 : token;
			if (strnicmp(name, "ALIGNMENT:", 10) == 0)
			{
				if (stricmp(name + 10, "EVIL") == 0)
					m_alignment = ALIGNMENT_EVIL;
				else if (stricmp(name + 10, "GOOD") == 0)
					m_alignment = ALIGNMENT_GOOD;
				else
					m_alignment = ALIGNMENT_NONE;
			}
			else if (strnicmp(name, "STATUS:", 7) == 0)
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
				const Int ra3 = RA3GameObjectTemplate::kindOfBit(name);
				if (ra3 >= 0)
					(minus ? m_ra3Exclude : m_ra3Include).push_back(ra3);
				else
					m_ra3KindsKnown = FALSE;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (4D9310, E1) the filter's Relationship (1 ALLIES, 2 ENEMIES, 4 NEUTRAL, 8 SAME_PLAYER) against what the victim's team is to
/// the player: an ally passes by ALLIES, or by SAME_PLAYER when it is his own
static Bool passesFor(UnsignedInt wanted, const Object *victim, const Player *player)
{
	const Team *team = victim->getTeam();
	switch (team ? player->getRelationship(team) : NEUTRAL)
	{
		case ENEMIES: return (wanted & 2u) != 0;
		case ALLIES: return (wanted & 1u) != 0 || ((wanted & 8u) != 0 && victim->getControllingPlayer() == player);
		default: return (wanted & 4u) != 0;
	}
}

//-------------------------------------------------------------------------------------------------
/** (4E39C0, E1) by the source's player. (1.12 takes no player for a neutral; ours has callers that have no source, and mean
	* anyone) */
Bool RA3ObjectFilter::relationshipAllows(const Object *victim, const Object *source) const
{
	if (!m_relationships || !source)
		return TRUE;
	const Player *player = source->getControllingPlayer();
	if (player && victim && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_FILTER_PLAYER_OLD")))
		return passesFor(m_relationships, victim, player);
	const Relationship to = source->getRelationship(victim);
	const UnsignedInt own = player && player == victim->getControllingPlayer() ? 8u : 0u;
	return (m_relationships & (own | (to == ALLIES ? 1u : to == ENEMIES ? 2u : 4u))) != 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilter::relationshipAllowsPlayer(const Object *victim, const Player *sourcePlayer) const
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
Bool RA3ObjectFilter::alignmentAllowsTemplate(const ThingTemplate *vt) const
{
	if (m_alignment == ALIGNMENT_NONE || !vt)
		return TRUE;
	// Retail RA3 GameObject has no Alignment field (default NONE = 0), so EVIL / GOOD reject if demanded
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilter::conditionsAllow(const Object *victim) const
{
	if (m_conditions.empty() && m_conditionsExclude.empty())
		return TRUE;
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
Bool RA3ObjectFilter::includesThingTemplate(const ThingTemplate *tmpl) const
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
		resolveHashTemplates(m_includeThingHashes, m_includeThings, m_includeTemplates);
	}
	for (const ThingTemplate *tt : m_includeTemplates)
		if (tmpl->isEquivalentTo(tt))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilter::excludesThingTemplate(const ThingTemplate *tmpl) const
{
	if (!tmpl || (m_excludeThings.empty() && m_excludeThingHashes.empty()))
		return FALSE;
	const AsciiString &name = tmpl->getName();
	for (const AsciiString &t : m_excludeThings)
		if (sameFilterThingName(t, name))
			return TRUE;
	if (matchesFilterThingHash(m_excludeThingHashes, name))
		return TRUE;
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD")[0] == '1';
	if (!old2)
	{
		if (!m_excludeTemplatesResolved && TheThingFactory)
		{
			m_excludeTemplatesResolved = TRUE;
			resolveHashTemplates(m_excludeThingHashes, m_excludeThings, m_excludeTemplates);
		}
		for (const ThingTemplate *tt : m_excludeTemplates)
			if (tmpl->isEquivalentTo(tt))
				return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilter::includesThing(const Object *victim) const
{
	return victim ? includesThingTemplate(victim->getTemplate()) : FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilter::ra3KindsPass(const ThingTemplate *vt, Bool old2) const
{
	for (Int bit : m_ra3Exclude)
		if (RA3GameObjectTemplate::of(vt).hasKindOfBit(bit))
			return FALSE;
	if (m_rule == RULE_ALL)
		return TRUE;
	if (m_rule == RULE_UNPARSED || m_ra3Include.empty())
		return FALSE;
	const Bool every = m_rule == RULE_NONE && !old2;
	for (Int bit : m_ra3Include)
		if (RA3GameObjectTemplate::of(vt).hasKindOfBit(bit) != every)
			return !every;
	return every;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilter::matchesTemplate(const ThingTemplate *vt, const Player *victimPlayer, const Object *source) const
{
	if (!m_set)
		return TRUE;
	if (!vt)
		return FALSE;
	if (!alignmentAllowsTemplate(vt))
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
	if (excludesThingTemplate(vt))
		return FALSE;
	const Bool ra3Kinds = m_ra3KindsKnown && RA3GameObjectTemplate::of(vt).hasKindOf() && (m_ra3KindsAlways || ra3KindOfNew());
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
Bool RA3ObjectFilter::matchesRA3(const Object *victim, const Object *source, Bool ignoreRelationship) const
{
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD")[0] == '1';
	if (!alignmentAllowsTemplate(victim->getTemplate()))
		return FALSE;
	if (!ignoreRelationship && !relationshipAllows(victim, source))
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
	{
		named = includesThing(victim);
	}
	if (!named)
	{
		if (excludesThingTemplate(victim->getTemplate()))
			return FALSE;
		const ThingTemplate *vt = victim->getTemplate();
		const Bool ra3Kinds = m_ra3KindsKnown && RA3GameObjectTemplate::of(vt).hasKindOf() && (m_ra3KindsAlways || ra3KindOfNew());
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
				if (m_rule == RULE_NONE && RA3Game::gapLogging())
					RA3Game::gapNote("rule", "ObjectFilter Rule=NONE with Include taken as any of them", victim->getTemplate()->getName().str());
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
Bool RA3ObjectFilter::matches(const Object *victim, const Object *source, Bool ignoreRelationship) const
{
	if (!m_set)
		return TRUE;
	if (!victim)
		return FALSE;
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD")[0] == '1';
	if (!old && TheGlobalData->m_ra3Only)
		return matchesRA3(victim, source, ignoreRelationship);
	const AsciiString &name = victim->getTemplate()->getName();
	for (const AsciiString &t : m_excludeThings)
		if (sameFilterThingName(t, name))
			return FALSE;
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
Bool RA3ObjectFilter::matchesRA3Player(const Object *victim, const Player *sourcePlayer) const
{
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER2_OLD")[0] == '1';
	if (!alignmentAllowsTemplate(victim->getTemplate()))
		return FALSE;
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
	{
		named = includesThing(victim);
	}
	if (!named)
	{
		if (excludesThingTemplate(victim->getTemplate()))
			return FALSE;
		const ThingTemplate *vt = victim->getTemplate();
		const Bool ra3Kinds = m_ra3KindsKnown && RA3GameObjectTemplate::of(vt).hasKindOf() && (m_ra3KindsAlways || ra3KindOfNew());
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
Bool RA3ObjectFilter::matchesForPlayer(const Object *victim, const Player *sourcePlayer) const
{
	if (!m_set)
		return TRUE;
	if (!victim)
		return FALSE;
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FILTER_OLD")[0] == '1';
	if (!old && TheGlobalData->m_ra3Only)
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
