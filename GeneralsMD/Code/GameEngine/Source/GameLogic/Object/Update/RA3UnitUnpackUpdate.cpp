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

#include "PreRTS.h"

#include "GameLogic/Module/RA3UnitUnpackUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"

void RA3UnitUnpackUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3StructureUnpackUpdateModuleData::buildFieldParse(p);
}

RA3UnitUnpackUpdate::RA3UnitUnpackUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3StructureUnpackUpdate( thing, moduleData )
{
}

RA3UnitUnpackUpdate::~RA3UnitUnpackUpdate() {}

Bool RA3UnitUnpackUpdate::isUnitUnpack() const
{
	return !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
	       !(GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD") && GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD")[0] == '1');
}

void RA3UnitUnpackUpdate::crc( Xfer *xfer ) { RA3StructureUnpackUpdate::crc( xfer ); }
void RA3UnitUnpackUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3StructureUnpackUpdate::xfer( xfer );
}
void RA3UnitUnpackUpdate::loadPostProcess() { RA3StructureUnpackUpdate::loadPostProcess(); }
