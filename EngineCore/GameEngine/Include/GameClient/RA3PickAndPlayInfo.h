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

// RA3PickAndPlayInfo.h -- a unit's answer to an order to use one of Red Alert 3's special powers.

#pragma once

#include "GameClient/CommandXlat.h"

class RA3SpecialPowerTemplate;
class ThingTemplate;

class RA3PickAndPlayInfo : public PickAndPlayInfo
{
public:
	const RA3SpecialPowerTemplate *m_ra3SpecialPowerTemplate = nullptr;	///< CustomSageEngine (R5.12)
	const ThingTemplate *m_remembered = nullptr;	///< no drawable any more: what the picture in the fog shows
	Bool m_rememberedGarrisoned = FALSE;
};
