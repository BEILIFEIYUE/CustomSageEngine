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
#include "Common/Radar.h"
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
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3ObjectSMCHelper.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
/** (78DBB0, 7AE280, E1) out of the old team and off its player's books, into the new and onto that one's, drawn as his, its upgrades
	* asked again; its modules are told when another player has it now. No order: that is the defection's (7AEDB0).
	* OpenCNC: the team's mood and list of targets, the radar, the interface */
Bool RA3ObjectExtension::changeTeam(Team *team, Bool restoring)
{
	if (!ownRules())
		return FALSE;
	Object *obj = m_object;
	Team *before = obj->m_team;
	if (before && before->isInList_TeamMemberList(obj))
	{
		before->removeFrom_TeamMemberList(obj);
		before->getControllingPlayer()->becomingTeamMember(obj, false);
	}

	obj->m_team = team;
	if (team)
	{
		if (!team->isInList_TeamMemberList(obj))
		{
			team->prependTo_TeamMemberList(obj);
			team->getControllingPlayer()->becomingTeamMember(obj, true);
		}
		const TeamPrototype *proto = team->getPrototype();
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (ai && proto && proto->getTemplateInfo())
		{
			ai->setAttitude(proto->getTemplateInfo()->m_initialTeamAttitude);
			if (proto->getAttackPriorityName().isNotEmpty())
			{
				const AttackPriorityInfo *info = TheScriptEngine->getAttackInfo(proto->getAttackPriorityName());
				if (info && info->getName().isNotEmpty())
					ai->setAttackInfo(info);
			}
		}
		if (Drawable *draw = obj->getDrawable())
			draw->changedTeam();
	}

	teamSet(before);
	if (before && team && !restoring)
		obj->onCapture( before->getControllingPlayer(), team->getControllingPlayer() );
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
	* user in the data. The weapon status helper and the firing tracker stay: our weapons need them. GGC_RA3_HELPERS_OLD=1: all are made */
Bool RA3ObjectExtension::hasOwnHelpers() const
{
	if (!isNew( GGC_LOGIC_ENV("GGC_RA3_HELPERS_OLD") ))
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
	return isNew( GGC_LOGIC_ENV("GGC_RA3_WEAPON_HELPERS_OLD") );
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
	// (6FCB50, E1) as far as when it is done; a superweapon not at all. GGC_RA3_SIGHT_BUILD_OLD=1: its own ground
	if (!isNew( GGC_LOGIC_ENV("GGC_RA3_SIGHT_BUILD_OLD") ))
		return FALSE;
	static const Int s_superweapon = RA3GameObjectTemplate::kindOfBit("SUPER_WEAPON");
	if (RA3GameObjectTemplate::of(m_object->getTemplate()).hasKindOfBit(s_superweapon))
		range = 0.0f;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::lookAtWeapons(Object *first)
{
	if (!isNew( GGC_LOGIC_ENV("GGC_RA3_WEAPON_HELPERS_OLD") ))
		return;
	for (Object *obj = first; obj; obj = obj->getNextObject())
		if (!obj->isDestroyed() && !obj->isDisabled() && get(obj) && !get(obj)->m_weaponsClaimed && obj->getTemplate()->canPossiblyHaveAnyWeapon())
			obj->adjustModelConditionForWeaponStatus();
}

/*static*/ void RA3ObjectExtension::lookAtWeaponsOf(Object *obj)
{
	if (isNew( GGC_LOGIC_ENV("GGC_RA3_WEAPON_HELPERS_OLD") ) && !obj->isDisabled() && obj->getTemplate()->canPossiblyHaveAnyWeapon())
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
	if (isNew( GGC_LOGIC_ENV("GGC_RA3_ATTACH_DEFECT_OLD") ))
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
void RA3ObjectExtension::soundOfPower(DisabledType type, Bool on) const
{
	const Bool freeze = subduedIsFreeze();
	static const DisabledType DEAD[] = { DISABLED_UNDERPOWERED, DISABLED_EMP, DISABLED_SUBDUED, DISABLED_HACKED };
	Bool one = FALSE;
	for (DisabledType t : DEAD)
	{
		if (t == DISABLED_SUBDUED && freeze)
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
	for (ContainModuleInterface *contain : obj->m_contains)
	{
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
	* A type new on it counts for its power and its powers; OpenCNC: the modules are told when the first comes */
Bool RA3ObjectExtension::disable(DisabledType type, UnsignedInt frame)
{
	if (!ownRules())
		return FALSE;
	if (ignoresDisable( frame ))
		return TRUE;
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
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (745A50, E1) a sound, those it carries, the type's frame and bit, its powers, its look */
Bool RA3ObjectExtension::enable(DisabledType type)
{
	if (!ownRules())
		return FALSE;
	Object *obj = m_object;
	enabling( type );
	soundOfPower( type, TRUE );
	if (type != DISABLED_HELD || pausesPowersLate())
		obj->pauseAllSpecialPowers( FALSE );
	tellSlaves( type, 0, FALSE );

	obj->m_disabledTillFrame[type] = NEVER;
	obj->m_disabledMask.set( type, 0 );
	enabled( type );

	DisabledMaskType plain;		// those that do not darken it
	plain.set( DISABLED_HELD );
	plain.set( DISABLED_SCRIPT_DISABLED );
	plain.set( DISABLED_UNMANNED );
	getUntinted( plain );
	tintDisabled( type, FALSE );
	DisabledMaskType dark = obj->getDisabledFlags();
	dark.clearAndSet( plain, DISABLEDMASK_NONE );
	if (dark.count() == 0 && obj->m_drawable)
		obj->m_drawable->clearTintStatus( TINT_STATUS_DISABLED );

	obj->checkDisabledStatus();
	if (!obj->isDisabled())
		obj->onDisabledEdge( FALSE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (727530, 727370, E1) the bits; when they changed: being built counts for its sight and its power. OpenCNC: its show to the others looked
	* at again as it hides or is found, the weapons chosen again. No repulsor: no object of these games has CAN_BE_REPULSED */
Bool RA3ObjectExtension::changeStatus(const ObjectStatusMaskType &which, Bool on)
{
	if (!ownRules())
		return FALSE;
	Object *obj = m_object;
	const ObjectStatusMaskType before = obj->m_status;
	if (on)
		obj->m_status.set( which );
	else
		obj->m_status.clear( which );
	if (obj->m_status == before)
		return TRUE;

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
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (79E800, E1) its drawable; moved or turned by more than 0.01, its place is looked at again and its containers are told; moved, the areas
	* it is in and whether it is on the map */
Bool RA3ObjectExtension::moved(const Coord3D &from, Real fromAngle)
{
	if (!ownRules())
		return FALSE;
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
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// the statuses the container's data gives those in it (nullptr: it says nothing)
static const std::vector<AsciiString> *statusesInside(const ContainModuleInterface *holder)
{
	const RA3OpenContain *own = dynamic_cast<const RA3OpenContain *>( holder );
	return own ? own->getStatusOfContained() : nullptr;
}

static Bool ridersByData() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_RIDER_STATUS_OLD") ); }

//-------------------------------------------------------------------------------------------------
/** (745030, E1) the statuses of the container's ObjectStatusOfContained, as long as it is in there: UNSELECTABLE, ENCLOSED, CAN_ATTACK,
	* NO_ATTACK, IMMOBILE; a MINE none of them, and never UNSELECTABLE. OpenCNC: MASKED, our ENCLOSED for what cannot be aimed at. A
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
	* GGC_RA3_CAN_CRUSH_OLD=1: a neutral one too, and nothing while nobody drives it */
Bool RA3ObjectExtension::canCrush(const Object *other, Bool &can) const
{
	if (!isNew( GGC_LOGIC_ENV("GGC_RA3_CAN_CRUSH_OLD") ))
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
/** (6FC4C0, E1) always with ALWAYS_SELECTABLE; else not while UNSELECTABLE or dead, and never a DRONE. (KeepSelectableWhenDead: no data
	* has it) GGC_RA3_DRONE_SELECT_OLD=1: a drone as any other */
Bool RA3ObjectExtension::canBeSelected(Bool &can) const
{
	if (!isNew( GGC_LOGIC_ENV("GGC_RA3_DRONE_SELECT_OLD") ))
		return FALSE;
	const Object *obj = m_object;
	can = obj->isKindOf( KINDOF_ALWAYS_SELECTABLE ) ||
		(obj->m_isSelectable && !obj->testStatus( OBJECT_STATUS_UNSELECTABLE ) && !obj->isEffectivelyDead() && !obj->isKindOf( KINDOF_DRONE ));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int RA3ObjectExtension::getMostTriggerAreas() const
{
	return isNew( GGC_LOGIC_ENV("GGC_RA3_AREAS7_OLD") ) ? (Int)Object::MAX_TRIGGER_AREA_INFOS : (Int)Object::MOST_TRIGGER_AREAS;	// (78E670, E1)
}

//-------------------------------------------------------------------------------------------------
/** (717F70, E1) who sees with it: everyone with REVEAL_TO_ALL, the KindOf or the status; else its player's friends and who spies on it.
	* Not one in a container that is no garrison, not a dead one */
Bool RA3ObjectExtension::lookAround()
{
	if (!ownRules())
		return FALSE;
	Object *obj = m_object;
	Player *owner = obj->getControllingPlayer();
	if (owner == nullptr || obj->isDestroyed() || obj->isEffectivelyDead())
		return TRUE;
	if (const Object *in = obj->getContainedBy())
	{
		const ContainModuleInterface *holder = in->findContainingModule(obj);
		if (holder && !holder->isGarrisonable())
			return TRUE;
	}

	const Coord3D pos = *obj->getPosition();
	const Real range = obj->getShroudClearingRange();
	if (range > 0.0f)
	{
		PlayerMaskType who = PLAYERMASK_ALL;
		if (!obj->isKindOf(KINDOF_REVEAL_TO_ALL) && !revealsToAll())
		{
			who = obj->m_visionSpiedMask;
			for (Int i = ThePlayerList->getPlayerCount() - 1; i >= 0; --i)
			{
				const Player *player = ThePlayerList->getNthPlayer( i );
				if (owner->getRelationship( player->getDefaultTeam() ) == ALLIES)
					who |= player->getPlayerMask();
			}
		}
		const Real eyes = ThePartitionManager->getEyeHeight( obj );
		ThePartitionManager->doShroudReveal( pos.x, pos.y, range, who, eyes );
		SightingInfo *last = obj->m_partitionLastLook;
		last->m_where = pos;
		last->m_eyeHeight = eyes;
		last->m_forWhom = who;
		last->m_howFar = range;
	}

	// (OpenCNC) what shows itself to the others: a template's range, everything of a player in his red alert
	const Real shown = getRevealToAllRange( obj->getTemplate()->getShroudRevealToAllRange() );
	const Bool hidden = obj->testStatus( OBJECT_STATUS_STEALTHED ) && !obj->testStatus( OBJECT_STATUS_DETECTED ) && !obj->testStatus( OBJECT_STATUS_DISGUISED );
	if (shown > 0.0f && !hidden && !obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
	{
		const PlayerMaskType others = ThePlayerList->getPlayersWithRelationship( owner->getPlayerIndex(), ALLOW_ENEMIES | ALLOW_NEUTRAL );
		ThePartitionManager->doShroudReveal( pos.x, pos.y, shown, others );
		SightingInfo *last = obj->m_partitionRevealAllLastLook;
		last->m_where = pos;
		last->m_forWhom = others;
		last->m_howFar = shown;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (75C270, 7437E0, E1) the level's own grant: its modifiers, upgrades, model conditions and effects (RA3ExperienceTracker).
	* GGC_RA3_LEVEL_FLAGS_OLD=1: Zero Hour's flags for a weapon set and its bonuses, its animation and its sound too */
Bool RA3ObjectExtension::levelChanged(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback)
{
	if (!ownRules() || !m_experienceTracker)
		return FALSE;
	Object *obj = m_object;
	obj->updateUpgradeModules();
	grantVeterancy( oldLevel, newLevel, provideFeedback );
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->onVeterancyLevelChanged( oldLevel, newLevel, provideFeedback );
	if (isNew( GGC_LOGIC_ENV("GGC_RA3_LEVEL_FLAGS_OLD") ))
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
