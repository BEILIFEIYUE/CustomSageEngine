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

// CC3Stealth.cpp -- Command & Conquer 3's stealth, Generals' StealthUpdate (CC3Stealth.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Eva.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/StealthUpdate.h"

Bool CC3Stealth::has(const Object *obj)
{
	return obj != nullptr && obj->getStealth() != nullptr;
}

Bool CC3Stealth::isGranted(const Object *obj)
{
	return has(obj) && obj->getStealth()->isGrantedBySpecialPower();
}

Bool CC3Stealth::isAllowed(Object *obj)
{
	return has(obj) && obj->getStealth()->allowedToStealth(obj);
}

void CC3Stealth::grant(Object *obj, UnsignedInt frames)
{
	if (isGranted(obj))
		obj->getStealth()->receiveGrant(TRUE, frames);
}

void CC3Stealth::markAsDetected(Object *obj, UnsignedInt frames)
{
	if (has(obj))
		obj->getStealth()->markAsDetected(frames);
}

Bool CC3Stealth::getFriendlyOpacity(const Object *obj, Real &opacity)
{
	if (!has(obj))
		return FALSE;
	const Real own = obj->getStealth()->getFriendlyOpacity();
	if (own == INVALID_OPACITY)
		return FALSE;
	opacity = own;
	return TRUE;
}

EvaMessage CC3Stealth::getEnemyDetectionEva(const Object *obj)
{
	return has(obj) ? obj->getStealth()->getEnemyDetectionEvaEvent() : EVA_Invalid;
}

EvaMessage CC3Stealth::getOwnDetectionEva(const Object *obj)
{
	return has(obj) ? obj->getStealth()->getOwnDetectionEvaEvent() : EVA_Invalid;
}
