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

#include "GameLogic/Module/RA3ProjectileReplaceSelfSpecialAbility.h"
#include "Common/Xfer.h"

void RA3ProjectileReplaceSelfSpecialAbilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ReplaceSelfSpecialAbilityModuleData::buildFieldParse(p);
}

RA3ProjectileReplaceSelfSpecialAbility::RA3ProjectileReplaceSelfSpecialAbility( Thing *thing, const ModuleData *moduleData )
	: RA3ReplaceSelfSpecialAbility( thing, moduleData )
{
}

RA3ProjectileReplaceSelfSpecialAbility::~RA3ProjectileReplaceSelfSpecialAbility() {}

void RA3ProjectileReplaceSelfSpecialAbility::crc( Xfer *xfer ) { RA3ReplaceSelfSpecialAbility::crc( xfer ); }
void RA3ProjectileReplaceSelfSpecialAbility::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3ReplaceSelfSpecialAbility::xfer( xfer );
}
void RA3ProjectileReplaceSelfSpecialAbility::loadPostProcess() { RA3ReplaceSelfSpecialAbility::loadPostProcess(); }
