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
// SageObjectImport.h -- turns a Red Alert 3 GameObject (and the weapons,
// armor and locomotors it uses) into engine object definitions, written as
// INI text that the engine's own INI parser then loads.
//
// The RA3 modules are mapped onto modules the engine already has:
//
//   RA3                                  engine
//   Body / ActiveBody                    Body = ActiveBody (MaxHealth, InitialHealth)
//   AI / AIUpdate                        Behavior = AIUpdateInterface (+ Turret from WeaponSetUpdate)
//   Behaviors / WeaponSetUpdate          WeaponSet (PRIMARY/SECONDARY/TERTIARY), turret turn/pitch rates
//   Behaviors / Physics                  Behavior = PhysicsBehavior
//   Behaviors / DestroyDie               Behavior = DestroyDie
//   Behaviors / StancesBehavior          Behavior = RA3StancesBehavior (the stances it may be put on, R5.7)
//   Behaviors / ModelConditionUpgrade    Behavior = ModelConditionUpgrade, one per flag it adds (R5.7)
//   Behaviors / TransportContain         Behavior = TransportContain (slots, PassengerFilter, ..., R5.8)
//   Behaviors / GarrisonContain,         Behavior = GarrisonContain (FirePointBone: PassengerData's BonePrefix, R5.8)
//               ContestableGarrisonContain
//   Behaviors / EngineerContain          Behavior = RA3EngineerContain (engineers capture, repair, R5.8)
//   Behaviors / SpecialPower,            Behavior = SpecialAbility (SpecialPowerTemplate: SpecialPower RA3_...;
//               ActivateModuleSpecial-              SelfAttributeModifier, R5.9)
//               Power, MovementSpecial-  (a MovementSpecialPower and Behavior = RA3MovementAbilityUpdate, R5.9)
//               Power
//   Behaviors / ToggleStatusSpecial-     Behavior = RA3ToggleAbilityUpdate (State = STATUS:... CONDITION:... ARMOR:...
//               AbilityUpdate                       MODIFIER:... SOUND:..., R5.9)
//   Behaviors / WeaponFireSpecial-       Behavior = RA3SpecialAbilityUpdate (in range, unpacked: triggers, fires its
//               AbilityUpdate,                      special weapon if any, R5.9)
//               SpecialAbilityUpdate
//   Behaviors / ReplaceSelfSpecial-      Behavior = RA3SpecialAbilityUpdate with ReplaceWith (packs up, becomes that building
//               Ability                         or unit: the nanocores, the MCVs, the outposts, R6.4)
//   Behaviors / AssembleStructure-       Behavior = RA3SpecialAbilityUpdate with Assemble (puts a building up at the place:
//               SpecialAbilityUpdate            the Soviet engineer's bunker, R6.4)
//   Behaviors / StructureUnpackUpdate,   Behavior = RA3StructureUnpackUpdate, RA3StructureSellUpdate, RA3RepairUpdate,
//               StructureSellUpdate,            RA3WallPiece, RA3BuildingDestruction (GameLogic/Module/RA3Construction.h,
//               RepairUpdate, WallBuilder-      R6.4)
//               Behavior, BuildingDestruction
//   Behaviors / CommandSetUpgrade,       Behavior = CommandSetUpgrade, SubObjectsUpgrade (the engine's, R6.5),
//               SubObjectsUpgrade,              RA3TechUpgrade, RA3TechUpgradeReceiver (GameLogic/Module/RA3Upgrades.h)
//               TechUpgrade, TechUpgrade-
//               Receiver
//   CommandSet OBJECT_UPGRADE,           CommandButton Command = OBJECT_UPGRADE / PLAYER_UPGRADE (R6.5)
//              PLAYER_UPGRADE
//   Behaviors / AutoHealBehavior         Behavior = AutoHealBehavior (RA3RequiredStatus: ObjectStatusValidation, R5.9)
//   Behaviors / SecondaryObjectListener- its container's PassengerUpgrade lines (who is inside gives an upgrade, R5.8)
//               Module
//   WeaponSetUpdate Weapon Upgrade=...   a weapon set for each such upgrade (RA3_UPGRADE_BIT0..4) and
//                                        Behavior = RA3WeaponSetUpgrade (R5.8)
//   Draws / *Draw (model, turret bones,  Draw = RA3ModelDraw (draws the RA3 model with RA3 shaders;
//          animation states)              its weapons' launch and FireFX bones, WeaponSlots)
//   Draws / LaserDraw, TracerModelDraw   Draw = RA3LaserDraw, RA3TracerDraw (beams, tracers)
//   ArmorSet (no conditions)             ArmorSet -> Armor (below)
//   LocomotorSet NORMAL                  Locomotor = SET_NORMAL (speed, turn rate, acceleration, ...)
//     (NORMAL_UPGRADED, SUPERSONIC, ...)   SET_NORMAL_UPGRADED, SET_SUPERSONIC (R5.9); EasingTakeOffAndLanding:
//                                        TakeOffAndLandingSpeed, TakeOffAndLandingEasing (the transformers, R5.9)
//   Geometry / Shape                     Geometry, GeometryMajorRadius, ...
//   KindOf, VisionInfo, BuildCost, ...   same-named fields where the engine has them
//
//   WeaponTemplate                       Weapon: range, aim, delays, clip, speed; one Effect block per
//                                        nugget (GameLogic/WeaponEffect.h): DamageNugget -> Damage,
//                                        ProjectileNugget -> ProjectileObject + Warhead (the warhead
//                                        weapon, imported too), SuppressionNugget, InformTargetNugget,
//                                        ActivateLaserNugget -> Laser
//   projectile GameObject                Object with DumbProjectileBehavior: BezierProjectile's curve
//                                        (heights, indents, sideways drift, following the target);
//                                        ProjectileUpdate's straight flight at its own speed
//   DamageType                           the same name: the engine has the RA3 damage types (Damage.h)
//   ArmorTemplate                        Armor: Default, per-type percentages, Damage/Side/RearDamageScalar
//
// Everything else (special powers, upgrades, client behaviours, FX, sounds) is
// left out and listed in ImportResult::skipped. Only the standard library is
// used, so tools/sage/stream_test.cpp prints the result for any game object.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace Sage
{

struct ImportOptions
{
	/// finds an asset by type name and instance id (lower-case name hash)
	std::function<const Asset *(const char *type, uint32_t instanceId)> find;
	/// whether the engine knows a KindOf name (unknown ones are dropped); nullptr = all known
	std::function<bool(const char *)> knowsKindOf;
	/// whether the engine has a model condition of that name (R5.7: ModelConditionUpgrade); nullptr = all
	std::function<bool(const char *)> knowsModelCondition;
	/// every asset of a type (R5.7: the ExperienceLevelTemplates that name an object); nullptr = none
	std::function<std::vector<const Asset *>(const char *type)> all;
	/// whether the engine has a science of that name (R6.7: a secret protocol, RA3_<PlayerTech>, that a player power
	/// needs); nullptr = none (the powers then need no protocol)
	std::function<bool(const char *)> knowsScience;
	/// whether the engine has a weapon of that (engine) name already: it is not written again (a Weapon block for a
	/// name the engine has is not read: one a map's object shares with a starting building, 0.2.4); nullptr = none
	std::function<bool(const char *)> knowsWeapon;
	/// (1.1) the same for a special power (the engine does not accept a SpecialPower block for a name it has: one an
	/// object imported before shares, the Command & Conquer 3 engineer's capture); nullptr = none
	std::function<bool(const char *)> knowsSpecialPower;
	/// (0.4) whether a label of the string table has a text: the engine does not accept a DisplayName whose text is
	/// empty (Tiberian Twilight's NAME:GDIConquerVehicle), it is left out then; nullptr = every label has
	std::function<bool(const char *)> hasText;
	/// prefix for the engine names of imported weapons/armors/locomotors (avoids clashes): the current game's (0.5:
	/// RA3_, CC3_..., Common/SageGame.h definitionPrefix)
	std::string prefix = definitionPrefix();
	/// (Red Alert 3, bridges, commit 1) its bridges: a shell's BridgeBuilder (RA3BridgeBuilderBehavior, the parts
	/// imported with it) and the parts' ManagerBody / ManagedActiveBody / ManagedImmortalBody; false: left out as
	/// before (the rules' "bridge" off: a bridge map's templates keep their numbers)
	bool ra3Bridges = false;
	/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4) a rules-4 game (Pathfinder::ra3Rules4Game, RA3Game's importOptions; set before
	/// prepareMap imports the map's objects and the later ones, not when the powers' objects are imported): an update module more only
	/// then (the rising balloon's RA3FlungUpdate: it changes the order of the updates due in a frame, GameLogic's heap)
	bool ra3Rules4 = false;
};

struct ImportResult
{
	std::string objectIni;          ///< "Object ..." block
	std::string weaponIni;          ///< "Weapon ..." blocks
	std::string armorIni;           ///< "Armor ..." blocks
	std::string locomotorIni;       ///< "Locomotor ..." blocks
	std::string projectileIni;      ///< "Object ..." blocks of the weapons' projectiles
	std::string createdIni;         ///< "Object ..." blocks of what the weapons' ObjectCreationLists make (R5.4)
	std::string oclIni;             ///< "ObjectCreationList ..." blocks (R5.4)
	std::string fxListIni;          ///< "FXList ..." blocks: Red Alert 3 FXLists, played by RA3FXList nuggets
	std::string upgradeIni;         ///< "Upgrade ..." blocks: the upgrades its modules wait for (R5.7)
	std::string specialPowerIni;    ///< "SpecialPower ..." blocks: its abilities' templates (R5.9)
	std::string commandIni;         ///< "CommandButton ..." and "CommandSet ..." blocks (R6.3), after the objects they name
	std::vector<std::string> skipped;   ///< RA3 modules and fields with no engine counterpart
	/// (R11.1) whose they are: from this index of skipped on, the items are this engine template's (the object's own,
	/// a projectile's or a made object's, imported with it); before the first, the object's
	std::vector<std::pair<size_t, std::string> > skippedOwners;
	std::vector<std::string> notes;
	bool ok = false;
};

/// imports one GameObject; names already in `done` (weapons, armors, locomotors written by an
/// earlier call) are not written again
bool importGameObject(const Asset &gameObject, const ImportOptions &options, std::set<std::string> &done,
                      ImportResult &out);

/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) one projectile object alone, as a weapon's ProjectileNugget makes
/// it (the weapons' veteran projectiles, RA3VetProjectile: imported last by RA3Game::prepareMap, the other templates keep their numbers)
bool importProjectile(const Asset &projectile, const ImportOptions &options, std::set<std::string> &done, ImportResult &out);

/// OpenCNC (rules 4, E220 12-08, the 10' leftovers 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1) one weapon alone (a computer's power record's
/// SpecialPowerWeapon no object made: the magnetic satellite's; imported last by RA3Game::prepareMap, the other templates keep their numbers)
bool importWeapon(const Asset &weapon, const ImportOptions &options, std::set<std::string> &done, ImportResult &out);

/// What Red Alert 3's data says about a unit, as one JSON object (R5's reference values: cost, health,
/// armor, speed, turn and acceleration times, every weapon with its timing, range, targets and the
/// first damage it reaches). The armor templates it uses are added to `armors` (armorFacts).
std::string unitFacts(const Asset &gameObject, const ImportOptions &options, std::vector<const Asset *> &armors);
/// an armor template as one JSON object: the scalar for each damage type, default, front / side / rear
std::string armorFacts(const Asset &armor);

/// (1.1) a GameObject's side, build cost and whether it is a building, read as unitFacts reads them (a scenario's
/// lineup: every unit or building of a side). 3.1a: Tiberian Twilight's (and Red Alert 3's) side is a PlayerTemplate
/// reference, named with `find` when given; Tiberian Twilight's units cost command points, not money
struct ObjectSummary
{
	std::string side;
	float cost = 0;
	int commandPoints = 0;
	bool structure = false;
};
ObjectSummary objectSummary(const Asset &gameObject,
                            const std::function<const Asset *(const char *type, uint32_t id)> &find = nullptr);

/// A Red Alert 3 AttributeModifier (R5.4): what a weapon, an upgrade, a veterancy level or an aura changes on an
/// object for a while. An "Xml" type: read with the offsets tools/sage/layout.py gives.
struct AttributeModifierData
{
	struct Modifier
	{
		int type = 0;           ///< Red Alert 3's number (Enums::RedAlert3::AttributeTypeNames, the attribute modifier pool's): (1.3.14) the
		                        ///< other games' mapped by name, those Red Alert 3 has not got keep theirs (above Red Alert 3's)
		int gameType = 0;       ///< (1.3.14) the game's own (AttributeTypeNames, SageEnums.h): for reports
		float value = 0;        ///< Percentage as a fraction
	};
	Game game = Game::RedAlert3;
	int category = 0;           ///< AttributeModifierCategoryNames
	float duration = 0;         ///< seconds; 0: until taken away
	uint32_t removeWhenDisabled = 0;   ///< DisabledTypeNames bits
	const Asset *startFX = nullptr;
	const Asset *endFX = nullptr;
	const Asset *shader = nullptr;   ///< (R10.15) a ShaderOverride: the object drawn with other effects (frozen...)
	std::vector<uint32_t> modelConditionsSet, modelConditionsClear, statusToSet;   ///< flag words (empty: none)
	unsigned stackingLimit = 1;
	int armorSetType = 0;
	bool replaceInCategoryIfLongest = false;
	bool ignoreIfAnticategoryActive = false;
	std::vector<Modifier> modifiers;
};
bool readAttributeModifier(const Asset &asset, AttributeModifierData &out);
/// one JSON object (the RA3_ATTRIBUTE_REPORT)
std::string attributeModifierFacts(const Asset &asset);

/// A Red Alert 3 ExperienceLevelTemplate (R5.7): one veterancy level (Rank 1 the first, 4 heroic) of the GameObjects
/// it names (Target): the experience to reach it, what killing one at it is worth, the upgrades it gives and the
/// attribute modifiers it brings. An "Xml" type (tools/sage/layout.py ExperienceLevelTemplate).
struct ExperienceLevelData
{
	int rank = 0;
	int requiredExperience = 1;
	int experienceAward = 0;
	std::vector<uint32_t> upgrades;     ///< UpgradeTemplate instance ids
	std::vector<uint32_t> targets;      ///< GameObject instance ids
	std::vector<uint32_t> modifiers;    ///< AttributeModifier instance ids
};
bool readExperienceLevel(const Asset &asset, ExperienceLevelData &out);

} // namespace Sage
