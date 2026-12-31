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

// RA3ScriptData.cpp -- the SAGE 2.0 games' map script classes and their chunk reader (see RA3ScriptData.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3ScriptData.h"

#include "Common/DataChunk.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3Pathfinder.h"

#include <cstdlib>
#include <set>
#include <string>
#include <unordered_map>

namespace
{

#include "RA3ScriptTables.inl"
#include "RAUScriptTables.inl"

typedef std::unordered_map<std::string, const RA3ScriptTemplate *> TemplateMap;

template <size_t N> TemplateMap makeMap(const RA3ScriptTemplate (&table)[N])
{
	TemplateMap out;
	out.reserve(N);
	for (const RA3ScriptTemplate &t : table)
		out.emplace(t.name, &t);
	return out;
}

const RA3ScriptTemplate *findIn(const TemplateMap &map, const AsciiString &name)
{
	const TemplateMap::const_iterator it = map.find(name.str());
	return it != map.end() ? it->second : nullptr;
}

/// appends to the end of a list linked through m_next
template <class T> void append(std::unique_ptr<T> &head, std::unique_ptr<T> item)
{
	std::unique_ptr<T> *at = &head;
	while (*at)
		at = &(*at)->m_next;
	*at = std::move(item);
}

/// frees a list one node at a time (a list of a map can be long: no recursion through the destructors)
template <class T> void freeList(std::unique_ptr<T> &head)
{
	while (head)
		head = std::move(head->m_next);
}

Bool rauScriptParityOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RAU_SCRIPT_PARITY_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// Red Alert 3 and Uprising share the condition/action arity validation (1.12 0x580910/0x575190; ra3ep1 0x589E60/0x57DA40)
Bool tablesApply()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only)
		return FALSE;
	return rauScriptParityOn() ? Sage::isRedAlert3Family() : (Sage::currentGame() == Sage::Game::RedAlert3);
}

/// 0x574740: the old local player names of a SIDE parameter
void renameLocalPlayer(AsciiString &name)
{
	static const char *const s_names[][2] = {
		{ "<Local Player>", "<1st Human Player>" },
		{ "<Local Player's Enemy>", "<1st Human Player's Enemies>" },
		{ "<Local Player's Enemies>", "<1st Human Player's Enemies>" },
		{ "<Local Player's Allies>", "<1st Human Player's Allies>" },
		{ "<Local Player's Allies incl Self>", "<1st Human Player's Allies incl Self>" },
	};
	for (const char *const *pair : s_names)
		if (name == pair[0])
		{
			name = pair[1];
			return;
		}
}

enum { MAX_RA3_SCRIPT_PARMS = 12 };

} // namespace

const RA3ScriptTemplate *RA3ScriptTemplate::findCondition(const AsciiString &name)
{
	static const TemplateMap s_map = makeMap(s_conditions);
	static const TemplateMap s_rauMap = makeMap(s_rauConditions);
	const RA3ScriptTemplate *found = findIn(s_map, name);
	return found || !Sage::isUprisingData() ? found : findIn(s_rauMap, name);
}

const RA3ScriptTemplate *RA3ScriptTemplate::findAction(const AsciiString &name)
{
	static const TemplateMap s_map = makeMap(s_actions);
	static const TemplateMap s_rauMap = makeMap(s_rauActions);
	const RA3ScriptTemplate *found = findIn(s_map, name);
	return found || !Sage::isUprisingData() ? found : findIn(s_rauMap, name);
}

RA3ScriptParameter::RA3ScriptParameter(const char *text)
	: m_type(TEXT_STRING), m_int(atoi(text)), m_real(static_cast<Real>(atof(text))), m_string(text)
{
	m_coord.zero();
}

// 0x574890
void RA3ScriptParameter::read(DataChunkInput &file)
{
	m_type = file.readInt();
	if (m_type == COORD3D)
	{
		m_coord.x = file.readReal();
		m_coord.y = file.readReal();
		m_coord.z = file.readReal();
		return;
	}
	m_int = file.readInt();
	m_real = file.readReal();
	m_string = file.readAsciiString();
	if (m_type == SIDE)
		renameLocalPlayer(m_string);
}

void RA3ScriptNode::readParameters(DataChunkInput &file)
{
	const Int count = file.readInt();
	if (count < 0 || count > MAX_RA3_SCRIPT_PARMS)
		throw ERROR_CORRUPT_FILE_FORMAT;
	m_parms.resize(static_cast<size_t>(count));
	for (size_t i = 0; i < m_parms.size(); ++i)
	{
		m_parms[i].read(file);
		if (m_parms[i].m_type == RA3ScriptParameter::OBJECT_TYPE && m_template
			&& static_cast<Int>(i) < m_template->numParameters
			&& m_template->types[i] == RA3ScriptParameter::OBJECT_TYPE_REF)
			m_parms[i].m_type = RA3ScriptParameter::OBJECT_TYPE_REF;
	}
}

RA3ScriptCondition::RA3ScriptCondition(const char *name, std::vector<RA3ScriptParameter> parms)
{
	m_name = name;
	m_parms = std::move(parms);
	m_template = RA3ScriptTemplate::findCondition(m_name);
}

// 0x580910: the name counts, not the number in front of it; a condition whose parameter count is not the table's is false
Bool RA3ScriptCondition::Parse(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	RA3ScriptOrCondition *clause = static_cast<RA3ScriptOrCondition *>(userData);
	std::unique_ptr<RA3ScriptCondition> c = std::make_unique<RA3ScriptCondition>();
	/* the number in the table = */ file.readInt();
	if (info->version >= 4)
		c->m_name = KEYNAME(file.readNameKey());
	c->m_template = RA3ScriptTemplate::findCondition(c->m_name);
	c->readParameters(file);
	if (info->version >= 5)
	{
		c->m_enabled = file.readInt() != 0;
		c->m_inverted = file.readInt() != 0;
	}
	if (tablesApply() && (!c->m_template || c->m_template->numParameters != c->getNumParameters()))
	{
		DEBUG_LOG(("Red Alert 3 script condition '%s' does not fit the table: false.", c->m_name.str()));
		c->m_name = "CONDITION_FALSE";
		c->m_template = RA3ScriptTemplate::findCondition(c->m_name);
		c->m_parms.clear();
	}
	append(clause->m_first, std::move(c));
	return TRUE;
}

// 0x58BBF0
Bool RA3ScriptOrCondition::Parse(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	RA3Script *script = static_cast<RA3Script *>(userData);
	std::unique_ptr<RA3ScriptOrCondition> clause = std::make_unique<RA3ScriptOrCondition>();
	RA3ScriptOrCondition *into = clause.get();
	append(script->m_or, std::move(clause));
	file.registerParser("Condition", info->label, RA3ScriptCondition::Parse);
	return file.parse(into);
}

RA3ScriptAction::RA3ScriptAction(const char *name, std::vector<RA3ScriptParameter> parms)
{
	m_name = name;
	m_parms = std::move(parms);
	m_template = RA3ScriptTemplate::findAction(m_name);
}

RA3ScriptAction::~RA3ScriptAction()
{
	freeList(m_next);
}

// 0x575190: as a condition's; an action that does not fit the table does nothing
std::unique_ptr<RA3ScriptAction> RA3ScriptAction::read(DataChunkInput &file, DataChunkInfo *info)
{
	std::unique_ptr<RA3ScriptAction> a = std::make_unique<RA3ScriptAction>();
	/* the number in the table = */ file.readInt();
	if (info->version >= 2)
		a->m_name = KEYNAME(file.readNameKey());
	a->m_template = RA3ScriptTemplate::findAction(a->m_name);
	a->readParameters(file);
	if (info->version >= 3)
		a->m_enabled = file.readInt() != 0;
	if (tablesApply() && (!a->m_template || a->m_template->numParameters != a->getNumParameters()))
	{
		DEBUG_LOG(("Red Alert 3 script action '%s' does not fit the table: no action.", a->m_name.str()));
		a->m_name = "NO_OP";
		a->m_template = RA3ScriptTemplate::findAction(a->m_name);
		a->m_parms.clear();
	}
	return a;
}

Bool RA3ScriptAction::ParseTrue(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	append(static_cast<RA3Script *>(userData)->m_action, read(file, info));
	return TRUE;
}

Bool RA3ScriptAction::ParseFalse(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	append(static_cast<RA3Script *>(userData)->m_falseAction, read(file, info));
	return TRUE;
}

RA3Script::~RA3Script()
{
	freeList(m_next);
}

// 0x5959F0; versions 5 and 6 are Kane's Wrath's and Uprising's (0x59FA30, 0x59FA6B of ra3ep1_1.0.game)
std::unique_ptr<RA3Script> RA3Script::read(DataChunkInput &file, UnsignedShort version)
{
	static UnsignedInt s_read = 0;
	std::unique_ptr<RA3Script> s = std::make_unique<RA3Script>();
	s->m_number = ++s_read;
	s->m_name = file.readAsciiString();
	/* comment = */ file.readAsciiString();
	/* condition comment = */ file.readAsciiString();
	/* action comment = */ file.readAsciiString();
	s->m_active = file.readByte() != 0;
	s->m_oneShot = file.readByte() != 0;
	s->m_easy = file.readByte() != 0;
	s->m_normal = file.readByte() != 0;
	s->m_hard = file.readByte() != 0;
	s->m_subroutine = file.readByte() != 0;
	if (version >= 6)
	{
		const Real seconds = file.readReal();
		s->m_delaySeconds = seconds > 0.0f ? REAL_TO_INT_FLOOR(seconds + 0.5f) : 0;
		s->m_delaySecondsReal = seconds > 0.0f ? seconds : 0.0f;
		s->m_hasRealDelay = TRUE;
	}
	else if (version >= 2)
	{
		s->m_delaySeconds = file.readInt();
	}
	if (version >= 5 && Sage::kwCampaignMissionsOn())
	{
		// KW 1.02 0x00548AA2 / 0x00539D26 (E1): Script v5 inserts +36 (byte) and +40 (int) before v3 sequential block.
		s->m_kwShellScript = file.readByte() != 0;
		s->m_kwShellPhase = file.readInt();
	}
	if (version >= 3)
	{
		s->m_sequential = file.readByte() != 0;
		s->m_sequentialLoops = file.readByte() != 0;
		s->m_sequentialLoopCount = file.readInt();
		s->m_sequentialOnUnit = file.readByte() != 0;
		s->m_sequentialTarget = file.readAsciiString();
	}
	if (version >= 4)
		/* read and dropped by the original too = */ file.readAsciiString();
	if (version >= 5 && !Sage::kwCampaignMissionsOn())
	{
		s->m_event = file.readInt();
		file.readAsciiString();
	}
	file.registerParser("OrCondition", "Script", RA3ScriptOrCondition::Parse);
	file.registerParser("ScriptAction", "Script", RA3ScriptAction::ParseTrue);
	file.registerParser("ScriptActionFalse", "Script", RA3ScriptAction::ParseFalse);
	if (!file.parse(s.get()))
		return nullptr;
	return s;
}

Bool RA3Script::ParseInList(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	std::unique_ptr<RA3Script> s = read(file, info->version);
	if (!s)
		return FALSE;
	static_cast<RA3ScriptList *>(userData)->addScript(std::move(s));
	return TRUE;
}

Bool RA3Script::ParseInGroup(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	std::unique_ptr<RA3Script> s = read(file, info->version);
	if (!s)
		return FALSE;
	static_cast<RA3ScriptGroup *>(userData)->addScript(std::move(s));
	return TRUE;
}

RA3ScriptGroup::~RA3ScriptGroup()
{
	freeList(m_next);
}

void RA3ScriptGroup::addScript(std::unique_ptr<RA3Script> script)
{
	append(m_script, std::move(script));
}

void RA3ScriptGroup::addChildGroup(std::unique_ptr<RA3ScriptGroup> group)
{
	append(m_firstChild, std::move(group));
}

// 0x59F570
std::unique_ptr<RA3ScriptGroup> RA3ScriptGroup::read(DataChunkInput &file, DataChunkInfo *info)
{
	std::unique_ptr<RA3ScriptGroup> g = std::make_unique<RA3ScriptGroup>();
	g->m_name = file.readAsciiString();
	g->m_active = file.readByte() != 0;
	if (info->version >= 2)
		g->m_subroutine = file.readByte() != 0;
	file.registerParser("Script", info->label, RA3Script::ParseInGroup);
	file.registerParser("ScriptGroup", info->label, RA3ScriptGroup::ParseInGroup);
	if (!file.parse(g.get()))
		return nullptr;
	return g;
}

Bool RA3ScriptGroup::ParseInList(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	std::unique_ptr<RA3ScriptGroup> g = read(file, info);
	if (!g)
		return FALSE;
	static_cast<RA3ScriptList *>(userData)->addGroup(std::move(g));
	return TRUE;
}

Bool RA3ScriptGroup::ParseInGroup(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	std::unique_ptr<RA3ScriptGroup> g = read(file, info);
	if (!g)
		return FALSE;
	static_cast<RA3ScriptGroup *>(userData)->addChildGroup(std::move(g));
	return TRUE;
}

void RA3ScriptList::addScript(std::unique_ptr<RA3Script> script)
{
	append(m_script, std::move(script));
}

void RA3ScriptList::addGroup(std::unique_ptr<RA3ScriptGroup> group)
{
	append(m_group, std::move(group));
}

// (0x5AF830, 0x599730) a player's scripts once more
namespace
{
/// a chain made anew in the same order; `each` makes one of it without what follows
template <class Node, class Each>
std::unique_ptr<Node> copyChain(const Node *first, Each each)
{
	std::unique_ptr<Node> made;
	std::unique_ptr<Node> *end = &made;
	for (const Node *node = first; node; node = node->m_next.get())
	{
		*end = each(*node);
		end = &(*end)->m_next;
	}
	return made;
}

void copyNode(const RA3ScriptNode &from, RA3ScriptNode &to)
{
	to = from;		// (a name, values, the table's entry)
}

std::unique_ptr<RA3ScriptAction> copyActions(const RA3ScriptAction *first)
{
	return copyChain(first, [](const RA3ScriptAction &from)
	{
		std::unique_ptr<RA3ScriptAction> to = std::make_unique<RA3ScriptAction>();
		copyNode(from, *to);
		return to;
	});
}

std::unique_ptr<RA3ScriptCondition> copyConditions(const RA3ScriptCondition *first)
{
	return copyChain(first, [](const RA3ScriptCondition &from)
	{
		std::unique_ptr<RA3ScriptCondition> to = std::make_unique<RA3ScriptCondition>();
		copyNode(from, *to);
		to->m_inverted = from.m_inverted;
		to->m_asked = from.m_asked;
		return to;
	});
}

std::unique_ptr<RA3Script> cloneOneScript(const RA3Script &from)
{
	std::unique_ptr<RA3Script> to = std::make_unique<RA3Script>();
	to->m_name = from.m_name;
	to->m_number = from.m_number;
	to->m_conditionTeam = from.m_conditionTeam;
	to->m_active = from.m_active;
	to->m_oneShot = from.m_oneShot;
	to->m_easy = from.m_easy;
	to->m_normal = from.m_normal;
	to->m_hard = from.m_hard;
	to->m_subroutine = from.m_subroutine;
	to->m_delaySeconds = from.m_delaySeconds;
	to->m_delaySecondsReal = from.m_delaySecondsReal;
	to->m_hasRealDelay = from.m_hasRealDelay;
	to->m_kwShellScript = from.m_kwShellScript;
	to->m_kwShellPhase = from.m_kwShellPhase;
	to->m_nextEvalFrame = from.m_nextEvalFrame;
	to->m_sequential = from.m_sequential;
	to->m_sequentialLoops = from.m_sequentialLoops;
	to->m_sequentialLoopCount = from.m_sequentialLoopCount;
	to->m_sequentialOnUnit = from.m_sequentialOnUnit;
	to->m_sequentialTarget = from.m_sequentialTarget;
	to->m_event = from.m_event;
	to->m_or = copyChain(from.m_or.get(), [](const RA3ScriptOrCondition &clause)
	{
		std::unique_ptr<RA3ScriptOrCondition> made = std::make_unique<RA3ScriptOrCondition>();
		made->m_first = copyConditions(clause.m_first.get());
		return made;
	});
	to->m_action = copyActions(from.m_action.get());
	to->m_falseAction = copyActions(from.m_falseAction.get());
	return to;
}

std::unique_ptr<RA3Script> copyScripts(const RA3Script *first)
{
	return copyChain(first, cloneOneScript);
}

std::unique_ptr<RA3ScriptGroup> copyGroups(const RA3ScriptGroup *first)
{
	return copyChain(first, [](const RA3ScriptGroup &from)
	{
		std::unique_ptr<RA3ScriptGroup> to = std::make_unique<RA3ScriptGroup>();
		to->m_name = from.m_name;
		to->m_active = from.m_active;
		to->m_subroutine = from.m_subroutine;
		to->m_overridden = from.m_overridden;
		to->m_script = copyScripts(from.m_script.get());
		to->m_firstChild = copyGroups(from.m_firstChild.get());
		return to;
	});
}
}

std::unique_ptr<RA3Script> RA3Script::clone() const
{
	return cloneOneScript(*this);
}

std::unique_ptr<RA3ScriptList> RA3ScriptList::copy() const
{
	std::unique_ptr<RA3ScriptList> made = std::make_unique<RA3ScriptList>();
	made->m_script = copyScripts(m_script.get());
	made->m_group = copyGroups(m_group.get());
	made->m_savedBefore = m_savedBefore;
	return made;
}

namespace
{
typedef std::set<std::string> Names;	///< (small letters)

std::string nameOf(const AsciiString &name)
{
	std::string low(name.str());
	for (char &c : low)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return low;
}

void collectNames(const RA3Script *script, const RA3ScriptGroup *group, Names &scripts, Names &groups)
{
	for (; script; script = script->getNext())
		scripts.insert(nameOf(script->getName()));
	for (; group; group = group->getNext())
	{
		groups.insert(nameOf(group->getName()));
		collectNames(group->m_script.get(), group->m_firstChild.get(), scripts, groups);
	}
}

template <class T>
void dropNamed(std::unique_ptr<T> &first, const Names &names)
{
	for (std::unique_ptr<T> *link = &first; *link;)
		if (names.count(nameOf((*link)->getName())) != 0)
		{
			std::unique_ptr<T> rest = std::move((*link)->m_next);
			*link = std::move(rest);
		}
		else
			link = &(*link)->m_next;
}

void dropNamed(std::unique_ptr<RA3Script> &script, std::unique_ptr<RA3ScriptGroup> &group, const Names &scripts, const Names &groups)
{
	dropNamed(script, scripts);
	dropNamed(group, groups);
	for (RA3ScriptGroup *g = group.get(); g; g = g->m_next.get())
		dropNamed(g->m_script, g->m_firstChild, scripts, groups);
}

}

void RA3ScriptList::join(std::unique_ptr<RA3ScriptList> other)
{
	Names scripts, groups;
	collectNames(other->m_script.get(), other->m_group.get(), scripts, groups);
	dropNamed(m_script, m_group, scripts, groups);
	append(m_script, std::move(other->m_script));
	append(m_group, std::move(other->m_group));
}

// 0x5998D0
Bool RA3ScriptList::ParsePlayerScriptsList(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	file.registerParser("ScriptList", info->label, RA3ScriptList::ParseList);
	return file.parse(userData);
}

// 0x599820
Bool RA3ScriptList::ParseList(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	std::vector<std::unique_ptr<RA3ScriptList> > &lists = *static_cast<std::vector<std::unique_ptr<RA3ScriptList> > *>(userData);
	lists.push_back(std::make_unique<RA3ScriptList>());
	RA3ScriptList *into = lists.back().get();
	file.registerParser("ScriptGroup", info->label, RA3ScriptGroup::ParseInList);
	file.registerParser("Script", info->label, RA3Script::ParseInList);
	return file.parse(into);
}
