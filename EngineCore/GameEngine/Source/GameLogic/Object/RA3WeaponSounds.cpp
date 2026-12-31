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

// FILE: RA3WeaponSounds.cpp //////////////////////////////////////////////////////////////////////
// CustomSageEngine (Red Alert 3, R5.12): the sounds of Red Alert 3's weapons besides FireSound (RA3WeaponSounds.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h" // This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3WeaponSounds.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

#include <map>
#include <vector>

namespace
{
struct Loop
{
	const WeaponTemplate *weapon = nullptr;
	WeaponSlotType slot = PRIMARY_WEAPON;
	std::vector<AudioHandle> handles;
};

std::map<ObjectID, Loop> s_loops;

/// (6F9070: the handle is the weapon's own machine's, +84h)
std::map<std::pair<ObjectID, Int>, Loop> s_loopOf;

Bool byWeaponState()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIRING_LOOP_OLD");
	return RA3Weapon::ra3MachineOn() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

void stopLoop(Loop &l)
{
	if (TheAudio)
		for (size_t i = 0; i < l.handles.size(); ++i)
			TheAudio->removeAudioEvent(l.handles[i]);
	l.handles.clear();
	l.weapon = nullptr;
}

/// (6F9070) unless it still plays
void begin(const Object *obj, const Weapon *weapon)
{
	const AudioEventRTS &sound = RA3WeaponTemplate::of(weapon->getTemplate()).getRA3FiringLoopSound();
	if (sound.getEventName().isEmpty())
		return;
	Loop &its = s_loopOf[std::make_pair(obj->getID(), (Int)weapon->getWeaponSlot())];
	if (its.weapon == weapon->getTemplate())
		for (const AudioHandle handle : its.handles)
			if (TheAudio->isCurrentlyPlaying(handle))
				return;
	stopLoop(its);
	its.weapon = weapon->getTemplate();
	its.slot = weapon->getWeaponSlot();
	AudioEventRTS loop(sound);
	loop.setObjectID(obj->getID());
	RA3PlaySoundParts(loop, &its.handles);
}

/// (6DC190, 7BDF60) as the weapon stands now
bool goesOn(ObjectID id, const Loop &its, UnsignedInt now)
{
	const Object *obj = TheGameLogic->findObjectByID(id);
	const Weapon *weapon = obj != nullptr && !obj->isEffectivelyDead() ? obj->getWeaponInWeaponSlot(its.slot) : nullptr;
	if (weapon == nullptr || weapon->getTemplate() != its.weapon)
		return false;
	const RA3Weapon &own = RA3Weapon::orNone(weapon);
	switch (own.ra3MachineState())
	{
		case RA3Weapon::STATE_READY:
			return own.ra3RequestFrame() + 1 >= now;
		case RA3Weapon::STATE_RELOAD:
			return !RA3WeaponTemplate::of(its.weapon).getRA3FiringLoopSoundStopsOnReload();
		default:
			return true;
	}
}
} // namespace

void RA3WeaponSounds::preFires(const Object *obj, const Weapon *weapon)
{
	if (obj != nullptr && weapon != nullptr && TheAudio && byWeaponState())
		begin(obj, weapon);
}

void RA3WeaponSounds::shotFired(const Object *obj, const Weapon *weapon)
{
	if (!obj || !weapon || !TheAudio)
		return;
	const WeaponTemplate *wt = weapon->getTemplate();
	if (RA3Weapon::orNone(weapon).wasRA3FirstShotOfClip() && !RA3WeaponTemplate::of(wt).getRA3FireSoundPerClip().getEventName().isEmpty())
	{
		AudioEventRTS clip(RA3WeaponTemplate::of(wt).getRA3FireSoundPerClip());
		clip.setObjectID(obj->getID());
		TheAudio->addAudioEvent(&clip);
	}
	if (byWeaponState())
	{
		begin(obj, weapon);
		return;
	}
	if (RA3WeaponTemplate::of(wt).getRA3FiringLoopSound().getEventName().isEmpty())
		return;
	Loop &l = s_loops[obj->getID()];
	if (l.weapon == wt && !l.handles.empty())
		return;
	stopLoop(l);
	l.weapon = wt;
	l.slot = weapon->getWeaponSlot();
	AudioEventRTS loop(RA3WeaponTemplate::of(wt).getRA3FiringLoopSound());
	loop.setObjectID(obj->getID());
	RA3PlaySoundParts(loop, &l.handles);
}

void RA3WeaponSounds::stop(const Object *obj)
{
	if (!obj)
		return;
	std::map<ObjectID, Loop>::iterator it = s_loops.find(obj->getID());
	if (it == s_loops.end())
		return;
	stopLoop(it->second);
	s_loops.erase(it);
}

void RA3WeaponSounds::update()
{
	if (!TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = s_loopOf.begin(); it != s_loopOf.end();)
	{
		if (goesOn(it->first.first, it->second, now))
		{
			++it;
			continue;
		}
		stopLoop(it->second);
		it = s_loopOf.erase(it);
	}
	for (std::map<ObjectID, Loop>::iterator it = s_loops.begin(); it != s_loops.end();)
	{
		Loop &l = it->second;
		const Object *obj = TheGameLogic->findObjectByID(it->first);
		const Weapon *w = obj ? obj->getWeaponInWeaponSlot(l.slot) : nullptr;
		bool firing = obj && !obj->isEffectivelyDead() && w && w->getTemplate() == l.weapon && !l.handles.empty();
		// half a second past when it could have fired again; one that stops when it reloads: a third of a second after
		// its last shot without another (only what the weapon keeps is read: getStatus() would update it)
		if (firing && now > w->getPossibleNextShotFrame() + LOGICFRAMES_PER_SECOND / 2)
			firing = false;
		if (firing && RA3WeaponTemplate::of(l.weapon).getRA3FiringLoopSoundStopsOnReload() && now > w->getLastShotFrame() + LOGICFRAMES_PER_SECOND / 3)
			firing = false;
		if (firing)
		{
			++it;
			continue;
		}
		stopLoop(l);
		it = s_loops.erase(it);
	}
}

void RA3WeaponSounds::reset()
{
	for (std::map<ObjectID, Loop>::iterator it = s_loops.begin(); it != s_loops.end(); ++it)
		stopLoop(it->second);
	s_loops.clear();
	for (auto &each : s_loopOf)
		stopLoop(each.second);
	s_loopOf.clear();
}
