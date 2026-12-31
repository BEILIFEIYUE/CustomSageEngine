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
// RA3AttributeModifier.h -- Standalone 1:1 Red Alert 3 / Uprising
// AttributeModifier asset & Store (AssetTypeAttributeModifier.xsd:
// AttributeModifier 0xC5E07887, retail 0x004ECC60 / 0x004E5C10 / 0x004DAA10).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

#include <map>
#include <set>
#include <string>
#include <vector>

class SageAssetManager;
namespace Sage { struct Asset; }

enum RA3AttributeType CPP_11(: Int)
{
	RA3_ATTR_NONE = 0,
	RA3_ATTR_ARMOR = 1,
	RA3_ATTR_DAMAGE_ADD = 2,
	RA3_ATTR_DAMAGE_MULT = 3,
	RA3_ATTR_RESIST_FEAR = 4,
	RA3_ATTR_RESIST_TERROR = 5,
	RA3_ATTR_EXPERIENCE = 6,
	RA3_ATTR_RANGE = 7,
	RA3_ATTR_SPEED = 8,
	RA3_ATTR_CRUSH_DECELERATE = 9,
	RA3_ATTR_RESIST_KNOCKBACK = 10,
	RA3_ATTR_SPELL_DAMAGE = 11,
	RA3_ATTR_RECHARGE_TIME = 12,
	RA3_ATTR_PRODUCTION = 13,
	RA3_ATTR_PRODUCTION_COST = 14,
	RA3_ATTR_HEALTH = 15,
	RA3_ATTR_HEALTH_MULT = 16,
	RA3_ATTR_VISION = 17,
	RA3_ATTR_BOUNTY_PERCENTAGE = 18,
	RA3_ATTR_MIN_CRUSH_VELOCITY_PERCENTAGE = 19,
	RA3_ATTR_AUTO_HEAL = 20,
	RA3_ATTR_SHROUD_CLEARING = 21,
	RA3_ATTR_RATE_OF_FIRE = 22,
	RA3_ATTR_DAMAGE_STRUCTURE_BOUNTY_ADD = 23,
	RA3_ATTR_CRUSHER_LEVEL = 24,
	RA3_ATTR_COMMAND_POINT_BONUS = 25,
	RA3_ATTR_CRUSHABLE_LEVEL = 26,
	RA3_ATTR_CRUSHED_DECELERATE = 27,
	RA3_ATTR_INVULNERABLE = 28,
	RA3_ATTR_SUPPRESSABILITY = 29,
	RA3_ATTR_RESIST_EMP = 30,
	RA3_ATTR_POWER_BOOST = 31,
	RA3_ATTR_AREA_OF_EFFECT = 32,
	RA3_ATTR_COLLISION_GEOMETRY_SIZE_MULT = 33,
	RA3_ATTR_BROADCAST_RANGE = 34,
	RA3_ATTR_SPECIAL_ABILITY_RANGE = 35,
	RA3_ATTR_RADIATION_ARMOR = 36,

	RA3_ATTR_COUNT = 37
};

enum RA3AttributeModifierCategory CPP_11(: Int)
{
	RA3_ATTRMOD_CAT_NONE = 0,
	RA3_ATTRMOD_CAT_LEADERSHIP = 1,
	RA3_ATTRMOD_CAT_FORMATION = 2,
	RA3_ATTRMOD_CAT_SPELL = 3,
	RA3_ATTRMOD_CAT_WEAPON = 4,
	RA3_ATTRMOD_CAT_STRUCTURE = 5,
	RA3_ATTRMOD_CAT_LEVEL = 6,
	RA3_ATTRMOD_CAT_BUFF = 7,
	RA3_ATTRMOD_CAT_DEBUFF = 8,
	RA3_ATTRMOD_CAT_STUN = 9,
	RA3_ATTRMOD_CAT_INNATE_ARMOR = 10,
	RA3_ATTRMOD_CAT_INNATE_DAMAGEMULT = 11,
	RA3_ATTRMOD_CAT_INNATE_VISION = 12,
	RA3_ATTRMOD_CAT_INNATE_AUTOHEAL = 13,
	RA3_ATTRMOD_CAT_INNATE_HEALTH = 14,

	RA3_ATTRMOD_CAT_COUNT = 15
};

class RA3AttributeModifier
{
public:
	struct Entry
	{
		Int type;      ///< RA3AttributeType
		Int gameType;  ///< Raw game enum index
		Real value;
	};

	RA3AttributeModifier();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *keyName = nullptr);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }
	Int getCategory() const { return m_category; }
	Real getDurationSeconds() const { return m_duration; }
	UnsignedInt getDurationFrames(Bool truncFrames) const;
	UnsignedInt getRemoveWhenDisabledByTypes() const { return m_removeWhenDisabledByTypes; }
	const Sage::Asset *getStartFX() const { return m_startFX; }
	const Sage::Asset *getEndFX() const { return m_endFX; }
	const Sage::Asset *getShader() const { return m_shader; }
	const std::vector<UnsignedInt> &getModelConditionsSet() const { return m_modelConditionsSet; }
	const std::vector<UnsignedInt> &getModelConditionsClear() const { return m_modelConditionsClear; }
	const std::vector<UnsignedInt> &getObjectStatusToSet() const { return m_objectStatusToSet; }
	UnsignedInt getStackingLimit() const { return m_stackingLimit; }
	RA3ArmorSetType getArmorSetType() const { return m_armorSetType; }
	Bool getReplaceInCategoryIfLongest() const { return m_replaceInCategoryIfLongest; }
	Bool getIgnoreIfAnticategoryActive() const { return m_ignoreIfAnticategoryActive; }
	const std::vector<Entry> &getModifiers() const { return m_modifiers; }

private:
	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	Int m_category;
	Real m_duration;
	UnsignedInt m_removeWhenDisabledByTypes;
	const Sage::Asset *m_startFX;
	const Sage::Asset *m_endFX;
	const Sage::Asset *m_shader;
	std::vector<UnsignedInt> m_modelConditionsSet;
	std::vector<UnsignedInt> m_modelConditionsClear;
	std::vector<UnsignedInt> m_objectStatusToSet;
	UnsignedInt m_stackingLimit;
	RA3ArmorSetType m_armorSetType;
	Bool m_replaceInCategoryIfLongest;
	Bool m_ignoreIfAnticategoryActive;
	std::vector<Entry> m_modifiers;
};

class RA3AttributeModifierStore : public SubsystemInterface
{
public:
	RA3AttributeModifierStore();
	virtual ~RA3AttributeModifierStore() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override {}

	void loadFromAssetManager(SageAssetManager *mgr);

	const RA3AttributeModifier *findModifier(const AsciiString &name);
	const RA3AttributeModifier *findModifier(const char *name);
	const RA3AttributeModifier *findByInstanceId(UnsignedInt instanceId, Sage::Game game = Sage::currentGame());

private:
	std::map<std::string, RA3AttributeModifier> m_byKey;
	std::map<unsigned long long, std::string> m_byInstance;
	std::set<std::string> m_missing;
};

extern RA3AttributeModifierStore *TheRA3AttributeModifierStore;
