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

// ---------------------------------------------------------------------------
// RA3SquishCollide.h -- Red Alert 3's SquishCollide (1:1 module per XML
// <SquishCollide>, owning CrushAnimTime, CrushKillDelay, UseDirectionCheck,
// UseVehicleStyleCrush, and AllowAllyCrush, matching retail 0x007A34E0).
// Its object is the one crushed: told of the crusher (7A34E0), and, crushed as a vehicle is, killed by its own update (7A3AD0)
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3SquishCollideModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_crushAnimTime = 30;       ///< CrushAnimTime (default 1.0s)
	Int m_crushKillDelayMs = 500;           ///< CrushKillDelay in ms (default 0.5s)
	Bool m_useDirectionCheck = TRUE;        ///< UseDirectionCheck (default true)
	Bool m_useVehicleStyleCrush = FALSE;    ///< UseVehicleStyleCrush (default false)
	Bool m_allowAllyCrush = FALSE;          ///< AllowAllyCrush (default false)
	Bool m_levelZeroSquish = FALSE;         ///< TRUE when object crushableLevel == 0

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SquishCollide : public UpdateModule, public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SquishCollide, "RA3SquishCollide" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SquishCollide, RA3SquishCollideModuleData )

public:
	RA3SquishCollide( Thing *thing, const ModuleData *moduleData );

	static const RA3SquishCollide *of( const Object *obj );
	static RA3SquishCollide *of( Object *obj ) { return const_cast<RA3SquishCollide *>(of( (const Object *)obj )); }
	Int getCrushKillDelayMs() const { return getRA3SquishCollideModuleData()->m_crushKillDelayMs; }

	/// the crushed one's module sees to the crush. GGC_RA3_SQUISH_UPDATE_OLD=1, Uprising (its own is not read) and Command & Conquer 3: the
	/// crusher's physics does, and the kill's time is kept in the victim's physics or, without one, before all the updates
	static Bool ownsCrush();
	Bool owns() const { return m_owns; }		///< it did as this one was made
	/// (7A34E0's end) crushed as a vehicle is: IMMOBILE from now on, and killed CrushKillDelay later. Once: FALSE when it has begun already
	Bool startCrush( Object *crusher );

	/// COLLIDE alone, as it was: with UPDATE the update modules a template has from the default one would go (ModuleInfo::clearCopiedFromDefaultEntries)
	static Int getInterfaceMask() { return MODULEINTERFACE_COLLIDE; }
	/// nullptr where it does not own the crush: there it is not among the updates at all, so that these are in the order they had without it
	virtual UpdateModuleInterface *getUpdate() override { return m_owns ? this : nullptr; }
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }	///< (7062C0)

	virtual CollideModuleInterface *getCollide() override { return this; }
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual Bool wouldLikeToCollideWith( const Object * ) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }

private:
	void oldCollide( Object *other );
	const Bool m_owns;								///< ownsCrush, as it is made

	Bool m_crushed = FALSE;						///< (+48) it has begun; for good, but for update
	ObjectID m_crusher = INVALID_ID;	///< (+52, a list there) by whom: nobody comes after the first
};
