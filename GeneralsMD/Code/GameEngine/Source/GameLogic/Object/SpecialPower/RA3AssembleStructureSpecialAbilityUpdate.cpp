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

#include "GameLogic/Module/RA3AssembleStructureSpecialAbilityUpdate.h"
#include "Common/Xfer.h"

void RA3AssembleStructureSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

RA3AssembleStructureSpecialAbilityUpdate::RA3AssembleStructureSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

RA3AssembleStructureSpecialAbilityUpdate::~RA3AssembleStructureSpecialAbilityUpdate() {}

void RA3AssembleStructureSpecialAbilityUpdate::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3AssembleStructureSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3AssembleStructureSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
