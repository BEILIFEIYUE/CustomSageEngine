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

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3BombardAreaUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	Int m_maxShots = 1;
	UnsignedInt m_delayMin = 0;    ///< frames
	UnsignedInt m_delayMax = 0;
	Real m_spreadMin = 0.0f;
	Real m_spreadMax = 0.0f;
	Int m_ra3DelayLo = -1;	///< CustomSageEngine (rules 4, E203 12-07, 8c BOMBARD_DRAW) RA3DelayFramesMin: trunc(15 x TimeDelayRange Low) (-1: none)
	Int m_ra3DelayHi = -1;	///< (E203) RA3DelayFramesMax: trunc(15 x High)
	Bool m_ra3UsePlayerStore = FALSE;	///< CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: R50-39) RA3UsePlayerStore (UsePlayerStore)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3BombardAreaUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BombardAreaUpdate, "RA3BombardAreaUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BombardAreaUpdate, RA3BombardAreaUpdateModuleData )

public:
	RA3BombardAreaUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

private:
	UnsignedInt nextDelay() const;
	UnsignedInt ra3NextDelay() const;	///< (E203, BOMBARD_DRAW) one logic draw in RA3DelayFramesMin..Max (lo >= hi: lo, no draw)
	static Bool ra3BombardDrawOn();	///< (E203) a Red Alert 3 game of rules 4 unless CSE_RA3_BOMBARD_DRAW_OLD=1
	static Bool ra3BombardOffsetsOn();	///< (E228 12-11, L3) a Red Alert 3 game of rules 4 unless CSE_RA3_BOMBARD_OFFSETS_OLD=1
	ICoord2D ra3DrawOffset() const;	///< (E228, BOMBARD_OFFSETS) two logic draws, x then y, each in [-trunc(SpreadMax), trunc(SpreadMax)]

	Int m_shots;
	UnsignedInt m_nextFrame;
	std::vector<ICoord2D> m_ra3Offsets;	///< (E228, BOMBARD_OFFSETS) the offsets drawn as it was made, one a shot (saved: version 2)
};

