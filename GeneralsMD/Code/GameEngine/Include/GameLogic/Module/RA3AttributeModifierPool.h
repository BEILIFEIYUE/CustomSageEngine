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
// RA3AttributeModifierPool.h -- Red Alert 3's AttributeModifierPoolUpdate (R5.4): the attribute modifiers an
// object has for now (from weapons, later upgrades, veterancy levels, abilities, auras). Each is a Red Alert 3
// AttributeModifier asset, read when first used (Sage::readAttributeModifier), with a Duration (0: until taken
// away) and a StackingLimit; while it lasts:
//
//   DAMAGE_MULT, RATE_OF_FIRE, RANGE   the object's weapons (Weapon::computeBonus: the engine's weapon bonus)
//   ARMOR                              times the damage it takes; INVULNERABLE: none (Object::attemptDamage)
//   SPEED                              times its locomotors' top speed (Locomotor::setSpeedMultiplier)
//   HEALTH_MULT                        times its full health (the health in proportion)
//   VISION, SHROUD_CLEARING            times its vision and shroud clearing range
//   EXPERIENCE                         (R6.9 (4)) times the experience it gets for a kill (and its player's threat level's)
//   ObjectStatusToSet                  the statuses the engine has (by name)
//   ModelConditionsSet                 the model conditions the engine has (by name), for the eye
//   ArmorSetType                       that armor set condition (R5.5; the engine has Red Alert 3's by name)
//   StartFX, EndFX                     (R10.15) played at the object when the first of it starts, the last ends
//   Shader                             (R10.15) a ShaderOverride: the object drawn with other effects (frozen, the Iron
//                                      Curtain, the Chronal Rift: the highest Priority of those it has; shaderOverride)
//
// A modifier's values multiply (two at 1.5 make 2.25). Read but not acted on yet: the other attribute types,
// Category rules (ReplaceInCategoryIfLongest, IgnoreIfAnticategoryActive), RemoveWhenDisabledByTypes.
//
// (R5.7) The veterancy levels' (Red Alert 3's ExperienceLevelTemplates): at each level the object has the modifiers
// of that level and those below (veteran damage, elite health, heroic range and rate of fire) and gets their
// upgrades (Upgrade_Veterancy_HEROIC starts the heroic self-healing); Object::onVeterancyLevelChanged.
//
//   Behavior = RA3AttributeModifierPool ModuleTag_RA3AttributeModifiers
//     LevelModifier = 1 Unit_Veteran                       ; engine level (1 veteran .. 3 heroic), AttributeModifier
//     LevelUpgrade = 1 RA3_Upgrade_Veterancy_VETERAN        ; engine level, Upgrade
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

namespace Sage { struct AttributeModifierData; struct Asset; }

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierPoolModuleData : public UpdateModuleData
{
public:
	struct LevelThing
	{
		Int level;
		AsciiString name;
	};
	std::vector<LevelThing> m_levelModifiers;   ///< (R5.7) the veterancy levels' attribute modifiers
	std::vector<LevelThing> m_levelUpgrades;    ///< (R5.7) and upgrades

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseLevelThing(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierPool : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttributeModifierPool, "RA3AttributeModifierPool" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AttributeModifierPool, RA3AttributeModifierPoolModuleData )

public:
	/// the attribute types (Red Alert 3's AttributeType numbers)
	enum Attribute
	{
		ARMOR = 1, DAMAGE_MULT = 3, EXPERIENCE = 6, RANGE = 7, SPEED = 8, RECHARGE_TIME = 12, PRODUCTION_COST = 14,
		PRODUCTION = 13,	///< (rules 4, E83 11-29, AM-9; 6F4C30's 4DAA10(13)) a factory's frames divided by it (ProductionUpdate)
		HEALTH_MULT = 16, VISION = 17, SHROUD_CLEARING = 21, RATE_OF_FIRE = 22, INVULNERABLE = 28,
		SUPPRESSABILITY = 29,	///< (1.3.14) Command & Conquer 3's suppression: how much more it takes (CC3SuppressionUpdate)
		AREA_OF_EFFECT = 32,	///< (rules 4, IDA round 30 C 30.4.1: 6F9F60's Float_foldMods(32); the number by the schema's order, E0) a blast's radius
		COLLISION_GEOMETRY_SIZE_MULT = 33	///< (R10.18) the Shrink ray's 50%: drawn that size (RA3ModelDraw)
	};

	RA3AttributeModifierPool( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's pool, if it has one
	static RA3AttributeModifierPool *of(const Object *obj);

	/// adds the AttributeModifier of that name (a Red Alert 3 asset), again up to its StackingLimit; FALSE when
	/// there is no such modifier
	Bool add(const AsciiString &name);
	/// takes every one of that name away
	void remove(const AsciiString &name);
	/// the product of the active modifiers' values for that attribute (1 when none)
	Real multiplier(Int attribute) const;
	/// (R6.9 (4)) the product of that AttributeModifier's values for that attribute (1 when none or no such modifier):
	/// for what a player has (the threat level's area effect, the red alert)
	static Real modifierValue(const AsciiString &name, Int attribute);
	Bool has(Int attribute) const;
	/// the names of the active ones, for reports
	AsciiString describe() const;
	/// (R10.15) the ShaderOverride asset of the active ones with the highest Priority (null: none); for the eye
	const Sage::Asset *shaderOverride() const;
	/// (R5.7) the object's veterancy level changed: the levels' modifiers and upgrades
	void onVeterancyLevelChanged(Int newLevel);
	/// (R5.10) its DAMAGE_MULT times scale for that many frames (the shot the Wave-force artillery's premature
	/// discharge fires now)
	void scaleDamageFor(Real scale, UnsignedInt frames);
	/// (R6.7) damage over time (Red Alert 3's DOTNugget: the Irradiate Target protocol): `damage` every `interval` frames
	/// for `frames` (0: until it ends otherwise) from `sourceID`; it stops when the object is healed (removeIfHealed)
	void addDamageOverTime(Real damage, UnsignedInt interval, UnsignedInt frames, ObjectID sourceID, Int damageType,
	                       Int deathType, Bool removeIfHealed);
	Bool hasDamageOverTime() const { return !m_dots.empty(); }

	virtual UpdateSleepTime update() override;
	/// (R5.10) the modifiers run out also while the object is shut down (frozen, thrown down)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

private:
	struct Active
	{
		AsciiString name;
		const Sage::AttributeModifierData *data = nullptr;
		UnsignedInt until = 0;      ///< 0: until taken away
	};
	void apply();                   ///< brings statuses, health, vision, speed in line with the active ones
	void playFX(const Sage::Asset *fx) const;   ///< (R10.15) an FXList at the object (for the eye)
	UpdateSleepTime nextWake() const;

	std::vector<Active> m_active;
	ObjectStatusMaskType m_statusSet;   ///< what this pool set (and so may clear)
	UnsignedInt m_ra3StatusSet[8] = {};	///< (R5.9 (4)) the Red Alert 3 statuses it set (RA3WeaponStatuses), by index
	ModelConditionFlags m_conditionsSet;
	ArmorSetFlags m_armorSetsSet;
	Real m_healthMult;                  ///< what the full health was multiplied by
	Real m_visionMult;
	Real m_shroudMult;
	Real m_speedMult;
	Real m_geomMult = 1.0f;             ///< (P-B PF-08, GEOM_SCALE) the COLLISION_GEOMETRY_SIZE_MULT its geometry has (xfer 4)
	Real m_damageScale = 1.0f;          ///< (R5.10) scaleDamageFor
	UnsignedInt m_damageScaleUntil = 0;
	/// (R6.7) addDamageOverTime
	struct Dot
	{
		Real damage = 0;
		UnsignedInt interval = 1;
		UnsignedInt next = 0;          ///< the frame of the next one
		UnsignedInt until = 0;         ///< 0: no end
		ObjectID source = INVALID_ID;
		Int damageType = 0, deathType = 0;
		Bool removeIfHealed = FALSE;
		Real health = 0;               ///< after the last one (healed: more)
	};
	std::vector<Dot> m_dots;
};
