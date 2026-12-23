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

// FILE: Weapon.h /////////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Weapon Descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/AudioEventRTS.h"
#include "Common/GameCommon.h"

#include "GameLogic/Damage.h"

#include "WWMath/matrix3d.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
struct FieldParse;
class FXList;
class RA3FXList;
class ObjectCreationList;
class ThingTemplate;
class Object;
class Weapon;
class WeaponTemplate;
class INI;
class ParticleSystemTemplate;
enum NameKeyType CPP_11(: Int);
namespace Sage { struct BinaryWeaponItem; }

//-------------------------------------------------------------------------------------------------
const Int NO_MAX_SHOTS_LIMIT = 0x7fffffff;

//-------------------------------------------------------------------------------------------------
enum WeaponReloadType CPP_11(: Int)
{
	AUTO_RELOAD,
	NO_RELOAD,
	RETURN_TO_BASE_TO_RELOAD,

	WEAPON_RELOAD_COUNT
};

#ifdef DEFINE_WEAPONRELOAD_NAMES
static const char *const TheWeaponReloadNames[] =
{
	"YES",
	"NO",
	"RETURN_TO_BASE",
	nullptr
};
static_assert(ARRAY_SIZE(TheWeaponReloadNames) == WEAPON_RELOAD_COUNT + 1, "Incorrect array size");
#endif

//-------------------------------------------------------------------------------------------------
enum WeaponPrefireType CPP_11(: Int)
{
	PREFIRE_PER_SHOT,		///< Use the prefire delay for every shot we make
	PREFIRE_PER_ATTACK,	///< Use the prefire delay each time we attack a new target
	PREFIRE_PER_CLIP,		///< Use the prefire attack delay for each new clip

	PREFIRE_COUNT
};

#ifdef DEFINE_WEAPONPREFIRE_NAMES
static const char *const TheWeaponPrefireNames[] =
{
	"PER_SHOT",
	"PER_ATTACK",
	"PER_CLIP",
	nullptr
};
static_assert(ARRAY_SIZE(TheWeaponPrefireNames) == PREFIRE_COUNT + 1, "Incorrect array size");
#endif

//-------------------------------------------------------------------------------------------------
enum WeaponAntiMaskType CPP_11(: Int)
{
	WEAPON_ANTI_AIRBORNE_VEHICLE	= 0x01,
	WEAPON_ANTI_GROUND						= 0x02,
	WEAPON_ANTI_PROJECTILE				= 0x04,
	WEAPON_ANTI_SMALL_MISSILE			= 0x08, // All missiles are also projectiles (but not all projectiles are missiles)
	WEAPON_ANTI_MINE							= 0x10,
	WEAPON_ANTI_AIRBORNE_INFANTRY	= 0x20, // When set, anti-air weapons will not target infantry paratroopers.
	WEAPON_ANTI_BALLISTIC_MISSILE	= 0x40, // Specifically large missiles that are vulnerable to base defenses
	WEAPON_ANTI_PARACHUTE					= 0x80, // Parachutes can be targeted directly
	// OpenCNC: Red Alert 3's target classes for what is not in the air (its RequiredAntiMask). A Red Alert 3
	// weapon has these instead of WEAPON_ANTI_GROUND: things on land, on water, below the water, buildings...
	// (WeaponSet's getVictimAntiMask adds them only for weapon sets that have such weapons)
	WEAPON_ANTI_LAND							= 0x100,	// units on land (Red Alert 3's ANTI_GROUND)
	WEAPON_ANTI_WATER							= 0x200,	// units on the water
	WEAPON_ANTI_SUBMERGED					= 0x400,	// units below the water
	WEAPON_ANTI_STRUCTURE					= 0x800,	// buildings
	WEAPON_ANTI_LIFTED_GROUND_UNIT	= 0x1000,	// ground units lifted into the air
	WEAPON_ANTI_INFANTRY					= 0x2000,
	WEAPON_ANTI_VEHICLE						= 0x4000,
	WEAPON_ANTI_RA3_SURFACE				= WEAPON_ANTI_LAND | WEAPON_ANTI_WATER | WEAPON_ANTI_SUBMERGED | WEAPON_ANTI_STRUCTURE |
	                                WEAPON_ANTI_LIFTED_GROUND_UNIT | WEAPON_ANTI_INFANTRY | WEAPON_ANTI_VEHICLE,
};

//-------------------------------------------------------------------------------------------------
enum WeaponAffectsMaskType CPP_11(: Int)
{
	WEAPON_AFFECTS_SELF						= 0x01,
	WEAPON_AFFECTS_ALLIES					= 0x02,
	WEAPON_AFFECTS_ENEMIES				= 0x04,	// that is, enemies that aren't the primary target
	WEAPON_AFFECTS_NEUTRALS				= 0x08,	// ditto
	WEAPON_KILLS_SELF							= 0x10,	// ensures that it's not possible to survive self damage
	WEAPON_DOESNT_AFFECT_SIMILAR	= 0x20, // Doesn't affect others that are the same as us (like other terrorists for a terrorist bomb to prevent chain reaction)
	WEAPON_DOESNT_AFFECT_AIRBORNE	= 0x40, // Radius damage doesn't affect airborne units, unless they are the primary target. (used for poison fields.)
};

//#ifdef DEFINE_WEAPONAFFECTSMASK_NAMES ; Removed protection so other classes can use these strings... not sure why this was protected in the 1st place
static const char *const TheWeaponAffectsMaskNames[] =
{
	"SELF",
	"ALLIES",
	"ENEMIES",
	"NEUTRALS",
	"SUICIDE",
	"NOT_SIMILAR",
	"NOT_AIRBORNE",
	nullptr
};
//#endif

//-------------------------------------------------------------------------------------------------
enum WeaponCollideMaskType CPP_11(: Int)
{
	// all of these apply to *nontargeted* things that might just happen to get in the way...
	// the target can always be collided with, regardless of flags
	WEAPON_COLLIDE_ALLIES									= 0x0001,
	WEAPON_COLLIDE_ENEMIES								= 0x0002,
	WEAPON_COLLIDE_STRUCTURES							= 0x0004,	// this is "all structures EXCEPT for structures belonging to the projectile's controller".
	WEAPON_COLLIDE_SHRUBBERY							= 0x0008,
	WEAPON_COLLIDE_PROJECTILE							= 0x0010,
	WEAPON_COLLIDE_WALLS									= 0x0020,
	WEAPON_COLLIDE_SMALL_MISSILES					= 0x0040, //All missiles are also projectiles!
	WEAPON_COLLIDE_BALLISTIC_MISSILES			= 0x0080, //All missiles are also projectiles!
	WEAPON_COLLIDE_CONTROLLED_STRUCTURES	= 0x0100	//this is "ONLY structures belonging to the projectile's controller".
};

#ifdef DEFINE_WEAPONCOLLIDEMASK_NAMES
static const char *const TheWeaponCollideMaskNames[] =
{
	"ALLIES",
	"ENEMIES",
	"STRUCTURES",
	"SHRUBBERY",
	"PROJECTILES",
	"WALLS",
	"SMALL_MISSILES",			//All missiles are also projectiles!
	"BALLISTIC_MISSILES", //All missiles are also projectiles!
	"CONTROLLED_STRUCTURES",
	nullptr
};
#endif

//-------------------------------------------------------------------------------------------------
//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//
enum WeaponBonusConditionType CPP_11(: Int)
{
	// The access and use of this enum has the bit shifting built in, so this is a 0,1,2,3,4,5 enum
	WEAPONBONUSCONDITION_INVALID = -1,

	WEAPONBONUSCONDITION_GARRISONED = 0,
	WEAPONBONUSCONDITION_HORDE,
	WEAPONBONUSCONDITION_CONTINUOUS_FIRE_MEAN,
	WEAPONBONUSCONDITION_CONTINUOUS_FIRE_FAST,
	WEAPONBONUSCONDITION_NATIONALISM,
	WEAPONBONUSCONDITION_PLAYER_UPGRADE,
	WEAPONBONUSCONDITION_DRONE_SPOTTING,
#ifdef ALLOW_DEMORALIZE
	WEAPONBONUSCONDITION_DEMORALIZED,
#else
	WEAPONBONUSCONDITION_DEMORALIZED_OBSOLETE,
#endif
	WEAPONBONUSCONDITION_ENTHUSIASTIC,
	WEAPONBONUSCONDITION_VETERAN,
	WEAPONBONUSCONDITION_ELITE,
	WEAPONBONUSCONDITION_HERO,
	WEAPONBONUSCONDITION_BATTLEPLAN_BOMBARDMENT,
	WEAPONBONUSCONDITION_BATTLEPLAN_HOLDTHELINE,
	WEAPONBONUSCONDITION_BATTLEPLAN_SEARCHANDDESTROY,
	WEAPONBONUSCONDITION_SUBLIMINAL,
	WEAPONBONUSCONDITION_SOLO_HUMAN_EASY,
	WEAPONBONUSCONDITION_SOLO_HUMAN_NORMAL,
	WEAPONBONUSCONDITION_SOLO_HUMAN_HARD,
	WEAPONBONUSCONDITION_SOLO_AI_EASY,
	WEAPONBONUSCONDITION_SOLO_AI_NORMAL,
	WEAPONBONUSCONDITION_SOLO_AI_HARD,
	WEAPONBONUSCONDITION_TARGET_FAERIE_FIRE,
  WEAPONBONUSCONDITION_FANATICISM, // FOR THE NEW GC INFANTRY GENERAL... adds to nationalism
	WEAPONBONUSCONDITION_FRENZY_ONE,
	WEAPONBONUSCONDITION_FRENZY_TWO,
	WEAPONBONUSCONDITION_FRENZY_THREE,

	WEAPONBONUSCONDITION_COUNT
};
#ifdef DEFINE_WEAPONBONUSCONDITION_NAMES
static const char *const TheWeaponBonusNames[] =
{
	// This is a RHS enum (weapon.ini will have WeaponBonus = IT) so it is all caps
	"GARRISONED",
	"HORDE",
	"CONTINUOUS_FIRE_MEAN",
	"CONTINUOUS_FIRE_FAST",
	"NATIONALISM",
	"PLAYER_UPGRADE",
	"DRONE_SPOTTING",
#ifdef ALLOW_DEMORALIZE
	"DEMORALIZED",
#else
	"DEMORALIZED_OBSOLETE",
#endif
	"ENTHUSIASTIC",
	"VETERAN",
	"ELITE",
	"HERO",
	"BATTLEPLAN_BOMBARDMENT",
	"BATTLEPLAN_HOLDTHELINE",
	"BATTLEPLAN_SEARCHANDDESTROY",
	"SUBLIMINAL",
	"SOLO_HUMAN_EASY",
	"SOLO_HUMAN_NORMAL",
	"SOLO_HUMAN_HARD",
	"SOLO_AI_EASY",
	"SOLO_AI_NORMAL",
	"SOLO_AI_HARD",
	"TARGET_FAERIE_FIRE",
  "FANATICISM", // FOR THE NEW GC INFANTRY GENERAL... adds to nationalism
	"FRENZY_ONE",
	"FRENZY_TWO",
	"FRENZY_THREE",

	nullptr
};
static_assert(ARRAY_SIZE(TheWeaponBonusNames) == WEAPONBONUSCONDITION_COUNT + 1, "Incorrect array size");
#endif

// For WeaponBonusConditionFlags
// part of detangling
#include "GameLogic/WeaponBonusConditionFlags.h"
#include "GameLogic/WeaponStatus.h"

//-------------------------------------------------------------------------------------------------
class WeaponBonus
{
public:

	enum Field
	{
		DAMAGE = 0,
		RADIUS,
		RANGE,
		RATE_OF_FIRE,
		PRE_ATTACK,

		FIELD_COUNT
	};

	WeaponBonus()
	{
		clear();
	}

	void clear()
	{
		for (int i = 0; i < FIELD_COUNT; ++i)
			m_field[i] = 1.0f;
	}

	Real getField(Field f) const { return m_field[f]; }
	void setField(Field f, Real v) { m_field[f] = v; }

	void appendBonuses(WeaponBonus& bonus) const;

private:
	Real m_field[FIELD_COUNT];

};

#ifdef DEFINE_WEAPONBONUSFIELD_NAMES
static const char *const TheWeaponBonusFieldNames[] =
{
	"DAMAGE",
	"RADIUS",
	"RANGE",
	"RATE_OF_FIRE",
	"PRE_ATTACK",
	nullptr
};
static_assert(ARRAY_SIZE(TheWeaponBonusFieldNames) == WeaponBonus::FIELD_COUNT + 1, "Incorrect array size");
#endif


//-------------------------------------------------------------------------------------------------
class WeaponBonusSet : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( WeaponBonusSet, "WeaponBonusSet" )
private:
	WeaponBonus m_bonus[WEAPONBONUSCONDITION_COUNT];

public:
	void appendBonuses(WeaponBonusConditionFlags flags, WeaponBonus& bonus) const;

	void parseWeaponBonusSet(INI* ini);
	static void parseWeaponBonusSet(INI* ini, void *instance, void* /*store*/, const void* /*userData*/);
	static void parseWeaponBonusSetPtr(INI* ini, void *instance, void* /*store*/, const void* /*userData*/);
};
EMPTY_DTOR(WeaponBonusSet)

//-------------------------------------------------------------------------------------------------
struct HistoricWeaponDamageInfo
{
	// The time and location this weapon was fired
	UnsignedInt						frame;
	Coord3D								location;
	UnsignedInt						triggerId; ///< Unique Id assigned to any grouped damage instances

	HistoricWeaponDamageInfo(UnsignedInt f, const Coord3D& l) :
		frame(f), location(l), triggerId(0)
	{
	}
};

typedef std::list<HistoricWeaponDamageInfo> HistoricWeaponDamageList;

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4; round 24 D 24.8 (b) change 1; test16-8 case D, E3): the point a projectile fired at an object with
/// Red Alert 3 shapes goes to (the stand-in for its geometry's contact point: the shape's centre); FALSE: aim as Generals
/// does. GGC_RA3_V4AIM_OLD=1: always FALSE (Weapon.cpp)
Bool ra3AimAtGeometry( const Object *victim, Coord3D &out );
/// OpenCNC (rules 4; round 24 D 24.8 (b) change 2): GGC_RA3_V4AIM_OLD=1 off; Red Alert 3's game in rules 4
Bool ra3V4AimOn();
/// OpenCNC (rules 4, round 25 D section 8 (b) step 1): the point on the victim a projectile from `from` goes to, in the
/// victim's frame (FALSE: not this way: the shape's centre or Generals' as before); fixed: a structure's or IMMOBILE's
/// (not followed)
Bool ra3PickContactPoint( const Coord3D *from, const Object *victim, const WeaponTemplate *weapon, Bool projectileIgnores,
	Coord3D &local, Bool &fixed );
/// a point in the victim's frame where it is now
void ra3ContactLocalToWorld( const Object *victim, const Coord3D &local, Coord3D &world );
/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2) a projectile template whose DumbProjectileBehavior has
/// IGNORE_CONTACT_POINTS (DumbProjectileBehavior.cpp)
Bool ra3ProjectileIgnoresContactPoints( const ThingTemplate *projectile );
/// OpenCNC (rules 4, E145 12-04, WPN-2) the original's ReAcquireDetailType (WeaponTemplate::getRA3ReAcquire)
enum { RA3_REACQUIRE_PRE_SHOT = 0, RA3_REACQUIRE_PER_SHOT = 1, RA3_REACQUIRE_PER_CLIP = 2, RA3_REACQUIRE_PER_ATTACK = 3,
	RA3_REACQUIRE_PRE_FIRE = 4, RA3_REACQUIRE_POST_FIRE = 5 };

/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) one victim a Delayed effect's run reaches, fixed at the hit
/// (WeaponEffect.cpp forEachVictim): the effect, the victim (INVALID_ID: the effect's mark, that its victims were fixed), the distance and
/// the point handed on
struct RA3FixedVictim
{
	const void *effect;
	ObjectID id;
	Real dist;
	Coord3D at;
	Bool hasAt;
	/// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 75B330 / 7ADC50 / 742E30 fill the record whole at the hit, E1) what the
	/// hit fixed: REC_NONE who only (DELAY_VICTIMS: the rest at the frame), REC_REFUSED nothing at the frame (refused at the hit), REC_KILL
	/// killed at the hit (a KillObjectFilter's), REC_DAMAGE the amount (its multipliers in; the armour at the frame), REC_THROW the throw
	enum { REC_NONE = 0, REC_REFUSED = 1, REC_KILL = 2, REC_DAMAGE = 3, REC_THROW = 4 };
	Int rec = REC_NONE;
	Real amount = 0.0f;	///< (REC_DAMAGE) the amount
	Coord3D vel = { 0.0f, 0.0f, 0.0f };	///< (REC_THROW) its velocity
	Real wayX = 0.0f;	///< (REC_THROW) its way (infantry turns back to it)
	Real wayY = 0.0f;
	Bool ballistic = FALSE;	///< (REC_THROW) launched along its curve (PhysicsBehavior::ra3Ballistic)
};

class WeaponTemplate : public MemoryPoolObject
{
	friend class WeaponStore;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( WeaponTemplate, "WeaponTemplate" )

public:

	WeaponTemplate();
	// virtual destructor declared by memory pool

	void reset();

	void friend_setNextTemplate(WeaponTemplate *nextTemplate) { m_nextTemplate = nextTemplate; }
	WeaponTemplate *friend_clearNextTemplate() {	WeaponTemplate *ret = m_nextTemplate; m_nextTemplate = nullptr; return ret; }
	Bool isOverride() { return m_nextTemplate != nullptr; }

	/// field table for loading the values from an INI
	const FieldParse *getFieldParse() const { return TheWeaponTemplateFieldParseTable; }

	/**
		fire the weapon. return the logic-frame in which the damage will be dealt.

		If the damage will be determined at an indeterminate later date (eg, via Projectile),
		or will never be dealt (eg, target was out of range), return zero.

		You may not pass null for source or target.
	*/
	UnsignedInt fireWeaponTemplate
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
	) const;

	/**
		return the estimate damage that would be done to the given target, taking bonuses, armor, etc
		into account. (this isn't guaranteed to be 100% accurate; it is intended to be used to
		decide which weapon should be used when a unit has multiple weapons.) Note that it DOES NOT
		take weapon range into account -- it ASSUMES that the victim is within range!
	*/
	Real estimateWeaponTemplateDamage(
		const Object *sourceObj,
		const Object *victimObj,
		const Coord3D* victimPos,
		const WeaponBonus& bonus
	) const;

	Real getAttackRange(const WeaponBonus& bonus) const;
	Real getUnmodifiedAttackRange() const;
	Real getMinimumAttackRange() const;
	Int getDelayBetweenShots(const WeaponBonus& bonus) const;
	Int getClipReloadTime(const WeaponBonus& bonus) const;
	/// OpenCNC: the time a reload takes this time: random between the shortest and the longest (ClipReloadTime =
	/// Min:<ms> Max:<ms>, Red Alert 3's weapons); logic only (it draws a random number when they differ)
	Int getClipReloadTimeForReload(const WeaponBonus& bonus) const;
	Real getPrimaryDamage(const WeaponBonus& bonus) const;
	Real getPrimaryDamageRadius(const WeaponBonus& bonus) const;
	Real getSecondaryDamage(const WeaponBonus& bonus) const;
	Real getSecondaryDamageRadius(const WeaponBonus& bonus) const;
	Int getPreAttackDelay(const WeaponBonus& bonus) const;
	Bool isContactWeapon() const;

	Real getShockWaveAmount() const { return m_shockWaveAmount; }
	Real getShockWaveRadius() const { return m_shockWaveRadius; }
	Real getShockWaveTaperOff() const { return m_shockWaveTaperOff; }

	Real getRequestAssistRange() const {return m_requestAssistRange;}
	AsciiString getName() const { return m_name; }
	AsciiString getProjectileStreamName() const { return m_projectileStreamName; }
	AsciiString getLaserName() const { return m_laserName; }
	const AsciiString& getLaserBoneName() const { return m_laserBoneName; }
	NameKeyType getNameKey() const { return m_nameKey; }
	Real getWeaponSpeed() const { return m_weaponSpeed; }
	Real getMinWeaponSpeed() const { return m_minWeaponSpeed; }
	Bool isScaleWeaponSpeed() const { return m_isScaleWeaponSpeed; }
	Real getWeaponRecoilAmount() const { return m_weaponRecoil; }
	Real getMinTargetPitch() const { return m_minTargetPitch; }
	Real getMaxTargetPitch() const { return m_maxTargetPitch; }
	Real getRadiusDamageAngle() const { return m_radiusDamageAngle; }
	DamageType getDamageType() const { return m_damageType; }
	ObjectStatusTypes getDamageStatusType() const { return m_damageStatusType; }
	DeathType getDeathType() const { return m_deathType; }
	Real getContinueAttackRange() const { return m_continueAttackRange; }
	Real getInfantryInaccuracyDist() const { return m_infantryInaccuracyDist; }
	Real getAimDelta() const { return m_aimDelta; }
	Real getScatterRadius() const { return m_scatterRadius; }
	Real getScatterTargetScalar() const { return m_scatterTargetScalar; }
	const ThingTemplate* getProjectileTemplate() const { return m_projectileTmpl; }
	Bool getDamageDealtAtSelfPosition() const { return m_damageDealtAtSelfPosition; }
	Int getAffectsMask() const { return m_affectsMask; }
	Int getProjectileCollideMask() const { return m_collideMask; }
	WeaponReloadType getReloadType() const { return m_reloadType; }
	WeaponPrefireType getPrefireType() const { return m_prefireType; }
	Bool getAutoReloadsClip() const { return m_reloadType == AUTO_RELOAD; }
	Int getClipSize() const { return m_clipSize; }
	/// OpenCNC (R8.4): the time between shots and a reload, on average (frames), drawing no random number (the
	/// skirmish AI's estimates)
	Real getAverageDelayBetweenShots() const { return 0.5f * (m_minDelayBetweenShots + m_maxDelayBetweenShots); }
	Real getAverageClipReloadTime() const
	{
		return m_clipReloadTimeMax > m_clipReloadTime ? 0.5f * (m_clipReloadTime + m_clipReloadTimeMax) : static_cast<Real>(m_clipReloadTime);
	}
	Int getContinuousFireOneShotsNeeded() const { return m_continuousFireOneShotsNeeded; }
	Int getContinuousFireTwoShotsNeeded() const { return m_continuousFireTwoShotsNeeded; }
	UnsignedInt getContinuousFireCoastFrames() const { return m_continuousFireCoastFrames; }
 	UnsignedInt getAutoReloadWhenIdleFrames() const { return m_autoReloadWhenIdleFrames; }
	UnsignedInt getSuspendFXDelay() const { return m_suspendFXDelay; }

	const FXList* getFireFX(VeterancyLevel v) const { return m_fireFXs[v]; }
	const FXList* getProjectileDetonateFX(VeterancyLevel v) const { return m_projectileDetonateFXs[v]; }
	const RA3FXList* getRA3FireFX() const { return m_ra3FireFX; }
	Bool isFireFXStore(const void* store) const { return store == m_fireFXs; }
	const RA3FXList** getRA3FireFXStore() { return &m_ra3FireFX; }
	const ObjectCreationList* getFireOCL(VeterancyLevel v) const { return m_fireOCLs[v]; }
	const ObjectCreationList* getProjectileDetonationOCL(VeterancyLevel v) const { return m_projectileDetonationOCLs[v]; }
	const ParticleSystemTemplate* getProjectileExhaust(VeterancyLevel v) const { return m_projectileExhausts[v]; }

	const AudioEventRTS& getFireSound() const { return m_fireSound; }
	UnsignedInt getFireSoundLoopTime() const { return m_fireSoundLoopTime; }
	// OpenCNC (Red Alert 3, R5.12)
	const AudioEventRTS& getRA3FireSoundPerClip() const { return m_ra3FireSoundPerClip; }
	/// OpenCNC (Red Alert 3, 2026-10-29): its FiringDuration (the middle of its range, logic frames): how long a shot is
	/// still firing (the drawing only: the Athena's converging lasers stay lit on the target meanwhile)
	UnsignedInt getRA3FiringDuration() const { return m_ra3FiringDuration; }
	/// OpenCNC (S3-2, IDA round 11 11.5): Red Alert 3's times, each its own as the original's weapon states have them:
	/// FiringDuration (Fire: after the shot), CoolDownDelayBetweenShots (CoolDown: before the next of the clip),
	/// ClipReloadTime (Reload), PreAttackDelay (PreFire); each Min, Max in the original's frames (15 a second, rounded up
	/// on its own), a random whole number of them in between drawn each time (none drawn when they are the same), divided
	/// by the rate of fire and truncated, then made the engine's frames (getRA3Frames; shortest: Min, nothing drawn)
	enum RA3Time { RA3_TIME_FIRING, RA3_TIME_COOLDOWN, RA3_TIME_RELOAD, RA3_TIME_PREATTACK, RA3_TIME_COUNT };
	Bool hasRA3Times() const { return m_ra3TimesGiven; }
	/// OpenCNC (IDA round 14, 14.2.4): Red Alert 3's PreAttackType PER_TARGET (3) or PER_POSITION (4), which the engine's
	/// PER_ATTACK stands for (0: neither)
	Int getRA3PreAttackPer() const { return m_ra3PreAttackPer; }
	const AsciiString& getRA3PreAttackWeaponName() const { return m_ra3PreAttackWeaponName; }
	const AsciiString& getRA3PreferredTargetBone() const { return m_ra3PreferredTargetBone; }
	Bool isRA3IgnoreTargetAsObstacle() const { return m_ra3IgnoreTargetAsObstacle; }
	Bool ra3FiringStatusAllows( const Object *source ) const;
	static Bool ra3FireStatusOn();
	static Bool ra3TargetBoneOn();
	static Bool ra3TargetObstacleOn();
	/// OpenCNC (IDA round 14, 14.2.1): FinishAttackOnceStarted (Weapon::ra3Finishing)
	Bool isRA3FinishAttackOnceStarted() const { return m_ra3FinishAttack; }
	/// OpenCNC (F3-3, IDA round 22 A 22.1.5): Flags ATTACK_NEEDS_LINE_OF_SIGHT (the template's +172 bit 4): the attack
	/// view test of Red Alert 3's attack states (RA3FsmTable.cpp, 69FED0)
	Bool isRA3AttackNeedsLineOfSight() const { return m_ra3NeedsLineOfSight; }
	/// OpenCNC (rules 4, E89 11-29; GGC_RA3_WEAPON_LOS_FLAG_OLD) the same flag read by its bit (the import: RA3LineOfSightFlag);
	/// only the skirmish AI micromanager's view test reads it (RA3FsmTable.cpp)
	Bool isRA3LineOfSightFlag() const { return m_ra3LineOfSightFlag; }
	/// OpenCNC (rules 4, E101 11-30, the garrison aura package: AM-3; 6F9260 / 4D7410, E1) IncompatibleAttributeModifier (the
	/// template's +0x11C): the AttributeModifiers whose Category its RANGE fold leaves out (Weapon::computeBonus; the importer's
	/// RA3IncompatibleModifier; GGC_RA3_WEAPON_INCOMPAT_MOD_OLD)
	const std::vector<AsciiString> &getRA3IncompatibleModifiers() const { return m_ra3IncompatibleModifiers; }
	/// OpenCNC (rules 4, r28 B 8.10): Flags IGNORE_WALL_RELATIONSHIP (the template's +172 bit 10): 713950 item 4 lets a wall
	/// victim through whatever the relationship (LogicPhysics.cpp, ra3WeaponAffectsVictim)
	Bool isRA3IgnoreWallRelationship() const { return m_ra3IgnoreWallRelationship; }
	/// OpenCNC (rules 4, result-A package 2 A; R40A-2 / R41B-1, E1 + E2): HoldDuringReload (the template's +297): its unit
	/// frozen while it reloads (7BDF60; Weapon::reloadWithBonus, AIUpdateInterface::ra3StartFreezeFrom)
	Bool isRA3HoldDuringReload() const { return m_ra3HoldDuringReload; }
	/// OpenCNC (rules 4, result-A package 2 B; R40A-4 / R41B-2, E1 + E2): Flags FORCE_EMPTY_ENTIRE_CLIP (the template's +172
	/// bit 9): its unit takes no command during each shot's Fire (7AD5F0 / 742510; Weapon::privateFireWeapon, ra3StartBusy)
	Bool isRA3ForceEmptyEntireClip() const { return m_ra3ForceEmptyClip; }
	/// OpenCNC (rules 4, E203 12-07, 8c RELOAD_STOPS: WPN-11 / R44C-18; 742510's Bit_at172(+0x60, 5), E1): Flags RELOAD_WHEN_ATTACK_STOPS
	/// (the template's +172 bit 5): its Fire ending with rounds left and no fire request enters the Reload (Weapon::ra3EnterAfterFire)
	Bool isRA3ReloadWhenAttackStops() const { return m_ra3ReloadWhenStops; }
	/// OpenCNC (rules 4, E178 12-06, WPN-19 / MCB1-5: Flags bit 7 NOT_ATTRACTED_BY_MAGNETS, the template's +172 & 0x80, 757060 E1): a black
	/// hole armor does not turn the unit firing it on itself (RA3MagneticEffectUpdate, GGC_RA3_MAGNET_PULL_OLD)
	Bool isRA3NotAttractedByMagnets() const { return m_ra3NotAttracted; }
	/// OpenCNC (round 24 B 24.3.1): 836700's weapon test reads the template's byte +304 (its name not pinned: a STAND-IN,
	/// CapableOfFollowingWaypoints, the XSD's neighbour; default false): only such a weapon's chase is leashed by its path
	Bool isRA3CapableOfFollowingWaypoints() const { return m_ra3FollowsWaypoints; }
	/// OpenCNC (F10 third, IDA round 25 B 25.4.1): the template's +304 is ChaseWeapon (836700's weapon test; the stand-in
	/// above was +307, CapableOfFollowingWaypoints' own place)
	Bool isRA3ChaseWeapon() const { return m_ra3ChaseWeapon; }
	/// OpenCNC (rules 4, E145 12-04, the weapon package one: WPN-3; 742470 E1): InstantLoadClipOnActivate (the template's +319): a
	/// new weapon of it (Weapon::ra3StartNew), or one its unit's toggle reloads (Weapon::ra3ToggleReload), is full at once
	Bool isRA3InstantLoadClip() const { return m_ra3InstantLoadClip; }
	/// OpenCNC (rules 4 in use, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15, 75A210 75A2D3 reads the new weapon's
	/// template +0xAC (Flags) bit 1, E2) Flags SYNC_AMMO_ON_ACTIVATE (the importer's RA3SyncAmmoOnActivate; the data's two: the Century
	/// bomber's and the Vindicator's Air Power weapons): put in its slot at a weapon set change it takes the rounds of the one before, at most
	/// its clip (Weapon::ra3SyncAmmoFrom)
	Bool isRA3SyncAmmoOnActivate() const { return m_ra3SyncAmmo; }
	/// OpenCNC (rules 4, f3d; IDA round 23 B 23.3.3): 725950 / 713770's fields (the importer's RA3* lines): the height bonus
	/// (RangeBonusMinHeight +12, RangeBonus +16, RangeBonusPerFoot +20), RestrictedHeightRange (+168),
	/// UseCenterForRangeCheck (+325), ContactWeapon (+324): Weapon::getRA3Reach, RA3FsmTable.cpp's objectInRange
	Real getRA3RangeBonusMinHeight() const { return m_ra3RangeBonusMinHeight; }
	Real getRA3RangeBonus() const { return m_ra3RangeBonus; }
	Real getRA3RangeBonusPerFoot() const { return m_ra3RangeBonusPerFoot; }
	Real getRA3RestrictedHeightRange() const { return m_ra3RestrictedHeightRange; }
	Bool isRA3UseCenterForRangeCheck() const { return m_ra3UseCenterForRange; }
	/// OpenCNC (Red Alert 3, rules 4, round 25 D section 8 (b) step 1): aimed at the victim's position (IgnoresContactPoints)
	Bool isRA3IgnoresContactPoints() const { return m_ra3IgnoresContactPoints; }
	/// OpenCNC (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, 79ECB0 +0x147, E2) ShouldPlayTargetDeadEvaEvent
	Bool isRA3PlayTargetDeadEva() const { return m_ra3PlayTargetDeadEva; }
	Bool isRA3RevealShroudOnFire() const { return m_ra3RevealShroudOnFire; }
	Int getRA3VirtualDamage() const { return m_ra3VirtualDamage; }
	Bool isRA3ContactWeapon() const { return m_ra3ContactWeapon; }
	Bool isRA3CheckStatusFlagsInRangeChecks() const { return m_ra3CheckStatusFlagsInRangeChecks; }
	Bool hasRA3AimDirection() const { return m_ra3HasAimDirection; }
	const Coord3D& getRA3AimDirection() const { return m_ra3AimDirection; }
	/// IDA round 14 switch: GGC_RA3_WEAPON14_OLD=1, PER_TARGET / PER_POSITION and FinishAttackOnceStarted as before
	static Bool ra3Round14On();
	Int getRA3Frames(RA3Time which, Real rateOfFire, Bool shortest = FALSE) const;
	Int getRA3PreAttackFrames(Real preAttackBonus) const;
	/// OpenCNC (rules 4, f3d; IDA round 23 B 23.3.5): one of Red Alert 3's times' Min / Max in the original's frames (15 a
	/// second), nothing drawn (RA3FsmTable.cpp's 7F6760: the means of PreAttackDelay and FiringDuration)
	UnsignedInt getRA3TimeMin(RA3Time which) const { return m_ra3Times[which][0]; }
	UnsignedInt getRA3TimeMax(RA3Time which) const { return m_ra3Times[which][1]; }
	const AudioEventRTS& getRA3FiringLoopSound() const { return m_ra3FiringLoopSound; }
	Bool getRA3FiringLoopSoundStopsOnReload() const { return m_ra3FiringLoopSoundStopsOnReload; }
	Bool isRA3ProjectileSelf() const { return m_ra3ProjectileSelf; }
	Bool isRA3ScatterAlways() const { return m_ra3ScatterAlways; }
	Bool isRA3ProjectileSelfUsesPathfinder() const { return m_ra3ProjectileSelfUsesPathfinder; }
	Bool isRA3UpdateBarrelConditions() const { return m_ra3UpdateBarrelConditions; }
	Bool isRA3FromUprising() const { return m_ra3FromUprising; }
	/// OpenCNC (Red Alert 3, R11.2 (8)): a warhead's HitStoredTarget: at a projectile's end it lands on the target the shot
	/// was fired at (when its HitStoredObjectFilter, if it has one, takes it: getRA3HitStoredFilter), not where the
	/// projectile is (RA3ProjectileEnd, WeaponEffect.h)
	Bool isRA3HitStoredTarget() const { return m_ra3HitStoredTarget; }
	/// OpenCNC (Red Alert 3, R11.5): ScaleAttackRangeByAmmoRemaining (Weapon::getAttackRange)
	Bool isRA3ScaleRangeByAmmo() const { return m_ra3ScaleRangeByAmmo; }
	const class WeaponObjectFilter *getRA3HitStoredFilter() const { return m_ra3HitStoredFilter; }
	const std::vector<Coord2D>& getScatterTargetsVector() const { return m_scatterTargets; }
	const WeaponBonusSet* getExtraBonus() const { return m_extraBonus; }
	Int getShotsPerBarrel() const { return m_shotsPerBarrel; }
	Int getAntiMask() const { return m_antiMask; }
	/// OpenCNC (R11.2 (3)): Red Alert 3's ForbiddenAntiMask: a target with any of these classes is not for it
	Int getForbiddenAntiMask() const { return m_forbiddenAntiMask; }
	/// OpenCNC (R11.2 (3)): Red Alert 3's weapons: whether every effect that says (a filter, the warhead's) refuses the
	/// targeted object (a dog's bite at a tank: each of its nuggets excludes VEHICLE); then it cannot target it
	Bool ra3EffectsRefuse(const Object *victim, const Object *source, Int depth = 0, Bool isForced = FALSE) const;
	/// OpenCNC (R11.2 (4)): Red Alert 3's weapons: whether one of its nuggets is legal against the object and counts as an
	/// attack (WeaponNuggetCheck; one without nuggets: always)
	Bool ra3NuggetsAllow(const Object *victim, const Object *source, Int depth = 0, Bool isForced = FALSE) const;
	/// whether the importer gave its nuggets (RA3Nuggets = Yes, then an RA3Nugget block for each)
	Bool hasRA3Nuggets() const { return m_ra3NuggetsGiven; }
	/// OpenCNC (R11.2 (5)): Red Alert 3's minimum range as its slots choose by it (MinimumAttackRange - 5, at least 0)
	Real getRA3MinimumAttackRange() const { return m_minimumAttackRange > 5.0f ? m_minimumAttackRange - 5.0f : 0.0f; }
	/// OpenCNC (R11.2 (5), (7)): Red Alert 3's MeleeWeapon (PREFER_LEAST_MOVEMENT counts the whole distance)
	/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-1) CanFireWhileMoving (+298)
	Bool isRA3CanFireWhileMoving() const { return m_ra3CanFireWhileMoving; }
	/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2) ReAcquireDetailType (+180): RA3_REACQUIRE_*
	Int getRA3ReAcquire() const { return m_ra3ReAcquire; }
	Bool isRA3MeleeWeapon() const { return m_ra3MeleeWeapon; }
	Bool isLeechRangeWeapon() const { return m_leechRangeWeapon; }
	Bool isCapableOfFollowingWaypoint() const { return m_capableOfFollowingWaypoint; }
	Bool isShowsAmmoPips() const { return m_isShowsAmmoPips; }
	Bool isPlayFXWhenStealthed() const { return m_playFXWhenStealthed; }
	Bool getDieOnDetonate() const { return m_dieOnDetonate; }

	Bool shouldProjectileCollideWith(
		const Object* projectileLauncher,
		const Object* projectile,
		const Object* thingWeCollidedWith,
		ObjectID intendedVictimID	// could be INVALID_ID for a position-shot
	) const;

	void postProcessLoad();

	/// what this weapon does where it hits (WeaponEffect.h); the standard effect when no Effect block was given
	void applyEffects(const struct WeaponHit &hit) const;
	/// the engine weapon's own damage: primary/secondary radius damage, shock wave, ... (the Standard effect)
	void dealStandardDamage(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const;
	/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: NUGGET_FRAMES) its effects now, as WeaponStore::update runs a delayed one (a
	/// Delayed effect of 0 frames: 75B78B, none later)
	void ra3DealNow(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus &bonus) const { dealDamageInternal(sourceID, victimID, pos, bonus, FALSE); }
	/// OpenCNC (rules 4, E248 12-13, BITE_SPLIT) no projectile object, a Warhead effect and another that acts where it hits (not Warhead, not
	/// InformTarget): a ProjectileSelf weapon whose nuggets RA3SelfProjectileUpdate splits (the others at the fire, the warheads at the landing)
	Bool ra3HasSplitEffects() const;
	/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) whom its effects that can fix them reach now (WeaponEffect.cpp)
	void ra3CaptureVictims(const struct WeaponHit &hit, std::vector<RA3FixedVictim> &out) const;
	/// (8f-1: VET_PROJECTILE) the projectile its shot `index` (0: ProjectileObject's) makes from that shooter: a veteran one or `normal`
	const ThingTemplate *ra3VetProjectile(const Object *sourceObj, Int index, const ThingTemplate *normal) const;
	/// (8f-1: VET_PROJECTILE) every RA3VetProjectile object named (RA3Game::prepareMap imports those the engine has not got, last)
	static const std::vector<AsciiString> &ra3VetProjectileNames();

protected:

	// actually deal out the damage.
	void dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation,
		ObjectID intendedID = INVALID_ID, Bool forced = FALSE) const;	///< (test9) intendedID, (IDA round 15) forced: WeaponHit's
	void trimOldHistoricDamage() const;
	void trimTriggeredHistoricDamage() const;
	void processHistoricDamage(const Object* source, const Coord3D* pos) const;

private:

	// NOTE: m_nextTemplate will be cleaned up if it is NON-nullptr.
	WeaponTemplate *m_nextTemplate;

	static void parseWeaponBonusSet( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseScatterTarget( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseShotDelay( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseClipReloadTime( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseRA3Times( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseEffect( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseRA3Nugget( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseRA3Projectile( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseRA3VetProjectile( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );	// OpenCNC (rules 4, E204 12-08, 8f-1)
	static void parseScatterRadiusVsType( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseRA3HitStoredFilter( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );

	static const FieldParse TheWeaponTemplateFieldParseTable[];		///< the parse table for INI definition

	AsciiString m_name;											///< name for this weapon
	NameKeyType m_nameKey;									///< unique name key for this weapon template
	AsciiString m_projectileStreamName;			///< Name of object that tracks are stream, if we have one
	AsciiString m_laserName;								///< Name of the laser object that persists.
	AsciiString m_laserBoneName;						///< Where to put the laser object
	Real m_primaryDamage;										///< primary damage amount
	Real m_primaryDamageRadius;							///< primary damage radius range
	Real m_secondaryDamage;									///< secondary damage amount
	Real m_secondaryDamageRadius;						///< secondary damage radius range
	Real m_shockWaveAmount;									///( How much shockwave generated
	Real m_shockWaveRadius;									///( How far shockwave effect affects objects
	Real m_shockWaveTaperOff;								///( How much shockwave is left at the tip of the shockwave radius
	Real m_attackRange;											///< max distance the weapon can deal damage
	Real m_minimumAttackRange;							///< Min distance the weapon should be fired from
	Real m_requestAssistRange;							///< My object will look this far around to get people to join in the attack.
	Real m_aimDelta;												///< when aiming, consider yourself "aimed" if you are within +/- this much of an angle
	Real m_scatterRadius;										///< Radius of area actual fire point will be in, default is zero for no deviation
	Real m_scatterTargetScalar;							///< Radius of area covered by the coordinates in the scatterTarget table
	std::vector<Coord2D> m_scatterTargets;	///< instead of pure randomness, this is the list of places I will randomly choose from to attack
	DamageType m_damageType;								///< damage type enum
	DeathType m_deathType;									///< death type enum
	Real m_weaponSpeed;											///< speed of damage travel, in dist/frame
	Real m_minWeaponSpeed;									///< speed of damage travel, in dist/frame
	Bool m_isScaleWeaponSpeed;							///< Scale from min to normal based on range (for lobbers)
	Real m_weaponRecoil;										///< amt of recoil caused to firer, in rads
	Real m_minTargetPitch;									///< min pitch from source->victim allowable in order to target
	Real m_maxTargetPitch;									///< max pitch from source->victim allowable in order to target
	Real m_radiusDamageAngle;								///< Damage is directional, so max defelection of straight at target (cone) you do damage
	AsciiString m_projectileName;																			///< if projectile, object name to "fire"
	const ThingTemplate* m_projectileTmpl;														///< direct access to projectile object type to "fire"
	AsciiString m_fireOCLNames[LEVEL_COUNT];														///< Name of OCL to create at firing
	AsciiString m_projectileDetonationOCLNames[LEVEL_COUNT];						///< Name of OCL to create at firing at missile's end
	const ParticleSystemTemplate* m_projectileExhausts[LEVEL_COUNT];			///< Templates of particle systems for projectile exhaust
	const ObjectCreationList* m_fireOCLs[LEVEL_COUNT];									///< Post-loaded lookup of name string for ease and speed
	const ObjectCreationList* m_projectileDetonationOCLs[LEVEL_COUNT];	///< Post-loaded lookup of name string for ease and speed (and subsystem init order)
	const FXList* m_fireFXs[LEVEL_COUNT];															///< weapon is fired fx
	const FXList* m_projectileDetonateFXs[LEVEL_COUNT];								///< if we have a projectile, fx for projectile blowing up
	const RA3FXList* m_ra3FireFX = nullptr;														///< Red Alert 3 / Uprising standalone FireFX (Stage 8 -> RA3WeaponTemplate)
	AudioEventRTS m_fireSound;							///< weapon is fired sound
	UnsignedInt m_fireSoundLoopTime;				///< if nonzero, num frames for looping of fire sound
	WeaponBonusSet* m_extraBonus;						///< optional extra per-weapon bonus
	Int m_clipSize;													///< number of 'shots' in a clip
	Int m_clipReloadTime;										///< when 'clip' is empty, how long it takes to reload (frames)
	Int m_clipReloadTimeMax;								///< OpenCNC: the longest reload (frames); the same as m_clipReloadTime but for Red Alert 3's weapons
	Int m_minDelayBetweenShots;							///< min time allowed between firing single shots (frames)
	Int m_maxDelayBetweenShots;							///< max time allowed between firing single shots (frames)
	Int m_continuousFireOneShotsNeeded;			///< How many consecutive shots will give my owner the ContinuousFire Property
	Int m_continuousFireTwoShotsNeeded;			///< How many consecutive shots will give my owner the ContinuousFireTwo Property
	UnsignedInt m_continuousFireCoastFrames;///< How long after we should have shot should we start to wind down from Continuous fire mode
 	UnsignedInt m_autoReloadWhenIdleFrames;	///< How long we have to wait after our last shot to force a reload
	Int m_shotsPerBarrel;										///< If non zero, don't cycle through your launch points every shot, mod the shot by this to get even chucks of firing
	Int m_antiMask;													///< what we can target
	Int m_forbiddenAntiMask;								///< OpenCNC (R11.2 (3)): Red Alert 3's ForbiddenAntiMask
	Int m_affectsMask;											///< what we can affect
	Int m_collideMask;											///< what we can collide with (projectiles only)
	Bool m_damageDealtAtSelfPosition;				///< if T, weapon damage is done at source's position, not victim's pos. (useful for suicide weapons.)
	WeaponReloadType m_reloadType;					///< does the weapon auto-reload a clip when empty?
	WeaponPrefireType m_prefireType;				///< The way this weapon handles its prefire delay
	UnsignedInt m_historicBonusTime;				///< if 'count' instances of this weapon do damage within 'time' and 'radius' from each other, fire the historic bonus weapon
	Real m_historicBonusRadius;							///< see above
	Int m_historicBonusCount;								///< see above
	const WeaponTemplate* m_historicBonusWeapon;	///< see above
	Bool m_leechRangeWeapon;								///< once the weapon has fired once at the proper range, the weapon gains unlimited range for the remainder of the attack cycle
	Bool m_capableOfFollowingWaypoint;			///< determines if the weapon is capable of following a waypoint path.
	Bool m_isShowsAmmoPips;									///< shows ammo pips
	Bool m_allowAttackGarrisonedBldgs;			///< allow attacks on garrisoned bldgs, even if estimated damage would be zero
	Bool m_playFXWhenStealthed;					///< Ignores rule about not playing FX when stealthed
	Int m_preAttackDelay;										///< doesn't attack until preAttack delay is finish (triggering detonation, aiming a snipe shot, etc.)
	Real m_continueAttackRange;							///< if nonzero: when you destroy something, look for a similar obj controlled by same player to attack (used mainly for mine-clearing)
	Real m_infantryInaccuracyDist;					///< When this weapon is used against infantry, it can randomly miss by as much as this distance.
	ObjectStatusTypes m_damageStatusType;		///< If our damage is Status damage, the status we apply
	UnsignedInt m_suspendFXDelay;						///< The fx can be suspended for any delay, in frames, then they will execute as normal
	Bool m_dieOnDetonate;

	std::vector<const class WeaponEffect*> m_effects;	///< what it does where it hits (not owned; see WeaponEffect.h)
	/// OpenCNC (R11.2 (4)): Red Alert 3's nuggets, for whether it can target an object (not owned; WeaponNuggetCheck)
	std::vector<const class WeaponNuggetCheck*> m_ra3Nuggets;
	Bool m_ra3NuggetsGiven;
	Bool m_ra3MeleeWeapon;
	/// OpenCNC: Red Alert 3's ScatterRadiusVsType: the scatter radius against the objects a filter takes, instead of
	/// ScatterRadius (the first that matches; filters not owned, see WeaponEffect.h)
	std::vector<std::pair<Real, const class WeaponObjectFilter*> > m_scatterVsType;
	/// OpenCNC (Red Alert 3, R5.10): a weapon of several projectiles (its ProjectileNuggets, the Naginata's torpedo spread):
	/// "RA3Projectile = <object> <x> <y>", one each, the first being ProjectileObject's; each is launched at a place that
	/// far from the shooter (AttackOffset: x towards where it fires, y to its left)
	struct RA3Projectile
	{
		AsciiString m_name;
		Real m_x;
		Real m_y;
		Int m_barrelOverride = -1;
	};
	std::vector<RA3Projectile> m_ra3Projectiles;
	/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) "RA3VetProjectile = <index> <level> <object>" (ra3VetProjectile)
	struct RA3VetProjectile
	{
		Int m_index;
		Int m_level;
		AsciiString m_name;
	};
	std::vector<RA3VetProjectile> m_ra3VetProjectiles;
	/// OpenCNC (Red Alert 3, R5.11): one without an AttackOffset goes where the weapon aims (the V4's MIRV: ten rockets onto
	/// the target), each but the first with a scatter of its own (ScatterIndependently)
	Bool m_ra3ScatterIndependently;
	Bool m_ra3ScatterAlways = FALSE;                ///< Uprising ScatterAlways (RU1-16: 0x786C90 +301)
	Bool m_ra3ProjectileSelfUsesPathfinder = FALSE; ///< Uprising ProjectileSelfUsesPathfinder (RU1-16: 0x786C90 +336)
	Bool m_ra3UpdateBarrelConditions = FALSE;       ///< Uprising UpdateBarrelModelConditions (RU1-16: 0x786C90 +320)
	Bool m_ra3FromUprising = FALSE;                 ///< Uprising WeaponTemplate source tag for ScatterAlways gate
	AsciiString m_ra3PreAttackWeaponName;           ///< RAU 1.0 / E275 PREATTACK_WEAPON (7AD3E0 -> 79FAC0): PreAttackWeapon
	AsciiString m_ra3PreferredTargetBone;           ///< (E275, TARGET_BONE: 747810 -> 725D90) PreferredTargetBone
	std::vector<AsciiString> m_ra3RequiredFiringStatuses;  ///< (E275, FIRE_STATUS: 6FEB30) RequiredFiringObjectStatus
	std::vector<AsciiString> m_ra3ForbiddenFiringStatuses; ///< (E275, FIRE_STATUS: 6FEB30) ForbiddenFiringObjectStatus
	Bool m_ra3IgnoreTargetAsObstacle = FALSE;       ///< (E275, TARGET_OBSTACLE: Flags bit 6, 7F6B40 / 82B930)
	/// OpenCNC (Red Alert 3, IDA round 15, 15.1.2-3): HitPercentage (below 1: a roll a shot, unless it scatters; RA3HitPercentage)
	Real m_ra3HitPercentage = 1.0f;
	/// OpenCNC (Red Alert 3, rules 4, round 25 D section 8 (b) step 1): IgnoresContactPoints (isRA3IgnoresContactPoints)
	Bool m_ra3IgnoresContactPoints = FALSE;
	Bool m_ra3PlayTargetDeadEva = TRUE;	///< (E272, DEATH_EVA) ShouldPlayTargetDeadEvaEvent (RA3PlayTargetDeadEva)
	Bool m_ra3CheckStatusFlagsInRangeChecks = TRUE;
	Bool m_ra3HasAimDirection = FALSE;
	Coord3D m_ra3AimDirection = {0.0f, 0.0f, 0.0f};
	Bool m_ra3RevealShroudOnFire = FALSE;	///< RevealShroudOnFire (0x75A5D0 -> 0x6FBA90 -> 0x992EC0)
	Int m_ra3VirtualDamage = 0;	///< VirtualDamage (0=NONE, 1=SOLO, 2=SHARE)
	/// OpenCNC (Red Alert 3, R5.13): the shooter itself is the projectile (ProjectileSelf: the Sickle's leap; its
	/// RA3SelfProjectileUpdate flies it, RA3SpecialAbilityUpdate)
	Bool m_ra3ProjectileSelf;
	/// OpenCNC (Red Alert 3, R11.2 (8)): isRA3HitStoredTarget, getRA3HitStoredFilter (the filter not owned, WeaponEffect.h)
	Bool m_ra3HitStoredTarget;
	Bool m_ra3ScaleRangeByAmmo;
	const class WeaponObjectFilter *m_ra3HitStoredFilter;
	/// OpenCNC (Red Alert 3, R5.12): its sound once a clip (the first shot of it: FireSoundPerClip, the conscript's
	/// burst), and while it fires (FiringLoopSound, on during its reloads unless RA3FiringLoopSoundStopsOnReload)
	AudioEventRTS m_ra3FireSoundPerClip;
	UnsignedInt m_ra3FiringDuration = 0;
	UnsignedInt m_ra3Times[RA3_TIME_COUNT][2] = {};	///< (S3-2) frames: hasRA3Times
	Bool m_ra3TimesGiven = FALSE;
	Int m_ra3PreAttackPer = 0;				///< (IDA round 14) getRA3PreAttackPer
	Bool m_ra3FinishAttack = FALSE;		///< (IDA round 14) isRA3FinishAttackOnceStarted
	Bool m_ra3NeedsLineOfSight = FALSE;	///< (F3-3) isRA3AttackNeedsLineOfSight
	Bool m_ra3LineOfSightFlag = FALSE;	///< (E89) isRA3LineOfSightFlag
	std::vector<AsciiString> m_ra3IncompatibleModifiers;	///< (E101) getRA3IncompatibleModifiers
	Bool m_ra3IgnoreWallRelationship = FALSE;	///< (r28 B 8.10) isRA3IgnoreWallRelationship
	Bool m_ra3HoldDuringReload = FALSE;	///< (result-A package 2 A) isRA3HoldDuringReload
	Bool m_ra3ForceEmptyClip = FALSE;	///< (result-A package 2 B) isRA3ForceEmptyEntireClip
	Bool m_ra3ReloadWhenStops = FALSE;	///< (E203 12-07, 8c RELOAD_STOPS) isRA3ReloadWhenAttackStops
	Bool m_ra3NotAttracted = FALSE;	///< (E178 12-06, WPN-19) isRA3NotAttractedByMagnets
	Bool m_ra3FollowsWaypoints = FALSE;	///< (round 24 B) isRA3CapableOfFollowingWaypoints
	Bool m_ra3ChaseWeapon = FALSE;		///< (round 25 B) isRA3ChaseWeapon
	Bool m_ra3InstantLoadClip = FALSE;	///< (E145 12-04, WPN-3) isRA3InstantLoadClip
	Bool m_ra3SyncAmmo = FALSE;    ///< (E253 12-14, SYNC_AMMO) isRA3SyncAmmoOnActivate
	Bool m_ra3CanFireWhileMoving = FALSE;	///< (E145 12-04, the weapon package two: WPN-1) isRA3CanFireWhileMoving
	Int m_ra3ReAcquire = RA3_REACQUIRE_PER_SHOT;	///< (E145 12-04, the weapon package two: WPN-2) getRA3ReAcquire
	Real m_ra3RangeBonusMinHeight = 0.0f;	///< (f3d) getRA3RangeBonusMinHeight
	Real m_ra3RangeBonus = 0.0f;			///< (f3d) getRA3RangeBonus
	Real m_ra3RangeBonusPerFoot = 0.0f;		///< (f3d) getRA3RangeBonusPerFoot
	Real m_ra3RestrictedHeightRange = 0.0f;	///< (f3d) getRA3RestrictedHeightRange
	Bool m_ra3UseCenterForRange = FALSE;	///< (f3d) isRA3UseCenterForRangeCheck
	Bool m_ra3ContactWeapon = FALSE;		///< (f3d) isRA3ContactWeapon
	AudioEventRTS m_ra3FiringLoopSound;
	Bool m_ra3FiringLoopSoundStopsOnReload;
	void launchRA3Projectiles( const Object *sourceObj, Object *mainProjectile, const Coord3D *towards, const Coord3D *aim,
		WeaponSlotType wslot, Int specificBarrelToUse, const Object *victimObj ) const;

	mutable HistoricWeaponDamageList m_historicDamage;
	mutable UnsignedInt m_historicDamageTriggerId;
};

// ---------------------------------------------------------
class Weapon : public MemoryPoolObject,
							 public Snapshot
{
	friend class WeaponStore;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Weapon, "Weapon" )

private:

	// only our friend (WeaponStore) is allowed to use our ctor
	// Weapon(); -- nope, no default ctor anymore! (srj)
	Weapon(const Weapon& that);
	Weapon& operator=(const Weapon& that);

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

//~Weapon();

	// return true if we auto-reloaded our clip after firing.
	Bool fireWeapon(const Object *source, Object *target, ObjectID* projectileID = nullptr);

	// return true if we auto-reloaded our clip after firing.
	Bool fireWeapon(const Object *source, const Coord3D* pos, ObjectID* projectileID = nullptr);

	void fireProjectileDetonationWeapon(const Object *source, Object *target, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage = TRUE );

	void fireProjectileDetonationWeapon(const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage = TRUE );

	void preFireWeapon( const Object *source, const Object *victim );

	//Currently, this function was added to allow a script to force fire a weapon,
	//and immediately gain control of the weapon that was fired to give it special orders...
	Object* forceFireWeapon( const Object *source, const Coord3D *pos );
	/// OpenCNC (Red Alert 3, R5.9): at an object, whatever the ranges (an ability that has judged them itself)
	void forceFireWeaponAt( const Object *source, Object *target );
	/// OpenCNC (rules 4, E178 12-06, MCB1-5: 757060's slot target) fireWeapon whatever the ranges: a shot a black hole armor turned on
	/// its owner (Object::fireCurrentWeapon; the range tests were the unit's own target's, as the original's slot fires at +60)
	Bool ra3FireWeaponTurned( const Object *source, Object *target ) { return privateFireWeapon( source, target, nullptr, false, true, 0, nullptr, TRUE ); }
	/// OpenCNC (rules 4, E232 12-12, the third cycle's L6 BLINDFIRE_NORANGE: r27 D S-5b (b), E1: 7AD5F0 -> 79BDE0 asks no range; R49T-1 /
	/// R50A-18, E3: the Kirov's first bomb at 99 / 98.7 of its target's middle) fireWeapon whatever the ranges: TurretAI's BlindFire shot
	/// (Object::fireCurrentWeapon's ra3NoRange)
	/// (E251 12-14, SHOT_NORANGE: R51-06, E2) in a rules-4 game every shot asks no range now (privateFireWeapon): this the same
	Bool ra3FireWeaponNoRange( const Object *source, Object *target ) { return privateFireWeapon( source, target, nullptr, false, true, 0, nullptr, TRUE ); }
	Bool ra3FireWeaponNoRange( const Object *source, const Coord3D *pos ) { return privateFireWeapon( source, nullptr, pos, false, true, 0, nullptr, TRUE ); }
	/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 RAM_COLLIDE_FIRE: R51-68, 790F30 -> 790D80, E2) this weapon's effects on the
	/// victim now, a straight shot with its owner's bonus: no weapon state machine, no clip, no range, no delay (RA3MovementAbilityUpdate's
	/// ram at its first contact; the IDs and the place handed in: Object is not complete here)
	void ra3FireStraight( const Object *source, ObjectID sourceID, ObjectID victimID, const Coord3D *victimPos ) const { WeaponBonus bonus; computeBonus( source, 0, bonus ); m_template->ra3DealNow( sourceID, victimID, victimPos, bonus ); }

	/**
		return the estimate damage that would be done to the given target, taking bonuses, armor, etc
		into account. (this isn't guaranteed to be 100% accurate; it is intended to be used to
		decide which weapon should be used when a unit has multiple weapons.) Note that it DOES NOT
		take weapon range into account -- it ASSUMES that the victim is within range!
	*/
	Real estimateWeaponDamage(const Object *source, const Object *target, Bool isForced = FALSE)
	{
		return estimateWeaponDamage(source, target, nullptr, isForced);
	}

	Real estimateWeaponDamage(const Object *source, const Coord3D* pos)
	{
		return estimateWeaponDamage(source, nullptr, pos);
	}

	void onWeaponBonusChange(const Object *source);///< Our Object's weapon bonus changed, so we need to update to reflect that instead of waiting

	/** return true if the target is within attack range, false otherwise.
	*/
	Bool isWithinAttackRange(const Object *source, const Object *target) const;
	Bool isWithinAttackRange(const Object *source, const Coord3D* pos) const;

	Bool isTooClose(const Object *source, const Object *target) const;
	Bool isTooClose(const Object *source, const Coord3D *pos) const;

	Bool isGoalPosWithinAttackRange(const Object *source, const Coord3D* goalPos, const Object *target, const Coord3D* targetPos) const;
	/// OpenCNC (rules 4, f3d; IDA round 23 B 23.3.3): Red Alert 3's reach 713770 against a target dz above the shooter
	Real getRA3Reach(const Object *source, Real dz) const;

	//Used only by garrison contains that move objects around before doing the range check.
	//If target object is specified, we'll use his position, but if it's nullptr we will use the
	//target position passed in.
	//NOTE: This is not a user friendly function -- use with caution if at all! -- Kris
	Bool isSourceObjectWithGoalPositionWithinAttackRange(const Object *source, const Coord3D *goalPos, const Object *target, const Coord3D *targetPos) const;

	/**
		Compute a target position from which 'source' can target 'target'. Note that this doesn't
		guarantee that source can actually move to the location, it just guarantees that the
		target position is plausibly within attack range. returns TRUE if the source's current pos
		is already close enough (in which case that current pos is stuffed into the return arg).
	*/
	Bool computeApproachTarget(const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D& approachTargetPos) const;

	/**
		note that "load" makes the ammo instantly available, while "reload" keeps the weapon in the RELOADING
		state until the clip-reload-time is up. Normally you should use "load" only for newly-created
		units, who presumably come into existence with fully loaded weapons.
	*/
	void loadAmmoNow(const Object *source);
	void reloadAmmo(const Object *source);
	/// OpenCNC (rules 4, E145 12-04, the weapon package one: WPN-3; claude_docs/wpnpkg_1204.md; Weapon_ctor 6FE7D0 (its clip 0),
	/// WeaponInitState 742470, 725830, E1 + E2; t44w 57 / 57, test26 W-12 E3: a new Guardian's first shot 29 frames after it is
	/// made) a weapon its unit's weapon set makes new (a Red Alert 3 object's): with InstantLoadClipOnActivate or without a clip
	/// (ClipSize 0) loaded at once (loadAmmoNow); else empty, reloading from this frame (reloadAmmo: its reload's frames as ever).
	/// GGC_RA3_INSTANT_CLIP_OLD=1 (and other games, other rules): loadAmmoNow
	void ra3StartNew(const Object *source);
	/// OpenCNC (rules 4, E145 12-04, the weapon package one: BHR-1; 7A8420 / 725830 / 6DC0A0 / 609B20, E1 + E2; test26 W / J E3)
	/// its unit's toggle switched (RA3ToggleAbilityUpdate::ra3ReloadAll): InstantLoadClipOnActivate: its clip full, its reload (if
	/// any) left as it is; a clip (ClipSize > 0): empty and reloading from this frame, also when it was reloading or loaded (the
	/// original's bug B-1: 609B20 enters the reload again, no same-state test), its aiming cut short; no clip: nothing
	void ra3ToggleReload(const Object *source);
	static Bool ra3InstantClipOn();	///< (E145 12-04) rules 4 unless GGC_RA3_INSTANT_CLIP_OLD=1
	/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 BIRTH_RELOAD_ALL: R51-02 = R51A-8, 742470 -> 725830 (ClipSize > 0, the clip not
	/// full -> state 5; AutoReloadsClip not read, the aircraft not apart) -> 7BDF60 (7BE04E-7BE074: the clip full as the Reload starts, ready
	/// R frames later), E2, checked again by the analysis session; t51b: a new plane's 1014 0 frames long, its clip full the next frame, E3)
	/// ra3InstantClipOn and GGC_RA3_BIRTH_RELOAD_ALL_OLD not 1: a new weapon of a RETURN_TO_BASE / NONE template and an aircraft's reload at
	/// their making as the others' (born full, ready a reload later: WP17's STAND-IN gone); the aircraft's tests of a weapon's rounds (7251E0,
	/// 80DDD0, 713020 / 1014, 7A1EF0) read the clip's rounds as the original's +0x1C (ra3ReadsClipRounds)
	static Bool ra3BirthReloadAllOn();
	/// (E253, BIRTH_RELOAD_ALL) a new weapon of t, obj's, enters its Reload as it is made (ra3StartNew; RA3ToggleAbilityUpdate's birth draws of
	/// the entries not made): not with "loadclips", ra3InstantClipOn off, another rule set, InstantLoadClipOnActivate or no clip; with
	/// BIRTH_RELOAD_ALL off also not a RETURN_TO_BASE / NONE one nor an aircraft's (the HEAD's)
	static Bool ra3BirthReloads(const WeaponTemplate *t, const Object *obj);
	/// (E253, BIRTH_RELOAD_ALL) owner's aircraft tests read ra3ClipRounds, not getRemainingAmmo: ra3BirthReloadAllOn, a Red Alert 3 object
	static Bool ra3ReadsClipRounds(const Object *owner);
	/// (E253, BIRTH_RELOAD_ALL) the rounds in its clip as the original keeps them (+0x1C): full while it reloads (7BDF60 fills it as the Reload
	/// starts; getRemainingAmmo says 0 then, Generals' way)
	UnsignedInt ra3ClipRounds() const { return m_ammoInClip; }
	/// OpenCNC (rules 4, E253 12-14, SYNC_AMMO: R51-82 = R51E-14, 75A210, E2) a game of rules 4, GGC_RA3_SYNC_AMMO_OLD not 1
	/// (WeaponSet::updateWeaponSet)
	static Bool ra3SyncAmmoOn();
	/// (E253, SYNC_AMMO) this weapon, its template SYNC_AMMO_ON_ACTIVATE, put in its slot for before: its rounds = trunc(clip x clamp(before's
	/// rounds / clip, 0, 1)) = min(before's rounds, its clip) (single precision, every count: E2), whatever it had (more: 6FE8E0's sound only)
	void ra3SyncAmmoFrom(const Object *owner, const Weapon &before);
	/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE: R47B-14 / R51C-72-2 / R51-82, E1 + E2) a game of rules 4,
	/// GGC_RA3_WEAPON_CACHE_OLD not 1; ra3WeaponCacheFor: and obj a Red Alert 3 object (WeaponSet::updateWeaponSet)
	static Bool ra3WeaponCacheOn();
	static Bool ra3WeaponCacheFor(const Object *obj);
	/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, 7AD200 pushes every weapon of the slots each frame,
	/// 7AD288-7AD2CB, E2; t52f 999 / t52b 1109, E3) rules 4 with WEAPON_CACHE's new way, unless GGC_RA3_PARKED_STEP_OLD=1: the parked
	/// weapons (WeaponSet::m_ra3Cache) take the bonus changes, the reloads of all weapons and a toggle's, enter the state after their Fire
	/// when it is due, and let their mark go at their Ready entry. Stepped only: none made that was not (E253-D3 / D6's STAND-INS gone;
	/// "made when first needed" stays one)
	static Bool ra3ParkedStepOn();
	/// OpenCNC (rules 4, Route 1 R1-4 12-19: ABILITY_POST_TARGET_EXACT; E268-D5 / D9 / D10 / D12, 787500 + 830470 + 7AD200 + 75A460, E2)
	/// GGC_RA3_ABILITY_POST_TARGET_EXACT_OLD=1: HEAD
	static Bool ra3AbilityPostTargetExactOn();
	/// (Route 1 R1-4, 7AD200 + 75A460) frame when a marked parked weapon enters Ready so AIUpdate wakes on that exact frame (0: none)
	UnsignedInt ra3ParkedReadyDueFrame() const;
	/// (E268, PARKED_STEP) the frame its shot's Fire ends, its next state not entered yet (0: none)
	UnsignedInt ra3EnterDueFrame() const { return m_ra3EnterDue; }
	/// (E268, PARKED_STEP) a parked weapon's ra3EnterAfterFire: no fire request is held for it (759DF0 asks the chosen weapon only)
	static void ra3ParkedEnter(Weapon *w, const Object *owner);
	/// (E268, PARKED_STEP; 75A460, E2) a parked weapon with a mark, its Ready entered since the mark (its CoolDown / Reload over by now,
	/// no Fire's end pending, no PreFire): the mark let go unless its owner is MAGNETIZED (it has no target: 75A460's IN_SHIELD_SPHERE
	/// test none). STAND-IN: looked at when its weapon set changes and at the parked weapons' enter step, the status read then
	void ra3ParkedReadyMark(const Object *owner);
	/// (E253, WEAPON_CACHE) its engine slot now (a kept weapon taken back into another slot of its set: WeaponSet::ra3Reuse)
	void ra3SetSlot(WeaponSlotType wslot) { m_wslot = wslot; }
	/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON: R51-72 = R51C-72-1..3, E2; E242-D1) RA3MagneticEffectUpdate::
	/// ra3StickyOn and GGC_RA3_MAGNET_MARK_WEAPON_OLD not 1: the black hole armor's mark is the weapon's own
	static Bool ra3MagnetMarkWeaponOn();
	/// (E253, MAGNET_MARK_WEAPON) the mark (+0x3C, an object id: the armor's owner this weapon is turned on; 6FE819 clears it as the weapon is
	/// made) and the frame it was set: 757060 writes the current weapon's, 75A460 lets go the one entering Ready, 75A5D0 reads the firing one,
	/// 7AB430 -> 78B9B0 clears every weapon's of its slots naming the armor (WeaponSet::ra3ClearMarks)
	ObjectID ra3MarkTo(UnsignedInt *frame) const { if (frame) *frame = m_ra3MarkFrame; return m_ra3MarkTo; }
	void ra3MarkSet(ObjectID armor, UnsignedInt frame) { m_ra3MarkTo = armor; m_ra3MarkFrame = frame; }
	/// (E253, MAGNET_MARK_WEAPON) the mark saved and loaded (7911D0 saves +0x3C with 545BE0, E2): by WeaponSet::xfer's version 4
	void ra3XferMark(Xfer *xfer);
	/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, 7AD200's order, E2) ra3InterleavePickOn
	/// and GGC_RA3_INTERLEAVE_PICK_AFTER_OLD not 1 (WeaponSet::ra3InterleaveRepick)
	static Bool ra3InterleavePickAfterOn();
	static Bool ra3ToggleReloadOn();	///< (E145 12-04) rules 4 unless GGC_RA3_TOGGLE_RELOAD_OLD=1 (BHR-1)
	/// OpenCNC (E145 12-04; TEST-ONLY: the scenario runner's "loadclips" command, RA3Game.cpp, its only caller; never a replay's, a
	/// game's, an AI's or a network game's) on: ra3StartNew loads at once (as before WPN-3) every weapon made from now on
	static void ra3SetScenarioLoadedClips(Bool on);
	/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-1; 759DF0 E1 + E2, R44C-18: each frame) TRUE when this weapon gets no
	/// fire request now: a Red Alert 3 object's, its template without CanFireWhileMoving and MeleeWeapon, the unit moving
	/// (RA3Push::stillMoving with lv1: only turning is not moving). GGC_RA3_FIREMOVE_OLD=1: never
	Bool ra3MoveGateBlocks(const Object *owner) const;
	static Bool ra3FireMoveOn();	///< (E145 12-04) rules 4 unless GGC_RA3_FIREMOVE_OLD=1 (WPN-1)
	/// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME: R48A-20 78B5F0, E1; R48T-16, E3) TRUE when no fire request is noted for
	/// this weapon now: its owner's own, in a weapon set with AllowInterleavedFiring, Red Alert 3's times, reloading (after its shot's
	/// Fire): 78B5F0 does not pick a weapon in its Reload, so 759DF0 is not asked. GGC_RA3_INTERLEAVE_NEXTFRAME_OLD=1: never
	Bool ra3InterleaveHolds(const Object *owner) const;
	/// (E201, INTERLEAVE_NEXTFRAME) TRUE when such a weapon, ready, has a request new this frame (none the frame before): its Ready sees
	/// it the next frame (7AD200 sets the request after the machines), so no shot now. Call after ra3NoteRequest
	Bool ra3InterleaveFresh(const Object *owner) const;
	/// OpenCNC (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: R48A-21 79BDE0, E1) TRUE: the firing model condition after the shot (the
	/// shot's launch bones in the state before it). A Red Alert 3 object of rules 4, GGC_RA3_FIRE_MC_AFTER_OLD not 1
	static Bool ra3FireMcAfter(const Object *owner);
	/// (E201, WEAPON_STATE_MC) the frame its last shot's FiringDuration ends (its Fire state: now before it)
	UnsignedInt ra3FireUntil() const { return m_ra3FireUntil; }
	/// OpenCNC (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8: 6DED70, atk20.c E1: the weapon's machine state) the original's
	/// machine state of this weapon now: 2 its Fire, 1 its PreFire (its aiming over, its shot not fired yet: still 1, the original goes
	/// 1 -> 2), 3 CoolDown, 5 Reload, 4 out of ammo for good (ra3RestsOutOfAmmo), else 0 Ready. Read without getStatus()'s write of m_status
	/// (Weapon::crc reads it)
	Int ra3MachineStateNow() const;
	/// (E240, WEAPON_STATE_OOA: R50-38 = R50A-24, 75A5AE, E2) 75A540 leaves it in 4 (713310(4)): a clip, no round left, AutoReloadsClip not
	/// AUTO (the template's +0xB8 not 0: NONE, RETURN_TO_BASE); an AUTO one goes on to its Reload at once
	Bool ra3RestsOutOfAmmo() const { return m_template->getClipSize() > 0 && m_ammoInClip == 0 && !m_template->getAutoReloadsClip(); }
	/// (E240, AMMO_PICK: R49A-24, 79B8D0 79BA6E-79BA93, E2) the weapon choice leaves it out: out of ammo, not AUTO, its last shot's Fire over
	/// (getStatus() read as before)
	Bool ra3PickSkipsEmpty() const;
	static Bool ra3WeaponStateOoaOn();	///< (E240) rules 4 unless GGC_RA3_WEAPON_STATE_OOA_OLD=1 (Object.cpp ra3WeaponStateOf)
	static Bool ra3AmmoPickOn();	///< (E240) rules 4 unless GGC_RA3_AMMO_PICK_OLD=1 (WeaponSet::ra3ChooseInGroup)
	/// (E240) a Red Alert 3 game of rules 4, GGC_RA3_INTERLEAVE_PICK_OLD and GGC_RA3_INTERLEAVE_NEXTFRAME_OLD not 1 (WeaponSet::ra3InterleavePick)
	static Bool ra3InterleavePickOn();
	/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2; 747810, E1) the contact point on victim chosen now (a logic
	/// random number for a structure / IMMOBILE / one with points: ra3PickContactPoint) and kept for it; called at the times its
	/// ReAcquireDetailType says (and on another target, all of them). GGC_RA3_REACQUIRE_OLD=1: nothing (the projectile chooses)
	void ra3Reacquire(const Object *source, const Object *victim);
	/// the kept point for victim (FALSE: none kept for it: the projectile chooses as before)
	Bool ra3TakeAim(const Object *victim, Coord3D &local, Bool &fixed) const;
	/// the weapon whose shot is being fired now (its projectile takes its kept point), else null
	static const Weapon *ra3FiringNow();
	static Bool ra3ReacquireOn();	///< (E145 12-04) rules 4 unless GGC_RA3_REACQUIRE_OLD=1 (WPN-2)
	/// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b E203-TW1: r47_result_A-cont 5-1 / 5-3 (c), E1 + E2) a temporary weapon (made
	/// and fired once, then deleted: WeaponStore::createAndFireTempWeapon / createAndForceFireTempWeapon, FireWeaponWhenDead's own one) and
	/// a projectile's detonation have no state machine in the original (only Weapon_alloc 6FE970's weapons have one: the weapon set's
	/// slots and StrafeAreaUpdate's), so they draw no FiringDuration / CoolDown / Reload (6F8FE0 is the four states' enters'). A Red
	/// Alert 3 game of rules 4 unless GGC_RA3_TEMP_WEAPON_DRAWS_OLD=1
	static Bool ra3TempDrawsOn();
	/// (E222, TW1) marks this weapon temporary (its maker deletes it after its shot); read only with ra3TempDrawsOn / ra3ReacquireTempOn
	void ra3SetTemp() { m_ra3Temp = TRUE; }
	/// (E222, R50-28 (1)) marks this temporary weapon an ability's (7CBA60's: its one contact point at its victim); read only with
	/// ra3ReacquireTempOn
	void ra3SetAbility() { m_ra3Ability = TRUE; }
	/// (E222, TW1) this shot (a temporary weapon's or a detonation's, Red Alert 3's times, a Red Alert 3 source) draws nothing
	Bool ra3TempNoDraws( const Object *source, Bool detonation ) const;
	/// OpenCNC (rules 4, E222 12-12, 10'-b R47B-17: r47_result_B Q6, 75A070 / 75A4C0 / 75A540, E1; R50-28 (2), E1 + E2) a Red Alert 3 game
	/// with ra3ReacquireOn unless GGC_RA3_REACQUIRE_ORDER_OLD=1
	static Bool ra3ReacquireOrderOn();
	/// OpenCNC (rules 4, E222 12-12, 10'-b R47B-17's temporary half; R50-28 (1): 747810's 9 callers are the states' and the abilities'
	/// 7CBA60 / 7A7690, E2) a Red Alert 3 game with ra3ReacquireOn unless GGC_RA3_REACQUIRE_TEMP_OLD=1: a temporary weapon chooses no
	/// contact point, but an ability's its one at its victim
	static Bool ra3ReacquireTempOn();
	/// OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 TEMP_AIM_BASE: R51-12 = R51B-40 / -41) a temporary weapon (not an ability's)
	/// with ra3ReacquireTempOn, GGC_RA3_TEMP_AIM_BASE_OLD not 1: its projectile at an object aims at the victim's position (its base point),
	/// no contact point drawn (DumbProjectileBehavior::projectileFireAtObjectOrPosition)
	Bool ra3AimsAtBase() const;
	/// OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 SHOT_NORANGE: R51-06 = R51B-9 / -10 / -13) a Red Alert 3 game of rules 4,
	/// GGC_RA3_SHOT_NORANGE_OLD not 1: no shot asks the range (privateFireWeapon)
	static Bool ra3ShotNoRangeOn();
	static void ra3KeepRange( Int delta );	///< (E251, SHOT_NORANGE) RA3KeepRangeScope's count
	/// (E251, SHOT_NORANGE) while one made with TRUE lives, a shot asks the range as the HEAD's did: a special case's own switch =1
	/// (GGC_RA3_BLINDFIRE_NORANGE_OLD: TurretAI's BlindFire shot; GGC_RA3_STRAFE_FIRE_FRAME_OLD: StrafeAreaUpdate's shot)
	class RA3KeepRangeScope
	{
	public:
		explicit RA3KeepRangeScope( Bool on ) : m_on( on ) { if ( m_on ) ra3KeepRange( 1 ); }
		~RA3KeepRangeScope() { if ( m_on ) ra3KeepRange( -1 ); }
	private:
		Bool m_on;
	};
	/// (E222, R47B-17) 75A070's part, from the owner's AI update after its machine (STAND-IN for the weapon set's update start, phase 2):
	/// the owner's target (AIUpdateInterface::ra3SyncTarget) not the one the cache holds -> an object: each weapon's contact point chosen
	/// again (ra3Reacquire), none / a point: the kept point dropped. Not while disabled by more than HELD
	static void ra3ReacquireStep( Object *owner );
	/// (E222, R47B-17) at its Fire's end (ra3EnterAfterFire, before the next state's draw): POST_FIRE (75A4C0), PER_CLIP with no rounds
	/// (75A540), at the shot's victim still there and not lost
	void ra3ReacquireAtFireEnd( const Object *owner );
	/// (E222, R50-28 (2): the cache is the slot's, its weapons kept across the weapon sets) the cache read / put: WeaponSet::updateWeaponSet
	/// carries it to the new weapons
	void ra3GetSetCache( Int &kind, ObjectID &id, Coord3D &pos ) const { kind = m_ra3SetKind; id = m_ra3SetID; pos = m_ra3SetPos; }
	void ra3PutSetCache( Int kind, ObjectID id, const Coord3D &pos ) { m_ra3SetKind = kind; m_ra3SetID = id; m_ra3SetPos = pos; }
	/// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; R45C-4 / R45C-5) the damage multiplier of the shot being fired
	/// now (1 but in privateFireWeapon: a premature discharge's PreFire progress, an overcharge's charge); DamageEffect::deal
	static Real ra3FireScalarNow();
	/// a premature discharge's PreFire progress (RA3PrematureDischargeUpdate, then PREEMPT_PRE_ATTACK on its owner)
	void ra3SetPreProgress(Real progress) { m_ra3PreProgress = progress; }
	static Bool ra3ChargeOn();	///< (E145 12-04) rules 4 unless GGC_RA3_CHARGE_WEAPON_OLD=1 (BHR-2)
	static Bool ra3ChargeScalarOn();	///< (E145 12-04) rules 4 unless GGC_RA3_CHARGE_SCALAR_OLD=1 (BHR-2)
	/// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: R47A-1..5, 7C475D / 75A070 / 759DFA / 6F9110, E1 + E2; R47T-5..7, R48T-13 /
	/// R48T-14, E3) the coil's misfire, second half: rules 4 unless GGC_RA3_WEAPON_TARGETSYNC_OLD=1
	static Bool ra3TargetSyncOn();
	/// (E202) the notify tail's write (7C475D: +0x5C = -1): this weapon has lost its target. Its slot's cache (STAND-IN: kept with the
	/// weapon; the owner's AI target before the tail clears it) taken unless lost already (the weapon set has not run since). =1: nothing
	void ra3MarkTargetLost(const Object *owner);
	/// (E202) TRUE: lost (759DFA: no fire request, so no PreFire and no shot); only ever TRUE with the switch on
	Bool ra3TargetLost() const { return m_ra3TargetLost; }
	void ra3ClearTargetLost() { m_ra3TargetLost = FALSE; }
	/// (E202) 75A070 + 6F9110 for the owner's lost weapons, from its AI update after its machine (STAND-IN for the weapon set's own
	/// update), not while it is disabled by more than HELD (the weapon set's mask 0x8): its target not the cache's -> found again;
	/// the same -> a PreFire under way ends (ra3CancelPreFire). TRUE: one still lost (its AI kept awake)
	static Bool ra3TargetSyncStep(Object *owner);
	/// (E202) 75A070 at a fire request's own target (weaponSetFireNow: the victim, else the point): not the cache's -> found again
	void ra3SyncAt(const Object *owner, const Object *victim, const Coord3D *pos);
	/// (E202) 6F9100's -2: the PreFire over now, back to Ready, to aim again; its IS_FIRING_WEAPON off with PREFIRE_STATUS
	void ra3CancelPreFire(const Object *owner);
	/// OpenCNC (rules 4, E202 12-07, 8b-3 PREFIRE_STATUS: R47A-15 7424D0, E1) a PreFire cut short: the owner's IS_FIRING_WEAPON that it
	/// put on off now (AIUpdateInterface::ra3EndPreFireFiring); nothing with GGC_RA3_PREFIRE_STATUS_OLD=1 or GGC_RA3_FIRING_STATUS_OLD=1
	void ra3PreFireCut(const Object *owner);
	/// OpenCNC (rules 4, E221 12-12, the third cycle's 10'-a COIL-PT-1: DEFERRED 3992, R48T-14 t48t coil 996 f9818 -> 9857, R50TA-18 t-2 / t-3,
	/// E3) rules 4 unless GGC_RA3_POINT_PREFIRE_OLD=1: the weapon set's request at a point begins a PreFire as at an object (weaponSetFireNow)
	static Bool ra3PointPreFireOn();
	/// RAU 1.0 E2 (0x007BE5C0 -> 0x007B5FA0): Uprising ground-position PreFire + PreAttackWeapon (gated off by GGC_RAU_COMPAT_OLD / GGC_RAU_WEAPON_MISC_OLD)
	Bool rauPointPreFireOn() const;
	/// OpenCNC (rules 4, E275 12-18, PREATTACK_WEAPON: WPN-8 / WC16-9, 7AD3E0 -> 79FAC0, E1 + E2) Uprising's above, or Red Alert 3 rules 4 with GGC_RA3_PREATTACK_WEAPON_OLD not 1
	Bool ra3PreAttackWeaponOn() const;
	/// (E221, COIL-PT-1) ra3WantsPreFire for a point (no victim): PER_SHOT / PER_CLIP as at an object; PER_TARGET: another point = another
	/// target (ra3AimedAtPoint, an exact compare: R50D-59, 6F8A80, E2); PER_POSITION none
	Bool ra3WantsPreFireAt( const Coord3D *pos, const Object *source = nullptr ) const;
	/// (E221, COIL-PT-1) ra3PreFireRequestMatured for a point (the request the frame before)
	Bool ra3PreFireRequestMaturedAt( const Object *source, const Coord3D *pos );
	/// (E221, COIL-PT-1) preFireWeapon for a point: its PreAttackDelay drawn as at an object, the point aimed at kept (ra3AimAtPoint)
	void preFireWeaponAt( const Object *source, const Coord3D *pos );
	/// (E221, COIL-PT-1) the point it aimed at last (preFireWeaponAt) is this one (no shot at an object since; clearRA3Aim clears it)
	Bool ra3AimedAtPoint( const Coord3D *pos ) const;
	/// (E221, COIL-PT-1) aimed at this point: another than the last, none at it yet (m_ra3ShotsAtAimed 0); no object aimed at
	void ra3AimAtPoint( const Coord3D &pos );
	/// OpenCNC (rules 4, E221 12-12, 10'-a LOS-10-1 (b): R49-19 (b) / R49-15 (4), E1 + E2; R50T-22 t50e R-c, E3) rules 4 unless
	/// GGC_RA3_LOS_PREFIRE_CANCEL_OLD=1
	static Bool ra3LosPreFireCancelOn();
	/// (E221, LOS-10-1 (b)) the view refused this frame's request (losShotBlocks) while its PreFire is under way: marked for the next weapon
	/// step (ra3PreFireStep); its owner's AI woken
	void ra3NoteLosRefused( const Object *owner ) const;
	/// OpenCNC (rules 4, E221 12-12, 10'-a PREFIRE_ABORT: R49B-11 / R49-15 (4) 6F9100, E1 + E2; R50TA-2 t50a f-4, R50T-22 t50e R-c, E3) rules
	/// 4 unless GGC_RA3_PREFIRE_ABORT_OLD=1
	static Bool ra3PreFireAbortOn();
	/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14 / -15, E3 + E1) rules 4 with PREFIRE_ABORT's new
	/// way, unless GGC_RA3_PREFIRE_CMD_CLEAR_OLD=1: a command that clears the AI's target ends the weapon set's own PreFire at an object
	/// in its frame, unless the chooser's scan gives the same object back (AIUpdateInterface::ra3OrderClearedFor; ra3PreFireStep)
	static Bool ra3PreFireCmdClearOn();
	/// (E221, PREFIRE_ABORT) a request noted (ra3NoteRequest) in frame f (the last two kept: m_ra3RequestFrame, m_ra3RequestBefore)
	Bool ra3RequestedAt( UnsignedInt f ) const;
	/// (E221, PREFIRE_ABORT) a PreFire of more than 0 frames begun and neither fired nor ended (Red Alert 3's times)
	Bool ra3PreFireUnderWay() const;
	/// (E221, PREFIRE_ABORT) its PreFire due now with the request of the frame the weapon set last ran: the turret's / a neutral attack's FIRE
	/// fires it past its move gate (R50TA-2, f-4)
	Bool ra3PreFireDueNow( const Object *owner ) const;
	/// (E221, PREFIRE_ABORT) its PreFire was begun by the weapon set's request (weaponSetFireNow): the weapon step fires it when due
	void ra3MarkPreFireBySet() { m_ra3PreFireBySet = TRUE; }
	/// (E221, PREFIRE_ABORT / LOS_PREFIRE_CANCEL) the PreFire's own update (6F9100) for the owner's weapons, once a frame: from the fire round's
	/// start (STAND-IN for the weapon set's place in phase 2; without the round: the AI update's start). Not while the owner is disabled
	/// by more than HELD (the weapon set's mask 0x8: kept for when it runs). ABORT: no request in the frame the weapon set last ran or its
	/// target gone -> the PreFire ends; due with both -> the weapon set's own PreFire fires now (f-4). LOS only: one marked in an earlier
	/// frame with no request since ends
	/// (E260 12-14, the 51st round's: R51-38 = R51D-1, 6F9100 tests the latch (+0x60, +0x5C) before the due frame; R51-39 = R51D-3, the
	/// latch's writers counted and 7AE860 (a disable) not one of them, E2: "due with its request: fired" E1 -> E2, and the latch kept
	/// through a disable (E221-PA-LATCH) E2, both as ours: made final)
	static void ra3PreFireStep( Object *owner );
	/// (E221) one of the owner's weapons has a PreFire under way (ABORT) or is marked (LOS): its AI kept awake, queued for the round
	static Bool ra3PreFirePending( const Object *owner );
	/// (E221, PREFIRE_ABORT) the target its PreFire is for: 0 none (the object gone), 1 the object, 2 the point (*pos), 3 a PreFire the
	/// turret's / a neutral FIRE began (its own state's)
	Int ra3AimedTargetFor( Object *owner, Object *&victim, Coord3D &pos ) const;
	/// (E221, PREFIRE_ABORT; R49B-11: 75A070 clears every weapon's request latch when the target changes, E1 + E2) the weapon set's request
	/// at another target than its PreFire's (weaponSetFireNow): that PreFire ends now
	void ra3PreFireRetarget( const Object *owner, const Object *victim, const Coord3D *pos );
	static Bool ra3PrefireStatusOn();	///< (E202, PREFIRE_STATUS: R47A-15) rules 4, FIRING_STATUS on, unless GGC_RA3_PREFIRE_STATUS_OLD=1
	static Bool ra3PreAttackRofOn();	///< (E202, PREATTACK_ROF: R47A-14) rules 4 unless GGC_RA3_PREATTACK_ROF_OLD=1
	/// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18, r47_result_A-cont 5-1 / 5-6 W-c; 79BDE0 draws the FiringDuration
	/// (6F8FE0) before its shot, 742510 leaves the Fire at its start + FiringDuration, 7136A0 / 7BDF60 draw the CoolDown / Reload as they
	/// are entered then, E1 + E2; R47T3-11: the Reload's time set at the shot + FiringDuration, E3) rules 4 unless
	/// GGC_RA3_WEAPON_DRAW_ENTER_OLD=1
	static Bool ra3DrawEnterOn();
	/// (E203, 8c RELOAD_STOPS: WPN-11 / R44C-18, 742510, E1) rules 4, WEAPON_DRAW_ENTER on, unless GGC_RA3_RELOAD_STOPS_OLD=1
	static Bool ra3ReloadStopsOn();
	/// (E203, 8c TOGGLE_FIRE_CUT: R47T-19, E3 + E1) rules 4 unless GGC_RA3_TOGGLE_FIRE_CUT_OLD=1
	static Bool ra3ToggleFireCutOn();
	/// (E203, WEAPON_DRAW_ENTER) the first frame one of the owner's own weapons' shot's Fire ends, its next state not entered yet (0:
	/// none); only ever not 0 with the switch on
	static UnsignedInt ra3EnterPending(const Object *owner);
	/// (E203, WEAPON_DRAW_ENTER) the owner's own weapons whose shot's Fire is over now enter their next state (ra3EnterAfterFire), in
	/// slot order: from the fire round's first step (AIUpdateInterface::ra3RunFireRound; without the round, its AI update before the
	/// machine)
	static void ra3EnterStep(Object *owner);
	/// (E203, WEAPON_DRAW_ENTER) 742510's exit: no rounds left -> OutOfAmmo (75A540), with AutoReloadsClip the Reload (7BDF60: its draw
	/// now); rounds left -> the CoolDown (7136A0: its draw now); with RELOAD_STOPS and no fire request (ra3RequestHeld) the Reload when
	/// RELOAD_WHEN_ATTACK_STOPS (a clip), else Ready (no draw)
	void ra3EnterAfterFire(const Object *owner);
	/// (E203, RELOAD_STOPS) 742510's +0x60, the fire request of the frame before: ra3NoteRequest then. STAND-IN: a turret's weapon whose
	/// turret still has a living target object; a weapon not the current one while its owner attacks (fireIndependentWeapons notes none)
	Bool ra3RequestHeld(const Object *owner) const;
	/// (E203, TOGGLE_BIRTH_RELOAD) the scenario runner's "loadclips" (TEST-ONLY) is on
	static Bool ra3ScenarioLoadedClipsOn();

	WeaponStatus getStatus() const;

	/// Some AI needs to know when the soonest I can possibly next shoot.  Bonuses have been figured into this number already.
	UnsignedInt getPossibleNextShotFrame() const { return m_whenWeCanFireAgain; }
	UnsignedInt getPreAttackFinishedFrame() const { return m_whenPreAttackFinished; }
	/// OpenCNC (rules 4, E242 12-13, L8 MAGNET_STICKY) its last PreFire's whole length (m_ra3PreAttackTotal; 0: none): where that PreFire
	/// began (RA3MagneticEffectUpdate::ra3StickyReadyCheck)
	Int ra3PreAttackTotalNow() const { return m_ra3PreAttackTotal; }
	UnsignedInt getLastReloadStartedFrame() const { return m_whenLastReloadStarted; }
	Real getPercentReadyToFire() const;

	// do not ever use this unless you are weaponset.cpp
	void setPossibleNextShotFrame( UnsignedInt frameNum ) { m_whenWeCanFireAgain = frameNum; }
	void setPreAttackFinishedFrame( UnsignedInt frameNum ) { m_whenPreAttackFinished = frameNum; }
	void setLastReloadStartedFrame( UnsignedInt frameNum ) { m_whenLastReloadStarted = frameNum; }

	//Transfer the reload times and status from the passed in weapon.
	void transferNextShotStatsFrom( const Weapon &weapon );

	// we must pass the source object for these (and for ANY FUTURE ADDITIONS)
	// so that we can take the source's weapon bonuses, if any, into account.
	// Also note: you should RARELY need to call getAttackRange. If what you want is to
	// determine if you are within attack range, please call isWithinAttackRange instead.
	Real getAttackRange(const Object *source) const;

	// Returns the max distance between the centerpoints of source & victim	for victim to be in range.
	Real getAttackDistance(const Object *source, const Object *victim, const Coord3D* victimPos) const;

	void newProjectileFired( const Object *sourceObj, const Object *projectile, const Object *victimObj, const Coord3D *victimPos );///<I just made this projectile and may need to keep track of it

	Bool isLaser() const { return m_template->getLaserName().isNotEmpty(); }
	void createLaser( const Object *sourceObj, const Object *victimObj, const Coord3D *victimPos );

	const WeaponTemplate* getTemplate() const { return m_template; }
	WeaponSlotType getWeaponSlot() const { return m_wslot; }
	AsciiString getName() const { return m_template->getName(); }
	UnsignedInt getLastShotFrame() const { return m_lastFireFrame; }						///< frame a shot was last fired on
	/// OpenCNC (E192 12-07, FIRE_ROUND test aid; RA3Game.cpp's measure reads it) where its owner was at its last shot (privateFireWeapon)
	const Coord3D &ra3LastShotFrom() const { return m_ra3ShotFrom; }
	/// OpenCNC (Red Alert 3): this weapon has aimed (preFireWeapon) or fired at that object since it last aimed at or
	/// fired at another
	Bool hasRA3AimedAt( const Object *victim ) const;
	ObjectID ra3AimedTargetID() const { return m_ra3TargetLost ? INVALID_ID : m_ra3AimedAt; }
	Bool ra3AimedTargetPoint( Coord3D &outPos ) const { if ( !m_ra3AimedPointOn || m_ra3TargetLost ) return FALSE; outPos = m_ra3AimedPoint; return TRUE; }
	/// its aiming was cut short: it aims again (OpenCNC (rules 4, E221 12-12, 10'-a COIL-PT-1): at a point too, m_ra3AimedPointOn)
	void clearRA3Aim() { m_ra3AimedAt = INVALID_ID; m_ra3PreFired = FALSE; m_ra3AimedPointOn = FALSE; }
	Bool isRA3PreFired() const { return m_ra3PreFired; }	///< (S3-2) aimed, not fired yet (Red Alert 3's times only)
	/// OpenCNC (S3-2, IDA round 11 11.5): does the next shot at this victim aim first (the original's PreFire)? With Red
	/// Alert 3's times (WeaponTemplate::hasRA3Times): from Ready (an attack's first shot, a clip's first shot after its
	/// reload, a shot later than it could have been: the permission lapsed), and from CoolDown too when PER_SHOT;
	/// PER_ATTACK (the original's PER_TARGET, PER_POSITION) only at another target (our guess). Once for each shot. Without
	/// them: the first shot at another target, as before
	Bool ra3WantsPreFire( const Object *victim, const Object *source = nullptr ) const;
	static Bool ra3PreFirePerTargetSetOn();
	Int ra3ShotsAtTarget( const Object *victim, const Coord3D *pos ) const;
	/// OpenCNC (rules 4, round 24 D 24.7 (a) change 1, fa24 E1: 7AD200 gives a weapon's request (+96) after every weapon
	/// state machine of the slot has run, so Ready (75A460 / 6DC190) sees it, and goes to PreFire, the next frame): from
	/// READY, a shot that aims (ra3WantsPreFire) may begin its PreFire only when the request was there the frame before
	/// (ra3NoteRequest: each frame the aim / range test holds, whatever the weapon's state); so a request new this frame
	/// waits a frame, and a weapon back to Ready from its CoolDown / Reload with the request there all along (75A460:
	/// -(+96 != 0)) goes at once. TRUE always with GGC_RA3_PREFIRE_LATENCY_OLD=1, outside rules 4 or without Red Alert 3's
	/// times
	Bool ra3PreFireRequestMatured( const Object *source, const Object *victim );
	/// (rules 4, round 24 D (a)) 759DF0 held this frame (the request, +96): ra3PreFireRequestMatured's
	void ra3NoteRequest() const;
	/// OpenCNC (rules 4, E148 12-05, 4C AttackAssist: 7C4400 reads the weapon's request byte +0x60) the last frame of ra3NoteRequest
	UnsignedInt ra3RequestFrame() const { return m_ra3RequestFrame; }
	/// OpenCNC (IDA round 14, 14.2.1: 6FED50): a FinishAttackOnceStarted weapon finishing what it began: aiming (PreFire),
	/// aimed and not fired yet, or still in Fire (its FiringDuration after the shot). The unit's attack then stays at it
	/// though the target goes out of range, and waits for it when the target dies (AIStates)
	Bool ra3Finishing() const;
	/// OpenCNC (IDA round 14, 14.2.4: 7EE5B0): the unit left its aiming (to move, or its attack ended): its shots at the
	/// target so far no longer spare a PER_TARGET weapon's aiming
	void ra3LeftAim() { m_ra3ShotsAtAimed = 0; }
	/// OpenCNC (S3-2): the aiming's whole length (RA3PrematureDischargeUpdate): the one drawn with Red Alert 3's times
	Int getRA3PreAttackTotal( const Object *source, const Object *victim ) const;
	// If we are "reloading", then m_ammoInClip is a lie.  It will say full.
	UnsignedInt getRemainingAmmo() const { return (getStatus() == RELOADING_CLIP) ? 0 : m_ammoInClip; }
	/// OpenCNC (E193 12-07, the interface package: the HUD's ammo rows / panel) getRemainingAmmo() as of frame `now`, without
	/// getStatus()'s write of m_status (a mutable member Weapon::crc reads): the client never changes the logic's state. Same answer:
	/// before the pre-attack's end or from the next shot's frame on, getStatus() is never RELOADING_CLIP; between, it is m_status
	UnsignedInt ra3ShownAmmo(UnsignedInt now) const
	{
		if (now < m_whenPreAttackFinished || now >= m_whenWeCanFireAgain)
			return m_ammoInClip;
		return m_status == RELOADING_CLIP ? 0 : m_ammoInClip;
	}
	WeaponReloadType getReloadType() const { return m_template->getReloadType(); }
	Bool getAutoReloadsClip() const { return m_template->getAutoReloadsClip(); }
	Real getAimDelta() const { return m_template->getAimDelta(); }
	Real getScatterRadius() const { return m_template->getScatterRadius(); }
	Real getScatterTargetScalar() const { return m_template->getScatterTargetScalar(); }
	Int getAntiMask() const { return m_template->getAntiMask(); }
	Int getForbiddenAntiMask() const { return m_template->getForbiddenAntiMask(); }
	Bool isCapableOfFollowingWaypoint() const { return m_template->isCapableOfFollowingWaypoint(); }
	Int getContinuousFireOneShotsNeeded() const { return m_template->getContinuousFireOneShotsNeeded(); }
	Int getContinuousFireTwoShotsNeeded() const { return m_template->getContinuousFireTwoShotsNeeded(); }
	UnsignedInt getContinuousFireCoastFrames() const { return m_template->getContinuousFireCoastFrames(); }
 	UnsignedInt getAutoReloadWhenIdleFrames() const { return m_template->getAutoReloadWhenIdleFrames(); }
	const AudioEventRTS& getFireSound() const { return m_template->getFireSound(); }
	UnsignedInt getFireSoundLoopTime() const { return m_template->getFireSoundLoopTime(); }
	/// OpenCNC (Red Alert 3, R5.12): its last shot was the first of a clip (FireSoundPerClip)
	Bool wasRA3FirstShotOfClip() const { return m_ra3FirstShotOfClip; }
	DamageType getDamageType() const { return m_template->getDamageType(); }
	DeathType getDeathType() const { return m_template->getDeathType(); }
	Real getContinueAttackRange() const { return m_template->getContinueAttackRange(); }
	Bool isShowsAmmoPips() const { return m_template->isShowsAmmoPips(); }
	Int getClipSize() const { return m_template->getClipSize(); }
	// Contact weapons (like car bombs) need to basically collide with their target.
	Bool isContactWeapon() const { return m_template->isContactWeapon(); }

	Int getClipReloadTime(const Object *source) const;

	Real getPrimaryDamageRadius(const Object *source) const;

	Int getPreAttackDelay( const Object *source, const Object *victim ) const;

	Bool isDamageWeapon() const;

	Bool isPitchLimited() const { return m_pitchLimited; }
	Bool isWithinTargetPitch(const Object *source, const Object *victim) const;

	//Leech range functionality simply means this weapon has unlimited range temporarily. How it works is if the
	//weapon template has the LeechRangeWeapon set, it means that once the unit has closed to standard weapon range
	//it fires the weapon, and will be able to hit the target even if it moves out of range! The unit will simply
	//stand there. This functionality is used by hack attacks.
	void setLeechRangeActive( Bool active ) { m_leechWeaponRangeActive = active; }
	Bool hasLeechRange() const { return m_leechWeaponRangeActive; }

	void setMaxShotCount(Int maxShots) { m_maxShotCount = maxShots; }
	Int getMaxShotCount() const { return m_maxShotCount; }

	Bool isClearFiringLineOfSightTerrain(const Object* source, const Object* victim) const;
	Bool isClearFiringLineOfSightTerrain(const Object* source, const Coord3D& victimPos) const;

	Bool isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Object* victim) const;
	Bool isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Coord3D& victimPos) const;

	static void calcProjectileLaunchPosition(
		const Object* launcher,
		WeaponSlotType wslot,
		Int specificBarrelToUse,
		Matrix3D& worldTransform,
		Coord3D& worldPos
	);

	static void positionProjectileForLaunch(
		Object* projectile,
		const Object *launcher,
		WeaponSlotType wslot,
		Int specificBarrelToUse
	);

	/**
		special purpose call for jets in airfields: directly set the ammoinclip to a certain
		percentage full (note that percent=1.0 is full, NOT percent=100.0!). this will end up
		with status as READY_TO_FIRE or OUT_OF_AMMO, but never RELOADING_CLIP!
	*/
	void setClipPercentFull(Real percent, Bool allowReduction);
	UnsignedInt getSuspendFXFrame() const { return m_suspendFXFrame; }

protected:

	Weapon(const WeaponTemplate* tmpl, WeaponSlotType wslot);

	// return true if we auto-reloaded our clip after firing.
	Bool privateFireWeapon(
		const Object *sourceObj,
		Object *victimObj,
		const Coord3D* victimPos,
		Bool isProjectileDetonation,
		Bool ignoreRanges,
		WeaponBonusConditionFlags extraBonusFlags,
		ObjectID* projectileID,
		Bool inflictDamage
	);
	Real estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos, Bool isForced = FALSE);
	void reloadWithBonus(const Object *source, const WeaponBonus& bonus, Bool loadInstantly);

	void processRequestAssistance( const Object *requestingObject, Object *victimObject ); ///< Weapons can call for extra attacks from nearby objects

	void getFiringLineOfSightOrigin(const Object* source, Coord3D& origin) const;

	void computeBonus(const Object *source, WeaponBonusConditionFlags extraBonusFlags, WeaponBonus& bonus) const;

	void rebuildScatterTargets();


private:
	const WeaponTemplate*			m_template;									///< the kind of weapon this is
	WeaponSlotType						m_wslot;										///< are we primary, secondary, etc. weapon? (used for projectile placement on reload)
	mutable WeaponStatus			m_status;										///< weapon status
	UnsignedInt								m_ammoInClip;								///< how many shots left in current clip
	UnsignedInt								m_whenWeCanFireAgain;				///< the first frame the weapon can fire again
	UnsignedInt								m_whenPreAttackFinished;		///< the frame the pre attack will complete.
	UnsignedInt								m_whenLastReloadStarted;		///< the frame the current reload/between-shots began. (only valid if status is RELOADING_CLIP or BETWEEN_FIRING_SHOTS)
	UnsignedInt								m_lastFireFrame;						///< frame a shot was last fired on
	UnsignedInt								m_suspendFXFrame;						///< The fireFX can be suspended for any delay, in frames, then they will execute as normal
	ObjectID									m_projectileStreamID;				///< the object that is tracking our stream if we have one.  It can't go away without us.
	Int												m_maxShotCount;							///< used for limiting consecutive firing
	Int												m_curBarrel;								///< current barrel used for firing
	Int												m_numShotsForCurBarrel;			///< how many shots to fire from cur barrel before moving to next barrel
	std::vector<Int>					m_scatterTargetsUnused;			///< A running memory of which targets I've used, so I can shoot them all at random
	Bool											m_pitchLimited;
	Bool											m_leechWeaponRangeActive;		///< This weapon has unlimited range until attack state is aborted!
	ObjectID									m_ra3AimedAt;								///< OpenCNC (Red Alert 3): what this weapon last fired at; aiming once an attack (PER_ATTACK) is once for this weapon, not for the object's other weapons' shots at the same target
	Bool											m_ra3FirstShotOfClip;				///< OpenCNC (Red Alert 3, R5.12): the last shot was the first of a clip (sounds only: not saved)
	Bool											m_ra3PreFired = FALSE;			///< OpenCNC (S3-2): aimed for the next shot (ra3WantsPreFire; not saved: Red Alert 3 mode has no saved games yet)
	Int												m_ra3PreAttackTotal = 0;		///< OpenCNC (S3-2): getRA3PreAttackTotal
	mutable UnsignedInt				m_ra3RequestFrame = 0;			///< OpenCNC (rules 4, round 24 D (a)): the last frame of ra3NoteRequest (not saved)
	Bool m_ra3TargetLost = FALSE;	///< OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC) +0x5C = -1: ra3TargetLost (saved: Weapon 5)
	Int m_ra3SyncKind = 0;	///< (E202) its slot's cache while lost: 0 no target, 1 an object (m_ra3SyncID), 2 a point (m_ra3SyncPos)
	ObjectID m_ra3SyncID = INVALID_ID;	///< (E202) the cache's object
	Coord3D m_ra3SyncPos = { 0.0f, 0.0f, 0.0f };	///< (E202) the cache's point
	UnsignedInt m_ra3EnterDue = 0;	///< OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) its shot's Fire ends then: ra3EnterStep (saved: Weapon 6)
	ObjectID m_ra3MarkTo = INVALID_ID;    ///< OpenCNC (rules 4, E253 12-14, MAGNET_MARK_WEAPON) ra3MarkTo (saved: WeaponSet 4; not in the CRC)
	UnsignedInt m_ra3MarkFrame = 0;    ///< (E253) the frame it was set
	Coord3D m_ra3AimLocal;	///< (E145 12-04, WPN-2) ra3Reacquire's point in the victim's frame (valid with m_ra3AimValid; not saved)
	ObjectID m_ra3AimVictim = INVALID_ID;	///< (E145 12-04, WPN-2) whom it was chosen on (another: a new target)
	Bool m_ra3AimFixed = FALSE;	///< (E145 12-04, WPN-2) a structure's / IMMOBILE's (not followed)
	Bool m_ra3AimValid = FALSE;	///< (E145 12-04, WPN-2) a point kept
	Real m_ra3PreProgress = 1.0f;	///< (E145 12-04, BHR-2) ra3SetPreProgress (not saved)
	mutable UnsignedInt				m_ra3RequestBefore = 0;			///< OpenCNC (rules 4, round 24 D (a)): the one before it (not saved)
	Int												m_ra3FiringBeforeReload = 0;	///< OpenCNC (S3-2): the last shot's FiringDuration while privateFireWeapon reloads
	Int												m_ra3ShotsAtAimed = 0;			///< OpenCNC (IDA round 14): shots at m_ra3AimedAt since the unit began aiming (ra3LeftAim; not saved)
	UnsignedInt								m_ra3FireUntil = 0;					///< OpenCNC (IDA round 14): the frame its last shot's FiringDuration ends (ra3Finishing; not saved)
	Coord3D m_ra3ShotFrom = { 0.0f, 0.0f, 0.0f };	///< OpenCNC (E192 12-07, FIRE_ROUND test aid) ra3LastShotFrom (not saved, not in the CRC)
	Bool m_ra3Temp = FALSE;	///< OpenCNC (rules 4, E222 12-12, 10'-b TW1) a temporary weapon: ra3SetTemp (never saved: deleted after its shot)
	Bool m_ra3Ability = FALSE;	///< (E222, R50-28 (1)) an ability's temporary weapon: ra3SetAbility (never saved)
	Int m_ra3SetKind = 0;	///< (E222, R47B-17) the owner's target the cache holds: 0 none, 1 an object, 2 a point (not saved, as m_ra3Aim*)
	ObjectID m_ra3SetID = INVALID_ID;	///< (E222, R47B-17) that object
	Coord3D m_ra3SetPos = { 0.0f, 0.0f, 0.0f };	///< (E222, R47B-17) that point
	Bool m_ra3AimedPointOn = FALSE;	///< OpenCNC (rules 4, E221 12-12, 10'-a COIL-PT-1) it aimed at a point last: ra3AimedAtPoint (not saved)
	Coord3D m_ra3AimedPoint = { 0.0f, 0.0f, 0.0f };	///< (E221, COIL-PT-1) that point (not saved)
	mutable UnsignedInt m_ra3LosRefusedAt = 0;	///< OpenCNC (rules 4, E221 12-12, 10'-a LOS-10-1 (b)) ra3NoteLosRefused's frame, 0 none (not saved)
	Bool m_ra3PreFireBySet = FALSE;	///< OpenCNC (rules 4, E221 12-12, 10'-a PREFIRE_ABORT) ra3MarkPreFireBySet (not saved)
	UnsignedInt m_ra3PreFireStepAt = 0;	///< (E221, PREFIRE_ABORT) the last frame ra3PreFireStep looked at its PreFire (not saved)
	UnsignedInt m_ra3PreFireLatch = 0;	///< (E221, PREFIRE_ABORT) the frame whose request that step read (not saved)

	// setter function for status that should not be used outside this class
	void setStatus( WeaponStatus status) { m_status = status; }
};

//-------------------------------------------------------------------------------------------------
/**
	The "store" used to hold all the WeaponTemplates in existence. This is usually used when creating
	an Object, but can be used at any time after that. (It is explicitly
	OK to swap an Object's Weapon out at any given time.)
*/
//-------------------------------------------------------------------------------------------------
class WeaponStore : public SubsystemInterface
{
	friend class WeaponTemplate;

public:

	WeaponStore();
	virtual ~WeaponStore() override;

	virtual void init() override { };
	virtual void postProcessLoad() override;
	virtual void reset() override;
	virtual void update() override;

	/**
		Find the WeaponTemplate with the given name. If no such WeaponTemplate exists, return null.
	*/
	const WeaponTemplate *findWeaponTemplate(const AsciiString& name) const;
	const WeaponTemplate *findWeaponTemplate(const char* name) const;
	const WeaponTemplate *findWeaponTemplateByNameKey( NameKeyType key ) const { return findWeaponTemplatePrivate( key ); }

	// this dynamically allocates a new Weapon, which is owned (and must be freed!) by the caller.
	Weapon* allocateNewWeapon(const WeaponTemplate *tmpl, WeaponSlotType wslot) const
	{
		return newInstance(Weapon)(tmpl, wslot);	// my, that was easy
	}

	void createAndFireTempWeapon(const WeaponTemplate* w, const Object *source, const Coord3D* pos);
	void createAndFireTempWeapon(const WeaponTemplate* w, const Object *source, Object *target);
	/// OpenCNC (Red Alert 3, R5.9): the same whatever the ranges (Weapon::forceFireWeaponAt / forceFireWeapon)
	void createAndForceFireTempWeapon(const WeaponTemplate* w, const Object *source, Object *target);
	void createAndForceFireTempWeapon(const WeaponTemplate* w, const Object *source, const Coord3D* pos);

	void handleProjectileDetonation( const WeaponTemplate* w, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage = TRUE );

	static void parseWeaponTemplateDefinition(INI* ini);
	void bindFromSageBinary(const Sage::BinaryWeaponItem &item);

	/// a weapon's damage (its effects) at a place on a later frame (OpenCNC: public for the Delayed effect, WeaponEffect.h)
	void setDelayedDamage(const WeaponTemplate *weapon, const Coord3D* pos, UnsignedInt whichFrame, ObjectID sourceID, ObjectID victimID, const WeaponBonus& bonus);
	/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) the delayed damage just set, its victims fixed (the Delayed effect)
	void ra3FixLastDelayed(const std::vector<RA3FixedVictim> &fixed)
	{
		if (!m_weaponDDI.empty())
		{
			m_weaponDDI.back().m_ra3Fixed = fixed;
			m_weaponDDI.back().m_ra3HasFixed = TRUE;
		}
	}
	/// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE) the delayed damage just set has its records whole (the Delayed effect):
	/// delivered at F+T+1's segment 1 by ra3DeliverRecords, not by update
	void ra3MarkLastRecord();
	/// (E222, DELAY_RECORD: R49-14, 78E560 Object_onFrame at segment 1's end, E1 + E2; t50e LD, E3) the records due (their frame passed:
	/// F+T+1) delivered: GameLogic::update before the objects' frame start. STAND-IN: in the records' order, not the objects'
	void ra3DeliverRecords( UnsignedInt now );
	/// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b TW1) while one is alive the next weapon createAndFireTempWeapon /
	/// createAndForceFireTempWeapon makes is a state weapon (StrafeAreaUpdate's: 6FE970 makes it in the original, it draws), that one only
	struct RA3StateWeaponScope
	{
		RA3StateWeaponScope();
		~RA3StateWeaponScope();
	};
	/// OpenCNC (rules 4, E222 12-12, 10'-b R50-28 (1)) while one is alive the next temporary weapon made is an ability's (7CBA60's: its one
	/// contact point at its victim), that one only
	struct RA3AbilityWeaponScope
	{
		RA3AbilityWeaponScope();
		~RA3AbilityWeaponScope();
	};
	/// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b E205-DDI; R50-36) a Red Alert 3 game of rules 4 unless GGC_RA3_DDI_SAVE_OLD=1:
	/// GameLogic's save version 12 with the delayed damage
	static Bool ra3DdiSaveOn();
	/// (E222, DDI) GameLogic::xfer's version: 12 when saving with ra3DdiSaveOn, when loading in a Red Alert 3 game; else base (10 / 11)
	static Int ra3GameLogicVersion( Xfer *xfer, Int base );
	/// (E222, DDI) the delayed damage (m_weaponDDI, its records) saved / loaded (appended), its own version 1
	void ra3XferDelayed( Xfer *xfer );
	/// (E222, DDI; TEST-ONLY: the scenario runner's "ddisave") the delayed damage written as ra3XferDelayed writes it and read back in
	/// place; TRUE: what was read writes the same bytes and the whole was read
	Bool ra3SaveRoundTrip( Int &before, Int &after );
	/// (E222, DDI) the delayed damage records now
	Int ra3DelayedCount() const { return (Int)m_weaponDDI.size(); }

protected:

	WeaponTemplate *findWeaponTemplatePrivate( NameKeyType key ) const;

	WeaponTemplate *newWeaponTemplate( AsciiString name );
	WeaponTemplate *newOverride( WeaponTemplate *weaponTemplate );

	void deleteAllDelayedDamage();
	void resetWeaponTemplates();

private:

	/**
		WeaponDelayedDamageInfo is a utility class used by the WeaponStore to keep track
		of what damage will need to be dealt in the future. It is never used for Projectile
		weaponry, but rather for weapons that do damage in the short-term future without
		instantiating full-fledged Objects as a bullet. (e.g., tank shells do this.)
	*/
	struct WeaponDelayedDamageInfo
	{
	public:
		const WeaponTemplate *m_delayedWeapon;			///< if delayed damage is pending, the weapon to deal the damage
		Coord3D m_delayDamagePos;										///< where to do the delay damage when it's time
		UnsignedInt m_delayDamageFrame;							///< frames we do the damage
		ObjectID m_delaySourceID;										///< who dealt the damage (by ID since it might be dead due to delay)
		ObjectID m_delayIntendedVictimID;						///< who the damage was intended for (or zero if no specific target)
		WeaponBonus m_bonus;												///< the weapon bonus to use
		/// OpenCNC (Red Alert 3, R11.2 (8)): fired at a projectile's end (RA3ProjectileEnd, WeaponEffect.h): its stored
		/// target and where it was, for the warheads when it lands
		Bool m_ra3End;
		ObjectID m_ra3StoredTarget;
		Coord3D m_ra3EndAt;
		Bool m_ra3Direct;		///< (rules 4, round 24 D (d)) RA3ProjectileEnd::m_direct
		std::vector<RA3FixedVictim> m_ra3Fixed;	///< OpenCNC (rules 4, E205 12-08, 8f-2: DELAY_VICTIMS) its victims, fixed at the hit
		Bool m_ra3HasFixed = FALSE;
		Bool m_ra3Record = FALSE;	///< OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE) delivered by ra3DeliverRecords (F+T+1)
		UnsignedInt m_ra3HitFrame = 0;	///< (E222, DELAY_RECORD) the hit's frame F
		Bool m_ra3Forced = FALSE;	///< (rules 4, GGC_RA3_FORCE_ATTACK_FRIEND_OLD: 0x790D80 -> 0x6FB7D0) force-attack flag at shot/detonation
	};

	std::vector<WeaponTemplate*> m_weaponTemplateVector;

	// TheSuperHackers @performance IamInnocent 01/01/2026 - Now additionally stores the same weapon templates in a hash map to optimize lookups by name key
	typedef std::hash_map<NameKeyType, WeaponTemplate*, rts::hash<NameKeyType>, rts::equal_to<NameKeyType>/**/> WeaponTemplateMap;
	WeaponTemplateMap m_weaponTemplateHashMap;

	std::list<WeaponDelayedDamageInfo> m_weaponDDI;
};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern WeaponStore *TheWeaponStore;
