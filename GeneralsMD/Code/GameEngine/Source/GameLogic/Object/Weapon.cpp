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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Weapon.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Weapon descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"

#define DEFINE_DEATH_NAMES
#define DEFINE_WEAPONBONUSCONDITION_NAMES
#define DEFINE_WEAPONBONUSFIELD_NAMES
#define DEFINE_WEAPONCOLLIDEMASK_NAMES
#define DEFINE_WEAPONAFFECTSMASK_NAMES
#define DEFINE_WEAPONRELOAD_NAMES
#define DEFINE_WEAPONPREFIRE_NAMES

#include "Common/crc.h"
#include "GameLogic/WeaponEffect.h"
#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/INI.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/RA3FXList/RA3FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"

#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"    // OpenCNC (rules 4, E253 12-14, MAGNET_MARK_WEAPON: ra3StickyOn)
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/LaserUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/SpecialPowerCompletionDie.h"
#include "GameLogic/Module/AssaultTransportAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/TurretAI.h"	// (E267 12-16: ra3RequestHeld asks the slot's own turret)
#include "GameLogic/RA3PushGame.h"	// OpenCNC (E145 12-04, WPN-1: RA3Push::stillMoving)
#include "GameLogic/Module/AssistedTargetingUpdate.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3ChargeWeaponUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, E103: a reload's status 15)
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>	// OpenCNC (rules 4, E222 12-12, 10'-b E205-DDI: RA3MemXfer)
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

#define RATIONALIZE_ATTACK_RANGE
#define ATTACK_RANGE_IS_2D

#ifdef ATTACK_RANGE_IS_2D
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_2D;
#else
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;
#endif


// damage is ALWAYS 3d
const DistanceCalculationType DAMAGE_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;

//-------------------------------------------------------------------------------------------------
static void parsePerVetLevelAsciiString( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	AsciiString* s = (AsciiString*)store;
	VeterancyLevel v = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), TheVeterancyNames);
	s[v] = ini->getNextAsciiString();
}

//-------------------------------------------------------------------------------------------------
static void parseAllVetLevelsAsciiString( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	AsciiString* s = (AsciiString*)store;
	AsciiString a = ini->getNextAsciiString();
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
		s[i] = a;
}

//-------------------------------------------------------------------------------------------------
static void parsePerVetLevelFXList( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const FXList* ConstFXListPtr;
	ConstFXListPtr* s = (ConstFXListPtr*)store;
	VeterancyLevel v = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), TheVeterancyNames);
	const FXList* fx = nullptr;
	INI::parseFXList(ini, nullptr, &fx, nullptr);
	s[v] = fx;
}

//-------------------------------------------------------------------------------------------------
static void parseAllVetLevelsFXList( INI* ini, void* instance, void * store, const void* /*userData*/ )
{
	if (TheGlobalData && TheGlobalData->m_ra3Only && instance != nullptr)
	{
		WeaponTemplate *wt = static_cast<WeaponTemplate *>(instance);
		if (wt->isFireFXStore(store))
		{
			RA3FXListStore::parseRA3FXList(ini, instance, wt->getRA3FireFXStore(), nullptr);
			return;
		}
	}
	typedef const FXList* ConstFXListPtr;
	ConstFXListPtr* s = (ConstFXListPtr*)store;
	const FXList* fx = nullptr;
	INI::parseFXList(ini, nullptr, &fx, nullptr);
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
		s[i] = fx;
}

//-------------------------------------------------------------------------------------------------
static void parsePerVetLevelPSys( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const ParticleSystemTemplate* ConstParticleSystemTemplatePtr;
	ConstParticleSystemTemplatePtr* s = (ConstParticleSystemTemplatePtr*)store;
	VeterancyLevel v = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), TheVeterancyNames);
	ConstParticleSystemTemplatePtr pst = nullptr;
	INI::parseParticleSystemTemplate(ini, nullptr, &pst, nullptr);
	s[v] = pst;
}

//-------------------------------------------------------------------------------------------------
static void parseAllVetLevelsPSys( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const ParticleSystemTemplate* ConstParticleSystemTemplatePtr;
	ConstParticleSystemTemplatePtr* s = (ConstParticleSystemTemplatePtr*)store;
	ConstParticleSystemTemplatePtr pst = nullptr;
	INI::parseParticleSystemTemplate(ini, nullptr, &pst, nullptr);
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
		s[i] = pst;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
WeaponStore *TheWeaponStore = nullptr;					///< the weapon store definition


///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
const FieldParse WeaponTemplate::TheWeaponTemplateFieldParseTable[] =
{

	{ "PrimaryDamage",						INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_primaryDamage) },
	{ "PrimaryDamageRadius",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_primaryDamageRadius) },
	{ "SecondaryDamage",					INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_secondaryDamage) },
	{ "SecondaryDamageRadius",		INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_secondaryDamageRadius) },
	{ "ShockWaveAmount",					INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_shockWaveAmount) },
	{ "ShockWaveRadius",					INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_shockWaveRadius) },
	{ "ShockWaveTaperOff",				INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_shockWaveTaperOff) },
	{ "AttackRange",							INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_attackRange) },
	{ "MinimumAttackRange",				INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_minimumAttackRange) },
	{ "RequestAssistRange",				INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_requestAssistRange) },
	{ "AcceptableAimDelta",				INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_aimDelta) },
	{ "ScatterRadius",						INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_scatterRadius) },
	{ "ScatterTargetScalar",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_scatterTargetScalar) },
	{ "ScatterRadiusVsInfantry",	INI::parseReal,													nullptr,							offsetof( WeaponTemplate, m_infantryInaccuracyDist ) },
	{ "ScatterRadiusVsType",			WeaponTemplate::parseScatterRadiusVsType,	nullptr,							0 },
	{ "DamageType",								DamageTypeFlags::parseSingleBitFromINI,	nullptr,							offsetof(WeaponTemplate, m_damageType) },
	{ "DamageStatusType",					ObjectStatusMaskType::parseSingleBitFromINI,	nullptr,				offsetof(WeaponTemplate, m_damageStatusType) },
	{ "DeathType",								INI::parseIndexList,										TheDeathNames,		offsetof(WeaponTemplate, m_deathType) },
	{ "WeaponSpeed",							INI::parseVelocityReal,									nullptr,							offsetof(WeaponTemplate, m_weaponSpeed) },
	{ "MinWeaponSpeed",						INI::parseVelocityReal,									nullptr,							offsetof(WeaponTemplate, m_minWeaponSpeed) },
	{ "ScaleWeaponSpeed",					INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_isScaleWeaponSpeed) },
	{ "WeaponRecoil",							INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_weaponRecoil) },
	{ "MinTargetPitch",						INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_minTargetPitch) },
	{ "MaxTargetPitch",						INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_maxTargetPitch) },
	{ "RadiusDamageAngle",				INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_radiusDamageAngle) },
	{ "ProjectileObject",					INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_projectileName) },
	{ "FireSound",								INI::parseAudioEventRTS,								nullptr,							offsetof(WeaponTemplate, m_fireSound) },
	{ "FireSoundLoopTime",				INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_fireSoundLoopTime) },
	{ "FireFX",											parseAllVetLevelsFXList,							nullptr,							offsetof(WeaponTemplate, m_fireFXs) },
	{ "ProjectileDetonationFX",			parseAllVetLevelsFXList,							nullptr,							offsetof(WeaponTemplate, m_projectileDetonateFXs) },
	{ "FireOCL",										parseAllVetLevelsAsciiString,					nullptr,							offsetof(WeaponTemplate, m_fireOCLNames) },
	{ "ProjectileDetonationOCL",		parseAllVetLevelsAsciiString,					nullptr,							offsetof(WeaponTemplate, m_projectileDetonationOCLNames) },
	{ "ProjectileExhaust",					parseAllVetLevelsPSys,								nullptr,							offsetof(WeaponTemplate, m_projectileExhausts) },
	{ "VeterancyFireFX",										parsePerVetLevelFXList,				nullptr,							offsetof(WeaponTemplate, m_fireFXs) },
	{ "VeterancyProjectileDetonationFX",		parsePerVetLevelFXList,				nullptr,							offsetof(WeaponTemplate, m_projectileDetonateFXs) },
	{ "VeterancyFireOCL",										parsePerVetLevelAsciiString,	nullptr,							offsetof(WeaponTemplate, m_fireOCLNames) },
	{ "VeterancyProjectileDetonationOCL",		parsePerVetLevelAsciiString,	nullptr,							offsetof(WeaponTemplate, m_projectileDetonationOCLNames) },
	{ "VeterancyProjectileExhaust",					parsePerVetLevelPSys,					nullptr,							offsetof(WeaponTemplate, m_projectileExhausts) },
	{ "ClipSize",									INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_clipSize) },
	{ "ContinuousFireOne",				INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_continuousFireOneShotsNeeded) },
	{ "ContinuousFireTwo",				INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_continuousFireTwoShotsNeeded) },
	{ "ContinuousFireCoast",			INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_continuousFireCoastFrames) },
 	{ "AutoReloadWhenIdle",				INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_autoReloadWhenIdleFrames) },
	{ "ClipReloadTime",						WeaponTemplate::parseClipReloadTime,		nullptr,							0 },
	{ "DelayBetweenShots",				WeaponTemplate::parseShotDelay,					nullptr,							0 },
	{ "Effect",										WeaponTemplate::parseEffect,						nullptr,							0 },
	{ "RA3Nuggets",								INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3NuggetsGiven) },
	{ "RA3MeleeWeapon",						INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3MeleeWeapon) },
	{ "RA3Nugget",								WeaponTemplate::parseRA3Nugget,					nullptr,							0 },
	{ "RA3Projectile",						WeaponTemplate::parseRA3Projectile,			nullptr,							0 },
	{ "RA3VetProjectile",					WeaponTemplate::parseRA3VetProjectile,		nullptr,							0 },	// OpenCNC (rules 4, E204 12-08, 8f-1)
	{ "RA3ScatterIndependently",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ScatterIndependently) },
	{ "RA3ScatterAlways",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ScatterAlways) },
	{ "RA3ProjectileSelfUsesPathfinder",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ProjectileSelfUsesPathfinder) },
	{ "RA3UpdateBarrelConditions",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3UpdateBarrelConditions) },
	{ "RA3FromUprising",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3FromUprising) },
	{ "RA3PreAttackWeapon",	INI::parseAsciiString,	nullptr,	offsetof(WeaponTemplate, m_ra3PreAttackWeaponName) },
	{ "RA3PreferredTargetBone",	INI::parseAsciiString,	nullptr,	offsetof(WeaponTemplate, m_ra3PreferredTargetBone) },
	{ "RA3RequiredFiringStatus",	INI::parseAsciiStringVector,	nullptr,	offsetof(WeaponTemplate, m_ra3RequiredFiringStatuses) },
	{ "RA3ForbiddenFiringStatus",	INI::parseAsciiStringVector,	nullptr,	offsetof(WeaponTemplate, m_ra3ForbiddenFiringStatuses) },
	{ "RA3IgnoreTargetAsObstacle",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3IgnoreTargetAsObstacle) },
	{ "RA3HitPercentage",	INI::parsePercentToReal,	nullptr,	offsetof(WeaponTemplate, m_ra3HitPercentage) },
	{ "RA3IgnoresContactPoints",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3IgnoresContactPoints) },
	{ "RA3PlayTargetDeadEva",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3PlayTargetDeadEva) },
	{ "RA3RevealShroudOnFire",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3RevealShroudOnFire) },
	{ "RA3VirtualDamage",	INI::parseInt,	nullptr,	offsetof(WeaponTemplate, m_ra3VirtualDamage) },
	{ "RA3CheckStatusFlagsInRangeChecks", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_ra3CheckStatusFlagsInRangeChecks) },
	{ "RA3AimDirection", [](INI *ini, void *inst, void *, const void *) {
		WeaponTemplate *wt = static_cast<WeaponTemplate *>(inst);
		INI::parseCoord3D(ini, inst, &wt->m_ra3AimDirection, nullptr);
		wt->m_ra3HasAimDirection = (wt->m_ra3AimDirection.x != 0.0f || wt->m_ra3AimDirection.y != 0.0f || wt->m_ra3AimDirection.z != 0.0f);
	}, nullptr, 0 },
	{ "RA3ProjectileSelf",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ProjectileSelf) },
	{ "RA3HitStoredTarget",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3HitStoredTarget) },
	{ "RA3ScaleRangeByAmmo",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ScaleRangeByAmmo) },
	{ "RA3HitStoredFilter",	WeaponTemplate::parseRA3HitStoredFilter,	nullptr,	0 },
	{ "RA3FireSoundPerClip",			INI::parseAudioEventRTS,	nullptr,	offsetof(WeaponTemplate, m_ra3FireSoundPerClip) },
	{ "RA3FiringDuration",				INI::parseDurationUnsignedInt,	nullptr,	offsetof(WeaponTemplate, m_ra3FiringDuration) },
	{ "RA3Times",									WeaponTemplate::parseRA3Times,	nullptr,	0 },
	{ "RA3PreAttackPer",					INI::parseInt,	nullptr,	offsetof(WeaponTemplate, m_ra3PreAttackPer) },
	{ "RA3FinishAttackOnceStarted",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3FinishAttack) },
	{ "RA3AttackNeedsLineOfSight",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3NeedsLineOfSight) },
	{ "RA3LineOfSightFlag",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3LineOfSightFlag) },	// OpenCNC (E89 11-29)
	{ "RA3IncompatibleModifier",	INI::parseAsciiStringVector,	nullptr,	offsetof(WeaponTemplate, m_ra3IncompatibleModifiers) },	// OpenCNC (E101 11-30)
	{ "RA3IgnoreWallRelationship",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3IgnoreWallRelationship) },	// OpenCNC (r28 B 8.10)
	{ "RA3HoldDuringReload",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3HoldDuringReload) },	// OpenCNC (result-A package 2 A)
	{ "RA3ForceEmptyEntireClip",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ForceEmptyClip) },	// OpenCNC (result-A package 2 B)
	{ "RA3ReloadWhenAttackStops", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_ra3ReloadWhenStops) },	// OpenCNC (E203 12-07, 8c RELOAD_STOPS)
	{ "RA3NotAttractedByMagnets",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3NotAttracted) },	// OpenCNC (E178 12-06, WPN-19)
	{ "RA3CapableOfFollowingWaypoints",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3FollowsWaypoints) },
	{ "RA3ChaseWeapon",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ChaseWeapon) },	// OpenCNC (round 25 B: +304)
	{ "RA3InstantLoadClip",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3InstantLoadClip) },	// OpenCNC (E145 12-04, WPN-3: +319)
	{ "RA3SyncAmmoOnActivate", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_ra3SyncAmmo) },    // OpenCNC (E253 12-14, SYNC_AMMO: Flags bit 1)
	{ "RA3CanFireWhileMoving",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3CanFireWhileMoving) },	// OpenCNC (E145 12-04, WPN-1: +298)
	{ "RA3ReAcquireDetail",	INI::parseInt,	nullptr,	offsetof(WeaponTemplate, m_ra3ReAcquire) },	// OpenCNC (E145 12-04, WPN-2: +180)
	{ "RA3RangeBonusMinHeight",	INI::parseReal,	nullptr,	offsetof(WeaponTemplate, m_ra3RangeBonusMinHeight) },
	{ "RA3RangeBonus",	INI::parseReal,	nullptr,	offsetof(WeaponTemplate, m_ra3RangeBonus) },
	{ "RA3RangeBonusPerFoot",	INI::parseReal,	nullptr,	offsetof(WeaponTemplate, m_ra3RangeBonusPerFoot) },
	{ "RA3RestrictedHeightRange",	INI::parseReal,	nullptr,	offsetof(WeaponTemplate, m_ra3RestrictedHeightRange) },
	{ "RA3UseCenterForRangeCheck",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3UseCenterForRange) },
	{ "RA3ContactWeapon",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3ContactWeapon) },
	{ "RA3FiringLoopSound",				INI::parseAudioEventRTS,	nullptr,	offsetof(WeaponTemplate, m_ra3FiringLoopSound) },
	{ "RA3FiringLoopSoundStopsOnReload",	INI::parseBool,	nullptr,	offsetof(WeaponTemplate, m_ra3FiringLoopSoundStopsOnReload) },
	{ "ShotsPerBarrel",						INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_shotsPerBarrel) },
	{ "DamageDealtAtSelfPosition",INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_damageDealtAtSelfPosition) },
	{ "RadiusDamageAffects",			INI::parseBitString32,	TheWeaponAffectsMaskNames,				offsetof(WeaponTemplate, m_affectsMask) },
	{ "ProjectileCollidesWith",		INI::parseBitString32,	TheWeaponCollideMaskNames,				offsetof(WeaponTemplate, m_collideMask) },
	{ "AntiAirborneVehicle",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_AIRBORNE_VEHICLE,	offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiGround",								INI::parseBitInInt32,										(void*)WEAPON_ANTI_GROUND,						offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiProjectile",						INI::parseBitInInt32,										(void*)WEAPON_ANTI_PROJECTILE,				offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiSmallMissile",					INI::parseBitInInt32,										(void*)WEAPON_ANTI_SMALL_MISSILE,			offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiMine",									INI::parseBitInInt32,										(void*)WEAPON_ANTI_MINE,							offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiParachute",						INI::parseBitInInt32,										(void*)WEAPON_ANTI_PARACHUTE,					offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiAirborneInfantry",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_AIRBORNE_INFANTRY, offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiBallisticMissile",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_BALLISTIC_MISSILE, offsetof(WeaponTemplate, m_antiMask) },
	// OpenCNC: Red Alert 3's target classes (Weapon.h, WEAPON_ANTI_RA3_SURFACE)
	{ "AntiLand",									INI::parseBitInInt32,										(void*)WEAPON_ANTI_LAND,							offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiWater",								INI::parseBitInInt32,										(void*)WEAPON_ANTI_WATER,							offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiSubmerged",						INI::parseBitInInt32,										(void*)WEAPON_ANTI_SUBMERGED,					offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiStructure",						INI::parseBitInInt32,										(void*)WEAPON_ANTI_STRUCTURE,					offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiLiftedGroundUnit",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_LIFTED_GROUND_UNIT, offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiInfantry",							INI::parseBitInInt32,										(void*)WEAPON_ANTI_INFANTRY,					offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiVehicle",							INI::parseBitInInt32,										(void*)WEAPON_ANTI_VEHICLE,						offsetof(WeaponTemplate, m_antiMask) },
	// OpenCNC (R11.2 (3)): Red Alert 3's ForbiddenAntiMask
	{ "ForbiddenAntiAirborneVehicle",	INI::parseBitInInt32,									(void*)WEAPON_ANTI_AIRBORNE_VEHICLE,	offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiAirborneInfantry",	INI::parseBitInInt32,								(void*)WEAPON_ANTI_AIRBORNE_INFANTRY, offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiProjectile",			INI::parseBitInInt32,									(void*)WEAPON_ANTI_PROJECTILE,				offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiSmallMissile",		INI::parseBitInInt32,									(void*)WEAPON_ANTI_SMALL_MISSILE,			offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiMine",						INI::parseBitInInt32,									(void*)WEAPON_ANTI_MINE,							offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiParachute",				INI::parseBitInInt32,									(void*)WEAPON_ANTI_PARACHUTE,					offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiBallisticMissile",	INI::parseBitInInt32,								(void*)WEAPON_ANTI_BALLISTIC_MISSILE, offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiLand",						INI::parseBitInInt32,									(void*)WEAPON_ANTI_LAND,							offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiWater",						INI::parseBitInInt32,									(void*)WEAPON_ANTI_WATER,							offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiSubmerged",				INI::parseBitInInt32,									(void*)WEAPON_ANTI_SUBMERGED,					offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiStructure",				INI::parseBitInInt32,									(void*)WEAPON_ANTI_STRUCTURE,					offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiLiftedGroundUnit",	INI::parseBitInInt32,								(void*)WEAPON_ANTI_LIFTED_GROUND_UNIT, offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiInfantry",				INI::parseBitInInt32,									(void*)WEAPON_ANTI_INFANTRY,					offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "ForbiddenAntiVehicle",					INI::parseBitInInt32,									(void*)WEAPON_ANTI_VEHICLE,						offsetof(WeaponTemplate, m_forbiddenAntiMask) },
	{ "AutoReloadsClip",					INI::parseIndexList,										TheWeaponReloadNames,							offsetof(WeaponTemplate, m_reloadType) },
	{ "ProjectileStreamName",			INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_projectileStreamName) },
	{ "LaserName",								INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_laserName) },
	{ "LaserBoneName",						INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_laserBoneName) },
	{ "WeaponBonus",							WeaponTemplate::parseWeaponBonusSet,		nullptr,							0 },
	{ "HistoricBonusTime",				INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_historicBonusTime) },
	{ "HistoricBonusRadius",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_historicBonusRadius) },
	{ "HistoricBonusCount",				INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_historicBonusCount) },
	{ "HistoricBonusWeapon",			INI::parseWeaponTemplate,								nullptr,							offsetof(WeaponTemplate, m_historicBonusWeapon) },
	{ "LeechRangeWeapon",					INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_leechRangeWeapon) },
	{ "ScatterTarget",						WeaponTemplate::parseScatterTarget,			nullptr,							0 },
	{ "CapableOfFollowingWaypoints", INI::parseBool,											nullptr,							offsetof(WeaponTemplate, m_capableOfFollowingWaypoint) },
	{ "ShowsAmmoPips",						INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_isShowsAmmoPips) },
	{ "AllowAttackGarrisonedBldgs", INI::parseBool,												nullptr,							offsetof(WeaponTemplate, m_allowAttackGarrisonedBldgs) },
	{ "PlayFXWhenStealthed",			INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_playFXWhenStealthed) },
	{ "PreAttackDelay",						INI::parseDurationUnsignedInt,					nullptr,							offsetof( WeaponTemplate, m_preAttackDelay ) },
	{ "PreAttackType",						INI::parseIndexList,										TheWeaponPrefireNames, offsetof(WeaponTemplate, m_prefireType) },
	{ "ContinueAttackRange",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_continueAttackRange) },
	{ "SuspendFXDelay",						INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_suspendFXDelay) },
	{ "MissileCallsOnDie",			INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_dieOnDetonate) },
	{ nullptr,												nullptr,																		nullptr,							0 }

};

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
WeaponTemplate::WeaponTemplate() : m_nextTemplate(nullptr)
{

	m_name													= "NoNameWeapon";
	m_nameKey												= NAMEKEY_INVALID;
	m_primaryDamage									= 0.0f;
	m_primaryDamageRadius						= 0.0f;
	m_secondaryDamage								= 0.0f;
	m_secondaryDamageRadius					= 0.0f;
	m_attackRange										= 0.0f;
	m_minimumAttackRange						= 0.0f;
	m_requestAssistRange						= 0.0f;
	m_aimDelta											= 0.0f;
	m_scatterRadius									= 0.0f;
	m_ra3ScatterIndependently = FALSE;
	m_ra3ScatterAlways = FALSE;
	m_ra3ProjectileSelfUsesPathfinder = FALSE;
	m_ra3UpdateBarrelConditions = FALSE;
	m_ra3FromUprising = FALSE;
	m_ra3PreAttackWeaponName.clear();
	m_ra3PreferredTargetBone.clear();
	m_ra3RequiredFiringStatuses.clear();
	m_ra3ForbiddenFiringStatuses.clear();
	m_ra3IgnoreTargetAsObstacle = FALSE;
	m_ra3ProjectileSelf = FALSE;
	m_ra3HitStoredTarget = FALSE;
	m_ra3ScaleRangeByAmmo = FALSE;
	m_ra3HitStoredFilter = nullptr;
	m_ra3NuggetsGiven = FALSE;
	m_ra3MeleeWeapon = FALSE;
	m_ra3FiringLoopSoundStopsOnReload = FALSE;
	m_ra3RevealShroudOnFire = FALSE;
	m_ra3VirtualDamage = 0;
	m_ra3CheckStatusFlagsInRangeChecks = TRUE;
	m_ra3HasAimDirection = FALSE;
	m_ra3AimDirection.zero();
	m_scatterTargetScalar						= 0.0f;
	m_shockWaveAmount								= 0.0f;
	m_shockWaveRadius								= 0.0f;
	m_shockWaveTaperOff							= 0.0f;
	m_damageType										= DAMAGE_EXPLOSION;
	m_deathType											= DEATH_NORMAL;
	m_weaponSpeed										= 999999.0f;	// effectively instant
	m_minWeaponSpeed								= 999999.0f;	// effectively instant
	m_isScaleWeaponSpeed						= FALSE;
	m_weaponRecoil									= 0.0f;		// no recoil
	m_minTargetPitch								= -PI;
	m_maxTargetPitch								= PI;
	m_radiusDamageAngle							= PI;	// PI each way, so full circle
	m_projectileName.clear();					// no projectile
	m_projectileTmpl								= nullptr;
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
	{
		m_fireOCLNames[i].clear();
		m_projectileDetonationOCLNames[i].clear();
		m_projectileExhausts[i]					= nullptr;
		m_fireOCLs[i]										= nullptr;
		m_projectileDetonationOCLs[i]		= nullptr;
		m_fireFXs[i]										= nullptr;
		m_projectileDetonateFXs[i]			= nullptr;
	}
	m_ra3FireFX												= nullptr;
	m_damageDealtAtSelfPosition			= false;
	m_affectsMask										= (WEAPON_AFFECTS_ALLIES | WEAPON_AFFECTS_ENEMIES | WEAPON_AFFECTS_NEUTRALS);
	// most projectile weapons don't want to collide with nontargeted enemies/allies or trees...
	m_collideMask										= (WEAPON_COLLIDE_STRUCTURES);
	m_reloadType										= AUTO_RELOAD;
	m_prefireType										= PREFIRE_PER_SHOT;
	m_clipSize											= 0;
	m_continuousFireOneShotsNeeded	= INT_MAX;
	m_continuousFireTwoShotsNeeded	= INT_MAX;
	m_continuousFireCoastFrames			= 0;
 	m_autoReloadWhenIdleFrames			= 0;
	m_clipReloadTime								= 0;
	m_clipReloadTimeMax							= 0;
	m_minDelayBetweenShots					= 0;
	m_maxDelayBetweenShots					= 0;
	m_fireSoundLoopTime							= 0;
	m_extraBonus										= nullptr;
	m_shotsPerBarrel								= 1;
	m_antiMask											= WEAPON_ANTI_GROUND;	// but not air or projectile.
	m_forbiddenAntiMask							= 0;
	m_projectileStreamName.clear();
	m_laserName.clear();
	m_laserBoneName.clear();
	m_historicBonusTime							= 0;
	m_historicBonusCount						= 0;
	m_historicBonusRadius						= 0;
	m_historicBonusWeapon						= nullptr;
	m_leechRangeWeapon							= FALSE;
	m_capableOfFollowingWaypoint		= FALSE;
	m_isShowsAmmoPips								= FALSE;
	m_allowAttackGarrisonedBldgs		= FALSE;
	m_playFXWhenStealthed						= FALSE;
	m_preAttackDelay								= 0;
	m_continueAttackRange						= 0.0f;
	m_infantryInaccuracyDist				= 0.0f;
	m_damageStatusType							= OBJECT_STATUS_NONE;
	m_suspendFXDelay								= 0;
	m_dieOnDetonate						= FALSE;

	m_historicDamageTriggerId = 0;
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate::~WeaponTemplate()
{
	deleteInstance(m_nextTemplate);

	// delete any extra-bonus that's present
	deleteInstance(m_extraBonus);
}

// ------------------------------------------------------------------------------------------------
void WeaponTemplate::reset()
{
	m_historicDamage.clear();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseWeaponBonusSet( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;

	if (!self->m_extraBonus)
		self->m_extraBonus = newInstance(WeaponBonusSet);

	self->m_extraBonus->parseWeaponBonusSet(ini);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseScatterTarget( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	// Accept multiple listings of Coord2D's.
	WeaponTemplate* self = (WeaponTemplate*)instance;

	Coord2D target;
	target.x = 0;
	target.y = 0;
	INI::parseCoord2D( ini, nullptr, &target, nullptr );

	self->m_scatterTargets.push_back(target);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseShotDelay( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	// This smart parser allows both a single number for traditional delay, and a labeled pair of numbers for a delay range
	WeaponTemplate* self = (WeaponTemplate*)instance;
	static const char *MIN_LABEL = "Min";
	static const char *MAX_LABEL = "Max";

	const char* token = ini->getNextToken(ini->getSepsColon());
	if( stricmp(token, MIN_LABEL) == 0 )
	{
		// Two entry min/max
		self->m_minDelayBetweenShots = INI::scanInt(ini->getNextToken(ini->getSepsColon()));
		token = ini->getNextToken(ini->getSepsColon());
		if( stricmp(token, MAX_LABEL) != 0 )
		{
			// Messed up double entry
			self->m_maxDelayBetweenShots = self->m_minDelayBetweenShots;
		}
		else
			self->m_maxDelayBetweenShots = INI::scanInt(ini->getNextToken(ini->getSepsColon()));
	}
	else
	{
		// single entry, as in no label so the first token is just a number
		self->m_minDelayBetweenShots = INI::scanInt(token);
		self->m_maxDelayBetweenShots = self->m_minDelayBetweenShots;
	}

	// No matter what we have now, we want to convert it to frames from msec.
	// ShotDelay used to use parseDurationUnsignedInt, and we are expanding on that.
	self->m_minDelayBetweenShots = ceilf(ConvertDurationFromMsecsToFrames((Real)self->m_minDelayBetweenShots));
	self->m_maxDelayBetweenShots = ceilf(ConvertDurationFromMsecsToFrames((Real)self->m_maxDelayBetweenShots));

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: "ClipReloadTime = <ms>" as before, or "ClipReloadTime = Min:<ms> Max:<ms>" for a reload that takes
	a random time in between (Red Alert 3's ClipReloadTime MinSeconds / MaxSeconds) */
/*static*/ void WeaponTemplate::parseClipReloadTime( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	const char* token = ini->getNextToken(ini->getSepsColon());
	Int lo = 0, hi = 0;
	if( stricmp(token, "Min") == 0 )
	{
		lo = INI::scanInt(ini->getNextToken(ini->getSepsColon()));
		token = ini->getNextToken(ini->getSepsColon());
		hi = stricmp(token, "Max") == 0 ? INI::scanInt(ini->getNextToken(ini->getSepsColon())) : lo;
	}
	else
	{
		lo = hi = INI::scanInt(token);
	}
	// (as parseDurationUnsignedInt: msec to frames, rounded up)
	self->m_clipReloadTime = (Int)ceilf(ConvertDurationFromMsecsToFrames((Real)lo));
	self->m_clipReloadTimeMax = (Int)ceilf(ConvertDurationFromMsecsToFrames((Real)hi));
	if (self->m_clipReloadTimeMax < self->m_clipReloadTime)
		self->m_clipReloadTimeMax = self->m_clipReloadTime;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (S3-2): "RA3Times = <firing min> <max> <cool down min> <max> <reload min> <max> <pre-attack min> <max>"
	(the original's frames, 15 a second; hasRA3Times) */
/*static*/ void WeaponTemplate::parseRA3Times( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	for (Int i = 0; i < RA3_TIME_COUNT; ++i)
		for (Int j = 0; j < 2; ++j)
		{
			const Int frames = INI::scanInt(ini->getNextToken());
			self->m_ra3Times[i][j] = frames > 0 ? (UnsignedInt)frames : 0;
		}
	for (Int i = 0; i < RA3_TIME_COUNT; ++i)
		if (self->m_ra3Times[i][1] < self->m_ra3Times[i][0])
			self->m_ra3Times[i][1] = self->m_ra3Times[i][0];
	self->m_ra3TimesGiven = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (S3-2, IDA round 11 11.5) the original draws a whole number of its frames between Min and Max, divides it by the rate
	of fire and truncates it; one of its frames is LOGICFRAMES_PER_SECOND / 15 of the engine's */
Int WeaponTemplate::getRA3Frames(RA3Time which, Real rateOfFire, Bool shortest) const
{
	const UnsignedInt lo = m_ra3Times[which][0], hi = m_ra3Times[which][1];
	const Int drawn = (shortest || lo == hi) ? (Int)lo : GameLogicRandomValue((Int)lo, (Int)hi);
	const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
	// OpenCNC (rules 4, E92 11-30, AM-5; R42B-4: 6F8FE0 / 7BDF60 / 7136A0, E2) a rate of fire of 0 (the attribute modifiers' fold,
	// no least one now): 0 frames (the x87 truncation of the draw over 0; the cool down or reload over at once). The division as
	// before: the original's x87 is PC_24 (985060, r32 C; t42 E3), its quotient a float as ours. GGC_RA3_ATTRMOD_ZERO_OLD=1: as before
	if (rateOfFire == 0.0f && RA3AttributeModifierPool::zeroOn())
		return 0;
	return (rateOfFire > 0.0f ? REAL_TO_INT_FLOOR(drawn / rateOfFire) : drawn) * step;
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getRA3PreAttackFrames(Real preAttackBonus) const
{
	const UnsignedInt lo = m_ra3Times[RA3_TIME_PREATTACK][0], hi = m_ra3Times[RA3_TIME_PREATTACK][1];
	const Int drawn = lo == hi ? (Int)lo : GameLogicRandomValue((Int)lo, (Int)hi);
	const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
	return (Int)(drawn * preAttackBonus) * step;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseEffect( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	self->m_effects.push_back(WeaponEffect::parse(ini));
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (R11.2 (4)): "RA3Nugget = <kind>" ... "End", one for each of a Red Alert 3 weapon's nuggets */
//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseRA3Nugget( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	self->m_ra3Nuggets.push_back(WeaponNuggetCheck::parse(ini));
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.10): "RA3Projectile = <object> <x> <y>", one for each projectile */
//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseRA3Projectile( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	RA3Projectile p;
	p.m_name = ini->getNextToken();
	p.m_x = INI::scanReal(ini->getNextToken());
	p.m_y = INI::scanReal(ini->getNextToken());
	if (const char *barrelTok = ini->getNextTokenOrNull())
		p.m_barrelOverride = INI::scanInt(barrelTok);
	else
		p.m_barrelOverride = -1;
	self->m_ra3Projectiles.push_back(p);
}

// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) every RA3VetProjectile object named
static std::vector<AsciiString> &ra3VetNames()
{
	static std::vector<AsciiString> names;
	return names;
}
const std::vector<AsciiString> &WeaponTemplate::ra3VetProjectileNames() { return ra3VetNames(); }

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE; NUG-4 / R44C-21): "RA3VetProjectile = <index> <level> <object>" (the importer's, from a
	ProjectileNugget's VeterancyProjectiles; written only when GGC_RA3_VET_PROJECTILE_OLD is not 1) */
//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseRA3VetProjectile( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	RA3VetProjectile p;
	p.m_index = INI::scanInt(ini->getNextToken());
	p.m_level = INI::scanInt(ini->getNextToken());
	p.m_name = ini->getNextToken();
	self->m_ra3VetProjectiles.push_back(p);
	ra3VetNames().push_back(p.m_name);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.10): the projectiles of a weapon of several (RA3Projectile), each launched at the place its
	offset gives: the first is the one fireWeaponTemplate made, the others are made here. On the water, at its height */
//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, IDA round 15, 15.1.5: 713BD0) where a miss lands: evenly within [0, radius] (not by the area;
/// nothing drawn at radius 0), at an object on the shooter's side of it (within 90 degrees either way of the direction
/// from it to the shooter), at a place anywhere round (the angle drawn even at radius 0). GGC_RA3_MISS_OLD=1: always
/// anywhere round, as Generals
static Bool ra3MissOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MISS_OLD") && GGC_LOGIC_ENV("GGC_RA3_MISS_OLD")[0] == '1';
	return old;
}

static Real ra3MissOffset( Real radius, const Coord3D *shooter, const Coord3D *target, Bool atObject, Real &dx, Real &dy )
{
	const Real r = radius > 0.0f ? GameLogicRandomValueReal( 0, radius ) : 0.0f;
	Real a;
	if( atObject && shooter && target && !ra3MissOld() )
		a = DETMATH_atan2( shooter->y - target->y, shooter->x - target->x ) + GameLogicRandomValueReal( -PI / 2, PI / 2 );
	else
		a = GameLogicRandomValueReal( 0, 2 * PI );
	dx = r * Cos( a );
	dy = r * Sin( a );
	return r;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE; NUG-4 / R44C-21: 6F9C50 reads the ProjectileNugget's +44 / +56,
/// E1 + E2) the projectile its shot `index` makes: the first RA3VetProjectile of that index whose VeterancyLevel (the game's enum: 0 REGULAR ..
/// 3 HEROIC, the RA3 layout's) is the shooter's (the original's "entry + 1 == the tracker's level", its tracker counting from 1: R44C-21, the
/// data's 46 all HEROIC, "as >="), else `normal` (one the engine has not got: normal too). A Red Alert 3 game of rules 4 and
/// GGC_RA3_VET_PROJECTILE_OLD not 1; else normal, as before. GGC_RA3_NUGGET_LOG=1: [nugget]
static Bool ra3VetProjectileOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD");
	return !(old != nullptr && old[0] == '1');
}

const ThingTemplate *WeaponTemplate::ra3VetProjectile( const Object *sourceObj, Int index, const ThingTemplate *normal ) const
{
	if (m_ra3VetProjectiles.empty() || sourceObj == nullptr || !ra3VetProjectileOn())
		return normal;
	const Int level = (Int)sourceObj->getVeterancyLevel();
	for (const RA3VetProjectile &p : m_ra3VetProjectiles)
		if (p.m_index == index && p.m_level == level)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(p.m_name, FALSE);
			if (WeaponEffect::ra3NuggetLog())
				fprintf(stderr, "[nugget] frame %u %s: shot %d of %s %u: veteran projectile %s%s\n", TheGameLogic->getFrame(), m_name.str(), index,
						sourceObj->getTemplate()->getName().str(), (unsigned)sourceObj->getID(), p.m_name.str(), tt ? "" : " (not there: the normal one)");
			return tt ? tt : normal;
		}
	return normal;
}
void WeaponTemplate::launchRA3Projectiles( const Object *sourceObj, Object *mainProjectile, const Coord3D *towards,
	const Coord3D *aim, WeaponSlotType wslot, Int specificBarrelToUse, const Object *victimObj ) const
{
	const Coord3D *src = sourceObj->getPosition();
	Real dx = towards ? towards->x - src->x : 0.0f, dy = towards ? towards->y - src->y : 0.0f;
	Real len = sqrtf(dx * dx + dy * dy);
	if (len < 1.0f)
	{
		dx = Cos(sourceObj->getOrientation());
		dy = Sin(sourceObj->getOrientation());
		len = 1.0f;
	}
	dx /= len;
	dy /= len;
	const VeterancyLevel v = sourceObj->getVeterancyLevel();
	Player *owningPlayer = sourceObj->getControllingPlayer();
	for (size_t i = 0; i < m_ra3Projectiles.size(); ++i)
	{
		const RA3Projectile &p = m_ra3Projectiles[i];
		Object *projectile = mainProjectile;
		if (i > 0)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(p.m_name, FALSE);
			tt = ra3VetProjectile( sourceObj, (Int)i, tt );	// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) its veteran one
			if (!tt || !owningPlayer)
				continue;
			projectile = TheThingFactory->newObject(tt, owningPlayer->getDefaultTeam());
			projectile->setProducer(sourceObj);
		}
		if (!projectile)
			continue;
		Coord3D at;
		at.x = src->x + dx * p.m_x - dy * p.m_y;
		at.y = src->y + dy * p.m_x + dx * p.m_y;
		// (R5.11) without an AttackOffset: where the weapon aims, each but the first with a scatter of its own
		// (ScatterIndependently: the V4's MIRV)
		if (p.m_x == 0.0f && p.m_y == 0.0f && towards)
		{
			at = *towards;
			const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
			const Bool rauScatterGate = m_ra3FromUprising && Pathfinder::ra3Rules4Game() &&
				!(rauCompatOld && rauCompatOld[0] == '1') && !(rauWpnOld && rauWpnOld[0] == '1');
			const Bool allowIndep = !rauScatterGate || victimObj == nullptr || m_ra3ScatterAlways;
			if (i > 0 && m_ra3ScatterIndependently && allowIndep && aim && m_scatterRadius > 0.0f)
			{
				// (IDA round 15, 15.1.5) on the shooter's side of an object
				Real ox, oy;
				ra3MissOffset(m_scatterRadius, src, aim, victimObj != nullptr, ox, oy);
				at.x = aim->x + ox;
				at.y = aim->y + oy;
			}
		}
		Real waterZ = 0.0f, seaZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(at.x, at.y, &waterZ))
			at.z = waterZ;
		// (R5.13) one sent ahead from the sea, to a place beyond its edge (or the map's): along the sea's surface (the
		// Akula's ultra torpedoes, 5000 ahead: from a submarine under the surface they would pass under the ships)
		else if ((p.m_x != 0.0f || p.m_y != 0.0f) && TheTerrainLogic->isUnderwater(src->x, src->y, &seaZ))
			at.z = seaZ;
		else
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		ProjectileUpdateInterface *pui = nullptr;
		for (BehaviorModule **u = projectile->getBehaviorModules(); *u; ++u)
			if ((pui = (*u)->getProjectileUpdateInterface()) != nullptr)
				break;
		// (GGC_RA3_EFFECTS=1: where each goes, in the log)
		static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
		if (logEffects)
			fprintf(stderr, "[ra3effects] frame %u %s: projectile %u from %.1f %.1f %.1f to %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
				m_name.str(), (unsigned)projectile->getID(), src->x, src->y, src->z, at.x, at.y, at.z);
		if (pui)
		{
			const char *barrelOld = GGC_LOGIC_ENV("GGC_RA3_PROJ_BARREL_OVERRIDE_OLD");
			const Bool useBarrelOverride = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(barrelOld != nullptr && barrelOld[0] == '1') && p.m_barrelOverride >= 0;
			const Int barrelIdx = useBarrelOverride ? p.m_barrelOverride : specificBarrelToUse;
			pui->projectileLaunchAtObjectOrPosition(nullptr, &at, sourceObj, wslot, barrelIdx, this, m_projectileExhausts[v]);
			// (R11.2 (8)) what it was fired at, for its warheads with HitStoredTarget (RA3ProjectileEnd)
			pui->setStoredTarget(victimObj ? victimObj->getID() : INVALID_ID);
		}
		else
			projectile->setPosition(&at);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: "ScatterRadiusVsType = <radius> <filter>" (WeaponObjectFilter), as many as there are: Red Alert 3's
	ScatterRadiusVsType */
//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseScatterRadiusVsType( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;
	const Real radius = INI::scanReal(ini->getNextToken());
	self->m_scatterVsType.push_back(std::make_pair(radius, WeaponEffect::parseFilter(ini)));
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseRA3HitStoredFilter( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	static_cast<WeaponTemplate*>(instance)->m_ra3HitStoredFilter = WeaponEffect::parseFilter(ini);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-14): an effect whose nugget an upgrade forbids (ForbiddenUpgrade:
/// WeaponEffect::ra3ForbiddenFor) does not run when the shooter or its player has that upgrade, under rules 4 only
/// (Pathfinder::ra3Rules4Game, Red Alert 3 mode); GGC_RA3_FORBIDDEN_UPG_OLD=1: it runs, as before (both nuggets of a pair)
static Bool ra3ForbiddenUpgradesOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FORBIDDEN_UPG_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::applyEffects(const WeaponHit &hit) const
{
	if (getProjectileTemplate() != nullptr && !hit.isProjectileDetonation)
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
		return;
	}
	if (m_effects.empty())
	{
		dealStandardDamage(hit.sourceID, hit.victimID, hit.pos, *hit.bonus, hit.isProjectileDetonation);
		return;
	}
	// OpenCNC: GGC_RA3_EFFECTS=1: every weapon that runs its effects, in the log
	static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
	if (logEffects)
		fprintf(stderr, "[ra3effects] frame %u %s: source %u victim %u depth %d, %d effects\n", TheGameLogic->getFrame(),
			m_name.str(), (unsigned)hit.sourceID, (unsigned)hit.victimID, hit.depth, (int)m_effects.size());
	// OpenCNC (rules 4, E248 12-13, BITE_SPLIT: RA3SelfProjectileUpdate::ra3FireHalf / detonate) a ProjectileSelf weapon's split flight: at the
	// fire its effects but the Warhead ones (1), at the landing its Warhead effects alone (2); this weapon's own run only (depth 0, taken once)
	const Int ra3Split = hit.depth == 0 ? RA3BezierProjectileUpdate::ra3TakeSplitPhase(this) : 0;
	for (size_t i = 0; i < m_effects.size(); ++i)
	{
		// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1) an effect of one switch's way alone (RA3Switch: NUGGET_FRAMES, UPGNUG_ORDER)
		// while the other way is in force: not run
		if (m_effects[i]->ra3Inactive())
			continue;
		if (ra3Split != 0 && (ra3Split == 1) == (strcmp(m_effects[i]->getTypeName(), "Warhead") == 0))	// (E248, BITE_SPLIT)
			continue;
		if (m_effects[i]->ra3HasSwitch() && WeaponEffect::ra3NuggetLog())
			fprintf(stderr, "[nugget] frame %u %s: its %s effect (RA3Switch, the way in force) runs\n", TheGameLogic->getFrame(), m_name.str(),
					m_effects[i]->getTypeName());
		// OpenCNC (XSD fixes package 1, M-14) forbidden by an upgrade the shooter (or its player) has: not run
		if (m_effects[i]->hasRA3Forbidden() && ra3ForbiddenUpgradesOn() && m_effects[i]->ra3ForbiddenFor(hit))
		{
			if (logEffects)
				fprintf(stderr, "[ra3effects] frame %u %s: its %s effect is forbidden by an upgrade\n", TheGameLogic->getFrame(),
					m_name.str(), m_effects[i]->getTypeName());
			continue;
		}
		// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: SHOCK_TARGET_GATE; R52TC-4, 714170 / 7141CC, E3 + E2) a straight shot at
		// an object (RA3StraightShot: the ram's first contact): an effect that refuses the direct target is not run at all, so the
		// King Oni ramming a vehicle throws no infantry beside it (its MetaImpact takes INFANTRY alone) and its INFANTRY-only
		// DamageNugget hurts none. GGC_RA3_SHOCK_TARGET_GATE_OLD=1: run, as before
		if (hit.depth == 0 && hit.victimID != INVALID_ID && RA3StraightShot::target() == hit.victimID && RA3StraightShot::gateOn())
		{
			const Object *ra3Direct = TheGameLogic->findObjectByID(hit.victimID);
			if (ra3Direct != nullptr
				&& m_effects[i]->sayAbout(ra3Direct, TheGameLogic->findObjectByID(hit.sourceID), 0) == WeaponEffect::SAY_REFUSES)
			{
				if (logEffects)
					fprintf(stderr, "[ra3effects] frame %u %s: its %s effect refuses the straight shot's target %u: not run (714170)\n",
						TheGameLogic->getFrame(), m_name.str(), m_effects[i]->getTypeName(), (unsigned)hit.victimID);
				continue;
			}
		}
		WeaponEffect::ra3FixNote(m_effects[i]);	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) (read only while a delayed run hands on its victims)
		m_effects[i]->apply(hit);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E248 12-13, BITE_SPLIT): see the header. In the data (SDK XML, E2): the dog's AlliedScoutInfantryMaul (Paralyze,
	Damage 1.0 BITTEN, AttributeModifier + its warhead), the Terror Drone's SovietScoutVehicleAntiInfantryWeapon (Paralyze, a Damage of
	0.5 s, AttributeModifier + its warhead: STAND-IN by the dog's way, its own frames E0, E248-D6); the other ProjectileSelf weapons have a
	warhead (and InformTarget) alone: not split */
Bool WeaponTemplate::ra3HasSplitEffects() const
{
	if (getProjectileTemplate() != nullptr)
		return FALSE;
	Bool warhead = FALSE, other = FALSE;
	for (const WeaponEffect *e : m_effects)
	{
		const char *type = e->getTypeName();
		if (strcmp(type, "Warhead") == 0)
			warhead = TRUE;
		else if (strcmp(type, "InformTarget") != 0)
			other = TRUE;
	}
	return warhead && other;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::postProcessLoad()
{
	if (!TheThingFactory)
	{
		DEBUG_CRASH(("you must call this after TheThingFactory is inited"));
		return;
	}

	if (m_projectileName.isEmpty())
	{
		m_projectileTmpl = nullptr;
	}
	else
	{
		m_projectileTmpl = TheThingFactory->findTemplate(m_projectileName);
		DEBUG_ASSERTCRASH(m_projectileTmpl, ("projectile %s not found!",m_projectileName.str()));

#ifdef DEBUG_LOGGING
		if (m_projectileTmpl && m_primaryDamage > 0.0)
		{
			const Real projectileRadius = m_projectileTmpl->getTemplateGeometryInfo().getMajorRadius();
			if (m_primaryDamageRadius < projectileRadius)
				DEBUG_LOG(("Weapon template %s has a PrimaryDamageRadius (%f) smaller than its projectile object's GeometryMajorRadius (%f)! This may lead to inconsistent damage application.", getName().str(), m_primaryDamageRadius, projectileRadius));
		}
#endif
	}

	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
	{
		// And the OCL if there is one
		if (m_fireOCLNames[i].isEmpty())
		{
			m_fireOCLs[i] = nullptr;
		}
		else
		{
			m_fireOCLs[i] = TheObjectCreationListStore->findObjectCreationList(m_fireOCLNames[i].str() );
			DEBUG_ASSERTCRASH(m_fireOCLs[i], ("OCL %s not found in a weapon!",m_fireOCLNames[i].str()));
		}
		m_fireOCLNames[i].clear();

		// And the other OCL if there is one
		if (m_projectileDetonationOCLNames[i].isEmpty() )
		{
			m_projectileDetonationOCLs[i] = nullptr;
		}
		else
		{
			m_projectileDetonationOCLs[i] = TheObjectCreationListStore->findObjectCreationList(m_projectileDetonationOCLNames[i].str() );
			DEBUG_ASSERTCRASH(m_projectileDetonationOCLs[i], ("OCL %s not found in a weapon!",m_projectileDetonationOCLNames[i].str()));
		}
		m_projectileDetonationOCLNames[i].clear();
	}

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.5; IDA round 6, 6.5: the original's 0x713770, 0x6DED20): its range is AttackRange - 5
	(none when that is below 0), times the range modifier; its minimum range MinimumAttackRange - 5, at least 0 (not the
	engine's quarter of a pathfinding cell less). The original adds RangeBonus above RangeBonusMinHeight and has none
	beyond RestrictedHeightRange: no weapon in the data has those. Red Alert 3 and Uprising; GGC_RA3_RANGE_OLD=1: the
	engine's */
static Bool ra3RangeRules()
{
	const Bool old = (GGC_LOGIC_ENV("GGC_RA3_RANGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_RANGE_OLD")[0] == '1');
	return !old && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family();
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getAttackRange(const WeaponBonus& bonus) const
{
	if (ra3RangeRules())
		return m_attackRange > 5.0f ? (m_attackRange - 5.0f) * bonus.getField(WeaponBonus::RANGE) : 0.0f;
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	Real r = m_attackRange * bonus.getField(WeaponBonus::RANGE) - UNDERSIZE;
	if (r < 0.0f) r = 0.0f;
	return r;
#else
// fudge this a little to account for pathfinding roundoff & such
	const Real ATTACK_RANGE_FUDGE = 1.05f;
	return m_attackRange * bonus.getField(WeaponBonus::RANGE) * ATTACK_RANGE_FUDGE;
#endif
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getMinimumAttackRange() const
{
	if (ra3RangeRules())
		return getRA3MinimumAttackRange();
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	Real r = m_minimumAttackRange - UNDERSIZE;
	if (r < 0.0f) r = 0.0f;
	return r;
#else
	return m_minimumAttackRange;
#endif
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getUnmodifiedAttackRange() const
{
	return m_attackRange;
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getDelayBetweenShots(const WeaponBonus& bonus) const
{
	// yes, divide, not multiply; the larger the rate-of-fire bonus, the shorter
	// we want the delay time to be.
	Int delayToUse;
	if( m_minDelayBetweenShots == m_maxDelayBetweenShots )
		delayToUse = m_minDelayBetweenShots; // Random number thing doesn't like this case
	else
		delayToUse = GameLogicRandomValue( m_minDelayBetweenShots, m_maxDelayBetweenShots );

	Real bonusROF = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	//CRCDEBUG_LOG(("WeaponTemplate::getDelayBetweenShots() - min:%d max:%d val:%d, bonusROF=%g/%8.8X",
		//m_minDelayBetweenShots, m_maxDelayBetweenShots, delayToUse, bonusROF, AS_INT(bonusROF)));

	if (bonusROF == 0.0f && RA3AttributeModifierPool::zeroOn())	// (rules 4, E92 11-30, AM-5: a rate of fire 0, 0 frames)
		return 0;
	return REAL_TO_INT_FLOOR(delayToUse / bonusROF);
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getClipReloadTime(const WeaponBonus& bonus) const
{
	// yes, divide, not multiply; the larger the rate-of-fire bonus, the shorter
	// we want the reload time to be.
	if (bonus.getField(WeaponBonus::RATE_OF_FIRE) == 0.0f && RA3AttributeModifierPool::zeroOn())	// (rules 4, E92 11-30, AM-5)
		return 0;
	return REAL_TO_INT_FLOOR(m_clipReloadTime / bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getClipReloadTimeForReload(const WeaponBonus& bonus) const
{
	// OpenCNC (S3-2): Red Alert 3's times: Reload alone (the shot's FiringDuration is added by privateFireWeapon)
	if (m_ra3TimesGiven)
		return getRA3Frames(RA3_TIME_RELOAD, bonus.getField(WeaponBonus::RATE_OF_FIRE));
	if (m_clipReloadTimeMax <= m_clipReloadTime)
		return getClipReloadTime(bonus);	// (no random number: Zero Hour's weapons)
	const Int reload = GameLogicRandomValue(m_clipReloadTime, m_clipReloadTimeMax);
	if (bonus.getField(WeaponBonus::RATE_OF_FIRE) == 0.0f && RA3AttributeModifierPool::zeroOn())	// (rules 4, E92 11-30, AM-5)
		return 0;
	return REAL_TO_INT_FLOOR(reload / bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getPreAttackDelay( const WeaponBonus& bonus ) const
{
	return m_preAttackDelay * bonus.getField( WeaponBonus::PRE_ATTACK );
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getPrimaryDamage(const WeaponBonus& bonus) const
{
	return m_primaryDamage * bonus.getField(WeaponBonus::DAMAGE);
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getPrimaryDamageRadius(const WeaponBonus& bonus) const
{
	return m_primaryDamageRadius * bonus.getField(WeaponBonus::RADIUS);
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getSecondaryDamage(const WeaponBonus& bonus) const
{
	return m_secondaryDamage * bonus.getField(WeaponBonus::DAMAGE);
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getSecondaryDamageRadius(const WeaponBonus& bonus) const
{
	return m_secondaryDamageRadius * bonus.getField(WeaponBonus::RADIUS);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplate::isContactWeapon() const
{
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	return (m_attackRange - UNDERSIZE) < PATHFIND_CELL_SIZE_F;
#else
// fudge this a little to account for pathfinding roundoff & such
	const Real ATTACK_RANGE_FUDGE = 1.05f;
	return m_attackRange * ATTACK_RANGE_FUDGE < PATHFIND_CELL_SIZE_F;
#endif
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::estimateWeaponTemplateDamage(
	const Object *sourceObj,
	const Object *victimObj,
	const Coord3D* victimPos,
	const WeaponBonus& bonus
) const
{
	if (sourceObj == nullptr || (victimObj == nullptr && victimPos == nullptr))
	{
		DEBUG_CRASH(("bad args to estimate"));
		return 0.0f;
	}

	const Real damageAmount = getPrimaryDamage(bonus);
	if ( victimObj == nullptr )
	{
		return damageAmount;
	}

	DamageType damageType = getDamageType();
	DeathType deathType = getDeathType();

	if ( victimObj->isKindOf(KINDOF_SHRUBBERY) )
	{
		if (deathType == DEATH_BURNED)
		{
			// this is just a nonzero value, to ensure we can target shrubbery with flame weapons, regardless...
			return 1.0f;
		}
		else
		{
			return 0.0f;
		}
	}


  // hmm.. must be shooting a firebase or such, if there is noone home to take the bullet, return 0!
  if ( victimObj->isKindOf( KINDOF_STRUCTURE) && damageType == DAMAGE_SNIPER )
  {

#if RETAIL_COMPATIBLE_CRC || PRESERVE_SNIPING_EMPTY_STINGER_SITES
    if ( victimObj->getContain() )
    {
      if ( victimObj->getContain()->getContainCount() == 0 )
        return 0.0f;
    }
#else
		// TheSuperHackers @bugfix Stubbjax 22/06/2026 Only allow targeting Stinger Sites when they contain Soldiers.
		const Bool hasOccupants = victimObj->getContain() && victimObj->getContain()->getContainCount() > 0;
		const Bool hasSlaves = victimObj->getSpawnBehaviorInterface() && victimObj->getSpawnBehaviorInterface()->getSlaveCount() > 0;

		if (!hasOccupants && !hasSlaves)
			return 0.0f;
#endif
  }




	if ( damageType == DAMAGE_SURRENDER || m_allowAttackGarrisonedBldgs )
	{
		ContainModuleInterface* contain = victimObj->getContain();
		if( contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks() )
		{
			// this is just a nonzero value, to ensure we can target garrisoned things with surrender weapons, regardless...
			return 1.0f;
		}
	}

	if( damageType == DAMAGE_DISARM )
	{
		if( victimObj->isKindOf( KINDOF_MINE ) || victimObj->isKindOf( KINDOF_BOOBY_TRAP ) || victimObj->isKindOf( KINDOF_DEMOTRAP ) )
		{
			// this is just a nonzero value, to ensure we can target mines with disarm weapons, regardless...
			return 1.0f;
		}
		return 0.0f;
	}
	if( damageType == DAMAGE_DEPLOY && !victimObj->isAirborneTarget() )
	{
		return 1.0f;
	}

	//@todo Kris need to examine the DAMAGE_HACK type for damage estimation purposes.
	//Likely this damage type will have threat implications that won't properly be dealt with until resolved.

	DamageInfoInput damageInfo;
	damageInfo.m_damageType = damageType;
	damageInfo.m_deathType = deathType;
	damageInfo.m_sourceID = sourceObj->getID();
	damageInfo.m_amount = damageAmount;
	return victimObj->estimateDamage(damageInfo);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplate::shouldProjectileCollideWith(
	const Object* projectileLauncher,
	const Object* projectile,
	const Object* thingWeCollidedWith,
	ObjectID intendedVictimID	// could be INVALID_ID for a position-shot
) const
{
 	if (!projectile || !thingWeCollidedWith)
 		return false;

	// if it's our intended victim, we want to collide with it, regardless of any other considerations.
	if (intendedVictimID == thingWeCollidedWith->getID())
		return true;

 	if (projectileLauncher != nullptr)
 	{

 		// Don't hit your own launcher, ever.
 		if (projectileLauncher == thingWeCollidedWith)
 			return false;

 		// If our launcher is inside something, and that something is 'thingWeCollidedWith' we won't collide
 		const Object *launcherContainedBy = projectileLauncher->getContainedBy();
 		if( launcherContainedBy == thingWeCollidedWith )
 			return false;

 	}

	// never bother burning already-burned things. (srj)
	if (getDamageType() == DAMAGE_FLAME || getDamageType() == DAMAGE_PARTICLE_BEAM)
	{
		if (thingWeCollidedWith->testStatus(OBJECT_STATUS_BURNED))
		{
			return false;
		}
	}

	// horrible special case for airplanes sitting on airfields: the projectile might
	// "collide" with the airfield's (invisible) collision geometry when a resting plane
	// is targeted. we don't want this. special case it:
	if (thingWeCollidedWith->isKindOf(KINDOF_FS_AIRFIELD))
	{
		//
		// ok, so if we are an airfield, and our intended victim has a reserved space
		// with us, it "belongs" to us and collisions intended for it should not detonate
		// as a result of colliding with us.
		//
		// notes:
		//	-- we have already established that "thingWeCollidedWith" is not the intended victim (above)
		//	-- this does NOT verify that the plane is actually parked at the airfield; it might be elsewhere
		//			(but if it is, it's highly unlikely that this sort of collision could occur)
		//
		for (BehaviorModule** i = thingWeCollidedWith->getBehaviorModules(); *i; ++i)
		{
			ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
			if (pp != nullptr && pp->hasReservedSpace(intendedVictimID))
				return false;
		}
	}

	// if something has a Sneaky Target offset, it is momentarily immune to being hit...
	// normally this shouldn't happen, but occasionally can by accident. so avoid it. (srj)
	const AIUpdateInterface* ai = thingWeCollidedWith->getAI();
	if (ai != nullptr && ai->getSneakyTargetingOffset(nullptr))
	{
		return false;
	}

	Int requiredMask = 0;

	Relationship r = projectile->getRelationship(thingWeCollidedWith);
	if (r == ALLIES) requiredMask = WEAPON_COLLIDE_ALLIES;
	else if (r == ENEMIES) requiredMask = WEAPON_COLLIDE_ENEMIES;

	if (thingWeCollidedWith->isKindOf(KINDOF_STRUCTURE))
	{
		if (thingWeCollidedWith->getControllingPlayer() == projectile->getControllingPlayer())
			requiredMask |= WEAPON_COLLIDE_CONTROLLED_STRUCTURES;
		else
			requiredMask |= WEAPON_COLLIDE_STRUCTURES;
	}
	if (thingWeCollidedWith->isKindOf(KINDOF_SHRUBBERY))					requiredMask |= WEAPON_COLLIDE_SHRUBBERY;
	if (thingWeCollidedWith->isKindOf(KINDOF_PROJECTILE))
	{
		const char *barrelOld = GGC_LOGIC_ENV("GGC_RA3_PROJ_BARREL_OVERRIDE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(barrelOld != nullptr && barrelOld[0] == '1'))
		{
			Int projMask = WEAPON_COLLIDE_PROJECTILE;
			if (thingWeCollidedWith->isKindOf(KINDOF_SMALL_MISSILE))
				projMask |= WEAPON_COLLIDE_SMALL_MISSILES;
			if (thingWeCollidedWith->isKindOf(KINDOF_BALLISTIC_MISSILE))
				projMask |= WEAPON_COLLIDE_BALLISTIC_MISSILES;
			return (getProjectileCollideMask() & projMask) != 0;
		}
		requiredMask |= WEAPON_COLLIDE_PROJECTILE;
	}
	if (thingWeCollidedWith->getTemplate()->getFenceWidth() > 0)	requiredMask |= WEAPON_COLLIDE_WALLS;
	if (thingWeCollidedWith->isKindOf(KINDOF_SMALL_MISSILE))			requiredMask |= WEAPON_COLLIDE_SMALL_MISSILES;			//All missiles are also projectiles!
	if (thingWeCollidedWith->isKindOf(KINDOF_BALLISTIC_MISSILE))	requiredMask |= WEAPON_COLLIDE_BALLISTIC_MISSILES;	//All missiles are also projectiles!

	// if any in requiredMask are present in collidemask, do the collision. (srj)
	if ((getProjectileCollideMask() & requiredMask) != 0)
		return true;

	//DEBUG_LOG(("Rejecting projectile collision between %s and %s!",projectile->getTemplate()->getName().str(),thingWeCollidedWith->getTemplate()->getName().str()));
	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4; round 24 D 24.8 (b) change 2): Red Alert 3's game with the physics or the state machine of rules 4,
	unless GGC_RA3_V4AIM_OLD=1 */
Bool ra3V4AimOn()
{
	if ( !TheGlobalData->m_ra3Only )
		return FALSE;
	if ( !(OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE)) )
		return FALSE;
	return !( GGC_LOGIC_ENV("GGC_RA3_V4AIM_OLD") && GGC_LOGIC_ENV("GGC_RA3_V4AIM_OLD")[0] == '1' );
}

/** OpenCNC (rules 4; round 24 D 24.8 (b) change 1, v424 E1 + data E2 + the recording test16-8 case D, E3): the
	original's projectile fired at an object goes to a contact point of the target's geometry (the gatehouse's one BOX,
	ContactPointGeneration STRUCTURE, Offset (0.3, -105.4): its kiosk), not to its position (6FDB80 is not on the
	weapon's way: E1). Stand-in (how STRUCTURE makes its contact points and which one the projectile takes are not in the
	exports, r25): the shape's centre, its Offset turned by the object's facing, its height's middle; with several
	shapes the centre of the box around them, at half the highest top. Objects without Red Alert 3 shapes: as Generals.
	Neither the V4's weapon nor its projectile has IgnoresContactPoints / IGNORE_CONTACT_POINTS (E2; we do not read
	them: a gap). GGC_RA3_V4AIM_OLD=1: FALSE */
Bool ra3AimAtGeometry( const Object *victim, Coord3D &out )
{
	if ( victim == nullptr || !ra3V4AimOn() )
		return FALSE;
	const std::vector<GeometryInfo::RA3Shape> *shapes = victim->getGeometryInfo().getRA3Shapes();
	if ( shapes == nullptr || shapes->empty() )
		return FALSE;
	Real lox = FLT_MAX, hix = -FLT_MAX, loy = FLT_MAX, hiy = -FLT_MAX, top = 0.0f;
	for ( size_t i = 0; i < shapes->size(); ++i )
	{
		const GeometryInfo::RA3Shape &s = (*shapes)[i];
		const Real rx = s.majorRadius;
		const Real ry = s.type == GEOMETRY_BOX ? s.minorRadius : s.majorRadius;
		if ( s.x - rx < lox ) lox = s.x - rx;
		if ( s.x + rx > hix ) hix = s.x + rx;
		if ( s.y - ry < loy ) loy = s.y - ry;
		if ( s.y + ry > hiy ) hiy = s.y + ry;
		if ( s.z + s.height > top ) top = s.z + s.height;
	}
	Real cx = 0.5f * ( lox + hix ), cy = 0.5f * ( loy + hiy ), cz = 0.5f * top;
	if ( shapes->size() == 1 )
	{
		const GeometryInfo::RA3Shape &s = (*shapes)[0];
		cx = s.x;
		cy = s.y;
		cz = s.z + 0.5f * s.height;
	}
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	out = *victim->getPosition();
	out.x += cx * c - cy * sn;
	out.y += cx * sn + cy * c;
	out.z += cz;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, round 25 D section 8 (b) step 1, E1: 747810 + 7B0040, 717190 / 9892A0 / 988D40, 7D8670) the contact
// point a projectile fired at an object goes to. The rule is the original's: a weapon with IgnoresContactPoints or a
// projectile with IGNORE_CONTACT_POINTS -> the victim's position (as Generals); a victim that is a STRUCTURE or IMMOBILE,
// or has contact points -> r = a logic random number (0..12345678); n points: 0 -> the innermost (none: the object's
// position), 1 -> it, 2 or more -> on segment r % (n - 1) at t = ((r >> 8) & 255) / 255 (t * p[i] + (1 - t) * p[i + 1]);
// z held to [0.1, 1] x the highest top of its shapes (a sphere's: its radius); a point in none of its shapes -> the first
// shape's centre (z + half its height); then a ray from the firer to it against the shapes: hit -> 1 inside the face it
// hits; none -> a random shape's centre at a third of its height, the ray again; none -> the victim's position; no ray
// for INFANTRY with exactly one point. Kept in the victim's frame (where it is when the shot is launched, and followed
// unless the victim is a STRUCTURE or IMMOBILE: 7D8670). Stand-ins: the points (one per shape whose
// ContactPointGeneration is not NONE: its centre; the original's are the asset compiler's: step 2 reads them); chosen
// when the projectile is launched (the original: on a new target, entering the pre-attack, before / after firing); the
// firer's position is its object's; no scale; USE_ATTACHPOS_ON_VICTIM / TARGET_OFFSET_ALONG_TARGET_VECTOR not read.
// GGC_RA3_CONTACT_POINT_OLD=1: FALSE (the shape's centre, ra3AimAtGeometry, as before); GGC_RA3_V4AIM_OLD=1 also FALSE
namespace
{
struct RA3CpShape
{
	GeometryType type;
	Real height, major, minor, x, y, z;
};

void ra3CpShapes( const Object *victim, std::vector<RA3CpShape> &out )
{
	const GeometryInfo &g = victim->getGeometryInfo();
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
	if ( shapes != nullptr && !shapes->empty() )
	{
		for ( size_t i = 0; i < shapes->size(); ++i )
		{
			const GeometryInfo::RA3Shape &s = (*shapes)[i];
			const RA3CpShape c = { s.type, s.height, s.majorRadius, s.type == GEOMETRY_BOX ? s.minorRadius : s.majorRadius, s.x, s.y, s.z };
			out.push_back( c );
		}
		return;
	}
	const GeometryType t = g.getGeomType();
	const RA3CpShape c = { t, g.getMaxHeightAbovePosition(), g.getMajorRadius(), t == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius(),
		0.0f, 0.0f, 0.0f };
	out.push_back( c );
}

Real ra3CpTop( const RA3CpShape &s )
{
	return s.type == GEOMETRY_SPHERE ? s.z + s.major : s.z + s.height;
}

void ra3CpCentre( const RA3CpShape &s, Real share, Coord3D &p )
{
	p.x = s.x;
	p.y = s.y;
	p.z = s.type == GEOMETRY_SPHERE ? s.z : s.z + share * s.height;
}

Bool ra3CpInside( const RA3CpShape &s, const Coord3D &p )
{
	const Real e = 0.001f;
	const Real dx = p.x - s.x, dy = p.y - s.y;
	if ( s.type == GEOMETRY_SPHERE )
	{
		const Real dz = p.z - s.z;
		return dx * dx + dy * dy + dz * dz <= s.major * s.major + e;
	}
	if ( p.z < s.z - e || p.z > s.z + s.height + e )
		return FALSE;
	if ( s.type == GEOMETRY_BOX )
		return fabs( dx ) <= s.major + e && fabs( dy ) <= s.minor + e;
	return dx * dx + dy * dy <= s.major * s.major + e;
}

/// where the segment a -> b first goes into the shape (t in 0..1) and the face's outward normal; FALSE when it does not
/// go in (or starts inside)
Bool ra3CpEnter( const RA3CpShape &s, const Coord3D &a, const Coord3D &b, Real &tHit, Coord3D &n )
{
	if ( ra3CpInside( s, a ) )
		return FALSE;
	const Real dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
	n.zero();
	if ( s.type == GEOMETRY_BOX )
	{
		const Real lo[3] = { s.x - s.major, s.y - s.minor, s.z }, hi[3] = { s.x + s.major, s.y + s.minor, s.z + s.height };
		const Real o[3] = { a.x, a.y, a.z }, d[3] = { dx, dy, dz };
		Real tEnter = 0.0f, tExit = 1.0f, sign = 0.0f;
		Int axis = -1;
		for ( Int k = 0; k < 3; ++k )
		{
			if ( fabs( d[k] ) < 1.0e-6f )
			{
				if ( o[k] < lo[k] || o[k] > hi[k] )
					return FALSE;
				continue;
			}
			Real t0 = ( lo[k] - o[k] ) / d[k], t1 = ( hi[k] - o[k] ) / d[k], sg = -1.0f;
			if ( t0 > t1 )
			{
				const Real tmp = t0;
				t0 = t1;
				t1 = tmp;
				sg = 1.0f;
			}
			if ( t0 > tEnter )
			{
				tEnter = t0;
				axis = k;
				sign = sg;
			}
			if ( t1 < tExit )
				tExit = t1;
			if ( tEnter > tExit )
				return FALSE;
		}
		if ( axis < 0 )
			return FALSE;
		tHit = tEnter;
		if ( axis == 0 ) n.x = sign; else if ( axis == 1 ) n.y = sign; else n.z = sign;
		return TRUE;
	}
	const Real ox = a.x - s.x, oy = a.y - s.y;
	if ( s.type == GEOMETRY_SPHERE )
	{
		const Real oz = a.z - s.z;
		const Real qa = dx * dx + dy * dy + dz * dz, qb = 2.0f * ( ox * dx + oy * dy + oz * dz );
		const Real qc = ox * ox + oy * oy + oz * oz - s.major * s.major, disc = qb * qb - 4.0f * qa * qc;
		if ( qa < 1.0e-9f || disc < 0.0f )
			return FALSE;
		const Real t = ( -qb - sqrtf( disc ) ) / ( 2.0f * qa );
		if ( t < 0.0f || t > 1.0f || s.major <= 0.0f )
			return FALSE;
		tHit = t;
		n.x = ( ox + t * dx ) / s.major;
		n.y = ( oy + t * dy ) / s.major;
		n.z = ( oz + t * dz ) / s.major;
		return TRUE;
	}
	// a cylinder: its side, then its two ends
	Real best = 2.0f;
	const Real qa = dx * dx + dy * dy;
	if ( qa > 1.0e-9f && s.major > 0.0f )
	{
		const Real qb = 2.0f * ( ox * dx + oy * dy ), qc = ox * ox + oy * oy - s.major * s.major, disc = qb * qb - 4.0f * qa * qc;
		if ( disc >= 0.0f )
		{
			const Real t = ( -qb - sqrtf( disc ) ) / ( 2.0f * qa );
			const Real z = a.z + t * dz;
			if ( t >= 0.0f && t <= 1.0f && z >= s.z && z <= s.z + s.height )
			{
				best = t;
				n.x = ( ox + t * dx ) / s.major;
				n.y = ( oy + t * dy ) / s.major;
				n.z = 0.0f;
			}
		}
	}
	if ( fabs( dz ) > 1.0e-6f )
	{
		const Real zc = dz > 0.0f ? s.z : s.z + s.height;
		const Real t = ( zc - a.z ) / dz;
		const Real px = ox + t * dx, py = oy + t * dy;
		if ( t >= 0.0f && t <= 1.0f && t < best && px * px + py * py <= s.major * s.major )
		{
			best = t;
			n.x = 0.0f;
			n.y = 0.0f;
			n.z = dz > 0.0f ? -1.0f : 1.0f;
		}
	}
	if ( best > 1.0f )
		return FALSE;
	tHit = best;
	return TRUE;
}

/// the ray from a to p against all the shapes: the nearest face hit -> p = 1 inside it; FALSE when none
Bool ra3CpRay( const std::vector<RA3CpShape> &shapes, const Coord3D &a, Coord3D &p )
{
	Real best = 2.0f;
	Coord3D bn;
	bn.zero();
	for ( size_t i = 0; i < shapes.size(); ++i )
	{
		Real t;
		Coord3D n;
		if ( ra3CpEnter( shapes[i], a, p, t, n ) && t < best )
		{
			best = t;
			bn = n;
		}
	}
	if ( best > 1.0f )
		return FALSE;
	Coord3D hit;
	hit.x = a.x + best * ( p.x - a.x ) - bn.x;
	hit.y = a.y + best * ( p.y - a.y ) - bn.y;
	hit.z = a.z + best * ( p.z - a.z ) - bn.z;
	p = hit;
	return TRUE;
}

void ra3CpToLocal( const Object *victim, const Coord3D &w, Coord3D &l )
{
	const Coord3D *pos = victim->getPosition();
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	const Real dx = w.x - pos->x, dy = w.y - pos->y;
	l.x = dx * c + dy * sn;
	l.y = -dx * sn + dy * c;
	l.z = w.z - pos->z;
}
}

void ra3ContactLocalToWorld( const Object *victim, const Coord3D &local, Coord3D &world )
{
	const Coord3D *pos = victim->getPosition();
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	world.x = pos->x + local.x * c - local.y * sn;
	world.y = pos->y + local.x * sn + local.y * c;
	world.z = pos->z + local.z;
}

Bool ra3PickContactPoint( const Coord3D *from, const Object *victim, const WeaponTemplate *weapon, Bool projectileIgnores,
	Coord3D &local, Bool &fixed )
{
	if ( victim == nullptr || !ra3V4AimOn() )
		return FALSE;
	if ( GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD") && GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD")[0] == '1' )
		return FALSE;
	if ( ( weapon != nullptr && weapon->isRA3IgnoresContactPoints() ) || projectileIgnores )
		return FALSE;
	const std::vector<Coord3D> &points = victim->getTemplate()->getRA3ContactPoints();
	fixed = victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE );
	// OpenCNC (rules 4, E275 12-18, TARGET_BONE: WC16-2, 747810 -> 725D90, E1 + E2) when target is a structure or immobile and the
	// weapon specifies PreferredTargetBone (AlliedBaseDefenseAdvancedPrismLink = FX_WeaponA), look up the public bone first; if found,
	// use it directly and skip the 0..12345678 random draw. GGC_RA3_TARGET_BONE_OLD=1: draw as before
	if ( fixed && weapon != nullptr && weapon->getRA3PreferredTargetBone().isNotEmpty() && WeaponTemplate::ra3TargetBoneOn() )
	{
		Coord3D boneWorld;
		if ( victim->getSingleLogicalBonePosition( weapon->getRA3PreferredTargetBone().str(), &boneWorld, nullptr ) )
		{
			ra3CpToLocal( victim, boneWorld, local );
			return TRUE;
		}
	}
	const char *reacquireGeomOld = GGC_LOGIC_ENV("GGC_RA3_REACQUIRE_GEOM_CP_OLD");
	const Bool allowVehicleGeom = !(reacquireGeomOld != nullptr && reacquireGeomOld[0] == '1') && victim->isKindOf( KINDOF_VEHICLE );
	if ( !fixed && points.empty() && !allowVehicleGeom )
		return FALSE;
	std::vector<RA3CpShape> shapes;
	ra3CpShapes( victim, shapes );
	if ( points.empty() && shapes.empty() )
		return FALSE;
	const Int n = (Int)points.size();
	const Int r = GameLogicRandomValue( 0, 12345678 );
	Coord3D p;
	p.zero();
	if ( n == 1 )
		p = points[0];
	else if ( n >= 2 )
	{
		const Int i = r % ( n - 1 );
		const Real t = (Real)( ( r >> 8 ) & 255 ) / 255.0f;
		p.x = t * points[i].x + ( 1.0f - t ) * points[i + 1].x;
		p.y = t * points[i].y + ( 1.0f - t ) * points[i + 1].y;
		p.z = t * points[i].z + ( 1.0f - t ) * points[i + 1].z;
	}
	else if ( allowVehicleGeom && !shapes.empty() )
	{
		// Retail 0x00747810 -> 0x00717190: ContactPointGeneration="VEHICLE" generates spread points within geometry volume
		const RA3CpShape &sh = shapes[(size_t)(r % (Int)shapes.size())];
		const Real ux = ( (Real)( ( r >> 3 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uy = ( (Real)( ( r >> 11 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uz = 0.25f + 0.60f * ( (Real)( ( r >> 17 ) & 63 ) / 63.0f );
		const Real rx = sh.major > 0.0f ? sh.major * 0.6f : 5.0f;
		const Real ry = ( sh.type == GEOMETRY_BOX && sh.minor > 0.0f ) ? sh.minor * 0.6f : rx;
		p.x = sh.x + ux * rx;
		p.y = sh.y + uy * ry;
		p.z = sh.z + uz * ( sh.height > 0.0f ? sh.height : rx );
	}
	Real top = 0.0f;
	for ( size_t i = 0; i < shapes.size(); ++i )
		if ( ra3CpTop( shapes[i] ) > top )
			top = ra3CpTop( shapes[i] );
	if ( p.z < 0.1f * top )
		p.z = 0.1f * top;
	if ( p.z > top )
		p.z = top;
	Bool inside = FALSE;
	for ( size_t i = 0; i < shapes.size() && !inside; ++i )
		inside = ra3CpInside( shapes[i], p );
	if ( !inside && !shapes.empty() )
		ra3CpCentre( shapes[0], 0.5f, p );
	if ( from != nullptr && !shapes.empty() && !( victim->isKindOf( KINDOF_INFANTRY ) && n == 1 ) )
	{
		Coord3D a;
		ra3CpToLocal( victim, *from, a );
		if ( !ra3CpRay( shapes, a, p ) )
		{
			Coord3D q;
			ra3CpCentre( shapes[GameLogicRandomValue( 0, (Int)shapes.size() - 1 )], 1.0f / 3.0f, q );
			if ( ra3CpRay( shapes, a, q ) )
				p = q;
			else
				p.zero();
		}
	}
	local = p;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt WeaponTemplate::fireWeaponTemplate
(
	const Object *sourceObj,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Object *victimObj,
	const Coord3D* victimPos,
	const WeaponBonus& bonus,
	Bool isProjectileDetonation,
	Bool ignoreRanges,
	Weapon *firingWeapon,
	ObjectID* projectileID,
	Bool inflictDamage
) const
{

	//-extraLogging
	#if defined(RTS_DEBUG)
		AsciiString targetStr;
		if( TheGlobalData->m_extraLogging )
		{
			if( victimObj )
				targetStr.format( "%s", victimObj->getTemplate()->getName().str() );
			else if( victimPos )
				targetStr.format( "%d,%d,%d", victimPos->x, victimPos->y, victimPos->z );
			else
				targetStr.format( "SELF." );

			DEBUG_LOG( ("%d - WeaponTemplate::fireWeaponTemplate() begin - %s attacking %s",
				TheGameLogic->getFrame(), sourceObj->getTemplate()->getName().str(), targetStr.str() ) );
		}
	#endif
	//end -extraLogging

	//CRCDEBUG_LOG(("WeaponTemplate::fireWeaponTemplate() from %s", DescribeObject(sourceObj).str()));
	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should no longer be -1"));

	if (sourceObj == nullptr || (victimObj == nullptr && victimPos == nullptr))
	{
		//-extraLogging
		#if defined(RTS_DEBUG)
			if( TheGlobalData->m_extraLogging )
				DEBUG_LOG( ("FAIL 1 (sourceObj %d == nullptr || (victimObj %d == nullptr && victimPos %d == nullptr)", sourceObj != 0, victimObj != 0, victimPos != 0) );
		#endif
		//end -extraLogging

		return 0;
	}

	DEBUG_ASSERTCRASH((m_primaryDamage > 0)  ||  (victimObj == nullptr), ("You can't really shoot a zero damage weapon at an Object.") );

	ObjectID sourceID = sourceObj->getID();
	const Coord3D* sourcePos = sourceObj->getPosition();

	Real distSqr;
	ObjectID victimID;
	TBridgeAttackInfo info;
	Coord3D victimPosStorage;
	if (victimObj)
	{
		DEBUG_ASSERTLOG(sourceObj != victimObj, ("*** firing weapon at self -- is this really what you want?"));
		victimPos = victimObj->getPosition();
		victimID = victimObj->getID();

		Coord3D sneakyOffset;
		const AIUpdateInterface* ai = victimObj->getAI();
		if (ai != nullptr && ai->getSneakyTargetingOffset(&sneakyOffset))
		{
			victimPosStorage = *victimPos;
			victimPosStorage.x += sneakyOffset.x;
			victimPosStorage.y += sneakyOffset.y;
			victimPosStorage.z += sneakyOffset.z;

			victimPos = &victimPosStorage;
			// for a sneaky offset, we always target a position rather than an object
			victimObj = nullptr;
			victimID = INVALID_ID;
			distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimPos, ATTACK_RANGE_CALC_TYPE);
		}
		else
		{
			if (victimObj->isKindOf(KINDOF_BRIDGE))
			{
				// Bridges are kind of oddball - they have 2 target points at either end.
				TheTerrainLogic->getBridgeAttackPoints(victimObj, &info);
				distSqr = ThePartitionManager->getDistanceSquared( sourceObj, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE );
				victimPos = &info.attackPoint1;
 				Real distSqr2 = ThePartitionManager->getDistanceSquared( sourceObj, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE );
				if (distSqr > distSqr2)
				{
					// Try the other one.
					distSqr = distSqr2;
					victimPos = &info.attackPoint2;
				}
			}
			else
			{
				distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimObj, ATTACK_RANGE_CALC_TYPE);
			}
		}
	}
	else
	{
		victimID = INVALID_ID;
		distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimPos, ATTACK_RANGE_CALC_TYPE);
	}

//	DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon %s (source=%s, victim=%s)",
//		m_name.str(),sourceObj->getTemplate()->getName().str(),victimObj?victimObj->getTemplate()->getName().str():"null"));

	// OpenCNC (rules 4, E251 12-14, SHOT_NORANGE) GGC_RA3_SHOT_NORANGE_LOG=1: a shot the HEAD's test below would have made empty (prints only)
	static const Bool ra3NoRangeLog = getenv("GGC_RA3_SHOT_NORANGE_LOG") != nullptr && getenv("GGC_RA3_SHOT_NORANGE_LOG")[0] == '1';
	if (ignoreRanges && ra3NoRangeLog && Weapon::ra3ShotNoRangeOn())
	{
		const Real ra3Max = getAttackRange(bonus), ra3Min = getMinimumAttackRange();
		if ((!isLeechRangeWeapon() && distSqr > sqr(ra3Max)) || (distSqr < sqr(ra3Min) && !isProjectileDetonation))
			fprintf(stderr, "[shotnorange] f%u %u %s %s: at %u %s, %.3f off, range %.3f / min %.3f%s: fired\n", TheGameLogic->getFrame(),
				(unsigned)sourceObj->getID(), sourceObj->getTemplate()->getName().str(), m_name.str(), victimObj ? (unsigned)victimObj->getID() : 0u,
				victimObj ? victimObj->getTemplate()->getName().str() : "a point", sqrtf(distSqr), ra3Max, ra3Min, isProjectileDetonation ? " (detonation)" : "");
	}
	//Only perform this check if the weapon isn't a leech range weapon (which can have unlimited range!)
	if( !ignoreRanges && !isLeechRangeWeapon() )
	{
		Real attackRangeSqr = sqr(getAttackRange(bonus));
		if (distSqr > attackRangeSqr)
		{
			//DEBUG_ASSERTCRASH(distSqr < 5*5 || distSqr < attackRangeSqr*1.2f, ("*** victim is out of range (%f vs %f) of this weapon -- why did we attempt to fire?",sqrtf(distSqr),sqrtf(attackRangeSqr)));

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("FAIL 2 (distSqr %.2f > attackRangeSqr %.2f)", distSqr, attackRangeSqr ) );
			#endif
			//end -extraLogging

			return 0;
		}
	}

	if (!ignoreRanges)
	{
		Real minAttackRangeSqr = sqr(getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
		if (distSqr < minAttackRangeSqr && !isProjectileDetonation)
#else
		if (distSqr < minAttackRangeSqr-0.5f && !isProjectileDetonation)
#endif
		{
			DEBUG_ASSERTCRASH(distSqr > minAttackRangeSqr*0.8f, ("*** victim is closer than min attack range (%f vs %f) of this weapon -- why did we attempt to fire?",sqrtf(distSqr),sqrtf(minAttackRangeSqr)));

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("FAIL 3 (distSqr %.2f< minAttackRangeSqr %.2f - 0.5f && !isProjectileDetonation %d)", distSqr, minAttackRangeSqr, isProjectileDetonation ) );
			#endif
			//end -extraLogging

			return 0;
		}
	}

	// OpenCNC (rules 4, E132 12-01, NBM-5 / NUG-7: 75BD90 is an InformTargetNugget's call as its weapon fires, E1;
	// GGC_RA3_INFORM_TARGET_OLD) what it fires at hears of it now (WeaponEffect::ra3InformAtFire)
	if (!isProjectileDetonation && !m_effects.empty())
		WeaponEffect::ra3InformAtFire(this, m_effects, sourceObj, victimObj, victimPos, bonus);
	const char *hitLifeOldEnv = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool ra3HitLifeNew = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
	auto resolveWeaponFX = [&](VeterancyLevel v) -> const FXList *
	{
		const FXList *outFx = isProjectileDetonation ? getProjectileDetonateFX(v) : getFireFX(v);
		// Warheads imported at depth==0 store their detonation FX in FireFX without an EFF_FX entry in m_effects.
		if (!outFx && isProjectileDetonation && ra3HitLifeNew)
		{
			const FXList *fireFx = getFireFX(v);
			if (fireFx)
			{
				Bool hasEffFX = FALSE;
				for (const WeaponEffect *eff : m_effects)
					if (eff && strcmp(eff->getTypeName(), "FX") == 0)
					{
						hasEffFX = TRUE;
						break;
					}
				if (!hasEffFX)
					outFx = fireFx;
			}
		}
		return outFx;
	};
	auto resolveRA3WeaponFX = [&]() -> const RA3FXList *
	{
		if (!m_ra3FireFX)
			return nullptr;
		if (!isProjectileDetonation)
			return m_ra3FireFX;
		if (ra3HitLifeNew)
		{
			Bool hasEffFX = FALSE;
			for (const WeaponEffect *eff : m_effects)
				if (eff && strcmp(eff->getTypeName(), "FX") == 0)
				{
					hasEffFX = TRUE;
					break;
				}
			if (!hasEffFX)
				return m_ra3FireFX;
		}
		return nullptr;
	};
	// call this even if FXList is null, because this also handles stuff like Gun Barrel Recoil
	if (sourceObj && sourceObj->getDrawable())
	{
		Coord3D targetPos;
		if( victimObj )
		{
			victimObj->getGeometryInfo().getCenterPosition( *victimObj->getPosition(), targetPos );
		}
		else
		{
			targetPos.set( *victimPos );
		}
		Real reAngle = getWeaponRecoilAmount();
		Real reDir = reAngle != 0.0f ? (DETMATH_atan2(victimPos->y - sourcePos->y, victimPos->x - sourcePos->x)) : 0.0f;
		VeterancyLevel v = sourceObj->getVeterancyLevel();
		const FXList* fx = resolveWeaponFX(v);
		const RA3FXList* ra3Fx = resolveRA3WeaponFX();

		if ( TheGameLogic->getFrame() < firingWeapon->getSuspendFXFrame() )
		{
			fx = nullptr;
			ra3Fx = nullptr;
		}

		Bool handled;

		// TheSuperHackers @todo: Remove hardcoded KINDOF_MINE check and apply PlayFXWhenStealthed = Yes to the mine weapons instead.

		if (!sourceObj->isLogicallyVisible() &&									// if user watching cannot see us
			!sourceObj->isKindOf(KINDOF_MINE) &&								// and not a mine (which always do the FX, even if hidden)...
			!isPlayFXWhenStealthed() &&											// and not a weapon marked to playwhenstealthed
			!m_ra3UpdateBarrelConditions										// Uprising 0x786C90 +320: always update barrel model conditions
			)
		{
			handled = TRUE;		// then let's just pretend like we did the fx by returning true
		}
		else
		{
			if (m_ra3UpdateBarrelConditions)
			{
				const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
				if (!(rauCompatOld && rauCompatOld[0] == '1') && !(rauWpnOld && rauWpnOld[0] == '1'))
				{
					ModelConditionFlags clearBarrels, setBarrel;
					for (Int bi = 0; bi < 5; ++bi)
						clearBarrels.set((ModelConditionFlagType)(MODELCONDITION_WEAPONBARREL_01 + bi));
					const Int bIdx = specificBarrelToUse >= 0 ? (specificBarrelToUse % 5) : 0;
					setBarrel.set((ModelConditionFlagType)(MODELCONDITION_WEAPONBARREL_01 + bIdx));
					sourceObj->getDrawable()->clearAndSetModelConditionFlags(clearBarrels, setBarrel);
				}
			}
			handled = sourceObj->getDrawable()->handleWeaponFireFX(wslot,
																															specificBarrelToUse,
																															fx,
																															getWeaponSpeed(),
																															reAngle,
																															reDir,
																															&targetPos,
																															getPrimaryDamageRadius(bonus),
																															ra3Fx
																															);
		}

		if (handled == false && (fx != nullptr || ra3Fx != nullptr))
		{
			// bah. just play it at the drawable's pos.
			//DEBUG_LOG(("*** WeaponFireFX not fully handled by the client"));
			const Coord3D* where = isContactWeapon() ? &targetPos : sourceObj->getDrawable()->getPosition();
			if (ra3Fx != nullptr)
				RA3FXList::doFXPos(ra3Fx, where, sourceObj->getDrawable()->getTransformMatrix(), getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
			else
				FXList::doFXPos(fx, where, sourceObj->getDrawable()->getTransformMatrix(), getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
		}
	}
	else if (ra3HitLifeNew)
	{
		// Retail RA3 1.12 WeaponTemplate::fireWeaponTemplate (0x00786C90): logic-only OCL dummy spawners (no Drawable) and
		// world-position temp weapons still play their FireFX at sourcePos / targetPos.
		VeterancyLevel v = sourceObj ? sourceObj->getVeterancyLevel() : LEVEL_REGULAR;
		const FXList *fx = resolveWeaponFX(v);
		const RA3FXList *ra3Fx = resolveRA3WeaponFX();
		if (firingWeapon && TheGameLogic->getFrame() < firingWeapon->getSuspendFXFrame())
		{
			fx = nullptr;
			ra3Fx = nullptr;
		}
		if (fx != nullptr || ra3Fx != nullptr)
		{
			Coord3D targetPos;
			if (victimObj)
				victimObj->getGeometryInfo().getCenterPosition(*victimObj->getPosition(), targetPos);
			else
				targetPos.set(*victimPos);
			const Coord3D *where = isContactWeapon() ? &targetPos : sourcePos;
			if (ra3Fx != nullptr)
				RA3FXList::doFXPos(ra3Fx, where, sourceObj ? sourceObj->getTransformMatrix() : nullptr, getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
			else
				FXList::doFXPos(fx, where, sourceObj ? sourceObj->getTransformMatrix() : nullptr, getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
		}
	}

	// Now do the FireOCL if there is one
	if( sourceObj )
	{
		VeterancyLevel v = sourceObj->getVeterancyLevel();
		const ObjectCreationList *oclToUse = isProjectileDetonation ? getProjectileDetonationOCL(v) : getFireOCL(v);
		if( oclToUse )
			ObjectCreationList::create( oclToUse, sourceObj, nullptr );
	}

	Coord3D projectileDestination = *victimPos; //Need to copy this, as we have a pointer to their actual position
	Real scatterRadius = 0.0f;
	// OpenCNC: Red Alert 3's scatter radius against some objects (ScatterRadiusVsType) instead of ScatterRadius
	Real baseScatterRadius = m_scatterRadius;
	if( victimObj )
	{
		for( size_t i = 0; i < m_scatterVsType.size(); ++i )
		{
			if( m_scatterVsType[i].second && m_scatterVsType[i].second->matches(victimObj, sourceObj) )
			{
				baseScatterRadius = m_scatterVsType[i].first;
				break;
			}
		}
	}
	// OpenCNC (Red Alert 3, IDA round 15, 15.1.2-3: 6F9460 / 6F9550 / 747810): no scatter against infantry in the air; a
	// scatter is a miss at once (no roll for the hit chance); otherwise HitPercentage below 1 rolls once, a miss landing
	// at the target's middle (the angle drawn all the same). A miss is a place: an immediate weapon's damage there, not
	// on the object (unless centred on the shooter); a projectile sent there. (CanBeDodged with a body's DodgePercent:
	// none in the data.) GGC_RA3_MISS_OLD=1: none of it (Generals': the object still hit, the scatter all round)
	const Bool ra3Miss = TheGlobalData->m_ra3Only && !ra3MissOld();
	Bool ra3Missed = FALSE;
	if( ra3Miss && victimObj )
	{
		if( victimObj->isKindOf( KINDOF_INFANTRY ) && victimObj->isAirborneTarget() )
			baseScatterRadius = 0.0f;
		if( baseScatterRadius <= 0.0f && m_ra3HitPercentage < 1.0f && GameLogicRandomValueReal( 0.0f, 1.0f ) > m_ra3HitPercentage )
			ra3Missed = TRUE;
	}
	if( baseScatterRadius > 0.0f || ra3Missed || (m_infantryInaccuracyDist > 0.0f && victimObj && victimObj->isKindOf( KINDOF_INFANTRY )) )
	{
		// This weapon scatters, so clear the victimObj, as we are no longer shooting it directly,
		// and find a random point within the radius to shoot at as victimPos
		scatterRadius = baseScatterRadius;

		// if it's an object, aim at the center, not the ground part (srj)
		PathfindLayerEnum targetLayer = LAYER_GROUND;
		if( victimObj )
		{
			if( victimObj->isKindOf( KINDOF_STRUCTURE ) )
			{
				victimObj->getGeometryInfo().getCenterPosition(*victimObj->getPosition(), projectileDestination);
			}
			if( m_infantryInaccuracyDist > 0.0f && victimObj->isKindOf( KINDOF_INFANTRY ) )
			{
				//If we are firing a weapon that is considered inaccurate against infantry, then add it to
				//the scatter radius!
				scatterRadius += m_infantryInaccuracyDist;
			}
			targetLayer = victimObj->getLayer();
		}

		//victimObj = nullptr; // his position is already in victimPos, if he existed

		Coord3D firingOffset;
		firingOffset.zero();
		if( ra3Miss )
		{
			// (IDA round 15, 15.1.5) on the shooter's side of an object; a miss at radius 0: the target's middle
			ra3Missed = TRUE;
			if( scatterRadius <= 0.0f && victimObj )
				victimObj->getGeometryInfo().getCenterPosition( *victimObj->getPosition(), projectileDestination );
			scatterRadius = ra3MissOffset( scatterRadius, sourcePos, victimPos, victimObj != nullptr, firingOffset.x, firingOffset.y );
			// (GGC_RA3_MISS_LOG=1: each miss, and how far round from the way to the shooter it fell)
			static const Bool missLog = getenv("GGC_RA3_MISS_LOG") && getenv("GGC_RA3_MISS_LOG")[0] == '1';
			if( missLog )
			{
				Real off = 0.0f;
				if( scatterRadius > 0.0f && victimObj )
				{
					off = (DETMATH_atan2( firingOffset.y, firingOffset.x ) - DETMATH_atan2( sourcePos->y - victimPos->y, sourcePos->x - victimPos->x )) * 180.0f / PI;
					while( off > 180.0f ) off -= 360.0f;
					while( off < -180.0f ) off += 360.0f;
				}
				fprintf( stderr, "[ra3miss] f%u %s %s at %s: %.1f out, %.0f deg from the way to the shooter%s\n", TheGameLogic->getFrame(),
					m_name.str(), sourceObj ? sourceObj->getTemplate()->getName().str() : "-", victimObj ? victimObj->getTemplate()->getName().str() : "a place",
					scatterRadius, off, getProjectileTemplate() == nullptr ? " (immediate: damage there)" : "" );
			}
		}
		else
		{
		//Randomize the scatter radius (sometimes it can be more accurate than others)
		scatterRadius = GameLogicRandomValueReal( 0, scatterRadius );
		Real scatterAngleRadian = GameLogicRandomValueReal( 0, 2*PI );

		firingOffset.x = scatterRadius * Cos( scatterAngleRadian );
		firingOffset.y = scatterRadius * Sin( scatterAngleRadian );
		}

		projectileDestination.x += firingOffset.x;
		projectileDestination.y += firingOffset.y;
		// (a miss at radius 0 stays at the target's middle)
		if( !ra3Missed || scatterRadius > 0.0f )
		{

		//What's suddenly become crucially important is to FIRE at the ground at this location!!!
		//If we aim for the center point of our target and miss, the shot will go much farther than
		//we expect!
		// srj sez: we should actually fire at the layer the victim is on, if possible, in case it is on a bridge...
		projectileDestination.z = TheTerrainLogic->getLayerHeight( projectileDestination.x, projectileDestination.y, targetLayer );
		// OpenCNC (Red Alert 3, R5.13): over the sea, at its surface (where what floats is, and where a shell goes off:
		// Object::getHeightAboveTerrain); at the sea floor the shell would hit the water halfway and never reach a ship
		Real waterZ;
		if( TheGlobalData->m_ra3Only && targetLayer == LAYER_GROUND &&
		    TheTerrainLogic->isUnderwater( projectileDestination.x, projectileDestination.y, &waterZ ) && waterZ > projectileDestination.z )
			projectileDestination.z = waterZ;
		}
	}

	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		// see if we need to be called back at a later point to deal the damage.
		Coord3D v;
		v.x = victimPos->x - sourcePos->x;
		v.y = victimPos->y - sourcePos->y;
		v.z = victimPos->z - sourcePos->z;
		// don't round the result; we WANT a fractional-frame-delay in this case.
		Real delayInFrames = (v.length() / getWeaponSpeed());
		// OpenCNC (rules 4, E248 12-13, BITE_SPLIT) a split flight's landing (RA3SelfProjectileUpdate::detonate): its warheads now, as the
		// original's ProjectileNugget warhead where its projectile goes off (t50a e-2: F+3, our landing frame)
		if (RA3BezierProjectileUpdate::ra3LandsNow())
			delayInFrames = 0.0f;

		ObjectID damageID = getDamageDealtAtSelfPosition() ? INVALID_ID : victimID;

		if( firingWeapon->isLaser() )
		{
			if( scatterRadius <= getPrimaryDamageRadius( bonus ) || scatterRadius <= getSecondaryDamageRadius( bonus ) )
			{
				//The laser is close enough to damage the object, so just hit it directly. Some victim objects
				//adjust the laser's position to prevent it from hitting the ground.
				if( victimObj )
				{
					projectileDestination.set( *victimObj->getPosition() );
				}
				firingWeapon->createLaser( sourceObj, victimObj, &projectileDestination );
			}
			else
			{
				//We are missing our intended target, so now we want to aim at the ground at the projectile offset.
				damageID = INVALID_ID;
				firingWeapon->createLaser( sourceObj, nullptr, &projectileDestination );
			}
			if( inflictDamage )
			{
				dealDamageInternal( sourceID, damageID, &projectileDestination, bonus, isProjectileDetonation, INVALID_ID,
					WeaponSet::ra3IsSourceForceAttacking( sourceObj ) );
			}
			return TheGameLogic->getFrame();
		}

		const Coord3D* damagePos = getDamageDealtAtSelfPosition() ? sourcePos : victimPos;
		// (IDA round 15, 15.1.5: 747810 / 75A5D0) Red Alert 3: a miss is a place, the damage there and not on the object
		// (centred on the shooter as ever)
		if( ra3Missed && !getDamageDealtAtSelfPosition() )
		{
			damageID = INVALID_ID;
			damagePos = &projectileDestination;
		}
		if (delayInFrames < 1.0f)
		{
			// go ahead and do it now
			//DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon immediately!"));
			if( inflictDamage )
			{
				// (test9) Red Alert 3: centred on the shooter, the object fired at is still the one always reached (a
				// Peacekeeper force-firing at its own: the original hurts it and throws it down). GGC_RA3_SELFPOS_TARGET_OLD=1:
				// only RadiusDamageAffects, as before
				const Bool selfPosOld = GGC_LOGIC_ENV("GGC_RA3_SELFPOS_TARGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_SELFPOS_TARGET_OLD")[0] == '1';
				// (IDA round 15, 15.6.3: 713950 / 6F9410) the original has no "the one fired at" rule: a forced attack
				// lets RadiusDamageAffects' relationships through for everything it reaches (the shooter itself still
				// only with SELF; the filters, the arc as ever). GGC_RA3_FORCED_RADIUS_OLD=1: the one fired at only, as
				// after test9
				const Bool forcedOld = GGC_LOGIC_ENV("GGC_RA3_FORCED_RADIUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_FORCED_RADIUS_OLD")[0] == '1';
				const Bool ra3 = TheGlobalData->m_ra3Only;
				const ObjectID intendedID = getDamageDealtAtSelfPosition() && ra3 && !selfPosOld && (forcedOld || selfPosOld) ? victimID : INVALID_ID;
				const Bool forced = (ra3 && !selfPosOld && !forcedOld && sourceObj && sourceObj->getAI() &&
					sourceObj->getAI()->getAIStateType() == AI_FORCE_ATTACK_OBJECT) ||
					WeaponSet::ra3IsSourceForceAttacking(sourceObj);
				// OpenCNC (rules 4, E48 11-27, M-31; R39-01 (a), E1 + t22g-2 E3: the Peacekeepers' shotgun hits on a building at
				// the building's position, the weapon's target) centred on the shooter, its damage has no victim: the object it
				// was fired at kept for where it lands on a building's pieces (RA3BuildingDestruction; data only)
				RA3BuildingDestruction::AimScope aim(this, sourceID, getDamageDealtAtSelfPosition() ? victimID : INVALID_ID);
				dealDamageInternal(sourceID, damageID, damagePos, bonus, isProjectileDetonation, intendedID, forced);
			}

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("EARLY 4 (delayed damage applied now)") );
			#endif
			//end -extraLogging


			return TheGameLogic->getFrame();
		}
		else
		{
			UnsignedInt when = 0;
			if( TheWeaponStore && inflictDamage )
			{
				UnsignedInt delayInWholeFrames = REAL_TO_INT_CEIL(delayInFrames);
				when = TheGameLogic->getFrame() + delayInWholeFrames;
				//DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon in %d frames (= %d)!", delayInWholeFrames,when));
				TheWeaponStore->setDelayedDamage(this, damagePos, when, sourceID, damageID, bonus);
			}

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("EARLY 5 (delaying damage applied until frame %d)", when ) );
			#endif
			//end -extraLogging


			return when;
		}
	}
	else	// must be a projectile
	{
		Player *owningPlayer = sourceObj->getControllingPlayer(); //Need to know so missiles don't collide with firer
		// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) a veteran shooter's own projectile (ra3VetProjectile; the normal one as before)
		Object *projectile = TheThingFactory->newObject( ra3VetProjectile( sourceObj, 0, getProjectileTemplate() ), owningPlayer->getDefaultTeam() );
		projectile->setProducer(sourceObj);

		//If the player has battle plans (America Strategy Center), then apply those bonuses
		//to this object if applicable. Internally it validates certain kinds of objects.
		//When projectiles are created, weapon bonuses such as damage may get applied.
		if( owningPlayer->getNumBattlePlansActive() > 0 )
		{
			owningPlayer->applyBattlePlanBonusesForObject( projectile );
		}


		//Store the project ID in the object as the last projectile fired!
		if (projectileID)
			*projectileID = projectile->getID();

		// Notify special power tracking
		SpecialPowerCompletionDie *die = sourceObj->findSpecialPowerCompletionDie();
		if (die)
		{
			die->notifyScriptEngine();
			die = projectile->findSpecialPowerCompletionDie();
			if (die)
			{
				die->setCreator(INVALID_ID);
			}
		}
		else
		{
			die = projectile->findSpecialPowerCompletionDie();
			if (die)
			{
				die->setCreator(sourceObj->getID());
			}
		}

		firingWeapon->newProjectileFired( sourceObj, projectile, victimObj, victimPos );//The actual logic weapon needs to know this was created.

		ProjectileUpdateInterface* pui = nullptr;
		for (BehaviorModule** u = projectile->getBehaviorModules(); *u; ++u)
		{
			if ((pui = (*u)->getProjectileUpdateInterface()) != nullptr)
				break;
		}
		if (!m_ra3Projectiles.empty())
		{
			// OpenCNC (Red Alert 3, R5.10): several, each at its place
			launchRA3Projectiles( sourceObj, projectile, &projectileDestination, victimPos, wslot, specificBarrelToUse, victimObj );
		}
		else if (pui)
		{
			VeterancyLevel v = sourceObj->getVeterancyLevel();
			if( scatterRadius > 0.0f || ra3Missed )
			{
				//With a scatter radius, don't follow the victim (overriding the intent).
				// (OpenCNC, IDA round 15: a Red Alert 3 miss at radius 0 too: to the target's middle as it was)
				pui->projectileLaunchAtObjectOrPosition( nullptr, &projectileDestination, sourceObj, wslot, specificBarrelToUse, this, m_projectileExhausts[v] );
			}
			else
			{
				pui->projectileLaunchAtObjectOrPosition(victimObj, &projectileDestination, sourceObj, wslot, specificBarrelToUse, this, m_projectileExhausts[v]);
			}
			// OpenCNC (R11.2 (8)): what it was fired at, for its warheads with HitStoredTarget (RA3ProjectileEnd), whatever
			// its scatter
			pui->setStoredTarget(victimObj ? victimObj->getID() : INVALID_ID);
			// (rules 4, round 24 D 24.10 (d), E1: only the original's request at an object carries its victim, +28) fired
			// at an object and not scattered: its end may count the stored target as a direct hit (splashSpares)
			// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM; R52A-4, 75A7B2-75A7D9, E2: a scattered or missed
			// request drops its victim, but not a bridge's part; the original's oddity, r52_result_A 17 no. 2: kept) fired at a bridge's
			// part: direct whatever its scatter. GGC_RA3_BRIDGE_PART_VICTIM_OLD=1: as before
			pui->setDirectShot(victimObj != nullptr && (!(scatterRadius > 0.0f || ra3Missed) || RA3ProjectileEnd::ra3BridgePartDirect(victimObj)));
		}
		else
		{
			//DEBUG_CRASH(("Projectiles should implement ProjectileUpdateInterface!"));
			// actually, this is ok, for things like Firestorm.... (srj)
			projectile->setPosition(&projectileDestination);
		}

		//If we're launching a missile at a unit with valid countermeasures, then communicate it
		if( projectile->isKindOf( KINDOF_SMALL_MISSILE ) && victimObj && victimObj->hasCountermeasures() )
		{
			const AIUpdateInterface *ai = victimObj->getAI();
			//Only allow jets not currently supersonic to launch countermeasures
			if( ai && ai->getCurLocomotorSetType() != LOCOMOTORSET_SUPERSONIC )
			{
				//This function will determine now whether or not the fired projectile will be diverted to
				//an available decoy flare.
				victimObj->reportMissileForCountermeasures( projectile );
			}

		}
		//-extraLogging
		#if defined(RTS_DEBUG)
			if( TheGlobalData->m_extraLogging )
				DEBUG_LOG( ("DONE") );
		#endif
		//end -extraLogging

		return 0;
	}
}

//-------------------------------------------------------------------------------------------------
#if RETAIL_COMPATIBLE_CRC || PRESERVE_UNRELIABLE_FIRESTORMS
void WeaponTemplate::trimOldHistoricDamage() const
{
	UnsignedInt expirationDate = TheGameLogic->getFrame() - TheGlobalData->m_historicDamageLimit;
	while (!m_historicDamage.empty())
	{
		HistoricWeaponDamageInfo& h = m_historicDamage.front();
		if (h.frame <= expirationDate)
		{
			m_historicDamage.pop_front();
			continue;
		}
		else
		{
			// since they are in strict chronological order,
			// stop as soon as we get to a nonexpired one
			break;
		}
	}
}
#else
void WeaponTemplate::trimOldHistoricDamage() const
{
	if (m_historicDamage.empty())
		return;

	const UnsignedInt currentFrame = TheGameLogic->getFrame();
	const UnsignedInt expirationFrame = currentFrame - m_historicBonusTime;

	HistoricWeaponDamageList::iterator it = m_historicDamage.begin();

	while (it != m_historicDamage.end())
	{
		if (it->frame <= expirationFrame)
			it = m_historicDamage.erase(it);
		else
			break;
	}
}
#endif

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::trimTriggeredHistoricDamage() const
{
	HistoricWeaponDamageList::iterator it = m_historicDamage.begin();

	while (it != m_historicDamage.end())
	{
		if (it->triggerId == m_historicDamageTriggerId)
			it = m_historicDamage.erase(it);
		else
			++it;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool is2DDistSquaredLessThan(const Coord3D& a, const Coord3D& b, Real distSqr)
{
	Real da = sqr(a.x - b.x) + sqr(a.y - b.y);
	return da <= distSqr;
}

//-------------------------------------------------------------------------------------------------
#if RETAIL_COMPATIBLE_CRC || PRESERVE_UNRELIABLE_FIRESTORMS
void WeaponTemplate::processHistoricDamage(const Object* source, const Coord3D* pos) const
{
	//
	/** @todo We need to rewrite the historic stuff ... if you fire 5 missiles, and the 5th,
	// one creates a firestorm ... and then half a second later another volley of 5 missiles
	// come in, the second wave of 5 missiles would all do a historic weapon, making 5 more
	// firestorms (CBD) */
	//

	if( m_historicBonusCount > 0 && m_historicBonusWeapon != this )
	{
		trimOldHistoricDamage();

		Real radSqr = m_historicBonusRadius * m_historicBonusRadius;
		Int count = 0;
		UnsignedInt frameNow = TheGameLogic->getFrame();
		UnsignedInt oldestThatWillCount = frameNow - m_historicBonusTime; // Anything before this frame is "more than two seconds ago" eg
		for( HistoricWeaponDamageList::const_iterator it = m_historicDamage.begin(); it != m_historicDamage.end(); ++it )
		{
			if( it->frame >= oldestThatWillCount &&
					is2DDistSquaredLessThan( *pos, it->location, radSqr ) )
			{
				// This one is close enough in time and distance, so count it. This is tracked by template since it applies
				// across units, so don't try to clear historicDamage on success in here.
				++count;
			}
		}

		if( count >= m_historicBonusCount - 1 )	// minus 1 since we include ourselves implicitly
		{
		  TheWeaponStore->createAndFireTempWeapon(m_historicBonusWeapon, source, pos);

			/** @todo E3 hack! Clear the list for now to make sure we don't have multiple firestorms
				* remove this when the branches merge back into one.  What is causing the
				* multiple firestorms, who is to say ... this is a plug, not a fix! */
			m_historicDamage.clear();

		}
		else
		{

			// add AFTER checking for historic stuff
			m_historicDamage.push_back( HistoricWeaponDamageInfo(frameNow, *pos) );

		}

	}
}
#else
void WeaponTemplate::processHistoricDamage(const Object* source, const Coord3D* pos) const
{
	if (m_historicBonusCount > 0 && m_historicBonusWeapon != this)
	{
		trimOldHistoricDamage();

		++m_historicDamageTriggerId;

		const Int requiredCount = m_historicBonusCount - 1; // minus 1 since we include ourselves implicitly
		if (m_historicDamage.size() >= requiredCount)
		{
			const Real radSqr = m_historicBonusRadius * m_historicBonusRadius;
			Int count = 0;

			for (HistoricWeaponDamageList::iterator it = m_historicDamage.begin(); it != m_historicDamage.end(); ++it)
			{
				if (is2DDistSquaredLessThan(*pos, it->location, radSqr))
				{
					// This one is close enough in time and distance, so count it. This is tracked by template since it applies
					// across units, so don't try to clear historicDamage on success in here.
					it->triggerId = m_historicDamageTriggerId;

					if (++count == requiredCount)
					{
						TheWeaponStore->createAndFireTempWeapon(m_historicBonusWeapon, source, pos);
						trimTriggeredHistoricDamage();
						return;
					}
				}
			}
		}

		// add AFTER checking for historic stuff
		m_historicDamage.push_back(HistoricWeaponDamageInfo(TheGameLogic->getFrame(), *pos));
	}
}
#endif

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation,
	ObjectID intendedID, Bool forced) const
{
	if (sourceID == 0)	// must have a source
		return;

	if (victimID == 0 && pos == nullptr)	// must have some sort of destination
		return;

	Object *source = TheGameLogic->findObjectByID(sourceID);	// might be null...

	processHistoricDamage(source, pos);

	// what the weapon does where it hits: its Effect blocks, else its standard damage
	WeaponHit hit;
	hit.weapon = this;
	hit.sourceID = sourceID;
	hit.victimID = victimID;
	hit.intendedID = intendedID;
	hit.forced = forced;
	hit.pos = pos;
	hit.bonus = &bonus;
	hit.isProjectileDetonation = isProjectileDetonation;
	hit.depth = 0;
	applyEffects(hit);
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::dealStandardDamage(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const
{
	Object *source = TheGameLogic->findObjectByID(sourceID);	// might be null...

//DEBUG_LOG(("WeaponTemplate::dealDamageInternal: dealing damage %s at frame %d",m_name.str(),TheGameLogic->getFrame()));

	// if there's a specific victim, use it's pos (overriding the value passed in)
	Object *primaryVictim = victimID ? TheGameLogic->findObjectByID(victimID) : nullptr;	// might be null...
	if (primaryVictim)
	{
		pos = primaryVictim->getPosition();
	}

	DamageType damageType = getDamageType();
	DeathType deathType = getDeathType();
	ObjectStatusTypes damageStatusType = getDamageStatusType();
	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		SimpleObjectIterator *iter;
		Object *curVictim;
		Real curVictimDistSqr;

		Real primaryRadius = getPrimaryDamageRadius(bonus);
		Real secondaryRadius = getSecondaryDamageRadius(bonus);
		Real primaryDamage = getPrimaryDamage(bonus);
		Real secondaryDamage = getSecondaryDamage(bonus);
		Int affects = getAffectsMask();

		DEBUG_ASSERTCRASH(secondaryRadius >= primaryRadius || secondaryRadius == 0.0f, ("secondary radius should be >= primary radius (or zero)"));

		Real primaryRadiusSqr = sqr(primaryRadius);
		Real radius = max(primaryRadius, secondaryRadius);
		if (radius > 0.0f)
		{
			iter = ThePartitionManager->iterateObjectsInRange(pos, radius, DAMAGE_RANGE_CALC_TYPE);
			curVictim = iter->firstWithNumeric(&curVictimDistSqr);
		}
		else
		{
			//DEBUG_ASSERTCRASH(primaryVictim != nullptr, ("weapons without radii should always pass in specific victims"));
			// check against victimID rather than primaryVictim, since we may have targeted a legitimate victim
			// that got killed before the damage was dealt... (srj)
			//DEBUG_ASSERTCRASH(victimID != 0, ("weapons without radii should always pass in specific victims"));
			iter = nullptr;
			curVictim = primaryVictim;
			curVictimDistSqr = 0.0f;

			if( affects & WEAPON_KILLS_SELF )
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = damageType;
				damageInfo.in.m_deathType = deathType;
				damageInfo.in.m_sourceID = sourceID;
				damageInfo.in.m_sourcePlayerMask = 0;
				damageInfo.in.m_damageStatusType = damageStatusType;
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				source->attemptDamage( &damageInfo );
				return;
			}
		}
		MemoryPoolObjectHolder hold(iter);

		for (; curVictim != nullptr; curVictim = iter ? iter->nextWithNumeric(&curVictimDistSqr) : nullptr)
		{
			const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
			if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(curVictim, "NOT_IN_WORLD"))
				continue;
			Bool killSelf = false;
			// OpenCNC (Red Alert 3, bridges, commit 4b; test15's C2): a Red Alert 3 bridge's part is hurt only as the shot's
			// target, not by another's blast (RA3BridgeBuilderBehavior::splashSpares; Generals: never)
			if (RA3BridgeBuilderBehavior::splashSpares(curVictim, victimID, INVALID_ID, damageType == DAMAGE_HEALING))
				continue;
			if (source != nullptr)
			{
				// anytime something is designated as the "primary victim" (ie, the direct target
				// of the weapon), we ignore all the "affects" flags.
				if (curVictim != primaryVictim)
				{

					if( (affects & WEAPON_KILLS_SELF) && source == curVictim )
					{
						killSelf = true;
					}
					else
					{

						// should object ever be allowed to damage themselves? methinks not...
						// exception: a few weapons allow this (eg, for suicide bombers).
						if( (affects & WEAPON_AFFECTS_SELF) == 0 )
						{
							// Remember that source is a missile for some units, and they don't want to injure them'selves' either
							if( source == curVictim || source->getProducerID() == curVictim->getID() )
							{
								//DEBUG_LOG(("skipping damage done to SELF..."));
								continue;
							}
						}

						if( affects & WEAPON_DOESNT_AFFECT_SIMILAR )
						{
							//This means we probably are affecting allies, but don't want to kill nearby members that are the same type as us.
							//A good example are a group of terrorists blowing themselves up. We don't want to cause a domino effect that kills
							//all of them.
							if( source->getTemplate()->isEquivalentTo(curVictim->getTemplate()) && source->getRelationship( curVictim ) == ALLIES )
							{
								continue;
							}
						}

						if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) != 0 && curVictim->isSignificantlyAboveTerrain())
						{
							continue;
						}

						/*
							The idea here is: if its our ally(/enemies), AND it's not the direct target, AND the weapon doesn't
							do radius-damage to allies(/enemies)... skip it.
						*/
						Relationship r = curVictim->getRelationship(source);
						Int requiredMask;
						if (r == ALLIES)
							requiredMask = WEAPON_AFFECTS_ALLIES;
						else if (r == ENEMIES)
							requiredMask = WEAPON_AFFECTS_ENEMIES;
						else /* r == NEUTRAL */
							requiredMask = WEAPON_AFFECTS_NEUTRALS;

						if( !(affects & requiredMask) )
						{
							//Skip if we aren't affected by this weapon.
							continue;
						}
					}
				}
			}

			DamageInfo damageInfo;
			damageInfo.in.m_damageType = damageType;
			damageInfo.in.m_deathType = deathType;
			damageInfo.in.m_sourceID = sourceID;
			damageInfo.in.m_sourcePlayerMask = 0;
			damageInfo.in.m_damageStatusType = damageStatusType;

			Coord3D damageDirection;
			damageDirection.zero();
			if( curVictim && source )
			{
				damageDirection.set( *curVictim->getPosition() );
				damageDirection.sub( *source->getPosition() );
			}

			Real allowedAngle = getRadiusDamageAngle();
			if( allowedAngle < PI )
			{
				if( curVictim == nullptr  ||  source == nullptr )
					continue; // We are directional damage, but can't figure out our direction.  Just bail.

				// People can only be hit in a cone oriented as the firer is oriented
				Vector3 sourceVector = source->getTransformMatrix()->Get_X_Vector();
				Vector3 damageVector(damageDirection.x, damageDirection.y, damageDirection.z);
				sourceVector.Normalize();
				damageVector.Normalize();

				// These are now normalized, so the dot productis actually the Cos of the angle they form
				// A smaller Cos would mean a more obtuse angle
				if( Vector3::Dot_Product(sourceVector, damageVector) < Cos(allowedAngle) )
					continue;// Too far to the side, can't hurt them.
			}

			// Grab the vector between the source object causing the damage and the victim in order that we can
			// simulate a shockwave pushing objects around
			damageInfo.in.m_shockWaveAmount = m_shockWaveAmount;
			if (damageInfo.in.m_shockWaveAmount > 0.0f)
			{
				// Calculate the vector of the shockwave
				Coord3D shockWaveVector = damageDirection;

				// Guard against zero vector. Make vector straight up if that is the case
				if (fabs(shockWaveVector.x) < WWMATH_EPSILON &&
						fabs(shockWaveVector.y) < WWMATH_EPSILON &&
						fabs(shockWaveVector.z) < WWMATH_EPSILON)
				{
					shockWaveVector.z = 1.0f;
				}

				// Populate the damage information with the shockwave information
				damageInfo.in.m_shockWaveVector = shockWaveVector;
				damageInfo.in.m_shockWaveRadius = m_shockWaveRadius;
				damageInfo.in.m_shockWaveTaperOff = m_shockWaveTaperOff;
			}

      if (source && source->getControllingPlayer()) {
				damageInfo.in.m_sourcePlayerMask = source->getControllingPlayer()->getPlayerMask();
			}
			// note, don't bother with damage multipliers here...
			// that's handled internally by the attemptDamage() method.
			damageInfo.in.m_amount = (curVictimDistSqr <= primaryRadiusSqr) ? primaryDamage : secondaryDamage;

			if( killSelf )
			{
				//Deal enough damage to kill yourself. I thought about getting the current health and applying
				//enough unresistable damage to die... however it's possible that we have different types of
				//deaths based on damage type and/or the possibility to resist certain damage types and
				//surviving -- so instead, I'm blindly inflicting a very high value of the intended damage type.
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				//BodyModuleInterface* body = curVictim->getBodyModule();
				//if( body )
				//{
				//	Real curVictimHealth = curVictim->getBodyModule()->getHealth();
				//	damageInfo.in.m_amount = __max( damageInfo.in.m_amount, curVictimHealth );
				//}
			}

			// if the damage-dealer is a projectile, designate the damage as done by its launcher, not the projectile.
			// this is much more useful for the AI...
			if (source && source->isKindOf(KINDOF_PROJECTILE))
			{
				for (BehaviorModule** u = source->getBehaviorModules(); *u; ++u)
				{
					ProjectileUpdateInterface* pui = (*u)->getProjectileUpdateInterface();
					if (pui != nullptr)
					{
						damageInfo.in.m_sourceID = pui->projectileGetLauncherID();
						break;
					}
				}
			}

			RA3DamageWeaponScope weaponScope(this);
			curVictim->attemptDamage(&damageInfo);
			//DEBUG_ASSERTLOG(damageInfo.out.m_noEffect, ("WeaponTemplate::dealDamageInternal: dealt to %s %08lx: attempted %f, actual %f (%f)",
			//	curVictim->getTemplate()->getName().str(),curVictim,
			//	damageInfo.in.m_amount, damageInfo.out.m_actualDamageDealt, damageInfo.out.m_actualDamageClipped));
		}
	}
	else
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WeaponStore::WeaponStore()
{
}

//-------------------------------------------------------------------------------------------------
WeaponStore::~WeaponStore()
{
	deleteAllDelayedDamage();

	for (size_t i = 0; i < m_weaponTemplateVector.size(); i++)
	{
		WeaponTemplate* wt = m_weaponTemplateVector[i];
		deleteInstance(wt);
	}
	m_weaponTemplateVector.clear();
	m_weaponTemplateHashMap.clear();
	WeaponEffect::deleteAll();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b: E203-TW1, R47B-17, R50-28) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3TempDrawsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TEMP_WEAPON_DRAWS_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E222, TW1) GGC_RA3_TEMP_DRAWS_LOG=1: [tempdraw] lines (prints only)
static Bool ra3TempDrawsLog()
{
	static const Bool on = getenv("GGC_RA3_TEMP_DRAWS_LOG") != nullptr && getenv("GGC_RA3_TEMP_DRAWS_LOG")[0] == '1';
	return on;
}

/// (E222, TW1) the next temporary weapon made is StrafeAreaUpdate's state weapon (WeaponStore::RA3StateWeaponScope); (R50-28 (1)) an
/// ability's (WeaponStore::RA3AbilityWeaponScope)
static Bool s_ra3StateWeaponNext = FALSE;
static Bool s_ra3AbilityWeaponNext = FALSE;

WeaponStore::RA3StateWeaponScope::RA3StateWeaponScope()
{
	s_ra3StateWeaponNext = TRUE;
}

WeaponStore::RA3StateWeaponScope::~RA3StateWeaponScope()
{
	s_ra3StateWeaponNext = FALSE;
}

WeaponStore::RA3AbilityWeaponScope::RA3AbilityWeaponScope()
{
	s_ra3AbilityWeaponNext = TRUE;
}

WeaponStore::RA3AbilityWeaponScope::~RA3AbilityWeaponScope()
{
	s_ra3AbilityWeaponNext = FALSE;
}

/// (E222, TW1) a weapon createAndFireTempWeapon / createAndForceFireTempWeapon makes: temporary, unless the scope says it is
/// StrafeAreaUpdate's (that one only: a weapon its shot makes is temporary again); an ability's when its scope says so (that one only)
static void ra3MarkTempWeapon( Weapon *w, const Object *source )
{
	if (s_ra3StateWeaponNext)
	{
		s_ra3StateWeaponNext = FALSE;
		if (ra3TempDrawsLog() && source != nullptr)
			fprintf(stderr, "[tempdraw] f%u %u %s %s: a state weapon (StrafeAreaUpdate's): its draws as before\n", TheGameLogic->getFrame(),
				(unsigned)source->getID(), source->getTemplate()->getName().str(), w->getName().str());
		return;
	}
	w->ra3SetTemp();
	if (s_ra3AbilityWeaponNext)
	{
		s_ra3AbilityWeaponNext = FALSE;
		w->ra3SetAbility();
	}
}

Bool Weapon::ra3TempNoDraws( const Object *source, Bool detonation ) const
{
	if (!(m_ra3Temp || detonation) || source == nullptr || !m_template->hasRA3Times() || !ra3TempDrawsOn() ||
		OpenCNCRules::ruleSetOf(source) != OpenCNCRules::RULESET_RA3)
		return FALSE;
	if (ra3TempDrawsLog())
		fprintf(stderr, "[tempdraw] f%u %u %s %s: a %s's shot: no FiringDuration, CoolDown or Reload drawn\n", TheGameLogic->getFrame(),
			(unsigned)source->getID(), source->getTemplate()->getName().str(), getName().str(), detonation ? "detonation" : "temporary weapon");
	return TRUE;
}

/*static*/ Bool Weapon::ra3ReacquireOrderOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REACQUIRE_ORDER_OLD");
	return TheGlobalData->m_ra3Only && ra3ReacquireOn() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3ReacquireTempOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REACQUIRE_TEMP_OLD");
	return TheGlobalData->m_ra3Only && ra3ReacquireOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 TEMP_AIM_BASE: R51-12 = R51B-40 / -41, r51_result_B-cont 8: Weapon_ctor 6FE7D0
	leaves +0x62 (a kept point) 0, the point -1 and +0x5C -1, E2; 79F930 / 79F9F0 call neither 747810 nor 75A070, E1; 790D80 -> 75A5D0
	takes the victim's +0x38 (its position) and 6FEDD0 with +0x62 == 0 leaves it, E2 + E1; the projectiles 7BB870 / 7B0040 fall to the
	victim's +56 too, E1) a temporary weapon's (not an ability's: 7CBA60 keeps its one point) projectile at an object: at the victim's
	position, no contact point drawn (E222-RQ-AIM's STAND-IN, the projectile's own draw, made the original's). Under
	GGC_RA3_REACQUIRE_TEMP_OLD; GGC_RA3_TEMP_AIM_BASE_OLD=1: as before */
//-------------------------------------------------------------------------------------------------
Bool Weapon::ra3AimsAtBase() const
{
	if (!m_ra3Temp || m_ra3Ability || !ra3ReacquireTempOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TEMP_AIM_BASE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E222, R47B-17) GGC_RA3_REACQUIRE_LOG=1: [reacq] lines (prints only)
static Bool ra3ReacqLog()
{
	static const Bool on = getenv("GGC_RA3_REACQUIRE_LOG") != nullptr && getenv("GGC_RA3_REACQUIRE_LOG")[0] == '1';
	return on;
}

/*static*/ void Weapon::ra3ReacquireStep( Object *owner )
{
	if (owner == nullptr || !ra3ReacquireOrderOn() || owner->isEffectivelyDead() || OpenCNCRules::ruleSetOf(owner) != OpenCNCRules::RULESET_RA3)
		return;
	// (R48-A2, E2; R48T-13, E3) the weapon set's update (mask 0x8) runs only while HELD is the most its object is disabled by: a change
	// is seen when it runs again
	if (!RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled(owner))
		return;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
	ObjectID id = INVALID_ID;
	Coord3D pos = { 0.0f, 0.0f, 0.0f };
	const Int kind = ai ? ai->ra3SyncTarget(id, pos) : 0;
	Object *victim = kind == 1 ? TheGameLogic->findObjectByID(id) : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
	{
		Weapon *w = owner->getWeaponInWeaponSlot((WeaponSlotType)k);
		if (w == nullptr)
			continue;
		// 75A070: the target against the one stored (+32 / +48 / +36..+44): another object or another point (4FDC00) -> changed. (R50-28
		// (2)) the cache is the slot's: a new weapon set's weapons have it carried (WeaponSet::updateWeaponSet), so nothing is chosen again
		// for the change of set
		const Bool changed = kind != w->m_ra3SetKind || (kind == 1 && id != w->m_ra3SetID) ||
			(kind == 2 && (pos.x != w->m_ra3SetPos.x || pos.y != w->m_ra3SetPos.y || pos.z != w->m_ra3SetPos.z));
		if (!changed)
			continue;
		// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": DROP, R52TB-2: the weapon of a turret that gave
		// the assigned target up does not choose its contact point again) not noted either: chosen when its turret takes the target
		// back. GGC_RA3_SLOT_TURRET_DROP_OLD=1: as before
		if (victim != nullptr && ai != nullptr && ai->ra3TurretDroppedFor((WeaponSlotType)k))
			continue;
		w->m_ra3SetKind = kind;
		w->m_ra3SetID = kind == 1 ? id : INVALID_ID;
		if (kind == 2)
			w->m_ra3SetPos = pos;
		else
			w->m_ra3SetPos.zero();
		if (victim != nullptr)
		{
			// STAND-IN: chosen on it since the change already (its shot or its PreFire came first: the reacquire at a new victim) -> not again
			if (w->m_ra3AimVictim == victim->getID())
				continue;
			w->ra3Reacquire(owner, victim);
			if (ra3ReacqLog())
				fprintf(stderr, "[reacq] f%u %u %s %s: the target changed to %u %s: chosen again (75A070)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), (unsigned)victim->getID(), victim->getTemplate()->getName().str());
		}
		else
		{
			// none or a point (+98 / +88 cleared): the kept point dropped; an object later is a new victim
			w->m_ra3AimValid = FALSE;
			w->m_ra3AimVictim = INVALID_ID;
			if (ra3ReacqLog())
				fprintf(stderr, "[reacq] f%u %u %s %s: the target changed to %s: the kept point dropped (75A070)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), kind == 2 ? "a point" : "none");
		}
	}
}

void Weapon::ra3ReacquireAtFireEnd( const Object *owner )
{
	if (owner == nullptr || !ra3ReacquireOrderOn() || OpenCNCRules::ruleSetOf(owner) != OpenCNCRules::RULESET_RA3)
		return;
	const Int when = m_template->getRA3ReAcquire();
	const Bool postFire = when == RA3_REACQUIRE_POST_FIRE;
	const Bool perClip = when == RA3_REACQUIRE_PER_CLIP && m_ammoInClip <= 0;
	if (!postFire && !perClip)
		return;
	// the shot's victim (privateFireWeapon's, as the HEAD's), still there and its target not lost (+0x5C == 0; TARGETSYNC's -1: none)
	Object *victim = m_ra3AimedAt != INVALID_ID && !m_ra3TargetLost ? TheGameLogic->findObjectByID(m_ra3AimedAt) : nullptr;
	if (victim == nullptr || victim->isEffectivelyDead())
		return;
	ra3Reacquire(owner, victim);
	if (ra3ReacqLog())
		fprintf(stderr, "[reacq] f%u %u %s %s: its Fire's end, %s at %u %s\n", TheGameLogic->getFrame(), (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), postFire ? "POST_FIRE (75A4C0)" : "PER_CLIP (75A540)",
			(unsigned)victim->getID(), victim->getTemplate()->getName().str());
}
//-------------------------------------------------------------------------------------------------
void WeaponStore::handleProjectileDetonation(const WeaponTemplate* wt, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage )
{
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	w->ra3SetTemp();	// OpenCNC (rules 4, E222 12-12, 10'-b TW1) a temporary weapon (Weapon::ra3TempDrawsOn)
	w->loadAmmoNow(source);
	w->fireProjectileDetonationWeapon( source, pos, extraBonusFlags, inflictDamage );
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
	w->loadAmmoNow(source);
	w->fireWeapon(source, pos);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target)
{
	//CRCDEBUG_LOG(("WeaponStore::createAndFireTempWeapon() for %s", DescribeObject(source)));
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
	w->loadAmmoNow(source);
	w->fireWeapon(source, target);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::createAndForceFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
	w->loadAmmoNow(source);
	w->forceFireWeaponAt(source, target);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::createAndForceFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);
	w->loadAmmoNow(source);
	w->forceFireWeapon(source, pos);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
const WeaponTemplate *WeaponStore::findWeaponTemplate( const AsciiString& name ) const
{
	if (name.compareNoCase("None") == 0)
		return nullptr;
	const WeaponTemplate * wt = findWeaponTemplatePrivate( TheNameKeyGenerator->nameToKey( name ) );
	DEBUG_ASSERTCRASH(wt != nullptr, ("Weapon %s not found!", name.str()));
	return wt;
}

//-------------------------------------------------------------------------------------------------
const WeaponTemplate *WeaponStore::findWeaponTemplate( const char* name ) const
{
	if (stricmp(name, "None") == 0)
		return nullptr;
	const WeaponTemplate * wt = findWeaponTemplatePrivate( TheNameKeyGenerator->nameToKey( name ) );
	DEBUG_ASSERTCRASH(wt != nullptr, ("Weapon %s not found!",name));
	return wt;
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *WeaponStore::findWeaponTemplatePrivate( NameKeyType key ) const
{
	// search weapon list for name
	WeaponTemplateMap::const_iterator it = m_weaponTemplateHashMap.find(key);
	if(it != m_weaponTemplateHashMap.end())
		return it->second;

	return nullptr;

}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *WeaponStore::newWeaponTemplate(AsciiString name)
{

	// sanity
	if(name.isEmpty())
		return nullptr;

	// allocate a new weapon
	WeaponTemplate *wt = newInstance(WeaponTemplate);
	wt->m_name = name;
	wt->m_nameKey = TheNameKeyGenerator->nameToKey( name );
	m_weaponTemplateVector.push_back(wt);
	m_weaponTemplateHashMap[wt->m_nameKey] = wt;

	return wt;
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *WeaponStore::newOverride(WeaponTemplate *weaponTemplate)
{
	if (!weaponTemplate)
		return nullptr;

	// allocate a new weapon
	WeaponTemplate *wt = newInstance(WeaponTemplate);
	(*wt) = (*weaponTemplate);
	(wt)->friend_setNextTemplate(weaponTemplate);

	return wt;
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::update()
{
	for (std::list<WeaponDelayedDamageInfo>::iterator ddi = m_weaponDDI.begin(); ddi != m_weaponDDI.end(); )
	{
		UnsignedInt curFrame = TheGameLogic->getFrame();
		// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE) delivered at F+T+1's segment 1 (ra3DeliverRecords), not here
		if (curFrame >= ddi->m_delayDamageFrame && !ddi->m_ra3Record)
		{
			// we never do projectile-detonation-damage via this code path.
			const Bool isProjectileDetonation = false;
			WeaponEffect::ra3FixReplay(ddi->m_ra3HasFixed ? &ddi->m_ra3Fixed : nullptr);	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) its victims fixed at the hit
			if (ddi->m_ra3End)
			{
				RA3ProjectileEnd end(ddi->m_ra3StoredTarget, &ddi->m_ra3EndAt, ddi->m_ra3Direct);
				ddi->m_delayedWeapon->dealDamageInternal(ddi->m_delaySourceID, ddi->m_delayIntendedVictimID, &ddi->m_delayDamagePos, ddi->m_bonus, isProjectileDetonation, INVALID_ID, ddi->m_ra3Forced);
			}
			else
				ddi->m_delayedWeapon->dealDamageInternal(ddi->m_delaySourceID, ddi->m_delayIntendedVictimID, &ddi->m_delayDamagePos, ddi->m_bonus, isProjectileDetonation, INVALID_ID, ddi->m_ra3Forced);
			WeaponEffect::ra3FixReplay(nullptr);	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS)
			ddi = m_weaponDDI.erase(ddi);
		}
		else
		{
			++ddi;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b: DELAY_RECORD, E205-DDI) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/// (E222, DELAY_RECORD) GGC_RA3_DELAY_RECORD_LOG=1: [delayrec] lines (prints only)
static Bool ra3DelayRecordLog()
{
	static const Bool on = getenv("GGC_RA3_DELAY_RECORD_LOG") != nullptr && getenv("GGC_RA3_DELAY_RECORD_LOG")[0] == '1';
	return on;
}

void WeaponStore::ra3MarkLastRecord()
{
	if (m_weaponDDI.empty())
		return;
	m_weaponDDI.back().m_ra3Record = TRUE;
	m_weaponDDI.back().m_ra3HitFrame = TheGameLogic->getFrame();
}

void WeaponStore::ra3DeliverRecords( UnsignedInt now )
{
	for (std::list<WeaponDelayedDamageInfo>::iterator ddi = m_weaponDDI.begin(); ddi != m_weaponDDI.end(); )
	{
		// 78E360: counted down from the next frame's segment 1, below 0 -> delivered: T frames after the hit at F+T+1 (t50e LD: 1.0 -> F+2)
		if (!ddi->m_ra3Record || now <= ddi->m_delayDamageFrame)
		{
			++ddi;
			continue;
		}
		if (ra3DelayRecordLog())
		{
			fprintf(stderr, "[delayrec] f%u deliver %s: hit at f%u, due f%u + 1 (F+T+1, segment 1), %u victims fixed\n", now,
				ddi->m_delayedWeapon != nullptr ? ddi->m_delayedWeapon->getName().str() : "-", ddi->m_ra3HitFrame, ddi->m_delayDamageFrame,
				(unsigned)ddi->m_ra3Fixed.size());
			for (const RA3FixedVictim &v : ddi->m_ra3Fixed)
				if (v.id != INVALID_ID)
					fprintf(stderr, "[delayrec]   victim %u: rec %d amount %.2f\n", (unsigned)v.id, (int)v.rec, v.amount);
		}
		const Bool isProjectileDetonation = false;
		WeaponEffect::ra3FixReplay(ddi->m_ra3HasFixed ? &ddi->m_ra3Fixed : nullptr);
		if (ddi->m_ra3End)
		{
			RA3ProjectileEnd end(ddi->m_ra3StoredTarget, &ddi->m_ra3EndAt, ddi->m_ra3Direct);
			ddi->m_delayedWeapon->dealDamageInternal(ddi->m_delaySourceID, ddi->m_delayIntendedVictimID, &ddi->m_delayDamagePos, ddi->m_bonus, isProjectileDetonation, INVALID_ID, ddi->m_ra3Forced);
		}
		else
			ddi->m_delayedWeapon->dealDamageInternal(ddi->m_delaySourceID, ddi->m_delayIntendedVictimID, &ddi->m_delayDamagePos, ddi->m_bonus, isProjectileDetonation, INVALID_ID, ddi->m_ra3Forced);
		WeaponEffect::ra3FixReplay(nullptr);
		ddi = m_weaponDDI.erase(ddi);
	}
}

/*static*/ Bool WeaponStore::ra3DdiSaveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DDI_SAVE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Int WeaponStore::ra3GameLogicVersion( Xfer *xfer, Int base )
{
	if (xfer->getXferMode() == XFER_SAVE)
		return ra3DdiSaveOn() ? 12 : base;
	if (xfer->getXferMode() == XFER_LOAD)
		return TheGlobalData->m_ra3Only ? 12 : base;	// (a version 12 save read back whatever the switch is now; 10 / 11 as before)
	return base;
}

/// (E222, DDI) GGC_RA3_DDI_SAVE_LOG=1: [ddisave] lines (prints only)
static Bool ra3DdiSaveLog()
{
	static const Bool on = getenv("GGC_RA3_DDI_SAVE_LOG") != nullptr && getenv("GGC_RA3_DDI_SAVE_LOG")[0] == '1';
	return on;
}

void WeaponStore::ra3XferDelayed( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt count = (UnsignedInt)m_weaponDDI.size();
	xfer->xferUnsignedInt( &count );
	// one record: its weapon by name (the store's), where, when, who, the bonus, the projectile's end (R11.2 (8)), the victims fixed at the
	// hit (8f-2 DELAY_VICTIMS: each effect as its index in the delayed weapon's effects, -1 none) and what the hit fixed of each (DELAY_RECORD)
	auto one = [xfer, loading, this]( WeaponDelayedDamageInfo &d )
	{
		AsciiString name = d.m_delayedWeapon != nullptr ? d.m_delayedWeapon->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &name );
		if (loading)
		{
			d.m_delayedWeapon = name.isEmpty() ? nullptr : findWeaponTemplate( name );
			if (d.m_delayedWeapon == nullptr)
				throw INI_INVALID_DATA;
		}
		xfer->xferCoord3D( &d.m_delayDamagePos );
		xfer->xferUnsignedInt( &d.m_delayDamageFrame );
		xfer->xferObjectID( &d.m_delaySourceID );
		xfer->xferObjectID( &d.m_delayIntendedVictimID );
		for (Int f = 0; f < WeaponBonus::FIELD_COUNT; ++f)
		{
			Real v = d.m_bonus.getField( (WeaponBonus::Field)f );
			xfer->xferReal( &v );
			d.m_bonus.setField( (WeaponBonus::Field)f, v );
		}
		xfer->xferBool( &d.m_ra3End );
		xfer->xferObjectID( &d.m_ra3StoredTarget );
		xfer->xferCoord3D( &d.m_ra3EndAt );
		xfer->xferBool( &d.m_ra3Direct );
		xfer->xferBool( &d.m_ra3HasFixed );
		xfer->xferBool( &d.m_ra3Record );
		xfer->xferUnsignedInt( &d.m_ra3HitFrame );
		UnsignedInt n = (UnsignedInt)d.m_ra3Fixed.size();
		xfer->xferUnsignedInt( &n );
		if (loading)
			d.m_ra3Fixed.resize( n );
		const std::vector<const WeaponEffect*> *effects = d.m_delayedWeapon != nullptr ? &d.m_delayedWeapon->m_effects : nullptr;
		for (UnsignedInt k = 0; k < n; ++k)
		{
			RA3FixedVictim &v = d.m_ra3Fixed[k];
			Int e = -1;
			if (!loading && effects != nullptr)
				for (size_t j = 0; j < effects->size(); ++j)
					if ((const void *)(*effects)[j] == v.effect)
						e = (Int)j;
			xfer->xferInt( &e );
			if (loading)
				v.effect = effects != nullptr && e >= 0 && (size_t)e < effects->size() ? (const void *)(*effects)[(size_t)e] : nullptr;
			xfer->xferObjectID( &v.id );
			xfer->xferReal( &v.dist );
			xfer->xferCoord3D( &v.at );
			xfer->xferBool( &v.hasAt );
			xfer->xferInt( &v.rec );
			xfer->xferReal( &v.amount );
			xfer->xferCoord3D( &v.vel );
			xfer->xferReal( &v.wayX );
			xfer->xferReal( &v.wayY );
			xfer->xferBool( &v.ballistic );
		}
	};
	if (loading)
	{
		for (UnsignedInt k = 0; k < count; ++k)
		{
			WeaponDelayedDamageInfo d{};
			one( d );
			m_weaponDDI.push_back( d );
		}
	}
	else
	{
		for (WeaponDelayedDamageInfo &d : m_weaponDDI)
			one( d );
	}
	if (ra3DdiSaveLog())
	{
		fprintf(stderr, "[ddisave] f%u %s %u delayed damage records\n", TheGameLogic->getFrame(), loading ? "read" : "wrote", count);
		for (const WeaponDelayedDamageInfo &d : m_weaponDDI)
			fprintf(stderr, "[ddisave]   %s at %u from %u (%u victims fixed%s)\n", d.m_delayedWeapon ? d.m_delayedWeapon->getName().str() : "-",
				d.m_delayDamageFrame, (unsigned)d.m_delaySourceID, (unsigned)d.m_ra3Fixed.size(), d.m_ra3Record ? ", whole" : "");
	}
}

namespace
{
/// (E222, DDI; TEST-ONLY) an Xfer into / out of a byte buffer (ra3SaveRoundTrip): strings as XferSave / XferLoad write them
class RA3MemXfer : public Xfer
{
public:
	RA3MemXfer( std::vector<UnsignedByte> &buf, XferMode mode ) : m_buf( buf ), m_at( 0 ) { m_xferMode = mode; }
	virtual void open( AsciiString ) override {}
	virtual void close() override {}
	virtual Int beginBlock() override { return 0; }
	virtual void endBlock() override {}
	virtual void skip( Int ) override {}
	virtual void xferSnapshot( Snapshot * ) override {}
	virtual void xferAsciiString( AsciiString *s ) override
	{
		if (m_xferMode == XFER_SAVE && s->getLength() > 255)
			throw XFER_STRING_ERROR;
		UnsignedByte len = (UnsignedByte)(m_xferMode == XFER_SAVE ? s->getLength() : 0);
		xferUnsignedByte( &len );
		char text[256];
		if (m_xferMode == XFER_SAVE)
			xferImplementation( (void *)s->str(), len );
		else
		{
			xferImplementation( text, len );
			text[len] = 0;
			s->set( text );
		}
	}
	Bool atEnd() const { return m_at == m_buf.size(); }
protected:
	virtual void xferImplementation( void *data, Int n ) override
	{
		if (n <= 0)
			return;
		if (m_xferMode == XFER_SAVE)
		{
			const UnsignedByte *p = (const UnsignedByte *)data;
			m_buf.insert( m_buf.end(), p, p + n );
			return;
		}
		if (m_at + (size_t)n > m_buf.size())
			throw XFER_READ_ERROR;
		std::memcpy( data, &m_buf[m_at], (size_t)n );
		m_at += (size_t)n;
	}
	std::vector<UnsignedByte> &m_buf;
	size_t m_at;
};
} // namespace

Bool WeaponStore::ra3SaveRoundTrip( Int &before, Int &after )
{
	std::vector<UnsignedByte> a, b;
	before = (Int)m_weaponDDI.size();
	{
		RA3MemXfer s( a, XFER_SAVE );
		ra3XferDelayed( &s );
	}
	m_weaponDDI.clear();
	Bool whole = TRUE;
	try
	{
		RA3MemXfer l( a, XFER_LOAD );
		ra3XferDelayed( &l );
		whole = l.atEnd();
	}
	catch (...)
	{
		whole = FALSE;
	}
	after = (Int)m_weaponDDI.size();
	{
		RA3MemXfer s( b, XFER_SAVE );
		ra3XferDelayed( &s );
	}
	if (ra3DdiSaveLog())
		fprintf(stderr, "[ddisave] f%u round trip: %d written (%u bytes), %d read back, %s\n", TheGameLogic->getFrame(), before,
			(unsigned)a.size(), after, whole && a == b ? "the same" : "NOT the same");
	return whole && a == b;
}
//-------------------------------------------------------------------------------------------------
void WeaponStore::deleteAllDelayedDamage()
{
	m_weaponDDI.clear();
}

// ------------------------------------------------------------------------------------------------
void WeaponStore::resetWeaponTemplates()
{

	for (size_t i = 0; i < m_weaponTemplateVector.size(); i++)
	{
		WeaponTemplate* wt = m_weaponTemplateVector[i];
		wt->reset();
	}

}

//-------------------------------------------------------------------------------------------------
void WeaponStore::reset()
{
	// clean up any overrides.
	for (size_t i = 0; i < m_weaponTemplateVector.size(); ++i)
	{
		WeaponTemplate *wt = m_weaponTemplateVector[i];
		if (wt->isOverride())
		{
			WeaponTemplate *overrideData = wt;
			wt = wt->friend_clearNextTemplate();
			deleteInstance(overrideData);
		}
	}

	deleteAllDelayedDamage();
	resetWeaponTemplates();
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::setDelayedDamage(const WeaponTemplate *weapon, const Coord3D* pos, UnsignedInt whichFrame, ObjectID sourceID, ObjectID victimID, const WeaponBonus& bonus)
{
	WeaponDelayedDamageInfo wi;
	wi.m_delayedWeapon = weapon;
	wi.m_delayDamagePos = *pos;
	wi.m_delayDamageFrame = whichFrame;
	wi.m_delaySourceID = sourceID;
	wi.m_delayIntendedVictimID = victimID;
	wi.m_bonus = bonus;
	// (R11.2 (8)) at a projectile's end: kept for when it lands
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	wi.m_ra3End = end != nullptr;
	wi.m_ra3StoredTarget = end ? end->m_storedTarget : INVALID_ID;
	wi.m_ra3EndAt = end && end->m_at ? *end->m_at : *pos;
	wi.m_ra3Direct = end ? end->m_direct : FALSE;
	wi.m_ra3Forced = WeaponSet::ra3IsSourceForceAttacking(TheGameLogic ? TheGameLogic->findObjectByID(sourceID) : nullptr);
	m_weaponDDI.push_back(wi);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::postProcessLoad()
{
	if (!TheThingFactory)
	{
		DEBUG_CRASH(("you must call this after TheThingFactory is inited"));
		return;
	}

	for (size_t i = 0; i < m_weaponTemplateVector.size(); i++)
	{
		WeaponTemplate* wt = m_weaponTemplateVector[i];
		if (wt)
			wt->postProcessLoad();
	}

}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponStore::parseWeaponTemplateDefinition(INI* ini)
{
	AsciiString name;

	// read the weapon name
	const char* c = ini->getNextToken();
	name.set(c);

	// find existing item if present
	WeaponTemplate *weapon = TheWeaponStore->findWeaponTemplatePrivate( TheNameKeyGenerator->nameToKey( name ) );
	if (weapon)
	{
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES)
			weapon = TheWeaponStore->newOverride(weapon);
		else
		{
			DEBUG_CRASH(("Weapon '%s' already exists, but OVERRIDE not specified", c));
			return;
		}

	}
	else
	{
		// no item is present, create a new one
		weapon = TheWeaponStore->newWeaponTemplate(name);
	}

	// parse the ini weapon definition
	ini->initFromINI(weapon, weapon->getFieldParse());

	if (weapon->m_projectileName.isNone())
		weapon->m_projectileName.clear();

#if defined(RTS_DEBUG)
	if (!weapon->getFireSound().getEventName().isEmpty() && weapon->getFireSound().getEventName().compareNoCase("NoSound") != 0)
	{
		DEBUG_ASSERTCRASH(TheAudio->isValidAudioEvent(&weapon->getFireSound()), ("Invalid FireSound %s in Weapon '%s'.", weapon->getFireSound().getEventName().str(), weapon->getName().str()));
	}
#endif

}

//-------------------------------------------------------------------------------------------------
void WeaponStore::bindFromSageBinary(const Sage::BinaryWeaponItem &item)
{
	const AsciiString name(item.name.c_str());
	WeaponTemplate *weapon = findWeaponTemplatePrivate(TheNameKeyGenerator->nameToKey(name));
	if (!weapon)
		weapon = newWeaponTemplate(name);
	if (!weapon)
		return;

	weapon->m_primaryDamage = SageBinaryBinder::iniQuantizeNum(item.primaryDamage);
	weapon->m_primaryDamageRadius = SageBinaryBinder::iniQuantizeNum(item.primaryDamageRadius);
	if (item.attackRange > 0.0f)
		weapon->m_attackRange = SageBinaryBinder::iniQuantizeNum(item.attackRange);
	if (item.minimumAttackRange > 0.0f)
		weapon->m_minimumAttackRange = SageBinaryBinder::iniQuantizeNum(item.minimumAttackRange);
	if (item.hasAimDelta)
		weapon->m_aimDelta = SageBinaryBinder::degToRad(item.acceptableAimDeltaDeg);
	if (item.hasDamageAndDeathType)
	{
		if (!item.damageType.empty())
		{
			const Int bit = DamageTypeFlags::getSingleBitFromName(item.damageType.c_str());
			if (bit >= 0)
				weapon->m_damageType = (DamageType)bit;
		}
		if (!item.deathType.empty())
		{
			for (Int i = 0; TheDeathNames[i] != nullptr; ++i)
			{
				if (stricmp(item.deathType.c_str(), TheDeathNames[i]) == 0)
				{
					weapon->m_deathType = (DeathType)i;
					break;
				}
			}
		}
	}
	weapon->m_weaponSpeed = SageBinaryBinder::velocityToPerFrame(item.weaponSpeed);
	if (item.scaleWeaponSpeed)
	{
		weapon->m_isScaleWeaponSpeed = TRUE;
		weapon->m_minWeaponSpeed = SageBinaryBinder::velocityToPerFrame(item.minWeaponSpeed);
	}
	if (!item.projectileObject.empty())
	{
		weapon->m_projectileName.set(item.projectileObject.c_str());
		if (weapon->m_projectileName.isNone())
			weapon->m_projectileName.clear();
	}
	for (const Sage::BinaryWeaponItem::ProjectileEntry &pe : item.ra3Projectiles)
	{
		WeaponTemplate::RA3Projectile p;
		p.m_name.set(pe.name.c_str());
		p.m_x = SageBinaryBinder::iniQuantizeNum(pe.x);
		p.m_y = SageBinaryBinder::iniQuantizeNum(pe.y);
		p.m_barrelOverride = pe.barrelOverride;
		weapon->m_ra3Projectiles.push_back(p);
	}
	for (const Sage::BinaryWeaponItem::VetProjectileEntry &vpe : item.ra3VetProjectiles)
	{
		WeaponTemplate::RA3VetProjectile p;
		p.m_index = vpe.index;
		p.m_level = vpe.level;
		p.m_name.set(vpe.name.c_str());
		weapon->m_ra3VetProjectiles.push_back(p);
		ra3VetNames().push_back(p.m_name);
	}
	if (item.projectilesCollideNone)
		weapon->m_collideMask = 0;
	weapon->m_affectsMask = (Int)(item.radiusDamageAffectsMask ? item.radiusDamageAffectsMask : 0x04u);
	if (item.hasAntiMask)
	{
		weapon->m_antiMask = (Int)item.antiMask;
		weapon->m_forbiddenAntiMask = (Int)item.forbiddenAntiMask;
	}

	if (!item.isSyntheticSubWeapon)
	{
		if (item.ra3MeleeWeapon)
			weapon->m_ra3MeleeWeapon = TRUE;
		if (item.ra3CanFireWhileMoving)
			weapon->m_ra3CanFireWhileMoving = TRUE;
		if (item.hasRA3ReAcquireDetail)
			weapon->m_ra3ReAcquire = item.ra3ReAcquireDetail;
		if (item.damageDealtAtSelfPosition)
			weapon->m_damageDealtAtSelfPosition = TRUE;
		if (item.ra3ProjectileSelf)
			weapon->m_ra3ProjectileSelf = TRUE;
		if (item.ra3ScaleRangeByAmmo)
			weapon->m_ra3ScaleRangeByAmmo = TRUE;
		if (item.ra3HitStoredTarget)
		{
			weapon->m_ra3HitStoredTarget = TRUE;
			if (!item.ra3HitStoredFilter.empty())
				weapon->m_ra3HitStoredFilter = WeaponEffect::createFilterFromSageString(item.ra3HitStoredFilter.c_str());
		}
		if (item.scatterRadius > 0.0f)
			weapon->m_scatterRadius = SageBinaryBinder::iniQuantizeNum(item.scatterRadius);
		if (item.ra3ScatterIndependently)
			weapon->m_ra3ScatterIndependently = TRUE;
		if (item.ra3FromUprising)
			weapon->m_ra3FromUprising = TRUE;
		if (item.ra3ScatterAlways)
			weapon->m_ra3ScatterAlways = TRUE;
		if (item.ra3ProjectileSelfUsesPathfinder)
			weapon->m_ra3ProjectileSelfUsesPathfinder = TRUE;
		if (item.ra3UpdateBarrelConditions)
			weapon->m_ra3UpdateBarrelConditions = TRUE;
		if (!item.ra3PreAttackWeapon.empty())
			weapon->m_ra3PreAttackWeaponName.set(item.ra3PreAttackWeapon.c_str());
		if (!item.ra3PreferredTargetBone.empty())
			weapon->m_ra3PreferredTargetBone.set(item.ra3PreferredTargetBone.c_str());
		for (const std::string &rs : item.ra3RequiredFiringStatuses)
			weapon->m_ra3RequiredFiringStatuses.push_back(AsciiString(rs.c_str()));
		for (const std::string &fs : item.ra3ForbiddenFiringStatuses)
			weapon->m_ra3ForbiddenFiringStatuses.push_back(AsciiString(fs.c_str()));
		if (item.ra3IgnoreTargetAsObstacle)
			weapon->m_ra3IgnoreTargetAsObstacle = TRUE;
		for (const std::string &im : item.ra3IncompatibleModifiers)
			weapon->m_ra3IncompatibleModifiers.push_back(AsciiString(im.c_str()));
		if (item.hasRA3HitPercentage)
			weapon->m_ra3HitPercentage = SageBinaryBinder::percentToReal(item.ra3HitPercentageFraction);
		if (item.ra3IgnoresContactPoints)
			weapon->m_ra3IgnoresContactPoints = TRUE;
		weapon->m_ra3PlayTargetDeadEva = item.ra3PlayTargetDeadEva ? TRUE : FALSE;
		for (const auto &sv : item.scatterRadiusVsType)
		{
			const Real r = SageBinaryBinder::iniQuantizeNum(sv.first);
			weapon->m_scatterVsType.push_back(std::make_pair(r, WeaponEffect::createFilterFromSageString(sv.second.c_str())));
		}
		if (item.ra3FiringDurationMs > 0)
			weapon->m_ra3FiringDuration = SageBinaryBinder::msToFramesDuration(item.ra3FiringDurationMs);
		weapon->m_minDelayBetweenShots = (Int)SageBinaryBinder::msToFramesDuration(item.delayBetweenShotsMinMs);
		weapon->m_maxDelayBetweenShots = (Int)SageBinaryBinder::msToFramesDuration(item.delayBetweenShotsMaxMs);
		if (item.clipSize > 0)
		{
			weapon->m_clipSize = item.clipSize;
			weapon->m_clipReloadTime = (Int)SageBinaryBinder::msToFramesDuration(item.clipReloadMinMs);
			weapon->m_clipReloadTimeMax = (Int)SageBinaryBinder::msToFramesDuration(item.clipReloadMaxMs);
			if (weapon->m_clipReloadTimeMax < weapon->m_clipReloadTime)
				weapon->m_clipReloadTimeMax = weapon->m_clipReloadTime;
			weapon->m_reloadType = (item.autoReloadsClip >= 0 && item.autoReloadsClip < WEAPON_RELOAD_COUNT)
				? (WeaponReloadType)item.autoReloadsClip
				: AUTO_RELOAD;
		}
		if (item.hasRA3Times)
		{
			for (Int i = 0; i < WeaponTemplate::RA3_TIME_COUNT; ++i)
			{
				for (Int j = 0; j < 2; ++j)
					weapon->m_ra3Times[i][j] = item.ra3Times[i][j] > 0 ? (UnsignedInt)item.ra3Times[i][j] : 0u;
				if (weapon->m_ra3Times[i][1] < weapon->m_ra3Times[i][0])
					weapon->m_ra3Times[i][1] = weapon->m_ra3Times[i][0];
			}
			weapon->m_ra3TimesGiven = TRUE;
		}
		if (item.preAttackDelayMs > 0)
		{
			weapon->m_preAttackDelay = SageBinaryBinder::msToFramesDuration(item.preAttackDelayMs);
			weapon->m_prefireType = (item.preAttackType >= 0 && item.preAttackType < PREFIRE_COUNT)
				? (WeaponPrefireType)item.preAttackType
				: PREFIRE_PER_ATTACK;
			if (item.ra3PreAttackPer != 0)
				weapon->m_ra3PreAttackPer = item.ra3PreAttackPer;
		}
		if (item.ra3FinishAttackOnceStarted)
			weapon->m_ra3FinishAttack = TRUE;
		if (item.ra3AttackNeedsLineOfSight)
			weapon->m_ra3NeedsLineOfSight = TRUE;
		if (item.ra3LineOfSightFlag)
			weapon->m_ra3LineOfSightFlag = TRUE;
		if (item.ra3IgnoreWallRelationship)
			weapon->m_ra3IgnoreWallRelationship = TRUE;
		if (item.ra3HoldDuringReload)
			weapon->m_ra3HoldDuringReload = TRUE;
		if (item.ra3ForceEmptyEntireClip)
			weapon->m_ra3ForceEmptyClip = TRUE;
		if (item.ra3ReloadWhenAttackStops)
			weapon->m_ra3ReloadWhenStops = TRUE;
		if (item.ra3NotAttractedByMagnets)
			weapon->m_ra3NotAttracted = TRUE;
		if (item.ra3SyncAmmoOnActivate)
			weapon->m_ra3SyncAmmo = TRUE;
		if (item.ra3CapableOfFollowingWaypoints)
			weapon->m_ra3FollowsWaypoints = TRUE;
		if (item.ra3ChaseWeapon)
			weapon->m_ra3ChaseWeapon = TRUE;
		if (item.ra3InstantLoadClip)
			weapon->m_ra3InstantLoadClip = TRUE;
		if (item.ra3RangeBonusMinHeight != 0.0f)
			weapon->m_ra3RangeBonusMinHeight = SageBinaryBinder::iniQuantizeNum(item.ra3RangeBonusMinHeight);
		if (item.ra3RangeBonus != 0.0f)
			weapon->m_ra3RangeBonus = SageBinaryBinder::iniQuantizeNum(item.ra3RangeBonus);
		if (item.ra3RangeBonusPerFoot != 0.0f)
			weapon->m_ra3RangeBonusPerFoot = SageBinaryBinder::iniQuantizeNum(item.ra3RangeBonusPerFoot);
		if (item.ra3RestrictedHeightRange != 0.0f)
			weapon->m_ra3RestrictedHeightRange = SageBinaryBinder::iniQuantizeNum(item.ra3RestrictedHeightRange);
		if (item.ra3UseCenterForRangeCheck)
			weapon->m_ra3UseCenterForRange = TRUE;
		if (item.ra3ContactWeapon)
			weapon->m_ra3ContactWeapon = TRUE;
		weapon->m_ra3CheckStatusFlagsInRangeChecks = item.ra3CheckStatusFlagsInRangeChecks ? TRUE : FALSE;
		if (item.ra3HasAimDirection)
		{
			weapon->m_ra3HasAimDirection = TRUE;
			weapon->m_ra3AimDirection.x = SageBinaryBinder::iniQuantizeNum(item.ra3AimDirectionX);
			weapon->m_ra3AimDirection.y = SageBinaryBinder::iniQuantizeNum(item.ra3AimDirectionY);
			weapon->m_ra3AimDirection.z = SageBinaryBinder::iniQuantizeNum(item.ra3AimDirectionZ);
		}
		if (item.suspendFXDelayMs > 0)
			weapon->m_suspendFXDelay = SageBinaryBinder::msToFramesDuration(item.suspendFXDelayMs);

		auto bindAudio = [](const std::string &sndName, AudioEventRTS &ev)
		{
			if (sndName.empty())
				return;
			if (stricmp(sndName.c_str(), "NoSound") != 0)
				ev.setEventName(AsciiString(sndName.c_str()));
			if (TheAudio)
				TheAudio->getInfoForAudioEvent(&ev);
		};
		bindAudio(item.fireSound, weapon->m_fireSound);
		bindAudio(item.ra3FireSoundPerClip, weapon->m_ra3FireSoundPerClip);
		bindAudio(item.ra3FiringLoopSound, weapon->m_ra3FiringLoopSound);
		if (item.ra3FiringLoopSoundStopsOnReload)
			weapon->m_ra3FiringLoopSoundStopsOnReload = TRUE;
		if (!item.fireFX.empty())
		{
			weapon->m_ra3FireFX = TheRA3FXListStore ? TheRA3FXListStore->findFXList(item.fireFX.c_str()) : nullptr;
		}
		if (item.ra3NuggetsGiven)
			weapon->m_ra3NuggetsGiven = TRUE;
	}
	if (item.ra3RevealShroudOnFire)
		weapon->m_ra3RevealShroudOnFire = TRUE;
	weapon->m_ra3VirtualDamage = item.ra3VirtualDamage;

	for (const Sage::BinaryWeaponEffectSpec &es : item.effects)
		weapon->m_effects.push_back(WeaponEffect::createFromSageBinary(es));
	for (const Sage::BinaryWeaponNuggetCheckSpec &ns : item.nuggetChecks)
		weapon->m_ra3Nuggets.push_back(WeaponNuggetCheck::createFromSageBinary(ns));
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
Weapon::Weapon(const WeaponTemplate* tmpl, WeaponSlotType wslot)
{
	// Weapons start empty; you must reload before use.
	// (however, there is no delay for reloading the first time.)
	m_template = tmpl;
	m_wslot = wslot;
	m_status = OUT_OF_AMMO;
	m_ammoInClip = 0;
	m_whenWeCanFireAgain = 0;
	m_whenPreAttackFinished = 0;
	m_whenLastReloadStarted = 0;
	m_projectileStreamID = INVALID_ID;
	m_leechWeaponRangeActive = false;
	m_pitchLimited = (m_template->getMinTargetPitch() > -PI || m_template->getMaxTargetPitch() < PI);
	m_maxShotCount = NO_MAX_SHOTS_LIMIT;
	m_curBarrel = 0;
	m_numShotsForCurBarrel = 	m_template->getShotsPerBarrel();
	m_lastFireFrame = 0;
	m_ra3AimedAt = INVALID_ID;
	m_ra3FirstShotOfClip = FALSE;
	m_suspendFXFrame = TheGameLogic->getFrame() + m_template->getSuspendFXDelay();
}

//-------------------------------------------------------------------------------------------------
Weapon::Weapon(const Weapon& that)
{
	// Weapons lose all ammo when copied.
	this->m_template = that.m_template;
	this->m_wslot = that.m_wslot;
	this->m_status = OUT_OF_AMMO;
	this->m_ammoInClip = 0;
	this->m_whenPreAttackFinished = 0;
	this->m_whenLastReloadStarted = 0;
	this->m_whenWeCanFireAgain = 0;
	this->m_projectileStreamID = INVALID_ID;
	this->m_leechWeaponRangeActive = false;
	this->m_pitchLimited = (m_template->getMinTargetPitch() > -PI || m_template->getMaxTargetPitch() < PI);
	this->m_maxShotCount = NO_MAX_SHOTS_LIMIT;
	this->m_curBarrel = 0;
	this->m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
	this->m_lastFireFrame = 0;
	this->m_ra3AimedAt = INVALID_ID;
	this->m_ra3FirstShotOfClip = FALSE;
	this->m_ra3PreFired = FALSE;
	this->m_ra3PreAttackTotal = 0;
	this->m_suspendFXFrame = that.getSuspendFXFrame();
}

//-------------------------------------------------------------------------------------------------
Weapon& Weapon::operator=(const Weapon& that)
{
	if (this != &that)
	{
		// Weapons lose all ammo when copied.
		this->m_template = that.m_template;
		this->m_wslot = that.m_wslot;
		this->m_status = OUT_OF_AMMO;
		this->m_ammoInClip = 0;
		this->m_whenPreAttackFinished = 0;
		this->m_whenLastReloadStarted = 0;
		this->m_whenWeCanFireAgain = 0;
		this->m_leechWeaponRangeActive = false;
		this->m_pitchLimited = (m_template->getMinTargetPitch() > -PI || m_template->getMaxTargetPitch() < PI);
		this->m_maxShotCount = NO_MAX_SHOTS_LIMIT;
		this->m_curBarrel = 0;
		this->m_lastFireFrame = 0;
		this->m_ra3AimedAt = INVALID_ID;
		this->m_ra3FirstShotOfClip = FALSE;
		this->m_ra3PreFired = FALSE;
		this->m_ra3PreAttackTotal = 0;
		this->m_suspendFXFrame = that.getSuspendFXFrame();
		this->m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
		this->m_projectileStreamID = INVALID_ID;
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
Weapon::~Weapon()
{
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E101 11-30, the garrison aura package: AM-3; claude_docs/aurapkg_1130.md) the new way in a Red Alert 3 game of
	rules 4 unless GGC_RA3_WEAPON_INCOMPAT_MOD_OLD=1 */
static Bool ra3IncompatModOn()
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	       !( GGC_LOGIC_ENV("GGC_RA3_WEAPON_INCOMPAT_MOD_OLD") && GGC_LOGIC_ENV("GGC_RA3_WEAPON_INCOMPAT_MOD_OLD")[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void Weapon::computeBonus(const Object *source, WeaponBonusConditionFlags extraBonusFlags, WeaponBonus& bonus) const
{
	bonus.clear();
	WeaponBonusConditionFlags flags = source->getWeaponBonusCondition();
	//CRCDEBUG_LOG(("Weapon::computeBonus() - flags are %X for %s", flags, DescribeObject(source).str()));
	flags |= extraBonusFlags;

	if( source->getContainedBy() )
	{
		// We may be able to add in our container's flags
		const ContainModuleInterface *theirContain = source->getContainedBy()->getContain();
		if( theirContain && theirContain->isWeaponBonusPassedToPassengers() )
			flags |= theirContain->getWeaponBonusPassedToPassengers();
	}

	if (TheGlobalData->m_weaponBonusSet)
		TheGlobalData->m_weaponBonusSet->appendBonuses(flags, bonus);
	const WeaponBonusSet* extra = m_template->getExtraBonus();
	if (extra)
		extra->appendBonuses(flags, bonus);

	// (OpenCNC) a Red Alert 3 object's attribute modifiers: DAMAGE_MULT, RATE_OF_FIRE (no less than 1%: delays are
	// divided by it), RANGE
	if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(source))
	{
		const Real rof = pool->multiplier(RA3AttributeModifierPool::RATE_OF_FIRE);
		bonus.setField(WeaponBonus::DAMAGE, bonus.getField(WeaponBonus::DAMAGE) * pool->multiplier(RA3AttributeModifierPool::DAMAGE_MULT));
		// OpenCNC (rules 4, E92 11-30, AM-5: 6F8FE0, E2) no least rate of fire: 0 makes the delays 0 frames (getRA3Frames).
		// GGC_RA3_ATTRMOD_ZERO_OLD=1: no less than 1 %, as before
		const Bool ra3Zero = RA3AttributeModifierPool::zeroOn();
		bonus.setField(WeaponBonus::RATE_OF_FIRE, bonus.getField(WeaponBonus::RATE_OF_FIRE) * (rof < 0.01f && !ra3Zero ? 0.01f : rof));
		// OpenCNC (rules 4, E101 11-30, AM-3; 6F9260 -> 4D7410, E1) a weapon with IncompatibleAttributeModifier: its RANGE fold
		// leaves out the records of those modifiers' Category (the two anti-air _Aircraft weapons: AttributeModifier_Garrisoned,
		// NONE: the garrison's 1.75 not theirs). The original's other step, times [CE9808]+64 inside a garrison (INSIDE_GARRISON,
		// its value E0): not done. GGC_RA3_WEAPON_INCOMPAT_MOD_OLD=1: every record, as before
		const std::vector<AsciiString> &incompatible = m_template->getRA3IncompatibleModifiers();
		if (!incompatible.empty() && ra3IncompatModOn())
		{
			std::vector<Int> categories;
			for (const AsciiString &name : incompatible)
			{
				const Int category = RA3AttributeModifierPool::modifierCategory(name);
				if (category >= 0)
					categories.push_back(category);
			}
			bonus.setField(WeaponBonus::RANGE, bonus.getField(WeaponBonus::RANGE) *
			               pool->multiplier(RA3AttributeModifierPool::RANGE, categories));
		}
		else
			bonus.setField(WeaponBonus::RANGE, bonus.getField(WeaponBonus::RANGE) * pool->multiplier(RA3AttributeModifierPool::RANGE));
	}
}

//-------------------------------------------------------------------------------------------------
void Weapon::loadAmmoNow(const Object *sourceObj)
{
	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);
	reloadWithBonus(sourceObj, bonus, true);
}

//-------------------------------------------------------------------------------------------------
void Weapon::reloadAmmo(const Object *sourceObj)
{

	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);
	reloadWithBonus(sourceObj, bonus, false);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3FireMoveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FIREMOVE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-1) Weapon.h; claude_docs/wpnpkg2_1204.md
Bool Weapon::ra3MoveGateBlocks(const Object *owner) const
{
	if (owner == nullptr || !ra3FireMoveOn() || OpenCNCRules::ruleSetOf(owner) != OpenCNCRules::RULESET_RA3)
		return FALSE;
	if (m_template->isRA3CanFireWhileMoving() || m_template->isRA3MeleeWeapon())
		return FALSE;
	return RA3Push::stillMoving(owner, TRUE);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME; R48A-20 / R48T-16 / R47T3-14) the switch: a Red Alert 3 game of rules 4,
/// GGC_RA3_INTERLEAVE_NEXTFRAME_OLD not 1
static Bool ra3InterleaveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INTERLEAVE_NEXTFRAME_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E201) the owner's own weapon, Red Alert 3's times, in a weapon set with AllowInterleavedFiring (NoInterleavedFiring not set: the
/// Hammer's, the tutorial Hammer's, the Japanese infiltrator's)
static Bool ra3InterleaveOwn(const Weapon *w, const Object *owner)
{
	return owner != nullptr && ra3InterleaveOn() && w->getTemplate()->hasRA3Times() && owner->isRA3InterleavedFiring() &&
		owner->getWeaponInWeaponSlot(w->getWeaponSlot()) == w;
}

static Bool ra3InterleaveLogs()
{
	static const Bool log = getenv("GGC_RA3_INTERLEAVE_LOG") != nullptr && getenv("GGC_RA3_INTERLEAVE_LOG")[0] == '1';
	return log;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME): Weapon.h. Its Reload (RELOADING_CLIP once its shot's Fire is over: the
/// original's state 5); its CoolDown (3) and Fire (2) are picked (78B5F0: not state 5)
Bool Weapon::ra3InterleaveHolds(const Object *owner) const
{
	if (!ra3InterleaveOwn(this, owner))
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (getStatus() != RELOADING_CLIP || now < m_ra3FireUntil)
		return FALSE;
	if (ra3InterleaveLogs())
		fprintf(stderr, "[interleave] f%u %u %s %s: reloading, no request\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME): Weapon.h (the shot that does not aim; one that aims waits in
/// ra3PreFireRequestMatured already)
Bool Weapon::ra3InterleaveFresh(const Object *owner) const
{
	if (!ra3InterleaveOwn(this, owner) || getStatus() != READY_TO_FIRE)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool fresh = !(m_ra3RequestBefore != 0 && m_ra3RequestBefore + 1 == now);
	if (fresh && ra3InterleaveLogs())
		fprintf(stderr, "[interleave] f%u %u %s %s: ready, the request new: the shot next frame\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str());
	return fresh;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8): Weapon.h. 6DED70 reads the machine's state (6F8DA0's table: 0 Ready,
/// 1 PreFire, 2 Fire, 3 CoolDown, 4 OutOfAmmo, 5 Reload, R49B-9 E2); ours from the times and the status, getStatus()'s rule without its write
Int Weapon::ra3MachineStateNow() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_ra3FireUntil)
		return 2;
	if (now < m_whenPreAttackFinished || ra3PreFireUnderWay())
		return 1;
	WeaponStatus st = m_status;
	if (now >= m_whenWeCanFireAgain)
		st = m_ammoInClip > 0 ? READY_TO_FIRE : OUT_OF_AMMO;
	switch (st)
	{
		case PRE_ATTACK: return 1;
		case BETWEEN_FIRING_SHOTS: return 3;
		case RELOADING_CLIP: return 5;
		case OUT_OF_AMMO: return ra3RestsOutOfAmmo() ? 4 : 0;
		default: return 0;
	}
}

/// (E240, AMMO_PICK) Weapon.h: getStatus() first, as the HEAD's test (its write of m_status at the same place)
Bool Weapon::ra3PickSkipsEmpty() const
{
	return getStatus() == OUT_OF_AMMO && !m_template->getAutoReloadsClip() && TheGameLogic->getFrame() >= m_ra3FireUntil;
}

/*static*/ Bool Weapon::ra3WeaponStateOoaOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WEAPON_STATE_OOA_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3AmmoPickOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AMMO_PICK_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3InterleavePickOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INTERLEAVE_PICK_OLD");
	return ra3InterleaveOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER): Weapon.h
/*static*/ Bool Weapon::ra3FireMcAfter(const Object *owner)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FIRE_MC_AFTER_OLD");
	return owner != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') &&
		OpenCNCRules::ruleSetOf(owner) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3ReacquireOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REACQUIRE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

// OpenCNC (rules 4, E145 12-04, WPN-2) the weapon firing now (privateFireWeapon, around its fireWeaponTemplate)
static const Weapon *s_ra3FiringWeapon = nullptr;

/*static*/ const Weapon *Weapon::ra3FiringNow()
{
	return s_ra3FiringWeapon;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2) Weapon.h; claude_docs/wpnpkg2_1204.md
void Weapon::ra3Reacquire(const Object *source, const Object *victim)
{
	if (source == nullptr || victim == nullptr || !ra3ReacquireOn() || OpenCNCRules::ruleSetOf(source) != OpenCNCRules::RULESET_RA3)
		return;
	Coord3D local;
	local.zero();
	Bool fixed = FALSE;
	m_ra3AimVictim = victim->getID();
	m_ra3AimValid = ra3PickContactPoint(source->getPosition(), victim, m_template,
		ra3ProjectileIgnoresContactPoints(m_template->getProjectileTemplate()), local, fixed);
	m_ra3AimLocal = local;
	m_ra3AimFixed = fixed;
	// (diagnosis, reads only) GGC_RA3_CONTACT_LOG=1: each point chosen
	if (getenv("GGC_RA3_CONTACT_LOG") != nullptr)
		fprintf(stderr, "[contact] f%u %s (ReAcquire %d) -> %s %u: %s, local %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
			m_template->getName().str(), m_template->getRA3ReAcquire(), victim->getTemplate()->getName().str(), (unsigned)victim->getID(),
			m_ra3AimValid ? (fixed ? "kept, fixed" : "kept") : "none", local.x, local.y, local.z);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::ra3TakeAim(const Object *victim, Coord3D &local, Bool &fixed) const
{
	if (victim == nullptr || !ra3ReacquireOn() || !m_ra3AimValid || m_ra3AimVictim != victim->getID())
		return FALSE;
	local = m_ra3AimLocal;
	fixed = m_ra3AimFixed;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3ChargeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHARGE_WEAPON_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3ChargeScalarOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHARGE_SCALAR_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

// OpenCNC (rules 4, E145 12-04, BHR-2) the shot's multiplier (privateFireWeapon, around its fireWeaponTemplate)
static Real s_ra3FireScalar = 1.0f;

/*static*/ Real Weapon::ra3FireScalarNow()
{
	return s_ra3FireScalar;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (E145 12-04; TEST-ONLY) see ra3SetScenarioLoadedClips (not saved, not in the CRC: one scenario's whole run)
static Bool s_ra3ScenarioLoadedClips = FALSE;

/*static*/ void Weapon::ra3SetScenarioLoadedClips(Bool on)
{
	s_ra3ScenarioLoadedClips = on;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E203 12-07, the 12-07 order's 8c, the draws' timing: WEAPON_DRAW_ENTER, RELOAD_STOPS, TOGGLE_FIRE_CUT;
	TOGGLE_BIRTH_RELOAD's "loadclips" test) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3ScenarioLoadedClipsOn()
{
	return s_ra3ScenarioLoadedClips;
}

/*static*/ Bool Weapon::ra3DrawEnterOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_WEAPON_DRAW_ENTER_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/*static*/ Bool Weapon::ra3ReloadStopsOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RELOAD_STOPS_OLD");
	return ra3DrawEnterOn() && !(v != nullptr && v[0] == '1');
}

/*static*/ Bool Weapon::ra3ToggleFireCutOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_FIRE_CUT_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E203) GGC_RA3_DRAW_ENTER_LOG=1: [drawenter] lines (prints only)
static Bool ra3DrawEnterLog()
{
	static const Bool on = getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1';
	return on;
}

/*static*/ UnsignedInt Weapon::ra3EnterPending(const Object *owner)
{
	if (owner == nullptr || !ra3DrawEnterOn())
		return 0;
	UnsignedInt soonest = 0;
	for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
		if (const Weapon *w = owner->getWeaponInWeaponSlot((WeaponSlotType)k))
			if (w->m_ra3EnterDue != 0 && (soonest == 0 || w->m_ra3EnterDue < soonest))
				soonest = w->m_ra3EnterDue;
	// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, E2 + E3) and its parked weapons'
	if (ra3ParkedStepOn())
	{
		const UnsignedInt ra3Parked = owner->ra3ParkedEnterPending();
		if (ra3Parked != 0 && (soonest == 0 || ra3Parked < soonest))
			soonest = ra3Parked;
	}
	return soonest;
}

/*static*/ void Weapon::ra3EnterStep(Object *owner)
{
	if (owner == nullptr || !ra3DrawEnterOn())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
		if (Weapon *w = owner->getWeaponInWeaponSlot((WeaponSlotType)k))
			if (w->m_ra3EnterDue != 0 && now >= w->m_ra3EnterDue)
				w->ra3EnterAfterFire(owner);
	// OpenCNC (rules 4, E268 12-16, PARKED_STEP: R52TB-28) the parked ones after the slots' (WeaponSet::ra3ParkedStep)
	if (ra3ParkedStepOn())
		owner->ra3ParkedStep();
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28 = R52-46, r52_result_TB-cont 10) Weapon.h
static Bool s_ra3ParkedEntering = FALSE;

/*static*/ Bool Weapon::ra3ParkedStepOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PARKED_STEP_OLD");
	return ra3WeaponCacheOn() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3AbilityPostTargetExactOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ABILITY_POST_TARGET_EXACT_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

UnsignedInt Weapon::ra3ParkedReadyDueFrame() const
{
	if (!ra3AbilityPostTargetExactOn() || !ra3ParkedStepOn() || !ra3MagnetMarkWeaponOn())
		return 0;
	if (m_ra3MarkTo == INVALID_ID || m_ra3EnterDue != 0 || m_whenWeCanFireAgain <= m_ra3MarkFrame)
		return 0;
	return m_whenWeCanFireAgain;
}

/*static*/ void Weapon::ra3ParkedEnter(Weapon *w, const Object *owner)
{
	if (w == nullptr || owner == nullptr)
		return;
	s_ra3ParkedEntering = TRUE;
	w->ra3EnterAfterFire(owner);
	s_ra3ParkedEntering = FALSE;
}

void Weapon::ra3ParkedReadyMark(const Object *owner)
{
	if (owner == nullptr || m_ra3MarkTo == INVALID_ID || !ra3MagnetMarkWeaponOn())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3EnterDue != 0 || m_whenWeCanFireAgain <= m_ra3MarkFrame || m_whenWeCanFireAgain > now || now < m_whenPreAttackFinished)
		return;
	const Bool keep = RA3WeaponStatuses::isOn(owner, "MAGNETIZED");
	if (getenv("GGC_RA3_MAGNET_STICKY_LOG") != nullptr && getenv("GGC_RA3_MAGNET_STICKY_LOG")[0] == '1')
		fprintf(stderr, "[magnetsticky] f%u %u %s %s: parked, Ready entered at f%u (marked f%u -> %u): %s\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), m_whenWeCanFireAgain, m_ra3MarkFrame, (unsigned)m_ra3MarkTo,
			keep ? "kept (MAGNETIZED)" : "let go");
	if (!keep)
		ra3MarkSet(INVALID_ID, 0);
	else if (ra3AbilityPostTargetExactOn())
		m_ra3MarkFrame = m_whenWeCanFireAgain;
}

Bool Weapon::ra3RequestHeld(const Object *owner) const
{
	if (s_ra3ParkedEntering)	// (rules 4, E268 12-16, PARKED_STEP: a parked weapon's Fire end, Weapon::ra3ParkedEnter)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3RequestFrame != 0 && m_ra3RequestFrame + 1 >= now)
		return TRUE;
	AIUpdateInterface *ai = owner != nullptr ? const_cast<Object *>(owner)->getAI() : nullptr;
	if (ai == nullptr)
		return FALSE;
	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": DROP / SCAN; 742510's +0x60, E1) a slot with its own
	// slot turret is asked to fire while that turret holds a target (717480 gives each slot's turret the target, R52TB-2; the first
	// turret may hold none now: given up, or the unit idle and the slot's own look). Before: the first turret's target, so a
	// RELOAD_WHEN_ATTACK_STOPS clip (the Shogun's) reloaded after one shot. STAND-IN: the turret's target for the slot's request.
	// GGC_RA3_SLOT_TURRET_DROP_OLD=1 and GGC_RA3_SLOT_TURRET_SCAN_OLD=1 both: as before
	if (RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3HasSlotTurretFor(m_wslot) && (TurretAI::ra3DropOn() || TurretAI::ra3ScanOn()))
	{
		const TurretAI *ra3St = RA3AIUpdateInterface::fromAI(ai)->ra3SlotTurretFor(m_wslot);
		return ra3St != nullptr && ra3St->ra3HoldsTarget();
	}
	const WhichTurretType t = ai->getWhichTurretForWeaponSlot(m_wslot, nullptr);
	if (t != TURRET_INVALID)
	{
		const Object *tt = ai->getTurretTargetObject(t, FALSE);
		return tt != nullptr && !tt->isEffectivelyDead();
	}
	return owner->getCurrentWeapon() != this && owner->testStatus(OBJECT_STATUS_IS_ATTACKING);
}

void Weapon::ra3EnterAfterFire(const Object *owner)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	m_ra3EnterDue = 0;
	WeaponBonus bonus;
	computeBonus(owner, 0, bonus);
	// OpenCNC (rules 4, E222 12-12, 10'-b R47B-17) 75A4C0's POST_FIRE / 75A540's PER_CLIP, before the next state's draw.
	// GGC_RA3_REACQUIRE_ORDER_OLD=1: nothing (after the shot, as before)
	ra3ReacquireAtFireEnd(owner);
	const char *what = "CoolDown";
	if (m_ammoInClip <= 0)
	{
		// 742510 -> 4 OutOfAmmo (75A540) -> with AutoReloadsClip 5 the Reload (7BDF60: its draw now, from now)
		if (m_template->getAutoReloadsClip())
		{
			reloadWithBonus(owner, bonus, FALSE);
			what = "Reload";
		}
		else
		{
			m_status = OUT_OF_AMMO;
			m_whenWeCanFireAgain = 0x7fffffff;
			what = "OutOfAmmo";
		}
	}
	else if (ra3ReloadStopsOn() && !ra3RequestHeld(owner))
	{
		// 742510: rounds left, no request: RELOAD_WHEN_ATTACK_STOPS -> 5 the Reload (7BDF60 enters none with no clip), else 0 Ready
		if (m_template->isRA3ReloadWhenAttackStops() && m_template->getClipSize() > 0 && m_template->getAutoReloadsClip())
		{
			reloadWithBonus(owner, bonus, FALSE);
			what = "Reload (the attack stopped)";
		}
		else
		{
			m_status = READY_TO_FIRE;
			m_whenWeCanFireAgain = now;
			what = "Ready (the attack stopped)";
			if (owner->isReloadTimeShared())
				for (Int wt = 0; wt < WEAPONSLOT_COUNT; wt++)
					if (Weapon *weapon = owner->getWeaponInWeaponSlot((WeaponSlotType)wt))
					{
						weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
						weapon->setStatus(READY_TO_FIRE);
					}
		}
	}
	else
	{
		// 742510 -> 3 the CoolDown (7136A0: its draw now, from now)
		const Int delay = m_template->hasRA3Times()
			? m_template->getRA3Frames(WeaponTemplate::RA3_TIME_COOLDOWN, bonus.getField(WeaponBonus::RATE_OF_FIRE))
			: m_template->getDelayBetweenShots(bonus);
		m_status = BETWEEN_FIRING_SHOTS;
		m_whenLastReloadStarted = now;
		m_whenWeCanFireAgain = now + delay;
		if (owner->isReloadTimeShared())
			for (Int wt = 0; wt < WEAPONSLOT_COUNT; wt++)
				if (Weapon *weapon = owner->getWeaponInWeaponSlot((WeaponSlotType)wt))
				{
					weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
					weapon->setStatus(BETWEEN_FIRING_SHOTS);
				}
	}
	if (ra3DrawEnterLog())
		fprintf(stderr, "[drawenter] f%u %u %s %s: the Fire over, %s: next shot %u (rounds %d)\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), what, m_whenWeCanFireAgain, (int)m_ammoInClip);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3InstantClipOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INSTANT_CLIP_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3ToggleReloadOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_RELOAD_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 BIRTH_RELOAD_ALL: R51-02 = R51A-8, E2 + E3): Weapon.h
/*static*/ Bool Weapon::ra3BirthReloadAllOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BIRTH_RELOAD_ALL_OLD");
	return ra3InstantClipOn() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3BirthReloads(const WeaponTemplate *t, const Object *obj)
{
	// (TEST-ONLY: a scenario's "loadclips", ra3SetScenarioLoadedClips: its units ready from their making, as before)
	if (t == nullptr || obj == nullptr || s_ra3ScenarioLoadedClips || !ra3InstantClipOn() ||
		OpenCNCRules::ruleSetOf(obj) != OpenCNCRules::RULESET_RA3 || t->isRA3InstantLoadClip() || t->getClipSize() <= 0)
		return FALSE;
	// (725830 reads neither AutoReloadsClip nor the aircraft, E2) GGC_RA3_BIRTH_RELOAD_ALL_OLD=1: the HEAD's STAND-IN (E145, WP17: a weapon
	// not reloading by itself, NONE / RETURN_TO_BASE, and an aircraft's full and ready at once, for our aircraft went home for a weapon
	// reloading: getRemainingAmmo 0; ra3ReadsClipRounds now)
	if (ra3BirthReloadAllOn())
		return TRUE;
	return t->getAutoReloadsClip() && !obj->isKindOf(KINDOF_AIRCRAFT);
}

/*static*/ Bool Weapon::ra3ReadsClipRounds(const Object *owner)
{
	return owner != nullptr && ra3BirthReloadAllOn() && OpenCNCRules::ruleSetOf(owner) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15, 75A210 75A2D3-75A357, E2): Weapon.h
/*static*/ Bool Weapon::ra3SyncAmmoOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SYNC_AMMO_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void Weapon::ra3SyncAmmoFrom(const Object *owner, const Weapon &before)
{
	const Int clip = m_template->getClipSize();
	if (clip <= 0)
		return;    // (no clip: 75A210 divides by it; the data's two have 9 and 3)
	// (75A2D3-75A350: fild the old +0x1C, fdivr by the new clip +0x70, clamped to [0, 1], mulss, cvttss2si: min(before's, clip) for every
	// count, checked in single precision, E2; written when it differs, 75A350)
	const UnsignedInt n = before.m_ammoInClip < (UnsignedInt)clip ? before.m_ammoInClip : (UnsignedInt)clip;
	static const Bool s_log = getenv("GGC_RA3_WEAPON_CACHE_LOG") != nullptr && getenv("GGC_RA3_WEAPON_CACHE_LOG")[0] == '1';
	if (s_log && owner != nullptr)
		fprintf(stderr, "[wcache] f%u %u %s: synced %s from %s: rounds %u -> %u (clip %d)\n", TheGameLogic->getFrame(), (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), before.getName().str(), m_ammoInClip, n, clip);
	if (n != m_ammoInClip)
		m_ammoInClip = n;    // (0: out of ammo once its timer is over, getStatus; a RETURN_TO_BASE one rearms at its pad)
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE: R47B-14, E1 + E2): Weapon.h
/*static*/ Bool Weapon::ra3WeaponCacheOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WEAPON_CACHE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool Weapon::ra3WeaponCacheFor(const Object *obj)
{
	return obj != nullptr && ra3WeaponCacheOn() && OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON: R51-72, E2): Weapon.h
/*static*/ Bool Weapon::ra3MagnetMarkWeaponOn()
{
	if (!RA3MagneticEffectUpdate::ra3StickyOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAGNET_MARK_WEAPON_OLD");
	return !(old != nullptr && old[0] == '1');
}

void Weapon::ra3XferMark(Xfer *xfer)
{
	xfer->xferObjectID(&m_ra3MarkTo);
	xfer->xferUnsignedInt(&m_ra3MarkFrame);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, E2): Weapon.h
/*static*/ Bool Weapon::ra3InterleavePickAfterOn()
{
	if (!ra3InterleavePickOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INTERLEAVE_PICK_AFTER_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E145 12-04, the weapon package one: WPN-3) a new weapon: claude_docs/wpnpkg_1204.md, Weapon.h
void Weapon::ra3StartNew(const Object *sourceObj)
{
	// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 BIRTH_RELOAD_ALL: R51-02 = R51A-8, 742470 -> 725830 -> 7BDF60, E2 + E3) whether it
	// enters its Reload now: Weapon::ra3BirthReloads (with BIRTH_RELOAD_ALL on a RETURN_TO_BASE / NONE weapon and an aircraft's too: the
	// E145 STAND-IN (WP17, E0: those full, for our jets and drones went home for one reloading) gone; round 47's question answered by R51-02)
	// (TEST-ONLY: a scenario's "loadclips", ra3SetScenarioLoadedClips: its units ready from their making, as before)
	if (!ra3BirthReloads(m_template, sourceObj))
	{
		loadAmmoNow(sourceObj);
		return;
	}
	m_ammoInClip = 0;	// (6FE7FD: the clip's +0x1C 0)
	reloadAmmo(sourceObj);	// (742470 -> 725830: ClipSize > 0, the clip not full -> state 5, its reload from now)
	// (then 7BDF60 fills the clip at once, 7BE04E-7BE074, and it is ready R frames later: reloadWithBonus; R51A-8, E2)
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E145 12-04, the weapon package one: BHR-1) its unit's toggle switched: claude_docs/wpnpkg_1204.md, Weapon.h
void Weapon::ra3ToggleReload(const Object *sourceObj)
{
	if (m_template->isRA3InstantLoadClip())
	{
		// (7A8420: the clip full, its machine not touched: one reloading goes on with it)
		if (getStatus() != RELOADING_CLIP)
		{
			m_ammoInClip = m_template->getClipSize() > 0 ? m_template->getClipSize() : 0x7fffffff;
			if (m_whenWeCanFireAgain == 0x7fffffff)
				m_whenWeCanFireAgain = TheGameLogic->getFrame();	// (out of ammo: ready again)
		}
		return;
	}
	if (m_template->getClipSize() <= 0 || !m_template->getAutoReloadsClip())
		return;	// (725830: no clip, no reload; STAND-IN: a weapon rearmed at its pad, not reloaded here: see ra3StartNew)
	// OpenCNC (rules 4, E203 12-07, 8c TOGGLE_FIRE_CUT: R47T-19 / R47T-17, E3: the Fire left after 3 / 7 / 1 frames, 989 f4044 / f4842 /
	// f5004; 75A4C0 takes 14 off as the Fire is left, 7424D0 as the PreFire is, E1) the switch leaves the state it is in now: a Fire under
	// way ends this frame and the owner's IS_FIRING_WEAPON is off now (RA3AIUpdateInterface::ra3EndPreFireFiring; a PreFire's, put on with
	// PREFIRE_STATUS, too). Its own weapon set's weapon. GGC_RA3_TOGGLE_FIRE_CUT_OLD=1: 14 kept to its deadline, as before
	if (ra3ToggleFireCutOn() && sourceObj != nullptr && sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
	{
		const UnsignedInt ra3Now = TheGameLogic->getFrame();
		if (ra3Now < m_ra3FireUntil || ra3Now < m_whenPreAttackFinished)
		{
			if (ra3DrawEnterLog())
				fprintf(stderr, "[drawenter] f%u %u %s %s: the toggle cuts its %s (it ended at %u)\n", ra3Now, (unsigned)sourceObj->getID(),
					sourceObj->getTemplate()->getName().str(), getName().str(), ra3Now < m_ra3FireUntil ? "Fire" : "PreFire",
					ra3Now < m_ra3FireUntil ? m_ra3FireUntil : m_whenPreAttackFinished);
			if (ra3Now < m_ra3FireUntil)
				m_ra3FireUntil = ra3Now;
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3EndPreFireFiring();
		}
	}
	// (6DC0A0 -> 609B20: the state it is in left for the reload: its aiming cut short)
	if (TheGameLogic->getFrame() < m_whenPreAttackFinished)
	{
		m_whenPreAttackFinished = 0;
		clearRA3Aim();
	}
	m_ammoInClip = 0;	// (7A8420: 0, then 725830)
	reloadAmmo(sourceObj);
}

//-------------------------------------------------------------------------------------------------
Int Weapon::getClipReloadTime(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return m_template->getClipReloadTime(bonus);
}

//-------------------------------------------------------------------------------------------------
void Weapon::setClipPercentFull(Real percent, Bool allowReduction)
{
	if (m_template->getClipSize() == 0)
		return;

	Int ammo = REAL_TO_INT_FLOOR(m_template->getClipSize() * percent);
	if (ammo > m_ammoInClip || (allowReduction && ammo < m_ammoInClip))
	{
		m_ra3EnterDue = 0;	// (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: its times set now; 0 already with GGC_RA3_WEAPON_DRAW_ENTER_OLD=1)
		m_ammoInClip = ammo;
		m_status = m_ammoInClip ? OUT_OF_AMMO : READY_TO_FIRE;
		//CRCDEBUG_LOG(("Weapon::setClipPercentFull() just set m_status to %d (ammo in clip is %d)", m_status, m_ammoInClip));
		m_whenLastReloadStarted = TheGameLogic->getFrame();
		m_whenWeCanFireAgain = m_whenLastReloadStarted;
		//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::setClipPercentFull", m_whenWeCanFireAgain));
		rebuildScatterTargets();
	}
}

//-------------------------------------------------------------------------------------------------
void Weapon::rebuildScatterTargets()
{
	m_scatterTargetsUnused.clear();
	Int scatterTargetsCount = m_template->getScatterTargetsVector().size();
	if (scatterTargetsCount)
	{
		// When I reload, I need to rebuild the list of ScatterTargets to shoot at.
		for (Int targetIndex = 0; targetIndex < scatterTargetsCount; targetIndex++)
			m_scatterTargetsUnused.push_back( targetIndex );
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, result-A package 2 A; R40A-2 / R41B-1) a HoldDuringReload weapon's reload freezes its unit.
/// GGC_RA3_HOLD_RELOAD_OLD=1: not, as before
static Bool ra3HoldReloadOn()
{
	return Pathfinder::ra3Rules4Game() && !( GGC_LOGIC_ENV("GGC_RA3_HOLD_RELOAD_OLD") && GGC_LOGIC_ENV("GGC_RA3_HOLD_RELOAD_OLD")[0] == '1' );
}

/// OpenCNC (rules 4, result-A package 2 B; R40A-4 / R41B-2) a FORCE_EMPTY_ENTIRE_CLIP weapon's shot makes its unit busy for
/// its Fire. GGC_RA3_EMPTY_CLIP_HOLD_OLD=1: not, as before
static Bool ra3EmptyClipHoldOn()
{
	return Pathfinder::ra3Rules4Game() && !( GGC_LOGIC_ENV("GGC_RA3_EMPTY_CLIP_HOLD_OLD") && GGC_LOGIC_ENV("GGC_RA3_EMPTY_CLIP_HOLD_OLD")[0] == '1' );
}

/// OpenCNC (rules 4, E103 11-30, the ability leftovers package AP2-3; R42A-10) every clip's reload with R > 0 frames puts status
/// 15 IS_RELOADING_WEAPON on its unit. GGC_RA3_RELOAD15_ALL_OLD=1: only a HoldDuringReload weapon's, as before
static Bool ra3Reload15AllOn()
{
	return Pathfinder::ra3Rules4Game() && !( GGC_LOGIC_ENV("GGC_RA3_RELOAD15_ALL_OLD") && GGC_LOGIC_ENV("GGC_RA3_RELOAD15_ALL_OLD")[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void Weapon::reloadWithBonus(const Object *sourceObj, const WeaponBonus& bonus, Bool loadInstantly)
{
	// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) a reload now (a toggle's, a rearm, its own at its Fire's end): no state left to
	// enter later. 0 already with GGC_RA3_WEAPON_DRAW_ENTER_OLD=1
	m_ra3EnterDue = 0;
	if (m_template->getClipSize() > 0 &&
			m_ammoInClip == m_template->getClipSize() &&
			!sourceObj->isReloadTimeShared())
		return;	// don't restart our reload delay.

	m_ammoInClip = m_template->getClipSize();
	if (m_ammoInClip <= 0)
		m_ammoInClip = 0x7fffffff;	// 0 == unlimited (or effectively so)

	m_status = RELOADING_CLIP;
	Real reloadTime = loadInstantly ? 0 : m_template->getClipReloadTimeForReload(bonus);
	if (!loadInstantly)
		reloadTime += m_ra3FiringBeforeReload;	// OpenCNC (S3-2): 0 but after a Red Alert 3 weapon's last shot of a clip
	m_whenLastReloadStarted = TheGameLogic->getFrame();
	m_whenWeCanFireAgain = m_whenLastReloadStarted + reloadTime;
	//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::reloadWithBonus 1", m_whenWeCanFireAgain));
	// OpenCNC (rules 4, result-A package 2 A; R40A-2 / R41B-1: 7BDF60 WeaponReloadState's entry, pg28.c, E1; masks41 7BE0BF /
	// 7425BB, E2) the original's Reload begins when the shot's Fire (its FiringDuration) is over: with R > 0 reload frames a
	// HoldDuringReload weapon (the template's +297: the dog's maul, the terror drone's leap) disables its unit TEMPORARILY_BUSY
	// (8) till then + R, and status 15 IS_RELOADING_WEAPON is on till the Reload's exit (742590). Ours: its unit frozen
	// (ra3StartFreezeFrom: no AI update, commands kept, the kept one run at the end) from the Fire's end to the reload's,
	// status 15 meanwhile. STAND-IN: status 15 only for these weapons (the original's for every Reload with R > 0). Only
	// its unit's own weapon (its slot's): not the temporary one of a projectile's detonation (WeaponStore::
	// handleProjectileDetonation: the dog's landing fires its maul again)
	if (!loadInstantly && m_template->isRA3HoldDuringReload() && ra3HoldReloadOn() && sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
	{
		const UnsignedInt ra3From = m_whenLastReloadStarted + (UnsignedInt)m_ra3FiringBeforeReload;
		if (m_whenWeCanFireAgain > ra3From)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3StartFreezeFrom(ra3From, m_whenWeCanFireAgain);
	}

	// OpenCNC (rules 4, E103 11-30, the ability leftovers package AP2-3; R42A-10: 7BDF60, WeaponReloadState's entry, pg28.c, E1:
	// ClipSize > 0, the clip not full, R = the reload's frames (the rate of fire in) not 0 -> the owner's status 15
	// IS_RELOADING_WEAPON on; 742590, its exit, reacq34.c, E1: 15 off, whatever other weapon still reloads) each reload of a clip
	// with R > 0 frames of its unit's own weapon (not a detonation's temporary one) puts 15 on from the shot's Fire's end (the
	// Reload's start) till the reload's end, off then (RA3WeaponStatuses::setTimedStatus). A HoldDuringReload weapon's of a unit
	// with an AI as before (above: its frozen time, 15 with it). STAND-IN: 742590's Lua event 18 not sent.
	// GGC_RA3_RELOAD15_ALL_OLD=1: not
	if (!loadInstantly && m_template->getClipSize() > 0 && ra3Reload15AllOn() && sourceObj->getWeaponInWeaponSlot(m_wslot) == this &&
	    !(m_template->isRA3HoldDuringReload() && ra3HoldReloadOn() && sourceObj->getAI() != nullptr))
	{
		static const Int ra3Reloading15 = RA3WeaponStatuses::statusIndex("IS_RELOADING_WEAPON");
		const UnsignedInt ra3From = m_whenLastReloadStarted + (UnsignedInt)m_ra3FiringBeforeReload;
		if (ra3Reloading15 >= 0 && m_whenWeCanFireAgain > ra3From)
			RA3WeaponStatuses::setTimedStatus(const_cast<Object *>(sourceObj), ra3Reloading15, ra3From, m_whenWeCanFireAgain);
	}

			// if we are sharing reload times
			// go through other weapons in weapon set
			// set their m_whenWeCanFireAgain to this guy's delay
			// set their m_status to this guy's status
	if (sourceObj->isReloadTimeShared())
	{
		for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
		{
			Weapon *weapon = sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt);
			if (weapon)
			{
				weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
				//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::reloadWithBonus 2", m_whenWeCanFireAgain));
				weapon->setStatus(RELOADING_CLIP);
			}
		}
	}

	rebuildScatterTargets();
}

//-------------------------------------------------------------------------------------------------
static void clipToTerrainExtent(Coord3D& approachTargetPos)
{
	Region3D bounds;
	TheTerrainLogic->getExtent(&bounds);
	if (approachTargetPos.x < bounds.lo.x+PATHFIND_CELL_SIZE_F) {
		approachTargetPos.x = bounds.lo.x+PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.y < bounds.lo.y+PATHFIND_CELL_SIZE_F) {
		approachTargetPos.y = bounds.lo.y+PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.x > bounds.hi.x-PATHFIND_CELL_SIZE_F) {
		approachTargetPos.x = bounds.hi.x-PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.y > bounds.hi.y-PATHFIND_CELL_SIZE_F) {
		approachTargetPos.y = bounds.hi.y-PATHFIND_CELL_SIZE_F;
	}
}

//-------------------------------------------------------------------------------------------------
void Weapon::onWeaponBonusChange(const Object *source)
{
	// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: 6F8FE0 reads the rate of fire as each state is entered, E1 + E2) a Fire under
	// way: its next state's draw takes the rate then; nothing set now. Never with GGC_RA3_WEAPON_DRAW_ENTER_OLD=1 (0)
	if (m_ra3EnterDue != 0)
		return;
	// We are concerned with our reload times being off if our ROF just changed.

	WeaponBonus bonus;
	computeBonus(source, 0, bonus); // The middle arg is for projectiles to inherit damage bonus from launcher

	Int newDelay;
	Bool needUpdate = FALSE;

	// OpenCNC (S3-2): Red Alert 3's times: the shortest Reload or CoolDown (no random number, as Zero Hour's)
	const Real rof = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	if( getStatus() == RELOADING_CLIP )
	{
		newDelay = m_template->hasRA3Times() ? m_template->getRA3Frames(WeaponTemplate::RA3_TIME_RELOAD, rof, TRUE)
			: m_template->getClipReloadTime(bonus);
		needUpdate = TRUE;
	}
	else if( getStatus() == BETWEEN_FIRING_SHOTS )
	{
		newDelay = m_template->hasRA3Times() ? m_template->getRA3Frames(WeaponTemplate::RA3_TIME_COOLDOWN, rof, TRUE)
			: m_template->getDelayBetweenShots(bonus);
		needUpdate = TRUE;
	}

	if( needUpdate )
	{
		m_whenLastReloadStarted = TheGameLogic->getFrame();
		m_whenWeCanFireAgain = m_whenLastReloadStarted + newDelay;

		if (source->isReloadTimeShared())
		{
			for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
			{
				Weapon *weapon = source->getWeaponInWeaponSlot((WeaponSlotType)wt);
				if (weapon)
				{
					weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
					weapon->setStatus(RELOADING_CLIP);
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::computeApproachTarget(const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D& approachTargetPos) const
{
	// compute unit direction vector from us to our victim
	const Coord3D *targetPos;
	Coord3D dir;
	if (target)
	{
		targetPos = target->getPosition();
		ThePartitionManager->getVectorTo( target, source, ATTACK_RANGE_CALC_TYPE, dir );
	}
	else if (pos)
	{
		targetPos = pos;
		ThePartitionManager->getVectorTo( source, pos, ATTACK_RANGE_CALC_TYPE, dir );
		// Flip the vector to get from source to pos.
		dir.x = -dir.x;
		dir.y = -dir.y;
		dir.z = -dir.z;
	}
	else
	{
		DEBUG_CRASH(("error"));
		approachTargetPos.zero();
		return false;
	}

	Real dist = dir.length();
	Real minAttackRange = m_template->getMinimumAttackRange();
	if (minAttackRange > PATHFIND_CELL_SIZE_F && dist < minAttackRange)
	{
		// We aret too close, so move away from the target.
		DEBUG_ASSERTCRASH((minAttackRange<0.9f*getAttackRange(source)), ("Min attack range is too near attack range."));
		// Recompute dir, cause if the bounding spheres touch, it will be 0.
		Coord3D srcPos = *source->getPosition();
		dir.x = srcPos.x-targetPos->x;
		dir.y = srcPos.y-targetPos->y;
#ifdef ATTACK_RANGE_IS_2D
		dir.z = 0.0f;
#else
		dir.z = srcPos.z-targetPos->z;
#endif
		dir.normalize();

		// if we're airborne and too close, just head for the opposite side.
		if (source->isAboveTerrain())
		{
			// Don't do a 180 degree turn.
			Real angle = DETMATH_atan2(-dir.y, -dir.x);
			Real relAngle = source->getOrientation()- angle;
			if (relAngle>2*PI) relAngle -= 2*PI;
			if (relAngle<-2*PI) relAngle += 2*PI;
			if (fabs(relAngle)<PI/2) {
				dir.x = -dir.x;
				dir.y = -dir.y;
				dir.z = -dir.z;
			}
		}

		if (angleOffset != 0.0f)
		{
			Real angle = DETMATH_atan2(dir.y, dir.x);
			dir.x = (Real)Cos(angle + angleOffset);
			dir.y = (Real)Sin(angle + angleOffset);
		}

		// select a spot along the line between us, halfway between the min & max range.
		Real attackRange = (getAttackRange(source) + minAttackRange)/2.0f;
#ifdef ATTACK_RANGE_IS_2D
		if (target)
			attackRange += target->getGeometryInfo().getBoundingCircleRadius();
		attackRange += source->getGeometryInfo().getBoundingCircleRadius();
#else
		if (target)
			attackRange += target->getGeometryInfo().getBoundingSphereRadius();
		attackRange += source->getGeometryInfo().getBoundingSphereRadius();
#endif
		approachTargetPos.x = attackRange * dir.x + targetPos->x;
		approachTargetPos.y = attackRange * dir.y + targetPos->y;
		approachTargetPos.z = attackRange * dir.z + targetPos->z;
		///@todo - make sure we can get to the approach position.
		clipToTerrainExtent(approachTargetPos);
		return false;
	}

	const Real FUDGE = 0.001f;
	if (dist < FUDGE)
	{
		// we're close enough!
		approachTargetPos = *source->getPosition();
		return true;
	}
	else
	{
		if (isContactWeapon())
		{
			// Weapon is basically a contact weapon, like a car bomb.  The approach target logic
			// has been modified to let it approach the object, so just return the target position.	jba.
			approachTargetPos = *targetPos;
			return false;
		}

		dir.x /= dist;
		dir.y /= dist;
		dir.z /= dist;

		if (angleOffset != 0.0f)
		{
			Real angle = DETMATH_atan2(dir.y, dir.x);
			dir.x = (Real)Cos(angle + angleOffset);
			dir.y = (Real)Sin(angle + angleOffset);
		}

		// select a spot along the line between us, in range of our weapon
		const Real ATTACK_RANGE_APPROACH_FUDGE = 0.9f;
		Real attackRange = getAttackRange(source) * ATTACK_RANGE_APPROACH_FUDGE;
		approachTargetPos.x = attackRange * dir.x + targetPos->x;
		approachTargetPos.y = attackRange * dir.y + targetPos->y;
		approachTargetPos.z = attackRange * dir.z + targetPos->z;

		if (source->getAI() && source->getAI()->isAircraftThatAdjustsDestination()) {
			// Adjust the target so that we are not stacked atop another aircraft.
			TheAI->pathfinder()->adjustTargetDestination(source, target, pos, this, &approachTargetPos);
		}

		return false;
	}
}

//-------------------------------------------------------------------------------------------------
//Special case attack range calculate that fakes moving the object (to a garrisoned point) without
//actually moving the object. This is used to help determine if a garrisoned unit not yet
//positioned can attack someone.
//-------------------------------------------------------------------------------------------------
Bool Weapon::isSourceObjectWithGoalPositionWithinAttackRange( const Object *source, const Coord3D *goalPos, const Object *target, const Coord3D *targetPos ) const
{

	Real distSqr;
	if( target )
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, target, ATTACK_RANGE_CALC_TYPE );
	else if( targetPos )
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, targetPos, ATTACK_RANGE_CALC_TYPE );
	else
		return false;

	Real attackRangeSqr = sqr( getAttackRange( source ) );
	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
	if (distSqr < minAttackRangeSqr)
#else
	if (distSqr < minAttackRangeSqr-0.5f)
#endif
	{
		return false;
	}
	return (distSqr <= attackRangeSqr);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isWithinAttackRange(const Object *source, const Coord3D* pos) const
{
	Real distSqr = ThePartitionManager->getDistanceSquared( source, pos, ATTACK_RANGE_CALC_TYPE );
	Real attackRangeSqr = sqr(getAttackRange(source));
	// OpenCNC (IDA round 14, 14.1.2: 81C350, 6F7E20, 713770): Red Alert 3's range at a place is 5 less again than at an
	// object (AttackRange - 5 there, - 10 here)
	if (ra3RangeRules() && WeaponTemplate::ra3Round14On())
		attackRangeSqr = sqr(max(0.0f, getAttackRange(source) - 5.0f));
	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
	if (distSqr < minAttackRangeSqr)
#else
	if (distSqr < minAttackRangeSqr-0.5f)
#endif
	{
		return false;
	}
	return (distSqr <= attackRangeSqr);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isWithinAttackRange(const Object *source, const Object *target) const
{
	Real distSqr;
	Real attackRangeSqr = sqr(getAttackRange(source));

	if( !target->isKindOf(KINDOF_BRIDGE) )
	{
		distSqr = ThePartitionManager->getDistanceSquared( source, target, ATTACK_RANGE_CALC_TYPE );
	}
	else
	{
		// Special case - bridges have two attackable points at either end.
		TBridgeAttackInfo info;
		TheTerrainLogic->getBridgeAttackPoints(target, &info);
		distSqr = ThePartitionManager->getDistanceSquared( source, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE );
		if (distSqr>attackRangeSqr)
		{
			// Try the other one.
			distSqr = ThePartitionManager->getDistanceSquared( source, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE );
		}
	}

	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
	if (distSqr < minAttackRangeSqr)
#else
	if (distSqr < minAttackRangeSqr-0.5f)
#endif
	{
		// too close. can't attack.
		return false;
	}

	if( distSqr <= attackRangeSqr )
	{
		// Note - only compare contact weapons with structures.  If you do the collision check
		// against vehicles, the attacker may get close enough to the vehicle to get crushed
		// before it fires its weapon.  jba.
		// OpenCNC (Red Alert 3, R11.5 (3)): not in Red Alert 3, whose range check is the range plus both objects' bounding
		// radii (the original's 0x713770 with its callers): the Kirov's bombs (AttackRange 5: a range of 0, a "contact
		// weapon" here) drop on the building it is over, it never touches it. GGC_RA3_CONTACT_OLD=1: as before
		const Bool contactOld = (GGC_LOGIC_ENV("GGC_RA3_CONTACT_OLD") && GGC_LOGIC_ENV("GGC_RA3_CONTACT_OLD")[0] == '1');
		const Bool ra3Range = !contactOld && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family();
		if( isContactWeapon() && target->isKindOf(KINDOF_STRUCTURE) && !ra3Range )
		{
			//We're close enough to fire off ranged weapons -- but in the case of contact weapons
			//we want to do a more detailed check to see if we're actually colliding with the target.
			ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions( source->getPosition(), source->getGeometryInfo(), 0.0f );
			MemoryPoolObjectHolder hold( iter );
			for( Object *them = iter->first(); them; them = iter->next() )
			{
				if( target == them )
				{
					return true;
				}
			}
			return false;
		}
		return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isTooClose(const Object *source, const Object *target) const
{
	Real minAttackRange = m_template->getMinimumAttackRange();
	if (minAttackRange == 0.0f)
		return false;

	Real distSqr = ThePartitionManager->getDistanceSquared( source, target, ATTACK_RANGE_CALC_TYPE );
	if (distSqr < sqr(minAttackRange))
	{
		return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isTooClose( const Object *source, const Coord3D *pos ) const
{
	Real minAttackRange = m_template->getMinimumAttackRange();
	if (minAttackRange == 0.0f)
		return false;

	Real distSqr = ThePartitionManager->getDistanceSquared( source, pos, ATTACK_RANGE_CALC_TYPE );
	if (distSqr < sqr(minAttackRange))
	{
		return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isGoalPosWithinAttackRange(const Object *source, const Coord3D* goalPos, const Object *target, const Coord3D* targetPos)	const
{
	Real distSqr;
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	// Note 2 - even with RATIONALIZE_ATTACK_RANGE, we still need to subtract 1/4 of a pathfind cell,
	// otherwise if it teters on the edge, attacks can fail.  jba.
	Real attackRangeSqr = sqr(getAttackRange(source)-(PATHFIND_CELL_SIZE_F*0.25f));

	if (target != nullptr)
	{
		if (target->isKindOf(KINDOF_BRIDGE))
		{
			// Special case - bridges have two attackable points at either end.
			TBridgeAttackInfo info;
			TheTerrainLogic->getBridgeAttackPoints(target, &info);
			distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE );
			if (distSqr>attackRangeSqr)
			{
				// Try the other one.
				distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE );
			}
		}
		else
		{
			distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, target, ATTACK_RANGE_CALC_TYPE );
		}
	}
	else
	{
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, targetPos, ATTACK_RANGE_CALC_TYPE );
	}

	// Note - oversize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	// Note 2 - even with RATIONALIZE_ATTACK_RANGE, we still need to add 1/4 of a pathfind cell,
	// otherwise if it teters on the edge, attacks can fail.  jba.
	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange()+(PATHFIND_CELL_SIZE_F*0.25f));
#ifdef RATIONALIZE_ATTACK_RANGE
	if (distSqr < minAttackRangeSqr)
#else
	if (distSqr < minAttackRangeSqr-0.5f)
#endif
	{
		return false;
	}
	return (distSqr <= attackRangeSqr);
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getPercentReadyToFire() const
{
	switch (getStatus())
	{
		case OUT_OF_AMMO:
		case PRE_ATTACK:
			return 0.0f;

		case READY_TO_FIRE:
			return 1.0f;

		case BETWEEN_FIRING_SHOTS:
		case RELOADING_CLIP:
		{
			UnsignedInt now = TheGameLogic->getFrame();
			UnsignedInt nextShot = getPossibleNextShotFrame();
			DEBUG_ASSERTCRASH(now >= m_whenLastReloadStarted, ("now >= m_whenLastReloadStarted"));
			if (now >= nextShot)
				return 1.0f;

			DEBUG_ASSERTCRASH(nextShot >= m_whenLastReloadStarted, ("nextShot >= m_whenLastReloadStarted"));
			UnsignedInt totalTime = nextShot - m_whenLastReloadStarted;
			if (totalTime == 0)
			{
				return 1.0f;
			}

			UnsignedInt timeLeft = nextShot - now;
			DEBUG_ASSERTCRASH(timeLeft <= totalTime, ("timeLeft <= totalTime"));
			UnsignedInt timeSoFar = totalTime - timeLeft;
			if (timeSoFar >= totalTime)
			{
				return 1.0f;
			}
			else
			{
				return (Real)timeSoFar / (Real)totalTime;
			}
		}
	}
	DEBUG_CRASH(("should not get here"));
	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getAttackRange(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	// OpenCNC (Red Alert 3, R11.5; the original's 0x713770): ScaleAttackRangeByAmmoRemaining, times the shots left of
	// its clip (the Century bomber: its range falls as it drops its bombs)
	if (m_template->isRA3ScaleRangeByAmmo() && m_template->getClipSize() > 0 && ra3RangeRules())
		return m_template->getAttackRange(bonus) * (Real)m_ammoInClip / (Real)m_template->getClipSize();
	return m_template->getAttackRange(bonus);

	//Contained objects have longer ranges.
	//const Object *container = source->getContainedBy();
	//if( container )
	//{
	//	attackRange += container->getGeometryInfo().getBoundingCircleRadius();
	//}
	//return attackRange;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, f3d; IDA round 23 B 23.3.3, fa23.c E1): Red Alert 3's reach 713770 against a target dz above the
	shooter (the target's height less the shooter's place's): AttackRange less 5; when the shooter is at least
	RangeBonusMinHeight above it (-dz >= +12), plus RangeBonus (+16) and RangeBonusPerFoot (+20) for every foot beyond; 0
	when RestrictedHeightRange (+168) is above 0 and |dz| beyond it, or the sum below 0; times the range bonus (6F9260:
	ours the weapon bonus's RANGE, as getAttackRange; 7EF6F0's cap with the owner's +132 0x20000000: not ours); with
	ScaleAttackRangeByAmmoRemaining (+295) times the clip's share left (as getAttackRange). With none of the height
	fields it is getAttackRange (the same arithmetic). Without Red Alert 3's range rules (ra3RangeRules: GGC_RA3_RANGE_OLD=1,
	not Red Alert 3): getAttackRange */
Real Weapon::getRA3Reach(const Object *source, Real dz) const
{
	if (!ra3RangeRules())
		return getAttackRange(source);
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	const Real minHeight = m_template->getRA3RangeBonusMinHeight();
	Real reach = m_template->getUnmodifiedAttackRange() - 5.0f;
	if (-dz >= minHeight)
		reach += m_template->getRA3RangeBonus() + (-dz - minHeight) * m_template->getRA3RangeBonusPerFoot();
	const Real restricted = m_template->getRA3RestrictedHeightRange();
	if ((restricted > 0.0f && fabs(dz) > restricted) || reach < 0.0f)
		reach = 0.0f;
	reach = reach * bonus.getField(WeaponBonus::RANGE);
	if (m_template->isRA3ScaleRangeByAmmo() && m_template->getClipSize() > 0)
		return reach * (Real)m_ammoInClip / (Real)m_template->getClipSize();
	return reach;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getAttackDistance(const Object *source, const Object *victimObj, const Coord3D* victimPos) const
{
	Real range = getAttackRange(source);

	if (victimObj != nullptr)
	{
	#ifdef ATTACK_RANGE_IS_2D
		range += source->getGeometryInfo().getBoundingCircleRadius();
		range += victimObj->getGeometryInfo().getBoundingCircleRadius();
	#else
		range += source->getGeometryInfo().getBoundingSphereRadius();
		range += victimObj->getGeometryInfo().getBoundingSphereRadius();
	#endif
	}

	return range;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos, Bool isForced)
{
	if (!m_template)
		return 0.0f;

	// if the weapon is just reloading, it's ok. if it's out of ammo
	// (and won't autoreload), then we aren't gonna do any damage.
	if (getStatus() == OUT_OF_AMMO && !m_template->getAutoReloadsClip())
		return 0.0f;

	// (R11.2 (3)) Red Alert 3: nothing against what all of its effects refuse
	if (victimObj && m_template->ra3EffectsRefuse(victimObj, sourceObj, 0, isForced))
		return 0.0f;

	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);

	const Real est = m_template->estimateWeaponTemplateDamage(sourceObj, victimObj, victimPos, bonus);
	// OpenCNC (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-17, 747260 -> 79C150 / 79C670, E2 + test29-1-p40 E3) when the
	// importer gave RA3Nuggets, ra3EffectsRefuse above has already asked every DamageNugget's estimate (> 0, 0 on full-health healing) and
	// every non-damage attack nugget's filter (AttributeModifierNugget on AAGA_RepairWeapon accepts a full-health friendly vehicle): do
	// not let the legacy template-level healing estimate 0 reject a target an attack nugget accepted
	if (est <= 0.0f && victimObj != nullptr && m_template->hasRA3Nuggets() && WeaponSet::ra3FriendWeaponTargetOn())
		return 1.0f;
	return est;
}

//-------------------------------------------------------------------------------------------------
void Weapon::newProjectileFired(const Object *sourceObj, const Object *projectile, const Object *victimObj, const Coord3D *victimPos )
{
	// If I have a stream, I need to tell it about this new guy
	if( m_template->getProjectileStreamName().isEmpty() )
		return; // nope, no streak logic to do

	Object* projectileStream = TheGameLogic->findObjectByID(m_projectileStreamID);
	if( projectileStream == nullptr )
	{
		m_projectileStreamID = INVALID_ID;	// reset, since it might have been "valid" but deleted out from under us
		const ThingTemplate* pst = TheThingFactory->findTemplate(m_template->getProjectileStreamName());
		projectileStream = TheThingFactory->newObject( pst, sourceObj->getControllingPlayer()->getDefaultTeam() );
		if( projectileStream == nullptr )
			return;
		m_projectileStreamID = projectileStream->getID();
	}

	//Check for projectile stream update
	static NameKeyType key_ProjectileStreamUpdate = NAMEKEY("ProjectileStreamUpdate");
	ProjectileStreamUpdate* update = (ProjectileStreamUpdate*)projectileStream->findUpdateModule(key_ProjectileStreamUpdate);
	if( update )
	{
		update->setPosition( sourceObj->getPosition() );
		update->addProjectile( sourceObj->getID(), projectile->getID(), victimObj ? victimObj->getID() : INVALID_ID, victimPos );
		return;
	}

}

//-------------------------------------------------------------------------------------------------
void Weapon::createLaser( const Object *sourceObj, const Object *victimObj, const Coord3D *victimPos )
{
	const ThingTemplate* pst = TheThingFactory->findTemplate(m_template->getLaserName());
	if( !pst )
	{
		DEBUG_CRASH( ("Weapon::createLaser(). %s could not find template for its laser %s.",
			sourceObj->getTemplate()->getName().str(), m_template->getLaserName().str() ) );
		return;
	}
	Object* laser = TheThingFactory->newObject( pst, sourceObj->getControllingPlayer()->getDefaultTeam() );
	if( laser == nullptr )
		return;

	// Give it a good basis in reality to ensure it can draw when on screen.
	laser->setPosition(sourceObj->getPosition());

	//Check for laser update
	Drawable *draw = laser->getDrawable();
	if( draw )
	{
		static NameKeyType key_LaserUpdate = NAMEKEY( "LaserUpdate" );
		LaserUpdate *update = (LaserUpdate*)draw->findClientUpdateModule( key_LaserUpdate );
		if( update )
		{
			Coord3D pos = *victimPos;
			if( victimObj && !victimObj->isKindOf( KINDOF_PROJECTILE ) && !victimObj->isAirborneTarget() )
			{
				//Targets are positioned on the ground, so raise the beam up so we're not shooting their feet.
				//Projectiles are a different story, target their exact position.
				pos.z += 10.0f;
			}
			update->initLaser( sourceObj, victimObj, sourceObj->getPosition(), &pos, m_template->getLaserBoneName() );
		}
	}
}

//-------------------------------------------------------------------------------------------------
// return true if we auto-reloaded our clip after firing.
/// OpenCNC (rules 4: the physics or the state machine on; IDA round 23 B 23.3.1, E1; test16-7b, E3): the original's Fire
/// state asks no range: a FinishAttackOnceStarted shot begun (Weapon::ra3Finishing) goes off out of range too.
/// GGC_RA3_FINISHATTACK_OLD=1: Generals' range test, as before
/// (E251 12-14, SHOT_NORANGE: R51-06, 6FED50 is the latch's, 79BDE0 asks no range for any shot, E2) the general rule's case now
/// (Weapon::ra3ShotNoRangeOn); with GGC_RA3_FINISHATTACK_OLD=1 its case still tested (privateFireWeapon)
static Bool ra3FinishIgnoresRange()
{
	if (GGC_LOGIC_ENV("GGC_RA3_FINISHATTACK_OLD") && GGC_LOGIC_ENV("GGC_RA3_FINISHATTACK_OLD")[0] == '1')
		return FALSE;
	return OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 SHOT_NORANGE: R51-06 = R51B-9 / -10 / -11 / -13, r51_result_B 6-2: 7AD5F0
	(the Fire state's enter) asks only the request latch +0x60 and the target mode, then 79BDE0; 79BDE0's and 790D80's call tables have no
	range test (725950 / 7471E0 / 747220 / 759420), E2, the analysis session checked 7AD5F0-7AD67F again; the range is asked where the latch
	is set, 759DF0 at the end of each slot update (E1 + E2: ours the request, Weapon::ra3NoteRequest / PREFIRE_ABORT); the clip's -1 is
	790ED1-790ED4, in the shot only, E2 + t51n E3: a latch down fires nothing and spends nothing) a Red Alert 3 game of rules 4: no shot
	asks the range. FINISHATTACK (here), BLINDFIRE_NORANGE (TurretAI) and STRAFE_FIRE_FRAME (RA3StrafeAreaUpdate) were its special
	cases; each of their switches =1 keeps its own case's range test (RA3KeepRangeScope). GGC_RA3_SHOT_NORANGE_OLD=1: Generals' range
	test at the shot, as before (and the special cases by their own switches) */
//-------------------------------------------------------------------------------------------------
/*static*/ Bool Weapon::ra3ShotNoRangeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHOT_NORANGE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Int s_ra3KeepRange = 0;	// (E251, SHOT_NORANGE) RA3KeepRangeScope's count (not saved: within one call)

/*static*/ void Weapon::ra3KeepRange( Int delta )
{
	s_ra3KeepRange += delta;
}

/// (E251, SHOT_NORANGE) GGC_RA3_FINISHATTACK_OLD=1 (its own case kept as the HEAD's, below)
static Bool ra3FinishAttackOld()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FINISHATTACK_OLD");
	return old != nullptr && old[0] == '1';
}

//DECLARE_PERF_TIMER(fireWeapon)
Bool Weapon::privateFireWeapon(
	const Object *sourceObj,
	Object *victimObj,
	const Coord3D* victimPos,
	Bool isProjectileDetonation,
	Bool ignoreRanges,
	WeaponBonusConditionFlags extraBonusFlags,
	ObjectID* projectileID,
	Bool inflictDamage
)
{
	//CRCDEBUG_LOG(("Weapon::privateFireWeapon() for %s", DescribeObject(sourceObj).str()));
	//USE_PERF_TIMER(fireWeapon)
	if (projectileID)
		*projectileID = INVALID_ID;

	if (!m_template)
		return false;

	// OpenCNC (rules 4, test16-7b): a shot of FinishAttackOnceStarted begun goes off whatever the range: while finishing,
	// and the clip's later shots in the frame of its first (both of the Stingray's, FiringDuration 0)
	if (!ignoreRanges && m_template->isRA3FinishAttackOnceStarted() && ra3FinishIgnoresRange()
		&& (ra3Finishing() || m_lastFireFrame == TheGameLogic->getFrame()))
		ignoreRanges = TRUE;
	// OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 SHOT_NORANGE: R51-06, 7AD5F0 -> 79BDE0 -> 790D80, E2) a rules-4 game's shot asks
	// no range (min or max): the weapon set's, a temporary weapon's, a detonation's, so no "empty shot" (fireWeaponTemplate's range return
	// with the clip, the reload, IS_FIRING_WEAPON going on: E251's census diag/e251/out/e251fd1_result.md). FinishAttackOnceStarted's
	// case above is this rule now; with GGC_RA3_FINISHATTACK_OLD=1 its case keeps the range test (the HEAD's), as BlindFire's and
	// StrafeAreaUpdate's with theirs (RA3KeepRangeScope). GGC_RA3_SHOT_NORANGE_OLD=1: as before
	if (!ignoreRanges && ra3ShotNoRangeOn() && s_ra3KeepRange == 0 && !(m_template->isRA3FinishAttackOnceStarted() && ra3FinishAttackOld() &&
		(ra3Finishing() || m_lastFireFrame == TheGameLogic->getFrame())))
		ignoreRanges = TRUE;


	// If we are a networked weapon, tell everyone nearby they might want to get in on this shot
	if( m_template->getRequestAssistRange()  &&  victimObj )
		processRequestAssistance( sourceObj, victimObj );

	//For weapon templates that have the leech range weapon flag set, it essentially grants
	//the weapon unlimited range for the remainder of the attack. While it's triggered here
	//it's the AIAttackState machine that actually uses and resets this value.
	//This makes the ASSUMPTION that it is IMPOSSIBLE TO FIRE A WEAPON WITHOUT BEING IN AN AIATTACKSTATE
	//
	// @todo srj -- this isn't a universally true assertion! eg, FireWeaponDie lets you do this easily.
	//
	if( m_template->isLeechRangeWeapon() )
	{
		setLeechRangeActive( TRUE );
	}

	//Special case damage type overrides requiring special handling.
	switch( m_template->getDamageType() )
	{
		case DAMAGE_DEPLOY:
		{
			const AIUpdateInterface *ai = sourceObj->getAI();
			if( ai )
			{
				const AssaultTransportAIInterface *atInterface = ai->getAssaultTransportAIInterface();
				if( atInterface )
				{
					atInterface->beginAssault( victimObj );
				}
			}
			break;
		}

		case DAMAGE_DISARM:
		{
			if (sourceObj && victimObj)
			{
				Bool found = false;
				for (BehaviorModule** bmi = victimObj->getBehaviorModules(); *bmi; ++bmi)
				{
					LandMineInterface* lmi = (*bmi)->getLandMineInterface();
					if (lmi)
					{
						VeterancyLevel v = sourceObj->getVeterancyLevel();
						FXList::doFXPos(m_template->getFireFX(v), victimObj->getPosition(), victimObj->getTransformMatrix(), 0, victimObj->getPosition(), 0);
						lmi->disarm();
						found = true;
						break;
					}
				}

				// it's a mine, but doesn't have LandMineInterface...
				if( (!found && victimObj->isKindOf( KINDOF_MINE )) || victimObj->isKindOf( KINDOF_BOOBY_TRAP ) || victimObj->isKindOf( KINDOF_DEMOTRAP ) )
				{
					VeterancyLevel v = sourceObj->getVeterancyLevel();
					FXList::doFXPos(m_template->getFireFX(v), victimObj->getPosition(), victimObj->getTransformMatrix(), 0, victimObj->getPosition(), 0);
					TheGameLogic->destroyObject( victimObj );// douse this thing before somebody gets hurt!
					found = true;
				}

				if( found )
				{
					sourceObj->getControllingPlayer()->getAcademyStats()->recordMineCleared();
				}
			}

			--m_maxShotCount;
			--m_ammoInClip;	// so we can use the delay between shots on the mine clearing weapon
			if (m_ammoInClip <= 0 && m_template->getAutoReloadsClip())
			{
				reloadAmmo(sourceObj);
				return TRUE;	// reloaded
			}
			else
			{
				return FALSE;	// did not reload
			}
		}

		case DAMAGE_HACK:
		{
			//We're using a hacker unit to hack a target. Hacking has various effects and
			//instead of inflicting damage, we are waiting for a period of time until the hack takes effect.
			//return FALSE;
		}
	}

	WeaponBonus bonus;
	computeBonus(sourceObj, extraBonusFlags, bonus);

	DEBUG_ASSERTCRASH(getStatus() != OUT_OF_AMMO, ("Hmm, firing weapon that is OUT_OF_AMMO"));
	DEBUG_ASSERTCRASH(getStatus() == READY_TO_FIRE, ("Hmm, Weapon is firing more often than should be possible"));
	DEBUG_ASSERTCRASH(m_ammoInClip > 0, ("Hmm, firing an empty weapon"));

	if (getStatus() != READY_TO_FIRE)
		return false;

	UnsignedInt now = TheGameLogic->getFrame();
	Bool reloaded = false;
	if (m_ammoInClip > 0)
	{
		// TheSuperHackers @logic-client-separation helmutbuhler 11/04/2025
		// barrelCount shouln't depend on Drawable, which belongs to client.
		Int barrelCount = sourceObj->getDrawable()->getBarrelCount(m_wslot);
		if (m_curBarrel >= barrelCount)
		{
			m_curBarrel = 0;
			m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
		}

		// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2; 747810's callers, E1) before the shot: another target (75A070),
		// the PreFire's end (7AD3E0: PRE_SHOT), each shot (79BDE0 before 790D80: PRE_FIRE); the projectile launched now takes the
		// kept point (ra3FiringNow / ra3TakeAim). Not a projectile's detonation. GGC_RA3_REACQUIRE_OLD=1: nothing
		// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18; 79BDE0 draws the FiringDuration (6F8FE0) first, then 747810's
		// PRE_FIRE point and the shot 790D80, E1) the FiringDuration drawn before the shot's own draws: its own weapon set's weapon (one
		// with a state machine, 722E40's), Red Alert 3's times, not a projectile's detonation; after another target's / PRE_SHOT's point
		// (75A070 / 7AD3E0: before the Fire is entered). GGC_RA3_WEAPON_DRAW_ENTER_OLD=1: after the shot, as before
		// (E249 12-13, the third cycle's group 2 no. 20 L9: a correction, the R49 overview 9) "722E40's" above: 722E40 is
		// ClusterBombUpdate's weapon construct, not the weapon set's; the set's hard-point slots are 78B830's (the reading unchanged)
		const Bool ra3DrawEarly = !isProjectileDetonation && m_template->hasRA3Times() && ra3DrawEnterOn() &&
			sourceObj->getWeaponInWeaponSlot(m_wslot) == this;
		Int ra3FiringEarly = -1;
		const Weapon *ra3FiringBefore = s_ra3FiringWeapon;
		if (victimObj != nullptr && !isProjectileDetonation && ra3ReacquireOn())
		{
			// OpenCNC (rules 4, E222 12-12, 10'-b R50-28 (1): 747810's 9 callers, none of them 79F930 / 79F9F0 / 790D80, E2) a temporary
			// weapon chooses none, but an ability's (7CBA60's: each time at its victim). GGC_RA3_REACQUIRE_TEMP_OLD=1: as before
			if (victimObj->getID() != m_ra3AimVictim && !(m_ra3Temp && !m_ra3Ability && ra3ReacquireTempOn()))
				ra3Reacquire(sourceObj, victimObj);
			const Int ra3When = m_template->getRA3ReAcquire();
			if (ra3DrawEarly && ra3When == RA3_REACQUIRE_PRE_FIRE)	// (E203: 79BDE0's draw before its 747810)
				ra3FiringEarly = m_template->getRA3Frames(WeaponTemplate::RA3_TIME_FIRING, bonus.getField(WeaponBonus::RATE_OF_FIRE));
			// OpenCNC (rules 4, E222 12-12, 10'-b R47B-17: 79BDE0 / 7AD3E0 are a state machine's, E1) a temporary weapon's: none.
			// GGC_RA3_REACQUIRE_TEMP_OLD=1: as before
			if ((ra3When == RA3_REACQUIRE_PRE_FIRE || (ra3When == RA3_REACQUIRE_PRE_SHOT && m_ra3PreFired)) && !(m_ra3Temp && ra3ReacquireTempOn()))
				ra3Reacquire(sourceObj, victimObj);
		}
		if (ra3DrawEarly && ra3FiringEarly < 0)	// (E203: the others' here, before the shot)
			ra3FiringEarly = m_template->getRA3Frames(WeaponTemplate::RA3_TIME_FIRING, bonus.getField(WeaponBonus::RATE_OF_FIRE));
		s_ra3FiringWeapon = isProjectileDetonation ? ra3FiringBefore : this;
		// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; 742380 / 7423E0, R45C-4 / R45C-5, E1 + E2) the shot's damage
		// multiplier: PREEMPT_PRE_ATTACK (a premature discharge) -> the PreFire's progress, then OVERCHARGING -> the charge (and the
		// charge again from 0). GGC_RA3_CHARGE_SCALAR_OLD=1: none (the charge still reset unless GGC_RA3_CHARGE_WEAPON_OLD=1)
		Real ra3Scalar = 1.0f;
		if (!isProjectileDetonation && OpenCNCRules::ruleSetOf(sourceObj) == OpenCNCRules::RULESET_RA3)
		{
			Object *ra3Src = const_cast<Object *>(sourceObj);
			if (ra3ChargeScalarOn() && RA3WeaponStatuses::isOn(sourceObj, "PREEMPT_PRE_ATTACK"))
			{
				ra3Scalar = m_ra3PreProgress;
				RA3WeaponStatuses::set(ra3Src, "PREEMPT_PRE_ATTACK", FALSE);
			}
			if (RA3ChargeWeaponUpdate::hasCharge(sourceObj) && RA3WeaponStatuses::isOn(sourceObj, "OVERCHARGING_WEAPON"))
			{
				if (ra3ChargeScalarOn())
					ra3Scalar = RA3ChargeWeaponUpdate::chargeOf(sourceObj);
				RA3ChargeWeaponUpdate::chargeReset(ra3Src);
			}
		}
		const Real ra3ScalarBefore = s_ra3FireScalar;
		s_ra3FireScalar = ra3Scalar;
		// OpenCNC (rules 4, Phase 1B-2: WeaponTemplate::RevealShroudOnFire, 0x75A5D0 -> 0x6FBA90 -> 0x839170 -> 0x992EC0, E1/E2)
		if (!isProjectileDetonation && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RA3_REVEAL_SHROUD_FIRE_OLD") && GGC_LOGIC_ENV("GGC_RA3_REVEAL_SHROUD_FIRE_OLD")[0] == '1') &&
			m_template->isRA3RevealShroudOnFire() && sourceObj && victimObj && sourceObj->getRelationship(victimObj) == ENEMIES)
		{
			if (Player *vp = victimObj->getControllingPlayer())
			{
				const PlayerMaskType mask = ThePlayerList ? ThePlayerList->getPlayersWithRelationship(vp->getPlayerIndex(), ALLOW_SAME_PLAYER | ALLOW_ALLIES) : vp->getPlayerMask();
				const Real r = std::max(1.0f, sourceObj->getGeometryInfo().getBoundingCircleRadius() * 0.5f);
				const Coord3D *sp = sourceObj->getPosition();
				if (sp && ThePartitionManager)
				{
					ThePartitionManager->doShroudReveal(sp->x, sp->y, r, mask);
					ThePartitionManager->queueUndoShroudReveal(sp->x, sp->y, r, mask);
				}
			}
		}
		// OpenCNC (Red Alert 3, 2026-10-31, test5): a weapon whose projectile is its shooter (ProjectileSelf) fired in a
		// plain attack: the shooter flies there itself, as with an ability's (RA3SelfProjectileUpdate: the Burst Drone told
		// to attack, or force attack, a vehicle flies onto it and sticks, the original's f6442). GGC_RA3_SELF_ATTACK_OLD=1:
		// fired as a weapon without a projectile, as before
		const Bool selfAttackOld = GGC_LOGIC_ENV("GGC_RA3_SELF_ATTACK_OLD") && GGC_LOGIC_ENV("GGC_RA3_SELF_ATTACK_OLD")[0] == '1';
		RA3BezierProjectileUpdate *selfProjectile = TheGlobalData->m_ra3Only && m_template->isRA3ProjectileSelf() && !selfAttackOld &&
			!RA3BezierProjectileUpdate::isDetonating() ? RA3BezierProjectileUpdate::of(sourceObj) : nullptr;
		if (selfProjectile && (victimObj || victimPos))
		{
			const Coord3D at = victimObj ? *victimObj->getPosition() : *victimPos;
			const Bool ra3Flies = selfProjectile->launch(m_template, victimObj, at, FALSE);	// (E248: whether it flies)
			// OpenCNC (rules 4, E248 12-13, BITE_SPLIT: t50a e-2 E3, the dog's 1.0 BITTEN and its victim's reaction in the fire frame; its
			// nuggets, Weapon.xml E2) a weapon with a warhead and other nuggets: those others now, at its target; the warheads where it lands
			// (RA3BezierProjectileUpdate::ra3FireHalf). GGC_RA3_BITE_SPLIT_OLD=1: all of them where it lands, as before
			if (ra3Flies && RA3BezierProjectileUpdate::ra3BiteSplitOn() && m_template->ra3HasSplitEffects())
				selfProjectile->ra3FireHalf(m_template, sourceObj, victimObj, at, bonus);
		}
		else if( !m_scatterTargetsUnused.empty() )
		{
			// If I have a set scatter pattern, I need to offset the target by a random pick from that pattern
			if( victimObj )
			{
				victimPos = victimObj->getPosition();
				victimObj = nullptr;
			}
			Coord3D targetPos = *victimPos; // need to copy, as this pointer is actually inside somebody potentially
			Int randomPick = GameLogicRandomValue( 0, m_scatterTargetsUnused.size() - 1 );
			Int targetIndex = m_scatterTargetsUnused[randomPick];

			Real scatterTargetScalar = getScatterTargetScalar();// essentially a radius, but operates only on this scatterTarget table
			Coord2D scatterOffset = m_template->getScatterTargetsVector().at( targetIndex );

			scatterOffset.x *= scatterTargetScalar;
			scatterOffset.y *= scatterTargetScalar;

			targetPos.x += scatterOffset.x;
			targetPos.y += scatterOffset.y;

			targetPos.z = TheTerrainLogic->getGroundHeight(targetPos.x, targetPos.y);

			// To erase from a vector, put the last on the one you used and pop the back.
			m_scatterTargetsUnused[randomPick] = m_scatterTargetsUnused.back();
			m_scatterTargetsUnused.pop_back();
			m_template->fireWeaponTemplate(sourceObj, m_wslot, m_curBarrel, victimObj, &targetPos, bonus, isProjectileDetonation, ignoreRanges, this, projectileID, inflictDamage );
		}
		else
		{
			m_template->fireWeaponTemplate(sourceObj, m_wslot, m_curBarrel, victimObj, victimPos, bonus, isProjectileDetonation, ignoreRanges, this, projectileID, inflictDamage );
		}

		m_lastFireFrame = now;
		m_ra3ShotFrom = *sourceObj->getPosition();	// (E192 12-07, FIRE_ROUND test aid: ra3LastShotFrom; reads only)
		s_ra3FiringWeapon = ra3FiringBefore;	// (E145 12-04, WPN-2)
		s_ra3FireScalar = ra3ScalarBefore;	// (E145 12-04, BHR-2)
		// (IDA round 14, 14.2.4) the shots at this target since the unit began aiming (a PER_TARGET weapon's history)
		{
			const ObjectID shotAt = victimObj ? victimObj->getID() : INVALID_ID;
			m_ra3ShotsAtAimed = shotAt != INVALID_ID && shotAt == m_ra3AimedAt ? m_ra3ShotsAtAimed + 1 : 1;
		}
		m_ra3AimedAt = victimObj ? victimObj->getID() : INVALID_ID;
		// OpenCNC (rules 4, E221 12-12, 10'-a COIL-PT-1) a shot at an object: no point aimed at (a point's shot keeps preFireWeaponAt's)
		if( m_ra3AimedAt != INVALID_ID )
			m_ra3AimedPointOn = FALSE;
		m_ra3PreFired = FALSE;
		// (S3-2, IDA round 11 11.5) Red Alert 3's times: the shot holds the weapon in Fire for its FiringDuration, then
		// CoolDown before the next of the clip or Reload after the last: each its own random time, divided by the rate of
		// fire (truncated)
		// (E203, WEAPON_DRAW_ENTER) drawn above (ra3FiringEarly), else here as before
		// OpenCNC (rules 4, E222 12-12, 10'-b TW1: 79BDE0's draw is the Fire state's, E1 + E2) a temporary weapon's or a detonation's shot:
		// none (ra3TempNoDraws). GGC_RA3_TEMP_WEAPON_DRAWS_OLD=1: as before
		const Bool ra3NoDraws = ra3TempNoDraws(sourceObj, isProjectileDetonation);
		const Int ra3Firing = ra3FiringEarly >= 0 ? ra3FiringEarly : (m_template->hasRA3Times() && !ra3NoDraws)
			? m_template->getRA3Frames(WeaponTemplate::RA3_TIME_FIRING, bonus.getField(WeaponBonus::RATE_OF_FIRE)) : 0;
		m_ra3FireUntil = now + (UnsignedInt)ra3Firing;
		// OpenCNC (rules 4, E154 12-05, the package 10D: OCP2-14; 7AD5F0 puts 14 on entering WeaponFireState, 742510 takes it off once now >=
		// its start + FiringDuration, E1: R40A-4 / R41B-2 / R42A-11) the shooter's IS_FIRING_WEAPON for this shot's Fire: its own weapon set's
		// weapon (not a projectile's detonation, a temporary weapon), a FiringDuration (0: on and off in one update, not seen), an AI that
		// takes it off (RA3AIUpdateInterface::ra3NoteFiring). GGC_RA3_FIRING_STATUS_OLD=1: not (only Generals' AIAttackFireWeaponState puts it
		// on: Red Alert 3's units never, as before)
		if (ra3Firing > 0 && RA3AIUpdateInterface::ra3FiringStatusOn() && sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3NoteFiring(now + (UnsignedInt)ra3Firing);
		// (IDA round 14, 14.2.1: 79BDE0) a FinishAttackOnceStarted weapon's Fire: its unit takes no targets by itself for
		// the FiringDuration (the original's timed ObjectStatus NO_AUTO_ACQUIRE)
		if (m_template->isRA3FinishAttackOnceStarted() && WeaponTemplate::ra3Round14On() && ra3Firing > 0)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3NoAutoAcquireFor((UnsignedInt)ra3Firing);
		// OpenCNC (rules 4, result-A package 2 B; R40A-4 / R41B-2: 7AD5F0 WeaponFireState's entry, busy34.c, and 742510 its
		// update, reacq34.c, E1; masks41 7AD659 / 74257F, E2) a FORCE_EMPTY_ENTIRE_CLIP weapon's Fire (Flags bit 9: the Century
		// bomber's bombs, the Shogun's guns) puts 77 IGNORE_AI_COMMAND on its unit, off once the FiringDuration is over: each
		// shot's, not the clip's. Ours: its busy time (ra3StartBusy: commands kept meanwhile, the kept one run at its end).
		// Only its unit's own weapon (not a projectile's detonation, a temporary weapon)
		if (m_template->isRA3ForceEmptyEntireClip() && ra3Firing > 0 && ra3EmptyClipHoldOn() &&
			sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3StartBusy(now + (UnsignedInt)ra3Firing);
		// OpenCNC (rules 4, E103 11-30, AP2-4; R42A-11: 742510, E1) that busy time noted as this shot's: it ends on its deadline's
		// frame (RA3AIUpdateInterface::ra3NoteClipBusy). GGC_RA3_CLIP77_END_OLD=1: not noted
		if (m_template->isRA3ForceEmptyEntireClip() && ra3Firing > 0 && ra3EmptyClipHoldOn() &&
		    sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3NoteClipBusy(now + (UnsignedInt)ra3Firing, (Int)m_wslot);
		// (OpenCNC, Red Alert 3) the first shot of a clip (its FireSoundPerClip); without a clip, every one
		m_ra3FirstShotOfClip = m_template->getClipSize() <= 0 || (Int)m_ammoInClip >= m_template->getClipSize();
		--m_ammoInClip;
		// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2) after the shot (79BDE0 after 790D80: PER_SHOT; POST_FIRE: ours
		// here, STAND-IN for 75A4C0's Fire state exit without a request) or the clip's last (75A540: PER_CLIP)
		if (victimObj != nullptr && !isProjectileDetonation && ra3ReacquireOn())
		{
			const Int ra3When = m_template->getRA3ReAcquire();
			// OpenCNC (rules 4, E222 12-12, 10'-b R47B-17: 75A4C0 POST_FIRE / 75A540 PER_CLIP are the Fire's end's, E1) when its next state is
			// entered at its Fire's end (WEAPON_DRAW_ENTER's deferred entry below): then (ra3EnterAfterFire -> ra3ReacquireAtFireEnd), not now;
			// a temporary weapon (no states): none (GGC_RA3_REACQUIRE_TEMP_OLD=1: by its type). GGC_RA3_REACQUIRE_ORDER_OLD=1: now, as before
			const Bool ra3AtEnd = ra3ReacquireOrderOn() && ra3DrawEarly && ra3Firing > 0 && sourceObj->getAI() != nullptr &&
				(m_ammoInClip > 0 || m_template->getAutoReloadsClip());
			const Bool ra3NoStates = m_ra3Temp && ra3ReacquireTempOn();
			if (!ra3NoStates && (ra3When == RA3_REACQUIRE_PER_SHOT ||
				(!ra3AtEnd && (ra3When == RA3_REACQUIRE_POST_FIRE || (ra3When == RA3_REACQUIRE_PER_CLIP && m_ammoInClip <= 0)))))
				ra3Reacquire(sourceObj, victimObj);
		}
		--m_maxShotCount;
		--m_numShotsForCurBarrel;
		if (m_numShotsForCurBarrel <= 0)
		{
			++m_curBarrel;
			m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
		}

		// OpenCNC (rules 4, E222 12-12, 10'-b TW1: 79F9F0 / 79F930 / FireWeaponCollide make a weapon with Weapon_ctor only, +0x64 = 0: no
		// state entered after its shot, E1) a temporary weapon's or a detonation's shot: no CoolDown or Reload drawn or entered (its maker
		// deletes it now); ready again at once while rounds are left. GGC_RA3_TEMP_WEAPON_DRAWS_OLD=1: as before
		if (ra3NoDraws)
		{
			m_status = m_ammoInClip > 0 ? READY_TO_FIRE : OUT_OF_AMMO;
			m_whenLastReloadStarted = now;
			m_whenWeCanFireAgain = now;
			return reloaded;
		}
		// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18 / R47T3-11; 742510 -> 7136A0 / 75A540 -> 7BDF60, E1 + E2, E3) a Fire of
		// more than 0 frames of an AI's own weapon set weapon (ra3DrawEarly): its CoolDown or Reload, and their draws, entered when the
		// Fire ends (ra3EnterAfterFire, from its fire round's first step); till then CoolDown or Reload by status (a clip's last: its
		// rounds 0 till then), not ready before the Fire's last frame's next. Without an AI, of 0 frames, or out of ammo for good: as
		// before. GGC_RA3_WEAPON_DRAW_ENTER_OLD=1: as before
		if (ra3DrawEarly && ra3Firing > 0 && sourceObj->getAI() != nullptr && (m_ammoInClip > 0 || m_template->getAutoReloadsClip()))
		{
			m_ra3EnterDue = now + (UnsignedInt)ra3Firing;
			m_status = m_ammoInClip > 0 ? BETWEEN_FIRING_SHOTS : RELOADING_CLIP;
			m_whenLastReloadStarted = now;
			m_whenWeCanFireAgain = m_ra3EnterDue + 1;
			if (m_ammoInClip <= 0)
				reloaded = true;
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3WakeNow();	// (its update each frame till then: AIUpdateInterface::update keeps it so)
			if (sourceObj->isReloadTimeShared())
				for (Int wt = 0; wt < WEAPONSLOT_COUNT; wt++)
					if (Weapon *weapon = sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt))
					{
						weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
						weapon->setStatus(m_status);
					}
			if (ra3DrawEnterLog())
				fprintf(stderr, "[drawenter] f%u %u %s %s: shot, its Fire %d frames (drawn before it), its next state at %u (rounds %d)\n",
					now, (unsigned)sourceObj->getID(), sourceObj->getTemplate()->getName().str(), getName().str(), ra3Firing, m_ra3EnterDue,
					(int)m_ammoInClip);
		}
		else
		if (m_ammoInClip <= 0)
		{
			if (m_template->getAutoReloadsClip())
			{
				m_ra3FiringBeforeReload = ra3Firing;	// (S3-2) Fire, then Reload (shared reload times too)
				reloadAmmo(sourceObj);
				m_ra3FiringBeforeReload = 0;
				reloaded = true;
			}
			else
			{
				m_status = OUT_OF_AMMO;
				m_whenWeCanFireAgain = 0x7fffffff;
				//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::privateFireWeapon 1", m_whenWeCanFireAgain));
			}
		}
		else
		{
			m_status = BETWEEN_FIRING_SHOTS;
			//CRCDEBUG_LOG(("Weapon::privateFireWeapon() just set m_status to BETWEEN_FIRING_SHOTS"));
			Int delay = m_template->hasRA3Times()
				? ra3Firing + m_template->getRA3Frames(WeaponTemplate::RA3_TIME_COOLDOWN, bonus.getField(WeaponBonus::RATE_OF_FIRE))
				: m_template->getDelayBetweenShots(bonus);
			m_whenLastReloadStarted = now;
			m_whenWeCanFireAgain = now + delay;
			//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d (delay is %d) in Weapon::privateFireWeapon", m_whenWeCanFireAgain, delay));

			// if we are sharing reload times
			// go through other weapons in weapon set
			// set their m_whenWeCanFireAgain to this guy's delay
			// set their m_status to this guy's status

			if ( sourceObj->isReloadTimeShared() )
			{
				for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
				{
					Weapon *weapon = sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt);
					if (weapon)
					{
						weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
						//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::privateFireWeapon 3", m_whenWeCanFireAgain));
						weapon->setStatus(BETWEEN_FIRING_SHOTS);
					}
				}
			}

		}
	}

	return reloaded;
}


//-------------------------------------------------------------------------------------------------
Bool Weapon::hasRA3AimedAt( const Object *victim ) const
{
	return victim && m_ra3AimedAt == victim->getID();
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::ra3PreFireRequestMatured( const Object *source, const Object *victim )
{
	if ( GGC_LOGIC_ENV("GGC_RA3_PREFIRE_LATENCY_OLD") && GGC_LOGIC_ENV("GGC_RA3_PREFIRE_LATENCY_OLD")[0] == '1' )
		return TRUE;
	if ( !TheGlobalData->m_ra3Only || !m_template->hasRA3Times() || getStatus() != READY_TO_FIRE || !ra3WantsPreFire( victim, source ) )
		return TRUE;
	if ( source == nullptr || OpenCNCRules::ruleSetOf( source ) != OpenCNCRules::RULESET_RA3 )
		return TRUE;
	if ( !OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS ) && !OpenCNCRules::has( OpenCNCRules::FEATURE_RA3_STATE_MACHINE ) )
		return TRUE;
	ra3NoteRequest();
	return m_ra3RequestBefore != 0 && m_ra3RequestBefore + 1 == TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void Weapon::ra3NoteRequest() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( m_ra3RequestFrame == now )
		return;
	m_ra3RequestBefore = m_ra3RequestFrame;
	m_ra3RequestFrame = now;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E202 12-07, 8b-3, the 12-07 scoping note's 8b: WEAPON_TARGETSYNC, PREFIRE_STATUS, PREATTACK_ROF) see Weapon.h */
//-------------------------------------------------------------------------------------------------
Bool Weapon::ra3TargetSyncOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_WEAPON_TARGETSYNC_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool Weapon::ra3PrefireStatusOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PREFIRE_STATUS_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && RA3AIUpdateInterface::ra3FiringStatusOn();
}

Bool Weapon::ra3PreAttackRofOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PREATTACK_ROF_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E202) GGC_RA3_TARGETSYNC_LOG=1: [tsync] lines (prints only)
static Bool ra3TargetSyncLog()
{
	static const Bool on = getenv("GGC_RA3_TARGETSYNC_LOG") != nullptr && getenv("GGC_RA3_TARGETSYNC_LOG")[0] == '1';
	return on;
}

void Weapon::ra3MarkTargetLost(const Object *owner)
{
	if (owner == nullptr || !ra3TargetSyncOn())
		return;
	if (!m_ra3TargetLost)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
		m_ra3SyncKind = ai ? ai->ra3SyncTarget(m_ra3SyncID, m_ra3SyncPos) : 0;
		m_ra3TargetLost = TRUE;
		if (ra3TargetSyncLog())
			fprintf(stderr, "[tsync] f%u %u %s: %s lost (+0x5C -1), the cache %s %u\n", TheGameLogic->getFrame(), (unsigned)owner->getID(),
				owner->getTemplate()->getName().str(), getName().str(), m_ra3SyncKind == 1 ? "object" : m_ra3SyncKind == 2 ? "point" : "none",
				(unsigned)(m_ra3SyncKind == 1 ? m_ra3SyncID : INVALID_ID));
	}
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(owner)))
		ai->ra3WakeNow();
}

Bool Weapon::ra3TargetSyncStep(Object *owner)
{
	if (owner == nullptr || !ra3TargetSyncOn())
		return FALSE;
	Bool any = FALSE;
	for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
		if (const Weapon *c = owner->getWeaponInWeaponSlot((WeaponSlotType)k))
			if (c->m_ra3TargetLost)
				any = TRUE;
	if (!any)
		return FALSE;
	// (R48-A2, E2; R48T-13, E3) the weapon set's update (mask 0x8, or Uprising ActiveWhenDisabledBy)
	if (!RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled(owner))
		return TRUE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
	ObjectID id = INVALID_ID;
	Coord3D pos = { 0.0f, 0.0f, 0.0f };
	const Int kind = ai ? ai->ra3SyncTarget(id, pos) : 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool still = FALSE;
	for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
	{
		Weapon *w = owner->getWeaponInWeaponSlot((WeaponSlotType)k);
		if (w == nullptr || !w->m_ra3TargetLost)
			continue;
		// 75A070: a target or none against the cache's, another object, or another point (4FDC00) -> synced: +0x5C from the target
		const Bool changed = kind != w->m_ra3SyncKind || (kind == 1 && id != w->m_ra3SyncID) ||
			(kind == 2 && (pos.x != w->m_ra3SyncPos.x || pos.y != w->m_ra3SyncPos.y || pos.z != w->m_ra3SyncPos.z));
		if (changed)
		{
			w->m_ra3TargetLost = FALSE;
			if (ra3TargetSyncLog())
				fprintf(stderr, "[tsync] f%u %u %s: %s found again (the target %s %u)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), kind == 1 ? "object" : kind == 2 ? "point" : "none",
					(unsigned)(kind == 1 ? id : INVALID_ID));
			continue;
		}
		still = TRUE;
		// 6F9100 (6F9110): its PreFire under way reads -1 -> -2, back to Ready
		if (w->getStatus() == PRE_ATTACK)
		{
			w->ra3CancelPreFire(owner);
			if (ra3TargetSyncLog())
				fprintf(stderr, "[tsync] f%u %u %s: %s PreFire ended (still lost)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str());
		}
	}
	return still;
}

void Weapon::ra3SyncAt(const Object *owner, const Object *victim, const Coord3D *pos)
{
	if (!m_ra3TargetLost || owner == nullptr)
		return;
	const Int kind = victim ? 1 : pos ? 2 : 0;
	const Bool changed = kind != m_ra3SyncKind || (kind == 1 && victim->getID() != m_ra3SyncID) ||
		(kind == 2 && (pos->x != m_ra3SyncPos.x || pos->y != m_ra3SyncPos.y || pos->z != m_ra3SyncPos.z));
	if (!changed)
		return;
	m_ra3TargetLost = FALSE;
	if (ra3TargetSyncLog())
		fprintf(stderr, "[tsync] f%u %u %s: %s found again at its request (the target %s %u)\n", TheGameLogic->getFrame(),
			(unsigned)owner->getID(), owner->getTemplate()->getName().str(), getName().str(), kind == 1 ? "object" : kind == 2 ? "point" : "none",
			(unsigned)(kind == 1 ? victim->getID() : INVALID_ID));
}

void Weapon::ra3CancelPreFire(const Object *owner)
{
	setPreAttackFinishedFrame(0);
	clearRA3Aim();
	ra3PreFireCut(owner);
}

void Weapon::ra3PreFireCut(const Object *owner)
{
	if (owner == nullptr || !m_template->hasRA3Times() || !ra3PrefireStatusOn() || owner->getWeaponInWeaponSlot(m_wslot) != this)
		return;
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(owner)))
		ai->ra3EndPreFireFiring();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E221 12-12, the third cycle's 10'-a: COIL-PT-1, LOS-10-1 (b), PREFIRE_ABORT) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/// (E221, COIL-PT-1) the point a PreFire is asked about now (ra3WantsPreFireAt, ra3PreFireRequestMaturedAt, preFireWeaponAt), read by
/// ra3WantsPreFire and preFireWeapon when they have no victim; nullptr outside those calls (the HEAD's ways as they were)
static const Coord3D *s_ra3PreFirePoint = nullptr;
struct Ra3PreFirePointScope
{
	const Coord3D *before;
	explicit Ra3PreFirePointScope( const Coord3D *pos ) : before( s_ra3PreFirePoint ) { s_ra3PreFirePoint = pos; }
	~Ra3PreFirePointScope() { s_ra3PreFirePoint = before; }
};

Bool Weapon::ra3PointPreFireOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_POINT_PREFIRE_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool Weapon::rauPointPreFireOn() const
{
	if (m_template == nullptr || !m_template->isRA3FromUprising())
		return FALSE;
	const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
	return !(rauCompatOld != nullptr && rauCompatOld[0] == '1') && !(rauWpnOld != nullptr && rauWpnOld[0] == '1');
}

Bool Weapon::ra3PreAttackWeaponOn() const
{
	if (rauPointPreFireOn())
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PREATTACK_WEAPON_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool WeaponTemplate::ra3FireStatusOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FIRE_STATUS_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool WeaponTemplate::ra3TargetBoneOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TARGET_BONE_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool WeaponTemplate::ra3TargetObstacleOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TARGET_OBSTACLE_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool WeaponTemplate::ra3FiringStatusAllows( const Object *source ) const
{
	if (source == nullptr || !ra3FireStatusOn())
		return TRUE;
	for (size_t f = 0; f < m_ra3ForbiddenFiringStatuses.size(); ++f)
		if (RA3WeaponStatuses::isOnForWeaponSlot(source, m_ra3ForbiddenFiringStatuses[f].str()))
			return FALSE;
	for (size_t r = 0; r < m_ra3RequiredFiringStatuses.size(); ++r)
		if (!RA3WeaponStatuses::isOnForWeaponSlot(source, m_ra3RequiredFiringStatuses[r].str()))
			return FALSE;
	return TRUE;
}

/// (E221) GGC_RA3_PREFIRE_LOG=1: [prefire] lines (prints only)
static Bool ra3PreFireLog()
{
	static const Bool on = getenv("GGC_RA3_PREFIRE_LOG") != nullptr && getenv("GGC_RA3_PREFIRE_LOG")[0] == '1';
	return on;
}

Bool Weapon::ra3AimedAtPoint( const Coord3D *pos ) const
{
	return m_ra3AimedPointOn && pos != nullptr && pos->x == m_ra3AimedPoint.x && pos->y == m_ra3AimedPoint.y && pos->z == m_ra3AimedPoint.z;
}

void Weapon::ra3AimAtPoint( const Coord3D &pos )
{
	if( !ra3AimedAtPoint( &pos ) )
		m_ra3ShotsAtAimed = 0;	// (as an object's: another target, none at it yet)
	m_ra3AimedAt = INVALID_ID;
	m_ra3AimedPointOn = TRUE;
	m_ra3AimedPoint = pos;
}

Bool Weapon::ra3WantsPreFireAt( const Coord3D *pos, const Object *source ) const
{
	if( pos == nullptr || !m_template->hasRA3Times() )
		return FALSE;
	Ra3PreFirePointScope scope( pos );
	return ra3WantsPreFire( nullptr, source );
}

Bool Weapon::ra3PreFireRequestMaturedAt( const Object *source, const Coord3D *pos )
{
	Ra3PreFirePointScope scope( pos );
	return ra3PreFireRequestMatured( source, nullptr );
}

void Weapon::preFireWeaponAt( const Object *source, const Coord3D *pos )
{
	{
		Ra3PreFirePointScope scope( pos );
		preFireWeapon( source, nullptr );
	}
	if( ra3PreFireLog() && source != nullptr && pos != nullptr )
		fprintf(stderr, "[prefire] f%u %u %s %s: at the point %.2f %.2f %.2f: %s (%d frames)\n", TheGameLogic->getFrame(),
			(unsigned)source->getID(), source->getTemplate()->getName().str(), getName().str(), pos->x, pos->y, pos->z,
			TheGameLogic->getFrame() < m_whenPreAttackFinished ? "its PreFire" : "no PreFire", m_ra3PreAttackTotal);	// (not getStatus(): no write)
}

Bool Weapon::ra3LosPreFireCancelOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOS_PREFIRE_CANCEL_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E221) GGC_RA3_UNIT_LOS_SHOT_LOG=1 (E200's): the [losshot] line of the mark too (prints only)
static Bool ra3LosShotLog()
{
	static const Bool on = getenv("GGC_RA3_UNIT_LOS_SHOT_LOG") != nullptr;
	return on;
}

void Weapon::ra3NoteLosRefused( const Object *owner ) const
{
	// (its PreFire under way: getStatus()'s PRE_ATTACK test, without getStatus()'s write of m_status, which Weapon::crc reads)
	if( owner == nullptr || !m_template->hasRA3Times() || !ra3LosPreFireCancelOn() || TheGameLogic->getFrame() >= m_whenPreAttackFinished )
		return;
	m_ra3LosRefusedAt = TheGameLogic->getFrame();
	if( ra3LosShotLog() )
		fprintf(stderr, "[losshot] f%u %u %s %s: in its PreFire (to f%u): marked, it ends the next frame\n", m_ra3LosRefusedAt,
			(unsigned)owner->getID(), owner->getTemplate()->getName().str(), getName().str(), m_whenPreAttackFinished);
	if( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( const_cast<Object *>( owner ) ) )
		ai->ra3WakeNow();
}

/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14 / -15) Weapon.h
Bool Weapon::ra3PreFireCmdClearOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PREFIRE_CMD_CLEAR_OLD");
	return ra3PreFireAbortOn() && !(v != nullptr && v[0] == '1');
}

Bool Weapon::ra3PreFireAbortOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PREFIRE_ABORT_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool Weapon::ra3RequestedAt( UnsignedInt f ) const
{
	return f != 0 && ( m_ra3RequestFrame == f || ( m_ra3RequestFrame > f && m_ra3RequestBefore == f ) );
}

Bool Weapon::ra3PreFireUnderWay() const
{
	return m_template->hasRA3Times() && m_ra3PreFired && m_ra3PreAttackTotal > 0 && m_whenPreAttackFinished != 0;
}

Bool Weapon::ra3PreFireDueNow( const Object *owner ) const
{
	if( owner == nullptr || !ra3PreFireAbortOn() || !ra3PreFireUnderWay() || m_ra3TargetLost )
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if( now < m_whenPreAttackFinished )
		return FALSE;
	// the latch the step read this frame; before it this frame (a neutral FIRE in the AI update): the frame the step last ran, or its begin
	const UnsignedInt begun = m_whenPreAttackFinished - (UnsignedInt)m_ra3PreAttackTotal;
	const UnsignedInt latch = m_ra3PreFireStepAt == now ? m_ra3PreFireLatch : m_ra3PreFireStepAt > begun ? m_ra3PreFireStepAt : begun;
	return ra3RequestedAt( latch );
}

Int Weapon::ra3AimedTargetFor( Object *owner, Object *&victim, Coord3D &pos ) const
{
	victim = nullptr;
	if( owner == nullptr )
		return 0;
	Object *aimed = m_ra3AimedAt != INVALID_ID ? TheGameLogic->findObjectByID( m_ra3AimedAt ) : nullptr;
	if( m_ra3AimedAt != INVALID_ID && ( aimed == nullptr || aimed->isEffectivelyDead() ) )
		return 0;	// (+92 == -1: its target gone)
	if( !m_ra3PreFireBySet )
	{
		victim = aimed;
		return 3;	// (the turret's FIRE / a neutral attack's: its own state leaves it, and ends it, when its target goes)
	}
	// STAND-IN (the coordinator 12-12 (1), e221fk2: the AI's target record, ra3SyncTarget, is a point for the attack-move root and another
	// z for the ground: it ended every PreFire): the object it aimed at still there, or the point; another target at the request ends it
	// there (ra3PreFireRetarget: 75A070). An order clearing the target (R50TA-2 12096) is not followed: E221-IDA-4
	if( aimed != nullptr )
	{
		victim = aimed;
		return 1;
	}
	if( m_ra3AimedPointOn )
	{
		pos = m_ra3AimedPoint;
		return 2;
	}
	return 0;
}

void Weapon::ra3PreFireRetarget( const Object *owner, const Object *victim, const Coord3D *pos )
{
	if( owner == nullptr || !m_ra3PreFireBySet || !ra3PreFireAbortOn() || !ra3PreFireUnderWay() )
		return;
	const Bool same = victim != nullptr ? m_ra3AimedAt == victim->getID() : ( pos != nullptr && ra3AimedAtPoint( pos ) );
	if( same )
		return;
	ra3CancelPreFire( owner );
	m_ra3RequestFrame = 0;	// (75A070 clears the latch: a PreFire at the new target not before the next frame)
	m_ra3RequestBefore = 0;
	if( ra3PreFireLog() )
		fprintf(stderr, "[prefire] f%u %u %s %s: PreFire ended (its target changed at the request)\n", TheGameLogic->getFrame(),
			(unsigned)owner->getID(), owner->getTemplate()->getName().str(), getName().str());
}

/// (E221, PREFIRE_ABORT; R50TA-2 f-4) the weapon set's own PreFire due: its shot as weaponSetFireNow's (the firing condition, the shot),
/// asked no gate of this frame (7AD200's machine step before 759DF0), the range neither (7AD5F0 -> 79BDE0 asks none: r27 D S-5b (b), E1;
/// E232's ra3NoRange)
static void ra3PreFireShot( Object *owner, Object *victim, const Coord3D *pos )
{
	if( !Weapon::ra3FireMcAfter( owner ) )	// (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: after the shot, below)
		owner->setFiringConditionForCurrentWeapon();
	if( victim != nullptr )
		owner->fireCurrentWeapon( victim, TRUE );
	else if( pos != nullptr )
		owner->fireCurrentWeapon( pos, TRUE );
	if( Weapon::ra3FireMcAfter( owner ) )
		owner->setFiringConditionForCurrentWeapon();
}

void Weapon::ra3PreFireStep( Object *owner )
{
	if( owner == nullptr || owner->isEffectivelyDead() )
		return;
	const Bool abortOn = ra3PreFireAbortOn(), losOn = ra3LosPreFireCancelOn();
	if( !abortOn && !losOn )
		return;
	// (R48-A2, E2; R48T-13, E3) the weapon set's update (mask 0x8, or Uprising ActiveWhenDisabledBy): kept till then
	if( !RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled( owner ) )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for( Int k = 0; k < WEAPONSLOT_COUNT; ++k )
	{
		Weapon *w = owner->getWeaponInWeaponSlot( (WeaponSlotType)k );
		if( w == nullptr || !w->m_template->hasRA3Times() )
			continue;
		const UnsignedInt marked = w->m_ra3LosRefusedAt;
		if( marked != 0 && marked < now )
			w->m_ra3LosRefusedAt = 0;
		if( !w->ra3PreFireUnderWay() )
			continue;
		const UnsignedInt finish = w->m_whenPreAttackFinished;
		if( abortOn )
		{
			const UnsignedInt begun = finish - (UnsignedInt)w->m_ra3PreAttackTotal;
			if( begun >= now )
				continue;	// (begun this frame: its request is this frame's)
			// 6F9100: the latch +96 is the request of the frame the weapon set last ran (7AD200 pushes the machines before 759DF0 sets it)
			const UnsignedInt latch = w->m_ra3PreFireStepAt > begun ? w->m_ra3PreFireStepAt : begun;
			w->m_ra3PreFireStepAt = now;
			w->m_ra3PreFireLatch = latch;
			Object *victim = nullptr;
			Coord3D pos = { 0.0f, 0.0f, 0.0f };
			const Int kind = w->ra3AimedTargetFor( owner, victim, pos );
			const char *why = !w->ra3RequestedAt( latch ) ? "no request" : kind == 0 ? "its target gone" :
				w->m_ra3TargetLost ? "its target lost" : nullptr;
			// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14 / -15, t52a, E3; 837E90 / 75A070, E1) the
			// weapon set's own PreFire at an object (kind 1; a point's, the turret's / a neutral FIRE's not: e221fk2): a command since it
			// began cleared the AI's target, and neither an attack command at this object nor the chooser's scan (its timer due) gave it
			// back: it ends now, no round spent (35860 -> 35862); given back: on (35926 -> 35928), with no request of its own asked
			// while the scan's target stands. GGC_RA3_PREFIRE_CMD_CLEAR_OLD=1: the E221-PA-TARGET STAND-IN (the order not followed)
			if( kind == 1 && w->m_ra3PreFireBySet && ra3PreFireCmdClearOn() && ( why == nullptr || !w->ra3RequestedAt( latch ) ) )
				if( RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(owner) )
				{
					UnsignedInt ra3Note[4] = { 0, 0, 0, 0 };
					const Int ra3Cleared = ra3Ai->ra3OrderClearedFor( victim->getID(), begun, ra3Note );
					if( ra3Cleared == 1 )
						why = "its target cleared by a command, not found again";
					if( ra3Cleared != 0 && ra3PreFireLog() )
						fprintf(stderr, "[prefire] f%u %u %s %s: a command at f%u cleared its target %u: %s (way %u, the scan due f%u, stood %u)\n", now,
							(unsigned)owner->getID(), owner->getTemplate()->getName().str(), w->getName().str(), ra3Note[1], (unsigned)victim->getID(),
							ra3Cleared == 2 ? "the same one again, its PreFire goes on" : "not found again", ra3Note[0], ra3Note[2], ra3Note[3]);
					// (837E90 wrote the record's target again: 7AD200 asks for it each frame) the scan gave it back: no request of the
					// command's own state is needed for the rest of this PreFire (ra3OrderKeeps; till the next command)
					if( ra3Cleared != 1 && !w->ra3RequestedAt( latch ) && ra3Ai->ra3OrderKeeps( victim->getID(), begun ) )
						why = w->m_ra3TargetLost ? "its target lost" : nullptr;
				}
			if( why == nullptr && now >= finish )
			{
				if( w->m_ra3PreFireBySet && owner->getCurrentWeapon() == w && ( kind == 1 || kind == 2 ) )
				{
					// (R50TA-2, f-4) due with the latch: the shot now, from where this frame's move put it (the round), whatever its gates
					ra3PreFireShot( owner, victim, kind == 2 ? &pos : nullptr );
					if( ra3PreFireLog() )
						fprintf(stderr, "[prefire] f%u %u %s %s: PreFire over, the request at f%u: %s from %.2f %.2f\n", now, (unsigned)owner->getID(),
							owner->getTemplate()->getName().str(), w->getName().str(), latch, w->m_ra3PreFired ? "not fired" : "fired",
							owner->getPosition()->x, owner->getPosition()->y);
					if( !w->m_ra3PreFired )
						continue;
					why = "its shot not fired";
				}
				else if( now > finish )
					why = "over, not fired";	// (a turret's / a neutral FIRE's: its state fires it in the frame it is due)
			}
			if( why == nullptr )
				continue;
			w->ra3CancelPreFire( owner );
			if( ra3PreFireLog() )
				fprintf(stderr, "[prefire] f%u %u %s %s: PreFire ended (%s; the request read f%u, due f%u)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), why, latch, finish);
			continue;
		}
		// LOS_PREFIRE_CANCEL alone: marked in an earlier frame, no request since, its PreFire under way then (6F9100's -2)
		if( marked == 0 || marked >= now || w->m_ra3RequestFrame >= marked || finish <= marked )
			continue;
		w->ra3CancelPreFire( owner );
		if( ra3LosShotLog() || ra3PreFireLog() )
			fprintf(stderr, "[losshot] f%u %u %s %s: PreFire ended (its request refused by the view at f%u)\n", now, (unsigned)owner->getID(),
				owner->getTemplate()->getName().str(), w->getName().str(), marked);
	}
	// (rules 4, E268 12-16, PREFIRE_CMD_CLEAR) the command noted is judged: through with it
	if( abortOn && ra3PreFireCmdClearOn() )
		if( RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(owner) )
			ra3Ai->ra3OrderClearDone();
}

Bool Weapon::ra3PreFirePending( const Object *owner )
{
	if( owner == nullptr )
		return FALSE;
	const Bool abortOn = ra3PreFireAbortOn(), losOn = ra3LosPreFireCancelOn();
	if( !abortOn && !losOn )
		return FALSE;
	for( Int k = 0; k < WEAPONSLOT_COUNT; ++k )
		if( const Weapon *w = owner->getWeaponInWeaponSlot( (WeaponSlotType)k ) )
			if( ( abortOn && w->ra3PreFireUnderWay() ) || ( losOn && w->m_ra3LosRefusedAt != 0 ) )
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void Weapon::preFireWeapon( const Object *source, const Object *victim )
{
	Int delay;
	// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2; 75A070, E1) another target: its contact point again (any
	// ReAcquireDetailType). GGC_RA3_REACQUIRE_OLD=1: nothing
	if( victim != nullptr && victim->getID() != m_ra3AimVictim && ra3ReacquireOn() )
		ra3Reacquire( source, victim );
	if( m_template->hasRA3Times() )
	{
		// (S3-2) Red Alert 3's PreFire: a random PreAttackDelay each time it aims (ra3WantsPreFire says when)
		delay = 0;
		if( ra3WantsPreFire( victim, source ) )
		{
			WeaponBonus bonus;
			computeBonus( source, 0, bonus );
			// OpenCNC (rules 4, E202 12-07, 8b-3 PREATTACK_ROF: R47A-14; 7AD3E0 -> 7132E0 -> 6F8FE0, as the other three times, E1 + E2) the
			// PreFire's frames: the one draw divided by the rate of fire, truncated (a rate of 0: 0, AM-5), not times the PRE_ATTACK
			// bonus. GGC_RA3_PREATTACK_ROF_OLD=1: as before
			// (E240 12-12, L8: t50a f-3 = r50_t50a_result_A 4-1 / 4-3 / 4-5 (R50TA-9 / 11 / 13), E3: the PreFire trunc(draw / rate) 219 of 220;
			// the rate read as the state is entered, not again while it runs; the hero's 1.2: 2 -> 1, the cryo half-freeze's 0.4 / 0.6: 8 -> 20 /
			// 13) the rule above sampled in the original: no longer a 0-sample rule (the comment only)
			delay = ra3PreAttackRofOn()
				? m_template->getRA3Frames( WeaponTemplate::RA3_TIME_PREATTACK, bonus.getField( WeaponBonus::RATE_OF_FIRE ) )
				: m_template->getRA3PreAttackFrames( bonus.getField( WeaponBonus::PRE_ATTACK ) );
			// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; 7AD3E0 / R45C-3, E1 + E2) its owner's charge at the
			// PreFire's start: CHARGING -> (1 - charge) of it (a double product, truncated) and the charge again from 0;
			// OVERCHARGING -> none (the shot at once). GGC_RA3_CHARGE_WEAPON_OLD=1: as before
			if( RA3ChargeWeaponUpdate::hasCharge( source ) )
			{
				if( RA3WeaponStatuses::isOn( source, "CHARGING_WEAPON" ) )
				{
					delay = (Int)( ( 1.0 - (double)RA3ChargeWeaponUpdate::chargeOf( source ) ) * (double)delay );
					RA3ChargeWeaponUpdate::chargeReset( const_cast<Object *>( source ) );
				}
				else if( RA3WeaponStatuses::isOn( source, "OVERCHARGING_WEAPON" ) )
					delay = 0;
			}
			m_ra3PreFired = TRUE;
			m_ra3PreAttackTotal = delay;
			m_ra3PreFireBySet = FALSE;	// OpenCNC (rules 4, E221 12-12, 10'-a PREFIRE_ABORT) the weapon set's only once it says so (ra3MarkPreFireBySet)
		}
	}
	else
		delay = getPreAttackDelay( source, victim );
	if( victim )
	{
		if( m_ra3AimedAt != victim->getID() )
			m_ra3ShotsAtAimed = 0;	// (IDA round 14) another target: none at it yet
		m_ra3AimedAt = victim->getID();// (OpenCNC, Red Alert 3) aimed at it: hasRA3AimedAt
		m_ra3AimedPointOn = FALSE;	// OpenCNC (rules 4, E221 12-12, 10'-a COIL-PT-1) no point aimed at (read only with GGC_RA3_POINT_PREFIRE_OLD unset)
	}
	// OpenCNC (rules 4, E221 12-12, 10'-a COIL-PT-1) a point's PreFire (preFireWeaponAt; never else): that point aimed at (ra3AimAtPoint)
	if( victim == nullptr && s_ra3PreFirePoint != nullptr )
		ra3AimAtPoint( *s_ra3PreFirePoint );
	if( delay > 0 )
	{
		setStatus( PRE_ATTACK );
		setPreAttackFinishedFrame( TheGameLogic->getFrame() + delay );
		// OpenCNC (rules 4, E202 12-07, 8b-3 PREFIRE_STATUS: R47A-15, 727740 puts 14 on as a PreFire of more than 0 frames begins, 7424D0
		// takes it off at its end, 7AD5F0 puts it on again at the shot in the same update, E1; R47T3-10 61 / 61, E3) the owner's
		// IS_FIRING_WEAPON over the PreFire: its own weapon set's weapon, Red Alert 3's times, an AI (ra3NoteFiring: off at the PreFire's
		// end unless the shot moves it on; cut short: ra3PreFireCut). GGC_RA3_PREFIRE_STATUS_OLD=1 (or GGC_RA3_FIRING_STATUS_OLD=1): not
		if( m_template->hasRA3Times() && ra3PrefireStatusOn() && source != nullptr && source->getWeaponInWeaponSlot( m_wslot ) == this )
			if( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( const_cast<Object *>( source ) ) )
				ai->ra3NoteFiring( TheGameLogic->getFrame() + (UnsignedInt)delay );
		if( m_template->isLeechRangeWeapon() )
		{
			setLeechRangeActive( TRUE );
		}
		// RAU 1.0 E2 (0x007BE5C0 -> 0x007B5FA0) & RA3 1.12 E1 + E2 (E275 PREATTACK_WEAPON: WPN-8 / WC16-9, 7AD3E0 -> 79FAC0):
		// when pre-attack delay > 0, fires PreAttackWeapon as a temporary weapon from source toward victim / target point.
		if( ra3PreAttackWeaponOn() && m_template->getRA3PreAttackWeaponName().isNotEmpty() && source != nullptr && TheWeaponStore != nullptr )
		{
			if( const WeaponTemplate *preTmpl = TheWeaponStore->findWeaponTemplate( m_template->getRA3PreAttackWeaponName() ) )
			{
				if( victim != nullptr )
					TheWeaponStore->createAndForceFireTempWeapon( preTmpl, source, const_cast<Object *>( victim ) );
				else if( s_ra3PreFirePoint != nullptr )
					TheWeaponStore->createAndForceFireTempWeapon( preTmpl, source, s_ra3PreFirePoint );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::fireWeapon(const Object *source, Object *target, ObjectID* projectileID)
{
	//CRCDEBUG_LOG(("Weapon::fireWeapon() for %s at %s", DescribeObject(source).str(), DescribeObject(target).str()));
	return privateFireWeapon( source, target, nullptr, false, false, 0, projectileID, TRUE );
}

//-------------------------------------------------------------------------------------------------
// return true if we auto-reloaded our clip after firing.
Bool Weapon::fireWeapon(const Object *source, const Coord3D* pos, ObjectID* projectileID)
{
	//CRCDEBUG_LOG(("Weapon::fireWeapon() for %s", DescribeObject(source).str()));
	return privateFireWeapon( source, nullptr, pos, false, false, 0, projectileID, TRUE );
}

//-------------------------------------------------------------------------------------------------
void Weapon::fireProjectileDetonationWeapon(const Object *source, Object *target, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage )
{
	//CRCDEBUG_LOG(("Weapon::fireProjectileDetonationWeapon() for %sat %s", DescribeObject(source).str(), DescribeObject(target).str()));
	privateFireWeapon( source, target, nullptr, true, false, extraBonusFlags, nullptr, inflictDamage );
}

//-------------------------------------------------------------------------------------------------
void Weapon::fireProjectileDetonationWeapon(const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage )
{
	//CRCDEBUG_LOG(("Weapon::fireProjectileDetonationWeapon() for %s", DescribeObject(source).str()));
	privateFireWeapon( source, nullptr, pos, true, false, extraBonusFlags, nullptr, inflictDamage );
}

//-------------------------------------------------------------------------------------------------
void Weapon::forceFireWeaponAt( const Object *source, Object *target )
{
	const Bool ignoreRange = true;
	privateFireWeapon(source, target, nullptr, false, ignoreRange, 0, nullptr, TRUE );
}

//-------------------------------------------------------------------------------------------------
//Currently, this function was added to allow a script to force fire a weapon,
//and immediately gain control of the weapon that was fired to give it special orders...
Object* Weapon::forceFireWeapon( const Object *source, const Coord3D *pos)
{
	//CRCDEBUG_LOG(("Weapon::forceFireWeapon() for %s", DescribeObject(source).str()));
	//Force the ammo to load instantly.
	//loadAmmoNow( source );
	//Fire the weapon at the position. Internally, it'll store the weapon projectile ID if so created.
	ObjectID projectileID = INVALID_ID;
	const Bool ignoreRange = true;
	privateFireWeapon(source, nullptr, pos, false, ignoreRange, 0, &projectileID, TRUE );
	return TheGameLogic->findObjectByID( projectileID );
}

//-------------------------------------------------------------------------------------------------
WeaponStatus Weapon::getStatus() const
{
	UnsignedInt now = TheGameLogic->getFrame();
	if( now < m_whenPreAttackFinished )
	{
		return PRE_ATTACK;
	}
	if( now >= m_whenWeCanFireAgain )
	{
		if (m_ammoInClip > 0)
			m_status = READY_TO_FIRE;
		else
			m_status = OUT_OF_AMMO;
		//CRCDEBUG_LOG(("Weapon::getStatus() just set m_status to %d (ammo in clip is %d)", m_status, m_ammoInClip));
	}
	return m_status;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isWithinTargetPitch(const Object *source, const Object *victim) const
{
	if (isContactWeapon() || !isPitchLimited())
		return true;

	const Coord3D* src = source->getPosition();
	const Coord3D* dst = victim->getPosition();

	const Real ACCEPTABLE_DZ = 10.0f;
	if (fabs(dst->z - src->z) < ACCEPTABLE_DZ)
		return true;	// always good enough if dz is small, regardless of pitch

	Real minPitch, maxPitch;
	source->getGeometryInfo().calcPitches(*src, victim->getGeometryInfo(), *dst, minPitch, maxPitch);

	// if there's any intersection between the the two pitch ranges, we're good to go.
	if ((minPitch >= m_template->getMinTargetPitch() && minPitch <= m_template->getMaxTargetPitch()) ||
			(maxPitch >= m_template->getMinTargetPitch() && maxPitch <= m_template->getMaxTargetPitch()) ||
			(minPitch <= m_template->getMinTargetPitch() && maxPitch >= m_template->getMaxTargetPitch()))
		return true;

	//DEBUG_LOG(("pitch %f-%f is out of range",rad2deg(minPitch),rad2deg(maxPitch),rad2deg(m_template->getMinTargetPitch()),rad2deg(m_template->getMaxTargetPitch())));
	return false;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getPrimaryDamageRadius(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return m_template->getPrimaryDamageRadius(bonus);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isDamageWeapon() const
{
	//These damage types are special attacks that don't do damage directly, even
	//if they can indirectly. These are here to prevent the UI from allowing the
	//user to mouseover a target and think it can attack it using these types.
	switch( m_template->getDamageType() )
	{
		case DAMAGE_DEPLOY:
			//Kris @todo
			//Evaluate a better way to handle this weapon type... doesn't fit being a damage weapon.
			//May want to check if cargo can attack!
			return TRUE;

		case DAMAGE_DISARM:
			return TRUE;	// hmm, can only "damage" mines, but still...

		case DAMAGE_HACK:
			return FALSE;
	}

	//Use no bonus
	WeaponBonus whoCares;
	if( m_template->getPrimaryDamage( whoCares ) > 0.0f || m_template->getSecondaryDamage( whoCares ) > 0.0f )
	{
		return TRUE;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::ra3PreFirePerTargetSetOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PREFIRE_PERTARGET_SET_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Int Weapon::ra3ShotsAtTarget( const Object *victim, const Coord3D *pos ) const
{
	if (m_ra3ShotsAtAimed <= 0)
		return 0;
	if (victim != nullptr)
		return hasRA3AimedAt( victim ) ? m_ra3ShotsAtAimed : 0;
	if (pos != nullptr)
		return ra3AimedAtPoint( pos ) ? m_ra3ShotsAtAimed : 0;
	return 0;
}

Bool Weapon::ra3WantsPreFire( const Object *victim, const Object *source ) const
{
	if( !m_template->hasRA3Times() )
		return victim && !hasRA3AimedAt( victim );
	if( m_ra3PreFired )
		return FALSE;
	const Int clip = m_template->getClipSize();
	const Bool firstOfClip = clip > 0 && (Int)m_ammoInClip >= clip;
	const Bool fromReady = firstOfClip || TheGameLogic->getFrame() > m_whenWeCanFireAgain;
	switch( m_template->getPrefireType() )
	{
		case PREFIRE_PER_SHOT:
			return TRUE;
		case PREFIRE_PER_CLIP:
			return fromReady;
		default:
			// (IDA round 14, 14.2.4: 7AD3E0) PER_TARGET (711A80, 6F8A80): unless its hardpoints have shot at this target since
			// the unit began aiming (a reload keeps that; leaving the aiming clears it), Ready or not. PER_POSITION (717AD0):
			// the original writes no new time (equal shooter position: 0; another: the field as it was, 0 in the usual run of
			// things): it does not aim
			// (E249 12-13, the third cycle's group 2 no. 20 L9: r50_result_D R50D-59, 711A80 -> 6F8A80 x 6, E2) "its hardpoints":
			// the original sums the records of the weapon set's 6 slots; ours this weapon's own (m_ra3ShotsAtAimed): a STAND-IN
			// (E221-PT-SET; its switch another package's). The point branch below (an exact compare) the original's
			if( WeaponTemplate::ra3Round14On() && m_template->getRA3PreAttackPer() == 4 )
				return FALSE;
			// OpenCNC (rules 4, E221 12-12, 10'-a COIL-PT-1) a point (no victim: s_ra3PreFirePoint, set only by the point functions):
			// PER_TARGET as at an object with another point = another target (R50D-59: 6F8A80 compares the three parts exactly, E2); the
			// rest as an object's that it has not aimed at
			if( victim == nullptr && s_ra3PreFirePoint != nullptr )
			{
				if ( WeaponTemplate::ra3Round14On() && m_template->getRA3PreAttackPer() == 3 )
				{
					const Int fired = ( source != nullptr && ra3PreFirePerTargetSetOn() )
						? source->ra3ShotsFiredAtTarget( nullptr, s_ra3PreFirePoint )
						: ( ra3AimedAtPoint( s_ra3PreFirePoint ) ? m_ra3ShotsAtAimed : 0 );
					return fired <= 0;
				}
				return fromReady && !ra3AimedAtPoint( s_ra3PreFirePoint );
			}
			if( WeaponTemplate::ra3Round14On() && m_template->getRA3PreAttackPer() == 3 )
			{
				if ( !victim )
					return FALSE;
				const Int fired = ( source != nullptr && ra3PreFirePerTargetSetOn() )
					? source->ra3ShotsFiredAtTarget( victim, nullptr )
					: ( hasRA3AimedAt( victim ) ? m_ra3ShotsAtAimed : 0 );
				return fired <= 0;
			}
			return fromReady && victim && !hasRA3AimedAt( victim );
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplate::ra3Round14On()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_WEAPON14_OLD") && GGC_LOGIC_ENV("GGC_RA3_WEAPON14_OLD")[0] == '1';
	return !old;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::ra3Finishing() const
{
	if( !m_template->isRA3FinishAttackOnceStarted() || !WeaponTemplate::ra3Round14On() )
		return FALSE;
	return getStatus() == PRE_ATTACK || m_ra3PreFired || TheGameLogic->getFrame() < m_ra3FireUntil;
}

//-------------------------------------------------------------------------------------------------
Int Weapon::getRA3PreAttackTotal( const Object *source, const Object *victim ) const
{
	return m_template->hasRA3Times() ? m_ra3PreAttackTotal : getPreAttackDelay( source, victim );
}

//-------------------------------------------------------------------------------------------------
Int Weapon::getPreAttackDelay( const Object *source, const Object *victim ) const
{
	// Look for a reason to return zero and have no delay.
	WeaponPrefireType type = m_template->getPrefireType();
	if( type == PREFIRE_PER_CLIP )
	{
		if( m_template->getClipSize() > 0  &&  m_ammoInClip < m_template->getClipSize() )
			return 0;// I only delay once a clip, and this is not the first shot
	}
	else if( type == PREFIRE_PER_ATTACK )
	{
		// OpenCNC (Red Alert 3): once for this weapon: Tanya's charge goes off a second after she has attached
		// herself to the target with another weapon
		if( source->getNumConsecutiveShotsFiredAtTarget( victim ) > 0 &&
				( !TheGlobalData->m_ra3Only || m_ra3AimedAt == victim->getID() ) )
			return 0;// I only delay once an attack, and I have already shot this guy
	}
	//else it is per shot, so it always applies

	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return m_template->getPreAttackDelay( bonus );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
class AssistanceRequestData
{
public:
	AssistanceRequestData();

	const Object *m_requestingObject;
	Object *m_victimObject;
	Real m_requestDistanceSquared;
};

//-------------------------------------------------------------------------------------------------
AssistanceRequestData::AssistanceRequestData()
{
	m_requestingObject = nullptr;
	m_victimObject = nullptr;
	m_requestDistanceSquared = 0.0f;
}

//-------------------------------------------------------------------------------------------------
static void makeAssistanceRequest( Object *requestOf, void *userData )
{
	AssistanceRequestData *requestData = (AssistanceRequestData *)userData;

	// Don't ask ourselves (can't believe I forgot this one)
	if( requestOf == requestData->m_requestingObject )
		return;

	// Only request of our kind of people
	if( !requestOf->getTemplate()->isEquivalentTo( requestData->m_requestingObject->getTemplate() ) )
		return;

	// Who are close enough
	Real distSq = ThePartitionManager->getDistanceSquared( requestOf, requestData->m_requestingObject, FROM_CENTER_2D );
	if( distSq > requestData->m_requestDistanceSquared )
		return;

	// and respond to requests
	static const NameKeyType key_assistUpdate = NAMEKEY("AssistedTargetingUpdate");
	AssistedTargetingUpdate *assistModule = (AssistedTargetingUpdate*)requestOf->findUpdateModule(key_assistUpdate);
	if( assistModule == nullptr )
		return;

	// and say yes
	if( !assistModule->isFreeToAssist() )
		return;

	assistModule->assistAttack( requestData->m_requestingObject, requestData->m_victimObject );
}

//-------------------------------------------------------------------------------------------------
void Weapon::processRequestAssistance( const Object *requestingObject, Object *victimObject )
{
	// Iterate through our player's objects, and tell everyone like us within our assistance range
	// who is free to do so to assist us on this shot.
	Player *ourPlayer = requestingObject->getControllingPlayer();
	if( !ourPlayer )
		return;

	AssistanceRequestData requestData;
	requestData.m_requestingObject = requestingObject;
	requestData.m_victimObject = victimObject;
	requestData.m_requestDistanceSquared = m_template->getRequestAssistRange() * m_template->getRequestAssistRange();

	ourPlayer->iterateObjects( makeAssistanceRequest, &requestData );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": FIREPOINT, R52A-25, E2: the launch bone turns with the
/// slot turret's logical angle where the model's state has the Turret entry of the slot's ID: the Shogun's 1 / 2, the Sickle's
/// 1 / 2 / 3) the weapon slot's slot turret's angle and pitch instead of the old interface's (the first turret's: the importer puts
/// every turret slot's engine slot in the first turret's ControlledWeaponSlots, and the slot turrets are not the old interface's,
/// E254's decision 2). STAND-IN (E0, decisions 1-3): the angle's base. Ours is from the body's facing (NaturalTurretAngle in it); the
/// bone's rest place tells which the model wants: its direction from the pivot within 90 degrees of the natural angle = modelled
/// at its natural angle = turned by the angle less the natural; else by the angle. GGC_RA3_SLOT_TURRET_FIREPOINT_OLD=1: as before
static void ra3SlotFirePoint( const Object *launcher, WeaponSlotType wslot, const Coord3D &pivot, const Matrix3D &bone, Real &angle, Real &pitch )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOT_TURRET_FIREPOINT_OLD");
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(launcher);
	Real a = 0.0f, p = 0.0f, natural = 0.0f;
	if (ai == nullptr || (old != nullptr && old[0] == '1') || !ai->ra3SlotTurretAngles( wslot, &a, &p, &natural ))
		return;
	const Real dx = bone.Get_X_Translation() - pivot.x, dy = bone.Get_Y_Translation() - pivot.y;
	Bool atNatural = FALSE;
	if (natural != 0.0f && dx * dx + dy * dy > 0.0001f)
	{
		const Real boneAngle = (Real)atan2( dy, dx );
		Real d = boneAngle - natural;
		while (d > PI)
			d -= 2.0f * PI;
		while (d <= -PI)
			d += 2.0f * PI;
		const Weapon *slotWpn = launcher->getWeaponInWeaponSlot( wslot );
		const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *rauMultiOld = GGC_LOGIC_ENV("GGC_RAU_MULTITURRET_OLD");
		const Bool rauExactRest = slotWpn != nullptr && slotWpn->getTemplate()->isRA3FromUprising() &&
			!(rauCompatOld != nullptr && rauCompatOld[0] == '1') && !(rauMultiOld != nullptr && rauMultiOld[0] == '1');
		atNatural = rauExactRest ? (fabs( d ) < fabs( boneAngle )) : (fabs( d ) < PI / 2.0f);
	}
	static const Bool s_log = getenv("GGC_RA3_SLOT_TURRET_LOG") != nullptr && getenv("GGC_RA3_SLOT_TURRET_LOG")[0] == '1';
	if (s_log)
		fprintf(stderr, "[slotturret] f%u %u %s: slot %d's launch bone by its slot turret: angle %.1f (natural %.1f, the bone %.1f / %.1f off the pivot: %s), pitch %.1f; the old interface's %.1f\n",
			TheGameLogic->getFrame(), (unsigned)launcher->getID(), launcher->getTemplate()->getName().str(), (int)wslot, a * 57.29578f,
			natural * 57.29578f, dx, dy, atNatural ? "modelled at its natural angle: less it" : "as it is", p * 57.29578f, angle * 57.29578f);
	angle = atNatural ? a - natural : a;
	pitch = p;
}
//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E148 12-04, DRW-2) GGC_RA3_LAUNCH_TURRET_OLD=1, or not rules 4: the turret turns every launch bone as before
static Bool ra3LaunchTurretOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LAUNCH_TURRET_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/*static*/ void Weapon::calcProjectileLaunchPosition(
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Matrix3D& worldTransform,
	Coord3D& worldPos
)
{
	if( launcher->getContainedBy() )
	{
		// If we are in an enclosing container, our launch position is our actual position.  Yes, I am putting
		// a minor case and an oft used function, but the major case is huge and full of math.
		if(launcher->getContainedBy()->getContain()->isEnclosingContainerFor(launcher))
		{
			worldTransform = *launcher->getTransformMatrix();
			Vector3 tmp = worldTransform.Get_Translation();
			worldPos.x = tmp.X;
			worldPos.y = tmp.Y;
			worldPos.z = tmp.Z;
			return;
		}
	}

	Real turretAngle = 0.0f;
	Real turretPitch = 0.0f;
	const AIUpdateInterface* ai = launcher->getAIUpdateInterface();
	WhichTurretType tur = ai ? ai->getWhichTurretForWeaponSlot(wslot, &turretAngle, &turretPitch) : TURRET_INVALID;
	//CRCDEBUG_LOG(("calcProjectileLaunchPosition(): Turret %d, slot %d, barrel %d for %s", tur, wslot, specificBarrelToUse, DescribeObject(launcher).str()));

	Matrix3D attachTransform(true);
	Coord3D turretRotPos = {0.0f, 0.0f, 0.0f};
	Coord3D turretPitchPos = {0.0f, 0.0f, 0.0f};
	const Drawable* draw = launcher->getDrawable();
	//CRCDEBUG_LOG(("Do we have a drawable? %d", (draw != nullptr)));
	if (!draw || !draw->getProjectileLaunchOffset(wslot, specificBarrelToUse, &attachTransform, tur, &turretRotPos, &turretPitchPos))
	{
		//CRCDEBUG_LOG(("ProjectileLaunchPos %d %d not found!",wslot, specificBarrelToUse));
		DEBUG_CRASH(("ProjectileLaunchPos %d %d not found!",wslot, specificBarrelToUse));
		attachTransform.Make_Identity();
		turretRotPos.zero();
		turretPitchPos.zero();
	}
	// OpenCNC (rules 4, E148 12-04, DRW-2: 8F40F0 8F425C / 8EE6F0; r45_result_B 2-(a) / (f); t24 E3: the Kirov's bombs) the original
	// turns the launch bone only when the model's state has a Turret entry whose TurretID is the weapon's slot ID and that slot has
	// a TurretAI (not a hardpoint): about the turret bone, R = Rz(yaw) Ry(-pitch), its place pivot + R (bone - pivot), its
	// direction R alone (the bone's own lost); else the bone as it is. STAND-IN: the angles of our one TurretAI for this engine
	// slot (M-06; none when it has none: R = 1); the parent turret's yaw (HierarchicalTurret) and AttachToBoneInAnotherModule not
	// added (no faction data has them). GGC_RA3_LAUNCH_TURRET_OLD=1: as before
	if (ra3LaunchTurretOn() && draw)
	{
		Coord3D pivot = {0.0f, 0.0f, 0.0f};
		if (draw->ra3LaunchTurretPivot(wslot, &pivot) == 1)
		{
			ra3SlotFirePoint( launcher, wslot, pivot, attachTransform, turretAngle, turretPitch );	// (E267 12-16, FIREPOINT: R52A-25)
			Matrix3D turn(true);
			turn.Translate( pivot.x, pivot.y, pivot.z );
			turn.In_Place_Pre_Rotate_Y(-turretPitch);
			turn.In_Place_Pre_Rotate_Z(turretAngle);
			turn.Translate( -pivot.x, -pivot.y, -pivot.z );
			Matrix3D bonePlace(true);
			bonePlace.Set_Translation(attachTransform.Get_Translation());
			attachTransform.mul(turn, bonePlace);
		}
	}
	else if (tur != TURRET_INVALID)
	{
		// The attach transform is the pristine front and center position of the fire point
		// We can't read from the client, so we need to reproduce the actual point that
		// takes turn and pitch into account.
		Matrix3D turnAdjustment(1);
		Matrix3D pitchAdjustment(1);

		// To rotate about a point, move that point to 0,0, rotate, then move it back.
		// Pre rotate will keep the first twist from screwing the angle of the second pitch
		pitchAdjustment.Translate( turretPitchPos.x, turretPitchPos.y, turretPitchPos.z );
		pitchAdjustment.In_Place_Pre_Rotate_Y(-turretPitch);
		pitchAdjustment.Translate( -turretPitchPos.x, -turretPitchPos.y, -turretPitchPos.z );

		turnAdjustment.Translate( turretRotPos.x, turretRotPos.y, turretRotPos.z );
		turnAdjustment.In_Place_Pre_Rotate_Z(turretAngle);
		turnAdjustment.Translate( -turretRotPos.x, -turretRotPos.y, -turretRotPos.z );

#ifdef ALLOW_TEMPORARIES
		attachTransform = turnAdjustment * pitchAdjustment * attachTransform;
#else
		Matrix3D tmp = attachTransform;
		attachTransform.mul(turnAdjustment, pitchAdjustment);
		attachTransform.postMul(tmp);
#endif
	}

//#if defined(RTS_DEBUG)
//  Real muzzleHeight = attachTransform.Get_Z_Translation();
//  DEBUG_ASSERTCRASH( muzzleHeight > 0.001f, ("YOUR TURRET HAS A VERY LOW PROJECTILE LAUNCH POSITION, BUT FOUND A VALID BONE. DID YOU PICK THE WRONG ONE? %s", launcher->getTemplate()->getName().str()));
//#endif

  launcher->convertBonePosToWorldPos(nullptr, &attachTransform, nullptr, &worldTransform);

	Vector3 tmp = worldTransform.Get_Translation();
	worldPos.x = tmp.X;
	worldPos.y = tmp.Y;
	worldPos.z = tmp.Z;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void Weapon::positionProjectileForLaunch(
	Object* projectile,
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse
)
{
	//CRCDEBUG_LOG(("Weapon::positionProjectileForLaunch() for %s from %s",
		//DescribeObject(projectile).str(), DescribeObject(launcher).str()));

	// if our launch vehicle is gone, destroy ourselves
	if (launcher == nullptr)
	{
		TheGameLogic->destroyObject( projectile );
		return;
	}

	Matrix3D worldTransform(true);
	Coord3D worldPos;

	Weapon::calcProjectileLaunchPosition(launcher, wslot, specificBarrelToUse, worldTransform, worldPos);

	projectile->getDrawable()->setDrawableHidden(false);
	projectile->setTransformMatrix(&worldTransform);
	projectile->setPosition(&worldPos);
	if (RA3ExperienceTracker *ra3Xp = projectile->getRA3ExperienceTracker())
		ra3Xp->setExperienceSink( launcher->getID() );
	else if (ExperienceTracker *xp = projectile->getExperienceTracker())
		xp->setExperienceSink( launcher->getID() );

	const PhysicsBehavior* launcherPhys = launcher->getPhysics();
	PhysicsBehavior* missilePhys = projectile->getPhysics();
	if (launcherPhys && missilePhys)
	{
		launcherPhys->transferVelocityTo(missilePhys);
		missilePhys->setIgnoreCollisionsWith(launcher);
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Weapon::getFiringLineOfSightOrigin(const Object* source, Coord3D& origin) const
{
	//GS 1-6-03
	// Sorry, but we have to simplify this.  If we take the actual projectile launch pos, then
	// that point can change. Take a Ranger with his gun on his shoulder.  His point is very high so
	// he clears this check and transitions to attacking.  This puts his gun at waist level and
	// now he fails this check so he transitions back.  Our height won't change.
	origin.z += source->getGeometryInfo().getMaxHeightAbovePosition();

/*
	if (m_template->getProjectileTemplate() == nullptr)
	{
		// note that we want to measure from the top of the collision
		// shape, not the bottom! (most objects have eyes a lot closer
		// to their head than their feet. if we have really odd critters
		// with eye-feet, we'll need to change this assumption.)
		origin.z += source->getGeometryInfo().getMaxHeightAbovePosition();
	}
	else
	{
		Matrix3D tmp(true);
		Coord3D launchPos = {0.0f, 0.0f, 0.0f};
		calcProjectileLaunchPosition(source, m_wslot, m_curBarrel, tmp, launchPos);
		origin.x += launchPos.x - source->getPosition()->x;
		origin.y += launchPos.y - source->getPosition()->y;
		origin.z += launchPos.z - source->getPosition()->z;
	}
*/
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Weapon::isClearFiringLineOfSightTerrain(const Object* source, const Object* victim) const
{
	Coord3D origin;
	origin = *source->getPosition();
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain(Object) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	Coord3D victimPos;
	victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), victimPos );
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain() - victimPos is (%g,%g,%g) (%X,%X,%X)",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Weapon::isClearFiringLineOfSightTerrain(const Object* source, const Coord3D& victimPos) const
{
	Coord3D origin;
	origin = *source->getPosition();
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain(Coord3D) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** Determine whether if source was at goalPos whether it would have clear line of sight. */
Bool Weapon::isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Object* victim) const
{
	Coord3D origin=goalPos;
	//CRCDEBUG_LOG(("Weapon::isClearGoalFiringLineOfSightTerrain(Object) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	Coord3D victimPos;
	victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), victimPos );
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** Determine whether if source was at goalPos whether it would have clear line of sight. */
Bool Weapon::isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Coord3D& victimPos) const
{
	Coord3D origin=goalPos;
	//CRCDEBUG_LOG(("Weapon::isClearGoalFiringLineOfSightTerrain(Coord3D) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain() - victimPos is (%g,%g,%g) (%X,%X,%X)",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//Kris: Patch 1.01 - November 10, 2003
//This function was added to transfer key weapon stats for Jarmen Kell to and from the bike for
//the sniper attack, so he can share the stats.
//-------------------------------------------------------------------------------------------------
void Weapon::transferNextShotStatsFrom( const Weapon &weapon )
{
	m_whenWeCanFireAgain = weapon.getPossibleNextShotFrame();
	m_whenLastReloadStarted = weapon.getLastReloadStartedFrame();
	m_status = weapon.getStatus();
	m_ra3EnterDue = weapon.m_ra3EnterDue;	// (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: its Fire's end goes on with it; 0 with it off)
}


// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Weapon::crc( Xfer *xfer )
{
#ifdef DEBUG_CRC
	AsciiString logString;
	AsciiString tmp;
	Bool doLogging = g_logObjectCRCs;
	if (doLogging)
	{
		tmp.format("CRC of weapon %s: ", m_template->getName().str());
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	AsciiString tmplName = m_template->getName();
	xfer->xferAsciiString(&tmplName);

	// slot
	xfer->xferUser( &m_wslot, sizeof( WeaponSlotType ) );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_wslot %d ", m_wslot);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// status
	/*
	xfer->xferUser( &m_status, sizeof( WeaponStatus ) );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_status %d ", m_status);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC
	*/

	// ammo
	xfer->xferUnsignedInt( &m_ammoInClip );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_ammoInClip %d ", m_ammoInClip);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// when can fire again
	xfer->xferUnsignedInt( &m_whenWeCanFireAgain );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_whenWeCanFireAgain %d ", m_whenWeCanFireAgain);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// when pre attack finished
	xfer->xferUnsignedInt( &m_whenPreAttackFinished );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_whenPreAttackFinished %d ", m_whenPreAttackFinished);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// when last reload started
	xfer->xferUnsignedInt( &m_whenLastReloadStarted );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_whenLastReloadStarted %d ", m_whenLastReloadStarted);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// last fire frame
	xfer->xferUnsignedInt( &m_lastFireFrame );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_lastFireFrame %d ", m_lastFireFrame);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// projectile stream object
	xfer->xferObjectID( &m_projectileStreamID );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("projectileStreamID %d ", m_projectileStreamID);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// laser object (defunct)
	ObjectID laserIDUnused = INVALID_ID;
	xfer->xferObjectID( &laserIDUnused );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("laserID %d ", laserIDUnused);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// max shot count
	xfer->xferInt( &m_maxShotCount );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_maxShotCount %d ", m_maxShotCount);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// current barrel
	xfer->xferInt( &m_curBarrel );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_curBarrel %d ", m_curBarrel);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// num shots for current barrel
	xfer->xferInt( &m_numShotsForCurBarrel );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_numShotsForCurBarrel %d ", m_numShotsForCurBarrel);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// scatter targets unused
	UnsignedShort scatterCount = m_scatterTargetsUnused.size();
	xfer->xferUnsignedShort( &scatterCount );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("scatterCount %d ", scatterCount);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	Int intData;

	std::vector< Int >::const_iterator it;

	for( it = m_scatterTargetsUnused.begin(); it != m_scatterTargetsUnused.end(); ++it )
	{

		intData = *it;
		xfer->xferInt( &intData );
#ifdef DEBUG_CRC
		if (doLogging)
		{
			tmp.format("%d ", intData);
			logString.concat(tmp);
		}
#endif // DEBUG_CRC

	}

	// pitch limited
	xfer->xferBool( &m_pitchLimited );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_pitchLimited %d ", m_pitchLimited);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// leech weapon range active
	xfer->xferBool( &m_leechWeaponRangeActive );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_leechWeaponRangeActive %d ", m_leechWeaponRangeActive);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC


#ifdef DEBUG_CRC
	if (doLogging)
	{
		CRCDEBUG_LOG(("%s", logString.str()));
	}
#endif // DEBUG_CRC

}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void Weapon::xfer( Xfer *xfer )
{
	// version
	// version 4: OpenCNC's m_ra3AimedAt
	// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC) version 5: and the lost flag (+0x5C = -1) with its cache, written only in a
	// rules-4 game with it on (GGC_RA3_WEAPON_TARGETSYNC_OLD unset); the others write 4
	XferVersion currentVersion = 4;
	if( xfer->getXferMode() != XFER_CRC && ra3TargetSyncOn() )
		currentVersion = 5;
	// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) version 6: and the frame its shot's Fire ends (m_ra3EnterDue), written only in a
	// rules-4 game with it on (GGC_RA3_WEAPON_DRAW_ENTER_OLD unset); version 5's fields with it
	if( xfer->getXferMode() != XFER_CRC && ra3DrawEnterOn() )
		currentVersion = 6;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version >= 2)
	{
		AsciiString tmplName = m_template->getName();
		xfer->xferAsciiString(&tmplName);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_template = TheWeaponStore->findWeaponTemplate(tmplName);
			if (m_template == nullptr)
				throw INI_INVALID_DATA;
		}
	}

	// slot
	xfer->xferUser( &m_wslot, sizeof( WeaponSlotType ) );

	// status
	xfer->xferUser( &m_status, sizeof( WeaponStatus ) );

	// ammo
	xfer->xferUnsignedInt( &m_ammoInClip );

	// when can fire again
	xfer->xferUnsignedInt( &m_whenWeCanFireAgain );

	// when pre attack finished
	xfer->xferUnsignedInt( &m_whenPreAttackFinished );

	// when last reload started
	xfer->xferUnsignedInt( &m_whenLastReloadStarted );

	// last fire frame
	xfer->xferUnsignedInt( &m_lastFireFrame );

	// suspendFXFrame, this affects client only
	if ( version >= 3 )
		xfer->xferUnsignedInt( &m_suspendFXFrame );
	else
		m_suspendFXFrame = 0;

	// projectile stream object
	xfer->xferObjectID( &m_projectileStreamID );

	// laser object
	ObjectID laserIDUnused = INVALID_ID;
	xfer->xferObjectID( &laserIDUnused );

	// max shot count
	xfer->xferInt( &m_maxShotCount );

	// current barrel
	xfer->xferInt( &m_curBarrel );

	// num shots for current barrel
	xfer->xferInt( &m_numShotsForCurBarrel );

	// scatter targets unused
	UnsignedShort scatterCount = m_scatterTargetsUnused.size();
	xfer->xferUnsignedShort( &scatterCount );
	Int intData;
	if( xfer->getXferMode() == XFER_SAVE )
	{
		std::vector< Int >::const_iterator it;

		for( it = m_scatterTargetsUnused.begin(); it != m_scatterTargetsUnused.end(); ++it )
		{

			intData = *it;
			xfer->xferInt( &intData );

		}

	}
	else
	{

		// sanity, the scatter targets must be empty
		m_scatterTargetsUnused.clear();

		for( UnsignedShort i = 0; i < scatterCount; ++i )
		{

			xfer->xferInt( &intData );
			m_scatterTargetsUnused.push_back( intData );

		}

	}

	// pitch limited
	xfer->xferBool( &m_pitchLimited );

	// leech weapon range active
	xfer->xferBool( &m_leechWeaponRangeActive );

	if( version >= 4 )
		xfer->xferObjectID( &m_ra3AimedAt );
	else
		m_ra3AimedAt = INVALID_ID;

	// (E202, 8b-3 WEAPON_TARGETSYNC) the lost flag and its cache
	if( version >= 5 )
	{
		xfer->xferBool( &m_ra3TargetLost );
		xfer->xferInt( &m_ra3SyncKind );
		xfer->xferObjectID( &m_ra3SyncID );
		xfer->xferCoord3D( &m_ra3SyncPos );
	}
	else
	{
		m_ra3TargetLost = FALSE;
		m_ra3SyncKind = 0;
		m_ra3SyncID = INVALID_ID;
	}
	// (E203, 8c WEAPON_DRAW_ENTER) the frame its shot's Fire ends
	if( version >= 6 )
		xfer->xferUnsignedInt( &m_ra3EnterDue );
	else
		m_ra3EnterDue = 0;

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Weapon::loadPostProcess()
{
	if( m_projectileStreamID != INVALID_ID )
	{
		Object* projectileStream = TheGameLogic->findObjectByID( m_projectileStreamID );
		if( projectileStream == nullptr )
		{
			m_projectileStreamID = INVALID_ID;
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void WeaponBonus::appendBonuses(WeaponBonus& bonus) const
{
	for (int f = 0; f < WeaponBonus::FIELD_COUNT; ++f)
	{
		bonus.m_field[f] += this->m_field[f] - 1.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponBonusSet::parseWeaponBonusSet(INI* ini, void* /*instance*/, void* store, const void* /*userData*/)
{
	WeaponBonusSet* self = (WeaponBonusSet*)store;
	self->parseWeaponBonusSet(ini);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponBonusSet::parseWeaponBonusSetPtr(INI* ini, void* /*instance*/, void* store, const void* /*userData*/)
{
	WeaponBonusSet** selfPtr = (WeaponBonusSet**)store;
	(*selfPtr)->parseWeaponBonusSet(ini);
}

//-------------------------------------------------------------------------------------------------
void WeaponBonusSet::parseWeaponBonusSet(INI* ini)
{
	WeaponBonusConditionType wb = (WeaponBonusConditionType)INI::scanIndexList(ini->getNextToken(), TheWeaponBonusNames);
	WeaponBonus::Field wf = (WeaponBonus::Field)INI::scanIndexList(ini->getNextToken(), TheWeaponBonusFieldNames);
	m_bonus[wb].setField(wf, INI::scanPercentToReal(ini->getNextToken()));
}

//-------------------------------------------------------------------------------------------------
void WeaponBonusSet::appendBonuses(WeaponBonusConditionFlags flags, WeaponBonus& bonus) const
{
	if (flags == 0)
		return;	// my, that was easy

	for (int i = 0; i < WEAPONBONUSCONDITION_COUNT; ++i)
	{
		if ((flags & (1 << i)) == 0)
			continue;

		this->m_bonus[i].appendBonuses(bonus);
	}
}

