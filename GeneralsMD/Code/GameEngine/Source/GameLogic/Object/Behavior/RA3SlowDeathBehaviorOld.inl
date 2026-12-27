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

// RA3SlowDeathBehaviorOld.inl -- a thrown one held by a tree: Command & Conquer 3's, and Red Alert 3's with
// GGC_RA3_FLUNG_LAND_OLD=1 (1.12's 7C4E40 has no such step). Included by RA3SlowDeathBehavior.cpp.

#pragma once

static void heldByTreeOld(Object *obj, const RA3SlowDeathBehaviorModuleData *d)
{
	if (PhysicsBehavior *phys = obj->getPhysics())
	{
		if (Object *tree = TheGameLogic->findObjectByID(phys->getLastCollidee()))
		{
			if (tree->isKindOf(KINDOF_SHRUBBERY))
			{
				obj->setDisabled(DISABLED_HELD);
				obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_FLAILING));
				obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_BOUNCING));
				obj->setModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_PARACHUTING));
				obj->setPositionZ(obj->getPosition()->z - (d->m_sinkRate * 50.0f));
				if (!obj->isAboveTerrain())
					TheGameLogic->destroyObject(obj);
			}
		}
	}
}
