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
#include <memory>
#include <set>
#include <string>
#include <utility>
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
	/// CustomSageEngine (rules 4, E213 12-08, the 12-07 order's 9-4) a rules-4 game (RA3Pathfinder::ra3Rules4Game, RA3Game's importOptions; set before
	/// prepareMap imports the map's objects and the later ones, not when the powers' objects are imported): an update module more only
	/// then (the rising balloon's RA3FlungUpdate: it changes the order of the updates due in a frame, GameLogic's heap)
	bool ra3Rules4 = false;
	/// CustomSageEngine (SAGE 2.0 binary direct bind): populate Upgrade / SpecialPower / Armor / Locomotor descriptors in
	/// ImportResult instead of formatting INI text blocks, so SageBinaryBinder binds TokenObject fields straight into
	/// the engine template stores (false: legacy INI text output for stream_test or CSE_SAGE_INI_IMPORT_OLD=1)
	bool directBinaryTemplates = false;
};

struct BinaryDependencyData
{
	std::vector<std::string> forbiddenUpgrades;
	std::vector<std::string> forbiddenConditions;
	std::vector<std::string> requiredConditionsAny;
	std::vector<std::string> requiredStatusAny;
};

struct BinaryUpgradeItem
{
	std::string name;
	uint32_t id = 0;
	const Asset *asset = nullptr;
	std::vector<std::string> requiredObjects;
	std::vector<std::string> neededUpgrades;
	BinaryDependencyData dep;
	bool depNeedsItself = false;
};

struct BinarySpecialPowerItem
{
	std::string name;
	uint32_t id = 0;
	const Asset *asset = nullptr;
	std::string requiredScience;
	std::vector<std::string> forbiddenSciences;
	std::vector<std::string> requiredObjects;
	BinaryDependencyData dep;
	std::vector<std::string> depNeededUpgrades;
	std::vector<std::string> depRequiredObjects;
	std::string depObjectFilter;
	std::string objectFilter;
	std::string forbiddenObjectFilter;
	std::vector<std::string> disallowedTargetModelStates;
};

struct BinaryArmorItem
{
	std::string name;
	const Asset *asset = nullptr;
};

struct BinaryLocomotorItem
{
	std::string name;
	const Asset *asset = nullptr;
	float speed = 0.0f;
	float gravityMult = 1.0f;
	bool squad = false;
	std::string waterTransitionFxName;
};

struct BinaryRA3LocomotorItem
{
	std::string name;
	const Asset *asset = nullptr;
	std::string waterTransitionFxName;
};

struct BinaryFXListItem
{
	std::string name;
	uint32_t fxListId = 0;
	bool playEvenIfShrouded = false;
};

struct BinaryCommandButtonItem
{
	enum Kind
	{
		CMD_OBJECT_UPGRADE,
		CMD_PLAYER_UPGRADE,
		CMD_UNIT_BUILD,
		CMD_DOZER_CONSTRUCT
	};
	std::string name;
	Kind kind = CMD_UNIT_BUILD;
	std::string targetName;
};

struct BinaryCommandSetItem
{
	std::string name;
	std::vector<std::pair<int, std::string> > slots;
};

struct BinaryOCLAttackNugget
{
	int numberOfShots = 1;
	int weaponSlot = 0;
	float deliveryDecalRadius = 0.0f;
};

struct BinaryOCLStrafeNugget
{
	std::string objectName;
	int count = 1;
	float height = 0.0f;
	float distanceFromTarget = 0.0f;
	bool hasInterOffset = false;
	float interX = 0.0f, interY = 0.0f, interZ = 0.0f;
	bool hasIntraOffset = false;
	float intraX = 0.0f, intraY = 0.0f, intraZ = 0.0f;
	bool maintainOffsetToTarget = true;
};

struct BinaryOCLParabolicNugget
{
	std::string objectName;
	uint32_t initialDelayMs = 0;
	uint32_t approachTimeMs = 0;
	float ra3InitialDelaySeconds = 0.0f;
	float ra3ApproachSeconds = 0.0f;
	float ra3ApproachRoll = 0.0f;
	float ra3LeaveRoll = 0.0f;
	float startDistance = 0.0f;
	float endDistance = 0.0f;
	float cruiseHeight = 0.0f;
	float attackHeight = 0.0f;
	bool hasOffset = false;
	float offsetX = 0.0f, offsetY = 0.0f, offsetZ = 0.0f;
	bool trackTarget = false;
};

struct BinaryOCLFlingNugget
{
	std::string objectName;
	int count = 1;
	bool hasOffset = false;
	float offsetX = 0.0f, offsetY = 0.0f, offsetZ = 0.0f;
	float distanceMin = 0.0f, distanceMax = 0.0f;
	float angleMin = 0.0f, angleMax = 0.0f;
	bool hasLandDistance = false;
	float landMin = 0.0f, landMax = 0.0f;
	bool ra3UsePrimaryForOffsets = false;
	float speed = 1.0f;
	float height = 0.0f;
	bool hasInitialDelay = false;
	uint32_t initialDelayMs = 0;
};

struct BinaryOCLCreateObjectNugget
{
	std::vector<std::string> objectNames;
	std::string putInContainer;
	std::string ra3CreateFX;
	int count = 1;
	bool hasOffset = false;
	float offsetX = 0.0f, offsetY = 0.0f, offsetZ = 0.0f;
	uint32_t dispositionMask = 0x1u;
	bool ra3UseWaterSurface = false;
	bool hasLifetime = false;
	uint32_t minLifetimeMs = 0, maxLifetimeMs = 0;
	bool hasInvulnerableTime = false;
	uint32_t invulnerableTimeMs = 0;
	bool hasHealth = false;
	float minHealthFraction = 1.0f, maxHealthFraction = 1.0f;
	bool skipIfSignificantlyAirborne = false;
	bool containInsideSourceObject = false;
	bool requiresLivePlayer = false;
	bool cc3ScaleTiberiumField = false;
	bool ra3StrafeMove = false;
	float ra3FallSpeed = 0.0f;
	bool ra3IssueMove = false;
	bool ra3OrdersR4Only = false;
	bool ra3CreateAtTarget = false;
	bool ra3MoveToGround = false;
	bool ra3OrientToMoveDest = false;
	bool ra3MoveTargetUsesOffset = false;
	bool ra3MoveEvacuate = false;
	bool cc3SpawnAround = false;	///< (Command & Conquer 3's lists: RA3CreateObjectNugget.h)
	bool cc3MoveTargetUsesDisposition = false;
	bool cc3EvacuateAndExit = false;
	std::string ra3FireSpecialPower;
	bool ra3ReflectToSource = false;
	bool hasStartBusy = false;
	uint32_t ra3StartBusyMs = 0;
	bool ra3DisabledWhileBusy = false;
	std::string ra3TempCondition;
	uint32_t ra3TempConditionMs = 0;
	bool ra3CopyUpgrades = false;
	std::string ra3StatusFromParent;
	bool ra3OrientToPrimary = false;
	bool ra3OrientToSecondary = false;
	bool hasOrientOffset = false;
	float ra3OrientOffsetDeg = 0.0f;
	bool ra3OffsetLocal = false;
	bool orientInForceDirection = false;
	bool okToChangeModelColor = false;
	bool ra3InheritScriptingName = false;
	bool ra3DoNotTreatAsStructure = false;
	bool ra3CreatorsHealthAsBase = false;
	bool ra3CreatorsHealthPercent = false;
	bool ra3DoNotCopyScale = false;
	bool spreadFormation = false;
	float minDistanceAFormation = 0.0f, minDistanceBFormation = 0.0f, maxDistanceFormation = 0.0f;
	bool fadeIn = false, fadeOut = false;
	bool hasFadeTime = false;
	uint32_t fadeTimeMs = 0;
	std::string fadeSound;
	std::vector<std::string> ra3StartingConditions;
	std::string ra3DestinationPlayer;
	std::string ra3WaypointSpawn;
	bool hasJustBuiltTime = false;
	uint32_t ra3JustBuiltMs = 0;
	int ra3VeterancyLevel = 0;
	bool ra3UseUpgradedLocomotor = false;
	float ra3VelocityScale = 1.0f;
	bool hasHordeDensity = false;
	float ra3MinHordeDensity = 1.0f, ra3MaxHordeDensity = 1.0f;
	bool ra3ClampToGround = false;
	std::vector<std::string> ra3RequiredUpgrades;
	std::vector<std::string> ra3ForbiddenUpgrades;
	float ra3DispositionIntensity = 0.0f;
	bool ra3PreserveLayer = false;
	bool ra3NoProducer = false;
	bool hasMinForceYaw = false;
	float ra3MinForceYawDeg = 0.0f;
	bool hasMaxForceYaw = false;
	float ra3MaxForceYawDeg = 0.0f;
	int ra3AngleMode = 0;
	bool hasDispositionAngle = false;
	float ra3DispositionAngleDeg = 0.0f;
	bool hasRandomForce = false;
	float minForceMagnitude = 0.0f, maxForceMagnitude = 0.0f;
	float minForcePitchDeg = 0.0f, maxForcePitchDeg = 0.0f;
};

struct BinaryOCLItem
{
	std::string name;
	bool chooseOne = false;
	std::vector<std::string> fireWeapons;
	std::vector<BinaryOCLAttackNugget> attacks;
	std::vector<BinaryOCLStrafeNugget> strafes;
	std::vector<BinaryOCLParabolicNugget> parabolics;
	std::vector<BinaryOCLFlingNugget> flings;
	std::vector<BinaryOCLCreateObjectNugget> creates;
};

struct BinaryWeaponDamageScalarSpec
{
	float scalarFraction = 1.0f;
	bool hasRaw = false;
	float ra3Raw = -1.0f;
	std::string filter;
};

struct BinaryWeaponEffectSpec
{
	enum Type
	{
		EFF_DAMAGE,
		EFF_LINEDAMAGE,
		EFF_WARHEAD,
		EFF_SUPPRESSION,
		EFF_SPECIALPOWER,
		EFF_FX,
		EFF_INFORMTARGET,
		EFF_LASER,
		EFF_STREAM,
		EFF_SLAVESATTACK,
		EFF_DELAYED,
		EFF_UPGRADED,
		EFF_OCL,
		EFF_FIREONOBJECTS,
		EFF_DOT,
		EFF_ATTRIBUTEMODIFIER,
		EFF_SHOCK,
		EFF_PARALYZE,
		EFF_ATTACH,
		EFF_SECONDARYDAMAGE,
		EFF_DAMAGECONTAINED,
		EFF_LIFTOBJECT,
		EFF_GRAPPLINGHOOK,
		EFF_ACTIVATESWEEP,
		EFF_TINTOBJECTS
	};
	Type type = EFF_DAMAGE;

	float amount = 0.0f;
	float radius = 0.0f;
	float minRadius = 0.0f;
	float taperOff = -1.0f;
	float shockTaperOff = 0.0f;
	bool hasArc = false;
	float arcDeg = 360.0f;
	bool arcInverted = false;
	std::string damageType;
	std::string deathType;
	bool hasDamageFXType = false;
	int damageFXType = -1;
	std::string filter;
	std::string secondFilter;
	bool hasTestType = false;
	int testType = 4;
	bool hasMaxHeight = false;
	float maxHeight = -1.0f;
	bool hasMaxHeightAboveTerrain = false;
	float maxHeightAboveTerrain = -1.0f;
	bool hasMaxHealthPercent = false;
	float maxHealthFraction = 0.0f;
	bool hasHealShooter = false;
	float healShooterFraction = 0.0f;
	bool ra3LeechCrush = false;
	float ra3HealMaxHealthFraction = 0.0f;
	bool notifyOnKill = false;
	bool killShooter = false;
	bool radiusAffectsBridges = false;
	int liftLinkId = 0;				///< (Uprising) ActivateLiftObjectNugget's LiftObjectLinkID
	bool forceFXPosition = false;
	bool notifyPreDamagePos = false;
	std::string underAttackEva;		///< UnderAttackOverrideEvaEvent
	std::string victimRevealer;		///< VictimShroudRevealer: an object's name
	bool underAttackSilent = false;	///< the weapon's ShouldPlayUnderAttackEvaEvent is false
	int damageSubType = 0;
	float width = 0.0f;
	bool dynamic = false;
	float overShoot = 0.0f;
	float offsetAngleDeg = 0.0f;
	float leadIn = 0.0f;
	float leadOut = 0.0f;
	std::vector<BinaryWeaponDamageScalarSpec> scalars;
	std::string targetName;
	std::string secondName;
	std::vector<std::string> upgradeNames;
	int maxUnits = 100;
	uint32_t durationMs = 0;
	bool hasDuration = false;
	uint32_t intervalMs = 1000;
	float suppressionDurationSec = 0.0f;
	int ra3Frames1 = -1;
	int ra3Frames2 = -1;
	bool circle = false;
	float zMult = 1.0f;
	bool skipStunned = false;
	int forbidStunned = 0;			///< STUNNED 1, STUNNED_STANDING_UP 2, STUNNED_FLAILING 4
	bool shockInverted = false;		///< InvertShockWave
	float preColorSec = 0.0f;
	float postColorSec = 0.0f;
	float sustainedColorSec = 0.0f;
	float frequency = 0.0f;
	float amplitude = 0.0f;
	float tintR = 1.0f;
	float tintG = 1.0f;
	float tintB = 1.0f;
	bool atTarget = false;
	bool attackVictim = false;
	bool returnToSource = false;
	bool primaryIsVictim = false;
	bool attachToPrimary = false;
	bool ownedBySecondary = false;
	bool reflectToSource = false;
	std::string paralyzeType = "NONE";
	std::string removeParalyzeType = "NONE";
	bool onlyAffectOwner = false;
	float minFudge = 0.85f;
	float maxFudge = 1.15f;
	bool aliveOnly = true;
	bool removeIfHealed = false;
	bool ra3NuggetPower = false;
	int beamId = 0;
	bool onlyIfInactive = false;
	std::string hitGroundFX;
	bool hasFireOnVictimObject = false;
	bool fireOnVictimObject = false;
	std::string attachModuleId;
};

/// one nugget of a Red Alert 3 (or Uprising) weapon, in the data's order (RA3WeaponEffectNugget::create)
struct BinaryRA3NuggetSpec
{
	uint32_t typeId = 0;					///< its type's hash (the original's factory table)
	bool acts = false;						///< it does something where it hits (else it counts for the choice of targets alone)
	bool alwaysLegal = false;				///< LuaEventNugget
	bool requiresUpgrade = false;			///< RequiredUpgrade given
	std::vector<std::string> requiredUpgrades;	///< any of them (none known: never)
	std::vector<std::string> requiredStatuses;	///< RequiredObjectStatus (Kane's Wrath): the shooter has them all
	std::vector<std::string> forbiddenUpgrades;	///< none of them
	bool forbiddenLeechHeld = false;		///< forbidden by the upgrade of a LeechPercentMaxHealthDamageNugget beside it
	std::string filter;						///< SpecialObjectFilter
	int delayMs = 0;						///< DelayTimeSeconds, ShockwaveDelaySeconds
	int delayFrames = -1;					///< ... as the original's frames (-1: its milliseconds)
	float damageSpeed = 0.0f;				///< DamageSpeed (a DamageNugget of Red Alert 3's or Uprising's)
	BinaryWeaponEffectSpec effect;
};

struct BinaryWeaponItem
{
	struct ProjectileEntry
	{
		std::string name;
		float x = 0.0f;
		float y = 0.0f;
		int barrelOverride = -1;
	};
	struct VetProjectileEntry
	{
		int index = 0;
		int level = 0;
		std::string name;
	};
	std::string name;
	bool isSyntheticSubWeapon = false;
	float primaryDamage = 0.0f;
	float primaryDamageRadius = 0.0f;
	float attackRange = 0.0f;
	float minimumAttackRange = 0.0f;
	bool hasAimDelta = false;
	float acceptableAimDeltaDeg = 0.0f;
	bool hasDamageAndDeathType = false;
	std::string damageType;
	std::string deathType;
	float weaponSpeed = 99999.0f;
	bool scaleWeaponSpeed = false;
	float minWeaponSpeed = 99999.0f;
	float ra3SpeedLow = 99999.0f;		///< MinWeaponSpeed
	float ra3SpeedHigh = 99999.0f;	///< MaxWeaponSpeed
	float ra3SpeedAsWritten = 99999.0f;	///< WeaponSpeed itself (weaponSpeed: how fast its projectile really goes)
	bool ra3SpeedDrawn = false;			///< WeaponSpeed is 0: a speed between the two for each projectile
	std::string projectileObject;
	std::vector<ProjectileEntry> ra3Projectiles;
	std::vector<VetProjectileEntry> ra3VetProjectiles;
	bool projectilesCollideNone = false;
	int32_t ra3CollidesWith = -1;		///< ProjectileCollidesWith, the bits as in the data (WeaponCollideType); -1: another game's
	uint32_t radiusDamageAffectsMask = 0x04u;
	bool hasAntiMask = false;
	uint32_t antiMask = 0;
	uint32_t forbiddenAntiMask = 0;

	bool ra3MeleeWeapon = false;
	bool ra3CanFireWhileMoving = false;
	bool hasRA3ReAcquireDetail = false;
	int ra3ReAcquireDetail = 1;
	bool damageDealtAtSelfPosition = false;
	bool ra3ProjectileSelf = false;
	bool ra3ScaleRangeByAmmo = false;
	bool ra3HitStoredTarget = false;
	std::string ra3HitStoredFilter;
	float scatterRadius = 0.0f;
	bool ra3ScatterIndependently = false;
	bool ra3FromUprising = false;
	bool ra3ScatterAlways = false;
	bool ra3ProjectileSelfUsesPathfinder = false;
	bool ra3UpdateBarrelConditions = false;
	std::string ra3PreAttackWeapon;
	std::string ra3PreferredTargetBone;
	std::vector<std::string> ra3RequiredFiringStatuses;
	std::vector<std::string> ra3ForbiddenFiringStatuses;
	bool ra3IgnoreTargetAsObstacle = false;
	std::vector<std::string> ra3IncompatibleModifiers;
	bool hasRA3HitPercentage = false;
	float ra3HitPercentageFraction = 1.0f;
	bool ra3IgnoresContactPoints = false;
	bool ra3PlayTargetDeadEva = true;
	std::vector<std::pair<float, std::string> > scatterRadiusVsType;
	uint32_t ra3FiringDurationMs = 0;
	uint32_t delayBetweenShotsMinMs = 0;
	uint32_t delayBetweenShotsMaxMs = 0;
	int clipSize = 0;
	uint32_t clipReloadMinMs = 0;
	uint32_t clipReloadMaxMs = 0;
	int autoReloadsClip = 0;
	bool hasRA3Times = false;
	int ra3Times[4][2] = {};
	uint32_t preAttackDelayMs = 0;
	int preAttackType = 0;
	int ra3PreAttackPer = 0;
	bool ra3FinishAttackOnceStarted = false;
	std::string combinedAttackFilter;	// (CombinedAttackObjectFilter)
	bool ra3AttackNeedsLineOfSight = false;
	bool ra3LineOfSightFlag = false;
	bool ra3IgnoreWallRelationship = false;
	bool ra3IgnoreEnclosure = false;
	bool ra3HoldDuringReload = false;
	bool ra3ForceEmptyEntireClip = false;
	bool ra3ReloadWhenAttackStops = false;
	bool ra3NotAttractedByMagnets = false;
	bool ra3SyncAmmoOnActivate = false;
	bool ra3CapableOfFollowingWaypoints = false;
	bool ra3ChaseWeapon = false;
	bool ra3InstantLoadClip = false;
	float ra3RangeBonusMinHeight = 0.0f;
	float ra3RangeBonus = 0.0f;
	float ra3RangeBonusPerFoot = 0.0f;
	float ra3RestrictedHeightRange = 0.0f;
	bool ra3UseCenterForRangeCheck = false;
	bool ra3ContactWeapon = false;
	std::string fireSound;
	std::string ra3FireSoundPerClip;
	std::string ra3FiringLoopSound;
	bool ra3FiringLoopSoundStopsOnReload = false;
	std::string fireFX;
	bool ra3NuggetsGiven = false;
	bool ra3RevealShroudOnFire = false;
	int ra3VirtualDamage = 0;
	uint32_t suspendFXDelayMs = 0;
	bool ra3CheckStatusFlagsInRangeChecks = true;
	float ra3AimAside = 0.0f;	///< Red Alert 3's AimDirection: an angle, in radians
	bool ra3HasAimDirection = false;
	float ra3AimDirectionX = 0.0f;
	float ra3AimDirectionY = 0.0f;
	float ra3AimDirectionZ = 0.0f;

	std::vector<BinaryWeaponEffectSpec> effects;
	std::vector<BinaryRA3NuggetSpec> ra3Nuggets;	///< (ra3NuggetsGiven) instead of the effects
	std::string ra3ImpactFX;					///< a warhead's FireFX: an SageFXList where it hits, after its nuggets
	std::string ra3FireVeteranFX;				///< FireVeteranFX
	std::string ra3PreAttackFX;					///< PreAttackFX
	float ra3MinTargetPitchDeg = -180.0f, ra3MaxTargetPitchDeg = 180.0f;	///< MinTargetPitch, MaxTargetPitch
	int32_t ra3ShotsPerBarrel = 0;				///< ShotsPerBarrel
	float ra3ContinueAttackRange = 0.0f;		///< ContinueAttackRange
	bool ra3BombardType = false;				///< BombardType
	float ra3IdleAfterFiringSeconds = -1.0f;	///< IdleAfterFiringDelaySeconds
	std::string ra3CountsAsWeapon;				///< WeaponAiHintInfo's UseAsWarheadForDamageCalculations
};

struct BinaryDrawModuleSpec
{
	std::string className;
	std::string moduleTag;
	std::string gameObjectTag;
	int drawModuleIndex = 0;
	std::string model;
	std::string turretBone;
	std::string turretPitchBone;
	bool takesWeaponSlots = false;
	std::vector<std::pair<int, int> > weaponSlots;
};

struct BinaryDieMuxSpec
{
	std::string deathTypesSpec;
	std::string veterancyLevelsSpec;
	std::vector<std::string> exemptStatus;
	std::vector<std::string> requiredStatus;
	std::vector<std::string> ra3ExemptStatus;
	std::vector<std::string> ra3RequiredStatus;
	std::vector<std::string> ra3UpgradeRequired;
	std::vector<std::string> ra3UpgradeForbidden;
};

struct BinaryUpgradeMuxSpec
{
	std::vector<std::string> triggeredBy;
	std::vector<std::string> conflictsWith;
	std::vector<std::string> removesUpgrades;
	std::string fxListUpgrade;
	bool requiresAllTriggers = false;
	bool ra3Permanent = false;
	std::string customAnim;	// CustomAnimAndDuration: AnimState
	uint32_t customAnimFrames = 0;
};

struct BinaryBodyDamageRangeSpec
{
	float minFrac = 0.0f;
	float maxFrac = 0.0f;
	std::string attributeModifier;
};

struct BinaryBodyModuleSpec
{
	std::string className;
	std::string moduleTag;
	bool isInactive = false;
	bool isRA3Body = false;
	bool isRA3PropBody = false;
	float maxHealth = 100.0f;
	float initialHealth = 100.0f;
	bool hasDamagedPct = false;
	float damagedPctFrac = 0.66666663f;
	bool hasReallyDamagedPct = false;
	float reallyDamagedPctFrac = 0.33333331f;
	std::vector<BinaryBodyDamageRangeSpec> damageRangeModifiers;
	float dodgePercent = 0.0f;
	uint32_t enteringDamagedTransitionMs = 0;
	uint32_t enteringReallyDamagedTransitionMs = 0;
	std::string grabObject;
	std::string healingBuffFX;
	std::string damagedAttributeModifier;
	std::string reallyDamagedAttributeModifier;
	float cheerRadius = 200.0f;
	bool removeUpgradesOnDeath = false;
	bool burningDeathBehavior = false;
	std::string burningDeathFX;
	bool isCC3Shield = false;
	float shieldAmount = 0.0f;
	std::string shieldArmor;
	uint32_t shieldRechargeMs = 0;
	std::string shieldActiveModelCondition;
	std::string shieldEnabledFX;
	std::string shieldDepleteFX;
	std::string shieldRechargeEndFX;
	std::string shieldTakeDamageFX;
	struct KWDamageTriggerSpec
	{
		float healthLevelBelowPercent = 0.0f;
		std::string removeUpgrade;
		std::vector<std::string> removeStatus;
	};
	std::string secondChanceUpgrade;
	uint32_t secondChanceHeal = 0;
	std::vector<KWDamageTriggerSpec> kwDamageTriggers;
	std::shared_ptr<struct BinaryKWMetaBodySpec> kwMeta;
};

struct BinaryKWMetaBodySpec
{
	enum Kind
	{
		KW_BODY_BASE = 0,
		KW_BODY_CITY = 1,
		KW_BODY_SF = 2,
		KW_BODY_TIBERIUM = 3,
		KW_BODY_ICMUMO = 4
	};
	Kind kind = KW_BODY_SF;
	float influenceRadius = 0.0f;
	float tiberiumInfluence = 0.0f;
	float populationInfluence = 0.0f;
	float unrestInfluence = 0.0f;
	float influenceDecayWithRange = 0.0f;
	float dollarsPerTiberiumDamage = 0.0f;
	float dollarsPerPopulationDamage = 0.0f;

	// MetaBaseBody
	uint32_t tier1TiberiumProduction = 0;
	uint32_t tier2TiberiumProduction = 0;
	float tier2TiberiumInfluence = 0.0f;
	float tier2PopulationInfluence = 0.0f;
	float tier2UnrestInfluence = 0.0f;
	uint32_t tier3TiberiumProduction = 0;
	float tier3TiberiumInfluence = 0.0f;
	float tier3PopulationInfluence = 0.0f;
	float tier3UnrestInfluence = 0.0f;
	int startingTier = 1;
	int startWithStratBuilding = 0;
	float influenceRadiusTier2 = 0.0f;
	float influenceRadiusTier3 = 0.0f;
	bool startWithDefenses = false;
	bool startWithPowerPlants = false;
	bool startDamaged = false;
	bool specialTiberiumInfluence = false;

	// MetaCityBody
	float slightlyLowPopulationPct = 0.75f;
	float lowPopulationPct = 0.50f;
	float reallyLowPopulationPct = 0.25f;
	float maxUnrest = 100.0f;
	float slightlyLowUnrestPct = 0.75f;
	float lowUnrestPct = 0.50f;
	float reallyLowUnrestPct = 0.25f;
	float initialUnrest = 0.0f;
	int minHumanCityTiberiumBonus = 0;
	int maxHumanCityTiberiumBonus = 0;
	int alienCityTiberiumBonusPop = 0;
	float alienCityTiberiumBonusPopThreshold = 0.0f;

	// MetaTiberiumBody
	float slightlyLowTiberiumPct = 0.75f;
	float lowTiberiumPct = 0.50f;
	float reallyLowTiberiumPct = 0.25f;
};

struct BinaryDumbProjectileSpec
{
	float firstHeight = 0.0f;
	float secondHeight = 0.0f;
	float firstPercentIndentPct = 30.0f;
	float secondPercentIndentPct = 70.0f;
	float flightPathAdjustDistPerSec = 1000.0f;
	bool orientToFlightPath = true;
	bool tumbleRandomly = false;
	bool detonateCallsKill = false;
};

struct BinaryRA3ProjectileUpdateSpec
{
	int stateMachine = -1;
	float minDetonationHeight = 0.0f;
	float minTargetDistance = 0.0f;
	bool launchAtTargetPos = false;

	bool bombFall = false;
	float bombInitialSpeed = 0.0f;
	float bombAccel = 0.0f;
	float bombTerminal = 0.0f;
	float bombForwardDamping = 1.0f;
	float bombRotSpeed = 0.0f;
	float bombTerminalRot = 0.0f;

	bool straightLine = false;
	float lineMuzzle = 0.0f;
	float lineAccel = 0.0f;
	float lineTerminal = 0.0f;

	std::string projectilePath;
	float splineVelocity = 0.0f;
	float splineRange = 0.0f;
	float splineGravity = 1.0f;

	float firstHeight = 0.0f;
	float secondHeight = 0.0f;
	float firstPercentIndentPct = 30.0f;
	float secondPercentIndentPct = 70.0f;
	float flightPathAdjustDistPerSec = 1000.0f;
	bool orientToFlightPath = true;
	bool tumbleRandomly = false;
	bool detonateCallsKill = true;
};

struct BinaryRA3BezierProjectileSpec
{
	float firstHeight = 0.0f;
	float secondHeight = 0.0f;
	bool hasFirstHeightMax = false;
	float firstHeightMax = -1e30f;
	bool hasSecondHeightMax = false;
	float secondHeightMax = -1e30f;
	float firstPercentIndentPct = 33.0f;
	float secondPercentIndentPct = 66.0f;
	bool hasRA3PercentIndentRaw = false;
	float ra3FirstPercentIndentRaw = -1.0f;
	float ra3SecondPercentIndentRaw = -1.0f;
	bool ignoreTerrainHeight = false;
	float firstPercentHeight = 0.0f;
	float secondPercentHeight = 0.0f;
	float curveFlattenMinDist = 0.0f;
	float sidewaysDrift = 0.0f;
	bool pingPongSidewaysDrift = false;
	int maxPathPoints = 0;
	float accelerationPerSecSq = 0.0f;
	bool fireStraightThenCurve = false;
	float straightDistance = 0.0f;

	float flightPathAdjustDistPerSec = 0.0f;
	bool hasRA3FlightPathAdjustRaw = false;
	float ra3FlightPathAdjustRaw = -1.0f;
	bool dontTrackTarget = false;
	bool adjustStraightOnly = false;
	bool ignoreContactPoints = false;
	bool useAttachPosOnVictim = false;
	float targetVectorOffset = 0.0f;
	bool targetOffsetAlongVec = false;

	bool torpedo = false;
	bool orientToFlightPath = false;
	bool tumbleRandomly = false;
	bool crushStyle = false;
	bool dontSetNoAttackStatus = false;

	bool detonateCallsKill = false;
	bool hasFriendlyOpacityMin = false;
	float friendlyOpacityMinPct = 50.0f;
	bool hasDisguiseTransition = false;
	uint32_t disguiseTransitionMs = 500;
	bool hasDisguiseRevealTransition = false;
	uint32_t disguiseRevealTransitionMs = 500;
	bool hasRA3DisguiseInstant = false;
	bool ra3DisguiseInstant = true;
	bool noDetonate = false;
	bool dieOnImpact = false;
	bool dontDieOnDetonate = false;
	bool detonateOnApex = false;
	bool onlyOnCollision = false;

	float maxDistanceToTravel = 0.0f;
	std::string maxDistanceReachedFX;
	std::string groundHitFX;
	std::string groundHitWeapon;

	int bounceCount = 0;
	float bounceDistance = 0.0f;
	float bounceFirstHeight = 0.0f;
	float bounceSecondHeight = 0.0f;
	float bounceFirstPercentIndent = 0.0f;
	float bounceSecondPercentIndent = 0.0f;
	std::string groundBounceFX;
	std::string groundBounceWeapon;

	bool hasFinalStuckTime = false;
	uint32_t finalStuckTimeMs = 0;
	bool hasPreLandingStateTime = false;
	uint32_t preLandingStateTimeMs = 0;
	float preLandingSeconds = 0.0f;		///< PreLandingStateTime as the data has it
};

struct BinaryPhysicsSpec
{
	float mass = 1.0f;
	float gravityMult = 1.0f;
	bool killWhenRestingOnGround = false;
	bool hasMinFallHeightForDamage = false;
	float minFallHeightForDamage = 40.0f;
	bool hasCurveHeights = false;
	float firstHeight = 1.3f, secondHeight = 1.3f;
	bool hasCurveIndents = false;
	float firstIndent = 0.33f, secondIndent = 0.66f;
	bool hasBounceHeights = false;
	float bounceFirstHeight = 1.3f, bounceSecondHeight = 1.3f;
	bool hasBounceIndents = false;
	float bounceFirstIndent = 0.33f, bounceSecondIndent = 0.66f;
	bool hasCurvePercentHeights = false;
	float firstPercentHeight = 0.33f, secondPercentHeight = 0.66f;
	float curveFlattenMinDist = 0.0f;
	bool ignoreTerrainHeight = false;
	bool tumbleRandomly = false;
	bool hasMaxRotationVelocity = false;
	float maxRotX = 360.0f, maxRotY = 360.0f, maxRotZ = 360.0f;
	bool orientToFlightPath = false;
	bool allowBouncing = false;
	float bounceCount_unused = 0.0f;
	int bounceCount = 2;
	bool hasBounceDistance = false;
	float bounceDistance = 5.0f;
	std::string groundHitFX;
	std::string groundBounceFX;
	bool hasShockTimes = false;
	float shockTimes[3] = { 1.0f, 1.0f, 1.5f };	///< seconds: ShockStunnedTimeLow, ShockStunnedTimeHigh, ShockStandingTime
};

struct BinaryLifetimeSpec
{
	uint32_t minLifetimeMs = 0;
	uint32_t maxLifetimeMs = 0;
	bool hasR4 = false;
	uint32_t minLifetimeR4Ms = 0;
	uint32_t maxLifetimeR4Ms = 0;
	bool ra3DeathNone = false;
	std::string ra3DeathType;
	bool ra3IgnoreProjectileState = false;
	std::string ra3CountdownSound;
	std::string ra3CountdownCompleteSound;
	uint32_t ra3CountdownCompleteLeadFrames = 0;
	uint32_t ra3CountdownIntervalFrames = 0;
	int ra3CountdownPlays = 0;
};

struct BinaryFireWeaponCollideSpec
{
	std::string weaponName;
	int where = 0;
	bool fireOnce = false;
	bool destroySelf = false;
	bool notProducer = false;
	std::vector<std::string> requiredStatus;
	std::vector<std::string> forbiddenStatus;
	bool ra3Own = false;
	bool ra3MustBeMoving = false;
	bool onlyWhileMoving = false;
	bool whenBeingCrushed = false;
	bool onlyFrontCollides = false;
	bool disableWhileFiring = false;
	bool notWhileAttacking = false;
	bool checkAimDelta = false;
	bool enemiesOnly = false;
	bool stanceOnlyWhileStationary = false;
	std::string forbiddenStance;
	bool hasFiringInterval = false;
	uint32_t firingIntervalMs = 0;
	uint32_t firingIntervalR4 = 0;
	std::string disableType;
	bool hasDisableDuration = false;
	uint32_t disableDurationMs = 0;
	bool hasAimDirection = false;
	float aimDirectionDeg = 0.0f;
	bool hasAcceptableAimDelta = false;
	float acceptableAimDeltaDeg = 180.0f;
	std::string targetFilter;
};

struct BinaryFireWeaponWhenDeadSpec
{
	std::string deathWeaponName;
	bool startsActive = true;
	BinaryDieMuxSpec dieMux;
	BinaryUpgradeMuxSpec upgradeMux;
	bool ra3AtDestination = false;
	bool ra3KillerIsSource = false;
	bool ra3FireAtGround = false;
	std::vector<std::string> ra3FocusFireKindOf;
	std::vector<std::pair<int, std::string> > ra3FireChance;
};

struct BinaryFXListDieSpec
{
	struct EventSpec
	{
		int index = 0;
		std::string fxName;
		bool orientToObject = true;
		float minThreshold = 0.0f;
		float maxThreshold = 0.0f;
		int direction = 4;
		bool forceObject = false;
	};
	std::string deathFXName;
	bool orientToObject = true;
	bool hasDieMux = false;
	BinaryDieMuxSpec dieMux;

	// RA3HelicopterSlowDeathBehaviorModuleData
	bool hasHeliOrbitTurnRate = false;
	float heliOrbitTurnRateDegPerSec = 140.0f;
	bool hasHeliOrbitFwdSpeed = false;
	float heliOrbitFwdSpeed = 0.0f;
	bool hasHeliOrbitFwdDamping = false;
	float heliOrbitFwdDamping = 1.0f;
	bool hasHeliMinSelfSpin = false;
	float heliMinSelfSpinDegPerSec = 100.0f;
	bool hasHeliMaxSelfSpin = false;
	float heliMaxSelfSpinDegPerSec = 300.0f;
	bool hasHeliSelfSpinUpdateDelay = false;
	uint32_t heliSelfSpinUpdateDelayMs = 0;
	bool hasHeliSelfSpinUpdateAmount = false;
	float heliSelfSpinUpdateAmountDegPerSec = 0.0f;
	bool hasHeliFallHowFast = false;
	float heliFallHowFastPct = 50.0f;
	bool hasHeliMaxBraking = false;
	float heliMaxBraking = 99999.0f;
	std::string heliSoundDeathLoop;
	bool hasHeliMinBladeFlyOffDelay = false;
	uint32_t heliMinBladeFlyOffDelayMs = 0;
	bool hasHeliMaxBladeFlyOffDelay = false;
	uint32_t heliMaxBladeFlyOffDelayMs = 0;
	std::string heliBladeObjectName;
	std::string heliBladeBoneName;
	std::string heliFXBlade;
	std::string heliOCLBlade;
	std::string heliFXHitGround;
	std::string heliOCLHitGround;
	std::string heliFXFinalBlowUp;
	std::string heliOCLFinalBlowUp;
	bool hasHeliDelayFromGround = false;
	uint32_t heliDelayFromGroundMs = 0;
	std::string heliFinalRubbleObject;
	std::string heliOCLEjectPilot;
	std::string heliAttachParticle;
	std::string heliAttachParticleBone;
	bool heliHasAttachParticleLoc = false;
	float heliAttachLocX = 0.0f, heliAttachLocY = 0.0f, heliAttachLocZ = 0.0f;
	std::vector<EventSpec> ra3Events;
};

struct BinaryRA3SquishCollideSpec
{
	uint32_t crushAnimTimeMs = 1000;
	int crushKillDelayMs = 500;
	bool useDirectionCheck = true;
	bool useVehicleStyleCrush = false;
	bool allowAllyCrush = false;
	bool levelZeroSquish = false;
};

struct BinaryWeaponSetUpgradeSpec
{
	std::string triggeredBy;
	int index = 0;
	std::vector<std::string> weaponUpgrades;
};

struct BinaryInvisibilityStealthSpec
{
	float ra3ReinvisibilityDelay = 0.5f;
	bool friendlyOpacityFull = false;
	bool ra3Camouflage = false;
};

// Stage 2D: Pure-field binary descriptors for complex ClientUpdate, AIUpdate + TurretAIData,
// Structure / Production / Economy, Upgrade family, Death / Heal / Spawn, and Chrono / Toggle / SpecialAbility modules.

struct BinaryAudioLoopClientSpec
{
	struct Entry
	{
		std::string sound; ///< empty when NoSound
		std::vector<std::string> requiredFlags;
		std::vector<std::string> excludedFlags;
	};
	std::vector<Entry> entries;
	std::vector<uint32_t> largeGroupKeys;
	uint16_t largeGroupWeight = 1;
};

struct BinarySoundSelectorClientSpec
{
	struct Override
	{
		std::vector<std::string> requiredFlags;
		std::vector<std::string> excludedFlags;
		std::vector<std::string> reqUpgrades;
		std::vector<std::string> excUpgrades;
		bool hasChance = false;
		float chance = 1.0f;
		bool rerollEveryFrame = false;
		bool hasVoicePriority = false;
		int voicePriorityOverride = 0;
		std::vector<std::pair<std::string, std::string> > sounds;
		std::vector<std::pair<std::string, std::string> > evaEvents; ///< second empty = NoEva
	};
	std::vector<Override> overrides;
};

struct BinaryEvaAnnounceClientSpec
{
	std::string owner;
	std::string ally;
	std::string enemy;
	std::string specialPowerName;
	bool justMonitorPercentReady = false;
	bool checkPlayerPowerVisibility = false;
	uint32_t delayFrames = 0;
	bool onlyIfVisible = false;
	bool countAsFirstSighted = false;
	bool useObjectsPosition = false;
};

struct BinaryAnimationSoundClientSpec
{
	struct Entry
	{
		std::string sound;
		uint32_t anim = 0;
		std::vector<std::string> requiredFlags;
		std::vector<std::string> excludedFlags;
		std::vector<int> frames;
	};
	float maxUpdateRangeCap = 0.0f;
	std::vector<Entry> entries;
};

struct BinaryTurretSpec
{
	bool present = false;
	bool hasTurnRate = false;
	float turnRateDegPerSec = 0.0f;
	bool hasPitchRate = false;
	float pitchRateDegPerSec = 0.0f;
	bool hasNaturalAngle = false;
	float naturalTurretAngleDeg = 0.0f;
	bool hasNaturalPitch = false;
	float naturalTurretPitchDeg = 0.0f;
	bool hasFirePitch = false;
	float firePitchDeg = 0.0f;
	bool hasMinPhysicalPitch = false;
	float minPhysicalPitchDeg = 0.0f;
	bool hasGroundUnitPitch = false;
	float groundUnitPitchDeg = 0.0f;
	std::vector<std::pair<std::string, float> > fireAngleSweeps;
	std::vector<std::pair<std::string, float> > sweepSpeedModifiers;
	std::vector<std::string> controlledWeaponSlots;
	bool hasAllowsPitch = false;
	bool allowsPitch = false;
	bool hasMinIdleScanAngle = false;
	float minIdleScanAngleDeg = 0.0f;
	bool hasMaxIdleScanAngle = false;
	float maxIdleScanAngleDeg = 0.0f;
	bool hasMinIdleScanInterval = false;
	uint32_t minIdleScanIntervalMs = 0;
	bool hasMaxIdleScanInterval = false;
	uint32_t maxIdleScanIntervalMs = 0;
	bool hasRecenterTime = false;
	uint32_t recenterTimeMs = 0;
	bool hasInitiallyDisabled = false;
	bool initiallyDisabled = false;
	bool hasFiresWhileTurning = false;
	bool firesWhileTurning = false;
	float ra3HaltJiggleDeg = 0.0f;
	bool hasRA3PitchHeight = false;
	float ra3PitchHeight = 0.5f;
	bool hasRA3IdleTurnRate = false;
	float ra3IdleTurnRate = 0.5f;
	bool ra3HasMaxDeflection = false;
	float ra3DeflectionCWDeg = 0.0f;
	float ra3DeflectionACWDeg = 0.0f;
	bool hasRA3RecenterOutOfRange = false;
	bool ra3RecenterOutOfRange = true;
	std::vector<std::string> ra3InvalidIdleScanStatus;
	std::vector<std::string> ra3HardpointWeapons;
	std::vector<std::string> ra3TurretWeapons;
	bool hasRA3BlindFireDistance = false;
	float ra3BlindFireDistance = 0.0f;
	uint32_t ra3SlotTurret = 0;
	uint32_t ra3ParentTurret = 0;
	bool ra3PickOutOfArc = false;
	bool ra3DynOutOfRange = false;
	bool hasRA3VisionMult = false;
	float ra3VisionMult = 1.0f;
	bool hasRA3ScanDelay = false;
	float ra3ScanDelay = -1.0f;
	float ra3ReacquireDelay = 60.0f;
	float ra3StartupDelay = 0.0f;
	bool ra3NoDynamic = false;
	bool ra3TakesNotAuto = false;
	bool ra3ActiveInAbility = false;
	bool ra3CheckVisionRange = false;
	std::string ra3CompareList;
	std::vector<std::pair<float, std::string> > ra3VisionRules;
	bool hasRA3ForceRotateHull = false;
	bool ra3ForceRotateHull = true;
};

struct BinaryAIUpdateSpec
{
	enum AIKind
	{
		AI_PLAIN = 0,
		AI_JET = 1,
		AI_SUPPLY_TRUCK = 2,
		AI_RA3_ANIMAL = 3,
		AI_RA3_PLAIN = 4,
		AI_RA3_JET = 5,
		AI_RA3_HORDE = 6,
		AI_RA3_WANDER = 7,
		AI_RA3_DEPLOY_STYLE = 8,
		AI_RA3_SUPPLY_TRUCK = 9,
		AI_RA3_TRANSPORT_HELI = 10
	};
	AIKind aiKind = AI_PLAIN;
	BinaryTurretSpec turrets[9];
	bool hasAutoAcquire = false;
	std::vector<std::string> autoAcquireTokens;
	bool hasMoodAttackCheckRate = false;
	uint32_t moodAttackCheckRateMs = 0;
	bool hasForbidPlayerCommands = false;
	bool forbidPlayerCommands = false;
	bool hasTurretsLinked = false;
	bool turretsLinked = false;
	bool hasRA3MachineMode = false;
	int ra3MachineMode = -1;
	bool hasRA3IdleScanDelay = false;
	float ra3IdleScanDelay = -1.0f;
	bool hasRA3ReacquireDelay = false;
	float ra3ReacquireDelay = 60.0f;
	bool hasRA3StartupDelay = false;
	float ra3StartupDelay = 0.0f;
	float ra3OwnIdleScanDelay = -1.0f;
	float ra3OwnReacquireDelay = -1.0f;
	float ra3OwnStartupDelay = -1.0f;
	bool hasRA3SympathyRange = false;
	float ra3SympathyRange = 0.0f;
	bool hasRA3CanPickDynamicTargets = false;
	bool ra3CanPickDynamicTargets = true;
	bool hasRA3CanPickDynamicTargetTypes = false;
	std::vector<std::string> ra3CanPickDynamicTargetTypes;
	bool ra3CanAutoAcquireNonAutoAcquirable = false;
	bool ra3FirstAIModule = false;
	int ra3MaxCombineChildren = 1;
	bool ra3RotateToTarget = false;
	bool ra3NoChooser = false;
	bool ra3HasWeaponSetActiveSpec = false;
	std::vector<std::string> ra3WeaponSetActiveTokens;
	bool hasRA3DefaultLocomotorSet = false;
	int ra3DefaultLocomotorSet = 0;
	bool hasRA3CanChaseAttack = false;
	bool ra3CanChaseAttack = true;
	bool ra3CheckVisionRange = false;
	bool ra3CanOnlyAttackTargetsInFront = false;
	bool hasRA3ComboLocoAttackDistance = false;
	float ra3ComboLocoAttackDistance = 80.0f;
	bool hasRA3StopChaseDistance = false;
	float ra3StopChaseDistance = 500.0f;
	std::string ra3CompareList;
	std::vector<std::pair<float, std::string> > ra3VisionRules;

	// JetAIUpdate fields
	bool hasOutOfAmmoDamage = false;
	float outOfAmmoDamagePct = 0.0f; ///< percentage value before /100 (matches parsePercentToReal)
	bool hasNeedsRunway = false;
	bool needsRunway = false;
	bool hasKeepsParkingSpace = false;
	bool keepsParkingSpaceWhenAirborne = false;
	bool hasRA3ParkingOffset = false;
	float ra3ParkingOffset = 0.0f;
	bool ra3ReturnToBaseWhenVictimDead = false;
	bool ra3TransportHelicopter = false;
	bool ra3CirclesForAttack = false;

	// SupplyTruckAIUpdate fields
	bool hasMaxBoxes = false;
	int maxBoxes = 0;
	bool hasCenterDelay = false;
	uint32_t centerDelayMs = 0;
	bool hasWarehouseDelay = false;
	uint32_t warehouseDelayMs = 0;
	bool hasWarehouseScanDistance = false;
	float warehouseScanDistance = 100.0f;
	bool ra3StartsGathering = false;
	std::vector<std::string> ra3ForbiddenStatus;
	bool hasCC3HarvestTime = false;
	uint32_t cc3HarvestTimeMs = 0;
	bool hasCC3HarvestNearRange = false;
	float cc3HarvestNearRange = 0.0f;
	bool hasRA3DeliveryCapacity = false;
	int ra3DeliveryCapacity = 0;

	// RA3AnimalAIUpdate fields
	bool hasFleeRadius = false;
	int fleeRadius = 20;
	bool hasFleeDistance = false;
	int fleeDistance = 100;
	bool hasWanderPercentage = false;
	int wanderPercentage = 35;
	bool hasMinDistance = false;
	int minDistance = 15;
	bool hasMaxDistance = false;
	int maxDistance = 50;
	bool hasAnimalRadius = false;
	int animalRadius = 25;
	bool hasFleeTimer = false;
	uint32_t fleeTimerMs = 0;
	bool hasWanderTimer = false;
	uint32_t wanderTimerMs = 0;
	bool hasAfraidOfCastles = false;
	bool afraidOfCastles = true;
	bool hasInitialFleeBlindlyRadius = false;
	float initialFleeBlindlyRadius = 50.0f;

	// RA3WanderAIUpdate fields
	std::vector<std::string> wanderEntryConditions;
	int wanderDistance = 0;
	bool wanderAttackAll = false;
	bool wanderSelectable = false;

	// RA3DeployStyleAIUpdate fields
	float deployUnpackTimeSec = 0.0f;
	float deployPackTimeSec = 0.0f;
	bool deployCannotUndeploy = false;

	// RA3SupplyTruckAIUpdate fields
	float supplyCenterActionDelaySec = 0.0f;
	float harvestActivationRange = 0.0f;
	float harvestPreparationTimeSec = 0.0f;
	float harvestActionTimeSec = 0.0f;
	bool harvestsFromRearEnd = false;
	bool hasCanPathThroughUnits = false;
	bool canPathThroughUnitsWhileHarvesting = true;

	// RA3TransportHelicopterAIUpdate fields
	bool flyOffMapOnUnload = false;
	int flyOffMap = 1;
	float transportHeliDelaySec = 0.0f;

	// KWMetaGameAIUpdate fields (0xF715F3A3)
	float kwEngageRadius = 0.0f;
};

struct BinaryConstructionQueueSpec
{
	std::vector<std::string> queues;
};

struct BinaryBuildabilitySpec
{
	struct AreaSpec
	{
		float radiusX = 0.0f;
		float radiusY = 0.0f;
		float heightVariation = 50.0f;
		std::vector<std::string> types;
		std::vector<std::string> objects;
		std::vector<std::string> statusToReject;
		std::vector<std::string> modelConditionsToReject;
		bool only = false;
	};
	struct ShapeSpec
	{
		int shape = 0; ///< 0 none, 1 sphere, 2 cylinder, 3 box
		float major = 0.0f, minor = 0.0f, height = 0.0f;
		float x = 0.0f, y = 0.0f, z = 0.0f;
	};
	std::string placementType;
	std::string queueType;
	bool hasBuildOn = false;
	uint32_t buildOnMask = 1u; ///< 1 LAND, 2 WATER, 4 DEEP_WATER
	bool buildInProximityToSamePlayerStructure = true; ///< CC3 1.9 ThingTemplateShared +593 (0x66DF4D)
	std::vector<std::string> buildOnRequiredObjectKindOf; ///< CC3 1.9 ThingTemplate +328 (0x574068)
	std::vector<AreaSpec> areas;
	ShapeSpec placementShape;
};

struct BinaryStructureUnpackSpec
{
	uint32_t unpackTimeMs = 0;
	bool hasUnpackTimeR4 = false;
	uint32_t unpackTimeR4Ms = 0;
	bool hasOffsetHeightAboveWater = false;
	float offsetHeightAboveWater = 0.0f;
	std::string unpackCompleteSound;
};

struct BinaryStructureSellSpec
{
	uint32_t sellTimeMs = 0;
	bool hasSellTimeR4 = false;
	uint32_t sellTimeR4Ms = 0;
	std::string activeCondition;
};

struct BinaryProductionUpdateSpec
{
	int maxQueueEntries = 9;
	std::string queueType;
	bool constructionYard = false;
	bool hasNumDoorAnimations = false;
	int numDoorAnimations = 0;
	uint32_t doorOpeningTimeMs = 0;
	uint32_t doorWaitOpenTimeMs = 0;
	uint32_t doorCloseTimeMs = 0;
	bool hasDoorTimesR4 = false;
	uint32_t doorOpeningTimeR4Ms = 0;
	uint32_t doorWaitOpenTimeR4Ms = 0;
	uint32_t doorCloseTimeR4Ms = 0;
	uint32_t doorOpeningTimeMetaUnitMs = 0;
	uint32_t doorOpeningTimeMetaUnitR4Ms = 0;
	bool ra3GiveNoXP = false;
	std::vector<std::pair<std::string, std::string> > ra3GiveUpgrades;
	bool hasRA3NewObjectFadeInTime = false;
	uint32_t ra3NewObjectFadeInTimeMs = 0;
};

struct BinaryQueueExitSpec
{
	float createX = 0.0f, createY = 0.0f, createZ = 0.0f;
	float rallyX = 0.0f, rallyY = 0.0f, rallyZ = 0.0f;
	bool hasExitDelay = false;
	uint32_t exitDelayMs = 0;
	bool hasExitDelayR4 = false;
	uint32_t exitDelayR4Ms = 0;
	bool allowAirborneCreation = false;
	uint32_t initialBurst = 0;
	float placementViewAngleDeg = 0.0f;
};

struct BinaryParkingPlaceSpec
{
	int numRows = 0;
	int numCols = 0;
	float approachHeight = 0.0f;
	bool hasRunways = false;
	bool parkInHangars = false;
	bool ra3Bones = false;
	std::string ra3HelipadBone;
	int ra3LimitedSpots = 0;
	bool hasRA3QueueDistance = false;
	float ra3QueueDistance = 100.0f;
	bool hasRA3ProducedAboveHeight = false;
	float ra3ProducedAboveHeight = 300.0f;
	bool hasRA3DoorsUnpackOpen = false;
	bool ra3DoorsUnpackOpen = true;
	bool hasRA3DoorOpenTime = false;
	uint32_t ra3DoorOpenTimeMs = 0;
	bool hasRA3DoorCloseTime = false;
	uint32_t ra3DoorCloseTimeMs = 0;
	std::string ra3CanParkFilter;
};

struct BinaryDockUpdateSpec
{
	struct HintObjectSpec
	{
		std::string displayObject;
		float opacity = 1.0f;
		bool shaders = false;
		std::string playerTemplate;
		std::string filter;
	};
	int ra3Kind = 0; ///< 0 = ZH/CC3 DockUpdate, 1 = RA3QueueDockBehavior, 2 = RA3OreNodeBehavior, 3 = RA3AssistedPlacementBehavior, 4 = RA3AssistedPlacementInfoBehavior
	bool isWarehouse = false; ///< false = SupplyCenterDockUpdate, true = SupplyWarehouseDockUpdate
	bool hasNumberApproachPositions = false;
	int numberApproachPositions = 0;
	bool hasAllowsPassthrough = false;
	bool allowsPassthrough = true;
	std::string approachBonePrefix;
	std::string ra3TurnTableBone;
	bool ra3QueueDock = false;
	std::string ra3DockStartBone;
	std::string ra3DockActionBone;
	std::string ra3DockEndBone;
	std::string ra3DockingCondition;
	bool ra3PlacementInfo = false;
	bool hasRA3PlacementOffset = false;
	float ra3OffsetX = 0.0f, ra3OffsetY = 0.0f, ra3OffsetZ = 0.0f;
	bool ra3AssistedPlacement = false;
	bool hasRA3PlacementAllowShrouded = false;
	bool ra3PlacementAllowShrouded = true;
	bool hasRA3Restriction = false;
	float ra3RestrictionRadius = 0.0f;
	std::string ra3RestrictionFilter;
	std::vector<HintObjectSpec> ra3PlacementHints;
	uint32_t ra3PlacementHintFlags = 0;
	bool hasRA3SnappingDistance = false;
	float ra3SnappingDistance = 0.0f;
	std::string ra3PlacementRequirement;

	// SupplyCenterDockUpdate & CC3SupplyCenterDockUpdate
	bool hasGrantTemporaryStealth = false;
	uint32_t grantTemporaryStealthMs = 0;
	bool hasCC3MinDockTime = false;
	uint32_t cc3MinDockTimeMs = 0;
	bool hasCC3DockMinTimeSec = false;
	float cc3DockMinTimeSec = 0.0f;
	bool hasCC3ObjectsInLineWeight = false;
	float cc3ObjectsInLineWeightSec = 13.0f;
	bool hasCC3ValueMultiplier = false;
	float cc3ValueMultiplier = 1.0f;
	bool cc3DistributedDeposit = false;

	// SupplyWarehouseDockUpdate
	bool hasStartingBoxes = false;
	int startingBoxes = 1;
	bool deleteWhenEmpty = false;
	int ra3DeliveryAmount = 0;
	int ra3DeliveryAmountWhenEmpty = 0;
	bool hasRA3CashMultiplier = false;
	float ra3CashMultiplierPct = 100.0f;
	bool hasRA3ActionTime = false;
	uint32_t ra3ActionTimeMs = 0;
	bool hasRA3DeliveryTime = false;
	uint32_t ra3DeliveryTimeMs = 0;
	bool hasRA3MoveToExtractTime = false;
	uint32_t ra3MoveToExtractTimeMs = 0;
	bool hasRA3ExtractTime = false;
	uint32_t ra3ExtractTimeMs = 0;
	bool hasRA3MoveToDeliverTime = false;
	uint32_t ra3MoveToDeliverTimeMs = 0;
	std::string ra3DeliveryCondition;
	std::string ra3ReturnCondition;
	std::string ra3ExtractCondition;
	std::string ra3MoveBackCondition;
	int ra3MaxGatheredValue = 0;
	bool hasRA3LowNotificationPercent = false;
	float ra3LowNotificationPct = 0.0f;
	std::string ra3LowNotificationEva;
	std::string ra3DepletedNotificationEva;
	std::string ra3DepletedAudio;
	std::vector<std::string> oreMinerForbiddenStatus;
};

struct BinaryAutoDepositSpec
{
	uint32_t depositTimingMs = 0;
	int depositAmount = 0;
	int initialCaptureBonus = 0;
	bool actualMoney = true;
	bool hasRA3DepositTimingR4 = false;
	uint32_t ra3DepositTimingR4Ms = 0;
	bool ra3GiveNoXP = false;
	bool ra3OnlyWhenGarrisoned = false;
	bool ra3ActiveWhenRepairing = false;
	std::string cc3Upgrade;
	float cc3UpgradeBonusScalar = 1.0f;
	std::string cc3ObjectFilter;
};

struct BinaryAttrModPoolSpec
{
	std::vector<std::pair<int, std::string> > levelModifiers;
	std::vector<std::pair<int, std::string> > levelUpgrades;
};

struct BinaryWeaponStatusesSpec
{
	std::vector<std::string> statuses;
	std::vector<std::string> initial;
	std::vector<std::string> rules4Statuses;
	int ra3ChargeFrames = 0;
	int ra3OverChargeFrames = 0;
	float ra3OverChargePercent = 0.0f;
	std::vector<std::string> ra3ChargeRequired;
	std::vector<std::string> ra3ChargeForbidden;
	float ra3NotifyRadius = 0.0f;
	int ra3NotifyMax = 100;
	int ra3NotifySlotType = 0;
	bool ra3NotifyMobile = false;
	bool ra3NotifyIgnoreDisabled = false;
	std::vector<std::string> ra3NotifyFriends;
	std::string ra3NotifyFilter;
	std::string ra3NotifyAssistModuleId;
	bool ra3Assist = false;
	std::vector<std::string> ra3AssistStatus;
	int ra3AssistSlotType = -1;
	bool ra3InvalidTargetsDeath = false;
	std::vector<std::string> ra3InvalidStatus;
	bool ra3Monitor = false;
	std::vector<std::string> ra3MonitorOptionNames;
	std::vector<std::string> ra3MonitorRequired;
	bool ra3HitReact = false;
	int ra3HitLightFrames = 0;
	int ra3HitMediumFrames = 0;
	int ra3HitHeavyFrames = 0;
	float ra3HitLight = 0.0f;
	float ra3HitMedium = 0.0f;
	float ra3HitHeavy = 0.0f;
	bool hasRA3HitDeaths = false;
	std::string ra3HitDeathTypesSpec;
	std::vector<std::string> ra3HitRequired;
	std::vector<std::string> ra3HitForbidden;
	bool ra3HitRotate = false;
	bool ra3HitIgnoreIdle = false;
	bool ra3HitGoIdle = false;
	bool ra3Aim = false;
	float ra3AimLow = -0.4f;
	float ra3AimHigh = 0.4f;
	float ra3AimNear = 0.0f;
	float ra3AimFar = 0.0f;
	std::vector<std::string> ra3Emotions;
};

struct BinaryStancesSpec
{
	std::vector<std::string> stances;
};

struct BinaryUpgradeModuleSpec
{
	enum SubKind
	{
		UPG_POWER_PLANT,
		UPG_SUB_OBJECTS,
		UPG_MODEL_CONDITION,
		UPG_COMMAND_SET,
		UPG_OBJECT_CREATION,
		UPG_UNPAUSE_SPECIAL_POWER,
		UPG_ARMOR,
		UPG_RA3_STATUS_BITS,
		UPG_RA3_LEVEL_UP,
		UPG_RA3_ATTRIBUTE_MODIFIER,
		UPG_RA3_TECH,
		UPG_RA3_TECH_RECEIVER,
		UPG_RA3_AUDIO_LOOP,
		UPG_RA3_SUB_OBJECTS,
		UPG_RA3_MODEL_CONDITION,
		UPG_CC3_BANNER_CARRIER,
		UPG_RA3_LOCOMOTOR_SET,
		UPG_RA3_STEALTH,
		UPG_RA3_REPLACE_SELF,
		UPG_RA3_REMOVE_UPGRADE
	};
	SubKind subKind = UPG_POWER_PLANT;
	BinaryUpgradeMuxSpec mux;
	// SubObjectsUpgrade / RA3SubObjectsUpgrade
	struct SubObjNuggetSpec
	{
		std::string upgradeName;
		bool hideOnRemove = false;
		bool unhideOnRemove = false;
		std::vector<std::string> showNames;
		std::vector<std::string> hideNames;
		std::string customAnim;
		uint32_t customAnimFrames = 0;
	};
	std::vector<SubObjNuggetSpec> ra3SubObjNuggets;
	std::vector<std::string> showSubObjects;
	std::vector<std::string> hideSubObjects;
	bool ra3HideOnRemove = false;
	bool ra3UnhideOnRemove = false;
	// ModelConditionUpgrade / RA3ModelConditionUpgrade
	std::string conditionFlag;
	std::vector<std::string> addConditionFlags;
	std::vector<std::string> removeConditionFlags;
	// CommandSetUpgrade
	std::string newCommandSet;
	// ObjectCreationUpgrade
	std::string upgradeObjectOCL;
	// UnpauseSpecialPowerUpgrade
	std::string specialPowerName;
	bool obeyRecharge = false;	// (UPG_UNPAUSE_SPECIAL_POWER: ObeyRechageOnTrigger)
	// ArmorUpgrade
	std::string armorSetFlag;
	bool killArmorUpgrade = false;
	bool ignoreArmorUpgrade = false;
	// RA3StatusBitsUpgrade
	std::vector<std::string> statusToSet;
	std::vector<std::string> statusToClear;
	bool applyToContained = false;
	// RA3LevelUpUpgrade
	int levelsToGain = 1;
	int levelCap = 4;
	// RA3AttributeModifierUpgrade
	std::string attributeModifier;
	// RA3TechUpgrade & RA3TechUpgradeReceiver
	std::string receiverUpgrade;
	float radius = 0.0f;
	bool rectangular = false;
	std::vector<std::string> objectsOrSources;
	std::string fxLineBoneName;
	std::string radarDrawModule;
	bool hasRadarRotateSpeed = false;
	float radarRotateSpeed = 0.1f;
	bool hasRadarRotateOffset = false;
	float radarRotateOffset = 0.0f;
	// RA3AudioLoopUpgrade
	std::string soundToPlay;
	uint32_t killAfterMS = 0;
	bool killOnDeath = true;
	// RA3LocomotorSetUpgrade
	bool killLocomotorUpgrade = false;
	// RA3ReplaceSelfUpgrade
	std::vector<std::string> replaceTemplates;
	float replaceUnpackTimeSec = 0.0f;
	bool replaceIgnoreTerrain = false;
	bool replaceCopyUpgrades = false;
	bool replaceBusyDuringUnpack = false;
	bool replaceCheckRoom = false;
	// RA3RemoveUpgradeUpgrade
	std::vector<std::string> upgradesToRemove;
	bool removeFromAllPlayerObjects = false;
};

struct BinaryCreateObjectDieSpec
{
	std::string creationListName;
	bool transferPreviousHealth = false;
	bool transferSelection = false;
	BinaryDieMuxSpec dieMux;
};

struct BinaryAutoHealSpec
{
	BinaryUpgradeMuxSpec mux;
	bool startsActive = false;
	bool singleBurst = false;
	int healingAmount = 0;
	bool hasHealingDelay = false;
	uint32_t healingDelayMs = 0;
	bool hasStartHealingDelay = false;
	uint32_t startHealingDelayMs = 0;
	float radius = 0.0f;
	bool affectsWholePlayer = false;
	bool skipSelfForHealing = false;
	bool healOnlyIfNotUnderAttack = false;
	bool healOnlyIfNotInCombat = false;
	std::vector<std::string> ra3RequiredStatus;
	std::string ra3ModuleId;	///< its id in the data, 8 hex digits
	bool hasHealingDelayR4 = false;
	uint32_t healingDelayR4Ms = 0;
	bool hasStartHealingDelayR4 = false;
	uint32_t startHealingDelayR4Ms = 0;
	std::vector<std::string> kindOf;
	std::vector<std::string> forbiddenKindOf;
};

struct BinarySpawnBehaviorSpec
{
	int spawnNumber = 0;
	uint32_t spawnReplaceDelayMs = 0;
	int initialBurst = 0;
	bool oneShot = false;
	bool canReclaimOrphans = false;
	bool aggregateHealth = false;
	bool exitByBudding = false;
	bool spawnedRequireSpawner = false;
	bool ra3SpawnInsideBuilding = false;
	bool ra3SpawnOnUnpack = false;
	bool ra3KillOnDisabled = false;
	bool ra3KillOnCaptured = false;
	bool ra3KillWhenInvalid = false;
	std::vector<std::string> ra3RequiredStatus;
	std::vector<std::string> ra3ForbiddenStatus;
	bool ra3SetPurchasePrice = false;
	bool hasRA3FadeInTime = false;
	uint32_t ra3FadeInTimeMs = 0;
	bool slavesHaveFreeWill = false;
	bool combineOnCreate = false;
	bool passExperienceToSpawned = false;
	std::vector<std::string> spawnTemplateNames;
	bool hasDieMux = false;
	BinaryDieMuxSpec dieMux;

	// RA3HelicopterSlowDeathBehaviorModuleData
	bool hasHeliOrbitTurnRate = false;
	float heliOrbitTurnRateDegPerSec = 140.0f;
	bool hasHeliOrbitFwdSpeed = false;
	float heliOrbitFwdSpeed = 0.0f;
	bool hasHeliOrbitFwdDamping = false;
	float heliOrbitFwdDamping = 1.0f;
	bool hasHeliMinSelfSpin = false;
	float heliMinSelfSpinDegPerSec = 100.0f;
	bool hasHeliMaxSelfSpin = false;
	float heliMaxSelfSpinDegPerSec = 300.0f;
	bool hasHeliSelfSpinUpdateDelay = false;
	uint32_t heliSelfSpinUpdateDelayMs = 0;
	bool hasHeliSelfSpinUpdateAmount = false;
	float heliSelfSpinUpdateAmountDegPerSec = 0.0f;
	bool hasHeliFallHowFast = false;
	float heliFallHowFastPct = 50.0f;
	bool hasHeliMaxBraking = false;
	float heliMaxBraking = 99999.0f;
	std::string heliSoundDeathLoop;
	bool hasHeliMinBladeFlyOffDelay = false;
	uint32_t heliMinBladeFlyOffDelayMs = 0;
	bool hasHeliMaxBladeFlyOffDelay = false;
	uint32_t heliMaxBladeFlyOffDelayMs = 0;
	std::string heliBladeObjectName;
	std::string heliBladeBoneName;
	std::string heliFXBlade;
	std::string heliOCLBlade;
	std::string heliFXHitGround;
	std::string heliOCLHitGround;
	std::string heliFXFinalBlowUp;
	std::string heliOCLFinalBlowUp;
	bool hasHeliDelayFromGround = false;
	uint32_t heliDelayFromGroundMs = 0;
	std::string heliFinalRubbleObject;
	std::string heliOCLEjectPilot;
	std::string heliAttachParticle;
	std::string heliAttachParticleBone;
	bool heliHasAttachParticleLoc = false;
	float heliAttachLocX = 0.0f, heliAttachLocY = 0.0f, heliAttachLocZ = 0.0f;
};

struct BinarySpecialPowerBaseSpec
{
	std::string specialPowerTemplate;
	bool updateModuleStartsAttack = false;
	bool startsPaused = false;
	bool startsReady = false;
	std::string initiateSound;
	bool scriptedSpecialPowerOnly = false;
	std::string selfAttributeModifier;
	bool ra3ReturnToProducer = false;
	bool ra3RecallUnits = false;
	std::string ra3AreaModifier;
	float ra3AreaModifierRange = 0.0f;
	std::vector<std::string> ra3AreaModifierAffects;
	bool hasRA3DisabledTypesToIgnore = false;
	std::vector<std::string> ra3DisabledTypesToIgnore;
	std::string ra3LeechTrigger;
	std::string ra3LeechFrom;
	std::string ra3AreaModifierFilter;
	bool ra3IgnoreTemporarilyBusy = false;
	bool ra3IdleWhenStartingPower = false;
	int ra3MaxAircraftToRecall = 0;
	bool ra3PlayReturnVoice = false;
	int ra3ObjectFilterDistType = 0;
	std::string ra3CanAffectFilter;
	std::string ra3SetModelCondition;
	uint32_t ra3SetModelConditionTimeMs = 0;
};

struct BinaryChronoPowerSpec
{
	enum ChronoKind
	{
		CHR_CC3_LEGACY = 0,
		CHR_RA3_STORE = 1,
		CHR_RA3_TELEPORT = 2,
		CHR_RA3_TELEPORT_UPDATE = 3
	};
	ChronoKind chronoKind = CHR_CC3_LEGACY;
	BinarySpecialPowerBaseSpec base;
	int mode = 0; ///< 0 STORE, 1 TELEPORT
	int linkID = 0;
	float radius = 0.0f;
	std::string filter;
	bool hasRiftDelay = false;
	uint32_t riftDelayMs = 0;
	bool hasRiftDuration = false;
	uint32_t riftDurationMs = 0;
	bool hasSwapDelay = false;
	uint32_t swapDelayMs = 0;
	std::string oclName;
	std::string telefrag;
	std::string instaKillFilter;
	std::string collidesWithFilter;
	bool hasRA3InitialDelay = false;
	float ra3InitialDelay = -1.0f;
	float ra3DelayTime = 0.0f;
	float ra3FadeInTime = 0.0f;
	float ra3FadeScale = 0.0f;
	bool ra3GetObjectsAtStore = false;
	std::string ra3TeleportOCL;
	std::string ra3TargetMarker;
	bool ra3RiftTeleport = false;
	std::string ra3RiftShader;
	std::string ra3InitiateFX;
	std::string ra3TriggerFX;
	std::string ra3TargetFX;
};

struct BinaryToggleAbilitySpec
{
	std::string specialPowerTemplate;
	std::vector<std::string> stateLines; ///< raw State = ... token sequences
	std::string triggerModifier;
	bool hasUnpackTime = false;
	uint32_t unpackTimeMs = 0;
	bool hasPackTime = false;
	uint32_t packTimeMs = 0;
	bool reconstitute = false;
	bool handOver = false;
	bool forceIdleAfterToggle = false;
	bool hasRA3ReloadAll = false;
	bool ra3ReloadAll = true;
	bool hasRA3TriggerModFrames = false;
	int ra3TriggerModFrames = -1;
	std::vector<std::string> ra3ReloadEntries;
	std::vector<uint32_t> abilityOptionBits;
};

struct BinarySpecialAbilityUpdateSpec
{
	std::string specialPowerTemplate;
	std::string weaponName;
	bool hasStartAbilityRange = false;
	float startAbilityRange = 10000000.0f;
	bool hasUnpackTime = false;
	uint32_t unpackTimeMs = 0;
	bool hasPackTime = false;
	uint32_t packTimeMs = 0;
	bool hasBusyTime = false;
	uint32_t busyTimeMs = 0;
	std::vector<std::string> unpackConditions;
	std::vector<std::string> activeConditions;
	std::vector<std::string> unpackingConditions;
	std::vector<std::string> packingConditions;
	std::vector<std::string> specialWeaponConditions;
	bool faceTarget = true;
	int weaponSlotId = -1;
	int weaponSlotOrdering = 0;
	std::string triggerSound;
	std::vector<std::string> triggerStatus;
	std::vector<std::string> exitClearStatus;
	float dominateRadius = 0.0f;
	std::string dominateFilter;
	std::string dominatedFX;
	std::string dominateTriggerFX;
	std::string dominateFiringFX;
	bool hasDominatePermanentlyConvert = false;
	bool dominatePermanentlyConvert = false;
	std::vector<std::string> replaceWith;
	std::string projectileReplaceOCL;
	bool hasReplaceUnpackTime = false;
	uint32_t replaceUnpackTimeMs = 0;
	bool hasRA3ReplaceUnpackFrames = false;
	int ra3ReplaceUnpackFrames = 0;
	std::vector<std::string> replaceOptions;
	std::vector<std::string> assemble;
	bool hasAssemblyTime = false;
	uint32_t assemblyTimeMs = 0;
	std::string assemblyCondition;
	bool busyDuringAssembly = false;
	std::string chainedPower;
	std::string switchLocomotors;
	float landingRange = 0.0f;
	bool teleport = false;
	float teleportMaxDistance = 0.0f;
	float teleportHeight = 0.0f;
	std::string sourceWeapon;
	std::string destinationWeapon;
	bool reconstitute = false;
	bool mustFinish = false;
	bool busyDuringUnpack = false;
	bool busyDuringPack = false;
	bool hasBusyTimeR4 = false;
	uint32_t busyTimeR4Ms = 0;
	bool hasFreezeTime = false;
	uint32_t freezeTimeMs = 0;
	std::vector<std::string> triggerStatusR4;
	std::vector<std::string> exitClearStatusR4;
	std::vector<uint32_t> abilityOptionBits;
	bool hasParalyzeAbortTime = false;
	uint32_t paralyzeAbortTimeMs = 0;
	bool hasClearTriggerDistance = false;
	float clearTriggerDistance = 120.0f;
	bool hasBeamDuration = false;
	uint32_t beamDurationMs = 0;
	float beamSweepDistance = 0.0f;
	bool hasBeamDamageInterval = false;
	uint32_t beamDamageIntervalMs = 0;
	uint32_t beamOptions = 0;
	float cc3Radius = 0.0f;	// (CC3StoreObjectsSpecialPower, RA3TeleportToCasterSpecialPower)
	float teleportMinRadius = 0.0f;
	float teleportMaxRadius = 0.0f;
	std::string teleportTriggerFX;
	std::string teleportTargetFX;
	bool teleportKillInBadSpot = false;
	std::vector<int> beamLaserIds;
	bool beamDissipateOnDead = false;
	bool hasMinimumUnpackTime = false;
	uint32_t minimumUnpackTimeMs = 0;
	bool hasPreparationTime = false;
	uint32_t preparationTimeMs = 0;
	bool hasPersistentPrepTime = false;
	uint32_t persistentPrepTimeMs = 0;
	bool hasPersistentCount = false;
	int persistentCount = -1;
	bool startRechargeOnExit = false;
	std::string packSound;
	std::string unpackSound;
	uint32_t requireAndSpendTiberium = 0;
	// CC3TiberiumThiefSpecialAbilityUpdate
	int thiefStolenPerUpdate = 1;
	float thiefDelaySec = 0.0f;
	int thiefCapacity = 1;
	std::vector<std::string> thiefStatusWhenNotEmpty;
	std::vector<std::string> thiefModelCondWhenNotEmpty;
	// RA3SwitchLocomotorsSpecialAbilityUpdate
	bool useUpgradedLocomotor = false;
	bool triggersFlight = false;
	bool triggersLanding = false;
	// RA3GiveOrRestoreUpgradeSpecialPower
	std::string upgradeToGive;
	// RA3CloneStoredObjectsSpecialPower
	float cloneMinRadius = 0.0f;
	float cloneMaxRadius = 0.0f;
	float cloneLifetimeSec = 0.0f;
	std::string cloneModifier;
	std::string cloneTriggerFX;
	std::string cloneTargetFX;
	// RA3RadarScanMapSpecialAbilityUpdate
	struct ScanFilterSpec
	{
		bool notOwn = true;
		std::vector<int> kinds;
		std::vector<std::string> statuses;
		std::vector<std::string> conditions;
	};
	std::vector<ScanFilterSpec> scanFilters;
	// ActivateModuleSpecialPower & ra3AbilityMoreLines / ra3AbilityStageLines fields
	std::vector<std::pair<std::string, int> > activatePowers; ///< (specialPowerName, triggerType 0/1/2)
	bool hasPreTriggerUnstealthTime = false;
	uint32_t preTriggerUnstealthTimeMs = 0;
	float packUnpackVariationFactor = 0.0f;
	int unpackingVariation = 0;
	bool hasParalyzeDoneTime = false;
	uint32_t paralyzeDoneTimeMs = 0;
	int awardXPForTriggering = 0;
	std::string triggerAttributeModifier;
	bool hasAttributeModifierDuration = false;
	uint32_t attributeModifierDurationMs = 0;
	float fleeRangeAfterCompletion = 0.0f;

	// KWMetaSpecialAbilityUpdate fields (0x0ED97172)
	std::vector<std::string> kwTargetKindOf;
	std::vector<int> kwMetaGameOpToUse;
	std::vector<std::string> kwUpgradeToWatchFor;
	std::vector<float> kwRadiusOfDropZone;
	std::vector<std::string> kwObjectFilters;
	bool kwTargetSelf = false;
	bool kwSpecialMove = false;
};

struct BinarySpecialPowerModuleSpec
{
	bool isOCLPower = false; ///< false = SpecialAbility / RA3SpecialPowerModule family, true = OCLSpecialPower / RA3OCLSpecialPower
	BinarySpecialPowerBaseSpec base;
	// RA3ActivateModuleSpecialPower fields
	std::vector<std::pair<std::string, bool> > activateModules; ///< (moduleIdHex, deactivate)
	// OCLSpecialPower / RA3OCLSpecialPower fields
	std::vector<std::pair<std::string, std::string> > upgradeOCLs; ///< (scienceName, oclName)
	std::string defaultOCL;
	std::string createLocation;
	std::string referenceObject;
	bool adjustPositionToPassable = false;
	std::string ra3DestinationOCL;
	bool hasRA3CreateLocationOffset = false;
	float ra3CreateLocationOffset = 0.0f;
	std::string ra3NearestSecondary;
	bool hasPlace = false;
	int place = -1;
	// RA3GrantUpgradeAreaSpecialPower & RA3PlayerUpgradeSpecialPower
	float grantRadius = 0.0f;
	std::string grantAcceptFilter;
	std::vector<std::string> grantUpgrades;
	// RA3RadarJamSpecialPower & RA3RadarHackSpecialPower
	bool hasRadarDuration = false;
	uint32_t radarDurationMs = 0;
	float jamRadius = 0.0f;
	// RA3GiveProductionBonusSpecialPower
	float buildCostBonus = 0.0f;
	float buildCostBonusAllies = 0.0f;
	float buildTimeBonus = 0.0f;
	float buildTimeBonusAllies = 0.0f;
	float harvesterBonus = 0.0f;
	float harvesterBonusAllies = 0.0f;
};

// Stage 2E: Pure-field binary descriptors for all remaining long-tail Behavior families
// (Contain, SlowDeath/Struct/Stealth/Bridge, Part5/Crate, RA3 Power/Drone/Intel, RA3 Combat/Ability, CC3).

struct BinaryContainFamilySpec
{
	enum SubKind
	{
		CNT_OPEN,
		CNT_TRANSPORT,
		CNT_GARRISON,
		CNT_CC3_GARRISON,
		CNT_CC3_TUNNEL,
		CNT_RA3_HEAL_CONTAIN,
		CNT_RA3_TUNNEL_TELEPORT,
		CNT_RA3_ENGINEER,
		CNT_RA3_INFILTRATOR,
		CNT_RA3_SLAUGHTER,
		CNT_RA3_HORDE,
		CNT_CC3_HORDE
	};
	SubKind subKind = CNT_TRANSPORT;

	// OpenContainModuleData base
	bool hasContainMax = false;
	int containMax = 0;
	std::string enterSound;
	std::string exitSound;
	bool hasDamagePercentToUnits = false;
	float damagePercentToUnitsPct = 0.0f;
	bool killPassengersOnDeath = false;
	bool hasBurnedDeathToUnits = false;
	bool burnedDeathToUnits = true;
	bool hasAllowInsideKindOf = false;
	std::vector<std::string> allowInsideKindOf;
	bool hasForbidInsideKindOf = false;
	std::vector<std::string> forbidInsideKindOf;
	bool hasPassengersAllowedToFire = false;
	bool passengersAllowedToFire = false;
	bool hasPassengersInTurret = false;
	bool passengersInTurret = false;
	bool hasNumberOfExitPaths = false;
	int numberOfExitPaths = 1;
	bool hasDoorOpenTime = false;
	uint32_t doorOpenTimeMs = 0;
	bool hasWeaponBonusPassed = false;
	bool weaponBonusPassedToPassengers = false;
	bool hasAllowAlliesInside = false;
	bool allowAlliesInside = true;
	bool hasAllowEnemiesInside = false;
	bool allowEnemiesInside = true;
	bool hasAllowNeutralInside = false;
	bool allowNeutralInside = true;
	bool hasAllowOwnPlayerInside = false;
	bool allowOwnPlayerInside = false;
	std::string passengerFilter;
	std::string firePointBone;
	std::vector<std::pair<std::string, std::string> > passengerUpgrades; ///< (upgrade, filter)
	std::vector<std::string> ra3StatusWhileContaining;
	std::vector<std::string> ra3StatusOfContained;	///< (NONE: the data gives none; empty: it says nothing)
	bool hasRA3PassDisabilityToRiders = false;
	bool ra3PassDisabilityToRiders = false;
	bool hasRA3IgnoreDisabledBits = false;
	std::vector<std::string> ra3IgnoreDisabledBits;
	bool hasRA3ShowPips = false;
	bool ra3ShowPips = true;
	struct Ra3Seats { std::string bone; int most = 0; std::string filter; };
	std::vector<Ra3Seats> ra3PassengerData;
	bool ra3ExtendedExitChecks = false;
	std::string ra3SlingBone;
	int ra3SlingMax = 0;
	std::string ra3SlingFilter;
	bool hasDieMux = false;
	BinaryDieMuxSpec dieMux;

	// RA3HelicopterSlowDeathBehaviorModuleData
	bool hasHeliOrbitTurnRate = false;
	float heliOrbitTurnRateDegPerSec = 140.0f;
	bool hasHeliOrbitFwdSpeed = false;
	float heliOrbitFwdSpeed = 0.0f;
	bool hasHeliOrbitFwdDamping = false;
	float heliOrbitFwdDamping = 1.0f;
	bool hasHeliMinSelfSpin = false;
	float heliMinSelfSpinDegPerSec = 100.0f;
	bool hasHeliMaxSelfSpin = false;
	float heliMaxSelfSpinDegPerSec = 300.0f;
	bool hasHeliSelfSpinUpdateDelay = false;
	uint32_t heliSelfSpinUpdateDelayMs = 0;
	bool hasHeliSelfSpinUpdateAmount = false;
	float heliSelfSpinUpdateAmountDegPerSec = 0.0f;
	bool hasHeliFallHowFast = false;
	float heliFallHowFastPct = 50.0f;
	bool hasHeliMaxBraking = false;
	float heliMaxBraking = 99999.0f;
	std::string heliSoundDeathLoop;
	bool hasHeliMinBladeFlyOffDelay = false;
	uint32_t heliMinBladeFlyOffDelayMs = 0;
	bool hasHeliMaxBladeFlyOffDelay = false;
	uint32_t heliMaxBladeFlyOffDelayMs = 0;
	std::string heliBladeObjectName;
	std::string heliBladeBoneName;
	std::string heliFXBlade;
	std::string heliOCLBlade;
	std::string heliFXHitGround;
	std::string heliOCLHitGround;
	std::string heliFXFinalBlowUp;
	std::string heliOCLFinalBlowUp;
	bool hasHeliDelayFromGround = false;
	uint32_t heliDelayFromGroundMs = 0;
	std::string heliFinalRubbleObject;
	std::string heliOCLEjectPilot;
	std::string heliAttachParticle;
	std::string heliAttachParticleBone;
	bool heliHasAttachParticleLoc = false;
	float heliAttachLocX = 0.0f, heliAttachLocY = 0.0f, heliAttachLocZ = 0.0f;

	// TransportContainModuleData
	bool hasSlots = false;
	int slots = 0;
	bool hasScatterNearbyOnExit = false;
	bool scatterNearbyOnExit = true;
	bool hasOrientLikeContainerOnExit = false;
	bool orientLikeContainerOnExit = false;
	bool hasKeepContainerVelocityOnExit = false;
	bool keepContainerVelocityOnExit = false;
	bool hasGoAggressiveOnExit = false;
	bool goAggressiveOnExit = false;
	bool hasResetMoodCheckTimeOnExit = false;
	bool resetMoodCheckTimeOnExit = true;
	bool hasDestroyRidersNotFree = false;
	bool destroyRidersNotFree = false;
	std::string exitBone;
	bool hasExitPitchRate = false;
	float exitPitchRateDegPerSec = 0.0f;
	std::string initialPayloadName;
	std::vector<std::pair<std::string, int>> ra3InitialPayloads;
	int initialPayloadCount = 1;
	bool hasHealthRegen = false;
	float healthRegenPctPerSec = 0.0f;
	bool hasExitDelay = false;
	uint32_t exitDelayMs = 0;
	bool hasArmedRidersUpgrade = false;
	bool armedRidersUpgradeWeaponSet = false;
	bool hasDelayExitInAir = false;
	bool delayExitInAir = false;

	// GarrisonContainModuleData & TunnelContainModuleData & CC3TunnelContainModuleData
	bool hasMobileGarrison = false;
	bool mobileGarrison = false;
	bool hasHealObjects = false;
	bool healObjects = false;
	bool hasTimeForFullHeal = false;
	float timeForFullHealMs = 0.0f;
	bool hasTimeForFullHealSec = false;
	float timeForFullHealSec = 0.0f;
	std::string initialRosterName;
	int initialRosterCount = 1;
	bool hasImmuneToClearBuilding = false;
	bool immuneToClearBuilding = false;
	bool hasIsEnclosingContainer = false;
	bool isEnclosingContainer = true;
	bool hasPassengersHoldFire = false;
	bool passengersHoldFire = false;
	bool hasExitOffset = false;
	float exitOffsetX = 0.0f, exitOffsetY = 0.0f, exitOffsetZ = 0.0f;
	bool hasEntryPosition = false;
	float entryX = 0.0f, entryY = 0.0f, entryZ = 0.0f;
	uint32_t exitDelayFrames = 0;
	bool deleteRemoved = false;
	std::string tunnelMasterObject;
	bool ra3Contestable = false;
	std::vector<std::string> ra3RequiredClearingStatus;
	std::vector<std::string> ra3ForbiddenContainerStatus;
	bool hasRA3EjectSpeed = false;
	float ra3EjectSpeed = 1.0f;

	// RA3EngineerContainModuleData & RA3SlaughterContainModuleData
	struct InfiltrationSpec
	{
		std::string effect;
		bool hasDuration = false;
		int durationMs = 0;
		bool hasUnitDuration = false;
		int unitDurationMs = 0;
		bool hasAmount = false;
		float amount = 0.0f;
		std::string unitsFilter;
		std::string structuresFilter;
	};
	std::string fxForCapture;
	std::string fxForRepair;
	std::string evaForCapture;
	std::string evaForRepair;
	std::string infiltratorFilter;
	bool hasInfiltrateBlocked = false;
	uint32_t infiltrateBlockedMs = 0;
	std::string infiltrateFX;
	bool hasInfiltrateEva = false;
	std::string evaInfiltrating;
	std::string evaInfiltrated;
	std::vector<InfiltrationSpec> infiltrations;
	std::vector<std::string> captureStatus;
	std::vector<std::string> infiltrateStatus;
	std::string infiltrateObject;
	std::string infiltrateDeathVoice;
	std::string ra3SlaughterFilter;
	bool hasRA3CashBackPercent = false;
	float ra3CashBackPercent = 1.0f;
	std::string ra3SlaughterFX;

	// CC3HordeContainModuleData
	struct HordeMemberSpec { std::string thing; int count = 0; };
	struct HordeRankSpec
	{
		int id = 0;
		std::string thing;
		std::vector<std::pair<float, float> > places;
	};
	std::vector<HordeMemberSpec> hordeMembers;
	std::vector<HordeRankSpec> hordeRanks;
	std::vector<int> hordeReleaseRanks;
	bool hasSlowHordeMovement = false;
	bool slowHordeMovement = true;
	float hordeLeash = -1.0f;	///< MeleeAttackLeashDistance (-1: not given)
	struct HordeBannerPosSpec
	{
		std::string unitType;
		float x = 0.0f;
		float y = 0.0f;
	};
	std::vector<std::string> hordeBannerCarriersAllowed;
	std::vector<HordeBannerPosSpec> hordeBannerPositions;
	std::vector<std::pair<std::string, std::string> > hordeMemberTemplateStatuses;
	bool spawnBannerCarrierImmediately = false;
	bool bannerCarrierByUpgradeOnly = false;
	bool hasFrontAngle = false;
	float hordeFrontAngle = 6.283f;
	bool hasFlankedDelay = false;
	float hordeFlankedDelaySec = 0.0f;
	bool hasFlankedDuration = false;
	float hordeFlankedDurationSec = 5.0f;
	uint32_t hordeMinimumSize = 0;
	std::string hordeFormation;

	int hordeMaxSlots = 0;
	bool hordeDestroyOnBannerDeath = false;
	bool hordeFollowTheLeader = false;

	// KW Contain & Horde extensions
	struct KWUpgradeOnContainEntry
	{
		std::string id;
		std::vector<std::string> unitFilters;
		std::vector<std::string> upgrades;
	};
	std::vector<KWUpgradeOnContainEntry> kwUpgradeOnContain;
	std::string kwOpenOverrideUpgrade;
	std::vector<std::string> kwOpenOverrideStatuses;
	bool hasKWOpenOverride = false;
	std::vector<std::string> kwModelConditionsNotEmpty;
	std::string kwTransportOverrideUpgrade;
	int kwTransportAdditionalSlots = 0;

	struct HordeOnDeathSpec
	{
		std::vector<std::string> requiredStatuses;
		std::vector<std::string> ocls;
	};
	std::vector<HordeOnDeathSpec> hordeOnDeathBehaviors;
	bool hordeExitBannerWithHorde = false;
	bool hasHordeWiggle = false;
	float hordeWiggleAmp = 0.0f;
	float hordeWiggleFreq = 0.0f;
	float hordeWiggleIdleAmp = 0.0f;
	float hordeWiggleIdleFreq = 0.0f;
};

struct BinarySlowDeathAndStructSpec
{
	enum SubKind
	{
		SDS_SLOW_DEATH,
		SDS_BUILDING_DESTRUCTION,
		SDS_REPAIR,
		SDS_WALL_PIECE,
		SDS_TOPPLE,
		SDS_MINEFIELD,
		SDS_STEALTH,
		SDS_STEALTH_DETECTOR,
		SDS_BRIDGE_BUILDER
	};
	SubKind subKind = SDS_SLOW_DEATH;

	// SlowDeathBehaviorModuleData
	struct PhaseListEntry { std::string phase; std::vector<std::string> names; };
	bool hasSinkRate = false;
	float sinkRateUnitsPerSec = 0.0f;
	bool hasProbabilityModifier = false;
	int probabilityModifier = 10;
	bool hasModifierBonusPerOverkill = false;
	float modifierBonusPerOverkillPct = 0.0f;
	bool hasSinkDelay = false;
	uint32_t sinkDelayMs = 0;
	bool hasSinkDelayVariance = false;
	uint32_t sinkDelayVarianceMs = 0;
	bool hasDestructionDelay = false;
	uint32_t destructionDelayMs = 0;
	bool hasDestructionDelayVariance = false;
	uint32_t destructionDelayVarianceMs = 0;
	bool hasDestructionAltitude = false;
	float destructionAltitude = -10.0f;
	std::vector<PhaseListEntry> fxPhases;
	std::vector<PhaseListEntry> oclPhases;
	std::vector<PhaseListEntry> weaponPhases;
	std::vector<PhaseListEntry> ra3SoundPhases;
	bool hasFlingForce = false;
	float flingForce = 0.0f;
	bool hasFlingForceVariance = false;
	float flingForceVariance = 0.0f;
	bool hasFlingPitch = false;
	float flingPitchDeg = 0.0f;
	bool hasFlingPitchVariance = false;
	float flingPitchVarianceDeg = 0.0f;
	std::vector<std::string> ra3DeathFlags;
	bool ra3Fade = false;
	bool hasRA3FadeTime = false;
	uint32_t ra3FadeTimeMs = 0;
	bool hasRA3FadeDelay = false;
	uint32_t ra3FadeDelayMs = 0;
	bool hasRA3ShipSlowDeath = false;
	float ra3ShipSeconds = -1.0f;
	bool hasRA3WreckDetonate = false;
	float ra3WreckDetonate = -1.0f;
	bool hasRA3WreckFallAccel = false;
	float ra3WreckFallAccel = -1.0f;
	bool hasRA3WreckFallTerminal = false;
	float ra3WreckFallTerminal = -1.0f;
	bool hasRA3WreckFallDamping = false;
	float ra3WreckFallDamping = -1.0f;
	bool hasRA3SinkDelayR4 = false;
	uint32_t ra3SinkDelayR4Ms = 0;
	bool hasRA3DestructionDelayR4 = false;
	uint32_t ra3DestructionDelayR4Ms = 0;
	bool hasRA3FadeDelayR4 = false;
	uint32_t ra3FadeDelayR4Ms = 0;
	bool hasRA3SinkRatePerFrame = false;
	float ra3SinkRatePerFrame = -1.0f;
	bool hasDieMux = false;
	BinaryDieMuxSpec dieMux;

	// RA3HelicopterSlowDeathBehaviorModuleData
	bool hasHeliOrbitTurnRate = false;
	float heliOrbitTurnRateDegPerSec = 140.0f;
	bool hasHeliOrbitFwdSpeed = false;
	float heliOrbitFwdSpeed = 0.0f;
	bool hasHeliOrbitFwdDamping = false;
	float heliOrbitFwdDamping = 1.0f;
	bool hasHeliMinSelfSpin = false;
	float heliMinSelfSpinDegPerSec = 100.0f;
	bool hasHeliMaxSelfSpin = false;
	float heliMaxSelfSpinDegPerSec = 300.0f;
	bool hasHeliSelfSpinUpdateDelay = false;
	uint32_t heliSelfSpinUpdateDelayMs = 0;
	bool hasHeliSelfSpinUpdateAmount = false;
	float heliSelfSpinUpdateAmountDegPerSec = 0.0f;
	bool hasHeliFallHowFast = false;
	float heliFallHowFastPct = 50.0f;
	bool hasHeliMaxBraking = false;
	float heliMaxBraking = 99999.0f;
	std::string heliSoundDeathLoop;
	bool hasHeliMinBladeFlyOffDelay = false;
	uint32_t heliMinBladeFlyOffDelayMs = 0;
	bool hasHeliMaxBladeFlyOffDelay = false;
	uint32_t heliMaxBladeFlyOffDelayMs = 0;
	std::string heliBladeObjectName;
	std::string heliBladeBoneName;
	std::string heliFXBlade;
	std::string heliOCLBlade;
	std::string heliFXHitGround;
	std::string heliOCLHitGround;
	std::string heliFXFinalBlowUp;
	std::string heliOCLFinalBlowUp;
	bool hasHeliDelayFromGround = false;
	uint32_t heliDelayFromGroundMs = 0;
	std::string heliFinalRubbleObject;
	std::string heliOCLEjectPilot;
	std::string heliAttachParticle;
	std::string heliAttachParticleBone;
	bool heliHasAttachParticleLoc = false;
	float heliAttachLocX = 0.0f, heliAttachLocY = 0.0f, heliAttachLocZ = 0.0f;

	// RA3BuildingDestructionModuleData
	struct DestructionItem { std::string bonePrefix; std::string fx; };
	struct DebrisItem { std::string bonePrefix; std::string object; bool hasFling = false; float fling = 0.0f; };
	std::vector<DestructionItem> destructionItems;
	std::vector<DebrisItem> debrisItems;
	bool hasRA3DebrisPerSecond = false;
	float ra3DebrisPerSecond = 0.0f;
	bool hasRA3DebrisDraw = false;
	int ra3DebrisDraw = -1;
	std::string ra3FillerMesh;

	// RA3RepairUpdateModuleData & RA3WallPieceModuleData
	bool hasHealPerSecond = false;
	float healPerSecond = 0.0f;
	bool hasCostPercent = false;
	float costPercent[4] = {};
	bool toggleable = false;
	bool repairableWhenDead = false;
	std::vector<std::string> wallConnects;
	bool hasMaxSegments = false;
	int maxSegments = 5;
	std::string segmentCondition;
	std::string segmentStatus;
	bool startAsSegment = false;

	// ToppleUpdateModuleData
	std::string toppleFX;
	std::string bounceFX;
	std::string stumpName;
	bool hasKillWhenStartToppling = false;
	bool killWhenStartToppling = false;
	bool hasKillWhenFinishedToppling = false;
	bool killWhenFinishedToppling = true;
	bool hasKillStumpWhenToppled = false;
	bool killStumpWhenToppled = false;
	bool hasToppleLeftOrRightOnly = false;
	bool toppleLeftOrRightOnly = false;
	bool hasReorientToppledRubble = false;
	bool reorientToppledRubble = false;
	bool hasInitialVelocityPercent = false;
	float initialVelocityPct = 7.0f;
	bool hasInitialAccelPercent = false;
	float initialAccelPct = 1.0f;
	bool hasBounceVelocityPercent = false;
	float bounceVelocityPct = 30.0f;
	bool hasRA3MinimumToppleSpeed = false;
	float ra3MinimumToppleSpeed = 0.5f;
	bool hasRA3CrushEqualLevelProps = false;
	bool ra3CrushEqualLevelProps = false;

	// MinefieldBehaviorModuleData
	std::string detonationWeapon;
	std::vector<std::string> detonatedBy;
	bool hasStopsRegen = false;
	bool stopsRegenAfterCreatorDies = true;
	bool hasRegenerates = false;
	bool regenerates = false;
	bool hasWorkersDetonate = false;
	bool workersDetonate = false;
	bool hasCreatorDeathCheckRate = false;
	uint32_t creatorDeathCheckRateMs = 0;
	bool hasScootTime = false;
	uint32_t scootTimeMs = 0;
	bool hasNumVirtualMines = false;
	uint32_t numVirtualMines = 1;
	bool hasRepeatDetonateThresh = false;
	float repeatDetonateMoveThresh = 1.0f;
	bool hasDegenPercent = false;
	float degenPctPerSec = 0.0f;
	std::string creationList;

	// StealthUpdateModuleData & StealthDetectorUpdateModuleData
	bool hasStealthDelay = false;
	uint32_t stealthDelayMs = 0;
	bool hasMoveThresholdSpeed = false;
	float moveThresholdSpeed = 0.0f;
	std::vector<std::string> stealthForbiddenConditions;
	std::vector<std::string> hintDetectableConditions;
	std::vector<std::string> stealthRequiredStatus;
	std::vector<std::string> stealthForbiddenStatus;
	bool hasFriendlyOpacityMin = false;
	float friendlyOpacityMinPct = 50.0f;
	bool hasFriendlyOpacityMax = false;
	float friendlyOpacityMaxPct = 100.0f;
	bool hasPulseFrequency = false;
	uint32_t pulseFrequencyMs = 0;
	std::vector<std::string> kwRequiredUpgrades;
	bool hasDisguisesAsTeam = false;
	bool disguisesAsTeam = false;
	bool hasRevealDistance = false;
	float revealDistanceFromTarget = 0.0f;
	bool hasOrderIdleEnemies = false;
	bool orderIdleEnemies = false;
	std::string disguiseFX;
	std::string disguiseRevealFX;
	bool hasDisguiseTransitionTime = false;
	uint32_t disguiseTransitionMs = 0;
	bool hasDisguiseRevealTransitionTime = false;
	uint32_t disguiseRevealTransitionMs = 0;
	bool hasInnateStealth = false;
	bool innateStealth = true;
	bool hasUseRiderStealth = false;
	bool useRiderStealth = false;
	std::string enemyDetectionEvaEvent;
	std::string ownDetectionEvaEvent;
	bool hasBlackMarketCheckDelay = false;
	uint32_t blackMarketCheckMs = 0;
	bool hasGrantedBySpecialPower = false;
	bool grantedBySpecialPower = false;
	bool hasGrantKeptOnCommands = false;
	bool grantKeptOnCommands = false;
	bool hasRA3ReinvisibilityDelay = false;
	float ra3ReinvisibilityDelay = -1.0f;
	bool ra3DisguiseInstant = false;
	bool ra3Camouflage = false;

	bool hasDetectionRate = false;
	uint32_t detectionRateMs = 0;
	bool hasDetectionRange = false;
	float detectionRange = 0.0f;
	bool detectorInitiallyDisabled = false;
	std::string pingSound;
	std::string loudPingSound;
	std::string irBeaconParticleSys;
	std::string irParticleSys;
	std::string irBrightParticleSys;
	std::string irGridParticleSys;
	std::string irParticleSysBone;
	std::vector<std::string> extraRequiredKindOf;
	std::vector<std::string> extraForbiddenKindOf;
	bool canDetectWhileGarrisoned = false;
	bool canDetectWhileContained = false;
	BinaryUpgradeMuxSpec detectorMux;
	std::string detectorRequiredUpgrade;

	// RA3BridgeBuilderBehaviorModuleData
	std::string endCap;
	std::string endCap2;
	float endCapLen = 0.0f;
	std::string centerPiece;
	float centerPieceLen = 0.0f;
	std::string centerPieceB;
	float centerPieceBLen = 0.0f;
	float bridgeWidth = 0.0f;
	std::string gateHouse;
	std::string gateHouse2;
	bool hasDamageNeighborsAt = false;
	float damageNeighborsAt = 0.6666666f;
	float partRangeMin = 0.0f;
	float partRangeMax = 0.0f;
	std::string partRangeModifier;
};

struct BinaryPart5AndCrateSpec
{
	enum SubKind
	{
		P5C_ADD_TO_LIFT,
		P5C_FLING_STORED,
		P5C_LURE_OBJECTS,
		P5C_ADD_TO_LURE,
		P5C_REACTION_FX,
		P5C_GATE_OPEN_CLOSE,
		P5C_ENABLE_DYNAMICS_COLLIDE,
		P5C_DAMAGE_DYNAMICS_COLLIDE,
		P5C_AUDIO_DYNAMICS_COLLIDE,
		P5C_SPAWN_CRATE,
		P5C_DISTRIBUTE_ENERGY,
		P5C_SELECTIVE_VISIBILITY,
		P5C_UNIT_VISION,
		P5C_ACTIVATE_POWER_ON_CREATE,
		P5C_RUN_OFF_MAP,
		P5C_SET_LOCO_SPEED,
		P5C_HEAL_CRATE,
		P5C_MONEY_CRATE,
		P5C_VETERANCY_CRATE,
		P5C_UNIT_CRATE,
		P5C_SALVAGE_CRATE,
		P5C_SHROUD_CRATE,
		P5C_ATTRIBUTE_CRATE,
		P5C_RA3_BASE_CRATE,
		P5C_RA3_RANDOM_CRATE
	};
	SubKind subKind = P5C_ADD_TO_LIFT;

	// SpecialPowerModuleData base (for AddToLift, FlingStored, AddToLure)
	BinarySpecialPowerBaseSpec spBase;

	// CrateCollideModuleData base (for all 7 CrateCollide classes)
	std::vector<std::string> crateRequiredKindOf;
	std::vector<std::string> crateForbiddenKindOf;
	bool forbidOwnerPlayer = false;
	bool buildingPickup = false;
	bool humanOnly = false;
	bool allowMultiPickup = false;
	std::string pickupScience;
	std::string executeFX;
	std::string executeAudioEvent;
	bool hasKillOnPickup = false;
	bool killOnPickup = true;
	std::string executeAnimation;
	float executeAnimationTime = 0.0f;
	float executeAnimationZRise = 0.0f;
	bool hasExecuteAnimationFades = false;
	bool executeAnimationFades = true;

	// Lift / Fling / Lure
	int liftLinkId = 0;
	int storeLinkId = 0;
	int lureLinkId = 0;
	float radius = 100.0f;
	std::string filter;
	std::string oclName;
	float minVelocity = 800.0f;
	float maxVelocity = 800.0f;
	std::vector<std::pair<std::string, std::string> > objectMap;
	float guardRadiusMaxSqr = 40000.0f;
	float guardAttackRange = 175.0f;
	uint32_t updateRateRaw = 4;
	std::vector<std::string> guardStatus;
	std::string guardMarkerObject;
	struct Vec3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
	std::vector<Vec3> guardOffsets;
	std::vector<std::string> disabledTypesToProcess;

	// ReactionFXOnDamage
	struct ReactionTrigger
	{
		bool isHealing = false;
		float threshold = 0.0f;
		uint32_t cooldownFrames = 0;
		bool resetTimer = false;
		std::string voice;
		std::string sound;
		std::string sourceFilter;
	};
	std::vector<ReactionTrigger> reactionTriggers;

	// GateOpenAndClose
	uint32_t resetFrames = 30;
	float percentOpenForPathing = 50.0f;
	bool openByDefault = false;
	bool repelCollidingUnits = true;
	std::string soundOpeningLoop;
	std::string soundClosingLoop;
	std::string soundFinishedOpen;
	std::string soundFinishedClose;
	std::vector<std::string> geometriesForOpen;
	std::vector<std::string> geometriesForClosed;
	std::vector<std::string> shapeNames;

	// DynamicsCollide
	bool hasDamage = false;
	float maxMagnitude = 200.0f;
	float damageAmount = 0.0f;
	float damageRadius = 0.0f;
	std::string damageType;
	std::string deathType;
	bool killSelfOnImpact = false;
	std::string damageFilter;
	bool hasAudio = false;
	float minImpactVelocity = 5.0f;
	struct SoundBandSpec { float minMagSqr = 0.0f, maxMagSqr = 0.0f; std::string sound; };
	std::vector<SoundBandSpec> soundBands;
	bool enableDynamicsOnCollide = false;
	float weight = 100.0f;

	// SpawnCrateUpdate
	int maxCrates = 10;
	uint32_t createFrequencyMs = 3000;
	uint32_t crateLifetimeMs = 120000;
	float mapExclusionMargin = 50.0f;
	float blockingUnitRange = 100.0f;
	float blockingStartRange = 200.0f;
	bool deleteExpiredCrates = false;
	std::vector<std::string> crateList;
	std::string blockingFilter;

	// DistributeEnergy / SelectiveVisibility / UnitVision / ActivatePowerOnCreate
	float comradePercentagePct = 100.0f;
	uint32_t allowedMask = 0xFFFFFFFFu;
	uint32_t updateRateMs = 500;
	uint32_t unitVisionFrames = 0;
	std::string activateSpecialPower;

	// RunOffMap / SetLocomotorSpeed
	bool requiresSpecificTrigger = false;
	std::string waypointName;
	bool dieOnMap = false;
	bool flyingOffMap = false;
	int locoType = 0;
	float speedToSet = 1.0f;
	float deltaPerUpdate = 0.1f;
	float otherScaredMultiplier = 1.0f;
	float locoRange = 100.0f;
	uint32_t updatePeriodMs = 200;
	bool hasVisionArc = false;
	float visionArcDeg = 360.0f;

	// Derived CrateCollide fields
	float healRange = 0.0f;
	uint32_t moneyProvided = 0;
	std::vector<std::pair<std::string, int> > upgradedBoost;
	uint32_t vetEffectRange = 0;
	bool addsOwnerVeterancy = false;
	bool isPilot = false;
	int affectsUpToLevel = 9;
	uint32_t unitCount = 1;
	std::string unitName;
	float weaponChancePct = 0.0f;
	float levelChancePct = 0.0f;
	float moneyChancePct = 100.0f;
	int minMoney = 1000;
	int maxMoney = 1000;
	float levelUpRadius = 0.0f;
	bool allowAIPickup = true;
	bool ra3AnyUnitPickup = false;
	int crateMode = 0;
	std::string attributeModifier;
	bool applyToSelf = false;
	float attrCrateChance = 0.0f;
	float unitCrateChance = 0.0f;
	float bombCrateChance = 0.0f;
	float healCrateChance = 0.0f;
	float moneyCrateChance = 0.0f;
	float shroudCrateChance = 0.0f;
	float vetCrateChance = 0.0f;
	std::vector<std::string> randomTemplates;
};

struct BinaryRA3PowerDroneIntelSpec
{
	enum SubKind
	{
		PDI_DIE_ON_PRODUCER_DEATH,
		PDI_SLAVED_UPDATE,
		PDI_SPAWNED_SLAVE_UPDATE,
		PDI_SLAVE_WATCHER,
		PDI_PASSIVE_AREA_EFFECT,
		PDI_ASSIGN_SLAVES_POWER,
		PDI_BOMBARD_AREA,
		PDI_SUCK_UP_OBJECTS,
		PDI_SQUEEZE_FLING,
		PDI_DESTROY_OBJECTS,
		PDI_STRAFE_AREA,
		PDI_STRAFE_CHOOSER,
		PDI_LINE_SEGMENT_DAMAGE,
		PDI_ATTR_MOD_AURA,
		PDI_GATHER_EJECT,
		PDI_ENCLOSE_UPDATE,
		PDI_MONITOR_SP_TIMER,
		PDI_CAPTURE_AND_GIVE_UPGRADE,
		PDI_MONITOR_CONDITION
	};
	SubKind subKind = PDI_DIE_ON_PRODUCER_DEATH;

	BinarySpecialPowerBaseSpec spBase;

	// Drones & PassiveAreaEffect
	bool dieOnProducerDisabled = false;
	float leashRange = 0.0f;
	float guardMaxRange = 0.0f;
	float guardWanderRange = 0.0f;
	float attackRange = 0.0f;
	bool dieOnMastersDeath = false;
	std::string dieOnMastersDeathDamageType;
	std::string dieOnMastersDeathType;
	bool spawnedSlave = false;
	std::vector<std::string> removeUpgrades;
	bool letSlaveLive = false;
	bool forceSameTeam = false;
	bool watchingSpawnedSlave = false;
	std::vector<std::string> requiredStatus;
	std::vector<std::string> forbiddenStatus;
	bool hasRA3LetSlaveLive = false;
	bool ra3LetSlaveLive = true;
	bool ra3ShareUpgrades = false;
	std::vector<std::string> ra3GrantUpgrades;
	float radius = 0.0f;
	float pointsPerSecond = 0.0f;
	bool hasPercentPerSecond = false;
	float percentPerSecondPct = 0.0f;
	bool hasRA3PercentRaw = false;
	float ra3PercentRaw = -1.0f;
	uint32_t maxBeneficiaries = 0xFFFFFFFFu;
	bool affectAttached = false;
	bool woundedOnly = false;
	bool nonStackable = false;
	bool affectContained = false;
	bool hasAffectUnderAttack = false;
	bool affectUnderAttack = true;
	std::string filter;
	std::string secondFilter; ///< ContainerFilter / ChooserFilter / RA3KillFilter
	std::string fxName; ///< HealFX / NodeFX / HitFX
	std::vector<std::string> disabledTypes;
	bool hasSurveyDelayFrames = false;
	uint32_t surveyDelayFrames = 15;

	// Bombard / SuckUp / SqueezeFling / Destroy / Strafe / LineSegment
	std::string weaponName;
	int maxShots = 1;
	bool hasDelayMin = false;
	uint32_t delayMinMs = 0;
	bool hasDelayMax = false;
	uint32_t delayMaxMs = 0;
	float spreadMin = 0.0f;
	float spreadMax = 0.0f;
	bool hasRA3DelayFramesMin = false;
	int ra3DelayFramesMin = -1;
	bool hasRA3DelayFramesMax = false;
	int ra3DelayFramesMax = -1;
	bool ra3UsePlayerStore = false;

	bool hasInitialDelay = false;
	uint32_t initialDelayMs = 0;
	bool hasDuration = false;
	uint32_t durationMs = 0;
	float deathHeight = 100.0f;
	float liftVelocity = 30.0f;

	bool hasDelayBetweenVictims = false;
	uint32_t delayBetweenVictimsMs = 0;
	float effectDistance = 100.0f;
	float gatherAcceleration = 50.0f;
	float heightOffGround = 50.0f;
	bool hasRA3ScanTime = false;
	float ra3ScanTime = 0.5f;
	bool hasRA3DelayTime = false;
	float ra3DelayTime = 0.1f;
	std::string ra3ArmTemplate;
	bool hasRA3ModelLength = false;
	float ra3ModelLength = 100.0f;
	std::string ra3VictimShader;
	struct ParticleBoneSpec { std::string srcBone; std::string dstBone; std::string particleSys; };
	std::vector<ParticleBoneSpec> ra3Particles;

	float preattackDistance = 0.0f;
	bool useTargetChooser = false;
	bool randomPositionOnOverflow = false;
	bool ra3FleeStraightAhead = false;
	float ra3MinRadius = 0.0f;
	float ra3DivingFloor = 0.0f;
	float ra3JitterOffset = 0.0f;
	bool ra3CannotIdle = false;
	bool ra3IntoTallBuildings = false;
	int ra3ShotsPerFrame = 1;
	int maxAttacksPerTarget = 1;

	bool hasNodeLifetime = false;
	uint32_t nodeLifetimeMs = 0;
	bool hasDamageInterval = false;
	uint32_t damageIntervalMs = 0;
	float distance = 10.0f;
	float damage = 0.0f;
	std::string damageType;
	std::string deathType;
	float tolerance = 10.0f;
	float maxHeight = 30.0f;
	std::vector<std::string> forbiddenDamageStatus;

	// Aura / GatherEject / Enclose / MonitorSpecialPowerTimer / CaptureAndGiveUpgrade / MonitorCondition
	std::string modifier;
	bool hasRefreshDelay = false;
	uint32_t refreshDelayMs = 0;
	bool allowSelf = false;
	bool hasAllowPowerWhenAttacking = false;
	bool allowPowerWhenAttacking = true;
	bool ra3ContainedOnly = false;
	bool ra3AttacheeOnly = false;
	bool ra3HordeMembersOnly = false;
	std::vector<std::string> ra3RequiredStatus;
	bool ra3RunWhileDead = false;
	bool hasRA3MaxActiveRank = false;
	int ra3MaxActiveRank = 0;
	uint32_t ra3AntiCategory = 0;
	bool hasRA3RefreshSeconds = false;
	float ra3RefreshSeconds = -1.0f;
	bool ra3ShowDebugCircle = false;
	bool auraStartsActive = true;		///< an aura's InitiallyActive; not: when one of auraMux's upgrades is there
	BinaryUpgradeMuxSpec auraMux;

	int slots = 5;
	bool hasScanTime = false;
	uint32_t scanTimeMs = 0;
	float liftOffGroundDistance = 10.0f;
	bool hasRotationSpeed = false;
	float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f;
	bool hasUnitSpacing = false;
	float spaceX = 0.0f, spaceY = 0.0f, spaceZ = 0.0f;
	bool hasRA3RingInnerRadius = false;
	float ra3RingInnerRadius = -1.0f;

	std::string specialPowerName;
	std::vector<std::string> modelConditionNames;
	bool unificationAllies = false;
	std::vector<std::pair<int, std::string> > upgradeGrants;
	bool hasPreDelay = false;
	uint32_t preDelayMs = 0;
	bool hasPostDelay = false;
	uint32_t postDelayMs = 0;
	bool dumpOre = false;
	std::string oclName;
	std::vector<std::string> laterObjects;
};

struct BinaryRA3CombatAbilitySpec
{
	enum SubKind
	{
		RCA_FIRE_WEAPON,
		RCA_WEAPON_SCATTER,
		RCA_LASER_SCATTER,
		RCA_MOVEMENT_ABILITY,
		RCA_ATTACH,
		RCA_MONEY_GAIN_ATTACH,
		RCA_EJECT_PASSENGERS,
		RCA_STORE_CURRENT_STATE,
		RCA_RECONSTITUTE_STATE,
		RCA_LIFT_OBJECT,
		RCA_SELF_PROJECTILE,
		RCA_GRAPPLING_HOOK,
		RCA_DISGUISE,
		RCA_INVISIBILITY_BROADCAST,
		RCA_LINEAR_DAMAGE,
		RCA_CIRCULAR_DAMAGE,
		RCA_LASER_STATE,
		RCA_SWEEPING_LASER_STATE,
		RCA_CONVERGING_LASER_STATE,
		RCA_STREAM_STATE,
		RCA_DAMAGE_SPHERE,
		RCA_SHIELD_SPHERE,
		RCA_YURIKO_SHIELD_SPHERE,
		RCA_MAGNETIC_EFFECT,
		RCA_PREMATURE_DISCHARGE,
		RCA_KILL_LISTENER,
		RCA_LOSE_HEALTH,
		RCA_SECONDARY_DAMAGE_TRACKER,
		RCA_SPIDER_HOLE
	};
	SubKind subKind = RCA_FIRE_WEAPON;

	BinarySpecialPowerBaseSpec spBase;

	struct FireWeaponNuggetSpec
	{
		std::string weaponName;
		uint32_t initialDelayMs = 0;
		bool hasInitialDelayR4 = false;
		uint32_t initialDelayR4Ms = 0;
		uint32_t intervalMs = 0;
		bool oneShot = false;
	};
	std::vector<FireWeaponNuggetSpec> fireWeaponNuggets;
	uint32_t listenerFlags = 0;

	std::string specialPowerTemplate;
	std::string weaponName;
	std::string secondWeaponName;
	std::string fxName;
	std::string secondFXName;
	std::string modifier;
	std::string filter;
	std::string secondFilter;
	std::vector<std::string> requiredStatus;
	std::vector<std::string> forbiddenStatus;
	std::vector<std::string> statuses;
	std::vector<std::string> modelConditions;
	std::vector<std::string> secondModelConditions;
	std::vector<uint32_t> abilityOptionBits;
	std::string unpackSound;	// (SpecialDisguiseUpdate)
	bool faceTarget = true;

	// FireWeapon / Scatter / MovementAbility
	bool hasInitialDelay = false;
	uint32_t initialDelayMs = 0;
	bool hasInitialDelayR4 = false;
	uint32_t initialDelayR4Ms = 0;
	bool hasInterval = false;
	uint32_t intervalMs = 0;
	bool oneShot = false;
	std::vector<std::string> activeWhenDisabled;
	bool aliveOnly = false;		// (FireWeaponUpdate)
	int amount = 1;
	bool hasDelay = false;
	uint32_t delayMs = 0;
	bool hasLaserLifetime = false;
	uint32_t laserLifetimeMs = 0;
	bool hasGroundWidthMultiplier = false;
	float groundWidthMultiplierPct = 10.0f;
	bool ra3Scatter3D = false;
	bool targeted = false;
	bool hasDuration = false;
	uint32_t durationMs = 0;
	bool hasBusyOnExit = false;
	uint32_t busyOnExitMs = 0;
	std::string locomotorSet;
	bool hasCollisionBounceHeight = false;
	float collisionBounceHeight = 20.0f;
	bool hasCollisionBounceDistance = false;
	float collisionBounceDistance = 50.0f;
	bool hasCollisionBounceSpeedScalar = false;
	float collisionBounceSpeedScalar = 0.5f;

	// AttachUpdate
	std::vector<std::string> parentStatus;
	std::vector<std::string> attachedStatus;
	std::vector<std::string> attachedConditions;
	std::vector<std::string> forbiddenParentStatus;
	std::vector<std::string> ignoreForbiddenParentStatus;
	std::vector<std::string> attachFlags;
	std::vector<std::string> parentStatusAttached;
	std::vector<std::string> parentStatusToPrefer;
	float range = 0.0f;
	bool hasCloseEnoughRange = false;
	float closeEnoughRange = 15.0f;
	bool hasIdleScanDelay = false;
	uint32_t idleScanDelayMs = 0;
	bool hasMoneyOnParentDeath = false;
	float moneyOnParentDeathPct = 0.0f;
	std::vector<std::string> moneyRequiredStatus;
	std::vector<std::string> moneyForbiddenStatus;
	std::vector<std::string> fireConditionsOnParent;
	std::vector<std::string> preventEnteringStatusOnParent;
	bool allowTriggerOnAllies = false;
	std::vector<std::string> ra3LeechModifiers;
	bool hasRA3Flags = false;
	uint32_t ra3Flags = 0;
	bool hasRA3NotLeechDamage = false;
	std::string ra3NotLeechDamageSpec;
	bool hasRA3NotLeechDeath = false;
	std::string ra3NotLeechDeathSpec;
	std::vector<std::string> ra3ParentStatusToCopy;
	std::string ra3ParentDeathType;
	std::string ra3ForbiddenDeathType;
	std::vector<std::string> ra3NoDieIfStatus;
	uint32_t ra3BounceFrames = 0;
	float ra3BounceAmount = 0.0f;
	std::string ra3SourceId;
	std::string attachBone;		// (Uprising's AttachUpdate)
	std::string invisibilityTemplate;	// (InvisibilityBroadcastUpdate)
	std::string ra3ParentOwnerAttachEva;
	std::string ra3ParentAllyAttachEva;
	std::string ra3ParentEnemyAttachEva;
	std::string ra3ParentOwnerDiedEva;
	std::string ra3ParentAllyDiedEva;
	std::string ra3ParentEnemyDiedEva;

	// EjectPassengers / TimeBelt / LiftObject
	bool hasStartAbilityRange = false;
	float startAbilityRange = 0.0f;
	bool hasTimePerPassenger = false;
	uint32_t timePerPassengerMs = 0;
	float speed = 0.0f;
	float height = 0.0f;
	float apexHeight = 0.0f;
	std::string boneName;
	bool hasCoordOffset = false;
	float offX = 0.0f, offY = 0.0f, offZ = 0.0f;
	bool runOffMapWhenDone = false;
	bool ignoreTargetLocation = false;
	bool hasSnapshotInterval = false;
	uint32_t snapshotIntervalMs = 0;
	bool hasSnapshotIntervalR4 = false;
	uint32_t snapshotIntervalR4Ms = 0;
	bool hasMaxTime = false;
	uint32_t maxTimeMs = 0;
	bool hasTimeStepsBack = false;
	uint32_t timeStepsBackMs = 0;
	std::string updateModuleId;
	int linkId = 0;
	float liftVelocity = 40.0f;
	float maxElevation = 100.0f;
	bool hasMaxTimeLifted = false;
	uint32_t maxTimeLiftedMs = 0;
	bool hasTimeIncrement = false;
	float timeIncrementMs = 0.0f;
	bool hasCrusherModifiesVelocity = false;
	bool hasRotationSpeed = false;		///< (Uprising's LiftObjectUpdate)
	float rotationSpeed = 1.0f;
	bool crusherModifiesVelocity = true;
	float maxStructureShakeVelocity = 0.0f;
	float shakeIntensity = 0.0f;
	bool hasShakeRadius = false;
	float shakeRadius = -1.0f;
	std::vector<std::pair<std::string, std::string> > modelStateFilters;

	// SelfProjectile / GrapplingHook / Disguise / InvisibilityBroadcast
	float firstHeight = 0.0f;
	bool hasFirstHeightMax = false;
	float firstHeightMax = -1e30f;
	float secondHeight = 0.0f;
	bool hasSecondHeightMax = false;
	float secondHeightMax = -1e30f;
	bool hasFirstPercentIndent = false;
	float firstPercentIndentPct = 30.0f;
	bool hasSecondPercentIndent = false;
	float secondPercentIndentPct = 70.0f;
	bool hasRA3FirstPercentIndentRaw = false;
	float ra3FirstPercentIndentRaw = -1.0f;
	bool hasRA3SecondPercentIndentRaw = false;
	float ra3SecondPercentIndentRaw = -1.0f;
	bool hasFlightPathAdjust = false;
	float flightPathAdjustPerSec = 0.0f;
	bool hasRA3FlightPathAdjustRaw = false;
	float ra3FlightPathAdjustRaw = -1.0f;
	bool hasRA3OrientToFlightPath = false;
	bool ra3OrientToFlightPath = true;
	bool noDetonate = false;
	bool detonateCallsKill = false;
	bool hasFriendlyOpacityMin = false;
	float friendlyOpacityMinPct = 50.0f;
	bool hasDisguiseTransition = false;
	uint32_t disguiseTransitionMs = 500;
	bool hasDisguiseRevealTransition = false;
	uint32_t disguiseRevealTransitionMs = 500;
	bool hasRA3DisguiseInstant = false;
	bool ra3DisguiseInstant = true;
	bool onlyOnCollision = false;
	bool hasFinalStuckTime = false;
	uint32_t finalStuckTimeMs = 0;
	float ra3TargetVectorOffset = 0.0f;
	bool ra3TargetOffsetAlongVec = false;
	float pullRate = 50.0f;
	std::string keepAliveFilter;
	bool hasMinBounceDelay = false;
	float minBounceDelaySec = 0.0f;
	bool hasMaxBounceDelay = false;
	float maxBounceDelaySec = 0.0f;
	bool hasBouncePercentage = false;
	float bouncePercentage = 0.0f;
	std::string propDisguise;
	float propScanRadius = 0.0f;
	std::vector<std::pair<int, std::string> > terrainDisguise;
	bool affectsSelf = true;

	// SweepDamage / ShieldSphere / MagneticEffect / PrematureDischarge / KillListener / LoseHealth / SecondaryDamageTracker / SpiderHole
	std::string sweepShape;
	int laserId = 0;
	int streamId = 0;
	bool hasConvergingAngle = false;
	float convergingAngleDeg = 0.0f;
	bool hasAngleRotation = false;
	float angleRotationDeg = 0.0f;
	uint32_t sweepOptions = 0;
	bool hasSweepAngle = false;
	float sweepAngleDeg = 0.0f;
	float rawSpeed = 0.0f;
	float startOffset = 0.0f;
	float radius = 0.0f;
	float length = 0.0f;
	bool hasVelocitySpeed = false;
	float velocitySpeedPerSec = 0.0f;
	float maxRadius = 0.0f;
	float arcDistance = 0.0f;
	bool hasFXTimeout = false;
	uint32_t fxTimeoutMs = 0;
	bool hasSphereUnpackTime = false;
	uint32_t sphereUnpackTimeMs = 0;
	bool hasSphereDuration = false;
	uint32_t sphereDurationMs = 0;
	bool hasSphereScanInterval = false;
	uint32_t sphereScanIntervalMs = 0;
	float sphereExpansionPerSec = 0.0f;
	std::vector<std::string> sphereUnpackStatus;
	std::vector<std::string> sphereActiveStatus;
	bool onlyOnWater = false;
	bool hasFollowTerrain = false;
	bool followTerrain = true;
	bool sweepLocomotorNoWater = false;

	float radiusMin = 10.0f;
	float radiusMax = 40.0f;
	float maxDamage = 0.0f;
	std::vector<std::string> notAbsorbed;
	float shieldSize = 1.0f;
	bool alliesPass = false;
	bool hasRA3DurationSeconds = false;
	float ra3DurationSeconds = -1.0f;
	bool hasRA3ScanFrequency = false;
	float ra3ScanFrequency = -1.0f;
	bool ra3InitiallyActive = false;
	bool yurikoReflect = false;
	std::vector<std::string> minorShieldDamageTypes;

	std::string victimStatus;
	std::string scalableDrawModuleId;
	bool hasRA3MinPull = false;
	float ra3MinPull = 4.0f;
	bool hasRA3MaxPull = false;
	float ra3MaxPull = 20.0f;
	bool hasMinFraction = false;
	float minFractionPct = 10.0f;
	std::vector<std::pair<std::string, std::string> > killEntries;
	float damagePerSecond = 100.0f;
	std::string deathType;
	bool hasRA3HealthTrigger = false;
	float ra3HealthTrigger = 0.1f;

	struct SecondaryDamageEffectSpec
	{
		float fraction = 1.0f;
		std::string modifier;
		bool disable = false;
		bool armor = false;
		bool cancel = false;
		bool die = false;
	};
	float dissipateAmount = 0.0f;
	bool hasMaxDamageClamp = false;
	float maxDamageClampPct = 125.0f;
	std::vector<SecondaryDamageEffectSpec> sdtEffects;
	float tintColor[3] = {1.0f, 1.0f, 1.0f};
	bool hasScanFrequency = false;
	uint32_t scanFrequencyMs = 0;
};

struct BinaryCC3ModuleSpec
{
	enum SubKind
	{
		CC3_CAPTURE,
		CC3_CREATE_AND_ENTER,
		CC3_MOVE_AND_EVACUATE,
		CC3_DISPATCH,
		CC3_HORDE_DISPATCH,
		CC3_TIBERIUM_FIELD,
		CC3_DISTRIBUTED_MONEY,
		CC3_FIND_COVER,
		CC3_SUPPRESSION,
		CC3_TEMPORARY_OWNER,
		CC3_INVISIBILITY_UPDATE,
		CC3_STRUCTURE_COLLAPSE,
		CC3_GETTING_BUILT,
		CC3_KEEP_OBJECT_DIE,
		CC3_INITIATE_REPAIR_DIE,
		CC3_GATHER_SLAVES_UPDATE,
		CC3_COMPOSITE_STRUCTURE_INFO,
		CC3_REBUILD_HOLE,
		CC3_FLAMMABLE_UPDATE,
		CC3_AI_SPECIAL_POWER_UPDATE,
		CC3_WALL_HUB,
		CC3_COMBINED_INFO,
		CC3_DAMAGE_STATE_LIST,
		CC3_POWER_UPDATE,
		CC3_TIBERIUM_GROWTH_MOD,
		CC3_CLUSTER_BOMB,
		CC3_RANDOM_MODEL_COND,
		CC3_STORE_PURCHASED_UPGRADE,
		CC3_AREA_RESTRICT_POWER,
		CC3_RESTRICT_POWER,
		CC3_BEAM_TARGET,
		CC3_LARGE_GROUP_AUDIO,
		CC3_TIBERIUM_FIELD_BEHAVIOR,
		CC3_TIBERIUM_CRYSTAL_BEHAVIOR,
		CC3_TEMP_DEFECT,
		CC3_SPAWN_HORDE_MEMBER,
		CC3_SALVAGER_INFO,
		KW_TIBERIUM_FIELD_MOD,
		KW_FLOOD_UPDATE
	};
	SubKind subKind = CC3_CAPTURE;

	BinarySpecialPowerBaseSpec spBase;

	// CC3CaptureBehavior
	uint32_t grantMoney = 0;
	bool grantMoneyOneTime = false;
	std::string slavedCaptureObject;

	// CC3CombineUpdate & CC3TemporaryOwnerSpecialPower
	std::string specialPowerTemplate;
	std::string filter;
	bool hasCloseEnough = false;
	float closeEnough = 20.0f;

	// CC3CreateAndEnterSpecialPower (OCLSpecialPower fields)
	std::vector<std::pair<std::string, std::string> > upgradeOCLs;
	std::string defaultOCL;
	std::string createLocation;
	std::string referenceObject;
	bool adjustPositionToPassable = false;
	std::string ra3DestinationOCL;
	bool hasRA3CreateLocationOffset = false;
	float ra3CreateLocationOffset = 0.0f;
	std::string ra3NearestSecondary;
	bool hasPlace = false;
	int place = -1;

	// CC3DispatchSpecialPower
	struct DispatchPowerSpec
	{
		std::string powerName;
		std::string targetKind; ///< OBJECT, LOCATION, OBJECT_OR_LOCATION, NONE, or empty
		std::string filter;
	};
	std::vector<DispatchPowerSpec> dispatchPowers;
	bool requireAllPowersToFunction = false;

	// CC3TiberiumField & CC3DistributedMoney
	std::string crystal;
	int crystalBoxes = 50;
	int crystalBoxValue = 7;
	int crystalStages = 3;
	bool hasStageTime = false;
	uint32_t stageTimeMs = 30000;
	float radius = 200.0f;
	float fieldResolution = 40.0f;
	float spawnOffset = 0.0f;
	int startingFieldMoney = 0;
	int maxFieldMoney = 0;
	int crystalGrowthRate = 0;
	bool killWhenEmpty = false;
	bool allowStartingGrow = false;

	uint32_t capacity = 0;
	bool hasOnDieSpawnPct = false;
	float onDieSpawnPct = 0.0f;
	std::string redistributeOnDeathType;

	// CC3FindCoverBehavior & CC3SuppressionUpdate
	float coverScanRange = 0.0f;
	std::string coverModifier;
	float suppressability = 0.0f;
	bool hasUpdateDelay = false;
	uint32_t updateDelayMs = 1000;
	bool hasSuppressionDuration = false;
	uint32_t suppressionDurationMs = 3000;
	std::string suppressedModifier;
	std::string forceMoveModifier;
	std::vector<std::string> ignoreSuppressionStatus;
	std::vector<std::string> ignoreSuppressionStatusNames;
	uint32_t ra3UpdateDelayR4 = 15;
	uint32_t ra3SuppressionDurationR4 = 45;
	std::string ra3SuppressedModifier;

	// RA3TemporaryOwnerSpecialPower
	std::vector<std::string> slaveStatus;

	// RA3TemporarilyDefectUpdate / CC3TemporarilyDefectUpdate
	uint32_t defectionFrameCount = 0;

	// CC3SalvagerInfo (KW 1.02)
	float salvageRadius = 200.0f;
	float percentageOfBountyRecycled = 1.0f;
	bool useBountyNotUnitCost = false;

	// CC3SpawnHordeMemberSpecialPower (KW 1.02)
	bool allowBackwardsReformMovement = true;
	struct SpawnHordeEntrySpec
	{
		std::string objectName;
		uint32_t count = 0;
		std::string grantUpgrade;
		std::string spawnFX;
		bool hasOffset = false;
		float offsetX = 0.0f;
		float offsetY = 0.0f;
		bool nextSpot = false;
	};
	std::vector<SpawnHordeEntrySpec> spawnHordeEntries;

	// CC3TiberiumFieldModBehavior (KW 1.02)
	bool hasDieMux = false;
	BinaryDieMuxSpec dieMux;
	std::vector<std::string> tibFieldModStatus;
	std::vector<std::string> tibFieldModModelCondition;

	// CC3FloodUpdate (KW 1.02)
	struct FloodMemberSpec
	{
		std::string unitType;
		float speed = 0.0f;
		float cp[4][3] = {};
	};
	float angleOfFlow = 0.0f;
	bool isDirectionRelative = false;
	std::vector<FloodMemberSpec> floodMembers;

	// CC3HordeDispatchSpecialPower (KW 1.02)
	uint32_t maxMembersToDispatchTo = 99;

	// RA3InvisibilityUpdate & CC3InvisibilityUpdate
	std::string invisTemplate;
	float invisUpdatePeriodSec = 1.0f;
	float invisInverseRange = 0.0f;
	std::vector<std::string> invisOptions;
	float invisBroadcastRange = 0.0f;
	bool hasInvisOpacityMin = false;
	float invisOpacityMinPct = 40.0f;
	bool hasInvisOpacityMax = false;
	float invisOpacityMaxPct = 100.0f;
	bool hasInvisBroadcastFilter = false;
	std::string invisBroadcastFilter;
	std::vector<std::string> invisRequiresUpgrades;
	std::string invisNuggetName;
	bool hasInvisForbiddenConditions = false;
	std::vector<std::string> invisForbiddenConditions;
	std::vector<std::string> invisForbiddenConditionExceptions;
	std::vector<std::string> invisForbiddenWeaponSets;
	bool hasInvisForbiddenStatus = false;
	std::vector<std::string> invisForbiddenStatus;
	bool hasInvisHintDetectableStates = false;
	std::vector<std::string> invisHintDetectableStates;
	std::string invisEnteringStealthFX;
	std::string invisLeavingStealthFX;
	float invisNoStealthForAttackWindow = 0.0f;
	float invisCamouflageDetectorOverride = -1.0f;
	std::string invisType;
	std::vector<std::string> invisNuggetOptions;

	// CC3StructureCollapseUpdate
	struct SCPhaseListEntry
	{
		std::string phase;
		std::vector<std::string> names;
	};
	uint32_t scMinCollapseDelay = 0;
	uint32_t scMaxCollapseDelay = 0;
	uint32_t scMinBurstDelay = 9999;
	uint32_t scMaxBurstDelay = 0;
	int scBigBurstFrequency = 0;
	float scCollapseDamping = 0.0f;
	float scMaxShudder = 0.0f;
	float scCollapseHeight = 0.0f;
	std::string scCrushingWeapon;
	std::vector<SCPhaseListEntry> scOCLPhases;
	std::vector<SCPhaseListEntry> scFXPhases;
	bool scHasDieMux = false;
	BinaryDieMuxSpec scDieMux;
	bool scDestroyObjectWhenDone = false;

	// CC3GettingBuiltBehavior
	std::string gbWorkerTemplate;
	std::string gbEvilWorkerTemplate;
	float gbSpawnTimerSec = -1.0f;
	std::string gbHealWeapon;
	float gbRebuildTimeSec = 0.0f;
	float gbDisallowRebuildRange = 0.0f;
	bool gbHasRebuildCostPct = false;
	float gbRebuildCostPct[4] = {0.5f, 0.5f, 0.5f, 0.5f};
	std::string gbSelfBuildingLoop;
	std::string gbSelfRepairFromDamageLoop;
	std::string gbSelfRepairFromRubbleLoop;
	bool gbHasDisallowRebuildFilter = false;
	std::string gbDisallowRebuildFilter;
	bool gbTestFaction = false;
	bool gbRebuildWhenDead = false;
	bool gbUseSpawnTimerWithoutWorker = false;

	// RA3KeepObjectDie & CC3KeepObjectDie
	float kodCollapsingTimeSec = 0.0f;
	bool kodStayOnRadar = false;
	BinaryDieMuxSpec kodDieMux;

	// RA3InitiateRepairDie & CC3InitiateRepairDie
	bool irdHasDieMux = false;
	BinaryDieMuxSpec irdDieMux;
	float irdDelayTimeSec = 0.0f;
	std::string irdMasterDeadDieFX;
	bool irdRepairInstant = false;
	std::string irdInstantRepairMC;
	float irdInstantRepairAnimSec = 0.0f;

	// RA3GatherSlavesUpdate & CC3GatherSlavesUpdate
	std::string gsuSlaveTemplate;
	float gsuRadius = 0.0f;
	uint32_t gsuAmount = 0;

	// RA3CompositeStructureInfoModule & CC3CompositeStructureInfoModule
	std::string csiThingTemplate;
	uint32_t csiCount = 0;
	float csiBuildableDistance = 0.0f;
	bool csiHasConnectionShadow = false;

	// CC3RebuildHoleBehavior
	std::string rhWorkerTemplate;
	float rhWorkerRespawnDelaySec = 0.0f;
	bool rhHasHealthRegenPct = false;
	float rhHealthRegenPct = 0.0f;

	// CC3FlammableUpdate
	float flamBurnedDelaySec = 0.0f;
	float flamAflameDurationSec = 0.0f;
	int flamAflameDamageAmount = 0;
	float flamAflameDamageDelaySec = 0.0f;
	std::string flamBurningSound;
	float flamDamageLimit = 20.0f;
	float flamDamageExpirationSec = 10.0f;
	float flamRunToWaterDepth = 0.0f;
	float flamRunToWaterRadius = 200.0f;
	float flamRunToWaterIncrement = 60.0f;
	bool flamAnyDamageType = true;
	std::string flamDamageType;
	std::string flamFireFXBone;
	std::string flamFireFX;
	std::string flamCustomAnim;
	uint32_t flamCustomAnimFrames = 0;
	bool flamSetBurnedStatus = true;
	bool flamSwapModelAflame = false;
	bool flamSwapModelQuenched = false;
	bool flamSwapTexAflame = false;
	bool flamSwapTexQuenched = false;
	bool flamBurnContained = false;
	bool flamRunToWater = false;

	// CC3AISpecialPowerUpdate
	std::string aispCommandButton;
	std::string aispSecondaryCommandButton;
	int aispType = 0;
	float aispRadius = -1.0f;
	float aispReinforceDistance = 0.0f;
	std::string aispSpellMakesStructure;
	std::string aispSpecificUnit;
	std::vector<std::string> aispUnitKindOf;
	std::vector<std::string> aispAllyInclude;
	std::vector<std::string> aispAllyExclude;
	std::vector<std::string> aispEnemyInclude;
	std::vector<std::string> aispEnemyExclude;
	int aispMinimumCutoff = 0;
	float aispUpdateTimeSec = 1.0f;
	int aispMaxFrequency = 0;
	bool aispRandomizeTarget = false;

	// RA3WallHubBehavior & CC3WallHubBehavior
	std::string whHubCap;
	std::string whDefaultSeg;
	std::string whCliffCap;
	std::string whShoreCap;
	std::string whBorderCap;
	std::string whElevatedSeg;
	float whBuilderRadius = 0.0f;
	float whMaxBuildoutDist = 0.0f;
	uint32_t whOptions = 0;
	int whStaggeredFactor = 0;
	std::vector<std::string> whSegmentPattern;

	// RA3CombinedInfoModule & CC3CombinedInfoModule
	std::string ciDockingBone;

	// RA3DamageStateList & CC3DamageStateList
	struct DamageStateEntrySpec
	{
		float minHealth = 0.0f;
		float maxHealth = 1.0f;
		std::vector<std::string> statuses;
		std::vector<std::string> modelConds;
	};
	std::vector<DamageStateEntrySpec> dslEntries;

	// RA3PowerUpdate & CC3PowerUpdate
	float puUpdatePeriodSec = 1.0f;
	float puReloadTimeSec = 0.0f;
	float puDurationSec = 0.0f;
	int puType = 1;

	// RA3TiberiumGrowthModBehavior & CC3TiberiumGrowthModBehavior
	float tgmGreenMult = 1.0f;
	float tgmBlueMult = 1.0f;
	bool tgmHasDieMux = false;
	BinaryDieMuxSpec tgmDieMux;

	// RA3ClusterBombUpdate & CC3ClusterBombUpdate
	std::string cbWeapon;
	std::string cbInitialWeapon;
	float cbRadius = 0.0f;
	int cbNumBomblets = 0;
	float cbMinDelaySec = 0.0f;
	float cbMaxDelaySec = 0.0f;
	std::string cbBombletFX;

	// RA3RandomModelCondition & CC3RandomModelCondition
	std::vector<std::vector<std::string> > rmcConditionSets;

	// RA3StorePurchasedUpgradeBehavior & CC3StorePurchasedUpgradeBehavior
	uint32_t spuMaxPlayerUpgrades = 0;

	// RA3AreaRestrictSpecialPowerBehavior & RA3RestrictSpecialPowerBehavior
	int rspRestrictionType = 0;
	std::string rspAreaName;
	std::string rspDependentObject;
	std::vector<float> rspDependentRadii;
	bool rspConsiderSpecialPowerRadius = false;

	// CC3LargeGroupAudioUpdate
	int lgaFramesMin = 3;
	int lgaFramesVar = 2;
	int lgaUnitWeight = 1;
	std::vector<uint32_t> lgaKeys;

	// RA3TiberiumFieldBehavior & CC3TiberiumFieldBehavior
	std::string tfbThingToSpawn;
	float tfbRadius = 0.0f;
	int tfbFieldResolution = 40;
	int tfbMaxFieldMoney = 0;
	int tfbStartingFieldMoney = 0;
	float tfbSpawnOffset = 0.0f;
	float tfbClusterScaleFactor = 1.0f;
	float tfbClusterPowerFactor = 1.0f;
	int tfbCrystalGrowthRate = 0;
	uint32_t tfbLifetimeFieldMoney = 0;
	bool tfbKillWhenEmpty = false;
	bool tfbAllowStartingGrow = false;
	float tfbDamageUpdateFreqSec = 1.0f;
	float tfbHealUpdateFreqSec = 1.0f;
	float tfbDamageRadiusAdd = 30.0f;
	float tfbHealRadiusAdd = 30.0f;
	std::string tfbDamageFilter;
	std::string tfbHealFilter;

	// RA3TiberiumCrystalBehavior & CC3TiberiumCrystalBehavior
	uint32_t tcbNumBoxes = 0;
	uint32_t tcbValuePerBox = 0;
	uint32_t tcbGrowthStages = 1;
	float tcbTimeBetweenStages = 5.0f;
	float tcbGrowthTimePerStage = 3.0f;
	bool tcbHasRadarColor = false;
	int tcbRadarR = 0, tcbRadarG = 0, tcbRadarB = 0, tcbRadarA = 255;
};

struct BinaryStageD1AndMiscSpec
{
	enum SubKind
	{
		SD1_GRANT_UPGRADE_CREATE,
		SD1_UPGRADE_DIE,
		SD1_RA3_MINEFIELD,
		SD1_STRUCTURE_PLACEMENT,
		SD1_FREEFALL_UPDATE,
		SD1_HEIGHT_DIE_UPDATE,
		SD1_REPLACE_DRAW_MODULE,
		SD1_SWITCH_LOCOMOTOR_UPDATE,
		SD1_TIMED_OPACITY_UPDATE,
		SD1_SP_ASSIST_RESPONSE,
		SD1_DYNAMICS_UPDATE,
		SD1_PLAYER_POWER_MANAGER,
		SD1_LUA_EVENT_LIST,
		SD1_BUILDING_BEHAVIOR,
		SD1_TRACK_DAMAGE,
		SD1_INVISIBILITY_BEHAVIOR
	};
	SubKind subKind = SD1_GRANT_UPGRADE_CREATE;
	BinaryDieMuxSpec dieMux;
	bool hasDieMux = false;
	std::string strA;
	std::string strB;
	std::string strC;
	std::string strD;
	std::vector<std::string> listA;
	std::vector<std::string> listB;
	float f0 = 0.0f;
	float f1 = 0.0f;
	float f2 = 0.0f;
	float f3 = 0.0f;
	float f4 = 0.0f;
	float f5 = 0.0f;
	int i0 = 0;
	int i1 = 0;
	int i2 = 0;
	int i3 = 0;
	int i4 = 0;
	uint32_t u0 = 0;
	uint32_t u1 = 0;
	bool b0 = false;
	bool b1 = false;
	bool b2 = false;
	bool hasF0 = false;
	bool hasF1 = false;
	bool hasU0 = false;
};

struct BinaryKWMetaModuleSpec
{
	enum SubKind
	{
		KW_MOD_LIFETIME_TURNS = 0,
		KW_MOD_STRAT_BUTTON_INFO = 1,
		KW_MOD_UPGRADE_AURA = 2
	};
	SubKind subKind = KW_MOD_LIFETIME_TURNS;
	int lifeTimeTurns = 1;

	struct PowerSpec
	{
		std::string image;
		std::string title;
		std::string description;
		std::string typeDescription;
		int metaGameOp = -1;
	};
	std::string metaGameDescription;
	std::string metaGameTypeDescription;
	std::vector<PowerSpec> powers;

	struct AuraSpec
	{
		float radius = 0.0f;
		std::vector<std::string> statusToSet;
		std::vector<std::string> statusToClear;
		std::string filter;
		std::vector<std::string> upgrades;
	};
	std::vector<AuraSpec> auras;
};

struct BinaryModuleSpec
{
	enum Kind
	{
		MOD_BODY,
		MOD_EMPTY,
		MOD_DUMB_PROJECTILE,
		MOD_RA3_PROJECTILE_UPDATE,
		MOD_RA3_BEZIER_PROJECTILE,
		MOD_PHYSICS,
		MOD_RA3_PHYSICS_BEHAVIOR,
		MOD_DIE_MUX_ONLY,
		MOD_FXLIST_DIE,
		MOD_RA3_FXLIST_BEHAVIOR,
		MOD_RA3_SQUISH_COLLIDE,
		MOD_LIFETIME,
		MOD_FIRE_WEAPON_COLLIDE,
		MOD_FIRE_WEAPON_WHEN_DEAD,
		MOD_WEAPONSET_UPGRADE,
		MOD_RA3_WEAPONSET_UPDATE,
		MOD_INVISIBILITY_STEALTH,
		MOD_AUDIO_LOOP_CLIENT,
		MOD_LARGE_GROUP_AUDIO_CLIENT,
		MOD_ANIM_SOUND_CLIENT,
		MOD_SOUND_SELECTOR_CLIENT,
		MOD_EVA_ANNOUNCE_CLIENT,
		MOD_AI_UPDATE,
		MOD_CONSTRUCTION_QUEUE,
		MOD_STRUCTURE_UNPACK,
		MOD_STRUCTURE_SELL,
		MOD_PRODUCTION_UPDATE,
		MOD_QUEUE_EXIT,
		MOD_PARKING_PLACE,
		MOD_DOCK_UPDATE,
		MOD_AUTO_DEPOSIT,
		MOD_ATTR_MOD_POOL,
		MOD_WEAPON_STATUSES,
		MOD_STANCES,
		MOD_UPGRADE_FAMILY,
		MOD_CREATE_OBJECT_DIE,
		MOD_AUTO_HEAL,
		MOD_SPAWN_BEHAVIOR,
		MOD_CHRONO_POWER,
		MOD_TOGGLE_ABILITY,
		MOD_SPECIAL_ABILITY_UPDATE,
		MOD_SPECIAL_POWER_MODULE,
		MOD_CONTAIN_FAMILY,
		MOD_SLOWDEATH_AND_STRUCT_FAMILY,
		MOD_PART5_AND_CRATE_FAMILY,
		MOD_RA3_POWER_DRONE_INTEL_FAMILY,
		MOD_RA3_COMBAT_ABILITY_FAMILY,
		MOD_CC3_FAMILY,
		MOD_STAGE_D1_AND_MISC,
		MOD_KW_METAGAME,
		MOD_INI_SNIPPET
	};
	Kind kind = MOD_EMPTY;
	int moduleType = 0; ///< 0 = MODULETYPE_BEHAVIOR, 1 = MODULETYPE_DRAW, 2 = MODULETYPE_CLIENT_UPDATE
	std::string className;
	std::string moduleTag;
	BinaryBodyModuleSpec body;
	BinaryDumbProjectileSpec dumbProjectile;
	BinaryRA3ProjectileUpdateSpec ra3Projectile;
	BinaryPhysicsSpec physics;
	BinaryDieMuxSpec dieMux;
	BinaryFXListDieSpec fxListDie;
	BinaryRA3SquishCollideSpec squishCollide;
	BinaryLifetimeSpec lifetime;
	BinaryFireWeaponCollideSpec fireWeaponCollide;
	BinaryFireWeaponWhenDeadSpec fireWeaponWhenDead;
	BinaryWeaponSetUpgradeSpec weaponSetUpgrade;
	BinaryInvisibilityStealthSpec invisStealth;
	std::shared_ptr<void> ext; ///< typed Stage 2D Binary*Spec allocated only for its Kind
	std::string iniSnippet;
};

struct BinaryPrerequisiteSpec
{
	enum Kind
	{
		PREREQ_OBJECT,
		PREREQ_ANY_OBJECT,
		PREREQ_DEP_FILTER_ONLY,
		PREREQ_UPGRADE,
		PREREQ_FORBIDDEN_UPGRADE,
		PREREQ_DEP_FORBIDDEN_CONDITIONS,
		PREREQ_DEP_REQUIRED_CONDITIONS_ANY,
		PREREQ_DEP_REQUIRED_STATUS_ANY
	};
	Kind kind = PREREQ_OBJECT;
	std::vector<std::string> names;
	std::string depObjectFilter;
};

struct BinaryArmorSetSpec
{
	std::vector<std::string> conditions;
	std::string armorName;
	uint32_t ra3DamageFX = 0;
};

struct BinaryWeaponSlotEntrySpec
{
	int ordering = 0;
	std::string weaponName;
	std::string upgradeName;
	std::vector<std::string> requiredStatuses;
	std::vector<std::string> forbiddenStatuses;
};

struct BinaryWeaponSlotSpec
{
	int slotId = 0;
	bool isTurret = false;
	bool interleaved = false;
	int criteria = 0;
	int maxEngineSlots = 3;
	bool slotChoice = true;
	bool checkCombined = false;
	std::vector<BinaryWeaponSlotEntrySpec> entries;
};

struct BinaryWeaponSetSpec
{
	std::vector<std::string> conditions;
	std::string weapons[12];
	bool hasSlotOf[12] = {};
	int slotId[12] = {};
	bool isHardpoint[12] = {};
	std::vector<std::string> independentSlots;
	bool hasSlotGroups = false;
	std::vector<int> slotGroups;
	std::vector<int> slotCriteria;
	bool noInterleavedFiring = false;
};

struct BinaryLocomotorSetSpec
{
	std::string setName;
	std::vector<std::string> locomotorNames;
};

struct BinaryRA3LocomotorSetEntrySpec
{
	std::string locomotorName;
	float speed = 30.0f;
	float gravityMult = 1.0f;
};

struct BinaryRA3LocomotorSetSpec
{
	std::string setName;
	std::vector<BinaryRA3LocomotorSetEntrySpec> entries;
};

struct BinaryExtraCrushSpec
{
	int crusher = 0;
	int crushable = 127;
	std::vector<std::string> conditions;
	std::string filter;
};

struct BinaryExtraCrushDelaySpec
{
	int delayMs = 0;
	float deceleratePct = -1.0f;
	std::string filter;
};

struct BinaryGeometryShapeSpec
{
	std::string type; ///< "SPHERE", "CYLINDER", "BOX"
	float height = 10.0f;
	float majorRadius = 10.0f;
	float minorRadius = 10.0f;
	float x = 0.0f, y = 0.0f, z = 0.0f;
	std::string name;
};

struct BinaryFreefallSpec
{
	bool has = false;
	float initialVelocity = 0.0f;
	float acceleration = 1.0f;
	float terminalVelocity = 15.0f;
	std::vector<std::string> conditions;
};

struct BinaryObjectItem
{
	std::string name;
	std::shared_ptr<BinaryBuildabilitySpec> buildability;	///< none: it is not put down and has no area
	std::string displayNameLabel;

	std::vector<BinaryDrawModuleSpec> draws;
	std::vector<std::pair<std::string, std::string> > audioFields;
	std::vector<std::pair<std::string, std::string> > perUnitSounds;
	std::vector<std::pair<std::string, std::string> > perUnitFX;

	std::vector<std::string> kindOfNames;
	std::vector<std::string> ra3KindOfNames;
	std::string editorSorting;

	bool hasCrushLevels = false;
	int crusherLevel = 0;
	int crushableLevel = 255;
	bool ra3CrushAllies = false;
	std::string ra3CrushWeapon;
	bool ra3CrushWhileStationary = false;
	bool hasRA3MinCrushVelocity = false;
	float ra3MinCrushVelocity = 0.01f;
	bool hasRA3CrushKillDelay = false;
	int ra3CrushKillDelayMs = -1;
	bool hasRA3CrushDirectionCheck = false;
	bool ra3CrushDirectionCheck = true;
	bool hasRA3VehicleStyleCrush = false;
	bool ra3VehicleStyleCrush = false;
	bool ra3AllowAllyCrush = false;
	bool ra3CannotCrushTarget = false;
	bool ra3CrushAircraftWhileStationary = false;
	bool ra3ShouldSquishOnCollide = false;
	bool ra3DecelerateForAllCollides = false;
	std::vector<BinaryExtraCrushDelaySpec> ra3ExtraCrushDelays;
	std::vector<BinaryExtraCrushSpec> ra3ExtraCrush;

	bool hasBuildTime = false;
	float buildTime = 1.0f;
	bool hasBuildCost = false;
	int buildCost = 0;
	std::string commandSet;

	uint32_t ra3MaxSimultaneousOfType = 0;
	uint32_t ra3RefundValue = 0;
	float ra3JustBuiltTime = 0.0f;
	float kwCaptureTime = 0.0f;
	bool ra3HasObjectStatuses = false;
	std::vector<std::string> ra3WeaponStatusSlots;
	std::vector<std::string> ra3InitialStatuses;
	std::vector<std::string> ra3Rules4Statuses;
	std::vector<std::string> ra3EquivalentTo;

	bool hasPlacementViewAngle = false;
	float placementViewAngleDeg = 0.0f;
	std::string ra3QueueType;
	std::string ra3ButtonImage;
	std::string ra3Portrait;
	bool hasRA3SubGroupPriority = false;
	int ra3SubGroupPriority = 500;
	bool hasRA3PathPriority = false;
	int ra3PathPriority = 25;
	int ra3UnitCategory = -1;
	int ra3WeaponCategory = -1;
	bool hasScale = false;
	float scale = 1.0f;
	bool hasInstanceScaleFuzziness = false;
	float instanceScaleFuzziness = 0.0f;
	std::string ra3UnitIntroVideo;
	std::string ra3UnitIntroAudio;
	std::string radarPriority;
	bool hasTransportSlotCount = false;
	int transportSlotCount = 0;

	bool hasVeterancy = false;
	int experienceValue[4] = {};
	int experienceRequired[4] = {};
	bool isTrainable = false;

	std::vector<BinaryPrerequisiteSpec> prerequisites;
	int energyProduction = 0;
	int energyBonus = 0;
	bool hasVisionRange = false;
	float visionRange = 0.0f;
	bool hasShroudClearingRange = false;
	float shroudClearingRange = -1.0f;
	bool hasRA3VisionScanMultiplier = false;
	float ra3VisionScanMultiplier = 1.0f;
	float ra3ShroudClearingHeight = 50.0f;
	bool hasRA3ReinvisibilityDelay = false;
	float ra3ReinvisibilityDelay = 0.5f;
	float ra3FiredRecentlySec = 2.0f;		// HasFiredRecentlyTime

	std::vector<BinaryArmorSetSpec> armorSets;
	std::vector<BinaryWeaponSlotSpec> ra3WeaponSlots;
	std::vector<BinaryWeaponSetSpec> weaponSets;

	std::vector<BinaryModuleSpec> modules;
	int bindLocomotorsAfterModuleIndex = -1;
	std::vector<BinaryLocomotorSetSpec> locomotorSets;
	std::vector<BinaryRA3LocomotorSetSpec> ra3LocomotorSets;

	bool hasGeometry = false;
	bool isProjectileRawSphere = false;
	std::string geometryType; ///< "SPHERE", "CYLINDER", "BOX"
	bool geometryIsSmall = false;
	float geometryMajorRadius = 1.0f;
	float geometryMinorRadius = 1.0f;
	float geometryHeight = 1.0f;
	std::vector<BinaryGeometryShapeSpec> ra3Shapes;
	struct ContactPt { float x = 0.0f, y = 0.0f, z = 0.0f; };
	std::vector<ContactPt> ra3ContactPoints;
	float ra3HighestOwnPoint = 0.0f;		///< the z of the highest ContactPoint the data itself has (98C300); none: 0
	/// each Shape of the data, the inactive too (747810 draws among all); points: it has a ContactPointGeneration (98C300)
	struct AimShape { float x = 0.0f, y = 0.0f, z = 0.0f, height = 0.0f; bool active = true, points = false; };
	std::vector<AimShape> ra3AimShapes;
	bool hasRA3HealthBoxHeight = false;
	float ra3HealthBoxHeight = -1.0f;
	bool hasRA3HealthBoxOffset = false;
	float ra3HealthBoxOffset = 10.0f;

	std::vector<std::pair<std::string, std::string> > ra3Eva;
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
	std::string fxListIni;          ///< "FXList ..." blocks: Red Alert 3 FXLists, played by SageFXList nuggets
	std::string upgradeIni;         ///< "Upgrade ..." blocks: the upgrades its modules wait for (R5.7)
	std::string specialPowerIni;    ///< "SpecialPower ..." blocks: its abilities' templates (R5.9)
	std::string commandIni;         ///< "CommandButton ..." and "CommandSet ..." blocks (R6.3), after the objects they name
	std::vector<BinaryUpgradeItem> binaryUpgrades;
	std::vector<BinarySpecialPowerItem> binarySpecialPowers;
	std::vector<BinaryArmorItem> binaryArmors;
	std::vector<BinaryLocomotorItem> binaryLocomotors;
	std::vector<BinaryRA3LocomotorItem> binaryRA3Locomotors;
	std::vector<BinaryFXListItem> binaryFXLists;
	std::vector<BinaryCommandButtonItem> binaryCommandButtons;
	std::vector<BinaryCommandSetItem> binaryCommandSets;
	std::vector<BinaryOCLItem> binaryOCLs;
	std::vector<BinaryWeaponItem> binaryWeapons;
	std::vector<BinaryObjectItem> binaryProjectiles;
	std::vector<BinaryObjectItem> binaryCreatedObjects;
	std::vector<BinaryObjectItem> binaryObjects;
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

/// CustomSageEngine (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) one projectile object alone, as a weapon's ProjectileNugget makes
/// it (the weapons' veteran projectiles, RA3VetProjectile: imported last by RA3Game::prepareMap, the other templates keep their numbers)
bool importProjectile(const Asset &projectile, const ImportOptions &options, std::set<std::string> &done, ImportResult &out);

/// CustomSageEngine (rules 4, E220 12-08, the 10' leftovers 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1) one weapon alone (a computer's power record's
/// SpecialPowerWeapon no object made: the magnetic satellite's; imported last by RA3Game::prepareMap, the other templates keep their numbers)
bool importWeapon(const Asset &weapon, const ImportOptions &options, std::set<std::string> &done, ImportResult &out);

/// What Red Alert 3's data says about a unit, as one JSON object (R5's reference values: cost, health,
/// armor, speed, turn and acceleration times, every weapon with its timing, range, targets and the
/// first damage it reaches). The armor templates it uses are added to `armors` (armorFacts).
std::string unitFacts(const Asset &gameObject, const ImportOptions &options, std::vector<const Asset *> &armors);
/// an armor template as one JSON object: the scalar for each damage type, default, front / side / rear
std::string armorFacts(const Asset &armor);
/// maps a current-game SAGE DamageType integer to the engine DamageType token; sets *outIsStandIn when mapped via stand-in
const char *mapEngineDamageType(int sageDamageType, bool *outIsStandIn = nullptr);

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
