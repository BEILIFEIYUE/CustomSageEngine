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

// FILE: PlayerTemplate.h ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  PlayerTemplate.h
//
// Created:    Steven Johnson, October 2001
//
// Desc:			 @todo
//
//-----------------------------------------------------------------------------

#pragma once

#include "Common/SubsystemInterface.h"
#include "Common/GameMemory.h"
#include "Common/Debug.h"
#include "Common/Handicap.h"
#include "Common/Money.h"
#include "Common/Science.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/STLTypedefs.h"


// ----------------------------------------------------------------------------------------------

class INI;
struct FieldParse;
class Image;

// ----------------------------------------------------------------------------------------------

#define MAX_MP_STARTING_UNITS 10

// ----------------------------------------------------------------------------------------------
class PlayerTemplate
{

public:

	PlayerTemplate();

	void setNameKey(NameKeyType namekey) { m_nameKey = namekey; }

	NameKeyType getNameKey() const { DEBUG_ASSERTCRASH(m_nameKey != NAMEKEY_INVALID, ("bad namekey")); return m_nameKey; }
	AsciiString getName() const { return KEYNAME(m_nameKey); }

	UnicodeString getDisplayName() const { return m_displayName; }

	AsciiString getSide() const { return m_side; }
	AsciiString getBaseSide() const  { return m_baseSide; }

	/// return the tech tree for the player.
	const Handicap *getHandicap() const { return &m_handicap; }

	/// return the money for the player.
	const Money *getMoney() const { return &m_money; }

	const RGBColor* getPreferredColor() const { return &m_preferredColor; }

	AsciiString getStartingBuilding() const { return m_startingBuilding; }
	AsciiString getStartingUnit( Int i ) const;

	const ProductionChangeMap& getProductionCostChanges() const { return m_productionCostChanges; }
	const ProductionChangeMap& getProductionTimeChanges() const { return m_productionTimeChanges; }
	const ProductionVeterancyMap& getProductionVeterancyLevels() const { return m_productionVeterancyLevels; }
	Bool isObserver() const { return m_observer; }
	Bool isPlayableSide() const { return m_playableSide; }

	AsciiString getScoreScreen () const { return m_scoreScreenImage;	}
	AsciiString getLoadScreen () const { return m_loadScreenImage;	}
	AsciiString getBeaconTemplate() const { return m_beaconTemplate; }

	const Image *getHeadWaterMarkImage() const;
	const Image *getFlagWaterMarkImage() const;
	const Image *getEnabledImage() const;
	//const Image *getDisabledImage() const;
	//const Image *getHiliteImage() const;
	//const Image *getPushedImage() const;
	const Image *getSideIconImage() const;
	const Image *getGeneralImage() const;
	const AsciiString getTooltip() const { return m_tooltip; }
	const AsciiString getGeneralFeatures() const { return m_strGeneralFeatures; }

	AsciiString getMedallionNormal() const { return m_strMedallionNormal; }
	AsciiString getMedallionHilite() const { return m_strMedallionHilite; }
	AsciiString getMedallionSelected() const { return m_strMedallionSelected; }

	const ScienceVec& getIntrinsicSciences() const { return m_intrinsicSciences; }
	Int getIntrinsicSciencePurchasePoints() const { return m_intrinsicSPP; }
	AsciiString getPurchaseScienceCommandSetRank1() const {return m_purchaseScienceCommandSetRank1;	}
	AsciiString getPurchaseScienceCommandSetRank3() const {return m_purchaseScienceCommandSetRank3;	}
	AsciiString getPurchaseScienceCommandSetRank8() const {return m_purchaseScienceCommandSetRank8;	}

	AsciiString getSpecialPowerShortcutCommandSet() const {return m_specialPowerShortcutCommandSet;	}
	AsciiString getSpecialPowerShortcutWinName() const {return m_specialPowerShortcutWinName;	}
	Int getSpecialPowerShortcutButtonCount() const {return m_specialPowerShortcutButtonCount;	}

	AsciiString getLoadScreenMusic() const {return m_loadScreenMusic;	}
	AsciiString getScoreScreenMusic() const { return m_scoreScreenMusic; }

  Bool isOldFaction() const { return m_oldFaction; }

	/// OpenCNC (Red Alert 3, R6.7): the secret protocols. Rank points a second (TechRankPointsPerSecond), times the
	/// threat level's multiplier
	Int getRA3TechPointsPerSecond() const { return m_ra3TechPointsPerSecond; }
	/// the object that holds the player's powers (SpellBookMP), made at the start
	AsciiString getRA3SpellBook() const { return m_ra3SpellBook; }
	/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-02): its PowerOutageTurnsOffRadar is false
	/// ("RA3PowerOutageKeepsRadar = Yes", from its PlayerTemplate: the three factions'); under rules 4 a power outage leaves
	/// the radar on (Player::onPowerBrownOutChange)
	Bool getRA3PowerOutageKeepsRadar() const { return m_ra3PowerOutageKeepsRadar; }
	/// a protocol and the upgrade the player gets with it (PlayerTechUpgradeBinding)
	struct RA3TechUpgrade
	{
		ScienceType science;
		AsciiString upgrade;
	};
	const std::vector<RA3TechUpgrade> &getRA3TechUpgrades() const { return m_ra3TechUpgrades; }
	/// OpenCNC (Red Alert 3, rules 4; E220 12-08, 10'-e FACTION_UPGRADE: R48C-25) its InitialUpgrade list ("RA3InitialUpgrade = <upgrade>", by
	/// name: the upgrades are defined later): completed at the player's start under rules 4 (Player.cpp ra3InitialUpgrades)
	const std::vector<AsciiString> &getRA3InitialUpgrades() const { return m_ra3InitialUpgrades; }
	/// the threat (RedAlertTemplate): the orange and red thresholds and the maximum; what a kill and a loss add (times
	/// what the object cost); what goes away a second at the yellow, orange and red levels; the rank points' multiplier
	/// at those levels
	struct RA3Threat
	{
		Real orange = 0, red = 0, max = 0;
		Real kill = 0, death = 0;
		Real decay[3] = {0, 0, 0};
		Real techPoints[3] = {1, 1, 1};
	};
	const RA3Threat &getRA3Threat() const { return m_ra3Threat; }
	/// (R6.9 (4)) the attribute modifiers (Red Alert 3's AttributeModifier names) his objects have at the yellow, orange
	/// and red threat levels (empty: none)
	const AsciiString *getRA3ThreatEffects() const { return m_ra3ThreatEffects; }
	/// (R6.9 (4)) the red alert (RedAlertTemplate): the structures' damage a second, the damage after increaseAfter
	/// seconds, no building (not done), all seen by everyone, its attribute modifier, the announcements
	struct RA3RedAlert
	{
		Real damage = 0, laterDamage = 0, increaseAfter = 0;
		Bool noBuilding = FALSE, showAll = FALSE;
		AsciiString effect, evaOwner, evaAlly, evaEnemy;
	};
	const RA3RedAlert &getRA3RedAlert() const { return m_ra3RedAlert; }
	/// (R6.7 (6)) a protocol's production bonuses (TechProductionBonuses): the build cost, the build time, the ore a miner
	/// brings (changes: -0.25 a quarter less), for the player that has it and for its allies
	struct RA3TechBonus
	{
		ScienceType science;
		Real mine[3] = {0, 0, 0};
		Real allies[3] = {0, 0, 0};
	};
	const std::vector<RA3TechBonus> &getRA3TechBonuses() const { return m_ra3TechBonuses; }

	static const FieldParse* getFieldParse();


protected:

	// for parsing from INI
	static void parseStartMoney( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseProductionCostChange( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseProductionTimeChange( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseProductionVeterancyLevel( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3TechUpgrade( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3InitialUpgrade( INI* ini, void *instance, void *store, const void* /*userData*/ );	///< (E220 12-08, 10'-e)
	static void parseRA3Threat( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3ThreatEffects( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3RedAlert( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3TechBonus( INI* ini, void *instance, void *store, const void* /*userData*/ );

private:

	NameKeyType			m_nameKey;
	UnicodeString		m_displayName;
	AsciiString			m_side, m_baseSide;
	Handicap				m_handicap;						///< initial baseline for Player capabilities
	Money						m_money;							///< starting credits, if any
	RGBColor				m_preferredColor;			///< our preferred starting color
	AsciiString			m_startingBuilding;		///< template name of our multiplayer start building (con yard, i'd expect)
	AsciiString			m_startingUnits[MAX_MP_STARTING_UNITS];		///< template names of our multiplayer start units
	ProductionChangeMap			m_productionCostChanges;
	ProductionChangeMap			m_productionTimeChanges;
	ProductionVeterancyMap	m_productionVeterancyLevels;
	ScienceVec				m_intrinsicSciences;	///< sciences that this Player will always know
	AsciiString				m_purchaseScienceCommandSetRank1;		///< the command set we'll use when we want to purchase sciences
	AsciiString				m_purchaseScienceCommandSetRank3;		///< the command set we'll use when we want to purchase sciences
	AsciiString				m_purchaseScienceCommandSetRank8;		///< the command set we'll use when we want to purchase sciences

	AsciiString				m_specialPowerShortcutCommandSet;		///< the command set we'll use when we want to show the shortcut to the special powers
	AsciiString				m_specialPowerShortcutWinName;			///< The name of the window we'll be using for the shortcut bar
	Int								m_specialPowerShortcutButtonCount;	///< The number of buttons located on the shortcut bar
	AsciiString				m_loadScreenMusic;									///< the load screen music we want to play
	AsciiString				m_scoreScreenMusic;									///< the score screen music we want to play
	AsciiString				m_tooltip;								///< The tooltip describing this player template
	Bool							m_observer;
	Bool							m_playableSide;
  Bool              m_oldFaction;                       ///< Faction existed in the original Generals

	Int								m_intrinsicSPP;

	AsciiString			m_scoreScreenImage;			///< Image that will be shown on the score screen
	AsciiString			m_loadScreenImage;

	AsciiString			m_headWaterMark;				///< Image that will be the background on the observer control bar
	AsciiString			m_flagWaterMark;				///< Imabe that will be the background on the observer control bar
	AsciiString			m_enabledImage;					///< enable button image
	//AsciiString			m_disabledImage;				///< disabled button image
	//AsciiString			m_hiliteImage;					///< hilite button image
	//AsciiString			m_pushedImage;					///< pushed button image
	AsciiString			m_sideIconImage;				///< The little icon we show on game info screens for the sides
	AsciiString			m_generalImage;				///< The icon overlayed on the rank image in My Persona

	AsciiString			m_beaconTemplate;				///< ThingTemplate name for beacons

	AsciiString m_strGeneralFeatures;		///< used in loadscreens
	AsciiString m_strMedallionNormal;
	AsciiString m_strMedallionHilite;
	AsciiString m_strMedallionSelected;

	Int									m_ra3TechPointsPerSecond;		///< OpenCNC (Red Alert 3): getRA3TechPointsPerSecond
	AsciiString					m_ra3SpellBook;							///< OpenCNC (Red Alert 3): getRA3SpellBook
	Bool								m_ra3PowerOutageKeepsRadar = FALSE;	///< OpenCNC (Red Alert 3, XSD fixes package 1): getRA3PowerOutageKeepsRadar
	std::vector<RA3TechUpgrade> m_ra3TechUpgrades;			///< OpenCNC (Red Alert 3): getRA3TechUpgrades
	std::vector<AsciiString>		m_ra3InitialUpgrades;		///< OpenCNC (Red Alert 3, E220 12-08, 10'-e FACTION_UPGRADE): getRA3InitialUpgrades
	RA3Threat						m_ra3Threat;								///< OpenCNC (Red Alert 3): getRA3Threat
	AsciiString					m_ra3ThreatEffects[3];			///< OpenCNC (Red Alert 3, R6.9 (4)): getRA3ThreatEffects
	RA3RedAlert					m_ra3RedAlert;							///< OpenCNC (Red Alert 3, R6.9 (4)): getRA3RedAlert
	std::vector<RA3TechBonus> m_ra3TechBonuses;				///< OpenCNC (Red Alert 3): getRA3TechBonuses
};

// ----------------------------------------------------------------------------------------------
/**
	This is a singleton class that maintains the list of PlayerTemplates.
*/
class PlayerTemplateStore : public SubsystemInterface
{
public:

	PlayerTemplateStore();
	virtual ~PlayerTemplateStore() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override;

	static void parsePlayerTemplateDefinition( INI* ini );

	const PlayerTemplate* getNthPlayerTemplate(Int i) const;
	const PlayerTemplate* findPlayerTemplate(NameKeyType namekey) const;
	Int getPlayerTemplateCount() const { return m_playerTemplates.size(); }
	Int getTemplateNumByName(AsciiString name) const;

	// This function will fill outStringList with all the sides found in all the templates
	void getAllSideStrings(AsciiStringList *outStringList);

private:

	typedef std::vector<PlayerTemplate> PlayerTemplateVector;

	PlayerTemplateVector m_playerTemplates;
};

// ----------------------------------------------------------------------------------------------
extern PlayerTemplateStore *ThePlayerTemplateStore;	///< singleton instance of PlayerTemplateStore
