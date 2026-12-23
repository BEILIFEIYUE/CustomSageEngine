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

#include <windows.h>
#include "Common/Xfer.h"
#include "W3DDevice/GameClient/Module/RA3StreamDraw.h"

void RA3StreamDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ModelDrawModuleData::buildFieldParse(p);
}

RA3StreamDraw::RA3StreamDraw( Thing *thing, const ModuleData *moduleData )
	: RA3LaserDraw( thing, moduleData )
{
}

RA3StreamDraw::~RA3StreamDraw()
{
}

void RA3StreamDraw::crc( Xfer *xfer )
{
	RA3LaserDraw::crc( xfer );
}

void RA3StreamDraw::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3LaserDraw::xfer( xfer );
}

void RA3StreamDraw::loadPostProcess()
{
	RA3LaserDraw::loadPostProcess();
}
