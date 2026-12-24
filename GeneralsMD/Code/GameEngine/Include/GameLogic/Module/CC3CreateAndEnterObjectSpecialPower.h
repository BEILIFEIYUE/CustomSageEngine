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

// CC3CreateAndEnterObjectSpecialPower.h -- Command & Conquer 3: what the list makes, its user gets into (the foxhole)
// (CreateAndEnterObjectSpecialPower, an OCLSpecialPower; 1.9: 6549D7 / 654AB7, the made object 640CD6).
// One with an AI of its own (a transport) is entered later (DELAYED_ENTER_STRUCTURE), by the user's AI once idle (61CBC5:
// CC3AIUpdateInterface). GGC_CC3_CALLTRANSPORT_OLD=1: it is made and not entered

#pragma once

#include "GameLogic/Module/RA3OCLSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3CreateAndEnterObjectSpecialPower : public RA3OCLSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CreateAndEnterObjectSpecialPower, "CC3CreateAndEnterObjectSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3CreateAndEnterObjectSpecialPower, RA3OCLSpecialPowerModuleData )

public:
	CC3CreateAndEnterObjectSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	/// one of obj's (a squad has two: the foxhole and the transport); waiting: the one that has something to be entered later
	static CC3CreateAndEnterObjectSpecialPower *of( const Object *obj, Bool waiting );
	static Bool entersLater();
	/// (AI+1028) what is to be entered later
	ObjectID getCalled() const { return m_called; }
	void setCalled( ObjectID id ) { m_called = id; }

private:
	ObjectID m_called = INVALID_ID;

	/// the user into what was made since that id
	void enterMade( ObjectID first );
};
