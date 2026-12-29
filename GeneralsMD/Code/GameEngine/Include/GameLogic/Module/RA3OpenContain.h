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

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "Common/AudioEventRTS.h"
#include "Common/KindOf.h"
#include "Common/GameMemory.h"
#include "Common/ModelState.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/Module/CC3KWContainExtensions.h"

#include <vector>

enum { RA3_CONTAIN_MAX_UNKNOWN = -1 };

//-------------------------------------------------------------------------------------------------
// RA3OpenContainModuleData -- standalone RA3 OpenContain base data (OpenContain.xsd)
//-------------------------------------------------------------------------------------------------
class RA3OpenContainModuleData : public UpdateModuleData
{
public:
	struct PassengerUpgrade
	{
		AsciiString upgrade;
		WeaponObjectFilter filter;
	};

	RA3DieMuxData m_dieMuxData;
	Int m_containMax;
	AudioEventRTS m_enterSound;
	AudioEventRTS m_exitSound;
	Bool m_passengersAllowedToFire;
	Bool m_passengersInTurret;
	Int m_numberOfExitPaths;
	Real m_damagePercentageToUnits;
	Bool m_killPassengersOnDeath;
	Bool m_isBurnedDeathToUnits;
	UnsignedInt m_doorOpenTime;
	KindOfMaskType m_allowInsideKindOf;
	KindOfMaskType m_forbidInsideKindOf;
	Bool m_weaponBonusPassedToPassengers;
	Bool m_allowAlliesInside;
	Bool m_allowEnemiesInside;
	Bool m_allowNeutralInside;
	WeaponObjectFilter m_passengerFilter;
	Bool m_allowOwnPlayerInside;
	AsciiString m_firePointBone;
	std::vector<PassengerUpgrade> m_passengerUpgrades;
	std::vector<AsciiString> m_statusWhileContaining;
	std::vector<AsciiString> m_statusOfContained;	///< ObjectStatusOfContained: of those in it
	Bool m_hasStatusOfContained = FALSE;
	void setStatusOfContained() { m_statusOfContained.clear(); m_hasStatusOfContained = TRUE; }
	void addStatusOfContained(const char *name) { if (strcmp( name, "NONE" ) != 0) m_statusOfContained.push_back( AsciiString( name ) ); }
	Bool m_passDisabilityToRiders;
	DisabledMaskType m_ignoreDisabledForRiders;
	Bool m_showPips;
	/// (PassengerData) the bones those Filter takes sit at, and how many of them go in (0: as many as there is room for)
	struct Seats
	{
		AsciiString bone;
		Int most = 0;
		WeaponObjectFilter filter;
	};
	std::vector<Seats> m_seats;
	void addSeats( const char *bone, Int most, const char *filter );
	AsciiString m_slingBone;
	Int m_slingMax;
	WeaponObjectFilter m_slingFilter;
	std::vector<KWUpgradeContainerOnContainSpec> m_kwUpgradeOnContain;
	KWOpenContainUpgradeOverrideSpec m_kwOpenContainOverride;
	ModelConditionFlags m_kwModelConditionsNotEmpty;

	RA3OpenContainModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
// RA3OpenContain -- standalone RA3 OpenContain base module (OpenContain.xsd, IDA 0x007E00A0)
//-------------------------------------------------------------------------------------------------
class RA3OpenContain : public UpdateModule,
                       public ContainModuleInterface,
                       public CollideModuleInterface,
                       public DieModuleInterface,
                       public DamageModuleInterface,
                       public ExitInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OpenContain, "RA3OpenContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3OpenContain, RA3OpenContainModuleData )

public:
	RA3OpenContain( Thing *thing, const ModuleData *moduleData );

	virtual ContainModuleInterface *getContain() override { return this; }
	virtual CollideModuleInterface *getCollide() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual DamageModuleInterface *getDamage() override { return this; }
	static Int getInterfaceMask()
	{
		return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_CONTAIN) | (MODULEINTERFACE_COLLIDE) | (MODULEINTERFACE_DIE) | (MODULEINTERFACE_DAMAGE);
	}

	// RA3 container role & capability queries
	virtual Bool isEngineerContain() const { return FALSE; }
	virtual Bool isInfiltratorContain() const { return FALSE; }
	virtual Bool isSlaughterContain() const { return FALSE; }
	virtual Bool canAlwaysEnter( const Object * ) const { return FALSE; }

	Bool passesDisabledToRiders( DisabledType type ) const;
	Bool showsPips() const { return getRA3OpenContainModuleData()->m_showPips; }
	Bool isSlingRider( const Object *obj ) const;

	// Static dispatch helpers for ContainModuleInterface* callers (zero ZH ContainModule.h pollution)
	static Bool isEngineerContain( const ContainModuleInterface *c );
	static Bool isInfiltratorContain( const ContainModuleInterface *c );
	static Bool isSlaughterContain( const ContainModuleInterface *c );
	static Bool canAlwaysEnter( const ContainModuleInterface *c, const Object *obj );
	static Bool passesDisabledToRiders( const ContainModuleInterface *c, DisabledType type );
	static Bool showsPips( const ContainModuleInterface *c );

	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual void onDelete() override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	// CollideModuleInterface
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual Bool wouldLikeToCollideWith( const Object *other ) const override { return false; }
	virtual Bool isCarBombCrateCollide() const override { return false; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return false; }
	virtual Bool isRailroad() const override { return false; }
	virtual Bool isSalvageCrateCollide() const override { return false; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

	// UpdateModule
	virtual UpdateSleepTime update() override;

	// ContainModuleInterface
	virtual OpenContain *asOpenContain() override { return nullptr; }

	// DamageModuleInterface
	virtual void onDamage( DamageInfo *damageInfo ) override {}
	virtual void onHealing( DamageInfo *damageInfo ) override {}
	virtual void onBodyDamageStateChange( const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState ) override {}

	virtual void containReactToTransformChange() override;

	virtual Bool calcBestGarrisonPosition( Coord3D *sourcePos, const Coord3D *targetPos ) override { return FALSE; }
	virtual Bool attemptBestFirePointPosition( Object *source, Weapon *weapon, Object *victim ) override { return FALSE; }
	virtual Bool attemptBestFirePointPosition( Object *source, Weapon *weapon, const Coord3D *targetPos ) override { return FALSE; }

	virtual void clientVisibleContainedFlashAsSelected() override {}

	virtual const Player *getApparentControllingPlayer( const Player *observingPlayer ) const override { return nullptr; }
	virtual void recalcApparentControllingPlayer() override {}

	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual void onSelling() override;

	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;
	// (Zero Hour's body, subdued; its Internet centre: no such step in 1.12)
	virtual void orderAllPassengersToIdle( CommandSourceType ) override {}
	virtual void orderAllPassengersToHackInternet( CommandSourceType ) override {}
	virtual void markAllPassengersDetected() override;

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual void addToContain( Object *obj ) override;
	virtual void addToContainList( Object *obj ) override;
	virtual void removeFromContain( Object *obj, Bool exposeStealthUnits = FALSE ) override;
	virtual void removeAllContained( Bool exposeStealthUnits = FALSE ) override;
	// (Zero Hour's neutron blast and bunker buster: neither is in a SAGE 2.0 game, no such step in 1.12)
	virtual void killAllContained() override {}
	virtual void harmAndForceExitAllContained( DamageInfo * ) override {}
	virtual Bool isEnclosingContainerFor( const Object *obj ) const override;
	/// ObjectStatusOfContained, nullptr: the data says nothing
	const std::vector<AsciiString> *getStatusOfContained() const;
	virtual Bool isPassengerAllowedToFire( ObjectID id = INVALID_ID ) const override;
	virtual void setPassengerAllowedToFire( Bool permission = TRUE ) override { m_passengerAllowedToFire = permission; }

	virtual void setOverrideDestination( const Coord3D * ) override {}
	virtual Bool isDisplayedOnControlBar() const override { return FALSE; }
	virtual Int getExtraSlotsInUse() override { return 0; }
	virtual Bool isKickOutOnCapture() override { return TRUE; }

	virtual void iterateContained( ContainIterateFunc func, void *userData, Bool reverse ) override;
	virtual UnsignedInt getContainCount() const override;
	virtual const ContainedItemsList *getContainedItemsList() const override { return &m_containList; }
	virtual Bool isContained( const Object *obj ) const override;
	virtual const Object *friend_getRider() const override { return nullptr; }
	virtual Real getContainedItemsMass() const override;	///< only GGC_RA3_PHYS_UPDATE_OLD=1 asks
	virtual UnsignedInt getStealthUnitsContained() const override { return m_stealthUnitsContained; }
	virtual UnsignedInt getHeroUnitsContained() const override;

	virtual PlayerMaskType getPlayerWhoEntered() const override { return m_playerEnteredMask; }

	virtual Int getContainMax() const override;

	// ExitInterface
	virtual Bool isExitBusy() const override { return FALSE; }
	virtual ExitDoorType reserveDoorForExit( const ThingTemplate *objType, Object *specificObject ) override { return DOOR_1; }
	virtual void exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor ) override;
	virtual void exitObjectInAHurry( Object *newObj ) override;
	virtual void unreserveDoorForExit( ExitDoorType exitDoor ) override {}
	virtual void exitObjectByBudding( Object *newObj, Object *budHost ) override {}

	virtual void setRallyPoint( const Coord3D *pos ) override;
	virtual const Coord3D *getRallyPoint() const override;
	virtual Bool getExitPosition( Coord3D &exitPosition ) const override { return FALSE; }
	virtual Bool getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset = TRUE ) const override;

	virtual ExitInterface *getContainExitInterface() override { return this; }

	virtual Bool isGarrisonable() const override { return false; }
	virtual Bool isBustable() const override { return false; }
	virtual Bool isHealContain() const override { return false; }
	virtual Bool isTunnelContain() const override { return FALSE; }
	virtual Bool isRiderChangeContain() const override { return FALSE; }
	virtual Bool isSpecialZeroSlotContainer() const override { return false; }
	virtual Bool isImmuneToClearBuildingAttacks() const override { return true; }
	virtual Bool isSpecialOverlordStyleContainer() const override { return false; }
	virtual Bool isAnyRiderAttacking() const override { return FALSE; }		///< (Zero Hour's stealth flag RIDERS_ATTACKING: no data here has it)

	virtual void onObjectWantsToEnterOrExit( Object *obj, ObjectEnterExitType wants ) override;
	virtual Bool hasObjectsWantingToEnterOrExit() const override;
	Bool hasObjectsWantingToEnter() const
	{
		for (const auto &one : m_objectEnterExitInfo)
			if (one.second == WANTS_TO_ENTER)
				return TRUE;
		return FALSE;
	}
	/// (7689E0 with 0, E1) who wants to get in, by their numbers
	void getObjectsWantingToEnter( std::vector<ObjectID> &ids ) const
	{
		for (const auto &one : m_objectEnterExitInfo)
			if (one.second == WANTS_TO_ENTER)
				ids.push_back(one.first);
	}
	/// (734600, E1) nobody is expected any more
	void forgetObjectsWanting() { m_objectEnterExitInfo.clear(); }

	virtual void processDamageToContained( Real ) override {}		///< (Zero Hour's battle bus)
	/// (6E8950, E1; a transport's: 708940) whether it lets anyone out where it is now
	virtual Bool canLetOut() const;
	static Bool exitOn();		///< GGC_RA3_CONTAIN_EXIT_OLD: who may go out, and by whose order
	/// (7673A0, 6E84E0, 6E8CC0 each ask bit 1 of +620, BDF990: E1 + E2) USER_PARALYZED: what a freeze or the player's own switch does to it
	static void placeAt( Object *obj, const Coord3D &at );
	static Bool isParalyzed( const Object *obj );

	virtual Bool isWeaponBonusPassedToPassengers() const override;
	virtual WeaponBonusConditionFlags getWeaponBonusPassedToPassengers() const override;

	virtual void enableLoadSounds( Bool enable ) override { m_loadSoundsEnabled = enable; }

	virtual Object *getClosestRider( const Coord3D *pos ) override;
	virtual void setEvacDisposition( EvacDisposition disp ) override {}

protected:
	/// one that flies takes whoever runs into it in the air too, not only parked or down
	virtual Bool takesWhileFlying() const { return FALSE; }
	virtual void monitorConditionChanges();
	virtual void redeployOccupants();

	const ContainedItemsList &getContainList() const { return m_containList; }

	void scatterAround( Object *rider );

	virtual void doLoadSound();
	virtual void doUnloadSound();
	virtual void killRidersWhoAreNotFreeToExit( ObjectID killer ) {}

	// each a switch: on, as the original
	static Bool stepsOn();		///< GGC_RA3_CONTAIN_STEPS_OLD: in what order one goes in and comes out
	static Bool whoOn();		///< GGC_RA3_CONTAIN_WHO_OLD: who may go in
	static Bool seatsOn();		///< GGC_RA3_PASSENGER_SEATS_OLD: where they sit, and who of them can fire

	void pruneDeadWanters();
	Bool hasStatusOfContained( const char *name ) const;	///< (6E8CA0) it gives those in it this status
	Bool hidesRider( const Object *rider ) const;
	Bool hangsUnder( const Object *rider ) const;			///< (6E8B50) shown under its bone, not at it
	void letGo( Object *rider );
	void showInWorld( Object *rider, Bool show );
	void setInPathfindMap( Object *rider, Bool in );
	void setOccupied( Bool on );
	void setEnclosed( Object *rider, Bool on );
	void killPassengers();
	void killPassenger( Object *rider );
	static void creditKiller( ObjectID killer, Object *victim );
	static void creditKillerOrLoss( ObjectID killer, Object *victim );
	void turnOutEnemies( const Object *other );
	void openDoor();
	AsciiString nextExitBones( AsciiString &endBone );
	Bool passengerRelationshipAllowed( const Object *obj ) const;
	Bool hasSeatFor( const Object *obj ) const;
	const AsciiString &seatBoneFor( const Object *rider ) const;
	void seatRiders();
	void loadSeats( Xfer *xfer );

	// as before those switches (RA3OpenContainOld.inl)
	void addOrRemoveObjFromWorldOld( Object *obj, Bool add );
	void addToContainOld( Object *rider );
	void removeFromContainOld( Object *rider, Bool exposeStealthUnits );
	void removeFromContainViaIteratorOld( ContainedItemsList::iterator it, Bool exposeStealthUnits );
	void passengersChangedOld( Object *rider, Bool entered );
	void onCollideOld( Object *other );
	void throwOutAndKillOld();
	void onDieOld();
	void processDamageToContainedOld( Real percentDamage );
	Bool isValidContainerForOld( const Object *obj, Bool checkCapacity ) const;
	void exitObjectViaDoorOld( Object *exitObj );
	void exitObjectInAHurryOld( Object *exitObj );
	void redeployOccupantsOld();
	void putObjAtNextFirePointOld( Object *obj );
	void scatterToNearbyPositionOld( Object *rider );

	ContainedItemsList m_containList;
	UnsignedInt m_containListSize;

private:
	typedef std::map< ObjectID, ObjectEnterExitType, std::less<ObjectID> > ObjectEnterExitMap;

	ObjectEnterExitMap m_objectEnterExitInfo;
	UnsignedInt m_stealthUnitsContained;
	Int m_whichExitPath;
	UnsignedInt m_doorCloseCountdown;

	std::list<ObjectID> m_xferContainIDList;
	PlayerMaskType m_playerEnteredMask;
	UnsignedInt m_lastUnloadSoundFrame;
	UnsignedInt m_lastLoadSoundFrame;

	enum { MAX_FIRE_POINTS = 32 };
	ModelConditionFlags m_conditionState;
	Matrix3D m_firePoints[MAX_FIRE_POINTS];
	Int m_firePointStart;
	Int m_firePointNext;
	Int m_firePointSize;
	Bool m_noFirePointsInArt;

	Coord3D m_rallyPoint;
	Bool m_rallyPointExists;
	Bool m_loadSoundsEnabled;
	Bool m_passengerAllowedToFire;
	std::map<ObjectID, Int> m_seatOf;				///< (+92) the seat of each of them, by its number
	std::map<ObjectID, AsciiString> m_boneOf;		///< (+68) and its bone

protected:
	Bool m_diesWithThem = TRUE;		///< (+277) with KillPassengersOnDeath they die when it does: not once it is being sold
	UnsignedInt m_kwUpgradesGranted = 0;	///< KW 1.02 OpenContain +0x5C: <UpgradeContainerOnContain> slots used (saved in v4)
};
