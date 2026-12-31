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

// RA3ScriptData.h -- the map scripts of the SAGE 2.0 games (Red Alert 3 and its relatives), apart from Zero Hour's.
//
// Red Alert 3's script classes, chunk reader and condition / action tables. Nothing here is shared with Zero Hour's
// Script, Condition, ScriptAction and Parameter (GameLogic/Scripts.h), also where the names are the same: the parameter
// type numbers, the table ids, the name rules and the handlers all differ. RA3Scripts.cpp runs these.
//
// Original (ra3_1.12.game): Script 0x5959F0, its sequential block 0x56F720, OrCondition 0x58BBF0, Condition 0x580910,
// ScriptAction 0x575190, parameter 0x574890, ScriptList 0x5998D0, ScriptGroup 0x59F570, tables 0x568EF0 / 0x559FE0.

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Lib/BaseType.h"

#include <memory>
#include <vector>

class DataChunkInput;
struct DataChunkInfo;

/// A parameter of a condition or an action.
class RA3ScriptParameter
{
public:
	/// parameter types by the numbers of the original's tables (Zero Hour's numbers differ from 29 on)
	enum Type
	{
		INT = 0,
		REAL = 1,
		SCRIPT = 2,
		TEAM = 3,
		COUNTER = 4,
		FLAG = 5,
		COMPARISON = 6,
		WAYPOINT = 7,
		BOOLEAN = 8,
		TRIGGER_AREA = 9,
		TEXT_STRING = 10,
		SIDE = 11,
		SOUND = 12,
		SCRIPT_SUBROUTINE = 13,
		UNIT = 14,
		OBJECT_TYPE = 15,
		COORD3D = 16,
		UPGRADE = 33,
		OBJECT_TYPE_LIST = 48,
		OBJECT_TYPE_REF = 61,			///< an object type or an object list (0x574890 turns a 15 into it where the table says so)
	};

	enum Comparison { LESS_THAN = 0, LESS_EQUAL, EQUAL, GREATER_EQUAL, GREATER, NOT_EQUAL };
	enum Relation { REL_ENEMY = 0, REL_NEUTRAL = 1, REL_FRIEND = 2 };

	RA3ScriptParameter() : m_type(INT), m_int(0), m_real(0.0f) { m_coord.zero(); }
	explicit RA3ScriptParameter(const char *text);	///< the test tools: the text, and its value as an int and a real

	Int getParameterType() const { return m_type; }
	Int getInt() const { return m_int; }
	Real getReal() const { return m_real; }
	const AsciiString &getString() const { return m_string; }
	void getCoord3D(Coord3D *out) const { *out = m_coord; }

	void read(DataChunkInput &file);

	Int m_type;
	Int m_int;
	Real m_real;
	AsciiString m_string;
	Coord3D m_coord;
	ObjectID m_boundObjectID = INVALID_ID;	///< (ra3ep1 0x59FC4A, 0x5954E0: frozen UNIT id on sequential copy)
};

/// What the original's tables say of a condition or an action.
struct RA3ScriptTemplate
{
	Int id;
	const char *name;
	Int numParameters;
	const unsigned char *types;

	static const RA3ScriptTemplate *findCondition(const AsciiString &name);
	static const RA3ScriptTemplate *findAction(const AsciiString &name);
};

/// The part a condition and an action have in common: a name, its parameters, the enabled mark.
class RA3ScriptNode
{
public:
	const AsciiString &getRA3Name() const { return m_name; }
	Bool isRA3Enabled() const { return m_enabled; }
	Int getNumParameters() const { return static_cast<Int>(m_parms.size()); }
	const RA3ScriptParameter *getParameter(Int i) const
	{
		return (i >= 0 && i < getNumParameters()) ? &m_parms[static_cast<size_t>(i)] : nullptr;
	}
	/// the id in the original's table; -1: a name the table does not have (Uprising's additions, in a map of another game)
	Int getTemplateId() const { return m_template ? m_template->id : -1; }

	AsciiString m_name;
	std::vector<RA3ScriptParameter> m_parms;
	const RA3ScriptTemplate *m_template = nullptr;
	Bool m_enabled = TRUE;

protected:
	void readParameters(DataChunkInput &file);
};

class RA3ScriptCondition : public RA3ScriptNode
{
public:
	RA3ScriptCondition() = default;
	RA3ScriptCondition(const char *name, std::vector<RA3ScriptParameter> parms);
	Bool isRA3Inverted() const { return m_inverted; }
	const RA3ScriptCondition *getNext() const { return m_next.get(); }

	static Bool Parse(DataChunkInput &file, DataChunkInfo *info, void *userData);

	Bool m_inverted = FALSE;
	mutable Bool m_asked = FALSE;		///< evaluated before (+68): what a condition starts the first time it is asked
	std::unique_ptr<RA3ScriptCondition> m_next;		///< the next condition of the same clause (and)
};

class RA3ScriptOrCondition
{
public:
	const RA3ScriptCondition *getFirstAndCondition() const { return m_first.get(); }
	const RA3ScriptOrCondition *getNextOrCondition() const { return m_next.get(); }

	static Bool Parse(DataChunkInput &file, DataChunkInfo *info, void *userData);

	std::unique_ptr<RA3ScriptCondition> m_first;
	std::unique_ptr<RA3ScriptOrCondition> m_next;
};

class RA3ScriptAction : public RA3ScriptNode
{
public:
	RA3ScriptAction() = default;
	RA3ScriptAction(const char *name, std::vector<RA3ScriptParameter> parms);
	~RA3ScriptAction();
	const RA3ScriptAction *getNext() const { return m_next.get(); }

	static Bool ParseTrue(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseFalse(DataChunkInput &file, DataChunkInfo *info, void *userData);

	std::unique_ptr<RA3ScriptAction> m_next;

private:
	static std::unique_ptr<RA3ScriptAction> read(DataChunkInput &file, DataChunkInfo *info);
};

class RA3Script
{
public:
	const AsciiString &getName() const { return m_name; }
	Bool isActive() const { return m_active; }
	void setActive(Bool on) { m_active = on; }
	Bool isOneShot() const { return m_oneShot; }
	Bool isEasy() const { return m_easy; }
	Bool isNormal() const { return m_normal; }
	Bool isHard() const { return m_hard; }
	void setEasy(Bool on) { m_easy = on; }
	void setNormal(Bool on) { m_normal = on; }
	void setHard(Bool on) { m_hard = on; }
	Bool isSubroutine() const { return m_subroutine; }
	Int getDelayEvalSeconds() const { return m_delaySeconds; }
	Real getDelayEvalSecondsReal() const { return m_hasRealDelay ? m_delaySecondsReal : static_cast<Real>(m_delaySeconds); }
	Bool hasRealDelay() const { return m_hasRealDelay; }
	std::unique_ptr<RA3Script> clone() const;
	Bool isRA3Sequential() const { return m_sequential; }
	const AsciiString &getRA3SequentialUnit() const { return m_sequentialTarget; }
	const RA3ScriptOrCondition *getOrCondition() const { return m_or.get(); }
	const RA3ScriptAction *getAction() const { return m_action.get(); }
	const RA3ScriptAction *getFalseAction() const { return m_falseAction.get(); }
	RA3Script *getNext() const { return m_next.get(); }
	/// (Uprising) the event it waits for instead of being asked every frame: 0 damage, 1 made, 2 died; -1: none
	Int getEvent() const { return m_event; }

	static std::unique_ptr<RA3Script> read(DataChunkInput &file, UnsignedShort version);
	static Bool ParseInList(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseInGroup(DataChunkInput &file, DataChunkInfo *info, void *userData);

	AsciiString m_name;
	Bool m_active = FALSE;
	Bool m_oneShot = FALSE;
	Bool m_easy = TRUE;
	Bool m_normal = TRUE;
	Bool m_hard = TRUE;
	Bool m_subroutine = FALSE;
	Int m_delaySeconds = 0;
	Real m_delaySecondsReal = 0.0f;
	Bool m_hasRealDelay = FALSE;
	Bool m_kwShellScript = FALSE;		///< (KW 1.02 0x00539D26 / 0x00548AA2: Script v5 +36 byte)
	Int m_kwShellPhase = 6;				///< (KW 1.02 0x00539D26 / 0x00548AA2: Script v5 +40 int)
	UnsignedInt m_nextEvalFrame = 0;	///< not before this frame (0x56D5C0)
	// the sequential block (0x56F720): on, looping, how often (-1: for good), a unit's name or a team's, the name
	Bool m_sequential = FALSE;
	Bool m_sequentialLoops = FALSE;
	Int m_sequentialLoopCount = 0;
	Bool m_sequentialOnUnit = TRUE;
	AsciiString m_sequentialTarget;
	Int m_event = -1;				///< getEvent
	UnsignedInt m_number = 0;		///< the how manieth of all that were read
	AsciiString m_conditionTeam;	///< (its +64) a team its conditions name: they are asked for each there is of it (0x57F610, 0x594FC0)
	std::unique_ptr<RA3ScriptOrCondition> m_or;
	std::unique_ptr<RA3ScriptAction> m_action;
	std::unique_ptr<RA3ScriptAction> m_falseAction;
	std::unique_ptr<RA3Script> m_next;

	~RA3Script();
};

class RA3ScriptGroup
{
public:
	const AsciiString &getName() const { return m_name; }
	Bool isActive() const { return m_active; }
	void setActive(Bool on) { m_active = on; }
	Bool isSubroutine() const { return m_subroutine; }
	RA3Script *getScript() const { return m_script.get(); }
	RA3ScriptGroup *getFirstChildGroup() const { return m_firstChild.get(); }
	RA3ScriptGroup *getNext() const { return m_next.get(); }
	void addScript(std::unique_ptr<RA3Script> script);
	void addChildGroup(std::unique_ptr<RA3ScriptGroup> group);

	static Bool ParseInList(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseInGroup(DataChunkInput &file, DataChunkInfo *info, void *userData);

	AsciiString m_name;
	Bool m_active = FALSE;
	Bool m_subroutine = FALSE;
	Bool m_overridden = FALSE;		///< a library's, and the map has one of that name: nothing in it runs by itself (0x5ADD30)
	std::unique_ptr<RA3Script> m_script;
	std::unique_ptr<RA3ScriptGroup> m_firstChild;
	std::unique_ptr<RA3ScriptGroup> m_next;

	~RA3ScriptGroup();

private:
	static std::unique_ptr<RA3ScriptGroup> read(DataChunkInput &file, DataChunkInfo *info);
};

/// A script or a group in the order a saved game older than version 12 of the scripts' block has them.
struct RA3ScriptPlace
{
	AsciiString name;
	Int conditions = -1;		///< how many; -1: a group
	bool operator==(const RA3ScriptPlace &o) const { return conditions == o.conditions && name == o.name; }
};

/// The scripts of one player of the map.
class RA3ScriptList
{
public:
	RA3Script *getScript() const { return m_script.get(); }
	RA3ScriptGroup *getScriptGroup() const { return m_group.get(); }
	void addScript(std::unique_ptr<RA3Script> script);
	void addGroup(std::unique_ptr<RA3ScriptGroup> group);
	/// (5AF830, 599730) all of it once more, as it is now
	std::unique_ptr<RA3ScriptList> copy() const;
	/// (5AEC90, 58BB70) the other's behind its own; of two of a name, scripts or groups, wherever they are, the other's stays
	void join(std::unique_ptr<RA3ScriptList> other);

	/// PlayerScriptsList: userData is a std::vector<std::unique_ptr<RA3ScriptList>>, one per player of the map
	static Bool ParsePlayerScriptsList(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseList(DataChunkInput &file, DataChunkInfo *info, void *userData);

	std::unique_ptr<RA3Script> m_script;
	std::unique_ptr<RA3ScriptGroup> m_group;
	std::vector<RA3ScriptPlace> m_savedBefore;		///< only if the libraries were put in another way then
	std::vector<RA3ScriptPlace> m_savedJoined;		///< only if two sides' scripts were put together in another way before version 13
};
