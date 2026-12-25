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

#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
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
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/ObjectDefectionHelper.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/WeaponSet.h"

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
static Bool countsPower() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_POWER_COUNTED_OLD") ); }
static Bool learnsAnew() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_UNMANNED_XP_OLD") ); }
static Bool asksLess() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_ABLE_ATTACK_OLD") ); }
static Bool pastIsNothing() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_DISABLE_PAST_OLD") ); }
static Bool scoresOnce() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_SCORE_ONCE_OLD") ); }
static Bool insideGoesAlong() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_DEFECT_INSIDE_OLD") ); }
/*static*/ Bool RA3ObjectExtension::keepsItsOrders() { return isNew( GGC_LOGIC_ENV("GGC_RA3_CAPTURE_ORDER_OLD") ); }
/*static*/ UnsignedInt RA3ObjectExtension::capturedTime() { return isNew( GGC_LOGIC_ENV("GGC_RA3_DEFECT_TIME_OLD") ) ? 1 : 0; }

//-------------------------------------------------------------------------------------------------
/** (7191D0, E1) counted once, and taken off once: while its player has it, it is not being built and not dead; what makes power also
	* while nothing disables it but the low power itself. So a power plant's goes as it dies, not when its wreck is gone.
	* Not here: PENDING_CONSTRUCTION, USER_POWERED_DOWN, the unpacking (its end calls this, RA3Player::onStructureConstructionComplete) */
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
	const Bool counts = joined && !stopped && !m_object->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !m_object->isEffectivelyDead();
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
	if (countsPower() && m_object->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		countPower( FALSE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (Command & Conquer 3, 645BDF) a squad: up to the weapons of the member that speaks for it (its own weapon does no damage).
	* GGC_CC3_HORDE_ATTACK_OLD=1: up to its own */
Bool RA3ObjectExtension::attacksThroughOther(AbleToAttackType t, const Object *target, CommandSourceType commandSource, WeaponSlotType specificSlot, CanAttackResult &result) const
{
	if (!ownRules() || !m_object->isKindOf(KINDOF_MOB_NEXUS) || !CC3HordeContain::attackOn())
		return FALSE;
	const CC3HordeContain *squad = CC3HordeContain::of(m_object);
	if (squad == nullptr)
		return FALSE;
	const Object *speaker = squad->getSpeaker();
	if (const CC3HordeContain *enemy = CC3HordeContain::of(target))
		target = enemy->getNearestMember(m_object);
	result = speaker && target ? speaker->getAbleToAttackSpecificObject( t, target, commandSource, specificSlot ) : ATTACKRESULT_NOT_POSSIBLE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7D2310, E1) what protects it, then its body. The push of a blast is a nugget's of its own (778D00), not the damage's. (OpenCNC:
	* the radar's warning) */
Bool RA3ObjectExtension::attemptDamage(DamageInfo *damageInfo)
{
	if (!ownRules())
		return FALSE;
	if (takeDamage(damageInfo))
		return TRUE;
	if (BodyModuleInterface *body = m_object->getBodyModule())
		body->attemptDamage( damageInfo );

	const Player *owner = m_object->getControllingPlayer();
	const DamageType type = damageInfo->in.m_damageType;
	if (damageInfo->out.m_actualDamageDealt > 0.0f && type != DAMAGE_PENALTY && type != DAMAGE_HEALING && !holdsRadarEvent(damageInfo) &&
			owner && !BitIsSet(damageInfo->in.m_sourcePlayerMask, owner->getPlayerMask()) && m_object->friend_getRadarData() != nullptr &&
			m_object->isLocallyControlled() && !m_object->isKindOf( KINDOF_NO_ATTACK_WARNING ))
		TheRadar->tryUnderAttackEvent( m_object );

	damaged(damageInfo);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, E1) its die modules, what is attached to it, the radar, its place, its team, the announcement. None of a booby trap or of a
	* hole that builds it again: no module read here makes them */
Bool RA3ObjectExtension::die(DamageInfo *damageInfo)
{
	if (!ownRules())
		return FALSE;
#if defined(RTS_DEBUG)
	DEBUG_ASSERTCRASH(m_object->m_hasDiedAlready == false, ("RA3ObjectExtension::die has been called multiple times"));
	m_object->m_hasDiedAlready = true;
#endif
	const Bool selfInflicted = damageInfo->in.m_sourceID == m_object->getID();

	dying(damageInfo);
	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		if (DieModuleInterface *dies = (*m)->getDie())
			dies->onDie(damageInfo);
	diedModules(damageInfo);

	if (m_object->friend_getRadarData())
		TheRadar->removeObject( m_object );
	if (Drawable *draw = m_object->getDrawable())
		draw->setTerrainDecalFadeTarget(0.0f, -0.03f);

	// the one that made it
	if (Object *maker = TheGameLogic->findObjectByID( m_object->getProducerID() ))
		if (SpawnBehaviorInterface *spawns = maker->getSpawnBehaviorInterface())
			spawns->onSpawnDeath( m_object->getID(), damageInfo );

	m_object->handlePartitionCellMaintenance();
	if (Team *team = m_object->getTeam())
		team->notifyTeamOfObjectDeath();
	died(damageInfo);

	// (OpenCNC) the engine's announcements and the radar's place to go back to
	if (m_object->isLocallyViewed() && !selfInflicted)
	{
		if (m_object->isKindOf(KINDOF_STRUCTURE) && m_object->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
			TheEva->setShouldPlay(EVA_BuldingLost);
		else if (m_object->isKindOf(KINDOF_INFANTRY) || m_object->isKindOf(KINDOF_VEHICLE))
		{
			TheEva->setShouldPlay(EVA_UnitLost);
			TheRadar->tryEvent( RADAR_EVENT_FAKE, m_object->getPosition() );
		}
	}
	if (const Player *owner = m_object->getControllingPlayer())
		TheInGameUI->removeIdleWorker( m_object, owner->getPlayerIndex() );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (75D230, E1) an enemy's loss counts for both players, and is experience for the killer. A squad (Command & Conquer 3): its members
	* give the experience, itself the rest, once its last one is dead.
	* Each loss counts once, a clone's (CLONED) not at all; one with PASS_EXPERIENCE_TO_PRODUCER kills for the one that made it; it does not
	* matter whether the loser's side is a playable one. GGC_RA3_SCORE_ONCE_OLD=1: none of this */
Bool RA3ObjectExtension::scoreTheKill(const Object *victim)
{
	if (!ownRules())
		return FALSE;
	Player *loser = victim->getControllingPlayer();
	if (scoresOnce())
	{
		static const Int s_passes = RA3GameObjectTemplate::kindOfBit("PASS_EXPERIENCE_TO_PRODUCER");
		if (RA3GameObjectTemplate::of(m_object->getTemplate()).hasKindOfBit(s_passes) && m_object->getProducerID() != m_object->getID())
			if (Object *maker = TheGameLogic->findObjectByID( m_object->getProducerID() ))
			{
				maker->scoreTheKill( victim );
				return TRUE;
			}
		RA3ObjectExtension &lost = make(const_cast<Object *>(victim));
		if (lost.m_scored || loser == nullptr)
			return TRUE;
		lost.m_scored = TRUE;
		if (RA3WeaponStatuses::isOn(victim, "CLONED"))
			return TRUE;
	}
	else if (!loser->isPlayableSide())
		return TRUE;
	const RA3ObjectExtension *of = get(victim);
	const Bool member = of && of->isSquadMember();
	const Bool squad = of && of->isSquad();
	if (victim->isKindOf( KINDOF_IGNORED_IN_GUI ) && !member)
		return TRUE;
	if (!member)
		loser->getScoreKeeper()->addObjectLost(victim);

	Player *killer = m_object->getControllingPlayer();
	if (m_object->getRelationship(victim) != ENEMIES || killer == loser)
		return TRUE;
	if (killer && !member)
	{
		killer->getScoreKeeper()->addObjectDestroyed(victim);
		killer->addSkillPointsForKill(m_object, victim);
	}
	if (squad || gainExperience(victim))
		return TRUE;

	// one with an engine's tracker of experience
	ExperienceTracker *own = m_object->getExperienceTracker();
	if (own && own->isAcceptingExperiencePoints() && !victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && victim->getExperienceTracker())
		own->addExperiencePoints( victim->getExperienceTracker()->getExperienceValue( m_object ) );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (746380, E1) not with NO_ATTACK, in a container that does not let it fire, being built or sold; else the ones that always can
	* (the KindOf, the status), a container whose passengers fire, a weapon and an AI, a maker of others that can.
	* OpenCNC: what the original does not ask (the disabled types, the turrets) as before */
Bool RA3ObjectExtension::isAbleToAttack(Bool &able) const
{
	if (!ownRules())
		return FALSE;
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
	const Bool less = asksLess();		// (GGC_RA3_ABLE_ATTACK_OLD=1: Zero Hour's tests too)
	const Bool freeze = subduedIsFreeze();
	if (!less && ((obj->isDisabledByType( DISABLED_SUBDUED ) && !freeze) || heldBackAsZeroHour(freeze)))
		return TRUE;

	const ContainModuleInterface *own = obj->getContain();
	SpawnBehaviorInterface *spawns = nullptr;
	able = obj->isKindOf( KINDOF_CAN_ATTACK ) || obj->testStatus( OBJECT_STATUS_CAN_ATTACK ) ||
		(own && own->isPassengerAllowedToFire( obj->getID() ) && own->getContainCount() > 0) ||
		(obj->getAI() != nullptr && obj->hasAnyWeapon()) ||
		((spawns = obj->getSpawnBehaviorInterface()) != nullptr && spawns->canAnySlavesAttack()) ||
		(!less && obj->getTemplate()->isEnterGuard());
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
/** its modules, then what it gives its player of power. (OpenCNC: an upgrade's part comes and goes with it) */
Bool RA3ObjectExtension::disabledEdge(Bool becomingDisabled)
{
	if (!ownRules())
		return FALSE;
	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		(*m)->onDisabledEdge( becomingDisabled );

	const Int made = m_object->getTemplate()->getEnergyProduction();
	Player *owner = m_object->getControllingPlayer();
	if (made > 0 && owner != nullptr && !countsPower())		// (else counted as each type comes and goes: disabledDone, enabled)
		owner->getEnergy()->adjustPower( made + getUpgradedEnergyBonus(), !becomingDisabled );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (779710, E1) its modules are told, its place looks again, UNSELLABLE of a script goes; the skirmish AI keeps the building (it notes it).
	* No order: that is the defection's (7AEDB0). GGC_RA3_CAPTURE_ORDER_OLD=1: it stops here, but for a script's handing over (7AE280).
	* OpenCNC: a capture is counted for the statistics here, as before (the original's count of them was not found) */
Bool RA3ObjectExtension::capture(Player *oldOwner, Player *newOwner)
{
	if (!ownRules())
		return FALSE;
	const Bool handedOver = RA3Scripts::handingOver();
	AIUpdateInterface *ai = m_object->getAIUpdateInterface();
	const Bool quiet = handedOver || keepsItsOrders();
	if (ai && oldOwner != newOwner && !quiet)
		idleForNewOwner(ai);
	if (!handedOver)
		newOwner->getScoreKeeper()->addObjectCaptured(m_object);

	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		(*m)->onCapture( oldOwner, newOwner );
	m_object->handlePartitionCellMaintenance();
	m_object->clearScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE);
	TheControlBar->markUIDirty();

	if (oldOwner != newOwner && newOwner->isSkirmishAIPlayer() && !handedOver && m_object->isFactionStructure())
	{
		const char *sellsOld = GGC_LOGIC_ENV("GGC_RA3_AI_KEEP_CAPTURED_OLD");
		const Bool keeps = Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(sellsOld != nullptr && sellsOld[0] == '1');
		if (!keeps)
			TheBuildAssistant->sellObject( m_object );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7AEDB0, E1) not one in a container, being built or sold, or already that team's; whoever controls it lets go; its production is given
	* back; undetected for a while; the new team; it stops; it shows it (a flash, a sound); who is inside comes out; what is parked goes
	* along. (Command & Conquer 3, 650DC4) (OpenCNC: the radar's warning, the unit's voice) */
Bool RA3ObjectExtension::defect(Team *newTeam, UnsignedInt detectionTime)
{
	if (!ownRules())
		return FALSE;
	defectTo( newTeam, detectionTime, FALSE, FALSE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::defectWith(Object *obj, Team *team, UnsignedInt detectionTime, Bool evenInside, Bool along)
{
	if (RA3ObjectExtension *x = ownRules() ? get(obj) : nullptr)
		x->defectTo( team, detectionTime, evenInside, along );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::defectTo(Team *newTeam, UnsignedInt detectionTime, Bool evenInside, Bool along)
{
	Object *obj = m_object;
	Player *owner = obj->getControllingPlayer();
	if ((obj->isContained() && !evenInside) || owner == nullptr)
		return;
	const Team *before = owner->getDefaultTeam();
	if (before == newTeam || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return;

	RA3TemporaryOwnerSpecialPower::onDefecting( obj );
	if (RA3AIUpdateInterface *own = RA3AIUpdateInterface::of( obj ))
		own->combinedDefect( newTeam );		// (655CEB) those that are one with it go too
	if (ProductionUpdateInterface *production = obj->getProductionUpdateInterface())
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
	obj->handlePartitionCellMaintenance();
	if (AIUpdateInterface *ai = obj->getAI())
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
			contain->removeAllContained( TRUE );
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
	if (!Sage::isRedAlert3Family())		// (Command & Conquer 3 has mines) those it laid
		for (Object *mine = TheGameLogic->getFirstObject(); mine; mine = mine->getNextObject())
			if (mine->isKindOf(KINDOF_MINE) && mine->getProducerID() == obj->getID())
				mine->setTeam( newTeam );
}
