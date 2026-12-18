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
	/// OpenCNC (SAGE 2.0 binary direct bind): populate Upgrade / SpecialPower / Armor / Locomotor descriptors in
	/// ImportResult instead of formatting INI text blocks, so SageBinaryBinder binds TokenObject fields straight into
	/// the engine template stores (false: legacy INI text output for stream_test or GGC_SAGE_INI_IMPORT_OLD=1)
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

struct BinaryWeaponNuggetCheckSpec
{
	enum Kind
	{
		KIND_ATTACK = 0,
		KIND_DAMAGE = 1,
		KIND_PROJECTILE = 2,
		KIND_CONTAINED = 3,
		KIND_ALWAYS = 4,
		KIND_NOT_ATTACK = 5
	};
	Kind kind = KIND_ATTACK;
	std::vector<std::string> upgradeNames;
	std::string filter;
	float amount = 0.0f;
	std::string damageType;
	std::vector<std::pair<float, std::string> > scalars;
	std::string warheadName;
	std::string insideFilter;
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
		EFF_ACTIVATESWEEP
	};
	Type type = EFF_DAMAGE;
	std::vector<std::string> ra3ForbiddenUpgrades;
	bool ra3ForbiddenLeechHeld = false;
	int ra3Switch = 0;
	bool ra3SwitchNew = false;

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
	bool forceFXPosition = false;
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
};

struct BinaryWeaponItem
{
	struct ProjectileEntry
	{
		std::string name;
		float x = 0.0f;
		float y = 0.0f;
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
	std::string projectileObject;
	std::vector<ProjectileEntry> ra3Projectiles;
	std::vector<VetProjectileEntry> ra3VetProjectiles;
	bool projectilesCollideNone = false;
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
	std::vector<std::string> ra3IncompatibleModifiers;
	bool hasRA3HitPercentage = false;
	float ra3HitPercentageFraction = 1.0f;
	bool ra3IgnoresContactPoints = false;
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
	bool ra3AttackNeedsLineOfSight = false;
	bool ra3LineOfSightFlag = false;
	bool ra3IgnoreWallRelationship = false;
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

	std::vector<BinaryWeaponEffectSpec> effects;
	std::vector<BinaryWeaponNuggetCheckSpec> nuggetChecks;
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
	std::vector<std::string> ra3ExemptStatus;
	std::vector<std::string> ra3RequiredStatus;
	std::vector<std::string> ra3UpgradeRequired;
	std::vector<std::string> ra3UpgradeForbidden;
};

struct BinaryUpgradeMuxSpec
{
	std::vector<std::string> triggeredBy;
	std::vector<std::string> conflictsWith;
	bool requiresAllTriggers = false;
	bool ra3Permanent = false;
};

struct BinaryBodyModuleSpec
{
	std::string className;
	std::string moduleTag;
	bool isInactive = false;
	float maxHealth = 100.0f;
	float initialHealth = 100.0f;
	bool ra3PropBody = false;
	bool ra3ProjPropBody = false;
	float ra3ProjMaxHealth = 0.0f;
	float ra3ProjInitialHealth = 0.0f;
	bool isCC3Shield = false;
	float shieldAmount = 0.0f;
	std::string shieldArmor;
	uint32_t shieldRechargeMs = 0;
	std::string shieldActiveModelCondition;
	std::string shieldEnabledFX;
	std::string shieldDepleteFX;
	std::string shieldRechargeEndFX;
	std::string shieldTakeDamageFX;
};

struct BinaryDumbProjectileSpec
{
	float firstHeight = 0.0f;
	float secondHeight = 0.0f;
	bool hasFirstHeightMax = false;
	float firstHeightMax = -1e30f;
	bool hasSecondHeightMax = false;
	float secondHeightMax = -1e30f;
	float firstPercentIndentPct = 30.0f;
	float secondPercentIndentPct = 70.0f;
	bool hasRA3PercentIndentRaw = false;
	float ra3FirstPercentIndentRaw = -1.0f;
	float ra3SecondPercentIndentRaw = -1.0f;
	float flightPathAdjustDistPerSec = 1000.0f;
	bool hasRA3FlightPathAdjustRaw = false;
	float ra3FlightPathAdjustRaw = -1.0f;
	int ra3MaxPathPoints = 0;
	float ra3AccelerationPerSecSq = 0.0f;
	float ra3CurveFlattenMinDist = 0.0f;
	float sidewaysDrift = 0.0f;
	bool pingPongSidewaysDrift = false;
	bool orientToFlightPath = true;
	bool tumbleRandomly = false;
	bool detonateCallsKill = false;
	bool ra3DetonateOnApex = false;
	bool ra3IgnoreContactPoints = false;
	float ra3MaxDistance = 0.0f;
	std::string ra3MaxDistanceFX;
	bool ra3Torpedo = false;
	std::string ra3GroundHitFX;
	bool ra3StraightLine = false;
	bool ra3BombFall = false;
	float ra3BombInitialSpeed = 0.0f;
	float ra3BombAccel = 0.0f;
	float ra3BombTerminal = 0.0f;
	float ra3BombForwardDamping = 1.0f;
	float ra3BombRotSpeed = 0.0f;
	float ra3BombTerminalRot = 0.0f;
	float ra3MinDetonationHeight = 0.0f;
	float ra3MinTargetDistance = 0.0f;
	bool ra3LaunchAtTargetPos = false;
	int ra3UpdateSM = -1;
	float ra3LineMuzzle = 0.0f;
	float ra3LineAccel = 0.0f;
	float ra3LineTerminal = 0.0f;
	float ra3LineMinTarget = 0.0f;
	bool ra3LineAtTarget = false;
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
	int bounceCount = 2;
	std::string groundHitFX;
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
};

struct BinaryFXListDieSpec
{
	std::string deathFXName;
	bool orientToObject = true;
	bool hasDieMux = false;
	BinaryDieMuxSpec dieMux;
};

struct BinaryWeaponSetUpgradeSpec
{
	std::string triggeredBy;
	int index = 0;
};

struct BinaryInvisibilityStealthSpec
{
	float ra3ReinvisibilityDelay = 0.5f;
	bool friendlyOpacityFull = false;
	bool ra3FieldFireStatus = false;
};

struct BinaryModuleSpec
{
	enum Kind
	{
		MOD_BODY,
		MOD_EMPTY,
		MOD_DUMB_PROJECTILE,
		MOD_PHYSICS,
		MOD_DIE_MUX_ONLY,
		MOD_FXLIST_DIE,
		MOD_LIFETIME,
		MOD_FIRE_WEAPON_COLLIDE,
		MOD_FIRE_WEAPON_WHEN_DEAD,
		MOD_WEAPONSET_UPGRADE,
		MOD_INVISIBILITY_STEALTH,
		MOD_INI_SNIPPET
	};
	Kind kind = MOD_EMPTY;
	int moduleType = 0; ///< 0 = MODULETYPE_BEHAVIOR, 1 = MODULETYPE_DRAW, 2 = MODULETYPE_CLIENT_UPDATE
	std::string className;
	std::string moduleTag;
	BinaryBodyModuleSpec body;
	BinaryDumbProjectileSpec dumbProjectile;
	BinaryPhysicsSpec physics;
	BinaryDieMuxSpec dieMux;
	BinaryFXListDieSpec fxListDie;
	BinaryLifetimeSpec lifetime;
	BinaryFireWeaponCollideSpec fireWeaponCollide;
	BinaryFireWeaponWhenDeadSpec fireWeaponWhenDead;
	BinaryWeaponSetUpgradeSpec weaponSetUpgrade;
	BinaryInvisibilityStealthSpec invisStealth;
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
	std::string displayNameLabel;

	std::vector<BinaryDrawModuleSpec> draws;
	std::vector<std::pair<std::string, std::string> > audioFields;
	std::vector<std::pair<std::string, std::string> > perUnitSounds;
	std::vector<std::pair<std::string, std::string> > perUnitFX;

	std::vector<std::string> kindOfNames;
	bool hasRA3KindOf = false;
	std::vector<std::string> ra3KindOfNames;
	std::vector<std::string> ra3KindOfExtraNames;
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
	bool ra3ConsumeStoreItem = false;
	bool ra3StoreTemplateID = false;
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
	int ra3ExperienceLevels = 0;
	int ra3StartExperience = 0;

	std::vector<BinaryPrerequisiteSpec> prerequisites;
	int energyProduction = 0;
	int energyBonus = 0;
	bool hasVisionRange = false;
	float visionRange = 0.0f;
	bool hasShroudClearingRange = false;
	float shroudClearingRange = -1.0f;
	bool hasRA3VisionScanMultiplier = false;
	float ra3VisionScanMultiplier = 1.0f;

	std::vector<BinaryArmorSetSpec> armorSets;
	std::vector<BinaryWeaponSlotSpec> ra3WeaponSlots;
	std::vector<BinaryWeaponSetSpec> weaponSets;

	std::vector<BinaryModuleSpec> modules;
	int bindLocomotorsAfterModuleIndex = -1;
	std::vector<BinaryLocomotorSetSpec> locomotorSets;
	BinaryFreefallSpec freefall;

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
	bool hasRA3HealthBoxHeight = false;
	float ra3HealthBoxHeight = -1.0f;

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
	std::string fxListIni;          ///< "FXList ..." blocks: Red Alert 3 FXLists, played by RA3FXList nuggets
	std::string upgradeIni;         ///< "Upgrade ..." blocks: the upgrades its modules wait for (R5.7)
	std::string specialPowerIni;    ///< "SpecialPower ..." blocks: its abilities' templates (R5.9)
	std::string commandIni;         ///< "CommandButton ..." and "CommandSet ..." blocks (R6.3), after the objects they name
	std::vector<BinaryUpgradeItem> binaryUpgrades;
	std::vector<BinarySpecialPowerItem> binarySpecialPowers;
	std::vector<BinaryArmorItem> binaryArmors;
	std::vector<BinaryLocomotorItem> binaryLocomotors;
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
