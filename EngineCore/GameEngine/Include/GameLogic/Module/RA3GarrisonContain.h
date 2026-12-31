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
#include "Common/Team.h"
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

	Bool m_mobileGarrison;
	Bool m_immuneToClearBuildingAttacks;
	Bool m_passengersHoldFire;
	InitialRoster m_initialRoster;

	RA3GarrisonContainModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3GarrisonContain : public RA3OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GarrisonContain, "RA3GarrisonContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GarrisonContain, RA3GarrisonContainModuleData )

public:
	/// (0x6D67D0) whose it is when no one is inside: a map script has given it away
	void setOriginalTeam( Team *team );
	RA3GarrisonContain( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual Bool isGarrisonable() const override { return true; }
	virtual Bool isBustable() const override { return TRUE; }
	virtual Bool isImmuneToClearBuildingAttacks() const override { return getRA3GarrisonContainModuleData()->m_immuneToClearBuildingAttacks; }
	virtual Bool isHealContain() const override { return false; }
	virtual Bool isTunnelContain() const override { return FALSE; }
	virtual Bool isPassengerAllowedToFire( ObjectID id = INVALID_ID ) const override;
	virtual Bool isSpecialOverlordStyleContainer() const override { return FALSE; }

	virtual void removeAllContained( Bool exposeStealthUnits ) override;

	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual void exitObjectByBudding( Object *newObj, Object *budHost ) override {}
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual void onSelling() override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	virtual void onBodyDamageStateChange( const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState ) override;

	virtual const Player *getApparentControllingPlayer( const Player *observingPlayer ) const override;
	virtual void recalcApparentControllingPlayer() override;
	virtual Bool isDisplayedOnControlBar() const override { return TRUE; }

	virtual void setEvacDisposition( EvacDisposition disp ) override { m_evacDisposition = disp; }

	/// (6D66B0, 6E8250) the way the fire point it stands at faces; nullptr: at none
	const Coord3D *facingOf( const Object *obj ) const
	{
		const Int at = getObjectGarrisonPointIndex( obj );
		const Coord3D *points = nullptr, *facing = nullptr;
		return at >= 0 && at < getGarrisonPoints( points, facing ) ? &facing[at] : nullptr;
	}
	/// (707B60, E1) one that has just nothing to shoot at: from the point it is at to any free one, by chance
	void placeAnew( Object *obj )
	{
		removeObjectFromGarrisonPoint( obj );
		putObjectAtAnyGarrisonPoint( obj );
	}
protected:
	virtual void redeployOccupants() override;
	virtual void onObjectCreated() override;

	void validateRallyPoint();

	virtual Bool calcBestGarrisonPosition( Coord3D *sourcePos, const Coord3D *targetPos ) override;
	virtual Bool attemptBestFirePointPosition( Object *source, Weapon *weapon, Object *victim ) override;
	virtual Bool attemptBestFirePointPosition( Object *source, Weapon *weapon, const Coord3D *targetPos ) override;

	Team *originalTeam() const;
	void loadGarrisonPoints();
	void putObjectAtBestGarrisonPoint( Object *obj, const Coord3D *targetPos );
	void putObjectAtAnyGarrisonPoint( Object *obj );
	void putObjectAtGarrisonPoint( Object *obj, Int conditionIndex, Int pointIndex );
	void removeObjectFromGarrisonPoint( Object *obj );
	void matchObjectsToGarrisonPoints();
	void trackTargets();
	Int getGarrisonPoints( const Coord3D *&points, const Coord3D *&facing ) const;

	enum { GARRISON_INDEX_INVALID = -1 };
	Int findConditionIndex() const;
	Int getObjectGarrisonPointIndex( const Object *obj ) const;
	Int findClosestFreeGarrisonPointIndex( Int conditionIndex, const Coord3D *targetPos ) const;

	// as before their switches (RA3GarrisonContainOld.inl)
	void removeInvalidObjectsFromGarrisonPointsOld();
	void recalcApparentControllingPlayerOld();
	void exitObjectViaDoorOld( Object *exitObj );
	void loadOldPoints( Xfer *xfer );

private:
	enum { MAX_GARRISON_POINTS = 20, MAX_GARRISON_POINTS_OLD = 40 };	///< (6E8340; the 40: before CSE_RA3_GARRISON_POINTS_OLD, Command & Conquer 3's)

	enum
	{
		GARRISON_POINT_PRISTINE,
		GARRISON_POINT_DAMAGED,
		GARRISON_POINT_REALLY_DAMAGED,
		MAX_GARRISON_POINT_CONDITIONS
	};

	TeamID m_originalTeam;							///< (+328) whose it is with nobody in it
	ObjectID m_whoIsAt[MAX_GARRISON_POINTS_OLD];	///< (+336) by the point's number
	Int m_garrisonPointsInUse;						///< (+416)
	Coord3D m_garrisonPoint[MAX_GARRISON_POINT_CONDITIONS][MAX_GARRISON_POINTS_OLD];	///< (+420)
	Coord3D m_garrisonFacing[MAX_GARRISON_POINT_CONDITIONS][MAX_GARRISON_POINTS_OLD];	///< (+1140)
	Int m_pointCount[MAX_GARRISON_POINT_CONDITIONS];	///< (+1860)
	Coord3D m_exitRallyPoint;						///< (+1872)
	Bool m_garrisonPointsInitialized;				///< (+1884)
	Bool m_hideGarrisonedStateFromNonallies;		///< (+324)
	Bool m_rallyValid;								///< (+1885)
	EvacDisposition m_evacDisposition = EVAC_BURST_FROM_CENTER;	///< (Zero Hour's scripts)
};
