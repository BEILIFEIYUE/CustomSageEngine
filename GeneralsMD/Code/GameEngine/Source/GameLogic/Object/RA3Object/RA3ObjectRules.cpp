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

// FILE: RA3ObjectRules.cpp ////////////////////////////////////////////////////////////////////////
// Desc:   the steps a SAGE 2 object takes itself, in place of Object's own: its damage and death, its change of owner, what a kill
//         brings, whether it can attack, what comes with its being disabled
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3RedAlertManager.h"

#include "Common/GameUtility.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/SageGame.h"
#include "Common/ScoreKeeper.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3SalvagerInfo.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/ObjectDefectionHelper.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3KeepObjectDie.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/RA3AttachUpdate.h"

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3ObjectExtension::ownRules()
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3ObjectExtension::isNew(const char *old)
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}
static Bool countsPower() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_POWER_COUNTED_OLD") ); }
static Bool unpackingHasNone() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_UNPACK_POWER_OLD") ); }
static Bool learnsAnew() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_UNMANNED_XP_OLD") ); }
static Bool asksLess() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_ABLE_ATTACK_OLD") ); }
static Bool pastIsNothing() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_DISABLE_PAST_OLD") ); }
static Bool scoresOnce() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SCORE_ONCE_OLD") ); }
static Bool insideGoesAlong() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_DEFECT_INSIDE_OLD") ); }
/*static*/ Bool RA3ObjectExtension::keepsItsOrders() { return isNew( CSE_LOGIC_ENV("CSE_RA3_CAPTURE_ORDER_OLD") ); }
/*static*/ UnsignedInt RA3ObjectExtension::capturedTime() { return isNew( CSE_LOGIC_ENV("CSE_RA3_DEFECT_TIME_OLD") ) ? 1 : 0; }

//-------------------------------------------------------------------------------------------------
/** (7191D0, E1) counted once, and taken off once: while its player has it, it is not being built and not dead; what makes power also
	* while nothing disables it but the low power itself. So a power plant's goes as it dies, not when its wreck is gone.
	* (status 162) Nor while it unpacks: CSE_RA3_UNPACK_POWER_OLD=1, it does. Not here: PENDING_CONSTRUCTION (nothing of ours sets it); +769, which
	* ACTIVATE_AFTER_UNPACK asks: set where the unpacking ends (6FB280), so it says no more than the status */
void RA3ObjectExtension::countPower(Bool joined)
{
	const Int made = m_object->getTemplate()->getEnergyProduction();
	Player *owner = m_object->getControllingPlayer();
	if (made == 0 || owner == nullptr)
		return;
	Bool stopped = FALSE;
	if (made > 0)
		for (Int t = 0; t < DISABLED_COUNT; ++t)
			if (t != DISABLED_UNDERPOWERED && m_object->isDisabledByType( (DisabledType)t ))
				stopped = TRUE;
	// (status 107) one its player has switched off neither makes nor takes any. CSE_RA3_POWERED_DOWN_COUNT_OLD=1: it takes it all the same
	const Bool switchedOff = RA3WeaponStatuses::isOn( m_object, "USER_POWERED_DOWN" ) && isNew( CSE_LOGIC_ENV("CSE_RA3_POWERED_DOWN_COUNT_OLD") );
	const Bool unpacks = unpackingHasNone() && RA3WeaponStatuses::isOn( m_object, "UNPACKING" );
	const Bool counts = joined && !stopped && !switchedOff && !unpacks && !m_object->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !m_object->isEffectivelyDead();
	if (counts == m_powerCounted)
		return;
	m_powerCounted = counts;
	if (counts)
		owner->getEnergy()->objectEnteringInfluence( m_object );
	else
		owner->getEnergy()->objectLeavingInfluence( m_object );
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::adjustPower(Bool incoming)
{
	if (!countsPower())
		return FALSE;
	countPower( incoming );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (727890, E1)
void RA3ObjectExtension::deadChanged()
{
	if (countsPower())
		countPower( TRUE );
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::unpackingChanged(Object *obj)
{
	RA3ObjectExtension *its = get( obj );
	if (its != nullptr && unpackingHasNone())
		its->powerMayChange();
}

//-------------------------------------------------------------------------------------------------
/// (7AE860, E1) one that is over already does nothing: it does not end another (745A50 does)
Bool RA3ObjectExtension::ignoresDisable(UnsignedInt frame) const
{
	return pastIsNothing() && frame <= TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/// (7AE860, type 5, E1) what it has learned stays till it gets a new pilot; no car bomb goes off
Bool RA3ObjectExtension::lostPilot()
{
	return learnsAnew();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::newPilot(Object *obj)
{
	RA3ObjectExtension *x = get(obj);
	if (x == nullptr || !learnsAnew() || !obj->isDisabledByType( DISABLED_UNMANNED ) || obj->isKindOf( KINDOF_DRONE ))
		return;
	x->resetExperience();
	x->undoAutoHeal();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::isInactiveBody(const AsciiString &moduleName) const
{
	return moduleName.compare("RA3InactiveBody") == 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::revealsToAll() const
{
	return ownRules() && RA3Scripts::revealsToAll(m_object);
}

//-------------------------------------------------------------------------------------------------
/** (727370, message 2, E1) its sight is looked at again; no mines are looked for (neither Red Alert 3 nor Uprising has any) */
Bool RA3ObjectExtension::constructionChanged()
{
	if (!ownRules() || !Sage::isRedAlert3Family())
		return FALSE;
	if (PartitionData *place = m_object->friend_getPartitionData())
		place->makeDirty(true);
	if (countsPower() && unpackingHasNone())
		countPower( TRUE );
	else if (countsPower() && m_object->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		countPower( FALSE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (Command & Conquer 3, 645BDF) a squad: up to the weapons of the member that speaks for it (its own weapon does no damage).
	* CSE_CC3_HORDE_ATTACK_OLD=1: up to its own */
Bool RA3ObjectExtension::attacksThroughOther(AbleToAttackType t, const Object *target, CommandSourceType commandSource, WeaponSlotType specificSlot, CanAttackResult &result) const
{
	if (!ownRules() || !m_object->isKindOf(KINDOF_MOB_NEXUS) || !RA3HordeContain::attackOn())
		return FALSE;
	const RA3HordeContain *squad = RA3HordeContain::of(m_object);
	if (squad == nullptr)
		return FALSE;
	const Object *speaker = squad->getSpeaker();
	if (const RA3HordeContain *enemy = RA3HordeContain::of(target))
		target = enemy->getNearestMember(m_object);
	result = speaker && target ? speaker->getAbleToAttackSpecificObject( t, target, commandSource, specificSlot ) : ATTACKRESULT_NOT_POSSIBLE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (538C50, B18AE0, E1) the radar of the one at this machine shows a hurt of his own and of his allies', whoever did it but its owner. Not
/// a penalty, healing or a fade, nor what is UNATTACKABLE and MOVE_ONLY. One who plays no more (838E70) sees everybody's who does with a PLAYABLE
/// side (83BCF0), quiet weapons' too. CSE_RA3_RADAR_ALLY_OLD=1: only his own, by an enemy; CSE_RA3_RADAR_WATCHER_OLD=1: not everybody's
Bool RA3ObjectExtension::warnsOnRadar(const DamageInfo *damageInfo) const
{
	const DamageInfoInput &in = damageInfo->in;
	const Player *owner = m_object->getControllingPlayer(), *viewer = rts::getObservedOrLocalPlayer_Safe();
	if (owner == nullptr || viewer == nullptr || damageInfo->out.m_actualDamageDealt <= 0.0f || m_object->friend_getRadarData() == nullptr)
		return FALSE;
	if (in.m_damageType == DAMAGE_PENALTY || in.m_damageType == DAMAGE_HEALING || in.m_deathType == DEATH_FADED ||
			BitIsSet( in.m_sourcePlayerMask, owner->getPlayerMask() ))
		return FALSE;
	if (in.m_subType == 2)		// (DamageSubType SELF)
		return FALSE;
	const ThingTemplate *kind = m_object->getTemplate();
	if (RA3GameObjectTemplate::isNamedKindOf( kind, "UNATTACKABLE" ) && RA3GameObjectTemplate::isNamedKindOf( kind, "MOVE_ONLY" ))
		return FALSE;
	if (owner == viewer || owner->getRelationship( viewer->getDefaultTeam() ) == ALLIES)
		return !in.m_underAttackSilent;		// (a weapon that keeps quiet)
	const Player *local = ThePlayerList->getLocalPlayer();
	return local != nullptr && !local->isPlayerActive() && owner->isPlayerActive() && owner->isPlayableSide() && isNew( CSE_LOGIC_ENV("CSE_RA3_RADAR_WATCHER_OLD") );
}

//-------------------------------------------------------------------------------------------------
/// (78E2F0, 78E360, E1) after the body: one that is dead now is heard of only if the hit pushes too (the record's +88, 778D00)
Bool RA3ObjectExtension::isHeardOf(const DamageInfo *damageInfo) const
{
	return !m_object->isEffectivelyDead() || damageInfo->in.m_shockWaveAmount > 0.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::warnOfAttack(Object *victim, const DamageInfo *damageInfo)
{
	const RA3ObjectExtension *its = get( victim );
	if (its == nullptr)
		return;
	if (its->warnsOnRadar( damageInfo ))
		TheRadar->tryUnderAttackEvent( victim );
	its->sayHurt( damageInfo );
}

//-------------------------------------------------------------------------------------------------
/// (78E2F0, 78E360, E2) the dead ask neither their body nor, as those are asked in it, what leeches their damage or shields them.
/// CSE_RA3_DEAD_SHIELD_OLD=1: they ask those (CSE_RA3_DEAD_NO_BODY_OLD=1: the body too)
Bool RA3ObjectExtension::deadAskNothing()
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_DEAD_SHIELD_OLD") ) && isNew( CSE_LOGIC_ENV("CSE_RA3_DEAD_NO_BODY_OLD") );
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::hitBody(DamageInfo *damageInfo)
{
	if (takeDamage(damageInfo))
		return FALSE;
	if (BodyModuleInterface *body = m_object->getBodyModule())
		body->attemptDamage( damageInfo );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7D3170, E1; Uprising 7E8700, E2) a bridge's part that lives has its share by its body alone: not kept for later, no warning, no script's event; those
	* are the one's that was hit. CSE_RA3_BRIDGE_PARTS_QUIET_OLD=1: as a hit of its own */
void RA3ObjectExtension::hitPart(Object *part, DamageInfo *damageInfo)
{
	RA3ObjectExtension *its = get( part );
	if (its != nullptr && isNew( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PARTS_QUIET_OLD") ))
		its->hitBody( damageInfo );
	else
		part->attemptDamage( damageInfo );
}

//-------------------------------------------------------------------------------------------------
/** (78E2F0, E2) the hit by its body, if it lives (hitBody: 7D2310, E1). The push of a blast is a nugget's of its own (778D00), not the damage's.
	* (CustomSageEngine: the radar's warning.) Then the scripts' event, in Uprising whatever became of the hit (7E1A60's end, E2): dead before, or taken whole by
	* a shield. CSE_RA3_HIT_TOLD_OLD=1: not of what a shield took. (Red Alert 3's own event 0, OnDamaged, 5A2950 at 7D2F24, is not sent for the dead, a
	* leeched or shielded hit, the indestructible, healing or one that falls to its death; none of its 41 event lists hears it, and we have none) */
void RA3ObjectExtension::attemptDamage(DamageInfo *damageInfo)
{
	if (keepsHit(damageInfo))
		return;
	if (m_object->isEffectivelyDead() && deadAskNothing())
	{
		damageInfo->out.m_actualDamageDealt = 0.0f;
		damageInfo->out.m_actualDamageClipped = 0.0f;
	}
	else if (!hitBody(damageInfo) && !isNew( CSE_LOGIC_ENV("CSE_RA3_HIT_TOLD_OLD") ))
		return;

	const Player *owner = m_object->getControllingPlayer();
	const DamageType type = damageInfo->in.m_damageType;
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_RADAR_ALLY_OLD") ))
	{
		if (isHeardOf( damageInfo ) && warnsOnRadar( damageInfo ))
			TheRadar->tryUnderAttackEvent( m_object );
	}
	else if (damageInfo->out.m_actualDamageDealt > 0.0f && type != DAMAGE_PENALTY && type != DAMAGE_HEALING && !holdsRadarEvent(damageInfo) &&
			owner && !BitIsSet(damageInfo->in.m_sourcePlayerMask, owner->getPlayerMask()) && m_object->friend_getRadarData() != nullptr &&
			m_object->isLocallyControlled() && !m_object->isKindOf( KINDOF_NO_ATTACK_WARNING ))
		TheRadar->tryUnderAttackEvent( m_object );

	damaged(damageInfo);
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, E1) a clone is only a picture: a puff, and it is gone, with no die module (no wreck, no blast, no survivor). Any other dies by its
	* modules, whichever of them takes this death (734E00 asks in each). CSE_RA3_CLONE_DIES_OLD=1: a clone dies as what it looks like */
void RA3ObjectExtension::runDieModules(const DamageInfo *damageInfo)
{
	if (RA3WeaponStatuses::isOn( m_object, "CLONED" ) && isNew( CSE_LOGIC_ENV("CSE_RA3_CLONE_DIES_OLD") ))
	{
		SageFXList::doFXPos( TheSageFXListStore->findFXList( "FX_DecoyDeath" ), m_object->getPosition() );
		TheGameLogic->destroyObject( m_object );
		return;
	}
	// Not here: 1.12 then asks each module for an AI and that for one step more (its slot 166). Only DozerAIUpdate's is not empty (7A8940: what it
	// was building is killed too); no object of Red Alert 3 has a DozerAIUpdate
	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		if (DieModuleInterface *dies = (*m)->getDie())
			dies->onDie( damageInfo );
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, E1) whoever holds it puts it out there and then; one that held a MINE dies of it. CSE_RA3_DIES_INSIDE_OLD=1: it stays in till
	* its container looks, or it is deleted */
void RA3ObjectExtension::diedInside()
{
	Object *in = m_object->getContainedBy();
	ContainModuleInterface *holder = in ? in->findContainingModule( m_object ) : nullptr;
	if (holder == nullptr || !isNew( CSE_LOGIC_ENV("CSE_RA3_DIES_INSIDE_OLD") ))
		return;
	holder->removeFromContain( m_object, FALSE );
	if (m_object->isKindOf( KINDOF_MINE ))
		in->kill();
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, E1) in its order: the scripts hear of it; its modules; what is attached to it; it leaves its container; its decal fades; its place is
	* looked at again; its team hears of it; the announcement. Not here: a building given up while it is built (model condition 169, status
	* 89), what a mood shows (362). CustomSageEngine: the radar, the one that made it, the engine's announcements and idle workers. (No booby trap and no
	* hole that builds it again: no module read here makes them) */
void RA3ObjectExtension::die(DamageInfo *damageInfo)
{
	Object *obj = m_object;
#if defined(RTS_DEBUG)
	DEBUG_ASSERTCRASH(obj->m_hasDiedAlready == false, ("RA3ObjectExtension::die has been called multiple times"));
	obj->m_hasDiedAlready = true;
#endif
	giveUpBuilding();
	CC3KWBodyFilterExtensions::onCaptureTargetInvalidated( obj );
	CC3KWBodyFilterExtensions::onCaptorInvalidated( obj );
	dying( damageInfo );
	runDieModules( damageInfo );
	diedModules( damageInfo );
	diedInside();

	if (obj->friend_getRadarData() &&
	    !(RA3CompositeStructureInfoModule::compositeHuskOn() && RA3KeepObjectDie::keepsOnRadar(obj, damageInfo)))
		TheRadar->removeObject( obj );
	if (Drawable *draw = obj->getDrawable())
		draw->setTerrainDecalFadeTarget( 0.0f, -0.03f );
	const Object *maker = TheGameLogic->findObjectByID( obj->getProducerID() );
	if (SpawnBehaviorInterface *spawns = maker ? maker->getSpawnBehaviorInterface() : nullptr)
		spawns->onSpawnDeath( obj->getID(), damageInfo );

	obj->handlePartitionCellMaintenance();
	if (Team *team = obj->getTeam())
		team->notifyTeamOfObjectDeath();
	RA3RedAlertManager::died( obj, damageInfo );
	died( damageInfo );

	const Player *owner = obj->getControllingPlayer();
	if (obj->isLocallyViewed() && damageInfo->in.m_sourceID != obj->getID())
	{
		const Bool building = obj->isKindOf( KINDOF_STRUCTURE ) && obj->isKindOf( KINDOF_MP_COUNT_FOR_VICTORY );
		if (building)
			TheEva->setShouldPlay( EVA_BuldingLost );
		else if (obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE ))
		{
			TheEva->setShouldPlay( EVA_UnitLost );
			TheRadar->tryEvent( RADAR_EVENT_FAKE, obj->getPosition() );
		}
	}
	if (owner != nullptr)
		TheInGameUI->removeIdleWorker( obj, owner->getPlayerIndex() );
}

//-------------------------------------------------------------------------------------------------
/// (75D230, E1) one with PASS_EXPERIENCE_TO_PRODUCER kills for the one that made it, and that one for its maker, if it has the KindOf too
Object *RA3ObjectExtension::whoScores() const
{
	static const Int s_passes = RA3GameObjectTemplate::kindOfBit("PASS_EXPERIENCE_TO_PRODUCER");
	Object *who = m_object;
	while (RA3GameObjectTemplate::of(who->getTemplate()).hasKindOfBit( s_passes ))
	{
		Object *maker = who->getProducerID() != who->getID() ? TheGameLogic->findObjectByID( who->getProducerID() ) : nullptr;
		if (maker == nullptr)
			break;
		who = maker;
	}
	return who;
}

//-------------------------------------------------------------------------------------------------
/** (75D230, E1) a loss counts once; a clone's and an IGNORED_IN_GUI one's not at all. Its player lost it. An enemy's is the killer's player's:
	* his tally, his red alert, and experience for the killer. A piece of a bridge is in the tally whoever has it. Not here: a kill's bounty
	* (84D570: BountyValue is 0 in all of the data), the tallies of the object itself (+1148, +1144) and of the local player (CE2FD4).
	* CSE_RA3_SCORE_BRIDGE_OLD=1: a bridge as anything else */
void RA3ObjectExtension::scoreOnce(const Object *victim)
{
	Object *who = whoScores();
	Player *killer = who->getControllingPlayer();
	Player *loser = victim->getControllingPlayer();
	RA3ObjectExtension &lost = make( const_cast<Object *>(victim) );
	if (lost.m_scored || loser == nullptr)
		return;
	lost.m_scored = TRUE;
	if (RA3WeaponStatuses::isOn( victim, "CLONED" ) || victim->isKindOf( KINDOF_IGNORED_IN_GUI ))
		return;

	loser->getScoreKeeper()->addObjectLost( victim );
	RA3AIPlayer::noteKill( who->getRelationship( victim ) == ENEMIES && killer != loser ? who : nullptr, victim );
	if (who->getRelationship( victim ) != ENEMIES)
	{
		if (killer != nullptr && victim->isKindOf( KINDOF_BRIDGE_SEGMENT ) && isNew( CSE_LOGIC_ENV("CSE_RA3_SCORE_BRIDGE_OLD") ))
			killer->getScoreKeeper()->addObjectDestroyed( victim );
		return;
	}
	if (killer == loser)
		return;
	if (killer != nullptr)
	{
		killer->getScoreKeeper()->addObjectDestroyed( victim );
		killer->addSkillPointsForKill( who, victim );
	}
	CC3SalvagerInfo::onObjectScoredKill( who, victim );
	if (RA3ObjectExtension *of = get( who ))
		of->gainExperience( victim );
}

//-------------------------------------------------------------------------------------------------
/** Red Alert 3: scoreOnce. (Command & Conquer 3; CSE_RA3_SCORE_ONCE_OLD=1) each time, for a playable side's loss; a squad's members give the
	* experience, itself the rest, once its last one is dead */
void RA3ObjectExtension::scoreTheKill(const Object *victim)
{
	if (scoresOnce())
	{
		scoreOnce( victim );
		return;
	}
	Player *loser = victim->getControllingPlayer();
	if (!loser->isPlayableSide())
		return;
	const RA3ObjectExtension *of = get(victim);
	const Bool member = of && of->isSquadMember();
	const Bool squad = of && of->isSquad();
	if (victim->isKindOf( KINDOF_IGNORED_IN_GUI ) && !member)
		return;
	if (!member)
		loser->getScoreKeeper()->addObjectLost(victim);

	Player *killer = m_object->getControllingPlayer();
	if (m_object->getRelationship(victim) != ENEMIES || killer == loser)
		return;
	if (killer && !member)
	{
		killer->getScoreKeeper()->addObjectDestroyed(victim);
		killer->addSkillPointsForKill(m_object, victim);
	}
	CC3SalvagerInfo::onObjectScoredKill(m_object, victim);
	if (squad || gainExperience(victim))
		return;

	// one with an engine's tracker of experience
	ExperienceTracker *own = m_object->getExperienceTracker();
	if (own && own->isAcceptingExperiencePoints() && !victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && victim->getExperienceTracker())
		own->addExperiencePoints( victim->getExperienceTracker()->getExperienceValue( m_object ) );
}

//-------------------------------------------------------------------------------------------------
/** (746380, E1) never with NO_ATTACK. In a container, only if that lets those in it fire, or while it fights for the building
	* (CONTESTING_BUILDING). Not while it is built or sold. Then any of: the KindOf, the status, a container whose passengers fire, a weapon and
	* an AI, a maker of others that can. (Not here: the container's say about the target it has now, 6E8A00: its height is -999, off, in all
	* of the data. An aircraft's byte, GameLogic+164, is always 1.) CSE_RA3_CONTEST_FIRES_OLD=1: not while it fights for one */
Bool RA3ObjectExtension::mayAttack() const
{
	const Object *obj = m_object;
	if (obj->testStatus( OBJECT_STATUS_NO_ATTACK ) || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ))
		return FALSE;
	const Bool contests = RA3WeaponStatuses::isOn( obj, "CONTESTING_BUILDING" ) && isNew( CSE_LOGIC_ENV("CSE_RA3_CONTEST_FIRES_OLD") );
	const Object *in = contests ? nullptr : obj->getContainedBy();
	const ContainModuleInterface *holder = in ? in->findContainingModule( obj ) : nullptr;
	if (holder != nullptr && !holder->isPassengerAllowedToFire( obj->getID() ))
		return FALSE;

	if (obj->isKindOf( KINDOF_CAN_ATTACK ) || obj->testStatus( OBJECT_STATUS_CAN_ATTACK ))
		return TRUE;
	const ContainModuleInterface *own = obj->getContain();
	if (own != nullptr && own->isPassengerAllowedToFire( obj->getID() ) && own->getContainCount() > 0)
		return TRUE;
	if (obj->getAI() != nullptr && obj->hasAnyWeapon())
		return TRUE;
	SpawnBehaviorInterface *spawns = obj->getSpawnBehaviorInterface();
	return spawns != nullptr && spawns->canAnySlavesAttack();
}

//-------------------------------------------------------------------------------------------------
/** Red Alert 3: mayAttack. (Command & Conquer 3; CSE_RA3_ABLE_ATTACK_OLD=1) not with NO_ATTACK, in a container that does not let it fire, being built or sold; else the ones that always can
	* (the KindOf, the status), a container whose passengers fire, a weapon and an AI, a maker of others that can.
	* CustomSageEngine: what the original does not ask (the disabled types, the turrets) as before */
Bool RA3ObjectExtension::isAbleToAttack(Bool &able) const
{
	if (asksLess())
	{
		able = mayAttack();
		return TRUE;
	}
	const Object *obj = m_object;
	able = FALSE;
	if (obj->testStatus( OBJECT_STATUS_NO_ATTACK ))
		return TRUE;
	if (const Object *in = obj->getContainedBy())
	{
		const ContainModuleInterface *holder = in->findContainingModule(obj);
		if (holder && !holder->isPassengerAllowedToFire( obj->getID() ))
			return TRUE;
	}
	if (obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ))
		return TRUE;
	const Bool freeze = subduedIsFreeze();
	if ((obj->isDisabledByType( DISABLED_SUBDUED ) && !freeze) || heldBackAsZeroHour(freeze))
		return TRUE;

	const ContainModuleInterface *own = obj->getContain();
	SpawnBehaviorInterface *spawns = nullptr;
	able = obj->isKindOf( KINDOF_CAN_ATTACK ) || obj->testStatus( OBJECT_STATUS_CAN_ATTACK ) ||
		(own && own->isPassengerAllowedToFire( obj->getID() ) && own->getContainCount() > 0) ||
		(obj->getAI() != nullptr && obj->hasAnyWeapon()) ||
		((spawns = obj->getSpawnBehaviorInterface()) != nullptr && spawns->canAnySlavesAttack()) ||
		obj->getTemplate()->isEnterGuard();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// the tests Zero Hour adds: a portable structure's, a stinger soldier's, every turret off
Bool RA3ObjectExtension::heldBackAsZeroHour(Bool freeze) const
{
	const Object *obj = m_object;
	if (obj->isKindOf( KINDOF_PORTABLE_STRUCTURE ) || obj->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ))
	{
		if (obj->isDisabledByType( DISABLED_HACKED ) || obj->isDisabledByType( DISABLED_EMP ))
			return TRUE;
		if (obj->isKindOf( KINDOF_INFANTRY ) && !freeze)
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (SlavedUpdateInterface *slaved = (*m)->getSlavedUpdateInterface())
				{
					const Object *master = slaved->getSlaverID() != INVALID_ID ? TheGameLogic->findObjectByID( slaved->getSlaverID() ) : nullptr;
					if (master && master->isDisabledByType( DISABLED_SUBDUED ))
						return TRUE;
					break;
				}
	}

	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || obj->isKindOf( KINDOF_CAN_ATTACK ))
		return FALSE;
	Bool any = FALSE;
	for (Int i = 0; i < obj->getWeaponSlotCount(); ++i)
	{
		if (obj->getWeaponInWeaponSlot( (WeaponSlotType)i ) == nullptr)
			continue;
		any = TRUE;
		Real angle;
		const WhichTurretType turret = ai->getWhichTurretForWeaponSlot( (WeaponSlotType)i, &angle );
		if (turret == TURRET_INVALID || ai->isTurretEnabled( turret ))
			return FALSE;
	}
	return any;
}

//-------------------------------------------------------------------------------------------------
/** its modules, then what it gives its player of power. (CustomSageEngine: an upgrade's part comes and goes with it) */
void RA3ObjectExtension::disabledEdge(Bool becomingDisabled)
{
	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		(*m)->onDisabledEdge( becomingDisabled );

	const Int made = m_object->getTemplate()->getEnergyProduction();
	Player *owner = m_object->getControllingPlayer();
	if (made > 0 && owner != nullptr && !countsPower())		// (else counted as each type comes and goes: disabledDone, enabled)
		owner->getEnergy()->adjustPower( made + getUpgradedEnergyBonus(), !becomingDisabled );
}

Bool RA3ObjectExtension::engineersCaptureCounts()
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_CAPTURE_COUNT_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** (779710, E1) its modules are told; it looks again; UNSELLABLE of a script goes. No order: that is the defection's (7AEDB0). The skirmish
	* AI that took it notes it (8B5700, its list at +1112). (CustomSageEngine) the statistics, the interface */
void RA3ObjectExtension::captured(Player *oldOwner, Player *newOwner)
{
	if (!RA3Scripts::handingOver() && !engineersCaptureCounts())
		newOwner->getScoreKeeper()->addObjectCaptured( m_object );
	if (RA3AIPlayer *computer = RA3AIPlayer::of( newOwner ))
		computer->noteCaptured( m_object );
	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		(*m)->onCapture( oldOwner, newOwner );
	m_object->handlePartitionCellMaintenance();
	m_object->clearScriptStatus( OBJECT_STATUS_SCRIPT_UNSELLABLE );
	TheControlBar->markUIDirty();
}

//-------------------------------------------------------------------------------------------------
/** Red Alert 3: captured, but with CSE_RA3_AI_KEEP_CAPTURED_OLD=1 its skirmish AI sells it. (Command & Conquer 3; CSE_RA3_CAPTURE_ORDER_OLD=1)
	* its modules are told, its place looks again, UNSELLABLE of a script goes; the skirmish AI keeps the building (it notes it).
	* No order: that is the defection's (7AEDB0). CSE_RA3_CAPTURE_ORDER_OLD=1: it stops here, but for a script's handing over (7AE280).
	* CustomSageEngine: a capture is counted for the statistics here, as before (the original's count of them was not found) */
void RA3ObjectExtension::capture(Player *oldOwner, Player *newOwner)
{
	const Bool handedOver = RA3Scripts::handingOver();
	AIUpdateInterface *ai = m_object->getAIUpdateInterface();
	if (ai && oldOwner != newOwner && !handedOver && !keepsItsOrders())
		idleForNewOwner(ai);
	captured( oldOwner, newOwner );

	if (oldOwner != newOwner && newOwner->isSkirmishAIPlayer() && !handedOver && m_object->isFactionStructure())
	{
		const char *sellsOld = CSE_LOGIC_ENV("CSE_RA3_AI_KEEP_CAPTURED_OLD");
		const Bool keeps = Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(sellsOld != nullptr && sellsOld[0] == '1');
		if (!keeps)
			TheBuildAssistant->sellObject( m_object );
	}
}

//-------------------------------------------------------------------------------------------------
/** (7AEDB0, E1) not one in a container, being built or sold, or already that team's; whoever controls it lets go; its production is given
	* back; undetected for a while; the new team; it stops; it shows it (a flash, a sound); who is inside comes out; what is parked goes
	* along. (Command & Conquer 3, 650DC4) (CustomSageEngine: the radar's warning, the unit's voice) */
void RA3ObjectExtension::defect(Team *newTeam, UnsignedInt detectionTime)
{
	defectTo( newTeam, detectionTime, FALSE, FALSE );
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::defectWith(Object *obj, Team *team, UnsignedInt detectionTime, Bool evenInside, Bool along, Bool turnsOut)
{
	if (RA3ObjectExtension *x = ownRules() ? get(obj) : nullptr)
		x->defectTo( team, detectionTime, evenInside, along, turnsOut );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::defectTo(Team *newTeam, UnsignedInt detectionTime, Bool evenInside, Bool along, Bool turnsOut)
{
	Object *obj = m_object;
	Player *owner = obj->getControllingPlayer();
	if ((obj->isContained() && !evenInside) || owner == nullptr)
		return;
	static const Int s_spells = RA3GameObjectTemplate::kindOfBit("SPELL_BOOK"), s_keepsOn = RA3GameObjectTemplate::kindOfBit("SKIP_IDLE_WHEN_CAPTURED");
	const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of( obj->getTemplate() );
	if (kinds.hasKindOfBit( s_spells ) && isNew( CSE_LOGIC_ENV("CSE_RA3_DEFECT_KINDS_OLD") ))
		return;
	const Team *before = RA3Player::givenTeam( owner );		// (7AEE08)
	if (before == newTeam || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return;

	RA3TemporaryOwnerSpecialPower::onDefecting( obj );
	if (RA3AIUpdateInterface *own = RA3AIUpdateInterface::of( obj ))
		own->combinedDefect( newTeam );		// (655CEB) those that are one with it go too
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_DEFECT_QUEUE_OLD") ))
		RA3ProductionUpdate::giveUpFirstQueue( obj );
	else if (ProductionUpdateInterface *production = obj->getProductionUpdateInterface())
		production->cancelAndRefundAllProduction();
	newPilot( obj );
	if (obj->friend_getRadarData() && newTeam->getControllingPlayer()->isPlayableSide() && before->getControllingPlayer()->isPlayableSide())
		TheRadar->tryInfiltrationEvent( obj );

	obj->friend_setUndetectedDefector( detectionTime > 0 );
	if (obj->m_defectionHelper)
		obj->m_defectionHelper->startDefectionTimer(detectionTime);
	else
		startDefection( detectionTime, TRUE );
	obj->setTeam( newTeam );
	if (RA3Player *his = RA3Player::of( newTeam->getControllingPlayer() ))
		his->onDefectedTo( obj );
	obj->handlePartitionCellMaintenance();
	// (7AEF92) it is told to stop unless it does nothing already (76C560), or keeps on for whoever has it (the attack drone).
	// CSE_RA3_DEFECT_IDLE_OLD=1: always
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr && !((kinds.hasKindOfBit( s_keepsOn ) || ai->isIdle()) && isNew( CSE_LOGIC_ENV("CSE_RA3_DEFECT_IDLE_OLD") )))
		idleForNewOwner( ai );

	AudioEventRTS voice = *obj->getTemplate()->getVoiceDefect();
	voice.setObjectID( obj->getID() );
	TheAudio->addAudioEvent( &voice );
	if (Drawable *draw = obj->getDrawable())
	{
		draw->flashAsSelected();
		AudioEventRTS tick = TheAudio->getMiscAudio()->m_defectorTimerTickSound;
		tick.setObjectID( obj->getID() );
		TheAudio->addAudioEvent( &tick );
	}

	for (ContainModuleInterface *contain : obj->getContains())
	{
		if (contain && contain->isKickOutOnCapture() && !(along && insideGoesAlong()))
		{
			if (turnsOut)
				contain->removeAllContained( TRUE );
		}
		else if (contain && insideGoesAlong() && contain->getContainedItemsList())		// (7B53B0)
		{
			const std::vector<Object *> inside( contain->getContainedItemsList()->begin(), contain->getContainedItemsList()->end() );
			for (Object *rider : inside)
				defectWith( rider, newTeam, detectionTime, TRUE, along );
		}
	}
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (ParkingPlaceBehaviorInterface *parking = (*m)->getParkingPlaceBehaviorInterface())
		{
			parking->defectAllParkedUnits( newTeam, detectionTime );
			break;
		}
	if (RA3AttachUpdate::ra3FollowsDefect())
		RA3AttachUpdate::ra3OnParentDefected( obj, newTeam, detectionTime, evenInside, along, turnsOut );
	if (!Sage::isRedAlert3Family())		// (Command & Conquer 3 has mines) those it laid
		for (Object *mine = TheGameLogic->getFirstObject(); mine; mine = mine->getNextObject())
			if (mine->isKindOf(KINDOF_MINE) && mine->getProducerID() == obj->getID())
				mine->setTeam( newTeam );
}
