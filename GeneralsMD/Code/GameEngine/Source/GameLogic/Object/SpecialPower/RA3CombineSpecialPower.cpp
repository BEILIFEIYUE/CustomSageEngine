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

// RA3CombineSpecialPower.cpp -- a unit joins another one, or is sent away (RA3CombineSpecialPower.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3CombineSpecialPower.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3CombineSpecialPower::RA3CombineSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ) { }
RA3CombineSpecialPower::~RA3CombineSpecialPower() { }
void RA3CombineSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3CombineSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}
void RA3CombineSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (5F125A, 640CB0) both have an AI, it is with none yet, the other has room; the power goes off, then it is on its way
void RA3CombineSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getObject() );
	if (ai == nullptr || !ai->mayCombineWith( obj ) || !isReady())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	ai->combineWith( obj );
}

//-------------------------------------------------------------------------------------------------
RA3UncombineSpecialPower::RA3UncombineSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ) { }
RA3UncombineSpecialPower::~RA3UncombineSpecialPower() { }
void RA3UncombineSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3UncombineSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}
void RA3UncombineSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (61AE58) all of them
void RA3UncombineSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getObject() ))
		ai->uncombineAll();
}
