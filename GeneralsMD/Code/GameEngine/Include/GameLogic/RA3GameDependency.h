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
// RA3GameDependency.h -- Unified 1:1 Red Alert 3 / Uprising GameDependencyType
// evaluator (GameDependencyType 0x6D7966DE, sizeof=40B, retail IDA 0x004E2C10 /
// 0x004D7CC0 / 0x004D7C00 / 0x004D7D70 / 0x004DB800 / 0x004DEA60 / 0x004D7E00 /
// 0x004D7E80).
// Shared by RA3UpgradeTemplate, RA3SpecialPowerTemplate, and RA3GameObject
// production prerequisites, eliminating all RA3 pollution in Zero Hour
// ProductionPrerequisite.h, Upgrade.h, and SpecialPower.h.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <functional>
#include <map>
#include <vector>

class Object;
class Player;
class ThingTemplate;
class RA3UpgradeTemplate;

namespace Sage
{
struct Asset;
class TokenObject;
}

class RA3GameDependency
{
public:
	enum ResultCode
	{
		DEP_OK = 0,
		DEP_FORBIDDEN_UPGRADE = 3,		// (4E2C10's numbers; its 5, a missing status, is our 4 too)
		DEP_MISSING_NEEDED_UPGRADE = 2,
		DEP_MISSING_REQUIRED_OBJECT = 1,
		DEP_OBJECT_FILTER_FAILED = 1,
		DEP_CONDITIONS_FAILED = 4,
		DEP_TECH_SOURCE_BROKEN = 6
	};

	typedef std::function<const Sage::Asset *(const char *type, uint32_t id)> AssetFinder;

	RA3GameDependency();

	void clear();
	Bool isEmpty() const;

	/// Direct binary initialization from a compiled GameDependencyType TokenObject (40B)
	void initFromTokenObject(const Sage::TokenObject &dep, Sage::Game game, const AssetFinder &find = nullptr);

	/// Programmatic builders (used when constructing from pre-parsed specs)
	void addRequiredObject(const AsciiString &objName) { m_requiredObjects.push_back(objName); }
	void addNeededUpgrade(const AsciiString &upgName) { m_neededUpgrades.push_back(upgName); }
	void addForbiddenUpgrade(const AsciiString &upgName) { m_forbiddenUpgrades.push_back(upgName); }
	void addForbiddenModelConditionName(const char *mcName);
	void addRequiredModelConditionAnyName(const char *mcName);
	void addRequiredObjectStatusAnyName(const char *stName);
	void setObjectFilterFromString(const char *filterSpec);
	void setObjectFilter(const RA3ObjectFilter &filter);

	/// Retail 0x004E2C10: full evaluation on `contextObj` (factory, researcher, or power caster) and its player
	/// (its question's +8, 6C9880's alone) whateverThePower: a building without power, or switched off, will do
	Int evaluate(const Object *contextObj, const Player *explicitPlayer = nullptr, Bool whateverThePower = FALSE) const;

	/// Player-only evaluation (RequiredObject, ObjectFilter, player-level ForbiddenUpgrade & NeededUpgrade)
	Bool evaluateForPlayer(const Player *player) const;

	///Producer/object-only evaluation (object-level NeededUpgrade + tech source check, ForbiddenUpgrade, model conditions & object status)
	Bool evaluateForProducer(const Object *producer) const;

	/// Retail 0x004D7C00: 0 OK, 2 missing NeededUpgrade, 6 tech source broken
	Int evaluateNeededUpgrades(const Player *player, const Object *contextObj) const;

	/// Retail 0x004DB800: player (or allied if Relationship includes ALLIES) object matching ObjectFilter
	Bool evaluateObjectFilter(const Player *player, Bool whateverThePower = FALSE) const;

	/// Retail 0x004D7E00 / 0x004D7E80: model condition & object status checks on `obj`
	Bool evaluateConditions(const Object *obj) const;

	const std::vector<AsciiString> &getRequiredObjects() const { return m_requiredObjects; }
	const std::vector<AsciiString> &getNeededUpgrades() const { return m_neededUpgrades; }
	const std::vector<AsciiString> &getForbiddenUpgrades() const { return m_forbiddenUpgrades; }
	Bool hasObjectFilter() const { return m_hasObjectFilter; }
	const RA3ObjectFilter &getObjectFilter() const { return m_objectFilter; }

	/// Per-ThingTemplate GameDependency registry (used until Stage 8 RA3GameObjectTemplate owns it directly)
	static void registerForTemplate(NameKeyType templateKey, const RA3GameDependency &dep);
	static void clearForTemplate(NameKeyType templateKey);
	static void clearAllTemplateDependencies();
	static const RA3GameDependency *findForTemplate(const ThingTemplate *tmpl);

	static Bool ra3DepFullOn();
	static Bool ra3DepObjFilterOn();

private:
	enum { OF_PLAYER = 1, OF_OBJECT = 2 };		///< whose upgrades are asked for
	Bool hasForbiddenUpgrade(const Player *player, const Object *obj, Int levels) const;
	Int neededUpgradeCode(const Player *player, const Object *obj, Int levels) const;
	Bool hasRequiredObjects(const Player *player, Bool whateverThePower = FALSE) const;
	Bool evaluateObjectFilterOld(const Player *player) const;

	std::vector<AsciiString> m_requiredObjects;
	std::vector<AsciiString> m_neededUpgrades;
	std::vector<AsciiString> m_forbiddenUpgrades;

	ModelConditionFlags m_forbiddenModelConditions;
	ModelConditionFlags m_requiredModelConditionsAny;
	Bool m_hasForbiddenModelConditions;
	Bool m_forbidsUnpacking = FALSE;			///< STRUCTURE_UNPACKING is one of them
	Bool m_hasRequiredModelConditionsAny;
	Bool m_impossibleRequiredModelCondition;

	std::vector<AsciiString> m_requiredObjectStatusAny;

	Bool m_hasObjectFilter;
	RA3ObjectFilter m_objectFilter;
};
