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

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class DamageInfo;
class SageFXList;
//-------------------------------------------------------------------------------------------------
class RA3EncloseUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	const SageFXList *m_hitFX = nullptr;
	WeaponObjectFilter m_filter;
	/// CustomSageEngine (rules 4, E133 12-01, SPT-2 / R44A-20: 6A8EB0, E1) a STRUCTURE with KindOf ENCLOSURE: its RING shape's inner radius
	/// (MinorRadius; the importer's RA3RingInnerRadius); 0: none (domeAt, CSE_RA3_SP_DOME_RING_OLD)
	Real m_ra3RingInnerRadius = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EncloseUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EncloseUpdate, "RA3EncloseUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EncloseUpdate, RA3EncloseUpdateModuleData )

public:
	RA3EncloseUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// whether a dome keeps this damage off the victim (Object::attemptDamage): then it is not done
	static Bool blocks(const Object *victim, const DamageInfo *damage);
	/// (R11.1 (2)) whether the object is inside a dome that takes it (Red Alert 3's IN_NANOHIVE)
	static Bool encloses(const Object *obj);
	/// (690500, 7C3880, E1; the flag 0x20000 by 6A8EB0 -> 687C50, E1 + E2) the dome a place is in: the nearest, when the middle of the place's 20-unit
	/// cell is within a dome's RING inner radius (m_ra3RingInnerRadius); none: null. CSE_RA3_SP_DOME_RING_OLD=1: the nearest whose radius takes it in in 2D
	static const Object *domeAt(const Coord3D &p);
	/// (7D8EA0, 7D8C40, 7A0900 E1 + E2) the dome an object was in at that dome's last look, every frame; INVALID_ID: none.
	/// CSE_RA3_ENCLOSE_ZONE_OLD=1: no looks, always none
	static ObjectID zoneOf(const Object *obj);
	/// (7C9DE0) put somewhere at once: the zone of the dome there, if there is one, till the domes look again
	static void isPut(const Object *obj);
	/// (7D1670 E1) whether the place is in another zone than the object, FALSE with no dome up; dome: the place's (INVALID_ID: outside)
	static Bool placeInOtherZone(const Object *obj, const Coord3D &place, ObjectID *dome = nullptr);
	/// (6E24C0, E1: the body's +208, which 7A0900 writes) the first belongs to another one than the second. Before, and with CSE_RA3_HIVE_ZONE_OLD=1:
	/// by the ground under it, which at the rim is not the zone (the cells go by their middles)
	static Bool inOtherZone(const Object *a, const Object *b);
	/// (7D1670, E1) the place is not in the one it belongs to; CSE_RA3_HIVE_ZONE_OLD=1: as above
	static Bool isPlaceBarred(const Object *obj, const Coord3D &place);
	static Bool goesByZone();	///< CSE_RA3_HIVE_ZONE_OLD not 1, and zonesOn
	/// (6E6BE0, 5B8550, E1 + E2) a PropBody's zone is a number of its own, 999999, and no dome gives it another: most bombs, shells and torpedoes.
	/// CSE_RA3_PROP_DOME_OLD=1: FALSE, as any other
	static Bool standsApart(const Object *obj);
	static Bool zonesOn();	///< CSE_RA3_ENCLOSE_ZONE_OLD not 1, Red Alert 3's or Uprising's game
	/// (7A0900, 7D0C10: 985EC0, E1 + E2) how far its zone goes: its ring's inner radius
	Real reach() const;
	static const RA3EncloseUpdate *of(const Object *dome);
	/// its RING shape's inner radius; 0: it is no ring
	Real ringInner() const { return getRA3EncloseUpdateModuleData()->m_ra3RingInnerRadius; }
	/// (7D0C10) EnclosureHitFX where a shot stops at it, turned that way
	static void shotStops(const Object *dome, const Coord3D &at, const Coord3D &turned);

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void letZoneGo();
	void leaveZone();
public:
	/// (7D8EE0, its onDie) an object with a dome of its own has died: what was in it is let go
	static void domeDied(const Object *dome);
private:

	std::vector<ObjectID> m_zone;		///< those it has in its zone (made anew every frame, not saved)
};
