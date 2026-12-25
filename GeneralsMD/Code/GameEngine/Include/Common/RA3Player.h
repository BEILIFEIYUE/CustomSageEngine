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

class RA3PlayerTech;
class RA3PlayerTechManager;
class RA3RedAlertManager;
class RA3UpgradeTemplate;
enum RA3UpgradeStatusType CPP_11(: Int);

//-------------------------------------------------------------------------------------------------
class RA3Player : public Player
{
public:
	RA3Player( Int playerIndex );
	virtual ~RA3Player() override;

	virtual Bool hasExtendedPlayer() const override { return TRUE; }
	static RA3Player *of( Player *player ) { return player != nullptr && player->hasExtendedPlayer() ? static_cast<RA3Player *>( player ) : nullptr; }
	static const RA3Player *of( const Player *player ) { return player != nullptr && player->hasExtendedPlayer() ? static_cast<const RA3Player *>( player ) : nullptr; }
	/// his technologies; nullptr: not a Red Alert 3 player
	static RA3PlayerTechManager *techManagerOf( Player *player ) { RA3Player *p = of( player ); return p != nullptr ? p->getRA3PlayerTechManager() : nullptr; }
	static const RA3PlayerTechManager *techManagerOf( const Player *player ) { const RA3Player *p = of( player ); return p != nullptr ? p->getRA3PlayerTechManager() : nullptr; }

	virtual void init( const PlayerTemplate *pt ) override;
	virtual void update() override;
	virtual Bool allowedToBuild( const ThingTemplate *tmplate ) const override;
	virtual Bool canBuildMoreOfType( const ThingTemplate *whatToBuild ) const override;
	virtual void onUpgradeRemoved() override;
	virtual Bool addSkillPointsForKill( const Object *killer, const Object *victim ) override;
	virtual Bool hasRadar() const override;
	virtual UnsignedInt scaleIncome( UnsignedInt amount ) override;		///< cheatScaled, then the scripts' money cap
	UnsignedInt cheatScaled( UnsignedInt amount );
	virtual Bool seesStealthed( const Object *obj ) const override;
	virtual void setDefaultTeam() override;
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
	/// OpenCNC (Red Alert 3, R6.9 (2)): a spy's radar freeze on him (counted: while any lasts he has no radar)
	void freezeRA3Radar(Bool on) { m_ra3RadarFrozen += on ? 1 : (m_ra3RadarFrozen > 0 ? -1 : 0); }
	/// (6EB030, 7C9890, 839170 with 12) from's enemies and the neutral players: their radars jammed there, or stopped, to that frame
	static void jamRA3Radar(const Player *from, UnsignedInt until, const Coord3D &at, Real radius);
	static void hackRA3Radar(const Player *from, UnsignedInt until);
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
	/// OpenCNC (Red Alert 3, R8.2): what the ore his miners bring is multiplied by (a skirmish AI's ResourceMultiplierCheat;
	/// 1 otherwise). Not saved: his AI sets it again (RA3AIPlayer)
	Real getRA3IncomeMultiplier() const { return m_ra3IncomeMultiplier; }
	void setRA3IncomeMultiplier(Real m) { m_ra3IncomeMultiplier = m; }
	/// OpenCNC (rules 4, E83 / Phase 1B-3; 83B0C0, E1 + E2) the player's low-power build/unpack speed rate
	Real ra3PowerRate() const;
	/// OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings 0x841590, SkirmishSettings 0x7DF870 / 0x79DCC0, E1 + E2)
	Bool isRA3ShareResources() const { return m_ra3ShareResources; }
	void setRA3ShareResources(Bool on) { m_ra3ShareResources = on; }
	Int getRA3HandicapPercent() const { return m_ra3HandicapPercent; }
	void setRA3HandicapPercent(Int pct) { m_ra3HandicapPercent = pct; }

	/// OpenCNC (rules 4, E219 12-08, 10'-d POWERDOWN_ALL: R47T-14, E3; 845320 -> 841E40, E1) a Tesla coil's notify tail powers the player's
	/// objects down again (the low-power callback on each); Red Alert 3, rules 4 only (else nothing)
	static void switchPowerOf( Object *building );		///< its player turns it off, or on again (0x850350)
	void ra3PowerDownAll();

	/**
	    OpenCNC (rules 4, GD-1; IDA 4D7D70 -> 83B740, E2; the user 11-28 20:23 from the original) GameDependency's "does the player
	    have it" (RequiredObject: the objects' prerequisites, the upgrades' and the abilities' RA3RequiredObjects): each template's
	    count on its own (83B740 is asked once for each), of the player's objects equivalent to it (7E43F0: isEquivalentTo) that
	    count (ra3DepCounts). GGC_RA3_DEP_HASOBJ_OLD=1 (or not rules 4: ra3DepHasObjOn): countObjectsByThingTemplate with
	    oldIgnoreDead / oldIgnoreUnderConstruction, as before
	*/
	void ra3DepCountObjects( Int numTmplates, const ThingTemplate* const * things, Int *counts, Bool oldIgnoreDead, Bool oldIgnoreUnderConstruction ) const;
	static Bool ra3DepHasObjOn();
	/// (GD-1) 83B740's tests: not about to die (+0x471 bit 0), not under construction (UNDER_CONSTRUCTION 2: ours without Red
	/// Alert 3's UNPACKING; ours marks a building unpacking where it was put down under construction too), not powered down by
	/// its player (107, the context's byte 0: every caller's), not unpacking with KindOf ACTIVATE_AFTER_UNPACK (162 / 149), not
	/// out of the world (55), not disabled by EMP (+0x26C bit 2, E0), not USER_PARALYZED (145; ours the PARALYZED disable too)
	static Bool ra3DepCounts( const Object *obj );

	/// OpenCNC (Phase 1B-3, GGC_RA3_INFILTRATE_HELPER_OLD: 8503C0 / 849150 / 83B0C0, E1 + E2) the objects that hold his power off (+0x20 list)
	void addEnergyDisabler( UnsignedInt id );
	void removeEnergyDisabler( UnsignedInt id );

	/// OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings SharedMoneyTransactionCategories, 0x8493A0 / 0x841590, E1 + E2)
	void depositRA3Category(UnsignedInt amountToDeposit, Int category, Bool playSound = TRUE, Bool trackIncome = TRUE);

	/// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: R50C-4, 8493A0 E1) an amount with a fraction (a miner's step x its rate): the whole
	/// of it with the fraction kept from before; the new fraction kept for the next (floor). Only the refinery's step payment uses it
	UnsignedInt ra3Whole( Real amount );
	/// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 AI_CHEAT_ALLINCOME: R51-57 = R51E-45 / -47, E2) while one lives, deposits are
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
	virtual AIPlayer *createAI( Bool skirmish ) override;
	virtual SkirmishAI *createSkirmishAI() override;
	virtual Bool hasPrerequisitesFor( const ThingTemplate *tmplate ) const override;
	virtual Bool powerOutageStopsRadar() const override;
	virtual ObjectIterateFunc getPowerDisableFunc() const override;
	virtual Bool staysDead() const override;
	virtual void onObjectCaptured( Object *obj ) override;
	virtual void onObjectBuilt( Object *obj, Bool byProducer ) override;
	virtual XferVersion getXferVersion() const override { return 17; }
	virtual void xferExtension( Xfer *xfer, XferVersion version ) override;

private:
	void resetExtension();									///< init's, before the base's
	void initManagers( const PlayerTemplate *pt );			///< ... after it

	RA3PlayerTechManager *m_ra3PlayerTechManager;	///< Standalone RA3 / Uprising PlayerTechManager (nullptr in ZH)
	RA3RedAlertManager *m_ra3RedAlertManager;	///< Standalone RA3 / Uprising RedAlertManager (nullptr in ZH)
	Int										m_ra3RadarFrozen;				///< (SAVE) OpenCNC (Red Alert 3, R6.9): freezeRA3Radar
	struct RadarJam { UnsignedInt until; Real x, y, radius; };
	Bool ra3RadarJammed() const;
	void ra3RadarEdge(Bool had);					///< (7D31AE) the radar's sound, if it has come or gone
	std::vector<RadarJam> m_ra3RadarJams;			///< (SAVE, version 16) jamRA3Radar
	UnsignedInt m_ra3ScanTime = 0;					///< (SAVE, version 17) setRA3ScanTime
	UnsignedInt m_ra3RadarHacked = 0;				///< (SAVE, version 16) hackRA3Radar: the last frame of it; 0: none
	Real									m_ra3IncomeMultiplier;	///< OpenCNC (Red Alert 3, R8.2): getRA3IncomeMultiplier
	Bool									m_ra3ShareResources = FALSE;	///< (SAVE, version 13) OpenCNC (rules 4, Phase 1C: 0x841590)
	Int										m_ra3HandicapPercent = 0;		///< (SAVE, version 13) OpenCNC (rules 4, Phase 1C: 0x7DF870 / 0x79DCC0)
	std::vector<UnsignedInt> m_ra3EnergyDisablers;	///< (SAVE, version 15) addEnergyDisabler
	Real m_ra3Fraction = 0.0f;						///< (SAVE, version 15) OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: 8493A0's +16) what ra3Whole kept back
	Int m_ra3CostBuilt = 0;							///< getRA3Efficiency
	Int m_ra3CostDestroyed = 0;
	static Int s_ra3NoCheat;						///< (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) NoCheatScope's count
};
