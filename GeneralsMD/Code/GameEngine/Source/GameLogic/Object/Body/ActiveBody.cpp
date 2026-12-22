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

// FILE: ActiveBody.cpp ///////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Active bodies have health, they can die and are affected by health
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/BitFlagsIO.h"
#include "Common/CRCDebug.h"
#include "Common/DamageFX.h"
#include "Common/Player.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Armor.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Damage.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/ExperienceTracker.h"	// (rules 4, E151 12-05, R44A-22: the rubble's experience)
#include "GameLogic/Module/RA3AttributeModifierPool.h"	// (rules 4, E92 11-30, AM-19: ra3ArmorStep)
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/BridgeBehavior.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3Construction.h"	// OpenCNC (rules 4, E88 11-29, R41C-4) RA3Buildability::keepsClassifiedWhenDead
#include "Common/SageAssetManager.h"
#include "Common/SageXmlView.h"
#include "GameClient/FXList.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, S-C4) GGC_RA3_RETALIATE_OLD



#define YELLOW_DAMAGE_PERCENT (0.25f)

constexpr const UnsignedInt InvalidBodyTimestamp = ~0u; ///< damage or healing timestamp that has not been recorded yet

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
/** Body particle systems are particle systems that are automatically created and attached
	* to an object as the damage state changes for that object.  We keep a list of these
	* so that when we transition from one state to another we can kill any old particle
	* systems that we need to before we create new ones */
// ------------------------------------------------------------------------------------------------
class BodyParticleSystem : public MemoryPoolObject
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( BodyParticleSystem, "BodyParticleSystem" )

public:

	ParticleSystemID m_particleSystemID;		///< the particle system ID
	BodyParticleSystem *m_next;							///< next particle system in this body module

};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
BodyParticleSystem::~BodyParticleSystem()
{

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DAMAGE_STATE_PCT) a Red Alert 3 game of rules 4 with GGC_RA3_DAMAGE_STATE_PCT_OLD not 1
static Bool ra3DamageStatePctOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DAMAGE_STATE_PCT_OLD");
	return !(old != nullptr && old[0] == '1');
}

static BodyDamageType calcDamageState(Real health, Real maxHealth)
{
	if (!TheGlobalData)
		return BODY_PRISTINE;

	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DAMAGE_STATE_PCT; NBM-1 / GOC-2: 77DE00, ActiveBody's vt slot 27, E2) the
	// original's: health 0 -> RUBBLE; Really% x max >= health -> REALLYDAMAGED; Damaged% x max >= health -> DAMAGED; else PRISTINE (mulss,
	// comiss: single precision). The percentages are the body data's +0xC / +0x10 (MaxHealthDamagedPercentage 66.666666 /
	// MaxHealthReallyDamagedPercentage 33.333333, x 0.01f: 0x3F2AAAAA / 0x3EAAAAAA); no data writes them (E2, nbm_audit 3.1): constants
	// here. Exactly 2/3 of the health (300 of 450, 2000 of 3000): PRISTINE, ours before DAMAGED. GGC_RA3_DAMAGE_STATE_PCT_OLD=1: the
	// GameData thresholds by the ratio, as before
	if (ra3DamageStatePctOn())
	{
		const Real ra3Damaged = 0.66666663f, ra3Really = 0.33333331f;
		if (health <= 0.0f)
			return BODY_RUBBLE;
		if (ra3Really * maxHealth >= health)
			return BODY_REALLYDAMAGED;
		if (ra3Damaged * maxHealth >= health)
			return BODY_DAMAGED;
		return BODY_PRISTINE;
	}

	Real ratio = health / maxHealth;

	if (ratio > TheGlobalData->m_unitDamagedThresh)
	{
		return BODY_PRISTINE;
	}
	else if (ratio > TheGlobalData->m_unitReallyDamagedThresh)
	{
		return BODY_DAMAGED;
	}
	else if (ratio > 0.0f)
	{
		return BODY_REALLYDAMAGED;
	}
	else
	{
		return BODY_RUBBLE;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E138 12-01, NBM-2 / GOC-1: claude_docs/dmgpkg1_1201.md) the PropBody part on: a Red Alert 3 game under rules 4 and
	GGC_RA3_PROPBODY_OLD not 1 (an object's) / GGC_RA3_PROJ_BODY_OLD not 1 (a projectile's body) */
static Bool ra3PropBodyOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PROPBODY_OLD" );
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
static Bool ra3ProjBodyOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PROJ_BODY_OLD" );
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
/** OpenCNC (rules 4, E151 12-05, R44A-22: claude_docs/xppkg2_1205.md) a building turned to rubble starts its experience again (77DD90);
	GGC_RA3_VET_RUBBLE_RESET_OLD=1, or not a Red Alert 3 game under rules 4: kept, as before */
static Bool ra3RubbleResetOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_VET_RUBBLE_RESET_OLD" );
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
/** (7A32D0, E1 + E2) a Red Alert 3 PropBody leaves a hit without its kill flag alone (the original's interface slot 4: "if (+0x81)
	die; else nothing"): the data's RA3PropBody / RA3ProjectilePropBody, each with its switch */
static Bool ra3PropBodyIgnores( const ActiveBodyModuleData *d, const DamageInfo *damageInfo )
{
	if( damageInfo->in.m_kill )
		return FALSE;
	return ( d->m_ra3PropBody && ra3PropBodyOn() ) || ( d->m_ra3ProjPropBody && ra3ProjBodyOn() );
}

//-------------------------------------------------------------------------------------------------
ActiveBodyModuleData::ActiveBodyModuleData()
{
	m_maxHealth = 0;
	m_initialHealth = 0;
	m_subdualDamageCap = 0;
	m_subdualDamageHealRate = 0;
	m_subdualDamageHealAmount = 0;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBodyModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "MaxHealth",						INI::parseReal,						nullptr,		offsetof( ActiveBodyModuleData, m_maxHealth ) },
		{ "InitialHealth",				INI::parseReal,						nullptr,		offsetof( ActiveBodyModuleData, m_initialHealth ) },

		{ "SubdualDamageCap",					INI::parseReal,									nullptr,		offsetof( ActiveBodyModuleData, m_subdualDamageCap ) },
		{ "SubdualDamageHealRate",		INI::parseDurationUnsignedInt,	nullptr,		offsetof( ActiveBodyModuleData, m_subdualDamageHealRate ) },
		{ "SubdualDamageHealAmount",	INI::parseReal,									nullptr,		offsetof( ActiveBodyModuleData, m_subdualDamageHealAmount ) },
		// OpenCNC (rules 4, E138 12-01, NBM-2) the imported PropBody and a projectile's own health (read under rules 4 only)
		{ "RA3PropBody",					INI::parseBool,		nullptr,		offsetof( ActiveBodyModuleData, m_ra3PropBody ) },
		{ "RA3ProjectilePropBody",			INI::parseBool,		nullptr,		offsetof( ActiveBodyModuleData, m_ra3ProjPropBody ) },
		{ "RA3ProjectileMaxHealth",		INI::parseReal,		nullptr,		offsetof( ActiveBodyModuleData, m_ra3ProjMaxHealth ) },
		{ "RA3ProjectileInitialHealth",	INI::parseReal,		nullptr,		offsetof( ActiveBodyModuleData, m_ra3ProjInitialHealth ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ActiveBody::ActiveBody( Thing *thing, const ModuleData* moduleData ) :
	BodyModule(thing, moduleData),
	m_curDamageFX(nullptr),
	m_curArmorSet(nullptr),
	m_frontCrushed(false),
	m_backCrushed(false),
	m_lastDamageTimestamp(InvalidBodyTimestamp),// So we don't think we just got damaged on the first frame
	m_lastHealingTimestamp(InvalidBodyTimestamp),// So we don't think we just got healed on the first frame
	m_curDamageState(BODY_PRISTINE),
	m_nextDamageFXTime(0),
	m_lastDamageFXDone((DamageType)-1),
	m_lastDamageCleared(false),
	m_particleSystems(nullptr),
	m_currentSubdualDamage(0),
	m_indestructible(false)
{
	m_currentHealth = getActiveBodyModuleData()->m_initialHealth;
	m_prevHealth = getActiveBodyModuleData()->m_initialHealth;
	m_maxHealth = getActiveBodyModuleData()->m_maxHealth;
	m_initialHealth = getActiveBodyModuleData()->m_initialHealth;
	// OpenCNC (rules 4, E138 12-01, NBM-2 (b) / R34-20: ActiveBody_ctor 7934C0, E1; the data E3) a projectile's own health (its Red
	// Alert 3 ActiveBody's MaxHealth / InitialHealth: the Bullfrog's flak 400, the falling balloon bomb 1000); GGC_RA3_PROJ_BODY_OLD=1:
	// 100, as before
	if( getActiveBodyModuleData()->m_ra3ProjMaxHealth > 0.0f && ra3ProjBodyOn() )
	{
		m_maxHealth = getActiveBodyModuleData()->m_ra3ProjMaxHealth;
		m_initialHealth = getActiveBodyModuleData()->m_ra3ProjInitialHealth > 0.0f ? getActiveBodyModuleData()->m_ra3ProjInitialHealth : m_maxHealth;
		m_currentHealth = m_initialHealth;
		m_prevHealth = m_initialHealth;
	}
	m_ra3NextDamageFXFrame = 0;
	m_ra3LastDamageFXType = -1;

	// force an initially-valid armor setup
	validateArmorAndDamageFX();
	// start us in the right state
	setCorrectDamageState();

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ActiveBody::~ActiveBody()
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ActiveBody::onDelete()
{

	// delete all particle systems
	deleteAllParticleSystems();

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::setCorrectDamageState()
{
	m_curDamageState = calcDamageState(m_currentHealth, m_maxHealth);

	/// @todo srj -- bleah, this is an icky way to do it. oh well.
	if (m_curDamageState == BODY_RUBBLE && getObject()->isKindOf(KINDOF_STRUCTURE))
	{
		Real rubbleHeight = getObject()->getTemplate()->getStructureRubbleHeight();

		if (rubbleHeight <= 0.0f)
			rubbleHeight = TheGlobalData->m_defaultStructureRubbleHeight;

		/** @todo I had to change this to a Z only version to keep it from disappearing from the
			PartitionManager for a frame.  That didn't used to happen.
		*/
		getObject()->setGeometryInfoZ(rubbleHeight);

		// Have to tell pathfind as well, as rubble pathfinds differently.
		// OpenCNC (rules 4, E88 11-29, R41C-4; 79ECB0, E1) one of KEEP_CLASSIFIED_WHEN_DEAD (129) keeps its cells as they are until
		// it is deleted (GGC_RA3_KEEP_CLASSIFIED_OLD=1: re-classified as rubble, as before)
		if (!RA3Buildability::keepsClassifiedWhenDead(getObject()))
		{
			TheAI->pathfinder()->removeObjectFromPathfindMap(getObject());
			TheAI->pathfinder()->addObjectToPathfindMap(getObject());
		}


		// OpenCNC (rules 4, E151 12-05, R44A-22; 77DE00 -> 77E269 77DD90, E1 + E2; t24 E3) its experience starts again: 0, its scalar
		// 1.0, Rank 1 (ExperienceTracker::ra3ResetToRankOne), after the pathfinding's cells, before NO_COLLISIONS as the original.
		// GGC_RA3_VET_RUBBLE_RESET_OLD=1: kept, as before
		if (ra3RubbleResetOn())
			if (ExperienceTracker *xp = getObject()->getExperienceTracker())
				xp->ra3ResetToRankOne();

		// here we make sure nobody collides with us, ever again...			//Lorenzen
		//THis allows projectiles shot from infantry that are inside rubble to get out of said rubble safely
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );


	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::setDamageState( BodyDamageType newState )
{
	Real ratio = 1.0f;
	if( newState == BODY_PRISTINE )
	{
		ratio = 1.0f;
	}
	else if( newState == BODY_DAMAGED )
	{
		ratio = TheGlobalData->m_unitDamagedThresh;
	}
	else if( newState == BODY_REALLYDAMAGED )
	{
		ratio = TheGlobalData->m_unitReallyDamagedThresh;
	}
	else if( newState == BODY_RUBBLE )
	{
		ratio = 0.0f;
	}
	Real desiredHealth = m_maxHealth * ratio - 1;// -1 because < not <= in calcState
	desiredHealth = max( desiredHealth, 0.0f );
	internalChangeHealth( desiredHealth - m_currentHealth );
	setCorrectDamageState();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::validateArmorAndDamageFX() const
{
	const ArmorTemplateSet* set = getObject()->getTemplate()->findArmorTemplateSet(m_curArmorSetFlags);
	DEBUG_ASSERTCRASH(set, ("findArmorSet should never return null"));
	if (set && set != m_curArmorSet)
	{
		if (set->getArmorTemplate())
		{
			m_curArmor = TheArmorStore->makeArmor(set->getArmorTemplate());
		}
		else
		{
			m_curArmor.clear();
		}
		m_curDamageFX = set->getDamageFX();
		m_curArmorSet = set;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E95 11-30, the armor package: r42 result B part 2 six-3 A; claude_docs/armorpkg_1130.md) a part of it on: a
	Red Alert 3 game under rules 4 and its _OLD switch not 1 */
static Bool ra3ArmorPkgPart( const char *old )
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
/** (AR-1; R42B-24: 75BF70 / 6DCC10, E1 + E2) the source of a hit is in the air (the original's status 7 AIRBORNE_TARGET: the
	engine's or Red Alert 3's of that name): no side / rear scalar from it, the hit taken as from the front.
	GGC_RA3_ARMOR_AIRSRC_OLD=1: never, as before */
static Bool ra3AirSource( const Object *source )
{
	static const Int s_airborne = RA3WeaponStatuses::statusIndex( "AIRBORNE_TARGET" );
	return ra3ArmorPkgPart( GGC_LOGIC_ENV( "GGC_RA3_ARMOR_AIRSRC_OLD" ) ) &&
	      ( source->isAirborneTarget() || RA3WeaponStatuses::isOn( source, s_airborne ) );
}
/** (AR-3 / AR-6; R42B-25: 7D2310 / 764E20 / 764DD0 / 75BF70, E1 + E2) a heal is not scaled by the armor (75BF70 gives HEALING
	back as it is), and the guess is the original's (764DD0). GGC_RA3_HEAL_NOARMOR_OLD=1: as before */
static Bool ra3HealNoArmorOn()
{
	return ra3ArmorPkgPart( GGC_LOGIC_ENV( "GGC_RA3_HEAL_NOARMOR_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E92 11-30, the attribute modifier package D: AM-19 / AR-7 (b); R42B-9: 75BF70, E1 + E2; shared with the armor
	package, r42 result B part 2 six-3, which fills in its side scalar and its coefficients) the original's armor step, what a hit
	of `in` does to this body (estimate: for a guess, no side scalar and no ARMOR):
	  HEALING: the amount as it is (attemptHealing does its own)
	  times the armor's side / rear scalar from where the source is, before the coefficient as 6DCC10 has it; none from a
	  source in the air (the armor package, AR-1: ra3AirSource)
	  not UNRESISTABLE: an INVULNERABLE modifier with Red Alert 3's status 208 UNDER_IRON_CURTAIN on makes the amount 0.0001
	  (replaced); times the type's coefficient (adjustDamage: under rules 4 an imported armor's first entry of the type, its
	  value as the data holds it: the armor package, AR-4 / AR-2); not for a guess and
	  not FORCE: times the ARMOR fold (0 taken as 0.0001)
	So the Iron Curtain's target loses 0.0001 times its coefficient a hit, with all a hit brings (its attacker known, fought
	back, the AI told), and healing is not scaled by ARMOR. attemptDamage's unless GGC_RA3_ATTRMOD_ARMORSTEP_OLD=1 */
Real ActiveBody::ra3ArmorStep( const DamageInfoInput &in, Bool estimate ) const
{
	validateArmorAndDamageFX();
	if ( in.m_damageType == DAMAGE_HEALING )
		return in.m_amount;
	const Object *obj = getObject();
	Real x = in.m_amount;
	if ( !estimate && x > 0.0f )
		if ( const Object *source = TheGameLogic->findObjectByID( in.m_sourceID ) )
			// OpenCNC (rules 4, E95 11-30, the armor package: AR-1) none from a source in the air (GGC_RA3_ARMOR_AIRSRC_OLD=1: as
			// before)
			if ( !ra3AirSource( source ) )
				x *= m_curArmor.directionalScalar( *obj->getPosition(), obj->getOrientation(), *source->getPosition() );
	if ( in.m_damageType != DAMAGE_UNRESISTABLE )
	{
		const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of( obj );
		static const Int s_ironCurtain = RA3WeaponStatuses::statusIndex( "UNDER_IRON_CURTAIN" );
		if ( pool && pool->has( RA3AttributeModifierPool::INVULNERABLE ) && RA3WeaponStatuses::isOn( obj, s_ironCurtain ) )
			x = 0.0001f;
		const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *rauRadOld = GGC_LOGIC_ENV("GGC_RAU_RADIATION_ARMOR_OLD");
		Real radArmor = 1.0f;
		if ( in.m_damageType == DAMAGE_RADIATION && !(rauCompatOld && rauCompatOld[0] == '1') && !(rauRadOld && rauRadOld[0] == '1')
		     && pool && pool->fold( RA3AttributeModifierPool::RADIATION_ARMOR, radArmor ) )
			x = ( radArmor == 0.0f ? 0.0001f : radArmor ) * x;
		else
			x = m_curArmor.adjustDamage( in.m_damageType, x );
		Real armor = 1.0f;
		if ( !estimate && in.m_damageType != DAMAGE_RA3_FORCE && pool && pool->fold( RA3AttributeModifierPool::ARMOR, armor ) )
			x = ( armor == 0.0f ? 0.0001f : armor ) * x;
	}
	return x;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real ActiveBody::estimateDamage( DamageInfoInput& damageInfo ) const
{
	validateArmorAndDamageFX();

	// OpenCNC (Red Alert 3, bridges, commit 4): a bridge's shell, gatehouse or end cap with no centre piece left takes no
	// damage (its attackers hold their fire: test13's T10)
	if (RA3BridgeBuilderBehavior::takesNoDamage(getObject()))
		return 0.0f;

	//Subdual damage can't affect you if you can't be subdued
	if( IsSubdualDamage(damageInfo.m_damageType)  &&  !canBeSubdued() )
		return 0.0f;

	if( damageInfo.m_damageType == DAMAGE_KILL_GARRISONED )
	{
		ContainModuleInterface* contain = getObject()->getContain();
		if( contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks() )
			return 1.0f;
		else
			return 0.0f;
	}

	if( damageInfo.m_damageType == DAMAGE_SNIPER )
	{
		if( getObject()->isKindOf( KINDOF_STRUCTURE ) && getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		{
			//If we're a pathfinder shooting a stinger site under construction... don't. Special case code.
			return 0.0f;
		}
	}

	// OpenCNC (rules 4, E95 11-30, the armor package: AR-6; 764DD0, E1 + E2) the original's guess: a heal for one at full health
	// none, else the armor step for a guess (ra3ArmorStep: no side scalar, no ARMOR; the Iron Curtain's 0.0001 and the
	// coefficient as a hit's). GGC_RA3_HEAL_NOARMOR_OLD=1: the coefficient alone, as before
	if ( ra3HealNoArmorOn() )
	{
		if ( damageInfo.m_damageType == DAMAGE_HEALING && m_currentHealth >= m_maxHealth )
			return 0.0f;
		return ra3ArmorStep( damageInfo, TRUE );
	}
	Real amount = m_curArmor.adjustDamage(damageInfo.m_damageType, damageInfo.m_amount);

	return amount;
}

//-------------------------------------------------------------------------------------------------
/** (OpenCNC, Red Alert 3, R10.16) A hit's effects as the victim's DamageFX has them for the hit's DamageFXType (its
	* group of that type, else its DEFAULT one): MajorFX for at least its Amount of damage, MinorFX for less; RearFX from
	* behind, SideFX from a side, TopFX from above when it has them; the Veteran ones from a veteran (or better) shooter
	* when it has them. Not again within its ThrottleTime for the same type. Where the hit is: on the victim's side
	* towards the shooter, half its height up, turned towards the shooter. GGC_RA3_DAMAGEFX=1: each in the log */
//-------------------------------------------------------------------------------------------------
static void ra3DamageFX(UnsignedInt damageFX, Int fxType, Real amount, const Object *source, const Object *victim,
	UnsignedInt &nextFrame, Int &lastType, const Coord3D *fallbackHitPos = nullptr)
{
	if (!TheSageAssetManager || !TheRA3FXListPlayer || !victim)
		return;
	SageAssetManager *mgr = SageAssetManager::forEngineName(victim->getTemplate()->getName().str());
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const Sage::XmlView fx = Sage::XmlView::of(mgr->find(Sage::hash("DamageFX"), damageFX), *layout);
	if (!fx.valid())
		return;
	Sage::XmlView group, fallback;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int type = g.integer("Type");
		if (type == fxType && !group.valid())
			group = g;
		if (type == 0 && !fallback.valid())
			fallback = g;
	}
	if (!group.valid())
		group = fallback;
	if (!group.valid())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (fxType == lastType && now < nextFrame)
		return;
	lastType = fxType;
	nextFrame = now + (UnsignedInt)ceilf(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);

	// from where: in the victim's space
	const Coord3D *at = victim->getPosition();
	Real dx = 0, dy = 0, dz = 0;
	if (source && source != victim)
	{
		dx = source->getPosition()->x - at->x;
		dy = source->getPosition()->y - at->y;
		dz = source->getPosition()->z - at->z;
	}
	else if (fallbackHitPos)
	{
		// Shooter already died while projectile/delayed warhead was in flight: recover hit direction from impact HitScope.
		dx = fallbackHitPos->x - at->x;
		dy = fallbackHitPos->y - at->y;
		dz = fallbackHitPos->z - at->z;
	}
	const Real flat = sqrtf(dx * dx + dy * dy);
	const char *side = nullptr;
	if (flat > 0.01f)
	{
		const Real facing = victim->getOrientation();
		const Real ahead = (dx * DETMATH_cosf(facing) + dy * DETMATH_sinf(facing)) / flat;   // cos of the angle from the victim's front
		if (dz > flat)
			side = "TopFX";
		else if (ahead < -0.7071f)
			side = "RearFX";
		else if (ahead < 0.7071f)
			side = "SideFX";
	}
	const Bool veteran = source && source->getVeterancyLevel() >= LEVEL_VETERAN;
	auto pick = [&](const char *field) -> UnsignedInt
	{
		if (veteran)
		{
			const std::string v = std::string("Veteran") + field;
			if (const UnsignedInt id = group.id(v.c_str()))
				return id;
		}
		return group.id(field);
	};
	UnsignedInt id = side ? pick(side) : 0;
	const char *which = side;
	if (!id)
	{
		which = amount >= group.real("Amount") ? "MajorFX" : "MinorFX";
		id = pick(which);
	}
	static const Bool log = getenv("GGC_RA3_DAMAGEFX") != nullptr;
	if (log)
	{
		const Sage::Asset *list = TheSageAssetManager->find(Sage::hash("FXList"), id);
		fprintf(stderr, "[ra3damagefx] frame %u %s hit (type %d, %.0f) from %s: %s %s\n", now, victim->getTemplate()->getName().str(),
			(int)fxType, amount, source ? source->getTemplate()->getName().str() : "-", which, list ? list->instanceName() : "-");
		fflush(stderr);
	}
	if (!id)
		return;
	// on its outer surface towards the shooter, half its height up
	const GeometryInfo &geom = victim->getGeometryInfo();
	Coord3D pos = *at;
	Real angle = victim->getOrientation();
	const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
	const Bool exactSurface = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(hammerMgOld != nullptr && hammerMgOld[0] == '1');
	if (exactSurface)
		geom.getCenterPosition(*at, pos);
	else
		pos.z += geom.getMaxHeightAbovePosition() * 0.5f;
	if (flat > 0.01f)
	{
		const Real ux = dx / flat, uy = dy / flat;
		Real r = geom.getBoundingCircleRadius() * 0.6f;
		if (exactSurface)
		{
			if (geom.getGeomType() == GEOMETRY_BOX)
			{
				const Real c = Cos(victim->getOrientation()), sn = Sin(victim->getOrientation());
				const Real lx = fabsf(ux * c + uy * sn);
				const Real ly = fabsf(-ux * sn + uy * c);
				const Real tx = lx > 1e-4f ? geom.getMajorRadius() / lx : 1e9f;
				const Real ty = ly > 1e-4f ? geom.getMinorRadius() / ly : 1e9f;
				r = (tx < ty ? tx : ty) + 1.0f;
			}
			else
			{
				r = geom.getMajorRadius() + 1.0f;
			}
		}
		pos.x += ux * r;
		pos.y += uy * r;
		angle = DETMATH_atan2f(dy, dx);
	}
	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
	Coord3D fallbackTarget;
	const Coord3D *targetPtr = nullptr;
	if (!source && flat > 0.01f)
	{
		fallbackTarget.set(pos.x + (dx / flat) * 10.0f, pos.y + (dy / flat) * 10.0f, pos.z);
		targetPtr = &fallbackTarget;
	}
	TheRA3FXListPlayer(id, &pos, &mtx, victim, targetPtr, source);
}

//-------------------------------------------------------------------------------------------------
void ActiveBody::ra3PlayGroundDamageFX( Int fxType, Real amount, const Object *source, const Coord3D &pos )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GROUND_DAMAGE_FX_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return;
	if (!TheSageAssetManager || !TheRA3FXListPlayer || fxType < 0)
		return;
	SageAssetManager *mgr = source ? SageAssetManager::forEngineName(source->getTemplate()->getName().str()) : nullptr;
	if (!mgr)
		mgr = TheSageAssetManager;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const Sage::Asset *dfxAsset = mgr->find(Sage::hash("DamageFX"), Sage::hash("GroundDamageFX"));
	const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
	if (!dfxAsset && !(hammerMgOld != nullptr && hammerMgOld[0] == '1'))
	{
		// Retail DamageFXSettings.xml:6 maps GroundDamageFX="VehicleDamageFX" (no standalone "GroundDamageFX" asset exists)
		dfxAsset = mgr->find(Sage::hash("DamageFX"), Sage::hash("VehicleDamageFX"));
	}
	const Sage::XmlView fx = Sage::XmlView::of(dfxAsset, *layout);
	if (!fx.valid())
		return;
	Sage::XmlView group, fallback;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int type = g.integer("Type");
		if (type == fxType && !group.valid())
			group = g;
		if (type == 0 && !fallback.valid())
			fallback = g;
	}
	if (!group.valid())
		group = fallback;
	if (!group.valid())
		return;
	static UnsignedInt s_nextGroundFXFrame = 0;
	static Int s_lastGroundFXType = -1;
	static ObjectID s_lastGroundFXSource = INVALID_ID;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const ObjectID srcId = source ? source->getID() : INVALID_ID;
	if (fxType == s_lastGroundFXType && srcId == s_lastGroundFXSource && now < s_nextGroundFXFrame)
		return;
	s_lastGroundFXType = fxType;
	s_lastGroundFXSource = srcId;
	s_nextGroundFXFrame = now + (UnsignedInt)ceilf(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);

	const Bool veteran = source && source->getVeterancyLevel() >= LEVEL_VETERAN;
	auto pick = [&](const char *field) -> UnsignedInt
	{
		if (veteran)
		{
			const std::string v = std::string("Veteran") + field;
			if (const UnsignedInt id = group.id(v.c_str()))
				return id;
		}
		return group.id(field);
	};
	const char *which = amount >= group.real("Amount") ? "MajorFX" : "MinorFX";
	UnsignedInt id = pick(which);
	if (!id)
		id = pick(amount >= group.real("Amount") ? "MinorFX" : "MajorFX");
	if (!id)
		return;
	Real angle = 0.0f;
	if (source)
	{
		const Real dx = source->getPosition()->x - pos.x;
		const Real dy = source->getPosition()->y - pos.y;
		if (dx * dx + dy * dy > 0.0001f)
			angle = DETMATH_atan2f(dy, dx);
		else
			angle = source->getOrientation();
	}
	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
	TheRA3FXListPlayer(id, &pos, &mtx, nullptr, nullptr, source);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::doDamageFX( const DamageInfo *damageInfo )
{
	// (OpenCNC, Red Alert 3, R10.16) the DamageFX of its armor set (it has no engine DamageFX)
	if (TheGlobalData->m_ra3Only && damageInfo->in.m_ra3DamageFXType >= 0 && m_curArmorSet && m_curArmorSet->getRA3DamageFX())
	{
		Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		Coord3D hitPt;
		const Coord3D *fallbackHit = nullptr;
		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (!source && Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1') &&
		    RA3BuildingDestruction::HitScope::hitPointFor(damageInfo, hitPt))
		{
			fallbackHit = &hitPt;
		}
		ra3DamageFX(m_curArmorSet->getRA3DamageFX(), damageInfo->in.m_ra3DamageFXType, damageInfo->out.m_actualDamageDealt, source,
			getObject(), m_ra3NextDamageFXFrame, m_ra3LastDamageFXType, fallbackHit);
	}

	DamageType damageTypeToUse = damageInfo->in.m_damageType;
	if (damageInfo->in.m_damageFXOverride != DAMAGE_UNRESISTABLE )
	{
		// Just the visual aspect of damage can be overridden in some cases.
		// Unresistable is the default to mean no override, as we are out of bits.
		damageTypeToUse = damageInfo->in.m_damageFXOverride;
	}

	if (m_curDamageFX)
	{
		UnsignedInt now = TheGameLogic->getFrame();
		if (damageTypeToUse == m_lastDamageFXDone && m_nextDamageFXTime > now)
			return;
		Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);	// might be null, I guess
		m_lastDamageFXDone = damageTypeToUse;
		m_nextDamageFXTime = now + m_curDamageFX->getDamageFXThrottleTime(damageTypeToUse, source);
		m_curDamageFX->doDamageFX(damageTypeToUse, damageInfo->out.m_actualDamageDealt, source, getObject());
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, S-C4; IDA round 35 R35-26, claude_docs/r35_result_B.md: r30 pa30.c 7D2310 3238-3266, E1; asm
	7D30C0-7D3103 and 572280, E2) the original's retaliation instead of Generals' (the friends within
	RetaliateFriendsRadius, the human player only): under Pathfinder::ra3Rules4Game, unless GGC_RA3_RETALIATE_OLD=1 */
static Bool ra3RetaliateOn()
{
	if ( !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_RETALIATE_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

/** (S-C4) the end of the original's damage path: the unit hit fights back itself when its AI is idle (76C560: no state,
	or its state idle), its stance AGGRESSIVE (the stance module's +0x38 == 1), its attacker found (the damage's source)
	and attackable (83AEE0 with 0, 0: as getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, it, CMD_FROM_PLAYER ), 3 or 2:
	POSSIBLE or POSSIBLE_AFTER_MOVING): command 11 (572280), its shots not bounded (0x7FFFFFFF), source 0 (ours
	CMD_FROM_PLAYER, the same number), through 787500 and 6EFC50 (our Ra3DupOrderScope). Any player's unit (not the
	human's only); no friends called (the target chooser's SympathyRange is the original's help, S-C3); no distance bound.
	STAND-IN: a unit dead by this hit does not order (76C560 calls a dead owner idle; its order is not run here) */
static void ra3Retaliate( Object *obj, Object *damager )
{
	if ( damager == nullptr || obj->isEffectivelyDead() )
		return;
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || !ai->isIdle() )
		return;
	if ( !ai->ra3StancesApply() || ai->getRA3Stance() != AIUpdateInterface::RA3_STANCE_AGGRESSIVE )
		return;
	const CanAttackResult r = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, damager, CMD_FROM_PLAYER );
	if ( r != ATTACKRESULT_POSSIBLE && r != ATTACKRESULT_POSSIBLE_AFTER_MOVING )
		return;
	// (S-B3 B3-1) S-C4's retaliation through 787500 under S-B3's module switches: S-C4 went in first with its scope on,
	// so GGC_RA3_DUPCMD_MODULES_OLD=1 leaves it on (every S-B3 switch 1 = HEAD); only the DEBUG GGC_RA3_DUPCMD_MOD_RETAL_OLD=1
	// (the smoke's breakdown, not a switch of record) turns it off
	AIUpdateInterface::Ra3DupOrderScope ra3DupScope( !( GGC_LOGIC_ENV("GGC_RA3_DUPCMD_MOD_RETAL_OLD") &&
		GGC_LOGIC_ENV("GGC_RA3_DUPCMD_MOD_RETAL_OLD")[0] == '1' ) );
	ai->aiAttackObject( damager, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::attemptDamage( DamageInfo *damageInfo )
{
	validateArmorAndDamageFX();

	// sanity
	if( damageInfo == nullptr )
		return;

	if ( m_indestructible )
		return;

	// OpenCNC (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's shell, gatehouse or end cap (the original's
	// ManagerBody, ManagedImmortalBody; commit 4b: a centre piece's too, 7D3170): the hit goes to the bridge's parts, one
	// from each source a logic frame (RA3BridgeBuilderBehavior::passDamage)
	if (RA3BridgeBuilderBehavior::passDamage(getObject(), damageInfo))
		return;

	// initialize these, just in case we bail out early
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;

	// we cannot damage again objects that are already dead
	Object* obj = getObject();
	if( obj->isEffectivelyDead() )
		return;

	// OpenCNC (rules 4, E138 12-01, NBM-2 / GOC-1 / R44C-1: PropBody's body interface 7A32D0, E1 + E2) a Red Alert 3 PropBody (an
	// object's: GGC_RA3_PROPBODY_OLD; a projectile's: GGC_RA3_PROJ_BODY_OLD) takes nothing but a hit with its kill flag (Object::kill,
	// the vehicle-style crush, the topple: then the current health, below): no damage, no healing, nothing else of the body
	if( ra3PropBodyIgnores( getActiveBodyModuleData(), damageInfo ) )
	{
		damageInfo->out.m_noEffect = TRUE;
		return;
	}

	Object *damager = TheGameLogic->findObjectByID( damageInfo->in.m_sourceID );
	if( damager )
	{
		//Store the template so later if the attacking object dies, we use script conditions to look at the
		//damager's template inside evaluateTeamAttackedByType or evaluateNameAttackedByType.
		damageInfo->in.m_sourceTemplate = damager->getTemplate();
	}

	Bool alreadyHandled = FALSE;
	Bool allowModifier = TRUE;
	Real amount = m_curArmor.adjustDamage(damageInfo->in.m_damageType, damageInfo->in.m_amount);
	// Red Alert 3 armor: more damage from the side and from behind (engine armors have none)
	// OpenCNC (rules 4, E95 11-30, the armor package: AR-1; 75BF70) none from a source in the air (ra3AirSource;
	// GGC_RA3_ARMOR_AIRSRC_OLD=1: from it too, as before)
	if( damager && amount > 0.0f && damageInfo->in.m_damageType != DAMAGE_HEALING && !ra3AirSource( damager ) )
		amount *= m_curArmor.directionalScalar( *getObject()->getPosition(), getObject()->getOrientation(), *damager->getPosition() );
	// OpenCNC (rules 4, E92 11-30, AM-19 / AR-7 (b): 75BF70) the original's armor step instead (ra3ArmorStep: the side scalar, the
	// Iron Curtain's 0.0001, the type's coefficient, ARMOR). GGC_RA3_ATTRMOD_ARMORSTEP_OLD=1: the two above, as before
	if ( RA3AttributeModifierPool::armorStepOn() )
		amount = ra3ArmorStep( damageInfo->in, FALSE );

	switch( damageInfo->in.m_damageType )
	{
		case DAMAGE_HEALING:
		{
			if( !damageInfo->in.m_kill )
			{
				// Healing and Damage are separate, so this shouldn't happen
				attemptHealing( damageInfo );
			}
			return;
		}

		case DAMAGE_KILLPILOT:
		{
			// This type of damage doesn't actually damage the unit, but it does kill it's
			// pilot, in the case of a vehicle.
			if( obj->isKindOf( KINDOF_VEHICLE ) )
			{
				//Handle special case for combat bike. We actually will kill the bike by
				//forcing the rider to leave the bike. That way the bike will automatically
				//scuttle and be unusable.
				ContainModuleInterface *contain = obj->getContain();
				if( contain && contain->isRiderChangeContain() )
				{

					AIUpdateInterface *ai = obj->getAI();

					if( ai->isMoving() )
					{
						//Bike is moving, so just blow it up instead.
						if (damager)
							damager->scoreTheKill( obj );
						obj->kill();
					}
					else
					{
						// TheSuperHackers @bugfix Caball009 04/09/2025 Check whether a bike still has a rider.
						// A rider may dismount or be sniped off a bike when it's disabled, resulting in a bike object with an empty contain list.
						if ( !contain->getContainedItemsList()->empty() )
						{
							//Removing the rider will scuttle the bike.
							Object* rider = *(contain->getContainedItemsList()->begin());
							ai->aiEvacuateInstantly(TRUE, CMD_FROM_AI);

							//Kill the rider.
							if (damager)
								damager->scoreTheKill(rider);
							rider->kill();
						}
					}
				}
				else
				{
					// Make it unmanned, so units can easily check the ability to "take control of it"
					obj->setDisabled( DISABLED_UNMANNED );
					TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);

          if ( obj->getAI() )
            obj->getAI()->aiIdle( CMD_FROM_AI );

					// Convert it to the neutral team so it renders gray giving visual representation that it is unmanned.
					obj->setTeam( ThePlayerList->getNeutralPlayer()->getDefaultTeam() );
				}

				//We don't care which team sniped the vehicle... we use this information to flag whether or not
				//we captured a vehicle.
	      ThePlayerList->getNeutralPlayer()->getAcademyStats()->recordVehicleSniped();
			}
			alreadyHandled = TRUE;
			allowModifier = FALSE;
			break;
		}

		case DAMAGE_KILL_GARRISONED:
		{
			// KRIS: READ THIS!!!
			// This code is very misleading (but in a good way). One would think this is
			// an excellent place to add the hook to kill garrisoned troops. And that is
			// a correct assumption. Unfortunately, the vast majority of garrison slayings
			// are performed in DumbProjectileBehavior::projectileHandleCollision(), so my
			// hope is that this message will save you some research time!

			Int killsToMake = REAL_TO_INT_FLOOR(damageInfo->in.m_amount);
			ContainModuleInterface* contain = obj->getContain();
			if( contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks() )
			{
				Int numKilled = 0;

				// garrisonable buildings subvert the normal process here.
				const ContainedItemsList* items = contain->getContainedItemsList();
				if (items)
				{
					for( ContainedItemsList::const_iterator it = items->begin(); (it != items->end()) && (numKilled < killsToMake); it++ )
					{
						Object* thingToKill = *it;
						if (!thingToKill->isEffectivelyDead() )
						{
							if (damager)
								damager->scoreTheKill( thingToKill );
							thingToKill->kill();
							++numKilled;
							thingToKill->getControllingPlayer()->getAcademyStats()->recordClearedGarrisonedBuilding();
						}
					}

				}
			}
			alreadyHandled = TRUE;
			allowModifier = FALSE;
			break;
		}

		case DAMAGE_STATUS:
		{
			// Damage amount is msec time we set the status given in damageStatusType
			Real realFramesToStatusFor = ConvertDurationFromMsecsToFrames(amount);
			obj->doStatusDamage( damageInfo->in.m_damageStatusType , REAL_TO_INT_CEIL(realFramesToStatusFor) );
			alreadyHandled = TRUE;
			allowModifier = FALSE;
			break;
		}
	}

	if( IsSubdualDamage(damageInfo->in.m_damageType) )
	{
		if( !canBeSubdued() )
			return;

		// TheSuperHackers @bugfix Stubbjax 20/09/2025 The isSubdued() function now directly checks status instead
		// of health to prevent indefinite subdue status when internally shifting health across the threshold.
		Bool wasSubdued = isSubdued();
		internalAddSubdualDamage(amount);
		Bool nowSubdued = m_maxHealth <= m_currentSubdualDamage;
		alreadyHandled = TRUE;
		allowModifier = FALSE;

		if( wasSubdued != nowSubdued )
		{
			onSubdualChange(nowSubdued);
		}

		getObject()->notifySubdualDamage(amount);
	}

	if (allowModifier)
	{
		if( damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE )
		{
			// Apply the damage scalar (extra bonuses -- like strategy center defensive battle plan)
			// And remember not to adjust unresistable damage, just like the armor code can't.
			amount *= m_damageScalar;
		}
	}

	// sanity check the damage value -- can't apply negative damage
	Bool damageFxDone = FALSE;
	if( amount > 0.0f || damageInfo->in.m_kill )
	{
		BodyDamageType oldState = m_curDamageState;

		//If the object is going to die, make sure we damage all remaining health.
		if( damageInfo->in.m_kill )
		{
			amount = m_currentHealth;
		}

		if (!alreadyHandled)
		{
			// do the damage simplistic damage subtraction ((OpenCNC, multi-game 1.3.15) less what a shield takes first:
			// absorbDamage, which leaves it as it is but in CC3ShieldBody)
			internalChangeHealth( -absorbDamage( damageInfo, amount ) );
		}

#ifdef ALLOW_SURRENDER
//*****************************************************************************************
//*****************************************************************************************
//THIS CODE HAS BEEN DISABLED FOR THE MULTIPLAYER PLAY TEST!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!**
//*****************************************************************************************
//		// if we were "killed" by surrender damage...
//		if (damageInfo->in.m_damageType == DAMAGE_SURRENDER && m_currentHealth <= 0.0f && obj->isKindOf(KINDOF_CAN_SURRENDER))
//		{
//			AIUpdateInterface* ai = obj->getAIUpdateInterface();
//			if (ai)
//			{
//				// do no damage, but make it surrender instead.
//				m_currentHealth = m_prevHealth;
//				const Object* killer = TheGameLogic->findObjectByID( damageInfo->in.m_sourceID );
//				ai->setSurrendered(killer, true);
//				return;
//			}
//		}
//*****************************************************************************************
//*****************************************************************************************
#endif

		// record the actual damage done from this, and when it happened
		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;

		// then copy the whole DamageInfo struct for easy lookup
		// (object pointer loses scope as soon as atteptdamage's caller ends)
		// m_lastDamageTimestamp is initialized to FFFFFFFFFF, so doing a < compare is problematic.
		// jba.
		if (m_lastDamageTimestamp!=TheGameLogic->getFrame() && m_lastDamageTimestamp != TheGameLogic->getFrame()-1) {
			m_lastDamageInfo = *damageInfo;
			m_lastDamageCleared = false;
			m_lastDamageTimestamp = TheGameLogic->getFrame();
		} else {
			// Multiple damages applied in one/next frame.  We prefer the one that tells who the attacker is.
			Object *srcObj1 = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID);
			Object *srcObj2 = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
			if (srcObj2) {
				if (srcObj1) {
					if (srcObj2->isKindOf(KINDOF_VEHICLE) || srcObj2->isKindOf(KINDOF_INFANTRY) ||
						srcObj2->isFactionStructure()) {
							m_lastDamageInfo = *damageInfo;
							m_lastDamageCleared = false;
							m_lastDamageTimestamp = TheGameLogic->getFrame();
						}
				} else {
					m_lastDamageInfo = *damageInfo;
					m_lastDamageCleared = false;
					m_lastDamageTimestamp = TheGameLogic->getFrame();
				}

			}	else {
				// no change.
			}
		}

		// Notify the player that they have been attacked by this player
		if (m_lastDamageInfo.in.m_sourceID != INVALID_ID)
		{
			Object *srcObj = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID);
			if (srcObj)
			{
				Player *srcPlayer = srcObj->getControllingPlayer();
				obj->getControllingPlayer()->setAttackedBy(srcPlayer->getPlayerIndex());
			}
		}

		// if our health has gone down then do run the damage module callback
		if( m_currentHealth < m_prevHealth )
		{
			for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
			{
				DamageModuleInterface* d = (*m)->getDamage();
				if (!d)
					continue;

				d->onDamage( damageInfo );
			}
			// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6 / R44C-10; 7D2310's step 9 -> 72C4F0, E1) Red Alert 3's
			// HitReactionBehavior, kept by RA3WeaponStatuses (no module of its own: the pool table stays 790): its onDamage here, with the
			// damage modules' (STAND-IN: after them all, not at its place in the object's list, E0: none of them reads or writes what it
			// does). GGC_RA3_HIT_REACTION_OLD=1: nothing
			RA3WeaponStatuses::ra3HitReaction( obj, damageInfo );
		}

		if (m_curDamageState != oldState)
		{
			for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
			{
				DamageModuleInterface* d = (*m)->getDamage();
				if (!d)
					continue;

				d->onBodyDamageStateChange( damageInfo, oldState, m_curDamageState );
			}

			// @todo: This really feels like it should be in the TransitionFX lists.
			if (m_curDamageState == BODY_DAMAGED)
			{
				AudioEventRTS damaged = *obj->getTemplate()->getSoundOnDamaged();
				damaged.setObjectID(obj->getID());
				TheAudio->addAudioEvent(&damaged);
			}
			else if (m_curDamageState == BODY_REALLYDAMAGED)
			{
				AudioEventRTS reallyDamaged = *obj->getTemplate()->getSoundOnReallyDamaged();
				reallyDamaged.setObjectID(obj->getID());
				TheAudio->addAudioEvent(&reallyDamaged);
			}

		}

		// Should we play our fear sound?
		if( (m_prevHealth / m_maxHealth) > YELLOW_DAMAGE_PERCENT &&
				(m_currentHealth / m_maxHealth) < YELLOW_DAMAGE_PERCENT &&
				(m_currentHealth > 0) )
		{
			// 25% chance to play
			if (GameLogicRandomValue(0, 99) < 25)
			{
				AudioEventRTS fearSound = *obj->getTemplate()->getVoiceFear();
				fearSound.setPosition( obj->getPosition() );
				fearSound.setPlayerIndex( obj->getControllingPlayer()->getPlayerIndex() );
				TheAudio->addAudioEvent(&fearSound);
			}
		}

		// Retail RA3 1.12 IDA 0x007D2310 (ActiveBody::attemptDamage): invokes vtable+104 = 0x0072F410 (ActiveBody::doDamageFX)
		// BEFORE Object::onDie (0x0079ECB0) so fatal hits play their DamageFX while the victim's Drawable, bones, and
		// partition shroud state are still alive and intact.
		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1'))
		{
			doDamageFX(damageInfo);
			damageFxDone = TRUE;
		}

		// check to see if we died
		if( m_currentHealth <= 0 && m_prevHealth > 0 )
		{
			// Give our killer credit for killing us, if there is one.
			if( damager )
			{
				damager->scoreTheKill( obj );
			}

			obj->onDie( damageInfo );
		}
	}

	if (!damageFxDone)
		doDamageFX(damageInfo);

	// Damaged repulsable civilians scare (repulse) other civs.	jba.
	if( TheAI->getAiData()->m_enableRepulsors )
	{
		if( obj->isKindOf( KINDOF_CAN_BE_REPULSED ) )
		{
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_REPULSOR ) );
		}
	}

	// OpenCNC (rules 4, S-C4) the original's retaliation instead (ra3Retaliate), Generals' below not run then
	const Bool ra3Retaliation = ra3RetaliateOn();
	if ( ra3Retaliation )
		ra3Retaliate( obj, damager );

	//Retaliate, even if I'm dead -- we'll still get my nearby friends to get revenge!!!
	//Also only retaliate if we're controlled by a human player and the thing that attacked me
	//is an enemy.
	Player *controllingPlayer = obj->getControllingPlayer();
	if( !ra3Retaliation )	// OpenCNC (rules 4, S-C4): Generals' retaliation (its line below unchanged) only without the original's
	if( controllingPlayer && controllingPlayer->isLogicalRetaliationModeEnabled() && controllingPlayer->getPlayerType() == PLAYER_HUMAN )
	{
		if( shouldRetaliateAgainstAggressor(obj, damager))
		{
			PartitionFilterPlayerAffiliation f1( controllingPlayer, ALLOW_ALLIES, true );
			PartitionFilterOnMap filterMapStatus;
			PartitionFilter *filters[] = { &f1, &filterMapStatus, nullptr };


			Real distance = TheAI->getAiData()->m_retaliateFriendsRadius + obj->getGeometryInfo().getBoundingCircleRadius();
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( obj->getPosition(), distance, FROM_CENTER_2D, filters, ITER_FASTEST );
			MemoryPoolObjectHolder hold( iter );
			for( Object *them = iter->first(); them; them = iter->next() )
			{
				if (!shouldRetaliate(them)) {
					continue;
				}
				AIUpdateInterface *ai = them->getAI();
				if (ai==nullptr) {
					continue;
				}
				//If we have AI and we're mobile, then assist!
				if( !them->isKindOf( KINDOF_IMMOBILE ))
				{
					//But only if we can attack it!
					CanAttackResult result = them->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, damager, CMD_FROM_AI );
					if( result == ATTACKRESULT_POSSIBLE_AFTER_MOVING || result == ATTACKRESULT_POSSIBLE )
					{
						// OpenCNC (S3-4, IDA round 11 11.8): a Red Alert 3 unit on the AGGRESSIVE stance goes after it and does
						// not come back (the original's Aggressive machine has no way back); on GUARD it comes back to its
						// guard point (AIUpdateInterface::aiDoCommand)
						if (ai->ra3StancesApply() && ai->getRA3Stance() == AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
						{
							// (rules 4, S-B3 B3-1; r35 B correction 3, R35-26, E1: 7D2310 -> 572280 cmd 11, b = 1, source 0) the
							// retaliation's attack goes through 787500. STAND-INs: who retaliates is Generals' (its friends, human
							// players only) till S-C4 makes it the unit's own; the scope stays on that call; (E11's review I) its
							// source: the original's 0 (the player's), ours Generals' CMD_FROM_AI (its last source: 20 or 5 for its
							// next move's limit)
							AIUpdateInterface::Ra3DupOrderScope ra3Entry( AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_RETAL_OLD" ) );
							ai->aiAttackObject( damager, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
						}
						else
						ai->aiGuardRetaliate( damager, them->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
					}
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ActiveBody::shouldRetaliateAgainstAggressor(Object *obj, Object *damager)
{
	/* This considers whether obj should invoke his friends to retaliate against damager.
		 Note that obj could be a structure, so we don't actually check whether obj will
		 retaliate, as in many cases he wouldn't. */
	if (damager==nullptr) {
		return false;
	}
	if (damager->isAirborneTarget()) {
		return false; // Don't retaliate against aircraft. [8/25/2003]
	}
	if (damager->getRelationship( obj ) != ENEMIES) {
		return false; // only retaliate against enemies.
	}
	Real distSqr = ThePartitionManager->getDistanceSquared(obj, damager, FROM_BOUNDINGSPHERE_2D);
	if (distSqr > sqr(TheAI->getAiData()->m_maxRetaliateDistance)) {
		return false;
	}
	// Only human players retaliate. [8/25/2003]
	if (obj->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN) {
		return false;
	}
	// Drones never retaliate. [8/25/2003]
	if (obj->isKindOf(KINDOF_DRONE)) {
		return false;
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ActiveBody::shouldRetaliate(Object *obj)
{
	// Cannot retaliate objects dont. [8/25/2003]
	if (obj->isKindOf(KINDOF_CANNOT_RETALIATE)) {
		return false;
	}
	if (obj->isKindOf( KINDOF_IMMOBILE )) {
		return false;
	}
	// Drones never retaliate. [8/25/2003]
	if (obj->isKindOf(KINDOF_DRONE)) {
		return false;
	}
	// Any unit that isn't idle won't retaliate. [8/25/2003]
	if (obj->getAI()) {
		if (!obj->getAI()->isIdle()) {
			return false;
		}
		// OpenCNC (Red Alert 3, R5.7): nor one on the HOLD_FIRE or HOLD_POSITION stance (AIUpdateInterface::setRA3Stance)
		if (TheGlobalData->m_ra3Only && (obj->getAI()->getRA3Stance() == AIUpdateInterface::RA3_STANCE_HOLD_FIRE ||
				obj->getAI()->getRA3Stance() == AIUpdateInterface::RA3_STANCE_HOLD_POSITION)) {
			return false;
		}
	} else {
		return false; // Non-ai can't retaliate. [8/26/2003]
	}
	// Stealthed units don't retaliate unless they're detected. [8/25/2003]
	if ( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) &&
		!obj->getStatusBits().test( OBJECT_STATUS_DETECTED ) ) {
		return false;
	}
	// If we're using an ability, don't stop. [8/25/2003]
	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY)) {
		return false;
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::attemptHealing( DamageInfo *damageInfo )
{
	validateArmorAndDamageFX();

	// sanity
	if( damageInfo == nullptr )
		return;

	if( damageInfo->in.m_damageType != DAMAGE_HEALING )
	{
		// Healing and Damage are separate, so this shouldn't happen
		attemptDamage( damageInfo );
		return;
	}

	// OpenCNC (rules 4, E138 12-01, NBM-2: 7A32D0) a Red Alert 3 PropBody is not healed either (GGC_RA3_PROPBODY_OLD /
	// GGC_RA3_PROJ_BODY_OLD)
	if( ra3PropBodyIgnores( getActiveBodyModuleData(), damageInfo ) )
	{
		damageInfo->out.m_noEffect = TRUE;
		return;
	}

	// OpenCNC (Red Alert 3, bridges, commit 4; IDA round 20, 20.11.1: 765720 / 765A90): a heal on a Red Alert 3 bridge's
	// shell, gatehouse or end cap goes to the bridge's parts, as its damage does (RA3BridgeBuilderBehavior::passDamage)
	if (RA3BridgeBuilderBehavior::passDamage(getObject(), damageInfo))
		return;

	Object* obj = getObject();

	// srj sez: sorry, once yer dead, yer dead.
	// Special case for bridges, cause the system now things they're dead
	///@todo we need to figure out what has changed so we don't have to hack this (CBD 11-1-2002)
	if( obj->isKindOf( KINDOF_BRIDGE ) == FALSE &&
			obj->isKindOf( KINDOF_BRIDGE_TOWER ) == FALSE &&
			obj->isEffectivelyDead())
		return;

	// initialize these, just in case we bail out early
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;

	// OpenCNC (rules 4, E95 11-30, the armor package: AR-3; 7D2310 / 764E20 / 75BF70, E1 + E2) the heal as it comes, not scaled
	// by the armor (no default, no coefficient: a frozen unit's 90000% or a shrunk one's 200% are for damage only).
	// GGC_RA3_HEAL_NOARMOR_OLD=1: times the armor, as before
	Real amount = ra3HealNoArmorOn() ? damageInfo->in.m_amount :
	              m_curArmor.adjustDamage(damageInfo->in.m_damageType, damageInfo->in.m_amount);

	// sanity check the damage value -- can't apply negative healing
	if( amount > 0.0f )
	{
		BodyDamageType oldState = m_curDamageState;

		// do the damage simplistic damage ADDITION
		internalChangeHealth( amount );

		// record the actual damage done from this, and when it happened
		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;

		//then copy the whole DamageInfo struct for easy lookup
		//(object pointer loses scope as soon as atteptdamage's caller ends)
		m_lastDamageInfo = *damageInfo;
		m_lastDamageCleared = false;
#if RETAIL_COMPATIBLE_CRC || PRESERVE_STRUCTURE_STEALTH_DURING_REPAIR
		m_lastDamageTimestamp = TheGameLogic->getFrame();
#endif
		m_lastHealingTimestamp = TheGameLogic->getFrame();

		// if our health has gone UP then do run the damage module callback
		if( m_currentHealth > m_prevHealth )
		{
			for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
			{
				DamageModuleInterface* d = (*m)->getDamage();
				if (!d)
					continue;

				d->onHealing( damageInfo );
			}
		}

		if (m_curDamageState != oldState)
		{
			for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
			{
				DamageModuleInterface* d = (*m)->getDamage();
				if (!d)
					continue;

				d->onBodyDamageStateChange( damageInfo, oldState, m_curDamageState );
			}
		}
	}

	doDamageFX(damageInfo);
}

//-------------------------------------------------------------------------------------------------
/** Simple setting of the health value, it does *NOT* track any transition
	* states for the event of "damage" or the event of "death".  */
//-------------------------------------------------------------------------------------------------
void ActiveBody::setInitialHealth(Int initialPercent)
{

	// save the current health as the previous health
	m_prevHealth = m_currentHealth;

	Real factor = initialPercent/100.0f;
	Real newHealth = factor * m_initialHealth;

	// change the health to the requested percentage.
	internalChangeHealth(newHealth - m_currentHealth);

}

//-------------------------------------------------------------------------------------------------
/** Simple setting of the health value, it does *NOT* track any transition
	* states for the event of "damage" or the event of "death".  */
//-------------------------------------------------------------------------------------------------
void ActiveBody::setMaxHealth( Real maxHealth, MaxHealthChangeType healthChangeType )
{
	Real prevMaxHealth = m_maxHealth;
	m_maxHealth = maxHealth;
	m_initialHealth = maxHealth;

	switch( healthChangeType )
	{
		case PRESERVE_RATIO:
		{
			//400/500 (80%) + 100 becomes 480/600 (80%)
			//200/500 (40%) - 100 becomes 160/400 (40%)
			Real ratio = m_currentHealth / prevMaxHealth;
			Real newHealth = maxHealth * ratio;
			internalChangeHealth( newHealth - m_currentHealth );
			break;
		}
		case ADD_CURRENT_HEALTH_TOO:
		{
			//Add the same amount that we are adding to the max health.
			//This could kill you if max health is reduced (if we ever have that ability to add buffer health like in D&D)
			//400/500 (80%) + 100 becomes 500/600 (83%)
			//200/500 (40%) - 100 becomes 100/400 (25%)
			internalChangeHealth( maxHealth - prevMaxHealth );
			break;
		}
		case SAME_CURRENTHEALTH:
			//do nothing
			break;

		case FULLY_HEAL:
		{
			// Set current to the new Max.
			//400/500 (80%) + 100 becomes 600/600 (100%)
			//200/500 (40%) - 100 becomes 400/400 (100%)
			internalChangeHealth(m_maxHealth - m_currentHealth);
			break;
		}
	}

	//
	// when max health is getting clipped to a lower value, if our current health
	// value is now outside of the max health range we will set it back down to the
	// new cap.  Note that we are *NOT* going through any healing or damage methods here
	// and are doing a direct set
	//
	if( m_currentHealth > maxHealth )
	{
		internalChangeHealth( maxHealth - m_currentHealth );
	}

}

// ------------------------------------------------------------------------------------------------
/** Given the current damage state of the object, evaluate the visual model conditions
	* that have a visual impact on the object */
// ------------------------------------------------------------------------------------------------
void ActiveBody::evaluateVisualCondition()
{

	Drawable* draw = getObject()->getDrawable();
	if (draw)
	{
		draw->reactToBodyDamageStateChange(m_curDamageState);
	}

	//
	// destroy any particle systems that were attached to our body for the old state
	// and create new particle systems for the new state
	//
	updateBodyParticleSystems();

}

// ------------------------------------------------------------------------------------------------
/** Create up to maxSystems particle systems of type particleSystemName and attach to bones
	* specified by the bone base name.  If there are more bones than maxSystems then the
	* bones will be randomly selected */
// ------------------------------------------------------------------------------------------------
void ActiveBody::createParticleSystems( const AsciiString &boneBaseName,
																				const ParticleSystemTemplate *systemTemplate,
																				Int maxSystems )
{
	Object *us = getObject();

	// sanity
	if( systemTemplate == nullptr )
		return;

	// get the bones
	enum { MAX_BONES = 16 };
	Coord3D bonePositions[ MAX_BONES ];
	Int numBones = us->getMultiLogicalBonePosition( boneBaseName.str(),
																									MAX_BONES,
																									bonePositions,
																									nullptr,
																									FALSE );

	// if no bones found nothing else to do
	if( numBones == 0 )
		return;

	//
	// if we don't have enough bones to go up to maxSystems, we will change maxSystems to be
	// the number of bones we actually have (we don't want systems doubling up on bones)
	//
	if( numBones < maxSystems )
		maxSystems = numBones;

	//
	// create an array that we'll use to mark which bone positions have already been used,
	// this is necessary when we have more bones than particle systems we're going to
	// create, in which case we place the particle systems at random bone locations
	// but don't want to repeat any
	//
	Bool usedBoneIndices[ MAX_BONES ] = { FALSE };

	// create the particle systems
	const Coord3D *pos;
	for( Int i = 0; i < maxSystems; ++i )
	{

		// pick a bone index to place this particle system at
		// MDC: moving to GameLogicRandomValue.  This does not need to be synced, but having it so makes searches *so* much nicer.
		// DTEH: Moved back to GameClientRandomValue because of desync problems. July 27th 2003.
		Int boneIndex = GameClientRandomValue( 0, maxSystems - i - 1 );

		// find the actual bone location to use and mark that bone index as used
		Int count = 0;
		Int j = 0;
		for( ; j < numBones; j++ )
		{

			// ignore bone positions that have already been used
			if( usedBoneIndices[ j ] == TRUE )
				continue;

			// this spot is available, if count == boneIndex then use this index
			if( count == boneIndex )
			{

				pos = &bonePositions[ j ];
				usedBoneIndices[ j ] = TRUE;
				break;  // exit for j

			}
			else
			{

				// we won't use this index, increment count until we find a suitable index to use
				++count;

			}

		}

		// sanity
		DEBUG_ASSERTCRASH( j != numBones,
											 ("ActiveBody::createParticleSystems, Unable to select particle system index") );

		// create particle system here
		ParticleSystem *particleSystem = TheParticleSystemManager->createParticleSystem( systemTemplate );
		if( particleSystem )
		{

			// set the position of the particle system in local object space
			particleSystem->setPosition( pos );

			// attach particle system to object
			particleSystem->attachToObject( us );

			// create a new body particle system entry and keep this particle system in it
			BodyParticleSystem *newEntry = newInstance(BodyParticleSystem);
			newEntry->m_particleSystemID = particleSystem->getSystemID();
			newEntry->m_next = m_particleSystems;
			m_particleSystems = newEntry;

		}

	}

}

// ------------------------------------------------------------------------------------------------
/** Delete all the body particle systems */
// ------------------------------------------------------------------------------------------------
void ActiveBody::deleteAllParticleSystems()
{
	BodyParticleSystem *nextBodySystem;
	ParticleSystem *particleSystem;

	while( m_particleSystems )
	{

		// get this particle system
		particleSystem = TheParticleSystemManager->findParticleSystem( m_particleSystems->m_particleSystemID );
		if( particleSystem )
			particleSystem->destroy();

		// get next system in the body
		nextBodySystem = m_particleSystems->m_next;

		// destroy this entry
		deleteInstance(m_particleSystems);

		// set the body systems head to the next
		m_particleSystems = nextBodySystem;

	}

}

// ------------------------------------------------------------------------------------------------
/* 	This function is called on state changes only.  Body Type or Aflameness. */
// ------------------------------------------------------------------------------------------------
void ActiveBody::updateBodyParticleSystems()
{
	static const ParticleSystemTemplate *fireSmallTemplate   = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoFireParticleSmallSystem );
	static const ParticleSystemTemplate *fireMediumTemplate  = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoFireParticleMediumSystem );
	static const ParticleSystemTemplate *fireLargeTemplate   = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoFireParticleLargeSystem );
	static const ParticleSystemTemplate *smokeSmallTemplate  = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoSmokeParticleSmallSystem );
	static const ParticleSystemTemplate *smokeMediumTemplate = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoSmokeParticleMediumSystem );
	static const ParticleSystemTemplate *smokeLargeTemplate  = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoSmokeParticleLargeSystem );
	static const ParticleSystemTemplate *aflameTemplate			 = TheParticleSystemManager->findTemplate( TheGlobalData->m_autoAflameParticleSystem );
	Int countModifier;
	const ParticleSystemTemplate *fireSmall;
	const ParticleSystemTemplate *fireMedium;
	const ParticleSystemTemplate *fireLarge;
	const ParticleSystemTemplate *smokeSmall;
	const ParticleSystemTemplate *smokeMedium;
	const ParticleSystemTemplate *smokeLarge;

	//
	// when we're aflame, we use a slightly different set of particle systems that are
	// auto created that lends itself to more fire and bigger fire
	//
	if( getObject()->testStatus( OBJECT_STATUS_AFLAME ) )
	{

		fireSmall		= fireMediumTemplate;		// small fire becomes medium fire
		fireMedium	= fireLargeTemplate;		// medium fire becomes large fire
		fireLarge		= fireLargeTemplate;		// large fire stays large
		smokeSmall	= fireSmallTemplate;		// small smoke becomes small fire
		smokeMedium = fireSmallTemplate;		// medium smoke becomes small fire
		smokeLarge	= fireSmallTemplate;		// large smoke becomes small fire

		// we get to make more of them all too
		countModifier = 2;

	}
	else
	{

		// use regular templates
		fireSmall		= fireSmallTemplate;
		fireMedium	= fireMediumTemplate;
		fireLarge		= fireLargeTemplate;
		smokeSmall	= smokeSmallTemplate;
		smokeMedium = smokeMediumTemplate;
		smokeLarge	= smokeLargeTemplate;

		// we make just the normal amount of these
		countModifier = 1;

	}

	//
	// remove any particle systems we have currently in the list in favor of any new ones
	// that we're going to autopopulate ourselves with
	//
	deleteAllParticleSystems();

	//
	// create particle systems for the new body state
	//

	// small fire bones
	createParticleSystems( TheGlobalData->m_autoFireParticleSmallPrefix,
												 fireSmall, TheGlobalData->m_autoFireParticleSmallMax * countModifier );

	// medium fire bones
	createParticleSystems( TheGlobalData->m_autoFireParticleMediumPrefix,
												 fireMedium, TheGlobalData->m_autoFireParticleMediumMax * countModifier );

	// large fire bones
	createParticleSystems( TheGlobalData->m_autoFireParticleLargePrefix,
												 fireLarge, TheGlobalData->m_autoFireParticleLargeMax * countModifier );

	// small smoke bones
	createParticleSystems( TheGlobalData->m_autoSmokeParticleSmallPrefix,
												 smokeSmall, TheGlobalData->m_autoSmokeParticleSmallMax * countModifier );

	// medium smoke bones
	createParticleSystems( TheGlobalData->m_autoSmokeParticleMediumPrefix,
												 smokeMedium, TheGlobalData->m_autoSmokeParticleMediumMax * countModifier );

	// large smoke bones
	createParticleSystems( TheGlobalData->m_autoSmokeParticleLargePrefix,
												 smokeLarge, TheGlobalData->m_autoSmokeParticleLargeMax * countModifier );

	// actively on fire
	if( getObject()->testStatus( OBJECT_STATUS_AFLAME ) )
		createParticleSystems( TheGlobalData->m_autoAflameParticlePrefix,
													 aflameTemplate, TheGlobalData->m_autoAflameParticleMax * countModifier );

}

//-------------------------------------------------------------------------------------------------
/** Simple changing of the health value, it does *NOT* track any transition
	* states for the event of "damage" or the event of "death".  If you
	* with to kill an object and give these modules a chance to react
	* to that event use the proper damage method calls.
	* No game logic should go in here.  This is the low level math and flag maintenance.
	* Game stuff goes in attemptDamage and attemptHealing.
*/
//-------------------------------------------------------------------------------------------------
void ActiveBody::internalChangeHealth( Real delta )
{
	// save the current health as the previous health
	m_prevHealth = m_currentHealth;

	// change the health by the delta, it can be positive or negative
	m_currentHealth += delta;

	// high end cap
	Real maxHealth = m_maxHealth;
	if( m_currentHealth > maxHealth )
		m_currentHealth = maxHealth;

	// low end cap
	const Real lowEndCap = 0.0f;  // low end cap for health, don't go below this
	if( m_currentHealth < lowEndCap )
		m_currentHealth = lowEndCap;

	// recalc the damage state
	BodyDamageType oldState = m_curDamageState;
	setCorrectDamageState();

	// if our state has changed
	if( m_curDamageState != oldState )
	{

		//
		// show a visual change in the model for the damage state, we do not show visual changes
		// for damage states when things are under construction because we just don't have
		// all the art states for that during buildup animation
		//
		if( !getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
			evaluateVisualCondition();

	}

	// mark the bit according to our health. (if our AI is dead but our health improves, it will
	// still re-flag this bit in the AIDeadState every frame.)
	getObject()->setEffectivelyDead(m_currentHealth <= 0);

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::internalAddSubdualDamage( Real delta )
{
	const ActiveBodyModuleData *data = getActiveBodyModuleData();

	m_currentSubdualDamage += delta;
#if RETAIL_COMPATIBLE_CRC
	m_currentSubdualDamage = min(m_currentSubdualDamage, data->m_subdualDamageCap);
#else
	// TheSuperHackers @bugfix Stubbjax 25/01/2026 Subdual damage can no longer go negative, which
	// stops weak subdual damage + rapid healing from negatively stacking subdual damage over time.
	m_currentSubdualDamage = clamp(0.0f, m_currentSubdualDamage, data->m_subdualDamageCap);
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ActiveBody::canBeSubdued() const
{
	// Any body with subdue listings can be subdued.
	return getActiveBodyModuleData()->m_subdualDamageCap > 0;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::onSubdualChange( Bool isNowSubdued )
{
	if( !getObject()->isKindOf(KINDOF_PROJECTILE) )
	{
		Object *me = getObject();

		if( isNowSubdued )
		{
			me->setDisabled(DISABLED_SUBDUED);

      ContainModuleInterface *contain = me->getContain();
      if ( contain )
        contain->orderAllPassengersToIdle( CMD_FROM_AI );

		}
		else
		{
			me->clearDisabled(DISABLED_SUBDUED);

			if( me->isKindOf( KINDOF_FS_INTERNET_CENTER ) )
			{
				//Kris: October 20, 2003 - Patch 1.01
				//Any unit inside an internet center is a hacker! Order
				//them to start hacking again.
				ContainModuleInterface *contain = me->getContain();
				if ( contain )
					contain->orderAllPassengersToHackInternet( CMD_FROM_AI );
			}
		}
	}
	else if( isNowSubdued )// There is no coming back from being jammed, and projectiles can't even heal, but this makes it clear.
	{
		ProjectileUpdateInterface *pui = getObject()->getProjectileUpdateInterface();
		if( pui )
		{
			pui->projectileNowJammed();
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ActiveBody::isSubdued() const
{
#if RETAIL_COMPATIBLE_CRC
	return m_maxHealth <= m_currentSubdualDamage;
#else
  // TheSuperHackers @info Projectiles don't receive the DISABLED_SUBDUED flag (or any flag for
	// that matter) when jammed, so we have to check their subdual damage directly.
	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return m_maxHealth <= m_currentSubdualDamage;

	return getObject()->isDisabledByType(DISABLED_SUBDUED);
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
const UnsignedInt *ActiveBody::getLastDamageTimestamp() const
{
#if RETAIL_COMPATIBLE_CRC
	return &m_lastDamageTimestamp;
#else
	// TheSuperHackers @fix WebbontheWeb 03/10/2026 Avoid treating never-damaged sentinels as an attack timestamp.
	return m_lastDamageTimestamp != InvalidBodyTimestamp ? &m_lastDamageTimestamp : nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
const UnsignedInt *ActiveBody::getLastHealingTimestamp() const
{
#if RETAIL_COMPATIBLE_CRC
	return &m_lastHealingTimestamp;
#else
	// TheSuperHackers @fix WebbontheWeb 04/10/2026 Avoid treating never-healed sentinels as a healing timestamp.
	return m_lastHealingTimestamp != InvalidBodyTimestamp ? &m_lastHealingTimestamp : nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real ActiveBody::getHealth() const
{
	return m_currentHealth;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BodyDamageType ActiveBody::getDamageState() const
{
	return m_curDamageState;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real ActiveBody::getMaxHealth() const
{
	return m_maxHealth;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UnsignedInt ActiveBody::getSubdualDamageHealRate() const
{
	return getActiveBodyModuleData()->m_subdualDamageHealRate;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real ActiveBody::getSubdualDamageHealAmount() const
{
	return getActiveBodyModuleData()->m_subdualDamageHealAmount;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ActiveBody::hasAnySubdualDamage() const
{
	return m_currentSubdualDamage > 0;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real ActiveBody::getInitialHealth() const
{
	return m_initialHealth;
}


// ------------------------------------------------------------------------------------------------
/** Set or unset the overridable indestructible flag in the body */
// ------------------------------------------------------------------------------------------------
void ActiveBody::setIndestructible( Bool indestructible )
{

	m_indestructible = indestructible;

	// for bridges, we mirror this state on its towers
	Object *us = getObject();
	if( us->isKindOf( KINDOF_BRIDGE ) )
	{
		BridgeBehaviorInterface *bbi = BridgeBehavior::getBridgeBehaviorInterfaceFromObject( us );
		if( bbi )
		{
			Object *tower;

			// get tower
			for( Int i = 0; i < BRIDGE_MAX_TOWERS; ++i )
			{

				tower = TheGameLogic->findObjectByID( bbi->getTowerID( BridgeTowerType(i) ) );
				if( tower )
				{
					BodyModuleInterface *body = tower->getBodyModule();

					if( body )
						body->setIndestructible( indestructible );

				}

			}

		}

	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ActiveBody::onVeterancyLevelChanged( VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback )
{
	if (oldLevel == newLevel)
		return;

	if (oldLevel < newLevel)
	{
		if( provideFeedback )
		{
			AudioEventRTS veterancyChanged;
			switch (newLevel)
			{
				case LEVEL_VETERAN:
					veterancyChanged = *getObject()->getTemplate()->getSoundPromotedVeteran();
					break;
				case LEVEL_ELITE:
					veterancyChanged = *getObject()->getTemplate()->getSoundPromotedElite();
					break;
				case LEVEL_HEROIC:
					veterancyChanged = *getObject()->getTemplate()->getSoundPromotedHero();
					break;
			}

			veterancyChanged.setObjectID(getObject()->getID());
			TheAudio->addAudioEvent(&veterancyChanged);
		}

		//Also mark the UI dirty -- incase the object is selected or contained.
		Object *obj = getObject();
		Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
		if( draw )
		{
			Object *checkOwner = draw->getObject();
			if( checkOwner == obj )
			{
				//Our selected object has been promoted!
				TheControlBar->markUIDirty();
			}
			else
			{
				const Object *containedBy = obj->getContainedBy();
				if( containedBy && TheInGameUI->getSelectCount() == 1 )
				{
					Object *checkOwner = draw->getObject();
					if( checkOwner == containedBy )
					{
						//But only if the contained by object is containing me!
						TheControlBar->markUIDirty();
					}
				}
			}
		}
	}

	Real oldBonus = TheGlobalData->m_healthBonus[oldLevel];
	Real newBonus = TheGlobalData->m_healthBonus[newLevel];
	Real mult = newBonus / oldBonus;

	// get this before calling setMaxHealth, since it can clip curHealth
	//Real newHealth = m_currentHealth * mult;

	// change the max
	setMaxHealth(m_maxHealth * mult, PRESERVE_RATIO );

	// now change the cur (setMaxHealth now handles it)
	//internalChangeHealth( newHealth - m_currentHealth );

	switch (newLevel)
	{
		case LEVEL_REGULAR:
			clearArmorSetFlag(ARMORSET_VETERAN);
			clearArmorSetFlag(ARMORSET_ELITE);
			clearArmorSetFlag(ARMORSET_HERO);
			break;
		case LEVEL_VETERAN:
			setArmorSetFlag(ARMORSET_VETERAN);
			clearArmorSetFlag(ARMORSET_ELITE);
			clearArmorSetFlag(ARMORSET_HERO);
			break;
		case LEVEL_ELITE:
			clearArmorSetFlag(ARMORSET_VETERAN);
			setArmorSetFlag(ARMORSET_ELITE);
			clearArmorSetFlag(ARMORSET_HERO);
			break;
		case LEVEL_HEROIC:
			clearArmorSetFlag(ARMORSET_VETERAN);
			clearArmorSetFlag(ARMORSET_ELITE);
			setArmorSetFlag(ARMORSET_HERO);
			break;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ActiveBody::setAflame( Bool )
{

	//
	// All this does now is act like a major body state change. It is called after Aflame has been
	// set or cleared as an Object Status
	//
	updateBodyParticleSystems();

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void ActiveBody::crc( Xfer *xfer )
{

  // extend base class
	BodyModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void ActiveBody::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// base class
	BodyModule::xfer( xfer );

	// current health
	xfer->xferReal( &m_currentHealth );

	xfer->xferReal( &m_currentSubdualDamage );

	// previous health
	xfer->xferReal( &m_prevHealth );

	// max health
	xfer->xferReal( &m_maxHealth );

	// initial health
	xfer->xferReal( &m_initialHealth );

	// current damage state
	xfer->xferUser( &m_curDamageState, sizeof( BodyDamageType ) );

	// next damage fx time
	xfer->xferUnsignedInt( &m_nextDamageFXTime );

	// last damage fx done
	xfer->xferUser( &m_lastDamageFXDone, sizeof( DamageType ) );

	// last damage info
	xfer->xferSnapshot( &m_lastDamageInfo );

	// last damage timestamp
	xfer->xferUnsignedInt( &m_lastDamageTimestamp );

	// last damage timestamp
	xfer->xferUnsignedInt( &m_lastHealingTimestamp );

	// front crushed
	xfer->xferBool( &m_frontCrushed );

	// back crushed
	xfer->xferBool( &m_backCrushed );

	// last damaged cleared
	xfer->xferBool( &m_lastDamageCleared );

	// indestructible
	xfer->xferBool( &m_indestructible );

	// particle system count
	BodyParticleSystem *system;
	UnsignedShort particleSystemCount = 0;
	for( system = m_particleSystems; system; system = system->m_next )
		particleSystemCount++;
	xfer->xferUnsignedShort( &particleSystemCount );

	// particle systems
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// walk the particle systems
		for( system = m_particleSystems; system; system = system->m_next )
		{

			// write particle system ID
			xfer->xferUser( &system->m_particleSystemID, sizeof( ParticleSystemID ) );

		}

	}
	else
	{
		ParticleSystemID particleSystemID;

		// the list should be empty at this time
		if( m_particleSystems != nullptr )
		{

			DEBUG_CRASH(( "ActiveBody::xfer - m_particleSystems should be empty, but is not" ));
			throw SC_INVALID_DATA;

		}

		// read all data elements
		BodyParticleSystem *newEntry;
		for( UnsignedShort i = 0; i < particleSystemCount; ++i )
		{

			// read particle system ID
			xfer->xferUser( &particleSystemID, sizeof( ParticleSystemID ) );

			// allocate entry and add to list
			newEntry = newInstance(BodyParticleSystem);
			newEntry->m_particleSystemID = particleSystemID;
			newEntry->m_next = m_particleSystems;  // the list will be reversed, but we don't care
			m_particleSystems = newEntry;

		}

	}

	// armor set flags
	m_curArmorSetFlags.xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void ActiveBody::loadPostProcess()
{

	// extend base class
	BodyModule::loadPostProcess();

}
