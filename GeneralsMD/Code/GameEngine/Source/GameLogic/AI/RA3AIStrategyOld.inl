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

// RA3AIStrategyOld.inl -- the hunting tactic's order as GGC_RA3_AI_HUNT_OLD=1 and the other games give it. Included by RA3AIStrategy.cpp

/// a command 1.12 has not got (787500)
void RA3AIPlayer::oldHuntOrder( Object *unit, AIUpdateInterface *ai )
{
	if (mayOrder(unit, AICMD_HUNT, nullptr, unit->getPosition()))
		RA3Orders::aiHuntOld(ai, RA3Orders::ORIGIN_AI_PLAYER, CMD_FROM_AI);
}
