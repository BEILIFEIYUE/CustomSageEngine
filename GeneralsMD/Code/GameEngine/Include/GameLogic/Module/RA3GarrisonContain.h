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

#include "GameLogic/Module/RA3OpenContain.h"
#include "Common/ModelState.h"

//-------------------------------------------------------------------------------------------------
// RA3GarrisonContain -- standalone 1:1 module for GarrisonContain.xsd (IDA 0x007A5200)
//-------------------------------------------------------------------------------------------------
class RA3GarrisonContainModuleData : public RA3OpenContainModuleData
{
public:
	struct InitialRoster
	{
		AsciiString templateName;
		Int count;
	};

	Bool m_doIHealObjects;
	Real m_framesForFullHeal;
	Bool m_mobileGarrison;
	Bool m_immuneToClearBuildingAttacks;
	Bool m_isEnclosingContainer;
	Bool m_passengersHoldFire;
	InitialRoster m_initialRoster;

	RA3GarrisonContainModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
	static void parseInitialRoster( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class RA3GarrisonContain : public RA3OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GarrisonContain, "RA3GarrisonContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GarrisonContain, RA3GarrisonContainModuleData )

public:
	/// (0x6D67D0) whose it is when no one is inside: a map script has given it away
	void setOriginalTeam( Team *team ) { m_originalTeam = team; }
	RA3GarrisonContain( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual Bool isGarrisonable() const override { return true; }
	virtual Bool isBustable() const override { return TRUE; }
	virtual Bool isImmuneToClearBuildingAttacks() const override { return getRA3GarrisonContainModuleData()->m_immuneToClearBuildingAttacks; }
	virtual Bool isHealContain() const override { return false; }
	virtual Bool isTunnelContain() const override { return FALSE; }
	virtual Bool isPassengerAllowedToFire( ObjectID id = INVALID_ID ) const override;
	virtual Bool isEnclosingContainerFor( const Object *obj ) const override { return getRA3GarrisonContainModuleData()->m_isEnclosingContainer; }
	virtual Bool isSpecialOverlordStyleContainer() const override { return FALSE; }

	virtual void removeAllContained( Bool exposeStealthUnits ) override;

	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual void exitObjectByBudding( Object *newObj, Object *budHost ) override {}
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual void onSelling() override;

	virtual void onBodyDamageStateChange( const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState ) override;

	virtual const Player *getApparentControllingPlayer( const Player *observingPlayer ) const override;
	virtual void recalcApparentControllingPlayer() override;
	virtual Bool isDisplayedOnControlBar() const override { return TRUE; }

	virtual void onDamage( DamageInfo *info ) override;
	virtual void setEvacDisposition( EvacDisposition disp ) override { m_evacDisposition = disp; }

protected:
	virtual void redeployOccupants() override;
	virtual void onObjectCreated() override;

	void validateRallyPoint();

	virtual Bool calcBestGarrisonPosition( Coord3D *sourcePos, const Coord3D *targetPos ) override;
	virtual Bool attemptBestFirePointPosition( Object *source, Weapon *weapon, Object *victim ) override;
	virtual Bool attemptBestFirePointPosition( Object *source, Weapon *weapon, const Coord3D *targetPos ) override;

	void updateEffects();
	void loadGarrisonPoints();
	void putObjectAtBestGarrisonPoint( Object *obj, Object *target, const Coord3D *targetPos );
	void putObjectAtGarrisonPoint( Object *obj, ObjectID targetID, Int conditionIndex, Int index );
	enum { SEARCH_FOR_REMOVE = -1 };
	void removeObjectFromGarrisonPoint( Object *obj, Int index = SEARCH_FOR_REMOVE );
	void addValidObjectsToGarrisonPoints();
	void removeInvalidObjectsFromGarrisonPoints();
	void trackTargets();

	void matchObjectsToGarrisonPoints();
	void positionObjectsAtStationGarrisonPoints();
	void loadStationGarrisonPoints();
	Bool pickAStationForMe( const Object *obj );
	void removeObjectFromStationPoint( const Object *obj );

	enum { GARRISON_INDEX_INVALID = -1 };
	Int findConditionIndex();
	Int getObjectGarrisonPointIndex( Object *obj );
	Int findClosestFreeGarrisonPointIndex( Int conditionIndex, const Coord3D *targetPos );

	void healObjects();
	void healSingleObject( Object *obj, Real frames );
	void moveObjectsWithMe();

private:
	enum { MAX_GARRISON_POINTS = 40 };

	struct GarrisonPointData
	{
		union
		{
			Object *object;
			ObjectID objectID;
		};
		ObjectID targetID;
		UnsignedInt placeFrame;
		UnsignedInt lastEffectFrame;
		union
		{
			Drawable *effect;
			DrawableID effectID;
		};
	};

	struct StationPointData
	{
		ObjectID occupantID;
		Coord3D position;
	};

	enum
	{
		GARRISON_POINT_PRISTINE,
		GARRISON_POINT_DAMAGED,
		GARRISON_POINT_REALLY_DAMAGED,
		MAX_GARRISON_POINT_CONDITIONS
	};

	Team *m_originalTeam;
	GarrisonPointData m_garrisonPointData[MAX_GARRISON_POINTS];
	Int m_garrisonPointsInUse;
	Coord3D m_garrisonPoint[MAX_GARRISON_POINT_CONDITIONS][MAX_GARRISON_POINTS];
	Coord3D m_exitRallyPoint;
	std::vector<StationPointData> m_stationPointList;

	Bool m_stationGarrisonPointsInitialized;
	Bool m_garrisonPointsInitialized;
	Bool m_hideGarrisonedStateFromNonallies;
	Bool m_rallyValid;
	EvacDisposition m_evacDisposition;
};
