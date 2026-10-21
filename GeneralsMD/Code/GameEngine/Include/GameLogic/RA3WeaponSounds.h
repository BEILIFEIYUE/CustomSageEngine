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

// FILE: RA3WeaponSounds.h ////////////////////////////////////////////////////////////////////////
// OpenCNC (Red Alert 3, R5.12): the sounds of Red Alert 3's weapons besides FireSound (the engine's, once a shot):
// FireSoundPerClip, once a clip (the first shot of it: the conscript's burst); FiringLoopSound, while the weapon fires
// (the Hammer tank's leech beam, the Cryocopter's beam): started at a shot, stopped when the attack ends, when the
// weapon has not fired for half a second past when it could have, when it reloads if it stops then
// (RA3FiringLoopSoundStopsOnReload), when the object dies. Sounds only: nothing here touches the logic.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

class Object;
class Weapon;

namespace RA3WeaponSounds
{
/// a shot of the object's weapon (FiringTracker::shotFired)
void shotFired(const Object *obj, const Weapon *weapon);
/// its firing loops stop (its attack ended)
void stop(const Object *obj);
/// each frame: the loops of the dead and of the weapons that stopped firing stop
void update();
/// a game ended
void reset();
}
