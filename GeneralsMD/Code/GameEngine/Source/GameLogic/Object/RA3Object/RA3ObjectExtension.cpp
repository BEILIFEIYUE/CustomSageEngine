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

// FILE: RA3ObjectExtension.cpp ////////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 object has over a Zero Hour one: its state, its steps in Object's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventInfo.h"
#include "Common/BitFlagsIO.h"
#include "Common/BuildAssistant.h"
#include "Common/Dict.h"
#include "Common/DynamicAudioEventInfo.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/ModuleFactory.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/Radar.h"
#include "Common/SageGame.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "GameClient/Anim2D.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/FiringTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AutoHealBehavior.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CountermeasuresBehavior.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/DeletionUpdate.h"
#include "GameLogic/Module/DestroyModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/ObjectDefectionHelper.h"
#include "GameLogic/Module/ObjectRepulsorHelper.h"
#include "GameLogic/Module/ObjectSMCHelper.h"
#include "GameLogic/Module/ObjectWeaponStatusHelper.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/PowerPlantUpdate.h"
#include "GameLogic/Module/PowerPlantUpgrade.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/RA3BombardAreaUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3PowerUpgrade.h"
#include "GameLogic/Module/RA3ReplaceDrawModuleBehavior.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3SquishCollide.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/RA3TechUpgrade.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/Module/RA3WeaponSetUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RadarUpdate.h"
#include "GameLogic/Module/RadarUpgrade.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/StatusDamageHelper.h"
#include "GameLogic/Module/StickyBombUpdate.h"
#include "GameLogic/Module/SubdualDamageHelper.h"
#include "GameLogic/Module/TempWeaponBonusHelper.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Object/RA3CrusherInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <map>
#include <string>

const Bool RA3ObjectExtension::s_registered = (ObjectExtension::setCreator(RA3ObjectExtension::createFor), TRUE);

//-------------------------------------------------------------------------------------------------
/** in a SAGE 2 game every object; in Zero Hour those whose template has SAGE 2 data (an imported object) */
/*static*/ ObjectExtension *RA3ObjectExtension::createFor(Object *obj, const ThingTemplate *tt, Bool always)
{
	if (!always && !(TheGlobalData != nullptr && TheGlobalData->m_ra3Only) && (tt == nullptr || tt->getExtension() == nullptr))
		return nullptr;
	return NEW RA3ObjectExtension(obj);
}

//-------------------------------------------------------------------------------------------------
/*static*/ RA3ObjectExtension &RA3ObjectExtension::make(Object *obj)
{
	return *static_cast<RA3ObjectExtension *>(attach(obj));
}

//-------------------------------------------------------------------------------------------------
RA3ObjectExtension::RA3ObjectExtension(Object *obj)
	: m_object(obj), m_creationFrame(TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0)
{
	m_upgradesCompleted.clear();
	// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS) no weapon state entered
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		m_weaponState[i] = m_weaponStateBefore[i] = 0;
}

//-------------------------------------------------------------------------------------------------
RA3ObjectExtension::~RA3ObjectExtension()
{
	RA3WeaponStatuses::destroyForObject(m_object);
	if (RA3Pathfinder *grid = RA3Pathfinder::get())	// (7C2700 -> 6A0980)
		grid->giveBackWithoutAI( m_object->getID() );
	if (TheRA3DOTManager && m_object->getID() != INVALID_ID)
		TheRA3DOTManager->clearForObject(m_object->getID());
	deleteInstance(m_experienceTracker);
	m_experienceTracker = nullptr;
}

//-------------------------------------------------------------------------------------------------
// the object's making
static Bool ra3MultiContainOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MULTICONTAIN_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (TheGlobalData != nullptr && TheGlobalData->m_ra3Only && !RA3Pathfinder::ra3Rules4Game() &&
	    Sage::currentGame() == Sage::Game::RedAlert3)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::skipsModule(const ModuleData *data) const
{
	// (rules 4, E168 12-06, FIRSTMODULE) the marked first AI module (the Sea-wing's AIUpdate) is made under rules 4 only
	// (AIUpdateInterface::ra3FirstModuleOn); otherwise the object is as before (its JetAIUpdate the only AI module)
	if (data != nullptr && data->isAdditionalAiModuleData() && !RA3AIUpdateInterface::ra3FirstModuleOn())
		return TRUE;
	if (data != nullptr && !ra3MultiContainOn() && TheNameKeyGenerator != nullptr)
	{
		const AsciiString tagStr = TheNameKeyGenerator->keyToName(data->getModuleTagNameKey());
		if (strncmp(tagStr.str(), "ModuleTag_RA3Aux", 16) == 0)
			return TRUE;
	}

	return FALSE;
}

static Bool isAuxRoleContain(const ContainModuleInterface *c)
{
	ContainModuleInterface *contain = const_cast<ContainModuleInterface *>(c);
	return RA3OpenContain::isEngineerContain(contain) || RA3OpenContain::isInfiltratorContain(contain) || RA3OpenContain::isSlaughterContain(contain);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::replacesContain(const ContainModuleInterface *current, const ContainModuleInterface *made) const
{
	return isAuxRoleContain(current) && !isAuxRoleContain(made);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::keepsAI(const AIUpdateInterface *current) const
{
	// (rules 4, E168 12-06, FIRSTMODULE; 79D530) the marked first AI module stays the object's AI
	const RA3AIUpdateInterface *ra3Cur = RA3AIUpdateInterface::fromAI(const_cast<AIUpdateInterface *>(current));
	return ra3Cur && ra3Cur->ra3IsFirstAIModule();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::isPhysicsModule(const Module *made) const
{
	static const NameKeyType key = NAMEKEY("RA3PhysicsBehavior");
	return made->getModuleNameKey() == key;
}

//-------------------------------------------------------------------------------------------------
/// (7C1C90, 6FA160, E1) every object keeps its own experience and starts below the first rank, whose grant comes with the frame. No player
/// has units that are made with a rank (7DF7E0: no such field). 1.12 makes none for what is INERT; ours has one that never learns
Bool RA3ObjectExtension::createExperienceTracker(const Player *)
{
	if (!ownRules())
		return FALSE;
	m_experienceTracker = newInstance(RA3ExperienceTracker)(m_object);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::createdModule(BehaviorModule *module)
{
	// (rules 4, E168 12-06, FIRSTMODULE) an AI module that is not the object's (the Sea-wing's JetAIUpdate) is made as the
	// object's AI for its own creation (its machine's hosted jet rows ask getAI() for it: RA3FsmTable), then asleep for good
	// (722700). An object with one AI module: as before
	AIUpdateInterface *ra3OwnAI = module->getAIUpdateInterface();
	AIUpdateInterface *ra3TheAI = m_object->getAI();
	if (ra3OwnAI != nullptr && ra3OwnAI != ra3TheAI)
		m_object->setAI( ra3OwnAI );
	module->onObjectCreated();
	m_object->setAI( ra3TheAI );
	if (ra3OwnAI != nullptr && ra3OwnAI != ra3TheAI)
		if (RA3AIUpdateInterface *ra3SleepAI = RA3AIUpdateInterface::fromAI(ra3OwnAI))
			ra3SleepAI->ra3SleepForGood();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::createdModules()
{
	RA3WeaponStatuses::initForObject( m_object );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::created()
{
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( m_object ))
		ai->showLocomotorState();
	if (TheGlobalData->m_ra3Only)
	{
		// (Red Alert 3, R10.10) the game's object scripts' OnCreated (what they do is drawn only: the drawable is made)
		RA3ObjectScripts::created( m_object );
		// (rules 4, E138 12-01, NBM-3 / NUG-1) Red Alert 3's suppression looks at it when its GameObject has a SuppressionUpdate
		// (RA3Suppression; CSE_RA3_SUPPRESSION_OLD=1: none)
		RA3Suppression::created( m_object );
	}
	RA3BuildabilityGrid::created( m_object );
}

//-------------------------------------------------------------------------------------------------
/// (79DCC0, 716DA0, E1 + E2) a player's handicap is on his units and the buildings of a base, not on a wall, a civilian's house or a shot.
/// CSE_RA3_HANDICAP_KINDS_OLD=1: on all he has
static Bool takesHandicap(const Object *obj)
{
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HANDICAP_KINDS_OLD")))
		return TRUE;
	static const Int KINDS[] = { RA3GameObjectTemplate::kindOfBit("FS_POWER"), RA3GameObjectTemplate::kindOfBit("FS_FACTORY"),
		RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE"), RA3GameObjectTemplate::kindOfBit("FS_TECHNOLOGY"),
		RA3GameObjectTemplate::kindOfBit("FS_CASH_PRODUCER"), RA3GameObjectTemplate::kindOfBit("FS_MONEY_STORAGE"),
		RA3GameObjectTemplate::kindOfBit("INFANTRY"), RA3GameObjectTemplate::kindOfBit("VEHICLE"), RA3GameObjectTemplate::kindOfBit("CAVALRY"),
		RA3GameObjectTemplate::kindOfBit("MONSTER"), RA3GameObjectTemplate::kindOfBit("MACHINE"), RA3GameObjectTemplate::kindOfBit("AIRCRAFT") };
	const RA3GameObjectTemplate &its = RA3GameObjectTemplate::of(obj->getTemplate());
	for (const Int kind : KINDS)
		if (kind >= 0 && its.hasKindOfBit(kind))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::initStarted()
{
	if (takesHandicap(m_object))
		RA3GlobalSettings1C::applyObjectHandicapModifier(m_object);
	RA3GlobalSettings1C::onObjectAdded(m_object);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::initDone()
{
	// (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD: R47T-18 / R47T3-11, E3) its toggles' state 0 reload now its weapons are made
	// (742470 first, then 7CB660 -> 7A8420: two draws a random reload). CSE_RA3_TOGGLE_BIRTH_RELOAD_OLD=1: nothing
	RA3ToggleAbilityUpdate::ra3BirthReload(m_object);
	// (rules 4, E257 12-14, STORE_CONSUME: R51-62, 77C770 -> 6E5630(&n, ConsumeItem), E2) a RenderStoredThingTemplate with ConsumeItem
	// (the Orbital Refuse's random debris) takes the last of its player's store as it is made. CSE_RA3_STORE_CONSUME_OLD=1: nothing
	RA3ReplaceDrawModuleBehavior::applyOnBirth(m_object);
	// (Uprising 0x754C40, E2) a ShieldSphereUpdate with InitiallyActive (YurikoShieldProp) goes up as its owner is made. CSE_RAU_SHIELD_BORN_OLD=1: nothing
	RA3ShieldSphereUpdate::applyOnBirth(m_object);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::removed()
{
	RA3GlobalSettings1C::onObjectRemoved(m_object);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::teamSet(const Team *oldTeam)
{
	RA3GlobalSettings1C::onObjectTeamChanged(m_object);
	if (oldTeam == nullptr && m_firstOwner < 0 && m_object->getControllingPlayer() != nullptr)
		m_firstOwner = m_object->getControllingPlayer()->getPlayerIndex();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::askUpgradesAgain(const Team *oldTeam)
{
	// (rules 4, E256 12-14, the fourth cycle's no. 6 CAPTURE_UPGRADES; R51-37 = R51C-37-1, r51_result_C-cont R51-37: 7AEDB0 -> 7AE280
	// (its 31 callers: every team change) -> 7AE3BF call 779220 with the new team valid = the upgrade modules again, mask = the player's
	// +0x58 with the object's +0x3F8, one done skipped, E2 call + E1 body; corrects round 50's "no upgrades at a capture") a team change, not
	// the birth's (initObject's own): the upgrade modules run again with the new owner's upgrades (updateUpgradeModules: the tech and civilian
	// buildings' faction flags USER_1 / 2 / 3 from Upgrade_*Faction); none undone (ModelConditionUpgrade's are not: both flags of two
	// captures stay, the original's quirk). After the modules were told (78DBB0, 779710), before 7AEDB0's own steps. CSE_RA3_CAPTURE_UPGRADES_OLD=1:
	// none, as before
	{
		const char *ra3UpgOld = CSE_LOGIC_ENV( "CSE_RA3_CAPTURE_UPGRADES_OLD" );
		if( oldTeam && m_object->getTeam() && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( ra3UpgOld != nullptr && ra3UpgOld[0] == '1' ) )
			m_object->updateUpgradeModules();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::teamChanged(Team *newTeam)
{
	if (!RA3AttachUpdate::ra3FollowsDefect())
		RA3AttachUpdate::ra3OnParentTeamChanged( m_object, newTeam );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::idleForNewOwner(AIUpdateInterface *ai)
{
	// (rules 4, S-B3 B3-1; r35 R35-02 (6), E1: 7AEDB0 -> 54B0A0 cmd 5, 7AEF92: CaptureBehavior, Capture ability...) through
	// 787500 (ra3DupDrops: Red Alert 3's units under rules 4 only)
	RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_DEFECT_OLD" ) );
	ai->aiIdle( CMD_FROM_AI );
}

/// (rules 4, E148 12-04, GOA-1 release list; R44A-13 / R45B-7 E3: units move out of the factory through their JustBuiltTime
/// HELD) the factory's HELD alone (timed, with MC JUST_BUILT; not another's: a container's, a slow death's, the chrono bombers'
/// wait) does not stop an object moving.
/// Only with CSE_RA3_HELD_MOBILE_OLD=1 (canMoveWhenDisabled). CSE_RA3_JUSTBUILT_HELD_OLD=1: no such HELD
static Bool ra3TimedHeldMoves( const Object *obj )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_JUSTBUILT_HELD_OLD");
	if( !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || !obj->isDisabledByType( DISABLED_HELD ) ||
		obj->getDisabledUntil( DISABLED_HELD ) == FOREVER || obj->getContainedBy() != nullptr || obj->getDrawable() == nullptr ||
		!obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT ) )
		return FALSE;
	for( Int t = 0; t < DISABLED_COUNT; ++t )
		if( t != DISABLED_HELD && obj->isDisabledByType( (DisabledType)t ) )
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (Command & Conquer 3 5DF0FE) TIBERIUM_VIBRATING (only CC3RadarScanMapSpecialAbilityUpdate sets it), to a player who has scanned
/// (6FBA90, 83EED0, E1) the fog is for a playable side that a human or the skirmish AI plays; the others (civilians, onlookers, a
/// mission's computer) see everything. CSE_RA3_ONLOOKER_SEES_OLD=1: the fog for all
Bool RA3ObjectExtension::seenThroughFog(Int playerIndex) const
{
	Player *p = ThePlayerList->getNthPlayer(playerIndex);
	if (p != nullptr && isNew( CSE_LOGIC_ENV("CSE_RA3_ONLOOKER_SEES_OLD") ) &&
			!(p->isPlayableSide() && (p->getPlayerType() == PLAYER_HUMAN || p->isSkirmishAIPlayer())))
		return TRUE;
	// (6FC830, 6FBA60, 6FBA90, E1) no fog lies on what is not among the shroud's: an INERT one but an INERT_SHROUD_REVEALER, a PROJECTILE.
	// CSE_RA3_FOG_KINDS_OLD=1: on those too
	if (Sage::isRedAlert3Family() && isNew( CSE_LOGIC_ENV("CSE_RA3_FOG_KINDS_OLD") ) && !takesShroud())
		return TRUE;
	return p != nullptr && RA3Player::of(p)->getRA3ScanTime() != 0 && RA3WeaponStatuses::isOn(m_object, "TIBERIUM_VIBRATING");
}

Bool RA3ObjectExtension::canMoveWhenDisabled() const
{
	// (717410, E1 + E2) nothing HELD may be sent anywhere, one just made neither: an order to go is dropped. It leaves the factory by the order it
	// had before it was HELD (7BA770), and what is on its way goes on. CSE_RA3_HELD_MOBILE_OLD=1: the factory's HELD lets an order through
	return !isNew( CSE_LOGIC_ENV("CSE_RA3_HELD_MOBILE_OLD") ) && ra3TimedHeldMoves( m_object );
}

//-------------------------------------------------------------------------------------------------
/// (6FDB00, E1) the first of its containers but the chief one that takes such a rider, full or not; else the chief one.
/// CSE_RA3_CONTAIN_PICK_OLD=1: those anyone may enter, the engineers' and the infiltrators', then the first with room, the chief one too
ContainModuleInterface *RA3ObjectExtension::getContainFor(const Object *rider, Bool checkCapacity) const
{
	if (!isNew(CSE_LOGIC_ENV("CSE_RA3_CONTAIN_PICK_OLD")))
		return getContainForOld(rider, checkCapacity);
	ContainModuleInterface *chief = m_object->getContain();
	for (ContainModuleInterface *contain : m_object->getContains())
		if (contain != nullptr && contain != chief && contain->isValidContainerFor(rider, FALSE))
			return contain;
	return chief;
}

//-------------------------------------------------------------------------------------------------
/// (78EC20, 75C200, E1) what a map says of an object, after its health: its rank, by the points it lacks and without a sound; its stance,
/// if it has any to choose from. CSE_RA3_MAP_RANK_OLD=1: no rank; CSE_RA3_MAP_STANCE_OLD=1: a stance for one that has none, too
void RA3ObjectExtension::applyMapStance(Dict *properties)
{
	Bool said;
	const Int rank = properties->getInt(NAMEKEY("objectExperienceLevel"), &said);
	if (said && rank > 1 && m_experienceTracker != nullptr && isNew(CSE_LOGIC_ENV("CSE_RA3_MAP_RANK_OLD")))
		m_experienceTracker->setMinVeterancyLevel(static_cast<VeterancyLevel>(rank - 1), FALSE);

	const Int stance = properties->getInt(NAMEKEY("objectInitialStance"), &said);
	if (!said || stance < 0 || stance >= RA3AIUpdateInterface::UNIT_STANCE_COUNT)
		return;
	RA3StancesBehavior *stances = RA3StancesBehavior::of(m_object);
	if (stances != nullptr)
		stances->setStance(stance);
	else if (isNew(CSE_LOGIC_ENV("CSE_RA3_MAP_STANCE_OLD")))
		return;
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(m_object->getAIUpdateInterface()))
		ai->setUnitStance(stance);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::applyMapRecruitable(Bool recruitable)
{
	if (RA3AI::campaignSkirmishAINew() && !RA3AI::skirmishTeamOn())	// (8B0550 does not ask for it)
	{
		if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(m_object->getControllingPlayer()))
			ra3ai->transferUnit(m_object, recruitable);
	}
}

//-------------------------------------------------------------------------------------------------
/// (78EC20, 79EB50, E1; the key at 0xCB0820 has no reader, E2) a map's objectGrantUpgrade0, 1... are not read, only its objectUpgradesList.
/// CSE_RA3_MAP_GRANT_OLD=1: they are given
Bool RA3ObjectExtension::applyMapUpgrade(const AsciiString &name)
{
	if (!TheGlobalData->m_ra3Only)
		return FALSE;
	if (isNew(CSE_LOGIC_ENV("CSE_RA3_MAP_GRANT_OLD")))
		return TRUE;
	if (const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr)
		giveUpgrade(m_object, ut);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (79EB50, E1) every upgrade of the map's list, one after the other. An upgrade is only that: a rank is the map's own property.
/// CSE_RA3_MAP_UPGRADE_RANK_OLD=1: one called VETERAN, ELITE or HEROIC gives the rank too
void RA3ObjectExtension::applyMapUpgrades(Dict *properties)
{
	if (!isNew(CSE_LOGIC_ENV("CSE_RA3_MAP_UPGRADE_RANK_OLD")))
	{
		applyMapUpgradesOld(properties);
		return;
	}
	Bool said;
	const AsciiString list = properties->getAsciiString(NAMEKEY("objectUpgradesList"), &said);
	if (!said || TheRA3UpgradeCenter == nullptr)
		return;
	static const char BETWEEN[] = " \t,;";		// (CustomSageEngine: the list comes here as one line)
	for (const char *at = list.str() + strspn(list.str(), BETWEEN); *at != 0; at += strspn(at, BETWEEN))
	{
		const size_t length = strcspn(at, BETWEEN);
		const std::string name(at, length);
		if (const RA3UpgradeTemplate *upgrade = TheRA3UpgradeCenter->findUpgrade(AsciiString(name.c_str())))
			giveUpgrade(m_object, upgrade);
		at += length;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3UpgradeMaskType &RA3ObjectExtension::completedUpgrades(const Object *obj)
{
	static const RA3UpgradeMaskType s_none = [] { RA3UpgradeMaskType none; none.clear(); return none; }();
	const RA3ObjectExtension *x = get(obj);
	return x ? x->m_upgradesCompleted : s_none;
}

/** (rules 4, E104 11-30, UG-4; R42C-14 / R42C-19: 75D4B0, E1; claude_docs/undoref_1130.md) the original's
	* removeUpgrade: the upgrade out of the object's set, then for each upgrade module: the interface's +0xC (reset: the upgrade
	* one of its triggers and the module run) true and +0x1C (Permanent) false -> +0x24 (its undo), +0x28(0) (not run). Ours:
	* resetUpgrade already clears "run" (the same order); the undo is UpgradeModuleInterface::ra3UndoUpgrade (StatusBits,
	* AttributeModifier, CommandSet, ModelCondition; the weapon set's and the sub-objects' were in resetUpgrade already).
	* CSE_RA3_UPGRADE_UNDO_OLD=1, or not rules 4: as before (only reset; the effects stay) */
static Bool ra3UpgradeUndoOn() { const char *v = CSE_LOGIC_ENV("CSE_RA3_UPGRADE_UNDO_OLD"); return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' ); }


//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3ObjectExtension::hasUpgrade(const Object *obj, const RA3UpgradeTemplate *upgradeT)
{
	return upgradeT ? completedUpgrades(obj).testForAll( upgradeT->getUpgradeMask() ) : FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (779470, E1 + E2) the upgrade's own conditions hold, and a module of its takes it, or something inside takes it, asked in the same way.
	* A weapon slot's Upgrade alone does not count: 1.12's WeaponSetUpdate has no upgrade interface (C458E8 +48 is 8805C0, which gives none).
	* CSE_RA3_UPGRADE_ALLOWED_OLD=1: the conditions are the caller's to ask. CSE_RA3_UPGRADE_SLOT_OLD=1: a weapon slot counts.
	* CSE_RA3_UPGRADE_INSIDE_OLD=1: nothing inside is asked */
/*static*/ Bool RA3ObjectExtension::affectedByUpgrade(const Object *obj, const RA3UpgradeTemplate *upgradeT)
{
	if (!upgradeT)
		return FALSE;
	const Bool original = Sage::isRedAlert3Family() || Sage::sage2PathsOn();
	if (original && isNew(CSE_LOGIC_ENV("CSE_RA3_UPGRADE_ALLOWED_OLD")) && (obj->getControllingPlayer() == nullptr || !upgradeT->allows(obj)))
		return FALSE;

	RA3UpgradeMaskType maskToCheck;
	maskToCheck.clear();
	if (obj->getControllingPlayer() && RA3Player::techManagerOf(obj->getControllingPlayer()))
		maskToCheck = RA3Player::techManagerOf(obj->getControllingPlayer())->getCompletedUpgradeMask();
	maskToCheck.set( completedUpgrades(obj) );
	maskToCheck.set( upgradeT->getUpgradeMask() );

	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
	{
		RA3UpgradeMuxInterface *upgrade = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
		if (!upgrade)
			continue;
		if (upgrade->wouldUpgrade(maskToCheck))
			return TRUE;
	}
	if (original && isNew(CSE_LOGIC_ENV("CSE_RA3_UPGRADE_INSIDE_OLD")))
		if (const ContainModuleInterface *contain = obj->getContain())
			if (const ContainedItemsList *inside = contain->getContainedItemsList())
				for (const Object *one : *inside)
					if (affectedByUpgrade(one, upgradeT))
						return TRUE;
	if (RA3WeaponSet::ra3NativeWeaponSlotsOn() && !(original && isNew(CSE_LOGIC_ENV("CSE_RA3_UPGRADE_SLOT_OLD"))))
	{
		const std::vector<RA3GameObjectTemplate::WeaponSlotSpec> &slots = RA3GameObjectTemplate::of(obj->getTemplate()).getWeaponSlots();
		for (size_t s = 0; s < slots.size(); ++s)
		{
			for (size_t e = 0; e < slots[s].entries.size(); ++e)
			{
				if (slots[s].entries[e].upgradeName.compareNoCase(upgradeT->getUpgradeName()) == 0)
					return TRUE;
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::giveUpgrade(Object *obj, const RA3UpgradeTemplate *upgradeT)
{
	if (upgradeT)
	{
		make(obj).m_upgradesCompleted.set( upgradeT->getUpgradeMask() );
		obj->updateUpgradeModules();
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::giveUpgradesOf(Object *obj, const Object *from)
{
	make(obj).m_upgradesCompleted.set( make(const_cast<Object *>(from)).m_upgradesCompleted );
	obj->updateUpgradeModules();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::takeUpgradesBack(Object *obj)
{
	RA3ObjectExtension *x = get(obj);
	if (x == nullptr)
		return;
	x->m_upgradesCompleted = RA3UpgradeMaskType();
	for (BehaviorModule **module = obj->getBehaviorModules(); *module; ++module)
		if (RA3UpgradeMuxInterface *upgrade = dynamic_cast<RA3UpgradeMuxInterface *>(*module))
			upgrade->takeBack();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::removeUpgrade(Object *obj, const RA3UpgradeTemplate *upgradeT)
{
	if (!upgradeT)
		return;
	make(obj).m_upgradesCompleted.clear( upgradeT->getUpgradeMask() );
	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
	{
		RA3UpgradeMuxInterface *upgrade = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
		if (!upgrade)
			continue;
		if (upgrade->resetUpgrade(upgradeT->getUpgradeMask()) && ra3UpgradeUndoOn())
		{
			if (RA3UpgradeUndoInterface *ra3Up = dynamic_cast<RA3UpgradeUndoInterface *>(*module))
			{
				if (!ra3Up->isPermanent())
					ra3Up->undoUpgrade();
			}
		}
	}
	refreshNativeWeaponSet(obj);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3ObjectExtension::canProduceUpgrade(const Object *obj, const RA3UpgradeTemplate *upgrade)
{
	if (!upgrade || !TheRA3LogicCommandSetStore)
		return FALSE;
	const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore->findForObject(obj);
	return set && set->hasUpgradeCommandFor(upgrade) ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ RA3SpecialPowerModule *RA3ObjectExtension::specialPowerModule(const Object *obj, const RA3SpecialPowerTemplate *specialPowerTemplate)
{
	if (specialPowerTemplate == nullptr)
		return nullptr;

	for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
	{
		RA3SpecialPowerModule *sp = RA3SpecialPowerModule::fromBehavior(*m);
		if (sp && sp->isModuleForPower(specialPowerTemplate))
			return sp;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::statusChanged()
{
	refreshNativeWeaponSet(m_object);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::updateUpgradeModules()
{
	RA3UpgradeMaskType ra3Mask;
	ra3Mask.clear();
	if( const RA3PlayerTechManager *ptm = RA3Player::techManagerOf(m_object->getControllingPlayer()) )
		ra3Mask = ptm->getCompletedUpgradeMask();
	ra3Mask.set( m_upgradesCompleted );

	for (BehaviorModule** module = m_object->getBehaviorModules(); *module; ++module)
	{
		RA3UpgradeMuxInterface *ra3Upg = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
		if (!ra3Upg)
			continue;
		if (!ra3Upg->isAlreadyUpgraded())
			ra3Upg->attemptUpgrade(ra3Mask);
		if (RA3UpgradeMuxData::ownSteps())
			ra3Upg->lookAgain(ra3Mask);
	}
	refreshNativeWeaponSet(m_object);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::refreshSubObjectUpgrades()
{
	for (BehaviorModule** module = m_object->getBehaviorModules(); *module; ++module)
	{
		RA3UpgradeMuxInterface *ra3Upg = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
		if (ra3Upg && ra3Upg->isSubObjectsUpgrade())
			ra3Upg->forceRefreshUpgrade();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::hasWeaponForUpgrade(const AsciiString &upgradeName) const
{
	if (!RA3WeaponSet::ra3NativeWeaponSlotsOn())
		return FALSE;
	for (const RA3GameObjectTemplate::WeaponSlotSpec &slot : RA3GameObjectTemplate::of(m_object->getTemplate()).getWeaponSlots())
		for (size_t e = 0; e < slot.entries.size(); ++e)
			if (slot.entries[e].upgradeName == upgradeName)
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::getVeterancyLevel(VeterancyLevel &level) const
{
	if (!m_experienceTracker)
		return FALSE;
	level = m_experienceTracker->getVeterancyLevel();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::grantVeterancy(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback)
{
	if (!m_experienceTracker)
		return FALSE;
	if (RA3ExperienceTracker::grantDeferOn())
		RA3ExperienceTracker::queueGrant(m_object, oldLevel, newLevel, provideFeedback);
	else
		RA3ExperienceTracker::applyLevelGrant(m_object, (Int)oldLevel + 1, (Int)newLevel + 1, provideFeedback, FALSE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::veterancyGranted(VeterancyLevel newLevel)
{
	if (m_attributeModifiers)
		m_attributeModifiers->onVeterancyLevelChanged((Int)newLevel);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::resetExperience()
{
	if (!m_experienceTracker)
		return FALSE;
	if (isNew(CSE_LOGIC_ENV("CSE_RA3_NEW_CREW_OLD")) && lostPilot())
		m_experienceTracker->startOver();
	else
		m_experienceTracker->setExperienceAndLevel( 0, FALSE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (745EF0, E1) for a kill: nothing to one that keeps no experience and hands it to nobody, to one that has changed sides only for a while
/// (TEMPORARILY_DEFECTED), or for what is still being built. Else the victim's award, times its player's bonus and its own modifiers.
/// (A container that counts as a squad gives its members its points: no Red Alert 3 object is one.) CSE_RA3_DEFECTED_XP_OLD=1: the
/// one that changed sides too. FALSE: it has no tracker of this kind that takes any
Bool RA3ObjectExtension::gainExperience(const Object *victim)
{
	if (m_experienceTracker == nullptr || !m_experienceTracker->isAcceptingExperiencePoints())
		return FALSE;
	if (RA3WeaponStatuses::isOn(m_object, "TEMPORARILY_DEFECTED") && isNew(CSE_LOGIC_ENV("CSE_RA3_DEFECTED_XP_OLD")))
		return TRUE;
	if (victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return TRUE;

	Int award = 0;
	if (const RA3ExperienceTracker *learned = experienceTracker(victim))
		award = learned->getExperienceValue(m_object);
	else if (victim->getExperienceTracker() != nullptr)
		award = victim->getExperienceTracker()->getExperienceValue(m_object);

	const Player *player = m_object->getControllingPlayer();
	Real factor = player != nullptr ? RA3Player::of(player)->getRA3ThreatModifier(SageAttributeModifierPool::EXPERIENCE) : 1.0f;
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(m_object))
		factor *= pool->multiplier(SageAttributeModifierPool::EXPERIENCE);

	const Real gain = award * factor;
	if (!RA3ExperienceTracker::floatXPOn())
		m_experienceTracker->addExperiencePoints(REAL_TO_INT_FLOOR(gain + 0.5f));
	else if (gain > 0.0f)
		m_experienceTracker->addExperienceFloat(gain);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (777350, 4D7990, E1) no step of its own: what a rank brought goes with the rank's upgrade, and a vehicle that repairs itself from the start
/// goes on with it. CSE_RA3_NEW_CREW_OLD=1, and with CSE_RA3_UNMANNED_XP_OLD=1: its first AutoHealBehavior is as never upgraded
void RA3ObjectExtension::undoAutoHeal()
{
	if (isNew(CSE_LOGIC_ENV("CSE_RA3_NEW_CREW_OLD")) && lostPilot())
		return;
	if (RA3AutoHealBehavior *autoHeal = RA3AutoHealBehavior::of(m_object))
		autoHeal->undoUpgrade();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::isSquad() const
{
	// (multi-game 1.3.4) a Command & Conquer 3 squad
	return TheGlobalData->m_ra3Only && m_object->isKindOf( KINDOF_MOB_NEXUS ) && RA3HordeContain::of(m_object) != nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::isSquadMember() const
{
	return TheGlobalData->m_ra3Only && RA3HordeMemberUpdate::squadOf(m_object) != nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::pausePower(BehaviorModule *module, Bool pause)
{
	RA3SpecialPowerModule *power = RA3SpecialPowerModule::fromBehavior(module);
	if (!power)
		return FALSE;
	power->pauseCountdown( pause );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int RA3ObjectExtension::getUpgradedEnergyBonus() const
{
	static const NameKeyType key = NAMEKEY("RA3PowerUpgrade");
	for (BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3PowerUpgrade *>(*m)->isAlreadyUpgraded() ? RA3GameObjectTemplate::of(m_object->getTemplate()).getEnergyBonus() : 0;
	return 0;
}

//-------------------------------------------------------------------------------------------------
/// (Red Alert 3, R5.10): the template's ExtraCrushLevels entry for the object's model conditions now, if one fits
static const RA3CrusherInfo::ExtraLevels *ra3ExtraCrush(const Object *obj, const Object *victim = nullptr)
{
	const std::vector<RA3CrusherInfo::ExtraLevels> &extra = RA3CrusherInfo::of(obj->getTemplate()).getExtraLevels();
	if (extra.empty())
		return nullptr;
	const Drawable *draw = obj->getDrawable();
	for (const RA3CrusherInfo::ExtraLevels &e : extra)
	{
		if (!e.conditions.empty())
		{
			if (!draw)
				continue;
			const ModelConditionFlags &flags = draw->getModelConditionFlags();
			Bool all = TRUE;
			for (Int bit : e.conditions)
				if (!flags.test((ModelConditionFlagType)bit))
					all = FALSE;
			if (!all)
				continue;
		}
		if (e.filter.isNotEmpty())
		{
			if (!victim)
				continue;
			static std::map<std::string, WeaponObjectFilter> s_filters;
			std::map<std::string, WeaponObjectFilter>::iterator it = s_filters.find(e.filter.str());
			if (it == s_filters.end())
			{
				WeaponObjectFilter f;
				f.parseString(e.filter.str());
				it = s_filters.emplace(e.filter.str(), f).first;
			}
			if (!it->second.matches(victim, obj))
				continue;
		}
		return &e;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (716770, E1) a clone runs over nothing; else the level of the first ExtraCrushLevels that fits, or the template's. Not here: the
/// modifier CRUSHER_LEVEL, which none of the data has. CSE_RA3_CLONE_CRUSH_OLD=1: a clone as the one it copies.
/// One with CrushOnlyWhileCharging that is not CHARGING runs over nothing either: here, so the paths (75CD30), the push, the crush (7A34E0)
/// and the topple (7BCC70) all have it, as all eight callers of 716770 (none of the games' data has it on).
/// CSE_RA3_CRUSH_ONLY_CHARGE_OLD=1: only the crush asks
UnsignedByte RA3ObjectExtension::getCrusherLevel(const Object *victim) const
{
	const RA3CrusherInfo &info = RA3CrusherInfo::of(m_object->getTemplate());
	if (RA3WeaponStatuses::isOn(m_object, "CLONED") && isNew(CSE_LOGIC_ENV("CSE_RA3_CLONE_CRUSH_OLD")))
		return 0;
	AIUpdateInterface *ai = m_object->getAI();
	if (victim != nullptr && info.getCannotCrushTarget() && ai != nullptr && ai->getGoalObject() == victim)
		return 0;
	const RA3CrusherInfo::ExtraLevels *extra = ra3ExtraCrush(m_object, victim);
	const UnsignedByte level = extra != nullptr ? extra->crusher : info.getCrusherLevel();
	if (level != 0 && isNew(CSE_LOGIC_ENV("CSE_RA3_CRUSH_ONLY_CHARGE_OLD")) && RA3Crush::waitsForItsCharge(m_object))
		return 0;
	return level;
}

//-------------------------------------------------------------------------------------------------
UnsignedByte RA3ObjectExtension::getCrushableLevel() const
{
	if (const RA3CrusherInfo::ExtraLevels *e = ra3ExtraCrush(m_object))
		return e->crushable;
	return RA3CrusherInfo::of(m_object->getTemplate()).getCrushableLevel();
}

//-------------------------------------------------------------------------------------------------
/*static*/ Int RA3ObjectExtension::crushKillDelayMs(const Object *obj, const Object *crusher)
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *crushOld = CSE_LOGIC_ENV("CSE_RAU_CRUSH_SCHEMA_OLD");
	if (crusher && !(compatOld && compatOld[0] == '1') && !(crushOld && crushOld[0] == '1'))
	{
		const std::vector<RA3CrusherInfo::ExtraKillDelay> &extra = RA3CrusherInfo::of(obj->getTemplate()).getExtraKillDelays();
		for (const RA3CrusherInfo::ExtraKillDelay &e : extra)
		{
			if (e.filter.isEmpty())
				continue;
			static std::map<std::string, WeaponObjectFilter> s_delayFilters;
			std::map<std::string, WeaponObjectFilter>::iterator it = s_delayFilters.find(e.filter.str());
			if (it == s_delayFilters.end())
			{
				WeaponObjectFilter f;
				f.parseString(e.filter.str());
				it = s_delayFilters.emplace(e.filter.str(), f).first;
			}
			if (it->second.matches(crusher, obj))
				return e.delayMs;
		}
		// (Uprising 1.0: 0x6D7F40, E2) else its CrusherInfo's DefaultCrushKillDelay: there a SquishCollide has none. CSE_RAU_CRUSH_DELAY_OLD=1: that module's default, 0.5 s
		const char *delayOld = CSE_LOGIC_ENV("CSE_RAU_CRUSH_DELAY_OLD");
		const Int byInfo = RA3CrusherInfo::of(obj->getTemplate()).getKillDelayMs();
		if (Sage::isUprisingData() && byInfo >= 0 && !(delayOld && delayOld[0] == '1'))
			return byInfo;
	}
	if (const RA3SquishCollide *sq = RA3SquishCollide::of(obj))
		return sq->getCrushKillDelayMs();
	return RA3CrusherInfo::of(obj->getTemplate()).getKillDelayMs();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::topple(const Coord3D *direction, Real speed, UnsignedInt options)
{
	RA3ToppleUpdate *topple = RA3ToppleUpdate::of(m_object);
	if (topple && topple->isAbleToBeToppled())
		topple->applyTopplingForce( direction, speed, options );
}

//-------------------------------------------------------------------------------------------------
// (rules 4, E201 12-07, 8b-2 WEAPON_STATE_MC: R47A-20 713310 with its tables CB1790 / C374A4 / C37478 / C37460 / C37448 and
// 727740, E1 + E2; r47_result_A-cont 6-1 / 6-5 M-a) the original's weapon model conditions in the logic: a Red Alert 3 game of rules 4,
// CSE_RA3_WEAPON_STATE_MC_OLD not 1
static Bool ra3WeaponStateMcOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_STATE_MC_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E201) m_lastWeaponCondition under the new way: this + the original's state number (the old way's WSF_* below it)
static const Byte RA3_WSTATE_BASE = 0x10;

/// (E201) the original's state of a weapon now: its Fire (the shot's FiringDuration) 2, PreFire 1, CoolDown 3, Reload 5, else 0 (Ready;
/// one out of ammo that is AUTO goes on to its Reload in the same step, 75A5AE: never 4)
/// (E240 12-12, the third cycle's group 2 no. 13 L8 WEAPON_STATE_OOA: R49-15 (3) = R49B-10, 75A540 -> 713310(4), E1 + E2; R50-38 = R50A-24,
/// 75A5AE cmp [template+0B8h], 0 = AutoReloadsClip AUTO, E2) one its machine leaves out of ammo (a clip, no round left, not AUTO:
/// Weapon::ra3RestsOutOfAmmo) is in 4: its letter's USING_WEAPON on, the other six off (ra3ApplyWeaponState: not 0). =1: 0, as before
static Int ra3WeaponStateOf(const Weapon *w, UnsignedInt now)
{
	if (now < RA3Weapon::orNone(w).ra3FireUntil())
		return 2;
	switch (w->getStatus())
	{
		case PRE_ATTACK: return 1;
		case BETWEEN_FIRING_SHOTS: return 3;
		case RELOADING_CLIP: return 5;
		case OUT_OF_AMMO: return (RA3Weapon::ra3WeaponStateOoaOn() && RA3Weapon::orNone(w).ra3RestsOutOfAmmo()) ? 4 : 0;	// (E240, WEAPON_STATE_OOA)
		default: return 0;
	}
}

/// (E201) 713310(state, n) for the slot's letter: PREATTACK / FIRING / BETWEEN_FIRING_SHOTS / RELOADING / USING_WEAPON /
/// FIRING_OR_PREATTACK / FIRING_OR_RELOADING of it off, then n's: 1 PREATTACK, 2 FIRING, 3 BETWEEN_FIRING_SHOTS, 5 RELOADING; not 0:
/// USING_WEAPON and WEAPONSLOTID_0n of its slot's ID; 1 / 2 FIRING_OR_PREATTACK; 2 / 5 FIRING_OR_RELOADING. Before a 1,
/// 727740: preFireBegins. (In here, Command & Conquer 3's and an older switch's, no slot in 1 / 2 till now stands for its IS_FIRING_WEAPON)
/// SLOT_CONDITIONS (713310's tables CB1790, C374A4, C37460, C37448 and C37478; E2): five letters, a weapon's its Ordering's (none for the sixth), and the
/// slot's ID, 1 to 5 (the Shogun Executioner's three attacks, the Hammer Tank's stolen fourth weapon). CSE_RA3_SLOT_CONDITIONS_OLD=1, and
/// Command & Conquer 3's: three letters, no slot
static Int weaponLetters()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOT_CONDITIONS_OLD");
	return (Sage::isRedAlert3Family() || Sage::sage2PathsOn()) && !(old != nullptr && old[0] == '1') ? 5 : 3;
}

static ModelConditionFlagType slotCondition(const Object *obj, Int slot)
{
	const Int id = obj != nullptr && weaponLetters() == 5 ? RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)slot) : 0;
	return id >= 1 && id <= 5 ? (ModelConditionFlagType)(MODELCONDITION_WEAPONSLOTID_01 + id - 1) : MODELCONDITION_INVALID;
}

static Bool ra3LaserTargetBoneOrderingOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// Retail 0x00713310 indexes _A/_B/_C weapon model condition flags by the weapon's XML Ordering
/// (PRIMARY_WEAPON=0 -> _A, SECONDARY_WEAPON=1 -> _B, TERTIARY_WEAPON=2 -> _C), not the packed engine slot index.
static Int ra3WeaponOrderingLetter(const Object *obj, Int engineSlot)
{
	if (!ra3LaserTargetBoneOrderingOn() || obj == nullptr || engineSlot < 0 || engineSlot >= RA3_WEAPONSLOT_COUNT)
		return engineSlot;
	const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)engineSlot);
	if (w == nullptr || w->getTemplate() == nullptr)
		return engineSlot;
	const std::vector<RA3GameObjectTemplate::WeaponSlotSpec> &specs = RA3GameObjectTemplate::of(obj->getTemplate()).getWeaponSlots();
	if (specs.empty())
		return engineSlot;
	const Int wantSlotId = RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)engineSlot);
	const AsciiString &wName = w->getTemplate()->getName();
	if (wantSlotId > 0)
	{
		for (size_t s = 0; s < specs.size(); ++s)
		{
			if (specs[s].slotId != wantSlotId)
				continue;
			for (size_t e = 0; e < specs[s].entries.size(); ++e)
				if (specs[s].entries[e].weaponName == wName && specs[s].entries[e].ordering >= 0 && specs[s].entries[e].ordering < weaponLetters())
					return specs[s].entries[e].ordering;
		}
	}
	for (size_t s = 0; s < specs.size(); ++s)
		for (size_t e = 0; e < specs[s].entries.size(); ++e)
			if (specs[s].entries[e].weaponName == wName && specs[s].entries[e].ordering >= 0 && specs[s].entries[e].ordering < weaponLetters())
				return specs[s].entries[e].ordering;
	return engineSlot;
}

/// MC_BY_WEAPON (713310, E1): each weapon tells its unit's drawing as it enters a state, one that is not in use now too, and the last to tell is what is
/// seen: one that becomes Ready takes its letter's conditions away though another with that letter is firing. Before (=1): not while that one is, and
/// what no weapon in use stands for is taken away
static Bool eachWeaponShows()
{
	return weaponLetters() == 5 && ra3LaserTargetBoneOrderingOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_MC_BY_WEAPON_OLD"));
}

/// (the weapon's +20) its Ordering in its slot; -1: it is in none of the unit's
static Int orderingOf(const Object *obj, const RA3Weapon *weapon, Int slotId)
{
	const AsciiString &name = weapon->getTemplate()->getName();
	Int elsewhere = -1;
	for (const RA3GameObjectTemplate::WeaponSlotSpec &slot : RA3GameObjectTemplate::of(obj->getTemplate()).getWeaponSlots())
		for (const RA3GameObjectTemplate::WeaponSlotEntry &entry : slot.entries)
			if (entry.weaponName == name)
			{
				if (slotId <= 0 || slot.slotId == slotId)
					return entry.ordering;
				if (elsewhere < 0)
					elsewhere = entry.ordering;
			}
	return elsewhere;
}

/// 713310(n) for a weapon of that Ordering in that slot
static void showWeaponState(Drawable *draw, Int ordering, Int slotId, Int n)
{
	static const ModelConditionFlagType PRE[5] = {MODELCONDITION_PREATTACK_A, MODELCONDITION_PREATTACK_B, MODELCONDITION_PREATTACK_C,
		MODELCONDITION_PREATTACK_D, MODELCONDITION_PREATTACK_E};
	static const ModelConditionFlagType FIR[5] = {MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C,
		MODELCONDITION_FIRING_D, MODELCONDITION_FIRING_E};
	static const ModelConditionFlagType BET[5] = {MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_D, MODELCONDITION_BETWEEN_FIRING_SHOTS_E};
	static const ModelConditionFlagType REL[5] = {MODELCONDITION_RELOADING_A, MODELCONDITION_RELOADING_B, MODELCONDITION_RELOADING_C,
		MODELCONDITION_RELOADING_D, MODELCONDITION_RELOADING_E};
	static const ModelConditionFlagType USE[5] = {MODELCONDITION_USING_WEAPON_A, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_USING_WEAPON_C,
		MODELCONDITION_USING_WEAPON_D, MODELCONDITION_USING_WEAPON_E};
	static const ModelConditionFlagType FOP[5] = {MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
		MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_PREATTACK_D, MODELCONDITION_FIRING_OR_PREATTACK_E};
	static const ModelConditionFlagType FORL[5] = {MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_FIRING_OR_RELOADING_B,
		MODELCONDITION_FIRING_OR_RELOADING_C, MODELCONDITION_FIRING_OR_RELOADING_D, MODELCONDITION_FIRING_OR_RELOADING_E};
	ModelConditionFlags off, on;
	if (slotId >= 1 && slotId <= 5)
		(n != 0 ? on : off).set((ModelConditionFlagType)(MODELCONDITION_WEAPONSLOTID_01 + slotId - 1));
	if (ordering >= 0 && ordering < 5)
	{
		for (const ModelConditionFlagType *each : { PRE, FIR, BET, REL, USE, FOP, FORL })
			off.set(each[ordering]);
		const ModelConditionFlagType *its = n == 1 ? PRE : n == 2 ? FIR : n == 3 ? BET : n == 5 ? REL : nullptr;
		if (its != nullptr)
			on.set(its[ordering]);
		if (n != 0)
			on.set(USE[ordering]);
		if (n == 1 || n == 2)
			on.set(FOP[ordering]);
		if (n == 2 || n == 5)
			on.set(FORL[ordering]);
	}
	draw->clearAndSetModelConditionFlags(off, on);
}

static void ra3ApplyWeaponState(const Object *obj, Drawable *d, std::vector<Byte> &last, Int slot, Int n, Int letterOverride = -1)
{
	static const ModelConditionFlagType PRE[5] = {MODELCONDITION_PREATTACK_A, MODELCONDITION_PREATTACK_B, MODELCONDITION_PREATTACK_C,
		MODELCONDITION_PREATTACK_D, MODELCONDITION_PREATTACK_E};
	static const ModelConditionFlagType FIR[5] = {MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C,
		MODELCONDITION_FIRING_D, MODELCONDITION_FIRING_E};
	static const ModelConditionFlagType BET[5] = {MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_D, MODELCONDITION_BETWEEN_FIRING_SHOTS_E};
	static const ModelConditionFlagType REL[5] = {MODELCONDITION_RELOADING_A, MODELCONDITION_RELOADING_B, MODELCONDITION_RELOADING_C,
		MODELCONDITION_RELOADING_D, MODELCONDITION_RELOADING_E};
	static const ModelConditionFlagType USE[5] = {MODELCONDITION_USING_WEAPON_A, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_USING_WEAPON_C,
		MODELCONDITION_USING_WEAPON_D, MODELCONDITION_USING_WEAPON_E};
	static const ModelConditionFlagType FOP[5] = {MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
		MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_PREATTACK_D, MODELCONDITION_FIRING_OR_PREATTACK_E};
	static const ModelConditionFlagType FORL[5] = {MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_FIRING_OR_RELOADING_B,
		MODELCONDITION_FIRING_OR_RELOADING_C, MODELCONDITION_FIRING_OR_RELOADING_D, MODELCONDITION_FIRING_OR_RELOADING_E};
	const Int letters = weaponLetters();
	if (d == nullptr || slot < 0 || slot >= (Int)last.size())
		return;
	const Int letter = letterOverride >= 0 ? letterOverride : ra3WeaponOrderingLetter(obj, slot);
	if (n == 1 || n == 2)
	{
		Bool on14 = FALSE;
		for (size_t j = 0; j < last.size(); ++j)
			if (last[j] == RA3_WSTATE_BASE + 1 || last[j] == RA3_WSTATE_BASE + 2)
				on14 = TRUE;
		if (!on14)
		{
			ModelConditionFlags all;
			for (Int j = 0; j < letters; ++j)
				all.set(FOP[j]);
			d->clearModelConditionFlags(all);
		}
	}
	if (letter >= 0 && letter < letters)
	{
		ModelConditionFlags clr, set;
		const ModelConditionFlagType slotIs = slotCondition(obj, slot);
		if (slotIs != MODELCONDITION_INVALID)
			(n != 0 ? set : clr).set(slotIs);
		clr.set(PRE[letter]);
		clr.set(FIR[letter]);
		clr.set(BET[letter]);
		clr.set(REL[letter]);
		clr.set(USE[letter]);
		clr.set(FOP[letter]);
		clr.set(FORL[letter]);
		if (n == 1)
			set.set(PRE[letter]);
		else if (n == 2)
			set.set(FIR[letter]);
		else if (n == 3)
			set.set(BET[letter]);
		else if (n == 5)
			set.set(REL[letter]);
		if (n != 0)
			set.set(USE[letter]);
		if (n == 1 || n == 2)
			set.set(FOP[letter]);
		if (n == 2 || n == 5)
			set.set(FORL[letter]);
		d->clearAndSetModelConditionFlags(clr, set);
	}
	last[slot] = (Byte)(RA3_WSTATE_BASE + n);
	static const Bool log = getenv("CSE_RA3_WEAPON_MC_LOG") != nullptr && getenv("CSE_RA3_WEAPON_MC_LOG")[0] == '1';
	if (log && obj != nullptr)
		fprintf(stderr, "[wmc] f%u %u %s slot %c state %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (char)('A' + (letter >= 0 && letter < letters ? letter : slot)), n);
}

//=============================================================================
// (rules 4, E233 12-12, the third cycle's L7 FIELD_FIRESTATUS: R49A-1, E2 (4F85CE -> 4EEC90) + R50TB-4, E3: the original's stealth test
// 4E6AF0 runs in the frame's first segment, before every module, so it reads the weapon model conditions 713310 left at the end of the frame
// before; an order does not clear them, R50TB-2: a stop / a move in the reload not sooner) the weapons' states as the WEAPON_STATE_MC table's
// machine enters them (m_weaponState: m_lastWeaponCondition but for an attack's end, which clears that one, the drawing's, at once) as they
// were before this frame's first change, kept on that change (the shot's Fire set at once, a state entered in the weapon status helper or when a
// weapon is chosen). Not saved, not in the CRC: read in the frame it is kept in only
void RA3ObjectExtension::keepWeaponStateBefore()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_weaponStateBeforeFrame == now)
		return;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		m_weaponStateBefore[i] = m_weaponState[i];
	m_weaponStateBeforeFrame = now;
}

/// (E233) after ra3ApplyWeaponState: the slot's state entered
void RA3ObjectExtension::noteWeaponState(Int slot)
{
	if (slot >= 0 && slot < (Int)lastWeaponConditionOf(m_object).size())
		m_weaponState[slot] = lastWeaponConditionOf(m_object)[slot];
}

/// (E233) the slot's state at this frame's start (713310's: 0 Ready, 1 PreFire, 2 Fire, 3 CoolDown, 5 Reload); -1: not known (no drawable, or not
/// the weapon model conditions' way: CSE_RA3_WEAPON_STATE_MC_OLD=1, rules 3, not Red Alert 3)
/*static*/ Int RA3ObjectExtension::weaponStateAtFrameStart(const Object *obj, Int slot)
{
	const RA3ObjectExtension *x = get(obj);
	if (x == nullptr || obj->getDrawable() == nullptr || !ra3WeaponStateMcOn() || slot < 0 || slot >= RA3_WEAPONSLOT_COUNT)
		return -1;
	const Byte b = x->m_weaponStateBeforeFrame == TheGameLogic->getFrame() ? x->m_weaponStateBefore[slot] : x->m_weaponState[slot];
	return (b >= RA3_WSTATE_BASE && b <= RA3_WSTATE_BASE + 5) ? (Int)(b - RA3_WSTATE_BASE) : 0;
}

/// (E233) one of its weapons not Ready at this frame's start (one of the 15 weapon model conditions on: USING_WEAPON comes with every state but
/// Ready); -1: not known
/*static*/ Int RA3ObjectExtension::weaponBusyAtFrameStart(const Object *obj)
{
	Int busy = 0;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		const Int n = weaponStateAtFrameStart(obj, i);
		if (n < 0)
			return -1;
		if (n > 0)
			busy = 1;
	}
	return busy;
}

/*static*/ Int RA3ObjectExtension::weaponBusy(const Object *obj)
{
	const RA3ObjectExtension *x = get(obj);
	if (x == nullptr || obj->getDrawable() == nullptr || !ra3WeaponStateMcOn())
		return -1;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (x->m_weaponState[i] > RA3_WSTATE_BASE && x->m_weaponState[i] <= RA3_WSTATE_BASE + 5)
			return 1;
	return 0;
}


//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::setFiringCondition()
{
	Drawable *draw = m_object->getDrawable();
	// (rules 4, E201 12-07, 8b-2 WEAPON_STATE_MC: 79BDE0's 713310(state, 2), E1) the current weapon's Fire as the original's
	// table sets it (its letter's seven off, FIRING, USING_WEAPON, FIRING_OR_PREATTACK, FIRING_OR_RELOADING on). =1: as before
	if (draw && ra3WeaponStateMcOn())
	{
		keepWeaponStateBefore();	// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: the states as at the frame's start)
		RA3Weapon *shot = eachWeaponShows() ? RA3Weapon::of(m_object->getCurrentWeapon()) : nullptr;
		if (shot != nullptr)
		{
			const Int slot = (Int)shot->getWeaponSlot(), id = RA3WeaponSet::of(m_object).getRA3SlotIdOf((WeaponSlotType)slot);
			showWeaponState(draw, orderingOf(m_object, shot, id), id, 2);
			shot->m_ra3Shown = 2;
			if (slot >= 0 && slot < (Int)lastWeaponConditionOf(m_object).size())
				lastWeaponConditionOf(m_object)[slot] = (Byte)(RA3_WSTATE_BASE + 2);
		}
		else
		ra3ApplyWeaponState(m_object, draw, lastWeaponConditionOf(m_object), (Int)m_object->getWeaponSet()->getCurWeaponSlot(), 2);
		noteWeaponState( (Int)m_object->getWeaponSet()->getCurWeaponSlot() );	// (E233)
		return TRUE;
	}
	return FALSE;
}

/// every weapon model condition of the slot's letter (none: those after the third)
static ModelConditionFlags allFireFlags(size_t slot)
{
	static const ModelConditionFlags s_flags[3] =
	{
		MAKE_MODELCONDITION_MASK5(MODELCONDITION_FIRING_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_RELOADING_A, MODELCONDITION_PREATTACK_A, MODELCONDITION_USING_WEAPON_A),
		MAKE_MODELCONDITION_MASK5(MODELCONDITION_FIRING_B, MODELCONDITION_BETWEEN_FIRING_SHOTS_B, MODELCONDITION_RELOADING_B, MODELCONDITION_PREATTACK_B, MODELCONDITION_USING_WEAPON_B),
		MAKE_MODELCONDITION_MASK5(MODELCONDITION_FIRING_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_C, MODELCONDITION_RELOADING_C, MODELCONDITION_PREATTACK_C, MODELCONDITION_USING_WEAPON_C)
	};
	return slot < 3 ? s_flags[slot] : ModelConditionFlags();
}

//-------------------------------------------------------------------------------------------------
/// 713310 alone touches a weapon's conditions, and only the weapon's own states call it (its nine callers, E2): the end of an attack leaves them as
/// they are, so a reload is seen to its end. CSE_RA3_ATTACK_END_LOOKS_OLD=1: they go with the attack (and come back as the weapons are looked at)
static Bool attackEndLeavesLooks()
{
	return ra3WeaponStateMcOn() && eachWeaponShows() && RA3Weapon::ra3MachineOn() &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ATTACK_END_LOOKS_OLD")) &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_STOP_FIRE_LOOKS_OLD")) &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WEAPON_CACHE_OLD"));		// (=1: the weapons themselves go)
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::clearWeaponFiringConditions(Object *obj)
{
	if (attackEndLeavesLooks())
		return;
	std::vector<Byte> &last = lastWeaponConditionOf(obj);
	for (size_t i = 0; i < last.size(); ++i)
	{
		if (obj->getDrawable())
			obj->getDrawable()->clearModelConditionFlags(allFireFlags(i));
		last[i] = WSF_NONE;
		if (RA3Weapon *weapon = RA3Weapon::of(obj->getWeaponInWeaponSlot((WeaponSlotType)i)))
			weapon->m_ra3Shown = -1;
	}
}

//-------------------------------------------------------------------------------------------------
/// PREFIRE_LOOK (727740, E1; Uprising's 73BA40, E2): asked of the object's IS_FIRING_WEAPON (14). CSE_RA3_PREFIRE_LOOK_OLD=1: of what its weapons were
/// last seen in
static Bool preFireAsksStatus()
{
	return ra3WeaponStateMcOn() && eachWeaponShows() && RA3Weapon::ra3PrefireStatusOn() &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_PREFIRE_LOOK_OLD"));
}

/** (727740, E1) a PreFire of more than 0 frames begins, 14 not on yet: when it is off, FIRING_OR_PREATTACK goes off for every letter. So it does for another
	* weapon that is still firing, when the end of a third state has taken 14 off meanwhile; that one's comes back with its next shot. The aiming one's is
	* put on again at once (7AD5A9: 713310(1)): here at the frame's look, whatever it was last shown in */
/*static*/ Bool RA3ObjectExtension::preFireBegins(const Object *obj)
{
	Drawable *draw = obj->getDrawable();
	if (draw == nullptr || obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || !preFireAsksStatus())
		return FALSE;
	draw->clearModelConditionFlags(MAKE_MODELCONDITION_MASK5(MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
			MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_PREATTACK_D, MODELCONDITION_FIRING_OR_PREATTACK_E));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::showWeaponStates(Drawable *draw)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<Byte> &last = lastWeaponConditionOf(m_object);
	const RA3WeaponSet &set = RA3WeaponSet::of(m_object);
	const Bool lookedFor = !preFireAsksStatus();
	auto show = [this, draw, now, &set, lookedFor](RA3Weapon *w, Int slotId)
	{
		Int n = ra3WeaponStateOf(w, now);
		if (n == 0 && w->isRA3PreFired() && w->m_ra3Shown == 1)		// (its aiming over, its shot still to come: 1 goes on to 2 in one step)
			n = 1;
		if (w->m_ra3Shown == n)
			return FALSE;
		keepWeaponStateBefore();
		if (n == 1 && lookedFor)		// (727740; else preFireBegins) as the unit begins to aim: no slot's was
		{
			Bool busy = FALSE;
			for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
				if (const RA3Weapon *other = RA3Weapon::of(m_object->getWeaponInWeaponSlot((WeaponSlotType)k)))
					busy = busy || other->m_ra3Shown == 1 || other->m_ra3Shown == 2;
			if (!busy)
				draw->clearModelConditionFlags(MAKE_MODELCONDITION_MASK5(MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
					MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_PREATTACK_D, MODELCONDITION_FIRING_OR_PREATTACK_E));
		}
		showWeaponState(draw, orderingOf(m_object, w, slotId), slotId, n);
		w->m_ra3Shown = n;
		return TRUE;
	};
	for (Int i = 0; i < (Int)last.size(); ++i)
	{
		RA3Weapon *w = RA3Weapon::of(m_object->getWeaponInWeaponSlot((WeaponSlotType)i));
		if (w == nullptr)
		{
			last[i] = WSF_NONE;
			continue;
		}
		draw->updateDrawableClipStatus(w->getRemainingAmmo(), w->getClipSize(), w->getWeaponSlot());
		const Bool told = show(w, set.getRA3SlotIdOf((WeaponSlotType)i));
		const Byte is = (Byte)(RA3_WSTATE_BASE + w->m_ra3Shown);
		if (told || last[i] != is)
		{
			keepWeaponStateBefore();
			last[i] = is;
			noteWeaponState(i);
		}
		if (told && w->m_ra3Shown == 1 && w->getPreAttackFinishedFrame() > now)
			draw->setAnimationLoopDuration(w->getPreAttackFinishedFrame() - now);
	}
	for (RA3Weapon *w : set.ra3Parked())
		show(w, max(w->m_ra3ParkedOf, 0));
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::adjustModelConditionForWeaponStatus()
{
	if (m_object->getDrawable() != nullptr && ra3WeaponStateMcOn() && eachWeaponShows())
	{
		showWeaponStates(m_object->getDrawable());
		return TRUE;
	}
	Drawable *draw = m_object->getDrawable();
	std::vector<Byte> &last = lastWeaponConditionOf(m_object);
	// (rules 4, E201 12-07, 8b-2 WEAPON_STATE_MC: R47A-20 713310, E1 + E2) each slot's weapon (attacking or not, current or
	// not: every weapon's machine runs, 7AD200 step 4) gets its letter's model conditions when it enters a state (ra3ApplyWeaponState),
	// here at the frame's end (PHASE_FINAL) for those its machine entered m_object frame: Ready 0, PreFire 1, Fire 2, CoolDown / the Fire's
	// end 3, Reload 5. CSE_RA3_WEAPON_STATE_MC_OLD=1: as before (Generals': the current weapon's, none when not attacking)
	if (draw && ra3WeaponStateMcOn())
	{
		const UnsignedInt nowMc = TheGameLogic->getFrame();
		const Bool orderingOn = ra3LaserTargetBoneOrderingOn();
		const Int letters = weaponLetters();
		Int letterActiveState[5] = {0, 0, 0, 0, 0};
		Bool letterPresent[5] = {FALSE, FALSE, FALSE, FALSE, FALSE};
		ModelConditionFlags slotsInUse;
		for (Int i = 0; i < (Int)last.size(); ++i)
		{
			const Weapon *w = m_object->getWeaponSet()->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (!w)
			{
				last[i] = WSF_NONE;
				continue;
			}
			draw->updateDrawableClipStatus(w->getRemainingAmmo(), w->getClipSize(), w->getWeaponSlot());
			Int n = ra3WeaponStateOf(w, nowMc);
			// (E201 e201ca2) a PreFire over with its shot not fired yet stays in PreFire (the original goes PreFire -> Fire, no Ready
			// between: our status says ready once the aiming time is over)
			if (n == 0 && RA3Weapon::orNone(w).isRA3PreFired() && last[i] == (Byte)(RA3_WSTATE_BASE + 1))
				n = 1;
			const Int letter = orderingOn ? ra3WeaponOrderingLetter(m_object, i) : i;
			if (letter >= 0 && letter < letters)
			{
				letterPresent[letter] = TRUE;
				if (n != 0)
					letterActiveState[letter] = n;
			}
			if (n != 0 && slotCondition(m_object, i) != MODELCONDITION_INVALID)
				slotsInUse.set(slotCondition(m_object, i));
			if (last[i] == (Byte)(RA3_WSTATE_BASE + n))
				continue;
			keepWeaponStateBefore();	// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: the states as at the frame's start)
			// When two engine slots share the same retail Ordering letter (e.g. ground PRIMARY + AA PRIMARY),
			// do not let a Ready slot overwrite an active non-Ready sibling slot's model condition on that letter.
			if (orderingOn && n == 0 && letter >= 0 && letter < letters)
			{
				Bool siblingBusy = FALSE;
				for (Int j = 0; j < (Int)last.size(); ++j)
				{
					if (j == i)
						continue;
					const Weapon *wj = m_object->getWeaponSet()->getWeaponInWeaponSlot((WeaponSlotType)j);
					if (wj && ra3WeaponOrderingLetter(m_object, j) == letter && ra3WeaponStateOf(wj, nowMc) != 0)
					{
						siblingBusy = TRUE;
						break;
					}
				}
				if (siblingBusy)
				{
					last[i] = (Byte)(RA3_WSTATE_BASE + n);
					noteWeaponState(i);
					continue;
				}
			}
			ra3ApplyWeaponState(m_object, draw, last, i, n, letter);
			noteWeaponState( i );	// (E233)
			// (the drawing, as before) the PreFire's animation over the time it takes
			if (n == 1 && w->getPreAttackFinishedFrame() > nowMc)
				draw->setAnimationLoopDuration(w->getPreAttackFinishedFrame() - nowMc);
		}
		if (orderingOn)
		{
			// Clear any _A/_B/_C weapon flags left behind by a weapon set toggle (e.g. Javelin switching RadarLock _B <-> normal _A).
			static const ModelConditionFlagType ALL_WMC[5][7] = {
				{MODELCONDITION_PREATTACK_A, MODELCONDITION_FIRING_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_RELOADING_A, MODELCONDITION_USING_WEAPON_A, MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_RELOADING_A},
				{MODELCONDITION_PREATTACK_B, MODELCONDITION_FIRING_B, MODELCONDITION_BETWEEN_FIRING_SHOTS_B, MODELCONDITION_RELOADING_B, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_FIRING_OR_PREATTACK_B, MODELCONDITION_FIRING_OR_RELOADING_B},
				{MODELCONDITION_PREATTACK_C, MODELCONDITION_FIRING_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_C, MODELCONDITION_RELOADING_C, MODELCONDITION_USING_WEAPON_C, MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_RELOADING_C},
				{MODELCONDITION_PREATTACK_D, MODELCONDITION_FIRING_D, MODELCONDITION_BETWEEN_FIRING_SHOTS_D, MODELCONDITION_RELOADING_D, MODELCONDITION_USING_WEAPON_D, MODELCONDITION_FIRING_OR_PREATTACK_D, MODELCONDITION_FIRING_OR_RELOADING_D},
				{MODELCONDITION_PREATTACK_E, MODELCONDITION_FIRING_E, MODELCONDITION_BETWEEN_FIRING_SHOTS_E, MODELCONDITION_RELOADING_E, MODELCONDITION_USING_WEAPON_E, MODELCONDITION_FIRING_OR_PREATTACK_E, MODELCONDITION_FIRING_OR_RELOADING_E}
			};
			ModelConditionFlags orphanClr;
			Bool anyOrphan = FALSE;
			for (Int id = 0; letters == 5 && id < 5; ++id)		// (and a slot's, whose weapon has gone)
			{
				const ModelConditionFlagType slotIs = (ModelConditionFlagType)(MODELCONDITION_WEAPONSLOTID_01 + id);
				if (!slotsInUse.test(slotIs) && draw->getModelConditionFlags().test(slotIs))
				{
					orphanClr.set(slotIs);
					anyOrphan = TRUE;
				}
			}
			for (Int L = 0; L < letters; ++L)
			{
				if (!letterPresent[L] || letterActiveState[L] == 0)
				{
					for (Int f = 0; f < 7; ++f)
					{
						if (draw->getModelConditionFlags().test(ALL_WMC[L][f]))
						{
							orphanClr.set(ALL_WMC[L][f]);
							anyOrphan = TRUE;
						}
					}
				}
			}
			if (anyOrphan)
				draw->clearModelConditionFlags(orphanClr);
		}
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Object *RA3ObjectExtension::redirectShot(Object *target)
{
	// (rules 4, E178 12-06, MCB1-5 / NBM-11: 757060 writes the weapon slot's target +60, which the slot fires at (759DF0 /
	// 7AD3C0), E1) a weapon a black hole armor turned fires at the armor's owner: the AI's and the turret's targets, the order, the
	// range and aim tests stay theirs, the shot at the owner fired whatever the range (75A5D0 below; claude_docs/pkg_shield_1206.md 6;
	// E178 cal e178cal: a Kirov whose AI target was made the owner hovered over its order's target without bombing; cal e178ca3: its
	// bomb at the owner 120 away, out of its 5, not fired). CSE_RA3_MAGNET_PULL_OLD=1: never
	// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-35 = r50_result_B R50B-20, 75A5D0, E2: +0x3C's only reader, at the shot
	// (790D80), the shot's target and point made the owner's, no range looked at) the shot at the owner whatever the range: the
	// original's (SHD-17), settled; 757060's mark is not the target the slot fires at (above)
	// (rules 4, E242 12-13, the third cycle's group 2 no. 14 L8 MAGNET_STICKY: 75A460, E2) the mark held till the weapon's Ready
	// entry, let go there unless it is MAGNETIZED or its target IN_SHIELD_SPHERE: as the weapon enters it (RA3MagneticEffectUpdate::ra3WeaponIsReady).
	// Looked for here, at the shot, only with CSE_RA3_MAGNET_READY_OLD=1. CSE_RA3_MAGNET_STICKY_OLD=1: nothing (this frame's mark or the last's)
	RA3MagneticEffectUpdate::ra3StickyReadyCheck(m_object, target);
	return RA3MagneticEffectUpdate::ra3TurnedTo(m_object);
}

//-------------------------------------------------------------------------------------------------
/** noRange (rules 4, E232 12-12, the third cycle's L6 BLINDFIRE_NORANGE): no range test (Weapon::ra3FireWeaponNoRange: TurretAI's
	* BlindFire shot, as 79BDE0 asks none); FALSE: as before */
Bool RA3ObjectExtension::fireWeapon(Weapon *weapon, Object *target, Bool redirected, Bool noRange)
{
	RA3Weapon *ra3Weapon = RA3Weapon::of(weapon);
	return redirected && ra3Weapon ? ra3Weapon->ra3FireWeaponTurned(m_object, target)	// (E178 12-06, MCB1-5)
		: noRange && ra3Weapon ? ra3Weapon->ra3FireWeaponNoRange(m_object, target) : weapon->fireWeapon(m_object, target);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::fireWeapon(Weapon *weapon, const Coord3D *pos, Bool noRange)
{
	RA3Weapon *ra3Weapon = RA3Weapon::of(weapon);
	return noRange && ra3Weapon ? ra3Weapon->ra3FireWeaponNoRange(m_object, pos) : weapon->fireWeapon(m_object, pos);
}

//-------------------------------------------------------------------------------------------------
/** (Red Alert 3): a weapon set flag for a status the object comes into and out of (RA3_STATUS_*...): no
	model condition goes with it; the weapon set is chosen again only when it changes. */
/*static*/ void RA3ObjectExtension::setWeaponSetFlag(Object *obj, WeaponSetType wst, Bool on)
{
	WeaponSetFlags &current = weaponSetFlagsOf(obj);
	if (current.test(wst) == (on != FALSE))
		return;
	current.set(wst, on ? 1 : 0);
	obj->getWeaponSet()->updateWeaponSet(obj);
}

//-------------------------------------------------------------------------------------------------
/** (Red Alert 3, R5.8): several of those flags at once (which ones, and those of them on), the weapon set chosen
	again once (RA3WeaponSetUpgrade's index bits). */
/*static*/ void RA3ObjectExtension::setWeaponSetFlags(Object *obj, const WeaponSetFlags &which, const WeaponSetFlags &on)
{
	WeaponSetFlags &current = weaponSetFlagsOf(obj);
	WeaponSetFlags flags = current;
	flags.clear(which);
	WeaponSetFlags outside = on;	// those of on not in which: left alone
	outside.clear(which);
	WeaponSetFlags set = on;
	set.clear(outside);
	flags.set(set);
	if (flags == current)
		return;
	current = flags;
	obj->getWeaponSet()->updateWeaponSet(obj);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::refreshNativeWeaponSet(Object *obj)
{
	if (!obj->areModulesReady() || !RA3WeaponSet::of(obj).hasRA3InitializedSet())
		return;
	if (RA3WeaponSet::ra3NativeWeaponSlotsOn() && !RA3GameObjectTemplate::of(obj->getTemplate()).getWeaponSlots().empty())
		obj->getWeaponSet()->updateWeaponSet(obj);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::takeDamage(DamageInfo *damageInfo)
{
	// (a test aid) CSE_RA3_DAMAGELOG=<template name>: each damage to one of them, from what (reads only)
	static const char *damageLog = getenv("CSE_RA3_DAMAGELOG");
	if (damageLog && m_object->getTemplate()->getName().compareNoCase(damageLog) == 0)
	{
		const Object *src = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		fprintf(stderr, "[ra3damage] frame %u %u %s takes %.1f type %d death %d from %u %s\n", TheGameLogic->getFrame(),
			(unsigned)m_object->getID(), m_object->getTemplate()->getName().str(), damageInfo->in.m_amount, (int)damageInfo->in.m_damageType,
			(int)damageInfo->in.m_deathType, (unsigned)damageInfo->in.m_sourceID, src ? src->getTemplate()->getName().str() : "-");
	}
	// (rules 4, E214 12-08, the 12-07 order's 9-2a ATTACH_ABSORB: R48B-2 4; 7D2310's leech list before its protector list, E1 + E2)
	// the attachments leeching its damage (the point defence drone, the burst drone: RA3AttachUpdate::ra3LeechDamage): an absorber took the
	// hit whole -> nothing done here. A Red Alert 3 game of rules 4 only; CSE_RA3_ATTACH_ABSORB_OLD=1: nothing (no list is made)
	if (TheGlobalData->m_ra3Only && RA3AttachUpdate::ra3LeechDamage(m_object, damageInfo))
		return TRUE;
	// (rules 4, E178 12-06, R44C-7 / NBM-11 / NBM-12: 7D2310's protector list first, 73EAE0 / 770CC0, E1 + E2) the shields and black
	// hole armors protecting it (RA3ShieldSphereUpdate::ra3Protect): taken whole by a shield or negated by an armor -> nothing done.
	// CSE_RA3_SHIELD_ABSORB_OLD=1 and CSE_RA3_MAGNET_PULL_OLD=1: nothing here (the shield's absorbs below, as before)
	if (RA3ShieldSphereUpdate::ra3Protect(m_object, damageInfo))
		return TRUE;
	// (CustomSageEngine) a Red Alert 3 object's attribute modifiers: INVULNERABLE takes nothing, ARMOR times what it takes
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(m_object))
	{
		if (damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE)
		{
			// (rules 4, E92 11-30, AM-19: 75BF70, E1 + E2) INVULNERABLE and ARMOR are the body's armor step's
			// (ActiveBody::ra3ArmorStep: the Iron Curtain's 0.0001 a hit, ARMOR after the type's coefficient, none on healing).
			// CSE_RA3_ATTRMOD_ARMORSTEP_OLD=1: here, nothing taken and times ARMOR first, as before
			const Bool ra3ArmorStepOn = SageAttributeModifierPool::armorStepOn();
			if (!ra3ArmorStepOn && pool->has(SageAttributeModifierPool::INVULNERABLE))
				return TRUE;
			// (R5.10) an Athena cannon's shield around it takes what comes from outside
			if (RA3ShieldSphereUpdate::absorbs(m_object, damageInfo))
				return TRUE;
			// (R6.8) a Nanoswarm Hive's dome: nothing gets through it either way
			if (RA3EncloseUpdate::blocks(m_object, damageInfo))
				return TRUE;
			if (!ra3ArmorStepOn)
				damageInfo->in.m_amount *= pool->multiplier(SageAttributeModifierPool::ARMOR);
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::holdsRadarEvent(const DamageInfo *damageInfo) const
{
	const char *radarEvOld = CSE_LOGIC_ENV("CSE_RA3_RADAR_EVENT_PARITY_OLD");
	return !(radarEvOld != nullptr && radarEvOld[0] == '1') &&
		TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		(damageInfo->in.m_sourceID == m_object->getID() ||
		 (damageInfo->in.m_sourceID != INVALID_ID && TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) != nullptr &&
		  TheGameLogic->findObjectByID(damageInfo->in.m_sourceID)->getRelationship(m_object) != ENEMIES));
}

#include "RA3ObjectExtensionOld.inl"

//-------------------------------------------------------------------------------------------------
/// (538C50, E1) what the announcer says when it is hurt, to the one at this machine: of an ally's damagedAlly; of his own, in this order,
/// ambushed (by one he cannot see), by fire, from the fog, or just damaged. Nothing for a clone, for harm of his own making, for a
/// penalty, healing or a fade, nor for what is UNATTACKABLE and MOVE_ONLY. The attacker need not be an enemy, nor be known.
/// One that attacks, is ENGAGED or on the alert is not ambushed. A weapon may keep it quiet, or have something of its own said to the
/// owner. Not here: a second amount in the record that counts as harm too (+152: who writes it was not found).
/// CSE_RA3_SECOND_DAMAGE_OLD=1: hurt far from where it was first, that is said besides, by the one place all of his share
void RA3ObjectExtension::sayHurt(const DamageInfo *damageInfo) const
{
	const Int SELF_INFLICTED = 2;	// (DamageSubType)
	const Player *owner = m_object->getControllingPlayer();
	const DamageInfoInput &in = damageInfo->in;
	if (TheEva == nullptr || owner == nullptr || damageInfo->out.m_actualDamageDealt <= 0.0f)
		return;
	if (in.m_damageType == DAMAGE_PENALTY || in.m_damageType == DAMAGE_HEALING || in.m_deathType == DEATH_FADED ||
			BitIsSet(in.m_sourcePlayerMask, owner->getPlayerMask()) || RA3WeaponStatuses::isOn(m_object, "CLONED"))
		return;
	if (in.m_subType == SELF_INFLICTED || in.m_underAttackSilent)
		return;
	const ThingTemplate *kind = m_object->getTemplate();
	if (RA3GameObjectTemplate::isNamedKindOf(kind, "UNATTACKABLE") && RA3GameObjectTemplate::isNamedKindOf(kind, "MOVE_ONLY"))
		return;

	const RA3GameObjectTemplate &says = RA3GameObjectTemplate::of(kind);
	const Object *attacker = TheGameLogic->findObjectByID(in.m_sourceID);
	const char *what = "damagedOwner";
	static const Int onGuard[] = { ModelConditionFlags::getSingleBitFromName("ATTACKING"), ModelConditionFlags::getSingleBitFromName("ENGAGED"),
		ModelConditionFlags::getSingleBitFromName("EMOTION_ALERT") };
	const Drawable *draw = m_object->getDrawable();
	Bool wary = FALSE;
	for (const Int bit : onGuard)
		wary = wary || (draw != nullptr && bit >= 0 && draw->getModelConditionFlags().test((ModelConditionFlagType)bit));
	if (attacker != nullptr && !wary && says.hasEva("ambushed") && RA3Visibility::hiddenFrom(attacker, owner))
		what = "ambushed";
	else if (in.m_damageType == DAMAGE_LOGICAL_FIRE)
		what = says.hasEva("damagedByFireOwner") ? "damagedByFireOwner" : what;
	else if (attacker != nullptr && says.hasEva("damagedFromShroudedSourceOwner") &&
			attacker->getShroudedStatus(owner->getPlayerIndex()) >= OBJECTSHROUD_FOGGED)
		what = "damagedFromShroudedSourceOwner";
	if (owner == rts::getObservedOrLocalPlayer_Safe() && isNew(CSE_LOGIC_ENV("CSE_RA3_SECOND_DAMAGE_OLD")))
		RA3Eva::get()->playRA3Hurt(m_object, what, in.m_underAttackEva);
	else if (in.m_underAttackEva.isNotEmpty() && owner == rts::getObservedOrLocalPlayer_Safe())
		RA3Eva::get()->playRA3(in.m_underAttackEva, m_object->getPosition());
	else
		RA3Eva::get()->playRA3About(m_object, what, "damagedAlly", nullptr);
}

//-------------------------------------------------------------------------------------------------
/// it is hurt: the announcer, the battle music, the scripts. CSE_RA3_HURT_SAYS_OLD=1: the announcer as before
void RA3ObjectExtension::damaged(const DamageInfo *damageInfo)
{
	if (isNew(CSE_LOGIC_ENV("CSE_RA3_HURT_SAYS_OLD")))
	{
		if (isHeardOf(damageInfo))
			sayHurt(damageInfo);
	}
	else
		sayHurtOld(damageInfo);

	if (RA3AudioSettings4::pathMusicDynamicOn() && damageInfo->out.m_actualDamageDealt > 0.0f &&
	    damageInfo->in.m_damageType != DAMAGE_PENALTY && damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		if (const Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			RA3AudioSettings4::notifyCombatDamage(source, m_object, RA3DamageWeaponScope::current(), damageInfo->out.m_actualDamageDealt);
	}
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Scripts::hasRA3Scripts() &&
	    damageInfo->out.m_actualDamageDealt > 0.0f &&
	    damageInfo->in.m_damageType != DAMAGE_PENALTY && damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		if (Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			RA3Scripts::notifyObjectDamaged(m_object, source);
	}
	RA3Scripts::notifyObjectHit(m_object);
}

/// (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, dev52 79ECB0 79F1CC-79F29C, E2) see died below
static Bool ra3DeathEvaOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEATH_EVA_OLD");
	return !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::dying(const DamageInfo *damageInfo)
{
	// (Command & Conquer 3, 61EB48 -> 60C1D1) one that is with another, or those with it, are not any more
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_object))
		ai->uncombineAll();
	// (0x0079ECB0) killed on the move: DYING_WASMOVING, for its death's look (its dead state may take MOVING off before died comes to it)
	if (const Drawable *draw = m_object->getDrawable())
		if (draw->getModelConditionFlags().test(MODELCONDITION_MOVING))
			m_object->setModelConditionState(MODELCONDITION_DYING_WASMOVING);
	// (Red Alert 3, R6.9 (3)): what the announcer says about it (its EvaEventArray): lost
	// (E272 12-18, DEATH_EVA: under rules 4 with CSE_RA3_DEATH_EVA_OLD unset, announced after the die modules by 79ECB0's five gates below)
	if (!ra3DeathEvaOn() && TheGlobalData->m_ra3Only && TheEva && damageInfo->in.m_deathType != DEATH_SUICIDED)
		RA3Eva::get()->playRA3About(m_object, "dieOwner", "dieAlly", "dieEnemy");
	if (TheGlobalData->m_ra3Only && RA3Scripts::hasRA3Scripts())
	{
		Object *killer = damageInfo ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
		RA3Scripts::notifyObjectKilled(m_object, killer);
	}
	if (RA3AudioSettings4::pathMusicDynamicOn() && damageInfo &&
	    damageInfo->in.m_deathType != DEATH_SUICIDED && damageInfo->in.m_deathType != DEATH_FADED)
	{
		const Object *killer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		RA3AudioSettings4::notifyObjectKilled(m_object, killer);
	}

	if (damageInfo && damageInfo->in.m_deathType == DEATH_CRUSHED)
		RA3FireWeaponCollide::onCrushed(m_object, TheGameLogic->findObjectByID(damageInfo->in.m_sourceID));
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::diedModules(const DamageInfo *damageInfo)
{
	// (Route 1 Batch R1-3, CSE_RA3_ATTACH_DIE_SYNC_OLD: 0x79ECB0 lines 2053-2118 -> 0x73BBC0 -> 0x7A9BE0(0), E1 + E2)
	// retail Object::onDie synchronously detaches/kills children in parent+0x4B8 right after DieModule::onDie
	RA3AttachUpdate::ra3OnParentDied(m_object, damageInfo);
	RA3EncloseUpdate::domeDied(m_object);

	// (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's centre piece: the bridge breaks there, after the
	// piece's own die modules (its *_Dying, its DestroyDie): RA3BridgeBuilderBehavior::onPieceDied (7D1030)
	if (m_object->isKindOf(KINDOF_BRIDGE_SEGMENT))
		RA3BridgeBuilderBehavior::onPieceDied(m_object, damageInfo);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::died(const DamageInfo *damageInfo)
{
	// (79ECB0, E1 + E2) after its modules, out of whatever held it: DYING, whether it has an AI or not (the balloons that fly off, a tent that falls
	// in, a stadium), DYING_WASMOVING if it was moving, and it moves no more. CSE_RA3_DYING_LOOK_OLD=1: only what has an AI, by its dead state
	const Drawable *draw = m_object->getDrawable();
	if (draw != nullptr && isNew(CSE_LOGIC_ENV("CSE_RA3_DYING_LOOK_OLD")))
	{
		ModelConditionFlags off, on;
		on.set(MODELCONDITION_DYING);
		off.set(MODELCONDITION_MOVING);
		if (draw->getModelConditionFlags().test(MODELCONDITION_MOVING))
			on.set(MODELCONDITION_DYING_WASMOVING);
		m_object->clearAndSetModelConditionFlags(off, on);
	}

	const Bool selfInflicted = damageInfo->in.m_sourceID == m_object->getID();
	// (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, dev52 79ECB0 79ED48 / 79F1CC-79F29C, E2 + E1) announced iff all five hold:
	// (1) killer != self (one that is sold or given up dies of nobody: no building of the data has a dieOwner), (2) deathType != DEATH_FADED (Precision Strike bomber fly-out), (3) not status 76 CLONED, (4) has a
	//     drawable, (5) no killing weapon template or its ShouldPlayTargetDeadEvaEvent is true (false on Shinobi shuriken / sword)
	if (ra3DeathEvaOn() && TheEva)
	{
		const WeaponTemplate *killWpn = RA3DamageWeaponScope::current();
		// (CSE_RA3_KILL_SHOOTER_OLD=1: one that kills itself dies of nobody, and is not announced either)
		const Bool suicide = damageInfo->in.m_deathType == DEATH_SUICIDED && !isNew(CSE_LOGIC_ENV("CSE_RA3_KILL_SHOOTER_OLD"));
		if (!selfInflicted && !suicide && damageInfo->in.m_deathType != DEATH_FADED &&
		    !RA3WeaponStatuses::isOn(m_object, "CLONED") && m_object->getDrawable() != nullptr &&
		    (killWpn == nullptr || RA3WeaponTemplate::of(killWpn).isRA3PlayTargetDeadEva()))
		{
			RA3Eva::get()->playRA3About(m_object, "dieOwner", "dieAlly", "dieEnemy");
		}
	}
	RA3Scripts::notifyObjectDied(m_object);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::collided(const Object *other) const
{
	// (diagnosis, round 25 C (a); prints only): CSE_RA3_UPDATE_ORDER_LOG=<f0>,<f1> with CSE_RA3_UPDATE_ORDER_IDS:
	// the collisions of those objects in their order ("[uorder] ... collide a -> b")
	{
		static Int s_f0 = -2, s_f1 = -1;
		if (s_f0 == -2)
		{
			s_f0 = -1;
			const char *f = getenv("CSE_RA3_UPDATE_ORDER_LOG");
			if (f != nullptr)
				sscanf(f, "%d,%d", &s_f0, &s_f1);
		}
		const Int fr = (Int)TheGameLogic->getFrame();
		const char *ids = getenv("CSE_RA3_UPDATE_ORDER_IDS");
		if (s_f0 >= 0 && fr >= s_f0 && fr <= s_f1 && ids != nullptr && other != nullptr)
		{
			char a[16], b[16];
			snprintf(a, sizeof(a), "%u", (unsigned)m_object->getID());
			snprintf(b, sizeof(b), "%u", (unsigned)other->getID());
			const char *dash = strchr(ids, '-');	// a range <first id>-<last id>
			const UnsignedInt lo = (UnsignedInt)atoi(ids), hi = dash != nullptr ? (UnsignedInt)atoi(dash + 1) : 0;
			if (dash != nullptr ? ((m_object->getID() >= lo && m_object->getID() <= hi) || (other->getID() >= lo && other->getID() <= hi))
				: (strstr(ids, a) != nullptr || strstr(ids, b) != nullptr))
				fprintf(stderr, "[uorder] f%d collide %s -> %s\n", fr, a, b);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E178 12-06, SYS-2: Object_savePose 6E0030, E1) the last becomes what was saved (or where it is, at the first save);
	what is saved, where it is now; the frame */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::savePose(Object *obj, UnsignedInt frame)
{
	RA3ObjectExtension &x = make(obj);
	x.m_poseLast = x.m_poseHasSaved ? x.m_poseSaved : *obj->getPosition();
	x.m_poseHasLast = TRUE;
	x.m_poseSaved = *obj->getPosition();
	x.m_poseHasSaved = TRUE;
	x.m_poseStamp = frame;
	x.m_poseHasNext = FALSE;
}

Bool RA3ObjectExtension::nextPlaceOn()
{
	return isNew( CSE_LOGIC_ENV("CSE_RA3_POSE_NEXT_OLD") ) && RA3PhysicsBehavior::ra3NewUpdate();
}

void RA3ObjectExtension::setNextPlace(Object *obj, const Coord3D &next)
{
	if (!nextPlaceOn())
		return;
	RA3ObjectExtension &x = make(obj);
	x.m_poseNext = next;
	x.m_poseHasNext = TRUE;
}

Bool RA3ObjectExtension::speedToNext(const Object *obj, Coord3D &v)
{
	if (!nextPlaceOn())
		return FALSE;
	const RA3ObjectExtension *x = get(obj);
	if (x == nullptr || !x->m_poseHasNext)
	{
		poseVelocity(obj, v, FALSE);
		return TRUE;
	}
	const Coord3D *at = obj->getPosition();
	v.set(x->m_poseNext.x - at->x, x->m_poseNext.y - at->y, x->m_poseNext.z - at->z);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E178 12-06: 6FD340, E1; r22_results_C 22.7.6) a speed a frame: (where it is - what was saved) / the frames since,
	when saved before obj frame; else (where it is - the last) / (the frames since + 1); else none. 6FD340's first test is speedToNext's;
	steppedNow, getVelocity's own: where it is less what was saved obj frame */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::poseVelocity(const Object *obj, Coord3D &v, Bool steppedNow)
{
	const RA3ObjectExtension *ext = get(obj);
	if( ext == nullptr )
	{
		v.zero();
		return;
	}
	const RA3ObjectExtension &x = *ext;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Coord3D *p = obj->getPosition();
	if( steppedNow && x.m_poseHasSaved && x.m_poseStamp == now )
	{
		v.x = p->x - x.m_poseSaved.x;
		v.y = p->y - x.m_poseSaved.y;
		v.z = p->z - x.m_poseSaved.z;
	}
	else if( x.m_poseHasSaved && x.m_poseStamp < now )
	{
		const Real k = (Real)( 1.0 / (double)( now - x.m_poseStamp ) );
		v.x = k * ( p->x + x.m_poseSaved.x * -1.0f );
		v.y = k * ( p->y + x.m_poseSaved.y * -1.0f );
		v.z = k * ( p->z + x.m_poseSaved.z * -1.0f );
	}
	else if( x.m_poseHasLast && x.m_poseStamp <= now )
	{
		const Real k = (Real)( 1.0 / (double)( now - x.m_poseStamp + 1 ) );
		v.x = k * ( p->x - x.m_poseLast.x );
		v.y = k * ( p->y - x.m_poseLast.y );
		v.z = k * ( p->z - x.m_poseLast.z );
	}
	else
		v.zero();
}

//-------------------------------------------------------------------------------------------------
// (rules 4, result-A package 3: the disabling's side effects; claude_docs/apk3_1129.md) each under rules 4 unless its
// _OLD=1: CSE_RA3_IGNORE_POWERDOWN_OLD (B: status 200), CSE_RA3_RIDER_DISABLE_OLD (C: the riders), CSE_RA3_POWERED_KIND_OLD (D:
// the power's Lua events sent by the low-power callback, Player.cpp ra3PowerDisable, not here), CSE_RA3_DISABLED_STATUS_OLD
// (E: statuses 145 / 141)
static Bool ra3DisableSwitchOn( const char *value ) { return RA3Pathfinder::ra3Rules4Game() && !( value != nullptr && value[0] == '1' ); }
static Bool ra3IgnorePowerDownOn() { return ra3DisableSwitchOn( CSE_LOGIC_ENV("CSE_RA3_IGNORE_POWERDOWN_OLD") ); }
static Bool ra3RiderDisableOn() { return ra3DisableSwitchOn( CSE_LOGIC_ENV("CSE_RA3_RIDER_DISABLE_OLD") ); }
static Bool ra3PoweredKindOn() { return ra3DisableSwitchOn( CSE_LOGIC_ENV("CSE_RA3_POWERED_KIND_OLD") ); }
static Bool ra3DisabledStatusOn() { return ra3DisableSwitchOn( CSE_LOGIC_ENV("CSE_RA3_DISABLED_STATUS_OLD") ); }
/// (rules 4, E153 12-05, package 9B Lua: LUA-2; claude_docs/pkg9_1205.md) CSE_RA3_EMP_LUA_OLD (=1: none, as before)
static Bool ra3EmpLuaOn() { return TheGlobalData->m_ra3Only && ra3DisableSwitchOn( CSE_LOGIC_ENV("CSE_RA3_EMP_LUA_OLD") ); }
/// (rules 4, E146 12-04, spec B: the chrono / protocol package, claude_docs/chronopkg_1204.md) CSE_RA3_PP_DISABLEPAUSE_OLD
static Bool ra3DisablePauseOn() { return RA3SpecialPowerModule::ra3DisablePauseOn(); }

/// (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8 / r28 8.5 (r28 B 28.6.1: 7CEAB0 sets 7AE860(1 = USER_PARALYZED,
/// 0x3FFFFFFF) entering a level with OnEnterDisable, 745A50(1) clears it, E1 + E2; the R48A
/// mask census, E2) see the header. The original's type 1, USER_PARALYZED, has a slot of its own here, the one the engine calls SUBDUED: Red Alert 3
/// deals no subdual damage, so nothing else is ever in it, and Zero Hour's own rules for that name are not asked (subduedIsFreeze). In it: the freeze
/// (7CEAB0), one out of the world (7CAA70, 7CABF0: with 4), a vehicle over a tank buster's hole (7CEFF0), and what the data names. PARALYZED is 4 alone.
/// (Uprising's freeze is a type of its own, 12 FROZEN, 7EFF20: here in this slot too, so there the two are not told apart.)
/// CSE_RA3_PARALYZED_SPLIT_OLD=1: PARALYZED for both, but the freeze
/*static*/ DisabledType RA3ObjectExtension::userParalyzed()
{
	return freezeTypeOn() && isNew(CSE_LOGIC_ENV("CSE_RA3_PARALYZED_SPLIT_OLD")) ? DISABLED_SUBDUED : DISABLED_PARALYZED;
}

/*static*/ Bool RA3ObjectExtension::isUserParalyzed(const Object *obj)
{
	return obj->isDisabledByType(userParalyzed()) || (freezeTypeOn() && obj->isDisabledByType(DISABLED_SUBDUED));
}

/*static*/ Bool RA3ObjectExtension::freezeTypeOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FREEZE_TYPE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE; R49-10, E1 + E2 + E3) see the header
/*static*/ Bool RA3ObjectExtension::knockNoDisableOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_KNOCKDOWN_NODISABLE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E226 12-11) CSE_RA3_KNOCK_LOG=1: a knock-down's steps in the log (prints only)
static Bool ra3KnockLog()
{
	static const Bool on = getenv("CSE_RA3_KNOCK_LOG") != nullptr && getenv("CSE_RA3_KNOCK_LOG")[0] == '1';
	return on;
}

/// (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_NOFIRE: R51-05 = R51A-17, 759DF0's third gate, E2) see the header
/*static*/ Bool RA3ObjectExtension::knockNoFireOn()
{
	if (!knockNoDisableOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_KNOCK_NOFIRE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E252, KNOCK_NOFIRE) see the header; CSE_RA3_KNOCK_LOG=1: each request held, a line (prints only)
/*static*/ Bool RA3ObjectExtension::knockHoldsFire(const Object *obj)
{
	// STUNNED_FIRE (759DF0, E1): by the model conditions 228 and 229 alone. Before (=1): only one knocked down, by its times
	const char *stunnedOld = CSE_LOGIC_ENV("CSE_RA3_STUNNED_FIRE_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(stunnedOld != nullptr && stunnedOld[0] == '1') && obj->getDrawable() != nullptr)
	{
		const ModelConditionFlags &now = obj->getDrawable()->getModelConditionFlags();
		return now.test(MODELCONDITION_STUNNED_FLAILING) || now.test(MODELCONDITION_STUNNED);
	}
	if (knockdownUntil(obj) == 0 || standUpFrame(obj) == 0 || !knockNoFireOn())
		return FALSE;
	if (ra3KnockLog())
		fprintf(stderr, "[ra3knock] frame %u %s %u: fire request held (thrown or lying, up from %u)\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), standUpFrame(obj));
	return TRUE;
}

/// (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_AI_FREEZE: R51-05 = R51A-18, 7A9870, E2) see the header
/*static*/ Bool RA3ObjectExtension::knockAiFreezeOn()
{
	if (!knockNoDisableOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_KNOCK_AI_FREEZE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (rules 4, result-A package 3 C; R41B-4: 7AE860 / 745A50 ask the container's slot 4, 6E8C60, E1) a disable passed on
/// to each rider of a container whose data says so (OpenContain::ra3PassesDisabledToRiders: PassDisabilityToRiders, not one of
/// IgnoreDisabledBitsForRiders), on till the same frame or off; a rider that is a container passes it on in turn
static void ra3PassDisabledToRiders( ContainModuleInterface *contain, DisabledType type, UnsignedInt frame, Bool on )
{
	// (7AE860, 745A50, 6E8C60, E1) HELD too, though a rider is HELD for good by the container itself (7C6060, 7C6310): the container's timed one
	// writes that deadline over, and its end, or any clearing of the container's, frees the riders where they are, inside (the original's error,
	// kept). CSE_RA3_RIDERS_HELD_OLD=1, and Command & Conquer 3: never HELD
	if( type == DISABLED_HELD && ( Sage::tiberiumGame() || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_RIDERS_HELD_OLD" ) ) ) )
		return;
	if( !RA3OpenContain::passesDisabledToRiders( contain, type ) )
		return;
	const ContainedItemsList *items = contain->getContainedItemsList();
	if( items == nullptr )
		return;
	std::vector<Object *> riders( items->begin(), items->end() );
	for( Object *rider : riders )
		if( rider != nullptr )
		{
			if( on )
				rider->setDisabledUntil( type, frame );
			else
				rider->clearDisabled( type );
		}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::subduedIsFreeze() const
{
	return freezeTypeOn();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::pausesPowersLate() const
{
	return ra3DisablePauseOn();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::pausePowers()
{
	// (rules 4, E146 12-04, spec B: 7AE860's end -> 6DD730(1) -> 70AB10, E1 + E2) a type new on it: each power paused unless one of
	// the disabled bits it has now is one the power ignores (SpecialPowerModule::ra3PausesFor: DisabledTypesToIgnore, HELD by default)
	for( BehaviorModule **m = m_object->getBehaviorModules(); *m; ++m )
		if( RA3SpecialPowerModule *spm = RA3SpecialPowerModule::fromBehavior( *m ) )
			if( spm->ra3PausesFor( m_object->getDisabledFlags() ) )
				spm->pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::weaponsAreClaimed(const Object *obj)
{
	const RA3ObjectExtension *of = get( obj );
	return of != nullptr && of->m_weaponsClaimed;
}

/// (7AE860, 6B1B40, E1; 7C1C90: an IMMOBILE one has no record) the grid says who may claim (claimGoal: not a dead one, one that is HELD already,
/// or one in the air that keeps no place). CSE_RA3_DISABLED_WHO_OLD=1: by the kinds below, as before
static Bool gridSaysWhoClaims()
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	return grid != nullptr && grid->claimsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DISABLED_WHO_OLD")) &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DISABLED_GOAL_OLD"));
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::disabling(DisabledType type, UnsignedInt frame)
{
	if (gridSaysWhoClaims())
	{
		if (frame > TheGameLogic->getFrame())
		{
			RA3Pathfinder *grid = RA3Pathfinder::get();
			grid->noteGoal( m_object );
			grid->claimGoal( m_object, *m_object->getPosition(), (Int)m_object->getLayer() );
		}
		return;
	}
	// (rules 4, the push package P-C, Q5; the coordinator 11-18; IDA round 34 A_p2 Q5: E2 7AE860 7AE890-7AE8C4, E1
	// 6B1B40 / 688470) a disable till a later frame, on every call (before the edge test, whatever the type): the goal claim
	// moves to where the unit stands (6B1B40 with its position and layer: our Pathfinder::updateGoal), not for one dead or a
	// HORDE (6B1B40 only records the cell then). The old goal noted first (688470), claimed again at the end (745A50: enabling).
	// Red Alert 3 does not come here: its grid has the claims, and knows who has a record (7C236B - 7C23AD, E2: not an IMMOBILE one, nor one without a
	// body or with an InactiveBody: RA3PathGrid::recOf) and 6B1B40's question of the AI. This is Command & Conquer 3's, whose own program was not read
	// here, and that of CSE_RA3_PATHGRID_OLD=1 or CSE_RA3_DISABLED_WHO_OLD=1: one with an AI, not an aircraft, not contained.
	// CSE_RA3_DISABLED_GOAL_OLD=1: as before
	if( frame > TheGameLogic->getFrame() && m_object->getAI() != nullptr && !m_object->isKindOf( KINDOF_AIRCRAFT ) && m_object->getContainedBy() == nullptr &&
		!m_object->isEffectivelyDead() && !RA3GameObjectTemplate::of(m_object->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ) &&
		RA3Pathfinder::ra3Rules4Game() &&
		!( CSE_LOGIC_ENV("CSE_RA3_DISABLED_GOAL_OLD") && CSE_LOGIC_ENV("CSE_RA3_DISABLED_GOAL_OLD")[0] == '1' ) &&
		TheAI != nullptr && TheAI->pathfinder() != nullptr )
	{
		if( RA3Pathfinder *grid = RA3Pathfinder::get() )
			grid->noteGoal( m_object );
		TheAI->pathfinder()->updateGoal( m_object, m_object->getPosition(), m_object->getLayer() );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::disabledSet(DisabledType type, Bool was)
{
	if( !was && m_attributeModifiers && m_object->isDisabledByType( type ) )
		m_attributeModifiers->disablingBegins( type );
	if( !was && m_object->isDisabledByType( type ) )
		RA3LifetimeUpdate::ra3NoteDisabled( m_object, type, TRUE );
	// (rules 4, S-A3c; 741020 / 7410F0, E1) a building's unpack paused / resumed as the type comes on / goes off
	if( was != m_object->isDisabledByType( type ) && TheGlobalData->m_ra3Only )
		RA3StructureUnpackUpdate::ra3NoteDisabled( m_object, type, m_object->isDisabledByType( type ) );
	// (rules 4, E91 11-29, GD-5; 7ACFD0 / 7AD0D0, E1) a tech source EMP'd or paralysed, or well again: its receivers
	// look again (RA3TechUpgrade::ra3NoteDisabled; CSE_RA3_DEP_TECH_SOURCE_OLD=1: nothing)
	if( was != m_object->isDisabledByType( type ) )
		RA3TechUpgrade::ra3NoteDisabled( m_object, type, m_object->isDisabledByType( type ) );
	// (Red Alert 3, R10.10): the object scripts' OnPowerOutage (drawn only: the lights off)
	// (rules 4, result-A package 3 D: sent by the low-power callback instead, as 841E40; CSE_RA3_POWERED_KIND_OLD=1: here)
	if( type == DISABLED_UNDERPOWERED && !was && m_object->isDisabledByType( type ) && TheGlobalData->m_ra3Only &&
		!ra3PoweredKindOn() )
		RA3ObjectScripts::powerChanged( m_object, FALSE );
	// (rules 4, result-A package 3 E; R40A-8 / R41B-9: atk20.c 7AE860, E1; masks41 7AEB70 / 7AEBA4, E2) Red Alert 3's status 141
	// POWERED_DOWN_EMP with its type 2 EMP; 145 USER_PARALYZED with its type 1 alone, never with 4 PARALYZED: that slot's is below (here only when
	// CSE_RA3_PARALYZED_SPLIT_OLD=1 has the two in one). Off in clearDisabled (745D27 / 745D59). Their model conditions 379 / 380:
	// RA3DrawableExtension. CSE_RA3_DISABLED_STATUS_OLD=1: none, as before
	if( m_object->isDisabledByType( type ) && ( type == DISABLED_EMP || ( type == DISABLED_PARALYZED && userParalyzed() == type ) ) && ra3DisabledStatusOn() )
		RA3WeaponStatuses::set( m_object, type == DISABLED_PARALYZED ? "USER_PARALYZED" : "POWERED_DOWN_EMP", TRUE );
	// (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the freeze is the original's type 1: status 145
	// USER_PARALYZED with it (7AE860, masks41 7AEB70, E2). CSE_RA3_FREEZE_TYPE_OLD=1: none, as before
	if( m_object->isDisabledByType( type ) && type == DISABLED_SUBDUED && freezeTypeOn() && ra3DisabledStatusOn() )
		RA3WeaponStatuses::set( m_object, "USER_PARALYZED", TRUE );
	// (rules 4, E153 12-05, package 9B Lua: LUA-2 / AP3-7 (c); 7AE860 type 2 sends 19, E1 r40_result_A) EMP coming on:
	// the object scripts' OnPowerOutage (drawn only: a building's lights off). CSE_RA3_EMP_LUA_OLD=1: none, as before
	if( type == DISABLED_EMP && !was && m_object->isDisabledByType( type ) && ra3EmpLuaOn() )
		RA3ObjectScripts::powerChanged( m_object, FALSE );
	// (rules 4, E256 12-14, the fourth cycle's no. 6 DISGUISE_DISABLE_REVEAL: R51-80 = R51E-60, 7AE860 -> 6DD630 -> 753C70 as a
	// bit goes from 0 to 1, E2 + E1) a non-infantry disguised unit revealed by its disabling (RA3DisguiseUpdate::ra3NoteDisabled: the
	// types, the switch CSE_RA3_DISGUISE_DISABLE_REVEAL_OLD)
	if( !was && m_object->isDisabledByType( type ) && TheGlobalData->m_ra3Only )
	{
		RA3SpecialDisguiseUpdate::ra3NoteDisabled( m_object, type );
		RA3MagneticEffectUpdate::ra3NoteDisabled( m_object, type );
		RA3GrapplingHookUpdate::ra3NoteDisabled( m_object, type );
		RA3MovementSpecialPower::ra3NoteDisabled( m_object );
	}
}

//-------------------------------------------------------------------------------------------------
/// LOW_POWER_SHOWN: the original's model condition 381 UNDERPOWERED is a thing of its own, put on and off where the low power is told (841E40, a POWERED one),
/// where its player switches it (7C2E80) and where a building is put down in a low power (7CE3C0), after the disabled type 6 and whatever became of it: a
/// Tesla Coil under IGNORING_POWER_DOWN (200) works at once again (7AE860's end, 7C4400) and still looks UNDERPOWERED; an infiltrated one (7B4770) or a
/// script's (592AE0) has the type and not the look. (E1; Uprising's 850760, 7CDA6C, E2.) CSE_RA3_LOW_POWER_SHOWN_OLD=1: the look is the type's
static Bool lowPowerShownOn() { return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_LOW_POWER_SHOWN_OLD") ); }

/*static*/ void RA3ObjectExtension::showLowPower(Object *obj, Bool low)
{
	if( RA3ObjectExtension *x = get( obj ) )
		x->m_lowPowerShown = low;
}

/*static*/ Bool RA3ObjectExtension::showsLowPower(const Object *obj)
{
	const RA3ObjectExtension *x = lowPowerShownOn() ? get( obj ) : nullptr;
	return x != nullptr ? x->m_lowPowerShown : obj->isKindOf( KINDOF_POWERED ) && obj->isDisabledByType( DISABLED_UNDERPOWERED );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::disabledDone(DisabledType type)
{
	// (rules 4, result-A package 3 B; R40A-6 / R41B-6: atk20.c 7AE860's end, E1) UNDERPOWERED while Red Alert 3's status
	// 200 IGNORING_POWER_DOWN is on (a Tesla coil a Tesla trooper charges: AttributeMod_AlliedTeslaBoost) goes off again at once
	// (745A50(6)). 200 going off does not put it back (nor does the original's: the next low-power callback).
	// CSE_RA3_IGNORE_POWERDOWN_OLD=1: as before
	if( type == DISABLED_UNDERPOWERED && m_object->isDisabledByType( type ) && ra3IgnorePowerDownOn() &&
		RA3WeaponStatuses::isOn( m_object, "IGNORING_POWER_DOWN" ) )
		m_object->clearDisabled( DISABLED_UNDERPOWERED );
	powerMayChange();		// (7AE860 -> 7191D0)
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::enabling(DisabledType type)
{
	// (745A50 -> 6B1E60, E1) first, whatever the type: the goal it had claimed again
	if( RA3Pathfinder *grid = RA3Pathfinder::get() )
		grid->claimNotedGoal( m_object );
	// (Red Alert 3, R5.7): up again after being thrown down (setRA3StandUpFrame)
	// (rules 4, E226 12-11, KNOCKDOWN_NODISABLE) not while a knock-down runs its look on its own frames: a paralysis of another source
	// ending then leaves it alone
	if (type == DISABLED_PARALYZED && TheGlobalData->m_ra3Only && !knockNoDisableOn())
	{
		m_standUpFrame = 0;
		m_object->clearModelConditionState(MODELCONDITION_STUNNED);
		m_object->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::enabled(DisabledType type)
{
	const Bool noticeFirst = RA3TechUpgrade::statusAfterNotice();		// (745CDE)
	if( noticeFirst && type == DISABLED_EMP )
		RA3TechUpgrade::ra3NoteDisabled( m_object, type, FALSE );
	// (rules 4, result-A package 3 E; 745A50 745D27 / 745D59, E2) statuses 145 / 141 off with the type (setDisabledUntil)
	// (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) 145 stays while the other holds (PARALYZED / the freeze)
	if( ( type == DISABLED_PARALYZED || type == DISABLED_EMP ) && ra3DisabledStatusOn() &&
		!( type == DISABLED_PARALYZED && freezeTypeOn() && m_object->isDisabledByType( DISABLED_SUBDUED ) ) )
		RA3WeaponStatuses::set( m_object, type == DISABLED_PARALYZED ? "USER_PARALYZED" : "POWERED_DOWN_EMP", FALSE );
	// (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the thaw: 145 off (745A50(1)) unless a paralysis holds
	if( type == DISABLED_SUBDUED && freezeTypeOn() && ra3DisabledStatusOn() &&
		( userParalyzed() == DISABLED_SUBDUED || !m_object->isDisabledByType( DISABLED_PARALYZED ) ) )
		RA3WeaponStatuses::set( m_object, "USER_PARALYZED", FALSE );
	// (rules 4, S-A3c; 7410F0, E1) the type gone: a building's unpack resumed
	if( TheGlobalData->m_ra3Only )
		RA3StructureUnpackUpdate::ra3NoteDisabled( m_object, type, FALSE );
	RA3LifetimeUpdate::ra3NoteDisabled( m_object, type, FALSE );
	// (rules 4, E91 11-29, GD-5; 7AD0D0, E1) a tech source well again: the receivers within its reach without the upgrade
	// or with a broken source look again (RA3TechUpgrade::ra3NoteDisabled; CSE_RA3_DEP_TECH_SOURCE_OLD=1: nothing)
	if( !( noticeFirst && type == DISABLED_EMP ) )
		RA3TechUpgrade::ra3NoteDisabled( m_object, type, FALSE );
	// (Red Alert 3, R10.10): the object scripts' OnPowerRestore (drawn only: the lights on)
	// (rules 4, result-A package 3 D: sent by the low-power callback instead, as 841E40; CSE_RA3_POWERED_KIND_OLD=1: here)
	if( type == DISABLED_UNDERPOWERED && TheGlobalData->m_ra3Only && !ra3PoweredKindOn() )
		RA3ObjectScripts::powerChanged( m_object, TRUE );
	// (rules 4, E153 12-05, package 9B Lua: LUA-2; 745A50 type 2 off without model condition 381 sends 20, E1; Uprising's 75C52E - 75C553, E2) EMP
	// gone, and it is not to look UNDERPOWERED: OnPowerRestore (the lights on). CSE_RA3_EMP_LUA_OLD=1: none, as before
	if( type == DISABLED_EMP && !( lowPowerShownOn() ? m_lowPowerShown : m_object->isDisabledByType( DISABLED_UNDERPOWERED ) ) && ra3EmpLuaOn() )
		RA3ObjectScripts::powerChanged( m_object, TRUE );
	powerMayChange();		// (745A50 -> 7191D0)
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::passDisabled(ContainModuleInterface *contain, DisabledType type, UnsignedInt frame, Bool on)
{
	if ( !ra3RiderDisableOn() )
		return FALSE;
	ra3PassDisabledToRiders( contain, type, frame, on );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::getUntinted(DisabledMaskType &types) const
{
	// (Red Alert 3, 2026-10-29) Red Alert 3 darkens neither the paralysed nor the falling, and greys a sniped pilot's vehicle a
	// little (its 0x6FBC60: tintDisabled)
	if (!TheGlobalData->m_ra3Only)
		return;
	types.set(DISABLED_PARALYZED);
	types.set(DISABLED_FREEFALL);
	if (freezeTypeOn())	// (E205 12-08, 8f-2: FREEZE_TYPE) nor the freeze (type 1)
		types.set(DISABLED_SUBDUED);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::tintDisabled(DisabledType type, Bool on)
{
	Drawable *draw = m_object->getDrawable();
	if (!TheGlobalData->m_ra3Only || type != DISABLED_UNMANNED || !draw)
		return;
	if (on)
		draw->setTintStatus( TINT_STATUS_UNMANNED );
	else
		draw->clearTintStatus( TINT_STATUS_UNMANNED );
}

//-------------------------------------------------------------------------------------------------
/// (rules 4, E271 12-16, the fifth cycle's no. 7 DISABLE_EXPIRY: R52-37 = R52B-11) see the header
/*static*/ Bool RA3ObjectExtension::disableExpiryOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DISABLE_EXPIRY_OLD");
	return !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3ObjectExtension::purchasePriceOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PURCHASE_PRICE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E271, DISABLE_EXPIRY) TRUE while GameLogic's pass before the updates runs checkDisabledStatus for an object (ra3ExpireDisabled):
/// the types only there. Not saved: set and cleared inside one call
static Bool s_ra3ExpiryPass = FALSE;

/// (E271, DISABLE_EXPIRY) CSE_RA3_DISABLE_EXPIRY_LOG=1: each type the pass takes off, a line (prints only)
static Bool ra3DisableExpiryLog()
{
	static const Bool on = getenv("CSE_RA3_DISABLE_EXPIRY_LOG") != nullptr && getenv("CSE_RA3_DISABLE_EXPIRY_LOG")[0] == '1';
	return on;
}

/// (E271, DISABLE_EXPIRY) see the header
/*static*/ void RA3ObjectExtension::setNoCollisionsUntil(Object *obj, UnsignedInt frame)
{
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );
	make(obj).m_noCollisionsUntil = frame;
}

/*static*/ void RA3ObjectExtension::expireNoCollisions(Object *obj, UnsignedInt now)
{
	const RA3ObjectExtension *x = get(obj);
	if (x == nullptr || x->m_noCollisionsUntil == 0 || now <= x->m_noCollisionsUntil)
		return;
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );
	make(obj).m_noCollisionsUntil = 0;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::expireDisabled(Object *obj)
{
	s_ra3ExpiryPass = TRUE;
	obj->checkDisabledStatus();
	s_ra3ExpiryPass = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::checkDisabledStatus(UnsignedInt now)
{
	// (rules 4, E271 12-16, the fifth cycle's no. 7 DISABLE_EXPIRY: R52-37 = R52B-11, dxp52 745E10, E2) the pass before the
	// frame's updates (expireDisabled): as 745E10, each of the types whose frame has come (now >= it; 745E76 / 745E78) off by
	// clearDisabled (745A50: the powers resumed, the riders', the statuses; the last one off: onDisabledEdge, 7191D0(1)), and nothing
	// else. The knock-down's two frames below are ours by the recordings and stay with the frame's end (R52B-11); so does the PARALYZED a
	// knock-down of the old way holds (CSE_RA3_KNOCKDOWN_NODISABLE_OLD=1: ShockEffect's, its frame the knock-down's own). clearDisabled's
	// own call of m_object function ("in case we just edged") comes here too while the pass runs
	if (s_ra3ExpiryPass)
	{
		for (Int ra3T = 0; ra3T < DISABLED_COUNT; ++ra3T)
		{
			if (!m_object->isDisabledByType((DisabledType)ra3T) || now < m_object->getDisabledUntil((DisabledType)ra3T))
				continue;
			if (ra3T == DISABLED_PARALYZED && !knockNoDisableOn() && m_knockdownUntil != 0 &&
				m_object->getDisabledUntil((DisabledType)ra3T) == m_knockdownUntil)
				continue;
			if (ra3DisableExpiryLog())
				fprintf(stderr, "[disexp] f%u %u %s type %d off before the updates (till %u)\n", now, (unsigned)m_object->getID(),
					m_object->getTemplate()->getName().str(), (int)ra3T, m_object->getDisabledUntil((DisabledType)ra3T));
			m_object->clearDisabled((DisabledType)ra3T);
			disabledMaskOf(m_object).set((DisabledType)ra3T, 0);
		}
		return TRUE;
	}
	// (Red Alert 3, R5.7): thrown down, it lies, then gets up (setStandUpFrame); while it lies it is
	// STUNNED (PhysicsUpdate keeps that when it lands in Red Alert 3 mode)
	// (rules 4, E226 12-11, KNOCKDOWN_NODISABLE: no disable holds it; knockLies is the HEAD's DISABLED_PARALYZED test otherwise)
	if (m_standUpFrame && now >= m_standUpFrame && knockLies(m_object))
	{
		m_standUpFrame = 0;
		m_object->clearModelConditionState(MODELCONDITION_STUNNED);
		m_object->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		m_object->setModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		if (ra3KnockLog())	// (E226 12-11: prints only)
			fprintf(stderr, "[ra3knock] frame %u %s %u: standing up\n", now, m_object->getTemplate()->getName().str(), (unsigned)m_object->getID());
	}
	// (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE) up again at the knock-down's end (the frame the HEAD's
	// PARALYZED ended in: now >= its frame, at the end of the frame), its look off as clearDisabled took it off then
	if (m_knockdownUntil != 0 && now >= m_knockdownUntil && knockNoDisableOn())
	{
		m_standUpFrame = 0;
		m_knockdownUntil = 0;
		m_object->clearModelConditionState(MODELCONDITION_STUNNED);
		m_object->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		if (ra3KnockLog())
			fprintf(stderr, "[ra3knock] frame %u %s %u: up (the knock-down over, no disable)\n", now, m_object->getTemplate()->getName().str(),
				(unsigned)m_object->getID());
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real RA3ObjectExtension::getSurfaceHeight(Real groundHeight) const
{
	// (Red Alert 3): the height above the surface, the sea's where there is water: what floats on it (the ships)
	// or goes under it (the submarines) is not in the air
	const Coord3D *pos = m_object->getPosition();
	Real waterZ;
	if (TheGlobalData->m_ra3Only && m_object->getLayer() == LAYER_GROUND && TheTerrainLogic->isUnderwater( pos->x, pos->y, &waterZ ) && waterZ > groundHeight)
		groundHeight = waterZ;
	return groundHeight;
}

//-------------------------------------------------------------------------------------------------
Real RA3ObjectExtension::getRevealToAllRange(Real range) const
{
	Player *controller = m_object->getControllingPlayer();
	// (CSE_RA3_REDALERT_SIGHT_OLD=1, and Command & Conquer 3) in his red alert everything of a player is seen by all, just itself. Else: redAlertShares
	if( TheGlobalData->m_ra3Only && !isNew( CSE_LOGIC_ENV("CSE_RA3_REDALERT_SIGHT_OLD") ) && RA3Player::of(controller)->getRA3RedAlertManager() &&
	    RA3Player::of(controller)->getRA3RedAlertManager()->isShowAllActive() )
	{
		const Real itself = m_object->getGeometryInfo().getBoundingCircleRadius() + 10.0f;
		if( itself > range )
			range = itself;
	}
	return range;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::getHealthBoxTop(Coord3D &pos) const
{
	// (R10.2 / E273 12-18, HEALTHBOX_OFFSET: R52-31 = R52C-6, 5277A0 / 52EA60, E2): over the highest of its UsedForHealthBox shapes +
	// HealthBoxHeightOffset (default 10; CSE_RA3_HEALTHBOX_OFFSET_OLD=1: +10 when no RA3HealthBoxHeight)
	// (5277A0, 985D00, E1 + E2) by the object's own shapes as they are now (its scale, those that are switched off); the offset may be below 0 (the
	// Statue of Liberty's -400). None in the data has UsedForHealthBox="false". CSE_RA3_BAR_PLACE_OLD=1: by the data's shapes, at least 0
	static const Bool barPlaceSwitch = getenv("CSE_RA3_BAR_PLACE_OLD") != nullptr && getenv("CSE_RA3_BAR_PLACE_OLD")[0] == '1';
	const Bool barPlaceOld = barPlaceSwitch || (!Sage::isRedAlert3Family() && !Sage::sage2PathsOn());
	static const Bool hbOffsetOld = getenv("CSE_RA3_HEALTHBOX_OFFSET_OLD") && getenv("CSE_RA3_HEALTHBOX_OFFSET_OLD")[0] == '1';
	const Bool hbOffsetNew = !hbOffsetOld && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
	if (hbOffsetNew && !barPlaceOld)
		pos.z += RA3GameObjectTemplate::of(m_object->getTemplate()).getHealthBoxOffset() + m_object->getGeometryInfo().getMaxHeightAbovePosition();
	else if (RA3GameObjectTemplate::of(m_object->getTemplate()).getHealthBoxHeight() >= 0.0f)
	{
		if (hbOffsetNew)
			pos.z += RA3GameObjectTemplate::of(m_object->getTemplate()).getHealthBoxHeight();
		else
			pos.z += std::max(0.0f, RA3GameObjectTemplate::of(m_object->getTemplate()).getHealthBoxHeight() - RA3GameObjectTemplate::of(m_object->getTemplate()).getHealthBoxOffset() + 10.0f);
	}
	else if (hbOffsetNew)
	{
		pos.z += std::max(0.0f, m_object->getGeometryInfo().getMaxHeightAbovePosition() + RA3GameObjectTemplate::of(m_object->getTemplate()).getHealthBoxOffset());
	}
	else
	{
		pos.z += m_object->getGeometryInfo().getMaxHeightAbovePosition() + 10;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::getHealthBoxSize(Real size, Real &healthBoxHeight, Real &healthBoxWidth) const
{
	// (R10.2): Red Alert 3's are a little shorter (a construction yard's, 60 by 60: 197 pixels) and taller (a
	// pixel of black around two of colour)
	// (52EA60, E2) 5 high, from 2.5 above its place; its width is its HealthBarTemplate's (RA3UIData::healthBarWidth), this one only without any.
	// CSE_RA3_BAR_PLACE_OLD=1: 4
	static const Bool barPlaceSwitch = getenv("CSE_RA3_BAR_PLACE_OLD") != nullptr && getenv("CSE_RA3_BAR_PLACE_OLD")[0] == '1';
	const Bool barPlaceOld = barPlaceSwitch || (!Sage::isRedAlert3Family() && !Sage::sage2PathsOn());
	if (TheGlobalData->m_ra3Only)
	{
		healthBoxHeight = barPlaceOld ? 4.0f : 5.0f;
		healthBoxWidth = MAX(20.0f, size * 1.64f);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::getDisguise(const ThingTemplate *&as, Int &playerIndex) const
{
	const RA3SpecialDisguiseUpdate *d = RA3SpecialDisguiseUpdate::of( m_object );
	as = d != nullptr ? d->getDisguisedTemplate() : nullptr;
	playerIndex = d != nullptr ? d->getDisguisedPlayerIndex() : -1;
	return as != nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectExtension::getHidden(const Object *viewer, Bool &hidden) const
{
	if ( !TheGlobalData->m_ra3Only )
		return FALSE;
	hidden = RA3Visibility::hiddenInScan( m_object, viewer );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::setAttributeModifierPool(Object *obj, SageAttributeModifierPool *pool)
{
	if (pool != nullptr || get(obj) != nullptr)
		make(obj).m_attributeModifiers = pool;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3ObjectExtension::setWeaponStatuses(Object *obj, RA3WeaponStatuses *ws)
{
	if (ws != nullptr || get(obj) != nullptr)
		make(obj).m_weaponStatuses = ws;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::crcUpgrades(Xfer *xfer)
{
	if (TheGlobalData->m_ra3Only)
		xfer->xferUser(&m_upgradesCompleted, sizeof(m_upgradesCompleted));
}

//-------------------------------------------------------------------------------------------------
Snapshot *RA3ObjectExtension::getExperienceSnapshot()
{
	return m_experienceTracker;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectExtension::xferUpgrades(Xfer *xfer)
{
	if (TheGlobalData->m_ra3Only)
		RA3UpgradeCenter::xferUpgradeMask( xfer, &m_upgradesCompleted );
}

//-------------------------------------------------------------------------------------------------
/** (not asked by the object's own CRC: that sees its upgrades and its experience, as ever) */
void RA3ObjectExtension::crc(Xfer *xfer)
{
	xfer->xferUnsignedInt(&m_standUpFrame);
	xfer->xferUnsignedInt(&m_knockdownUntil);
	xfer->xferReal(&m_purchasePrice);
}

//-------------------------------------------------------------------------------------------------
/** in a save after the object's own (its experience and its upgrades at their places in that). The weapons' states of this
	* frame, the pose history and the view cells are not saved, as the original's */
void RA3ObjectExtension::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 10;	// 8: any hit kept, not only a kill; 9: a shock wave's push too; 10: whether it looks UNDERPOWERED
	//	// 2: its first owner; 3: how long it has NO_COLLISIONS; 4: its shots in a row, its loss counted; 5: in no team; 6: a kill kept; 7: till when, and its place among the things kept
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE) the knock-down's frames: no disable holds them now
	// (checkDisabledStatus)
	xfer->xferUnsignedInt(&m_standUpFrame);
	xfer->xferUnsignedInt(&m_knockdownUntil);
	xfer->xferReal(&m_purchasePrice);

	Bool hasStatuses = m_weaponStatuses != nullptr;
	xfer->xferBool(&hasStatuses);
	if (hasStatuses)
	{
		if (m_weaponStatuses == nullptr)
			m_weaponStatuses = new RA3WeaponStatuses(m_object);
		m_weaponStatuses->xfer(xfer);
	}

	// a new building on the sea not looked at yet
	Bool unsettled = RA3BuildabilityGrid::isUnsettled(m_object);
	xfer->xferBool(&unsettled);
	if (xfer->getXferMode() == XFER_LOAD)
		RA3BuildabilityGrid::setUnsettled(m_object, unsettled);
	if (version >= 2)
		xfer->xferInt(&m_firstOwner);
	if (version >= 3)
		xfer->xferUnsignedInt(&m_noCollisionsUntil);
	if (version >= 4)
	{
		xfer->xferInt(&m_shotsInRow);
		xfer->xferObjectID(&m_shotVictim);
		xfer->xferBool(&m_scored);
	}
	if (version >= 5)
	{
		xfer->xferBool(&m_inNoTeam);
		if (m_inNoTeam && xfer->getXferMode() == XFER_LOAD)
			leaveTeam();		// (the object has just put it into the list)
	}
	if (version >= 6)
	{
		xfer->xferBool(&m_killKept);
		xfer->xferInt(&m_keptDamageType);
		xfer->xferInt(&m_keptDeathType);
	}
	if (version >= 7)
	{
		xfer->xferUnsignedInt(&m_keptFrame);
		xfer->xferUnsignedInt(&m_keptOrder);
	}
	if (version >= 8)
		xferKeptHits(xfer);
	if (version >= 9)
	{
		Int shocks = (Int)m_keptShocks.size();
		xfer->xferInt(&shocks);
		if (xfer->getXferMode() == XFER_LOAD)
			m_keptShocks.assign(shocks, Shock());
		for (Shock &shock : m_keptShocks)
		{
			xfer->xferCoord3D(&shock.way);
			xfer->xferCoord3D(&shock.from);
			xfer->xferReal(&shock.amount);
			xfer->xferReal(&shock.radius);
			xfer->xferReal(&shock.taperOff);
			xfer->xferReal(&shock.zMult);
			xfer->xferUnsignedInt(&shock.frame);
			xfer->xferUnsignedInt(&shock.order);
		}
	}
	if (version >= 10)
		xfer->xferBool(&m_lowPowerShown);
	else	// (the object's own disabled types are read before this)
		m_lowPowerShown = m_object->isKindOf(KINDOF_POWERED) && m_object->isDisabledByType(DISABLED_UNDERPOWERED);
}

