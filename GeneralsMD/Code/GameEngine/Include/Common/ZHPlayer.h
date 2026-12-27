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

// FILE: ZHPlayer.h
// Desc: Generals' and Zero Hour's player: its ranks and sciences, upgrades, battle plans, special power timers, scripts and skirmish AI

#pragma once

#include "Common/Player.h"

//-------------------------------------------------------------------------------------------------
class ZHPlayer : public Player
{
public:
	ZHPlayer( Int playerIndex );
	virtual ~ZHPlayer() override;

	static ZHPlayer *of( Player *player ) { return player != nullptr && !player->hasExtendedPlayer() ? static_cast<ZHPlayer *>( player ) : nullptr; }

	virtual void update() override;
	virtual void init(const PlayerTemplate* pt) override;
	virtual void initFromDict(const Dict* d) override;
	virtual void setDefaultTeam() override;
	virtual UnsignedInt getSupplyBoxValue() override;
	virtual Bool canBuild(const ThingTemplate *tmplate) const override;
	virtual Bool canBuildMoreOfType( const ThingTemplate *whatToBuild ) const override;
	virtual GameDifficulty getPlayerDifficulty() const override;
	virtual Object* findMostReadyShortcutSpecialPowerOfType( SpecialPowerType spType ) override;
	virtual Object* findMostReadyShortcutWeaponForThing( const ThingTemplate *thing, UnsignedInt &mostReadyPercentage ) override;
	virtual Object* findMostReadyShortcutSpecialPowerForThing( const ThingTemplate *thing, UnsignedInt &mostReadyPercentage ) override;
	virtual Bool hasAnyShortcutSpecialPower() override;
	virtual Int countReadyShortcutSpecialPowersOfType( SpecialPowerType spType ) override;
	virtual Bool hasScience(ScienceType t) const override;
	virtual Bool isScienceDisabled( ScienceType t ) const override;
	virtual Bool isScienceHidden( ScienceType t ) const override;
	virtual void setScienceAvailability( ScienceType science, ScienceAvailabilityType type ) override;
	virtual ScienceAvailabilityType getScienceAvailabilityTypeFromString( const AsciiString& name ) override;
	virtual Bool hasPrereqsForScience(ScienceType t) const override;
	virtual Bool hasUpgradeComplete( const UpgradeTemplate *upgradeTemplate ) const override;
	virtual Bool hasUpgradeComplete( const UpgradeMaskType& testMask ) const override;
	virtual Bool hasUpgradeInProduction( const UpgradeTemplate *upgradeTemplate ) override;
	virtual Upgrade *addUpgrade( const UpgradeTemplate *upgradeTemplate, UpgradeStatusType status ) override;
	virtual void removeUpgrade( const UpgradeTemplate *upgradeTemplate ) override;
	virtual Upgrade *findUpgrade( const UpgradeTemplate *upgradeTemplate ) override;
	virtual void onUpgradeCompleted( const UpgradeTemplate *upgradeTemplate ) override;
	virtual void onPowerBrownOutChange( Bool brownOut ) override;
	virtual void resetOrStartSpecialPowerReadyFrame( const SpecialPowerTemplate *temp ) override;
	virtual UnsignedInt getOrStartSpecialPowerReadyFrame( const SpecialPowerTemplate *temp) override;
	virtual void expressSpecialPowerReadyFrame( const SpecialPowerTemplate *temp, UnsignedInt frame ) override;
	virtual void addNewSharedSpecialPowerTimer( const SpecialPowerTemplate *temp, UnsignedInt frame ) override;
	virtual void addRadar( Bool disableProof ) override;
	virtual void removeRadar( Bool disableProof ) override;
	virtual void disableRadar() override;
	virtual void enableRadar() override;
	virtual Bool hasRadar() const override;
	virtual void changeBattlePlan( BattlePlanStatus plan, Int delta, const BattlePlanBonusesData *bonus ) override;
	virtual Int getBattlePlansActiveSpecific( BattlePlanStatus plan ) const override;
	virtual void applyBattlePlanBonusesForObject( Object *obj ) const override;
	virtual void removeBattlePlanBonusesForObject( Object *obj ) const override;
	virtual void applyBattlePlanBonusesForPlayerObjects( const BattlePlanBonusesData *bonus ) override;
	virtual Bool doesObjectQualifyForBattlePlan( Object *obj ) const override;
	virtual void friend_applyDifficultyBonusesForObject(Object* obj, Bool apply) const override;
	virtual void removeKindOfProductionCostChange(KindOfMaskType kindOf, Real percent) override;
	virtual void addKindOfProductionCostChange( KindOfMaskType kindOf, Real percent) override;
	virtual Real getProductionCostChangeBasedOnKindOf( KindOfMaskType kindOf ) const override;
	virtual Real getProductionCostChangePercent( AsciiString buildTemplateName ) const override;
	virtual Real getProductionTimeChangePercent( AsciiString buildTemplateName ) const override;
	virtual VeterancyLevel getProductionVeterancyLevel( AsciiString buildTemplateName ) const override;
	virtual void becomingTeamMember(Object *obj, Bool yes) override;
	virtual void becomingLocalPlayer(Bool yes) override;
	virtual void onUnitCreated( Object *factory, Object *unit ) override;
	virtual void onStructureConstructionComplete( Object *builder, Object *structure, Bool isRebuild ) override;
	virtual void onStructureUndone(Object *structure) override;
	virtual void setUnitsShouldHunt(Bool unitsShouldHunt, CommandSourceType source) override;
	virtual void killPlayer() override;
	virtual void transferAssetsFromThat(Player* that) override;
	virtual void sellEverythingUnderTheSun() override;
	virtual void garrisonAllUnits(CommandSourceType source) override;
	virtual void ungarrisonAllUnits(CommandSourceType source) override;
	virtual void setUnitsShouldIdleOrResume(Bool idle) override;
	virtual void doBountyForKill(const Object* killer, const Object* victim) override;
	virtual Bool setRankLevel(Int level) override;
	virtual Bool addSkillPoints(Int delta) override;
	virtual Bool addSkillPointsForKill(const Object* killer, const Object* victim) override;
	virtual void addSciencePurchasePoints(Int delta) override;
	virtual void resetSciences() override;
	virtual void resetRank() override;
	virtual Bool attemptToPurchaseScience(ScienceType science) override;
	virtual Bool grantScience(ScienceType science) override;
	virtual Bool isCapableOfPurchasingScience(ScienceType science) const override;

	virtual const UpgradeMaskType& getCompletedUpgradeMask() const override { return m_upgradesCompleted; }
	virtual Int getNumBattlePlansActive() const override { return m_bombardBattlePlans + m_holdTheLineBattlePlans + m_searchAndDestroyBattlePlans; }
	virtual Bool getUnitsShouldHunt() const override { return m_unitsShouldHunt; }
	virtual Int getSkillPoints() const override { return m_skillPoints; }
	virtual Int getSciencePurchasePoints() const override { return m_sciencePurchasePoints; }
	virtual Int getRankLevel() const override { return m_rankLevel; }
	virtual Int getSkillPointsLevelUp() const override { return m_levelUp; }
	virtual Int getSkillPointsLevelDown() const override { return m_levelDown; }
	virtual void setSkillPointsModifier(Real expMod) override { m_skillPointsModifier = expMod; }
	virtual Real getSkillPointsModifier() const override { return m_skillPointsModifier; }

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual Bool addScience(ScienceType science) override;
	virtual void deleteUpgradeList() override;
	virtual AIPlayer *createAI( Bool skirmish ) override;
	virtual Bool hasPrerequisitesFor( const ThingTemplate *tmplate ) const override;
	virtual ObjectIterateFunc getPowerDisableFunc() const override { return doPowerDisable; }
	static void doPowerDisable( Object *obj, void *userData );

private:
	Upgrade*										m_upgradeList;								///< list of all upgrades this player has
	Int													m_disableProofRadarCount;			///< # of disable proof radars.  A disable proof one will be in both refcounts
	Int													m_bombardBattlePlans;					///< Number of strategy centers with active bombardment plan
	Int													m_holdTheLineBattlePlans;			///< Number of strategy centers with active hold the line plan
	Int													m_searchAndDestroyBattlePlans;///< Number of strategy centers with active search and destroy plan
	BattlePlanBonuses*					m_battlePlanBonuses;
	UpgradeMaskType							m_upgradesInProgress;					///< Bit field of in Production status upgrades
	UpgradeMaskType							m_upgradesCompleted;					///< Bit field of upgrades completed.  Bits are assigned by UpgradeCenter
	MissionStats								m_stats;											///< stats about the current mission (units destroyed, etc)
	ProductionChangeMap					m_productionCostChanges;			///< Map to keep track of Faction specific discounts or penalties on prices of units
	ProductionChangeMap					m_productionTimeChanges;			///< Map to keep track of Faction specific discounts or penalties on build times of units
	ProductionVeterancyMap			m_productionVeterancyLevels;	///< Map to keep track of starting level of produced units
	ScienceVec						m_sciences;					///< (SAVE) sciences that we know (either intrinsically or via later purchases)
	ScienceVec						m_sciencesDisabled;	///< (SAVE) sciences that we are not permitted to purchase "yet". Controlled by mission scripts.
	ScienceVec						m_sciencesHidden;		///< (SAVE) sciences that aren't shown. Controlled by mission scripts.
	Int										m_rankLevel;			///< (SAVE) our RankLevel, 1...n
	Int										m_skillPoints;		///< (SAVE) our cumulative SkillPoint total
	Int										m_sciencePurchasePoints;		///< (SAVE) our unspent SciencePurchasePoint total
	Int										m_levelUp, m_levelDown;			///< (NO-SAVE) skill points to go up/down a level (runtime only)
	UnicodeString					m_generalName;		///< (SAVE) This is the name of the general the player is allowed to change.
	Real									m_skillPointsModifier;	///< Multiplied by skill points before they are applied
	Bool									m_unitsShouldHunt;
	typedef std::list<KindOfPercentProductionChange*> KindOfPercentProductionChangeList;
	typedef KindOfPercentProductionChangeList::iterator KindOfPercentProductionChangeListIt;
	mutable KindOfPercentProductionChangeList m_kindOfPercentProductionChangeList;
	typedef std::list<SpecialPowerReadyTimerType> SpecialPowerReadyTimerList;
	typedef SpecialPowerReadyTimerList::iterator SpecialPowerReadyTimerListIterator;
	SpecialPowerReadyTimerList m_specialPowerReadyTimerList;
};
