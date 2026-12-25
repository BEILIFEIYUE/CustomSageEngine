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

// ---------------------------------------------------------------------------
// RA3VeterancyCrateCollide.cpp -- 1:1 Red Alert 3 module for
// VeterancyCrateCollide.xsd (1.12: vtable C40AA0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3VeterancyCrateCollide.h"

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include "RA3VeterancyCrateCollideOld.inl"

//-------------------------------------------------------------------------------------------------
RA3VeterancyCrateCollide::RA3VeterancyCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3VeterancyCrateCollide::~RA3VeterancyCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
/// (766020, E1) one rank; none with AddsOwnerVeterancy, whose crate nobody can have anyway (7060C0): 1.12 has nothing that adds the
/// crate's own
Int RA3VeterancyCrateCollide::getLevelsToGain() const
{
	if (!ownEffect())
		return getLevelsToGainOld();
	return getRA3VeterancyCrateCollideModuleData()->m_addsOwnerVeterancy ? 0 : 1;
}

//-------------------------------------------------------------------------------------------------
/// (7060C0, E1) as any crate; not one in the air (status AIRBORNE_TARGET), not with AddsOwnerVeterancy; a pilot only gets into his own
/// player's that do not fly. Whether it can still rise is not asked: the crate is used up all the same
Bool RA3VeterancyCrateCollide::isValidToExecute(const Object *other) const
{
	if (!ownPickup())
		return isValidToExecuteOld(other);

	const RA3VeterancyCrateCollideModuleData *d = getRA3VeterancyCrateCollideModuleData();
	if (!RA3CrateCollide::isValidToExecute(other) || RA3WeaponStatuses::isOn(other, "AIRBORNE_TARGET") || d->m_addsOwnerVeterancy)
		return FALSE;
	return !d->m_isPilot ||
		(other->getControllingPlayer() == getObject()->getControllingPlayer() && !other->isUsingAirborneLocomotor());
}

//-------------------------------------------------------------------------------------------------
/// (766020, 75C200, E1) without RangeOfEffect the collector, else every one of his player's within it of him, each to its next rank (the
/// points it lacks, not scaled; shown unless it is a pilot). AffectsUpToLevel is not looked at, and there is no sound. A pilot's name
/// goes to the one he got into
Bool RA3VeterancyCrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);
	if (other == nullptr)
		return TRUE;

	const RA3VeterancyCrateCollideModuleData *d = getRA3VeterancyCrateCollideModuleData();
	if (d->m_rangeOfEffect == 0)
	{
		raise(other);
	}
	else
	{
		PartitionFilterSamePlayer samePlayer(other->getControllingPlayer());
		PartitionFilterSameMapStatus sameMap(other);
		PartitionFilter *filters[] = { &samePlayer, &sameMap, nullptr };
		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(other->getPosition(), (Real)d->m_rangeOfEffect,
			FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *one = iter->first(); one != nullptr; one = iter->next())
			raise(one);
	}
	if (d->m_isPilot)
		RA3Scripts::transferObjectName(getObject()->getName(), other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3VeterancyCrateCollide::raise(Object *obj) const
{
	RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(obj);
	for (Int left = getLevelsToGain(); tracker != nullptr && left > 0; --left)
	{
		if (!tracker->gainExpForLevel(1, FALSE))
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3VeterancyCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3VeterancyCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3VeterancyCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
