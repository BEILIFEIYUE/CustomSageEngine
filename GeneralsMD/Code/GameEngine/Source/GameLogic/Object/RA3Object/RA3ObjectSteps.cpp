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

// FILE: RA3ObjectSteps.cpp ////////////////////////////////////////////////////////////////////////
// Desc:   more steps a SAGE 2 object takes itself: another team, disabled and enabled, its look around, a level more
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/Radar.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3ObjectDefectionHelper.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3ObjectSMCHelper.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"

//-------------------------------------------------------------------------------------------------
/// (78DBB0) out of its team's list and off its player's books; FALSE: it was not in the list
Bool RA3ObjectExtension::leaveTeam()
{
	Team *team = m_object->m_team;
	if (team == nullptr || !team->isInList_TeamMemberList( m_object ))
		return FALSE;
	team->removeFrom_TeamMemberList( m_object );
	team->getControllingPlayer()->becomingTeamMember( m_object, false );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (78DBB0, 7AE280, E1) out of the old team and off its player's books, into the new and onto that one's, drawn as his, its upgrades
	* asked again; its modules are told when another player has it now, before the upgrades. No order: that is the defection's (7AEDB0).
	* CSE_RA3_TEAM_NOTICE_OLD=1: they are told at each change of the team, after the upgrades, and it counts as a capture
	* CustomSageEngine: the team's mood and list of targets, the radar, the interface */
Bool RA3ObjectExtension::changeTeam(Team *team, Bool restoring)
{
	Object *obj = m_object;
	Team *before = m_inNoTeam ? nullptr : obj->m_team;
	RA3ParkingPlaceBehavior::changesHands( obj, before ? before->getControllingPlayer() : nullptr, team ? team->getControllingPlayer() : nullptr );
	leaveTeam();
	m_inNoTeam = FALSE;

	obj->m_team = team;
	if (team)
	{
		if (!team->isInList_TeamMemberList(obj))
		{
			team->prependTo_TeamMemberList(obj);
			team->getControllingPlayer()->becomingTeamMember(obj, true);
		}
		moodOfTeam( team );
		if (Drawable *draw = obj->getDrawable())
			draw->changedTeam();
	}

	teamSet(before);
	const Bool eachTime = !isNew( CSE_LOGIC_ENV("CSE_RA3_TEAM_NOTICE_OLD") );
	if (eachTime)
		askUpgradesAgain( before );
	if (before && team && !restoring)
	{
		if (eachTime || before->getControllingPlayer() != team->getControllingPlayer())
			obj->onCapture( before->getControllingPlayer(), team->getControllingPlayer() );
		else
			obj->handlePartitionCellMaintenance();		// (7AE280: +156 looks again)
	}
	if (!eachTime)
		askUpgradesAgain( before );
	if (before && team)
		teamChanged( team );

	if (obj->m_radarData)
	{
		TheRadar->removeObject( obj );
		TheRadar->addObject( obj );
	}
	const Int was = before ? before->getControllingPlayer()->getPlayerIndex() : -1;
	const Int is = obj->m_team ? obj->m_team->getControllingPlayer()->getPlayerIndex() : -1;
	if (was != is)
		TheInGameUI->objectChangedTeam(obj, was, is);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7C1C90, E1: the constructor makes the data's modules only) BaseObject.xml gives every object an ObjectSMCHelper and an
	* ObjectDefectionHelper; the other helpers of the engine (status damage, subdual damage, a weapon bonus for a time, the repulsor) have no
	* user in the data. The weapon status helper and the firing tracker stay: our weapons need them. CSE_RA3_HELPERS_OLD=1: all are made */
Bool RA3ObjectExtension::hasOwnHelpers() const
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_HELPERS_OLD") ))
		return FALSE;
	const ModuleInfo &modules = m_object->getTemplate()->getBehaviorModuleInfo();
	Bool condition = FALSE, defection = FALSE;
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		condition = condition || modules.getNthName(i).compare("RA3ObjectSMCHelper") == 0;
		defection = defection || modules.getNthName(i).compare("RA3ObjectDefectionHelper") == 0;
	}
	return condition && defection;
}

//-------------------------------------------------------------------------------------------------
/** (7C1C90, 7AD200, E1) in the original each weapon has a machine of its own, which sets its model conditions; neither helper exists. The
	* states are read from our weapons once a frame (lookAtWeapons); of the firing tracker only the shots in a row are left (a PreFire once an
	* attack): the data has no continuous fire, no reload when idle, no loop of a fire sound in it */
Bool RA3ObjectExtension::hasOwnWeaponHelpers() const
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_WEAPON_HELPERS_OLD") );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::shotFired(const Weapon *weapon, ObjectID victim)
{
	m_shotsInRow = victim == m_shotVictim ? m_shotsInRow + 1 : 1;
	m_shotVictim = victim;
	AudioEventRTS sound = weapon->getFireSound();
	sound.setObjectID( m_object->getID() );
	TheAudio->addAudioEvent( &sound );
	GameLogicExtension::current().onShotFired( m_object, weapon );
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::seesWhileBuilt(Real &range) const
{
	// (6FCB50, E1) as far as when it is done; a superweapon not at all. CSE_RA3_SIGHT_BUILD_OLD=1: its own ground
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_SIGHT_BUILD_OLD") ))
		return FALSE;
	static const Int s_superweapon = RA3GameObjectTemplate::kindOfBit("SUPER_WEAPON");
	if (RA3GameObjectTemplate::of(m_object->getTemplate()).hasKindOfBit(s_superweapon))
		range = 0.0f;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::lookAtWeapons(Object *first)
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_WEAPON_HELPERS_OLD") ))
		return;
	for (Object *obj = first; obj; obj = obj->getNextObject())
		if (!obj->isDestroyed() && !obj->isDisabled() && get(obj) && !get(obj)->m_weaponsClaimed && obj->getTemplate()->canPossiblyHaveAnyWeapon())
			obj->adjustModelConditionForWeaponStatus();
}

/// (6F7B30, 7AD200, E1) of a HELD object too, as its weapon set runs; one disabled by anything else does not get here (7114B0, E1).
/// CSE_RA3_HELD_WEAPON_LOOK_OLD=1: not of a HELD one
/*static*/ void RA3ObjectExtension::lookAtWeaponsOf(Object *obj)
{
	if (obj->isDisabled() && !isNew( CSE_LOGIC_ENV("CSE_RA3_HELD_WEAPON_LOOK_OLD") ))
		return;
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_WEAPON_HELPERS_OLD") ) && obj->getTemplate()->canPossiblyHaveAnyWeapon())
		obj->adjustModelConditionForWeaponStatus();
}

/*static*/ Bool RA3ObjectExtension::claimWeapons(Object *obj)
{
	RA3ObjectExtension *of = get(obj);
	if (of == nullptr || of->m_weaponsClaimed)
		return FALSE;
	of->m_weaponsClaimed = TRUE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::followTeam(Object *attached, Team *team)
{
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_ATTACH_DEFECT_OLD") ))
		defectWith( attached, team, 0, FALSE, FALSE );
	else
		attached->setTeam( team );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::endSpecialConditionAt(UnsignedInt frame)
{
	static const NameKeyType key = NAMEKEY("RA3ObjectSMCHelper");
	if (UpdateModule *helper = m_object->findUpdateModule(key))
		static_cast<RA3ObjectSMCHelper *>(helper)->sleepUntil( frame );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::startDefection(UnsignedInt frames, Bool show)
{
	static const NameKeyType key = NAMEKEY("RA3ObjectDefectionHelper");
	if (UpdateModule *helper = m_object->findUpdateModule(key))
		static_cast<RA3ObjectDefectionHelper *>(helper)->start( frames, show );
}

//-------------------------------------------------------------------------------------------------
/// (7AE860, 745A50, E1) not of one that is dead, destroyed or has no drawable. (soundDisabled and soundReenabled of its own would come first:
/// nothing in the data has them.) CSE_RA3_DISABLE_SOUND_OLD=1: of those too
void RA3ObjectExtension::soundOfPower(DisabledType type, Bool on) const
{
	if ((m_object->isEffectivelyDead() || m_object->isDestroyed() || m_object->getDrawable() == nullptr) &&
			isNew( CSE_LOGIC_ENV("CSE_RA3_DISABLE_SOUND_OLD") ))
		return;
	const Bool freeze = subduedIsFreeze();
	static const DisabledType DEAD[] = { DISABLED_UNDERPOWERED, DISABLED_EMP, DISABLED_SUBDUED, DISABLED_HACKED };
	// (7AE860, 745A50, E1) UNDERPOWERED (6) and EMP (2) alone: a building a spy has stopped (INFILTRATED, 11: our HACKED) goes off without a sound.
	// CSE_RA3_SPIED_SOUND_OLD=1: with it
	const Bool spiedIsSilent = isNew( CSE_LOGIC_ENV("CSE_RA3_SPIED_SOUND_OLD") );
	Bool one = FALSE;
	for (DisabledType t : DEAD)
	{
		if ((t == DISABLED_SUBDUED && freeze) || (t == DISABLED_HACKED && spiedIsSilent))
			continue;
		if (t == type)
			one = TRUE;
		// (coming back: still held by another)
		if (m_object->isDisabledByType( t ) && !(on && t == type))
			return;
	}
	const Bool building = m_object->isKindOf( KINDOF_STRUCTURE );
	if (!one || (!building && !m_object->isKindOf( KINDOF_VEHICLE )))
		return;
	const MiscAudio *misc = TheAudio->getMiscAudio();
	AudioEventRTS sound = building ? (on ? misc->m_buildingReenabled : misc->m_buildingDisabled)
		: (on ? misc->m_vehicleReenabled : misc->m_vehicleDisabled);
	sound.setPosition( m_object->getPosition() );
	TheAudio->addAudioEvent( &sound );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::tellSlaves(DisabledType type, UnsignedInt frame, Bool on)
{
	Object *obj = m_object;
	const ContainModuleInterface *chief = isNew( CSE_LOGIC_ENV("CSE_RA3_RIDERS_CHIEF_OLD") ) ? obj->getContain() : nullptr;
	for (ContainModuleInterface *contain : obj->m_contains)
	{
		if (chief != nullptr && contain != chief)		// (7AE860, 745A50: +808, else the first at +812)
			continue;
		if (contain == nullptr || passDisabled( contain, type, frame, on ))
			continue;
		Object *rider = const_cast<Object *>(contain->friend_getRider());
		if (rider && on)
			rider->setDisabledUntil( type, frame );
		else if (rider && obj->m_disabledTillFrame[type] == FOREVER)
			rider->clearDisabled( type );
	}
	if (!obj->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ))
		return;
	if (SpawnBehaviorInterface *spawns = obj->getSpawnBehaviorInterface())
	{
		if (on)
			spawns->orderSlavesDisabledUntil( type, frame );
		else
			spawns->orderSlavesToClearDisabled( type );
	}
}

//-------------------------------------------------------------------------------------------------
/** (7AE860, E1) its place claimed, a sound, the type's frame and bit, its look, those it carries, its powers.
	* A type new on it counts for its power and its powers; CustomSageEngine: the modules are told when the first comes */
void RA3ObjectExtension::disable(DisabledType type, UnsignedInt frame)
{
	if (ignoresDisable( frame ))
		return;
	Object *obj = m_object;
	const Bool first = !obj->isDisabled();
	disabling( type, frame );
	if (type == DISABLED_UNMANNED && !obj->isKindOf( KINDOF_DRONE ))
	{
		AudioEventRTS sound = TheAudio->getMiscAudio()->m_splatterVehiclePilotsBrain;
		sound.setPosition( obj->getPosition() );
		TheAudio->addAudioEvent( &sound );
	}
	else
		soundOfPower( type, FALSE );

	const Bool late = pausesPowersLate();
	Bool pause = FALSE;
	if (obj->m_disabledTillFrame[type] != frame)
	{
		const Bool was = obj->isDisabledByType( type );
		const Bool ahead = frame > TheGameLogic->getFrame();
		if (!late && type != DISABLED_HELD && !was)
			obj->pauseAllSpecialPowers( TRUE );
		pause = late && !was && ahead;
		obj->m_disabledTillFrame[type] = frame;
		obj->m_disabledMask.set( type, ahead );
		disabledSet( type, was );

		if (obj->m_drawable && obj->isDisabled())
		{
			DisabledMaskType untinted;
			getUntinted( untinted );
			if (type != DISABLED_HELD && type != DISABLED_SCRIPT_DISABLED && type != DISABLED_UNMANNED && !untinted.test( type ))
				obj->m_drawable->setTintStatus( TINT_STATUS_DISABLED );
			else
				tintDisabled( type, TRUE );
		}
		tellSlaves( type, frame, TRUE );
	}
	if (pause)
		pausePowers();
	if (type == DISABLED_UNMANNED && !obj->isKindOf( KINDOF_DRONE ) && !lostPilot())
	{
		if (!resetExperience() && obj->m_experienceTracker)
			obj->m_experienceTracker->setExperienceAndLevel( 0, FALSE );
		undoAutoHeal();
	}
	if (first)
		obj->onDisabledEdge( TRUE );
	disabledDone( type );
}

//-------------------------------------------------------------------------------------------------
/** (745A50, E1) a sound, those it carries, the type's frame and bit, its powers, its look */
void RA3ObjectExtension::enable(DisabledType type)
{
	Object *obj = m_object;
	enabling( type );
	soundOfPower( type, TRUE );
	tellSlaves( type, 0, FALSE );

	obj->m_disabledTillFrame[type] = NEVER;
	obj->m_disabledMask.set( type, 0 );
	enabled( type );
	if (type != DISABLED_HELD || pausesPowersLate())
		obj->pauseAllSpecialPowers( FALSE );		// (6DD730)

	DisabledMaskType plain;		// those that do not darken it
	plain.set( DISABLED_HELD );
	plain.set( DISABLED_SCRIPT_DISABLED );
	plain.set( DISABLED_UNMANNED );
	getUntinted( plain );
	tintDisabled( type, FALSE );
	DisabledMaskType dark = obj->getDisabledFlags();
	dark.clearAndSet( plain, DISABLEDMASK_NONE );
	// (745A50, 6FEFC0, E1) what is counted is which of HELD and SCRIPT_DISABLED it has not: light again without any type left, or with both.
	// CSE_RA3_TINT_LAST_OLD=1: as soon as only those that do not darken are left
	const Bool light = isNew(CSE_LOGIC_ENV("CSE_RA3_TINT_LAST_OLD")) ?
		!obj->isDisabled() || (obj->isDisabledByType( DISABLED_HELD ) && obj->isDisabledByType( DISABLED_SCRIPT_DISABLED )) : dark.count() == 0;
	if (light && obj->m_drawable)
		obj->m_drawable->clearTintStatus( TINT_STATUS_DISABLED );

	obj->checkDisabledStatus();
	if (!obj->isDisabled())
		obj->onDisabledEdge( FALSE );
}

//-------------------------------------------------------------------------------------------------
/** (727530, 727370, E1) the bits; when they changed: being built counts for its sight and its power. CustomSageEngine: its show to the others looked
	* at again as it hides or is found, the weapons chosen again. No repulsor: no object of these games has CAN_BE_REPULSED */
void RA3ObjectExtension::changeStatus(const ObjectStatusMaskType &which, Bool on)
{
	Object *obj = m_object;
	const ObjectStatusMaskType before = obj->m_status;
	if (on)
		obj->m_status.set( which );
	else
		obj->m_status.clear( which );
	if (obj->m_status == before)
		return;

	if ((which.test( OBJECT_STATUS_STEALTHED ) || which.test( OBJECT_STATUS_DETECTED ) || which.test( OBJECT_STATUS_DISGUISED )) &&
			obj->getTemplate()->getShroudRevealToAllRange() > 0.0f)
		obj->handlePartitionCellMaintenance();
	if (obj->m_status.test( OBJECT_STATUS_UNDER_CONSTRUCTION ) != before.test( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !constructionChanged())
	{
		// (Command & Conquer 3 has mines) one an enemy laid under it goes off, a friend's is taken away
		ObjectIterator *found = ThePartitionManager->iteratePotentialCollisions( obj->getPosition(), obj->getGeometryInfo(), obj->getOrientation() );
		MemoryPoolObjectHolder hold( found );
		for (Object *other = found->first(); other; other = found->next())
		{
			if (!other->isKindOf( KINDOF_MINE ))
				continue;
			if (obj->getRelationship( other ) == ENEMIES)
				other->kill();
			else
				TheGameLogic->destroyObject( other );
		}
		if (obj->m_partitionData)
			obj->m_partitionData->makeDirty( true );
	}
	statusChanged();
}

//-------------------------------------------------------------------------------------------------
/** (79E800, E1) its drawable; moved or turned by more than 0.01, its place is looked at again and its containers are told; moved, the areas
	* it is in and whether it is on the map */
void RA3ObjectExtension::moved(const Coord3D &from, Real fromAngle)
{
	Object *obj = m_object;
	if (obj->m_drawable)
		obj->m_drawable->setTransformMatrix( obj->getTransformMatrix() );

	const Real least = 0.01f;
	const Coord3D &at = *obj->getPosition();
	const Bool went = fabs(from.x - at.x) > least || fabs(from.y - at.y) > least || fabs(from.z - at.z) > least;
	if (went || fabs(fromAngle - obj->getOrientation()) > least)
	{
		if (obj->m_partitionData)
			obj->m_partitionData->makeDirty( true );
		for (ContainModuleInterface *contain : obj->m_contains)
			if (contain)
				contain->containReactToTransformChange();
	}
	if (went)
	{
		obj->setTriggerAreaFlagsForChangeInPosition();
		obj->friend_noteMapArea();
		m_lookLate = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/// the statuses the container's data gives those in it (nullptr: it says nothing)
static const std::vector<AsciiString> *statusesInside(const ContainModuleInterface *holder)
{
	const RA3OpenContain *own = dynamic_cast<const RA3OpenContain *>( holder );
	return own ? own->getStatusOfContained() : nullptr;
}

static Bool ridersByData() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_RIDER_STATUS_OLD") ); }

//-------------------------------------------------------------------------------------------------
/** (745030, E1) the statuses of the container's ObjectStatusOfContained, as long as it is in there: UNSELECTABLE, ENCLOSED, CAN_ATTACK,
	* NO_ATTACK, IMMOBILE; a MINE none of them, and never UNSELECTABLE. CustomSageEngine: MASKED, our ENCLOSED for what cannot be aimed at. A
	* container without the data: as before */
Bool RA3ObjectExtension::entered(Object *container)
{
	const std::vector<AsciiString> *statuses = ridersByData() && container ? statusesInside( container->findContainingModule( m_object ) ) : nullptr;
	if (statuses == nullptr)
		return FALSE;
	Bool enclosed = FALSE, unselectable = FALSE;
	for (const AsciiString &status : *statuses)
	{
		if (m_object->isKindOf( KINDOF_MINE ))
			break;
		RA3WeaponStatuses::set( m_object, status.str(), TRUE );
		enclosed = enclosed || status.compare( "ENCLOSED" ) == 0;
		unselectable = unselectable || status.compare( "UNSELECTABLE" ) == 0;
	}
	m_object->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNSELECTABLE ), unselectable );
	m_object->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ), enclosed );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (745160, E1) all of them off again, whoever else set one. (It is out of the list already: which of the container's modules held it is
	* not known any more, so each one's) */
Bool RA3ObjectExtension::left(Object *container)
{
	if (container == nullptr || !ridersByData())
		return FALSE;
	for (const ContainModuleInterface *holder : container->getContains())
		if (const std::vector<AsciiString> *statuses = statusesInside( holder ))
			for (const AsciiString &status : *statuses)
				RA3WeaponStatuses::set( m_object, status.str(), FALSE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (75CD30, 75CE20, E1) an enemy, or a vehicle nobody drives, below its crusher level, not one inside something; one in a rush attack
	* any that is frozen. Not here: that there is a quick way to it (6AF940; RA3Push::crushes asks): the pathfinder asks this for each cell.
	* CSE_RA3_CAN_CRUSH_OLD=1: a neutral one too, and nothing while nobody drives it */
Bool RA3ObjectExtension::canCrush(const Object *other, Bool &can) const
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_CAN_CRUSH_OLD") ))
		return FALSE;
	can = FALSE;
	if (!RA3WeaponStatuses::isOn( m_object, "UNDER_RUSH_ATTACK" ) || !RA3WeaponStatuses::isOn( other, "UNDER_FROZEN" ))
	{
		if (other->isContained() || RA3WeaponStatuses::isOn( other, "ENCLOSED" ) || RA3WeaponStatuses::isOn( other, "INSIDE_GARRISON" ))
			return TRUE;
		if (other->getCrushableLevel() >= m_object->getCrusherLevelAgainst( other ))
			return TRUE;
	}
	can = (other->isDisabledByType( DISABLED_UNMANNED ) && other->isKindOf( KINDOF_VEHICLE )) || m_object->getRelationship( other ) == ENEMIES;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (8EF5B0, 8E9980, E2: the draw module's +508: -1 never told, else what setSelectable said.) Ours has no "never told": m_isSelectable starts as the kind is;
	* the other two kinds are asked of one that is not SELECTABLE (no data has them) */
Bool RA3ObjectExtension::canBeClicked( const Object *obj )
{
	static const Int s_targetable = RA3GameObjectTemplate::kindOfBit("TARGETABLE"), s_onWall = RA3GameObjectTemplate::kindOfBit("WALK_ON_TOP_OF_WALL");
	const RA3GameObjectTemplate &of = RA3GameObjectTemplate::of( obj->getTemplate() );
	return obj->m_isSelectable || (!obj->isKindOf( KINDOF_SELECTABLE ) &&
		((s_targetable >= 0 && of.hasKindOfBit( s_targetable )) || (s_onWall >= 0 && of.hasKindOfBit( s_onWall ))));
}

//-------------------------------------------------------------------------------------------------
/** (6FC4C0, E1) always with ALWAYS_SELECTABLE; else not while UNSELECTABLE or dead, and never a DRONE. (KeepSelectableWhenDead: no data
	* has it) CSE_RA3_DRONE_SELECT_OLD=1: a drone as any other */
Bool RA3ObjectExtension::canBeSelected(Bool &can) const
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_DRONE_SELECT_OLD") ))
		return FALSE;
	const Object *obj = m_object;
	can = obj->isKindOf( KINDOF_ALWAYS_SELECTABLE ) ||
		(obj->m_isSelectable && !obj->testStatus( OBJECT_STATUS_UNSELECTABLE ) && !obj->isEffectivelyDead() && !obj->isKindOf( KINDOF_DRONE ));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7462C0, E1) one of many only if it can be selected and is no STRUCTURE. (Not here: one whose HORDE is UNSELECTABLE: Red Alert 3 has none) */
Bool RA3ObjectExtension::canBeSelectedWithOthers(Bool &can) const
{
	if (!ownRules() || !Sage::isRedAlert3Family())
		return FALSE;
	can = !m_object->isKindOf( KINDOF_STRUCTURE ) && m_object->isSelectable();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3ObjectExtension::isAirborne(const Object *obj)
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_STATUS_OLD") ))
		return obj->isSignificantlyAboveTerrain();
	static const Int s_airborne = RA3WeaponStatuses::statusIndex("AIRBORNE_TARGET");
	return obj->isAirborneTarget() || RA3WeaponStatuses::isOn( obj, s_airborne );
}

//-------------------------------------------------------------------------------------------------
/** (745450, 741840, E1) CSE_RA3_LARGEST_RANGE_OLD=1: the longest attack range, what lengthens it once */
/*static*/ Real RA3ObjectExtension::longestReach(const Object *obj)
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_LARGEST_RANGE_OLD") ))
		return obj->getLargestWeaponRange();
	Real longest = -1.0f;
	for (Int slot = 0; slot < obj->getWeaponSlotCount(); ++slot)
		if (const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)slot ))
			longest = std::max( longest, RA3Weapon::orNone( weapon ).getReachOfOwner( obj ) );
	return longest;
}

//-------------------------------------------------------------------------------------------------
/** (80DE60, 7F2670, E1) a turret that turns keeps its angle and shows TURRET_ROTATE; no container hears of it.
	* CSE_RA3_TURRET_RIDERS_OLD=1: its containers seat their riders again */
Bool RA3ObjectExtension::turretMovesNobody() const
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_TURRET_RIDERS_OLD") );
}

//-------------------------------------------------------------------------------------------------
static Bool looksLate() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_LOOK_HEIGHT_OLD") ); }

/** (7508C0, E1) another range: it looks again at the frame's end, from where it is then */
Bool RA3ObjectExtension::setSight(Real range)
{
	if (!looksLate())
		return FALSE;
	if (range != m_object->m_shroudClearingRange)
	{
		m_object->m_shroudClearingRange = range;
		m_lookLate = TRUE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (79E800 -> 990F10, 993420, E1) in 1.12 whatever moved looks again once a frame. Here a new cell does it at once (onPartitionCellChange); what
	* is left is one that rose or sank in its cell, and one with another range: it sees over more, or over less. CSE_RA3_LOOK_HEIGHT_OLD=1: only
	* with its next cell */
/*static*/ void RA3ObjectExtension::lookFromNewHeights(Object *first)
{
	if (!looksLate())
		return;
	for (Object *obj = first; obj; obj = obj->getNextObject())
	{
		RA3ObjectExtension *x = get( obj );
		if (x == nullptr || !x->m_lookLate)
			continue;
		x->m_lookLate = FALSE;
		const SightingInfo &seen = *obj->m_partitionLastLook;
		const Real range = x->isLooking() ? x->howFar() : 0.0f;
		if (range <= 0.0f ? !seen.isInvalid() : (seen.m_howFar != range || seen.m_eyeHeight != ThePartitionManager->getEyeHeight( obj )))
			obj->handlePartitionCellMaintenance();
	}
}

//-------------------------------------------------------------------------------------------------
Int RA3ObjectExtension::getMostTriggerAreas() const
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_AREAS7_OLD") ) ? (Int)Object::MAX_TRIGGER_AREA_INFOS : (Int)Object::MOST_TRIGGER_AREAS;	// (78E670, E1)
}

//-------------------------------------------------------------------------------------------------
/// (6FC830, E1) whether the shroud has a place for it (+156): an INERT one has only as an INERT_SHROUD_REVEALER, a PROJECTILE has none
Bool RA3ObjectExtension::takesShroud() const
{
	static const Int s_reveals = RA3GameObjectTemplate::kindOfBit("INERT_SHROUD_REVEALER");
	return m_object->isKindOf( KINDOF_INERT ) ? RA3GameObjectTemplate::of(m_object->getTemplate()).hasKindOfBit( s_reveals ) : !m_object->isKindOf( KINDOF_PROJECTILE );
}

//-------------------------------------------------------------------------------------------------
/** (6FC830, 750E80, 717F70, E1) whether it has eyes. Not one taken out of the world: a container with ENCLOSED in its
	* ObjectStatusOfContained takes its riders out (a garrison's too: the building looks, not those in it); an open one does not. Not an INERT
	* one but an INERT_SHROUD_REVEALER, not a PROJECTILE: the wreck of an aircraft falls blind.
	* CSE_RA3_LOOK_WORLD_OLD=1: those in a garrison look, those in anything else do not. CSE_RA3_LOOK_KINDS_OLD=1: every kind looks */
Bool RA3ObjectExtension::isLooking() const
{
	const Object *obj = m_object;
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_LOOK_KINDS_OLD") ) && !takesShroud())
		return FALSE;
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_LOOK_WORLD_OLD") ))
		return obj->m_partitionData != nullptr;
	const Object *in = obj->getContainedBy();
	const ContainModuleInterface *holder = in ? in->findContainingModule( obj ) : nullptr;
	return holder == nullptr || holder->isGarrisonable();
}

//-------------------------------------------------------------------------------------------------
/** (717F70, E1) a dead one sees no further than the cell it lies in. (Its front, side and back are one circle: no data has a VisionSide or a
	* VisionRear.) CSE_RA3_LOOK_DEAD_OLD=1: nothing */
Real RA3ObjectExtension::howFar() const
{
	const Real range = m_object->getShroudClearingRange();
	if (range <= 0.0f || !m_object->isEffectivelyDead())
		return range;
	return isNew( CSE_LOGIC_ENV("CSE_RA3_LOOK_DEAD_OLD") ) ? 0.1f : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** (717F70, 838EF0, 838F10, 4D4590, E1) in a game between players all share the sight of one whose player is in his red alert, where the red
	* alert's data shows all he has. CSE_RA3_REDALERT_SIGHT_OLD=1: only a circle of its own size shows, in any game */
Bool RA3ObjectExtension::redAlertShares() const
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_REDALERT_SIGHT_OLD") ) || TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isInShellGame())
		return FALSE;
	const RA3RedAlertManager *alert = RA3Player::of( m_object->getControllingPlayer() )->getRA3RedAlertManager();
	return alert != nullptr && alert->isShowAllActive();
}

//-------------------------------------------------------------------------------------------------
/** (717F70, 839170, E1) everyone with REVEAL_TO_ALL, the KindOf or the status, or by a red alert; else its player, his allies, and who spies on
	* it. Not here: a commentator's players (4DBFE0) and a player's own list of others (838E40) */
PlayerMaskType RA3ObjectExtension::whoSees() const
{
	if (m_object->isKindOf( KINDOF_REVEAL_TO_ALL ) || revealsToAll() || redAlertShares())
		return PLAYERMASK_ALL;
	const Player *owner = m_object->getControllingPlayer();
	PlayerMaskType who = m_object->m_visionSpiedMask;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *other = ThePlayerList->getNthPlayer( i );
		if (owner->getRelationship( other->getDefaultTeam() ) == ALLIES)
			who |= other->getPlayerMask();
	}
	return who;
}

//-------------------------------------------------------------------------------------------------
/// (993010, E1) a circle round where it is, from the height of its eyes; what it saw is kept to be taken back as it was
void RA3ObjectExtension::look()
{
	const Real range = howFar();
	if (range <= 0.0f)
		return;
	SightingInfo &seen = *m_object->m_partitionLastLook;
	seen.m_where = *m_object->getPosition();
	seen.m_howFar = range;
	seen.m_forWhom = whoSees();
	seen.m_eyeHeight = ThePartitionManager->getEyeHeight( m_object );
	ThePartitionManager->doShroudReveal( seen.m_where.x, seen.m_where.y, seen.m_howFar, seen.m_forWhom, seen.m_eyeHeight );
}

//-------------------------------------------------------------------------------------------------
/// (CustomSageEngine) what shows itself to the others: a template's range, everything of a player in his red alert
void RA3ObjectExtension::showToOthers()
{
	const Object *obj = m_object;
	const Real range = getRevealToAllRange( obj->getTemplate()->getShroudRevealToAllRange() );
	const Bool hidden = obj->testStatus( OBJECT_STATUS_STEALTHED ) && !obj->testStatus( OBJECT_STATUS_DETECTED ) && !obj->testStatus( OBJECT_STATUS_DISGUISED );
	if (range <= 0.0f || hidden || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		return;
	SightingInfo &shown = *obj->m_partitionRevealAllLastLook;
	shown.m_where = *obj->getPosition();
	shown.m_howFar = range;
	shown.m_forWhom = ThePlayerList->getPlayersWithRelationship( obj->getControllingPlayer()->getPlayerIndex(), ALLOW_ENEMIES | ALLOW_NEUTRAL );
	ThePartitionManager->doShroudReveal( shown.m_where.x, shown.m_where.y, shown.m_howFar, shown.m_forWhom );
}

//-------------------------------------------------------------------------------------------------
/** (993420, 993010, E1) what it saw goes on the list of those taken back after a while (UnlookPersistDuration), then it looks again. In 1.12
	* there is nothing that covers what others see, and no map of what is worth or dangerous where: no object has a range for the one, and
	* the one script that asks the other (SKIRMISH_ATTACK_NEAREST_GROUP_WITH_VALUE) is not among its scripts. (Command & Conquer 3: as before) */
void RA3ObjectExtension::lookAgain()
{
	Object *obj = m_object;
	SightingInfo &seen = *obj->m_partitionLastLook;
	SightingInfo &shown = *obj->m_partitionRevealAllLastLook;
	if (!seen.isInvalid())
	{
		ThePartitionManager->queueUndoShroudReveal( seen.m_where.x, seen.m_where.y, seen.m_howFar, seen.m_forWhom, seen.m_eyeHeight );
		seen.reset();
		if (!shown.isInvalid())
		{
			ThePartitionManager->queueUndoShroudReveal( shown.m_where.x, shown.m_where.y, shown.m_howFar, shown.m_forWhom );
			shown.reset();
		}
	}
	const Bool family = Sage::isRedAlert3Family();
	if (!family)
	{
		obj->unshroud();
		obj->shroud();
	}
	if (obj->getControllingPlayer() != nullptr && !obj->isDestroyed() && isLooking())
	{
		look();
		if (!obj->isEffectivelyDead())
			showToOthers();
	}
	if (!family)
	{
		obj->handleValueMap();
		obj->handleThreatMap();
	}
}

//-------------------------------------------------------------------------------------------------
/** (6FC230, E1) its drawable takes the night and the snow; one without power is heard to go off; its modules are told. CSE_RA3_BIND_OLD=1: Zero
	* Hour's, with a model condition for each of its weapon sets and no sound */
Bool RA3ObjectExtension::bound(Drawable *draw)
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_BIND_OLD") ))
		return FALSE;
	Object *obj = m_object;
	obj->m_drawable = draw;
	if (draw != nullptr)
	{
		ModelConditionFlags none, now;
		if (TheGlobalData->m_forceModelsToFollowTimeOfDay && TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			now.set( MODELCONDITION_NIGHT );
		if (TheGlobalData->m_forceModelsToFollowWeather && TheGlobalData->m_weather == WEATHER_SNOWY)
			now.set( MODELCONDITION_SNOW );
		draw->clearAndSetModelConditionFlags( none, now );
		// (6FC230, E1: +332 bit 0) one without power is dark from the start. CSE_RA3_BIND_DARK_OLD=1: not till it goes off anew
		if (obj->isDisabledByType( DISABLED_UNDERPOWERED ) && isNew( CSE_LOGIC_ENV("CSE_RA3_BIND_DARK_OLD") ))
			draw->setTintStatus( TINT_STATUS_DISABLED );

		const Bool off = obj->isDisabledByType( DISABLED_UNDERPOWERED ) || obj->isDisabledByType( DISABLED_EMP );
		const Bool building = obj->isKindOf( KINDOF_STRUCTURE );
		if (off && !obj->isEffectivelyDead() && !obj->isDestroyed() && (building || obj->isKindOf( KINDOF_VEHICLE )))
		{
			// (6FC230 asks the object for a soundDisabledOnCreation, then a soundDisabled of its own first: no object of the data has either)
			const MiscAudio *misc = TheAudio->getMiscAudio();
			AudioEventRTS sound = building ? misc->m_buildingDisabled : misc->m_vehicleDisabled;
			sound.setObjectID( obj->getID() );
			TheAudio->addAudioEvent( &sound );
		}
	}
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		(*m)->onDrawableBoundToObject();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (75C270, 7437E0, E1) the level's own grant: its modifiers, upgrades, model conditions and effects (RA3ExperienceTracker).
	* CSE_RA3_LEVEL_FLAGS_OLD=1: Zero Hour's flags for a weapon set and its bonuses, its animation and its sound too */
Bool RA3ObjectExtension::levelChanged(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback)
{
	if (!ownRules() || !m_experienceTracker)
		return FALSE;
	Object *obj = m_object;
	// (75C270 -> 4E29E0) the grant is all of it: what a level gives of health and armor are the modifiers in the grant.
	// CSE_RA3_LEVEL_BODY_OLD=1: its body and its upgrade modules are asked too, as Zero Hour
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_LEVEL_FLAGS_OLD") ) && isNew( CSE_LOGIC_ENV("CSE_RA3_LEVEL_BODY_OLD") ))
	{
		grantVeterancy( oldLevel, newLevel, provideFeedback );
		return TRUE;
	}
	obj->updateUpgradeModules();
	grantVeterancy( oldLevel, newLevel, provideFeedback );
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->onVeterancyLevelChanged( oldLevel, newLevel, provideFeedback );
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_LEVEL_FLAGS_OLD") ))
		return TRUE;

	static const struct { VeterancyLevel level; WeaponSetType set; WeaponBonusConditionType bonus; } FLAGS[] =
	{
		{ LEVEL_VETERAN, WEAPONSET_VETERAN, WEAPONBONUSCONDITION_VETERAN },
		{ LEVEL_ELITE, WEAPONSET_ELITE, WEAPONBONUSCONDITION_ELITE },
		{ LEVEL_HEROIC, WEAPONSET_HERO, WEAPONBONUSCONDITION_HERO },
	};
	for (const auto &f : FLAGS)
	{
		if (f.level == newLevel)
			obj->setWeaponSetFlag( f.set );
		else
			obj->clearWeaponSetFlag( f.set );
	}
	for (const auto &f : FLAGS)
	{
		if (f.level == newLevel)
			obj->setWeaponBonusCondition( f.bonus );
		else
			obj->clearWeaponBonusCondition( f.bonus );
	}
	if (provideFeedback && newLevel > oldLevel && !obj->isKindOf(KINDOF_IGNORED_IN_GUI) && obj->isLogicallyVisible())
		obj->createVeterancyLevelFX( oldLevel, newLevel );
	return TRUE;
}
