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

// RA3AIData.cpp -- OpenCNC (R8.1): Red Alert 3's skirmish AI data. See RA3AIData.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIData.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>

#include "RA3AILayout.inl"

namespace RA3AI
{

const char *const ROOT_TYPES[] = {
	"AIPersonalityDefinition", "AIStrategicStateDefinition", "AIBuildStateDefinition", "AIBudgetStateDefinition",
	"AIStrategicStateName", "AIMicroManagerData", "AITargetingHeuristic", "SkirmishOpeningMove", "ArmyDefinition",
	"AIData",
};
const int ROOT_TYPE_COUNT = sizeof(ROOT_TYPES) / sizeof(ROOT_TYPES[0]);

const Sage::XmlLayout &layout()
{
	return RA3AILayout::s_layout;
}

namespace
{

const Sage::Asset *newest(const Sage::Asset *listed)
{
	if (!TheSageAssetManager || !listed)
		return nullptr;
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (a && !db.ensureData(a))
		return nullptr;
	return a;
}

} // namespace

Sage::XmlView find(const char *type, UnsignedInt instanceId)
{
	if (!TheSageAssetManager)
		return Sage::XmlView();
	return Sage::XmlView::of(newest(TheSageAssetManager->find(Sage::hash(type), instanceId)), layout());
}

Sage::XmlView find(const char *type, const char *name)
{
	return find(type, Sage::instanceHash(name));
}

std::vector<Sage::XmlView> all(const char *type)
{
	std::vector<Sage::XmlView> out;
	if (!TheSageAssetManager)
		return out;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all(Sage::hash(type)))
	{
		Sage::XmlView v = Sage::XmlView::of(newest(listed), layout());
		if (v.valid())
			out.push_back(v);
	}
	std::sort(out.begin(), out.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
		return _stricmp(a.asset()->instanceName(), b.asset()->instanceName()) < 0;
	});
	// (the same asset listed twice: once)
	out.erase(std::unique(out.begin(), out.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
		return a.asset() == b.asset();
	}), out.end());
	return out;
}

Int dump(const char *path)
{
	if (!TheSageAssetManager)
		return -1;
	// names for the ids (instance ids: of any asset loaded)
	std::unordered_map<UnsignedInt, const char *> names;
	for (const Sage::AssetStream *s : TheSageAssetManager->database().streams())
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			names.emplace(a.instanceId, a.instanceName());
		}
	const Sage::XmlView::Names nameOf = [&names](uint32_t id) -> const char * {
		auto it = names.find(id);
		return it == names.end() ? nullptr : it->second;
	};

	std::string out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<RA3AIDump>\n";
	std::vector<std::string> warnings;
	Int count = 0;
	std::string counts;
	for (Int t = 0; t < ROOT_TYPE_COUNT; ++t)
	{
		const std::vector<Sage::XmlView> list = all(ROOT_TYPES[t]);
		for (const Sage::XmlView &v : list)
		{
			std::vector<std::string> w;
			v.dump(out, nameOf, &w);
			for (const std::string &s : w)
				warnings.push_back(std::string(v.asset()->name) + ": " + s);
			++count;
		}
		char buf[96];
		snprintf(buf, sizeof(buf), "%s%s %d", counts.empty() ? "" : ", ", ROOT_TYPES[t], static_cast<int>(list.size()));
		counts += buf;
	}
	out += "</RA3AIDump>\n";
	FILE *f = fopen(path, "wb");
	if (!f)
	{
		fprintf(stderr, "[ra3ai] dump: cannot write %s\n", path);
		return -1;
	}
	fwrite(out.data(), 1, out.size(), f);
	fclose(f);
	std::sort(warnings.begin(), warnings.end());
	warnings.erase(std::unique(warnings.begin(), warnings.end()), warnings.end());
	for (const std::string &w : warnings)
		fprintf(stderr, "[ra3ai] warning: %s\n", w.c_str());
	fprintf(stderr, "[ra3ai] dump: %d assets (%s), %d warnings -> %s\n", static_cast<int>(count), counts.c_str(),
	        static_cast<int>(warnings.size()), path);
	return count;
}

Bool runDump()
{
	if (!TheGlobalData || TheGlobalData->m_ra3AIDump.isEmpty())
		return FALSE;
	dump(TheGlobalData->m_ra3AIDump.str());
	return TRUE;
}

// --- the data as the AI plays by it (R8.2) ------------------------------------------------------------------------

const char *difficultyName(Int difficulty)
{
	static const char *const NAMES[] = {"easy", "medium", "hard", "brutal"};
	return difficulty >= 0 && difficulty < DIFFICULTY_COUNT ? NAMES[difficulty] : "?";
}

Int difficultyByName(const char *name)
{
	for (Int d = 0; name && d < DIFFICULTY_COUNT; ++d)
		if (_stricmp(name, difficultyName(d)) == 0)
			return d;
	return -1;
}

const char *accountName(Int account)
{
	static const char *const NAMES[] = {"INVESTMENT", "SPECIAL_OPERATIONS", "PRODUCTION", "DEFENSE", "TECHNOLOGY",
	                                    "SLUSH_FUND"};
	return account >= 0 && account < ACCOUNT_COUNT ? NAMES[account] : "?";
}

const char *heuristicName(Int kind)
{
	static const char *const NAMES[] = {
		"ConstantHeuristic", "TimerHeuristic", "IntervalHeuristic", "PowerAdvantageHeuristic",
		"IncomeAdvantageHeuristic", "EnemyNearbyHeuristic", "StructureOrHarvesterUnderAttackHeuristic",
		"ProductionAdvantageHeuristic", "OpeningMoveHeuristic", "HarvesterCapHeuristic", "ResourceNodeShareHeuristic",
		"TechBuildingShareHeuristic", "MoneyHeuristic", "TimeSinceLastExpansionHeuristic", "IsBuildingHeuristic",
		"AllNearbyNodesFullHeuristic", "OpenNodeHeuristic", "GarrisonHeuristic", "PathToTargetHeuristic",
		"BridgeExistsHeuristic", "ObjectOfTypeExistsHeuristic", "CanBuildBuildingsOnSurfaceHeuristic",
		"ScriptedFlagHeuristic", "BeaconExistsHeuristic", "StrategicDirectiveHeuristic", "RedAlertHeuristic",
		"OpponentFundsHeuristic", "LinearCombinationHeuristic",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == H_COUNT, "a name for each heuristic");
	return kind >= 0 && kind < H_COUNT ? NAMES[kind] : "?";
}

namespace
{

/// what is compiled for a game (resetData drops it)
struct Compiled
{
	std::map<UnsignedInt, const ThingTemplate *> things;
	std::map<const Sage::Asset *, std::unique_ptr<StateDef>> states;
	std::map<std::pair<const Sage::Asset *, Int>, std::unique_ptr<Personality>> personalities;
};
Compiled &compiled()
{
	static Compiled c;
	return c;
}

/// a flag set's bits (by the data's numbering) as the names the layout has for them
template <class Mask>
void namedBits(const Sage::XmlView &v, const char *field, Mask &out)
{
	const Sage::XmlField *f = v.field(field);
	if (!f || !v.has(field))
		return;
	const std::vector<uint32_t> words = v.flagWords(field);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				if (const char *name = layout().enumName(f->enumIndex, static_cast<Int>(w * 32 + b)))
				{
					const Int bit = Mask::getSingleBitFromName(name);
					if (bit >= 0)
						out.set(bit);
				}
}

} // namespace

const ThingTemplate *thingOf(UnsignedInt instanceId)
{
	if (!instanceId || !TheSageAssetManager || !TheThingFactory)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.things.find(instanceId);
	if (it != c.things.end())
		return it->second;
	const Sage::Asset *a = TheSageAssetManager->find(Sage::hash("GameObject"), instanceId);
	const ThingTemplate *t = a ? TheThingFactory->findTemplate(AsciiString(a->instanceName()), FALSE) : nullptr;
	c.things[instanceId] = t;
	return t;
}

void ObjectFilter::compile(const Sage::XmlView &filter)
{
	*this = ObjectFilter();
	if (!filter.valid())
		return;
	m_set = TRUE;
	m_rule = filter.integer("Rule");
	const std::vector<uint32_t> rel = filter.flagWords("Relationship");
	m_relationships = rel.empty() ? 0 : static_cast<Int>(rel[0] & 0xF);
	namedBits(filter, "Include", m_kindInclude);
	namedBits(filter, "Exclude", m_kindExclude);
	namedBits(filter, "StatusBitFlags", m_status);
	namedBits(filter, "StatusBitFlagsExclude", m_statusExclude);
	for (uint32_t id : filter.ids("IncludeThing"))
		if (const ThingTemplate *t = thingOf(id))
			m_include.push_back(t);
	for (uint32_t id : filter.ids("ExcludeThing"))
		if (const ThingTemplate *t = thingOf(id))
			m_exclude.push_back(t);
}

Bool ObjectFilter::matchesTemplate(const ThingTemplate *t) const
{
	if (!m_set)
		return TRUE;
	if (!t)
		return FALSE;
	for (const ThingTemplate *x : m_exclude)
		if (x->isEquivalentTo(t))
			return FALSE;
	for (const ThingTemplate *x : m_include)
		if (x->isEquivalentTo(t))
			return TRUE;
	if (m_kindExclude.any() && t->isAnyKindOf(m_kindExclude))
		return FALSE;
	// ALL: everything not excluded; ANY (and NONE): what it includes (the things it names, the kinds)
	if (m_rule == 1)
		return TRUE;
	return m_kindInclude.any() && t->isAnyKindOf(m_kindInclude);
}

Bool ObjectFilter::matches(const Object *obj, const Player *forPlayer) const
{
	if (!m_set)
		return TRUE;
	if (!obj)
		return FALSE;
	if (m_relationships && forPlayer)
	{
		const Player *owner = obj->getControllingPlayer();
		Int bits = 0;
		if (owner == forPlayer)
			bits = 8;
		else
		{
			const Relationship r = obj->getTeam() ? forPlayer->getRelationship(obj->getTeam()) : NEUTRAL;
			bits = r == ALLIES ? 1 : r == ENEMIES ? 2 : 4;
		}
		if ((m_relationships & bits) == 0)
			return FALSE;
	}
	if (m_status.any() && !obj->getStatusBits().testForAll(m_status))
		return FALSE;
	if (m_statusExclude.any() && obj->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	return matchesTemplate(obj->getTemplate());
}

std::vector<Heuristic> heuristicsOf(const std::vector<Sage::XmlView> &items)
{
	std::vector<Heuristic> out;
	for (const Sage::XmlView &item : items)
	{
		Heuristic h;
		h.data = item;
		h.kind = H_COUNT;
		for (Int k = 0; k < H_COUNT; ++k)
			if (strcmp(item.element(), heuristicName(k)) == 0)
				h.kind = static_cast<HeuristicKind>(k);
		if (h.kind == H_COUNT)
		{
			DEBUG_LOG(("RA3AI: unknown heuristic %s", item.element()));
			continue;
		}
		if (h.kind == H_ENEMY_NEARBY)
			h.filter.compile(item.child("EnemyFilter"));
		else if (h.kind == H_OBJECT_EXISTS)
			h.filter.compile(item.child("ObjectFilter"));
		else if (h.kind == H_LINEAR_COMBINATION)
			for (const Sage::XmlView &w : item.list("WeightedHeuristic"))
			{
				std::vector<Heuristic> part = heuristicsOf(w.list("Heuristic"));
				if (part.empty())
					continue;
				h.weights.push_back(w.real("Weight", 0.5f));
				h.parts.push_back(part.front());
			}
		out.push_back(h);
	}
	return out;
}

namespace
{

const StateDef *stateOf(const Sage::Asset *asset)
{
	if (!asset)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.states.find(asset);
	if (it != c.states.end())
		return it->second.get();
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	if (!v.valid())
	{
		c.states[asset] = nullptr;
		return nullptr;
	}
	std::unique_ptr<StateDef> s(new StateDef);
	s->asset = asset;
	s->view = v;
	s->name = asset->instanceName();
	s->heuristics = heuristicsOf(v.list("Heuristic"));
	for (const Sage::XmlView &share : v.child("Budget").list("AccountShare"))
	{
		const Int account = share.integer("Account", -1);
		if (account >= 0 && account < ACCOUNT_COUNT)
			s->share[account] = share.real("Percent");
	}
	const StateDef *out = s.get();
	c.states[asset] = std::move(s);
	return out;
}

/// the states of a list (BudgetState, BuildState, StrategicState) for a difficulty, in their order
std::vector<const StateDef *> statesFor(const Sage::XmlView &p, const char *list, Int difficulty)
{
	std::vector<const StateDef *> out;
	for (const Sage::XmlView &e : p.list(list))
		if (e.flag("Difficulty", difficulty))
			if (const StateDef *s = stateOf(e.ref("State")))
				out.push_back(s);
	return out;
}

} // namespace

const Personality *personality(const Sage::Asset *asset, Int difficulty)
{
	if (!asset || difficulty < 0 || difficulty >= DIFFICULTY_COUNT)
		return nullptr;
	Compiled &c = compiled();
	const std::pair<const Sage::Asset *, Int> key(asset, difficulty);
	auto it = c.personalities.find(key);
	if (it != c.personalities.end())
		return it->second.get();
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	if (!v.valid() || strcmp(v.typeName(), "AIPersonalityDefinition") != 0)
	{
		c.personalities[key] = nullptr;
		return nullptr;
	}
	std::unique_ptr<Personality> p(new Personality);
	p->asset = asset;
	p->view = v;
	p->name = asset->instanceName();
	p->difficulty = difficulty;
	p->budgetStates = statesFor(v, "BudgetState", difficulty);
	p->buildStates = statesFor(v, "BuildState", difficulty);
	p->strategicStates = statesFor(v, "StrategicState", difficulty);
	for (const Sage::XmlView &o : v.list("OpeningMove"))
	{
		if (!o.flag("Difficulty", difficulty))
			continue;
		Opening op;
		op.move = Sage::XmlView::of(o.ref("Name"), layout());
		if (!op.move.valid())
			continue;
		op.name = op.move.asset()->instanceName();
		op.weight = o.real("Weight", 1.0f);
		op.heuristics = heuristicsOf(o.list("Heuristic"));
		p->openings.push_back(op);
	}
	// (lists the personality inherits come first: the last one for the difficulty is its own)
	for (const Sage::XmlView &e : v.list("ResourceMultiplierCheat"))
		if (e.flag("Difficulty", difficulty))
			p->resourceMultiplier = e.real("Percentage", 1.0f);
	for (const Sage::XmlView &e : v.list("UnitCap"))
		if (e.flag("Difficulty", difficulty))
			p->unitCap = e.integer("Cap", -1);
	for (const Sage::XmlView &e : v.list("BuildDelay"))
		if (e.flag("Difficulty", difficulty))
			p->buildDelay = e.real("Delay");
	for (const Sage::XmlView &e : v.list("SpecificUnitCap"))
	{
		if (!e.flag("Difficulty", difficulty))
			continue;
		const ThingTemplate *t = thingOf(e.id("Unit"));
		if (!t)
			continue;
		Bool found = FALSE;
		for (Personality::UnitCap &u : p->specificUnitCaps)
			if (u.thing == t)
			{
				u.cap = e.integer("Cap", 1);
				found = TRUE;
			}
		if (!found)
			p->specificUnitCaps.push_back({t, e.integer("Cap", 1)});
	}
	for (const Sage::XmlView &e : v.list("PowerChoice"))
		if (const Sage::Asset *power = e.ref("PlayerPower"))
			p->powerChoices.push_back({power, e.real("Weight", 0.2f)});
	p->usePlayerPowers = v.flag("UsePlayerPowersAtDifficulty", difficulty);
	p->repairBuildings = v.flag("RepairBuildingsAtDifficulty", difficulty);
	p->countAsStructure.compile(v.child("CountAsStructureForBuildPurposesFilter"));
	const Personality *out = p.get();
	c.personalities[key] = std::move(p);
	return out;
}

std::vector<const Sage::Asset *> skirmishPersonalities(const char *side)
{
	std::vector<const Sage::Asset *> out;
	const UnsignedInt sideId = Sage::instanceHash(side ? side : "");
	for (const Sage::XmlView &v : all("AIPersonalityDefinition"))
	{
		if (!v.boolean("SkirmishPersonality"))
			continue;
		for (uint32_t id : v.ids("Side"))
			if (id == sideId)
			{
				out.push_back(v.asset());
				break;
			}
	}
	return out;
}

const Sage::Asset *personalityForSide(const Sage::Asset *asset, const char *side)
{
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	const UnsignedInt sideId = Sage::instanceHash(side ? side : "");
	for (const Sage::XmlView &m : v.list("PersonalityMap"))
		if (m.id("Side") == sideId)
			if (const Sage::Asset *p = m.ref("Personality"))
				return p;
	return asset;
}

void resetData()
{
	Compiled &c = compiled();
	c.things.clear();
	c.states.clear();
	c.personalities.clear();
}

} // namespace RA3AI
