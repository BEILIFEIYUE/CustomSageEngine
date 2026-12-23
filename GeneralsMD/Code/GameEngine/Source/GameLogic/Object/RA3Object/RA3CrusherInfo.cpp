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

// FILE: RA3CrusherInfo.cpp ////////////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 object crushes and how it is crushed (XSD CrusherInfo and SquishCollide)
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/ModelState.h"
#include "GameLogic/RA3Object/RA3CrusherInfo.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3CrusherInfo &RA3CrusherInfo::of(const ThingTemplate *tt)
{
	return RA3GameObjectTemplate::of(tt).getCrusherInfo();
}

//-------------------------------------------------------------------------------------------------
/** The rest of the line after a "|": an object filter's tokens; those before it to the callback */
//-------------------------------------------------------------------------------------------------
template <class F> static AsciiString parseUpToFilter(INI *ini, F before)
{
	Bool inFilter = FALSE;
	std::string filter;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (strcmp(token, "|") == 0)
		{
			inFilter = TRUE;
		}
		else if (inFilter)
		{
			if (!filter.empty())
				filter += ' ';
			filter += token;
		}
		else
		{
			before(token);
		}
	}
	return AsciiString(filter.c_str());
}

//-------------------------------------------------------------------------------------------------
void RA3CrusherInfo::parseExtraLevels(INI *ini)
{
	ExtraLevels e;
	e.crusher = (UnsignedByte)INI::scanInt(ini->getNextToken());
	e.crushable = (UnsignedByte)INI::scanInt(ini->getNextToken());
	e.filter = parseUpToFilter(ini, [&e](const char *token)
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(token);
		if (bit >= 0)
			e.conditions.push_back(bit);
	});
	if (!e.conditions.empty() || e.filter.isNotEmpty())
		m_extraLevels.push_back(e);
}

//-------------------------------------------------------------------------------------------------
void RA3CrusherInfo::parseExtraKillDelay(INI *ini)
{
	ExtraKillDelay e;
	e.delayMs = INI::scanInt(ini->getNextToken());
	e.deceleratePct = INI::scanReal(ini->getNextToken());
	e.filter = parseUpToFilter(ini, [](const char *) {});
	if (e.filter.isNotEmpty())
		m_extraKillDelays.push_back(e);
}
