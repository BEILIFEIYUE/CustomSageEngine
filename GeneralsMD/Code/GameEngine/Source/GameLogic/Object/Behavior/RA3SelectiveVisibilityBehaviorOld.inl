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

// RA3SelectiveVisibilityBehaviorOld.inl -- who sees it before 1.12's 704F60 was read (its bits: allies, enemies, neutrals): with
// GGC_RA3_SELECTIVE_VIEW_OLD=1, and the later games. Included by RA3SelectiveVisibilityBehavior.cpp.

#pragma once

UpdateSleepTime RA3SelectiveVisibilityBehavior::updateOld()
{
	const RA3SelectiveVisibilityBehaviorModuleData *d = getRA3SelectiveVisibilityBehaviorModuleData();
	Object *obj = getObject();
	Drawable *draw = obj ? obj->getDrawable() : nullptr;
	if (draw && ThePlayerList)
	{
		const Player *localPlayer = ThePlayerList->getLocalPlayer();
		const Player *ownerPlayer = obj->getControllingPlayer();
		if (localPlayer && ownerPlayer)
		{
			UnsignedInt bit = 0;
			if (localPlayer == ownerPlayer)
				bit = (1u << 0) | (1u << 3); // ALLIES | SAME_PLAYER
			else
			{
				const Relationship rel = ownerPlayer->getRelationship(localPlayer->getDefaultTeam());
				if (rel == ALLIES)
					bit = (1u << 0);
				else if (rel == ENEMIES)
					bit = (1u << 1);
				else
					bit = (1u << 2);
			}
			draw->setDrawableHidden((d->m_allowedMask & bit) == 0);
		}
	}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
}
