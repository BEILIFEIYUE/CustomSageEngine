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
// RA3ObjectFilter.h -- Standalone 1:1 Red Alert 3 / Uprising ObjectFilter
// (AssetTypeObjectFilter.xsd: ObjectFilter 0xE46EA3B2, retail 0x004E39C0 /
// 0x004DFF50 / 0x004DC740).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/KindOf.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/SageGame.h"

#include <vector>

class INI;
class Object;
class Player;
class ThingTemplate;

namespace Sage { class TokenObject; }

class RA3ObjectFilter
{
public:
	enum Rule
	{
		RULE_ALL = 0,
		RULE_ANY = 1,
		RULE_NONE = 2,
		RULE_UNPARSED = 3
	};

	enum Alignment
	{
		ALIGNMENT_NONE = 0,
		ALIGNMENT_EVIL = 1,
		ALIGNMENT_GOOD = 2
	};

	RA3ObjectFilter();

	void clear();

	/// Direct binary initialization from a compiled RA3 / Uprising ObjectFilter TokenObject
	void initFromTokenObject(const Sage::TokenObject &tok, Sage::Game game = Sage::currentGame());

	/// Reads the rest of an INI line
	void parse(INI *ini);
	/// Reads space-separated filter tokens directly
	void parseString(const char *text);

	/// Retail 0x004E39C0: whether `victim` passes (relationships relative to `source`, which may be null)
	Bool matches(const Object *victim, const Object *source, Bool ignoreRelationship = FALSE) const;
	/// Retail 0x004FBA30 / 0x004E9D10: player-sourced filter test
	Bool matchesForPlayer(const Object *victim, const Player *sourcePlayer) const;
	/// Retail 0x004DFF50: template-level filter test (ignoreRelationship: its last argument)
	Bool matchesTemplate(const ThingTemplate *vt, const Player *victimPlayer, const Object *source, Bool ignoreRelationship = FALSE) const;

	Bool isSet() const { return m_set; }
	/// Relationship mask: 1 ALLIES, 2 ENEMIES, 4 NEUTRAL, 8 SAME_PLAYER
	UnsignedInt getRA3Relationships() const { return m_relationships; }
	Alignment getAlignment() const { return m_alignment; }
	void setRA3KindsAlways() { m_ra3KindsAlways = TRUE; }
	void setGameKindsAlways() { m_gameKindsAlways = TRUE; }

private:
	Bool matchesRA3(const Object *victim, const Object *source, Bool ignoreRelationship = FALSE) const;
	Bool matchesRA3Player(const Object *victim, const Player *sourcePlayer) const;
	Bool restAllows(const Object *victim) const;
	Bool relationshipAllows(const Object *victim, const Object *source) const;
	Bool relationshipAllowsPlayer(const Object *victim, const Player *sourcePlayer) const;
	Bool alignmentAllowsTemplate(const ThingTemplate *vt) const;
	Bool conditionsAllow(const Object *victim) const;
	Bool includesThing(const Object *victim) const;
	Bool includesThingTemplate(const ThingTemplate *tmpl) const;
	Bool excludesThingTemplate(const ThingTemplate *tmpl) const;
	Bool ra3KindsPass(const ThingTemplate *vt, Bool old2) const;
	Bool gameKindsPass(const ThingTemplate *vt, Bool old2) const;

	Bool m_set;
	Rule m_rule;
	Alignment m_alignment;
	KindOfMaskType m_include;
	KindOfMaskType m_exclude;
	ObjectStatusMaskType m_status;
	ObjectStatusMaskType m_statusExclude;
	UnsignedInt m_relationships;
	std::vector<AsciiString> m_includeThings;
	std::vector<AsciiString> m_excludeThings;
	std::vector<UnsignedInt> m_includeThingHashes;
	std::vector<UnsignedInt> m_excludeThingHashes;
	std::vector<AsciiString> m_ra3Status;
	std::vector<AsciiString> m_ra3StatusExclude;
	std::vector<Int> m_conditions;
	std::vector<Int> m_acceptConditions;
	std::vector<Int> m_conditionsExclude;
	mutable std::vector<const ThingTemplate *> m_includeTemplates;
	mutable std::vector<const ThingTemplate *> m_excludeTemplates;
	mutable UnsignedInt m_includeTemplatesResolved;	///< the templates' generation they were found in (ThingFactory::friend_getGeneration); 0: not yet
	mutable UnsignedInt m_excludeTemplatesResolved;	///< the same
	std::vector<Int> m_ra3Include;
	std::vector<Int> m_ra3Exclude;
	Bool m_ra3KindsKnown;
	Bool m_ra3KindsAlways;
	Bool m_gameKindsAlways;
};
