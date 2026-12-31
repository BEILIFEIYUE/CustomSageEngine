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

// FILE: RA3Player.h
// Desc: Red Alert 3's player: its technologies and red alert managers, its rules for building, power and income

#pragma once

#include "Common/Player.h"

#include <map>

class RA3PlayerTech;
class RA3PlayerTechManager;
class RA3RedAlertManager;
class RA3UpgradeTemplate;
class WeaponObjectFilter;
enum RA3UpgradeStatusType CPP_11(: Int);

//-------------------------------------------------------------------------------------------------
class RA3Player : public Player
{
public:
	static Int slotOf( const Player *player );	///< the slot he plays, -1 none
	RA3Player( Int playerIndex );
	virtual ~RA3Player() override;

	virtual Bool hasExtendedPlayer() const override { return TRUE; }
	/// (+4852, +4884, +4888) his aircraft of a limited number (KindOf 266), the places for them, and how many he has and makes. Who writes it:
	/// RA3ParkingPlaceBehavior. known: FALSE, loaded from a save without it
	struct AircraftBook { Int places = 0; Int count = 0; std::vector<ObjectID> planes; Bool known = TRUE; };
	AircraftBook &aircraftBook() { return m_aircraftBook; }

	static RA3Player *of( Player *player ) { return player != nullptr && player->hasExtendedPlayer() ? static_cast<RA3Player *>( player ) : nullptr; }
	static const RA3Player *of( const Player *player ) { return player != nullptr && player->hasExtendedPlayer() ? static_cast<const RA3Player *>( player ) : nullptr; }
	/// his technologies; nullptr: not a Red Alert 3 player
	static RA3PlayerTechManager *techManagerOf( Player *player ) { RA3Player *p = of( player ); return p != nullptr ? p->getRA3PlayerTechManager() : nullptr; }
	static const RA3PlayerTechManager *techManagerOf( const Player *player ) { const RA3Player *p = of( player ); return p != nullptr ? p->getRA3PlayerTechManager() : nullptr; }

	virtual void init( const PlayerTemplate *pt ) override;
	virtual void update() override;
	virtual Bool allowedToBuild( const ThingTemplate *tmplate ) const override;
	virtual Bool canBuildMoreOfType( const ThingTemplate *whatToBuild ) const override;
	Bool ownsAny( const ThingTemplate *what ) const;			///< 844DF0: one of it lives, units too, finished or not, a CLONED one left out
	Bool hasAllOfType( const ThingTemplate *what ) const;		///< as many as its MaxSimultaneousOfType lets him have, what waits in his queues left out
	Bool hasNothingLeft() const;								///< 570FF0: nothing that keeps him in the game (RA3VictoryConditions.cpp)
	virtual Bool addSkillPointsForKill( const Object *killer, const Object *victim ) override;
	virtual Bool hasRadar() const override;
	virtual UnsignedInt scaleIncome( UnsignedInt amount ) override;		///< cheatScaled, then the scripts' money cap
	UnsignedInt cheatScaled( UnsignedInt amount );
	Real incomeScale( Int category ) const;
	virtual Bool seesStealthed( const Object *obj ) const override;
	virtual void setDefaultTeam() override;

	// objects, teams (08)
	virtual void initFromDict( const Dict *d ) override;							///< 8562F0
	virtual void becomingTeamMember( Object *obj, Bool yes ) override;				///< 78DBB0's part of the player's: 7191D0
	virtual void becomingLocalPlayer( Bool yes ) override;							///< 849E50
	virtual void onUnitCreated( Object *factory, Object *unit ) override;			///< 84D460
	virtual void onStructureCreated( Object *builder, Object *structure ) override;	///< 84A0B0
	virtual void onStructureConstructionComplete( Object *builder, Object *structure, Bool isRebuild ) override;	///< 838AB0
	virtual void killPlayer() override;												///< 84D4E0
	virtual void transferAssetsFromThat( Player *that ) override;					///< 852670
	virtual void processSelectTeamGameMessage( Int hotkeyNum ) override;			///< 83ECC0
	virtual void processCreateTeamGameMessage( Int hotkeyNum, const GameMessage *msg ) override;	///< 845810
	virtual void processAddTeamGameMessage( Int hotkeyNum ) override;				///< 83EDD0
	/// what he has selected and can be told: the ones an AIGroup would take (an AI, a structure, ALWAYS_SELECTABLE), each once
	std::vector<ObjectID> getSelectedIDs() const;
	void selectToo( const Object *obj );
	AIPlayer *getEngineAI() const { return m_ai; }
	void deselect( const Object *obj );
	void selectOnly( const Object *obj );			///< nullptr: nothing is selected
	/// FALSE: whoever places a building puts it in the pathfinder's map, and its completion leaves that alone (838AB0, 775270)
	static Bool footprintWhenBuilt();
	// Only Generals' scripts and its skirmish AI call these: Red Alert 3's scripts have their own (RA3ScriptOps.inl)
	virtual void onStructureUndone( Object * ) override { }
	virtual void setUnitsShouldHunt( Bool, CommandSourceType ) override { }
	virtual void sellEverythingUnderTheSun() override { }
	virtual void garrisonAllUnits( CommandSourceType ) override { }
	virtual void ungarrisonAllUnits( CommandSourceType ) override { }
	virtual void setUnitsShouldIdleOrResume( Bool ) override { }
	// objects, teams (08)

	// economy, tech, powers (07)
	virtual Bool canBuild( const ThingTemplate *tmplate ) const override;
	virtual GameDifficulty getPlayerDifficulty() const override;					///< 8389A0
	virtual void friend_applyDifficultyBonusesForObject( Object *obj, Bool apply ) const override;
	virtual void onPowerBrownOutChange( Bool brownOut ) override;					///< 845320
	virtual void addRadar( Bool ) override { }		// (Generals' RadarUpgrade's: here the producers)
	virtual void removeRadar( Bool ) override { }
	void addRadarProducer( ObjectID id );											///< 84D920: once each
	void removeRadarProducer( ObjectID id );										///< 84A580
	static Bool radarProducersOn();
	/// (849220, 8493A0, E1) his money in the tally as it goes and comes: what he pays counts as spent, a production cancelled takes that off again
	/// (the kind 9), any other income counts as earned. Not so a sale, a script's money and the start's. CSE_RA3_SPENT_WHEN_PAID_OLD=1, and the
	/// other games: only the money moves, and a building's price counts as spent when it is complete
	static Bool countsWhenPaid();
	static UnsignedInt pay( Player *player, UnsignedInt money, Bool playSound = TRUE );		///< what he paid
	static void payBack( Player *player, UnsignedInt money, Bool playSound = TRUE, Bool trackIncome = TRUE );
	static void gain( Player *player, UnsignedInt money, Bool playSound = TRUE, Bool trackIncome = TRUE );
	virtual void disableRadar() override { }		// (onPowerBrownOutChange's: nothing else asks for them)
	virtual void enableRadar() override { }
	virtual UnsignedInt getSupplyBoxValue() override;								///< 838B20
	virtual void resetRank() override { }
	/// (84D570, E1) the kill's BountyValue (the object's +132) by the rate goes to the killer's player; no object of the data has one
	virtual void doBountyForKill( const Object *, const Object * ) override { }

	// His technologies, ranks and points, player upgrades and shared powers' timers are RA3PlayerTechManager's (854300, 83C320, 84D7C0,
	// 84A2D0, 8452D0, 8455D0, 845430): Generals' sciences, UpgradeTemplates and SpecialPowerTemplates are never his
	virtual Bool hasScience( ScienceType ) const override { return FALSE; }
	virtual Bool isScienceDisabled( ScienceType ) const override { return FALSE; }
	virtual Bool isScienceHidden( ScienceType ) const override { return FALSE; }
	virtual void setScienceAvailability( ScienceType, ScienceAvailabilityType ) override { }
	virtual ScienceAvailabilityType getScienceAvailabilityTypeFromString( const AsciiString & ) override { return SCIENCE_AVAILABILITY_INVALID; }
	virtual Bool hasPrereqsForScience( ScienceType ) const override { return FALSE; }
	virtual Bool isCapableOfPurchasingScience( ScienceType ) const override { return FALSE; }
	virtual Bool attemptToPurchaseScience( ScienceType ) override { return FALSE; }
	virtual Bool grantScience( ScienceType ) override { return FALSE; }
	virtual void addSciencePurchasePoints( Int ) override { }
	virtual Bool addSkillPoints( Int ) override { return FALSE; }
	virtual Bool setRankLevel( Int ) override { return FALSE; }
	virtual void resetSciences() override { }
	virtual Bool hasUpgradeComplete( const UpgradeTemplate * ) const override { return FALSE; }
	virtual Bool hasUpgradeComplete( const UpgradeMaskType & ) const override { return FALSE; }
	virtual Bool hasUpgradeInProduction( const UpgradeTemplate * ) override { return FALSE; }
	virtual Upgrade *addUpgrade( const UpgradeTemplate *, UpgradeStatusType ) override { return nullptr; }
	virtual Upgrade *findUpgrade( const UpgradeTemplate * ) override { return nullptr; }
	virtual void removeUpgrade( const UpgradeTemplate * ) override { }
	virtual void onUpgradeCompleted( const UpgradeTemplate * ) override { }
	virtual void addNewSharedSpecialPowerTimer( const SpecialPowerTemplate *, UnsignedInt ) override { }
	virtual void expressSpecialPowerReadyFrame( const SpecialPowerTemplate *, UnsignedInt ) override { }
	virtual void resetOrStartSpecialPowerReadyFrame( const SpecialPowerTemplate * ) override { }
	virtual UnsignedInt getOrStartSpecialPowerReadyFrame( const SpecialPowerTemplate * ) override { return 0; }

	// Generals' command bar's shortcuts and its Strategy Center: nothing of this game has them
	virtual Object *findMostReadyShortcutSpecialPowerOfType( SpecialPowerType ) override { return nullptr; }
	virtual Object *findMostReadyShortcutWeaponForThing( const ThingTemplate *, UnsignedInt &percent ) override { percent = 0; return nullptr; }
	virtual Object *findMostReadyShortcutSpecialPowerForThing( const ThingTemplate *, UnsignedInt &percent ) override { percent = 0; return nullptr; }
	virtual Bool hasAnyShortcutSpecialPower() override { return FALSE; }
	virtual Int countReadyShortcutSpecialPowersOfType( SpecialPowerType ) override { return 0; }
	virtual void changeBattlePlan( BattlePlanStatus, Int, const BattlePlanBonusesData * ) override { }
	virtual Int getBattlePlansActiveSpecific( BattlePlanStatus ) const override { return 0; }
	virtual void applyBattlePlanBonusesForObject( Object * ) const override { }
	virtual void removeBattlePlanBonusesForObject( Object * ) const override { }
	virtual void applyBattlePlanBonusesForPlayerObjects( const BattlePlanBonusesData * ) override { }
	virtual Bool doesObjectQualifyForBattlePlan( Object * ) const override { return FALSE; }

	// A PlayerTemplate of this game says no costs, times or veterancy of its own for a thing; the table of a CostModifierUpgrade's
	// discounts (83EF50, written by 859430 and 857100) stays empty, as no object of the data has that module
	virtual void addKindOfProductionCostChange( KindOfMaskType, Real ) override { }
	virtual void removeKindOfProductionCostChange( KindOfMaskType, Real ) override { }
	virtual Real getProductionCostChangeBasedOnKindOf( KindOfMaskType ) const override { return 1.0f; }
	virtual Real getProductionCostChangePercent( AsciiString ) const override { return 0.0f; }
	virtual Real getProductionTimeChangePercent( AsciiString ) const override { return 0.0f; }
	virtual VeterancyLevel getProductionVeterancyLevel( AsciiString ) const override { return LEVEL_FIRST; }

protected:
	virtual Bool addScience( ScienceType ) override { return FALSE; }
	virtual void deleteUpgradeList() override { }

private:
	Bool hasRadarSource() const;			///< hasRadar, but for a spy's freeze and the jams
	Bool hasUnique( const ThingTemplate *tmplate ) const;
	void giveAIUpgrade( Object *obj ) const;
	Int aiLevel() const;
	std::vector<ObjectID> m_radarProducers;	///< (4836) not saved: each RA3RadarBehavior says it again when loaded

public:
	// economy, tech, powers (07)

	/// (83D720, 852670) whom others of his may take units from, and who gets what an ally leaves him
	Team *getSpareTeam() const;
	/// (83B300) the team that gets what he is given, takes, or has made for him: that one. CSE_RA3_GIVEN_TEAM_OLD=1, and the Tiberium games: his default one
	static Team *givenTeam( const Player *player );
	/// (84A940) whether he stands so to the other: to the team that one gets things in; but once a script has set how he stands to any team at all, to one
	/// or another of the other's teams (so he can be an ally and an enemy at once). (The original works it out as a relation is set, not as it is asked)
	Bool standsTo( Player *other, Relationship what ) const;
	/// (7C0650, 7AF3C0) ... what an object of his has made by an object creation list: his computer's own team if the object is of it
	static Team *madeTeam( const Object *maker );
	/// (73E390 with 6DE1E0) what a factory makes joins the factory's own team. CSE_RA3_MAKER_TEAM_OLD=1: its player's default one
	static Team *factoryTeam( const Object *factory );
	Team *getScriptTeam() const;		///< "team<Name>": the map scripts' (a computer player's default team is its AI's)

	/// Standalone Red Alert 3 / Uprising PlayerTechManager & RedAlertManager
	RA3PlayerTechManager *getRA3PlayerTechManager() { return m_ra3PlayerTechManager; }
	const RA3PlayerTechManager *getRA3PlayerTechManager() const { return m_ra3PlayerTechManager; }
	RA3RedAlertManager *getRA3RedAlertManager() { return m_ra3RedAlertManager; }
	const RA3RedAlertManager *getRA3RedAlertManager() const { return m_ra3RedAlertManager; }

	Bool hasRA3Tech(const RA3PlayerTech *tech) const;
	Bool hasRA3UpgradeComplete(const RA3UpgradeTemplate *upgradeTemplate) const;
	Bool hasRA3UpgradeInProduction(const RA3UpgradeTemplate *upgradeTemplate) const;
	void addRA3Upgrade(const RA3UpgradeTemplate *upgradeTemplate, RA3UpgradeStatusType status);
	void removeRA3Upgrade(const RA3UpgradeTemplate *upgradeTemplate);

	Real getRA3Threat() const;
	Int getRA3ThreatLevel() const;
	void addRA3Threat(Real amount);
	void setRA3Threat(Real threat);
	ObjectID getRA3SpellBook() const;
	/// CustomSageEngine (Red Alert 3, R6.9 (2)): a spy's radar freeze on him (counted: while any lasts he has no radar)
	void freezeRA3Radar(Bool on) { m_ra3RadarFrozen += on ? 1 : (m_ra3RadarFrozen > 0 ? -1 : 0); }
	/// (6EB030, 7C9890, 839170 with 12) from's enemies and the neutral players: their radars jammed there, or stopped, to that frame
	static void jamRA3Radar(const Player *from, UnsignedInt until, const Coord3D &at, Real radius);
	static void hackRA3Radar(const Player *from, UnsignedInt until);
	void takeRadarJam(UnsignedInt until);		///< (750600) him alone, everywhere: a spy's
	void resetRA3RadarAttacks(UnsignedInt infoWarMask);	///< (CC3 1.9 0x603AD8 / 0x4C0493) clear jam/freeze/hack per InfoWarType bits
	Bool isRA3RadarHacked() const { return m_ra3RadarHacked != 0; }
	/// (4DBFA0, B198A0) the seconds left of the first jam, rounded up; 0: no radar taken by one
	UnsignedInt ra3RadarJamSeconds() const;
	/// (8388A0; 494E48, 494E41) how long the last scan of the map takes; 0: he has never scanned. As the original's it is never
	/// cleared: who has scanned once also sees what another's later scan has found (an original bug, kept)
	void setRA3ScanTime(UnsignedInt frames) { m_ra3ScanTime = frames; }
	UnsignedInt getRA3ScanTime() const { return m_ra3ScanTime; }
	void setRA3SpellBook(ObjectID id);
	Real getRA3ThreatModifier(Int attribute) const;
	void activateRA3RedAlert();
	Bool isRA3RedAlert() const;
	/// (85C840, 8662C0: the score's +320) what the enemy units he destroyed cost / what the units he made cost; not saved:
	/// only a Commander's Challenge asks, and it cannot be saved (A90E60)
	Real getRA3Efficiency() const;
	void ra3StorePush(const AsciiString &name);
	UnsignedInt ra3StoreCount() const;
	AsciiString ra3StorePop();
	Real getRA3RedAlertModifier(Int attribute) const;
	Real getRA3ProductionCostScale() const;
	Real getRA3ProductionBonus(Int which) const;
	/// CustomSageEngine (Red Alert 3, R8.2): what the ore his miners bring is multiplied by (a skirmish AI's ResourceMultiplierCheat;
	/// 1 otherwise). Not saved: his AI sets it again (RA3AIPlayer)
	Real getRA3IncomeMultiplier() const { return m_ra3IncomeMultiplier; }
	void setRA3IncomeMultiplier(Real m) { m_ra3IncomeMultiplier = m; }
	/// CustomSageEngine (rules 4, E83 / Phase 1B-3; 83B0C0, E1 + E2) the player's low-power build/unpack speed rate
	Real ra3PowerRate() const;
	/// CustomSageEngine (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings 0x841590, SkirmishSettings 0x7DF870 / 0x79DCC0, E1 + E2)
	Bool isRA3ShareResources() const { return m_ra3ShareResources; }
	void setRA3ShareResources(Bool on) { m_ra3ShareResources = on; }
	Int getRA3HandicapPercent() const { return m_ra3HandicapPercent; }
	void setRA3HandicapPercent(Int pct) { m_ra3HandicapPercent = pct; }
	Bool mayBuildBy( const Player *owner ) const;				///< 4E4120: whether that player's build areas are his to build in
	static Bool pausePersonalityOn();									///< CSE_RA3_PAUSE_PERSONALITY_OLD
	Bool hasRA3ScoutedPlayer( Int playerIndex ) const;					///< 0x838F40 (+0x1348)
	void setRA3ScoutedPlayer( Int playerIndex );						///< 0x838F50 (+0x1348)
	static UnicodeString ra3PersonalityUIName( const Player *player );	///< 0x880C40 Rec_orHero
	static UnicodeString ra3SlotDisplayName( const Player *player );	///< 0x645900 / Uprising 0x64E5D0 Rec_orSpace
	static UnicodeString ra3DefeatedDisplayName( const Player *player );///< 0xA92520
	/// (4736, 4732) the marks he has set for his allies, the newest first; saved, version 22
	struct AllySignal { Int number; ObjectID marker; UnicodeString text; };		///< (the text: version 23)
	std::vector<AllySignal> m_allySignals;
	Int m_nextSignal = 0;
	void openBuildAreas( UnsignedInt owners, Bool open );		///< 83C170, a script's: those players' (a bit each)

	/// CustomSageEngine (rules 4, E219 12-08, 10'-d POWERDOWN_ALL: R47T-14, E3; 845320 -> 841E40, E1) a Tesla coil's notify tail powers the player's
	/// objects down again (the low-power callback on each); Red Alert 3, rules 4 only (else nothing)
	static void switchPowerOf( Object *building );		///< its player turns it off, or on again (0x850350)
	static void turnPowerOf( Object *building, Bool off );		///< (7C2E80)
	void ra3PowerDownAll();

	/**
	    CustomSageEngine (rules 4, GD-1; IDA 4D7D70 -> 83B740, E2; the user 11-28 20:23 from the original) GameDependency's "does the player
	    have it" (RequiredObject: the objects' prerequisites, the upgrades' and the abilities' RA3RequiredObjects): each template's
	    count on its own (83B740 is asked once for each), of the player's objects equivalent to it (7E43F0: isEquivalentTo) that
	    count (ra3DepCounts). CSE_RA3_DEP_HASOBJ_OLD=1 (or not rules 4: ra3DepHasObjOn): countObjectsByThingTemplate with
	    oldIgnoreDead / oldIgnoreUnderConstruction, as before
	*/
	void ra3DepCountObjects( Int numTmplates, const ThingTemplate* const * things, Int *counts, Bool oldIgnoreDead, Bool oldIgnoreUnderConstruction, Bool orSwitchedOff = FALSE ) const;
	static Bool ra3DepHasObjOn();
	/// (GD-1) 83B740's tests: not about to die (+0x471 bit 0), not under construction (UNDER_CONSTRUCTION 2: ours without Red
	/// Alert 3's UNPACKING; ours marks a building unpacking where it was put down under construction too), not powered down by
	/// its player (107, the context's byte 0: every caller's), not unpacking with KindOf ACTIVATE_AFTER_UNPACK (162 / 149), not
	/// out of the world (55), not disabled by EMP (+0x26C bit 2, E0), not USER_PARALYZED (145; ours the PARALYZED disable too)
	static Bool ra3DepCounts( const Object *obj, Bool orSwitchedOff = FALSE );		///< orSwitchedOff: its power is not asked

	/// CustomSageEngine (Phase 1B-3, CSE_RA3_INFILTRATE_HELPER_OLD: 8503C0 / 849150 / 83B0C0, E1 + E2) the objects that hold his power off (+0x20 list)
	void addEnergyDisabler( UnsignedInt id );
	void removeEnergyDisabler( UnsignedInt id );

	/// CustomSageEngine (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings SharedMoneyTransactionCategories, 0x8493A0 / 0x841590, E1 + E2)
	void depositRA3Category(UnsignedInt amountToDeposit, Int category, Bool playSound = TRUE, Bool trackIncome = TRUE);
	/// (8493A0, 841250) an income of a category (MoneyTransactionCategory), before what multiplies it; what he got himself
	UnsignedInt earn(UnsignedInt worth, Int category, Bool playSound = TRUE, Bool trackIncome = TRUE);
	Bool sharesWith( const RA3Player &other ) const;
	/// (89AB20, 88F430) what his miners and his AUTO_DEPOSITs have brought in the last 90 seconds
	Real getIncomeOfLate() const;
	/// (8493A0: +4, +8; 8523D0) how much of an income there is room for under his cap: a script's, else his PlayerTemplate's MoneyCap
	UnsignedInt underMoneyCap(UnsignedInt income) const;

	/// CustomSageEngine (rules 4, E234 12-12, P1 REFINE_STEP: R50C-4, 8493A0 E1) an amount with a fraction (a miner's step x its rate): the whole
	/// of it with the fraction kept from before; the new fraction kept for the next (floor). Only the refinery's step payment uses it
	UnsignedInt ra3Whole( Real amount );
	/// CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 AI_CHEAT_ALLINCOME: R51-57 = R51E-45 / -47, E2) while one lives, deposits are
	/// not multiplied by the player's AI cheat (the original's 841250 leaves out the transaction types 1 STARTING_CASH, 7 CASH_CHEAT, 20
	/// SCRIPTED_MONEY_ACTION; ours: the scenarios' and the scripts' money; and the harvesters' pay, whose rate has the cheat already:
	/// SupplyCenterDockUpdate). The starting cash is put in before the AI's start sets its cheat (still 1 then)
	static void holdCheat( Bool hold ) { s_ra3NoCheat += hold ? 1 : -1; }		///< (as a NoCheatScope, begun and ended apart)
	class NoCheatScope
	{
	public:
		NoCheatScope() { ++s_ra3NoCheat; }
		~NoCheatScope() { --s_ra3NoCheat; }
	};

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual AIPlayer *createAI( Bool skirmish ) override;
	virtual SkirmishAI *createSkirmishAI() override;
	virtual Bool hasPrerequisitesFor( const ThingTemplate *tmplate ) const override;
	virtual Bool powerOutageStopsRadar() const override;
	virtual ObjectIterateFunc getPowerDisableFunc() const override;
	virtual Bool staysDead() const override;
	virtual void onObjectCaptured( Object *obj ) override;
	virtual void onObjectBuilt( Object *obj, Bool byProducer ) override;

public:
	/// (7B4480, 850D40) a spy in one of his buildings: until that frame what joins him and passes the filter of the building's infiltration
	/// is paralyzed too
	void addLastingParalysis( const Object *building, const WeaponObjectFilter *units, UnsignedInt until );
	void addLastingDark( const Object *building, const WeaponObjectFilter *structures, UnsignedInt until );
	void onDefectedTo( Object *obj );						///< 7AEF3C
	Bool isInScriptsTeam( const Object *obj );				///< (854400) a computer player's: in one of the teams his engine AI's list holds

private:
	/// (the list at the original's +476) the filter is the data's: the building's template finds it again after a load
	/// what a spy has done that also takes those he gets while it lasts: stopped, or (dark) only shown without energy
	struct LastingParalysis { AsciiString building; const WeaponObjectFilter *units; UnsignedInt until; Bool dark = FALSE; };
	std::vector<LastingParalysis> m_ra3LastingParalysis;	///< (SAVE, version 19)
	void applyLastingEffects( Object *joined );				///< 84A020
	static Bool lastingOnDefection();
	void xferLastingEffects( Xfer *xfer );
	void showDisguise( Object *disguised ) const;			///< becomingLocalPlayer's

	void takeSkirmishTeams( Int skirmishNdx, const AsciiString &pname );	///< (08) initFromDict's
	void qualifyScript( Dict &teamDict, NameKeyType key ) const;			///< (08) ... and its
	void noteDeath();										///< (08) killPlayer's
	void takeTemplate( const PlayerTemplate &pt );			///< (08b) init's
	void takeNoTemplate();									///< (08b) ... for one without: the neutral player
	enum TeamsOf { ALL_TEAMS, SCRIPTS_TEAMS, OWN_TEAMS };
	void updateTeams( TeamsOf whose );						///< (08b) update's: their generic scripts
	Bool scriptsHold( const TeamPrototype *proto );			///< (08b) a computer player's: one of the map scripts' teams
	std::map<TeamPrototypeID, Bool> m_scriptsHold;			///< (08b) scriptsHold's answers: the map's, not saved
	void forUnitsAndBuildings( ObjectIterateFunc func, void *userData ) const;	///< (08b; 844D10 with 15) by their IDs
	static Bool startsAsOriginal();							///< (08b)
	void postRetaliationMode();								///< (08b) ... the client's option, when it has changed
	static void xferGeneralsNone( Xfer *xfer, Int part );	///< (08b) xfer's: the places of what only Generals' player has
	void xferTeamPrototypes( Xfer *xfer );					///< (08b)
	void xferBuildList( Xfer *xfer );						///< (08b)
	void xferExtension( Xfer *xfer, XferVersion version );	///< after the rest, versions 9 and up
	void resetExtension();									///< init's, before the rest
	void initManagers( const PlayerTemplate *pt );			///< ... after it

	RA3PlayerTechManager *m_ra3PlayerTechManager;	///< Standalone RA3 / Uprising PlayerTechManager (nullptr in ZH)
	RA3RedAlertManager *m_ra3RedAlertManager;	///< Standalone RA3 / Uprising RedAlertManager (nullptr in ZH)
	Int										m_ra3RadarFrozen;				///< (SAVE) CustomSageEngine (Red Alert 3, R6.9): freezeRA3Radar
	struct RadarJam { UnsignedInt until; Real x, y, radius; };
	Bool ra3RadarJammed() const;
	void ra3RadarEdge(Bool had);					///< (7D31AE) the radar's sound, if it has come or gone
	std::vector<RadarJam> m_ra3RadarJams;			///< (SAVE, version 16) jamRA3Radar
	AircraftBook m_aircraftBook;					///< (SAVE, version 24)
	Bool m_ra3ScoutedPlayers[MAX_PLAYER_COUNT];		///< (SAVE, version 25) 0x838F40 / 0x838F50 (+0x1348)
	UnsignedInt m_ra3NoSpotsSince = 0;				///< (1223, 845ED0) the frame it had more planes than places for them; 0: it has not
	UnsignedInt m_ra3ScanTime = 0;					///< (SAVE, version 17) setRA3ScanTime
	UnsignedInt m_ra3RadarHacked = 0;				///< (SAVE, version 16) hackRA3Radar: the last frame of it; 0: none
	struct Income { UnsignedInt frame; Real amount; };
	std::vector<Income>		m_ra3Incomes;			///< (SAVE, version 20) getIncomeOfLate
	void noteIncome( UnsignedInt amount, Int category );
	Real									m_ra3IncomeMultiplier;	///< CustomSageEngine (Red Alert 3, R8.2): getRA3IncomeMultiplier
	Bool									m_ra3ShareResources = FALSE;	///< (SAVE, version 13) CustomSageEngine (rules 4, Phase 1C: 0x841590)
	Int										m_ra3HandicapPercent = 0;		///< (SAVE, version 13) CustomSageEngine (rules 4, Phase 1C: 0x7DF870 / 0x79DCC0)
	std::vector<UnsignedInt> m_ra3EnergyDisablers;	///< (SAVE, version 15) addEnergyDisabler
	Real m_ra3Fraction = 0.0f;						///< (SAVE, version 15) CustomSageEngine (rules 4, E234 12-12, P1 REFINE_STEP: 8493A0's +16) what ra3Whole kept back
	UnsignedInt m_ra3ClosedAreas = 0;				///< (SAVE, version 21) openBuildAreas: the players whose areas are closed to him
	Int m_ra3CostBuilt = 0;							///< getRA3Efficiency
	Int m_ra3CostDestroyed = 0;
	static Int s_ra3NoCheat;						///< (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) NoCheatScope's count
};
