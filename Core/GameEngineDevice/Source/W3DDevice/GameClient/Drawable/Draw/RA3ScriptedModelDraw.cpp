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
#include "Common/LogicSwitch.h"
#include "Common/SageAssetManager.h"
#include "Common/Xfer.h"
#include "W3DDevice/GameClient/Module/RA3ScriptedModelDraw.h"

void RA3ScriptedModelDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ModelDrawModuleData::buildFieldParse(p);
}

RA3ScriptedModelDraw::RA3ScriptedModelDraw( Thing *thing, const ModuleData *moduleData )
	: RA3ModelDraw( thing, moduleData )
{
}

RA3ScriptedModelDraw::~RA3ScriptedModelDraw()
{
}

void RA3ScriptedModelDraw::crc( Xfer *xfer )
{
	RA3ModelDraw::crc( xfer );
}

/// GGC_RA3_DRAW_SAVE_OLD=1, and the other games: a loaded game shows each thing's animation from its beginning, and its parts as they are at first
static Bool savesLook()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DRAW_SAVE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/** 0x90DF70 (its version 3): how far its animation is, how fast it goes and what of its parts is shown (RA3ModelDraw::xferLook). It keeps more that is not
	* needed here: the model conditions (+400) are the Drawable's, whether it is hidden (+105) or in the fog (+16) is told anew; the thing whose
	* bone it is fixed to (+208 to +244, 0x90CE60), further models in it (+368, 0x9035F0) and the outline (+652) are not kept: ours come from the states,
	* or there are none */
void RA3ScriptedModelDraw::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 2;
	XferVersion version = savesLook() ? currentVersion : 1;
	xfer->xferVersion( &version, currentVersion );
	RA3ModelDraw::xfer( xfer );
	if (version >= 2)		// 2: its look
		xferLook( xfer );
}

void RA3ScriptedModelDraw::loadPostProcess()
{
	RA3ModelDraw::loadPostProcess();
}
