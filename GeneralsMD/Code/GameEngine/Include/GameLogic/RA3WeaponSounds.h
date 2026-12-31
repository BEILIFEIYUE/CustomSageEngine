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
// CustomSageEngine (Red Alert 3, R5.12): the sounds of Red Alert 3's weapons besides FireSound (the engine's, once a shot):
// FireSoundPerClip, once a clip (the first shot of it: the conscript's burst); FiringLoopSound, while the weapon fires
// (the Hammer tank's leech beam, the Cryocopter's beam). FIRING_LOOP (6F9070, 6DC190, 7BDF60; E1): each weapon its own, begun
// with its PreFire or its Fire unless it still plays; it ends once the weapon is ready and asked for no shot, and as it
// reloads (not with FiringLoopSoundContinuesDuringReload); ours too, when the object dies. CSE_RA3_FIRING_LOOP_OLD=1: one an
// object, begun at a shot, ended with the attack or a while after the last shot. Sounds only: nothing here touches the logic.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

class Object;
class Weapon;

namespace RA3WeaponSounds
{
/// a shot of the object's weapon (FiringTracker::shotFired)
void shotFired(const Object *obj, const Weapon *weapon);
/// a PreFire of the object's weapon begins (RA3Weapon::preFireWeapon)
void preFires(const Object *obj, const Weapon *weapon);
/// its firing loops stop (its attack ended): CSE_RA3_FIRING_LOOP_OLD=1 only
void stop(const Object *obj);
/// each frame: the loops of the dead and of the weapons that stopped firing stop
void update();
/// a game ended
void reset();
}
