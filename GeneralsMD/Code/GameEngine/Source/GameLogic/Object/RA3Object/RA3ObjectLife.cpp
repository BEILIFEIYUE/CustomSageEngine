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

// FILE: RA3ObjectLife.cpp /////////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 object's making and end, whose it is, and the small steps between: none of them runs Object's own
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/ModuleFactory.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/RA3Player.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "Common/Dict.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3MeleeTouch.h"
#include "GameLogic/RA3PathGrid.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "Common/RA3GlobalSettings1C.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3WeaponSetUpdate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Weapon/RA3MetaImpactNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

//-------------------------------------------------------------------------------------------------
/// what a module is to its object
void RA3ObjectExtension::takeModule(BehaviorModule *module)
{
	if (BodyModuleInterface *body = module->getBody())
		m_object->m_body = body;
	if (ContainModuleInterface *contain = module->getContain())
	{
		if (m_object->m_contain == nullptr || replacesContain( m_object->m_contain, contain ))
			m_object->m_contain = contain;
		m_object->m_contains.push_back( contain );
	}
	if (StealthUpdate *stealth = static_cast<StealthUpdate *>(module->getStealth()))
		m_object->m_stealth = stealth;
	if (AIUpdateInterface *ai = module->getAIUpdateInterface())
		if (m_object->m_ai == nullptr || !keepsAI( m_object->m_ai ))
			m_object->m_ai = ai;
	if (isPhysicsModule( module ))
		m_object->m_physics = static_cast<PhysicsBehavior *>(module);
}

//-------------------------------------------------------------------------------------------------
/** (7C1C90, E1) its modules, its owner, its experience, each module told that all are there; then the game has it. The engine's own helpers only
	* where the data has none of them (hasOwnHelpers). CSE_RA3_TEAM_FIRST_OLD=1: its owner before its modules */
void RA3ObjectExtension::makeModules(const ThingTemplate *tt, Team *team)
{
	Object *obj = m_object;
	const ModuleInfo &data = tt->getBehaviorModuleInfo();
	obj->m_behaviors = MSGNEW("ModulePtrs") BehaviorModule*[data.getCount() + Object::NUM_SLEEP_HELPERS + 1];
	obj->m_behaviors[0] = nullptr;
	if (team == nullptr)
		team = ThePlayerList->getNeutralPlayer()->getDefaultTeam();
	const Bool teamFirst = !isNew( CSE_LOGIC_ENV("CSE_RA3_TEAM_FIRST_OLD") );
	if (teamFirst)
		obj->setTeam( team );

	BehaviorModule **next = obj->makeHelpers( tt, obj->m_behaviors, !hasOwnHelpers(), !hasOwnWeaponHelpers() );
	for (Int i = 0; i < data.getCount(); ++i)
	{
		const AsciiString &name = data.getNthName( i );
		if (name.isEmpty() || skipsModule( data.getNthData( i ) ))
			continue;
		*next = static_cast<BehaviorModule *>(TheModuleFactory->newModule( obj, name, data.getNthData( i ), MODULETYPE_BEHAVIOR ));
		takeModule( *next++ );
	}
	*next = nullptr;
	if (teamFirst)
		moodOfTeam( obj->m_team );
	else
		obj->setTeam( team );

	const Player *owner = obj->getControllingPlayer();
	if (!createExperienceTracker( owner ))
	{
		obj->m_experienceTracker = newInstance(ExperienceTracker)( obj );
		obj->m_experienceTracker->setVeterancyLevel( owner->getProductionVeterancyLevel( tt->getName() ) );
	}
	for (BehaviorModule **m = obj->m_behaviors; *m; ++m)
		createdModule( *m );
	createdModules();

	obj->m_isSelectable = tt->isKindOf( KINDOF_SELECTABLE );
	obj->m_healthBoxOffset.zero();
	obj->m_soleHealingBenefactorID = INVALID_ID;
	obj->m_soleHealingBenefactorExpirationFrame = 0;
	obj->m_modulesReady = true;
	TheRadar->addObject( obj );
	TheGameLogic->registerObject( obj );
	obj->m_safeOcclusionFrame = TheGameLogic->getFrame() + tt->getOcclusionDelay();
	TheGameLogic->sendObjectCreated( obj );
	created();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::looksWhenMade()
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_FIRST_WAKE_OLD") );
}

//-------------------------------------------------------------------------------------------------
/// (CustomSageEngine) how its AI feels about others, and what it shoots first: its team's
void RA3ObjectExtension::moodOfTeam(Team *team)
{
	AIUpdateInterface *ai = m_object->getAIUpdateInterface();
	const TeamPrototype *kind = team ? team->getPrototype() : nullptr;
	if (ai == nullptr || kind == nullptr || kind->getTemplateInfo() == nullptr)
		return;
	ai->setAttitude( kind->getTemplateInfo()->m_initialTeamAttitude );
	if (kind->getAttackPriorityName().isEmpty())
		return;
	const AttackPriorityInfo *first = TheScriptEngine->getAttackInfo( kind->getAttackPriorityName() );
	if (first && first->getName().isNotEmpty())
		ai->setAttackInfo( first );
}

//-------------------------------------------------------------------------------------------------
static Bool isCountedByScripts(const Object *obj)
{
	return !obj->isKindOf( KINDOF_PROJECTILE ) && !obj->isKindOf( KINDOF_INERT );
}

//-------------------------------------------------------------------------------------------------
/** (79DCC0, E1) after its modules' onCreate: its owner's upgrades, the difficulty's bonus once, the handicap (initStarted), the scripts look
	* at the areas again unless it is a PROJECTILE or INERT, its weapons. No battle plans, no academy: Red Alert 3 has neither */
void RA3ObjectExtension::initialize()
{
	Object *obj = m_object;
	for (Byte &shown : obj->m_lastWeaponCondition)
		shown = WSF_INVALID;
	obj->updateUpgradeModules();
	if (obj->getControllingPlayer() && !obj->getReceivingDifficultyBonus() && TheScriptEngine->getObjectsShouldReceiveDifficultyBonus())
		obj->setReceivingDifficultyBonus( TRUE );
	initStarted();

	for (BehaviorModule **m = obj->m_behaviors; *m; ++m)
		if (const SpecialPowerModuleInterface *power = (*m)->getSpecialPower())
			if (const SpecialPowerTemplate *kind = power->getSpecialPowerTemplate())
				SET_SPECIALPOWERMASK( obj->m_specialPowerBits, kind->getSpecialPowerType() );
	if (isCountedByScripts( obj ))
	{
		TheScriptEngine->notifyOfObjectCreationOrDestruction();
		TheGameLogic->updateObjectsChangedTriggerAreas();
	}
	obj->m_weaponSet->updateWeaponSet( obj );
	initDone();
}

//-------------------------------------------------------------------------------------------------
/** (7AE280, 78DBB0, E1) a player who is out of the game gets nothing: it is nobody's and in no team, and no module hears of it. (Ours has the
	* neutral player's default team for those who ask, but is not one of its members) */
void RA3ObjectExtension::outOfGame()
{
	Object *obj = m_object;
	Team *before = m_inNoTeam ? nullptr : obj->m_team;
	RA3ParkingPlaceBehavior::changesHands( obj, before ? before->getControllingPlayer() : nullptr, nullptr );
	const Bool listed = leaveTeam();
	m_inNoTeam = TRUE;
	obj->m_team = ThePlayerList->getNeutralPlayer()->getDefaultTeam();
	if (Drawable *draw = obj->getDrawable())
		draw->changedTeam();
	if (listed && obj->m_radarData)
	{
		TheRadar->removeObject( obj );
		TheRadar->addObject( obj );
	}
	if (before && before->getControllingPlayer() != obj->m_team->getControllingPlayer())
		TheInGameUI->objectChangedTeam( obj, before->getControllingPlayer()->getPlayerIndex(), obj->m_team->getControllingPlayer()->getPlayerIndex() );
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, E1) it dies while it is being built: BUILD_BEING_CANCELED, and it shows no building any more.
	* CSE_RA3_DIE_UNBUILT_OLD=1: neither */
void RA3ObjectExtension::giveUpBuilding()
{
	const Drawable *draw = m_object->getDrawable();
	if (draw == nullptr || !draw->getModelConditionFlags().test( MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED ) ||
			!isNew( CSE_LOGIC_ENV("CSE_RA3_DIE_UNBUILT_OLD") ))
		return;
	RA3WeaponStatuses::set( m_object, "BUILD_BEING_CANCELED", TRUE );
	m_object->clearModelConditionState( MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED );
}

//-------------------------------------------------------------------------------------------------
/** (7451D0, E1) destroyed: out of what holds it, its power back (6FC720), then each module may clean up. It sees until it is gone, later in
	* the frame (6FC9D0: unmake). CSE_RA3_DESTROY_ORDER_OLD=1: the modules first, then its sight is taken, its power as it is gone. The cells it goes
	* to and stands on are free at once (69D5F0, 69D610). CSE_RA3_DESTROY_CLAIM_OLD=1: as it is gone */
void RA3ObjectExtension::destroyed()
{
	Object *obj = m_object;
	CC3KWBodyFilterExtensions::onCaptureTargetInvalidated( obj );
	CC3KWBodyFilterExtensions::onCaptorInvalidated( obj );
	// (4EE150 -> 727890, E1) dead from now on, whatever took it away. CSE_RA3_DESTROY_DEAD_OLD=1: only if it died
	if (!obj->isEffectivelyDead() && isNew( CSE_LOGIC_ENV("CSE_RA3_DESTROY_DEAD_OLD") ))
		setDead( TRUE );
	if (Object *holder = obj->m_containedBy)
		if (holder->getContain())
			if (ContainModuleInterface *contain = holder->findContainingModule( obj ))
				contain->removeFromContain( obj );
	const Bool powerFirst = isNew( CSE_LOGIC_ENV("CSE_RA3_DESTROY_ORDER_OLD") );
	if (powerFirst && obj->getControllingPlayer())
		obj->friend_adjustPowerForPlayer( FALSE );
	if (obj->getAIUpdateInterface() != nullptr && isNew( CSE_LOGIC_ENV("CSE_RA3_DESTROY_CLAIM_OLD") ))
	{
		TheAI->pathfinder()->removeGoal( obj );
		TheAI->pathfinder()->removePos( obj );
	}
	for (BehaviorModule **m = obj->m_behaviors; *m; ++m)
		(*m)->onDelete();
	if (!powerFirst)
		obj->handlePartitionCellMaintenance();
	removed();
}

//-------------------------------------------------------------------------------------------------
/** (7C2700, 6FC9D0, E1) it is gone, at the end of the frame it was destroyed in: the scripts look again, its drawable goes, it sees no more; its
	* modules, then its team: what a module gives back as it goes (the power of its modifiers) goes to its player.
	* CSE_RA3_TEAM_LAST_OLD=1: its team before its modules */
void RA3ObjectExtension::unmake()
{
	Object *obj = m_object;
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_DESTROY_ORDER_OLD") ))
		lookAgain();		// (destroyed: what it saw is taken back)
	TheAI->pathfinder()->removeObjectFromPathfindMap( obj );
	if (isCountedByScripts( obj ))
	{
		TheGameLogic->updateObjectsChangedTriggerAreas();
		TheScriptEngine->notifyOfObjectCreationOrDestruction();
	}
	if (obj->m_radarData)
		TheRadar->removeObject( obj );
	TheGameLogic->sendObjectDestroyed( obj );
	const Bool teamLast = isNew( CSE_LOGIC_ENV("CSE_RA3_TEAM_LAST_OLD") );
	if (!teamLast)
		obj->setTeam( nullptr );
	if (obj->m_partitionData)
		ThePartitionManager->unRegisterObject( obj );
	obj->leaveGroup();

	obj->m_ai = nullptr;
	obj->m_physics = nullptr;
	for (BehaviorModule **m = obj->m_behaviors; *m; ++m)
	{
		deleteInstance( *m );
		*m = nullptr;		// (another's end may still look for one)
	}
	if (teamLast)
	{
		obj->m_body = nullptr;
		obj->m_contain = nullptr;
		obj->m_contains.clear();
		obj->m_stealth = nullptr;
		obj->setTeam( nullptr );
	}
	delete [] obj->m_behaviors;
	obj->m_behaviors = nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (6E8CA0, 745030, E1) in a container: entered has its statuses; it looks no more unless the container lets it */
void RA3ObjectExtension::contained(Object *container)
{
	Object *obj = m_object;
	if (!entered( container ))
	{
		const ContainModuleInterface *holder = container ? container->findContainingModule( obj ) : nullptr;
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNSELECTABLE ) );
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ), holder && holder->isEnclosingContainerFor( obj ) );
	}
	RA3ToggleAbilityUpdate::entered( obj );
	obj->m_containedBy = container;
	obj->m_containedByFrame = TheGameLogic->getFrame();
	obj->handlePartitionCellMaintenance();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::uncontained(Object *container)
{
	Object *obj = m_object;
	left( container );
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE ) );
	obj->m_containedBy = nullptr;
	obj->m_containedByFrame = 0;
	obj->handlePartitionCellMaintenance();
}

//-------------------------------------------------------------------------------------------------
/** (7AE280, E1) into a team, whose name it keeps; that of a player who is out of the game: outOfGame. CSE_RA3_OUT_OF_GAME_OLD=1: into the
	* neutral player's default team */
void RA3ObjectExtension::joinTeam(Team *team)
{
	if (team && !team->getControllingPlayer()->isPlayerActive())
	{
		if (isNew( CSE_LOGIC_ENV("CSE_RA3_OUT_OF_GAME_OLD") ))
		{
			outOfGame();
			m_object->m_originalTeamName.clear();
			return;
		}
		team = ThePlayerList->getNeutralPlayer()->getDefaultTeam();
	}
	if (team != m_object->m_team || m_inNoTeam)
		changeTeam( team, FALSE );
	m_object->m_originalTeamName = m_object->m_team ? m_object->m_team->getName() : AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/** (6FB8D0, E1) nobody with no other one, or with no team; a defector nobody has found out: NEUTRAL to it, an ally as it sees him; else the
	* teams'. Not here: a model condition EMOTION_DISSIDENT on either is an enemy: nothing sets it (362, only ever cleared) */
Relationship RA3ObjectExtension::relationshipTo(const Object *other, const Team *ownTeam, const Team *otherTeam) const
{
	if (other == nullptr || ownTeam == nullptr || m_object->getIsUndetectedDefector())
		return NEUTRAL;
	return other->getIsUndetectedDefector() ? ALLIES : ownTeam->getRelationship( otherTeam );
}

//-------------------------------------------------------------------------------------------------
/** (75CC80, E1) a script's flag: another sight; DISABLED disables it for as long as the flag is on; UNPOWERED, on or off, switches its power as its
	* player would (850350): off when it was on, on when it was off. CSE_RA3_SCRIPT_POWER_OLD=1: UNPOWERED disables it too */
void RA3ObjectExtension::setScriptFlag(ObjectScriptStatusBit flag, Bool on)
{
	Object *obj = m_object;
	const UnsignedInt before = obj->m_scriptStatus;
	const UnsignedInt now = on ? before | flag : before & ~flag;
	obj->m_scriptStatus = now;

	const struct { UnsignedInt flag; DisabledType type; } disables[] = {
		{ OBJECT_STATUS_SCRIPT_DISABLED, DISABLED_SCRIPT_DISABLED }, { OBJECT_STATUS_SCRIPT_UNPOWERED, DISABLED_SCRIPT_UNDERPOWERED } };
	for (const auto &d : disables)
	{
		if (((before ^ now) & d.flag) == 0)
			continue;
		if (obj->m_partitionData)
			obj->m_partitionData->makeDirty( true );
		if (d.flag == OBJECT_STATUS_SCRIPT_UNPOWERED && isNew( CSE_LOGIC_ENV("CSE_RA3_SCRIPT_POWER_OLD") ))
		{
			if (obj->getControllingPlayer())
				RA3Player::switchPowerOf( obj );
			continue;
		}
		if (now & d.flag)
			obj->setDisabledUntil( d.type, FOREVER );
		else
			obj->clearDisabled( d.type );
	}
}

//-------------------------------------------------------------------------------------------------
/** (79EA50, 78E360, E1) at once; but for one whose own AI is being updated it is kept with a delay of 1, and so carried out as the frame after
	* the next starts: the delay goes down by 1 as each frame starts, and it is due below 0. Till then the unit goes on. The first of several
	* counts, the others would find it dead. CSE_RA3_KILL_QUEUE_OLD=1: always at once */
void RA3ObjectExtension::killNow(DamageType type, DeathType death)
{
	if (!m_aiUpdating || !isNew( CSE_LOGIC_ENV("CSE_RA3_KILL_QUEUE_OLD") ))
	{
		hitToDeath( type, death );
		return;
	}
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_HIT_KEPT_OLD") ))
	{
		hitToDeath( type, death );		// (a hit as any other: keepsHit)
		return;
	}
	if (m_killKept)
		return;
	m_killKept = TRUE;
	m_keptDamageType = (Int)type;
	m_keptDeathType = (Int)death;
	m_keptFrame = TheGameLogic->getFrame() + 1;
	m_keptOrder = TheRA3WeaponStore ? TheRA3WeaponStore->ra3TakeOrder() : 1;
}

//-------------------------------------------------------------------------------------------------
/** (the same steps before every hit: 79EA10, 79EA50, 7A1730, 7A5810, 7A7310, 7A8DD0, 7AA890, 7ABDF0, 7AC690, 7AD680, 7AD830, 7ADDB0; E1) one that is
	* UPDATING_AI (75: on in 7D9F10, off as that ends) is not hit now: the hit is put at the end of what waits for it, with a delay of 1. Asked of
	* the one that is hit, not of who hits. Till then nothing of it has happened: no damage, no death, no score. Hits of 7D4740 and 7D8FA0 do not
	* ask; neither can come from its own AI's update */
Bool RA3ObjectExtension::keepsHit(const DamageInfo *damageInfo)
{
	if (!m_aiUpdating || !isNew( CSE_LOGIC_ENV("CSE_RA3_KILL_QUEUE_OLD") ) || !isNew( CSE_LOGIC_ENV("CSE_RA3_HIT_KEPT_OLD") ))
		return FALSE;
	KeptHit kept;
	kept.hit = *damageInfo;
	kept.weapon = RA3DamageWeaponScope::current();
	kept.fired = RA3DamageWeaponScope::firedOf( damageInfo );
	kept.frame = TheGameLogic->getFrame() + 1;
	kept.order = TheRA3WeaponStore ? TheRA3WeaponStore->ra3TakeOrder() : 1;
	m_keptHits.push_back( kept );
	static const Bool log = getenv("CSE_RA3_HITKEPT_LOG") != nullptr && getenv("CSE_RA3_HITKEPT_LOG")[0] == '1';
	if (log)
		fprintf( stderr, "[hitkept] f%u %u %s: %.1f of type %d, death %d, from %u%s\n", TheGameLogic->getFrame(), (unsigned)m_object->getID(),
			m_object->getTemplate()->getName().str(), damageInfo->in.m_amount, (int)damageInfo->in.m_damageType, (int)damageInfo->in.m_deathType,
			(unsigned)damageInfo->in.m_sourceID, damageInfo->in.m_kill ? ", kills" : "" );
	return TRUE;
}

/*static*/ void RA3ObjectExtension::dueHits(const Object *obj, UnsignedInt now, std::vector<UnsignedInt> &orders)
{
	if (const RA3ObjectExtension *of = get( obj ))
	{
		for (const KeptHit &kept : of->m_keptHits)
			if (now > kept.frame)
				orders.push_back( kept.order );
		for (const Shock &shock : of->m_keptShocks)
			if (now > shock.frame)
				orders.push_back( shock.order );
	}
}

/*static*/ Bool RA3ObjectExtension::keepsShock(Object *obj, const Shock &shock)
{
	RA3ObjectExtension *of = get( obj );
	if (of == nullptr || !of->m_aiUpdating || !isNew( CSE_LOGIC_ENV("CSE_RA3_KILL_QUEUE_OLD") ) || !isNew( CSE_LOGIC_ENV("CSE_RA3_HIT_KEPT_OLD") ) ||
		!isNew( CSE_LOGIC_ENV("CSE_RA3_SHOCK_KEPT_OLD") ))
		return FALSE;
	Shock kept = shock;
	kept.frame = TheGameLogic->getFrame() + 1;
	kept.order = TheRA3WeaponStore ? TheRA3WeaponStore->ra3TakeOrder() : 1;
	of->m_keptShocks.push_back( kept );
	return TRUE;
}

/// (78E360, E1) a dead one's does nothing to it (but Uprising's scripts hear of it, 7E1AF0 -> 7E1A60, E2), but a push throws the dead too
/*static*/ void RA3ObjectExtension::deliverKeptHit(Object *obj, UnsignedInt order)
{
	RA3ObjectExtension *of = get( obj );
	if (of == nullptr)
		return;
	for (size_t i = 0; i < of->m_keptShocks.size(); ++i)
	{
		if (of->m_keptShocks[i].order != order)
			continue;
		const Shock shock = of->m_keptShocks[i];
		of->m_keptShocks.erase( of->m_keptShocks.begin() + i );
		if (!obj->isDestroyed())
			RA3MetaImpactNugget::pushBy( obj, shock );
		return;
	}
	for (size_t i = 0; i < of->m_keptHits.size(); ++i)
	{
		if (of->m_keptHits[i].order != order)
			continue;
		KeptHit kept = of->m_keptHits[i];
		of->m_keptHits.erase( of->m_keptHits.begin() + i );
		const Bool told = deadAskNothing() && isNew( CSE_LOGIC_ENV("CSE_RA3_HIT_TOLD_OLD") );
		if (obj->isDestroyed() || (obj->isEffectivelyDead() && !told))
			return;
		const RA3DamageWeaponScope by( kept.weapon, kept.fired, &kept.hit );
		of->attemptDamage( &kept.hit );
		return;
	}
}

/*static*/ void RA3ObjectExtension::deliverKeptHits(Object *obj, UnsignedInt now)
{
	std::vector<UnsignedInt> orders;
	dueHits( obj, now, orders );
	for (UnsignedInt order : orders)
		deliverKeptHit( obj, order );
}

/// a hit's own save leaves out what Red Alert 3 added to it
void RA3ObjectExtension::xferKeptHits(Xfer *xfer)
{
	Int count = (Int)m_keptHits.size();
	xfer->xferInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_keptHits.clear();
		m_keptHits.resize( count );
	}
	for (KeptHit &kept : m_keptHits)
	{
		xfer->xferUnsignedInt( &kept.frame );
		xfer->xferUnsignedInt( &kept.order );
		xfer->xferSnapshot( &kept.hit );
		xfer->xferBool( &kept.hit.in.m_underAttackSilent );
		xfer->xferAsciiString( &kept.hit.in.m_underAttackEva );
		xfer->xferInt( &kept.hit.in.m_subType );
		AsciiString weapon;
		if (xfer->getXferMode() == XFER_SAVE && kept.weapon != nullptr)
			weapon = kept.weapon->getName();
		xfer->xferAsciiString( &weapon );
		if (xfer->getXferMode() == XFER_LOAD)
			kept.weapon = weapon.isNotEmpty() ? TheWeaponStore->findWeaponTemplate( weapon ) : nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ UnsignedInt RA3ObjectExtension::dueKill(const Object *obj, UnsignedInt now)
{
	const RA3ObjectExtension *of = get( obj );
	return of != nullptr && of->m_killKept && now > of->m_keptFrame ? max( of->m_keptOrder, (UnsignedInt)1 ) : 0;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::deliverKeptKill(Object *obj, UnsignedInt now)
{
	if (dueKill( obj, now ) == 0)
		return;
	RA3ObjectExtension *of = get( obj );
	of->m_killKept = FALSE;
	if (!obj->isEffectivelyDead() && !obj->isDestroyed())
		of->hitToDeath( (DamageType)of->m_keptDamageType, (DeathType)of->m_keptDeathType );
}

//-------------------------------------------------------------------------------------------------
/** (7AE230, E1) TEMPORARILY_DEFECTED and in the neutral player's default team, but it keeps the name of its own; once only.
	* CSE_RA3_UNMANNED_TEAM_OLD=1: in that team for good */
/*static*/ void RA3ObjectExtension::nobodyDrives(Object *obj)
{
	Team *nobodys = ThePlayerList->getNeutralPlayer()->getDefaultTeam();
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_UNMANNED_TEAM_OLD") ))
		obj->setTeam( nobodys );
	else if (!RA3WeaponStatuses::isOn( obj, "TEMPORARILY_DEFECTED" ) && obj->getTeam() != nobodys)
	{
		RA3WeaponStatuses::set( obj, "TEMPORARILY_DEFECTED", TRUE );
		obj->setTemporaryTeam( nobodys );
	}
}

//-------------------------------------------------------------------------------------------------
/// (7B78D0's end, E1) after it has gone over to the new one's player and is UNMANNED no more
/*static*/ void RA3ObjectExtension::drivenAgain(Object *obj)
{
	if (isNew( CSE_LOGIC_ENV("CSE_RA3_UNMANNED_TEAM_OLD") ))
		RA3WeaponStatuses::set( obj, "TEMPORARILY_DEFECTED", FALSE );
}

//-------------------------------------------------------------------------------------------------
/// (79EA50, 4D6FD0) a hit as large as its greatest health, from nobody, that kills whatever it is hurt by
void RA3ObjectExtension::hitToDeath(DamageType type, DeathType death)
{
	DamageInfo hit;
	hit.in.m_damageType = type;
	hit.in.m_deathType = death;
	hit.in.m_sourceID = INVALID_ID;
	hit.in.m_amount = m_object->getBodyModule()->getMaxHealth();
	hit.in.m_kill = TRUE;
	attemptDamage( &hit );
}

//-------------------------------------------------------------------------------------------------
/** (764E20, E1: the body does the healing) */
void RA3ObjectExtension::heal(Real amount, const Object *source)
{
	BodyModuleInterface *body = m_object->getBodyModule();
	if (body == nullptr)
		return;
	DamageInfo healing;
	healing.in.m_damageType = DAMAGE_HEALING;
	healing.in.m_deathType = DEATH_NONE;
	healing.in.m_sourceID = source ? source->getID() : INVALID_ID;
	healing.in.m_amount = amount;
	body->attemptHealing( &healing );
}

//-------------------------------------------------------------------------------------------------
/** (6DD870, E1) onto another layer: off the cells of the old one, onto those of the new */
void RA3ObjectExtension::changeLayer(PathfindLayerEnum layer)
{
	if (layer == m_object->m_layer)
		return;
	if (!RA3PathGrid::layerKeepsClaim())
		TheAI->pathfinder()->removePos( m_object );
	m_object->m_layer = layer;
	TheAI->pathfinder()->updatePos( m_object, m_object->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/** (77DE00 -> 989760, E1) a building becomes a ruin, or is whole again: its shapes stay, each with that height.
	* CSE_RA3_SHAPES_HEIGHT_OLD=1: only the first of them is left */
Bool RA3ObjectExtension::changeHeight(Real height)
{
	if (!isNew( CSE_LOGIC_ENV("CSE_RA3_SHAPES_HEIGHT_OLD") ))
		return FALSE;
	m_object->m_geometryInfo = RA3GeometryInfo::withHeight( m_object->m_geometryInfo, height );
	return TRUE;
}

void RA3ObjectExtension::relinkShapes(const GeometryInfo &made)
{
	RA3GeometryInfo::relink( m_object->m_geometryInfo, made );
}

//-------------------------------------------------------------------------------------------------
/** (83C4A0, E1) the data's; with none there: a structure's for what can be garrisoned or CAPTURABLE. The original's COMMANDO priority of a
	* COMMANDO unit has no counterpart in our list */
RadarPriorityType RA3ObjectExtension::radarPriority() const
{
	const RadarPriorityType byData = m_object->getTemplate()->getDefaultRadarPriority();
	if (byData != RADAR_PRIORITY_INVALID)
		return byData;
	const ContainModuleInterface *contain = m_object->getContain();
	return (contain && contain->isGarrisonable()) || m_object->isKindOf( KINDOF_CAPTURABLE ) ? RADAR_PRIORITY_STRUCTURE : RADAR_PRIORITY_INVALID;
}

//-------------------------------------------------------------------------------------------------
/** (717410, E1) not IMMOBILE, not disabled. Two more in it change nothing: disabled by TEMPORARILY_BUSY alone it may move (we have no such
	* disable), a DEPLOYED SIEGE_TOWER may not (no object is one). It is the gate of an order to go somewhere, not of going */
Bool RA3ObjectExtension::isMobile() const
{
	return !m_object->isKindOf( KINDOF_IMMOBILE ) && (!m_object->isDisabled() || canMoveWhenDisabled());
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, 7191D0, E1) dead: off the radar, counted no more, its power gone (deadChanged). Not here: 727890 also tells the scripts that the
	* objects have changed (5571C0, GameLogic+412); Red Alert 3's conditions keep no count here, each is worked out when asked */
void RA3ObjectExtension::setDead(Bool dead)
{
	Object *obj = m_object;
	const Bool was = obj->isEffectivelyDead();
	if (dead)
	{
		BitSet( obj->m_privateStatus, Object::EFFECTIVELY_DEAD );
		if (obj->m_radarData)
			TheRadar->removeObject( obj );
		removed();
	}
	else
	{
		BitClear( obj->m_privateStatus, Object::EFFECTIVELY_DEAD );
		if (was && RA3CompositeStructureInfoModule::compositeHuskOn())
		{
			if (TheRadar != nullptr)
				TheRadar->addObject( obj );
			RA3GlobalSettings1C::onObjectAdded( obj );
			obj->handlePartitionCellMaintenance();
		}
	}
	if (was != dead)
		deadChanged();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::resurrectHusk(Object *obj, Int initialHealthPercent)
{
	if (obj == nullptr)
		return;
#if defined(RTS_DEBUG)
	obj->m_hasDiedAlready = false;
#endif
	if (RA3ObjectExtension *ext = get(obj))
		ext->m_scored = FALSE;

	ModelConditionFlags clearMc, setMc;
	clearMc.set(MODELCONDITION_DYING);
	clearMc.set(MODELCONDITION_DYING_WASMOVING);
	clearMc.set(MODELCONDITION_COLLAPSING);
	clearMc.set(MODELCONDITION_RUBBLE);
	clearMc.set(MODELCONDITION_POST_RUBBLE);
	clearMc.set(MODELCONDITION_POST_COLLAPSE);
	obj->clearAndSetModelConditionFlags(clearMc, setMc);

	if (BodyModuleInterface *body = obj->getBodyModule())
	{
		if (initialHealthPercent > 0)
			body->setInitialHealth(initialHealthPercent);
		else
			body->internalChangeHealth(1.0f - body->getHealth());
	}

	if (TheGameLogic != nullptr)
	{
		const UnsignedInt wakeAt = TheGameLogic->getFrame() + 1;
		static const NameKeyType slavedKey = NAMEKEY("RA3SlavedUpdate");
		static const NameKeyType spawnedKey = NAMEKEY("RA3SpawnedSlaveUpdate");
		static const NameKeyType weaponSetKey = NAMEKEY("RA3WeaponSetUpdate");
		for (BehaviorModule **m = obj->m_behaviors; m != nullptr && *m != nullptr; ++m)
		{
			UpdateModule *u = static_cast<UpdateModule *>((*m)->getUpdate());
			if (u == nullptr)
				continue;
			const NameKeyType k = (*m)->getModuleNameKey();
			if ((*m)->getAIUpdateInterface() != nullptr || k == slavedKey || k == spawnedKey || k == weaponSetKey)
				TheGameLogic->friend_awakenUpdateModule(obj, u, wakeAt);
		}
	}
	if (AIUpdateInterface *ai = obj->getAI())
		ai->wakeUpAndAttemptToTarget();
}

//-------------------------------------------------------------------------------------------------
/** (745A50, 745E10, E1) the countdowns of all its powers stop, or go on */
void RA3ObjectExtension::pauseAllPowers(Bool pause)
{
	for (BehaviorModule **m = m_object->m_behaviors; *m; ++m)
		if (!pausePower( *m, pause ))
			if (SpecialPowerModuleInterface *power = (*m)->getSpecialPower())
				power->pauseCountdown( pause );
}

//-------------------------------------------------------------------------------------------------
/** (6FD190, E1) none when the other one has NO_COLLISIONS: the one told first may have got it by that. Else each collide module, until one of
	* them (or something before) gives it to this one. (Command & Conquer 3 asks only this one.) CSE_RA3_COLLIDE_OTHER_OLD=1: as there */
void RA3ObjectExtension::collide(Object *other, const Coord3D *at, const Coord3D *normal)
{
	if (other != nullptr && other->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) && isNew( CSE_LOGIC_ENV("CSE_RA3_COLLIDE_OTHER_OLD") ))
		return;
	collided( other );
	for (BehaviorModule **m = m_object->m_behaviors; *m; ++m)
		if (CollideModuleInterface *module = (*m)->getCollide())
		{
			if (m_object->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ))
				return;
			module->onCollide( other, at, normal );
		}
}

//-------------------------------------------------------------------------------------------------
/** (7E2A90, E1) over the ground, or over its bridge; over the water where there is some (getSurfaceHeight). 1.12 has the other height as well, over
	* the ground alone, the sea's bed under a ship (7DF6D0 -> 6FC130 -> 5C6500). Of those who ask that one 7C4790 has it (RA3SlowDeathBehavior); 786C80
	* and 727E90 come to it only for what flies (its locomotor's AIR: 786CE7, 786F22, E2), 83A470 only for an AIRCRAFT; no data limits a warhead by
	* it (7146E0, 7262D0, 7BE800). OPEN: a crate on the sea (6E6D30), and one that goes into what is itself aboard something (830760, 830970) */
Real RA3ObjectExtension::heightAboveSurface() const
{
	const Coord3D &at = *m_object->getPosition();
	return at.z - getSurfaceHeight( TheTerrainLogic->getLayerHeight( at.x, at.y, m_object->getLayer() ) );
}

//-------------------------------------------------------------------------------------------------
/** (78E670, E1) at another whole foot: which areas of the map it has left and come into since. Not for a PROJECTILE nor an INERT one. What it
	* entered or left in an earlier frame is forgotten first; it can be in getMostTriggerAreas at once, and no more are noted */
void RA3ObjectExtension::takeTriggerAreas( const Object *was, Object *now )
{
	if (!isCountedByScripts( was ) || !isCountedByScripts( now ))
		return;
	std::copy( std::begin( was->m_triggerInfo ), std::end( was->m_triggerInfo ), std::begin( now->m_triggerInfo ) );
	now->m_numTriggerAreasActive = was->m_numTriggerAreasActive;
	now->m_enteredOrExitedFrame = was->m_enteredOrExitedFrame;
	now->m_iPos = was->m_iPos;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::noteTriggerAreas()
{
	Object *obj = m_object;
	if (!isCountedByScripts( obj ))
		return;
	ICoord3D now;
	now.x = REAL_TO_INT( obj->getPosition()->x );
	now.y = REAL_TO_INT( obj->getPosition()->y );
	now.z = 0;
	if (now.x == obj->m_iPos.x && now.y == obj->m_iPos.y)
		return;

	if (!obj->isKindOf( KINDOF_IMMOBILE ) && (obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )))
		TheGameClient->notifyTerrainObjectMoved( obj );
	if (obj->getAIUpdateInterface())
	{
		const RA3PathClaim *claim = RA3PathGrid::posClaimOf( obj );
		const RA3PathClaim before = claim != nullptr ? *claim : RA3PathClaim();
		TheAI->pathfinder()->updatePos( obj, obj->getPosition() );
		claim = RA3PathGrid::posClaimOf( obj );
		if (claim != nullptr && claim->isSet() && (claim->x != before.x || claim->y != before.y || claim->dir != before.dir || claim->layer != before.layer))
			RA3MeleeTouch::noteMoved( obj );		// (6B1C90, 4EDE70, E1)
	}

	const UnsignedInt frame = TheGameLogic->getFrame();
	if (obj->m_enteredOrExitedFrame != 0 && obj->m_enteredOrExitedFrame != frame)
		obj->updateTriggerAreaFlags();
	const auto changed = [obj, frame]()
	{
		obj->m_enteredOrExitedFrame = frame;
		if (obj->m_team)
			obj->m_team->setEnteredExited();
		TheGameLogic->updateObjectsChangedTriggerAreas();
	};

	for (Int i = 0; i < obj->m_numTriggerAreasActive; ++i)
	{
		TTriggerInfo &area = obj->m_triggerInfo[i];
		// (where it was, as in the original: seen to be out a foot late)
		if (area.pTrigger->pointInTrigger( obj->m_iPos ))
			continue;
		area.isInside = false;
		area.exited = true;
		changed();
	}
	obj->m_iPos = now;

	const Int knownBefore = obj->m_numTriggerAreasActive;
	for (const PolygonTrigger *trigger = PolygonTrigger::getFirstPolygonTrigger(); trigger; trigger = trigger->getNext())
	{
		Bool known = FALSE;
		for (Int i = 0; i < knownBefore && !known; ++i)
			known = obj->m_triggerInfo[i].pTrigger == trigger;
		if (known || obj->m_numTriggerAreasActive >= getMostTriggerAreas() || !trigger->pointInTrigger( obj->m_iPos ))
			continue;
		TTriggerInfo &area = obj->m_triggerInfo[obj->m_numTriggerAreasActive++];
		area.pTrigger = trigger;
		area.isInside = true;
		area.entered = true;
		area.exited = false;
		changed();
	}
}

//-------------------------------------------------------------------------------------------------
/** (79BDE0, E1, read by the weapons' package) a shot of the weapon in hand, when it is ready: at the one that draws the shot to itself, if any.
	* A clip emptied frees its choice of weapon; a defector who fires at somebody is found out, one who fires at a place is not.
	* CSE_RA3_GROUND_SHOT_HIDDEN_OLD=1: either way */
void RA3ObjectExtension::fireInHand(Object *target, const Coord3D *at, Bool noRange)
{
	Object *obj = m_object;
	Object *drawn = target ? redirectShot( target ) : nullptr;
	if (drawn)
		target = drawn;
	Weapon *weapon = obj->m_weaponSet->getCurWeapon();
	if (weapon == nullptr || weapon->getStatus() != READY_TO_FIRE || (target == nullptr && at == nullptr))
		return;
	const Bool emptied = target ? fireWeapon( weapon, target, drawn != nullptr, noRange ) : fireWeapon( weapon, at, noRange );
	obj->notifyFiringTrackerShotFired( weapon, target ? target->getID() : INVALID_ID );
	if (emptied && RA3WeaponSet::ra3HasLocks())		// (79BDE0, E1: no such step)
		obj->releaseWeaponLock( LOCKED_TEMPORARILY );
	if (target != nullptr || !isNew( CSE_LOGIC_ENV("CSE_RA3_GROUND_SHOT_HIDDEN_OLD") ))
		obj->friend_setUndetectedDefector( FALSE );
}

//-------------------------------------------------------------------------------------------------
/** (78EC20, E1) each property only when the map has it: its name, health, level, stance, whether it may be recruited and selected, how near is near
	* enough, the scripts' flags, asleep, how far it sees, its upgrades, then how it is drawn. objectVeterancy, objectAggressiveness and
	* objectGrantUpgrade are only names in 1.12 (CB07D8, CB07A0, CB0820: nothing refers to them, E2), and no map of its or Uprising's has one: the
	* other games' */
void RA3ObjectExtension::applyMapProperties(Dict *properties)
{
	Object *obj = m_object;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	BodyModuleInterface *body = obj->getBodyModule();
	Bool has;
	const Bool others = !Sage::isRedAlert3Family();

	const AsciiString name = properties->getAsciiString( TheKey_objectName, &has );
	if (has)
		obj->setName( name );
	const Int most = properties->getInt( TheKey_objectMaxHPs, &has );
	if (has && most >= 0 && body)
		body->setMaxHealth( most );
	const Int health = properties->getInt( TheKey_objectInitialHealth, &has );
	if (has && body)
		body->setInitialHealth( health );
	const Int level = properties->getInt( TheKey_objectVeterancy, &has );
	if (has && others && obj->m_experienceTracker && obj->m_experienceTracker->isTrainable())
		obj->m_experienceTracker->setVeterancyLevel( (VeterancyLevel)level );
	const Int mood = properties->getInt( TheKey_objectAggressiveness, &has );
	if (has && others && ai)
		ai->setAttitude( (AttitudeType)mood );
	applyMapStance( properties );
	const Bool recruitable = properties->getBool( TheKey_objectRecruitableAI, &has );
	if (has)
	{
		if (ai)
			ai->setIsRecruitable( recruitable );
		applyMapRecruitable( recruitable );
	}
	const Bool selectable = properties->getBool( TheKey_objectSelectable, &has );
	if (has && selectable != obj->isSelectable())
		obj->setSelectable( selectable );
	const Real closeEnough = properties->getReal( TheKey_objectStoppingDistance, &has );
	if (has && closeEnough >= 0.5f && ai && ai->hasCurLocomotor())
		ai->setCurLocomotorCloseEnoughDist( closeEnough );

	const Bool enabled = properties->getBool( TheKey_objectEnabled, &has );
	if (has)
		setScriptFlag( OBJECT_STATUS_SCRIPT_DISABLED, !enabled );
	// (722700, E1) it takes no orders and does nothing till a script wakes it: six units of Uprising's campaign, eight of arctic_circle_redux.
	// CSE_RA3_MAP_SLEEP_OLD=1: not read
	const Bool asleep = properties->getBool( NAMEKEY( "objectSleeping" ), &has );
	RA3AIUpdateInterface *const sleeper = has && asleep && ai ? RA3AIUpdateInterface::fromAI( ai ) : nullptr;
	if (sleeper != nullptr && isNew( CSE_LOGIC_ENV("CSE_RA3_MAP_SLEEP_OLD") ))
		sleeper->ra3SetAsleep( TRUE );
	const Bool powered = properties->getBool( TheKey_objectPowered, &has );
	if (has)
		setScriptFlag( OBJECT_STATUS_SCRIPT_UNPOWERED, !powered );
	const Bool indestructible = properties->getBool( TheKey_objectIndestructible, &has );
	if (has && body)
		body->setIndestructible( indestructible );
	const Bool unsellable = properties->getBool( TheKey_objectUnsellable, &has );
	if (has)
		setScriptFlag( OBJECT_STATUS_SCRIPT_UNSELLABLE, unsellable );
	const Bool targetable = properties->getBool( TheKey_objectTargetable, &has );
	if (has)
		setScriptFlag( OBJECT_STATUS_SCRIPT_TARGETABLE, targetable );
	const Int sees = properties->getInt( TheKey_objectVisualRange, &has );
	if (has)
		obj->m_visionRange = (Real)max( sees, 0 );
	// (78EC20: 78EF10, the key at 0xCB0760; 6FCA80: +604 x +600; E1 + E2) how far it sees, times this: eleven of the campaign's maps have it.
	// CSE_RA3_MAP_VISION_MOD_OLD=1: not read
	const Real seesBy = properties->getReal( NAMEKEY( "objectVisionRangeMod" ), &has );
	if (has && isNew( CSE_LOGIC_ENV("CSE_RA3_MAP_VISION_MOD_OLD") ))
		obj->m_visionRange *= max( seesBy, 0.0f );
	const Int clears = properties->getInt( TheKey_objectShroudClearingDistance, &has );
	if (has)
		obj->m_shroudClearingRange = (Real)max( clears, 0 );

	has = others;
	for (Int i = 0; has; ++i)
	{
		AsciiString key;
		key.format( "%s%d", TheNameKeyGenerator->keyToName( TheKey_objectGrantUpgrade ).str(), i );
		const AsciiString upgrade = properties->getAsciiString( NAMEKEY( key ), &has );
		has = has && upgrade.isNotEmpty();
		if (has)
			applyMapUpgrade( upgrade );
	}
	applyMapUpgrades( properties );
	obj->updateDrawableValuesFromMapProperties( obj->getDrawable(), properties );
	const Real scale = RA3DrawableExtension::mapScale( properties );
	if (scale != 1.0f && obj->getDrawable() != nullptr)
		obj->getDrawable()->setInstanceScale( obj->getDrawable()->getInstanceScale() * scale );
}

//-------------------------------------------------------------------------------------------------
/// (CustomSageEngine, the client's) none for what the interface ignores, unless a squad speaks for it, nor for the squad itself
Bool RA3ObjectExtension::getHealthBox(Real &height, Real &width) const
{
	height = width = 0.0f;
	if ((m_object->isKindOf( KINDOF_IGNORED_IN_GUI ) && !isSquadMember()) || isSquad())
		return FALSE;
	const GeometryInfo &shape = m_object->getGeometryInfo();
	const Real size = MAX( 20.0f, MIN( 150.0f, shape.getMajorRadius() + shape.getMinorRadius() ) );
	height = 3.0f;
	width = MAX( 20.0f, size * 2.0f );
	getHealthBoxSize( size, height, width );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (CustomSageEngine) what two machines must agree on; the order and the sizes are what a recorded game was checked with
void RA3ObjectExtension::crcOfObject(Xfer *xfer)
{
	Object *obj = m_object;
	xfer->xferUnsignedByte( &obj->m_privateStatus );
	xfer->xferUser( const_cast<Matrix3D *>(obj->getTransformMatrix()), sizeof(Matrix3D) );
	xfer->xferUser( &obj->m_id, sizeof(obj->m_id) );
#if RETAIL_COMPATIBLE_CRC
	xfer->xferUser( &obj->m_objectUpgradesCompleted, sizeof(Int64) );
#else
	xfer->xferUser( &obj->m_objectUpgradesCompleted, sizeof(obj->m_objectUpgradesCompleted) );
#endif
	crcUpgrades( xfer );
	if (Snapshot *experience = getExperienceSnapshot())
		xfer->xferSnapshot( experience );
	else if (obj->m_experienceTracker)
		xfer->xferSnapshot( obj->m_experienceTracker );
	Real health = obj->getBodyModule()->getHealth();
	xfer->xferUser( &health, sizeof(health) );
	xfer->xferUnsignedInt( &obj->m_weaponBonusCondition );
	Real scalar = obj->getBodyModule()->getDamageScalar();
	xfer->xferUser( &scalar, sizeof(scalar) );
	for (Int slot = 0; slot < obj->m_weaponSet->getSlotCount(); ++slot)
		if (Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)slot ))
			xfer->xferSnapshot( weapon );
}
