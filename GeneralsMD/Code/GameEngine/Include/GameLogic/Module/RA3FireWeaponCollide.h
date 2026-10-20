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
// RA3FireWeaponCollide.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's FireWeaponCollide (a torpedo of the Naginata's
// spread, the Akula's super torpedoes): when the object runs into another (not into the ground, nor into a projectile;
// with NotProducer not into what launched it), Weapon goes off: at that object (Where = OBJECT), where it is (POSITION)
// or where this one is (SELF); its source is what launched this one, if it is still there. FireOnce: only the first
// time; DestroySelf: this one goes then. Not while it lacks one of RequiredStatus or has one of ForbiddenStatus (Red
// Alert 3's statuses).
//
//   Behavior = RA3FireWeaponCollide ModuleTag_RA3FireWeaponCollide
//     Weapon = RA3_JapanAntiVehicleShipTorpedoSpreadWarhead
//     Where = POSITION
//     FireOnce = Yes
//     DestroySelf = Yes
//     NotProducer = Yes
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/CollideModule.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponCollideModuleData : public CollideModuleData
{
public:
	enum Where { AT_OBJECT, AT_POSITION, AT_SELF };

	const WeaponTemplate *m_weapon = nullptr;
	Int m_where = AT_OBJECT;
	Bool m_fireOnce = FALSE;
	Bool m_destroySelf = FALSE;
	Bool m_notProducer = FALSE;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponCollide : public CollideModule
{
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FireWeaponCollide, RA3FireWeaponCollideModuleData );
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FireWeaponCollide, "RA3FireWeaponCollide" )

public:
	RA3FireWeaponCollide( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;

private:
	Bool m_fired;
};
