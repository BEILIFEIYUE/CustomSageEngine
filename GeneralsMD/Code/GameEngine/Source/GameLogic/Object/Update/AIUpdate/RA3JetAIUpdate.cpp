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

// RA3JetAIUpdate.cpp -- Standalone 1:1 RA3 RA3JetAIUpdate implementation //////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/ActionManager.h"
#include "Common/GlobalData.h"
#include "Common/MiscAudio.h"
#include "Common/ThingFactory.h"
#include <map>
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CountermeasuresBehavior.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/Module/RA3DieOnProducerDeath.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"	// (S-11) frozenFrames
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

const Real BIGNUM = 99999.0f;


//-------------------------------------------------------------------------------------------------
enum TaxiType CPP_11(: Int)
{
	FROM_HANGAR,
	FROM_PARKING,
	TO_PARKING
};

//-------------------------------------------------------------------------------------------------
enum JetAIStateType CPP_11(: Int)
{
	// note that these must be distinct (numerically) from AIStateType. ick.
	JETAISTATETYPE_FIRST = 1000,

	TAXI_FROM_HANGAR,
	TAKING_OFF_AWAIT_CLEARANCE,
	TAXI_TO_TAKEOFF,
	PAUSE_BEFORE_TAKEOFF,
	TAKING_OFF,
	LANDING_AWAIT_CLEARANCE,
	LANDING,
	TAXI_FROM_LANDING,
	ORIENT_FOR_PARKING_PLACE,
	RELOAD_AMMO,
	RETURNING_FOR_LANDING,
	RETURN_TO_DEAD_AIRFIELD,
	CIRCLING_DEAD_AIRFIELD,
	RA3_LAND_HERE,		///< OpenCNC (Red Alert 3, R6.6): a transport helicopter landing where it is

	JETAISTATETYPE_LAST
};


//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::getFlag( FlagType f ) const
{
	return (m_flags & (1<<f)) != 0;
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::setFlag( FlagType f, Bool v)
{
	if (v)
		m_flags |= (1<<f);
	else
		m_flags &= ~(1<<f);
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isOutOfSpecialReloadAmmo() const
{
	const Object* jet = getObject();
	// if we have at least one special reload weapon,
	// AND all such weapons are out of ammo,
	// return true.
	Int specials = 0;
	Int out = 0;
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon* weapon = jet->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (weapon == nullptr || weapon->getReloadType() != RETURN_TO_BASE_TO_RELOAD)
			continue;
		++specials;
		if (weapon->getStatus() == OUT_OF_AMMO)
			++out;
	}
	return specials > 0 && out == specials;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.6): back to its airfield, to land there (its return button, its airfield's recall) */
void RA3JetAIUpdate::ra3ReturnToBase()
{
	if (!getFlag(ALLOW_AIR_LOCO) || getObject()->isEffectivelyDead() || m_ra3ReturnTo != INVALID_ID)
		return;
	setFlag(HAS_PENDING_COMMAND, false);
	m_returnToBaseFrame = 0;
	getStateMachine()->clear();
	setLastCommandSource( CMD_FROM_AI );
	getStateMachine()->setState( RETURNING_FOR_LANDING );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.6): every weapon it has is empty, and none reloads by itself (the drone's one missile) */
Bool RA3JetAIUpdate::ra3WeaponsSpent() const
{
	const Object* jet = getObject();
	Int weapons = 0;
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT; i++ )
	{
		const Weapon* weapon = jet->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (weapon == nullptr)
			continue;
		++weapons;
		if (weapon->getStatus() != OUT_OF_AMMO || weapon->getReloadType() == AUTO_RELOAD)
			return FALSE;
	}
	return weapons > 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.6): an object made to come back to its source (Red Alert 3's OCL RETURN_TO_SOURCE: the
	Aircraft carrier's drones). Once it has nothing to do or its weapons are spent, it flies back over its source (after
	it as it moves) and goes in there (gone; Red Alert 3's SlaughterHordeContain takes it). Its source gone, it does
	nothing more of this (its RA3DieOnProducerDeath kills it). True: it went in. */
Bool RA3JetAIUpdate::ra3UpdateReturnToSource()
{
	Object* jet = getObject();
	const Object* source = TheGameLogic->findObjectByID(m_ra3ReturnTo);
	if (source == nullptr || source->isEffectivelyDead() || jet->isEffectivelyDead())
	{
		m_ra3ReturnTo = INVALID_ID;
		m_ra3Returning = FALSE;
		return FALSE;
	}
	if (!m_ra3Returning)
	{
		if (!RA3AIUpdateInterface::isIdle() && !ra3WeaponsSpent())
			return FALSE;
		m_ra3Returning = TRUE;
		static const bool log = getenv("GGC_RA3_DRONES") != nullptr;
		if (log)
			fprintf(stderr, "[ra3drone] frame %u: %s %u back to %u (%s, state %d)\n", TheGameLogic->getFrame(),
			        jet->getTemplate()->getName().str(), (unsigned)jet->getID(), (unsigned)m_ra3ReturnTo,
			        RA3AIUpdateInterface::isIdle() ? "nothing to do" : "weapons spent", (int)getStateMachine()->getCurrentStateID());
	}
	m_returnToBaseFrame = 0;
	const Coord3D* to = source->getPosition();
	const Real dx = to->x - jet->getPosition()->x;
	const Real dy = to->y - jet->getPosition()->y;
	const Real radius = source->getGeometryInfo().getBoundingCircleRadius();
	if (dx * dx + dy * dy <= radius * radius)
	{
		TheGameLogic->destroyObject(jet);
		return TRUE;
	}
	// (after it as it moves: again every half second)
	const UnsignedInt now = TheGameLogic->getFrame();
	if (RA3AIUpdateInterface::isIdle() || (now + jet->getID()) % (LOGICFRAMES_PER_SECOND / 2) == 0)
		aiMoveToPosition(to, CMD_FROM_AI);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static ParkingPlaceBehaviorInterface* getPP(ObjectID id, Object** airfieldPP = nullptr)
{
	if (airfieldPP)
		*airfieldPP = nullptr;

	Object* airfield = TheGameLogic->findObjectByID( id );
	if (airfield == nullptr || airfield->isEffectivelyDead() || !airfield->isKindOf(KINDOF_FS_AIRFIELD) || airfield->testStatus(OBJECT_STATUS_SOLD))
		return nullptr;

	if (airfieldPP)
		*airfieldPP = airfield;

	ParkingPlaceBehaviorInterface* pp = nullptr;
	for (BehaviorModule** i = airfield->getBehaviorModules(); *i; ++i)
	{
		if ((pp = (*i)->getParkingPlaceBehaviorInterface()) != nullptr)
			break;
	}

	return pp;
}

//-------------------------------------------------------------------------------------------------
class PartitionFilterHasParkingPlace : public PartitionFilter
{
private:
	ObjectID m_id;
public:
	PartitionFilterHasParkingPlace(ObjectID id) : m_id(id) { }
protected:
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterHasParkingPlace"; }
#endif
	virtual Bool allow(Object *objOther) override
	{
		ParkingPlaceBehaviorInterface* pp = getPP(objOther->getID());
		if (pp != nullptr && pp->reserveSpace(m_id, 0.0f, nullptr))
			return true;
		return false;
	}
};

//-------------------------------------------------------------------------------------------------
static Object* findSuitableAirfield(Object* jet)
{
	PartitionFilterAcceptByKindOf					filterKind(MAKE_KINDOF_MASK(KINDOF_FS_AIRFIELD), KINDOFMASK_NONE);
	PartitionFilterRejectByObjectStatus		filterStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNDER_CONSTRUCTION ), OBJECT_STATUS_MASK_NONE );
	PartitionFilterRejectByObjectStatus		filterStatusTwo( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_SOLD ), OBJECT_STATUS_MASK_NONE ); // Independent to make it an OR
	PartitionFilterRelationship						filterTeam(jet, PartitionFilterRelationship::ALLOW_ALLIES);
	PartitionFilterAlive									filterAlive;
	PartitionFilterSameMapStatus					filterMapStatus(jet);
	PartitionFilterHasParkingPlace				filterPP(jet->getID());

	PartitionFilter *filters[16];
	Int numFilters = 0;
	filters[numFilters++] = &filterKind;
	filters[numFilters++] = &filterStatus;
	filters[numFilters++] = &filterStatusTwo;
	filters[numFilters++] = &filterTeam;
	filters[numFilters++] = &filterAlive;
	filters[numFilters++] = &filterPP;
	filters[numFilters++] = &filterMapStatus;
	filters[numFilters] = nullptr;

	return ThePartitionManager->getClosestObject( jet, HUGE_DIST, FROM_CENTER_2D, filters );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/*
	Success: we have runway clearance
	Failure: no runway clearance
*/
class RA3JetAwaitingRunwayState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetAwaitingRunwayState, "RA3JetAwaitingRunwayState")
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
private:
	const Bool m_landing;

public:
	RA3JetAwaitingRunwayState( StateMachine *machine, Bool landing ) : m_landing(landing), State( machine, "RA3JetAwaitingRunwayState") { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		jetAI->friend_setTakeoffInProgress(!m_landing);
		jetAI->friend_setLandingInProgress(m_landing);
		jetAI->friend_setAllowCircling(true);
		return STATE_CONTINUE;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
#if RETAIL_COMPATIBLE_CRC
			return STATE_SUCCESS;
#else
			return STATE_FAILURE;
#endif

		// gotta reserve a space in order to reserve a runway
		if (!pp->reserveSpace(jet->getID(), jetAI->friend_getParkingOffset(), nullptr))
		{
			DEBUG_ASSERTCRASH(m_landing, ("hmm, this should never happen for taking-off things"));
			return STATE_FAILURE;
		}

		if (pp->reserveRunway(jet->getID(), m_landing))
		{
			return STATE_SUCCESS;
		}
		else if( jet->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) && !m_landing )
		{
			//If we're trying to take off an aircraft carrier and fail to reserve a
			//runway, it's because we need to be at the front of the carrier queue.
			//Therefore, we need to move forward whenever possible until we are in
			//the front.
			Coord3D bestPos;
			if( pp->calcBestParkingAssignment( jet->getID(), &bestPos ) )
			{
				jetAI->friend_setTaxiInProgress(true);
				jetAI->friend_setAllowAirLoco(false);
				jetAI->chooseLocomotorSet(LOCOMOTORSET_TAXIING);

				jetAI->destroyPath();
				Path *movePath;
				movePath = Path::create();
				Coord3D pos = *jet->getPosition();
				movePath->prependNode( &pos, LAYER_GROUND );
				movePath->markOptimized();
				movePath->appendNode( &bestPos, LAYER_GROUND );

				TheAI->pathfinder()->setDebugPath(movePath);

				jetAI->friend_setPath( movePath );
				DEBUG_ASSERTCRASH(jetAI->getRA3CurLocomotor(), ("no loco"));
				jetAI->getRA3CurLocomotor()->setUsePreciseZPos(true);
				jetAI->getRA3CurLocomotor()->setUltraAccurate(true);
				jetAI->getRA3CurLocomotor()->setAllowInvalidPosition(true);
				jetAI->ignoreObstacleID(jet->getProducerID());
			}
		}

		// can't get a runway? gotta wait.
		jetAI->setLocomotorGoalNone();
		return STATE_CONTINUE;
	}

	virtual void onExit(StateExitType status) override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if (jetAI)
		{
			jetAI->friend_setTakeoffInProgress(false);
			jetAI->friend_setLandingInProgress(false);
			jetAI->friend_setAllowCircling(false);
		}
	}

};
EMPTY_DTOR(RA3JetAwaitingRunwayState)

//-------------------------------------------------------------------------------------------------
/*
	Success: a new suitable airfield has appeared
	Failure: shouldn't normally happen
*/
class RA3JetCirclingDeadAirfieldState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetCirclingDeadAirfieldState, "RA3JetCirclingDeadAirfieldState")
protected:
	// snapshot interface	 STUBBED.
	// The state will check immediately after a load game, but I think that's ok.  jba.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};

private:
	Int m_checkAirfield;

	// only recheck for new airfields every second or so (OpenCNC (R11.5 (6)): was an enum)
	static Int howOftenToCheck() { return LOGICFRAMES_PER_SECOND; }

public:
	RA3JetCirclingDeadAirfieldState( StateMachine *machine ) :
		State( machine, "RA3JetCirclingDeadAirfieldState"),
		m_checkAirfield(0) { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
		{
			return STATE_FAILURE;
		}

		// obscure case: if the jet wasn't spawned, but just placed directly on the map,
		// it might not have an owning airfield, and it might be trying to return
		// simply due to being idle, not out of ammo. so check and don't die in that
		// case, but just punt back out to idle.
		if (!jetAI->isOutOfSpecialReloadAmmo() && jet->getProducerID() == INVALID_ID)
		{
			return STATE_FAILURE;
		}

		// just stay where we are.
		jetAI->setLocomotorGoalNone();

		m_checkAirfield = howOftenToCheck();

		//Play the "low fuel" voice whenever the craft is circling above the airfield.
		AudioEventRTS soundToPlay = *jet->getTemplate()->getPerUnitSound( "VoiceLowFuel" );
		soundToPlay.setObjectID( jet->getID() );
		TheAudio->addAudioEvent( &soundToPlay );

		return STATE_CONTINUE;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
		{
			return STATE_FAILURE;
		}

		// just stay where we are.
		jetAI->setLocomotorGoalNone();

		Real damageRate = jetAI->friend_getOutOfAmmoDamagePerSecond();
		if (damageRate > 0)
		{
			// convert to damage/sec to damage/frame
			damageRate *= SECONDS_PER_LOGICFRAME_REAL;
			// since it's a percentage, multiply times the max health
			damageRate *= jet->getBodyModule()->getMaxHealth();

			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
			damageInfo.in.m_deathType = DEATH_NORMAL;
			damageInfo.in.m_sourceID = INVALID_ID;
			damageInfo.in.m_amount = damageRate;
			jet->attemptDamage( &damageInfo );
		}

		if (--m_checkAirfield <= 0)
		{
			m_checkAirfield = howOftenToCheck();
			Object* airfield = findSuitableAirfield( jet );
			if (airfield)
			{
				jet->setProducer(airfield);
				return STATE_SUCCESS;
			}
		}

		return STATE_CONTINUE;
	}

};
EMPTY_DTOR(RA3JetCirclingDeadAirfieldState)

//-------------------------------------------------------------------------------------------------
/*
	OpenCNC (Red Alert 3, R6.6): a transport helicopter (the Twinblade) lands where it is, on the nearest clear ground,
	for its passengers to get in or out (as the engine's Chinook does).
	Success: it is down (no longer flying)
	Failure: reset
*/
static Real ra3VerticalStep( const RA3Locomotor *loco, Real left );
static void ra3HoldAt( Object *jet, const Coord3D &at );
static Bool ra3SlideToward( Coord3D &at, const Coord3D &to, const RA3Locomotor *loco );

class RA3LandHereState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3LandHereState, "RA3LandHereState")
protected:
	virtual void crc( Xfer *xfer ) override {}
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferCoord3D(&m_dest);
	}
	virtual void loadPostProcess() override {}

private:
	Coord3D m_dest;

public:
	RA3LandHereState( StateMachine *machine ) : State( machine, "RA3LandHereState" ) { m_dest.zero(); }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;
		jetAI->friend_setLandingInProgress(true);
		jet->setModelConditionState(MODELCONDITION_LANDING);
		jet->getPhysics()->scrubVelocity2D(0);
		jetAI->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		if (loco)
		{
			loco->setUsePreciseZPos(true);
			loco->setUltraAccurate(true);
		}
		// the nearest clear ground under it
		m_dest = *jet->getPosition();
		Coord3D clear;
		FindPositionOptions options;
		options.maxRadius = jet->getGeometryInfo().getBoundingCircleRadius() * 10.0f;
		if (ThePartitionManager->findPositionAround(&m_dest, &options, &clear))
			m_dest = clear;
		PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&m_dest, true);
		m_dest.z = TheTerrainLogic->getLayerHeight(m_dest.x, m_dest.y, layer);
		return STATE_CONTINUE;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		const Bool heliBoardOld = (GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_TRANSPORT_OLD") && GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_TRANSPORT_OLD")[0] == '1') ||
			(GGC_LOGIC_ENV("GGC_RA3_HELI_TRANSPORT_BOARD_OLD") && GGC_LOGIC_ENV("GGC_RA3_HELI_TRANSPORT_BOARD_OLD")[0] == '1');
		const char *twinVehOld = GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_VEHICLE_OLD");
		const Bool exactDescent = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(twinVehOld != nullptr && twinVehOld[0] == '1');
		if (!heliBoardOld && RA3Pathfinder::ra3Rules4Game())
		{
			const ContainModuleInterface *contain = jet->getContain();
			const Bool waiting = contain && contain->hasObjectsWantingToEnterOrExit();
			if (!waiting && jetAI->friend_getPendingCommandType() != AICMD_EVACUATE && jetAI->friend_getPendingCommandType() != AICMD_EXIT)
				return STATE_FAILURE;
			const RA3Locomotor *loco = jetAI->getRA3CurLocomotor();
			if (loco != nullptr && loco->getRA3TakeOffAndLandingSpeed() > 0.0f)
			{
				Coord3D at = *jet->getPosition();
				if (exactDescent)
				{
					// Retail 0x006FAF10 + 0x007F3660: slide XY over landing spot, step Z with TakeOffAndLandingEasing /
					// SlowDownDelta / SlowDownTime, and set locomotor explicit goal to current `at` (NOT ground `m_dest`,
					// which caused GravityMultiplier=30 free-fall on top of vStep!).
					const Bool over = ra3SlideToward(at, m_dest, loco);
					const Real leftZ = fabs(at.z - m_dest.z);
					const Real vStep = ra3VerticalStep(loco, leftZ);
					if (leftZ <= vStep || leftZ <= 0.01f)
						at.z = m_dest.z;
					else
						at.z += (m_dest.z > at.z) ? vStep : -vStep;
					jetAI->setLocomotorGoalPositionExplicit(at);
					ra3HoldAt(jet, at);
					if (over && fabs(at.z - m_dest.z) <= 1.0f)
						return STATE_SUCCESS;
					return STATE_CONTINUE;
				}
				const Real dx = m_dest.x - at.x, dy = m_dest.y - at.y, d2d = sqrtf(dx * dx + dy * dy);
				const Real hStep = loco->getMaxSpeedForCondition(BODY_PRISTINE);
				if (hStep > 0.0f && d2d > hStep)
				{
					at.x += dx * hStep / d2d;
					at.y += dy * hStep / d2d;
				}
				else
				{
					at.x = m_dest.x;
					at.y = m_dest.y;
				}
				const Real leftZ = fabs(at.z - m_dest.z);
				const Real vStep = loco->getRA3TakeOffAndLandingSpeed();
				if (leftZ <= vStep)
					at.z = m_dest.z;
				else
					at.z += (m_dest.z > at.z) ? vStep : -vStep;
				jet->setPosition(&at);
				if (PhysicsBehavior *phys = jet->getPhysics())
				{
					phys->scrubVelocity2D(0.0f);
					phys->scrubVelocityZ(0.0f);
				}
			}
		}
		jetAI->setLocomotorGoalPositionExplicit(m_dest);
		const Real THRESH = 3.0f;
		const Coord3D *at = jet->getPosition();
		const Real dx = at->x - m_dest.x, dy = at->y - m_dest.y, dz = at->z - m_dest.z;
		if (dx * dx + dy * dy + dz * dz <= THRESH * THRESH)
			return STATE_SUCCESS;
		return STATE_CONTINUE;
	}

	virtual void onExit( StateExitType status ) override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if (!jetAI)
			return;
		jet->clearModelConditionState(MODELCONDITION_LANDING);
		jetAI->friend_setLandingInProgress(false);
		RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		if (loco)
		{
			loco->setUsePreciseZPos(false);
			loco->setUltraAccurate(false);
		}
		// down: on its ground locomotor till it flies again
		if (status == EXIT_NORMAL && !jet->isEffectivelyDead())
			jetAI->friend_ra3SetLandedHere();
	}
};
EMPTY_DTOR(RA3LandHereState)

//-------------------------------------------------------------------------------------------------
/*
	Success: we returned to the dead-airfield location
	Failure: shouldn't normally happen
*/
class RA3JetReturningToDeadAirfieldState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetReturningToDeadAirfieldState, "RA3JetReturningToDeadAirfieldState")
public:
	RA3JetReturningToDeadAirfieldState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "RA3JetReturningToDeadAirfieldState") { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
		{
			return STATE_FAILURE;
		}

		setAdjustsDestination(true);
		m_goalPosition = *jetAI->friend_getProducerLocation();

		return SageAIInternalMoveToState::onEnter();
	}

};
EMPTY_DTOR(RA3JetReturningToDeadAirfieldState)

//-------------------------------------------------------------------------------------------------
// This solution uses the
// http://www.faqs.org/faqs/graphics/algorithms-faq/
// Subject 1.03
static Bool intersectInfiniteLine2D
(
	Real ax, Real ay, Real ao,
	Real cx, Real cy, Real co,
	Real& ix, Real& iy
)
{
	Real bx = ax + Cos(ao);
	Real by = ay + Sin(ao);
	Real dx = cx + Cos(co);
	Real dy = cy + Sin(co);

	Real denom = ((bx - ax) * (dy - cy) - (by - ay) * (dx - cx));
	if (denom == 0.0f)
	{
		// the lines are parallel.
		return false;
	}

	// The lines intersect.
	Real r = ((ay - cy) * (dx - cx) - (ax - cx) * (dy - cy) ) / denom;
	ix = ax + r * (bx - ax);
	iy = ay + r * (by - ay);
	return true;
}

//-------------------------------------------------------------------------------------------------
/*
	Success: we are on the ground at the runway start
	Failure: we are unable to get on the ground
*/
class RA3JetTaxiState : public SageAIMoveOutOfTheWayState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetTaxiState, "RA3JetTaxiState")
private:
	TaxiType m_taxiMode;
public:
	RA3JetTaxiState( StateMachine *machine, TaxiType m ) : m_taxiMode(m), SageAIMoveOutOfTheWayState( machine ) { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		jetAI->setCanPathThroughUnits(true);
		jetAI->friend_setTakeoffInProgress(m_taxiMode != TO_PARKING);
		jetAI->friend_setLandingInProgress(m_taxiMode == TO_PARKING);
		jetAI->friend_setTaxiInProgress(true);

		if( m_taxiMode == TO_PARKING )
		{
			//Instantly reload flares.
			CountermeasuresBehaviorInterface *cbi = jet->getCountermeasuresBehaviorInterface();
			if( cbi )
			{
				cbi->reloadCountermeasures();
			}
		}

		jetAI->friend_setAllowAirLoco(false);
		jetAI->chooseLocomotorSet(LOCOMOTORSET_TAXIING);
		DEBUG_ASSERTCRASH(jetAI->getRA3CurLocomotor(), ("no loco"));

		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
#if RETAIL_COMPATIBLE_CRC
			return STATE_SUCCESS;
#else
			return STATE_FAILURE;
#endif

		ParkingPlaceBehaviorInterface::PPInfo ppinfo;
		if (!pp->reserveSpace(jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo))
			return STATE_FAILURE;	// full?

		Coord3D intermedPt;
		Bool intermed = false;
		Real orient = DETMATH_atan2(ppinfo.runwayPrep.y - ppinfo.parkingSpace.y, ppinfo.runwayPrep.x - ppinfo.parkingSpace.x);
		if (fabs(stdAngleDiff(orient, ppinfo.parkingOrientation)) > PI/128)
		{
			intermedPt.z = (ppinfo.parkingSpace.z + ppinfo.runwayPrep.z) * 0.5f;
			intermed = intersectInfiniteLine2D(
				ppinfo.parkingSpace.x, ppinfo.parkingSpace.y, ppinfo.parkingOrientation,
				ppinfo.runwayPrep.x, ppinfo.runwayPrep.y, ppinfo.parkingOrientation + PI/2,
				intermedPt.x, intermedPt.y);
		}

		jetAI->destroyPath();
		Path *movePath;
		movePath = Path::create();
		Coord3D pos = *jet->getPosition();
		movePath->prependNode( &pos, LAYER_GROUND );
		movePath->markOptimized();

		if (m_taxiMode == TO_PARKING)
		{
			if( jet->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
			{
				//We're on an aircraft carrier.
				const std::vector<Coord3D> *pTaxiLocations = pp->getTaxiLocations( jet->getID() );
				if( pTaxiLocations )
				{
					std::vector<Coord3D>::const_iterator it;
					for( it = pTaxiLocations->begin(); it != pTaxiLocations->end(); it++ )
					{
						movePath->appendNode( &(*it), LAYER_GROUND );
					}
				}

				//We just landed... see if we can get a better space forward so we don't stop and pause
				//at our initially assigned spot.
				Coord3D pos;
				pp->calcBestParkingAssignment( jet->getID(), &pos );

				movePath->appendNode( &pos, LAYER_GROUND );
			}
			else
			{
				//We're on a normal airfield
				movePath->appendNode( &ppinfo.runwayPrep, LAYER_GROUND );
				if (intermed)
					movePath->appendNode( &intermedPt, LAYER_GROUND );
				movePath->appendNode( &ppinfo.parkingSpace, LAYER_GROUND );
			}
		}
		else if (m_taxiMode == FROM_PARKING)
		{
			if( jet->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
			{
				if( !(ppinfo.runwayStart == ppinfo.runwayPrep) )
				{
					movePath->appendNode( &ppinfo.runwayStart, LAYER_GROUND );
				}
			}
			else
			{
				if (intermed)
					movePath->appendNode( &intermedPt, LAYER_GROUND );
				movePath->appendNode( &ppinfo.runwayPrep, LAYER_GROUND );
				movePath->appendNode( &ppinfo.runwayStart, LAYER_GROUND );
			}
		}
		else if (m_taxiMode == FROM_HANGAR)
		{
			if( jet->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
			{
				//Aircraft carrier
				if( jet->testStatus( OBJECT_STATUS_REASSIGN_PARKING ) )
				{
					//This status means we are being reassigned a parking space. We're not actually moving from the
					//hangar. So simply move to the new parking spot which was just switched from under us in
					//FlightDeckBehavior::update()
					jet->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_REASSIGN_PARKING ) );
					movePath->appendNode( &ppinfo.runwayPrep, LAYER_GROUND );
				}
				else
				{
					const std::vector<Coord3D> *pCreationLocations = pp->getCreationLocations( jet->getID() );
					if( !pCreationLocations )
					{
						DEBUG_CRASH( ("No creation locations specified for runway for JetAIBehavior -- taxiing from hanger (Kris).") );
						return STATE_FAILURE;
					}
					std::vector<Coord3D>::const_iterator it;
					Bool firstNode = TRUE;
					for( it = pCreationLocations->begin(); it != pCreationLocations->end(); it++ )
					{
						if( firstNode )
						{
							//Skip the first node because it's the creation location.
							firstNode = FALSE;
							continue;
						}
						movePath->appendNode( &(*it), LAYER_GROUND );
					}
					movePath->appendNode( &ppinfo.runwayPrep, LAYER_GROUND );
				}
			}
			else
			{
				//Airfield
 				movePath->appendNode( &ppinfo.parkingSpace, LAYER_GROUND );
			}
		}

		m_waitingForPath = FALSE;
		TheAI->pathfinder()->setDebugPath(movePath);

		setAdjustsDestination(false);	// precision is necessary

		jetAI->friend_setPath( movePath );
		DEBUG_ASSERTCRASH(jetAI->getRA3CurLocomotor(), ("no loco"));
		jetAI->getRA3CurLocomotor()->setUsePreciseZPos(true);
		jetAI->getRA3CurLocomotor()->setUltraAccurate(true);
		jetAI->getRA3CurLocomotor()->setAllowInvalidPosition(true);
		jetAI->ignoreObstacleID(jet->getProducerID());

		StateReturnType ret = SageAIMoveOutOfTheWayState::onEnter();
		return ret;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		if( m_taxiMode == TO_PARKING || m_taxiMode == FROM_HANGAR )
		{
			//Keep checking to see if there is a better spot as it moves forward. If we find a better spot, then
			//append the position to our move.
			ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
			Coord3D bestPos;
			Int oldIndex, newIndex;
			// Check pp for null, as it is possible for your airfield to get destroyed while taxiing.jba [8/27/2003]
			if( pp!=nullptr && pp->calcBestParkingAssignment( jet->getID(), &bestPos, &oldIndex, &newIndex ) )
			{
				Path *path = jetAI->friend_getPath();
				if( path )
				{
					path->appendNode( &bestPos, LAYER_GROUND );
				}
			}
		}

		return SageAIMoveOutOfTheWayState::update();
	}

	virtual void onExit( StateExitType status ) override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if (jetAI)
		{
			if (RA3Locomotor *loco = jetAI->getRA3CurLocomotor())
			{
				loco->setUsePreciseZPos(false);
				loco->setUltraAccurate(false);
				loco->setAllowInvalidPosition(false);
			}
			jetAI->friend_setTakeoffInProgress(false);
			jetAI->friend_setLandingInProgress(false);
			jetAI->friend_setTaxiInProgress(false);
			jetAI->setCanPathThroughUnits(false);
		}

		SageAIMoveOutOfTheWayState::onExit(status);
	}

};
EMPTY_DTOR(RA3JetTaxiState)

//-------------------------------------------------------------------------------------------------
/*
	Success: we are on the ground at the runway start
	Failure: we are unable to get on the ground
*/
class RA3JetTakeoffOrLandingState : public SageAIFollowPathState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetTakeoffOrLandingState, "RA3JetTakeoffOrLandingState")
private:
	Real			m_maxLift;
	Real			m_maxSpeed;
#ifdef CIRCLE_FOR_LANDING
	Coord3D		m_circleForLandingPos;
#endif
	Bool			m_landing;
	Bool			m_landingSoundPlayed;

public:
	RA3JetTakeoffOrLandingState( StateMachine *machine, Bool landing ) : m_landing(landing), SageAIFollowPathState( machine, "RA3JetTakeoffOrLandingState" ) { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if (!jetAI)
			return STATE_FAILURE;

		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		jetAI->friend_setTakeoffInProgress(!m_landing);
		jetAI->friend_setLandingInProgress(m_landing);
		jetAI->friend_setAllowAirLoco(true);
		jetAI->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		DEBUG_ASSERTCRASH(loco, ("no loco"));
		loco->setMaxLift(BIGNUM);
		BodyDamageType bdt = jet->getBodyModule()->getDamageState();
		m_maxLift = loco->getMaxLift(bdt);
		m_maxSpeed = loco->getMaxSpeedForCondition(bdt);
		m_landingSoundPlayed = FALSE;
		if (m_landing)
		{
			loco->setMaxSpeedToMinSpeed();
		}
		else
		{
			loco->setMaxLift(0);
		}
		loco->setUsePreciseZPos(true);
		loco->setUltraAccurate(true);
		jetAI->ignoreObstacleID(jet->getProducerID());

		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
#if RETAIL_COMPATIBLE_CRC
			return STATE_SUCCESS;
#else
			return STATE_FAILURE;
#endif

		ParkingPlaceBehaviorInterface::PPInfo ppinfo;
		if (!pp->reserveSpace(jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo))
		{
			// it's full.
			return STATE_FAILURE;
		}

		// only check this for landing; we might have already given up the reservation to the guy behind us for takeoff
		if (m_landing)
		{
			if (!pp->reserveRunway(jet->getID(), m_landing))
			{
				DEBUG_CRASH(("we should never get to this state unless we have a runway available"));
				return STATE_FAILURE;
			}
		}

		std::vector<Coord3D> path;
		if (m_landing)
		{
#ifdef CIRCLE_FOR_LANDING
			m_circleForLandingPos = ppinfo.runwayApproach;
			m_circleForLandingPos.z = (ppinfo.runwayEnd.z + ppinfo.runwayApproach.z)*0.5f;
#else
			path.push_back(ppinfo.runwayApproach);
#endif
			if( jet->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
			{
				//Assigned to an aircraft carrier which has separate landing strips.
				path.push_back( ppinfo.runwayLandingStart );
				path.push_back( ppinfo.runwayLandingEnd );
			}
			else
			{
				//Assigned to an airstrip -- land the same way we took off but in reverse.
				path.push_back(ppinfo.runwayEnd);
				path.push_back(ppinfo.runwayStart);
			}
		}
		else
		{
			ppinfo.runwayEnd.z = ppinfo.runwayApproach.z;
			path.push_back(ppinfo.runwayEnd);
			path.push_back(ppinfo.runwayExit);
		}

		setAdjustsDestination(false);	// precision is necessary
		setAdjustFinalDestination(false); // especially at the endpoint!

		jetAI->friend_setGoalPath( &path );

		StateReturnType ret = SageAIFollowPathState::onEnter();

		return ret;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		if (m_landing)
		{
#ifdef CIRCLE_FOR_LANDING
			if (jet->getPosition()->z > m_circleForLandingPos.z)
			{
				const Real THRESH = 4.0f;
				jetAI->getRA3CurLocomotor()->setAltitudeChangeThresholdForCircling(THRESH);
				jetAI->setLocomotorGoalPositionExplicit(m_circleForLandingPos);
				return STATE_CONTINUE;
			}
			else
#endif
			{
				jetAI->getRA3CurLocomotor()->setMaxLift(BIGNUM);
#ifdef CIRCLE_FOR_LANDING
				jetAI->getRA3CurLocomotor()->setAltitudeChangeThresholdForCircling(0);
#endif
			}

			if( !m_landingSoundPlayed )
			{
				ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
				Real zPos = jet->getPosition()->z;
				Real zSlop = 0.25f;
				PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination( jet->getPosition() );
				Real groundZ = TheTerrainLogic->getLayerHeight( jet->getPosition()->x, jet->getPosition()->y, layer );
				if( pp )
				{
					groundZ += pp->getLandingDeckHeightOffset();
				}

				if( zPos - zSlop <= groundZ )
				{
					m_landingSoundPlayed = TRUE;
					AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_aircraftWheelScreech;
					soundToPlay.setPosition( jet->getPosition() );
					TheAudio->addAudioEvent( &soundToPlay );
				}
			}
		}
		else
		{
			ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
			if (pp)
				pp->transferRunwayReservationToNextInLineForTakeoff(jet->getID());

			//Calculate the distance of the jet from the end of the runway as a ratio from the start.
			//As it approaches the end of the runway, the plane will gain more lift, even if it's already
			//going quickly. Using speed for lift is bad in the case of the aircraft carrier, because
			//we don't want it to take off quickly.
			ParkingPlaceBehaviorInterface::PPInfo ppinfo;
			pp->calcPPInfo( jet->getID(), &ppinfo );
			Coord3D vector = ppinfo.runwayEnd;
			vector.sub( *jet->getPosition() );
			Real dist = vector.length();

			Real ratio = 1.0f - (dist / ppinfo.runwayTakeoffDist);
			ratio *= ratio; //dampen it....
			if (ratio < 0.0f) ratio = 0.0f;
			if (ratio > 1.0f) ratio = 1.0f;
			jetAI->getRA3CurLocomotor()->setMaxLift(m_maxLift * ratio);
		}

		StateReturnType ret = SageAIFollowPathState::update();
		return ret;
	}

	virtual void onExit( StateExitType status ) override
	{
		SageAIFollowPathState::onExit(status);

		// just in case.
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return;

		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);
		jetAI->friend_enableAfterburners(false);

		// Paranoia checks - sometimes onExit is called when we are
		// shutting down, and not all pieces are valid.  CurLocomotor
		// is definitely null in some cases. jba.
		RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		if (loco)
		{
			loco->setUsePreciseZPos(false);
			loco->setUltraAccurate(false);
			// don't restore lift if dead -- this may fight with JetSlowDeathBehavior!
			if (!jet->isEffectivelyDead())
				loco->setMaxLift(BIGNUM);
#ifdef CIRCLE_FOR_LANDING
			loco->setAltitudeChangeThresholdForCircling(0);
#endif
		}
		jetAI->ignoreObstacleID(INVALID_ID);
		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (!m_landing)
		{
			if (pp && !jetAI->friend_keepsParkingSpaceWhenAirborne())
				pp->releaseSpace(jet->getID());
		}
		if (pp)
			pp->releaseRunway(jet->getID());
	}
};
EMPTY_DTOR(RA3JetTakeoffOrLandingState)

//-------------------------------------------------------------------------------------------------
static Real calcDistSqr(const Coord3D& a, const Coord3D& b)
{
	return sqr(a.x-b.x) + sqr(a.y-b.y) + sqr(a.z-b.z);
}

//-------------------------------------------------------------------------------------------------
/*
	Success: we are on the ground at the runway start
	Failure: we are unable to get on the ground
*/
class RA3HeliTakeoffOrLandingState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3HeliTakeoffOrLandingState, "RA3HeliTakeoffOrLandingState")
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override
	{
		// empty. jba.
	}

	virtual void xfer( Xfer *xfer ) override
	{
		// version
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );

		// set on create. xfer->xferBool(&m_landing);
		xfer->xferCoord3D(&m_path[0]);
		xfer->xferCoord3D(&m_path[1]);
		xfer->xferInt(&m_index);
		xfer->xferCoord3D(&m_parkingLoc);
		xfer->xferReal(&m_parkingOrientation);
	}
	virtual void loadPostProcess() override
	{
		// empty. jba.
	}

private:
	Coord3D		m_path[2];
	Int				m_index;
	Coord3D		m_parkingLoc;
	Real			m_parkingOrientation;
	Bool			m_landing;
public:
	RA3HeliTakeoffOrLandingState( StateMachine *machine, Bool landing ) : m_landing(landing),
		State( machine, "RA3HeliTakeoffOrLandingState" ), m_index(0)
		{
			m_parkingLoc.zero();
		}

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		jetAI->friend_setTakeoffInProgress(!m_landing);
		jetAI->friend_setLandingInProgress(m_landing);
		jetAI->friend_setAllowAirLoco(true);
		jetAI->chooseLocomotorSet(LOCOMOTORSET_NORMAL);

		RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		DEBUG_ASSERTCRASH(loco, ("no loco"));
		loco->setUsePreciseZPos(true);
		loco->setUltraAccurate(true);
		jetAI->ignoreObstacleID(jet->getProducerID());

		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
#if RETAIL_COMPATIBLE_CRC
			return STATE_SUCCESS;
#else
			return STATE_FAILURE;
#endif

		Coord3D landingApproach;
		if (jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
		{
			if (m_landing)
			{
				m_parkingLoc = jetAI->friend_getLandingPosForHelipadStuff();
				m_parkingOrientation = jet->getOrientation();
			}
			else
			{
				m_parkingOrientation = jet->getOrientation();
				m_parkingLoc = *jet->getPosition();
			}
			landingApproach = m_parkingLoc;
			landingApproach.z += pp->getApproachHeight() + pp->getLandingDeckHeightOffset();
		}
		else
		{
			ParkingPlaceBehaviorInterface::PPInfo ppinfo;
			if (!pp->reserveSpace(jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo))
				return STATE_FAILURE;
			m_parkingLoc = ppinfo.parkingSpace;
			m_parkingOrientation = ppinfo.parkingOrientation;
			landingApproach = m_parkingLoc;
			landingApproach.z += (ppinfo.runwayApproach.z - ppinfo.runwayEnd.z);
		}

		if (m_landing)
		{
			m_path[0] = landingApproach;
			m_path[1] = m_parkingLoc;
		}
		else
		{
			m_path[0] = m_parkingLoc;
			m_path[1] = landingApproach;
			m_path[1].z = landingApproach.z;
		}
		m_index = 0;

		return STATE_CONTINUE;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

// I have disabled this because it is no longer necessary and is a bit funky lookin' (srj)
#ifdef NOT_IN_USE
		// magically position it correctly.
		jet->getPhysics()->scrubVelocity2D(0);
		Coord3D hoverloc = m_path[m_index];
		hoverloc.z = jet->getPosition()->z;
#if 1
		Coord3D pos = *jet->getPosition();
		Real dx = hoverloc.x - pos.x;
		Real dy = hoverloc.y - pos.y;
		Real dSqr = dx*dx+dy*dy;
		const Real DARN_CLOSE = 0.25f;
		if (dSqr < DARN_CLOSE)
		{
			jet->setPosition(&hoverloc);
		}
		else
		{
			Real dist = sqrtf(dSqr);
			if (dist<1) dist = 1;
			pos.x += PATHFIND_CELL_SIZE_F*dx/(dist*LOGICFRAMES_PER_SECOND);
			pos.y += PATHFIND_CELL_SIZE_F*dy/(dist*LOGICFRAMES_PER_SECOND);
			jet->setPosition(&pos);
		}
#else
		jet->setPosition(&hoverloc);
#endif
		jet->setOrientation(m_parkingOrientation);
#endif

		// OpenCNC (Red Alert 3, V4 5): an aircraft takes off straight up out of its pad (the original's test2 f4294-4306):
		// the point over the pad keeps its height (adjustDestination put it on the ground, so the takeoff ended at once and
		// it climbed slowly on its way, flying off from the pad sideways); up there once it is within
		// TakeOffAndLandingSlowDownDelta (25) of it. GGC_RA3_TAKEOFF_UP=0: as before
		const Bool ra3Up = !GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_UP") || GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_UP")[0] != '0';
		const Bool straightUp = ra3Up && TheGlobalData->m_ra3Only && !m_landing && m_index == 1;
		if (jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) || !m_landing)
		{
			const Real height = m_path[m_index].z;
			TheAI->pathfinder()->adjustDestination(jet, jetAI->getPathfindLocoProps(), &m_path[m_index]);
			TheAI->pathfinder()->updateGoal(jet, &m_path[m_index], LAYER_GROUND);
			if (straightUp)
				m_path[m_index].z = height;
		}

		jetAI->setLocomotorGoalPositionExplicit(m_path[m_index]);

		const Real THRESH = 3.0f;
		const Real THRESH_SQR = THRESH*THRESH;
		const Coord3D* a = jet->getPosition();
		const Coord3D* b = &m_path[m_index];
		Real distSqr = calcDistSqr(*a, *b);
		const Real RA3_UP_THERE = 25.0f;
		if (distSqr <= THRESH_SQR || (straightUp && a->z >= b->z - RA3_UP_THERE))
			++m_index;

		if (m_index >= 2)
			return STATE_SUCCESS;

		return STATE_CONTINUE;
	}

	virtual void onExit( StateExitType status ) override
	{
		// just in case.
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return;

		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);

		// Paranoia checks - sometimes onExit is called when we are
		// shutting down, and not all pieces are valid.  CurLocomotor
		// is definitely null in some cases. jba.
		RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		if (loco)
		{
			loco->setUsePreciseZPos(false);
			loco->setUltraAccurate(false);
			// don't restore lift if dead -- this may fight with JetSlowDeathBehavior!
			if (!jet->isEffectivelyDead())
				loco->setMaxLift(BIGNUM);
		}

		jetAI->ignoreObstacleID(INVALID_ID);
		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		static const Bool parkLog = getenv("GGC_RA3_PARKLOG") != nullptr;
		if (parkLog)
			fprintf(stderr, "[park] %u %s %u: %s, orient %.1f (parking %.1f)\n", TheGameLogic->getFrame(),
			        jet->getTemplate()->getName().str(), (unsigned)jet->getID(), m_landing ? "landed" : "took off",
			        jet->getOrientation() * 180 / PI, m_parkingOrientation * 180 / PI);
		if (m_landing)
		{
			jetAI->friend_setAllowAirLoco(false);
			jetAI->chooseLocomotorSet(LOCOMOTORSET_TAXIING);
			// OpenCNC (R10.11): a Red Alert 3 aircraft down in its hangar faces as the hangar says (the original: toward
			// the runway; the user's issue 7). It turned there in the air (RA3AirHoverOrientState), drifted on the way
			// down, and on its taxiing locomotor then turned to face its goal, its own place: always 0
			// (GGC_RA3_PARKFACE=0: as before, to compare)
			const Bool parkFace = !GGC_LOGIC_ENV("GGC_RA3_PARKFACE") || GGC_LOGIC_ENV("GGC_RA3_PARKFACE")[0] != '0';
			if (parkFace && TheGlobalData->m_ra3Only && status == EXIT_NORMAL && !jet->isEffectivelyDead() &&
			    !jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
			{
				jet->setOrientation(m_parkingOrientation);
				jetAI->setLocomotorGoalOrientation(m_parkingOrientation);
			}
		}
		else
		{
			if (pp && !jetAI->friend_keepsParkingSpaceWhenAirborne())
				pp->releaseSpace(jet->getID());
		}
	}

};
EMPTY_DTOR(RA3HeliTakeoffOrLandingState)

//-------------------------------------------------------------------------------------------------
/// 1013 UnitAIParkOrientState (vtable C5B2A8: 8004B0 / 7F3800 / 800540; RA3AirHoverOrientState, below)
static State *makeParkOrient( StateMachine *machine );

//-------------------------------------------------------------------------------------------------
class RA3JetPauseBeforeTakeoffState : public SageAIFaceState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetPauseBeforeTakeoffState, "RA3JetPauseBeforeTakeoffState")
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override
	{
		// empty. jba.
	}

	virtual void xfer( Xfer *xfer ) override
	{
		// version
#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
		XferVersion currentVersion = 1;
#else
		XferVersion currentVersion = 2;
#endif
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );

		// set on create. xfer->xferBool(&m_landing);
		xfer->xferUnsignedInt(&m_whenTakeoff);
		xfer->xferUnsignedInt(&m_whenTransfer);

#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
		if (version <= 1)
		{
			xfer->xferBool(&m_afterburners);
			xfer->xferBool(&m_resetTimer);
		}
#else
		if (version <= 1)
		{
			Bool afterburners = false;
			Bool resetTimer = false;
			xfer->xferBool(&afterburners);
			xfer->xferBool(&resetTimer);
		}
#endif

		xfer->xferObjectID(&m_waitedForTaxiID);
	}

	virtual void loadPostProcess() override
	{
		// empty. jba.
	}

private:
	UnsignedInt		m_whenTakeoff;
	UnsignedInt		m_whenTransfer;
	ObjectID			m_waitedForTaxiID;
#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
	Bool					m_resetTimer;
	Bool					m_afterburners;
#endif

#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
	Bool findWaiter()
	{
		Object* jet = getMachineOwner();
		ParkingPlaceBehaviorInterface* pp = getPP(getMachineOwner()->getProducerID());
		if (pp)
		{
			Int count = pp->getRunwayCount();
			for (Int i = 0; i < count; ++i)
			{
				Object* otherJet = TheGameLogic->findObjectByID( pp->getRunwayReservation( i, RESERVATION_TAKEOFF ) );
				if (otherJet == nullptr || otherJet == jet)
					continue;

				AIUpdateInterface* ai = otherJet->getAIUpdateInterface();
				if (ai == nullptr)
					continue;

				if (ai->getCurrentStateID() == TAXI_TO_TAKEOFF)
				{
					if (m_waitedForTaxiID == INVALID_ID)
					{
						m_waitedForTaxiID = otherJet->getID();
					}
					return true;
				}
			}
		}
		return false;
	}
#else
	Object* findJetToWaitFor() const
	{
		const Object* thisJet = getMachineOwner();
		ParkingPlaceBehaviorInterface* pp = getPP(getMachineOwner()->getProducerID());

		if (pp != nullptr)
		{
			const Int thisJetRunway = pp->getRunwayIndex(thisJet->getID());
			const Int runwayCount = pp->getRunwayCount();

			for (Int runway = 0; runway < runwayCount; ++runway)
			{
				if (runway == thisJetRunway)
					continue;

				Object* otherJet = TheGameLogic->findObjectByID(pp->getRunwayReservation(runway, RESERVATION_TAKEOFF));
				if (otherJet == nullptr)
					continue;

				AIUpdateInterface* ai = otherJet->getAIUpdateInterface();
				if (ai == nullptr)
					continue;

				if (ai->getCurrentStateID() != TAXI_TO_TAKEOFF)
					continue;
				
				return otherJet;
			}
		}
		return nullptr;
	}
#endif

public:
	RA3JetPauseBeforeTakeoffState( StateMachine *machine )
		: SageAIFaceState(machine, false)
		, m_whenTakeoff(0)
		, m_whenTransfer(0)
		, m_waitedForTaxiID(INVALID_ID)
#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
		, m_resetTimer(false)
		, m_afterburners(false)
#endif
	{
		// nothing
	}

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		jetAI->friend_setTakeoffInProgress(true);
		jetAI->friend_setLandingInProgress(false);

		m_whenTakeoff = 0;
		m_whenTransfer = 0;
		m_waitedForTaxiID = INVALID_ID;
#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
		m_resetTimer = false;
		m_afterburners = false;
#endif

		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
			return STATE_SUCCESS;	// no airfield? just skip this step.

		ParkingPlaceBehaviorInterface::PPInfo ppinfo;
		if (!pp->reserveSpace(jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo))
			return STATE_SUCCESS;	// full?

		getMachine()->setGoalPosition(&ppinfo.runwayEnd);

		return SageAIFaceState::onEnter();
	}

#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		// always call this.
		StateReturnType superStatus = SageAIFaceState::update();

		if (findWaiter())
			return STATE_CONTINUE;

		UnsignedInt now = TheGameLogic->getFrame();
		if (!m_resetTimer)
		{
			// we had to wait, but now everyone else is ready, so restart our countdown.
			m_whenTakeoff = now + jetAI->friend_getTakeoffPause();
			if (m_waitedForTaxiID == INVALID_ID)
			{
				m_waitedForTaxiID = jet->getID();	// just so we don't pick up anyone else
				m_whenTransfer = now + 1;
			}
			else
			{
				m_whenTransfer = now + 2;	// 2 seems odd, but is correct
			}
			m_resetTimer = true;
		}

		if (!m_afterburners)
		{
			jetAI->friend_enableAfterburners(true);
			m_afterburners = true;
		}

		DEBUG_ASSERTCRASH(m_whenTakeoff != 0, ("hmm"));
		DEBUG_ASSERTCRASH(m_whenTransfer != 0, ("hmm"));

			// once we start the final wait, release the runways for guys behind us, so they can start taxiing
		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp && now >= m_whenTransfer)
		{
			pp->transferRunwayReservationToNextInLineForTakeoff(jet->getID());
		}

		if (now >= m_whenTakeoff)
			return superStatus;

		return STATE_CONTINUE;
	}
#else
	// TheSuperHackers @bugfix Reimplements the update to wait for another Jet on another runway.
	// If this must work with more than 2 runways, then this logic needs another look.
	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);

		if (jet->isEffectivelyDead())
			return STATE_FAILURE;

		// always call this.
		StateReturnType superStatus = SageAIFaceState::update();

		if (Object* otherJet = findJetToWaitFor())
		{
			// Found a jet on another runway to wait for.
			if (m_waitedForTaxiID == INVALID_ID)
			{
				// Save the other Jet to wait for.
				m_waitedForTaxiID = otherJet->getID();
			}

			if (m_waitedForTaxiID == otherJet->getID())
			{
				// Wait for the other Jet to get ready.
				return STATE_CONTINUE;
			}
		}

		const UnsignedInt now = TheGameLogic->getFrame();

		if (m_whenTakeoff == 0)
		{
			// The other Jet (if any) is ready. Prepare runway transfer and takeoff.
			// Transfer the runway after one or two frames earliest to give the other
			// Jet a chance to update as well before the runway is transferred.
			if (m_waitedForTaxiID == INVALID_ID)
			{
				// Do not wait for any other Jet from now on.
				m_waitedForTaxiID = jet->getID();
				m_whenTransfer = now + 1;
			}
			else
			{
				m_whenTransfer = now + 2; // 2 seems odd, but is correct
			}

			// Take off soon, but not before the runway transfer.
			m_whenTakeoff = std::max(m_whenTransfer, now + jetAI->friend_getTakeoffPause());
			jetAI->friend_enableAfterburners(true);
		}
		else
		{
			// once we start the final wait, release the runways for guys behind us, so they can start taxiing
			if (now >= m_whenTransfer)
			{
				if (ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID()))
				{
					pp->transferRunwayReservationToNextInLineForTakeoff(jet->getID());
				}
				// Do not transfer the runway again in the next update.
				m_whenTransfer = ~0u;
			}

			if (now >= m_whenTakeoff)
			{
				// Ready to take off!
				return superStatus;
			}
		}

		return STATE_CONTINUE;
	}
#endif

	virtual void onExit(StateExitType status) override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);
		SageAIFaceState::onExit(status);
	}

};
EMPTY_DTOR(RA3JetPauseBeforeTakeoffState)

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, S-11; test16-2 B1, claude_docs/test16_2_B1_B2_decode_p2.md sections 3 / 5, E3: a Vindicator frozen 24
// frames after landing on its pad reloaded nothing in its 720 frozen frames (its first missile normally 75 after landing)
// and was full within 230 frames of the thaw): the reload on the pad (1014, this state) leaves out the frames its owner is
// frozen (RA3SecondaryDamageTracker::frozenFrames: our freeze, the DISABLE effect's DISABLED_SUBDUED with UNDER_FROZEN).
// Which of the original's clocks stops (1014's, the whole machine's, the weapon's) the recording cannot tell. STAND-IN:
// after the thaw it goes on where it stopped (going on or starting again: not recorded, both within the 230). Rules 4
// proper (RA3, rules version 3 up, physics); GGC_RA3_FREEZE_RELOAD_OLD=1: the frozen frames count, as before (round 24
// B 24.2.5's reading: 1014 times by the logic frames)
static Bool ra3FreezeStopsReload( const Object *jet )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FREEZE_RELOAD_OLD") && GGC_LOGIC_ENV("GGC_RA3_FREEZE_RELOAD_OLD")[0] == '1';
	return !old && TheGlobalData->m_ra3Only && OpenCNCRules::ruleSetOf( jet ) == OpenCNCRules::RULESET_RA3 &&
		OpenCNCRules::version() >= 3 && OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS );
}

class RA3JetReloadAmmoState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetReloadAmmoState, "RA3JetReloadAmmoState")
private:
	UnsignedInt		m_reloadTime;
	UnsignedInt		m_reloadDoneFrame;
	UnsignedInt		m_ra3FrozenAtEnter = 0;	///< (S-11) RA3SecondaryDamageTracker::frozenFrames at the enter

protected:

	// snapshot interface
	virtual void crc( Xfer *xfer ) override
	{
		// empty. jba.
	}

	virtual void xfer( Xfer *xfer ) override
	{
		// version
		// 2: (OpenCNC, S-11) the frozen frames at the enter
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );

		// set on create. xfer->xferBool(&m_landing);
		xfer->xferUnsignedInt(&m_reloadTime);
		xfer->xferUnsignedInt(&m_reloadDoneFrame);
		if (version >= 2)
			xfer->xferUnsignedInt(&m_ra3FrozenAtEnter);
	}
	virtual void loadPostProcess() override
	{
		// empty. jba.
	}

public:
	RA3JetReloadAmmoState( StateMachine *machine ) : State( machine, "RA3JetReloadAmmoState") { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;

		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);
		jetAI->friend_setUseSpecialReturnLoco(false);

		m_reloadTime = 0;
		const char *rtbOldEnv = GGC_LOGIC_ENV("GGC_RA3_RELOAD_1014_RTB_OLD");
		const Bool rtb1014 = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(rtbOldEnv != nullptr && rtbOldEnv[0] == '1');
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT;	++i)
		{
			const Weapon* w = jet->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (w == nullptr)
				continue;
			// (rules 4, E274 12-18, RELOAD_1014_RTB: R52TA-16 = R52-09, 713020 / 7ECBA0, E2 + t52a 1006 3460->3610 E3) only
			// RETURN_TO_BASE weapons count toward 1014's duration, with t0 = (ceil(min*15) + ceil(max*15) + 1) >> 1 and
			// unsigned integer division (t0 * (clip - rounds)) / clip. =1: all weapons and signed rt, as before
			if (rtb1014 && w->getReloadType() != RETURN_TO_BASE_TO_RELOAD)
				continue;

			// (rules 4, E253 12-14, BIRTH_RELOAD_ALL: 713020 reads +0x1C, full while it reloads, R51A-9, E2; t51b + t52a E3:
			// BIRTH_RELOAD_ALL confirmed final by R52-09) the clip's rounds (Weapon::ra3ReadsClipRounds); =1: as before
			Int remaining = RA3Weapon::ra3ReadsClipRounds(jet) ? (Int)RA3Weapon::orNone(w).ra3ClipRounds() : (Int)w->getRemainingAmmo();
			Int clipSize = w->getClipSize();
			Int rt = 0;
			if (rtb1014 && RA3WeaponTemplate::of(w->getTemplate()).hasRA3Times())
			{
				const UnsignedInt a = RA3WeaponTemplate::of(w->getTemplate()).getRA3TimeMin(RA3WeaponTemplate::RA3_TIME_RELOAD);
				const UnsignedInt b = RA3WeaponTemplate::of(w->getTemplate()).getRA3TimeMax(RA3WeaponTemplate::RA3_TIME_RELOAD);
				const UnsignedInt t0 = (a + b + 1u) >> 1;
				if (clipSize > 0)
				{
					const UnsignedInt needed = remaining < clipSize ? (UnsignedInt)(clipSize - remaining) : 0u;
					rt = (Int)((t0 * needed) / (UnsignedInt)clipSize);
				}
				else
				{
					rt = (Int)t0;
				}
			}
			else
			{
				rt = w->getClipReloadTime(jet);
				if (clipSize > 0)
				{
					// bias by amount empty.
					Int needed = clipSize - remaining;
					rt = (rt * needed) / clipSize;
				}
			}
			if (rt > m_reloadTime)
				m_reloadTime = rt;
		}

		if (m_reloadTime < 1)
			m_reloadTime = 1;
		m_reloadDoneFrame = m_reloadTime + TheGameLogic->getFrame();
		m_ra3FrozenAtEnter = RA3SecondaryDamageTracker::frozenFrames(jet);	// (S-11)
		return STATE_CONTINUE;
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();

#if !RETAIL_COMPATIBLE_CRC
		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
			return STATE_FAILURE;
#endif

		UnsignedInt now = TheGameLogic->getFrame();
		// (OpenCNC, rules 4, S-11) the frames frozen since the enter put the end off (ra3FreezeStopsReload)
		UnsignedInt doneFrame = m_reloadDoneFrame;
		if (ra3FreezeStopsReload(jet))
			doneFrame += RA3SecondaryDamageTracker::frozenFrames(jet) - m_ra3FrozenAtEnter;
		const char *rtbOldEnv = GGC_LOGIC_ENV("GGC_RA3_RELOAD_1014_RTB_OLD");
		const Bool rtb1014 = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(rtbOldEnv != nullptr && rtbOldEnv[0] == '1');
		Bool allDone = true;
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT;	++i)
		{
			Weapon* w = jet->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (w == nullptr)
				continue;
			if (rtb1014 && w->getReloadType() != RETURN_TO_BASE_TO_RELOAD)
				continue;

			if (now >= doneFrame)
				w->setClipPercentFull(1.0f, false);
			else
				w->setClipPercentFull((Real)(m_reloadTime - (doneFrame - now)) / m_reloadTime, false);

			// (E253, BIRTH_RELOAD_ALL) the clip's rounds as above; =1: as before
			if ((RA3Weapon::ra3ReadsClipRounds(jet) ? (Int)RA3Weapon::orNone(w).ra3ClipRounds() : (Int)w->getRemainingAmmo()) != w->getClipSize())
				allDone = false;
		}

		if (allDone)
			return STATE_SUCCESS;

		return STATE_CONTINUE;
	}

	virtual void onExit(StateExitType status) override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);
	}

};
EMPTY_DTOR(RA3JetReloadAmmoState)

//-------------------------------------------------------------------------------------------------
/*
	Success: we are close enough to a friendly airfield to land
	Failure: we are unable to get close enough to a friendly airfield to land
*/
class RA3JetReturnForLandingState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3JetReturnForLandingState, "RA3JetReturnForLandingState")
public:
	RA3JetReturnForLandingState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "RA3JetReturnForLandingState") { }

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);

		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		if (pp == nullptr)
		{
			// nuke the producer id, since it's dead
			jet->setProducer(nullptr);

			Object* airfield = findSuitableAirfield( jet );
			pp = airfield ? getPP(airfield->getID()) : nullptr;
			if (airfield && pp)
			{
				jet->setProducer(airfield);
			}
			else
			{
				return STATE_FAILURE;
			}
		}

		if (jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
		{
			m_goalPosition = jetAI->friend_getLandingPosForHelipadStuff();
		}
		else
		{
			ParkingPlaceBehaviorInterface::PPInfo ppinfo;
			if (!pp->reserveSpace(jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo))
				return STATE_FAILURE;

			m_goalPosition = jetAI->friend_needsRunway() ? ppinfo.runwayApproach : ppinfo.parkingSpace;
		}
		setAdjustsDestination(false);		// precision is necessary

		return SageAIInternalMoveToState::onEnter();
	}
};
EMPTY_DTOR(RA3JetReturnForLandingState)

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
class RA3JetAIStateMachine : public SageAIStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3JetAIStateMachine, "RA3JetAIStateMachine" );

public:
	RA3JetAIStateMachine( Object *owner, AsciiString name );

};

//-------------------------------------------------------------------------------------------------
RA3JetAIStateMachine::RA3JetAIStateMachine(Object *owner, AsciiString name) : SageAIStateMachine(owner, name, nullptr)
{
	defineState( RETURNING_FOR_LANDING, newInstance(RA3JetReturnForLandingState)( this ), LANDING_AWAIT_CLEARANCE, RETURN_TO_DEAD_AIRFIELD );
	defineState( TAKING_OFF_AWAIT_CLEARANCE, newInstance(RA3JetAwaitingRunwayState)( this, false ), TAXI_TO_TAKEOFF, AI_IDLE );
	defineState( TAXI_TO_TAKEOFF, newInstance(RA3JetTaxiState)( this, FROM_PARKING ), PAUSE_BEFORE_TAKEOFF, AI_IDLE );
	defineState( PAUSE_BEFORE_TAKEOFF, newInstance(RA3JetPauseBeforeTakeoffState)( this ), TAKING_OFF, AI_IDLE );
	defineState( TAKING_OFF, newInstance(RA3JetTakeoffOrLandingState)( this, false ), AI_IDLE, AI_IDLE );
	defineState( LANDING_AWAIT_CLEARANCE, newInstance(RA3JetAwaitingRunwayState)( this, true ), LANDING, AI_IDLE );
	defineState( LANDING, newInstance(RA3JetTakeoffOrLandingState)( this, true ), TAXI_FROM_LANDING, AI_IDLE );
	defineState( TAXI_FROM_LANDING, newInstance(RA3JetTaxiState)( this, TO_PARKING ), ORIENT_FOR_PARKING_PLACE, AI_IDLE );
	defineState( TAXI_FROM_HANGAR, newInstance(RA3JetTaxiState)( this, FROM_HANGAR ), ORIENT_FOR_PARKING_PLACE, AI_IDLE );
	defineState( ORIENT_FOR_PARKING_PLACE, makeParkOrient( this ), RELOAD_AMMO, AI_IDLE );
	defineState( RELOAD_AMMO, newInstance(RA3JetReloadAmmoState)( this ), AI_IDLE, AI_IDLE );
	defineState( RETURN_TO_DEAD_AIRFIELD, newInstance(RA3JetReturningToDeadAirfieldState)( this ), CIRCLING_DEAD_AIRFIELD, RETURN_TO_DEAD_AIRFIELD );
	defineState( CIRCLING_DEAD_AIRFIELD, newInstance(RA3JetCirclingDeadAirfieldState)( this ), AI_IDLE, AI_IDLE );
}

//-------------------------------------------------------------------------------------------------
RA3JetAIStateMachine::~RA3JetAIStateMachine()
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
class RA3HeliAIStateMachine : public SageAIStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HeliAIStateMachine, "RA3HeliAIStateMachine" );

public:
	RA3HeliAIStateMachine( Object *owner, AsciiString name );

};

//-------------------------------------------------------------------------------------------------
RA3HeliAIStateMachine::RA3HeliAIStateMachine(Object *owner, AsciiString name) : SageAIStateMachine(owner, name, nullptr)
{
	defineState( RETURNING_FOR_LANDING, newInstance(RA3JetReturnForLandingState)( this ), LANDING_AWAIT_CLEARANCE, RETURN_TO_DEAD_AIRFIELD );
	defineState( TAKING_OFF_AWAIT_CLEARANCE, newInstance(SuccessState)( this ), TAKING_OFF, AI_IDLE );
	defineState( TAKING_OFF, newInstance(RA3HeliTakeoffOrLandingState)( this, false ), AI_IDLE, AI_IDLE );
	defineState( LANDING_AWAIT_CLEARANCE, newInstance(SuccessState)( this ), ORIENT_FOR_PARKING_PLACE, AI_IDLE );
	defineState( ORIENT_FOR_PARKING_PLACE, makeParkOrient( this ), LANDING, AI_IDLE );
#if RETAIL_COMPATIBLE_CRC
	defineState( LANDING, newInstance(RA3HeliTakeoffOrLandingState)( this, true ), RELOAD_AMMO, AI_IDLE );
	defineState( RELOAD_AMMO, newInstance(RA3JetReloadAmmoState)( this ), AI_IDLE, AI_IDLE );
#else
	defineState( LANDING, newInstance(RA3HeliTakeoffOrLandingState)( this, true ), RELOAD_AMMO, TAKING_OFF );
	defineState( RELOAD_AMMO, newInstance(RA3JetReloadAmmoState)( this ), AI_IDLE, TAKING_OFF );
#endif
	defineState( RETURN_TO_DEAD_AIRFIELD, newInstance(RA3JetReturningToDeadAirfieldState)( this ), CIRCLING_DEAD_AIRFIELD, RETURN_TO_DEAD_AIRFIELD );
	defineState( CIRCLING_DEAD_AIRFIELD, newInstance(RA3JetCirclingDeadAirfieldState)( this ), AI_IDLE, AI_IDLE );
	defineState( TAXI_FROM_HANGAR, newInstance(RA3JetTaxiState)( this, FROM_HANGAR ), AI_IDLE, AI_IDLE );
	// OpenCNC (Red Alert 3, R6.6)
	defineState( RA3_LAND_HERE, newInstance(RA3LandHereState)( this ), AI_IDLE, AI_IDLE );
}

//-------------------------------------------------------------------------------------------------
RA3HeliAIStateMachine::~RA3HeliAIStateMachine()
{
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, F10): RA3HeliAIStateMachine's states one by one (Red Alert 3's aircraft machine, RA3FsmTable.cpp, has
	them as its neutral rows and inside its native ones) */
State *RA3JetAIUpdate::ra3MakeGeneralsState( StateMachine *machine, Int jetState )
{
	static_assert( (Int)TAXI_FROM_HANGAR == (Int)RA3_JET_TAXI_FROM_HANGAR && (Int)RETURNING_FOR_LANDING == (Int)RA3_JET_RETURNING_FOR_LANDING
		&& (Int)RA3_LAND_HERE == (Int)RA3_JET_LAND_HERE, "RA3JetAIUpdate::RA3JetState is JetAIStateType" );
	switch ( jetState )
	{
		case RETURNING_FOR_LANDING:				return newInstance(RA3JetReturnForLandingState)( machine );
		case TAKING_OFF_AWAIT_CLEARANCE:	return newInstance(SuccessState)( machine );
		case TAKING_OFF:									return newInstance(RA3HeliTakeoffOrLandingState)( machine, false );
		case LANDING_AWAIT_CLEARANCE:			return newInstance(SuccessState)( machine );
		case ORIENT_FOR_PARKING_PLACE:		return makeParkOrient( machine );
		case LANDING:											return newInstance(RA3HeliTakeoffOrLandingState)( machine, true );
		case RELOAD_AMMO:									return newInstance(RA3JetReloadAmmoState)( machine );
		case RETURN_TO_DEAD_AIRFIELD:			return newInstance(RA3JetReturningToDeadAirfieldState)( machine );
		case CIRCLING_DEAD_AIRFIELD:			return newInstance(RA3JetCirclingDeadAirfieldState)( machine );
		case TAXI_FROM_HANGAR:						return newInstance(RA3JetTaxiState)( machine, FROM_HANGAR );
		case RA3_LAND_HERE:								return newInstance(RA3LandHereState)( machine );
		default:													return nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::ra3HasPad() const
{
	const Object *jet = getObject();
	ParkingPlaceBehaviorInterface *pp = getPP( jet->getProducerID() );
	if ( pp == nullptr )
		return FALSE;
	return jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) || pp->hasReservedSpace( jet->getID() );
}

//-------------------------------------------------------------------------------------------------
Object *RA3JetAIUpdate::ra3Airfield()
{
	Object *jet = getObject();
	Object *airfield = nullptr;
	if ( getPP( jet->getProducerID(), &airfield ) != nullptr && airfield != nullptr )
		return airfield;
	jet->setProducer( nullptr );
	airfield = findSuitableAirfield( jet );
	if ( airfield == nullptr || getPP( airfield->getID() ) == nullptr )
		return nullptr;
	jet->setProducer( airfield );
	return airfield;
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::ra3PadPosition( Coord3D *pos )
{
	Object *jet = getObject();
	ParkingPlaceBehaviorInterface *pp = getPP( jet->getProducerID() );
	if ( pp == nullptr )
		return FALSE;
	if ( jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
	{
		const char *recallOld = GGC_LOGIC_ENV( "GGC_RA3_RECALL_PARKABLE_ONLY_OLD" );
		if ( TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(recallOld != nullptr && recallOld[0] == '1') &&
			m_landingPosForHelipadStuff.x == 0.0f && m_landingPosForHelipadStuff.y == 0.0f && m_landingPosForHelipadStuff.z == 0.0f )
			*pos = *jet->getPosition();
		else
			*pos = m_landingPosForHelipadStuff;
		return TRUE;
	}
	ParkingPlaceBehaviorInterface::PPInfo ppinfo;
	if ( !pp->reserveSpace( jet->getID(), getRA3JetAIUpdateModuleData()->m_parkingOffset, &ppinfo ) )
		return FALSE;
	*pos = ppinfo.parkingSpace;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, R38-11 (2); IDA round 38 B, E1 + E2: 7F38B0's 7F3904, the pad interface's vt+0x18 = 7632D0
	releaseSpace) the pad it holds let go (54's exit, GGC_RA3_PAD_KEPT_OLD); its airfield its producer, where
	ra3PadPosition reserved it */
void RA3JetAIUpdate::ra3ReleasePad()
{
	Object *jet = getObject();
	ParkingPlaceBehaviorInterface *pp = getPP( jet->getProducerID() );
	if ( pp != nullptr && pp->hasReservedSpace( jet->getID() ) )
		pp->releaseSpace( jet->getID() );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, R38-11 (2); STAND-IN, the coordinator 11-23) the original puts an aircraft that finds no free pad
	(763790) in its airfield's landing queue and clears it for landing later (171; who and when: not exported, E0);
	ours has no queue: its 1009 calls this each frame, the first free pad (findEmptyPPI's order) reserved for it at
	once, the waiting aircraft served in the order of their updates */
Bool RA3JetAIUpdate::ra3TryPad()
{
	Object *jet = getObject();
	ParkingPlaceBehaviorInterface *pp = getPP( jet->getProducerID() );
	if ( pp == nullptr || jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return FALSE;
	if ( pp->hasReservedSpace( jet->getID() ) )
		return TRUE;
	if ( !pp->hasAvailableSpaceFor( jet->getTemplate() ) )
		return FALSE;
	return pp->reserveSpace( jet->getID(), getRA3JetAIUpdateModuleData()->m_parkingOffset, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15 and its p2 5a, E1 + E2) the original's landing queue replaces ra3TryPad's
	STAND-IN: 1020's enter 7F3830 asks the airfield (763790: ra3RequestLanding), 1009 (7F3A40) only waits for status 171,
	the airfield's update (7DEE00) clears the queue's head for a free pad or makes room (7B1590), 54's exit (7F38B0)
	takes it out (74C5F0). In a rules-4 game unless GGC_RA3_PAD_KEPT_OLD=1 (the older way, pads kept in flight) or
	GGC_RA3_LANDING_QUEUE_OLD=1 (ra3TryPad's STAND-IN) */
Bool RA3JetAIUpdate::ra3LandingQueueOn()
{
	return RA3Pathfinder::ra3Rules4Game() &&
		!( GGC_LOGIC_ENV("GGC_RA3_PAD_KEPT_OLD") && GGC_LOGIC_ENV("GGC_RA3_PAD_KEPT_OLD")[0] == '1' ) &&
		!( GGC_LOGIC_ENV("GGC_RA3_LANDING_QUEUE_OLD") && GGC_LOGIC_ENV("GGC_RA3_LANDING_QUEUE_OLD")[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, PD-2: 7F3830 -> 739720 -> the pad interface's vt+0x50 763790, E1) at its producer's airfield (54's
	enter made it the airfield it goes to), with its ParkingOffset as ra3PadPosition reserves (the original's: the
	locomotor template's +84) */
Int RA3JetAIUpdate::ra3RequestLanding( Coord3D *point )
{
	Object *jet = getObject();
	RA3ParkingPlaceBehavior *pp = dynamic_cast<RA3ParkingPlaceBehavior *>( getPP( jet->getProducerID() ) );
	if ( pp == nullptr || jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return -1;
	return pp->requestLanding( jet, getRA3JetAIUpdateModuleData()->m_parkingOffset, point ) ? 1 : 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, PD-2: 7F38B0 -> 74C5F0, rally36.c 1348-1371, E1) out of its producer's airfield's landing queue */
void RA3JetAIUpdate::ra3LeaveLandingQueue()
{
	RA3ParkingPlaceBehavior *pp = dynamic_cast<RA3ParkingPlaceBehavior *>( getPP( getObject()->getProducerID() ) );
	if ( pp != nullptr )
		pp->leaveLandingQueue( getObject()->getID() );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, T38-11 / AIR3-3 / AIR3-4; IDA round 32 C R32-22 and round 36 R36-09, E1: 6FAF10, the locomotor's
/// vertical step; 8006A0 / 8007F0 / 7F3980, UnitAITakeOffState; 81EB30 / 800410 / 7F3980 / 7F3660, UnitAILandState; the
/// original's t38w (the carrier's drones) and t38k (the Vindicators 1398 / 1401), E3) in a rules-4 game
/// (RA3Pathfinder::ra3Rules4Game) the step is 6FAF10's (ra3VerticalStep) and every 1002 / 1010 goes to 7F3980's two points,
/// each reached within its tolerance (RA3AirVerticalState: takeOffStep / returnLandStep). GGC_RA3_VSTEP_6FAF10_OLD=1: as
/// before (our slow-down; the slide over the pad, then exactly to the end)
static Bool ra3Vstep6FAF10()
{
	return RA3Pathfinder::ra3Rules4Game() &&
		!( GGC_LOGIC_ENV("GGC_RA3_VSTEP_6FAF10_OLD") && GGC_LOGIC_ENV("GGC_RA3_VSTEP_6FAF10_OLD")[0] == '1' );
}

/// OpenCNC (rules 4, AIR3-16; IDA round 39 B R39B-11, E1: 8006A0, UnitAITakeOffState's enter, ends with its own update
/// (vt+0x14) and returns what that gives; the original's t38w / t38k, E3: that update is 7F3980's call on point 0, which
/// sets the explicit point before its test, so its step goes nowhere, and the climb begins with the next call: the same
/// frame's AI update when the order came before it (a player's order, t38k 1398 f24517: 1002 done 12 frames after it; a
/// drone's birth command, t38w 1325 f13075: no AI update that frame, done 9 after its birth)) with ra3Vstep6FAF10, 1002's
/// enter runs its update and takeOffStep goes toward the point it had before its test (this replaces the STAND-IN there,
/// which went toward point 1 at once on its first call, after no update at the enter: frame for frame the same, but for
/// a 1002 entered already within 1.0 of its top). AIR3-10's 13 frames after the order were the scenario tool's direct
/// mode: RA3Game::update gives those orders at the end of GameLogic::update, after the AI updates (a GameMessage is
/// carried out at the start of the next frame, before them, as the original's 787500). GGC_RA3_TAKEOFF_ENTER_STEP_OLD=1:
/// as before. Not mapped: 8006A0 sets status 164 when that update gives -1 (the flag's meaning: E0); in the air 1002 is
/// done at its enter, as 8006A0's first test (RA3FsmTable's HOST_UNLESS_AIRBORNE)
static Bool ra3TakeoffEnterStep()
{
	return ra3Vstep6FAF10() &&
		!( GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_ENTER_STEP_OLD") && GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_ENTER_STEP_OLD")[0] == '1' );
}

/** OpenCNC (rules 4, F10; the original's test16-5,6: claude_docs/test16_5_6_decode.md sections 0 / 7, E3): Red Alert 3's
	aircraft go straight up out of their pad and straight down into it at their locomotor's TakeOffAndLandingSpeed a
	logic frame (the data's: the Vindicator 20, the Apollo 10; RA3TakeOffAndLandingSpeed), slower within
	TakeOffAndLandingSlowDownDelta (25) of the end. A step: that speed; within the delta the part of it the distance left
	is of the delta, at least a quarter of it (our reading of the slow-down: the record's last steps down were 14, 11,
	5); never past the end */
static Real ra3VerticalStep( const RA3Locomotor *loco, Real left )
{
	const Real speed = loco->getRA3TakeOffAndLandingSpeed();
	const Real delta = loco->getRA3TakeOffAndLandingSlowDownDelta();
	// OpenCNC (rules 4, T38-11 / W-05; 6FAF10, E1) TakeOffAndLandingSpeed (with EasingTakeOffAndLanding at most its
	// EasingPercentage, kept within 0..1, of what is left) while more than TakeOffAndLandingSlowDownDelta is left; else what
	// is left over ceil(TakeOffAndLandingSlowDownTime x 15), at least 1: the drone and the Vindicator halve it each frame
	// (0.1 s), the Apollo takes a third (0.2 s) (t38w, t38k, test21 R2: E3). Never past the end (the callers; the original
	// has no bound, but with a delta at least its speed, as the drone's, the Vindicator's and the Apollo's, none is needed)
	if ( ra3Vstep6FAF10() )
	{
		Real v = speed;
		const Real easing = loco->getRA3TakeOffAndLandingEasing();
		if ( easing >= 0.0f )
		{
			const Real most = ( easing < 1.0f ? easing : 1.0f ) * left;
			if ( most < v )
				v = most;
		}
		if ( v != 0.0f && left > delta )
			return v;
		Real frames = ceilf( loco->getRA3TakeOffAndLandingSlowDownTime() * 15.0f );
		if ( frames <= 0.0001f )
			frames = 1.0f;
		return left / frames;
	}
	Real step = speed;
	if ( delta > 0.0f && left < delta )
	{
		step = speed * left / delta;
		if ( step < speed * 0.25f )
			step = speed * 0.25f;
	}
	return step < left ? step : left;
}

/// (F10, test16) the aircraft put where it should be this frame, its velocity scrubbed; what its locomotor and physics add within the frame is put right the next one
static void ra3HoldAt( Object *jet, const Coord3D &at )
{
	jet->setPosition( &at );
	if ( PhysicsBehavior *physics = jet->getPhysics() )
	{
		physics->scrubVelocity2D( 0.0f );
		physics->scrubVelocityZ( 0.0f );
	}
}

/// (F10, test16) a frame's way (its top speed) from `at` toward `to` in the plane;
/// true: over it
static Bool ra3SlideToward( Coord3D &at, const Coord3D &to, const RA3Locomotor *loco )
{
	const Real dx = to.x - at.x, dy = to.y - at.y, d = sqrtf( dx * dx + dy * dy );
	const Real step = loco ? loco->getMaxSpeedForCondition( BODY_PRISTINE ) : 0.0f;
	if ( step > 0.0f && d > step )
	{
		at.x += dx * step / d;
		at.y += dy * step / d;
		return FALSE;
	}
	at.x = to.x;
	at.y = to.y;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::ra3Landing112( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** 7F3980 -> the AI's vt+608, 6D93F0: goal kind 2, the point. 7DCFD0's case 2 (E1): 7D7BA0 straight at it, the way left in space, at the
	locomotor's speed, and its height by 744BA0, the point's own (the locomotor's +64 bit 3), a step of 6FAF10. So the speed it comes up
	with is there for the way on, and one that lands away from where it is flies there. GGC_RA3_VERTICAL_MOVER_OLD=1: put in its place each
	frame, across at its greatest speed at once, as before */
Bool RA3JetAIUpdate::ra3VerticalByMover()
{
	return RA3PhysicsBehavior::ra3NewUpdate() && ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_VERTICAL_MOVER_OLD") );
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::ra3StepTo( Coord3D &at, const Coord3D &aim )
{
	RA3Locomotor *loco = getRA3CurLocomotor();
	if ( ra3VerticalByMover() )
	{
		if ( loco != nullptr )
			loco->setUsePreciseZPos( TRUE );
		setLocomotorGoalPositionExplicit( aim );
		at = *getObject()->getPosition();
		return;
	}
	if ( loco != nullptr )
	{
		ra3SlideToward( at, aim, loco );
		const Real left = (Real)fabs( aim.z - at.z );
		if ( left > 0.0f )
		{
			const Real step = ra3VerticalStep( loco, left );
			if ( step >= left )
				at.z = aim.z;
			else
				at.z += aim.z > at.z ? step : -step;
		}
		loco->setUsePreciseZPos( TRUE );
	}
	setLocomotorGoalPositionExplicit( at );
	ra3HoldAt( getObject(), at );
}

//-------------------------------------------------------------------------------------------------
/** 81EA70 and 81E880, E1: the surface's height there (the water's over the ground's), and over it: the highest vehicle it carries; if
	somebody wants to get in, no more than the lowest of them (and what their locomotors hold them up), less 1: it comes to rest on
	their heads and so touches them. Less on a slope (the normal's z under 0.99) */
Real RA3JetAIUpdate::ra3LandedHeight( const Coord3D &at, Bool *takesVehicle ) const
{
	*takesVehicle = FALSE;
	const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination( &at );
	Coord3D normal;
	normal.set( 0.0f, 0.0f, 1.0f );
	Real z = at.z;
	Real water = 0.0f;
	if ( layer == LAYER_GROUND && TheTerrainLogic->isUnderwater( at.x, at.y, &water ) )
		z = water;
	else
		z = TheTerrainLogic->getLayerHeight( at.x, at.y, layer, &normal );
	const RA3OpenContain *contain = dynamic_cast<const RA3OpenContain *>( getObject()->getContain() );
	if ( contain == nullptr )
		return z;
	Real over = 0.0f;
	const ContainedItemsList *inside = contain->getContainedItemsList();
	if ( inside != nullptr )
		for ( const Object *rider : *inside )
			if ( rider != nullptr && rider->isKindOf( KINDOF_VEHICLE ) )
				over = std::max( over, rider->getGeometryInfo().getMaxHeightAbovePosition() );
	std::vector<ObjectID> boarders;
	contain->getObjectsWantingToEnter( boarders );
	if ( !boarders.empty() )
	{
		if ( over < 0.0001f )
			over = FLT_MAX;
		for ( ObjectID id : boarders )
		{
			const Object *one = TheGameLogic->findObjectByID( id );
			if ( one == nullptr )
				continue;
			over = std::min( over, one->getGeometryInfo().getMaxHeightAbovePosition() );
			if ( one->isKindOf( KINDOF_VEHICLE ) )
				*takesVehicle = TRUE;
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI( one->getAI() );
			const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
			if ( loco != nullptr )
				over += loco->getPreferredHeight();
		}
		over = over == FLT_MAX ? 0.0f : over - 1.0f;
	}
	if ( normal.z < 0.99f )
		over *= normal.z;
	return z + over;
}

//-------------------------------------------------------------------------------------------------
/** 796E70 after its setState(54), E1: the goal an aircraft with room inside, not one of those that take them only at the airfield
	(KindOf 251), and not on its way to somebody already (status 41): command 75 (71BAC0) to it, with who comes and whose order it is.
	75 (6D9780, E1): the machine cleared, its goal the passenger and where it stands, the root's 68 */
void RA3JetAIUpdate::ra3CallTransport( Object *passenger, Object *transport, CommandSourceType cmdSource )
{
	if ( passenger == nullptr || transport == nullptr || !ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_HELI_BOARD68_OLD") ) )
		return;
	RA3JetAIUpdate *jet = of( transport );
	if ( jet == nullptr || transport->getContain() == nullptr || !transport->isKindOf( KINDOF_AIRCRAFT ) || !transport->isMobile() ||
		RA3GameObjectTemplate::of( transport->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED ) )
		return;
	SageMachine *machine = dynamic_cast<SageMachine *>( jet->getStateMachine() );
	if ( machine == nullptr || machine->getMode() != 13 || !machine->isNative( RA3States::PREPARE_FOR_BOARDING ) )
		return;
	static const Int called = RA3WeaponStatuses::statusIndex( "TRANSPORT_MOVING_TO_CONTAIN" );
	if ( called >= 0 && RA3WeaponStatuses::isOn( transport, called ) )
		return;
	jet->getProducerLocation();
	jet->setFlag( HAS_PENDING_COMMAND, false );
	jet->setFlag( ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false );
	machine->clear();
	machine->setGoalObject( passenger );
	machine->setGoalPosition( passenger->getPosition() );
	jet->setLastCommandSource( cmdSource );
	machine->enterGameState( RA3States::PREPARE_FOR_BOARDING );
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::ra3TakesBoarders( const Object *transport )
{
	const RA3JetAIUpdate *jet = of( transport );
	const SageMachine *machine = jet != nullptr ? dynamic_cast<const SageMachine *>( jet->getStateMachine() ) : nullptr;
	if ( machine == nullptr || machine->getCurrentStateID() != RA3States::PREPARE_FOR_BOARDING )
		return FALSE;
	char path[96] = "";
	machine->describePath( path, (Int)sizeof(path) );
	return strstr( path, ">3004" ) != nullptr;
}

/// (F10, test16) its pad (reserved again, as RA3HeliTakeoffOrLandingState has it) and its
/// facing; produced at a helipad: its landing place and its own facing. False: no airfield, or no pad
static Bool ra3PadOf( Object *jet, RA3JetAIUpdate *jetAI, Coord3D *pad, Real *facing )
{
	ParkingPlaceBehaviorInterface *pp = getPP( jet->getProducerID() );
	if ( pp == nullptr )
		return FALSE;
	if ( jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
	{
		*pad = jetAI->friend_getLandingPosForHelipadStuff();
		*facing = jet->getOrientation();
		return TRUE;
	}
	ParkingPlaceBehaviorInterface::PPInfo ppinfo;
	if ( !pp->reserveSpace( jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo ) )
		return FALSE;
	*pad = ppinfo.parkingSpace;
	*facing = ppinfo.parkingOrientation;
	return TRUE;
}

/// OpenCNC (rules 4, F-18; IDA round 37 B R37-18 (b), E1) this landing is mode 14's 54 ReturnToSourceAndEnter's 1010
/// (804220: the carrier's drone going in): the root machine is mode 14's (StrafingRunAIStateMachine) in its 54, in a
/// rules-4 game (RA3Pathfinder::ra3Rules4Game). GGC_RA3_RETURN_NOBRAKE_OLD=1: never
static Bool ra3Return14( Object *jet )
{
	if ( !RA3Pathfinder::ra3Rules4Game() ||
	     ( GGC_LOGIC_ENV("GGC_RA3_RETURN_NOBRAKE_OLD") && GGC_LOGIC_ENV("GGC_RA3_RETURN_NOBRAKE_OLD")[0] == '1' ) )
		return FALSE;
	AIUpdateInterface *ai = jet->getAI();
	const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	return m != nullptr && m->getMode() == 14 && m->getCurrentStateID() == 54;
}

/// (F-18) 7F3660 (r24 air24.c, E1), 1010's tolerance: with a parking place (+60) and its host there, not IMMOBILE
/// (template +192 bit 4, read as 7FDEF0's) and moving (6DDA50: faster than 0.1) 10.0, else 1.0. The host: its producer
/// (the machine's goal object in 804220)
static Real ra3LandTolerance( const Object *jet )
{
	const Object *host = TheGameLogic->findObjectByID( jet->getProducerID() );
	if ( host != nullptr && !host->isKindOf( KINDOF_IMMOBILE ) && host->getPhysics() != nullptr &&
	     RA3PhysicsBehavior::ra3Moves( host, 0.1f ) )
		return 10.0f;
	return 1.0f;
}

/// OpenCNC (rules 4, F-18 / AIR-6; IDA round 37 B R37-18 (b) and round 38 A R38-04, E1: 81EB30 takes its pad interface
/// by the AI's vt+460 and, with one (+60), its pad by the interface's vt+20; test21 R1, E3: the carrier's drones stop over
/// the pad, wait a frame, go down and in) the parking place behind mode 14's 54 child's 1010 (ra3Return14): its
/// producer's ParkingPlaceBehavior whatever its KindOf. The carrier (AlliedAntiStructureShip: KindOf AIRFIELD, not
/// FS_AIR_FIELD) has one (2 x 2, its bones Runway<col>Park<row>Han), which getPP (KINDOF_FS_AIRFIELD) does not give: so
/// far its drone's 1010 was "no parking place behind it: done at once" and it went in where 1 had ended, F-18's two
/// points never reached (air_rows.txt AIR-6). STAND-IN: what the original's vt+460 asks of the producer (E0)
static ParkingPlaceBehaviorInterface *ra3HostPP( Object *jet )
{
	Object *host = TheGameLogic->findObjectByID( jet->getProducerID() );
	if ( host == nullptr || host->isEffectivelyDead() || host->testStatus( OBJECT_STATUS_SOLD ) )
		return nullptr;
	for ( BehaviorModule **i = host->getBehaviorModules(); *i; ++i )
		if ( ParkingPlaceBehaviorInterface *pp = (*i)->getParkingPlaceBehaviorInterface() )
			return pp;
	return nullptr;
}

/// (F-18 / AIR-6) its pad there, reserved as ra3PadOf does (its own, else the first free one), where the pad's bone is
/// this frame (ParkingPlaceBehavior::ra3PadNow: the carrier moves, and the pads' places are kept from the host's first
/// update). False: no parking place, or none free (AIR-5)
static Bool ra3HostPadOf( Object *jet, RA3JetAIUpdate *jetAI, Coord3D *pad, Real *facing )
{
	ParkingPlaceBehaviorInterface *pp = ra3HostPP( jet );
	if ( pp == nullptr )
		return FALSE;
	ParkingPlaceBehaviorInterface::PPInfo ppinfo;
	if ( !pp->reserveSpace( jet->getID(), jetAI->friend_getParkingOffset(), &ppinfo ) )
		return FALSE;
	*pad = ppinfo.parkingSpace;
	*facing = ppinfo.parkingOrientation;
	Coord3D now;
	Real orient = 0.0f;
	const RA3ParkingPlaceBehavior *ppb = dynamic_cast<const RA3ParkingPlaceBehavior *>( pp );
	if ( ppb != nullptr && ppb->padNow( jet->getID(), &now, &orient ) )
	{
		const Real offset = jetAI->friend_getParkingOffset();
		now.x += offset * Cos( orient );
		now.y += offset * Sin( orient );
		*pad = now;
		*facing = orient;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*
	OpenCNC (rules 4, F10 S9 and S2's 1010; test16-5,6, E3): 1002 UnitAITakeOffState and 1010 UnitAILandState, straight up
	and down. (Round 24 B, air24 E1: 8006A0 / 7F3980 / 812C80, 81EB30 / 800410 / 812800.) Up: from where it is, at once
	(no wait: 1002 starts in its enter; the record's 2 frames after the order are not 1002's), with the AI's
	DefaultLocomotorSet (the Sea-Wing's SUPERSONIC, not its NORMAL on the water), to the surface (ground or water) under
	it plus its locomotor's PreferredHeight (the original: + the locomotor's +84, made 0 here: round 27 C 27.2.7 (E1) found
	its only writers, 715ED0 / 778AA0 for BehaviorZ 0 / 1: what is left of a height change from +80 to +68, gone frame by
	frame; an air unit (SURFACE_RELATIVE_HEIGHT, 744BA0) never writes it, so 0 is the original's; + its +68 =
	PreferredHeight: round 25 B 25.4.2), and
	only then on (the record: the Vindicator at 175 in about 12 frames, the Apollo in about 22); no failure but without
	an AI; the model condition TAKING_OFF while it goes. Down: its airfield gone (no parking place behind it): done at
	once (81EB30); else first over its pad at its own height (it is there after 1013), then down to it, the pad taken
	again each frame (it may move: a carrier); the DefaultLocomotorSet; FLYING off as it begins (RA3HostedJetState).
	The exits as RA3HeliTakeoffOrLandingState's. A locomotor without RA3TakeOffAndLandingSpeed (none in its data):
	RA3HeliTakeoffOrLandingState itself, as before. GGC_RA3_AIR_TAKEOFF16_OLD=1 / GGC_RA3_AIR_LAND16_OLD=1:
	RA3HeliTakeoffOrLandingState always (ra3MakeT16State)
*/
class RA3AirVerticalState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AirVerticalState, "RA3AirVerticalState")
protected:
	virtual void crc( Xfer *xfer ) override {}
	/** Xfer Method
		* Version Info
		* 1: Initial version: Generals' state on, where, the pad, its facing, the end's height, Generals' state
		* 2: (rules 4, F-18) point 0, the point (7F3980's index), mode 14's 54 (81EB30)
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferBool( &m_generalsOn );
		xfer->xferCoord3D( &m_at );
		xfer->xferCoord3D( &m_pad );
		xfer->xferReal( &m_facing );
		xfer->xferReal( &m_endZ );
		xfer->xferSnapshot( m_generals );
		if (version >= 2)
		{
			xfer->xferCoord3D( &m_over );
			xfer->xferInt( &m_point );
			xfer->xferBool( &m_return14 );
		}
	}
	virtual void loadPostProcess() override {}

private:
	Bool m_landing;
	State *m_generals;		///< RA3HeliTakeoffOrLandingState: a locomotor without RA3TakeOffAndLandingSpeed
	Bool m_generalsOn;
	Coord3D m_at;			///< where it is put this frame
	Coord3D m_pad;
	Real m_facing;
	Real m_endZ;
	Coord3D m_over;		///< (rules 4, F-18) 81EB30's point 0: over the pad at the enter's height
	Int m_point;			///< (F-18) 7F3980's index (+56): 0 over the pad, 1 the pad, 2 both reached
	Bool m_return14;		///< (F-18) mode 14's 54 child's 1010, the new way (ra3Return14 at the enter)
	const Bool m_here;		///< 1010 with its +60 off (28's and 68's): down at its machine's point, no parking place asked for

public:
	RA3AirVerticalState( StateMachine *machine, Bool landing, Bool here = FALSE ) : State( machine, "RA3AirVerticalState" ), m_landing( landing ),
		m_generals( newInstance(RA3HeliTakeoffOrLandingState)( machine, landing ) ), m_generalsOn( FALSE ), m_facing( 0.0f ),
		m_endZ( 0.0f ), m_here( here )
	{
		m_at.zero();
		m_pad.zero();
		m_over.zero();
		m_point = 0;
		m_return14 = FALSE;
	}

	virtual StateReturnType onEnter() override
	{
		m_generalsOn = FALSE;
		m_return14 = FALSE;
		m_point = 0;
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;
		if (m_here)
			return enterHere(jet, jetAI);
		// (round 24 B B2, 81EB30) a landing with no parking place behind it is done at once (before anything else)
		// OpenCNC (rules 4, F-18 / AIR-6) mode 14's 54 child's 1010: its producer's parking place whatever its KindOf
		// (ra3HostPP: the carrier's), its pad where the bone is now (ra3HostPadOf); GGC_RA3_RETURN_NOBRAKE_OLD=1: getPP's
		// (FS_AIRFIELD only), as before
		const Bool hostPad = m_landing && ra3Return14(jet);
		if (m_landing && (hostPad ? ra3HostPP(jet) : getPP(jet->getProducerID())) == nullptr)
			return STATE_SUCCESS;
		// (round 24 B A2 / B2, 8006A0 / 800350) the AI's DefaultLocomotorSet, not NORMAL
		jetAI->friend_setAllowAirLoco(true);
		jetAI->chooseLocomotorSet(jetAI->friend_ra3DefaultLocomotorSet());
		const RA3Locomotor* loco = jetAI->getRA3CurLocomotor();
		if (loco == nullptr || loco->getRA3TakeOffAndLandingSpeed() <= 0.0f)
		{
			m_generalsOn = TRUE;
			return m_generals->onEnter();
		}
		// (land 2026-11-07, c10 cycle l4w1; round 24 B 24.2.1, E1) no parking place behind it (a scenario's or an OCL's
		// aircraft: the carrier's drones, a Cryocopter set down anywhere, a Sea-Wing transformed on the water): a take-off
		// goes straight up from where it is (8006A0 has no parking place test); a landing: see above
		jetAI->friend_setTakeoffInProgress(!m_landing);
		jetAI->friend_setLandingInProgress(m_landing);
		jetAI->ignoreObstacleID(jet->getProducerID());
		if (!m_landing)
			jet->setModelConditionState(MODELCONDITION_TAKING_OFF);
		m_at = *jet->getPosition();
		if (m_landing)
		{
			if (!(hostPad ? ra3HostPadOf(jet, jetAI, &m_pad, &m_facing) : ra3PadOf(jet, jetAI, &m_pad, &m_facing)))
				return STATE_FAILURE;
			m_endZ = m_pad.z;
			// OpenCNC (rules 4, F-18) mode 14's 54 child's 1010 (the carrier's drone going in): 81EB30's two points (point 0
			// over the pad at its height now, point 1 the pad: returnLandStep), and its update at once (81EB30 ends with 800410)
			m_return14 = ra3Return14(jet);
			m_over.x = m_pad.x;
			m_over.y = m_pad.y;
			m_over.z = m_at.z;
			m_point = 0;
			// (rules 4, T38-11 / AIR3-4) every 1010 so (81EB30 is UnitAILandState's enter, whoever lands: E1)
			if (m_return14 || ra3Vstep6FAF10())
				return update();
			return STATE_CONTINUE;
		}
		m_pad = m_at;
		m_facing = jet->getOrientation();
		Real surface = TheTerrainLogic->getGroundHeight(m_at.x, m_at.y);
		Real water = 0.0f;
		if (TheTerrainLogic->isUnderwater(m_at.x, m_at.y, &water) && water > surface)
			surface = water;
		m_endZ = surface + loco->getPreferredHeight();
		// (rules 4, AIR3-16: 8006A0 ends with its update, E1) its call on point 0 now (ra3TakeoffEnterStep)
		if (ra3TakeoffEnterStep())
			return update();
		return STATE_CONTINUE;
	}

	/** 81EB30 with +60 off, E1 (811530's 2000, 8116E0's 3002): point 0 where it is, point 1 the machine's point, as high as 81EA70 says;
		then its update at once. 800350 (its statuses are RA3HostedJetState's): the DefaultLocomotorSet, the model condition LANDING, the
		goal object ignored */
	StateReturnType enterHere(Object *jet, RA3JetAIUpdate *jetAI)
	{
		jetAI->friend_setAllowAirLoco(true);
		jetAI->chooseLocomotorSet(jetAI->friend_ra3DefaultLocomotorSet());
		if (jetAI->getRA3CurLocomotor() == nullptr)
			return STATE_FAILURE;
		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(true);
		const Object *goal = getMachineGoalObject();
		jetAI->ignoreObstacleID(goal != nullptr ? goal->getID() : INVALID_ID);
		jet->setModelConditionState(MODELCONDITION_LANDING);
		m_facing = jet->getOrientation();
		m_at = *jet->getPosition();
		m_over = m_at;
		m_pad = *getMachineGoalPosition();
		Bool takesVehicle = FALSE;
		m_pad.z = jetAI->ra3LandedHeight(m_pad, &takesVehicle);
		m_endZ = m_pad.z;
		m_point = 0;
		return hereStep(jetAI);
	}

	/// 7F3980: the point it goes to, then its place (Object+56) within tolerance (vt+80) of it: the next one; both: done
	StateReturnType flyTo(RA3JetAIUpdate *jetAI, const Coord3D &first, const Coord3D &second, Real tolerance)
	{
		const Coord3D aim = m_point == 0 ? first : second;
		jetAI->ra3StepTo(m_at, aim);
		const Real dx = m_at.x - aim.x, dy = m_at.y - aim.y, dz = m_at.z - aim.z;
		if (tolerance * tolerance >= dx * dx + dy * dy + dz * dz)
			++m_point;
		return m_point >= 2 ? STATE_SUCCESS : STATE_CONTINUE;
	}

	/// 7F3980 on those two points: the point it goes to set, then its place within 1.0 of it: the next one; both: done
	StateReturnType hereStep(RA3JetAIUpdate *jetAI)
	{
		if (RA3JetAIUpdate::ra3VerticalByMover())
			return flyTo(jetAI, m_over, m_pad, 1.0f);
		const Coord3D aim = m_point == 0 ? m_over : m_pad;
		const Real dx = m_at.x - aim.x, dy = m_at.y - aim.y, dz = m_at.z - aim.z;
		if (1.0f >= dx * dx + dy * dy + dz * dz)
			++m_point;
		if (m_point >= 2)
		{
			jetAI->ra3StepTo(m_at, m_at);
			return STATE_SUCCESS;
		}
		jetAI->ra3StepTo(m_at, aim);
		return STATE_CONTINUE;
	}

	virtual StateReturnType update() override
	{
		if (m_generalsOn)
			return m_generals->update();
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		const RA3Locomotor* loco = jetAI ? jetAI->getRA3CurLocomotor() : nullptr;
		if (loco == nullptr)
			return STATE_FAILURE;
		if (m_here)
			return hereStep(jetAI);
		// OpenCNC (rules 4, F-18) mode 14's 54 child's 1010: 7F3980's points and tolerance (returnLandStep)
		if (m_landing && m_return14)
			return returnLandStep(jet, jetAI, loco);
		// OpenCNC (rules 4, T38-11 / AIR3-4) every 1002 / 1010: 7F3980's two points (takeOffStep / returnLandStep)
		if (ra3Vstep6FAF10())
			return m_landing ? returnLandStep(jet, jetAI, loco) : takeOffStep(jet, jetAI, loco);
		Bool over = TRUE;
		if (m_landing)
		{
			// (round 24 B B2, 800410) the pad again each frame (it may move); first over it at its own height (waypoint
			// 0), then down (waypoint 1)
			Coord3D pad;
			Real facing;
			if (ra3PadOf(jet, jetAI, &pad, &facing))
			{
				m_pad = pad;
				m_facing = facing;
				m_endZ = pad.z;
			}
			over = ra3SlideToward(m_at, m_pad, loco);
			jetAI->setLocomotorGoalOrientation(m_facing);
			if (!over)
			{
				ra3HoldAt(jet, m_at);
				return STATE_CONTINUE;
			}
		}
		else
		{
			Coord3D up = m_pad;
			up.z = m_endZ;
			jetAI->setLocomotorGoalPositionExplicit(up);
		}
		const Real left = (Real)fabs(m_endZ - m_at.z);
		const Real step = ra3VerticalStep(loco, left);
		if (step >= left)
			m_at.z = m_endZ;
		else
			m_at.z += m_endZ > m_at.z ? step : -step;
		ra3HoldAt(jet, m_at);
		return over && m_at.z == m_endZ ? STATE_SUCCESS : STATE_CONTINUE;
	}

	/** OpenCNC (rules 4, F-18; IDA round 37 B R37-18 (b), E1: 800410 / 7F3980 (r36 ease36.c 462-537), 7F3660 and 81EB30
		(r24 air24.c); test21 R1, E3): mode 14's 54 child's 1010, the carrier's drone going in. Point 0 over the pad at the
		enter's height (81EB30, kept), point 1 the pad, taken again each frame (800410: the carrier may move). Each frame
		(7F3980) the point it goes to is the current one; then, its position (m_at: where this state put it) within the
		tolerance (7F3660: ra3LandTolerance, 3D) of that point, the next one; both reached: success (15 next: it goes in).
		So it waits a frame over the pad (the record's "a frame still") and goes in from within 1.0 of the pad, the frame
		after. The step stays ours: the slide at its top speed in the plane and ra3VerticalStep down (STAND-IN for the
		mover's explicit point, AI vt+608, and the locomotor's 6FAF10) */
	StateReturnType returnLandStep(Object *jet, RA3JetAIUpdate *jetAI, const RA3Locomotor *loco)
	{
		Coord3D pad;
		Real facing;
		// (AIR-6) the producer's parking place whatever its KindOf, the pad's bone where it is now (800410: the carrier moves)
		// (rules 4, T38-11 / AIR3-4) any other 1010 (ra3Vstep6FAF10): its airfield's pad, taken again each frame (800410)
		if (m_return14 ? ra3HostPadOf(jet, jetAI, &pad, &facing) : ra3PadOf(jet, jetAI, &pad, &facing))
		{
			m_pad = pad;
			m_facing = facing;
			m_endZ = pad.z;
		}
		const Real tolerance = ra3LandTolerance(jet);
		if (RA3JetAIUpdate::ra3VerticalByMover())
			return flyTo(jetAI, m_over, m_pad, tolerance);
		const Coord3D aim = m_point == 0 ? m_over : m_pad;
		const Real dx = m_at.x - aim.x, dy = m_at.y - aim.y, dz = m_at.z - aim.z;
		if (tolerance * tolerance >= dx * dx + dy * dy + dz * dz)
			++m_point;
		// (rules 4, AIR3-4 / AIR3-14) done: held where it was put (its velocity scrubbed), as the original's mover leaves it
		// (R36-09 (b): no velocity); else what the locomotor gave it last frame (its MinSpeed's push ahead) slides it on, off
		// its pad, after 1010 (the cal run e37a3cc: 6 to 35 ahead of the pad)
		if (m_point >= 2 && ra3Vstep6FAF10())
			ra3HoldAt(jet, m_at);
		if (m_point >= 2)
			return STATE_SUCCESS;
		// (7F3980: the explicit point was set before the test, so this frame's step is toward the point it had)
		jetAI->setLocomotorGoalOrientation(m_facing);
		ra3SlideToward(m_at, aim, loco);
		const Real left = (Real)fabs(aim.z - m_at.z);
		if (left > 0.0f)
		{
			const Real step = ra3VerticalStep(loco, left);
			if (step >= left)
				m_at.z = aim.z;
			else
				m_at.z += aim.z > m_at.z ? step : -step;
		}
		// (rules 4, AIR3-14) as takeOffStep's: the locomotor holds the point (here its goal is the facing, and the z it holds
		// the position's)
		if (ra3Vstep6FAF10())
			if (RA3Locomotor *cur = jetAI->getRA3CurLocomotor())
				cur->setUsePreciseZPos(TRUE);
		ra3HoldAt(jet, m_at);
		return STATE_CONTINUE;
	}

	/** OpenCNC (rules 4, T38-11 / AIR3-4; IDA round 32 C R32-22, E1: 8006A0 / 8007F0 / 7F3980, UnitAITakeOffState; the
		original's t38w and t38k, E3) 1002 in a rules-4 game (ra3Vstep6FAF10). Point 0 where it was at the enter (m_pad),
		point 1 straight over it at m_endZ (the surface, ground or water, + PreferredHeight: 6FAE90 + the locomotor's +0x54 /
		+0x44); its position (m_at: where this state put it) within 1.0 (7ED9C0) of the point: the next one; both reached:
		success. The step: ra3VerticalStep (6FAF10), toward the point it has after the test. STAND-IN: 7F3980 sets the point
		before it tests, so the first step would wait a frame on point 0; the original's does not (the drone's 1002 done 9
		frames after it is made, t38w, E3; ours enters 1002 as it is made and runs it first the frame after), so here the
		step is toward point 1 at once (the frame the climb begins after an order: AIR3-10, measured at the smoke) */
	StateReturnType takeOffStep(Object *jet, RA3JetAIUpdate *jetAI, const RA3Locomotor *loco)
	{
		Coord3D up = m_pad;
		up.z = m_endZ;
		if (RA3JetAIUpdate::ra3VerticalByMover())
			return flyTo(jetAI, m_pad, up, 1.0f);
		const Coord3D point = m_point == 0 ? m_pad : up;
		const Real dx = m_at.x - point.x, dy = m_at.y - point.y, dz = m_at.z - point.z;
		if (1.0f >= dx * dx + dy * dy + dz * dz)
			++m_point;
		if (m_point >= 2)
			return STATE_SUCCESS;
		// (rules 4, AIR3-16; R39B-11, E1, t38w / t38k, E3) with the enter's update (ra3TakeoffEnterStep): toward the point it
		// had before the test (7F3980 sets it first), so the enter's call on point 0 goes nowhere and the climb begins with
		// the next call; GGC_RA3_TAKEOFF_ENTER_STEP_OLD=1: toward the point after the test (the STAND-IN above)
		const Coord3D aim = ra3TakeoffEnterStep() ? point : ( m_point == 0 ? m_pad : up );
		const Real left = (Real)fabs(aim.z - m_at.z);
		if (left > 0.0f)
		{
			const Real step = ra3VerticalStep(loco, left);
			if (step >= left)
				m_at.z = aim.z;
			else
				m_at.z += aim.z > m_at.z ? step : -step;
		}
		// (rules 4, AIR3-14; IDA round 36 R36-09 (b), E1: 744BA0 / 6FB020 do "z += 6FAF10(...)" and write the position back,
		// no velocity, no vz kept) its locomotor holds the point it is put at (PRECISE_Z_POS with its goal there, as
		// RA3HeliTakeoffOrLandingState holds its own), so that its lift no longer pushes it back toward PreferredHeight within
		// the frame (ours before: a tenth of what was left, the drone's 20 a frame seen as 18: claude_docs/air3_1123.md 3)
		if (RA3Locomotor *cur = jetAI->getRA3CurLocomotor())
			cur->setUsePreciseZPos(TRUE);
		jetAI->setLocomotorGoalPositionExplicit(m_at);
		ra3HoldAt(jet, m_at);
		return STATE_CONTINUE;
	}

	virtual void onExit( StateExitType status ) override
	{
		if (m_generalsOn)
		{
			m_generalsOn = FALSE;
			m_generals->onExit(status);
			return;
		}
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return;
		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);
		jet->clearModelConditionState(MODELCONDITION_TAKING_OFF);
		if (m_here)
			jet->clearModelConditionState(MODELCONDITION_LANDING);
		if (RA3Locomotor* loco = jetAI->getRA3CurLocomotor())
		{
			// (as RA3HeliTakeoffOrLandingState: not if dead, for JetSlowDeathBehavior)
			if (!jet->isEffectivelyDead())
				loco->setMaxLift(BIGNUM);
			// (rules 4, AIR3-14) its lift as before (takeOffStep / returnLandStep held the point)
			if (ra3Vstep6FAF10())
				loco->setUsePreciseZPos(FALSE);
		}
		jetAI->ignoreObstacleID(INVALID_ID);
		ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
		// (812800 / 8009F0, E1: it leaves with the set it came down on) broken off by an order, or down at a point: it stays in the air's
		// set, the next state takes it up again (1002) or lets it climb by itself
		if (m_landing && (m_here || (status != EXIT_NORMAL && !jet->isEffectivelyDead() &&
			RA3JetAIUpdate::ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_AIR_ORDER_ATONCE_OLD")))))
			return;
		if (m_landing)
		{
			jetAI->friend_setAllowAirLoco(false);
			jetAI->chooseLocomotorSet(LOCOMOTORSET_TAXIING);
			// (1010 turns nothing, its goal stays the pad: 81EB30 / 800410 / 812800; 1013 has turned it)
			if (status == EXIT_NORMAL && !jet->isEffectivelyDead() && !jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) &&
				!RA3JetAIUpdate::ra3VerticalByMover())
			{
				jet->setOrientation(m_facing);
				jetAI->setLocomotorGoalOrientation(m_facing);
			}
		}
		else if (pp && !jetAI->friend_keepsParkingSpaceWhenAirborne())
		{
			pp->releaseSpace(jet->getID());
		}
	}
};
RA3AirVerticalState::~RA3AirVerticalState() { if (m_generals) deleteInstance(m_generals); }

//-------------------------------------------------------------------------------------------------
/*
	OpenCNC (rules 4, F10 S2's 1013; test16-5,6, E3; round 24 B B1, air24 E1: 8004B0 / 7F3800 / 7F3760 / 7EF080 / 800540):
	every aircraft (WINGS or HOVER alike) is put over its pad at its own height each frame (7F3760: setPosition to the
	pad's x, y, not a slide; the pad reserved again, none: failure) and turns there to the pad's facing (the record:
	about 90 degrees in about 9 logic frames; ours its locomotor's turn rate, 12 degrees a frame from TurnTimeSeconds
	2 s); within pi / 20 the facing is set and it is done (7EF080). Produced at a helipad: done at once. Dead: failure.
	The exit: the landing flag off, the facing goal none (800540)
*/
class RA3AirHoverOrientState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AirHoverOrientState, "RA3AirHoverOrientState")
protected:
	virtual void crc( Xfer *xfer ) override {}
	/** Xfer Method
		* Version Info
		* 1: Initial version: where, the pad, its facing
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferCoord3D( &m_at );
		xfer->xferCoord3D( &m_pad );
		xfer->xferReal( &m_facing );
	}
	virtual void loadPostProcess() override {}

private:
	Coord3D m_at;
	Coord3D m_pad;
	Real m_facing;

public:
	RA3AirHoverOrientState( StateMachine *machine ) : State( machine, "RA3AirHoverOrientState" ), m_facing( 0.0f )
	{
		m_at.zero();
		m_pad.zero();
	}

	virtual StateReturnType onEnter() override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;
		if (jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
			return STATE_SUCCESS;
		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(true);
		jetAI->ignoreObstacleID(jet->getProducerID());
		return turn(jet, jetAI);
	}

	virtual StateReturnType update() override
	{
		Object* jet = getMachineOwner();
		if (jet->isEffectivelyDead())
			return STATE_FAILURE;
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return STATE_FAILURE;
		return turn(jet, jetAI);
	}

	/// 7F3760 then 7EF080: over the pad at its own height, then the turn (failure: no pad)
	StateReturnType turn( Object* jet, RA3JetAIUpdate* jetAI )
	{
		if (!ra3PadOf(jet, jetAI, &m_pad, &m_facing))
			return STATE_FAILURE;
		m_at.set(m_pad.x, m_pad.y, jet->getPosition()->z);
		ra3HoldAt(jet, m_at);
		const Real TURNED = PI / 20.0f;
		if (fabs(stdAngleDiff(m_facing, jet->getOrientation())) >= TURNED)
		{
			jetAI->setLocomotorGoalOrientation(m_facing);
			return STATE_CONTINUE;
		}
		jet->setOrientation(m_facing);
		return STATE_SUCCESS;
	}

	virtual void onExit( StateExitType status ) override
	{
		Object* jet = getMachineOwner();
		RA3JetAIUpdate* jetAI = RA3JetAIUpdate::of(jet);
		if( !jetAI )
			return;
		jetAI->friend_setTakeoffInProgress(false);
		jetAI->friend_setLandingInProgress(false);
		jetAI->ignoreObstacleID(INVALID_ID);
		jetAI->setLocomotorGoalNone();
	}
};
EMPTY_DTOR(RA3AirHoverOrientState)

static State *makeParkOrient( StateMachine *machine ) { return newInstance(RA3AirHoverOrientState)( machine ); }

State *RA3JetAIUpdate::ra3MakeLandAtPoint( StateMachine *machine ) { return newInstance(RA3AirVerticalState)( machine, TRUE, TRUE ); }

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, F10, test16-5,6): RA3AirVerticalState for TAKING_OFF / LANDING, RA3AirHoverOrientState for
	ORIENT_FOR_PARKING_PLACE, unless GGC_RA3_AIR_TAKEOFF16_OLD=1 / GGC_RA3_AIR_LAND16_OLD=1
	(then nullptr: the caller makes Generals' state, ra3MakeGeneralsState) */
State *RA3JetAIUpdate::ra3MakeT16State( StateMachine *machine, Int jetState )
{
	switch ( jetState )
	{
		case TAKING_OFF:
			if ( GGC_LOGIC_ENV("GGC_RA3_AIR_TAKEOFF16_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIR_TAKEOFF16_OLD")[0] == '1' )
				return nullptr;
			return newInstance(RA3AirVerticalState)( machine, FALSE );
		case LANDING:
			if ( GGC_LOGIC_ENV("GGC_RA3_AIR_LAND16_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIR_LAND16_OLD")[0] == '1' )
				return nullptr;
			return newInstance(RA3AirVerticalState)( machine, TRUE );
		case ORIENT_FOR_PARKING_PLACE:
			return makeParkOrient( machine );
		default:
			return nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3JetAIUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  RA3AIUpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "OutOfAmmoDamagePerSecond",			INI::parsePercentToReal, nullptr, offsetof( RA3JetAIUpdateModuleData, m_outOfAmmoDamagePerSecond ) },
		{ "NeedsRunway",									INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_needsRunway ) },
		{ "KeepsParkingSpaceWhenAirborne",INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_keepsParkingSpaceWhenAirborne ) },
		{ "TakeoffDistForMaxLift",				INI::parsePercentToReal, nullptr, offsetof( RA3JetAIUpdateModuleData, m_takeoffDistForMaxLift ) },
		{ "TakeoffPause",									INI::parseDurationUnsignedInt, nullptr, offsetof( RA3JetAIUpdateModuleData, m_takeoffPause ) },
		{ "MinHeight",										INI::parseReal, nullptr, offsetof( RA3JetAIUpdateModuleData, m_minHeight ) },
		{ "ParkingOffset",								INI::parseReal, nullptr, offsetof( RA3JetAIUpdateModuleData, m_parkingOffset ) },
		{ "RA3ParkingOffset",							INI::parseReal, nullptr, offsetof( RA3JetAIUpdateModuleData, m_ra3ParkingOffset ) },
		{ "SneakyOffsetWhenAttacking",		INI::parseReal, nullptr, offsetof( RA3JetAIUpdateModuleData, m_sneakyOffsetWhenAttacking ) },
		{ "AttackLocomotorType",					INI::parseIndexList, TheLocomotorSetNames, offsetof( RA3JetAIUpdateModuleData, m_attackingLoco ) },
		{ "AttackLocomotorPersistTime",		INI::parseDurationUnsignedInt, nullptr, offsetof( RA3JetAIUpdateModuleData, m_attackLocoPersistTime ) },
		{ "AttackersMissPersistTime",			INI::parseDurationUnsignedInt, nullptr, offsetof( RA3JetAIUpdateModuleData, m_attackersMissPersistTime ) },
		{ "ReturnForAmmoLocomotorType",		INI::parseIndexList, TheLocomotorSetNames, offsetof( RA3JetAIUpdateModuleData, m_returningLoco ) },
		{ "ReturnToBaseIdleTime",					INI::parseDurationUnsignedInt, nullptr, offsetof( RA3JetAIUpdateModuleData, m_returnToBaseIdleTime ) },
		{ "RA3ReturnToBaseWhenVictimDead",	INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_ra3ReturnToBaseWhenVictimDead ) },
		{ "RA3TransportHelicopter",	INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_ra3TransportHelicopter ) },
		{ "RA3CirclesForAttack",	INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_ra3CirclesForAttack ) },
		{ "ReturnToBaseWhenVictimDead",	INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_ra3ReturnToBaseWhenVictimDead ) },
		{ "CirclesForAttack",	INI::parseBool, nullptr, offsetof( RA3JetAIUpdateModuleData, m_ra3CirclesForAttack ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
Real RA3JetAIUpdate::friend_getParkingOffset() const
{
	const RA3JetAIUpdateModuleData *d = getRA3JetAIUpdateModuleData();
	if (d->m_ra3ParkingOffset != 0.0f && RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1'))
	{
		return d->m_ra3ParkingOffset;
	}
	return d->m_parkingOffset;
}

//-------------------------------------------------------------------------------------------------
AIStateMachine* RA3JetAIUpdate::makeStateMachine()
{
	// OpenCNC (rules 4, F0): with fsm on, the machine of the object's game table (SageFsm) when it builds one for jets (F10; F0: none);
	// otherwise as before
	if (const SageFsm::GameTable *fsm = OpenCNCRules::fsmTable(getObject()))
	{
		// (F10, a test) GGC_RA3_DIVEBOMBER_TEST=<template>: that jet (mode 4) as a dive bomber (mode 15, 8118F0: no aircraft
		// of Red Alert 3's has that mode in the data)
		Int mode = getRA3JetAIUpdateModuleData()->m_stateMachineMode;
		static const char *diveTest = getenv("GGC_RA3_DIVEBOMBER_TEST");
		if (diveTest && mode == 4 && getObject()->getTemplate()->getName() == diveTest)
			mode = 15;
		if (AIStateMachine *machine = SageFsm::makeMachine(fsm, SageFsm::SITE_JET, getObject(), mode, "JetAIStateMachine"))
			return machine;
	}
	if (getRA3JetAIUpdateModuleData()->m_needsRunway)
		return newInstance(RA3JetAIStateMachine)( getObject(), "RA3JetAIStateMachine");
	else
		return newInstance(RA3HeliAIStateMachine)( getObject(), "RA3HeliAIStateMachine");
}

//-------------------------------------------------------------------------------------------------
RA3JetAIUpdate::RA3JetAIUpdate( Thing *thing, const ModuleData* moduleData ) : RA3AIUpdateInterface( thing, moduleData )
{
	m_flags = 0;
	m_afterburnerSound = *(getObject()->getTemplate()->getPerUnitSound("Afterburner"));
	m_afterburnerSound.setObjectID(getObject()->getID());
	m_attackLocoExpireFrame = 0;
	m_attackersMissExpireFrame = 0;
	m_returnToBaseFrame = 0;
	m_landingPosForHelipadStuff.zero();

	m_producerLocation.zero();
	m_enginesOn = TRUE;
	m_ra3ReturnTo = INVALID_ID;
	m_ra3Returning = FALSE;
	m_ra3AttackPending = FALSE;
	m_ra3AttackVictim = INVALID_ID;
	m_ra3AttackPos.zero();
	m_ra3AttackSource = CMD_FROM_AI;
	m_ra3LandedHere = FALSE;
	m_ra3Flying = FALSE;
	m_ra3Hover = FALSE;	// (S-E2b W-3d) none when made
	m_ra3HoverPos.zero();
	m_ra3BornRise = FALSE;
	m_ra3BornRisePos.zero();
	m_ra3BornRiseTop = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, F10; round 24 B A1, air24 E1): Red Alert 3's FLYING (Object+0xB4 & 0x10, the model condition 164)
	as 1002 sets it (done) and 800350 (1010's enter) clears it; the model condition FLYING with it, for the models */
void RA3JetAIUpdate::ra3SetFlying( Bool flying )
{
	m_ra3Flying = flying;
	if ( flying )
		getObject()->setModelConditionState( MODELCONDITION_FLYING );
	else
		getObject()->clearModelConditionState( MODELCONDITION_FLYING );
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::ra3TakingOver()
{
	getProducerLocation();
	const Bool airMoverOld = (GGC_LOGIC_ENV("GGC_RA3_LOCO_BATCH2_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_BATCH2_OLD")[0] == '1') ||
		(GGC_LOGIC_ENV("GGC_RA3_AIR_HOVER_WINGS_MOVER_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1');
	if (airMoverOld || !RA3Pathfinder::ra3Rules4Game())
		return;
	Object *obj = getObject();
	m_ra3Hover = FALSE;
	m_ra3HoverPos.zero();
	m_ra3BornRise = FALSE;
	m_ra3LandedHere = FALSE;
	setFlag(TAKEOFF_IN_PROGRESS, false);
	setFlag(LANDING_IN_PROGRESS, false);
	setFlag(HAS_PENDING_COMMAND, false);
	setFlag(ALLOW_AIR_LOCO, true);
	if (RA3Locomotor *curLoco = getRA3CurLocomotor())
		curLoco->startMove();
	if (RA3Mover *mover = getRA3Mover())
		mover->ra3HoverStop();
	// (7CB660, 7AF220, E1: the change of shape leaves FLYING as it is, it is the object's; t33c, E3: the Sea-Wing's first time up is 1002, 52
	// frames from under the water, and none when it had been up before). GGC_RA3_FLYING_1002_OLD=1: on at once, no 1002, as before
	if (!ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_FLYING_1002_OLD")))
		ra3SetFlying(!obj->isKindOf(KINDOF_AIRCRAFT) || obj->isSignificantlyAboveTerrain());
}

//-------------------------------------------------------------------------------------------------
RA3JetAIUpdate::~RA3JetAIUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isIdle() const
{
	// we need to do this because we enter an idle state briefly between takeoff/landing in these cases,
	// but scripting relies on us never claiming to be "idle"...
	if (getFlag(HAS_PENDING_COMMAND))
		return false;

	return RA3AIUpdateInterface::isIdle();
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isReloading() const
{
	StateID stateID = getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() );	// (F10) in Generals' numbers
	if( stateID == RELOAD_AMMO )
	{
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isTaxiingToParking() const
{
	StateID stateID = getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() );	// (F10) in Generals' numbers
	switch( stateID )
	{
		case TAXI_FROM_HANGAR:
		case TAXI_FROM_LANDING:
		case ORIENT_FOR_PARKING_PLACE:
		case RELOAD_AMMO:
		case TAKING_OFF_AWAIT_CLEARANCE:
		case TAXI_TO_TAKEOFF:
		case PAUSE_BEFORE_TAKEOFF:
		case TAKING_OFF:
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::onObjectCreated()
{
	RA3AIUpdateInterface::onObjectCreated();
	friend_setAllowAirLoco(false);
	chooseLocomotorSet(LOCOMOTORSET_TAXIING);
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::onDelete()
{
	RA3AIUpdateInterface::onDelete();
	ParkingPlaceBehaviorInterface* pp = getPP(getObject()->getProducerID());
	if (pp)
		pp->releaseSpace(getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
/// (rules 4, S-E2b = SM-13 W-3d; test18-1 f7153-f9301, E2 + E3; r28 C, E1: 8007F0 -> 7F3980 -> AI vt+608, AI+548 = 2) a
/// drone its master makes (RA3SlavedUpdate; an ObjectCreationUpgrade: the Hammer tank's leeched drone, no parking place)
/// is born on its master in the original, rises straight up (z 210 -> 290 in 19 frames) and hovers at that top, the
/// explicit point its take-off left, while the master stands (73F160 sends nothing within 20). Ours has no take-off here
/// (Generals' rule below: flight on at once), so the hover of 1002 (RA3HostedJetState::noteFlying) never began: the rise
/// is played by RA3JetAIUpdate::ra3BornRiseStep, then FLYING (a later 1002 passes at once, as the original's) and the
/// hover at the top, its PreferredHeight over the ground. STAND-IN: the rise is ours, not 8007F0's state (its curve read
/// from test18-1). GGC_RA3_W_HOVER_OLD=1: not
static void ra3BornHover( RA3JetAIUpdate *self, Object *jet, const Object *producer )
{
	if ( producer == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || RA3SlavedUpdate::of( jet ) == nullptr )
		return;
	if ( GGC_LOGIC_ENV("GGC_RA3_W_HOVER_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_HOVER_OLD")[0] == '1' )
		return;
	const Coord3D at = *jet->getPosition();
	Real top = at.z;
	if ( const RA3Locomotor *loco = self->getRA3CurLocomotor() )
		top = TheTerrainLogic->getGroundHeight( at.x, at.y ) + loco->getPreferredHeight();
	Coord3D over = at;
	over.z = top;
	self->ra3SetHover( TRUE, &over );
	self->ra3BeginBornRise( at, top );
}

//-------------------------------------------------------------------------------------------------
/// (rules 4, S-E2b W-3d; test18-1 f7153-f7172, E2: the label read frame by frame, z 210 -> 222 -> 234 -> 244 -> 254 ->
/// 262 -> 266 -> 272 -> 274 -> 278 -> 280 ... 288, 290 by f7172: "fast first, slower each frame", about 12 frames to 95%
/// and 19 to the top; EasingTakeOffAndLanding, EasingPercentage 20%, TakeOffAndLandingSpeed 15) the rise at birth: each
/// frame EasingPercentage of what is left (none: TakeOffAndLandingSpeed), at most TakeOffAndLandingSpeed, at least half
/// a unit, straight up over where it was made (held there: what its locomotor and physics add within the frame is put
/// right the next one, as RA3AirVerticalState), TAKING_OFF while it goes; at the top FLYING. An order meanwhile (not
/// idle): the rise is let go, the AI's own 1002 takes it up (FLYING not set yet). STAND-IN: the step's rule is our
/// reading of the record (20% of 80 = 16, then 12.8, 10.2, 8.2 ...: the record's 16, 12, 10, 10, 8, 4.5 ...)
void RA3JetAIUpdate::ra3BornRiseStep()
{
	if ( !m_ra3BornRise )
		return;
	Object *jet = getObject();
	// (r36 candidate 11) held (GGC_RA3_W_RISE_ACQUIRE_OFF=1): an order waits as pending (RA3JetAIUpdate::isIdle false), so
	// only the machine's own idle counts
	const Bool holds = ra3BornRiseHolds();
	if ( jet->isEffectivelyDead() || !( holds ? RA3AIUpdateInterface::isIdle() : isIdle() ) )
	{
		m_ra3BornRise = FALSE;
		jet->clearModelConditionState( MODELCONDITION_TAKING_OFF );
		return;
	}
	const Real left = m_ra3BornRiseTop - m_ra3BornRisePos.z;
	Real step = left;
	const RA3Locomotor *loco = getRA3CurLocomotor();
	if ( loco != nullptr && loco->getRA3TakeOffAndLandingSpeed() > 0.0f )
	{
		const Real cap = loco->getRA3TakeOffAndLandingSpeed();
		Real s = loco->getRA3TakeOffEasing() > 0.0f ? left * loco->getRA3TakeOffEasing() : cap;
		if ( s < 0.5f )
			s = 0.5f;
		if ( s > cap )
			s = cap;
		if ( s < step )
			step = s;
	}
	m_ra3BornRisePos.z += step;
	jet->setModelConditionState( MODELCONDITION_TAKING_OFF );
	jet->setPosition( &m_ra3BornRisePos );
	if ( PhysicsBehavior *physics = jet->getPhysics() )
	{
		physics->scrubVelocity2D( 0.0f );
		physics->scrubVelocityZ( 0.0f );
	}
	if ( m_ra3BornRisePos.z >= m_ra3BornRiseTop )
	{
		m_ra3BornRise = FALSE;
		jet->clearModelConditionState( MODELCONDITION_TAKING_OFF );
		ra3SetFlying( TRUE );
	}
	else if ( holds )
		ra3NoAutoAcquireFor( 1 );	// (r36 candidate 11) held: no look round this frame (its machine runs after this)
}

//-------------------------------------------------------------------------------------------------
/// (rules 4, S-E2b W-3d; r36 candidate 11: whether the original's drone takes an order or a target while it rises at
/// birth is not known: STAND-IN either way) GGC_RA3_W_RISE_ACQUIRE_OFF=1: "up first, then out": while it rises an order
/// is kept as pending (as under Generals' take-off, aiDoCommand) and its look round finds nothing; at the top the
/// pending order is given (update's idle). Unset: "it may look while it rises": an order or what its look round finds
/// ends the rise where it is (ra3BornRiseStep), FLYING not set (a later 1002 takes it up)
Bool RA3JetAIUpdate::ra3BornRiseHolds() const
{
	return m_ra3BornRise && GGC_LOGIC_ENV("GGC_RA3_W_RISE_ACQUIRE_OFF") && GGC_LOGIC_ENV("GGC_RA3_W_RISE_ACQUIRE_OFF")[0] == '1';
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::getProducerLocation()
{
	if (getFlag(HAS_PRODUCER_LOCATION))
		return;

	Object* jet = getObject();
	Object* airfield = TheGameLogic->findObjectByID( jet->getProducerID() );
	if (airfield == nullptr)
		m_producerLocation = *jet->getPosition();
	else
		m_producerLocation = *airfield->getPosition();

	/*
		if we aren't allowed to fly, then we should be parked (or at least taxiing),
		which implies we have a parking place reserved. If we don't, it's probably
		because we were directly spawned via script (or directly placed on the map).
		So, check to see if we have no parking place, and if not, quietly enable flight.
	*/
	ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
	if (!pp || !pp->hasReservedSpace(jet->getID()))
	{
		friend_setAllowAirLoco(true);
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		ra3BornHover(this, jet, airfield);	// (S-E2b W-3d) a drone its master made: it rises from where it is made, then hovers
	}
	else
	{
		friend_setAllowAirLoco(false);
		chooseLocomotorSet(LOCOMOTORSET_TAXIING);
	}

	setFlag(HAS_PRODUCER_LOCATION, true);

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E148 12-05, the launch-point and garrison package B: JET_ATTACKLOCO; R45B-10, r44_result_B-cont 8-2: Red
/// Alert 3's RA3JetAIUpdate has AIUpdateInterface's table slot for slot, no attack locomotor, E2) whether an attack leaves the
/// locomotor set alone (ours took AttackLocomotorType, default NORMAL, every frame of an attack: the Sea-wing's water
/// locomotor in the air, AIR2-4). GGC_RA3_JET_ATTACKLOCO_OLD=1: as before
static Bool ra3JetAttackLocoOff()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_JET_ATTACKLOCO_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3JetAIUpdate::update()
{
	// OpenCNC (rules 4, E168 12-06, FIRSTMODULE; 722700 / 7AF220) not its object's AI (the Sea-wing on the water): asleep, its machine as
	// it is. An object with one AI module: never
	if (getObject()->getAI() != this && getObject()->getAI() != nullptr)
		return UPDATE_SLEEP_FOREVER;
	const RA3JetAIUpdateModuleData* d = getRA3JetAIUpdateModuleData();

	getProducerLocation();
	ra3BornRiseStep();	// (S-E2b W-3d) a drone its master made: its rise at birth, a frame of it

	Object* jet = getObject();

	ParkingPlaceBehaviorInterface* pp = getPP(getObject()->getProducerID());

	// If idle & out of ammo, return
	// have to call our parent's isIdle, because we override it to never return true
	// when we have a pending command...
	UnsignedInt now = TheGameLogic->getFrame();

	// (R10.11) GGC_RA3_PARKLOG=1: a parked one's facing when it changes, and its state
	{
		static const Bool parkLog = getenv("GGC_RA3_PARKLOG") != nullptr;
		if (parkLog && pp && !getFlag(ALLOW_AIR_LOCO))
		{
			static std::map<ObjectID, Real> lastOrient;
			Real &last = lastOrient[jet->getID()];
			if (fabs(last - jet->getOrientation()) > 0.01f)
			{
				fprintf(stderr, "[park] %u %s %u: on the ground, orient %.1f, state %u\n", now, jet->getTemplate()->getName().str(),
				        (unsigned)jet->getID(), jet->getOrientation() * 180 / PI, (unsigned)getStateMachine()->getCurrentStateID());
				last = jet->getOrientation();
			}
		}
	}

	// OpenCNC (Red Alert 3, R6.6): made to attack (the carrier's drones: their weapons are there now)
	if (m_ra3AttackPending)
	{
		m_ra3AttackPending = FALSE;
		Object* victim = TheGameLogic->findObjectByID(m_ra3AttackVictim);
		if (victim && !victim->isEffectivelyDead())
			aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, m_ra3AttackSource);
		else
			aiAttackPosition(&m_ra3AttackPos, NO_MAX_SHOTS_LIMIT, m_ra3AttackSource);
	}
	// OpenCNC (Red Alert 3, R6.6): made to come back to its source (the carrier's drones); (rules 4, F10, round 24 B C1)
	// not when its machine does it (mode 14's native 54, RA3ReturnToSourceState)
	const SageMachine* ra3Machine = dynamic_cast<const SageMachine*>(getStateMachine());
	if (m_ra3ReturnTo != INVALID_ID && !(ra3Machine && ra3Machine->getMode() == 14 && SageFsm::nativeRow(getObject(), 54)) &&
	    ra3UpdateReturnToSource())
		return UPDATE_SLEEP_NONE;
	// (rules 4, F10; round 24 B, airfield 71 / 72) Red Alert 3's machine: empty with nowhere to land it waits in 8 (54
	// fails without an airfield, 81EE40: 8 -> 54 -> 8 ...); its OutOfAmmoDamagePerSecond hurts it there, as Generals'
	// RA3JetCirclingDeadAirfieldState does (where the original does it is not in the exports: a stand-in)
	// (that is 845ED0, the player's: RA3ParkingPlaceBehavior::wearAircraftWithoutSpots)
	if (ra3Machine && !ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_AIRCRAFT_WEAR_OLD")) &&
		SageFsm::nativeRow(getObject(), 54) && getStateMachine()->getCurrentStateID() == 8 &&
	    isOutOfSpecialReloadAmmo() && d->m_outOfAmmoDamagePerSecond > 0)
	{
		Object* jet = getObject();
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = DEATH_NORMAL;
		damageInfo.in.m_sourceID = INVALID_ID;
		damageInfo.in.m_amount = d->m_outOfAmmoDamagePerSecond * SECONDS_PER_LOGICFRAME_REAL * jet->getBodyModule()->getMaxHealth();
		jet->attemptDamage( &damageInfo );
	}

	// OpenCNC (Red Alert 3, R6.6): a transport helicopter with nothing to do lands where it is while passengers want to
	// get in or out, and flies again when none do
	if (d->m_ra3TransportHelicopter && RA3AIUpdateInterface::isIdle() && !getFlag(HAS_PENDING_COMMAND) &&
	    !getFlag(TAKEOFF_IN_PROGRESS) && !getFlag(LANDING_IN_PROGRESS))
	{
		const ContainModuleInterface* contain = jet->getContain();
		// (68 fetches those who want in: 796E70 -> 75; what is left here is one told to get out by itself)
		const RA3OpenContain *open = dynamic_cast<const RA3OpenContain *>(contain);
		const Bool fetched = open != nullptr && open->hasObjectsWantingToEnter() && ra3Machine != nullptr &&
			ra3Machine->isNative(RA3States::PREPARE_FOR_BOARDING) && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_HELI_BOARD68_OLD"));
		// (802450, E1) nobody waits for the ground to get out: he is put on it. GGC_RA3_EXIT_BELOW_OLD=1: it lands for him
		const Bool outBelow = ra3Machine != nullptr && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_EXIT_BELOW_OLD"));
		const Bool waiting = contain && !fetched && (outBelow ? open != nullptr && open->hasObjectsWantingToEnter() : contain->hasObjectsWantingToEnterOrExit());
		if (waiting && getFlag(ALLOW_AIR_LOCO))
		{
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState( RA3_LAND_HERE );
		}
		else if (!waiting && m_ra3LandedHere)
		{
			friend_setAllowAirLoco(true);
			chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		}
	}
	// (not while 28 or 68 has it down: only 1002 puts FLYING on, 8006A0 / 8007F0, E1)
	const StateID ra3Root = ra3Machine != nullptr ? ra3Machine->getCurrentStateID() : (StateID)INVALID_STATE_ID;
	const Bool ra3HeldLow = ra3Machine != nullptr && (ra3Root == RA3States::PREPARE_FOR_BOARDING || ra3Root == RA3States::MOVE_AND_EVACUATE) &&
		ra3Machine->isNative(ra3Root);
	// (8006A0 and 8007F0 put FLYING on, 800350 takes it off, nothing else, E1): not by its height. GGC_RA3_FLYING_1002_OLD=1: as before
	if (RA3Pathfinder::ra3Rules4Game() && !m_ra3Flying && !m_ra3LandedHere && !ra3HeldLow &&
	    !(ra3Machine != nullptr && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_FLYING_1002_OLD"))) &&
	    !getFlag(TAKEOFF_IN_PROGRESS) && !getFlag(LANDING_IN_PROGRESS) &&
	    getFlag(ALLOW_AIR_LOCO) && jet->isSignificantlyAboveTerrain() &&
	    !(GGC_LOGIC_ENV("GGC_RA3_LOCO_BATCH2_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_BATCH2_OLD")[0] == '1') &&
	    !(GGC_LOGIC_ENV("GGC_RA3_AIR_HOVER_WINGS_MOVER_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1'))
	{
		ra3SetFlying(TRUE);
	}

	// (7D9F10 and 7A9870, E1: 1.12's update has none of what follows) the way home without ammunition is the machine's own, the condition
	// 7F2540 -> 54 of its rows: every weapon empty and none that loads by itself. GGC_RA3_AIR_RELOAD_RETURN_OLD=1: Zero Hour's too (any
	// weapon that loads at the base empty; its order kept for afterwards; ReturnForAmmoLocomotorType, a set 1.12 has not)
	const Bool ra3Native = ra3Machine != nullptr && SageFsm::nativeRow(getObject(), 54);
	const Bool ra3ReloadByMachine = ra3Native && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_AIR_RELOAD_RETURN_OLD"));
	// one without a parking place of its own (KindOf 72) does not stand at the airfield to be healed and sent up again
	const Bool ra3NoPadVisit = ra3Native && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_HELI_PADLAND_OLD"));

	// srj sez: not 100% sure on this. calling RELOAD_AMMO "idle" allows us to get healed while reloading,
	// but might have other side effects we didn't want. if this does prove to cause a bug, be sure
	// that jets (and ESPECIALLY comanches) are still getting healed at airfields.
	if (RA3AIUpdateInterface::isIdle() || getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) == RELOAD_AMMO)	// (F10)
	{
		if (pp != nullptr)
		{
			if (!getFlag(ALLOW_AIR_LOCO) &&
					!getFlag(HAS_PENDING_COMMAND) && !m_ra3LandedHere && !ra3NoPadVisit &&
						jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) &&
						jet->getBodyModule()->getHealth() == jet->getBodyModule()->getMaxHealth())
			{
				// we're completely healed, so take off again
				pp->setHealee(jet, false);
				friend_setAllowAirLoco(true);
				getStateMachine()->clear();
				setLastCommandSource( CMD_FROM_AI );
				getStateMachine()->setState( TAKING_OFF_AWAIT_CLEARANCE );

#if !RETAIL_COMPATIBLE_CRC
				// TheSuperHackers @bugfix arcticdolphin 02/03/2026 Move healed helicopter to rally point if present.
				if (Object *airfield = TheGameLogic->findObjectByID( jet->getProducerID() ))
				{
					if (ExitInterface *exitInterface = airfield->getObjectExitInterface())
					{
						if (const Coord3D *rallyPoint = exitInterface->getRallyPoint())
						{
							aiMoveToPosition( rallyPoint, CMD_FROM_AI );
						}
					}
				}
#endif
			}
			else
			{
				pp->setHealee(jet, !getFlag(ALLOW_AIR_LOCO));
			}
		}

		// note that we might still have weapons with ammo, but still be forced to return to reload.
		if (!ra3ReloadByMachine && isOutOfSpecialReloadAmmo() && getFlag(ALLOW_AIR_LOCO))
		{
			m_returnToBaseFrame = 0;

			setFlag(USE_SPECIAL_RETURN_LOCO, true);
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
		}
		else if (getFlag(HAS_PENDING_COMMAND) &&
			// srj sez: if we are reloading ammo, wait will we are done before processing the pending command.
			getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) != RELOAD_AMMO)	// (F10)
		{
			m_returnToBaseFrame = 0;

			AICommandParms parms(AICMD_MOVE_TO_POSITION, CMD_FROM_AI);	// values don't matter, will be wiped by next line
			m_mostRecentCommand.reconstitute(parms);
			setFlag(HAS_PENDING_COMMAND, false);

 			aiDoCommand(&parms);
		}
		else if (m_returnToBaseFrame != 0 && now >= m_returnToBaseFrame && getFlag(ALLOW_AIR_LOCO))
		{
			m_returnToBaseFrame = 0;
			DEBUG_ASSERTCRASH(ra3ReloadByMachine || isOutOfSpecialReloadAmmo() == false, ("Hmm, this seems unlikely -- isOutOfSpecialReloadAmmo()==false"));
			setFlag(USE_SPECIAL_RETURN_LOCO, false);
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
		}
		else if (m_returnToBaseFrame  == 0 && d->m_returnToBaseIdleTime > 0 && getFlag(ALLOW_AIR_LOCO))
		{
			m_returnToBaseFrame = now + d->m_returnToBaseIdleTime;
		}
	}
	else
	{
		if (pp != nullptr)
		{
			pp->setHealee(getObject(), false);
		}
		m_returnToBaseFrame = 0;
		if (!ra3ReloadByMachine && getFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD) &&
						isOutOfSpecialReloadAmmo() && getFlag(ALLOW_AIR_LOCO))
		{
			setFlag(USE_SPECIAL_RETURN_LOCO, true);
			setFlag(HAS_PENDING_COMMAND, true);
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false);
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
		}
	}

	Real minHeight = friend_getMinHeight();
	if( pp )
	{
		minHeight += pp->getLandingDeckHeightOffset();
	}

	Drawable* draw = jet->getDrawable();
	if (draw != nullptr)
	{
		StateID id = getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() );	// (F10) in Generals' numbers
		Bool needToCheckMinHeight = (id >= JETAISTATETYPE_FIRST && id <= JETAISTATETYPE_LAST) ||
																	!jet->isAboveTerrain() ||
																	!getFlag(ALLOW_AIR_LOCO);
		if( needToCheckMinHeight || jet->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
		{
			Real ht = jet->isAboveTerrain() ? jet->getHeightAboveTerrain() : 0;
			if (ht < minHeight)
			{
				Matrix3D tmp(1);
				tmp.Set_Z_Translation(minHeight - ht);
				draw->setInstanceMatrix(&tmp);
			}
			else
			{
				draw->setInstanceMatrix(nullptr);
			}
		}
		else
		{
			draw->setInstanceMatrix(nullptr);
		}
	}

	PhysicsBehavior* physics = jet->getPhysics();
	if (physics->getVelocityMagnitude() > 0 && getFlag(ALLOW_AIR_LOCO))
		jet->setModelConditionState(MODELCONDITION_JETEXHAUST);
	else
		jet->clearModelConditionState(MODELCONDITION_JETEXHAUST);

	if (jet->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		if (!ra3JetAttackLocoOff())	// (rules 4, E148 12-05, 4B JET_ATTACKLOCO: see ra3JetAttackLocoOff)
			m_attackLocoExpireFrame = now + d->m_attackLocoPersistTime;
		m_attackersMissExpireFrame = now + d->m_attackersMissPersistTime;
	}
	else
	{
		if (m_attackLocoExpireFrame != 0 && now >= m_attackLocoExpireFrame)
		{
			m_attackLocoExpireFrame = 0;
#if !RETAIL_COMPATIBLE_CRC
			// TheSuperHackers @bugfix arcticdolphin 04/03/2026 Reset locomotor when attack locomotor timer expires.
			// Relevant for the Supersonic Mode of the USA Aurora.
			chooseLocomotorSet(LOCOMOTORSET_NORMAL);
#endif
		}
		if (m_attackersMissExpireFrame != 0 && now >= m_attackersMissExpireFrame)
		{
			m_attackersMissExpireFrame = 0;
		}
	}

	if (m_attackLocoExpireFrame != 0)
	{
		chooseLocomotorSet(d->m_attackingLoco);
	}
	else if (getFlag(USE_SPECIAL_RETURN_LOCO))
	{
		chooseLocomotorSet(d->m_returningLoco);
	}


	if( !jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
	{
		Drawable *draw = jet->getDrawable();
		if( draw )
		{
			if( getFlag(TAKEOFF_IN_PROGRESS) ||
					getFlag(LANDING_IN_PROGRESS) ||
					getObject()->isSignificantlyAboveTerrain() ||
					isMoving() ||
					isWaitingForPath() )
			{
				if( !m_enginesOn )
				{
					//We just started moving, therefore turn on the engines!
					draw->enableAmbientSound( TRUE );
					m_enginesOn = TRUE;
				}
			}
			else if( m_enginesOn )
			{
				//We're no longer moving, so turn off the engines!
				draw->enableAmbientSound( FALSE );
				m_enginesOn = FALSE;
			}
		}
	}


	/*UpdateSleepTime ret =*/ RA3AIUpdateInterface::update();
	//return (mine < ret) ? mine : ret;
	/// @todo srj -- someday, make sleepy. for now, must not sleep.
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::chooseLocomotorSet(LocomotorSetType wst)
{
	const RA3JetAIUpdateModuleData* d = getRA3JetAIUpdateModuleData();
	if (!getFlag(ALLOW_AIR_LOCO))
	{
		wst = LOCOMOTORSET_TAXIING;
	}
	else if (m_attackLocoExpireFrame != 0)
	{
		wst = d->m_attackingLoco;
	}
	else if (getFlag(USE_SPECIAL_RETURN_LOCO))
	{
		wst = d->m_returningLoco;
	}
	return RA3AIUpdateInterface::chooseLocomotorSet(wst);
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::setLocomotorGoalNone()
{
	if ((getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS)) &&
			getFlag(ALLOW_AIR_LOCO) && !getFlag(ALLOW_CIRCLING))
	{
		Object* jet = getObject();
		Coord3D desiredPos = *jet->getPosition();
		const Coord3D* dir = jet->getUnitDirectionVector2D();
		desiredPos.x += dir->x * 1000.0f;
		desiredPos.y += dir->y * 1000.0f;
		setLocomotorGoalPositionExplicit(desiredPos);
	}
	else
	{
		RA3AIUpdateInterface::setLocomotorGoalNone();
	}
}

//----------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::getSneakyTargetingOffset(Coord3D* offset) const
{
	if (m_attackersMissExpireFrame != 0 && TheGameLogic->getFrame() < m_attackersMissExpireFrame)
	{
		if (offset)
		{
			const RA3JetAIUpdateModuleData* d = getRA3JetAIUpdateModuleData();
			const Object* jet = getObject();
			const Coord3D* dir = jet->getUnitDirectionVector2D();
			offset->x = dir->x * d->m_sneakyOffsetWhenAttacking;
			offset->y = dir->y * d->m_sneakyOffsetWhenAttacking;
			offset->z = 0.0f;
		}
		return true;
	}
	else
	{
		return false;
	}
}

//----------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isAllowedToMoveAwayFromUnit() const
{
	// parked (or landing) units don't get to do this.
	if (!getFlag(ALLOW_AIR_LOCO) || getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS))
		return false;

	return RA3AIUpdateInterface::isAllowedToMoveAwayFromUnit();
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isDoingGroundMovement() const
{
	// srj per jba: Air units should never be doing ground movement, even when taxiing...
	// (exception: see getTreatAsAircraftForLocoDistToGoal)
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::getTreatAsAircraftForLocoDistToGoal() const
{
	// exception to isDoingGroundMovement: should never treat as aircraft for dist-to-goal when taxiing.
	if (getFlag(TAXI_IN_PROGRESS))
	{
		return false;
	}
	else
	{
		return RA3AIUpdateInterface::getTreatAsAircraftForLocoDistToGoal();
	}
}

//----------------------------------------------------------------------------------------
/**
 * Follow the path defined by the given array of points
 */
void RA3JetAIUpdate::privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction )
{
	if (exitProduction)
	{
		getStateMachine()->clear();
		if( ignoreObject )
			ignoreObstacle( ignoreObject );
		setLastCommandSource( cmdSource );
		if (getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
			getStateMachine()->setState( TAKING_OFF_AWAIT_CLEARANCE );
		else
			getStateMachine()->setState( TAXI_FROM_HANGAR );
	}
	else
	{
		RA3AIUpdateInterface::privateFollowPath(path, ignoreObject, cmdSource, exitProduction);
	}
}

//----------------------------------------------------------------------------------------
void RA3JetAIUpdate::privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource )
{
	// nothing yet... might need to override. not sure. (srj)
	RA3AIUpdateInterface::privateFollowPathAppend(pos, cmdSource);
}

//----------------------------------------------------------------------------------------
/// OpenCNC (rules 4, T38-14) see the header: 796E70's jets' branch as it is made
Bool RA3JetAIUpdate::ra3EnterAtExit( Object *airfield )
{
	getProducerLocation();
	const StateID before = getStateMachine()->getCurrentStateID();
	doLandingCommand( airfield, CMD_FROM_AI );
	return getStateMachine()->getCurrentStateID() != before;
}

//----------------------------------------------------------------------------------------
void RA3JetAIUpdate::doLandingCommand(Object *airfield, CommandSourceType cmdSource)
{
	if (getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
	{
		m_landingPosForHelipadStuff = *airfield->getPosition();

		Coord3D tmp;
		FindPositionOptions options;
		options.maxRadius = airfield->getGeometryInfo().getBoundingCircleRadius() * 10.0f;
		if (ThePartitionManager->findPositionAround(&m_landingPosForHelipadStuff, &options, &tmp))
			m_landingPosForHelipadStuff = tmp;
	}

	for (BehaviorModule** i = airfield->getBehaviorModules(); *i; ++i)
	{
		ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
		if (pp == nullptr)
			continue;

		if (getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) ||
				pp->reserveSpace(getObject()->getID(), friend_getParkingOffset(), nullptr))
		{
			// if we had a space at another airfield, release it
			ParkingPlaceBehaviorInterface* oldPP = getPP(getObject()->getProducerID());
			if (oldPP != nullptr && oldPP != pp)
			{
				oldPP->releaseSpace(getObject()->getID());
			}

			getObject()->setProducer(airfield);
			DEBUG_ASSERTCRASH(isOutOfSpecialReloadAmmo() == false, ("Hmm, this seems unlikely -- isOutOfSpecialReloadAmmo()==false"));
			setFlag(USE_SPECIAL_RETURN_LOCO, false);
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false);
			setLastCommandSource( cmdSource );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
			return;
		}
	}
}

//----------------------------------------------------------------------------------------
void RA3JetAIUpdate::notifyVictimIsDead()
{
	// (ReturnToBaseWhenVictimDead, the module data's +97: 1.12 fills it and never reads it, all its code searched, E2) after its victim it
	// does what its stance says. GGC_RA3_VICTIM_DEAD_RETURN_OLD=1: home, as before
	if (SageFsm::nativeRow(getObject(), 54) && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_VICTIM_DEAD_RETURN_OLD")))
		return;
	// OpenCNC (Red Alert 3, R6.6): an aircraft without a runway goes back too when its data says so
	if (getRA3JetAIUpdateModuleData()->m_needsRunway || getRA3JetAIUpdateModuleData()->m_ra3ReturnToBaseWhenVictimDead)
		m_returnToBaseFrame = TheGameLogic->getFrame();
}

//----------------------------------------------------------------------------------------
/**
 * Enter the given object
 */
void RA3JetAIUpdate::privateEnter( Object *objectToEnter, CommandSourceType cmdSource )
{
	// we are already landing. just ignore it.
	if (getFlag(LANDING_IN_PROGRESS))
		return;

	if( !TheActionManager->canEnterObject( getObject(), objectToEnter, cmdSource, DONT_CHECK_CAPACITY ) )
		return;

	doLandingCommand(objectToEnter, cmdSource);
}

//----------------------------------------------------------------------------------------
/**
 * Get repaired at the repair depot
 */
void RA3JetAIUpdate::privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource )
{
	// we are already landing. just ignore it.
	if (getFlag(LANDING_IN_PROGRESS))
		return;

	// sanity, if we can't get repaired from here get out of here
	if( TheActionManager->canGetRepairedAt( getObject(), repairDepot, cmdSource ) == FALSE )
		return;

	// dock with the repair depot
	doLandingCommand( repairDepot, cmdSource );

}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isParkedAt(const Object* obj) const
{
	if (!getFlag(ALLOW_AIR_LOCO) &&
			!getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) &&
			obj != nullptr)
	{
		Object* airfield;
		ParkingPlaceBehaviorInterface* pp = getPP(getObject()->getProducerID(), &airfield);
		if (pp != nullptr && airfield != nullptr && airfield == obj)
		{
			return true;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::ra3ParkedAtAirfield() const
{
	if (getFlag(ALLOW_AIR_LOCO) || getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS))
		return false;
	const Object *airfield = TheGameLogic->findObjectByID(getObject()->getProducerID());
	return airfield != nullptr && isParkedAt(airfield);
}

//-------------------------------------------------------------------------------------------------
/// (811E40, E1: 33 UnitAIAttackMoveToGoalState's machine begins with 1002 too, as those below) an attack-move takes off by itself, straight
/// up from its pad, where 33 is Red Alert 3's. Generals' take-off drew it to a path cell first. GGC_RA3_JET33_TAKEOFF_OLD=1: as before
/// The modes whose 33 has that machine here (RA3FsmTable.cpp, buildAircraftRoots): the jets' 4 / 15 / 16, the helicopters' 1 / 2 / 13; not 14
static Bool ra3AttackMoveTakesOffItself( Int mode, AICommandType cmd )
{
	auto isOn = []( const char *v ) -> Bool { return v != nullptr && v[0] == '1'; };
	if ( cmd != AICMD_ATTACKMOVE_TO_POSITION || isOn( GGC_LOGIC_ENV("GGC_RA3_JET33_TAKEOFF_OLD") ) || isOn( GGC_LOGIC_ENV("GGC_RA3_JET33_OLD") ) )
		return FALSE;
	if ( mode == 1 || mode == 2 || mode == 13 )
		return !isOn( GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") );
	return mode == 4 || mode == 15 || mode == 16;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, F10): an order whose root row is native in the aircraft roots (1 / 10 / 11 / 9), its child
	beginning with 1002 (812610, 811FC0 / 812120, 8123D0 / 8124E0, 81E180; the helicopters' 81E420 / 81E720 / 8274F0) */
static Bool ra3OrderTakesOffItself( AICommandType cmd )
{
	switch ( cmd )
	{
		case AICMD_MOVE_TO_POSITION:
		case AICMD_ATTACK_OBJECT:
		case AICMD_FORCE_ATTACK_OBJECT:
		case AICMD_ATTACK_POSITION:
			return TRUE;
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** 787500, E1: an order is kept for later only while the machine is locked, a special path runs or the object is disabled; in the middle
	of 1002, 1013 or 1010 it is carried out at once (the state's exit, 812C80 / 800540 / 812800, puts its things away; not FLYING yet, the
	new one's 1002 goes on up from where it is). Not in our own states (3000 and up), which are none of 1.12's */
Bool RA3JetAIUpdate::ra3OrdersAtOnce() const
{
	if ( !ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_AIR_ORDER_ATONCE_OLD") ) || !SageFsm::nativeRow( getObject(), 54 ) )
		return FALSE;
	const SageMachine *machine = dynamic_cast<const SageMachine *>( getStateMachine() );
	return machine != nullptr && machine->getCurrentStateID() < 3000;
}

//-------------------------------------------------------------------------------------------------
/** the orders whose root row begins with 1.12's own way up or down, besides ra3OrderTakesOffItself's: 28 (811530, the helicopters'), and
	the jets' 16 (8377B0: its 1 is JetAIMoveToGoalState, 812610, which begins with 1002). E1 */
Bool RA3JetAIUpdate::ra3TakesStateItself( AICommandType cmd ) const
{
	const Object *me = getObject();
	switch ( cmd )
	{
		case AICMD_EVACUATE:
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE:
			return ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_HELI_EVACUATE28_OLD") ) && SageFsm::nativeRow( me, RA3States::MOVE_AND_EVACUATE );
		case AICMD_GUARD_POSITION:
		{
			const Int mode = getRA3JetAIUpdateModuleData()->m_stateMachineMode;
			return ( mode == 4 || mode == 15 ) && ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_AIR_ROWS1002_OLD") ) && SageFsm::nativeRow( me, RA3States::GUARD );
		}
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::aiDoCommand(const AICommandParms* parms)
{
	// call this from aiDoCommand as well as update, because this can
	// be called before update ever is... if the unit is placed on a map,
	// and a script tells it to do something with a condition of TRUE!
	getProducerLocation();

	if (!isAllowedToRespondToAiCommands(parms))
		return;

	// note that we always store this, even if nothing will be "pending".
	m_mostRecentCommand.store(*parms);

	// (rules 4, S-E2b W-3d; r36 candidate 11, STAND-IN) GGC_RA3_W_RISE_ACQUIRE_OFF=1: a drone its master made, rising at
	// birth, keeps the order till its top (ra3BornRiseHolds), as under a take-off just below
	if (ra3BornRiseHolds())
	{
		setFlag(HAS_PENDING_COMMAND, true);
		return;
	}

	if (getFlag(LANDING_IN_PROGRESS) &&
	    getRA3JetAIUpdateModuleData()->m_ra3TransportHelicopter &&
	    getStateMachine()->aiStateTypeOf(getStateMachine()->getCurrentStateID()) == RA3_LAND_HERE &&
	    parms->m_cmdSource == CMD_FROM_PLAYER &&
	    parms->m_cmd != AICMD_EVACUATE && parms->m_cmd != AICMD_EXIT && parms->m_cmd != AICMD_IDLE &&
	    RA3Pathfinder::ra3Rules4Game() &&
	    !(GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_TRANSPORT_OLD") && GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_TRANSPORT_OLD")[0] == '1') &&
	    !(GGC_LOGIC_ENV("GGC_RA3_HELI_TRANSPORT_BOARD_OLD") && GGC_LOGIC_ENV("GGC_RA3_HELI_TRANSPORT_BOARD_OLD")[0] == '1'))
	{
		getStateMachine()->clear();
		friend_setLandingInProgress(false);
		friend_setAllowAirLoco(true);
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	}

	// (7904E0's 7 and 82CFC0, E1) let them out: an AIRCRAFT in the air (AIRBORNE_TARGET) is given command 3, to the ground under it: 28
	// brings it down, lets them out and takes it up (811530). One on the ground lets them out where it is
	const Bool ra3Out = parms->m_cmd == AICMD_EVACUATE && ra3TakesStateItself( AICMD_EVACUATE );
	if (ra3Out && getObject()->isAirborneTarget())
	{
		const ContainModuleInterface *contain = getObject()->getContain();
		if (contain == nullptr || contain->getContainCount() == 0)
			return;
		AICommandParms down(AICMD_MOVE_TO_POSITION_AND_EVACUATE, parms->m_cmdSource);
		down.m_pos = *getObject()->getPosition();
		down.m_pos.z = TheTerrainLogic->getLayerHeight( down.m_pos.x, down.m_pos.y, TheTerrainLogic->getHighestLayerForDestination( &down.m_pos ) );
		aiDoCommand(&down);
		return;
	}

	if ((getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS)) && !ra3OrdersAtOnce())
	{
		// have to wait for takeoff or landing to complete, just store the sucker
		setFlag(HAS_PENDING_COMMAND, true);
		return;
	}
	else if (parms->m_cmd == AICMD_IDLE && getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) == RELOAD_AMMO)	// (F10)
	{
		// uber-special-case... if we are told to idle, but are reloading ammo, ignore it for now,
		// since we're already doing "nothing" and responding to this will cease our reload...
		// don't just return, tho, in case we were (say) reloading during a guard stint.
		setFlag(HAS_PENDING_COMMAND, true);
		return;
	}
	// (721AD0, E1: command 5 is the root's 0 for an aircraft as for the rest, JetAIUpdate has the same slot; no way home in it).
	// GGC_RA3_AIR_STOP_OLD=1: Zero Hour's, a plane told to stop in the air goes home
	else if( parms->m_cmd == AICMD_IDLE && !(SageFsm::nativeRow(getObject(), 54) && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_AIR_STOP_OLD"))) &&
		getObject()->isAirborneTarget() && !getObject()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) &&
		m_ra3ReturnTo == INVALID_ID )
	{
		getStateMachine()->clear();
		setLastCommandSource( CMD_FROM_AI );
		getStateMachine()->setState( RETURNING_FOR_LANDING );
		return;
	}
	// OpenCNC (Red Alert 3, R6.6): a transport helicopter told to let its passengers out while flying lands first
	else if (!ra3Out && getRA3JetAIUpdateModuleData()->m_ra3TransportHelicopter && getFlag(ALLOW_AIR_LOCO) &&
	         (parms->m_cmd == AICMD_EVACUATE || parms->m_cmd == AICMD_EXIT))
	{
		m_mostRecentCommand.store(*parms);
		setFlag(HAS_PENDING_COMMAND, true);
		getStateMachine()->clear();
		setLastCommandSource( CMD_FROM_AI );
		getStateMachine()->setState( RA3_LAND_HERE );
		return;
	}
	// (rules 4, F10; round 24 B A4 / 24.2.4, air24 E1: 787500 stores an order only while the machine is locked or the
	// unit disabled) an aircraft whose machine is Red Alert 3's (its 54 native) takes a move or an attack on its pad as in
	// the air: those rows' children begin with 1002, which takes it off; not Generals' take-off first with the order
	// pending. The orders into Generals' states (guard-retaliate, hunt, ...: no 1002) still take off first
	else if (!getFlag(ALLOW_AIR_LOCO) && !(m_ra3LandedHere && (parms->m_cmd == AICMD_EVACUATE || parms->m_cmd == AICMD_EXIT)) &&
	         !((ra3OrderTakesOffItself(parms->m_cmd) || ra3TakesStateItself(parms->m_cmd) || ra3AttackMoveTakesOffItself(getRA3JetAIUpdateModuleData()->m_stateMachineMode, parms->m_cmd)) &&
	           SageFsm::nativeRow(getObject(), 54)))
	{
#if RETAIL_COMPATIBLE_CRC
		// RA3 (as the tweak below, which retail-compatible builds leave out): a parked aircraft out of ammo keeps an
		// offensive command till it has reloaded, instead of taking off and coming straight back.
		if (TheGlobalData->m_ra3Only && isOutOfSpecialReloadAmmo())
		{
			switch (parms->m_cmd)
			{
				case AICMD_ATTACKMOVE_TO_POSITION:
				case AICMD_ATTACK_AREA:
				case AICMD_ATTACK_OBJECT:
				case AICMD_ATTACK_POSITION:
				case AICMD_ATTACK_TEAM:
				case AICMD_FORCE_ATTACK_OBJECT:
				case AICMD_GUARD_AREA:
				case AICMD_GUARD_OBJECT:
				case AICMD_GUARD_POSITION:
				case AICMD_GUARD_RETALIATE:
				case AICMD_HUNT:
					setFlag(HAS_PENDING_COMMAND, true);
					return;
				default:
					break;
			}
		}
#endif
		switch (parms->m_cmd)
		{
			case AICMD_IDLE:
			case AICMD_BUSY:
			case AICMD_FOLLOW_EXITPRODUCTION_PATH:
				// don't need (or want) to take off for these
				break;

#if !RETAIL_COMPATIBLE_CRC
			// TheSuperHackers @tweak Stubbjax 23/01/2026 Parked jets now defer offensive commands when out of ammo.
			case AICMD_ATTACKMOVE_TO_POSITION:
			case AICMD_ATTACK_AREA:
			case AICMD_ATTACK_OBJECT:
			case AICMD_ATTACK_POSITION:
			case AICMD_ATTACK_TEAM:
			case AICMD_FORCE_ATTACK_OBJECT:
			case AICMD_GUARD_AREA:
			case AICMD_GUARD_OBJECT:
			case AICMD_GUARD_POSITION:
			case AICMD_GUARD_RETALIATE:
			case AICMD_HUNT:
				if (isOutOfSpecialReloadAmmo())
				{
					setFlag(HAS_PENDING_COMMAND, true);
					return;
				}

				FALLTHROUGH;
#endif

			case AICMD_ENTER:
			case AICMD_GET_REPAIRED:

				// if we're already parked at the airfield in question, just ignore.
				if (isParkedAt(parms->m_obj))
					return;

				FALLTHROUGH; // else fall thru to the default case!

			default:
			{
				// nuke any existing pending cmd
				m_mostRecentCommand.store(*parms);
				setFlag(HAS_PENDING_COMMAND, true);

				getStateMachine()->clear();
				setLastCommandSource( CMD_FROM_AI );
				getStateMachine()->setState( TAKING_OFF_AWAIT_CLEARANCE );

				return;
			}
		}
	}

	switch (parms->m_cmd)
	{
		case AICMD_GUARD_POSITION:
		case AICMD_GUARD_OBJECT:
		case AICMD_GUARD_AREA:
		case AICMD_HUNT:
		case AICMD_GUARD_RETALIATE:
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, true);
			break;
		default:
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false);
			break;
	}

	setFlag(HAS_PENDING_COMMAND, false);
	RA3AIUpdateInterface::aiDoCommand(parms);
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::friend_setAllowAirLoco(Bool allowAirLoco)
{
	setFlag(ALLOW_AIR_LOCO, allowAirLoco);
	// (OpenCNC: flying again, from wherever it landed)
	if (allowAirLoco)
		m_ra3LandedHere = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.6): a transport helicopter down where it was (RA3LandHereState): on its ground locomotor */
void RA3JetAIUpdate::friend_ra3SetLandedHere()
{
	setFlag(ALLOW_AIR_LOCO, false);
	if (!chooseLocomotorSet(LOCOMOTORSET_TAXIING))
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	m_ra3LandedHere = TRUE;
	const Bool heliBoardOld = (GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_TRANSPORT_OLD") && GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_TRANSPORT_OLD")[0] == '1') ||
		(GGC_LOGIC_ENV("GGC_RA3_HELI_TRANSPORT_BOARD_OLD") && GGC_LOGIC_ENV("GGC_RA3_HELI_TRANSPORT_BOARD_OLD")[0] == '1');
	if (!heliBoardOld && RA3Pathfinder::ra3Rules4Game())
	{
		ra3SetFlying(FALSE);
		Object *obj = getObject();
		obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
		RA3WeaponStatuses::setByEngine(obj, "AIRBORNE_TARGET", FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.6): a transport helicopter's passengers get out only once it is down */
AIFreeToExitType RA3JetAIUpdate::getAiFreeToExit(const Object* exiter) const
{
	if (getRA3JetAIUpdateModuleData()->m_ra3TransportHelicopter && getFlag(ALLOW_AIR_LOCO) &&
	    !(SageFsm::nativeRow(getObject(), 54) && ra3Landing112(GGC_LOGIC_ENV("GGC_RA3_EXIT_BELOW_OLD"))))
		return WAIT_TO_EXIT;
	return RA3AIUpdateInterface::getAiFreeToExit(exiter);
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::friend_enableAfterburners(Bool v)
{
	Object* jet = getObject();
	if (v)
	{
		jet->setModelConditionState(MODELCONDITION_JETAFTERBURNER);
		if (!m_afterburnerSound.isCurrentlyPlaying())
		{
			m_afterburnerSound.setObjectID(jet->getID());
			m_afterburnerSound.setPlayingHandle(TheAudio->addAudioEvent(&m_afterburnerSound));
		}
	}
	else
	{
		jet->clearModelConditionState(MODELCONDITION_JETAFTERBURNER);
		if (m_afterburnerSound.isCurrentlyPlaying())
		{
			TheAudio->removeAudioEvent(m_afterburnerSound.getPlayingHandle());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::friend_addWaypointToGoalPath( const Coord3D &bestPos )
{
	privateFollowPathAppend( &bestPos, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
AICommandType RA3JetAIUpdate::friend_getPendingCommandType() const
{
	if( getFlag( HAS_PENDING_COMMAND ) )
	{
		return m_mostRecentCommand.getCommandType();
	}
	return AICMD_NO_COMMAND;
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::friend_purgePendingCommand()
{
	setFlag(HAS_PENDING_COMMAND, false);
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::crc( Xfer *xfer )
{
	// extend base class
	RA3AIUpdateInterface::crc(xfer);
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: Save engine on/off state.
	* 3: TheSuperHackers @bugfix Save landing position.
	* 4: OpenCNC (Red Alert 3, R6.6): the source it comes back to (Red Alert 3's games only).
	* 5: OpenCNC (Red Alert 3, R6.6): a transport helicopter landed where it was (Red Alert 3's games only).
	* 6: OpenCNC (rules 4, F10; round 24 B A1): Red Alert 3's FLYING (Red Alert 3's games only).
	*/
// ------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::xfer( Xfer *xfer )
{

  // version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 2;
#else
	XferVersion currentVersion = 3;
#endif
	// OpenCNC (Red Alert 3, R6.6): version 4, the source it comes back to; 5, landed where it was (Zero Hour's saves stay
	// as they were)
	if (TheGlobalData->m_ra3Only)
		currentVersion = 6;
	// (rules 4, S-E2b W-3d) 7 = 6 and the hover after the take-off (on, the point), the birth rise; not in the CRC (RA3JetAIUpdate::crc is the
	// AI's)
	if (TheGlobalData->m_ra3Only)
		currentVersion = 7;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
	RA3AIUpdateInterface::xfer(xfer);


	xfer->xferCoord3D(&m_producerLocation);
	m_mostRecentCommand.doXfer(xfer);
	xfer->xferUnsignedInt(&m_attackLocoExpireFrame);
	xfer->xferUnsignedInt(&m_attackersMissExpireFrame);
	xfer->xferUnsignedInt(&m_returnToBaseFrame);
	std::list<ObjectID> emptyTargetedBy;
	xfer->xferSTLObjectIDList(&emptyTargetedBy);
	UnsignedInt zeroUntargetableExpire = 0;
	xfer->xferUnsignedInt(&zeroUntargetableExpire);
	AsciiString emptyDrawName;
	xfer->xferAsciiString(&emptyDrawName);
	xfer->xferInt(&m_flags);

	if( version >= 2 )
	{
		xfer->xferBool( &m_enginesOn );
	}
	else
	{
		//We don't have to be accurate -- this is a patch.
		if( getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS) || getObject()->isSignificantlyAboveTerrain() || getObject()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		{
			m_enginesOn = TRUE;
		}
		else
		{
			m_enginesOn = FALSE;
		}
	}

	if (version >= 3)
	{
		xfer->xferCoord3D(&m_landingPosForHelipadStuff);
	}

	if (version >= 4)
	{
		xfer->xferObjectID(&m_ra3ReturnTo);
		xfer->xferBool(&m_ra3Returning);
		xfer->xferBool(&m_ra3AttackPending);
		xfer->xferObjectID(&m_ra3AttackVictim);
		xfer->xferCoord3D(&m_ra3AttackPos);
		Int source = (Int)m_ra3AttackSource;
		xfer->xferInt(&source);
		m_ra3AttackSource = (CommandSourceType)source;
	}

	if (version >= 5)
	{
		xfer->xferBool(&m_ra3LandedHere);
	}

	if (version >= 6)
	{
		xfer->xferBool(&m_ra3Flying);
	}
	if (version >= 7)
	{
		xfer->xferBool(&m_ra3Hover);
		xfer->xferCoord3D(&m_ra3HoverPos);
		xfer->xferBool(&m_ra3BornRise);
		xfer->xferCoord3D(&m_ra3BornRisePos);
		xfer->xferReal(&m_ra3BornRiseTop);
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::loadPostProcess()
{
	//When drawables are created, so are their ambient sounds. After loading, only turn off the
	//ambient sound if the engine is off.
	if( !m_enginesOn )
	{
		Drawable *draw = getObject()->getDrawable();
		if( draw )
		{
			draw->stopAmbientSound();
		}
	}

	// extend base class
	RA3AIUpdateInterface::loadPostProcess();
}
