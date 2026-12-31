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

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/ProductionUpdate.h"

#include <utility>
#include <vector>

class RA3ConstructionQueue;
class RA3UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
// RA3ProductionEntry -- RA3 production queue entry with hold & step-by-step payment state
//-------------------------------------------------------------------------------------------------
class RA3ProductionEntry : public ProductionEntry
{
	friend class RA3ProductionUpdate;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ProductionEntry, "RA3ProductionEntry" )

public:
	RA3ProductionEntry();

	Bool isOnHold() const { return m_onHold; }
	Int getUnpaid() const { return m_paysAsBuilt ? m_cost - m_paid : 0; }
	const RA3UpgradeTemplate *getProductionRA3Upgrade() const { return m_ra3UpgradeToResearch; }

protected:
	const RA3UpgradeTemplate *m_ra3UpgradeToResearch;
	Bool m_onHold;
	Bool m_paysAsBuilt;
	Int m_cost;
	Int m_paid;
};

//-------------------------------------------------------------------------------------------------
// RA3ProductionUpdate -- standalone 1:1 module for ProductionUpdate.xsd (IDA 0x007BA770)
//-------------------------------------------------------------------------------------------------
class RA3ProductionUpdateModuleData : public UpdateModuleData
{
public:
	Int m_numDoorAnimations;
	UnsignedInt m_doorOpeningTime;
	UnsignedInt m_doorWaitOpenTime;
	UnsignedInt m_doorClosingTime;
	UnsignedInt m_constructionCompleteDuration;
	std::vector<QuantityModifier> m_quantityModifiers;
	Int m_maxQueueEntries;
	DisabledMaskType m_disabledTypesToProcess;
	AsciiString m_queueType;
	Bool m_isConstructionYard;
	std::vector<std::pair<AsciiString, AsciiString> > m_giveUpgrades;
	UnsignedInt m_doorOpeningTimeR4;
	UnsignedInt m_doorWaitOpenTimeR4;
	UnsignedInt m_doorClosingTimeR4;
	UnsignedInt m_doorOpeningTimeMetaUnit;
	UnsignedInt m_doorOpeningTimeMetaUnitR4;
	Bool m_doorTimesR4;
	Bool m_giveNoXP;
	UnsignedInt m_newObjectFadeInFrames;

	RA3ProductionUpdateModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
	static void parseAppendQuantityModifier( INI *ini, void *instance, void *store, const void *userData );
	static void parseGiveUpgrade( INI *ini, void *instance, void *store, const void *userData );
	static void parseDoorTimeR4( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class RA3ProductionUpdate : public UpdateModule, public ProductionUpdateInterface, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ProductionUpdate, "RA3ProductionUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ProductionUpdate, RA3ProductionUpdateModuleData )

public:
	RA3ProductionUpdate( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return getRA3ProductionUpdateModuleData()->m_disabledTypesToProcess; }

	virtual ProductionUpdateInterface *getProductionUpdateInterface() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual void onObjectCreated() override;

	virtual CanMakeType canQueueCreateUnit( const ThingTemplate *unitType ) const override;
	virtual CanMakeType canQueueUpgrade( const UpgradeTemplate *upgrade ) const override;
	CanMakeType canQueueRA3Upgrade( const RA3UpgradeTemplate *upgrade ) const;

	virtual ProductionID requestUniqueUnitID() override
	{
		ProductionID tmp = m_uniqueID;
		m_uniqueID = (ProductionID)( m_uniqueID + 1 );
		return tmp;
	}

	virtual Bool queueUpgrade( const UpgradeTemplate *upgrade ) override;
	virtual Bool cancelUpgrade( const UpgradeTemplate *upgrade ) override;
	virtual Bool isUpgradeInQueue( const UpgradeTemplate *upgrade ) const override;
	Bool queueRA3Upgrade( const RA3UpgradeTemplate *upgrade );
	Bool cancelRA3Upgrade( const RA3UpgradeTemplate *upgrade );
	Bool isRA3UpgradeInQueue( const RA3UpgradeTemplate *upgrade ) const;
	virtual UnsignedInt countUnitTypeInQueue( const ThingTemplate *unitType ) const override;

	virtual Bool queueCreateUnit( const ThingTemplate *unitType, ProductionID productionID ) override;
	virtual Bool cancelUnitCreate( ProductionID productionID ) override;
	virtual void cancelAllUnitsOfType( const ThingTemplate *unitType ) override;
	virtual void cancelAndRefundAllProduction() override;

	virtual UnsignedInt getProductionCount() const override { return m_productionCount; }

	virtual const ProductionEntry *firstProduction() const override { return m_productionQueue; }
	virtual const ProductionEntry *nextProduction( const ProductionEntry *p ) const override
	{
		return p ? static_cast<const RA3ProductionEntry *>( p )->m_next : nullptr;		// (73E0A0)
	}

	virtual void setHoldDoorOpen( ExitDoorType exitDoor, Bool holdIt ) override;

	const char *hold( const ThingTemplate *unitType, const RA3UpgradeTemplate *upgrade, Bool onHold );
	RA3ConstructionQueue *getConstructionQueue() const { return m_constructionQueue; }
	const AsciiString &getQueueType() const { return getRA3ProductionUpdateModuleData()->m_queueType; }

	// Static dispatch helpers so ZH ProductionUpdate.h & ProductionEntry carry zero RA3 fields
	static RA3ProductionUpdate *of( Object *obj );
	static const RA3ProductionUpdate *of( const Object *obj );
	/// (717A60) the queue of it that makes such a thing: the one of the thing's type, else the first
	static RA3ProductionUpdate *queueFor( Object *obj, const ThingTemplate *what );
	/// (717A60 with 5, then with -1) the queue its upgrades go into
	static RA3ProductionUpdate *upgradeQueueOf( const Object *obj );
	/// all of its queues. CSE_RA3_QUEUE_BY_TYPE_OLD=1: the first alone
	static std::vector<RA3ProductionUpdate *> queuesOf( const Object *obj );
	static Bool isEntryOnHold( const ProductionEntry *e );
	static Int getEntryUnpaid( const ProductionEntry *e );
	static const RA3UpgradeTemplate *getEntryRA3Upgrade( const ProductionEntry *e );
	static const char *hold( ProductionUpdateInterface *pu, const ThingTemplate *unitType, const RA3UpgradeTemplate *upgrade, Bool onHold );
	static Bool paysAsBuilt( const Object *factory );
	static Bool upgradePaysAsBuilt( const Object *factory );
	static Bool holdByType();
	static RA3ConstructionQueue *constructionQueueOf( const Object *obj );
	static void giveUpFirstQueue( Object *obj );		///< (73E2F0) what it makes there is taken back, its owner paid

	virtual UpdateSleepTime update() override;

	virtual const CommandButton *getSpecialPowerConstructionCommandButton() const override { return m_specialPowerConstructionCommandButton; }
	virtual void setSpecialPowerConstructionCommandButton( const CommandButton *commandButton ) override { m_specialPowerConstructionCommandButton = commandButton; }

	virtual void onDie( const DamageInfo *damageInfo ) override;

	static Bool leavesLate();
	static void noteLeftYard( const Object *yard, const AsciiString &queueType );
	static void settleQueues();		///< 771BF0, once a frame

	// what 7BA770 and 723F50 ask about any entry, a yard's building too (RA3ConstructionQueue)
	static Int conditionCodeOf( const Object *factory, const ThingTemplate *what );
	static Bool mayBuildNow( const Object *factory, const ThingTemplate *what );
	static Int priceFor( const Object *factory, const ThingTemplate *what );
	static Int framesFor( const Object *factory, const ThingTemplate *what );
	static void sayNoMoney( const Player *player );

protected:
	void addToProductionQueue( RA3ProductionEntry *production );
	void removeFromProductionQueue( RA3ProductionEntry *production );

	Bool cancelUpgrade( RA3ProductionEntry *production );
	Bool cancelUnitCreate( RA3ProductionEntry *production );

	void updateDoors();
	void swapDoorState( Int gone, Int come );			///< model states to go and to come at the next update, -1 none
	Bool doorStandsOpenFor( Int exitDoor, UnsignedInt now );

	static RA3ProductionEntry *after( const RA3ProductionEntry *entry ) { return static_cast<RA3ProductionEntry *>( entry->m_next ); }
	void dropEntry( RA3ProductionEntry *entry );
	void unlinkEntry( RA3ProductionEntry *entry );
	void countLeft( const RA3ProductionEntry *entry );
	void settleOne( ExitDoorType door );
	void tellFinished( const RA3ProductionEntry *entry );
	Bool isQueueFull() const { return m_productionCount >= (UnsignedInt)getRA3ProductionUpdateModuleData()->m_maxQueueEntries; }	///< 6DA700
	Bool looksAtWork() const;
	Bool isAffectedBy( const RA3UpgradeTemplate *upgrade ) const;
	RA3ProductionEntry *currentEntry() const;
	Bool mayWorkOnUnit( RA3ProductionEntry *entry );
	Int framesFor( const RA3ProductionEntry *entry ) const;
	Bool payNextFrame( RA3ProductionEntry *entry, Real step );
	void giveResearched( RA3ProductionEntry *entry );
	void makeUnit( RA3ProductionEntry *entry, ExitInterface *exit );
	void xferEntry( Xfer *xfer, RA3ProductionEntry *entry, XferVersion version );
	static void clearWayOut( Object *unit, const Coord3D &from, const Coord3D &to );

	// RA3ProductionUpdateOld.inl
	CanMakeType canQueueCreateUnitOld( const ThingTemplate *unitType ) const;
	Bool queueRA3UpgradeOld( const RA3UpgradeTemplate *upgrade );
	Bool queueCreateUnitOld( const ThingTemplate *unitType, ProductionID productionID );
	void cancelAllUnitsOfTypeOld( const ThingTemplate *unitType );
	UpdateSleepTime updateOld();
	Bool cancelUpgradeOld( RA3ProductionEntry *production );
	Bool cancelUnitCreateOld( RA3ProductionEntry *production );
	void cancelAndRefundAllProductionOld();

	struct DoorInfo
	{
		UnsignedInt m_doorOpenedFrame;
		UnsignedInt m_doorWaitOpenFrame;
		UnsignedInt m_doorClosedFrame;
		Bool m_holdOpen;
	};

	const CommandButton *m_specialPowerConstructionCommandButton;
	RA3ProductionEntry *m_productionQueue;
	RA3ProductionEntry *m_productionQueueTail;
	ProductionID m_uniqueID;
	UnsignedInt m_productionCount;
	UnsignedInt m_constructionCompleteFrame;
	DoorInfo m_doors[DOOR_COUNT_MAX];
	ModelConditionFlags m_clearFlags;
	ModelConditionFlags m_setFlags;
	Bool m_flagsDirty;
	RA3ConstructionQueue *m_constructionQueue;
};
