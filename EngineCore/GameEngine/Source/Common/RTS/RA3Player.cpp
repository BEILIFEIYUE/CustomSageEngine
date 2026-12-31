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
#include "Common/SageSettings/SageAIDataSettings.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "Common/LogicSwitch.h"	// (XSD fixes package 1)
#include "Common/RA3CampaignData5.h"
#include "Common/RAUChallenge.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageEnums.h"	// (rules 4, GD-1) the current game's tables
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, GD-1)
#include "GameClient/RA3ObjectScripts.h"	// (rules 4, result-A package 3 D: OnPowerOutage / OnPowerRestore)
#include "GameLogic/AIPlayer.h"
#include "GameLogic/SkirmishAI.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3AllySignals.h"
#include "GameClient/RA3Eva.h"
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
	m_allySignals.clear();
	m_nextSignal = 0;
	m_ra3IncomeMultiplier = 1.0f;
	m_ra3RadarJams.clear();
	m_ra3RadarHacked = 0;
	m_radarProducers.clear();
	m_ra3ScanTime = 0;
	m_ra3NoSpotsSince = 0;
	m_aircraftBook = AircraftBook();
	m_ra3ShareResources = FALSE;
	m_ra3HandicapPercent = 0;
	m_ra3EnergyDisablers.clear();
	m_ra3LastingParalysis.clear();
	m_ra3Incomes.clear();
	m_ra3Fraction = 0.0f;
	m_ra3ClosedAreas = 0;
	m_ra3CostBuilt = m_ra3CostDestroyed = 0;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		m_ra3ScoutedPlayers[i] = FALSE;
	if (m_playerIndex >= 0 && m_playerIndex < MAX_PLAYER_COUNT)
		m_ra3ScoutedPlayers[m_playerIndex] = TRUE;

	if (!m_ra3PlayerTechManager)
		m_ra3PlayerTechManager = NEW RA3PlayerTechManager(this);
	if (!m_ra3RedAlertManager)
		m_ra3RedAlertManager = NEW RA3RedAlertManager(this);
}

//=============================================================================
/// 4E4120 with 3 (E1): his own and his allies', but the ones that are closed to him (83C120, his PlayerList's +132).
/// CSE_RA3_ALLY_BUILD_AREA_OLD=1, Command & Conquer 3 and Kane's Wrath: his own only, as before
Bool RA3Player::mayBuildBy( const Player *owner ) const
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_ALLY_BUILD_AREA_OLD" );
	if (!Sage::isRedAlert3Family() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return owner == this;
	return (owner == this || getRelationship( owner->getDefaultTeam() ) == ALLIES) && (m_ra3ClosedAreas & (1u << owner->getPlayerIndex())) == 0;
}

//=============================================================================
void RA3Player::openBuildAreas( UnsignedInt owners, Bool open )
{
	m_ra3ClosedAreas = open ? m_ra3ClosedAreas & ~owners : m_ra3ClosedAreas | owners;
}

//=============================================================================
Bool RA3Player::pausePersonalityOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_PAUSE_PERSONALITY_OLD" );
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
		Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

//=============================================================================
/// (0x838F40, +0x1348, E1 + E2) whether this player has scouted playerIndex after frame 5 (self is always TRUE: 0x8557A0)
Bool RA3Player::hasRA3ScoutedPlayer( Int playerIndex ) const
{
	return playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT ? m_ra3ScoutedPlayers[playerIndex] : FALSE;
}

//=============================================================================
/// (0x838F50, +0x1348, E1 + E2) marks playerIndex as scouted by this player (0x538540)
void RA3Player::setRA3ScoutedPlayer( Int playerIndex )
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT)
		m_ra3ScoutedPlayers[playerIndex] = TRUE;
}

//=============================================================================
/// (0x880C40 Rec_orHero, E1 + E2) localized AIPersonalityDefinition.PersonalityUIName (fallback "APT:HeaderHero"); empty if no AI personality
UnicodeString RA3Player::ra3PersonalityUIName( const Player *player )
{
	if (player == nullptr || TheGameText == nullptr)
		return UnicodeString::TheEmptyString;
	if (const RA3AIPlayer *ai = RA3AIPlayer::of( player ))
	{
		if (const RA3AI::Personality *pers = ai->getPersonality())
		{
			const std::string key = pers->view.valid() ? pers->view.string( "PersonalityUIName" ) : std::string();
			return TheGameText->fetch( key.empty() ? "APT:HeaderHero" : key.c_str() );
		}
	}
	const Int slot = slotOf( player );
	const GameSlot *gs = (TheGameInfo != nullptr && slot >= 0 && slot < MAX_SLOTS) ? TheGameInfo->getConstSlot( slot ) : nullptr;
	if (gs == nullptr || !gs->isAI() || gs->getAILevel() < 0 || gs->getAIPersonality().isEmpty())
		return UnicodeString::TheEmptyString;
	const char *raw = gs->getAIPersonality().str();
	static const char PREFIX[] = "AIPersonalityDefinition:";
	if (_strnicmp( raw, PREFIX, sizeof( PREFIX ) - 1 ) == 0)
		raw += sizeof( PREFIX ) - 1;
	if (*raw == '\0')
		return UnicodeString::TheEmptyString;
	auto lookupInGame = [&]( Sage::Game g, std::string &outKey ) -> bool
	{
		Sage::ScopedGame sg( g );
		const Sage::Asset *asset = RA3AI::find( "AIPersonalityDefinition", raw ).asset();
		if (asset != nullptr)
			asset = RA3AI::personalityForSide( asset, player->getSide().str() );
		if (asset == nullptr)
			return false;
		const Sage::XmlView v = Sage::XmlView::of( asset, RA3AI::layout() );
		outKey = v.valid() ? v.string( "PersonalityUIName" ) : std::string();
		return true;
	};
	std::string key;
	const bool isDualRau = Sage::isDualRauSide( player->getSide().str() );
	const Sage::Game primary = isDualRau
		? Sage::Game::Uprising
		: (TheSageAssetManager != nullptr ? TheSageAssetManager->game() : Sage::currentGame());
	bool found = lookupInGame( primary, key );
	if (!found && isDualRau && TheSageAssetManager != nullptr)
		found = lookupInGame( TheSageAssetManager->game(), key );
	if (!found)
		return UnicodeString::TheEmptyString;
	return TheGameText->fetch( key.empty() ? "APT:HeaderHero" : key.c_str() );
}

//=============================================================================
/// (0x645900 / Uprising 0x64E5D0 Rec_orSpace, E1 + E2) slot display name with localized AI personality
UnicodeString RA3Player::ra3SlotDisplayName( const Player *player )
{
	if (player == nullptr)
		return UnicodeString::TheEmptyString;
	UnicodeString out = const_cast<Player *>( player )->getPlayerDisplayName();
	const Int slot = slotOf( player );
	const GameSlot *gs = (TheGameInfo != nullptr && slot >= 0 && slot < MAX_SLOTS) ? TheGameInfo->getConstSlot( slot ) : nullptr;
	if (gs != nullptr && !gs->isAI())
		return out;
	const UnicodeString hero = ra3PersonalityUIName( player );
	if (hero.isEmpty())
		return out;
	if (RA3CampaignData5::isMissionActive() || RAUChallenge::active())
		return hero;
	if (!out.isEmpty())
		out.concat( L" " );
	out.concat( hero );
	return out;
}

//=============================================================================
/// (0xA92520, E1) GUI:PlayerHasBeenDefeated display name: appends " " + Rec_orHero when the player has a SkirmishAI personality
UnicodeString RA3Player::ra3DefeatedDisplayName( const Player *player )
{
	if (player == nullptr)
		return UnicodeString::TheEmptyString;
	UnicodeString out = const_cast<Player *>( player )->getPlayerDisplayName();
	const RA3AIPlayer *ai = RA3AIPlayer::of( player );
	if (ai != nullptr && ai->getPersonality() != nullptr)
	{
		const UnicodeString hero = ra3PersonalityUIName( player );
		if (!hero.isEmpty())
		{
			if (!out.isEmpty())
				out.concat( L" " );
			out.concat( hero );
		}
	}
	return out;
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
	* alert and ranks. No advice for a score screen, no retaliation option there. (CustomSageEngine: the income a minute is our client's.)
	* CSE_RA3_PLAYER_INIT_OLD=1: both AIs, all the teams, the advice, the option, as before */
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
	RA3AllySignals::dropUnseen( this );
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
	return SkirmishAI::createEngineAI( this, skirmish || SageAIDataSettings::get().m_forceSkirmishAI );
}

//=============================================================================
Team *RA3Player::getScriptTeam() const
{
	AsciiString name( "team" );
	name.concat( m_playerName );
	return TheTeamFactory->findTeam( name );
}

//=============================================================================
/// (83D720, 852670: 4D5400 and the engine AI's +16, 854EF0, E1) in a mission a computer's "team<Name>", which has what the map gave him; else the default
/// team. CSE_RA3_MISSION_TEAM_OLD=1, and the other games: always that
Team *RA3Player::getSpareTeam() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MISSION_TEAM_OLD");
	const Bool on = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
	Team *scripts = on && m_ai != nullptr && TheGameLogic->isInSinglePlayerGame() ? getScriptTeam() : nullptr;
	return scripts != nullptr ? scripts : const_cast<Team *>( getDefaultTeam() );
}

//=============================================================================
Team *RA3Player::givenTeam( const Player *player )
{
	if (player == nullptr)
		return nullptr;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GIVEN_TEAM_OLD");
	const RA3Player *own = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') ? of( player ) : nullptr;
	return own != nullptr ? own->getSpareTeam() : const_cast<Player *>( player )->getDefaultTeam();
}

Team *RA3Player::madeTeam( const Object *maker )
{
	const Player *player = maker->getControllingPlayer();
	Team *his = player != nullptr ? const_cast<Player *>( player )->getDefaultTeam() : nullptr;
	return his != nullptr && maker->getTeam() == his ? his : givenTeam( player );		// (team +36, which 854FDC sets)
}

/// (its queue is always its player's own: 852550 says so whenever it changes hands, so 73E390's other way, 83B300, is never taken)
Team *RA3Player::factoryTeam( const Object *factory )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAKER_TEAM_OLD");
	Team *own = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') ? const_cast<Object *>( factory )->getTeam() : nullptr;
	return own != nullptr ? own : factory->getControllingPlayer()->getDefaultTeam();
}

//=============================================================================
/** (854EF0, E1 + E2: 854F94, 854FDC) a computer player has two: "team<Name>" is the map scripts', and the one its new things
	* join and its skirmish AI recruits from is a second, "defaultSkirmishTeam<Name>". CSE_RA3_AI_TEAM_OLD=1: the one, as before */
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
	RA3AutoDepositUpdate *radu = obj->areModulesReady() ? RA3AutoDepositUpdate::of(obj) : nullptr;		// (not as it is made)
	if (radu)
		radu->awardInitialCaptureBonus( this );
	if (!lastingOnDefection())
		applyLastingEffects( obj );
}

//=============================================================================
/// (84A020, E1: only from 84A0B0, 84D460 and 7AEF3C) what a spy left lasts on what is put down, comes out or defects to him. One that is still being
/// made (7C1C90) or only changes its team (7AE280) does not get it. CSE_RA3_LASTING_BORN_OLD=1: whatever joins one of his teams
Bool RA3Player::lastingOnDefection()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_LASTING_BORN_OLD" );
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (7AEF3C -> 84D4D0, E1)
void RA3Player::onDefectedTo( Object *obj )
{
	if (lastingOnDefection())
		applyLastingEffects( obj );
}

//=============================================================================
/// (their KindOf bit 40) the units the score counts
static Int scoredCost( const Object *obj )
{
	const ThingTemplate *t = obj->getTemplate();
	return t->isKindOf( KINDOF_SCORE ) && !t->isKindOf( KINDOF_STRUCTURE ) ? t->friend_getBuildCost() : 0;
}

Real RA3Player::getRA3Efficiency() const
{
	return m_ra3CostBuilt != 0 ? (Real)m_ra3CostDestroyed / (Real)m_ra3CostBuilt : (Real)m_ra3CostDestroyed;
}

void RA3Player::onObjectBuilt( Object *obj, Bool byProducer )
{
	if (obj && TheGameLogic && TheGameLogic->isScoringEnabled())
		m_ra3CostBuilt += scoredCost( obj );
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
// CustomSageEngine (Red Alert 3, R6.7): a kill gives no rank points, it adds to the threat of both sides (what the object cost,
// times KillThreatMultiplier for the killer, DeathThreatMultiplier for the loser): the fights make the rank points
// come faster
Bool RA3Player::addSkillPointsForKill( const Object *killer, const Object *victim )
{
	if (!killer || !victim)
		return false;
	// srj sez: per dustin, no experience (et al) for killing things under construction.
	if (victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return false;
	if (TheGameLogic && TheGameLogic->isScoringEnabled())
		m_ra3CostDestroyed += scoredCost( victim );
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
Bool RA3Player::hasRadar() const
{
	// (845B10, E1) one who looks on (+262) or is out (+4668) always has it
	if (radarProducersOn() && (m_observer || m_isPlayerDead))
		return TRUE;
	// CustomSageEngine (Red Alert 3, R6.9 (2)): a spy froze it
	return m_ra3RadarFrozen <= 0 && !ra3RadarJammed() && hasRadarSource();
}

//=============================================================================
/// CC3's computer players always have a radar (49EC97, 4BB11B); 1.12 asks only whom the jam is for (4D5BF0). CSE_RA3_JAM_COMPUTER_OLD=1: no jam for them
static Bool jamSparesComputer()
{
	static const char *old = CSE_LOGIC_ENV("CSE_RA3_JAM_COMPUTER_OLD");
	return Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

/** (845B10, 4DBF50; 49EC97, 4BB11B) a jam with a negative radius: no radar at all */
Bool RA3Player::ra3RadarJammed() const
{
	if (m_ra3RadarJams.empty() || (getPlayerType() == PLAYER_COMPUTER && jamSparesComputer()))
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
/// CSE_RA3_RADAR_SOUND_OLD=1, and the other games. (Red Alert 3's panel makes its sounds itself, B15E50: RA3UI.cpp)
void RA3Player::ra3RadarEdge(Bool had)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RADAR_SOUND_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		return;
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

template <class Tell>
static void eachRadarVictim(const Player *from, Tell tell)
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (Player *p = ThePlayerList->getNthPlayer(i); radarVictim(from, p))
			tell(*RA3Player::of(p));
}

/// (750600, E1) as below, but only him, without an end of the place (radius -1)
void RA3Player::takeRadarJam(UnsignedInt until)
{
	const Bool had = hasRadar();
	m_ra3RadarJams.push_back(RadarJam{ until, 0.0f, 0.0f, -1.0f });
	ra3RadarEdge(had);
}

//=============================================================================
/// (6EB030, E1) one jam for his enemies and the neutral ones (839170 with 12), to that frame, around that place
void RA3Player::jamRA3Radar(const Player *from, UnsignedInt until, const Coord3D &at, Real radius)
{
	const RadarJam jam = { until, at.x, at.y, radius };
	eachRadarVictim(from, [&jam](RA3Player &victim)
	{
		const Bool had = victim.hasRadar();
		victim.m_ra3RadarJams.push_back(jam);
		victim.ra3RadarEdge(had);
	});
}

/// (7C9890, E1) the same ones' radars stand still to that frame, or to the later one of an earlier hack
void RA3Player::hackRA3Radar(const Player *from, UnsignedInt until)
{
	eachRadarVictim(from, [until](RA3Player &victim) { victim.m_ra3RadarHacked = (std::max)(victim.m_ra3RadarHacked, until); });
}

/// (CC3 1.9 0x603AD8 / 0x4C0493) clear active radar jam (0x04), freeze (0x08), hack (0x10), spy (0x20), or all (0x40)
void RA3Player::resetRA3RadarAttacks(UnsignedInt infoWarMask)
{
	const Bool had = hasRadar();
	const Bool clearAll = (infoWarMask & 0x40u) != 0;
	if (clearAll || (infoWarMask & 0x04u) != 0)
		m_ra3RadarJams.clear();
	if (clearAll || (infoWarMask & 0x08u) != 0)
		m_ra3RadarFrozen = 0;
	if (clearAll || (infoWarMask & 0x10u) != 0 || (infoWarMask & 0x20u) != 0)
		m_ra3RadarHacked = 0;
	ra3RadarEdge(had);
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
/** CustomSageEngine (rules 4, GD-1): see the header */
Bool RA3Player::ra3DepHasObjOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DEP_HASOBJ_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//=============================================================================
/** CustomSageEngine (rules 4, GD-1): see the header */
Bool RA3Player::ra3DepCounts( const Object *obj, Bool orSwitchedOff )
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
	if (!orSwitchedOff && RA3WeaponStatuses::isOn(obj, s_userPoweredDown))
		return FALSE;
	if (unpacking && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(s_activateAfterUnpack))
		return FALSE;
	if (RA3WeaponStatuses::isOn(obj, s_notInWorld))
		return FALSE;
	if (obj->isDisabledByType(DISABLED_EMP))
		return FALSE;
	// CustomSageEngine (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) a frozen one (type 1, 145) not either
	if (RA3WeaponStatuses::isOn(obj, s_userParalyzed) || RA3ObjectExtension::isUserParalyzed(obj))
		return FALSE;
	return TRUE;
}

/// what countKinds counts: how many of each of `n` templates
struct KindCounts
{
	Int n;
	const ThingTemplate *const *kinds;
	Int *counts;
	Bool (*admits)( const Object *obj );
};

/// (83B740, E1: +4704, the player's table of buildings: 852550) what an object asks for is a building: neither a mine nor a TIBERIUM nor a
/// piece of a wall. CSE_RA3_DEP_BUILDING_OLD=1, and the other games (not read): a unit will do
static Bool isDependencyBuilding( const Object *obj )
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_DEP_BUILDING_OLD" );
	if (Sage::isRedAlert3Family() && !( old != nullptr && old[0] == '1' ))
	{
		const ThingTemplate *tt = obj->getTemplate();
		if (!obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_MINE ) || RA3GameObjectTemplate::isNamedKindOf( tt, "TIBERIUM" )
			|| RA3GameObjectTemplate::isNamedKindOf( tt, "WALL_SEGMENT" ) || RA3GameObjectTemplate::isNamedKindOf( tt, "WALL_HUB" ))
			return FALSE;
	}
	return TRUE;
}
static Bool dependencyCounts( const Object *obj ) { return isDependencyBuilding( obj ) && RA3Player::ra3DepCounts( obj ); }
static Bool dependencyCountsSwitchedOff( const Object *obj ) { return isDependencyBuilding( obj ) && RA3Player::ra3DepCounts( obj, TRUE ); }

/// (83B280, E1) an object counts for each template it is equivalent to
static void countKinds( Object *obj, void *userData )
{
	const KindCounts &k = *static_cast<const KindCounts *>( userData );
	Int asked = -1;			// whether it may count at all: found out once, at the first template it is
	for (Int i = 0; i < k.n; ++i)
		if (k.kinds[i] != nullptr && obj->getTemplate()->isEquivalentTo( k.kinds[i] ))
		{
			if (asked < 0)
				asked = k.admits( obj );
			k.counts[i] += asked;
		}
}

/** CustomSageEngine (rules 4, GD-1): see the header */
void RA3Player::ra3DepCountObjects( Int numTmplates, const ThingTemplate* const * things, Int *counts, Bool oldIgnoreDead, Bool oldIgnoreUnderConstruction,
	Bool orSwitchedOff ) const
{
	if (!ra3DepHasObjOn())
	{
		countObjectsByThingTemplate(numTmplates, things, oldIgnoreDead, counts, oldIgnoreUnderConstruction);
		return;
	}
	std::fill_n( counts, numTmplates, 0 );
	KindCounts k = { numTmplates, things, counts, orSwitchedOff ? dependencyCountsSwitchedOff : dependencyCounts };
	iterateObjects( countKinds, &k );
}

//=============================================================================
/// CSE_RA3_MAXSIMUL_OLD=1, or not the original's rules: nothing limits how many there are
static Bool maxSimultaneousOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_MAXSIMUL_OLD" );
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// (83B280, E1: +136's 0x1000) a CLONED one is not one of them. CSE_RA3_MAXCOUNT_OLD=1, and the other games (not read): it is
static Bool clonesDoNotCount()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_MAXCOUNT_OLD" );
	return Sage::isRedAlert3Family() && !( old != nullptr && old[0] == '1' );
}

static Bool livesAndIsNoClone( const Object *obj )
{
	return !obj->isEffectivelyDead() && !( clonesDoNotCount() && RA3WeaponStatuses::isOn( obj, "CLONED" ) );
}

/// (5496F0, E1: each production queue of an object, its +32) how many of a template wait or are being made at it; a construction yard's
/// queue holds the buildings, a factory's the rest
static Int queuedAt( Object *obj, const ThingTemplate *what )
{
	Int n = 0;
	if (what->isKindOf( KINDOF_STRUCTURE ))
	{
		const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( obj );
		for (Int i = yard ? yard->queueCount() : 0; i-- > 0; )
			if (const ThingTemplate *building = yard->queueWhat( i ))
				n += what->isEquivalentTo( building );
	}
	else if (const ProductionUpdateInterface *factory = ProductionUpdate::getProductionUpdateInterfaceFromObject( obj ))
		n = (Int)factory->countUnitTypeInQueue( what );
	return n;
}

struct QueuedCount
{
	const ThingTemplate *what;
	Int n;
};

static void countQueued( Object *obj, void *userData )
{
	QueuedCount *q = static_cast<QueuedCount *>( userData );
	if (clonesDoNotCount() || !obj->isEffectivelyDead())
		q->n += queuedAt( obj, q->what );
}

Bool RA3Player::ownsAny( const ThingTemplate *what ) const
{
	Int have = 0;
	KindCounts k = { 1, &what, &have, livesAndIsNoClone };
	forUnitsAndBuildings( countKinds, &k );
	return have != 0;
}

Bool RA3Player::hasAllOfType( const ThingTemplate *what ) const
{
	const Int most = maxSimultaneousOn() ? (Int)RA3GameObjectTemplate::of( what ).getMaxSimultaneousOfType() : 0;
	if (most == 0)
		return FALSE;
	Int have = 0;
	KindCounts k = { 1, &what, &have, livesAndIsNoClone };
	forUnitsAndBuildings( countKinds, &k );
	return have >= most;
}

//=============================================================================
/** (549740, E1) MaxSimultaneousOfType (0: any number): those he has, the ones being built too, and when they are not enough yet, those
	* in his production queues with them. Each template by itself; there is no key that joins several */
Bool RA3Player::canBuildMoreOfType( const ThingTemplate *whatToBuild ) const
{
	const Int most = maxSimultaneousOn() ? (Int)RA3GameObjectTemplate::of( whatToBuild ).getMaxSimultaneousOfType() : 0;
	if (most == 0)
		return TRUE;
	Int have = 0;
	KindCounts k = { 1, &whatToBuild, &have, livesAndIsNoClone };
	const Bool on = clonesDoNotCount();		// (844DF0: UNITS_AND_STRUCTURES only)
	on ? forUnitsAndBuildings( countKinds, &k ) : iterateObjects( countKinds, &k );
	if (have >= most)
		return FALSE;
	QueuedCount q = { whatToBuild, 0 };
	on ? forUnitsAndBuildings( countQueued, &q ) : iterateObjects( countQueued, &q );
	return have + q.n < most;
}

//-------------------------------------------------------------------------------------------------
//------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, result-A package 3 D) CSE_RA3_POWERED_KIND_OLD=1: not (doPowerDisable as before)
static Bool ra3PoweredKindOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_POWERED_KIND_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

static Bool ra3UnpackLowPowerOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_LOWPOWER_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// (83B0C0, E1) how much of his power he makes, 1 at most, 0 while something holds it off
static Real powerShare( const Energy &energy )
{
	if (energy.isShutOff() || TheGameLogic->getFrame() < energy.getPowerSabotagedTillFrame())
		return 0.0f;
	const Int needed = energy.getConsumption();
	return needed == 0 ? 1.0f : std::min( INT_TO_REAL( energy.getProduction() ) / INT_TO_REAL( needed ), 1.0f );
}

/// (83B0C0, E1; UnitAISettings +36, +28, +32) what is missing counts LowEnergyPenaltyModifier times; never below MinLowEnergyProductionSpeed, and
/// with too little power never above MaxLowEnergyProductionSpeed; 0.01 at least
Real RA3Player::ra3PowerRate() const
{
	const Real share = powerShare( m_energy );
	Real rate = std::max( 1.0f - (1.0f - share) * TheGlobalData->m_LowEnergyPenaltyModifier, TheGlobalData->m_MinLowEnergyProductionSpeed );
	if (share < 1.0f)
		rate = std::min( rate, TheGlobalData->m_MaxLowEnergyProductionSpeed );
	return rate > 0.0f ? rate : 0.01f;
}

/// CustomSageEngine (rules 4, result-A package 3 D; KO-3 / R41B-8: mc40.c 841E40, E1 + E2) the low-power callback for one object, its player
/// low on power or not: (1) one its player switched off (Red Alert 3's status 107 USER_POWERED_DOWN; nothing of the data or the
/// commands sets it) is left alone; (2) POWERED: disabled UNDERPOWERED (7C2E60 = 7AE860(6, FOREVER); Object::setDisabledUntil
/// lifts it again for status 200) and the object scripts' OnPowerOutage (Lua event 19: the table at 558E00's order, E2), or
/// enabled (745A50(6)) and OnPowerRestore (20) unless EMP'd; (3) else POWERED_POWERS_ONLY (166: the two airfields) keeps "low"
/// (the original's object byte +0x300, its one reader 70AA40: RA3SpecialPowerModule::ra3SharedSourceUsable); (4) (Phase 1B-3,
/// CSE_RA3_UNPACK_LOWPOWER_OLD) ACTIVATE_AFTER_UNPACK (149) recomputes an unpack in progress by the player's power (6F6E80 / 6F6F20 / 83B0C0).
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
	const Bool switchedOff = RA3WeaponStatuses::isOn( obj, "USER_POWERED_DOWN" );
	if( switchedOff && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_POWERED_DOWN_UNPACK_OLD" ) ) )
		return;		// (841E40, E1: nothing at all of it. =1: its unpacking heard of the power)
	if( !switchedOff )
	{
		if( obj->isKindOf( KINDOF_POWERED ) )
		{
			if( low )
			{
				obj->setDisabled( DISABLED_UNDERPOWERED );
				RA3ObjectExtension::showLowPower( obj, TRUE );
				if( TheGlobalData->m_ra3Only )
					RA3ObjectScripts::powerChanged( obj, FALSE );
			}
			else
			{
				obj->clearDisabled( DISABLED_UNDERPOWERED );
				RA3ObjectExtension::showLowPower( obj, FALSE );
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
/// round, and OnPowerRestored unless an EMP holds it. Then the announcer to its owner (its EvaEventArray's types 28 / 29).
/// CSE_RA3_POWER_SAID_OLD=1 (sound only): he says nothing
void RA3Player::switchPowerOf( Object *building )
{
	turnPowerOf( building, !RA3WeaponStatuses::isOn( building, "USER_POWERED_DOWN" ) );
}

void RA3Player::turnPowerOf( Object *building, Bool off )
{
	RA3WeaponStatuses::set( building, "USER_POWERED_DOWN", off );
	if( off )
		building->setDisabled( DISABLED_UNDERPOWERED );
	else
		building->clearDisabled( DISABLED_UNDERPOWERED );
	RA3ObjectExtension::showLowPower( building, off );
	if( off || !building->isDisabledByType( DISABLED_EMP ) )
		RA3ObjectScripts::powerChanged( building, !off );
	const Player *owner = building->getControllingPlayer();
	if( TheEva != nullptr && owner != nullptr && owner->isLocalPlayer() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_POWER_SAID_OLD" ) ) )
		RA3Eva::get()->playRA3Of( building->getTemplate(), off ? "manuallyPoweredOff" : "manuallyPoweredOn", owner, building->getPosition() );
}

static void ra3DoPowerDisable( Object *obj, void *userData )
{
	if( obj )
		ra3PowerDisable( obj, *((Bool*)userData) );
}

/// (CSE_RA3_POWERED_KIND_OLD=1) without the original's order
static void ra3PlainPowerDisable( Object *obj, void *userData )
{
	if( obj == nullptr || !obj->isKindOf( KINDOF_POWERED ) )
		return;
	if( *((Bool*)userData) )
		obj->setDisabled( DISABLED_UNDERPOWERED );
	else
		obj->clearDisabled( DISABLED_UNDERPOWERED );
	RA3ObjectExtension::showLowPower( obj, *((Bool*)userData) );
}

/// CustomSageEngine (rules 4, result-A package 3 D) as the original's callback (ra3PowerDisable); CSE_RA3_POWERED_KIND_OLD=1: as before
ObjectIterateFunc RA3Player::getPowerDisableFunc() const
{
	return ra3PoweredKindOn() ? ra3DoPowerDisable : ra3PlainPowerDisable;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, rules 4; XSD fixes package 1, M-02): the player's template says a power outage leaves the radar on
/// (PowerOutageTurnsOffRadar false: RA3PowerOutageKeepsRadar, the three factions'), under rules 4 only
/// (RA3Pathfinder::ra3Rules4Game, Red Alert 3 mode); CSE_RA3_OUTAGE_RADAR_OLD=1: the outage turns it off, as before
static Bool ra3OutageKeepsRadar( const Player *player )
{
	const RA3PlayerTechManager *ptm = RA3Player::techManagerOf( player );
	const RA3PlayerTemplate *pt = ptm ? ptm->getPlayerTemplate() : nullptr;
	if ( pt == nullptr || !pt->isPowerOutageKeepsRadar() || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_OUTAGE_RADAR_OLD");
	return !( old != nullptr && old[0] == '1' );
}

Bool RA3Player::powerOutageStopsRadar() const
{
	return !ra3OutageKeepsRadar( this );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E219 12-08, 10'-d POWERDOWN_ALL: R47T-14, t47t f9307 / 9639 / 9957 / 10384: 992 / 994 / 996 UNDERPOWERED in one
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
/// (8503C0, E1) one more thing that holds his power off: it is off
void RA3Player::addEnergyDisabler( UnsignedInt id )
{
	if (id != 0)
		m_ra3EnergyDisablers.push_back( id );
	m_energy.setShutOff( !m_ra3EnergyDisablers.empty() );
	onPowerBrownOutChange( TRUE );
}

//-------------------------------------------------------------------------------------------------
/// (849150, E1) one less, once if it is there twice: his power is back when none is left and he makes as much as he needs
void RA3Player::removeEnergyDisabler( UnsignedInt id )
{
	const auto gone = std::find( m_ra3EnergyDisablers.begin(), m_ra3EnergyDisablers.end(), id );
	if (gone != m_ra3EnergyDisablers.end())
		m_ra3EnergyDisablers.erase( gone );
	m_energy.setShutOff( !m_ra3EnergyDisablers.empty() );
	onPowerBrownOutChange( !m_energy.hasSufficientPower() );
}

// ------------------------------------------------------------------------------------------------
/// CSE_RA3_SHARED_DEPOSIT_OLD=1, and the other games: the income is made whole before it is shared, and an ally's share is not multiplied for him
static Bool sharesAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHARED_DEPOSIT_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (841250, E1) an income counts so many times: a miner's with his protocols' bonus (83EFD0), all but the starting cash (1), a cheat (7) and a
/// script's (20) with the cheat of a computer
Real RA3Player::incomeScale( Int category ) const
{
	const Real bonus = category == RA3GlobalSettings1C::MONEY_CATEGORY_HARVESTER ? 1.0f + getRA3ProductionBonus( 2 ) : 1.0f;
	const Bool cheats = category != 1 && category != 7 && category != 20;
	return cheats ? bonus * m_ra3IncomeMultiplier : bonus;
}

/// (8414D0, 841590, E1) who is an ally: as the players themselves stand, whatever a script says of one team (PLAYER_SET_OVERRIDE_RELATION_TO_TEAM).
/// CSE_RA3_SHARE_BY_TEAM_OLD=1: as he stands to the other's default team
Bool RA3Player::sharesWith( const RA3Player &other ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHARE_BY_TEAM_OLD");
	if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return getRelationship( other.getDefaultTeam() ) == ALLIES;
	const auto stands = m_playerRelations->m_map.find( other.getPlayerIndex() );
	return stands != m_playerRelations->m_map.end() && stands->second == ALLIES;
}

/** (8493A0, 841590, 8414D0, E1) an income of a kind that is shared (ResourceSettings), of one who shares: each ally who shares too gets a whole
	* part of it, as an income of his own (SHARED_DEPOSIT, 14: his computer's cheat multiplies it again), he the same and the rest. What is left
	* below 1 waits for the next income */
UnsignedInt RA3Player::earn(UnsignedInt worth, Int category, Bool playSound, Bool trackIncome)
{
	const NoCheatScope noCheat;
	if (!sharesAsOriginal())
	{
		const Real bonus = category == RA3GlobalSettings1C::MONEY_CATEGORY_HARVESTER ? 1.0f + getRA3ProductionBonus( 2 ) : 1.0f;
		const UnsignedInt paid = ra3Whole( (Real)worth * bonus * m_ra3IncomeMultiplier );
		if (paid > 0)
			depositRA3Category( paid, category, playSound, trackIncome );
		return paid;
	}
	double income = (double)incomeScale( category ) * (double)worth;
	if (isRA3ShareResources() && RA3GlobalSettings1C::isSharedMoneyCategory( category ))
	{
		std::vector<RA3Player *> partners;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			RA3Player *other = RA3Player::of( ThePlayerList->getNthPlayer( i ) );
			if (other != nullptr && other != this && other->isRA3ShareResources() && sharesWith( *other ))
				partners.push_back( other );
		}
		const double parts = (double)(partners.size() + 1);
		const double part = std::floor( income / parts );
		income = std::fmod( income, parts ) + part;
		for (RA3Player *partner : partners)
			if (const UnsignedInt got = partner->earn( (UnsignedInt)part, 14 ))
				partner->getScoreKeeper()->addMoneyEarned( got );
	}
	const UnsignedInt before = m_money.countMoney(), whole = ra3Whole( (Real)income );
	if (whole > 0)
		m_money.deposit( whole, playSound, trackIncome );
	const UnsignedInt got = m_money.countMoney() - before;
	noteIncome( got, category );
	return got;
}

// ------------------------------------------------------------------------------------------------
static const UnsignedInt INCOME_WINDOW = 90 * LOGICFRAMES_PER_SECOND;		// (89A8D0)

static UnsignedInt incomesFrom()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return now > INCOME_WINDOW ? now - INCOME_WINDOW : 0;
}

/// (86F190 -> 89AB20, 89A9A0, E1) HARVESTER and AUTO_DEPOSIT, those of a frame together; an ally's share of them (14) does not count
void RA3Player::noteIncome( UnsignedInt amount, Int category )
{
	if (amount == 0 || (category != RA3GlobalSettings1C::MONEY_CATEGORY_HARVESTER && category != RA3GlobalSettings1C::MONEY_CATEGORY_AUTO_DEPOSIT))
		return;
	const UnsignedInt now = TheGameLogic->getFrame(), from = incomesFrom();
	m_ra3Incomes.erase( std::remove_if( m_ra3Incomes.begin(), m_ra3Incomes.end(), [from]( const Income &i ) { return i.frame < from; } ),
		m_ra3Incomes.end() );
	if (m_ra3Incomes.empty() || m_ra3Incomes.back().frame != now)
		m_ra3Incomes.push_back( Income{ now, 0.0f } );
	m_ra3Incomes.back().amount += (Real)amount;
}

Real RA3Player::getIncomeOfLate() const
{
	const UnsignedInt from = incomesFrom();
	Real sum = 0.0f;
	for (const Income &income : m_ra3Incomes)
		sum += income.frame >= from ? income.amount : 0.0f;
	return sum;
}

// ------------------------------------------------------------------------------------------------
/// (8523D0, E1: the money's +8) CSE_RA3_MONEY_CAP_OLD=1, and the other games: only a script's cap
UnsignedInt RA3Player::underMoneyCap(UnsignedInt income) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MONEY_CAP_OLD");
	const Bool on = Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
	const RA3PlayerTemplate *pt = on && m_ra3PlayerTechManager ? m_ra3PlayerTechManager->getPlayerTemplate() : nullptr;
	return RA3Scripts::incomeUnderCap( m_playerIndex, m_money.countMoney(), income, pt ? pt->getDefaultMoneyCap() : 0 );
}

// ------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings SharedMoneyTransactionCategories, 0x8493A0 / 0x841590, E1 + E2)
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
	if (sharesAsOriginal())
	{
		earn(amountToDeposit, category, playSound, trackIncome);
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
			noteIncome(ownAmount, category);
			if (allyAmount > 0)
			{
				for (Player *ally : allies)
					ally->getMoney()->deposit(allyAmount, playSound, trackIncome);
			}
			return;
		}
	}
	noteIncome(amountToDeposit, category);
	m_money.deposit(amountToDeposit, playSound, trackIncome);
}

// ------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E234 12-12, the third cycle's P1 REFINE_STEP: R50C-4, 8493A0 E1: the amount x its type's rate plus the money's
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
/** CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 AI_CHEAT_ALLINCOME: R51-57 = R51E-44 / -45 / -47, 841250-84131E, E2: `cmp edi,2`
	* adds the protocols for the harvesters; [player+0x90]+0x8B0 (the skirmish AI's difficulty table, 886010) and the type not 1 / 0x14 /
	* 7 -> mulss) a Red Alert 3 game of rules 4 with CSE_RA3_AI_CHEAT_ALLINCOME_OLD unset: a deposit to a player's own money (not under a
	* NoCheatScope) is that x the player's AI cheat (Player::getRA3IncomeMultiplier: its personality's ResourceMultiplierCheat; 1 for a
	* human or a passive player: no change), with the fraction kept from before (ra3Whole: 8493A0's +16). The original multiplies selling
	* (5), bounties (6), cancelled builds (9), unpack refunds (15), crates and the rest; ours did the harvesters' only. STAND-IN: ours have no
	* transaction types: the types kept out are the calls NoCheatScope names. =1: as before. CSE_RA3_AI_CHEAT_LOG=1: [aicheat] (prints only) */
// ------------------------------------------------------------------------------------------------
UnsignedInt RA3Player::scaleIncome( UnsignedInt amount )
{
	return underMoneyCap( cheatScaled( amount ) );
}

UnsignedInt RA3Player::cheatScaled( UnsignedInt amount )
{
	if( amount == 0 || s_ra3NoCheat > 0 || TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return amount;
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_AI_CHEAT_ALLINCOME_OLD" );
	if( old != nullptr && old[0] == '1' )
		return amount;
	const Real cheat = m_ra3IncomeMultiplier;
	if( cheat == 1.0f )
		return amount;
	const UnsignedInt scaled = ra3Whole( (Real)amount * cheat );
	static const Bool log = getenv( "CSE_RA3_AI_CHEAT_LOG" ) != nullptr && getenv( "CSE_RA3_AI_CHEAT_LOG" )[0] == '1';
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
	// CustomSageEngine (R8.2): its AI's and managers' state too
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
/** Versions: 9, R6.7: the secret protocols' threat; 10, R6.9: a spy's radar freeze; 11, R6.9 (4): the red alert; 12: CustomSageEngine
	* (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the store; 13: the shared resources and the handicap; 14: the managers;
	* 15: the money's fraction and the energy disablers (Money's version 3 and Energy's 4 before); 19: the lasting paralysis; 20: the incomes of late;
	* 24: the aircraft and the places for them; 25: the players he has scouted (0x859354..0x859426) */
// ------------------------------------------------------------------------------------------------
void RA3Player::xferExtension( Xfer *xfer, XferVersion version )
{
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_allySignals.clear();
		m_nextSignal = 0;
	}
	if (version >= 25)
	{
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
			xfer->xferBool(&m_ra3ScoutedPlayers[i]);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
			m_ra3ScoutedPlayers[i] = (i == m_playerIndex) ? TRUE : FALSE;
	}
	if (version >= 24)
	{
		xfer->xferBool(&m_aircraftBook.known);
		xfer->xferInt(&m_aircraftBook.places);
		xfer->xferInt(&m_aircraftBook.count);
		UnsignedShort planes = (UnsignedShort)m_aircraftBook.planes.size();
		xfer->xferUnsignedShort(&planes);
		m_aircraftBook.planes.resize(planes, INVALID_ID);
		for (ObjectID &plane : m_aircraftBook.planes)
			xfer->xferObjectID(&plane);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_aircraftBook = AircraftBook();
		m_aircraftBook.known = FALSE;
	}
	if (version >= 22)		// (the marks for his allies)
	{
		UnsignedShort signals = (UnsignedShort)m_allySignals.size();
		xfer->xferUnsignedShort(&signals);
		m_allySignals.resize(signals);
		for (AllySignal &signal : m_allySignals)
		{
			xfer->xferInt(&signal.number);
			xfer->xferObjectID(&signal.marker);
			if (version >= 23)
				xfer->xferUnicodeString(&signal.text);
		}
		xfer->xferInt(&m_nextSignal);
	}
	if (version >= 21)		// (the build areas a script has closed to him)
		xfer->xferUnsignedInt(&m_ra3ClosedAreas);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3ClosedAreas = 0;
	if (version >= 19)
		xferLastingEffects(xfer);
	if (xfer->getXferMode() == XFER_LOAD)
		m_ra3Incomes.clear();
	if (version >= 20)
	{
		UnsignedShort incomes = (UnsignedShort)m_ra3Incomes.size();
		xfer->xferUnsignedShort(&incomes);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Incomes.resize(incomes);
		for (Income &income : m_ra3Incomes)
		{
			xfer->xferUnsignedInt(&income.frame);
			xfer->xferReal(&income.amount);
		}
	}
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
	* template's HasFiredRecentlyTime) is still to come. No object of the data says another than the schema's 2 s */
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
	const Real lately = RA3GameObjectTemplate::of( obj->getTemplate() ).getFiredRecentlyTime();
	return last + (UnsignedInt)( (Real)LOGICFRAMES_PER_SECOND * lately ) > TheGameLogic->getFrame();
}

/** 7185B0, 7AC770, 719810, 79E0B0 (E1): a stealthed object is hidden from the player p "&& (p+44 != 1 || !7183F0(object))": a computer
	* player (+44 the PlayerType, E2: 1 goes with +144, the AI) sees one that fired lately; a human does not.
	* CSE_RA3_FIRED_RECENTLY_OLD=1 (and rules 2 / 3): nobody, as before */
Bool RA3Player::seesStealthed( const Object *obj ) const
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_FIRED_RECENTLY_OLD" );
	return getPlayerType() == PLAYER_COMPUTER && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && ra3FiredLately( obj );
}
