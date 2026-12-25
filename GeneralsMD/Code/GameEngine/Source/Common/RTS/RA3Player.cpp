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

// FILE: RA3Player.cpp
// Desc: Red Alert 3's player (RA3Player.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/ActionManager.h"
#include "Common/BuildAssistant.h"
#include "Common/CRCDebug.h"
#include "Common/DisabledTypes.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MiscAudio.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"
#include <algorithm>
#include "Common/PlayerTemplate.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/Radar.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/TunnelTracker.h"
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "Common/BitFlagsIO.h"
#include "Common/SpecialPower.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "Common/LogicSwitch.h"	// (XSD fixes package 1)
#include "Common/SageEnums.h"	// (rules 4, GD-1) the current game's tables
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, GD-1)
#include "GameClient/RA3ObjectScripts.h"	// (rules 4, result-A package 3 D: OnPowerOutage / OnPowerRestore)
#include "GameLogic/AIPlayer.h"
#include "GameLogic/SkirmishAI.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Object.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/Squad.h"
#include "GameLogic/RankInfo.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Module/RA3AutoDepositUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/BattlePlanUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/RA3GlobalSettings1C.h"
#include <cmath>
#include <vector>

Int RA3Player::s_ra3NoCheat = 0;	// (rules 4, E259 12-14, AI_CHEAT_ALLINCOME)

//=============================================================================
RA3Player::RA3Player( Int playerIndex ) : Player( playerIndex ), m_ra3PlayerTechManager( nullptr ), m_ra3RedAlertManager( nullptr )
{
	init( nullptr );
}

//=============================================================================
RA3Player::~RA3Player()
{
	delete m_ra3PlayerTechManager;
	m_ra3PlayerTechManager = nullptr;
	delete m_ra3RedAlertManager;
	m_ra3RedAlertManager = nullptr;
}

//=============================================================================
void RA3Player::resetExtension()
{
	m_ra3RadarFrozen = 0;
	m_ra3IncomeMultiplier = 1.0f;
	m_ra3RadarJams.clear();
	m_ra3RadarHacked = 0;
	m_radarProducers.clear();
	m_ra3ScanTime = 0;
	m_ra3NoSpotsSince = 0;
	m_ra3ShareResources = FALSE;
	m_ra3HandicapPercent = 0;
	m_ra3EnergyDisablers.clear();
	m_ra3Fraction = 0.0f;

	if (!m_ra3PlayerTechManager)
		m_ra3PlayerTechManager = NEW RA3PlayerTechManager(this);
	if (!m_ra3RedAlertManager)
		m_ra3RedAlertManager = NEW RA3RedAlertManager(this);
}

//=============================================================================
void RA3Player::initManagers( const PlayerTemplate *pt )
{
	const RA3PlayerTemplate *ra3Pt = nullptr;
	if (pt && TheRA3PlayerTemplateStore)
	{
		ra3Pt = TheRA3PlayerTemplateStore->findByName(pt->getName());
		if (!ra3Pt)
			ra3Pt = TheRA3PlayerTemplateStore->findBySide(pt->getSide());
	}
	if (m_ra3RedAlertManager)
		m_ra3RedAlertManager->init(ra3Pt ? ra3Pt->getRedAlertTemplate() : nullptr);
	if (m_ra3PlayerTechManager)
		m_ra3PlayerTechManager->init(ra3Pt);
}

//=============================================================================
/** (859D50, E1) the engine's AI, the scripts of the map's teams it holds (+12), the skirmish AI, the scripts of his own teams, then his red
	* alert and ranks. No advice for a score screen, no retaliation option there. (OpenCNC: the income a minute is our client's.)
	* GGC_RA3_PLAYER_INIT_OLD=1: both AIs, all the teams, the advice, the option, as before */
void RA3Player::update()
{
	const Bool original = startsAsOriginal();
	if (m_ai)
	{
		m_ai->update();
		if (original)
			updateTeams( SCRIPTS_TEAMS );
	}
	if (m_skirmishAI)
		m_skirmishAI->update();
	updateTeams( original && m_ai ? OWN_TEAMS : ALL_TEAMS );
	if (!original)
	{
		getAcademyStats()->update();
		postRetaliationMode();
	}
	m_money.updateIncomeBucket();

	if (m_ra3PlayerTechManager)
		m_ra3PlayerTechManager->update();
	RA3ParkingPlaceBehavior::wearAircraftWithoutSpots( this, m_ra3NoSpotsSince );
	// (4C6E2E, 4B0F35) the radar's records whose last frame is past go
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3RadarHacked != 0 && m_ra3RadarHacked < now)
		m_ra3RadarHacked = 0;
	if (!m_ra3RadarJams.empty())
	{
		const Bool had = hasRadar();
		m_ra3RadarJams.erase(std::remove_if(m_ra3RadarJams.begin(), m_ra3RadarJams.end(),
			[now](const RadarJam &j) { return j.until < now; }), m_ra3RadarJams.end());
		ra3RadarEdge(had);
	}
}

//=============================================================================
AIPlayer *RA3Player::createAI( Bool skirmish )
{
	return SkirmishAI::createEngineAI( this, skirmish );
}

//=============================================================================
Team *RA3Player::getScriptTeam() const
{
	AsciiString name( "team" );
	name.concat( m_playerName );
	return TheTeamFactory->findTeam( name );
}

//=============================================================================
/** (854EF0, E1 + E2: 854F94, 854FDC) a computer player has two: "team<Name>" is the map scripts', and the one its new things
	* join and its skirmish AI recruits from is a second, "defaultSkirmishTeam<Name>". GGC_RA3_AI_TEAM_OLD=1: the one, as before */
void RA3Player::setDefaultTeam()
{
	Team *scripts = getScriptTeam();
	DEBUG_ASSERTCRASH(scripts, ("no team"));
	if (scripts)
	{
		m_defaultTeam = scripts;
		scripts->setActive();
	}
	if (m_ai == nullptr || !RA3AI::skirmishTeamOn())
		return;
	AsciiString name( "defaultSkirmishTeam" );
	name.concat( m_playerName );
	if (TheTeamFactory->findTeamPrototype( name ) == nullptr)
	{
		Dict none;
		TheTeamFactory->initTeam( name, KEYNAME( getPlayerNameKey() ), TRUE, &none );	// (a skirmish player's m_playerName is its template's)
	}
	if (Team *own = TheTeamFactory->findTeam( name ))
	{
		m_defaultTeam = own;
		own->setActive();
	}
}

//=============================================================================
SkirmishAI *RA3Player::createSkirmishAI()
{
	return SkirmishAI::create( this );
}

//=============================================================================
Bool RA3Player::staysDead() const
{
	return RA3Scripts::killedForGood();
}

//=============================================================================
void RA3Player::onObjectCaptured( Object *obj )
{
	if (RA3AutoDepositUpdate *radu = RA3AutoDepositUpdate::of(obj))
		radu->awardInitialCaptureBonus( this );
}

//=============================================================================
void RA3Player::onObjectBuilt( Object *obj, Bool byProducer )
{
	if (RA3Scripts::hasRA3Scripts() && (byProducer || (TheGameLogic && TheGameLogic->getFrame() >= 1)))
		RA3Scripts::notifyObjectBuilt(this, obj);
}

//=============================================================================
Bool RA3Player::allowedToBuild( const ThingTemplate *tmplate ) const
{
	if (!Player::allowedToBuild( tmplate ))
		return FALSE;
	return !RA3Scripts::hasRA3Scripts() || RA3Scripts::isBuildingAllowedForPlayer(this, tmplate);
}

//=============================================================================
// OpenCNC (Red Alert 3, R6.7): a kill gives no rank points, it adds to the threat of both sides (what the object cost,
// times KillThreatMultiplier for the killer, DeathThreatMultiplier for the loser): the fights make the rank points
// come faster
Bool RA3Player::addSkillPointsForKill( const Object *killer, const Object *victim )
{
	if (!killer || !victim)
		return false;
	// srj sez: per dustin, no experience (et al) for killing things under construction.
	if (victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return false;
	if (m_ra3RedAlertManager)
		m_ra3RedAlertManager->onUnitKilled(victim->getControllingPlayer(), (Real)victim->getTemplate()->friend_getBuildCost());
	return false;
}

//=============================================================================
Bool RA3Player::hasPrerequisitesFor( const ThingTemplate *tmplate ) const
{
	const RA3GameDependency *dep = RA3GameDependency::findForTemplate(tmplate);
	return dep == nullptr || dep->evaluateForPlayer(this);
}

//=============================================================================
void RA3Player::onUpgradeRemoved()
{
	if (RA3WeaponSet::ra3NativeWeaponSlotsOn())
	{
		for (PlayerTeamList::iterator it = m_playerTeamPrototypes.begin(); it != m_playerTeamPrototypes.end(); ++it)
		{
			for (DLINK_ITERATOR<Team> iter = (*it)->iterate_TeamInstanceList(); !iter.done(); iter.advance())
			{
				Team *team = iter.cur();
				if (!team)
					continue;
				for (DLINK_ITERATOR<Object> iterObj = team->iterate_TeamMemberList(); !iterObj.done(); iterObj.advance())
				{
					if (Object *obj = iterObj.cur())
						RA3ObjectExtension::refreshNativeWeaponSet(obj);
				}
			}
		}
	}
}

//=============================================================================
Bool RA3Player::hasRadar() const
{
	// (845B10, E1) one who looks on (+262) or is out (+4668) always has it
	if (radarProducersOn() && (m_observer || m_isPlayerDead))
		return TRUE;
	// OpenCNC (Red Alert 3, R6.9 (2)): a spy froze it
	return m_ra3RadarFrozen <= 0 && !ra3RadarJammed() && hasRadarSource();
}

//=============================================================================
/** (845B10, 4DBF50; 49EC97, 4BB11B) a jam with a negative radius: no radar at all; the computer's players always have one */
Bool RA3Player::ra3RadarJammed() const
{
	if (m_ra3RadarJams.empty() || getPlayerType() == PLAYER_COMPUTER)
		return FALSE;
	for (const RadarJam &j : m_ra3RadarJams)
		if (j.radius < 0.0f)
			return TRUE;
	return FALSE;
}

//=============================================================================
UnsignedInt RA3Player::ra3RadarJamSeconds() const
{
	// (not while he would have none anyway: 845B10 looks at the jams last)
	if (!ra3RadarJammed() || m_ra3RadarFrozen > 0 || !hasRadarSource())
		return 0;
	const UnsignedInt now = TheGameLogic->getFrame(), until = m_ra3RadarJams.front().until;
	return until > now ? (until - now + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND : 0;
}

//=============================================================================
void RA3Player::ra3RadarEdge(Bool had)
{
	const Bool has = hasRadar();
	if (had == has || !okToPlayRadarEdgeSound())
		return;
	AudioEventRTS sound = has ? TheAudio->getMiscAudio()->m_radarOnlineSound : TheAudio->getMiscAudio()->m_radarOfflineSound;
	sound.setPlayerIndex(getPlayerIndex());
	TheAudio->addAudioEvent(&sound);
}

//=============================================================================
/// (839170 with 12; 4A284D) whether p is an enemy of from's, or neutral to him
static Bool radarVictim(const Player *from, Player *p)
{
	return p != nullptr && p != from && p->getDefaultTeam() != nullptr && from->getRelationship(p->getDefaultTeam()) != ALLIES;
}

void RA3Player::jamRA3Radar(const Player *from, UnsignedInt until, const Coord3D &at, Real radius)
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (Player *p = ThePlayerList->getNthPlayer(i); radarVictim(from, p))
		{
			RA3Player *v = RA3Player::of(p);
			const Bool had = v->hasRadar();
			v->m_ra3RadarJams.push_back(RadarJam{ until, at.x, at.y, radius });
			v->ra3RadarEdge(had);
		}
}

void RA3Player::hackRA3Radar(const Player *from, UnsignedInt until)
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (Player *p = ThePlayerList->getNthPlayer(i); radarVictim(from, p))
			RA3Player::of(p)->m_ra3RadarHacked = (std::max)(RA3Player::of(p)->m_ra3RadarHacked, until);
}

//=============================================================================
Bool RA3Player::hasRA3Tech(const RA3PlayerTech *tech) const
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->hasTech(tech) : FALSE;
}

Bool RA3Player::hasRA3UpgradeComplete(const RA3UpgradeTemplate *upgradeTemplate) const
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->hasUpgradeComplete(upgradeTemplate) : FALSE;
}

Bool RA3Player::hasRA3UpgradeInProduction(const RA3UpgradeTemplate *upgradeTemplate) const
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->hasUpgradeInProduction(upgradeTemplate) : FALSE;
}

void RA3Player::addRA3Upgrade(const RA3UpgradeTemplate *upgradeTemplate, RA3UpgradeStatusType status)
{
	if (m_ra3PlayerTechManager)
		m_ra3PlayerTechManager->addUpgrade(upgradeTemplate, status);
}

void RA3Player::removeRA3Upgrade(const RA3UpgradeTemplate *upgradeTemplate)
{
	if (m_ra3PlayerTechManager)
		m_ra3PlayerTechManager->removeUpgrade(upgradeTemplate);
}

Real RA3Player::getRA3Threat() const
{
	return m_ra3RedAlertManager ? m_ra3RedAlertManager->getThreat() : 0.0f;
}

Int RA3Player::getRA3ThreatLevel() const
{
	return m_ra3RedAlertManager ? m_ra3RedAlertManager->getThreatLevel() : 0;
}

void RA3Player::addRA3Threat(Real amount)
{
	if (m_ra3RedAlertManager)
		m_ra3RedAlertManager->addThreat(amount);
}

void RA3Player::setRA3Threat(Real threat)
{
	if (m_ra3RedAlertManager)
		m_ra3RedAlertManager->setThreat(threat);
}

ObjectID RA3Player::getRA3SpellBook() const
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->getSpellBookID() : INVALID_ID;
}

void RA3Player::setRA3SpellBook(ObjectID id)
{
	if (m_ra3PlayerTechManager)
		m_ra3PlayerTechManager->setSpellBookID(id);
}

Real RA3Player::getRA3ThreatModifier(Int attribute) const
{
	return m_ra3RedAlertManager ? m_ra3RedAlertManager->getThreatModifier(attribute) : 1.0f;
}

Real RA3Player::getRA3RedAlertModifier(Int attribute) const
{
	return m_ra3RedAlertManager ? m_ra3RedAlertManager->getRedAlertModifier(attribute) : 1.0f;
}

Real RA3Player::getRA3ProductionCostScale() const
{
	return m_ra3RedAlertManager ? m_ra3RedAlertManager->getProductionCostScale() : 1.0f;
}

void RA3Player::activateRA3RedAlert()
{
	if (m_ra3RedAlertManager)
		m_ra3RedAlertManager->activateRedAlert();
}

Bool RA3Player::isRA3RedAlert() const
{
	return m_ra3RedAlertManager ? m_ra3RedAlertManager->isRedAlertActive() : FALSE;
}

void RA3Player::ra3StorePush(const AsciiString &name)
{
	if (m_ra3PlayerTechManager)
		m_ra3PlayerTechManager->storePush(name);
}

UnsignedInt RA3Player::ra3StoreCount() const
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->storeCount() : 0u;
}

AsciiString RA3Player::ra3StorePop()
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->storePop() : AsciiString::TheEmptyString;
}

Real RA3Player::getRA3ProductionBonus(Int which) const
{
	return m_ra3PlayerTechManager ? m_ra3PlayerTechManager->getProductionBonus(which) : 0.0f;
}

//=============================================================================
/** OpenCNC (rules 4, GD-1): see the header */
Bool RA3Player::ra3DepHasObjOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DEP_HASOBJ_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//=============================================================================
/** OpenCNC (rules 4, GD-1): see the header */
Bool RA3Player::ra3DepCounts( const Object *obj )
{
	// the bit and the statuses' indices once for each game's tables (Sage::KindOfNames / ObjectStatusNames: the current game's)
	static const Sage::EnumName *s_kinds = nullptr;
	static const Sage::EnumName *s_statuses = nullptr;
	static Int s_activateAfterUnpack = -1, s_unpacking = -1, s_userPoweredDown = -1, s_notInWorld = -1, s_userParalyzed = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_activateAfterUnpack = RA3GameObjectTemplate::kindOfBit("ACTIVATE_AFTER_UNPACK");
	}
	if (s_statuses != Sage::ObjectStatusNames)
	{
		s_statuses = Sage::ObjectStatusNames;
		s_unpacking = RA3WeaponStatuses::statusIndex("UNPACKING");
		s_userPoweredDown = RA3WeaponStatuses::statusIndex("USER_POWERED_DOWN");
		s_notInWorld = RA3WeaponStatuses::statusIndex("NOT_IN_WORLD");
		s_userParalyzed = RA3WeaponStatuses::statusIndex("USER_PARALYZED");
	}
	if (obj->isEffectivelyDead())
		return FALSE;
	const Bool unpacking = RA3WeaponStatuses::isOn(obj, s_unpacking);
	if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) && !unpacking)
		return FALSE;
	if (RA3WeaponStatuses::isOn(obj, s_userPoweredDown))
		return FALSE;
	if (unpacking && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(s_activateAfterUnpack))
		return FALSE;
	if (RA3WeaponStatuses::isOn(obj, s_notInWorld))
		return FALSE;
	if (obj->isDisabledByType(DISABLED_EMP))
		return FALSE;
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) a frozen one (type 1, 145) not either
	if (RA3WeaponStatuses::isOn(obj, s_userParalyzed) || obj->isDisabledByType(DISABLED_PARALYZED) ||
		(obj->isDisabledByType(DISABLED_SUBDUED) && RA3ObjectExtension::freezeTypeOn()))
		return FALSE;
	return TRUE;
}

struct Ra3DepCountArgs
{
	Int n;
	const ThingTemplate* const *things;
	Int *counts;
};

static void ra3DepCountOne( Object *obj, void *userData )
{
	Ra3DepCountArgs *a = (Ra3DepCountArgs *)userData;
	Bool tested = FALSE, counts = FALSE;
	for (Int i = 0; i < a->n; ++i)
	{
		if (!a->things[i] || !obj->getTemplate()->isEquivalentTo(a->things[i]))
			continue;
		if (!tested)
		{
			counts = RA3Player::ra3DepCounts(obj);
			tested = TRUE;
		}
		if (counts)
			a->counts[i] += 1;
	}
}

/** OpenCNC (rules 4, GD-1): see the header */
void RA3Player::ra3DepCountObjects( Int numTmplates, const ThingTemplate* const * things, Int *counts, Bool oldIgnoreDead, Bool oldIgnoreUnderConstruction ) const
{
	if (!ra3DepHasObjOn())
	{
		countObjectsByThingTemplate(numTmplates, things, oldIgnoreDead, counts, oldIgnoreUnderConstruction);
		return;
	}
	for (Int i = 0; i < numTmplates; ++i)
		counts[i] = 0;
	Ra3DepCountArgs a = { numTmplates, things, counts };
	iterateObjects(ra3DepCountOne, &a);
}

namespace
{
  // ------------------------------------------------------------------------------------------------
  // For countExisting
  struct TypeCountData
  {
    UnsignedInt count;
    const ThingTemplate *type;
    NameKeyType linkKey;
    Bool        checkProductionInterface;
    Bool        checkRA3Construction;	// (XSD fixes package 1, M-01) the construction yards' queues too
  };
}

// ------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-01): the data's MaxSimultaneousOfType (ThingTemplate::
/// getRA3MaxSimultaneousOfType: the commandos, the superweapons, the Japanese superweapons' cores, 1 each) limits what a
/// player starts, under rules 4 only (RA3Pathfinder::ra3Rules4Game, Red Alert 3 mode); GGC_RA3_MAXSIMUL_OLD=1: no limit, as
/// before. STAND-IN until IDA R34-11: each template counts by itself (a core and its building not together); what is in a
/// factory's queue and in a construction yard's (being built, or built and not yet put down) counts
static Bool ra3MaxSimultaneousNew()
{
	if ( !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAXSIMUL_OLD");
	return !( old != nullptr && old[0] == '1' );
}

// ------------------------------------------------------------------------------------------------
/** Count all the units of a given type that exist or are in any production queues for a player */
// ------------------------------------------------------------------------------------------------
static void countExisting( Object *obj, void *userData )
{
  // Don't care about dead objects
  if ( obj->isEffectivelyDead() )
    return;

  TypeCountData *typeCountData = (TypeCountData *)userData;

  // Compare templates
  if ( ( typeCountData->type && typeCountData->type->isEquivalentTo( obj->getTemplate() ) ) ||
       ( typeCountData->linkKey != NAMEKEY_INVALID && obj->getTemplate() != nullptr && typeCountData->linkKey == obj->getTemplate()->getMaxSimultaneousLinkKey() ) )
  {
    typeCountData->count++;
  }

  // Also consider objects that have a production update interface
  if ( typeCountData->checkProductionInterface )
  {
    ProductionUpdateInterface *pui = ProductionUpdate::getProductionUpdateInterfaceFromObject( obj );
    if( pui )
    {
      // add the count of this type that are in the queue
      typeCountData->count += pui->countUnitTypeInQueue( typeCountData->type );
    }
  }

  // OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-01) a structure in a construction yard's queue, being built or
  // built and waiting to be put down, counts as one (RA3ConstructionQueue; STAND-IN until IDA R34-11)
  if ( typeCountData->checkRA3Construction )
  {
    const RA3ConstructionQueue *cq = RA3ConstructionQueue::of( obj );
    for ( Int i = 0; cq != nullptr && i < cq->queueCount(); ++i )
    {
      const ThingTemplate *what = cq->queueWhat( i );
      if ( what != nullptr && typeCountData->type->isEquivalentTo( what ) )
        typeCountData->count++;
    }
  }
}

//=============================================================================
// Make sure that building another of this unit/structure/object won't exceed MaxSimultaneousOfType()
Bool RA3Player::canBuildMoreOfType( const ThingTemplate *whatToBuild ) const
{
  // make sure we're not maxed out for this type of unit.
  UnsignedInt maxSimultaneousOfType = whatToBuild->getMaxSimultaneousOfType();
  // OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-01): the data's own limit (ra3MaxSimultaneousNew)
  const Bool ra3Max = RA3GameObjectTemplate::of(whatToBuild).getMaxSimultaneousOfType() != 0 && ra3MaxSimultaneousNew();
  if ( ra3Max )
    maxSimultaneousOfType = RA3GameObjectTemplate::of(whatToBuild).getMaxSimultaneousOfType();
  if (maxSimultaneousOfType != 0)
  {

    TypeCountData typeCountData;
    typeCountData.count = 0;
    typeCountData.type = whatToBuild;
    typeCountData.linkKey = whatToBuild->getMaxSimultaneousLinkKey();
    // Assumption: Things with a KINDOF_STRUCTURE flag can never be built from
    // a factory (ProductionUpdateInterface), because the building can't move
    // out of the factory. When we do our Starcraft port and have flying Terran
    // buildings, we'll have to change this ;-)
    // Remember: To ASSUME makes an ASS out of U and ME.
    typeCountData.checkProductionInterface = !whatToBuild->isKindOf( KINDOF_STRUCTURE );
    typeCountData.checkRA3Construction = ra3Max && whatToBuild->isKindOf( KINDOF_STRUCTURE );	// (XSD fixes package 1, M-01)

    iterateObjects( countExisting, &typeCountData );
    if( typeCountData.count >= maxSimultaneousOfType )
      return false;
  }
  return true;
}

//-------------------------------------------------------------------------------------------------
//------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, result-A package 3 D) GGC_RA3_POWERED_KIND_OLD=1: not (doPowerDisable as before)
static Bool ra3PoweredKindOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_POWERED_KIND_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

static Bool ra3UnpackLowPowerOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNPACK_LOWPOWER_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

Real RA3Player::ra3PowerRate() const
{
	Real ratio = 1.0f;
	if( m_energy.isShutOff() || TheGameLogic->getFrame() < m_energy.getPowerSabotagedTillFrame() )
		ratio = 0.0f;
	else if( m_energy.getConsumption() != 0 )
	{
		ratio = INT_TO_REAL( m_energy.getProduction() ) / INT_TO_REAL( m_energy.getConsumption() );
		if( ratio > 1.0f )
			ratio = 1.0f;
	}
	Real rate = 1.0f - ( 1.0f - ratio ) * TheGlobalData->m_LowEnergyPenaltyModifier;
	if( rate <= TheGlobalData->m_MinLowEnergyProductionSpeed )
		rate = TheGlobalData->m_MinLowEnergyProductionSpeed;
	if( ratio < 1.0f && TheGlobalData->m_MaxLowEnergyProductionSpeed <= rate )
		rate = TheGlobalData->m_MaxLowEnergyProductionSpeed;
	if( rate <= 0.0f )
		return 0.01f;
	return rate;
}

/// OpenCNC (rules 4, result-A package 3 D; KO-3 / R41B-8: mc40.c 841E40, E1 + E2) the low-power callback for one object, its player
/// low on power or not: (1) one its player switched off (Red Alert 3's status 107 USER_POWERED_DOWN; nothing of the data or the
/// commands sets it) is left alone; (2) POWERED: disabled UNDERPOWERED (7C2E60 = 7AE860(6, FOREVER); Object::setDisabledUntil
/// lifts it again for status 200) and the object scripts' OnPowerOutage (Lua event 19: the table at 558E00's order, E2), or
/// enabled (745A50(6)) and OnPowerRestore (20) unless EMP'd; (3) else POWERED_POWERS_ONLY (166: the two airfields) keeps "low"
/// (the original's object byte +0x300, its reader E0: RA3WeaponStatuses::setRA3PowersOnlyLow, kept only); (4) (Phase 1B-3,
/// GGC_RA3_UNPACK_LOWPOWER_OLD) ACTIVATE_AFTER_UNPACK (149) recomputes an unpack in progress by the player's power (6F6E80 / 6F6F20 / 83B0C0).
static void ra3PowerDisable( Object *obj, Bool low )
{
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_powersOnly = -1;
	static Int s_activateAfterUnpack = -1;
	if( s_kinds != Sage::KindOfNames )
	{
		s_kinds = Sage::KindOfNames;
		s_powersOnly = RA3GameObjectTemplate::kindOfBit( "POWERED_POWERS_ONLY" );
		s_activateAfterUnpack = RA3GameObjectTemplate::kindOfBit( "ACTIVATE_AFTER_UNPACK" );
	}
	if( !RA3WeaponStatuses::isOn( obj, "USER_POWERED_DOWN" ) )
	{
		if( obj->isKindOf( KINDOF_POWERED ) )
		{
			if( low )
			{
				obj->setDisabled( DISABLED_UNDERPOWERED );
				if( TheGlobalData->m_ra3Only )
					RA3ObjectScripts::powerChanged( obj, FALSE );
			}
			else
			{
				obj->clearDisabled( DISABLED_UNDERPOWERED );
				if( TheGlobalData->m_ra3Only && !obj->isDisabledByType( DISABLED_EMP ) )
					RA3ObjectScripts::powerChanged( obj, TRUE );
			}
		}
		else if( RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( s_powersOnly ) )
			RA3WeaponStatuses::setRA3PowersOnlyLow( obj, low );
	}
	if( ra3UnpackLowPowerOn() && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( s_activateAfterUnpack ) )
		if( RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of( obj ) )
			u->ra3RecomputeForPower();
}

/// (0x850350, 0x7C2E80, E1) off: status 107, disabled as without power, the object scripts' OnPowerOutage; on again: the other way
/// round, and OnPowerRestored unless an EMP holds it. Not here: the announcement of its owner (its EvaEventArray's types 28 / 29)
void RA3Player::switchPowerOf( Object *building )
{
	const Bool off = !RA3WeaponStatuses::isOn( building, "USER_POWERED_DOWN" );
	RA3WeaponStatuses::set( building, "USER_POWERED_DOWN", off );
	if( off )
		building->setDisabled( DISABLED_UNDERPOWERED );
	else
		building->clearDisabled( DISABLED_UNDERPOWERED );
	if( off || !building->isDisabledByType( DISABLED_EMP ) )
		RA3ObjectScripts::powerChanged( building, !off );
}

static void ra3DoPowerDisable( Object *obj, void *userData )
{
	if( obj )
		ra3PowerDisable( obj, *((Bool*)userData) );
}

/// (GGC_RA3_POWERED_KIND_OLD=1) without the original's order
static void ra3PlainPowerDisable( Object *obj, void *userData )
{
	if( obj == nullptr || !obj->isKindOf( KINDOF_POWERED ) )
		return;
	if( *((Bool*)userData) )
		obj->setDisabled( DISABLED_UNDERPOWERED );
	else
		obj->clearDisabled( DISABLED_UNDERPOWERED );
}

/// OpenCNC (rules 4, result-A package 3 D) as the original's callback (ra3PowerDisable); GGC_RA3_POWERED_KIND_OLD=1: as before
ObjectIterateFunc RA3Player::getPowerDisableFunc() const
{
	return ra3PoweredKindOn() ? ra3DoPowerDisable : ra3PlainPowerDisable;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-02): the player's template says a power outage leaves the radar on
/// (PowerOutageTurnsOffRadar false: RA3PowerOutageKeepsRadar, the three factions'), under rules 4 only
/// (RA3Pathfinder::ra3Rules4Game, Red Alert 3 mode); GGC_RA3_OUTAGE_RADAR_OLD=1: the outage turns it off, as before
static Bool ra3OutageKeepsRadar( const Player *player )
{
	const RA3PlayerTechManager *ptm = RA3Player::techManagerOf( player );
	const RA3PlayerTemplate *pt = ptm ? ptm->getPlayerTemplate() : nullptr;
	if ( pt == nullptr || !pt->isPowerOutageKeepsRadar() || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_OUTAGE_RADAR_OLD");
	return !( old != nullptr && old[0] == '1' );
}

Bool RA3Player::powerOutageStopsRadar() const
{
	return !ra3OutageKeepsRadar( this );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E219 12-08, 10'-d POWERDOWN_ALL: R47T-14, t47t f9307 / 9639 / 9957 / 10384: 992 / 994 / 996 UNDERPOWERED in one
/// frame, caller 7C2E6F, E3; r44_result_B LUA-9: 845320(player, low) first calls 841E40 on each object of its group 15, then looks at its
/// low byte's flip, E1) RA3WeaponStatuses' notify tail (7C4400: not disabled, its player low, no status 200) as 845320(player, 1): the
/// low-power callback (doPowerDisable: 841E40, ra3PowerDisable) on each of the player's objects; the flip's part (EVA, radar) not: the
/// player was low already. The group 15 is the data's UNITS_AND_STRUCTURES, by the objects' IDs (844D10, E1). Red Alert 3, rules 4 only (else nothing:
/// Generals' and rules 3's players never call it)
void RA3Player::ra3PowerDownAll()
{
	if( !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return;
	Bool low = TRUE;
	forUnitsAndBuildings( getPowerDisableFunc(), &low );
}

//-------------------------------------------------------------------------------------------------
void RA3Player::addEnergyDisabler( UnsignedInt id )
{
	if( id != 0 )
		m_ra3EnergyDisablers.push_back( id );
	m_energy.setShutOff( !m_ra3EnergyDisablers.empty() );
	onPowerBrownOutChange( TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3Player::removeEnergyDisabler( UnsignedInt id )
{
	for( size_t i = 0; i < m_ra3EnergyDisablers.size(); ++i )
	{
		if( m_ra3EnergyDisablers[i] == id )
		{
			m_ra3EnergyDisablers.erase( m_ra3EnergyDisablers.begin() + i );
			break;
		}
	}
	m_energy.setShutOff( !m_ra3EnergyDisablers.empty() );
	onPowerBrownOutChange( !m_energy.hasSufficientPower() );
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings SharedMoneyTransactionCategories, 0x8493A0 / 0x841590, E1 + E2)
	* When ResourceSettings sharing is active on the receiving player and `category` is in SharedMoneyTransactionCategories
	* (HARVESTER = 2, AUTO_DEPOSIT = 4), collects allied players who also have ShareResources enabled. For N > 0 sharing allies:
	*   allyShare = floor(amount / (N + 1)), ownShare = fmod(amount, N + 1) + allyShare. */
// ------------------------------------------------------------------------------------------------
void RA3Player::depositRA3Category(UnsignedInt amountToDeposit, Int category, Bool playSound, Bool trackIncome)
{
	if (!RA3GlobalSettings1C::globalSettings1COn() || !ThePlayerList)
	{
		m_money.deposit(amountToDeposit, playSound, trackIncome);
		return;
	}
	amountToDeposit = cheatScaled(amountToDeposit);
	if (amountToDeposit == 0)
		return;
	const NoCheatScope noCheat;
	if (isRA3ShareResources() && RA3GlobalSettings1C::isSharedMoneyCategory(category))
	{
		std::vector<Player *> allies;
		const Int count = ThePlayerList->getPlayerCount();
		for (Int i = 0; i < count; ++i)
		{
			RA3Player *other = RA3Player::of(ThePlayerList->getNthPlayer(i));
			if (!other || other == this || !other->isRA3ShareResources())
				continue;
			if (getRelationship(other->getDefaultTeam()) == ALLIES)
				allies.push_back(other);
		}
		if (!allies.empty())
		{
			const double denom = (double)(allies.size() + 1u);
			const double allyShareF = std::floor((double)amountToDeposit / denom);
			const UnsignedInt ownAmount = (UnsignedInt)(std::fmod((double)amountToDeposit, denom) + allyShareF);
			const UnsignedInt allyAmount = (UnsignedInt)allyShareF;
			if (ownAmount > 0)
				m_money.deposit(ownAmount, playSound, trackIncome);
			if (allyAmount > 0)
			{
				for (Player *ally : allies)
					ally->getMoney()->deposit(allyAmount, playSound, trackIncome);
			}
			return;
		}
	}
	m_money.deposit(amountToDeposit, playSound, trackIncome);
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E234 12-12, the third cycle's P1 REFINE_STEP: R50C-4, 8493A0 E1: the amount x its type's rate plus the money's
	* +16, floor paid, the rest kept as +16) the whole of an amount with the fraction kept from before; the new fraction kept. Only the
	* refinery's step payment (SupplyCenterDockUpdate::ra3PayStep) calls it: with the rate 1 the fraction stays 0 */
// ------------------------------------------------------------------------------------------------
UnsignedInt RA3Player::ra3Whole( Real amount )
{
	const Real v = amount + m_ra3Fraction;
	if( v <= 0.0f )
	{
		m_ra3Fraction = v < 0.0f ? 0.0f : v;
		return 0;
	}
	const Real whole = floorf( v );
	m_ra3Fraction = v - whole;
	return (UnsignedInt)whole;
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 AI_CHEAT_ALLINCOME: R51-57 = R51E-44 / -45 / -47, 841250-84131E, E2: `cmp edi,2`
	* adds the protocols for the harvesters; [player+0x90]+0x8B0 (the skirmish AI's difficulty table, 886010) and the type not 1 / 0x14 /
	* 7 -> mulss) a Red Alert 3 game of rules 4 with GGC_RA3_AI_CHEAT_ALLINCOME_OLD unset: a deposit to a player's own money (not under a
	* NoCheatScope) is that x the player's AI cheat (Player::getRA3IncomeMultiplier: its personality's ResourceMultiplierCheat; 1 for a
	* human or a passive player: no change), with the fraction kept from before (ra3Whole: 8493A0's +16). The original multiplies selling
	* (5), bounties (6), cancelled builds (9), unpack refunds (15), crates and the rest; ours did the harvesters' only. STAND-IN: ours have no
	* transaction types: the types kept out are the calls NoCheatScope names. =1: as before. GGC_RA3_AI_CHEAT_LOG=1: [aicheat] (prints only) */
// ------------------------------------------------------------------------------------------------
UnsignedInt RA3Player::scaleIncome( UnsignedInt amount )
{
	return RA3Scripts::incomeUnderCap( m_playerIndex, m_money.countMoney(), cheatScaled( amount ) );
}

UnsignedInt RA3Player::cheatScaled( UnsignedInt amount )
{
	if( amount == 0 || s_ra3NoCheat > 0 || TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return amount;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_AI_CHEAT_ALLINCOME_OLD" );
	if( old != nullptr && old[0] == '1' )
		return amount;
	const Real cheat = m_ra3IncomeMultiplier;
	if( cheat == 1.0f )
		return amount;
	const UnsignedInt scaled = ra3Whole( (Real)amount * cheat );
	static const Bool log = getenv( "GGC_RA3_AI_CHEAT_LOG" ) != nullptr && getenv( "GGC_RA3_AI_CHEAT_LOG" )[0] == '1';
	if( log )
		fprintf( stderr, "[aicheat] f%u player %d deposit %u x %.3f -> %u\n", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u,
			(int)m_playerIndex, amount, cheat, scaled );
	return scaled;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3Player::crc( Xfer *xfer )
{
	// what Generals' player has here: no battle plans, no skill nor purchase points
	Bool battlePlans = FALSE;
	xfer->xferBool( &battlePlans );
	Int none = 0;
	xfer->xferInt( &none );
	xfer->xferInt( &none );
	// OpenCNC (R8.2): its AI's and managers' state too
	if( m_ai )
		xfer->xferSnapshot( m_ai );
	if( m_skirmishAI )
		xfer->xferSnapshot( m_skirmishAI );
	if( m_ra3PlayerTechManager )
		xfer->xferSnapshot( m_ra3PlayerTechManager );
	if( m_ra3RedAlertManager )
		xfer->xferSnapshot( m_ra3RedAlertManager );
}

// ------------------------------------------------------------------------------------------------
/** Versions: 9, R6.7: the secret protocols' threat; 10, R6.9: a spy's radar freeze; 11, R6.9 (4): the red alert; 12: OpenCNC
	* (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the store; 13: the shared resources and the handicap; 14: the managers;
	* 15: the money's fraction and the energy disablers (Money's version 3 and Energy's 4 before) */
// ------------------------------------------------------------------------------------------------
void RA3Player::xferExtension( Xfer *xfer, XferVersion version )
{
	if (version >= 18)
		xfer->xferUnsignedInt(&m_ra3NoSpotsSince);
	if (version >= 17)
		xfer->xferUnsignedInt(&m_ra3ScanTime);
	if (version >= 16)
	{
		xfer->xferUnsignedInt(&m_ra3RadarHacked);
		UnsignedShort jams = (UnsignedShort)m_ra3RadarJams.size();
		xfer->xferUnsignedShort(&jams);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3RadarJams.resize(jams);
		for (RadarJam &j : m_ra3RadarJams)
		{
			xfer->xferUnsignedInt(&j.until);
			xfer->xferReal(&j.x);
			xfer->xferReal(&j.y);
			xfer->xferReal(&j.radius);
		}
	}

	if (version >= 15)
	{
		xfer->xferReal(&m_ra3Fraction);
		UnsignedShort count = (UnsignedShort)m_ra3EnergyDisablers.size();
		xfer->xferUnsignedShort(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3EnergyDisablers.resize(count);
		for (UnsignedShort i = 0; i < count; ++i)
			xfer->xferUnsignedInt(&m_ra3EnergyDisablers[i]);
		m_energy.setShutOff(!m_ra3EnergyDisablers.empty());
	}

	if (version >= 14)
	{
		xfer->xferInt(&m_ra3RadarFrozen);
		xfer->xferBool(&m_ra3ShareResources);
		xfer->xferInt(&m_ra3HandicapPercent);
		Bool hasTechMgr = m_ra3PlayerTechManager != nullptr;
		xfer->xferBool(&hasTechMgr);
		if (hasTechMgr && m_ra3PlayerTechManager)
			xfer->xferSnapshot(m_ra3PlayerTechManager);
		Bool hasRedAlertMgr = m_ra3RedAlertManager != nullptr;
		xfer->xferBool(&hasRedAlertMgr);
		if (hasRedAlertMgr && m_ra3RedAlertManager)
			xfer->xferSnapshot(m_ra3RedAlertManager);
	}
	else
	{
		if (version >= 9)
		{
			Real legacyThreat = 0.0f;
			Real legacyCarry = 0.0f;
			ObjectID legacySpellBook = INVALID_ID;
			xfer->xferReal(&legacyThreat);
			xfer->xferReal(&legacyCarry);
			xfer->xferObjectID(&legacySpellBook);
			if (xfer->getXferMode() == XFER_LOAD)
			{
				setRA3Threat(legacyThreat);
				setRA3SpellBook(legacySpellBook);
			}
		}
		if (version >= 10)
			xfer->xferInt(&m_ra3RadarFrozen);
		else
			m_ra3RadarFrozen = 0;
		if (version >= 11)
		{
			UnsignedInt legacyRedAlertFrame = 0;
			xfer->xferUnsignedInt(&legacyRedAlertFrame);
		}
		if (version >= 12)
		{
			UnsignedShort n = 0;
			xfer->xferUnsignedShort(&n);
			for (UnsignedShort k = 0; k < n; ++k)
			{
				AsciiString name;
				xfer->xferAsciiString(&name);
				if (xfer->getXferMode() == XFER_LOAD)
					ra3StorePush(name);
			}
		}
		if (version >= 13)
		{
			xfer->xferBool(&m_ra3ShareResources);
			xfer->xferInt(&m_ra3HandicapPercent);
		}
		else if (xfer->getXferMode() == XFER_LOAD)
		{
			m_ra3ShareResources = FALSE;
			m_ra3HandicapPercent = 0;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** 7183F0 (E1): did it fire lately: one inside it did (6DE180 on each), or the frame its weapons last fired + trunc(G x 15 x its
	* template's HasFiredRecentlyTime) is still to come. STAND-IN: 2 s, the schema's default, for all (no object of the data says another) */
//-------------------------------------------------------------------------------------------------
static Bool ra3FiredLately( const Object *obj )
{
	if (const ContainModuleInterface *contain = obj->getContain())
		if (const ContainedItemsList *items = contain->getContainedItemsList())
			for (const Object *inside : *items)
				if (inside != nullptr && ra3FiredLately( inside ))
					return TRUE;
	UnsignedInt last = 0;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (const Weapon *w = obj->getWeaponInWeaponSlot( (WeaponSlotType)i ))
			last = max( last, w->getLastShotFrame() );
	return last + 2 * LOGICFRAMES_PER_SECOND > TheGameLogic->getFrame();
}

/** 7185B0, 7AC770, 719810, 79E0B0 (E1): a stealthed object is hidden from the player p "&& (p+44 != 1 || !7183F0(object))": a computer
	* player (+44 the PlayerType, E2: 1 goes with +144, the AI) sees one that fired lately; a human does not.
	* GGC_RA3_FIRED_RECENTLY_OLD=1 (and rules 2 / 3): nobody, as before */
Bool RA3Player::seesStealthed( const Object *obj ) const
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_FIRED_RECENTLY_OLD" );
	return getPlayerType() == PLAYER_COMPUTER && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && ra3FiredLately( obj );
}
