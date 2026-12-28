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
// CC3TiberiumGrowthModBehavior.cpp -- Command & Conquer 3 1.9
// TiberiumGrowthModBehavior (0x66F011 create, 0x5F89E8 onBuildComplete,
// 0x5F88EF findField, 0x5F8898 applyMod, 0x5F88C7 clearMod, 0x5F8A35 onDie/onDelete).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <cmath>
#include <cstring>

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/CC3TiberiumFieldBehavior.h"
#include "GameLogic/Module/CC3TiberiumGrowthModBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
CC3TiberiumGrowthModBehavior::CC3TiberiumGrowthModBehavior(Thing *thing, const ModuleData *moduleData)
	: RA3TiberiumGrowthModBehavior(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumGrowthModBehavior::~CC3TiberiumGrowthModBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x5F88EF + 0x5F8898 (CC3 E2): find closest unmodulated TiberiumField within (fieldRadius + 2.0)
/// of this structure, apply fabs(multiplier), and set HAS_TIBERIUM_GROWTH_MOD (status 112).
void CC3TiberiumGrowthModBehavior::attachToNearestField()
{
	Object *me = getObject();
	if (me == nullptr || me->isEffectivelyDead() || TheGameLogic == nullptr)
		return;

	const Coord3D &myPos = *me->getPosition();
	const Real myMajor = me->getGeometryInfo().getMajorRadius();

	Object *bestField = nullptr;
	Real bestDistSq = 0.0f;
	Bool bestIsBlue = FALSE;

	for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
	{
		if (o == me || o->isEffectivelyDead() || o->isDestroyed())
			continue;
		if (RA3WeaponStatuses::isOn(o, "HAS_TIBERIUM_GROWTH_MOD"))
			continue;

		Real fieldRadius = 0.0f;
		Bool isBlue = FALSE;
		if (const CC3TiberiumFieldBehavior *tfb = CC3TiberiumFieldBehavior::of(o))
		{
			fieldRadius = tfb->getRadius();
			if (strstr(tfb->getCrystalTemplateName().str(), "Blue") != nullptr)
				isBlue = TRUE;
		}
		else if (const CC3TiberiumField *tf = CC3TiberiumField::of(o))
		{
			fieldRadius = tf->getRadius();
			if (strstr(tf->getCrystalTemplateName().str(), "Blue") != nullptr)
				isBlue = TRUE;
		}
		else
		{
			continue;
		}

		const Real dx = o->getPosition()->x - myPos.x;
		const Real dy = o->getPosition()->y - myPos.y;
		const Real distSq = dx * dx + dy * dy;
		const Real maxDist = fieldRadius + 2.0f + myMajor;
		if (distSq > maxDist * maxDist)
			continue;

		if (bestField == nullptr || distSq < bestDistSq)
		{
			bestField = o;
			bestDistSq = distSq;
			bestIsBlue = isBlue;
		}
	}

	if (bestField == nullptr)
		return;

	const RA3TiberiumGrowthModBehaviorModuleData *d = getGrowthModData();
	const Real rawMult = (bestIsBlue && d->m_blueTiberiumMultiplier != 1.0f)
		? d->m_blueTiberiumMultiplier
		: d->m_greenTiberiumMultiplier;
	const Real mult = fabsf(rawMult);

	m_fieldID = bestField->getID();
	if (CC3TiberiumFieldBehavior *tfb = CC3TiberiumFieldBehavior::of(bestField))
		tfb->setGrowthMod(mult);
	if (CC3TiberiumField *tf = CC3TiberiumField::of(bestField))
		tf->setGrowthMod(mult);
	RA3WeaponStatuses::setByData(bestField, "HAS_TIBERIUM_GROWTH_MOD", TRUE);
}

//-------------------------------------------------------------------------------------------------
/// 0x5F88C7 (CC3 E2): reset growth modifier on bound field and clear HAS_TIBERIUM_GROWTH_MOD.
void CC3TiberiumGrowthModBehavior::detachFromField()
{
	if (m_fieldID == INVALID_ID)
		return;
	if (Object *fieldObj = TheGameLogic ? TheGameLogic->findObjectByID(m_fieldID) : nullptr)
	{
		if (CC3TiberiumFieldBehavior *tfb = CC3TiberiumFieldBehavior::of(fieldObj))
			tfb->setGrowthMod(0.0f);
		if (CC3TiberiumField *tf = CC3TiberiumField::of(fieldObj))
			tf->setGrowthMod(0.0f);
		RA3WeaponStatuses::setByData(fieldObj, "HAS_TIBERIUM_GROWTH_MOD", FALSE);
	}
	m_fieldID = INVALID_ID;
}
