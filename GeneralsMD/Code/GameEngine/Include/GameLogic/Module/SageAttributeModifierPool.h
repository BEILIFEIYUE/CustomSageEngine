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
// SageAttributeModifierPool.h -- Red Alert 3 / Uprising AttributeModifierPoolUpdate
// (retail 0x004ECC60 / 0x004E5C10 / 0x004E8C40 / 0x004DAA10).
// Decoupled from Zero Hour ArmorSet.h, backed by standalone RA3AttributeModifierStore,
// and cleanly separated from RA3DOTManager.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3AttributeModifier.h"

#include <vector>

namespace Sage { struct Asset; }

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierPoolModuleData : public UpdateModuleData
{
public:
	struct LevelThing
	{
		Int level;
		AsciiString name;
	};
	std::vector<LevelThing> m_levelModifiers;
	std::vector<LevelThing> m_levelUpgrades;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseLevelThing(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class SageAttributeModifierPool : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAttributeModifierPool, "SageAttributeModifierPool" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SageAttributeModifierPool, RA3AttributeModifierPoolModuleData )

public:
	enum Attribute
	{
		NONE = RA3_ATTR_NONE,
		ARMOR = RA3_ATTR_ARMOR,
		DAMAGE_ADD = RA3_ATTR_DAMAGE_ADD,
		DAMAGE_MULT = RA3_ATTR_DAMAGE_MULT,
		EXPERIENCE = RA3_ATTR_EXPERIENCE,
		RANGE = RA3_ATTR_RANGE,
		SPEED = RA3_ATTR_SPEED,
		RECHARGE_TIME = RA3_ATTR_RECHARGE_TIME,
		PRODUCTION = RA3_ATTR_PRODUCTION,
		PRODUCTION_COST = RA3_ATTR_PRODUCTION_COST,
		HEALTH = RA3_ATTR_HEALTH,
		HEALTH_MULT = RA3_ATTR_HEALTH_MULT,
		VISION = RA3_ATTR_VISION,
		BOUNTY_PERCENTAGE = RA3_ATTR_BOUNTY_PERCENTAGE,
		AUTO_HEAL = RA3_ATTR_AUTO_HEAL,
		SHROUD_CLEARING = RA3_ATTR_SHROUD_CLEARING,
		RATE_OF_FIRE = RA3_ATTR_RATE_OF_FIRE,
		CRUSHER_LEVEL = RA3_ATTR_CRUSHER_LEVEL,
		CRUSHABLE_LEVEL = RA3_ATTR_CRUSHABLE_LEVEL,
		INVULNERABLE = RA3_ATTR_INVULNERABLE,
		SUPPRESSABILITY = RA3_ATTR_SUPPRESSABILITY,
		RESIST_EMP = RA3_ATTR_RESIST_EMP,
		POWER_BOOST = RA3_ATTR_POWER_BOOST,
		AREA_OF_EFFECT = RA3_ATTR_AREA_OF_EFFECT,
		COLLISION_GEOMETRY_SIZE_MULT = RA3_ATTR_COLLISION_GEOMETRY_SIZE_MULT,
		BROADCAST_RANGE = RA3_ATTR_BROADCAST_RANGE,
		SPECIAL_ABILITY_RANGE = RA3_ATTR_SPECIAL_ABILITY_RANGE,
		RADIATION_ARMOR = RA3_ATTR_RADIATION_ARMOR
	};

	SageAttributeModifierPool( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static SageAttributeModifierPool *of(const Object *obj);

	Bool add(const AsciiString &name, Int frames = -1);
	void remove(const AsciiString &name);
	/// (4F1290, E1 + E2) what the other has, each once and for as long as it has left there, instead of what it had itself
	void takeFrom(const SageAttributeModifierPool &other);
	Real multiplier(Int attribute) const;
	Real multiplier(Int attribute, const std::vector<Int> &excludedCategories) const;
	Bool fold(Int attribute, Real &value) const;
	Real additiveSum(Int attribute) const;

	static Real modifierValue(const AsciiString &name, Int attribute);
	static Int modifierCategory(const AsciiString &name);
	static Int modifierFrames(const AsciiString &name);

	Bool has(Int attribute) const;
	Bool hasModifier(const AsciiString &name) const;
	void holdCategories(UnsignedInt categoryMask, UnsignedInt untilFrame);

	static Bool foldOn();
	static Bool directOn();			///< (4ECC60, 4E5C10) one puts on, and takes off, what is its own, whoever else has it on
	static Bool framesOn();
	static Bool zeroOn();
	static Bool armorStepOn();
	static Bool broadcastOn();
	static Bool resistEmpOn();

	AsciiString describe() const;
	const Sage::Asset *shaderOverride() const;
	void onVeterancyLevelChanged(Int newLevel);
	void disablingBegins(DisabledType type);	///< (4E8EA0) that kind was not on it before
	void scaleDamageFor(Real scale, UnsignedInt frames);
	static void forgetAll(Object *obj);						///< (779840) a building in ruins has none any more

	virtual void onDisabledEdge(Bool becomingDisabled) override;
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

private:
	struct Active
	{
		AsciiString name;
		const RA3AttributeModifier *data = nullptr;
		UnsignedInt until = 0;
		UnsignedInt layers = 1;
	};

	void apply();
	void applyAll();
	void applyValues();
	void playFX(const Sage::Asset *fx) const;
	UpdateSleepTime nextWake() const;
	Bool addFold(const AsciiString &name, const RA3AttributeModifier *d, Int frames);
	void healthLayer(const RA3AttributeModifier *d, Bool on);
	void armorForgets(const RA3AttributeModifier *d);		///< (4ED0EA) what is on its way to it does not count any more
	void flatHealthLayer(const RA3AttributeModifier *d, Bool on);
	void putOwn(const RA3AttributeModifier *d, Bool on);
	Bool dropLayer(size_t i);					///< TRUE: that was its last, it is out of the list
	void purgeDisabledModifiers();
	void endThoseOf(UnsignedInt ra3DisMask);	///< those with one of these kinds in RemoveWhenDisabledByTypes, every layer
	Real foldOf(Int attribute, const std::vector<Int> *excluded, Bool *any) const;
	Bool liveAt(const Active &a, UnsignedInt now) const;

	std::vector<Active> m_active;
	ObjectStatusMaskType m_statusSet;
	UnsignedInt m_ra3StatusSet[8] = {};
	ModelConditionFlags m_conditionsSet;
	ModelConditionFlags m_conditionsCleared;
	RA3ArmorSetFlags m_armorSetsSet;
	Real m_healthMult;
	Real m_visionMult;
	Real m_shroudMult;
	Real m_speedMult;
	Real m_geomMult = 1.0f;
	Int m_appliedPowerBoost = 0;
	Real m_damageScale = 1.0f;
	UnsignedInt m_damageScaleUntil = 0;
	UnsignedInt m_heldUntil[15] = {};
	Bool m_inCategoryReplace = FALSE;
};
