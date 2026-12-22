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
// RA3DynamicsDraw.cpp -- 1:1 module for DynamicsDraw.xsd
// (retail W3DDynamicsDraw ctor 0x009125F0, hash 0x9BE6ADBB).
// ---------------------------------------------------------------------------

#include <windows.h>
#include "Common/INI.h"
#include "Common/Xfer.h"
#include "W3DDevice/GameClient/Module/RA3DynamicsDraw.h"

void RA3DynamicsDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ModelDrawModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Collision",          INI::parseInt,  nullptr, offsetof(RA3DynamicsDrawModuleData, m_collision) },
		{ "IntuitiveCollision", INI::parseInt,  nullptr, offsetof(RA3DynamicsDrawModuleData, m_intuitiveCollision) },
		{ "DrawPriority",       INI::parseInt,  nullptr, offsetof(RA3DynamicsDrawModuleData, m_drawPriority) },
		{ "LODPriority",        INI::parseInt,  nullptr, offsetof(RA3DynamicsDrawModuleData, m_lodPriority) },
		{ "Explodiness",        INI::parseReal, nullptr, offsetof(RA3DynamicsDrawModuleData, m_explodiness) },
		{ "FlingPerturbation",  INI::parseReal, nullptr, offsetof(RA3DynamicsDrawModuleData, m_flingPerturbation) },
		{ "InitiallyActive",    INI::parseBool, nullptr, offsetof(RA3DynamicsDrawModuleData, m_initiallyActive) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3DynamicsDraw::RA3DynamicsDraw( Thing *thing, const ModuleData *moduleData )
	: RA3ModelDraw( thing, moduleData )
{
}

RA3DynamicsDraw::~RA3DynamicsDraw()
{
}

void RA3DynamicsDraw::crc( Xfer *xfer )
{
	RA3ModelDraw::crc( xfer );
}

void RA3DynamicsDraw::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3ModelDraw::xfer( xfer );
}

void RA3DynamicsDraw::loadPostProcess()
{
	RA3ModelDraw::loadPostProcess();
}
