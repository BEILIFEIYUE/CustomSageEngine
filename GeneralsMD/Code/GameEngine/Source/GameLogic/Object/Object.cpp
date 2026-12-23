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

// FILE Object.cpp ////////////////////////////////////////////////////////////////////////////////
// Simple base object
// Author: Michael S. Booth, October 2000
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#define DEFINE_WEAPONCONDITIONMAP
#include "Common/BitFlagsIO.h"
#include "Common/BuildAssistant.h"
#include "Common/Dict.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/ModuleFactory.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#if RTS_GENERALS && RETAIL_COMPATIBLE_CRC
#include "Common/TunnelTracker.h"
#endif
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "Common/PerfTimer.h"

#include "GameClient/Anim2D.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "Common/LogicSwitch.h"	// OpenCNC (the push package P-C, Q5): GGC_LOGIC_ENV
#include "Common/RA3GlobalSettings1C.h"	// OpenCNC (rules 4, Phase 1C: RegisteredObjectSet & HandicapPercent)
#include "Common/SageGame.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/FiringTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Scripts.h"

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/AutoHealBehavior.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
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
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"	// OpenCNC (rules 4, E178 12-06, MCB1-5: ra3TurnedTo)
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponSetUpdate.h"
#include "GameLogic/Module/RA3SquishCollide.h"
#include "GameLogic/Module/RA3TechUpgrade.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/RA3OpenContain.h"	// (rules 4, result-A package 3 C: passesDisabledToRiders)
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, result-A package 3 B / E)
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameLogic/Module/PowerPlantUpgrade.h"
#include "GameLogic/Module/RA3PowerUpgrade.h"
#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RadarUpgrade.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/StatusDamageHelper.h"
#include "GameLogic/Module/StickyBombUpdate.h"
#include "GameLogic/Module/SubdualDamageHelper.h"
#include "GameLogic/Module/TempWeaponBonusHelper.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/UpgradeModule.h"

#include "GameLogic/Object.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"	// OpenCNC (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD)
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"	// OpenCNC (rules 4, E256 12-14, DISGUISE_DISABLE_REVEAL) ra3NoteDisabled
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/RadarUpdate.h"
#include "GameLogic/Module/PowerPlantUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"	// OpenCNC (rules 4, E138 12-01) RA3Suppression
#include "GameLogic/Module/RA3BombardAreaUpdate.h"
#include "GameLogic/Module/RA3ReplaceDrawModuleBehavior.h"

#include "Common/CRCDebug.h"
#include "Common/MiscAudio.h"
#include "Common/AudioEventInfo.h"
#include "Common/DynamicAudioEventInfo.h"


#ifdef DEBUG_OBJECT_ID_EXISTS
ObjectID TheObjectIDToDebug = INVALID_ID;
#endif

// ------------------------------------------------------------------------------------------------
static const ModelConditionFlags s_allWeaponFireFlags[WEAPONSLOT_COUNT] =
{
	MAKE_MODELCONDITION_MASK5(
		MODELCONDITION_FIRING_A,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_A,
		MODELCONDITION_RELOADING_A,
		MODELCONDITION_PREATTACK_A,
		MODELCONDITION_USING_WEAPON_A
	),
	MAKE_MODELCONDITION_MASK5(
		MODELCONDITION_FIRING_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_RELOADING_B,
		MODELCONDITION_PREATTACK_B,
		MODELCONDITION_USING_WEAPON_B
	),
	MAKE_MODELCONDITION_MASK5(
		MODELCONDITION_FIRING_C,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C,
		MODELCONDITION_RELOADING_C,
		MODELCONDITION_PREATTACK_C,
		MODELCONDITION_USING_WEAPON_C
	)
};

//-------------------------------------------------------------------------------------------------
extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
AsciiString DebugDescribeObject(const Object *obj)
{
	if (!obj)
		return "<No Object>";

	AsciiString ret;

	if (obj->getName().isNotEmpty())
	{
		ret.format("Object %d (%s) [%s, owned by player %d (%ls)]",
			obj->getID(), obj->getName().str(), obj->getTemplate()->getName().str(),
			obj->getControllingPlayer()->getPlayerIndex(),
			obj->getControllingPlayer()->getPlayerDisplayName().str());
	}
	else
	{
		ret.format("Object %d [%s, owned by player %d (%ls)]",
			obj->getID(), obj->getTemplate()->getName().str(),
			obj->getControllingPlayer()->getPlayerIndex(),
			obj->getControllingPlayer()->getPlayerDisplayName().str());
	}

	return ret;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Object::Object( const ThingTemplate *tt, const ObjectStatusMaskType &objectStatusMask, Team *team ) :
	Thing(tt),
	m_indicatorColor(0),
	m_ai(nullptr),
	m_physics(nullptr),
	m_geometryInfo(tt->getTemplateGeometryInfo()),
	m_containedBy(nullptr),
	m_xferContainedByID(INVALID_ID),
	m_containedByFrame(0),
	m_behaviors(nullptr),
	m_body(nullptr),
	m_contain(nullptr),
  m_stealth(nullptr),
	m_partitionData(nullptr),
	m_radarData(nullptr),
	m_drawable(nullptr),
	m_next(nullptr),
	m_prev(nullptr),
	m_team(nullptr),
	m_experienceTracker(nullptr),
	m_firingTracker(nullptr),
	m_repulsorHelper(nullptr),
	m_statusDamageHelper(nullptr),
	m_tempWeaponBonusHelper(nullptr),
	m_subdualDamageHelper(nullptr),
	m_smcHelper(nullptr),
	m_wsHelper(nullptr),
	m_defectionHelper(nullptr),
	m_partitionLastLook(nullptr),
	m_partitionRevealAllLastLook(nullptr),
	m_partitionLastShroud(nullptr),
	m_partitionLastThreat(nullptr),
	m_partitionLastValue(nullptr),
	m_smcUntil(NEVER),
	m_privateStatus(0),
	m_formationID(NO_FORMATION_ID),
	m_isReceivingDifficultyBonus(FALSE),
	m_singleUseCommandUsed(FALSE),
	m_scriptStatus(0),
	m_enteredOrExitedFrame(0),
	m_visionSpiedMask (PLAYERMASK_NONE),
	m_numTriggerAreasActive(0)
{
#if defined(RTS_DEBUG)
	m_hasDiedAlready = false;
#endif
	//Modules have not been created yet!
	m_modulesReady = false;

	// Force the thing template to use the most overridden version of itself - jkmcd
	// Note that after this, the object will be using m_template, which forces the usage of the
	// most overridden version of tt, so this is okay.
	tt = (const ThingTemplate *) tt->getFinalOverride();

	Int i, modIdx;
	AsciiString modName;

	m_formationOffset.x = m_formationOffset.y = 0.0f;
	m_iPos.zero();
	for (i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		m_visionSpiedBy[i] = 0;
	}

	for( i = 0; i < DISABLED_COUNT; i++ )
	{
		m_disabledTillFrame[ i ] = NEVER;
	}

	m_weaponBonusCondition = 0;
	m_curWeaponSetFlags.clear();
	// OpenCNC (rules 4, E233 12-12, L7 FIELD_FIRESTATUS) no weapon state entered, none kept before a frame's first change yet
	for( i = 0; i < WEAPONSLOT_COUNT; i++ )
		m_ra3WeaponState[ i ] = m_ra3WeaponStateBefore[ i ] = (Byte)WSF_INVALID;
	m_ra3WeaponStateBeforeFrame = 0xFFFFFFFF;

	// sanity
	if( TheGameLogic == nullptr || tt == nullptr )
	{

		assert( 0 );
		return;

	}

	// Object's set of these persist for the life of the object.
	m_partitionLastLook = newInstance(SightingInfo);
	m_partitionLastLook->reset();
	m_partitionRevealAllLastLook = newInstance(SightingInfo);
	m_partitionRevealAllLastLook->reset();
	m_partitionLastShroud = newInstance(SightingInfo);
	m_partitionLastShroud->reset();
	m_partitionLastThreat = newInstance(SightingInfo);
	m_partitionLastThreat->reset();
	m_partitionLastValue = newInstance(SightingInfo);
	m_partitionLastValue->reset();

	// must set ID to zero, since some of these set methods
	// will cause network messages to be sent
	// which use this ID.
	m_id = INVALID_ID;
	m_producerID = INVALID_ID;
	m_builderID = INVALID_ID;

	m_status = objectStatusMask;
	m_layer = LAYER_GROUND;

	m_group = nullptr;

	m_constructionPercent = CONSTRUCTION_COMPLETE;  // complete by default

	m_visionRange = tt->friend_calcVisionRange();
	m_shroudClearingRange = tt->friend_calcShroudClearingRange();
	if( m_shroudClearingRange == -1.0f )
		m_shroudClearingRange = m_visionRange;// Backwards compatible, and perfectly logical default to assign
	m_shroudRange = 0.0f;

	m_singleUseCommandUsed = false;

	// assign unique object id
	setID( TheGameLogic->allocateObjectID() );

	//
	// allocate any modules we need to, we should keep
	// this at or near the end of the drawable construction so that we have
	// all the valid data about the thing when we create the module
	//
	Int totalModules = tt->getBehaviorModuleInfo().getCount() + NUM_SLEEP_HELPERS;  // need to take into account all the helper modules

	// allocate the publicModule arrays
// pool[]ify
	m_behaviors = MSGNEW("ModulePtrs") BehaviorModule*[totalModules + 1];
	BehaviorModule** curB = m_behaviors;
	const ModuleInfo& mi = tt->getBehaviorModuleInfo();

	// set m_team to null before the first call, to avoid naughtiness...
	// If no team is specified in the constructor, then assign the object
	// to the neutral team.
	setTeam(team ? team : ThePlayerList->getNeutralPlayer()->getDefaultTeam());

	// the helpers are done first -- even before Behaviors! -- in case a module needs
	// to call something that uses them.
	static const NameKeyType smcHelperModuleDataTagNameKey = NAMEKEY( "ModuleTag_SMCHelper" );
	static ObjectSMCHelperModuleData smcModuleData;
	smcModuleData.setModuleTagNameKey( smcHelperModuleDataTagNameKey );
	m_smcHelper = newInstance(ObjectSMCHelper)(this, &smcModuleData);
	*curB++ = m_smcHelper;

	//Inactive bodies can't take special damage since they can't take damage
	Bool isInactiveBody = FALSE;
	for( Int infoIndex = 0; infoIndex < mi.getCount(); ++infoIndex )
	{
		modName = mi.getNthName(infoIndex);
		if (modName.isEmpty())
			continue;

		if( modName.compare("InactiveBody") == 0 )
		{
			isInactiveBody = TRUE;
			break;
		}
	}

	if( !isInactiveBody )
	{
		static const NameKeyType statusHelperModuleDataTagNameKey = NAMEKEY( "ModuleTag_StatusDamageHelper" );
		static StatusDamageHelperModuleData statusModuleData;
		statusModuleData.setModuleTagNameKey( statusHelperModuleDataTagNameKey );
		m_statusDamageHelper = newInstance(StatusDamageHelper)(this, &statusModuleData);
		*curB++ = m_statusDamageHelper;

		static const NameKeyType subdualHelperModuleDataTagNameKey = NAMEKEY( "ModuleTag_SubdualDamageHelper" );
		static SubdualDamageHelperModuleData subdualModuleData;
		subdualModuleData.setModuleTagNameKey( subdualHelperModuleDataTagNameKey );
		m_subdualDamageHelper = newInstance(SubdualDamageHelper)(this, &subdualModuleData);
		*curB++ = m_subdualDamageHelper;
	}

	if (TheAI != nullptr &&
			TheAI->getAiData()->m_enableRepulsors &&
			isKindOf(KINDOF_CAN_BE_REPULSED))
	{
		// if we can ever be a temporary-repulsor, make a repulsor helper. (srj)
		static const NameKeyType repulsorHelperModuleDataTagNameKey = NAMEKEY( "ModuleTag_RepulsorHelper" );
		static ObjectRepulsorHelperModuleData repulsorModuleData;
		repulsorModuleData.setModuleTagNameKey( repulsorHelperModuleDataTagNameKey );
		m_repulsorHelper = newInstance(ObjectRepulsorHelper)(this, &repulsorModuleData);
		*curB++ = m_repulsorHelper;
	}

	/** @todo srj -- figure out how to create this only on demand.
		currently we don't have a good way to add/remove update modules from
		an object on-the-fly, so we fake it here, and just skip the creation
		if it is impossible for this object to ever defect... */

	// shrubbery cannot defect. no, really.
	if (!tt->isKindOf(KINDOF_SHRUBBERY))
	{
		static const NameKeyType defectionModuleDataTagNameKey = NAMEKEY( "ModuleTag_DefectionHelper" );
		static ObjectDefectionHelperModuleData defectionModuleData;
		defectionModuleData.setModuleTagNameKey( defectionModuleDataTagNameKey );
		m_defectionHelper = newInstance(ObjectDefectionHelper)(this, &defectionModuleData);
		*curB++ = m_defectionHelper;
	}

	if (tt->canPossiblyHaveAnyWeapon())
	{
		// we only need a firingtracker and wshelper if we can possibly have a weapon.
		static const NameKeyType weaponStatusModuleDataTagNameKey = NAMEKEY( "ModuleTag_WeaponStatusHelper" );
		static ObjectWeaponStatusHelperModuleData weaponStatusModuleData;
		weaponStatusModuleData.setModuleTagNameKey( weaponStatusModuleDataTagNameKey );
		m_wsHelper = newInstance(ObjectWeaponStatusHelper)(this, &weaponStatusModuleData);
		*curB++ = m_wsHelper;

		static const NameKeyType firingTrackerModuleDataTagNameKey = NAMEKEY( "ModuleTag_FiringTrackerHelper" );
		static FiringTrackerModuleData firingTrackerModuleData;
		firingTrackerModuleData.setModuleTagNameKey( firingTrackerModuleDataTagNameKey );
		m_firingTracker = newInstance(FiringTracker)(this, &firingTrackerModuleData);
		*curB++ = m_firingTracker;

		static const NameKeyType tempWeaponBonusHelperModuleDataTagNameKey = NAMEKEY( "ModuleTag_TempWeaponBonusHelper" );
		static TempWeaponBonusHelperModuleData tempWeaponBonusModuleData;
		tempWeaponBonusModuleData.setModuleTagNameKey( tempWeaponBonusHelperModuleDataTagNameKey );
		m_tempWeaponBonusHelper = newInstance(TempWeaponBonusHelper)(this, &tempWeaponBonusModuleData);
		*curB++ = m_tempWeaponBonusHelper;
	}

	// behaviors are always done first, so they get into the publicModule arrays
	// before anything else.
	for (modIdx = 0; modIdx < mi.getCount(); ++modIdx)
	{
		modName = mi.getNthName(modIdx);
		if (modName.isEmpty())
			continue;

		// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the marked first AI module (the Sea-wing's AIUpdate) is made under rules 4 only
		// (AIUpdateInterface::ra3FirstModuleOn); otherwise the object is as before (its JetAIUpdate the only AI module)
		if (mi.getNthData(modIdx) != nullptr && mi.getNthData(modIdx)->ra3IsFirstAIModuleData() && !RA3AIUpdateInterface::ra3FirstModuleOn())
			continue;
		if (mi.getNthData(modIdx) != nullptr && !Object::ra3MultiContainOn() && TheNameKeyGenerator != nullptr)
		{
			const AsciiString tagStr = TheNameKeyGenerator->keyToName(mi.getNthData(modIdx)->getModuleTagNameKey());
			if (strncmp(tagStr.str(), "ModuleTag_RA3Aux", 16) == 0)
				continue;
		}

		BehaviorModule* newMod = (BehaviorModule*)TheModuleFactory->newModule(this, modName, mi.getNthData(modIdx), MODULETYPE_BEHAVIOR);
		*curB++ = newMod;

		BodyModuleInterface* body = newMod->getBody();
		if (body)
		{
			DEBUG_ASSERTCRASH(m_body == nullptr, ("Duplicate bodies"));
			m_body = body;
		}

		ContainModuleInterface* contain = newMod->getContain();
		if (contain)
		{
			const Bool isAuxRoleContain = RA3OpenContain::isEngineerContain(contain) || RA3OpenContain::isInfiltratorContain(contain) || RA3OpenContain::isSlaughterContain(contain);
			const Bool curIsAuxRole = m_contain != nullptr &&
				(RA3OpenContain::isEngineerContain(m_contain) || RA3OpenContain::isInfiltratorContain(m_contain) || RA3OpenContain::isSlaughterContain(m_contain));
			if (m_contain == nullptr || (curIsAuxRole && !isAuxRoleContain))
				m_contain = contain;
			m_contains.push_back(contain);
		}

    StealthUpdate* stealth = (StealthUpdate*)newMod->getStealth();
    if ( stealth )
    {
      DEBUG_ASSERTCRASH( m_stealth == nullptr, ("DuplicateStealthUpdates!") );
      m_stealth = stealth;
    }


		AIUpdateInterface* ai = newMod->getAIUpdateInterface();
		if (ai)
		{
			const RA3AIUpdateInterface *ra3New = RA3AIUpdateInterface::fromAI(ai);
			const RA3AIUpdateInterface *ra3Cur = RA3AIUpdateInterface::fromAI(m_ai);
			if( m_ai && !(ra3New && ra3New->ra3IsFirstAIModule()) && !(ra3Cur && ra3Cur->ra3IsFirstAIModule()) )
			{
				DEBUG_ASSERTCRASH( m_ai == nullptr, ("%s has more than one AI module. This is illegal!", getTemplate()->getName().str()) );
			}
			// (rules 4, E168 12-06, FIRSTMODULE; 79D530) the marked first AI module stays the object's AI
			if( m_ai == nullptr || !(ra3Cur && ra3Cur->ra3IsFirstAIModule()) )
				m_ai = ai;
		}

		static NameKeyType key_PhysicsUpdate = NAMEKEY("PhysicsBehavior");
		static NameKeyType key_RA3PhysicsBehavior = NAMEKEY("RA3PhysicsBehavior");
		if (newMod->getModuleNameKey() == key_PhysicsUpdate || newMod->getModuleNameKey() == key_RA3PhysicsBehavior)
		{
			DEBUG_ASSERTCRASH(m_physics == nullptr, ("You should never have more than one Physics module (%s)",getTemplate()->getName().str()));
			m_physics = (PhysicsBehavior*)newMod;
		}
	}

	*curB = nullptr;

	AIUpdateInterface *ai = getAIUpdateInterface();
	if (ai) {
		ai->setAttitude(getTeam()->getPrototype()->getTemplateInfo()->m_initialTeamAttitude);
		if (m_team && m_team->getPrototype() && m_team->getPrototype()->getAttackPriorityName().isNotEmpty()) {
			AsciiString name = m_team->getPrototype()->getAttackPriorityName();
			const AttackPriorityInfo *info = TheScriptEngine->getAttackInfo(name);
			if (info && info->getName().isNotEmpty()) {
				ai->setAttackInfo(info);
			}
		}
	}

	// allocate experience tracker (standalone RA3ExperienceTracker for RA3/Uprising, Zero Hour ExperienceTracker otherwise)
	const Player* controller = getControllingPlayer();
	if (TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
	{
		m_experienceTracker = nullptr;
		m_ra3ExperienceTracker = newInstance(RA3ExperienceTracker)(this);
		if (controller)
			m_ra3ExperienceTracker->setVeterancyLevel(controller->getProductionVeterancyLevel(getTemplate()->getName()));
	}
	else
	{
		m_ra3ExperienceTracker = nullptr;
		m_experienceTracker = newInstance(ExperienceTracker)(this);
		m_experienceTracker->setVeterancyLevel(controller->getProductionVeterancyLevel(getTemplate()->getName()));
	}

	/// allow for inter-Module resolution
	for (BehaviorModule** b = m_behaviors; *b; ++b)
	{
		// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) an AI module that is not the object's (the Sea-wing's JetAIUpdate) is made as the
		// object's AI for its own creation (its machine's hosted jet rows ask getAI() for it: RA3FsmTable), then asleep for good
		// (722700). An object with one AI module: as before
		AIUpdateInterface *ra3OwnAI = (*b)->getAIUpdateInterface();
		AIUpdateInterface *ra3TheAI = m_ai;
		if (ra3OwnAI != nullptr && ra3OwnAI != ra3TheAI)
			m_ai = ra3OwnAI;
		(*b)->onObjectCreated();
		m_ai = ra3TheAI;
		if (ra3OwnAI != nullptr && ra3OwnAI != ra3TheAI)
			if (RA3AIUpdateInterface *ra3SleepAI = RA3AIUpdateInterface::fromAI(ra3OwnAI))
				ra3SleepAI->ra3SleepForGood();
	}
	RA3WeaponStatuses::initForObject( this );

	m_numTriggerAreasActive = 0;
	m_enteredOrExitedFrame = 0;
	m_isSelectable = tt->isKindOf(KINDOF_SELECTABLE);

	m_healthBoxOffset.zero();// this is used for units that are amorphous, like angry mob

	//Modules have now been completely created!
	m_modulesReady = true;

	TheRadar->addObject( this );

	// register the object with the GameLogic
	TheGameLogic->registerObject( this );

	//disable occlusion for some time after object is created to allow them to exit the factory/building.
	m_safeOcclusionFrame = TheGameLogic->getFrame()+tt->getOcclusionDelay();


	m_soleHealingBenefactorID = INVALID_ID; ///< who is the only other object that can give me this non-stacking heal benefit?
	m_soleHealingBenefactorExpirationFrame = 0; ///< on what frame can I accept healing (thus to switch) from a new benefactor

	// TheSuperHackers @bugfix Mauller/xezon 02/08/2025 sendObjectCreated needs calling before CreateModule's are initialized to prevent drawable related crashes
	// This predominantly occurs with the veterancy create module when the chemical suits upgrade is unlocked as it tries to set the terrain decal.

	// emit message announcing object's creation
	TheGameLogic->sendObjectCreated( this );

	// OpenCNC (Red Alert 3, R10.10): the game's object scripts' OnCreated (what they do is drawn only: the drawable is made)
	if (TheGlobalData->m_ra3Only)
		RA3ObjectScripts::created( this );

	// OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1) Red Alert 3's suppression looks at it when its GameObject has a SuppressionUpdate
	// (RA3Suppression; GGC_RA3_SUPPRESSION_OLD=1: none)
	if (TheGlobalData->m_ra3Only)
		RA3Suppression::created( this );
}

//-------------------------------------------------------------------------------------------------
/** Emit message announcing object's creation
 * Note: Have to do this in virtual init() method because virtual methods
 * don't become virtual until AFTER the constructor has completed, and we
 * need to send our type in this message via virtual getType(). */
//-------------------------------------------------------------------------------------------------
void Object::initObject()
{
	// Weapons & Damage -------------------------------------------------------------------------------------------------
	// Force the initial weapon set to be instantiated & reloaded.

	//GS No Bad Wrong
	// The flags are constructed to empty, and between then and now they may be set in valid ways by onCreate modules.
	// We don't want to blow that away.  updateWeaponSet is safe to call on its own, so I will move that to the end.
//	m_curWeaponSetFlags.clear();
//	m_weaponSet.updateWeaponSet(this);
//	m_weaponBonusCondition = 0;

	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
		m_lastWeaponCondition[i] = WSF_INVALID;

	// If I have a valid team assigned, I can run through my Upgrade modules with his flags
	updateUpgradeModules();

	//If the player has battle plans (America Strategy Center), then apply those bonuses
	//to this object if applicable. Internally it validates certain kinds of objects.
	const Player* controller = getControllingPlayer();
	if (controller)
	{
		if (!getReceivingDifficultyBonus() && TheScriptEngine->getObjectsShouldReceiveDifficultyBonus())
		{
			setReceivingDifficultyBonus(TRUE);
		}

		if (controller->getNumBattlePlansActive() > 0)
		{
			controller->applyBattlePlanBonusesForObject( this );
		}
	}
	RA3GlobalSettings1C::applyObjectHandicapModifier(this);
	RA3GlobalSettings1C::onObjectAdded(this);


	//For each special power module that we have, add it's type to the specialpower bits. This is
	//for optimal access later.
	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		SpecialPowerModuleInterface* sp = (*m)->getSpecialPower();
		if (!sp)
			continue;

		const SpecialPowerTemplate *spTemplate = sp->getSpecialPowerTemplate();
		if( spTemplate )
		{
			SET_SPECIALPOWERMASK( m_specialPowerBits, spTemplate->getSpecialPowerType() );
		}
	}

	// Kris -- All missiles must be projectiles! This is the perfect place to assert them!
	// srj: yes, but only in debug...
#if defined(RTS_DEBUG)
	if( !isKindOf( KINDOF_PROJECTILE ) )
	{
		if( isKindOf( KINDOF_SMALL_MISSILE ) || isKindOf( KINDOF_BALLISTIC_MISSILE ) )
		{
			//Warning only...
			DEBUG_CRASH( ("Missile %s must also be a KindOf = PROJECTILE in addition to being either a SMALL_MISSILE or PROJECTILE_MISSILE -- call Kris (36844) for questions!", getTemplate()->getName().str() ) );
		}
	}
#endif
	if (!isKindOf(KINDOF_PROJECTILE) && !isKindOf(KINDOF_INERT)) {
		// Notify script conditions to update conditions that consider unit counts.
		// We ignore projectiles cause they are frequently created & destroyed, and are not
		// of general interest.  Normal unit count tests consider tanks or infantry or planes, etc. jba.
		TheScriptEngine->notifyOfObjectCreationOrDestruction();
		TheGameLogic->updateObjectsChangedTriggerAreas();
	}

	// Everything (like weaponSet flags) is inited, so check if the WeaponSet needs to change.
	m_weaponSet.updateWeaponSet(this);
	// OpenCNC (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD: R47T-18 / R47T3-11, E3) its toggles' state 0 reload now its weapons are made
	// (742470 first, then 7CB660 -> 7A8420: two draws a random reload). GGC_RA3_TOGGLE_BIRTH_RELOAD_OLD=1: nothing
	RA3ToggleAbilityUpdate::ra3BirthReload(this);
	// OpenCNC (rules 4, E257 12-14, STORE_CONSUME: R51-62, 77C770 -> 6E5630(&n, ConsumeItem), E2) a RenderStoredThingTemplate with ConsumeItem
	// (the Orbital Refuse's random debris) takes the last of its player's store as it is made. GGC_RA3_STORE_CONSUME_OLD=1: nothing
	RA3ReplaceDrawModuleBehavior::applyOnBirth(this);

	if( isKindOf( KINDOF_MINE ) || isKindOf( KINDOF_BOOBY_TRAP ) || isKindOf( KINDOF_DEMOTRAP ) )
	{
		ThePlayerList->getNeutralPlayer()->getAcademyStats()->recordMine();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Object::~Object()
{

	// tell the AI the building is gone
	/// @todo Generalize the notion of objects entering and leaving the world, so we don't have to special case this
	TheAI->pathfinder()->removeObjectFromPathfindMap( this );

	if (!isKindOf(KINDOF_PROJECTILE) && !isKindOf(KINDOF_INERT)) {
		// Notify script conditions to update conditions that consider unit counts.
		// We ignore projectiles cause they are frequently created & destroyed, and are not
		// of general interest.  Normal unit count tests consider tanks or infantry or planes, etc. jba.
		TheGameLogic->updateObjectsChangedTriggerAreas();
		TheScriptEngine->notifyOfObjectCreationOrDestruction();
	}

	//
	// remove from radar before we null out the team ... the order of ops are critical here
	// because the radar code will sometimes look at the team info and it is assumed through
	// the team and player code that the team is valid
	//
	if( m_radarData )
		TheRadar->removeObject( this );

	// emit message announcing object's destruction. Again, order is important; we must do this
	// before wiping out the team.
	TheGameLogic->sendObjectDestroyed( this );

	// empty the team
	setTeam( nullptr );

	// Object's set of these persist for the life of the object.
	deleteInstance(m_partitionLastLook);
	m_partitionLastLook = nullptr;
	deleteInstance(m_partitionRevealAllLastLook);
	m_partitionRevealAllLastLook = nullptr;
	deleteInstance(m_partitionLastShroud);
	m_partitionLastShroud = nullptr;
	deleteInstance(m_partitionLastThreat);
	m_partitionLastThreat = nullptr;
	deleteInstance(m_partitionLastValue);
	m_partitionLastValue = nullptr;

	// remove the object from the partition system if present
	if( m_partitionData )
		ThePartitionManager->unRegisterObject( this );

	// if we are in a group, remove us
	leaveGroup();

	// note, do NOT free these, there are just a shadow copy!
	m_ai = nullptr;
	m_physics = nullptr;

	// delete any modules present
	for (BehaviorModule** b = m_behaviors; *b; ++b)
	{
		deleteInstance(*b);
		*b = nullptr;	// in case other modules call findModule from their dtor!
	}

	delete [] m_behaviors;
	m_behaviors = nullptr;

	RA3WeaponStatuses::destroyForObject(this);
	if (TheRA3DOTManager && m_id != INVALID_ID)
		TheRA3DOTManager->clearForObject(m_id);

	deleteInstance(m_experienceTracker);
	m_experienceTracker = nullptr;
	deleteInstance(m_ra3ExperienceTracker);
	m_ra3ExperienceTracker = nullptr;

	// we don't need to delete these, there were deleted on the m_behaviors list
	m_firingTracker = nullptr;
	m_repulsorHelper = nullptr;

	m_statusDamageHelper = nullptr;
	m_tempWeaponBonusHelper = nullptr;
	m_subdualDamageHelper = nullptr;
	m_smcHelper = nullptr;
	m_wsHelper = nullptr;
	m_defectionHelper = nullptr;

	// reset id to zero so we never mistaken grab "dead" objects
	m_id = INVALID_ID;

	// Instead of removing it from the named cache, notify the script engine that it has died.
	// The script engine will remove it from the cache if necessary. The script engine needs to take
	// a crack at this in case it is the current "This Object" pointer.
	TheScriptEngine->notifyOfObjectDestruction(this);
}

//-------------------------------------------------------------------------------------------------
/// this object now contained in "containedBy"
//-------------------------------------------------------------------------------------------------
void Object::onContainedBy( Object *containedBy )
{
	setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNSELECTABLE ) );
	ContainModuleInterface *cm = containedBy ? containedBy->findContainingModule(this) : nullptr;
	if (cm && cm->isEnclosingContainerFor(this))
		setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
	else
		clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
	m_containedBy = containedBy;
	m_containedByFrame = TheGameLogic->getFrame();

	DEBUG_ASSERTCRASH(containedBy == nullptr || !containedBy->isDestroyed(),
		("Object::onContainedBy - Adding to a destroyed container"));

  handlePartitionCellMaintenance(); // which should unlook me now that I am contained

}

//-------------------------------------------------------------------------------------------------
/// this object no longer contained in "containedBy"
//-------------------------------------------------------------------------------------------------
void Object::onRemovedFrom( Object *removedFrom )
{
	clearStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE ) );
	m_containedBy = nullptr;
	m_containedByFrame = 0;

  handlePartitionCellMaintenance(); // get a clean look, now that I am outdoors, again

}

#if RTS_GENERALS && RETAIL_COMPATIBLE_CRC
//-------------------------------------------------------------------------------------------------
void Object::removeFromTunnelContain()
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		TunnelTracker* tracker = ThePlayerList->getNthPlayer(i)->getTunnelSystem();
		if (tracker && tracker->removeFromContain(this))
		{
			break;
		}
	}

	onRemovedFrom(nullptr);
}
#endif

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Int Object::getTransportSlotCount() const
{
	Int count = getTemplate()->getRawTransportSlotCount();
	ContainModuleInterface* contain = getContain();
	if ( contain && contain->isSpecialZeroSlotContainer() )
	{
		count = 0;
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				count += (*it)->getTransportSlotCount();
			}
		}
	}
	return count;
}

void Object::friend_setContainedBy(Object* containedBy)
{
	m_containedBy = containedBy;

#if !RETAIL_COMPATIBLE_CRC
	m_containedByFrame = containedBy ? TheGameLogic->getFrame() : 0;
#endif
}

const Object* Object::getEnclosingContainedBy() const
{
	for (const Object* child = this, *container = getContainedBy(); container; child = container, container = container->getContainedBy())
	{
		ContainModuleInterface* containModule = container->findContainingModule(child);
		if (containModule && containModule->isEnclosingContainerFor(child))
			return container;
	}

	return nullptr;
}

Bool Object::ra3MultiContainOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MULTICONTAIN_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (TheGlobalData != nullptr && TheGlobalData->m_ra3Only && !Pathfinder::ra3Rules4Game() &&
	    Sage::currentGame() == Sage::Game::RedAlert3)
		return FALSE;
	return TRUE;
}

ContainModuleInterface* Object::getContainFor( const Object *rider, Bool checkCapacity ) const
{
	if (m_contains.size() <= 1 || rider == nullptr)
		return m_contain;
	for (ContainModuleInterface *c : m_contains)
		if (c != nullptr && RA3OpenContain::canAlwaysEnter(c, rider) && c->isValidContainerFor(rider, FALSE))
			return c;
	for (ContainModuleInterface *c : m_contains)
		if (c != nullptr && (RA3OpenContain::isEngineerContain(c) || RA3OpenContain::isInfiltratorContain(c)) && c->isValidContainerFor(rider, checkCapacity))
			return c;
	for (ContainModuleInterface *c : m_contains)
		if (c != nullptr && c->isValidContainerFor(rider, checkCapacity))
			return c;
	return m_contain;
}

ContainModuleInterface* Object::findContainingModule( const Object *rider ) const
{
	if (m_contains.size() <= 1 || rider == nullptr)
		return m_contain;
	for (ContainModuleInterface *c : m_contains)
	{
		const ContainedItemsList *items = c ? c->getContainedItemsList() : nullptr;
		if (items != nullptr)
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
				if (*it == rider)
					return c;
	}
	return m_contain;
}

const Object* Object::getOuterObject() const
{
	if (const Object* enclosing = getEnclosingContainedBy())
		return enclosing;

	return this;
}

//-------------------------------------------------------------------------------------------------
/** Run from GameLogic::destroyObject */
//-------------------------------------------------------------------------------------------------
void Object::onDestroy()
{

	// This is the old cleanUpContain safeguard.  Say goodbye so they don't try to look us up.
	if( m_containedBy && m_containedBy->getContain() )
	{
#if RTS_GENERALS && RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @bugfix bobtista / Caball009 17/09/2026 Remove stranded tunnel occupants during destruction.
		// Surrendering can transfer a tunnel without updating its tunnel tracker. If that tunnel is destroyed,
		// m_containedBy still points to the freed tunnel, and its ID is read here through that stale pointer.
		// An unregistered ID means the tunnel is gone, so this object is removed from the tunnel trackers directly.
		// This is a limited workaround that keeps retail compatibility. It cannot detect reuse of the freed memory.
		if (!TheGameLogic->findObjectByID(m_containedBy->getID()))
		{
			removeFromTunnelContain();
		}
		else
#endif
		{
			if (ContainModuleInterface *cm = m_containedBy->findContainingModule(this))
				cm->removeFromContain(this);
		}
	}

	//
	// run the onDelete on all modules present so they each have an opportunity to cleanup
	// anything they need to ... including talking to any other modules
	//
	for (BehaviorModule** b = m_behaviors; *b; ++b)
	{
		(*b)->onDelete();
	}

	//Have to remove ourself from looking as well.  RebuildHoleWorkers definitely hit here.
	handlePartitionCellMaintenance();
	RA3GlobalSettings1C::onObjectRemoved(this);
}

//=============================================================================
//=============================================================================
void Object::setGeometryInfo(const GeometryInfo& geom)
{
	m_geometryInfo = geom;
	if( m_partitionData )
	{
		// if our geometry changes, we unregister and re-register with the partitionmgr
		// so that our size gets updated appropriately. this shouldn't be a problem
		// unless setGeometryInfo gets called frequently. (srj)
		ThePartitionManager->unRegisterObject( this );
		ThePartitionManager->registerObject( this );
	}

	if (m_drawable)
		m_drawable->reactToGeometryChange();
}

//=============================================================================
//=============================================================================
void Object::setGeometryInfoZ( Real newZ )
{
	// A Z change only does not need to un/register with the PartitionManager
	m_geometryInfo.setMaxHeightAbovePosition( newZ );

	if (m_drawable)
		m_drawable->reactToGeometryChange();
}

//=============================================================================
void Object::friend_setUndetectedDefector( Bool status )
{
	if (status)
		m_privateStatus |= UNDETECTED_DEFECTOR;
	else
		m_privateStatus &= ~UNDETECTED_DEFECTOR;
}

//=============================================================================
void Object::restoreOriginalTeam()
{
	if( m_team == nullptr || m_originalTeamName.isEmpty() )
		return;

	Team* origTeam = TheTeamFactory->findTeam(m_originalTeamName);
	if (origTeam == nullptr)
	{
		DEBUG_CRASH(("Object original team (%s) could not be found or created! (srj)",m_originalTeamName.str()));
		return;
	}

	if (m_team == origTeam)
	{
		DEBUG_CRASH(("Object appears to still be on its original team, so why are we attempting to restore it? (srj)"));
		return;
	}

	setTeam(origTeam);
}

//=============================================================================
//=============================================================================
void Object::setTeam( Team *team )
{
	// In order to prevent spawning useful units for a player after he dies, we
	// just assign objects to the neutral player if we try to misbehave.
	if (team && !team->getControllingPlayer()->isPlayerActive())
		team = ThePlayerList->getNeutralPlayer()->getDefaultTeam();

	setTemporaryTeam(team);
	m_originalTeamName = m_team ? m_team->getName() : AsciiString::TheEmptyString;
}

//=============================================================================
//=============================================================================
void Object::setTemporaryTeam( Team *team )
{
	const Bool restoring = false;
	setOrRestoreTeam(team, restoring);
}

//=============================================================================
//=============================================================================
void Object::setOrRestoreTeam( Team* team, Bool restoring )
{
	// don't do anything if the team hasn't changed
	if( m_team == team )
		return;

	Team* oldTeam = m_team;

	// Before Switch //////////////////////////
	if (m_team)
	{
		if (m_team->isInList_TeamMemberList(this))
		{
			m_team->removeFrom_TeamMemberList(this);
			m_team->getControllingPlayer()->becomingTeamMember(this, false);
		}
	}

	// Switch //////////////////////////
	m_team = team;

	// After Switch //////////////////////////
	if (m_team)
	{
		if (!m_team->isInList_TeamMemberList(this))
		{
			m_team->prependTo_TeamMemberList(this);
			m_team->getControllingPlayer()->becomingTeamMember(this, true);
		}

		// now, adjust the attitude of the unit to its new team.
		const TeamPrototype* proto = m_team->getPrototype();
		if (proto && proto->getTemplateInfo())
		{
			AIUpdateInterface *ai = getAIUpdateInterface();
			if (ai)
			{
				ai->setAttitude(proto->getTemplateInfo()->m_initialTeamAttitude);
				if (proto->getAttackPriorityName().isNotEmpty()) {
					AsciiString name = proto->getAttackPriorityName();
					const AttackPriorityInfo *info = TheScriptEngine->getAttackInfo(name);
					if (info && info->getName().isNotEmpty()) {
						ai->setAttackInfo(info);
					}
				}
			}
		}
		// emit message announcing object's new alliance
		Drawable *draw = getDrawable();
		if (draw)
			draw->changedTeam();
	}
	RA3GlobalSettings1C::onObjectTeamChanged(this);

	// This can't just go in ::defect, because some things just do setTeam.  The act of
	// setting a new team needs to tell the modules and do other important stuff.
	// And it needs to happen after the switch.
	// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 CAPTURE_UPGRADES; R51-37 = R51C-37-1, r51_result_C-cont R51-37: 7AEDB0 -> 7AE280
	// (its 31 callers: every team change) -> 7AE3BF call 779220 with the new team valid = the upgrade modules again, mask = the player's
	// +0x58 with the object's +0x3F8, one done skipped, E2 call + E1 body; corrects round 50's "no upgrades at a capture") a team change, not
	// the birth's (initObject's own): the upgrade modules run again with the new owner's upgrades (updateUpgradeModules: the tech and civilian
	// buildings' faction flags USER_1 / 2 / 3 from Upgrade_*Faction); none undone (ModelConditionUpgrade's are not: both flags of two
	// captures stay, the original's quirk). Before onCapture (7AE280 before 7AEDB0's own steps). GGC_RA3_CAPTURE_UPGRADES_OLD=1: none, as before
	{
		const char *ra3UpgOld = GGC_LOGIC_ENV( "GGC_RA3_CAPTURE_UPGRADES_OLD" );
		if( oldTeam && m_team && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( ra3UpgOld != nullptr && ra3UpgOld[0] == '1' ) )
			updateUpgradeModules();
	}
	if( oldTeam && team && !restoring )
		onCapture( oldTeam->getControllingPlayer(), team->getControllingPlayer() );
	if( oldTeam && team )
		RA3AttachUpdate::ra3OnParentTeamChanged( this, team );

	//
	// the team changed we have a change in priorities on the radar if we are
	// a candidate for the radar as it is
	//
	if( m_radarData )
	{

		// removing it and adding it will cause a resort to happen
		TheRadar->removeObject( this );
		TheRadar->addObject( this );
	}

	// Tell TheInGameUI that the object has changed hands
	Int oldPlayerIndex = (oldTeam)?(oldTeam->getControllingPlayer()->getPlayerIndex()):-1;
	Int newPlayerIndex = (m_team)?(m_team->getControllingPlayer()->getPlayerIndex()):-1;
	if (oldPlayerIndex != newPlayerIndex)
		TheInGameUI->objectChangedTeam(this, oldPlayerIndex, newPlayerIndex);
}

//=============================================================================
enum
{
	BOOBY_TRAP_SCAN_RANGE = 25
};
Bool Object::checkAndDetonateBoobyTrap(const Object *victim)
{
	if( !testStatus(OBJECT_STATUS_BOOBY_TRAPPED) )
		return FALSE;

	PartitionFilterAcceptByKindOf kindFilter(MAKE_KINDOF_MASK(KINDOF_BOOBY_TRAP), KINDOFMASK_NONE);
	PartitionFilterSameMapStatus filterMapStatus(this);
	PartitionFilter *filters[3];
	filters[0] = &kindFilter;
	filters[1] = &filterMapStatus;
	filters[2] = nullptr;

	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( getPosition(), BOOBY_TRAP_SCAN_RANGE + getGeometryInfo().getBoundingCircleRadius(),
		FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold(iter);// This is the magic thing that frees the dynamically made iter in its destructor

	Object *ourBoobyTrap = nullptr;
	for( Object *other = iter->first(); other; other = iter->next() )
	{
		if( other->getProducerID() == getID() )// Sticky bombs call the thing they are on their producer for just such an occasion
		{
			ourBoobyTrap = other;
			break;
		}
	}

	if( ourBoobyTrap )
	{
		static NameKeyType key_StickyBombUpdate = NAMEKEY( "StickyBombUpdate" );
		StickyBombUpdate *update = (StickyBombUpdate*)ourBoobyTrap->findUpdateModule( key_StickyBombUpdate );
		if( update )
		{
			if( victim && ourBoobyTrap->getControllingPlayer()->getRelationship(victim->getTeam()) == ALLIES )
				return FALSE;// Friends don't touch friends boobies.

			update->detonate();
			return TRUE;// Booby Trapped status will be cleared by stickybomb, as they set it
		}
	}

	return FALSE;
}

//=============================================================================
void Object::setStatus( ObjectStatusMaskType objectStatus, Bool set )
{
	ObjectStatusMaskType oldStatus = m_status;

	if (set)
		m_status.set( objectStatus );
	else
		m_status.clear( objectStatus );

	if (m_status != oldStatus)
	{
		if( set && objectStatus.test( OBJECT_STATUS_REPULSOR ) && m_repulsorHelper != nullptr )
		{
			// Damaged repulsable civilians scare (repulse) other civs, but only
			// for a short amount of time... use the repulsor helper to turn off repulsion shortly.
			m_repulsorHelper->sleepUntil(TheGameLogic->getFrame() + 2*LOGICFRAMES_PER_SECOND);
		}

		if( objectStatus.test( OBJECT_STATUS_STEALTHED ) || objectStatus.test( OBJECT_STATUS_DETECTED ) || objectStatus.test( OBJECT_STATUS_DISGUISED ) )
		{
			//Kris: Aug 20, 2003
			//When any of the three key status bits for stealth go on or off, then handle partition updates for vision.
			if( getTemplate()->getShroudRevealToAllRange() > 0.0f )
			{
				handlePartitionCellMaintenance();
			}
		}


		// when an object's construction status changes, it needs to have its partition data updated,
		// in order to maintain the shroud correctly.
		if( m_status.test( OBJECT_STATUS_UNDER_CONSTRUCTION ) != oldStatus.test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		{

			// CHECK FOR MINES, AND DETONATE THEM NOW
			ObjectIterator *iter =
					ThePartitionManager->iteratePotentialCollisions( getPosition(), getGeometryInfo(), getOrientation() );
			MemoryPoolObjectHolder hold( iter );
			Object *them;
			for( them = iter->first(); them; them = iter->next() )
			{
				if (them->isKindOf( KINDOF_MINE ))
				{
					//DETONATE ANY ENEMY MINES, OR DELETE FRIENDLY ONES
					Relationship r = getRelationship(them);
					if (r == ENEMIES)
					{
						them->kill(); // detonate mine
					}
					else
					{
						TheGameLogic->destroyObject(them);
					}
				}
			}

			if (m_partitionData)
				m_partitionData->makeDirty(true);
		}

		ra3RefreshNativeWeaponSet();

	}

}

//=============================================================================
void Object::setScriptStatus( ObjectScriptStatusBit bit, Bool set )
{
	UnsignedInt oldScriptStatus = m_scriptStatus;

	if( set )
	{
		m_scriptStatus |= bit;
	}
	else
	{
		m_scriptStatus &= ~bit;
	}

	if( m_scriptStatus != oldScriptStatus )
	{
		if( (m_scriptStatus & OBJECT_STATUS_SCRIPT_DISABLED) != (oldScriptStatus & OBJECT_STATUS_SCRIPT_DISABLED) )
		{
			if( m_partitionData )
			{
				// if an object becomes disabled or unpowered, then you have to update its partition data because it will
				// change how far it can see.
				m_partitionData->makeDirty(true);
			}
			if( m_scriptStatus & OBJECT_STATUS_SCRIPT_DISABLED )
			{
				//I am now disabled, so tell the main game engine!
				setDisabled( DISABLED_SCRIPT_DISABLED );
			}
			else
			{
				//I am no longer disabled, so tell the main game engine!
				clearDisabled( DISABLED_SCRIPT_DISABLED );
			}
		}
		if( (m_scriptStatus & OBJECT_STATUS_SCRIPT_UNPOWERED) != (oldScriptStatus & OBJECT_STATUS_SCRIPT_UNPOWERED) )
		{
			if( m_partitionData )
			{
				// if an object becomes disabled or unpowered, then you have to update its partition data because it will
				// change how far it can see.
				m_partitionData->makeDirty(true);
			}
			if( m_scriptStatus & OBJECT_STATUS_SCRIPT_UNPOWERED )
			{
				//I am now underpowered, so tell the main game engine!
				setDisabled( DISABLED_SCRIPT_UNDERPOWERED );
			}
			else
			{
				//I am no longer undperpowered, so tell the main game engine!
				clearDisabled( DISABLED_SCRIPT_UNDERPOWERED );
			}
		}
	}
}

//=============================================================================
Bool Object::canCrushOrSquish(Object *otherObj, CrushSquishTestType testType ) const
{
	DEBUG_ASSERTCRASH(this, ("null this in canCrushOrSquish"));

	if( !otherObj )
	{
		//Can't crush anything.
		return false;
	}

	if( isDisabledByType( DISABLED_UNMANNED ) )
	{
		//Unmanned vehicles cannot crush troops. This was happening when Jarmen Kell sniped
		//the vehicle and booted the guys out while still moving, as the vehicle is now
		//on a different team.
		return false;
	}

	UnsignedByte crusherLevel = getCrusherLevelAgainst(otherObj);

	// order matters: we want to know if I consider it to be an ally, not vice versa
	if( getRelationship( otherObj ) == ALLIES )
	{
		//Friends don't let friends crush friends.
		return false;
	}

	if( !crusherLevel )
	{
		//Can't crush anything!
		return false;
	}

	//Test this case for generic infantry getting squished by vehicles!
	if( testType == TEST_SQUISH_ONLY || testType == TEST_CRUSH_OR_SQUISH )
	{

		//****************************************************************************************
		//NOTE: This section of code is used by the pathfinder to determine if the object should
		//      move to the target. I don't think it's the right place to check for this because
		//      the semantics check to see if we can squish something -- not approach it. However
		//      I'm not moving it for fear of some major breakage! -- KM
		//Bool squisher = crusherLevel > 0;
		//if( !squisher )
		//{
		//	Weapon *weapon = getCurrentWeapon();
		//	if( weapon && weapon->isContactWeapon() )
		//	{
		//		squisher = true;
		//	}
		//}
		//if( squisher )
		//NOTE2: *** IF YOU REENABLE THIS CODE -- Move the "if( !crusherLevel ) return false" below
		//                                        this squish section.
		//****************************************************************************************
		{
			// See if other is squishable
			static NameKeyType key_squish = NAMEKEY( "SquishCollide" );
			if( otherObj->findModule( key_squish ) )
			{
				return true; // squishable.
			}
		}
	}


	UnsignedByte crushableLevel = otherObj->getCrushableLevel();

	if( testType == TEST_CRUSH_ONLY || testType == TEST_CRUSH_OR_SQUISH )
	{
		if( crusherLevel > crushableLevel )
		{
			return true;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, R5.10): the template's ExtraCrushLevels entry for the object's model conditions now, if one fits
static const ThingTemplate::RA3ExtraCrush *ra3ExtraCrush(const Object *obj, const Object *victim = nullptr)
{
	const std::vector<ThingTemplate::RA3ExtraCrush> &extra = obj->getTemplate()->getRA3ExtraCrush();
	if (extra.empty())
		return nullptr;
	const Drawable *draw = obj->getDrawable();
	for (const ThingTemplate::RA3ExtraCrush &e : extra)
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
UnsignedByte Object::getCrusherLevel() const
{
	// (OpenCNC, Red Alert 3, R5.10) another level while in some model conditions (ExtraCrushLevels)
	if (const ThingTemplate::RA3ExtraCrush *e = ra3ExtraCrush(this, nullptr))
		return e->crusher;
	return getTemplate()->getCrusherLevel();
}

//-------------------------------------------------------------------------------------------------
UnsignedByte Object::getCrusherLevelAgainst(const Object *victim) const
{
	if (victim && getTemplate()->getRA3CannotCrushTarget())
		if (const AIUpdateInterface *ai = getAI())
			if (const_cast<AIUpdateInterface *>(ai)->getGoalObject() == victim)
				return 0;
	if (const ThingTemplate::RA3ExtraCrush *e = ra3ExtraCrush(this, victim))
		return e->crusher;
	return getTemplate()->getCrusherLevel();
}

//-------------------------------------------------------------------------------------------------
Int Object::getRA3CrushKillDelayMsAgainst(const Object *crusher) const
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *crushOld = GGC_LOGIC_ENV("GGC_RAU_CRUSH_SCHEMA_OLD");
	if (crusher && !(compatOld && compatOld[0] == '1') && !(crushOld && crushOld[0] == '1'))
	{
		const std::vector<ThingTemplate::RA3ExtraCrushDelay> &extra = getTemplate()->getRA3ExtraCrushDelays();
		for (const ThingTemplate::RA3ExtraCrushDelay &e : extra)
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
			if (it->second.matches(crusher, this))
				return e.delayMs;
		}
	}
	if (const RA3SquishCollide *sq = RA3SquishCollide::of(this))
		return sq->getCrushKillDelayMs();
	return getTemplate()->getRA3CrushKillDelayMs();
}

//-------------------------------------------------------------------------------------------------
UnsignedByte Object::getCrushableLevel() const
{
	if (const ThingTemplate::RA3ExtraCrush *e = ra3ExtraCrush(this))
		return e->crushable;
	return getTemplate()->getCrushableLevel();
}


// ------------------------------------------------------------------------------------------------
/** Topple an object, if possible */
// ------------------------------------------------------------------------------------------------
void Object::topple( const Coord3D *toppleDirection, Real toppleSpeed, UnsignedInt options )
{
	static NameKeyType key_ToppleUpdate = NAMEKEY("ToppleUpdate");

	ToppleUpdate* toppleUpdate = (ToppleUpdate*)findModule(key_ToppleUpdate);
	if( toppleUpdate && toppleUpdate->isAbleToBeToppled() )
	{

		// apply the topple force
		toppleUpdate->applyTopplingForce( toppleDirection, toppleSpeed, options );

	}
	else if (RA3ToppleUpdate *ra3Topple = RA3ToppleUpdate::of(this))
	{
		if (ra3Topple->isAbleToBeToppled())
			ra3Topple->applyTopplingForce( toppleDirection, toppleSpeed, options );
	}

}

//=============================================================================
void Object::setArmorSetFlag(ArmorSetType ast)
{
	m_body->setArmorSetFlag(ast);
}

//=============================================================================
void Object::clearArmorSetFlag(ArmorSetType ast)
{
	m_body->clearArmorSetFlag(ast);
}

//=============================================================================
Bool Object::testArmorSetFlag(ArmorSetType ast) const
{
	return m_body->testArmorSetFlag(ast);
}

//=============================================================================
void Object::reloadAllAmmo(Bool now)
{
	m_weaponSet.reloadAllAmmo(this, now);
}

//=============================================================================
Bool Object::isOutOfAmmo() const
{
	return m_weaponSet.isOutOfAmmo();
}

//=============================================================================
Bool Object::hasAnyWeapon() const
{
	return m_weaponSet.hasAnyWeapon();
}

//=============================================================================
Bool Object::hasAnyDamageWeapon() const
{
	//First check to see if we have any weapons -- if not return false.
	if( !m_weaponSet.hasAnyDamageWeapon() )
	{
		return FALSE;
	}
	return TRUE;
}

//=============================================================================
UnsignedInt Object::getMostPercentReadyToFireAnyWeapon() const
{
	return m_weaponSet.getMostPercentReadyToFireAnyWeapon();
}

//=============================================================================
Bool Object::hasWeaponToDealDamageType(DamageType typeToDeal) const
{
	return m_weaponSet.hasWeaponToDealDamageType(typeToDeal);
}

//=============================================================================
Real Object::getLargestWeaponRange() const
{
	Real retVal = -1;
	for (Int i = PRIMARY_WEAPON; i < WEAPONSLOT_COUNT; ++i) {
		Weapon* weapon = m_weaponSet.getWeaponInWeaponSlot((WeaponSlotType)i);
		if (!weapon) {
			continue;
		}

		Real tmpVal = weapon->getAttackRange(this);
		if (tmpVal > retVal) {
			retVal = tmpVal;
		}
	}
	return retVal;
}

//=============================================================================
// OpenCNC (rules 4, E201 12-07, 8b-2 WEAPON_STATE_MC: R47A-20 713310 with its tables CB1790 / C374A4 / C37478 / C37460 / C37448 and
// 727740, E1 + E2; r47_result_A-cont 6-1 / 6-5 M-a) the original's weapon model conditions in the logic: a Red Alert 3 game of rules 4,
// GGC_RA3_WEAPON_STATE_MC_OLD not 1
static Bool ra3WeaponStateMcOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WEAPON_STATE_MC_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E201) m_lastWeaponCondition under the new way: this + the original's state number (the old way's WSF_* below it)
static const Byte RA3_WSTATE_BASE = 0x10;

/// (E201) the original's state of a weapon now: its Fire (the shot's FiringDuration) 2, PreFire 1, CoolDown 3, Reload 5, else 0 (Ready;
/// STAND-IN: OUT_OF_AMMO too)
/// (E240 12-12, the third cycle's group 2 no. 13 L8 WEAPON_STATE_OOA: R49-15 (3) = R49B-10, 75A540 -> 713310(4), E1 + E2; R50-38 = R50A-24,
/// 75A5AE cmp [template+0B8h], 0 = AutoReloadsClip AUTO, E2) one its machine leaves out of ammo (a clip, no round left, not AUTO:
/// Weapon::ra3RestsOutOfAmmo) is in 4: its letter's USING_WEAPON on, the other six off (ra3ApplyWeaponState: not 0). =1: 0, as before
static Int ra3WeaponStateOf(const Weapon *w, UnsignedInt now)
{
	if (now < w->ra3FireUntil())
		return 2;
	switch (w->getStatus())
	{
		case PRE_ATTACK: return 1;
		case BETWEEN_FIRING_SHOTS: return 3;
		case RELOADING_CLIP: return 5;
		case OUT_OF_AMMO: return (Weapon::ra3WeaponStateOoaOn() && w->ra3RestsOutOfAmmo()) ? 4 : 0;	// (E240, WEAPON_STATE_OOA)
		default: return 0;
	}
}

/// (E201) 713310(state, n) for the slot's letter: PREATTACK / FIRING / BETWEEN_FIRING_SHOTS / RELOADING / USING_WEAPON /
/// FIRING_OR_PREATTACK / FIRING_OR_RELOADING of it off, then n's: 1 PREATTACK, 2 FIRING, 3 BETWEEN_FIRING_SHOTS, 5 RELOADING; not 0:
/// USING_WEAPON (STAND-IN: no WEAPONSLOTID_0n, the engine has none); 1 / 2 FIRING_OR_PREATTACK; 2 / 5 FIRING_OR_RELOADING. Before it,
/// 727740 on 1 / 2 when 14 comes on (STAND-IN for 14: no slot in 1 / 2 till now): FIRING_OR_PREATTACK off for every letter
static Bool ra3LaserTargetBoneOrderingOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// Retail 0x00713310 indexes _A/_B/_C weapon model condition flags by the weapon's XML Ordering
/// (PRIMARY_WEAPON=0 -> _A, SECONDARY_WEAPON=1 -> _B, TERTIARY_WEAPON=2 -> _C), not the packed engine slot index.
static Int ra3WeaponOrderingLetter(const Object *obj, Int engineSlot)
{
	if (!ra3LaserTargetBoneOrderingOn() || obj == nullptr || engineSlot < 0 || engineSlot >= WEAPONSLOT_COUNT)
		return engineSlot;
	const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)engineSlot);
	if (w == nullptr || w->getTemplate() == nullptr)
		return engineSlot;
	const std::vector<ThingTemplate::RA3WeaponSlotSpec> &specs = obj->getTemplate()->getRA3WeaponSlots();
	if (specs.empty())
		return engineSlot;
	const Int wantSlotId = obj->getRA3SlotIdOf((WeaponSlotType)engineSlot);
	const AsciiString &wName = w->getTemplate()->getName();
	if (wantSlotId > 0)
	{
		for (size_t s = 0; s < specs.size(); ++s)
		{
			if (specs[s].slotId != wantSlotId)
				continue;
			for (size_t e = 0; e < specs[s].entries.size(); ++e)
				if (specs[s].entries[e].weaponName == wName && specs[s].entries[e].ordering >= 0 && specs[s].entries[e].ordering < 3)
					return specs[s].entries[e].ordering;
		}
	}
	for (size_t s = 0; s < specs.size(); ++s)
		for (size_t e = 0; e < specs[s].entries.size(); ++e)
			if (specs[s].entries[e].weaponName == wName && specs[s].entries[e].ordering >= 0 && specs[s].entries[e].ordering < 3)
				return specs[s].entries[e].ordering;
	return engineSlot;
}

static void ra3ApplyWeaponState(const Object *obj, Drawable *d, Byte *last, Int slot, Int n, Int letterOverride = -1)
{
	static const ModelConditionFlagType PRE[3] = {MODELCONDITION_PREATTACK_A, MODELCONDITION_PREATTACK_B, MODELCONDITION_PREATTACK_C};
	static const ModelConditionFlagType FIR[3] = {MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C};
	static const ModelConditionFlagType BET[3] = {MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C};
	static const ModelConditionFlagType REL[3] = {MODELCONDITION_RELOADING_A, MODELCONDITION_RELOADING_B, MODELCONDITION_RELOADING_C};
	static const ModelConditionFlagType USE[3] = {MODELCONDITION_USING_WEAPON_A, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_USING_WEAPON_C};
	static const ModelConditionFlagType FOP[3] = {MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
		MODELCONDITION_FIRING_OR_PREATTACK_C};
	static const ModelConditionFlagType FORL[3] = {MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_FIRING_OR_RELOADING_B,
		MODELCONDITION_FIRING_OR_RELOADING_C};
	if (d == nullptr || slot < 0 || slot >= WEAPONSLOT_COUNT)
		return;
	const Int letter = letterOverride >= 0 ? letterOverride : ra3WeaponOrderingLetter(obj, slot);
	if (n == 1 || n == 2)
	{
		Bool on14 = FALSE;
		for (Int j = 0; j < WEAPONSLOT_COUNT; ++j)
			if (last[j] == RA3_WSTATE_BASE + 1 || last[j] == RA3_WSTATE_BASE + 2)
				on14 = TRUE;
		if (!on14)
		{
			ModelConditionFlags all;
			for (Int j = 0; j < 3; ++j)
				all.set(FOP[j]);
			d->clearModelConditionFlags(all);
		}
	}
	if (letter >= 0 && letter < 3)
	{
		ModelConditionFlags clr, set;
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
	static const Bool log = getenv("GGC_RA3_WEAPON_MC_LOG") != nullptr && getenv("GGC_RA3_WEAPON_MC_LOG")[0] == '1';
	if (log && obj != nullptr)
		fprintf(stderr, "[wmc] f%u %u %s slot %c state %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (char)('A' + (letter >= 0 && letter < 3 ? letter : slot)), n);
}

//=============================================================================
// OpenCNC (rules 4, E233 12-12, the third cycle's L7 FIELD_FIRESTATUS: R49A-1, E2 (4F85CE -> 4EEC90) + R50TB-4, E3: the original's stealth test
// 4E6AF0 runs in the frame's first segment, before every module, so it reads the weapon model conditions 713310 left at the end of the frame
// before; an order does not clear them, R50TB-2: a stop / a move in the reload not sooner) the weapons' states as the WEAPON_STATE_MC table's
// machine enters them (m_ra3WeaponState: m_lastWeaponCondition but for an attack's end, which clears that one, the drawing's, at once) as they
// were before this frame's first change, kept on that change (the shot's Fire set at once, a state entered in the weapon status helper or when a
// weapon is chosen). Not saved, not in the CRC: read in the frame it is kept in only
void Object::ra3KeepWeaponStateBefore()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3WeaponStateBeforeFrame == now)
		return;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		m_ra3WeaponStateBefore[i] = m_ra3WeaponState[i];
	m_ra3WeaponStateBeforeFrame = now;
}

/// (E233) after ra3ApplyWeaponState: the slot's state entered
void Object::ra3NoteWeaponState(Int slot)
{
	if (slot >= 0 && slot < WEAPONSLOT_COUNT)
		m_ra3WeaponState[slot] = m_lastWeaponCondition[slot];
}

/// (E233) the slot's state at this frame's start (713310's: 0 Ready, 1 PreFire, 2 Fire, 3 CoolDown, 5 Reload); -1: not known (no drawable, or not
/// the weapon model conditions' way: GGC_RA3_WEAPON_STATE_MC_OLD=1, rules 3, not Red Alert 3)
Int Object::ra3WeaponStateAtFrameStart(Int slot) const
{
	if (m_drawable == nullptr || !ra3WeaponStateMcOn() || slot < 0 || slot >= WEAPONSLOT_COUNT)
		return -1;
	const Byte b = m_ra3WeaponStateBeforeFrame == TheGameLogic->getFrame() ? m_ra3WeaponStateBefore[slot] : m_ra3WeaponState[slot];
	return (b >= RA3_WSTATE_BASE && b <= RA3_WSTATE_BASE + 5) ? (Int)(b - RA3_WSTATE_BASE) : 0;
}

/// (E233) one of its weapons not Ready at this frame's start (one of the 15 weapon model conditions on: USING_WEAPON comes with every state but
/// Ready); -1: not known
Int Object::ra3WeaponBusyAtFrameStart() const
{
	Int busy = 0;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Int n = ra3WeaponStateAtFrameStart(i);
		if (n < 0)
			return -1;
		if (n > 0)
			busy = 1;
	}
	return busy;
}

//=============================================================================
void Object::setFiringConditionForCurrentWeapon() const
{
	// OpenCNC (rules 4, E201 12-07, 8b-2 WEAPON_STATE_MC: 79BDE0's 713310(state, 2), E1) the current weapon's Fire as the original's
	// table sets it (its letter's seven off, FIRING, USING_WEAPON, FIRING_OR_PREATTACK, FIRING_OR_RELOADING on). =1: as before
	if (m_drawable && ra3WeaponStateMcOn())
	{
		Object *self = const_cast<Object *>(this);
		self->ra3KeepWeaponStateBefore();	// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: the states as at the frame's start)
		ra3ApplyWeaponState(this, m_drawable, self->m_lastWeaponCondition, (Int)m_weaponSet.getCurWeaponSlot(), 2);
		self->ra3NoteWeaponState( (Int)m_weaponSet.getCurWeaponSlot() );	// (E233)
		return;
	}
	if (m_drawable)
	{
		WeaponSlotType wslot = m_weaponSet.getCurWeaponSlot();
		ModelConditionFlags c = m_weaponSet.getModelConditionForWeaponSlot(wslot, WSF_FIRING);
		m_drawable->clearAndSetModelConditionFlags(s_allWeaponFireFlags[wslot], c);
	}
}

//=============================================================================
void Object::clearRA3WeaponFiringConditions()
{
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		if (m_drawable)
			m_drawable->clearModelConditionFlags(s_allWeaponFireFlags[i]);
		m_lastWeaponCondition[i] = WSF_NONE;
	}
}

//=============================================================================
void Object::setModelConditionState( ModelConditionFlagType a )
{
	if (m_drawable)
	{
		m_drawable->setModelConditionState(a);
	}
}

//=============================================================================
void Object::clearModelConditionState( ModelConditionFlagType a )
{
	if (m_drawable)
	{
		m_drawable->clearModelConditionState(a);
	}
}

//=============================================================================
void Object::clearAndSetModelConditionState( ModelConditionFlagType clr, ModelConditionFlagType set )
{
	if (m_drawable)
	{
		m_drawable->clearAndSetModelConditionState(clr, set);
	}
}

//=============================================================================
void Object::clearModelConditionFlags( const ModelConditionFlags& clr )
{
	if (m_drawable)
	{
		m_drawable->clearModelConditionFlags(clr);
	}
}

//=============================================================================
void Object::setModelConditionFlags( const ModelConditionFlags& set )
{
	if (m_drawable)
	{
		m_drawable->setModelConditionFlags(set);
	}
}

//=============================================================================
void Object::clearAndSetModelConditionFlags( const ModelConditionFlags& clr, const ModelConditionFlags& set )
{
	if (m_drawable)
	{
		m_drawable->clearAndSetModelConditionFlags(clr, set);
	}
}

//=============================================================================
// Special model states are states that are turned on for a period of time, and
// turned off automatically -- used for cheer, and scripted special moment
// animations. Setting a special state will automatically clear any other
// special states that may be turned on so you can only have one at a time.
//=============================================================================
void Object::setSpecialModelConditionState( ModelConditionFlagType set, UnsignedInt frames )
{
	clearSpecialModelConditionStates();

	setModelConditionState( set );

	if( frames == 0 )
	{
		frames = 1;
	}

	m_smcUntil = TheGameLogic->getFrame() + frames;
	m_smcHelper->sleepUntil(m_smcUntil);
}

//=============================================================================
void Object::clearSpecialModelConditionStates()
{
	clearModelConditionFlags( MAKE_MODELCONDITION_MASK( MODELCONDITION_SPECIAL_CHEERING ) );
	m_smcUntil = NEVER;
}

// Lorenzen has some interest in this, ask before deleting
//=============================================================================
//const ModelConditionFlags& Object::getModelConditionFlags() const
//{
//	if (m_drawable)
//	{
//		return m_drawable->getModelConditionFlags();
//	}
//	else
//	{
//		DEBUG_CRASH(("null Drawable at this point, you can't get modelconditionflags now."));
//		static ModelConditionFlags noFlags;
//		return noFlags;
//	}
//}

//=============================================================================
Weapon* Object::getCurrentWeapon(WeaponSlotType* wslot)
{
	if (!m_weaponSet.hasAnyWeapon())
		return nullptr;

	if (wslot)
		*wslot = m_weaponSet.getCurWeaponSlot();
	return m_weaponSet.getCurWeapon();
}

//=============================================================================
const Weapon* Object::getCurrentWeapon(WeaponSlotType* wslot) const
{
	if (!m_weaponSet.hasAnyWeapon())
		return nullptr;

	if (wslot)
		*wslot = m_weaponSet.getCurWeaponSlot();
	return m_weaponSet.getCurWeapon();
}

//=============================================================================
Weapon* Object::findWaypointFollowingCapableWeapon()
{
	return m_weaponSet.findWaypointFollowingCapableWeapon();
}

//=============================================================================
Bool Object::getAmmoPipShowingInfo(Int& numTotal, Int& numFull) const
{
/// @todo srj -- may need to cache this inside weaponset.
	const Weapon* w = m_weaponSet.findAmmoPipShowingWeapon();
	if (w)
	{
		numTotal = w->getClipSize();
		numFull = w->getRemainingAmmo();
		return true;
	}
	else
	{
		return false;
	}
}

//=============================================================================
/*
	NOTE: getAbleToAttackSpecificObject NO LONGER internally calls isAbleToAttack(),
	since that isn't an incredibly fast call, and this is called repeatedly in some inner loops
	where we already know that isAbleToAttack() == true. so you should always
	call isAbleToAttack prior to calling this! (srj)
*/
CanAttackResult Object::getAbleToAttackSpecificObject( AbleToAttackType t, const Object* target, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{
	// NO! BAD! WRONG!
	// If we can't attack at all, then we cannot attack this
	//if (!isAbleToAttack())
	//	return FALSE;

	// Otherwise leave it up to our weapons.
	return m_weaponSet.getAbleToAttackSpecificObject( t, this, target, commandSource, specificSlot );
}

//=============================================================================
//Used for base defenses and otherwise stationary units to see if you can attack a position potentially out of range.
CanAttackResult Object::getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{
	return m_weaponSet.getAbleToUseWeaponAgainstTarget( attackType, this, victim, pos, commandSource, specificSlot );
}


//=============================================================================
Bool Object::chooseBestWeaponForTarget(const Object* target, WeaponChoiceCriteria criteria, CommandSourceType cmdSource )
{
	return m_weaponSet.chooseBestWeaponForTarget(this, target, criteria, cmdSource );
}

//DECLARE_PERF_TIMER(fireCurrentWeapon)
//=============================================================================
// OpenCNC (rules 4, E232 12-12, the third cycle's L6 BLINDFIRE_NORANGE: R49T-1 / R50A-18, E3; r27 D S-5b (b), E1) ra3NoRange (TurretAI's
// BlindFire shot, ra3BlindFireShot): fired whatever the range (Weapon::ra3FireWeaponNoRange); the rest (the tracker, the lock, the
// defector) as ever. FALSE (every other caller): as before
void Object::fireCurrentWeapon(Object *target, Bool ra3NoRange)
{
	//USE_PERF_TIMER(fireCurrentWeapon)

	// victim may have already been destroyed
	if (target == nullptr)
		return;

	// OpenCNC (rules 4, E178 12-06, MCB1-5 / NBM-11: 757060 writes the weapon slot's target +60, which the slot fires at (759DF0 /
	// 7AD3C0), E1) a weapon a black hole armor turned fires at the armor's owner: the AI's and the turret's targets, the order, the
	// range and aim tests stay theirs, the shot at the owner fired whatever the range (STAND-IN: claude_docs/pkg_shield_1206.md 6;
	// E178 cal e178cal: a Kirov whose AI target was made the owner hovered over its order's target without bombing; cal e178ca3: its
	// bomb at the owner 120 away, out of its 5, not fired). GGC_RA3_MAGNET_PULL_OLD=1: never
	// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-35 = r50_result_B R50B-20, 75A5D0, E2: +0x3C's only reader, at the shot
	// (790D80), the shot's target and point made the owner's, no range looked at) the shot at the owner whatever the range: the
	// original's (SHD-17), no longer a STAND-IN (the comment only); 757060's mark is not the target the slot fires at (above)
	// OpenCNC (rules 4, E242 12-13, the third cycle's group 2 no. 14 L8 MAGNET_STICKY: 75A460, E2) the mark held till the weapon's Ready
	// entry, let go there unless it is MAGNETIZED or its target IN_SHIELD_SPHERE (RA3MagneticEffectUpdate::ra3StickyReadyCheck: the entry
	// found at this shot, STAND-IN). GGC_RA3_MAGNET_STICKY_OLD=1: nothing (the HEAD's "this frame or the last")
	RA3MagneticEffectUpdate::ra3StickyReadyCheck(this, target);
	Object *ra3Armor = RA3MagneticEffectUpdate::ra3TurnedTo(this);
	if (ra3Armor)
		target = ra3Armor;

	Weapon* weapon = m_weaponSet.getCurWeapon();
	if (weapon && (weapon->getStatus() == READY_TO_FIRE))
	{
		Bool reloaded = ra3Armor ? weapon->ra3FireWeaponTurned(this, target)	// (E178 12-06, MCB1-5)
			: ra3NoRange ? weapon->ra3FireWeaponNoRange(this, target) : weapon->fireWeapon(this, target);	// (E232 12-12, L6)
		DEBUG_ASSERTCRASH(m_firingTracker, ("hey, we are firing but have no firing tracker. this is wrong."));
		if (m_firingTracker)
			m_firingTracker->shotFired(weapon, target->getID());
		if (reloaded)
			releaseWeaponLock(LOCKED_TEMPORARILY);	// release any temporary locks.

		friend_setUndetectedDefector( FALSE );// My secret is out
	}
}

//=============================================================================
void Object::fireCurrentWeapon(const Coord3D* pos, Bool ra3NoRange)	// (E232 12-12, L6: ra3NoRange as above)
{
	//USE_PERF_TIMER(fireCurrentWeapon)

	if (pos == nullptr)
		return;

	Weapon* weapon = m_weaponSet.getCurWeapon();
	if (weapon && (weapon->getStatus() == READY_TO_FIRE))
	{
		Bool reloaded = ra3NoRange ? weapon->ra3FireWeaponNoRange(this, pos) : weapon->fireWeapon(this, pos);	// (E232 12-12, L6)
		DEBUG_ASSERTCRASH(m_firingTracker, ("hey, we are firing but have no firing tracker. this is wrong."));
		if (m_firingTracker)
			m_firingTracker->shotFired(weapon, INVALID_ID);
		if (reloaded)
			releaseWeaponLock(LOCKED_TEMPORARILY);	// release any temporary locks.

		friend_setUndetectedDefector( FALSE );// My secret is out
	}
}

//==============================================================================
void Object::notifyFiringTrackerShotFired( const Weapon* weaponFired, ObjectID victimID )
{
  if ( m_firingTracker )
    m_firingTracker->shotFired( weaponFired, victimID );
}


//=============================================================================
void Object::preFireCurrentWeapon( const Object *victim )
{
	Weapon* weapon = m_weaponSet.getCurWeapon();

	//If we are going to be capable of firing our weapon NEXT frame, set the pre-attack
	//up now. This gets called by AIAttackFireWeaponState::onEnter().. but the update happens
	//next frame.
	if (weapon && TheGameLogic->getFrame() + 1 >= weapon->getPossibleNextShotFrame() )
	{
		weapon->preFireWeapon( this, victim );
		friend_setUndetectedDefector( FALSE );// My secret is out
	}
}

// ============================================================================
/** Using the firing tracker, return the frame a shot was last fired on */
// ============================================================================
UnsignedInt Object::getLastShotFiredFrame() const
{
	UnsignedInt recent = 0;
	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon* w = m_weaponSet.getWeaponInWeaponSlot((WeaponSlotType)i);
		if (w)
		{
			UnsignedInt when = w->getLastShotFrame();
			if (when > recent)
				recent = when;
		}
	}
	return recent;
}

// ============================================================================
/** Get the victim ID we last shot at */
// ============================================================================
ObjectID Object::getLastVictimID() const
{
	return m_firingTracker ? m_firingTracker->getLastShotVictim() : INVALID_ID;
}

//=============================================================================
// Object::getRelationship
//=============================================================================
// (OpenCNC, R11.4) the object the interface weighs an order on as the local player last saw it, and its team then
static const Object *s_seenObject = nullptr;
static Team *s_seenTeam = nullptr;

void Object::setSeenTeam(const Object *obj, Team *team)
{
	s_seenObject = obj && team ? obj : nullptr;
	s_seenTeam = obj ? team : nullptr;
}

Relationship Object::getRelationship(const Object *that) const
{
	const Team *myTeam = this == s_seenObject ? s_seenTeam : getTeam();

	if (myTeam && that)
	{
		if (getIsUndetectedDefector())
		{
			return NEUTRAL; // so my AI does not give away my position by auto acquire
		}
		else if (that->getIsUndetectedDefector())
		{
			return ALLIES; // so I treat undetecteddefectors like they were my very own
		}
		else
		{
			return myTeam->getRelationship( that == s_seenObject ? s_seenTeam : that->getTeam() );
		}
	}

	return NEUTRAL;

}

//=============================================================================
// Object::getControllingPlayer
//=============================================================================
Player * Object::getControllingPlayer() const
{
	const Team* myTeam = this == s_seenObject ? s_seenTeam : this->getTeam();
	if (myTeam)
		return myTeam->getControllingPlayer();

	return nullptr;
}

//=============================================================================
void Object::setProducer(const Object* obj)
{
	m_producerID = obj ? obj->getID() : INVALID_ID;
// seems like a good idea, but is not. (srj)
//	if (obj)
//		m_indicatorColor = obj->m_indicatorColor;
}

//=============================================================================
void Object::setBuilder( const Object *obj )
{

  m_builderID = obj ? obj->getID() : INVALID_ID;

}

//=============================================================================
void Object::setCustomIndicatorColor(Color c)
{
	if (m_indicatorColor != c)
	{
		m_indicatorColor = c;
		if (m_drawable)
			m_drawable->changedTeam();
	}
}

//=============================================================================
void Object::removeCustomIndicatorColor()
{
	setCustomIndicatorColor(0);
}

//=============================================================================
// Object::getIndicatorColor
//=============================================================================
Color Object::getIndicatorColor() const
{
	if (m_indicatorColor == 0)
	{
		const Team *myTeam = getTeam();
		if (myTeam)
		{
			const Player* p = myTeam->getControllingPlayer();
			if (p)
			{
				return p->getPlayerColor();
			}
		}
		return GameMakeColor(0, 0, 0, 255);
	}
	else
	{
		return m_indicatorColor;
	}
}

//=============================================================================
// Object::getNightIndicatorColor - used to make blue/purple easier to see on night models.
//=============================================================================
Color Object::getNightIndicatorColor() const
{
	if (m_indicatorColor == 0)
	{
		const Team *myTeam = getTeam();
		if (myTeam)
		{
			const Player* p = myTeam->getControllingPlayer();
			if (p)
			{
				return p->getPlayerNightColor();
			}
		}
		return GameMakeColor(0, 0, 0, 255);
	}
	else
	{
		return m_indicatorColor;
	}
}

//=============================================================================
// Object::isLogicallyVisible
//=============================================================================
Bool Object::isLogicallyVisible() const
{
	const Object* obj = getOuterObject();

	// Disguisers are always visible to all players, irrespective of any stealth
	// status. We thus need to check the type rather than the status as the
	// disguise status is absent during the disguise transition phase.
	if (obj->isKindOf(KINDOF_DISGUISER))
		return true;

	if (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED))
	{
		const Player* player = rts::getObservedOrLocalPlayer();
		const Relationship relationship = player->getRelationship(getTeam());

		if (player->isPlayerActive() && relationship != ALLIES)
			return false;
	}

	return true;
}

//=============================================================================
// Object::isLocallyControlled
//=============================================================================
Bool Object::isLocallyControlled() const
{
	return getControllingPlayer() == ThePlayerList->getLocalPlayer();
}

//=============================================================================
// Object::isLocallyViewed
//=============================================================================
Bool Object::isLocallyViewed() const
{
	return getControllingPlayer() == rts::getObservedOrLocalPlayer();
}

//=============================================================================
// Object::isLocallyControlled
//=============================================================================
Bool Object::isNeutralControlled() const
{
	return getControllingPlayer() == ThePlayerList->getNeutralPlayer();
}

//-------------------------------------------------------------------------------------------------
inline Bool isPosDifferent(const Coord3D* a, const Coord3D* b)
{
	// this is necessary because PhysicsBehavior may generate tiny changes even when
	// "standing still", due to roundoff errors. It's important that we only invalidate
	// the PartitionManager stuff when the pos/orientation really changes (for efficiency purposes)
	// so we must put in some cleverness...
	const Real THRESH = 0.01f;

	if (fabs(a->x - b->x) > THRESH)
		return true;

	if (fabs(a->y - b->y) > THRESH)
		return true;

	if (fabs(a->z - b->z) > THRESH)
		return true;

	return false;
}

//-------------------------------------------------------------------------------------------------
inline Bool isAngleDifferent(Real a, Real b)
{
	// this is necessary because PhysicsBehavior may generate tiny changes even when
	// "standing still", due to roundoff errors. It's important that we only invalidate
	// the PartitionManager stuff when the pos/orientation really changes (for efficiency purposes)
	// so we must put in some cleverness...

	const Real THRESH = 0.01f;	// in radians, this is approx 1/2 degree.

	if (fabs(a - b) > THRESH)
		return true;

	return false;
}

//-------------------------------------------------------------------------------------------------
void Object::reactToTurretChange( WhichTurretType turret, Real oldRotation, Real oldPitch )
{
	Real currentRotation = 0.0f;
	Real currentPitch = 0.0f;
	if( getAI() )
	{
		getAI()->getTurretRotAndPitch( turret, &currentRotation, &currentPitch );
	}
	Bool rotationChange = (currentRotation != oldRotation);
//	Bool pitchChange = (currentPitch != oldPitch);

	if( rotationChange )
	{
		for (ContainModuleInterface *c : m_contains)
			if (c)
				c->containReactToTransformChange();
	}
}

//-------------------------------------------------------------------------------------------------
//DECLARE_PERF_TIMER(Object_reactToTransformChange)
// OpenCNC (R5.13): told when an object jumps far in a frame (GGC_RA3_JUMPS=1: who moved it, in the log)
void (*TheObjectJumpWatch)(const Object *obj, const Coord3D &from) = nullptr;
Real TheObjectJumpDistance = 100.0f;

void Object::reactToTransformChange(const Matrix3D* oldMtx, const Coord3D* oldPos, Real oldAngle)
{
	//USE_PERF_TIMER(Object_reactToTransformChange)
	if(_isnan(getPosition()->x) || _isnan(getPosition()->y) || _isnan(getPosition()->z)) {
		DEBUG_CRASH(("Object pos is nan."));
		TheGameLogic->destroyObject(this);
	}
	if (TheObjectJumpWatch && oldPos && (oldPos->x != 0 || oldPos->y != 0))
	{
		const Real dx = getPosition()->x - oldPos->x, dy = getPosition()->y - oldPos->y;
		if (dx * dx + dy * dy > TheObjectJumpDistance * TheObjectJumpDistance)
			TheObjectJumpWatch(this, *oldPos);
	}
	if (m_drawable)
	{
  	m_drawable->setTransformMatrix( this->getTransformMatrix() );
	}

	Bool posDiff = isPosDifferent(oldPos, getPosition());
	Bool angDiff = isAngleDifferent(oldAngle, getOrientation());

	if (posDiff || angDiff)
	{
		if (m_partitionData)
			m_partitionData->makeDirty(true);

		for (ContainModuleInterface *c : m_contains)
			if (c)
				c->containReactToTransformChange();
	}

	if (posDiff)
	{
		setTriggerAreaFlagsForChangeInPosition(); // Update for entered/exited

		Region3D mapExtent;
		TheTerrainLogic->getExtent(&mapExtent);
		if (mapExtent.containsWithin(getPosition()->asCoord2D()))
			m_privateStatus &= ~OFF_MAP;
		else
			m_privateStatus |= OFF_MAP;
	}
}

//-------------------------------------------------------------------------------------------------
ObjectShroudStatus Object::getShroudedStatus(Int playerIndex) const
{
	if (getTemplate()->isKindOf( KINDOF_ALWAYS_VISIBLE ))
		return OBJECTSHROUD_CLEAR;

	if (m_partitionData)
		return m_partitionData->getShroudedStatus(playerIndex);

	// This can happen for objects removed from the partition system (e.g.,
	// for soldiers that are garrisoned inside a building).
	return OBJECTSHROUD_CLEAR;
}

//-------------------------------------------------------------------------------------------------
/** Something is attempting to damage this object */
//-------------------------------------------------------------------------------------------------
void Object::attemptDamage( DamageInfo *damageInfo )
{
	// (a test aid) GGC_RA3_DAMAGELOG=<template name>: each damage to one of them, from what (reads only)
	static const char *damageLog = getenv("GGC_RA3_DAMAGELOG");
	if (damageLog && getTemplate()->getName().compareNoCase(damageLog) == 0)
	{
		const Object *src = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		fprintf(stderr, "[ra3damage] frame %u %u %s takes %.1f type %d death %d from %u %s\n", TheGameLogic->getFrame(),
			(unsigned)getID(), getTemplate()->getName().str(), damageInfo->in.m_amount, (int)damageInfo->in.m_damageType,
			(int)damageInfo->in.m_deathType, (unsigned)damageInfo->in.m_sourceID, src ? src->getTemplate()->getName().str() : "-");
	}
	// OpenCNC (rules 4, E214 12-08, the 12-07 order's 9-2a ATTACH_ABSORB: R48B-2 4; 7D2310's leech list before its protector list, E1 + E2)
	// the attachments leeching its damage (the point defence drone, the burst drone: RA3AttachUpdate::ra3LeechDamage): an absorber took the
	// hit whole -> nothing done here. A Red Alert 3 game of rules 4 only; GGC_RA3_ATTACH_ABSORB_OLD=1: nothing (no list is made)
	if (TheGlobalData->m_ra3Only && RA3AttachUpdate::ra3LeechDamage(this, damageInfo))
		return;
	// OpenCNC (rules 4, E178 12-06, R44C-7 / NBM-11 / NBM-12: 7D2310's protector list first, 73EAE0 / 770CC0, E1 + E2) the shields and black
	// hole armors protecting it (RA3ShieldSphereUpdate::ra3Protect): taken whole by a shield or negated by an armor -> nothing done.
	// GGC_RA3_SHIELD_ABSORB_OLD=1 and GGC_RA3_MAGNET_PULL_OLD=1: nothing here (the shield's absorbs below, as before)
	if (RA3ShieldSphereUpdate::ra3Protect(this, damageInfo))
		return;
	// (OpenCNC) a Red Alert 3 object's attribute modifiers: INVULNERABLE takes nothing, ARMOR times what it takes
	if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(this))
	{
		if (damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE)
		{
			// OpenCNC (rules 4, E92 11-30, AM-19: 75BF70, E1 + E2) INVULNERABLE and ARMOR are the body's armor step's
			// (ActiveBody::ra3ArmorStep: the Iron Curtain's 0.0001 a hit, ARMOR after the type's coefficient, none on healing).
			// GGC_RA3_ATTRMOD_ARMORSTEP_OLD=1: here, nothing taken and times ARMOR first, as before
			const Bool ra3ArmorStepOn = RA3AttributeModifierPool::armorStepOn();
			if (!ra3ArmorStepOn && pool->has(RA3AttributeModifierPool::INVULNERABLE))
				return;
			// (R5.10) an Athena cannon's shield around it takes what comes from outside
			if (RA3ShieldSphereUpdate::absorbs(this, damageInfo))
				return;
			// (R6.8) a Nanoswarm Hive's dome: nothing gets through it either way
			if (RA3EncloseUpdate::blocks(this, damageInfo))
				return;
			if (!ra3ArmorStepOn)
				damageInfo->in.m_amount *= pool->multiplier(RA3AttributeModifierPool::ARMOR);
		}
	}

	BodyModuleInterface* body = getBodyModule();
	if (body)
		body->attemptDamage( damageInfo );

	// Process any shockwave forces that might affect this object due to the incurred damage
	if (damageInfo->in.m_shockWaveAmount > 0.0f && damageInfo->in.m_shockWaveRadius > 0.0f)
	{
	  //KindOfMaskType immuneToShockwaveKindofs;                                                                      //NEW RESTRICTIONS ADDED
	  //immuneToShockwaveKindofs.set(KINDOF_PROJECTILE);// projectiles go idle in midair when they get sw'd           //NEW RESTRICTIONS ADDED
	  //immuneToShockwaveKindofs.set(KINDOF_PRODUCED_AT_HELIPAD);//helicopters go all wonky when they get shockwaved  //NEW RESTRICTIONS ADDED

		PhysicsBehavior *behavior = getPhysics();
		if ( behavior && (isAirborneTarget() == FALSE) && (! isKindOf(KINDOF_PROJECTILE) ) )
//		if (behavior && isAnyKindOf( immuneToShockwaveKindofs ) == FALSE )//NEW RESTRICTIONS ADDED
		{
			// Calculate the shockwave taperoff amount due to distance from ground zero
			Real shockWaveScalar = damageInfo->in.m_shockWaveVector.length();
			Real distanceFromCenter = min(1.0f, shockWaveScalar / damageInfo->in.m_shockWaveRadius);
			Real distanceTaper = (distanceFromCenter) * (1.0f - damageInfo->in.m_shockWaveTaperOff);
			Real shockTaperMult = 1.0f - distanceTaper;

			// Set up the shockwave force to use apply on object
			Coord3D shockWaveForce;
			shockWaveForce.set( damageInfo->in.m_shockWaveVector );
			shockWaveForce.normalize();
			shockWaveForce.scale( damageInfo->in.m_shockWaveAmount * shockTaperMult );
			shockWaveForce.z = shockWaveForce.length(); // Apply up force equal to the lateral force for dramatic effect

			// Apply the shock to the object
			behavior->applyShock(&shockWaveForce);

			// Add random rotation to the object for drama

			behavior->applyRandomRotation();

			// Set stunned state due to the shock for the object
      behavior->setStunned(true);

      setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		}
	}


	/// @todo track damage dealt/attempted

	//
	// if actual damage occurred, and this is an object owned by the local player we
	// might do a radar event for under attack. Note that we do not even try
	// to do radar events for DAMAGE_PENALTY as that damage type is a type of damage
	// that occurs with explicit player knowledge
	//
	const char *radarEvOld = GGC_LOGIC_ENV("GGC_RA3_RADAR_EVENT_PARITY_OLD");
	const Bool radarSelfBlock = !(radarEvOld != nullptr && radarEvOld[0] == '1') &&
		TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		(damageInfo->in.m_sourceID == getID() ||
		 (damageInfo->in.m_sourceID != INVALID_ID && TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) != nullptr &&
		  TheGameLogic->findObjectByID(damageInfo->in.m_sourceID)->getRelationship(this) != ENEMIES));
	if( damageInfo->out.m_actualDamageDealt > 0.0f &&
			damageInfo->in.m_damageType != DAMAGE_PENALTY &&
			damageInfo->in.m_damageType != DAMAGE_HEALING &&
			!radarSelfBlock &&
			getControllingPlayer() &&
			!BitIsSet(damageInfo->in.m_sourcePlayerMask, getControllingPlayer()->getPlayerMask()) &&
			m_radarData != nullptr &&
			isLocallyControlled() &&
			!isKindOf( KINDOF_NO_ATTACK_WARNING ) )
		TheRadar->tryUnderAttackEvent( this );

	// OpenCNC (Red Alert 3, R6.9 (3)): what the announcer says about it (its EvaEventArray): attacked -- by fire, by a
	// stealth unit not detected (ambushed), by something its owner does not see, or else (its owner); its owner's ally
	if (TheGlobalData->m_ra3Only && TheEva && damageInfo->out.m_actualDamageDealt > 0.0f &&
			damageInfo->in.m_damageType != DAMAGE_PENALTY && damageInfo->in.m_damageType != DAMAGE_HEALING &&
			getControllingPlayer() && !BitIsSet(damageInfo->in.m_sourcePlayerMask, getControllingPlayer()->getPlayerMask()) &&
			!isKindOf( KINDOF_NO_ATTACK_WARNING ))
	if (const Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
	if (source->getRelationship(this) == ENEMIES)
	{
		// (by an enemy: not a kill or a scenario's health)
		Player *owner = getControllingPlayer();
		const char *ownerType = "damagedOwner";
		if (damageInfo->in.m_damageType == DAMAGE_FLAME && getTemplate()->hasRA3Eva("damagedByFireOwner"))
			ownerType = "damagedByFireOwner";
		// (R6.10 (3)) by a stealth unit not detected: ambushed. (R11.5 (6)) Or one that is hidden but for its firing
		// (CAN_STEALTH, firing now): its stealth goes off while it fires (STEALTH_NOT_WHILE_ATTACKING) -- at 15 frames a
		// second its shot lands after that, on the frame the stealth goes
		else if ((source->testStatus(OBJECT_STATUS_STEALTHED) ||
		          (source->testStatus(OBJECT_STATUS_CAN_STEALTH) && source->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON))) &&
		         !source->testStatus(OBJECT_STATUS_DETECTED) && getTemplate()->hasRA3Eva("ambushed"))
			ownerType = "ambushed";
		else if (source->getShroudedStatus(owner->getPlayerIndex()) >= OBJECTSHROUD_FOGGED &&
		         getTemplate()->hasRA3Eva("damagedFromShroudedSourceOwner"))
			ownerType = "damagedFromShroudedSourceOwner";
		// (R11.5 (6), a test aid) GGC_RA3_EVALOG=1: what each hurt says, and why
		static const Bool evaLog = getenv("GGC_RA3_EVALOG") != nullptr;
		if (evaLog)
			fprintf(stderr, "[ra3eva] frame %u %u hurt by %u (stealthed %d can %d firing %d detected %d): %s\n",
				TheGameLogic->getFrame(), (unsigned)getID(), (unsigned)source->getID(),
				(int)source->testStatus(OBJECT_STATUS_STEALTHED), (int)source->testStatus(OBJECT_STATUS_CAN_STEALTH),
				(int)source->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON), (int)source->testStatus(OBJECT_STATUS_DETECTED), ownerType);
		TheEva->playRA3About(this, ownerType, "damagedAlly", nullptr);
	}

	if (RA3AudioSettings4::pathMusicDynamicOn() && damageInfo->out.m_actualDamageDealt > 0.0f &&
	    damageInfo->in.m_damageType != DAMAGE_PENALTY && damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		if (const Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			RA3AudioSettings4::notifyCombatDamage(source, this, RA3DamageWeaponScope::current(), damageInfo->out.m_actualDamageDealt);
	}
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Scripts::hasRA3Scripts() &&
	    damageInfo->out.m_actualDamageDealt > 0.0f &&
	    damageInfo->in.m_damageType != DAMAGE_PENALTY && damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		if (Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			RA3Scripts::notifyObjectDamaged(this, source);
	}

}

//-------------------------------------------------------------------------------------------------
void Object::attemptHealing(Real amount, const Object* source)
{
	BodyModuleInterface* body = getBodyModule();
	if (body)
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_HEALING;
		damageInfo.in.m_deathType = DEATH_NONE;
		damageInfo.in.m_sourceID = source ? source->getID() : INVALID_ID;
		damageInfo.in.m_amount = amount;
		body->attemptHealing( &damageInfo );
	}
}

ObjectID Object::getSoleHealingBenefactor() const
{
	UnsignedInt now = TheGameLogic->getFrame();
	if( now > m_soleHealingBenefactorExpirationFrame )
		return INVALID_ID;

	return	m_soleHealingBenefactorID;

}

Bool Object::attemptHealingFromSoleBenefactor ( Real amount, const Object* source, UnsignedInt duration )
{
	///< for the non-stacking healers like ambulance and propaganda

	if( ! source ) // sanity
		return FALSE;

	UnsignedInt now = TheGameLogic->getFrame();
	ObjectID id = source->getID();

// Either it is ok to accept healing from any who offer or this is my guy, calling again
	if( now > m_soleHealingBenefactorExpirationFrame || m_soleHealingBenefactorID == id )
	{
		m_soleHealingBenefactorID = id;
		m_soleHealingBenefactorExpirationFrame = now + duration;

		BodyModuleInterface* body = getBodyModule();
		if (body)
		{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_HEALING;
			damageInfo.in.m_deathType = DEATH_NONE;
			damageInfo.in.m_sourceID = source ? source->getID() : INVALID_ID;
			damageInfo.in.m_amount = amount;
			body->attemptHealing( &damageInfo );
		}

		return TRUE;
	}

	return FALSE;

}


//-------------------------------------------------------------------------------------------------
Real Object::estimateDamage( DamageInfoInput& damageInfo ) const
{
	BodyModuleInterface* body = getBodyModule();
	if (body)
		return body->estimateDamage( damageInfo );

	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E178 12-06, SYS-2: Object_savePose 6E0030, E1) the last becomes what was saved (or where it is, at the first save);
	what is saved, where it is now; the frame */
//-------------------------------------------------------------------------------------------------
void Object::ra3SavePose( UnsignedInt frame )
{
	m_ra3PoseLast = m_ra3PoseHasSaved ? m_ra3PoseSaved : *getPosition();
	m_ra3PoseHasLast = TRUE;
	m_ra3PoseSaved = *getPosition();
	m_ra3PoseHasSaved = TRUE;
	m_ra3PoseStamp = frame;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E178 12-06: 6FD340, E1; r22_results_C 22.7.6) a speed a frame: (where it is - what was saved) / the frames since,
	when saved before this frame; else (where it is - the last) / (the frames since + 1); else none. steppedNow (STAND-IN for 6FD340's
	first test, the mover's own step this frame +0x228 / +0x236): where it is less what was saved this frame */
//-------------------------------------------------------------------------------------------------
void Object::ra3PoseVelocity( Coord3D &v, Bool steppedNow ) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Coord3D *p = getPosition();
	if( steppedNow && m_ra3PoseHasSaved && m_ra3PoseStamp == now )
	{
		v.x = p->x - m_ra3PoseSaved.x;
		v.y = p->y - m_ra3PoseSaved.y;
		v.z = p->z - m_ra3PoseSaved.z;
	}
	else if( m_ra3PoseHasSaved && m_ra3PoseStamp < now )
	{
		const Real k = (Real)( 1.0 / (double)( now - m_ra3PoseStamp ) );
		v.x = k * ( p->x + m_ra3PoseSaved.x * -1.0f );
		v.y = k * ( p->y + m_ra3PoseSaved.y * -1.0f );
		v.z = k * ( p->z + m_ra3PoseSaved.z * -1.0f );
	}
	else if( m_ra3PoseHasLast && m_ra3PoseStamp <= now )
	{
		const Real k = (Real)( 1.0 / (double)( now - m_ra3PoseStamp + 1 ) );
		v.x = k * ( p->x - m_ra3PoseLast.x );
		v.y = k * ( p->y - m_ra3PoseLast.y );
		v.z = k * ( p->z - m_ra3PoseLast.z );
	}
	else
		v.zero();
}

//-------------------------------------------------------------------------------------------------
/** Do so much damage to an object that it will certainly die */
//-------------------------------------------------------------------------------------------------
void Object::kill( DamageType damageType, DeathType deathType )
{
	DamageInfo damageInfo;

	// Do unmodifiable damage equal to their max health to kill.
	damageInfo.in.m_damageType = damageType;
	damageInfo.in.m_deathType = deathType;
	damageInfo.in.m_sourceID = INVALID_ID;
	damageInfo.in.m_amount = getBodyModule()->getMaxHealth();
	damageInfo.in.m_kill = TRUE; // Triggers object to die no matter what.
	attemptDamage( &damageInfo );

	DEBUG_ASSERTCRASH(!damageInfo.out.m_noEffect, ("Attempting to kill an unKillable object (InactiveBody?)"));

}

//-------------------------------------------------------------------------------------------------
/** Restore max health to this Object */
//-------------------------------------------------------------------------------------------------
void Object::healCompletely()
{
	attemptHealing(HUGE_DAMAGE_AMOUNT, nullptr);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::setEffectivelyDead(Bool dead)
{
	if (dead)
		BitSet(m_privateStatus, EFFECTIVELY_DEAD);
	else
		BitClear(m_privateStatus, EFFECTIVELY_DEAD);

	if (dead)
	{
		if( m_radarData )
			TheRadar->removeObject( this );
		RA3GlobalSettings1C::onObjectRemoved(this);
	}
}

//-------------------------------------------------------------------------------------------------
void Object::setCaptured(Bool isCaptured)
{
	if (isCaptured)
		BitSet(m_privateStatus, CAPTURED);
	else
	{
		DEBUG_LOG(("Clearing Captured Status. This should never happen. jkmcd"));
		BitClear(m_privateStatus, CAPTURED);
	}

	// No need to see if we should skip updates, this flag has no effect on skipping updates.
}



//-------------------------------------------------------------------------------------------------
Bool Object::isStructure() const
{
	return isKindOf(KINDOF_STRUCTURE);
}

//-------------------------------------------------------------------------------------------------
Bool Object::isFactionStructure() const
{
	return isAnyKindOf( KINDOFMASK_FS );
}

//-------------------------------------------------------------------------------------------------
Bool Object::isNonFactionStructure() const
{
	return isStructure() && !isFactionStructure();
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @performance bobtista 13/11/2025 Use cached hero count for O(1) lookup instead of O(n) iteration.
Bool Object::isHero() const
{
	for (ContainModuleInterface *contain : m_contains)
	{
		if( contain && contain->getHeroUnitsContained() > 0 )
		{
			return TRUE;
		}
	}
	return isKindOf( KINDOF_HERO );
}

//-------------------------------------------------------------------------------------------------
void Object::setReceivingDifficultyBonus(Bool receive)
{
	if (receive == m_isReceivingDifficultyBonus) {
		return;
	}

	m_isReceivingDifficultyBonus = receive;
	getControllingPlayer()->friend_applyDifficultyBonusesForObject(this, m_isReceivingDifficultyBonus);
}

//-------------------------------------------------------------------------------------------------
//- DISABLEDNESS STUFF ----------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, result-A package 3: the disabling's side effects; claude_docs/apk3_1129.md) each under rules 4 unless its
// _OLD=1: GGC_RA3_IGNORE_POWERDOWN_OLD (B: status 200), GGC_RA3_RIDER_DISABLE_OLD (C: the riders), GGC_RA3_POWERED_KIND_OLD (D:
// the power's Lua events sent by the low-power callback, Player.cpp ra3PowerDisable, not here), GGC_RA3_DISABLED_STATUS_OLD
// (E: statuses 145 / 141)
static Bool ra3DisableSwitchOn( const char *value ) { return Pathfinder::ra3Rules4Game() && !( value != nullptr && value[0] == '1' ); }
static Bool ra3IgnorePowerDownOn() { return ra3DisableSwitchOn( GGC_LOGIC_ENV("GGC_RA3_IGNORE_POWERDOWN_OLD") ); }
static Bool ra3RiderDisableOn() { return ra3DisableSwitchOn( GGC_LOGIC_ENV("GGC_RA3_RIDER_DISABLE_OLD") ); }
static Bool ra3PoweredKindOn() { return ra3DisableSwitchOn( GGC_LOGIC_ENV("GGC_RA3_POWERED_KIND_OLD") ); }
static Bool ra3DisabledStatusOn() { return ra3DisableSwitchOn( GGC_LOGIC_ENV("GGC_RA3_DISABLED_STATUS_OLD") ); }
/// OpenCNC (rules 4, E153 12-05, package 9B Lua: LUA-2; claude_docs/pkg9_1205.md) GGC_RA3_EMP_LUA_OLD (=1: none, as before)
static Bool ra3EmpLuaOn() { return TheGlobalData->m_ra3Only && ra3DisableSwitchOn( GGC_LOGIC_ENV("GGC_RA3_EMP_LUA_OLD") ); }
/// OpenCNC (rules 4, E146 12-04, spec B: the chrono / protocol package, claude_docs/chronopkg_1204.md) GGC_RA3_PP_DISABLEPAUSE_OLD
static Bool ra3DisablePauseOn() { return RA3SpecialPowerModule::ra3DisablePauseOn(); }

/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8 / r28 8.5 (r28 B 28.6.1: 7CEAB0 sets 7AE860(1 = USER_PARALYZED,
/// 0x3FFFFFFF) entering a level with OnEnterDisable, 745A50(1) clears it, E1 + E2; no reader of type 1 alone in the original, E2; the R48A
/// mask census, E2) see the header. Red Alert 3 deals no subdual damage: its SUBDUED is the freeze's only. STAND-IN: kept in the SUBDUED
/// slot (ours PARALYZED holds the original's 1 and 4 together: the knock-down's and the paralyse nuggets' timed disable would cut a freeze
/// short, a thaw would end them)
Bool Object::ra3FreezeTypeOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FREEZE_TYPE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE; R49-10, E1 + E2 + E3) see the header
Bool Object::ra3KnockNoDisableOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KNOCKDOWN_NODISABLE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E226 12-11) GGC_RA3_KNOCK_LOG=1: a knock-down's steps in the log (prints only)
static Bool ra3KnockLog()
{
	static const Bool on = getenv("GGC_RA3_KNOCK_LOG") != nullptr && getenv("GGC_RA3_KNOCK_LOG")[0] == '1';
	return on;
}

/// OpenCNC (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_NOFIRE: R51-05 = R51A-17, 759DF0's third gate, E2) see the header
Bool Object::ra3KnockNoFireOn()
{
	if (!ra3KnockNoDisableOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KNOCK_NOFIRE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E252, KNOCK_NOFIRE) see the header; GGC_RA3_KNOCK_LOG=1: each request held, a line (prints only)
Bool Object::ra3KnockHoldsFire() const
{
	if (m_ra3KnockdownUntil == 0 || m_ra3StandUpFrame == 0 || !ra3KnockNoFireOn())
		return FALSE;
	if (ra3KnockLog())
		fprintf(stderr, "[ra3knock] frame %u %s %u: fire request held (thrown or lying, up from %u)\n", TheGameLogic->getFrame(),
			getTemplate()->getName().str(), (unsigned)getID(), m_ra3StandUpFrame);
	return TRUE;
}

/// OpenCNC (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_AI_FREEZE: R51-05 = R51A-18, 7A9870, E2) see the header
Bool Object::ra3KnockAiFreezeOn()
{
	if (!ra3KnockNoDisableOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KNOCK_AI_FREEZE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, result-A package 3 C; R41B-4: 7AE860 / 745A50 ask the container's slot 4, 6E8C60, E1) a disable passed on
/// to each rider of a container whose data says so (OpenContain::ra3PassesDisabledToRiders: PassDisabilityToRiders, not one of
/// IgnoreDisabledBitsForRiders), on till the same frame or off; a rider that is a container passes it on in turn
static void ra3PassDisabledToRiders( ContainModuleInterface *contain, DisabledType type, UnsignedInt frame, Bool on )
{
	// STAND-IN: not HELD. The engine's containers hold their riders HELD themselves (GarrisonContain / TransportContain::
	// onContaining, FOREVER): the container's timed HELD would write their deadline over and its end, or any clearing of the
	// container's HELD, free them inside (the calibration e79ap3c1: a bunker's 20 frames of HELD). They are HELD meanwhile
	// all the same, as the original's riders would be
	if( type == DISABLED_HELD )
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
void Object::setDisabled( DisabledType type )
{
	setDisabledUntil(type, FOREVER);
}

//-------------------------------------------------------------------------------------------------
void Object::setDisabledUntil( DisabledType type, UnsignedInt frame )
{
	Bool edgeCase = !isDisabled();

	if( type < 0 || type >= DISABLED_COUNT )
	{
		DEBUG_CRASH( ("Invalid disabled type value %d specified -- doesn't not exist!", type ) );
		return;
	}

	// OpenCNC (rules 4, the push package P-C, Q5; the coordinator 11-18; IDA round 34 A_p2 Q5: E2 7AE860 7AE890-7AE8C4, E1
	// 6B1B40 / 688470) a disable till a later frame, on every call (before the edge test, whatever the type): the goal claim
	// moves to where the unit stands (6B1B40 with its position and layer: our Pathfinder::updateGoal), not for one dead or a
	// HORDE (6B1B40 only records the cell then). Not mapped: 688470's backup of the old goal, 6B1B40's AI vt+628 /
	// Slot_code234 gate, the LARGE_RECTANGLE facing. STAND-IN: which objects hold the claim record (+0x10C, not known): one
	// with an AI, not an aircraft, not contained. GGC_RA3_DISABLED_GOAL_OLD=1: as before
	if( frame > TheGameLogic->getFrame() && getAI() != nullptr && !isKindOf( KINDOF_AIRCRAFT ) && getContainedBy() == nullptr &&
		!isEffectivelyDead() && !getTemplate()->hasRA3KindOfExtra( ThingTemplate::RA3_KIND_HORDE ) &&
		Pathfinder::ra3Rules4Game() &&
		!( GGC_LOGIC_ENV("GGC_RA3_DISABLED_GOAL_OLD") && GGC_LOGIC_ENV("GGC_RA3_DISABLED_GOAL_OLD")[0] == '1' ) &&
		TheAI != nullptr && TheAI->pathfinder() != nullptr )
		TheAI->pathfinder()->updateGoal( this, getPosition(), getLayer() );

	//Handle audio events!
 	AudioEventRTS sound;
	if( type == DISABLED_UNMANNED && !isKindOf( KINDOF_DRONE ) )
	{
		//We've been sniped! Play a splatter sound for the pilot losing his face.
		sound = TheAudio->getMiscAudio()->m_splatterVehiclePilotsBrain;
		sound.setPosition( getPosition() );
		TheAudio->addAudioEvent( &sound );
	}
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the freeze no power-lost sound (a paralysis has none); =1: as before
	else if( type == DISABLED_UNDERPOWERED || type == DISABLED_EMP || ( type == DISABLED_SUBDUED && !ra3FreezeTypeOn() ) || type == DISABLED_HACKED )
	{
		//We've lost power -- make sure we aren't already out of power as the sounds shouldn't happen
		//if you were already disabled.
		if( !isDisabledByType( DISABLED_UNDERPOWERED ) &&
				!isDisabledByType( DISABLED_EMP ) &&
				( !isDisabledByType( DISABLED_SUBDUED ) || ra3FreezeTypeOn() ) &&	// (E205 12-08, 8f-2: FREEZE_TYPE)
				!isDisabledByType( DISABLED_HACKED ) )
		{
			if( isKindOf( KINDOF_STRUCTURE ) )
			{
				sound = TheAudio->getMiscAudio()->m_buildingDisabled;
				sound.setPosition( getPosition() );
				TheAudio->addAudioEvent( &sound );
			}
			else if( isKindOf( KINDOF_VEHICLE ) )
			{
				sound = TheAudio->getMiscAudio()->m_vehicleDisabled;
				sound.setPosition( getPosition() );
				TheAudio->addAudioEvent( &sound );
			}
		}
	}

	Bool ra3PauseEdge = FALSE;	// OpenCNC (rules 4, E146 12-04, spec B: below)
	if( m_disabledTillFrame[ type ] != frame )
	{
		// an edge-test for disabledness, for type. This INCREMENTS m_pauseCount
		// srj sez: HELD never disables special powers.
		// OpenCNC (rules 4, E146 12-04, spec B: 7AE860 pauses at its end, a type new on it with a frame later than now) not here then
		// (ra3PauseEdge). GGC_RA3_PP_DISABLEPAUSE_OLD=1: as before
		if ( !ra3DisablePauseOn() && type != DISABLED_HELD && !isDisabledByType( type ) )
			pauseAllSpecialPowers( TRUE );
		ra3PauseEdge = ra3DisablePauseOn() && !isDisabledByType( type ) && frame > TheGameLogic->getFrame();

		const Bool wasUnderpowered = type == DISABLED_UNDERPOWERED && isDisabledByType( type );
		const Bool wasType = isDisabledByType( type );	// (S-A3c)
		m_disabledTillFrame[ type ] = frame;
		m_disabledMask.set( type, frame > TheGameLogic->getFrame() );
		// OpenCNC (rules 4, S-A3c; 741020 / 7410F0, E1) a building's unpack paused / resumed as the type comes on / goes off
		if( wasType != isDisabledByType( type ) && TheGlobalData->m_ra3Only )
			RA3StructureUnpackUpdate::ra3NoteDisabled( this, type, isDisabledByType( type ) );
		// OpenCNC (rules 4, E91 11-29, GD-5; 7ACFD0 / 7AD0D0, E1) a tech source EMP'd or paralysed, or well again: its receivers
		// look again (RA3TechUpgrade::ra3NoteDisabled; GGC_RA3_DEP_TECH_SOURCE_OLD=1: nothing)
		if( wasType != isDisabledByType( type ) )
			RA3TechUpgrade::ra3NoteDisabled( this, type, isDisabledByType( type ) );
		// OpenCNC (Red Alert 3, R10.10): the object scripts' OnPowerOutage (drawn only: the lights off)
		// (rules 4, result-A package 3 D: sent by the low-power callback instead, as 841E40; GGC_RA3_POWERED_KIND_OLD=1: here)
		if( type == DISABLED_UNDERPOWERED && !wasUnderpowered && isDisabledByType( type ) && TheGlobalData->m_ra3Only &&
			!ra3PoweredKindOn() )
			RA3ObjectScripts::powerChanged( this, FALSE );
		// OpenCNC (rules 4, result-A package 3 E; R40A-8 / R41B-9: atk20.c 7AE860, E1; masks41 7AEB70 / 7AEBA4, E2) Red Alert 3's
		// status 145 USER_PARALYZED with its type 1 USER_PARALYZED (ours PARALYZED: Red Alert 3's 1 and 4 in one, STAND-IN), 141
		// POWERED_DOWN_EMP with 2 EMP; off in clearDisabled (745D27 / 745D59). No reader of either in the data. Not here: their
		// model conditions 379 / 380 (the drawing's) and the EMP's Lua events. GGC_RA3_DISABLED_STATUS_OLD=1: none, as before
		if( isDisabledByType( type ) && ( type == DISABLED_PARALYZED || type == DISABLED_EMP ) && ra3DisabledStatusOn() )
			RA3WeaponStatuses::set( this, type == DISABLED_PARALYZED ? "USER_PARALYZED" : "POWERED_DOWN_EMP", TRUE );
		// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the freeze is the original's type 1: status 145
		// USER_PARALYZED with it (7AE860, masks41 7AEB70, E2). GGC_RA3_FREEZE_TYPE_OLD=1: none, as before
		if( isDisabledByType( type ) && type == DISABLED_SUBDUED && ra3FreezeTypeOn() && ra3DisabledStatusOn() )
			RA3WeaponStatuses::set( this, "USER_PARALYZED", TRUE );
		// OpenCNC (rules 4, E153 12-05, package 9B Lua: LUA-2 / AP3-7 (c); 7AE860 type 2 sends 19, E1 r40_result_A) EMP coming on:
		// the object scripts' OnPowerOutage (drawn only: a building's lights off). GGC_RA3_EMP_LUA_OLD=1: none, as before
		if( type == DISABLED_EMP && !wasType && isDisabledByType( type ) && ra3EmpLuaOn() )
			RA3ObjectScripts::powerChanged( this, FALSE );
		// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 DISGUISE_DISABLE_REVEAL: R51-80 = R51E-60, 7AE860 -> 6DD630 -> 753C70 as a
		// bit goes from 0 to 1, E2 + E1) a non-infantry disguised unit revealed by its disabling (RA3DisguiseUpdate::ra3NoteDisabled: the
		// types, the switch GGC_RA3_DISGUISE_DISABLE_REVEAL_OLD)
		if( !wasType && isDisabledByType( type ) && TheGlobalData->m_ra3Only )
			RA3SpecialDisguiseUpdate::ra3NoteDisabled( this, type );

		if( m_drawable )
		{
			if( isDisabled() )
			{
				// Held does not tint anybody.  If we are multiply disabled, the other setting will hit the tint,
				// and in clear, only-held and not-disabled are both causes to untint.
				// Doh. Also shouldn't be tinting when disabled by scripting.
				// Doh^2. Also shouldn't be CLEARING tinting if we're disabling by held or script disabledness
				// Doh^3. Unmanned is no tint too
				// OpenCNC (Red Alert 3, 2026-10-29): Red Alert 3 darkens neither the paralysed nor the falling, and greys a
				// sniped pilot's vehicle a little (its 0x6FBC60)
				const Bool ra3 = TheGlobalData->m_ra3Only;
				if( type != DISABLED_HELD && type != DISABLED_SCRIPT_DISABLED && type != DISABLED_UNMANNED &&
					!( ra3 && ( type == DISABLED_PARALYZED || type == DISABLED_FREEFALL ) ) &&
					!( type == DISABLED_SUBDUED && ra3FreezeTypeOn() ) )	// (E205 12-08, 8f-2: FREEZE_TYPE) nor the freeze (type 1)
				{
					m_drawable->setTintStatus( TINT_STATUS_DISABLED );
				}
				else if( ra3 && type == DISABLED_UNMANNED )
				{
					m_drawable->setTintStatus( TINT_STATUS_RA3_UNMANNED );
				}
			}
		}

		for (ContainModuleInterface *contain : m_contains)
		{
			if ( !contain )
				continue;
			if ( ra3RiderDisableOn() )
				ra3PassDisabledToRiders( contain, type, frame, TRUE );
			Object *rider = ra3RiderDisableOn() ? nullptr : (Object*)contain->friend_getRider();
			if ( rider )
			{
				rider->setDisabledUntil(type, frame);
			}
		}

		if ( isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) )
		{
			SpawnBehaviorInterface *sbi = this->getSpawnBehaviorInterface();
			if ( sbi )
			{
				//Kris: Patch 1.01 - November 12, 2003
				//Actually, we want to disable the slaves, not order them to go idle! This fix was made to
				//stinger sites getting hit by an EMP to prevent the soldiers from attacking.
				//sbi->orderSlavesToGoIdle( CMD_FROM_AI ); // the canattack() will take care of any future attempts to fire
				sbi->orderSlavesDisabledUntil( type, frame );
			}

		}

	}

	// OpenCNC (rules 4, E146 12-04, spec B: 7AE860's end -> 6DD730(1) -> 70AB10, E1 + E2) a type new on it: each power paused unless one of
	// the disabled bits it has now is one the power ignores (SpecialPowerModule::ra3PausesFor: DisabledTypesToIgnore, HELD by default)
	if( ra3PauseEdge )
		for( BehaviorModule **m = m_behaviors; *m; ++m )
			if( RA3SpecialPowerModule *spm = RA3SpecialPowerModule::fromBehavior( *m ) )
				if( spm->ra3PausesFor( getDisabledFlags() ) )
					spm->pauseCountdown( TRUE );

	if( type == DISABLED_UNMANNED && !isKindOf( KINDOF_DRONE ) )
	{
		//strange but true: If I am a carbomb,
		//my driver actually has a dead-man's
		//trigger for my dynamite...
		//If he gets sniped, I blow up! Wheeee!

		WeaponSetFlags flags;
		flags.set( WEAPONSET_CARBOMB );
		const WeaponTemplateSet* set = getTemplate()->findWeaponTemplateSet( flags );
		if( set && set->testWeaponSetFlag( WEAPONSET_CARBOMB ) )
		{
			Object* sniper = TheGameLogic->findObjectByID( getBodyModule()->getLastDamageInfo()->in.m_sourceID );
			if ( sniper )
				sniper->scoreTheKill( this );

			kill();
		}
		else
		{
			//This vehicle's pilot has been sniped, so we want to clear the veterancy rating (if any)
			if (RA3ExperienceTracker *ra3Xp = getRA3ExperienceTracker())
			{
				ra3Xp->setExperienceAndLevel( 0, FALSE );
			}
			else if (ExperienceTracker *xpTracker = getExperienceTracker())
			{
				xpTracker->setExperienceAndLevel( 0, FALSE );
			}
			//Not only that, but it also loses any healing bonuses it may have earned in its prior life
			{
				static const NameKeyType key_AutoHealBehavior = NAMEKEY("AutoHealBehavior");
				AutoHealBehavior* autoHeal = (AutoHealBehavior*)(findUpdateModule( key_AutoHealBehavior ));
				if (autoHeal)
					autoHeal->undoUpgrade();
				else if (RA3AutoHealBehavior *ra3AutoHeal = RA3AutoHealBehavior::of(this))
					ra3AutoHeal->undoUpgrade();


			}
		}

	}

	// This will only be called if we were NOT disabled before coming into this function.
	if (edgeCase) {
		onDisabledEdge(true);
	}

	// OpenCNC (rules 4, result-A package 3 B; R40A-6 / R41B-6: atk20.c 7AE860's end, E1) UNDERPOWERED while Red Alert 3's status
	// 200 IGNORING_POWER_DOWN is on (a Tesla coil a Tesla trooper charges: AttributeMod_AlliedTeslaBoost) goes off again at once
	// (745A50(6)). 200 going off does not put it back (nor does the original's: the next low-power callback).
	// GGC_RA3_IGNORE_POWERDOWN_OLD=1: as before
	if( type == DISABLED_UNDERPOWERED && isDisabledByType( type ) && ra3IgnorePowerDownOn() &&
		RA3WeaponStatuses::isOn( this, "IGNORING_POWER_DOWN" ) )
		clearDisabled( DISABLED_UNDERPOWERED );
}

//-------------------------------------------------------------------------------------------------
UnsignedInt Object::getDisabledUntil( DisabledType type ) const
{
	if( type == DISABLED_ANY )
	{
		UnsignedInt highestFrame = 0;
		//Iterate through each disabled type and return the one with the highest frame.
		for( Int i = 0; i < DISABLED_COUNT; i++ )
		{
			if( m_disabledMask.test( i ) && m_disabledTillFrame[ i ] > highestFrame )
			{
				highestFrame = m_disabledTillFrame[ i ];
			}
		}
		return highestFrame;
	}
	else if( m_disabledMask.test( type ) )
	{
		//Specific query.
		return m_disabledTillFrame[ type ];
	}
	//Not disabled.
	return 0;
}

//-------------------------------------------------------------------------------------------------
Bool Object::clearDisabled( DisabledType type )
{
	if( type < 0 || type >= DISABLED_COUNT )
	{
		DEBUG_CRASH( ("Invalid disabled type value %d specified -- doesn't not exist!", type ) );
		return FALSE;
	}

	if (!isDisabledByType(type)) {
		return FALSE;
	}

	// OpenCNC (Red Alert 3, R5.7): up again after being thrown down (setRA3StandUpFrame)
	// (rules 4, E226 12-11, KNOCKDOWN_NODISABLE) not while a knock-down runs its look on its own frames: a paralysis of another source
	// ending then leaves it alone
	if (type == DISABLED_PARALYZED && TheGlobalData->m_ra3Only && !ra3KnockNoDisableOn())
	{
		m_ra3StandUpFrame = 0;
		clearModelConditionState(MODELCONDITION_STUNNED);
		clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
	}

	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the thaw no power-back sound; =1: as before
	if( type == DISABLED_UNDERPOWERED || type == DISABLED_EMP || ( type == DISABLED_SUBDUED && !ra3FreezeTypeOn() ) || type == DISABLED_HACKED )
	{
		//We've regained power-- make sure we aren't still disabled by another type.
	 	AudioEventRTS sound;
		if( (!isDisabledByType( DISABLED_UNDERPOWERED ) || type == DISABLED_UNDERPOWERED ) &&
				(!isDisabledByType( DISABLED_EMP ) || type == DISABLED_EMP ) &&
				(!isDisabledByType( DISABLED_SUBDUED ) || type == DISABLED_SUBDUED || ra3FreezeTypeOn() ) &&	// (E205 12-08, 8f-2: FREEZE_TYPE)
				(!isDisabledByType( DISABLED_HACKED ) || type == DISABLED_HACKED ) )
		{
			if( isKindOf( KINDOF_STRUCTURE ) )
			{
				sound = TheAudio->getMiscAudio()->m_buildingReenabled;
				sound.setPosition( getPosition() );
				TheAudio->addAudioEvent( &sound );
			}
			else if( isKindOf( KINDOF_VEHICLE ) )
			{
				sound = TheAudio->getMiscAudio()->m_vehicleReenabled;
				sound.setPosition( getPosition() );
				TheAudio->addAudioEvent( &sound );
			}
		}
	}


	// an edge-test for disabledness, for type. This DECREMENTS m_pauseCount
	// srj sez: HELD never disables special powers.
	// OpenCNC (rules 4, E146 12-04, spec B: 745A50 -> 6DD730(0), no gate, E2) every type's clearing resumes them, HELD's too.
	// GGC_RA3_PP_DISABLEPAUSE_OLD=1: as before
	if ( ( ra3DisablePauseOn() || type != DISABLED_HELD ) && isDisabledByType( type ) )
		pauseAllSpecialPowers( FALSE );

	for (ContainModuleInterface *contain : m_contains)
	{
		if ( !contain )
			continue;
		if ( ra3RiderDisableOn() )
			ra3PassDisabledToRiders( contain, type, 0, FALSE );
		Object *rider = ra3RiderDisableOn() ? nullptr : (Object*)contain->friend_getRider();
		if( rider  &&  (m_disabledTillFrame[ type ] == FOREVER) )
		{
			rider->clearDisabled(type);
		}
	}

	if ( isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) )
	{
		SpawnBehaviorInterface *sbi = this->getSpawnBehaviorInterface();
		if ( sbi )
		{
			//Kris: Patch 1.02 - December 17, 2003
			//Make sure slaves can recover from being disabled by subdual (stinger site soldier case)
			sbi->orderSlavesToClearDisabled( type );
		}

	}

	m_disabledTillFrame[ type ] = NEVER;
	m_disabledMask.set( type, 0 );
	// OpenCNC (rules 4, result-A package 3 E; 745A50 745D27 / 745D59, E2) statuses 145 / 141 off with the type (setDisabledUntil)
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) 145 stays while the other holds (PARALYZED / the freeze)
	if( ( type == DISABLED_PARALYZED || type == DISABLED_EMP ) && ra3DisabledStatusOn() &&
		!( type == DISABLED_PARALYZED && ra3FreezeTypeOn() && isDisabledByType( DISABLED_SUBDUED ) ) )
		RA3WeaponStatuses::set( this, type == DISABLED_PARALYZED ? "USER_PARALYZED" : "POWERED_DOWN_EMP", FALSE );
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the thaw: 145 off (745A50(1)) unless a paralysis holds
	if( type == DISABLED_SUBDUED && ra3FreezeTypeOn() && ra3DisabledStatusOn() && !isDisabledByType( DISABLED_PARALYZED ) )
		RA3WeaponStatuses::set( this, "USER_PARALYZED", FALSE );
	// OpenCNC (rules 4, S-A3c; 7410F0, E1) the type gone: a building's unpack resumed
	if( TheGlobalData->m_ra3Only )
		RA3StructureUnpackUpdate::ra3NoteDisabled( this, type, FALSE );
	// OpenCNC (rules 4, E91 11-29, GD-5; 7AD0D0, E1) a tech source well again: the receivers within its reach without the upgrade
	// or with a broken source look again (RA3TechUpgrade::ra3NoteDisabled; GGC_RA3_DEP_TECH_SOURCE_OLD=1: nothing)
	RA3TechUpgrade::ra3NoteDisabled( this, type, FALSE );
	// OpenCNC (Red Alert 3, R10.10): the object scripts' OnPowerRestore (drawn only: the lights on)
	// (rules 4, result-A package 3 D: sent by the low-power callback instead, as 841E40; GGC_RA3_POWERED_KIND_OLD=1: here)
	if( type == DISABLED_UNDERPOWERED && TheGlobalData->m_ra3Only && !ra3PoweredKindOn() )
		RA3ObjectScripts::powerChanged( this, TRUE );
	// OpenCNC (rules 4, E153 12-05, package 9B Lua: LUA-2; 745A50 type 2 off without model condition 381 sends 20, E1) EMP gone and
	// not underpowered (STAND-IN for 381): OnPowerRestore (the lights on). GGC_RA3_EMP_LUA_OLD=1: none, as before
	if( type == DISABLED_EMP && !isDisabledByType( DISABLED_UNDERPOWERED ) && ra3EmpLuaOn() )
		RA3ObjectScripts::powerChanged( this, TRUE );

	DisabledMaskType exceptions;
	exceptions.set(DISABLED_HELD);
	exceptions.set(DISABLED_SCRIPT_DISABLED);
	exceptions.set(DISABLED_UNMANNED);
	// OpenCNC (Red Alert 3, 2026-10-29): nor do these darken in Red Alert 3 (setDisabledUntil)
	if (TheGlobalData->m_ra3Only)
	{
		exceptions.set(DISABLED_PARALYZED);
		exceptions.set(DISABLED_FREEFALL);
		if (ra3FreezeTypeOn())	// (E205 12-08, 8f-2: FREEZE_TYPE) nor the freeze
			exceptions.set(DISABLED_SUBDUED);
		if (type == DISABLED_UNMANNED && m_drawable)
			m_drawable->clearTintStatus(TINT_STATUS_RA3_UNMANNED);
	}

	DisabledMaskType myFlagsMinusExceptions = getDisabledFlags();
	myFlagsMinusExceptions.clearAndSet(exceptions, DISABLEDMASK_NONE);

	// to clarify, if I am NOT disabled by anything other than DISABLED_HELD, or DISABLED_SCRIPT_DISABLED

	// to clarify, count inverse intersection gives you the number of exceptions you don't have,
	// and has nothing to do with checking other disabled types
//	if( !isDisabled() || getDisabledFlags().countInverseIntersection( exceptions ) == 0 )
	if( myFlagsMinusExceptions.count() == 0 )
	{
		// I have no disabled flag that is not one of the exceptions above.
		if (m_drawable)
			m_drawable->clearTintStatus( TINT_STATUS_DISABLED );
	}

	checkDisabledStatus();// in case we just edged

	// if we're no longer disabled by anything, then call the edge function.
	if (!isDisabled()) {
		onDisabledEdge(false);
	}
	return TRUE;
}


//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7 DISABLE_EXPIRY: R52-37 = R52B-11) see the header
//-------------------------------------------------------------------------------------------------
Bool Object::ra3DisableExpiryOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DISABLE_EXPIRY_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool Object::ra3PurchasePriceOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PURCHASE_PRICE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E271, DISABLE_EXPIRY) TRUE while GameLogic's pass before the updates runs checkDisabledStatus for an object (ra3ExpireDisabled):
/// the types only there. Not saved: set and cleared inside one call
static Bool s_ra3ExpiryPass = FALSE;

/// (E271, DISABLE_EXPIRY) GGC_RA3_DISABLE_EXPIRY_LOG=1: each type the pass takes off, a line (prints only)
static Bool ra3DisableExpiryLog()
{
	static const Bool on = getenv("GGC_RA3_DISABLE_EXPIRY_LOG") != nullptr && getenv("GGC_RA3_DISABLE_EXPIRY_LOG")[0] == '1';
	return on;
}

/// (E271, DISABLE_EXPIRY) see the header
void Object::ra3ExpireDisabled()
{
	s_ra3ExpiryPass = TRUE;
	checkDisabledStatus();
	s_ra3ExpiryPass = FALSE;
}
//-------------------------------------------------------------------------------------------------
//Checks any timers and clears disabled statii that have expired.
//-------------------------------------------------------------------------------------------------
void Object::checkDisabledStatus()
{
	UnsignedInt now = TheGameLogic->getFrame();
	// OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7 DISABLE_EXPIRY: R52-37 = R52B-11, dxp52 745E10, E2) the pass before the
	// frame's updates (ra3ExpireDisabled): as 745E10, each of the types whose frame has come (now >= it; 745E76 / 745E78) off by
	// clearDisabled (745A50: the powers resumed, the riders', the statuses; the last one off: onDisabledEdge, 7191D0(1)), and nothing
	// else. The knock-down's two frames below are ours by the recordings and stay with the frame's end (R52B-11); so does the PARALYZED a
	// knock-down of the old way holds (GGC_RA3_KNOCKDOWN_NODISABLE_OLD=1: ShockEffect's, its frame the knock-down's own). clearDisabled's
	// own call of this function ("in case we just edged") comes here too while the pass runs
	if (s_ra3ExpiryPass)
	{
		for (Int ra3T = 0; ra3T < DISABLED_COUNT; ++ra3T)
		{
			if (!m_disabledMask.test(ra3T) || now < m_disabledTillFrame[ra3T])
				continue;
			if (ra3T == DISABLED_PARALYZED && !ra3KnockNoDisableOn() && m_ra3KnockdownUntil != 0 &&
				m_disabledTillFrame[ra3T] == m_ra3KnockdownUntil)
				continue;
			if (ra3DisableExpiryLog())
				fprintf(stderr, "[disexp] f%u %u %s type %d off before the updates (till %u)\n", now, (unsigned)getID(),
					getTemplate()->getName().str(), (int)ra3T, m_disabledTillFrame[ra3T]);
			clearDisabled((DisabledType)ra3T);
			m_disabledMask.set((DisabledType)ra3T, 0);
		}
		return;
	}
	// OpenCNC (Red Alert 3, R5.7): thrown down, it lies, then gets up (setRA3StandUpFrame); while it lies it is
	// STUNNED (PhysicsUpdate keeps that when it lands in Red Alert 3 mode)
	// (rules 4, E226 12-11, KNOCKDOWN_NODISABLE: no disable holds it; ra3KnockLies is the HEAD's DISABLED_PARALYZED test otherwise)
	if (m_ra3StandUpFrame && now >= m_ra3StandUpFrame && ra3KnockLies())
	{
		m_ra3StandUpFrame = 0;
		clearModelConditionState(MODELCONDITION_STUNNED);
		clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		setModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		if (ra3KnockLog())	// (E226 12-11: prints only)
			fprintf(stderr, "[ra3knock] frame %u %s %u: standing up\n", now, getTemplate()->getName().str(), (unsigned)getID());
	}
	// OpenCNC (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE) up again at the knock-down's end (the frame the HEAD's
	// PARALYZED ended in: now >= its frame, at the end of the frame), its look off as clearDisabled took it off then
	if (m_ra3KnockdownUntil != 0 && now >= m_ra3KnockdownUntil && ra3KnockNoDisableOn())
	{
		m_ra3StandUpFrame = 0;
		m_ra3KnockdownUntil = 0;
		clearModelConditionState(MODELCONDITION_STUNNED);
		clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		if (ra3KnockLog())
			fprintf(stderr, "[ra3knock] frame %u %s %u: up (the knock-down over, no disable)\n", now, getTemplate()->getName().str(),
				(unsigned)getID());
	}
	for( int i = 0; i < DISABLED_COUNT; i++ )
	{
		DisabledType type = (DisabledType)i;
		if( isDisabledByType( type ) )
		{
			if ( now >= m_disabledTillFrame[ i ] )
			{
				clearDisabled( type ); // This will also DECREMENT m_pauseCount in all specialpowers
				m_disabledMask.set( type, 0 );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Object::pauseAllSpecialPowers( const Bool disabling ) const
{
	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		if (RA3SpecialPowerModule *ra3Sp = RA3SpecialPowerModule::fromBehavior(*m))
		{
			ra3Sp->pauseCountdown( disabling );
			continue;
		}
		SpecialPowerModuleInterface* sp = (*m)->getSpecialPower();
		if (!sp)
			continue;

		sp->pauseCountdown( disabling );// So it will pause if we are disabling.
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** Clear the previous entered/exited flags. */
//-------------------------------------------------------------------------------------------------
void Object::updateTriggerAreaFlags()
{
	Int j = 0;
	// Update the flags, and remove any trigger areas that this object isn't inside.
	for (Int i=0; i<m_numTriggerAreasActive; i++)
	{
		if (!m_triggerInfo[j].isInside)
			continue;
		m_triggerInfo[j].entered = false;
		m_triggerInfo[j].exited = false;
		m_triggerInfo[j].isInside = m_triggerInfo[i].isInside;
		m_triggerInfo[j].pTrigger = m_triggerInfo[i].pTrigger;
		j++;
	}
	m_numTriggerAreasActive = j;
}

//-------------------------------------------------------------------------------------------------
void Object::onCollide( Object *other, const Coord3D *loc, const Coord3D *normal )
{
	// OpenCNC (diagnosis, round 25 C (a); prints only): GGC_RA3_UPDATE_ORDER_LOG=<f0>,<f1> with GGC_RA3_UPDATE_ORDER_IDS:
	// the collisions of those objects in their order ("[uorder] ... collide a -> b")
	{
		static Int s_f0 = -2, s_f1 = -1;
		if (s_f0 == -2)
		{
			s_f0 = -1;
			const char *f = getenv("GGC_RA3_UPDATE_ORDER_LOG");
			if (f != nullptr)
				sscanf(f, "%d,%d", &s_f0, &s_f1);
		}
		const Int fr = (Int)TheGameLogic->getFrame();
		const char *ids = getenv("GGC_RA3_UPDATE_ORDER_IDS");
		if (s_f0 >= 0 && fr >= s_f0 && fr <= s_f1 && ids != nullptr && other != nullptr)
		{
			char a[16], b[16];
			snprintf(a, sizeof(a), "%u", (unsigned)getID());
			snprintf(b, sizeof(b), "%u", (unsigned)other->getID());
			const char *dash = strchr(ids, '-');	// a range <first id>-<last id>
			const UnsignedInt lo = (UnsignedInt)atoi(ids), hi = dash != nullptr ? (UnsignedInt)atoi(dash + 1) : 0;
			if (dash != nullptr ? ((getID() >= lo && getID() <= hi) || (other->getID() >= lo && other->getID() <= hi))
				: (strstr(ids, a) != nullptr || strstr(ids, b) != nullptr))
				fprintf(stderr, "[uorder] f%d collide %s -> %s\n", fr, a, b);
		}
	}
	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		CollideModuleInterface* collide = (*m)->getCollide();
		if (!collide)
			continue;

		// check each time thru the loop, in case a collide module sets it
		if( getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) )
		{
#ifdef DEBUG_CRC
			//DEBUG_LOG(("Object::onCollide() - OBJECT_STATUS_NO_COLLISIONS set"));
#endif
			break;
		}
#ifdef DEBUG_CRC
		//DEBUG_LOG(("Object::onCollide() - calling collide module"));
#endif
		collide->onCollide(other, loc, normal);
	}
}

//-------------------------------------------------------------------------------------------------
Bool Object::isSalvageCrate() const
{
	for( BehaviorModule** m = m_behaviors; *m; ++m )
	{
		CollideModuleInterface* collide = (*m)->getCollide();
		if( collide && collide->isSalvageCrateCollide() )
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/**
	Our owning player is telling us to recheck our UpgradeModules, as an upgrade has completed
 */
void Object::updateUpgradeModules()
{
	if( testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) )
		return; // No upgrade can run if we are under construction.  The three places that clear UnderConstruction will re-update us.

	if( testStatus( OBJECT_STATUS_DESTROYED ) )
		return; // Patch 1.03 -- Fixes crash when you upgrade a fake GLA command center to a real one if (toxic or demo).

	if( getControllingPlayer() == nullptr )
		return;  // This can only happen in game teardown.  No upgrades for you without a player.  Weird crashes are bad.

	if( TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family() )
	{
		RA3UpgradeMaskType ra3Mask;
		ra3Mask.clear();
		if( const RA3PlayerTechManager *ptm = getControllingPlayer()->getRA3PlayerTechManager() )
			ra3Mask = ptm->getCompletedUpgradeMask();
		ra3Mask.set( m_ra3ObjectUpgradesCompleted );

		for (BehaviorModule** module = m_behaviors; *module; ++module)
		{
			RA3UpgradeMuxInterface *ra3Upg = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
			if (!ra3Upg)
				continue;
			if (!ra3Upg->isAlreadyUpgraded())
				ra3Upg->attemptUpgrade(ra3Mask);
		}
		ra3RefreshNativeWeaponSet();
		return;
	}

	const UpgradeMaskType& playerMask = getControllingPlayer()->getCompletedUpgradeMask();
	const UpgradeMaskType& objectMask = getObjectCompletedUpgradeMask();
	UpgradeMaskType maskToCheck = playerMask;
	maskToCheck.set( objectMask );
	// We need to add in all of the already owned upgrades to handle "AND" requiring upgrades.
	// We combine all the masks in case someone has a Object AND Player combination

	for (BehaviorModule** module = m_behaviors; *module; ++module)
	{
		UpgradeModuleInterface* upgrade = (*module)->getUpgrade();
		if (!upgrade)
			continue;

		if( !upgrade->isAlreadyUpgraded() )
		{
			upgrade->attemptUpgrade( maskToCheck );
		}
	}
	ra3RefreshNativeWeaponSet();
}

//-------------------------------------------------------------------------------------------------
//This function sucks.
//It was added for objects that can disguise as other objects and contain upgraded subobject overrides.
//A concrete example is the bomb truck. Different payloads are displayed based on which upgrades have been
//made. When the bomb truck disguises as something else, these subobjects are lost because the vector is
//stored in W3DDrawModule. When we revert back to the original bomb truck, we call this function to
//recalculate those upgraded subobjects.
//-------------------------------------------------------------------------------------------------
void Object::forceRefreshSubObjectUpgradeStatus()
{
	if( TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family() )
	{
		for (BehaviorModule** module = m_behaviors; *module; ++module)
		{
			RA3UpgradeMuxInterface *ra3Upg = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
			if (ra3Upg && ra3Upg->isSubObjectsUpgrade())
				ra3Upg->forceRefreshUpgrade();
		}
		return;
	}
	for (BehaviorModule** module = m_behaviors; *module; ++module)
	{
		UpgradeModuleInterface* upgrade = (*module)->getUpgrade();
		if (!upgrade)
			continue;

		if( upgrade->isSubObjectsUpgrade() )
		{
			upgrade->forceRefreshUpgrade();
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Returns whether an object entered or exited an area. */
//-------------------------------------------------------------------------------------------------
Bool Object::didEnterOrExit() const
{
	if (isKindOf(KINDOF_INERT)) {
		return FALSE;
	}
	// note that this needs to return true if we
	// entered or exited on the current frame OR
	// the previous frame... since the current execution
	// order is ScriptEngine, then ObjectUpdates,
	// enter/exits detected in ObjectUpdate on frame N
	// won't be noticed by the ScriptEngine till frame N+1.
	UnsignedInt now = TheGameLogic->getFrame();
	return m_enteredOrExitedFrame == now || m_enteredOrExitedFrame == now - 1;
}

//-------------------------------------------------------------------------------------------------
/** Returns whether an object entered an area. */
//-------------------------------------------------------------------------------------------------
Bool Object::didEnter(const PolygonTrigger *pTrigger) const
{
	if (!didEnterOrExit())
		return false;

	DEBUG_ASSERTCRASH(!isKindOf(KINDOF_INERT), ("Asking whether an inert object entered or exited. This is invalid."));

	for (Int i=0; i<m_numTriggerAreasActive; i++)
	{
		if (m_triggerInfo[i].entered && m_triggerInfo[i].pTrigger == pTrigger)
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/** Returns whether an object entered an area. */
//-------------------------------------------------------------------------------------------------
Bool Object::didExit(const PolygonTrigger *pTrigger) const
{
	if (!didEnterOrExit())
		return false;

	DEBUG_ASSERTCRASH(!isKindOf(KINDOF_INERT), ("Asking whether an inert object entered or exited. This is invalid."));
	for (Int i=0; i<m_numTriggerAreasActive; i++)
	{
		if (m_triggerInfo[i].exited && m_triggerInfo[i].pTrigger == pTrigger)
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/** Returns whether an object is inside an area. */
//-------------------------------------------------------------------------------------------------
Bool Object::isInside(const PolygonTrigger *pTrigger) const
{
	DEBUG_ASSERTCRASH(!isKindOf(KINDOF_INERT), ("Asking whether an inert is inside a trigger area. This is invalid."));

	for (Int i=0; i<m_numTriggerAreasActive; i++)
	{
		if (m_triggerInfo[i].isInside && m_triggerInfo[i].pTrigger == pTrigger)
			return true;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
/** Get production exit interface in object is present */
// ------------------------------------------------------------------------------------------------
ExitInterface *Object::getObjectExitInterface() const
{
	ExitInterface *exitInterface = nullptr;

	for( BehaviorModule **umod = m_behaviors; *umod; ++umod )
	{
		if( (exitInterface = (*umod)->getUpdateExitInterface()) != nullptr )
			break;
	}

	// If you don't have a fancy one, you may have one from your contain module,
	// since if you can contain something, they will need to get out.
	if( exitInterface == nullptr )
	{
		ContainModuleInterface *cmod = getContain();
		if( cmod )
		{
			exitInterface = cmod->getContainExitInterface();
		}
	}

	return exitInterface;

}

//-------------------------------------------------------------------------------------------------
/** Checks the object against trigger areas when the position changes. */
//-------------------------------------------------------------------------------------------------
void Object::setTriggerAreaFlagsForChangeInPosition()
{
	// projectiles cannot trigger areas. (jkmcd)
	// neither can inert objects, like the radar ping, etc. (jkmcd)
	if (isKindOf(KINDOF_PROJECTILE) || isKindOf(KINDOF_INERT))
		return;

	ICoord3D iPos;
	Coord3D pos = *getPosition();
	iPos.x = REAL_TO_INT(pos.x);
	iPos.y = REAL_TO_INT(pos.y);
	iPos.z = 0; // Trigger areas compare on xy only.
	if (m_iPos.x == iPos.x && m_iPos.y == iPos.y)
	{
		return; // didn't move enough to change integer position.
	}

	if (!isKindOf(KINDOF_IMMOBILE)) {
		if (isKindOf(KINDOF_INFANTRY) || isKindOf(KINDOF_VEHICLE) ) {
			TheGameClient->notifyTerrainObjectMoved(this);
		}
	}

	if (getAIUpdateInterface())
	{
		TheAI->pathfinder()->updatePos(this, getPosition());
	}

	UnsignedInt now = TheGameLogic->getFrame();
	if (m_enteredOrExitedFrame != 0 && m_enteredOrExitedFrame != now)
		updateTriggerAreaFlags();

	// Check for exited.
	Int i;
	for (i=0; i<m_numTriggerAreasActive; i++)
	{
		if (!m_triggerInfo[i].pTrigger->pointInTrigger(m_iPos))
		{
			m_triggerInfo[i].isInside = false;
			m_triggerInfo[i].exited = true;
			m_enteredOrExitedFrame = now;
			if (m_team)
				m_team->setEnteredExited();
			TheGameLogic->updateObjectsChangedTriggerAreas();
#ifdef RTS_DEBUG
			//TheScriptEngine->AppendDebugMessage("Object exited.", false);
#endif
		}
	}

	m_iPos = iPos;

	for (const PolygonTrigger *pTrig = PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext())
	{
		Bool skip = false;
		for (i = 0; i < m_numTriggerAreasActive; i++)
		{
			if (m_triggerInfo[i].pTrigger == pTrig)
			{
				// Already handled this one in the check for exited above.
				skip = true;
				break;
			}
		}
		if (skip)
			continue;
		if (pTrig->pointInTrigger(m_iPos))
		{
			if (m_numTriggerAreasActive < MAX_TRIGGER_AREA_INFOS)
			{
				m_triggerInfo[m_numTriggerAreasActive].isInside = true;
				m_triggerInfo[m_numTriggerAreasActive].entered = true;
				m_triggerInfo[m_numTriggerAreasActive].exited = false;
				m_triggerInfo[m_numTriggerAreasActive].pTrigger = pTrig;
				m_enteredOrExitedFrame = now;
				if (m_team)
					m_team->setEnteredExited();
				TheGameLogic->updateObjectsChangedTriggerAreas();
				++m_numTriggerAreasActive;
#ifdef RTS_DEBUG
				//TheScriptEngine->AppendDebugMessage("Object entered.", false);
#endif
			}
			else
			{
				// Shouldn't happen.
				static Bool didWarn = false;
				if (!didWarn)
				{
					didWarn = true;
					TheScriptEngine->AppendDebugMessage("***WARNING - Too many nested trigger areas. ***", true);
				}
			}
		}

	}

}



//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Object::isInList(Object **pListHead) const
{
	Bool result = m_prev || m_next || *pListHead == this;
#ifdef INTENSE_DEBUG
	Bool found = false;
	for (Object* o = *pListHead; o; o = o->m_next)
	{
		if (o == this)
		{
			found = true;
			break;
		}
	}
	DEBUG_ASSERTCRASH(found==result,("inconsistent links in Object::isInList"));
#endif
	return result;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::prependToList(Object **pListHead)
{
	DEBUG_ASSERTCRASH(!isInList(pListHead), ("obj is already in a list"));

	m_prev = nullptr;
	m_next = *pListHead;
	if (*pListHead)
		(*pListHead)->m_prev = this;
	*pListHead = this;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::setLayer(PathfindLayerEnum layer)
{
	if (layer!=m_layer) {
#define no_SET_LAYER_INTENSE_DEBUG
#ifdef SET_LAYER_INTENSE_DEBUG
		DEBUG_LOG(("Changing layer from %d to %d", m_layer, layer));
		if (m_layer != LAYER_GROUND) {
			if (TheTerrainLogic->objectInteractsWithBridgeLayer(this, m_layer)) {
				DEBUG_CRASH(("Probably shouldn't be changing layer. jba."));
			}
		}
#endif
		TheAI->pathfinder()->removePos(this);
		m_layer = layer;
		TheAI->pathfinder()->updatePos(this, getPosition());
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::setDestinationLayer(PathfindLayerEnum layer)
{
	if (layer!=m_destinationLayer) {
		m_destinationLayer = layer;
	}
}

// ------------------------------------------------------------------------------------------------
/** Set unique ID */
// ------------------------------------------------------------------------------------------------
void Object::setID( ObjectID id )
{

	// sanity
	DEBUG_ASSERTCRASH( id != INVALID_ID, ("Object::setID - Invalid id") );

	// if id hasn't changed do nothing
	if( m_id == id )
		return;

	// remove this objects previous id from the lookup table
	TheGameLogic->removeObjectFromLookupTable( this );

	// assign new id
	m_id = id;

	// add new id to lookup table
	TheGameLogic->addObjectToLookupTable( this );

}

// ------------------------------------------------------------------------------------------------
Real Object::calculateHeightAboveTerrain() const
{
	const Coord3D* pos = getPosition();
	Real terrainZ = TheTerrainLogic->getLayerHeight( pos->x, pos->y, m_layer );
	// OpenCNC (Red Alert 3): the height above the surface, the sea's where there is water: what floats on it (the ships)
	// or goes under it (the submarines) is not in the air
	Real waterZ;
	if (TheGlobalData->m_ra3Only && m_layer == LAYER_GROUND && TheTerrainLogic->isUnderwater( pos->x, pos->y, &waterZ ) && waterZ > terrainZ)
		terrainZ = waterZ;
	Real myZ = pos->z;
	return myZ - terrainZ;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::removeFromList(Object **pListHead)
{
	if (m_next)
		m_next->m_prev = m_prev;

	if (m_prev)
		m_prev->m_next = m_next;
	else
		*pListHead = m_next;

	m_prev = nullptr;
	m_next = nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::friend_prepareForMapBoundaryAdjust()
{
	// NOTE - DO NOT remove from pathfind map. jba.
	// NO NO. jba. TheAI->pathfinder()->removeObjectFromPathfindMap( this );

	// remove from the radar, remove from the partition manager
	TheRadar->removeObject(this);
	ThePartitionManager->unRegisterObject(this);

	// The whole PartitionManager and all of the Looker data is about to be blown away,
	// so forget what I think I have done
	m_partitionLastLook->reset();
	m_partitionRevealAllLastLook->reset();
	m_partitionLastShroud->reset();

	m_partitionLastThreat->reset();
	m_partitionLastValue->reset();

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::friend_notifyOfNewMapBoundary()
{
	ThePartitionManager->registerObject(this);
	TheRadar->addObject(this);
	TheAI->pathfinder()->addObjectToPathfindMap( this );

	// Now that the PartitionManager has finished its reset, we need to relook
	handlePartitionCellMaintenance();

	Region3D mapExtent;
	TheTerrainLogic->getExtent(&mapExtent);
	if (mapExtent.containsWithin(getPosition()->asCoord2D()))
		m_privateStatus &= ~OFF_MAP;
	else
		m_privateStatus |= OFF_MAP;
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Object::calcNaturalRallyPoint(Coord2D *pt)
{
	const Matrix3D *transform = getTransformMatrix();
	Vector3 v;

	//
	// get the natural rally point from the template, this coord is in model space relative
	// to the model (0,0,0)
	//
/*
	const Coord3D *naturalRallyPoint;
  naturalRallyPoint = m_template->getNaturalRallyPoint();
	v.X = naturalRallyPoint->x;
	v.Y = naturalRallyPoint->y;
	v.Z = naturalRallyPoint->z;
*/
	v.Set( 0, 0, 0 );

	// transform the point into world space
	transform->Transform_Vector( *transform, v, &v );

	// we're only concerned with the 2D elements for now
	pt->x = v.X;
	pt->y = v.Y;

}

//-------------------------------------------------------------------------------------------------
Module* Object::findModule(NameKeyType key) const
{
	Module* m = nullptr;

	for (BehaviorModule** b = m_behaviors; *b; ++b)
	{
		if ((*b)->getModuleNameKey() == key)
		{
#ifdef INTENSE_DEBUG
			if (m == nullptr)
			{
				m = *b;
			}
			else
			{
				DEBUG_CRASH(("Duplicate modules found for name %s!",TheNameKeyGenerator->keyToName(key).str()));
			}
#else
			m = *b;
			break;
#endif
		}
	}

	return m;
}

//-------------------------------------------------------------------------------------------------
/**
 * Returns true if object is currently able to move.
 */
/// OpenCNC (rules 4, E148 12-04, GOA-1 release list; R44A-13 / R45B-7 E3: units move out of the factory through their JustBuiltTime
/// HELD) the factory's HELD alone (timed, with MC JUST_BUILT; not another's: a container's, a slow death's, the chrono bombers'
/// wait) does not stop an object moving.
/// STAND-IN: the original's "can move" (717410) is false with any HELD; which of its 59 callers our commands are, E0.
/// GGC_RA3_JUSTBUILT_HELD_OLD=1: as before
static Bool ra3TimedHeldMoves( const Object *obj )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD");
	if( !Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || !obj->isDisabledByType( DISABLED_HELD ) ||
		obj->getDisabledUntil( DISABLED_HELD ) == FOREVER || obj->getContainedBy() != nullptr || obj->getDrawable() == nullptr ||
		!obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT ) )
		return FALSE;
	for( Int t = 0; t < DISABLED_COUNT; ++t )
		if( t != DISABLED_HELD && obj->isDisabledByType( (DisabledType)t ) )
			return FALSE;
	return TRUE;
}

Bool Object::isMobile() const
{
	if (isKindOf(KINDOF_IMMOBILE))
		return false;

	if( isDisabled() && !ra3TimedHeldMoves( this ) )	// (rules 4, E148 12-04, GOA-1: a timed HELD alone, above)
		return false;

	return true;
}

//-------------------------------------------------------------------------------------------------
void Object::scoreTheKill( const Object *victim )
{
	// Do stuff that has nothing to do with experience points here, like tell our Player we killed something
	/// @todo Multiplayer score hook location?

	Player* victimController = victim->getControllingPlayer();
	// if the other player is not a playable side (i.e. they are civilian, observer, whatever)
	// we shouldn't count the kill.
	if (victimController->isPlayableSide() == FALSE)
	{
		return;
	}


	// OpenCNC (multi-game 1.3.6): a Command & Conquer 3 squad's member is worth its experience to its killer; the rest (the
	// players' tallies, ranks, bounties) is the squad's, scored when its last member dies (CC3HordeContain), which gives
	// no experience of its own (its members gave theirs)
	const Bool squadMember = TheGlobalData->m_ra3Only && CC3HordeMemberUpdate::squadOf(victim) != nullptr;
	const Bool squad = TheGlobalData->m_ra3Only && victim->isKindOf( KINDOF_MOB_NEXUS ) && CC3HordeContain::of(victim) != nullptr;

	if ( victim->isKindOf( KINDOF_IGNORED_IN_GUI ) && !squadMember )
		return;


	Player* controller = getControllingPlayer();

	if (victimController && !squadMember)
	{
		victimController->getScoreKeeper()->addObjectLost(victim);
	}

	Relationship r = getRelationship(victim);
	if (r != ENEMIES)
		return;

	// Don't count kills that I do on my own buildings or units, cause thats just silly.
	if (controller == victimController)
	{
		return;
	}

	if (controller && !squadMember)
	{
		controller->getScoreKeeper()->addObjectDestroyed(victim);
		controller->addSkillPointsForKill(this, victim);
		controller->doBountyForKill(this, victim);
	}

	// Now handle experience, if we can gain any
	if (m_ra3ExperienceTracker && m_ra3ExperienceTracker->isAcceptingExperiencePoints() && !squad)
	{
		if (!victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			const Int experienceValue = victim->getRA3ExperienceTracker()
				? victim->getRA3ExperienceTracker()->getExperienceValue(this)
				: (victim->getExperienceTracker() ? victim->getExperienceTracker()->getExperienceValue(this) : 0);
			Real scale = controller ? controller->getRA3ThreatModifier(RA3AttributeModifierPool::EXPERIENCE) : 1.0f;
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(this))
				scale *= pool->multiplier(RA3AttributeModifierPool::EXPERIENCE);
			if (RA3ExperienceTracker::floatXPOn())
			{
				const Real ra3Gain = experienceValue * scale;
				if (ra3Gain > 0.0f)
					m_ra3ExperienceTracker->addExperienceFloat(ra3Gain);
				return;
			}
			const Int scaledValue = REAL_TO_INT_FLOOR(experienceValue * scale + 0.5f);
			m_ra3ExperienceTracker->addExperiencePoints(scaledValue);
		}
	}
	else if (m_experienceTracker && m_experienceTracker->isAcceptingExperiencePoints() && !squad)
	{
		// srj sez: per dustin, no experience (et al) for killing things under construction.
		if (!victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && victim->getExperienceTracker())
		{
			Int experienceValue = victim->getExperienceTracker()->getExperienceValue( this );
			m_experienceTracker->addExperiencePoints( experienceValue );
		}
	}
}

//-------------------------------------------------------------------------------------------------
VeterancyLevel Object::getVeterancyLevel() const
{
	if (m_ra3ExperienceTracker)
		return m_ra3ExperienceTracker->getVeterancyLevel();
	return m_experienceTracker ? m_experienceTracker->getVeterancyLevel() : LEVEL_REGULAR;
}

//-------------------------------------------------------------------------------------------------
void Object::friend_bindToDrawable( Drawable *draw )
{
	m_drawable = draw;
	if (m_drawable)
	{
		ModelConditionFlags set;
		ModelConditionFlags clr;
		for (int i = 0; i < WEAPONSET_COUNT; ++i)
		{
			ModelConditionFlagType mcs = TheWeaponSetTypeToModelConditionTypeMap[i];
			if( mcs != MODELCONDITION_INVALID )
			{
				if (m_curWeaponSetFlags.test(i))
					set.set(mcs);
				else
					clr.set(mcs);
			}
		}
		if (TheGlobalData)
		{
			if (TheGlobalData->m_forceModelsToFollowTimeOfDay)
			{
				set.set(MODELCONDITION_NIGHT, (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT) ? 1 : 0);
			}

			if (TheGlobalData->m_forceModelsToFollowWeather)
			{
				set.set(MODELCONDITION_SNOW, (TheGlobalData->m_weather == WEATHER_SNOWY) ? 1 : 0);
			}
		}
		m_drawable->clearAndSetModelConditionFlags(clr, set);
	}

	for (BehaviorModule** b = m_behaviors; *b; ++b)
	{
		(*b)->onDrawableBoundToObject();
	}
}

//-------------------------------------------------------------------------------------------------
void Object::setSelectable(Bool selectable)
{
	m_isSelectable = selectable;
	if (m_drawable)
	{
		m_drawable->setSelectable(selectable);
	}
}

//-------------------------------------------------------------------------------------------------
Bool Object::isSelectable() const
{
//	return getTemplate()->isKindOf(KINDOF_ALWAYS_SELECTABLE)
//				|| (m_isSelectable
//						&& !testStatus(OBJECT_STATUS_UNSELECTABLE)
//						&& !isEffectivelyDead()
//						&& !getTemplate()->isKindOf(KINDOF_DRONE)//Most drones are unselectable from being slaved, but the SpyDrone needs help
//						);


	if (getTemplate()->isKindOf(KINDOF_ALWAYS_SELECTABLE))
    return TRUE;

	if ( m_isSelectable )
    if ( !testStatus(OBJECT_STATUS_UNSELECTABLE) )
		  if ( !isEffectivelyDead() )
#if !RETAIL_COMPATIBLE_CRC
				if ( !getTemplate()->isKindOf(KINDOF_NO_SELECT) )
#endif
					return TRUE;

  return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool Object::isMassSelectable() const
{
	return isSelectable() && !isKindOf(KINDOF_STRUCTURE);
}

//-------------------------------------------------------------------------------------------------
void Object::setWeaponSetFlag(WeaponSetType wst)
{
	m_curWeaponSetFlags.set(wst);
	m_weaponSet.updateWeaponSet(this);
	if (m_drawable)
	{
		m_drawable->setModelConditionState(TheWeaponSetTypeToModelConditionTypeMap[wst]);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3): a weapon set flag for a status the object comes into and out of (RA3_STATUS_*...): no
	model condition goes with it; the weapon set is chosen again only when it changes. */
void Object::setRA3WeaponSetFlag(WeaponSetType wst, Bool on)
{
	if (m_curWeaponSetFlags.test(wst) == (on != FALSE))
		return;
	m_curWeaponSetFlags.set(wst, on ? 1 : 0);
	m_weaponSet.updateWeaponSet(this);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.8): several of those flags at once (which ones, and those of them on), the weapon set chosen
	again once (RA3WeaponSetUpgrade's index bits). */
void Object::setRA3WeaponSetFlags(const WeaponSetFlags &which, const WeaponSetFlags &on)
{
	WeaponSetFlags flags = m_curWeaponSetFlags;
	flags.clear(which);
	WeaponSetFlags outside = on;	// those of on not in which: left alone
	outside.clear(which);
	WeaponSetFlags set = on;
	set.clear(outside);
	flags.set(set);
	if (flags == m_curWeaponSetFlags)
		return;
	m_curWeaponSetFlags = flags;
	m_weaponSet.updateWeaponSet(this);
}

//-------------------------------------------------------------------------------------------------
void Object::ra3RefreshNativeWeaponSet()
{
	if (!m_modulesReady || !m_weaponSet.hasRA3InitializedSet())
		return;
	if (WeaponSet::ra3NativeWeaponSlotsOn() && !getTemplate()->getRA3WeaponSlots().empty())
		m_weaponSet.updateWeaponSet(this);
}

//-------------------------------------------------------------------------------------------------
void Object::clearWeaponSetFlag(WeaponSetType wst)
{
	m_curWeaponSetFlags.set(wst, 0);
	m_weaponSet.updateWeaponSet(this);
	if (m_drawable)
	{
		m_drawable->clearModelConditionState(TheWeaponSetTypeToModelConditionTypeMap[wst]);
	}
}

//-------------------------------------------------------------------------------------------------
Bool Object::hasSpecialPower( SpecialPowerType type ) const
{
	return TEST_SPECIALPOWERMASK( m_specialPowerBits, type );
}

//-------------------------------------------------------------------------------------------------
Bool Object::hasAnySpecialPower() const
{
  return SPECIALPOWERMASK_ANY_SET( m_specialPowerBits );
}

//-------------------------------------------------------------------------------------------------
void Object::onVeterancyLevelChanged( VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback )
{
#if !RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix Stubbjax 10/12/2025 Do not apply veterancy bonuses and animations for dead units.
	if (isEffectivelyDead())
		return;
#endif

	updateUpgradeModules();

	if (m_ra3ExperienceTracker)
	{
		if (RA3ExperienceTracker::grantDeferOn())
			RA3ExperienceTracker::queueGrant(this, oldLevel, newLevel, provideFeedback);
		else
			RA3ExperienceTracker::applyLevelGrant(this, (Int)oldLevel + 1, (Int)newLevel + 1, provideFeedback, FALSE);
	}
	else
	{
		const UpgradeTemplate* up = TheUpgradeCenter->findVeterancyUpgrade(newLevel);
		if (up)
			giveUpgrade(up);

		if (m_ra3AttributeModifiers)
			m_ra3AttributeModifiers->onVeterancyLevelChanged((Int)newLevel);
	}

	BodyModuleInterface* body = getBodyModule();
	if (body)
		body->onVeterancyLevelChanged( oldLevel, newLevel, provideFeedback );

	switch (newLevel)
	{
		case LEVEL_REGULAR:
			clearWeaponSetFlag(WEAPONSET_VETERAN);
			clearWeaponSetFlag(WEAPONSET_ELITE);
			clearWeaponSetFlag(WEAPONSET_HERO);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_VETERAN);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_ELITE);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_HERO);
			break;
		case LEVEL_VETERAN:
			setWeaponSetFlag(WEAPONSET_VETERAN);
			clearWeaponSetFlag(WEAPONSET_ELITE);
			clearWeaponSetFlag(WEAPONSET_HERO);
			setWeaponBonusCondition(WEAPONBONUSCONDITION_VETERAN);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_ELITE);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_HERO);
			break;
		case LEVEL_ELITE:
			clearWeaponSetFlag(WEAPONSET_VETERAN);
			setWeaponSetFlag(WEAPONSET_ELITE);
			clearWeaponSetFlag(WEAPONSET_HERO);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_VETERAN);
			setWeaponBonusCondition(WEAPONBONUSCONDITION_ELITE);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_HERO);
			break;
		case LEVEL_HEROIC:
			clearWeaponSetFlag(WEAPONSET_VETERAN);
			clearWeaponSetFlag(WEAPONSET_ELITE);
			setWeaponSetFlag(WEAPONSET_HERO);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_VETERAN);
			clearWeaponBonusCondition(WEAPONBONUSCONDITION_ELITE);
			setWeaponBonusCondition(WEAPONBONUSCONDITION_HERO);
			break;
	}

	Bool doAnimation = provideFeedback &&
		newLevel > oldLevel &&
		!isKindOf(KINDOF_IGNORED_IN_GUI) &&
		isLogicallyVisible();

	if (doAnimation)
		createVeterancyLevelFX(oldLevel, newLevel);
}

void Object::createVeterancyLevelFX(VeterancyLevel oldLevel, VeterancyLevel newLevel)
{
#if RETAIL_COMPATIBLE_CRC
	if (isEffectivelyDead())
		return;
#endif

	if (TheGameLogic->getDrawIconUI())
	{
		if( TheAnim2DCollection && TheGlobalData->m_levelGainAnimationName.isEmpty() == FALSE )
		{
			Anim2DTemplate *animTemplate = TheAnim2DCollection->findTemplate( TheGlobalData->m_levelGainAnimationName );

			Coord3D pos = *getPosition();
			pos.add(m_healthBoxOffset);

			TheInGameUI->addWorldAnimation( animTemplate,
																			&pos,
																			WORLD_ANIM_FADE_ON_EXPIRE,
																			TheGlobalData->m_levelGainAnimationDisplayTimeInSeconds,
																			TheGlobalData->m_levelGainAnimationZRisePerSecond);
		}

		AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_unitPromoted;
		soundToPlay.setObjectID( getID() );
		TheAudio->addAudioEvent( &soundToPlay );
	}
}

//-------------------------------------------------------------------------------------------------
/**
 * Returns true if object currently has some kind of attack capability
 */
Bool Object::isAbleToAttack() const
{

	//******************************************************
	//********* AUTOMATICALLY FALSE CONDITIONS *************
	//******************************************************

	// For things that may or may not be able to normally attack, but are under a status condition
	if( getStatusBits().test( OBJECT_STATUS_NO_ATTACK ) )
		return false;

	// if we're contained within a transport we cannot attack unless it specifically allows us
	const Object *containedBy = getContainedBy();
	ContainModuleInterface * myContain = containedBy ? containedBy->findContainingModule(this) : nullptr;
	DEBUG_ASSERTCRASH( (containedBy == nullptr) || (myContain != nullptr), ("A %s thinks they are contained by something with no contain module!", getTemplate()->getName().str() ) );
	if( myContain && !myContain->isPassengerAllowedToFire( getID() ) )
		return false;


	// We can't fire if under construction
	if( testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) )
		return false;

	// or being sold
	if( testStatus(OBJECT_STATUS_SOLD) )
		return false;

	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) not the freeze: the original tests no type 1 alone (r28 28.6.1, E2), as
	// ours none of PARALYZED here; =1: as before
	if ( isDisabledByType( DISABLED_SUBDUED ) && !ra3FreezeTypeOn() )
    return FALSE; // A Microwave Tank is cooking me

	//We can't fire if we, as a portable structure, are aptly disabled
	if ( isKindOf( KINDOF_PORTABLE_STRUCTURE ) || isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ))
	{
		if( isDisabledByType( DISABLED_HACKED ) || isDisabledByType( DISABLED_EMP ) )
			return false;

    if ( isKindOf( KINDOF_INFANTRY ) ) // I must be a stinger soldier or similar
    {
      for (BehaviorModule** update = getBehaviorModules(); *update; ++update)//expensive search, limited only to stinger soldiers
      {
	      SlavedUpdateInterface* sdu = (*update)->getSlavedUpdateInterface();
	      if ( sdu )
	      {
          ObjectID slaverID = sdu->getSlaverID();
          if ( slaverID != INVALID_ID )
          {
            Object *slaver = TheGameLogic->findObjectByID( slaverID );
			if ( slaver && slaver->isDisabledByType( DISABLED_SUBDUED ) && !ra3FreezeTypeOn() )	// (E205 12-08, 8f-2: FREEZE_TYPE)
              return FALSE;// if my stinger site is subdued, so am I
          }

          break;//only expect one slavedupdate, so stop searching
	      }
      }
    }


	}



	//We can't fire if all our weapons are disabled!
	//Currently, only turreted weapons can be disabled.
	//ONLY DO THIS CHECK IF OUR UNIT DOESN'T HAVE THE
	//KINDOF_CAN_ATTACK flag... nuke cannons have disabled
	//turrets when not deployed, and need to be able to attack to deploy!
	//Strategy centers can't attack when bombardment isn't active!
	Bool anyEnabled = FALSE;
	Bool anyWeapon = FALSE;
	const AIUpdateInterface *ai = getAI();
	if( ai && !isKindOf( KINDOF_CAN_ATTACK ) )
	{
		for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
		{
			//Find the weapon in this slot.
			Weapon* weapon = getWeaponInWeaponSlot( (WeaponSlotType)i );
			if( !weapon )
				continue;

			anyWeapon = TRUE;

			//We found a weapon, is it a turret?
			Real dummy;
			WhichTurretType tur = ai->getWhichTurretForWeaponSlot( (WeaponSlotType)i, &dummy );
			if( tur == TURRET_INVALID )
			{
				//Currently impossible to disable a non-turreted weapon, so we
				//have a non turreted weapon that is enabled. Quit.
				anyEnabled = TRUE;
				break;
			}

			if( ai->isTurretEnabled( tur ) )
			{
				//The turret is enable, meaning we have an enabled weapon. Quit.
				anyEnabled = TRUE;
				break;
			}
		}
		if( anyWeapon && !anyEnabled )
		{
			//We failed to find any active weapons.
			return FALSE;
		}
	}


	//***************************************
	//********* TRUE CONDITIONS *************
	//***************************************

	// for certain buildings
	if (isKindOf(KINDOF_CAN_ATTACK))
		return true;

	// for garrisonned buildings that can attack sometimes
	if( getStatusBits().test( OBJECT_STATUS_CAN_ATTACK ) )
		return true;

	// for weaponless transports.  This will make me think I can, but I will check if I literally can by looking
	// at passenger weapons in CanAttack.
	const ContainModuleInterface* contain = getContain();
	if( contain && contain->isPassengerAllowedToFire( getID() ) && contain->getContainCount() > 0 )
		return true;

	// if we have AI and a weapon, assume we know how to use it
	if (getAIUpdateInterface() != nullptr && m_weaponSet.hasAnyWeapon())
	{

// actually, we don't want to do this; we want the troop crawler to be considered "able to attack"
// even if empty, so sayeth Dustin. (srj)
//		// special case: if the only damage we do is DEPLOY, we must have some guys contained.
//		if (m_weaponSet.hasSingleDamageType(DAMAGE_DEPLOY))
//		{
//			return contain->getContainCount() > 0;
//		}
//		else
		{
			return true;
		}
	}

	SpawnBehaviorInterface *spawnInterface = getSpawnBehaviorInterface();
	if( spawnInterface )
	{
		if( spawnInterface->canAnySlavesAttack() )
		{
			return TRUE;
		}
	}

	if (getTemplate()->isEnterGuard())
		return TRUE;

//Default is no
	return false;
}

//-------------------------------------------------------------------------------------------------
/**
	* Mask/Un-Mask an object
	*/
void Object::maskObject( Bool mask )
{

	// set or clear the mask bit
	setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ), mask );

	//
	// when masking objects they become unselected ... we do this in any situation for
	// any player cause you aren't allowed to select masked objects, if the object is not
	// selected (ie, belongs to another player) it's no big deal cause it won't be selected
	// anyway
	//

	if (mask)
		TheGameLogic->deselectObject(this, ~getControllingPlayer()->getPlayerMask() & PLAYERMASK_ALL, TRUE);

}

//-------------------------------------------------------------------------------------------------
/*
 * returns true if the current locomotor is an airborne one
 */
Bool Object::isUsingAirborneLocomotor() const
{
	return ( m_ai && m_ai->hasCurLocomotor() && ((m_ai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0) );
}

//-------------------------------------------------------------------------------------------------
//THIS FUNCTION BELONGS AT THE OBJECT LEVEL BECAUSE THERE IS AT LEAST ONE SPECIAL UNIT
//(ANGRY MOB) WHICH NEEDS LOGIC-SIDE POSITION CALC'S...
//IT WOULD PROBABLY BE WISE TO MOVE ALL THE HARD-CODED DEFAULTS BELOW
//INTO A NEW Drawable::getHealthBox..() WHICH USES GEOM0INFO, MODEL DATA, INI DATA, ETC.
void Object::getHealthBoxPosition(Coord3D& pos) const
{
	pos = *getPosition();
	// OpenCNC (R10.2 / E273 12-18, HEALTHBOX_OFFSET: R52-31 = R52C-6, 5277A0 / 52EA60, E2): over the highest of its UsedForHealthBox shapes +
	// HealthBoxHeightOffset (default 10; GGC_RA3_HEALTHBOX_OFFSET_OLD=1: +10 when no RA3HealthBoxHeight)
	static const Bool hbOffsetOld = getenv("GGC_RA3_HEALTHBOX_OFFSET_OLD") && getenv("GGC_RA3_HEALTHBOX_OFFSET_OLD")[0] == '1';
	const Bool hbOffsetNew = !hbOffsetOld && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
	if (getTemplate()->getRA3HealthBoxHeight() >= 0.0f)
	{
		if (hbOffsetNew)
			pos.z += getTemplate()->getRA3HealthBoxHeight();
		else
			pos.z += std::max(0.0f, getTemplate()->getRA3HealthBoxHeight() - getTemplate()->getRA3HealthBoxOffset() + 10.0f);
	}
	else if (hbOffsetNew)
	{
		pos.z += std::max(0.0f, getGeometryInfo().getMaxHeightAbovePosition() + getTemplate()->getRA3HealthBoxOffset());
	}
	else
	{
		pos.z += getGeometryInfo().getMaxHeightAbovePosition() + 10;
	}
	pos.add(m_healthBoxOffset);

	// this needs to get moved to the mobspawnerupdate
	if (isKindOf(KINDOF_MOB_NEXUS)) // quicker idiot test
	{
		pos.z += 20;// dear God, I confess my kluge, and repent.
	}
}

//-------------------------------------------------------------------------------------------------
//THIS FUNCTION BELONGS AT THE OBJECT LEVEL BECAUSE THERE IS AT LEAST ONE SPECIAL UNIT
//(ANGRY MOB) WHICH NEEDS LOGIC-SIDE POSITION CALC'S...
//IT WOULD PROBABLY BE WISE TO MOVE ALL THE HARD-CODED DEFAULTS BELOW
//INTO A NEW Drawable::getHealthBox..() WHICH USES GEOM0INFO, MODEL DATA, INI DATA, ETC.
Bool Object::getHealthBoxDimensions(Real &healthBoxHeight, Real &healthBoxWidth) const
{

#ifdef CALC_HEALTHBAR_FROM_HITPOINTS
	Real maxHP = getBodyModule()->getMaxHealth();

	if( isKindOf( KINDOF_STRUCTURE ) )
	{
		//enforce healthBoxHeightMinimum/Maximum
		healthBoxHeight = min(3.0f, max(5.0f, maxHP/50));
		//enforce healthBoxWidthMinimum/Maximum
		healthBoxWidth = min(150.0f, max(100.0f, maxHP/10));
		return true;
	}
	else if ( isKindOf(KINDOF_MOB_NEXUS) )
	{
		//enforce healthBoxHeightMinimum/Maximum
		healthBoxHeight = min(3.0f, max(5.0f, maxHP/50));
		//enforce healthBoxWidthMinimum/Maximum
		healthBoxWidth = min(100.0f, max(66.0f, maxHP/10));
		return true;
	}
	else if ( isKindOf( KINDOF_IGNORED_IN_GUI ) )
	{
		healthBoxHeight = 0;
		healthBoxWidth = 0;
		return false;
	}
	else
	{
		//enforce healthBoxHeightMinimum/Maximum
		healthBoxHeight = min(3.0f, max(5.0f, maxHP/50));
		//enforce healthBoxWidthMinimum/Maximum
		healthBoxWidth = min(150.0f, max(35.0f, maxHP/10));
		return true;
	}
#else

	// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad's members have their own (shown while their squad is
	// selected or under the mouse); the squad itself (nobody sees it, it cannot be hurt) has none
	const Bool squadMember = TheGlobalData->m_ra3Only && CC3HordeMemberUpdate::squadOf(this) != nullptr;
	if ( (isKindOf( KINDOF_IGNORED_IN_GUI ) && !squadMember) ||
			 (TheGlobalData->m_ra3Only && isKindOf( KINDOF_MOB_NEXUS ) && CC3HordeContain::of(this)) )
	{
		healthBoxHeight = 0;
		healthBoxWidth = 0;
		return false;
	}

	//just add the major and minor axes
	Real size = MAX(20.0f, MIN(150.0f, (getGeometryInfo().getMajorRadius() + getGeometryInfo().getMinorRadius())) );
	healthBoxHeight = 3.0f;
	healthBoxWidth = MAX(20.0f, size * 2.0f);
	// OpenCNC (R10.2): Red Alert 3's are a little shorter (a construction yard's, 60 by 60: 197 pixels) and taller (a
	// pixel of black around two of colour)
	if (TheGlobalData->m_ra3Only)
	{
		healthBoxHeight = 4.0f;
		healthBoxWidth = MAX(20.0f, size * 1.64f);
	}
	return TRUE;

#endif

}


//-------------------------------------------------------------------------------------------------
/**
 * Update this object instance with properties from the map object
 *
 */
void Object::updateObjValuesFromMapProperties(Dict* properties)
{
	Bool exists;

	AsciiString valStr;
	Bool valBool = false;
	Int valInt = 0;
	Real valReal = 0.0f;

	valStr = properties->getAsciiString(TheKey_objectName, &exists);
	if (exists) {
		setName(valStr);
	}

	valInt = properties->getInt(TheKey_objectMaxHPs, &exists);
	if (exists && valInt >= 0) {
		BodyModuleInterface* body = getBodyModule();
		if (body)	{
			body->setMaxHealth(valInt);
		}
	}

	valInt = properties->getInt(TheKey_objectInitialHealth, &exists);
	if (exists) {
		BodyModuleInterface* body = getBodyModule();
		if (body)	{
			body->setInitialHealth(valInt);
		}
	}

	// set the veterancy level
	valInt = properties->getInt(TheKey_objectVeterancy, &exists);
	if (exists) {
		if (m_experienceTracker && m_experienceTracker->isTrainable())
		{
			m_experienceTracker->setVeterancyLevel((VeterancyLevel)valInt);
		}
	}

	// set the aggressiveness/mood
	valInt = properties->getInt(TheKey_objectAggressiveness, &exists);
	if (exists) {
		AIUpdateInterface *ai = getAIUpdateInterface();
		if (ai)
		{
			ai->setAttitude((AttitudeType)valInt);
		}
	}

	// OpenCNC (Red Alert 3): WorldBuilder initial stance (0=GUARD, 1=AGGRESSIVE, 2=HOLD_POSITION, 3=HOLD_FIRE)
	valInt = properties->getInt(NAMEKEY("objectInitialStance"), &exists);
	if (exists && valInt >= 0 && valInt < AIUpdateInterface::UNIT_STANCE_COUNT)
	{
		if (RA3StancesBehavior *sb = RA3StancesBehavior::of(this))
			sb->setStance(valInt);
		if (AIUpdateInterface *ai = getAIUpdateInterface())
			ai->setUnitStance(valInt);
	}

	// set recruitable
	valBool = properties->getBool(TheKey_objectRecruitableAI, &exists);
	if (exists) {
		if (getAIUpdateInterface())
		{
			getAIUpdateInterface()->setIsRecruitable(valBool);
		}
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(getControllingPlayer()))
				ra3ai->transferUnit(this, valBool);
		}
	}

	// set selectable
	valBool = properties->getBool(TheKey_objectSelectable, &exists);
	if (exists) {
		if (valBool != isSelectable()) {
			setSelectable(valBool);
		}
	}

	// set the stopping distance
	valReal = properties->getReal(TheKey_objectStoppingDistance, &exists);
	if (exists && valReal >= 0.5f)
	{
		if (getAIUpdateInterface() && getAIUpdateInterface()->hasCurLocomotor())
		{
			getAIUpdateInterface()->setCurLocomotorCloseEnoughDist(valReal);
		}
	}

	// set the disabledness of this object
	valBool = properties->getBool(TheKey_objectEnabled, &exists);
	if (exists) {
		setScriptStatus(OBJECT_STATUS_SCRIPT_DISABLED, !valBool);
	}

	// set the disabledness of this object
	valBool = properties->getBool(TheKey_objectPowered, &exists);
	if (exists) {
		setScriptStatus(OBJECT_STATUS_SCRIPT_UNPOWERED, !valBool);
	}

	// set the invulnerability of the object
	valBool = properties->getBool(TheKey_objectIndestructible, &exists);
	if (exists) {
		BodyModuleInterface* body = getBodyModule();
		if (body)	{
			body->setIndestructible(valBool);
		}
	}

	// set the sellability of the object
	valBool = properties->getBool(TheKey_objectUnsellable, &exists);
	if (exists) {
		setScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE, valBool);
	}

	//Set the player targetable setting of the object
	valBool = properties->getBool( TheKey_objectTargetable, &exists );
	if( exists )
	{
		setScriptStatus(OBJECT_STATUS_SCRIPT_TARGETABLE, valBool);
	}

	// adjust the vision distance of this object, overriding its default vision distance
	valInt = properties->getInt(TheKey_objectVisualRange, &exists);
	if (exists)
	{
		if (valInt < 0)
			valInt = 0;
		m_visionRange = INT_TO_REAL(valInt);
	}

	// adjust the shroud clearing distance of this object, overriding its default distance
	valInt = properties->getInt(TheKey_objectShroudClearingDistance, &exists);
	if (exists)
	{
		if (valInt < 0)
			valInt = 0.0f;
		m_shroudClearingRange = INT_TO_REAL(valInt);
	}


	Int upgradeNum = 0;
	do
	{
		AsciiString keyName;
		keyName.format("%s%d", TheNameKeyGenerator->keyToName(TheKey_objectGrantUpgrade).str(), upgradeNum);
		valStr = properties->getAsciiString(NAMEKEY(keyName), &exists);

		if (exists)
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
			{
				const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(valStr) : nullptr;
				if (ut)
					giveRA3Upgrade(ut);
			}
			else
			{
				const UpgradeTemplate *ut = TheUpgradeCenter->findUpgrade(valStr);
				if (ut)
					giveUpgrade(ut);
			}
		}
		else
		{
			valStr.clear();
		}

		++upgradeNum;
	} while (!valStr.isEmpty());

	// OpenCNC (Red Alert 3): space-separated objectUpgradesList from map dictionary
	valStr = properties->getAsciiString(NAMEKEY("objectUpgradesList"), &exists);
	if (exists && !valStr.isEmpty())
	{
		const char *p = valStr.str();
		while (*p)
		{
			while (*p == ' ' || *p == '\t' || *p == ',' || *p == ';')
				++p;
			const char *start = p;
			while (*p && *p != ' ' && *p != '\t' && *p != ',' && *p != ';')
				++p;
			if (p > start)
			{
				std::string tok(start, static_cast<size_t>(p - start));
				if (TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
				{
					const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(AsciiString(tok.c_str())) : nullptr;
					if (ut)
						giveRA3Upgrade(ut);
					if (m_ra3ExperienceTracker && m_ra3ExperienceTracker->isTrainable())
					{
						if (tok.find("HEROIC") != std::string::npos)
							m_ra3ExperienceTracker->setVeterancyLevel(LEVEL_HEROIC);
						else if (tok.find("ELITE") != std::string::npos && m_ra3ExperienceTracker->getVeterancyLevel() < LEVEL_ELITE)
							m_ra3ExperienceTracker->setVeterancyLevel(LEVEL_ELITE);
						else if (tok.find("VETERAN") != std::string::npos && m_ra3ExperienceTracker->getVeterancyLevel() < LEVEL_VETERAN)
							m_ra3ExperienceTracker->setVeterancyLevel(LEVEL_VETERAN);
					}
				}
				else
				{
					const UpgradeTemplate *ut = TheUpgradeCenter->findUpgrade(AsciiString(tok.c_str()));
					if (!ut && tok.rfind("RA3_", 0) != 0)
						ut = TheUpgradeCenter->findUpgrade(AsciiString(("RA3_" + tok).c_str()));
					if (ut)
						giveUpgrade(ut);
					if (m_experienceTracker && m_experienceTracker->isTrainable())
					{
						if (tok.find("HEROIC") != std::string::npos)
							m_experienceTracker->setVeterancyLevel(LEVEL_HEROIC);
						else if (tok.find("ELITE") != std::string::npos && m_experienceTracker->getVeterancyLevel() < LEVEL_ELITE)
							m_experienceTracker->setVeterancyLevel(LEVEL_ELITE);
						else if (tok.find("VETERAN") != std::string::npos && m_experienceTracker->getVeterancyLevel() < LEVEL_VETERAN)
							m_experienceTracker->setVeterancyLevel(LEVEL_VETERAN);
					}
				}
			}
		}
	}

	updateDrawableValuesFromMapProperties( getDrawable(), properties );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (2026-11-04): the drawable's part of updateObjValuesFromMapProperties, as it was there (moved out unchanged),
	* for a drawable without an object too (Red Alert 3's ambient sounds) */
//-------------------------------------------------------------------------------------------------
void Object::updateDrawableValuesFromMapProperties( Drawable *drawable, Dict *properties )
{
	Bool exists;

	AsciiString valStr;
	Bool valBool = false;
	Int valInt = 0;
	Real valReal = 0.0f;

  if ( drawable )
  {
    valInt = properties->getInt(TheKey_objectTime, &exists);
    if (exists)
    {
      switch (valInt)
      {
      case 1:
        drawable->clearModelConditionState(MODELCONDITION_NIGHT);
        break;
      case 2:
        drawable->setModelConditionState(MODELCONDITION_NIGHT);
        break;
      default:
        break;
      }
    }

    valInt = properties->getInt(TheKey_objectWeather, &exists);
    if (exists)
    {
      switch (valInt)
      {
      case 1:
        drawable->clearModelConditionState(MODELCONDITION_SNOW);
        break;
      case 2:
        drawable->setModelConditionState(MODELCONDITION_SNOW);
        break;
      default:
        break;
      }
    }

    // See if we are supposed to playing the ambient sound
    Bool soundEnabledExists;
    Bool soundEnabled = properties->getBool( TheKey_objectSoundAmbientEnabled, &soundEnabledExists );

    DynamicAudioEventInfo * audioToModify = nullptr;
    Bool infoModified = false;
    valStr = properties->getAsciiString( TheKey_objectSoundAmbient, &exists );
    if ( exists )
    {
      if ( valStr.isEmpty() )
      {
        drawable->setCustomSoundAmbientOff();
        soundEnabledExists = true;
        soundEnabled = false; // Don't bother trying to enable later
      }
      else
      {
        const AudioEventInfo * baseInfo = TheAudio->findAudioEventInfo( valStr );
        DEBUG_ASSERTCRASH( baseInfo != nullptr, ("Cannot find customized ambient sound '%s'", valStr.str() ) );
        if ( baseInfo != nullptr )
        {
          audioToModify = newInstance( DynamicAudioEventInfo )( *baseInfo );
          infoModified = true;
        }
      }
    }

    // Don't do anything more to audio if we forced the ambient sound off
    if ( !( exists && valStr.isEmpty() ) )
    {
      valBool = properties->getBool( TheKey_objectSoundAmbientCustomized, &exists );
      if ( exists && valBool )
      {
        if ( audioToModify == nullptr )
        {
          const AudioEventInfo * baseInfo = drawable->getBaseSoundAmbientInfo();
          DEBUG_ASSERTCRASH( baseInfo != nullptr, ("getBaseSoundAmbientInfo() return null" ) );
          if ( baseInfo != nullptr )
          {
            audioToModify = newInstance( DynamicAudioEventInfo )( *baseInfo );
          }
        }

        if ( audioToModify != nullptr )
        {
          valBool = properties->getBool( TheKey_objectSoundAmbientLooping, &exists );
          if ( exists )
          {
             audioToModify->overrideLoopFlag( valBool );
             infoModified = true;
          }

          valInt = properties->getInt( TheKey_objectSoundAmbientLoopCount, &exists );
          if ( exists && BitIsSet( audioToModify->m_control, AC_LOOP ) )
          {
            audioToModify->overrideLoopCount( valInt );
            infoModified = true;
          }

          valReal = properties->getReal( TheKey_objectSoundAmbientMinVolume, &exists );
          if ( exists )
          {
            audioToModify->overrideMinVolume( valReal );
            infoModified = true;
          }

          valReal = properties->getReal( TheKey_objectSoundAmbientVolume, &exists );
          if ( exists )
          {
            audioToModify->overrideVolume( valReal );
            infoModified = true;
          }

          valReal = properties->getReal( TheKey_objectSoundAmbientMinRange, &exists );
          if ( exists )
          {
            audioToModify->overrideMinRange( valReal );
            infoModified = true;
          }

          valReal = properties->getReal( TheKey_objectSoundAmbientMaxRange, &exists );
          if ( exists )
          {
            audioToModify->overrideMaxRange( valReal );
            infoModified = true;
          }

          valInt = properties->getInt( TheKey_objectSoundAmbientPriority, &exists );
          if ( exists )
          {
            audioToModify->overridePriority ( (AudioPriority)valInt );
            infoModified = true;
          }
        }
      }
    }

    if ( !soundEnabledExists )
    {
      // Decide if the sound should start enabled or not, since the map maker didn't record
      // a preference. Enable permanently looping sounds, disable one-shot sounds by default
      // NOTE: This test should match the tests done in MapObjectProps::mapObjectPageSound::dictToEnabled()
      // when it decided whether or not to show a customized sound as enabled
      if ( audioToModify != nullptr )
      {
        soundEnabled = audioToModify->isPermanentSound();
        soundEnabledExists = true; // To get into enableAmbientSoundFromScript() call.
      }
      else
      {
        // Use default audio
        const AudioEventInfo * baseInfo = drawable->getBaseSoundAmbientInfo();
        if ( baseInfo != nullptr )
        {
          soundEnabled = baseInfo->isPermanentSound();
          soundEnabledExists = true; // To get into enableAmbientSoundFromScript() call.
        }
      }
    }

    if ( soundEnabledExists && !soundEnabled )
    {
      // Make sure sound doesn't start playing when we set it
      // ...FromScript because this is also controlled by the map designer not the game logic
      drawable->enableAmbientSoundFromScript( false );
    }

    if ( infoModified && audioToModify != nullptr )
    {
      // Give a custom, level-specific name
      drawable->mangleCustomAudioName( audioToModify );

      // Pass to TheAudio
      TheAudio->addAudioEventInfo( audioToModify );

      drawable->setCustomSoundAmbientInfo( audioToModify );
      audioToModify = nullptr; // Belongs to TheAudio now
    }

    deleteInstance(audioToModify);
    audioToModify = nullptr;

    if ( soundEnabledExists && soundEnabled )
    {
      // Play sound now that it is set up, if needed. Don't call if already enabled because that
      // can cause sound to play twice
      // ...FromScript because this is also controlled by the map designer not the game logic
      if ( !drawable->getAmbientSoundEnabledFromScript() )
      {
        drawable->enableAmbientSoundFromScript( true );
      }
    }
  }
}

//-------------------------------------------------------------------------------------------------
void Object::friend_adjustPowerForPlayer( Bool incoming )
{
	if (isDisabled() && getTemplate()->getEnergyProduction() > 0)
	{
		// Disabledness only affects Producers, not Consumers.
		return;
	}

	if (incoming) {
		getControllingPlayer()->getEnergy()->objectEnteringInfluence(this);
	} else {
		getControllingPlayer()->getEnergy()->objectLeavingInfluence(this);
	}
}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
void Object::onDisabledEdge(Bool becomingDisabled)
{
#if !(RTS_GENERALS && RETAIL_COMPATIBLE_CRC)
	// rip through the behavior modules and call the onDisabledEdge for any modules that care
	for( BehaviorModule **module = m_behaviors; *module; ++module )
		(*module)->onDisabledEdge( becomingDisabled );
#endif

	Player* controller = getControllingPlayer();
	// can be called during game teardown, thus controller can be null
	if (controller)
	{
		//@todo jkmcd - Colin suggested we rewrite this to use the interface stuff. I agree, but need
		// to get some more bugs fixed today.
		static NameKeyType radar = NAMEKEY("RadarUpgrade");
		Module *mod = mod = findModule(radar);
		if (mod) {
			RadarUpgrade *radarMod = (RadarUpgrade*) mod;
			if (radarMod->isAlreadyUpgraded()) {
				// Need to decrement the count here, because we own a radar upgrade
				if (becomingDisabled) {
					controller->removeRadar(radarMod->getIsDisableProof());
				} else {
					controller->addRadar(radarMod->getIsDisableProof());
				}
			}
		}
	}

	// We will need to adjust power ... somehow ...
	Int powerToAdjust = getTemplate()->getEnergyProduction();

	// TheSuperHackers @bugfix Caball009 18/07/2025 Don't adjust the power for power plants that are still under construction.
#if !RETAIL_COMPATIBLE_CRC
	if ( powerToAdjust > 0 && !testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) )
#else
	if ( powerToAdjust > 0 )
#endif
	{
		// We can't affect something that consumes, or else we go low power which removes the consumption
		// which makes us not low power so we add the consumption so we go low power...
		// This check also guaards the IsDisabled in friend_adjustPower above
		static NameKeyType powerPlant = NAMEKEY("PowerPlantUpgrade");
		static NameKeyType ra3PowerPlant = NAMEKEY("RA3PowerUpgrade");
		static NameKeyType overCharge = NAMEKEY("OverchargeBehavior");

		Module* mod = findModule(powerPlant);
		if (mod) {
			PowerPlantUpgrade *powerPlantMod = (PowerPlantUpgrade*) mod;
			if (powerPlantMod->isAlreadyUpgraded()) {
				powerToAdjust += getTemplate()->getEnergyBonus();
			}
		} else if ((mod = findModule(ra3PowerPlant)) != nullptr) {
			RA3PowerUpgrade *ra3PowerMod = static_cast<RA3PowerUpgrade *>(mod);
			if (ra3PowerMod->isAlreadyUpgraded()) {
				powerToAdjust += getTemplate()->getEnergyBonus();
			}
		}

		mod = findModule(overCharge);
		if (mod) {
			OverchargeBehavior *overChargeMod = (OverchargeBehavior*) mod;
			if (overChargeMod->isOverchargeActive()) {
				powerToAdjust += getTemplate()->getEnergyBonus();
			}
		}

		// Now, adjust the power for the player.
		if (controller)
			controller->getEnergy()->adjustPower(powerToAdjust, !becomingDisabled);
	}
}

//-------------------------------------------------------------------------------------------------
/** Object CRC implementation */
//-------------------------------------------------------------------------------------------------
void Object::crc( Xfer *xfer )
{
#ifdef DEBUG_CRC
//	g_logObjectCRCs = TRUE;
//	Bool g_logAllObjects = TRUE;
	AsciiString logString;
	AsciiString tmp;
	Bool doLogging = g_logObjectCRCs /* && getControllingPlayer()->getPlayerType() == PLAYER_HUMAN */;
	if (doLogging)
	{
		tmp.format("CRC of Object %d (%s), owned by player %d, team: %d, ", m_id, getTemplate()->getName().str(), getControllingPlayer()->getPlayerIndex(), this->getTeam() ? this->getTeam()->getID() : TEAM_ID_INVALID);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	xfer->xferUnsignedByte(&m_privateStatus);
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_privateStatus: %X, ", (UnsignedInt)m_privateStatus);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// This is evil - we cast the const Matrix3D * to a Matrix3D * because the XferCRC class must use
	// the same interface as the XferLoad class for save game restore.  This only works because
	// XferCRC does not modify its data.
	xfer->xferUser((Matrix3D *)getTransformMatrix(),	sizeof(Matrix3D));
#ifdef DEBUG_CRC
	if (doLogging)
	{
		XferCRC tmpXfer;
		tmpXfer.open("tmp");
		tmpXfer.xferUser((Matrix3D *)getTransformMatrix(),	sizeof(Matrix3D));
		tmp.format("getTransformMatrix(): %8.8X, ", tmpXfer.getCRC());
		tmpXfer.close();
		logString.concat(tmp);
	}
#endif // DEBUG_CRC


	xfer->xferUser(&m_id,															sizeof(m_id));
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_id: %d, ", m_id);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC
#if RETAIL_COMPATIBLE_CRC
	xfer->xferUser(&m_objectUpgradesCompleted,				sizeof(Int64));
#else
	xfer->xferUser(&m_objectUpgradesCompleted, sizeof(m_objectUpgradesCompleted));
#endif
#ifdef DEBUG_CRC
	if (doLogging)
	{
#if RETAIL_COMPATIBLE_CRC
		tmp.format("m_objectUpgradesCompleted: %I64X, ", m_objectUpgradesCompleted);
#else
		tmp.format("m_objectUpgradesCompleted: %s, ", m_objectUpgradesCompleted.toHexString().str());
#endif
		logString.concat(tmp);
	}
#endif // DEBUG_CRC
	if (TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
		xfer->xferUser(&m_ra3ObjectUpgradesCompleted, sizeof(m_ra3ObjectUpgradesCompleted));
	if (m_ra3ExperienceTracker)
		xfer->xferSnapshot( m_ra3ExperienceTracker );
	else if (m_experienceTracker)
		xfer->xferSnapshot( m_experienceTracker );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		XferCRC tmpXfer;
		tmpXfer.open("tmp");
		if (m_ra3ExperienceTracker)
			tmpXfer.xferSnapshot(m_ra3ExperienceTracker);
		else if (m_experienceTracker)
			tmpXfer.xferSnapshot(m_experienceTracker);
		tmp.format("m_experienceTracker: %8.8X, ", tmpXfer.getCRC());
		tmpXfer.close();
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	Real health = getBodyModule()->getHealth();
	xfer->xferUser(&health,														sizeof(health));
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("health: %g/%8.8X, ", health, AS_INT(health));
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	xfer->xferUnsignedInt(&m_weaponBonusCondition);
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_weaponBonusCondition: %8.8X, ", m_weaponBonusCondition);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	Real scalar = getBodyModule()->getDamageScalar();
	xfer->xferUser(&scalar,														sizeof(scalar));
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("damage scalar: %g/%8.8X", scalar, AS_INT(scalar));
		logString.concat(tmp);

		CRCDEBUG_LOG(("%s", logString.str()));
	}
#endif // DEBUG_CRC

	for (Int i=0; i<WEAPONSLOT_COUNT; ++i)
	{
		Weapon *thisWeapon = getWeaponInWeaponSlot((WeaponSlotType)i);
		if (thisWeapon)
		{
			xfer->xferSnapshot( thisWeapon );
		}
	}

}

//-------------------------------------------------------------------------------------------------
/** Object xfer implementation
	* Version Info:
	* 1: Initial version
	* 2: Xfers m_singleUseCommandUsed... determines if the single use command button has been used or not.
	* 3: Xfers the solehealingbenefactor ID and expiration frame
	* 4: misc stuff that got missed somehow
	* 5: m_isReceivingDifficultyBonus
	* 6: We do indeed need to save m_containedBy.  The comment misrepresents what the contain module will do.
	* 7: save full mtx, not pos+orient.
	* 8: Kris: Conversion of object status bits from UnsignedInt to BitFlags<>
	* 9: Extra sighting for reveal to all with different range units
	*/
//-------------------------------------------------------------------------------------------------
void Object::xfer( Xfer *xfer )
{

	// version
#if RTS_GENERALS

#if RETAIL_COMPATIBLE_XFER_SAVE
	const XferVersion currentVersion = 7;
#else
	const XferVersion currentVersion = 8;
#endif

#else
	const XferVersion currentVersion = 12;	// OpenCNC: 12 adds non-module m_ra3WeaponStatuses snapshot
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// object ID
	ObjectID id = getID();
	xfer->xferObjectID( &id );
	setID( id );

	DEBUG_LOG(("Xfer Object %s id=%d",getTemplate()->getName().str(),id));

	if (version >= 7)
	{
		Matrix3D mtx = *getTransformMatrix();
		xfer->xferMatrix3D(&mtx);
		setTransformMatrix(&mtx);
	}
	else
	{
		// object position
		Coord3D pos = *getPosition();
		xfer->xferCoord3D( &pos );
		setPosition( &pos );

		// orientation
		Real orientation = getOrientation();
		xfer->xferReal( &orientation );
		setOrientation( orientation );
	}

	// team
	TeamID teamID = m_team ? m_team->getID() : TEAM_ID_INVALID;
	xfer->xferUser( &teamID, sizeof( TeamID ) );
	// DON'T set the team yet; must wait till we read our status bits,
	// since setTeam can affect the player's power usage, but that could
	// be done incorrectly if our status bits aren't accurate yet... (srj)

	// producer id
	xfer->xferObjectID( &m_producerID );

	// builder id
	xfer->xferObjectID( &m_builderID );

	// drawable id
	Drawable *draw = getDrawable();
	DrawableID drawableID = draw ? draw->getID() : INVALID_DRAWABLE_ID;
	xfer->xferDrawableID( &drawableID );
	if (draw && xfer->getXferMode() == XFER_LOAD)
	{
		// change the ID of the drawable attached to be the same ID as it was when it was saved
		draw->setID(drawableID);
	}

	// internal name
	xfer->xferAsciiString( &m_name );

	// status
	if( version >= 8 )
	{
		m_status.xfer( xfer );
	}
	else
	{
#if RTS_GENERALS
		// TheSuperHackers @info Originally OBJECT_STATUS_IS_CARBOMB (28) + 1 would equal OBJECT_STATUS_COUNT,
		// but the enum has been expanded with Zero Hour specific entries.
		constexpr const UnsignedInt count = OBJECT_STATUS_IS_CARBOMB + 1;
		constexpr const UnsignedInt mask = (1 << count) - 1;
		static_assert(count == 29, "This code needs to be updated when inserting new entries into ObjectStatusTypes");

		// shift by one bit: OBJECT_STATUS_NONE (0) has a dedicated bit in the bitset but not in the integer
		UnsignedInt status = (m_status.toUnsignedInt() & mask) >> 1;
#else
		// Zero Hour uses this branch only for XFER_LOAD
		UnsignedInt status;
#endif
		xfer->xferUnsignedInt(&status);

		m_status.clear();

		for( int i = 0; i < 32; i++ )
		{
			UnsignedInt bit = 1u<<i;
			if( status & bit )
			{
				ObjectStatusTypes type = (ObjectStatusTypes)(i + 1);
				m_status.set( MAKE_OBJECT_STATUS_MASK( type ) );
			}
		}
	}

	// script status
	xfer->xferUnsignedByte( &m_scriptStatus );

	// private status
	xfer->xferUnsignedByte( &m_privateStatus );

	// geometry info
	xfer->xferSnapshot( &m_geometryInfo );

	// sighting info, last look - must be saved cause we save PartitionCell::m_shroudLevel
	xfer->xferSnapshot( m_partitionLastLook );

	if( version >= 9 )
		xfer->xferSnapshot( m_partitionRevealAllLastLook );

	// sighting info, last shroud - must be saved cause we save PartitionCell::m_shroudLevel
	xfer->xferSnapshot( m_partitionLastShroud );

	// vision spied by
	xfer->xferPlayerArray( m_visionSpiedBy, sizeof( Int ) );

	// vision spied by mask
	xfer->xferPlayerMask( &m_visionSpiedMask );

	// sighting info, last threat
	// John M says we don't need to save this (CBD)
//	xfer->xferSnapshot( &m_partitionLastThreat );

	// sighting info, last value
	// John M says we don't need to save this (CBD)
//	xfer->xferSnapshot( &m_partitionLastValue );

	// vision range
	xfer->xferReal( &m_visionRange );

	// shroud clearing range
	xfer->xferReal( &m_shroudClearingRange );

	// shroud range
	xfer->xferReal( &m_shroudRange );

	// disabled mask
	m_disabledMask.xfer( xfer );

	//New var added for version 2. Determines if the single use command button has been used or not.
	if( xfer->getXferMode() == XFER_SAVE || version >= 2 )
	{
		xfer->xferBool( &m_singleUseCommandUsed );
	}
	else
	{
		m_singleUseCommandUsed = false;
	}

	// disabled till frame
	{
		static_assert(DISABLED_DEFAULT             == 0,  "Unexpected enum value");
		static_assert(DISABLED_HACKED              == 1,  "Unexpected enum value");
		static_assert(DISABLED_EMP                 == 2,  "Unexpected enum value");
		static_assert(DISABLED_HELD                == 3,  "Unexpected enum value");
		static_assert(DISABLED_PARALYZED           == 4,  "Unexpected enum value");
		static_assert(DISABLED_UNMANNED            == 5,  "Unexpected enum value");
		static_assert(DISABLED_UNDERPOWERED        == 6,  "Unexpected enum value");
		static_assert(DISABLED_FREEFALL            == 7,  "Unexpected enum value");
		static_assert(DISABLED_AWESTRUCK           == 8,  "Unexpected enum value");
		static_assert(DISABLED_BRAINWASHED         == 9,  "Unexpected enum value");
		static_assert(DISABLED_SUBDUED             == 10, "Unexpected enum value");
		static_assert(DISABLED_SCRIPT_DISABLED     == 11, "Unexpected enum value");
		static_assert(DISABLED_SCRIPT_UNDERPOWERED == 12, "Unexpected enum value");
		static_assert(DISABLED_COUNT               == 13, "Unexpected enum value");

		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_DEFAULT]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_HACKED]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_EMP]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_HELD]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_PARALYZED]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_UNMANNED]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_UNDERPOWERED]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_FREEFALL]);

#if RTS_GENERALS
		if (version >= 8)
#endif
		{
			// TheSuperHackers @info These 3 types are Zero Hour specific, but inserted in the middle of the enum.
			xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_AWESTRUCK]);
			xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_BRAINWASHED]);
			xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_SUBDUED]);
		}

		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_SCRIPT_DISABLED]);
		xfer->xferUnsignedInt(&m_disabledTillFrame[DISABLED_SCRIPT_UNDERPOWERED]);
	}

	// OK, now that we have xferred our status bits and disabled data, it's safe to set the team...
	// TheSuperHackers @todo Refactor so that this code can be moved to loadPostProcess.
	if( xfer->getXferMode() == XFER_LOAD )
	{
		Team *team = TheTeamFactory->findTeamByID( teamID );
		if( team == nullptr )
		{
			DEBUG_CRASH(( "Object::xfer - Unable to load team" ));
			throw SC_INVALID_DATA;
		}
		const Bool restoring = true;
		setOrRestoreTeam( team, restoring );
	}

	// special model condition until
	xfer->xferUnsignedInt( &m_smcUntil );

	//
	// radar data ... when loading, we will remove all objects from the radar and let
	// the radar system load itself as a separate chunk of data from the save file
	//
	if( xfer->getXferMode() == XFER_LOAD && m_radarData )
		TheRadar->removeObject( this );

	// experience tracker
	if (m_ra3ExperienceTracker)
		xfer->xferSnapshot( m_ra3ExperienceTracker );
	else
		xfer->xferSnapshot( m_experienceTracker );

	//
	// we do not need to do anything with our m_containedBy pointer, the post process
	// of that objects contain module will actually re-do the contain process again
	//
	// m_containedBy <-- do nothing with this right now
	if( version >= 6 )
	{
		// No, the contain module is just going to friend_ reach in and set this for us.
		// Containers more complicated than Open (like Tunnel) can't do that.  Our variable,
		// our responsibility.
		if( xfer->getXferMode() == XFER_SAVE )
		{
			if( m_containedBy != nullptr )
				m_xferContainedByID = m_containedBy->getID();
			else
				m_xferContainedByID = INVALID_ID;
		}


		xfer->xferObjectID( &m_xferContainedByID );
	}

	// contained by frame
	xfer->xferUnsignedInt( &m_containedByFrame );

	// construction percent
	xfer->xferReal( &m_constructionPercent );

	// upgrades completed
	xfer->xferUpgradeMask( &m_objectUpgradesCompleted );
	if (TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
		RA3UpgradeCenter::xferUpgradeMask( xfer, &m_ra3ObjectUpgradesCompleted );

	// original team name
	xfer->xferAsciiString( &m_originalTeamName );

	// indicator color
	xfer->xferColor( &m_indicatorColor );

	// health box offset
	xfer->xferCoord3D( &m_healthBoxOffset );

	// Entered & exited housekeeping.
	Int i;
	xfer->xferByte(&m_numTriggerAreasActive);
	xfer->xferUnsignedInt(&m_enteredOrExitedFrame);
	xfer->xferICoord3D(&m_iPos);
	if (m_numTriggerAreasActive<0 || m_numTriggerAreasActive>MAX_TRIGGER_AREA_INFOS) {
		DEBUG_CRASH(("Invalid m_numTriggerAreasActive = %d, max is %d", m_numTriggerAreasActive,
			MAX_TRIGGER_AREA_INFOS));
		throw SC_INVALID_DATA;
	}
	for (i=0; i<m_numTriggerAreasActive; i++) {
		AsciiString triggerName;
		if (m_triggerInfo[i].pTrigger) {
			triggerName = m_triggerInfo[i].pTrigger->getTriggerName();
		}
		xfer->xferAsciiString(&triggerName);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			//
			// CBD (11-13-2002) I'm disabling this because it appears there might be some areas with
			// empty names, see John A. for more info
			//
			//if (triggerName.isNotEmpty())
			  m_triggerInfo[i].pTrigger = TheTerrainLogic->getTriggerAreaByName(triggerName);
		}
		xfer->xferByte(&m_triggerInfo[i].entered);
		xfer->xferByte(&m_triggerInfo[i].exited);
		xfer->xferByte(&m_triggerInfo[i].isInside);
	}
	// Layer object is pathing on.
	xfer->xferUser(&m_layer, sizeof(m_layer));

	// Layer of current path goal.
	xfer->xferUser(&m_destinationLayer, sizeof(m_destinationLayer));

	// Object selectability.
	xfer->xferBool(&m_isSelectable);

	xfer->xferUnsignedInt(&m_safeOcclusionFrame);

	// User formations.
	xfer->xferUser(&m_formationID, sizeof(m_formationID));
	if (m_formationID!=NO_FORMATION_ID) {
		xfer->xferCoord2D(&m_formationOffset);
	}

	// module count
	UnsignedShort moduleCount = 0;
	for (BehaviorModule** b = m_behaviors; *b; ++b)
		++moduleCount;

	xfer->xferUnsignedShort( &moduleCount );
	AsciiString moduleIdentifier;
	BehaviorModule *module;
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// go through all modules
		for (BehaviorModule** b = m_behaviors; *b; ++b)
		{

			// get module
			module = *b;

			// write module identifier
			moduleIdentifier = TheNameKeyGenerator->keyToName( module->getModuleTagNameKey() );
			DEBUG_ASSERTCRASH( moduleIdentifier != AsciiString::TheEmptyString,
												 ("Object::xfer - Module tag key does not translate to a string!\n") );
			xfer->xferAsciiString( &moduleIdentifier );

			// begin a data block
			xfer->beginBlock();

			// xfer data
			xfer->xferSnapshot( module );

			// end data block
			xfer->endBlock();

		}

	}
	else
	{
		AsciiString otherModuleIdentifier;

		// read all module data
		for( UnsignedShort i = 0; i < moduleCount; ++i )
		{

			// read module name
			xfer->xferAsciiString( &moduleIdentifier );
			NameKeyType moduleIdentifierKey = TheNameKeyGenerator->nameToKey(moduleIdentifier);

			// find the module with this identifier in the module list
			module = nullptr;
			for (BehaviorModule** b = m_behaviors; b && *b; ++b)
			{

				if (moduleIdentifierKey == (*b)->getModuleTagNameKey())
				{
					module = *b;
					break;
				}

			}

			// start of a new block
			Int dataSize = xfer->beginBlock();

			//
			// if we didn't find the module, it's quite possible that we have removed
			// it from the object definition in a future patch, if that is so, we need to
			// skip the module data in the file
			//
			if( module == nullptr )
			{

				// for testing purposes, this module better be found
//				DEBUG_CRASH(( "Object::xfer - Module '%s' was indicated in file, but not found on object '%s'(%d)",
//											moduleIdentifier.str(), getTemplate()->getName().str(), getID() ));

				// skip this data in the file
				xfer->skip( dataSize );

			}
			else
			{

				// xfer the data into this module
				xfer->xferSnapshot( module );

			}

			// end block
			xfer->endBlock();

		}

	}


	if ( version >= 3 )
	{
		xfer->xferObjectID( &m_soleHealingBenefactorID );
		xfer->xferUnsignedInt( &m_soleHealingBenefactorExpirationFrame );
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_soleHealingBenefactorID = INVALID_ID;
		m_soleHealingBenefactorExpirationFrame = 0;
	}

	// Doesn't need to be saved.  These are created as needed.  jba.
	//m_group;

	// don't need to save m_partitionData.
	DEBUG_ASSERTCRASH(!(xfer->getXferMode() == XFER_LOAD && m_partitionData == nullptr), ("should not be in partitionmgr yet"));

	// don't need to be saved or loaded; are inited & cached for runtime only by our ctor (srj)
	//m_repulsorHelper;
	//m_smcHelper;
	//m_wsHelper;
	//m_defectionHelper;
	//m_firingTracker;
	//m_contain;
	//m_body;
	//m_ai;
	//m_physics;
#if defined(RTS_DEBUG)
	//m_hasDiedAlready;
#endif

	if (version >= 4)
	{
		// xfer the weaponSetFlags FIRST, since we need 'em to restore the weaponSet properly. (srj)
		m_curWeaponSetFlags.xfer( xfer );
		xfer->xferUnsignedInt(&m_weaponBonusCondition);
		xfer->xferUser(&m_lastWeaponCondition, sizeof(m_lastWeaponCondition));

		// do the weaponSet itself after all the weapon-related stuff, just in case
		xfer->xferSnapshot(&m_weaponSet);

		m_specialPowerBits.xfer( xfer );

		xfer->xferAsciiString(&m_commandSetStringOverride);

		xfer->xferBool(&m_modulesReady);
	}

	if (version >= 5)
	{
		xfer->xferBool(&m_isReceivingDifficultyBonus);
	}
	else
		m_isReceivingDifficultyBonus = FALSE;

	// OpenCNC (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE) the knock-down's frames (version 10): no disable holds them
	// now (checkDisabledStatus); 0 from an older save
	if (version >= 10)
	{
		xfer->xferUnsignedInt(&m_ra3StandUpFrame);
		xfer->xferUnsignedInt(&m_ra3KnockdownUntil);
	}

	if (version >= 11)
	{
		xfer->xferReal(&m_ra3PurchasePrice);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_ra3PurchasePrice = 0.0f;
	}

	if (version >= 12)
	{
		Bool hasRA3Statuses = (m_ra3WeaponStatuses != nullptr);
		xfer->xferBool(&hasRA3Statuses);
		if (hasRA3Statuses)
		{
			if (xfer->getXferMode() == XFER_LOAD && m_ra3WeaponStatuses == nullptr)
				m_ra3WeaponStatuses = new RA3WeaponStatuses(this);
			if (m_ra3WeaponStatuses != nullptr)
				m_ra3WeaponStatuses->xfer(xfer);
		}
	}

}

//-------------------------------------------------------------------------------------------------
/** Object load game post process phase */
//-------------------------------------------------------------------------------------------------
void Object::loadPostProcess()
{
	if( m_xferContainedByID != INVALID_ID )
		m_containedBy = TheGameLogic->findObjectByID(m_xferContainedByID);
	else
		m_containedBy = nullptr;

}

//-------------------------------------------------------------------------------------------------
/** Does this object have this upgrade */
//-------------------------------------------------------------------------------------------------
Bool Object::hasUpgrade( const UpgradeTemplate *upgradeT ) const
{
	if( m_objectUpgradesCompleted.testForAll( upgradeT->getUpgradeMask() ) )
	{
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Is this object capable of having this upgrade */
//-------------------------------------------------------------------------------------------------
Bool Object::affectedByUpgrade( const UpgradeTemplate *upgradeT ) const
{
	const UpgradeMaskType& objectMask = getObjectCompletedUpgradeMask();
	const UpgradeMaskType& playerMask = getControllingPlayer()->getCompletedUpgradeMask();
	UpgradeMaskType maskToCheck = playerMask;
	maskToCheck.set( objectMask );
	maskToCheck.set( upgradeT->getUpgradeMask() );

	// We need to add in all of the already owned upgrades to handle "AND" requiring upgrades.
	// We combine all the masks in case someone has a Object AND Player combination

	for (BehaviorModule** module = m_behaviors; *module; ++module)
	{
		UpgradeModuleInterface* upgrade = (*module)->getUpgrade();
		if (!upgrade)
			continue;

		if( upgrade->wouldUpgrade( maskToCheck ) )
		{
			// if any of my many upgrade modules would execute in response to this flag, say yes.
			return TRUE;
		}
	}
	if (upgradeT != nullptr && WeaponSet::ra3NativeWeaponSlotsOn())
	{
		const std::vector<ThingTemplate::RA3WeaponSlotSpec> &slots = getTemplate()->getRA3WeaponSlots();
		for (size_t s = 0; s < slots.size(); ++s)
		{
			for (size_t e = 0; e < slots[s].entries.size(); ++e)
			{
				if (slots[s].entries[e].upgradeName == upgradeT->getUpgradeName())
					return TRUE;
			}
		}
	}
	return FALSE;

}

//-------------------------------------------------------------------------------------------------
/** Give this upgrade to this object */
//-------------------------------------------------------------------------------------------------
void Object::giveUpgrade( const UpgradeTemplate *upgradeT )
{
	if (upgradeT)
	{
		m_objectUpgradesCompleted.set( upgradeT->getUpgradeMask() );

		//
		// iterate through all the upgrade modules of this object and call the method to
		// grant a new upgrade
		//
		updateUpgradeModules();
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E104 11-30, UG-4; R42C-14 / R42C-19: 75D4B0, E1; claude_docs/undoref_1130.md) the original's
	* removeUpgrade: the upgrade out of the object's set, then for each upgrade module: the interface's +0xC (reset: the upgrade
	* one of its triggers and the module run) true and +0x1C (Permanent) false -> +0x24 (its undo), +0x28(0) (not run). Ours:
	* resetUpgrade already clears "run" (the same order); the undo is UpgradeModuleInterface::ra3UndoUpgrade (StatusBits,
	* AttributeModifier, CommandSet, ModelCondition; the weapon set's and the sub-objects' were in resetUpgrade already).
	* GGC_RA3_UPGRADE_UNDO_OLD=1, or not rules 4: as before (only reset; the effects stay) */
//-------------------------------------------------------------------------------------------------
static Bool ra3UpgradeUndoOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_UNDO_OLD"); return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' ); }

//-------------------------------------------------------------------------------------------------
/** Remove this upgrade from this object */
//-------------------------------------------------------------------------------------------------
void Object::removeUpgrade( const UpgradeTemplate *upgradeT )
{
	m_objectUpgradesCompleted.clear( upgradeT->getUpgradeMask() );
	for (BehaviorModule** module = m_behaviors; *module; ++module)
	{
		UpgradeModuleInterface* upgrade = (*module)->getUpgrade();
		if (!upgrade)
			continue;

		// Whoa, please note that while the function is called Object::RemoveUpgrade, it is not removing anything
		// in the sense of undoing the effects.  It is just resetting the upgrade so it may be run again.
		upgrade->resetUpgrade( upgradeT->getUpgradeMask() );
	}
}

//-------------------------------------------------------------------------------------------------
Bool Object::hasRA3Upgrade( const RA3UpgradeTemplate *upgradeT ) const
{
	return upgradeT ? m_ra3ObjectUpgradesCompleted.testForAll( upgradeT->getUpgradeMask() ) : FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool Object::affectedByRA3Upgrade( const RA3UpgradeTemplate *upgradeT ) const
{
	if (!upgradeT)
		return FALSE;

	RA3UpgradeMaskType maskToCheck;
	maskToCheck.clear();
	if (getControllingPlayer() && getControllingPlayer()->getRA3PlayerTechManager())
		maskToCheck = getControllingPlayer()->getRA3PlayerTechManager()->getCompletedUpgradeMask();
	maskToCheck.set( m_ra3ObjectUpgradesCompleted );
	maskToCheck.set( upgradeT->getUpgradeMask() );

	for (BehaviorModule** module = m_behaviors; *module; ++module)
	{
		RA3UpgradeMuxInterface *upgrade = dynamic_cast<RA3UpgradeMuxInterface *>(*module);
		if (!upgrade)
			continue;
		if (upgrade->wouldUpgrade(maskToCheck))
			return TRUE;
	}
	if (WeaponSet::ra3NativeWeaponSlotsOn())
	{
		const std::vector<ThingTemplate::RA3WeaponSlotSpec> &slots = getTemplate()->getRA3WeaponSlots();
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
void Object::giveRA3Upgrade( const RA3UpgradeTemplate *upgradeT )
{
	if (upgradeT)
	{
		m_ra3ObjectUpgradesCompleted.set( upgradeT->getUpgradeMask() );
		updateUpgradeModules();
	}
}

//-------------------------------------------------------------------------------------------------
void Object::removeRA3Upgrade( const RA3UpgradeTemplate *upgradeT )
{
	if (!upgradeT)
		return;
	m_ra3ObjectUpgradesCompleted.clear( upgradeT->getUpgradeMask() );
	for (BehaviorModule** module = m_behaviors; *module; ++module)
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
	ra3RefreshNativeWeaponSet();
}

//-------------------------------------------------------------------------------------------------
/** Central point for onCapture logic */
//-------------------------------------------------------------------------------------------------
void Object::onCapture( Player *oldOwner, Player *newOwner )
{
	// Everybody chills when they captured so they don't keep doing something the new player might not want him to be doing
	// TheSuperHackers @tweak Stubbjax 19/11/2025 Except when the new owner is an ally, so that Hackers keep on hacking, etc.
	if( getAIUpdateInterface()  &&  (oldOwner != newOwner) )
	{
		// (rules 4, S-B3 B3-1; r35 R35-02 (6), E1: 7AEDB0 -> 54B0A0 cmd 5, 7AEF92: CaptureBehavior, Capture ability...) through
		// 787500 (ra3DupDrops: Red Alert 3's units under rules 4 only)
		RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_DEFECT_OLD" ) );
#if RETAIL_COMPATIBLE_CRC
		getAIUpdateInterface()->aiIdle(CMD_FROM_AI);
#else
		if (oldOwner->getRelationship(newOwner->getDefaultTeam()) != ALLIES)
		{
			getAIUpdateInterface()->aiIdle(CMD_FROM_AI);

			DozerAIInterface* dozerAI = getAIUpdateInterface()->getDozerAIInterface();
			if (dozerAI)
			{
				dozerAI->cancelAllTasks();
			}
		}
#endif
	}

	// this gets the new owner some points
	newOwner->getScoreKeeper()->addObjectCaptured(this);

	// rip through the behavior modules and call the onCapture for any modules that care
	for( BehaviorModule **module = m_behaviors; *module; ++module )
		(*module)->onCapture( oldOwner, newOwner );

	//
	// We have to undo our look for the old team and redo it for the new.
	// onCapture is used now, so it better be called after ownership changes and not before.
	//
	handlePartitionCellMaintenance();

	// Design needs the player to be able to sell buildings he steals from the AI's build list, and this is the
	// easiest fix.  The only snafu would be a key building build listed by the AI that the player can capture
	// and the AI tries to capture back but needs to not sell.  In that case, a Cinematic Unsellable version
	// of the building needs to be made.  This fix has been okayed as the most non-lethal in November.
	clearScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE);

	// mark the command bar to redraw
	TheControlBar->markUIDirty();

	if (oldOwner!=newOwner && newOwner->isSkirmishAIPlayer()) {
		// The skirmish ai doesn't know what to do with captured faction buildings except sell them.
		if (isFactionStructure()) {
			TheBuildAssistant->sellObject( this );
		}
	}

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, dev52 79ECB0 79F1CC-79F29C, E2) see onDie below
static Bool ra3DeathEvaOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEATH_EVA_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// Object level events that need to happen upon game death
void Object::onDie( DamageInfo *damageInfo )
{

	checkAndDetonateBoobyTrap(nullptr);// Already dying, so no need to handle death case of explosion

#if defined(RTS_DEBUG)
	DEBUG_ASSERTCRASH(m_hasDiedAlready == false, ("Object::onDie has been called multiple times. This is invalid. jkmcd"));
	m_hasDiedAlready = true;
#endif

	Bool selfInflicted = (damageInfo->in.m_sourceID == getID());

	// OpenCNC (Red Alert 3, R6.9 (3)): what the announcer says about it (its EvaEventArray): lost
	// (E272 12-18, DEATH_EVA: under rules 4 with GGC_RA3_DEATH_EVA_OLD unset, announced after the die modules by 79ECB0's five gates below)
	if (!ra3DeathEvaOn() && TheGlobalData->m_ra3Only && TheEva && damageInfo->in.m_deathType != DEATH_SUICIDED)
		TheEva->playRA3About(this, "dieOwner", "dieAlly", "dieEnemy");
	if (TheGlobalData->m_ra3Only && RA3Scripts::hasRA3Scripts())
	{
		Object *killer = damageInfo ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
		RA3Scripts::notifyObjectKilled(this, killer);
	}
	if (RA3AudioSettings4::pathMusicDynamicOn() && damageInfo &&
	    damageInfo->in.m_deathType != DEATH_SUICIDED && damageInfo->in.m_deathType != DEATH_FADED)
	{
		const Object *killer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		RA3AudioSettings4::notifyObjectKilled(this, killer);
	}

	// FIRST, call our die modules.
	if (damageInfo && damageInfo->in.m_deathType == DEATH_CRUSHED)
		RA3FireWeaponCollide::onCrushed(this, TheGameLogic->findObjectByID(damageInfo->in.m_sourceID));
	for (BehaviorModule** d = m_behaviors; *d; ++d)
	{
		DieModuleInterface* die = (*d)->getDie();
		if (die)
			die->onDie(damageInfo);
	}

	// OpenCNC (Route 1 Batch R1-3, GGC_RA3_ATTACH_DIE_SYNC_OLD: 0x79ECB0 lines 2053-2118 -> 0x73BBC0 -> 0x7A9BE0(0), E1 + E2)
	// retail Object::onDie synchronously detaches/kills children in parent+0x4B8 right after DieModule::onDie
	RA3AttachUpdate::ra3OnParentDied(this, damageInfo);

	// OpenCNC (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's centre piece: the bridge breaks there, after the
	// piece's own die modules (its *_Dying, its DestroyDie): RA3BridgeBuilderBehavior::onPieceDied (7D1030)
	if (isKindOf(KINDOF_BRIDGE_SEGMENT))
		RA3BridgeBuilderBehavior::onPieceDied(this, damageInfo);

	// When objects die we remove from the radar as they're really not interesting anymore
	if( m_radarData )
		TheRadar->removeObject( this );

	// Just in case I have been sporting one of those fancy Terrain Decals,
	//I naturally lose it now, because I'm dead.
	Drawable *draw = getDrawable();
	if (draw) draw->setTerrainDecalFadeTarget(0.0f, -0.03f);//fade...
	//if (draw) draw->setTerrainDecal(TERRAIN_DECAL_NONE);//pop!


	// objects that were spawned from something, need to tell their spawner that they have died
	Object* spawner = TheGameLogic->findObjectByID( getProducerID() );
	if( spawner )
	{

		// get the spawn behavior interface of the spawner
		SpawnBehaviorInterface *spawnerBehavior = spawner->getSpawnBehaviorInterface();
		if( spawnerBehavior )
			spawnerBehavior->onSpawnDeath( getID(), damageInfo );

	}

	handlePartitionCellMaintenance();
	if(m_team)
		m_team->notifyTeamOfObjectDeath();
	// OpenCNC (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, dev52 79ECB0 79ED48 / 79F1CC-79F29C, E2 + E1) announced iff all five hold:
	// (1) killer != self (STAND-IN: keep != DEATH_SUICIDED too because sold/cancelled structures call kill(UNRESISTABLE, SUICIDED) with
	//     sourceID == INVALID_ID), (2) deathType != DEATH_FADED (Precision Strike bomber fly-out), (3) not status 76 CLONED, (4) has a
	//     drawable, (5) no killing weapon template or its ShouldPlayTargetDeadEvaEvent is true (false on Shinobi shuriken / sword)
	if (ra3DeathEvaOn() && TheEva)
	{
		const WeaponTemplate *killWpn = RA3DamageWeaponScope::current();
		if (!selfInflicted && damageInfo->in.m_deathType != DEATH_SUICIDED && damageInfo->in.m_deathType != DEATH_FADED &&
		    !RA3WeaponStatuses::isOn(this, "CLONED") && getDrawable() != nullptr &&
		    (killWpn == nullptr || killWpn->isRA3PlayTargetDeadEva()))
		{
			TheEva->playRA3About(this, "dieOwner", "dieAlly", "dieEnemy");
		}
	}
#if RTS_GENERALS && RETAIL_COMPATIBLE_DATA
	// Play death sound here.

	AudioEventRTS deathSound = *getTemplate()->getSoundDie();
	// If we were killed by fire, or by poison, we should play those die sounds instead of the usual
	// sound
	if (damageInfo->in.m_deathType == DEATH_BURNED)
		deathSound = *getTemplate()->getSoundDieFire();
	else if (damageInfo->in.m_deathType == DEATH_POISONED || damageInfo->in.m_deathType == DEATH_POISONED_BETA)
		deathSound = *getTemplate()->getSoundDieToxin();

	// If we didn't actually have a specialized die sound (for the case of fire or poison, we
	// should use the generic death sound)
	if (!TheAudio->isValidAudioEvent(&deathSound))
		deathSound = *getTemplate()->getSoundDie();

	// Use the position. Next frame, when this unit is gone, this sound will be clipped because we
	// can no longer automatically find its position. - jkmcd
	deathSound.setPosition(getPosition());
	PlayerIndex index = getControllingPlayer() ? getControllingPlayer()->getPlayerIndex() : 0;
	deathSound.setPlayerIndex( index );
	TheAudio->addAudioEvent(&deathSound);
#endif

	if (isLocallyViewed() && !selfInflicted) // wasLocallyViewed? :-)
	{
		if (isKindOf(KINDOF_STRUCTURE) && isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
		{
			TheEva->setShouldPlay(EVA_BuldingLost);
		}
		else if (isKindOf(KINDOF_INFANTRY) || isKindOf(KINDOF_VEHICLE))
		{
			TheEva->setShouldPlay(EVA_UnitLost);
			//Create a fake radar event so the user can use the spacebar to quickly jump to this!
			TheRadar->tryEvent( RADAR_EVENT_FAKE, getPosition() );
		}
	}

	// This call won't do anything if we aren't actually in the list.
	//Kris: Added nullptr check to prevent crash with combat bikes & their riders getting deleted on exit.
	if( getControllingPlayer() )
	{
		TheInGameUI->removeIdleWorker( this, getControllingPlayer()->getPlayerIndex() );
	}

	//When a GLA hole is in the process of rebuilding, and that rebuild is lost, we need to
	//tell anyone attacking it to transfer the attack to the hole that still exists.
	if( testStatus( OBJECT_STATUS_RECONSTRUCTING ) )
	{
		Object *hole = TheGameLogic->findObjectByID( getProducerID() );
		if( hole )
		{
			// set the information in the hole about what to build
			RebuildHoleBehaviorInterface *rhbi = RebuildHoleBehavior::getRebuildHoleBehaviorInterfaceFromObject( hole );

			// sanity
			DEBUG_ASSERTCRASH( rhbi, ("Object::onDie() -  No Rebuild Hole Behavior interface on hole") );

			// start the rebuild process
			if( rhbi )
			{
				rhbi->startRebuildProcess( getTemplate(), getID() );
			}

			//Transfer any attackers from the destroyed building to the hole.
			for ( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
			{
				AIUpdateInterface* ai = obj->getAI();
				if (!ai)
					continue;

				ai->transferAttack( getID(), hole->getID() );
			}
		}
	}

}

//-------------------------------------------------------------------------------------------------
void Object::setWeaponBonusCondition(WeaponBonusConditionType wst)
{
	WeaponBonusConditionFlags oldCondition = m_weaponBonusCondition;
	m_weaponBonusCondition |= (1 << wst);

	if( oldCondition != m_weaponBonusCondition )
	{
		// Our weapon bonus just changed, so we need to immediately update our weapons
		m_weaponSet.weaponSetOnWeaponBonusChange(this);
	}
}

//-------------------------------------------------------------------------------------------------
void Object::clearWeaponBonusCondition(WeaponBonusConditionType wst)
{
	WeaponBonusConditionFlags oldCondition = m_weaponBonusCondition;
	m_weaponBonusCondition &= ~(1 << wst);

	if( oldCondition != m_weaponBonusCondition )
	{
		// Our weapon bonus just changed, so we need to immediately update our weapons
		m_weaponSet.weaponSetOnWeaponBonusChange(this);
	}
}

//-------------------------------------------------------------------------------------------------
/**
	A weapon cannot be in charge of maintaining condition flags as it is all event driven.
	I will maintain my ModelCondition myself if it should change.  Firing is set by firing logic,
	so I don't include it here.  It is only the states that expire on timers that noone watches
	that I am concerned with.
*/
//-------------------------------------------------------------------------------------------------
void Object::adjustModelConditionForWeaponStatus()
{
	// OpenCNC (rules 4, E201 12-07, 8b-2 WEAPON_STATE_MC: R47A-20 713310, E1 + E2) each slot's weapon (attacking or not, current or
	// not: every weapon's machine runs, 7AD200 step 4) gets its letter's model conditions when it enters a state (ra3ApplyWeaponState),
	// here at the frame's end (PHASE_FINAL) for those its machine entered this frame: Ready 0, PreFire 1, Fire 2, CoolDown / the Fire's
	// end 3, Reload 5. GGC_RA3_WEAPON_STATE_MC_OLD=1: as before (Generals': the current weapon's, none when not attacking)
	if (m_drawable && ra3WeaponStateMcOn())
	{
		const UnsignedInt nowMc = TheGameLogic->getFrame();
		const Bool orderingOn = ra3LaserTargetBoneOrderingOn();
		Int letterActiveState[3] = {0, 0, 0};
		Bool letterPresent[3] = {FALSE, FALSE, FALSE};
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *w = m_weaponSet.getWeaponInWeaponSlot((WeaponSlotType)i);
			if (!w)
			{
				m_lastWeaponCondition[i] = WSF_NONE;
				continue;
			}
			m_drawable->updateDrawableClipStatus(w->getRemainingAmmo(), w->getClipSize(), w->getWeaponSlot());
			Int n = ra3WeaponStateOf(w, nowMc);
			// (E201 e201ca2) a PreFire over with its shot not fired yet stays in PreFire (the original goes PreFire -> Fire, no Ready
			// between: our status says ready once the aiming time is over)
			if (n == 0 && w->isRA3PreFired() && m_lastWeaponCondition[i] == (Byte)(RA3_WSTATE_BASE + 1))
				n = 1;
			const Int letter = orderingOn ? ra3WeaponOrderingLetter(this, i) : i;
			if (letter >= 0 && letter < 3)
			{
				letterPresent[letter] = TRUE;
				if (n != 0)
					letterActiveState[letter] = n;
			}
			if (m_lastWeaponCondition[i] == (Byte)(RA3_WSTATE_BASE + n))
				continue;
			ra3KeepWeaponStateBefore();	// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: the states as at the frame's start)
			// When two engine slots share the same retail Ordering letter (e.g. ground PRIMARY + AA PRIMARY),
			// do not let a Ready slot overwrite an active non-Ready sibling slot's model condition on that letter.
			if (orderingOn && n == 0 && letter >= 0 && letter < 3)
			{
				Bool siblingBusy = FALSE;
				for (Int j = 0; j < WEAPONSLOT_COUNT; ++j)
				{
					if (j == i)
						continue;
					const Weapon *wj = m_weaponSet.getWeaponInWeaponSlot((WeaponSlotType)j);
					if (wj && ra3WeaponOrderingLetter(this, j) == letter && ra3WeaponStateOf(wj, nowMc) != 0)
					{
						siblingBusy = TRUE;
						break;
					}
				}
				if (siblingBusy)
				{
					m_lastWeaponCondition[i] = (Byte)(RA3_WSTATE_BASE + n);
					ra3NoteWeaponState(i);
					continue;
				}
			}
			ra3ApplyWeaponState(this, m_drawable, m_lastWeaponCondition, i, n, letter);
			ra3NoteWeaponState( i );	// (E233)
			// (the drawing, as before) the PreFire's animation over the time it takes
			if (n == 1 && w->getPreAttackFinishedFrame() > nowMc)
				m_drawable->setAnimationLoopDuration(w->getPreAttackFinishedFrame() - nowMc);
		}
		if (orderingOn)
		{
			// Clear any _A/_B/_C weapon flags left behind by a weapon set toggle (e.g. Javelin switching RadarLock _B <-> normal _A).
			static const ModelConditionFlagType ALL_WMC[3][7] = {
				{MODELCONDITION_PREATTACK_A, MODELCONDITION_FIRING_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_RELOADING_A, MODELCONDITION_USING_WEAPON_A, MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_RELOADING_A},
				{MODELCONDITION_PREATTACK_B, MODELCONDITION_FIRING_B, MODELCONDITION_BETWEEN_FIRING_SHOTS_B, MODELCONDITION_RELOADING_B, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_FIRING_OR_PREATTACK_B, MODELCONDITION_FIRING_OR_RELOADING_B},
				{MODELCONDITION_PREATTACK_C, MODELCONDITION_FIRING_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_C, MODELCONDITION_RELOADING_C, MODELCONDITION_USING_WEAPON_C, MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_RELOADING_C}
			};
			ModelConditionFlags orphanClr;
			Bool anyOrphan = FALSE;
			for (Int L = 0; L < 3; ++L)
			{
				if (!letterPresent[L] || letterActiveState[L] == 0)
				{
					for (Int f = 0; f < 7; ++f)
					{
						if (m_drawable->getModelConditionFlags().test(ALL_WMC[L][f]))
						{
							orphanClr.set(ALL_WMC[L][f]);
							anyOrphan = TRUE;
						}
					}
				}
			}
			if (anyOrphan)
				m_drawable->clearModelConditionFlags(orphanClr);
		}
		return;
	}
	UnsignedInt now = TheGameLogic->getFrame();

	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon* w = m_weaponSet.getWeaponInWeaponSlot((WeaponSlotType)i);
		if (!w)
		{
			m_lastWeaponCondition[i] = WSF_NONE;
			continue;
		}

		WeaponSetConditionType conditionToSet = WSF_INVALID;
		if (i != m_weaponSet.getCurWeaponSlot())
		{
			// if this isn't the current weapon, then we never set ANYTHING for it.
			conditionToSet = WSF_NONE;
		}
		else if (w->getLastShotFrame() == now)
		{
			// yep, this overrides any weapon-status condition!
			conditionToSet = WSF_FIRING;
		}
		else if (!testStatus( OBJECT_STATUS_IS_ATTACKING ))
		{
			// srj sez: not 100% sure about this one, but the problem is: say we were attacking,
			// then issue a move command. if we didn't do this here, we might still have a 'firing'
			// pose, because his weapon might be in 'reloading' mode. since we're not attacking, however,
			// we really don't care, so we just force the issue here. (This might still need tweaking for the pursue state.)
			conditionToSet = WSF_NONE;
		}
		else
		{
			WeaponStatus newStatus = w->getStatus();

			const static WeaponSetConditionType s_wsfLookup[WEAPON_STATUS_COUNT] =
			{
				WSF_NONE,				// READY_TO_FIRE,
				WSF_NONE,				// OUT_OF_AMMO,
				WSF_BETWEEN,		// BETWEEN_FIRING_SHOTS,
				WSF_RELOADING,	// RELOADING_CLIP,
				WSF_PREATTACK		// PRE_ATTACK,
			};
			conditionToSet = s_wsfLookup[newStatus];

			// special case this: say we are firing in bursts: pow-pow-pow-pause, etc.
			// then we might have a frame where we have reloaded and are ready-to-fire,
			// but haven't fired yet this frame. in that case, use 'between' so we still have
			// a firing pose, 'cuz if we use 'none' we will 'pop' back to idle for a frame. (srj)
			// additional note: only do if aiming or firing, since we could also be in this state if
			// we are approaching or pursuing a target! (srj)
			if (newStatus == READY_TO_FIRE && conditionToSet == WSF_NONE && testStatus( OBJECT_STATUS_IS_ATTACKING ) &&
					(testStatus( OBJECT_STATUS_IS_AIMING_WEAPON ) || testStatus( OBJECT_STATUS_IS_FIRING_WEAPON )))
			{
				conditionToSet = WSF_BETWEEN;
			}

		}

		if (m_drawable)
		{
			m_drawable->updateDrawableClipStatus( w->getRemainingAmmo(), w->getClipSize(), w->getWeaponSlot() );
			if (conditionToSet != WSF_INVALID && conditionToSet != m_lastWeaponCondition[i])
			{
				m_lastWeaponCondition[i] = conditionToSet;
				ModelConditionFlags c = m_weaponSet.getModelConditionForWeaponSlot((WeaponSlotType)i, conditionToSet);
				m_drawable->clearAndSetModelConditionFlags(s_allWeaponFireFlags[i], c);
				if (conditionToSet == WSF_PREATTACK)
				{
					// in the preattack state, adjust the speed of the preattack anim to match the actual time it will take
					UnsignedInt preAttackDone = w->getPreAttackFinishedFrame();
					if (preAttackDone > now)
						m_drawable->setAnimationLoopDuration(preAttackDone - now);
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool Object::hasGhostObject() const
{
	if (m_partitionData == nullptr)
		return false;

	return m_partitionData->getGhostObject() != nullptr;
}

//-------------------------------------------------------------------------------------------------
/// We have moved a 'significant' amount, so do maintenance that can be considered 'cell-based'
void Object::onPartitionCellChange()
{
	handlePartitionCellMaintenance();
}

//-------------------------------------------------------------------------------------------------
void Object::handlePartitionCellMaintenance()
{
	handleShroud();
	handleValueMap();
	handleThreatMap();
}

//-------------------------------------------------------------------------------------------------
void Object::handleShroud()
{
	// Undo last looking
	unlook();
	// and shrouding
	unshroud();

	// redo shrouding
	shroud();
	// Redo looking
	look();
}

//-------------------------------------------------------------------------------------------------
void Object::handleValueMap()
{
	removeValue();
	addValue();
}

//-------------------------------------------------------------------------------------------------
void Object::handleThreatMap()
{
	removeThreat();
	addThreat();
}

//-------------------------------------------------------------------------------------------------
void Object::addValue()
{
	if( !m_partitionLastValue->isInvalid() )
	{
		DEBUG_CRASH( ("An Object is adding value, but hasn't removed his previous value.") );
		return;
	}

	if (!getControllingPlayer())
		return;

	if( getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) || isEffectivelyDead() || getShroudClearingRange() <= 0.0f )
		return;


	m_partitionLastValue->m_where = *getPosition();
	m_partitionLastValue->m_data = getTemplate()->friend_getBuildCost();

	m_partitionLastValue->m_forWhom = getControllingPlayer()->getPlayerMask();
	m_partitionLastValue->m_howFar = getVisionRange();	// we are valuable all the way to where we can target.

	ThePartitionManager->doValueAffect(m_partitionLastValue->m_where.x,
																		 m_partitionLastValue->m_where.y,
																		 m_partitionLastValue->m_howFar,
																		 m_partitionLastValue->m_data,
																		 m_partitionLastValue->m_forWhom
																		 );
}

//-------------------------------------------------------------------------------------------------
void Object::removeValue()
{
	if( m_partitionLastValue->isInvalid() )
	{
		// removing before adding is valid, cause we always remove before adding. (So the first remove
		// will occur before the first add)
		return;
	}

	ThePartitionManager->undoValueAffect(m_partitionLastValue->m_where.x,
																			 m_partitionLastValue->m_where.y,
																			 m_partitionLastValue->m_howFar,
																			 m_partitionLastValue->m_data,
																			 m_partitionLastValue->m_forWhom
																			);

	m_partitionLastValue->reset();
}

//-------------------------------------------------------------------------------------------------
void Object::addThreat()
{
	if( !m_partitionLastThreat->isInvalid() )
	{
		DEBUG_CRASH( ("An Object is adding threat, but hasn't removed his previous threat. (He hasn't finished the threat?)") );
		return;
	}

	if (!getControllingPlayer())
		return;

	if( getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) || isEffectivelyDead() || getShroudClearingRange() <= 0.0f )
		return;


	m_partitionLastThreat->m_where = *getPosition();
	m_partitionLastThreat->m_data = getTemplate()->getThreatValue();

	m_partitionLastThreat->m_forWhom = getControllingPlayer()->getPlayerMask();
	m_partitionLastThreat->m_howFar = getVisionRange();	// we are threatening all the way to where we can target.

	ThePartitionManager->doThreatAffect(m_partitionLastThreat->m_where.x,
																			m_partitionLastThreat->m_where.y,
																			m_partitionLastThreat->m_howFar,
																			m_partitionLastThreat->m_data,
																			m_partitionLastThreat->m_forWhom
																		 );
}

//-------------------------------------------------------------------------------------------------
void Object::removeThreat()
{
	if( m_partitionLastThreat->isInvalid() )
	{
		// removing before adding is valid, cause we always remove before adding. (So the first remove
		// will occur before the first add)
		return;
	}

	ThePartitionManager->undoThreatAffect(m_partitionLastThreat->m_where.x,
																			  m_partitionLastThreat->m_where.y,
																			  m_partitionLastThreat->m_howFar,
																				m_partitionLastThreat->m_data,
																			  m_partitionLastThreat->m_forWhom
																			 );

	m_partitionLastThreat->reset();
}



//-------------------------------------------------------------------------------------------------
void Object::look()
{
	if( ! m_partitionLastLook->isInvalid() )
	{
		DEBUG_CRASH( ("An Object is looking, but hasn't unlooked the last one.") );
		return;
	}

	Player* controller = getControllingPlayer();
	if ( controller )
	{
		// I removed the check for objects under construction by request of designers since
		// they want constructing objects to have a reduced sight range now. -MW
		// dead or blind things don't reveal shroud



		// Some things get Destroyed directly without hitting Death.
		if( !isDestroyed() && !isEffectivelyDead() )
		{

      ContainModuleInterface * contain = (getContainedBy() ? getContainedBy()->findContainingModule(this) : nullptr);
      if ( contain && !contain->isGarrisonable() )
          return;// dont look, 'cause you are in a tunnel, now
			// GS 10-20 Need to expand that exception to all transports or else you get a perma reveal where
			// you entered the transport.  Remember, this hackiness is caused by the fact that we never realized that
			// garrisoned buildings weren't looking, we were just seeing the leftover last look of the guy inside.
			// Otherwise we'd just have enclosingContainer control looking which is the 'correct' answer.

			Real shroudClearingRange = getShroudClearingRange();
			if( shroudClearingRange > 0.0f )
			{
				PlayerMaskType lookingMask = 0;

				if ( isKindOf(KINDOF_REVEAL_TO_ALL) )
				{
					lookingMask = PLAYERMASK_ALL;
				}
				else
				{
					for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
					{
						const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );

						// Build mask of of allies who can see me.
						// This is the Object-centric game level that cares
						if( getControllingPlayer()->getRelationship( currentPlayer->getDefaultTeam() ) == ALLIES )
						{
							lookingMask |= currentPlayer->getPlayerMask();
						}
					}

					// Other players can also be looking through our eyes.
					lookingMask |= m_visionSpiedMask;
				}

				Coord3D pos = *getPosition();
				ThePartitionManager->doShroudReveal( pos.x, pos.y, shroudClearingRange, lookingMask );

				m_partitionLastLook->m_where = pos;
				m_partitionLastLook->m_forWhom = lookingMask;
				m_partitionLastLook->m_howFar = getShroudClearingRange();

	//			DEBUG_LOG(( "A %s looks at %f, %f for %x at range %f",
	//									getTemplate()->getName().str(),
	//									pos.x,
	//									pos.y,
	//									lookingMask,
	//									getShroudClearingRange()
	//									));
			}

			//Now reveal to everyone if we're special. Note this works differently than KINDOF_REVEAL_TO_ALL because
			//the kindof uses the same range as allies, spies, and owners would see. This template based shroud
			//reveal to all range can specify a different value so we can get a much smaller reveal distance.
			// And don't reveal while under construction.  When finished, a refresh occurs, so don't worry.
			Real shroudRevealToAllRange = getTemplate()->getShroudRevealToAllRange();
			// OpenCNC (Red Alert 3, R6.9 (4)): in his red alert everything of a player is seen by all (just itself)
			if( TheGlobalData->m_ra3Only && controller->getRA3RedAlertManager() &&
			    controller->getRA3RedAlertManager()->isShowAllActive() )
			{
				const Real itself = getGeometryInfo().getBoundingCircleRadius() + 10.0f;
				if( itself > shroudRevealToAllRange )
					shroudRevealToAllRange = itself;
			}
			if( shroudRevealToAllRange > 0.0f && !testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
			{
				//Kris: August 20, 2003
				//Seeing I added this concept, I'm changing it now to only reveal to all when the unit is visible. If it's stealthed,
				//we won't reveal it anymore (stealth general scudstorm).
				Bool stealthedAndNotDetected = testStatus( OBJECT_STATUS_STEALTHED ) && !testStatus( OBJECT_STATUS_DETECTED ) && !testStatus( OBJECT_STATUS_DISGUISED );
				if( !stealthedAndNotDetected )
				{
					Coord3D pos = *getPosition();
					PlayerMaskType thePlayersMask = ThePlayerList->getPlayersWithRelationship( getControllingPlayer()->getPlayerIndex(), ALLOW_ENEMIES | ALLOW_NEUTRAL );
					ThePartitionManager->doShroudReveal( pos.x, pos.y, shroudRevealToAllRange, thePlayersMask );
					m_partitionRevealAllLastLook->m_where = pos;
					m_partitionRevealAllLastLook->m_forWhom = thePlayersMask;
					m_partitionRevealAllLastLook->m_howFar = shroudRevealToAllRange;
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Object::unlook()
{
	if( m_partitionLastLook->isInvalid() )
	{
		// Your very first action will be an unlook, so of course you haven't looked yet.  This is not an error
		// This early return prevents an extra unlook if you never looked.  Like you have 0 vision.
		return;
	}

	ThePartitionManager->queueUndoShroudReveal(m_partitionLastLook->m_where.x,
																				m_partitionLastLook->m_where.y,
																				m_partitionLastLook->m_howFar,
																				m_partitionLastLook->m_forWhom
																				);

//			DEBUG_LOG(( "A %s queues an unlook at %f, %f for %x at range %f",
//									getTemplate()->getName().str(),
//									m_partitionLastLook.m_where.x,
//									m_partitionLastLook.m_where.y,
//									m_partitionLastLook.m_forWhom,
//									m_partitionLastLook.m_howFar
//									));

	m_partitionLastLook->reset();

	if( !m_partitionRevealAllLastLook->isInvalid() )
	{
		ThePartitionManager->queueUndoShroudReveal(m_partitionRevealAllLastLook->m_where.x,
																				m_partitionRevealAllLastLook->m_where.y,
																				m_partitionRevealAllLastLook->m_howFar,
																				m_partitionRevealAllLastLook->m_forWhom
																				);

		m_partitionRevealAllLastLook->reset();
	}
}

//-------------------------------------------------------------------------------------------------
void Object::shroud()
{
	if( ! m_partitionLastShroud->isInvalid() )
	{
		DEBUG_CRASH( ("An Object is shrouding, but hasn't unshrouded the last one.") );
		return;
	}

	Player* controller = getControllingPlayer();
	if ( controller )
	{
		// things under construction don't  shroud. (srj), nor do dead or blind things
		if( !getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !isEffectivelyDead()	&& getShroudRange() > 0.0f )
		{
			PlayerMaskType shroudingMask = 0;
			for( Int currentIndex = ThePlayerList->getPlayerCount() - 1; currentIndex >=0; currentIndex-- )
			{
				const Player *currentPlayer = ThePlayerList->getNthPlayer( currentIndex );
				//Build mask of NON-allies.  This is the Object-centric game level that cares
				if( getControllingPlayer()->getRelationship( currentPlayer->getDefaultTeam() ) != ALLIES )
				{
					shroudingMask |= currentPlayer->getPlayerMask();
				}
			}

			Coord3D pos = *getPosition();
			ThePartitionManager->doShroudCover(pos.x, pos.y,
				getShroudRange(),
				shroudingMask);

			m_partitionLastShroud->m_where = pos;
			m_partitionLastShroud->m_forWhom = shroudingMask;
			m_partitionLastShroud->m_howFar = getShroudRange();
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Object::unshroud()
{
	if( m_partitionLastShroud->isInvalid() )
	{
		// Your very first action will be an unlook, so of course you haven't looked yet.  This is not an error
		// This early return prevents an extra unlook if you never looked.  Like you have 0 shroud generation.
		return;
	}

	ThePartitionManager->undoShroudCover(m_partitionLastShroud->m_where.x,
		m_partitionLastShroud->m_where.y,
		m_partitionLastShroud->m_howFar,
		m_partitionLastShroud->m_forWhom);

	m_partitionLastShroud->reset();
}

//-------------------------------------------------------------------------------------------------
Real Object::getVisionRange() const
{
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugVisibility)
	{
		Vector3 pos(m_visionRange, 0, 0);
		for (int i = 0; i < TheGlobalData->m_debugVisibilityTileCount; ++i)
		{
			pos.Rotate_Z(1.0f * i / TheGlobalData->m_debugVisibilityTileCount * 2 * PI);
			Coord3D coord = { pos.X + getPosition()->x, pos.Y + getPosition()->y, pos.Z + getPosition()->z };

			addIcon(&coord, TheGlobalData->m_debugVisibilityTileWidth,
											TheGlobalData->m_debugVisibilityTileDuration,
											TheGlobalData->m_debugVisibilityTargettableColor);
		}
	}
#endif
	return m_visionRange;
}

//-------------------------------------------------------------------------------------------------
void Object::setVisionRange( Real newVisionRange )
{
	m_visionRange = newVisionRange;
}

//-------------------------------------------------------------------------------------------------
Real Object::getShroudClearingRange() const
{
	Real shroudClearingRange=m_shroudClearingRange;

	if( getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
	{
		//structures under construction have limited vision range.  For now, base it
		//on the geometry extents so the structure can only see itself.
		shroudClearingRange = getGeometryInfo().getBoundingCircleRadius();
	}

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugVisibility)
	{
		Vector3 pos(shroudClearingRange, 0, 0);
		for (int i = 0; i < TheGlobalData->m_debugVisibilityTileCount; ++i)
		{
			pos.Rotate_Z(1.0f * i / TheGlobalData->m_debugVisibilityTileCount * 2 * PI);
			Coord3D coord = { pos.X + getPosition()->x, pos.Y + getPosition()->y, pos.Z + getPosition()->z };

			addIcon(&coord, TheGlobalData->m_debugVisibilityTileWidth,
											TheGlobalData->m_debugVisibilityTileDuration,
											TheGlobalData->m_debugVisibilityDeshroudColor);
		}
	}
#endif

	return shroudClearingRange;
}

//-------------------------------------------------------------------------------------------------
void Object::setShroudClearingRange( Real newShroudClearingRange )
{
 	if( newShroudClearingRange != m_shroudClearingRange )
 	{
 		// The partition cell refresh is a slow operation, so only do it if you really have to.
 		// Range change is a valid reason to relook.
 		m_shroudClearingRange = newShroudClearingRange;

		/*
			Complete and total monkey hack fix.

			The problem: newObject doesn't get an initial pos, so all objects start at 0,0,0.
			Most code paths instantly move 'em to a good pos, but in some cases, that is too late:
			If we have search-and-destroy battle plan, we will apply it at that point, and clear out
			a vision range based on our current (wrong) location. Doh!

			So, this just sez: if you are at 0,0,0, don't call handlePartitionCellMaintenance()... since
			you will either (1) be moved elsewhere immediately, thus forcing it to be called via
			another route anyway, or (2) not be moved, which means you are a very naughty and worthless
			object anyway and we should just ignore you.

			Proper fix for next version is to require initial pos to be passed in to newObject so that
			all objects can start at their proper initial position from the start of the ctor.

			(srj)
		*/
		const Coord3D* pos = getPosition();
		if (pos->x || pos->y || pos->z)
		{
	 		handlePartitionCellMaintenance();
		}
 	}
}

//-------------------------------------------------------------------------------------------------
Real Object::getShroudRange() const
{
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugVisibility)
	{
		Vector3 pos(m_shroudRange, 0, 0);
		for (int i = 0; i < TheGlobalData->m_debugVisibilityTileCount; ++i)
		{
			pos.Rotate_Z(1.0f * i / TheGlobalData->m_debugVisibilityTileCount * 2 * PI);
			Coord3D coord = { pos.X + getPosition()->x, pos.Y + getPosition()->y, pos.Z + getPosition()->z };

			addIcon(&coord, TheGlobalData->m_debugVisibilityTileWidth,
											TheGlobalData->m_debugVisibilityTileDuration,
											TheGlobalData->m_debugVisibilityGapColor);
		}
	}
#endif

	return m_shroudRange;
}

//-------------------------------------------------------------------------------------------------
void Object::setShroudRange( Real newShroudRange )
{
	m_shroudRange = newShroudRange;
}

//-------------------------------------------------------------------------------------------------
void Object::setVisionSpied(Bool setting, Int byWhom)
{
	Bool needRefresh = FALSE; // If this setting is an edge trigger on the reference count, I need to refresh

	if( setting )
	{
		m_visionSpiedBy[ byWhom ] = m_visionSpiedBy[ byWhom ] + 1;
		if( m_visionSpiedBy[ byWhom ] == 1 )
			needRefresh = TRUE;
	}
	else
	{
		m_visionSpiedBy[ byWhom ] = m_visionSpiedBy[ byWhom ] - 1;
		if( m_visionSpiedBy[ byWhom ] == 0 )
			needRefresh = TRUE;
	}

	if( needRefresh )
	{
		PlayerMaskType workingMask = 0;
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			if( m_visionSpiedBy[i] > 0 )
				BitSet( workingMask, ( 1 << i ) );
			else
				BitClear( workingMask, ( 1 << i ) );
		}

		m_visionSpiedMask = workingMask;

		handlePartitionCellMaintenance();
	}
}

//-------------------------------------------------------------------------------------------------
void Object::doStatusDamage( ObjectStatusTypes status, Real duration )
{
	if(m_statusDamageHelper)
		m_statusDamageHelper->doStatusDamage(status, duration);
}

//-------------------------------------------------------------------------------------------------
void Object::doTempWeaponBonus( WeaponBonusConditionType status, UnsignedInt duration )
{
	if(m_tempWeaponBonusHelper)
		m_tempWeaponBonusHelper->doTempWeaponBonus(status, duration);
}

//-------------------------------------------------------------------------------------------------
void Object::notifySubdualDamage( Real amount )
{
	if(m_subdualDamageHelper)
		m_subdualDamageHelper->notifySubdualDamage( amount );

	// If we are gaining subdual damage, we are slowly tinting
	if( getDrawable() )
	{
		if( amount > 0 )
			getDrawable()->setTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE);
		else
			getDrawable()->clearTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE);
	}
}

//-------------------------------------------------------------------------------------------------
/** Given a special power template, find the module in the object that can implement it.
	* There can be at most one */
//-------------------------------------------------------------------------------------------------
SpecialPowerModuleInterface *Object::getSpecialPowerModule( const SpecialPowerTemplate *specialPowerTemplate ) const
{

	// sanity
	if( specialPowerTemplate == nullptr )
		return nullptr;

	// search the modules for the one with the matching template
	for( BehaviorModule** m = m_behaviors; *m; ++m )
	{
		SpecialPowerModuleInterface* sp = (*m)->getSpecialPower();
		if (!sp)
			continue;

		if( sp->isModuleForPower( specialPowerTemplate ) )
			return sp;
	}

	return nullptr;

}

//-------------------------------------------------------------------------------------------------
/** Execute special power */
//-------------------------------------------------------------------------------------------------
void Object::doSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, UnsignedInt commandOptions, Bool forced )
{

	if (isDisabled())
		return;

	// sanity
	if( !forced && TheSpecialPowerStore->canUseSpecialPower( this, specialPowerTemplate ) == FALSE )
		return;

	// get the module and execute
	SpecialPowerModuleInterface *mod = getSpecialPowerModule( specialPowerTemplate );
	if( mod )
		mod->doSpecialPower( commandOptions );

}

//-------------------------------------------------------------------------------------------------
/** Execute special power */
//-------------------------------------------------------------------------------------------------
void Object::doSpecialPowerAtObject( const SpecialPowerTemplate *specialPowerTemplate, Object *obj, UnsignedInt commandOptions, Bool forced )
{

	if (isDisabled())
		return;

	// sanity
	if( !forced && TheSpecialPowerStore->canUseSpecialPower( this, specialPowerTemplate ) == FALSE )
		return;

	// get the module and execute
	SpecialPowerModuleInterface *mod = getSpecialPowerModule( specialPowerTemplate );
	if( mod )
		mod->doSpecialPowerAtObject( obj, commandOptions );
}

//-------------------------------------------------------------------------------------------------
/** Execute special power */
//-------------------------------------------------------------------------------------------------
void Object::doSpecialPowerAtLocation( const SpecialPowerTemplate *specialPowerTemplate,
																			 const Coord3D *loc, Real angle, UnsignedInt commandOptions, Bool forced )
{

	if (isDisabled())
		return;

	// sanity
	if( !forced && TheSpecialPowerStore->canUseSpecialPower( this, specialPowerTemplate ) == FALSE )
		return;

	// get the module and execute
	SpecialPowerModuleInterface *mod = getSpecialPowerModule( specialPowerTemplate );
	if( mod )
		mod->doSpecialPowerAtLocation( loc, angle, commandOptions );

}

//-------------------------------------------------------------------------------------------------
/** Execute special power */
//-------------------------------------------------------------------------------------------------
void Object::doSpecialPowerUsingWaypoints( const SpecialPowerTemplate *specialPowerTemplate, const Waypoint *way, UnsignedInt commandOptions, Bool forced )
{

	if (isDisabled())
		return;

	// sanity
	if( !forced && TheSpecialPowerStore->canUseSpecialPower( this, specialPowerTemplate ) == FALSE )
		return;

	// get the module and execute
	SpecialPowerModuleInterface *mod = getSpecialPowerModule( specialPowerTemplate );
	if( mod )
		mod->doSpecialPowerUsingWaypoints( way, commandOptions );

}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerModule *Object::getRA3SpecialPowerModule( const RA3SpecialPowerTemplate *specialPowerTemplate ) const
{
	if (specialPowerTemplate == nullptr)
		return nullptr;

	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		RA3SpecialPowerModule *sp = RA3SpecialPowerModule::fromBehavior(*m);
		if (sp && sp->isModuleForPower(specialPowerTemplate))
			return sp;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void Object::doRA3SpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, UnsignedInt commandOptions, Bool forced )
{
	if (specialPowerTemplate == nullptr)
		return;
	if (!forced && (!TheRA3SpecialPowerStore || !TheRA3SpecialPowerStore->canUseSpecialPower(this, specialPowerTemplate)))
		return;
	RA3SpecialPowerModule *mod = getRA3SpecialPowerModule(specialPowerTemplate);
	if (mod)
		mod->doSpecialPower(commandOptions);
}

//-------------------------------------------------------------------------------------------------
void Object::doRA3SpecialPowerAtObject( const RA3SpecialPowerTemplate *specialPowerTemplate, Object *obj, UnsignedInt commandOptions, Bool forced )
{
	if (specialPowerTemplate == nullptr)
		return;
	if (!forced && (!TheRA3SpecialPowerStore || !TheRA3SpecialPowerStore->canUseSpecialPower(this, specialPowerTemplate)))
		return;
	RA3SpecialPowerModule *mod = getRA3SpecialPowerModule(specialPowerTemplate);
	if (mod)
		mod->doSpecialPowerAtObject(obj, commandOptions);
}

//-------------------------------------------------------------------------------------------------
void Object::doRA3SpecialPowerAtLocation( const RA3SpecialPowerTemplate *specialPowerTemplate, const Coord3D *loc, Real angle, UnsignedInt commandOptions, Bool forced )
{
	if (specialPowerTemplate == nullptr)
		return;
	if (!forced && (!TheRA3SpecialPowerStore || !TheRA3SpecialPowerStore->canUseSpecialPower(this, specialPowerTemplate)))
		return;
	RA3SpecialPowerModule *mod = getRA3SpecialPowerModule(specialPowerTemplate);
	if (mod)
		mod->doSpecialPowerAtLocation(loc, angle, commandOptions);
}

//-------------------------------------------------------------------------------------------------
void Object::doRA3SpecialPowerUsingWaypoints( const RA3SpecialPowerTemplate *specialPowerTemplate, const Waypoint *way, UnsignedInt commandOptions, Bool forced )
{
	if (specialPowerTemplate == nullptr)
		return;
	if (!forced && (!TheRA3SpecialPowerStore || !TheRA3SpecialPowerStore->canUseSpecialPower(this, specialPowerTemplate)))
		return;
	RA3SpecialPowerModule *mod = getRA3SpecialPowerModule(specialPowerTemplate);
	if (mod)
		mod->doSpecialPowerUsingWaypoints(way, commandOptions);
}

//-------------------------------------------------------------------------------------------------
/** Execute command button ability */
//-------------------------------------------------------------------------------------------------
void Object::doCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource )
{
	if (isDisabled())
		return;

	AIUpdateInterface *ai = getAIUpdateInterface();
	if( commandButton )
	{
		switch( commandButton->getCommandType() )
		{
			case GUI_COMMAND_SPECIAL_POWER:
				if( commandButton->getSpecialPowerTemplate() )
				{
					CommandOption commandOptions = (CommandOption)(commandButton->getOptions() | COMMAND_FIRED_BY_SCRIPT);
					doSpecialPower( commandButton->getSpecialPowerTemplate(), commandOptions, cmdSource == CMD_FROM_SCRIPT );
					return;
				}
				break;
			case GUI_COMMAND_STOP:
				if( ai )
				{
					ai->aiIdle( cmdSource );
					return;
				}
				break;

			case GUI_COMMAND_SWITCH_WEAPON:
				{
					WeaponSlotType weaponSlot = commandButton->getWeaponSlot();
					// GUI_COMMAND_SWITCH_WEAPON switches until un-switched, or switched to something else.
					setWeaponLock( weaponSlot, LOCKED_PERMANENTLY );
					return;
				}

			case GUI_COMMAND_FIRE_WEAPON:
				if( ai )
				{
					if( !BitIsSet( commandButton->getOptions(), COMMAND_OPTION_NEED_OBJECT_TARGET ) && !BitIsSet( commandButton->getOptions(), NEED_TARGET_POS ) )
					{
						setWeaponLock( commandButton->getWeaponSlot(), LOCKED_TEMPORARILY );
						//LOCATION BASED FIRE WEAPON
						// TheSuperHackers @bugfix Caball009 09/08/2025 Position should be irrelevant, but aiAttackPosition requires a valid position pointer to avoid a crash.
						ai->aiAttackPosition( getPosition(), commandButton->getMaxShotsToFire(), cmdSource );
					}
					else
					{
						DEBUG_CRASH( ("WARNING: Script doCommandButton for button %s cannot fire weapon with NO POSITION. Skipping.", commandButton->getName().str()) );
					}
					return;
				}
				break;

			case GUI_COMMAND_OBJECT_UPGRADE:
			case GUI_COMMAND_PLAYER_UPGRADE:
				{
					const UpgradeTemplate *upgradeT = commandButton->getUpgradeTemplate();
					DEBUG_ASSERTCRASH( upgradeT, ("Undefined upgrade '%s' in player upgrade command", "UNKNOWN") );
					// sanity
					if( upgradeT == nullptr )
						break;
					if( upgradeT->getUpgradeType() == UPGRADE_TYPE_OBJECT )
					{
						if( hasUpgrade( upgradeT )  || !affectedByUpgrade( upgradeT ) )
							break;
					}
					// producer must have a production update
					ProductionUpdateInterface *pu = getProductionUpdateInterface();
					if( pu == nullptr )
						break;
					// queue the upgrade "research"
					pu->queueUpgrade( upgradeT );
				}
				return;
			case GUI_COMMAND_UNIT_BUILD:
			case GUI_COMMAND_DOZER_CONSTRUCT: {
				const ThingTemplate *tt = commandButton->getThingTemplate();
				ProductionUpdateInterface *pu = this->getProductionUpdateInterface();
				if (pu && tt) {
					pu->queueCreateUnit( tt, pu->requestUniqueUnitID());
					return;
				}
				break;
			}
			case GUI_COMMAND_HACK_INTERNET:{
				if( ai )
				{
					ai->aiHackInternet( cmdSource );
					return;
				}
				break;
			}

			case GUI_COMMAND_SELL:
				TheBuildAssistant->sellObject( this );
				return;

			//Feel free to implement object based command buttons.
			case GUI_COMMAND_COMBATDROP:
			case GUI_COMMAND_DOZER_CONSTRUCT_CANCEL:
			case GUI_COMMAND_CANCEL_UNIT_BUILD:
			case GUI_COMMAND_CANCEL_UPGRADE:
			case GUI_COMMAND_ATTACK_MOVE:
			case GUI_COMMAND_GUARD:
			case GUI_COMMAND_GUARD_WITHOUT_PURSUIT:
			case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY:
			case GUI_COMMAND_WAYPOINTS:
			case GUI_COMMAND_EXIT_CONTAINER:
			case GUI_COMMAND_EVACUATE:
			case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT:
			case GUI_COMMAND_BEACON_DELETE:
			case GUI_COMMAND_SET_RALLY_POINT:
			case GUI_COMMAND_TOGGLE_OVERCHARGE:
#ifdef ALLOW_SURRENDER
			case GUI_COMMAND_POW_RETURN_TO_PRISON:
#endif
			case GUICOMMANDMODE_HIJACK_VEHICLE:
			case GUICOMMANDMODE_CONVERT_TO_CARBOMB:
#ifdef ALLOW_SURRENDER
			case GUICOMMANDMODE_PICK_UP_PRISONER:
#endif
			default:
				break;
		}
		DEBUG_CRASH( ("WARNING: Script doCommandButton for button %s not implemented. Doing nothing.", commandButton->getName().str()) );
	}
}

//-------------------------------------------------------------------------------------------------
/** Execute command button ability directed at an object target */
//-------------------------------------------------------------------------------------------------
void Object::doCommandButtonAtObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource )
{
	if (isDisabled())
		return;

	AIUpdateInterface *ai = getAIUpdateInterface();
	if( commandButton )
	{
		switch( commandButton->getCommandType() )
		{
			case GUI_COMMAND_COMBATDROP:
#if RETAIL_COMPATIBLE_CRC
				if (!obj)
					return;
#endif

				if( ai )
				{
					ai->aiCombatDrop( obj, *(obj->getPosition()), cmdSource );
				}
				return;
			case GUI_COMMAND_SPECIAL_POWER:
			{
#if RETAIL_COMPATIBLE_CRC
				if (!obj)
					return;
#endif

				if( commandButton->getSpecialPowerTemplate() )
				{
					CommandOption commandOptions = (CommandOption)(commandButton->getOptions() | COMMAND_FIRED_BY_SCRIPT);
					doSpecialPowerAtObject( commandButton->getSpecialPowerTemplate(), obj, commandOptions, cmdSource == CMD_FROM_SCRIPT );
				}
				return;
			}

			case GUI_COMMAND_STOP:
				if( ai )
				{
					ai->aiIdle( cmdSource );
				}
				return;

			case GUI_COMMAND_FIRE_WEAPON:
				if( ai )
				{
					if( BitIsSet( commandButton->getOptions(), COMMAND_OPTION_NEED_OBJECT_TARGET ) )
					{
						//OBJECT BASED FIRE WEAPON
						if( !obj )
						{
							break;
						}

						if( !commandButton->isValidObjectTarget( this, obj ) )
						{
							break;
						}

						setWeaponLock( commandButton->getWeaponSlot(), LOCKED_TEMPORARILY );

						if( BitIsSet( commandButton->getOptions(), ATTACK_OBJECTS_POSITION ) )
						{
							//Actually, you know what.... we want to attack the object's location instead.
							ai->aiAttackPosition( obj->getPosition(), commandButton->getMaxShotsToFire(), cmdSource );
						}
						else
						{
							ai->aiAttackObject( obj, commandButton->getMaxShotsToFire(), cmdSource );
						}
					}
					else
					{
						DEBUG_CRASH( ("WARNING: Script doCommandButtonAtObject for button %s cannot fire weapon at AN OBJECT. Skipping.", commandButton->getName().str()) );
					}
					return;
				}
				break;

			case GUICOMMANDMODE_HIJACK_VEHICLE:
			case GUICOMMANDMODE_CONVERT_TO_CARBOMB:
			case GUICOMMANDMODE_SABOTAGE_BUILDING:
				if( ai )
				{
					ai->aiEnter( obj, cmdSource );
				}
				return;

			//Feel free to implement object based command buttons.
			case GUI_COMMAND_DOZER_CONSTRUCT:
			case GUI_COMMAND_DOZER_CONSTRUCT_CANCEL:
			case GUI_COMMAND_UNIT_BUILD:
			case GUI_COMMAND_CANCEL_UNIT_BUILD:
			case GUI_COMMAND_PLAYER_UPGRADE:
			case GUI_COMMAND_OBJECT_UPGRADE:
			case GUI_COMMAND_CANCEL_UPGRADE:
			case GUI_COMMAND_ATTACK_MOVE:
			case GUI_COMMAND_GUARD:
			case GUI_COMMAND_GUARD_WITHOUT_PURSUIT:
			case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY:
			case GUI_COMMAND_WAYPOINTS:
			case GUI_COMMAND_EXIT_CONTAINER:
			case GUI_COMMAND_EVACUATE:
			case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT:
			case GUI_COMMAND_BEACON_DELETE:
			case GUI_COMMAND_SET_RALLY_POINT:
			case GUI_COMMAND_SELL:
			case GUI_COMMAND_HACK_INTERNET:
			case GUI_COMMAND_TOGGLE_OVERCHARGE:
			case GUI_COMMAND_SWITCH_WEAPON:

#ifdef ALLOW_SURRENDER
			case GUI_COMMAND_POW_RETURN_TO_PRISON:
			case GUICOMMANDMODE_PICK_UP_PRISONER:
#endif
			default:
				break;
		}
		DEBUG_CRASH( ("WARNING: Script doCommandButtonAtObject for button %s not implemented. Doing nothing.", commandButton->getName().str()) );
	}
}

//-------------------------------------------------------------------------------------------------
/** Execute command button ability directed at a location */
//-------------------------------------------------------------------------------------------------
void Object::doCommandButtonAtPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource )
{
	if (isDisabled())
		return;

	AIUpdateInterface *ai = getAIUpdateInterface();
	if( commandButton )
	{
		switch( commandButton->getCommandType() )
		{
			case GUI_COMMAND_SPECIAL_POWER:
			{
				if( commandButton->getSpecialPowerTemplate() )
				{
					CommandOption commandOptions = (CommandOption)(commandButton->getOptions() | COMMAND_FIRED_BY_SCRIPT);
					doSpecialPowerAtLocation( commandButton->getSpecialPowerTemplate(), pos, INVALID_ANGLE, commandOptions, cmdSource == CMD_FROM_SCRIPT );
					return;
				}
				break;
			}
			case GUI_COMMAND_ATTACK_MOVE:
				if( ai )
				{
					ai->aiAttackMoveToPosition( pos, commandButton->getMaxShotsToFire(), cmdSource );
					return;
				}
				break;
			case GUI_COMMAND_STOP:
				if( ai )
				{
					ai->aiIdle( cmdSource );
					return;
				}
				break;

			case GUI_COMMAND_DOZER_CONSTRUCT:
				TheBuildAssistant->buildObjectNow( this, commandButton->getThingTemplate(), pos, 0.0f, getControllingPlayer() );
				return;

			case GUI_COMMAND_FIRE_WEAPON:
				if( ai )
				{
					if( BitIsSet( commandButton->getOptions(), NEED_TARGET_POS ) )
					{
						//LOCATION BASED FIRE WEAPON
						if( !pos )
						{
							break;
						}
						setWeaponLock( commandButton->getWeaponSlot(), LOCKED_TEMPORARILY );
						ai->aiAttackPosition( pos, commandButton->getMaxShotsToFire(), cmdSource );
					}
					else
					{
						DEBUG_CRASH( ("WARNING: Script doCommandButtonAtPosition for button %s cannot fire weapon at A POSITION. Skipping.", commandButton->getName().str()) );
					}
					return;
				}
				break;

			case GUI_COMMAND_DOZER_CONSTRUCT_CANCEL:
			case GUI_COMMAND_UNIT_BUILD:
			case GUI_COMMAND_CANCEL_UNIT_BUILD:
			case GUI_COMMAND_PLAYER_UPGRADE:
			case GUI_COMMAND_OBJECT_UPGRADE:
			case GUI_COMMAND_CANCEL_UPGRADE:
			case GUI_COMMAND_GUARD:
			case GUI_COMMAND_GUARD_WITHOUT_PURSUIT:
			case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY:
			case GUI_COMMAND_WAYPOINTS:
			case GUI_COMMAND_EXIT_CONTAINER:
			case GUI_COMMAND_EVACUATE:
			case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT:
			case GUI_COMMAND_BEACON_DELETE:
			case GUI_COMMAND_SET_RALLY_POINT:
			case GUI_COMMAND_SELL:
			case GUI_COMMAND_HACK_INTERNET:
			case GUI_COMMAND_TOGGLE_OVERCHARGE:
#ifdef ALLOW_SURRENDER
			case GUI_COMMAND_POW_RETURN_TO_PRISON:
#endif
			case GUI_COMMAND_COMBATDROP:
			case GUI_COMMAND_SWITCH_WEAPON:
			case GUICOMMANDMODE_HIJACK_VEHICLE:
			case GUICOMMANDMODE_CONVERT_TO_CARBOMB:
#ifdef ALLOW_SURRENDER
			case GUICOMMANDMODE_PICK_UP_PRISONER:
#endif
			default:
				break;
		}
		DEBUG_CRASH( ("WARNING: Script doCommandButtonAtPosition for button %s not implemented. Doing nothing.", commandButton->getName().str()) );
	}
}

//-------------------------------------------------------------------------------------------------
/** Execute command button ability directed at a location */
//-------------------------------------------------------------------------------------------------
void Object::doCommandButtonUsingWaypoints( const CommandButton *commandButton, const Waypoint *way, CommandSourceType cmdSource )
{
	if (isDisabled())
		return;

	if( commandButton )
	{
		if( !BitIsSet( commandButton->getOptions(), CAN_USE_WAYPOINTS ) )
		{
			//Our button doesn't support waypoints.
			DEBUG_CRASH( ("WARNING: Script doCommandButtonUsingWaypoints for button %s lacks CAN_USE_WAYPOINTS option. Doing nothing.", commandButton->getName().str()) );
			return;
		}
		switch( commandButton->getCommandType() )
		{
			case GUI_COMMAND_SPECIAL_POWER:
			{
				if( commandButton->getSpecialPowerTemplate() )
				{
					CommandOption commandOptions = (CommandOption)(commandButton->getOptions() | COMMAND_FIRED_BY_SCRIPT);
					doSpecialPowerUsingWaypoints( commandButton->getSpecialPowerTemplate(), way, commandOptions, cmdSource == CMD_FROM_SCRIPT );
					return;
				}
				break;
			}
			case GUI_COMMAND_ATTACK_MOVE:
			case GUI_COMMAND_STOP:
			case GUI_COMMAND_DOZER_CONSTRUCT:
			case GUI_COMMAND_DOZER_CONSTRUCT_CANCEL:
			case GUI_COMMAND_UNIT_BUILD:
			case GUI_COMMAND_CANCEL_UNIT_BUILD:
			case GUI_COMMAND_PLAYER_UPGRADE:
			case GUI_COMMAND_OBJECT_UPGRADE:
			case GUI_COMMAND_CANCEL_UPGRADE:
			case GUI_COMMAND_GUARD:
			case GUI_COMMAND_GUARD_WITHOUT_PURSUIT:
			case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY:
			case GUI_COMMAND_WAYPOINTS:
			case GUI_COMMAND_EXIT_CONTAINER:
			case GUI_COMMAND_EVACUATE:
			case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT:
			case GUI_COMMAND_BEACON_DELETE:
			case GUI_COMMAND_SET_RALLY_POINT:
			case GUI_COMMAND_SELL:
			case GUI_COMMAND_FIRE_WEAPON:
			case GUI_COMMAND_HACK_INTERNET:
			case GUI_COMMAND_TOGGLE_OVERCHARGE:
#ifdef ALLOW_SURRENDER
			case GUI_COMMAND_POW_RETURN_TO_PRISON:
#endif
			case GUI_COMMAND_COMBATDROP:
			case GUI_COMMAND_SWITCH_WEAPON:
			case GUICOMMANDMODE_HIJACK_VEHICLE:
			case GUICOMMANDMODE_CONVERT_TO_CARBOMB:
#ifdef ALLOW_SURRENDER
			case GUICOMMANDMODE_PICK_UP_PRISONER:
#endif
			default:
				break;
		}
		DEBUG_CRASH( ("WARNING: Script doCommandButtonUsingWaypoints for button %s not implemented. Doing nothing.", commandButton->getName().str()) );
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Object::clearLeechRangeModeForAllWeapons()
{
	m_weaponSet.clearLeechRangeModeForAllWeapons();
}

// ------------------------------------------------------------------------------------------------
/** Search our update modules for a production update interface and return it if one is found */
// ------------------------------------------------------------------------------------------------
ProductionUpdateInterface* Object::getProductionUpdateInterface()
{
	ProductionUpdateInterface *pui;

	// tell our update modules that we intend to do this special power.
	for( BehaviorModule** u = m_behaviors; *u; ++u )
	{

		pui = (*u)->getProductionUpdateInterface();
		if( pui )
			return pui;

	}

	return nullptr;

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DockUpdateInterface *Object::getDockUpdateInterface()
{
	DockUpdateInterface *dock = nullptr;

	for( BehaviorModule **u = m_behaviors; *u; ++u )
	{
		if( (dock = (*u)->getDockUpdateInterface()) != nullptr )
			return dock;
	}

	return nullptr;

}

// ------------------------------------------------------------------------------------------------
// Search our special power modules for a specific one.
// ------------------------------------------------------------------------------------------------
SpecialPowerModuleInterface* Object::findSpecialPowerModuleInterface( SpecialPowerType type ) const
{
	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		SpecialPowerModuleInterface* sp = (*m)->getSpecialPower();
		if (!sp)
			continue;

		if (type == SPECIAL_INVALID)
		{
			return sp;
		}

		const SpecialPowerTemplate *spTemplate = sp->getSpecialPowerTemplate();
		if (spTemplate && spTemplate->getSpecialPowerType() == type)
		{
			return sp;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
// Search our special power modules for the first occurrence of a shortcut special.
// ------------------------------------------------------------------------------------------------
SpecialPowerModuleInterface* Object::findAnyShortcutSpecialPowerModuleInterface() const
{
	for( BehaviorModule** m = m_behaviors; *m; ++m )
	{
		SpecialPowerModuleInterface* sp = (*m)->getSpecialPower();
		if (!sp)
			continue;

		const SpecialPowerTemplate *spTemplate = sp->getSpecialPowerTemplate();
		if( spTemplate && spTemplate->isShortcutPower() )
		{
			return sp;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
/** Get spawn behavior interface from object */
// ------------------------------------------------------------------------------------------------
SpawnBehaviorInterface* Object::getSpawnBehaviorInterface() const
{
	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		SpawnBehaviorInterface *sbi = (*m)->getSpawnBehaviorInterface();
		if( sbi )
		{
			return sbi;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
ProjectileUpdateInterface* Object::getProjectileUpdateInterface() const
{
	for (BehaviorModule** m = m_behaviors; *m; ++m)
	{
		ProjectileUpdateInterface *pui = (*m)->getProjectileUpdateInterface();
		if( pui )
		{
			return pui;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
// Simply find the special power module that is currently allowing plotting of positions to target.
// ------------------------------------------------------------------------------------------------
SpecialPowerUpdateInterface* Object::findSpecialPowerWithOverridableDestinationActive( SpecialPowerType type ) const
{
	for( BehaviorModule** u = m_behaviors; *u; ++u )
	{
		SpecialPowerUpdateInterface *spInterface = (*u)->getSpecialPowerUpdateInterface();
		if( spInterface )
		{
			if( spInterface->doesSpecialPowerHaveOverridableDestinationActive() )
			{
				return spInterface;
			}
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
// Simply find the special power module that is potentially allowed to plot positions to target.
// ------------------------------------------------------------------------------------------------
SpecialPowerUpdateInterface* Object::findSpecialPowerWithOverridableDestination( SpecialPowerType type ) const
{
	for( BehaviorModule** u = m_behaviors; *u; ++u )
	{
		SpecialPowerUpdateInterface *spInterface = (*u)->getSpecialPowerUpdateInterface();
		if( spInterface )
		{
			if( spInterface->doesSpecialPowerHaveOverridableDestination() )
			{
				return spInterface;
			}
		}
	}
	return nullptr;
}


// ------------------------------------------------------------------------------------------------
// Search our special ability updates for a specific one.
// ------------------------------------------------------------------------------------------------
SpecialAbilityUpdate* Object::findSpecialAbilityUpdate( SpecialPowerType type ) const
{
	for( BehaviorModule** u = m_behaviors; *u; ++u )
	{
		SpecialPowerUpdateInterface *spInterface = (*u)->getSpecialPowerUpdateInterface();
		if( spInterface && spInterface->isSpecialAbility() )
		{
			// OpenCNC (multi-game 1.3.13): only the engine's SpecialAbilityUpdate (Red Alert 3's RA3SpecialAbilityUpdate is a
			// special ability too, and not one of these: a Command & Conquer 3 saboteur bumped into crashed here)
			SpecialAbilityUpdate *spUpdate = dynamic_cast<SpecialAbilityUpdate*>( spInterface );
			if( spUpdate && spUpdate->getSpecialPowerType() == type )
			{
				return spUpdate;
			}
		}
	}

	return nullptr;
}

// ------------------------------------------------------------------------------------------------
SpecialPowerCompletionDie* Object::findSpecialPowerCompletionDie() const
{
	static NameKeyType key_SpecialPowerCompletionDie = NAMEKEY("SpecialPowerCompletionDie");
	return (SpecialPowerCompletionDie*)findModule(key_SpecialPowerCompletionDie);
}

// ------------------------------------------------------------------------------------------------
Int Object::getNumConsecutiveShotsFiredAtTarget( const Object *victim ) const
{
	return m_firingTracker ? m_firingTracker->getNumConsecutiveShotsAtVictim( victim ) : 0;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool Object::getSingleLogicalBonePosition(const char* boneName, Coord3D* position, Matrix3D* transform) const
{
	if (m_drawable && m_drawable->getPristineBonePositions( boneName, 0, position, transform, 1 ) == 1 )
	{
		m_drawable->convertBonePosToWorldPos( position, transform, position, transform );
		return true;
	}
	else
	{
		if (position)
			*position = *getPosition();
		if (transform)
			*transform = *getTransformMatrix();
		return false;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool Object::getSingleLogicalBonePositionOnTurret( WhichTurretType whichTurret, const char* boneName, Coord3D* position, Matrix3D* transform ) const
{
	Coord3D turretPosition;
	Coord3D bonePosition;
	if( getDrawable() == nullptr  || getAI() == nullptr )
		return FALSE;

	// We need to find the TurretBone's pristine position.
	getDrawable()->getProjectileLaunchOffset( PRIMARY_WEAPON, 1, nullptr, whichTurret, &turretPosition, nullptr );
	// And the required bone's pristine position
	if( getDrawable()->getPristineBonePositions(boneName, 0, &bonePosition, nullptr, 1) != 1 )
		return FALSE;
	//Then we mojo the Logic position of the required bone like Missile firing does.  Using the logic twist of the turret
	Real turretRotation;
	getAI()->getTurretRotAndPitch( whichTurret, &turretRotation, nullptr );

	Matrix3D boneOffset(TRUE);// This will be from the turret to the requested bone

//	Vector3 bonePositionVector(	bonePosition.x - turretPosition.x,
//															bonePosition.y - turretPosition.y,
//															bonePosition.z - turretPosition.z );
	Vector3 bonePositionVector(	bonePosition.x,
															bonePosition.y,
															bonePosition.z );
	boneOffset.Translate(bonePositionVector);

	Matrix3D turnAdjustment(TRUE);// this is the turret twist to be applied to the final answer

	turnAdjustment.Translate( turretPosition.x, turretPosition.y, turretPosition.z );
	turnAdjustment.In_Place_Pre_Rotate_Z(turretRotation);
	turnAdjustment.Translate( -turretPosition.x, -turretPosition.y, -turretPosition.z );

	Matrix3D boneLogicTransform;
	boneLogicTransform.mul( turnAdjustment, boneOffset );

	Matrix3D worldTransform;
	convertBonePosToWorldPos(nullptr, &boneLogicTransform, nullptr, &worldTransform);

	Vector3 tmp = worldTransform.Get_Translation();
	Coord3D worldPos;
	worldPos.x = tmp.X;
	worldPos.y = tmp.Y;
	worldPos.z = tmp.Z;

	if( position )
		*position = worldPos;
	if( transform )
		*transform = worldTransform;

	return TRUE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Int Object::getMultiLogicalBonePosition(const char* boneNamePrefix, Int maxBones,
																				Coord3D* positions, Matrix3D* transforms,
																				Bool convertToWorld ) const
{
	Int count;
	if (m_drawable && (count = m_drawable->getPristineBonePositions( boneNamePrefix, 1, positions, transforms, maxBones )) > 0 )
	{
		if( convertToWorld )
		{
			for (Int i = 0; i < count; ++i)
				m_drawable->convertBonePosToWorldPos( positions ? &positions[i] : nullptr, transforms ? &transforms[i] : nullptr, positions ? &positions[i] : nullptr, transforms ? &transforms[i] : nullptr );
		}
		return count;
	}
	else
	{
		return 0;
	}
}

//=============================================================================
const AsciiString& Object::getCommandSetString() const
{
	if (m_commandSetStringOverride.isNotEmpty())
		return m_commandSetStringOverride;

	return getTemplate()->friend_getCommandSetString();
}

//=============================================================================
Bool Object::canProduceUpgrade( const UpgradeTemplate *upgrade )
{
	// TheSuperHackers @logic-client-separation helmutbuhler 11/04/2025
	// TheControlBar belongs to the client, we shouldn't depend on that to check this.

	// We need to have the button to make the upgrade.  CommandSets are a weird Logic/Client hybrid.
	const CommandSet *set = TheControlBar->findCommandSet(getCommandSetString());

	for( Int buttonIndex = 0; buttonIndex < MAX_COMMANDS_PER_SET; buttonIndex++ )
	{
		const CommandButton *button = set->getCommandButton(buttonIndex);
		if( button  &&  button->getUpgradeTemplate()  &&  (button->getUpgradeTemplate() == upgrade) )
			return TRUE; // getUpgradeTemplate only returns something if it is actually an upgrade
	}

	return FALSE;// Cheatin' punk.
}

//=============================================================================
Bool Object::canProduceRA3Upgrade( const RA3UpgradeTemplate *upgrade ) const
{
	if (!upgrade || !TheRA3LogicCommandSetStore)
		return FALSE;
	const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore->findForObject(this);
	return set && set->hasUpgradeCommandFor(upgrade) ? TRUE : FALSE;
}

//=============================================================================
// Object::defect, and related methods                                        =
//=============================================================================
void Object::defect( Team* newTeam, UnsignedInt detectionTime )
{
	if ( isContained() ) //@todo (KRIS?) make contained units unselectable, until then... lorenzen
	{
		return;
	}

	Player *player = getControllingPlayer();
	if ( !player )
		return;

	Team* myTeam = player->getDefaultTeam();
	if ( myTeam == newTeam ) // can't defect from my own team, that would be silly
		return;

	// things that are under construction, or sold, cannot defect.
	if (testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
			testStatus(OBJECT_STATUS_SOLD))
	{
		return;
	}

	// Before switch ////////////////////////////////////////

	//Design says:
	ProductionUpdateInterface *production = getProductionUpdateInterface();
	if ( production )
	{
		production->cancelAndRefundAllProduction();
	}

	// pop it up on the radar, so as to warn those who care
	// do this first, since after setTeam() the infiltrator
	// becomes the controllingplayer, not me

	// But don't do this is if the new team is not a real team.  "'Enemy' infiltration" wouldn't make
	// sense, and we are probably just reverting a cave or something.
	if( friend_getRadarData() && newTeam->getControllingPlayer()->isPlayableSide() && myTeam->getControllingPlayer()->isPlayableSide())
	{
		TheRadar->tryInfiltrationEvent( this );
	}

	friend_setUndetectedDefector( detectionTime > 0 );

	if (m_defectionHelper)
		m_defectionHelper->startDefectionTimer(detectionTime);

	// Switch ////////////////////////////////////////
	setTeam( newTeam );

	// After switch ////////////////////////////////////////

	AIUpdateInterface *ai = getAI();

	handlePartitionCellMaintenance();// to clear the shoud for my new master

	if ( ai )
	{
		// (rules 4, S-B3 B3-1; r35 R35-02 (6), E1: 7AEDB0 -> 54B0A0 cmd 5, 7AEF92) through 787500
		RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_DEFECT_OLD" ) );
		ai->aiIdle( CMD_FROM_AI );
	}

	// Play our sound indicating we've been defected. (weird verbiage, but true.)
	AudioEventRTS voiceDefect = *getTemplate()->getVoiceDefect();
	voiceDefect.setObjectID(getID());
	TheAudio->addAudioEvent(&voiceDefect);

	//make the new recruit the only selected thing, awaiting new command to move, attack, etc...
	Drawable *dr = getDrawable();
	if (dr)
	{
		dr->flashAsSelected(); //This is the first of several flashes which get cue'd by doDefectorUpdateStuff()
		AudioEventRTS defectorTimerSound = TheAudio->getMiscAudio()->m_defectorTimerTickSound;
		defectorTimerSound.setObjectID( getID() );
		TheAudio->addAudioEvent(&defectorTimerSound);
	}

	for (ContainModuleInterface *ct : m_contains)
	{
		if( ct  &&  ct->isKickOutOnCapture() )
		{
			// Caves really really don't want to do this.
			ct->removeAllContained( TRUE );
		}
	}

	// if it has parking places, defect anything parked there.
	for (BehaviorModule** i = getBehaviorModules(); *i; ++i)
	{
		ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
		if (pp)
		{
			pp->defectAllParkedUnits(newTeam, detectionTime);
			break;
		}
	}

	// defect any mines that are owned by this structure, right now.
	// unfortunately, structures don't keep a list of mines they own, so we must do
	// this the hard way :-( [fortunately, this doesn't happen very often, so this
	// is probably an acceptable, if icky, solution.] (srj)
	for (Object* mine = TheGameLogic->getFirstObject(); mine; mine = mine->getNextObject())
	{
		if (mine->isKindOf(KINDOF_MINE))
		{
			if (mine->getProducerID() == this->getID())
			{
				mine->setTeam(newTeam);
			}
		}
	}

}

//=============================================================================
// Object::goInvulnerable
//=============================================================================
void Object::goInvulnerable( UnsignedInt time )
{
	const Bool WITHOUT_DEFECTOR_FX = FALSE;


	friend_setUndetectedDefector( time > 0 );

	if (m_defectionHelper)
		m_defectionHelper->startDefectionTimer(time, WITHOUT_DEFECTOR_FX);

}

// ------------------------------------------------------------------------------------------------
/** Return the radar priority for this object type */
// ------------------------------------------------------------------------------------------------
RadarPriorityType Object::getRadarPriority() const
{
	// first, get the priority at the thing template level
	RadarPriorityType priority = getTemplate()->getDefaultRadarPriority();

	//
	// there are some objects that we want to show up on the radar when they have
	// certain properties ... here we will check for those properties unless the INI
	// setting of "not on radar" has been manually entered which explicitly forbids an
	// object from being on the radar ... by default objects get an "invalid" priority
	// on the radar and this means that we are free to decide one here if we want
	//
	if( priority == RADAR_PRIORITY_INVALID )
	{

		// objects that are "garrisonable" show up on the radar
		ContainModuleInterface *cmi = getContain();
		if( cmi && cmi->isGarrisonable() )
			priority = RADAR_PRIORITY_STRUCTURE;

		// objects that are "capturable" show up on the radar
		if( isKindOf( KINDOF_CAPTURABLE ) )
			priority = RADAR_PRIORITY_STRUCTURE;


	}

	// Carbombs will show up as units regardless of their default priority
	if ( testStatus( OBJECT_STATUS_IS_CARBOMB ) )
		priority = RADAR_PRIORITY_UNIT;


	// return the priority we're going to use
	return priority;

}

// ------------------------------------------------------------------------------------------------
AIGroup *Object::getGroup()
{
#if RETAIL_COMPATIBLE_AIGROUP
	return m_group;
#else
	return m_group.Peek();
#endif
}

//-------------------------------------------------------------------------------------------------
void Object::enterGroup( AIGroup *group )
{
//	DEBUG_LOG(("***AIGROUP %x involved in enterGroup on %x", group, this));
	// if we are in another group, remove ourselves from it first
	leaveGroup();

	m_group = group;
}

//-------------------------------------------------------------------------------------------------
void Object::leaveGroup()
{
//	DEBUG_LOG(("***AIGROUP %x involved in leaveGroup on %x", m_group, this));
	// if we are in a group, remove ourselves from it
	if (m_group)
	{
		// to avoid recursion, set m_group to nullptr before removing
		AIGroupPtr group = m_group;
		m_group = nullptr;
		group->remove( this );
	}
}

//-------------------------------------------------------------------------------------------------
Real Object::getCarrierDeckHeight() const
{
	Object *producer = TheGameLogic->findObjectByID( getProducerID() );
	if( producer )
	{
		// Find a parking place behavior.
		for( BehaviorModule** i = producer->getBehaviorModules(); *i; ++i )
		{
			ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
			if( pp )
			{
				return pp->getLandingDeckHeightOffset();
			}
		}
	}
	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
CountermeasuresBehaviorInterface* Object::getCountermeasuresBehaviorInterface()
{
	for( BehaviorModule** i = getBehaviorModules(); *i; ++i )
	{
		CountermeasuresBehaviorInterface* cbi = (*i)->getCountermeasuresBehaviorInterface();
		if( cbi )
		{
			return cbi;
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const CountermeasuresBehaviorInterface* Object::getCountermeasuresBehaviorInterface() const
{
	for( BehaviorModule** i = getBehaviorModules(); *i; ++i )
	{
		const CountermeasuresBehaviorInterface* cbi = (*i)->getCountermeasuresBehaviorInterface();
		if( cbi )
		{
			return cbi;
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool Object::hasCountermeasures() const
{
	const CountermeasuresBehaviorInterface* cbi = getCountermeasuresBehaviorInterface();
	if( cbi && cbi->isActive() )
	{
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void Object::reportMissileForCountermeasures( Object *missile )
{
	for( BehaviorModule** i = getBehaviorModules(); *i; ++i )
	{
		CountermeasuresBehaviorInterface* cbi = (*i)->getCountermeasuresBehaviorInterface();
		if( cbi )
		{
			cbi->reportMissileForCountermeasures( missile );
		}
	}
}

//-------------------------------------------------------------------------------------------------
ObjectID Object::calculateCountermeasureToDivertTo( const Object& victim )
{
	AIUpdateInterface *ai = getAI();
	if( ai )
	{
		for( BehaviorModule** i = victim.getBehaviorModules(); *i; ++i )
		{
			CountermeasuresBehaviorInterface* cbi = (*i)->getCountermeasuresBehaviorInterface();
			if( cbi )
			{
				ObjectID decoyID = cbi->calculateCountermeasureToDivertTo( victim );
				return decoyID;
			}
		}
	}
	return INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool Object::isDisguised() const
{
	if ( const RA3SpecialDisguiseUpdate *d = RA3SpecialDisguiseUpdate::of( this ) )
		return d->isDisguised();
	if ( const StealthUpdate *s = getStealth() )
		return s->isDisguised();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
const ThingTemplate *Object::getDisguisedTemplate() const
{
	if ( const RA3SpecialDisguiseUpdate *d = RA3SpecialDisguiseUpdate::of( this ) )
		return d->getDisguisedTemplate();
	if ( StealthUpdate *s = getStealth() )
		return s->getDisguisedTemplate();
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Int Object::getDisguisedPlayerIndex() const
{
	if ( const RA3SpecialDisguiseUpdate *d = RA3SpecialDisguiseUpdate::of( this ) )
		return d->getDisguisedPlayerIndex();
	if ( const StealthUpdate *s = getStealth() )
		return s->getDisguisedPlayerIndex();
	return -1;
}
