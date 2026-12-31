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
// RA3CreateAndEnterObjectSpecialPower.h -- SAGE 2.0 CreateAndEnterObjectSpecialPower
// (CC3 1.9: 0x6549D7 / 0x654AB7, delayed transport entry 0x640CD6 / 0x61CBC5).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3OCLSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class RA3CreateAndEnterObjectSpecialPower : public RA3OCLSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CreateAndEnterObjectSpecialPower, "RA3CreateAndEnterObjectSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3CreateAndEnterObjectSpecialPower, RA3OCLSpecialPowerModuleData )

public:
	RA3CreateAndEnterObjectSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	static RA3CreateAndEnterObjectSpecialPower *of( const Object *obj, Bool waiting );
	static Bool entersLater();
	ObjectID getCalled() const { return m_called; }
	void setCalled( ObjectID id ) { m_called = id; }

private:
	ObjectID m_called = INVALID_ID;

	void enterMade( ObjectID first );
};
