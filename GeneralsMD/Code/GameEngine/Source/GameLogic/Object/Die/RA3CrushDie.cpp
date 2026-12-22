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

// RA3CrushDie.cpp -- 1:1 module for CrushDie.xsd

#include "PreRTS.h"

#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicPhysics.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3CrushDie.h"
#include "GameLogic/Object.h"

namespace
{
CrushEnum ra3CrushLocationCheck(Object *crusherObject, Object *victimObject)
{
	if (crusherObject == nullptr || victimObject == nullptr)
		return NO_CRUSH;

	const Bool frontCrushed = victimObject->getBodyModule()->getFrontCrushed();
	const Bool backCrushed = victimObject->getBodyModule()->getBackCrushed();

	const Coord3D *otherDir = victimObject->getUnitDirectionVector2D();
	const Coord3D *pos = crusherObject->getPosition();
	const Coord3D *otherPos = victimObject->getPosition();
	Coord3D crusherAt = *pos;
	if (TheGlobalData->m_ra3Only && crusherObject->getPhysics() && !LogicPhysics::crushesOnContact(crusherObject, victimObject))
	{
		const Coord3D *vel = crusherObject->getPhysics()->getVelocity();
		crusherAt.x -= 0.5f * vel->x;
		crusherAt.y -= 0.5f * vel->y;
		pos = &crusherAt;
	}

	const Real crushPointOffsetDistance = victimObject->getGeometryInfo().getMajorRadius() * 0.5f;

	Coord3D crushPointOffset;
	crushPointOffset.x = otherDir->x * crushPointOffsetDistance;
	crushPointOffset.y = otherDir->y * crushPointOffsetDistance;
	crushPointOffset.z = 0.0f;

	CrushEnum retval = NO_CRUSH;
	Real bestDist = 99999.0f;

	if (!frontCrushed && !backCrushed)
	{
		const Real dx = otherPos->x - pos->x;
		const Real dy = otherPos->y - pos->y;
		bestDist = dx * dx + dy * dy;
		retval = TOTAL_CRUSH;
	}

	if (!frontCrushed)
	{
		const Real dx = (otherPos->x + crushPointOffset.x) - pos->x;
		const Real dy = (otherPos->y + crushPointOffset.y) - pos->y;
		const Real dist = dx * dx + dy * dy;
		if (dist < bestDist)
		{
			retval = backCrushed ? TOTAL_CRUSH : FRONT_END_CRUSH;
			bestDist = dist;
		}
	}

	if (!backCrushed)
	{
		const Real dx = (otherPos->x - crushPointOffset.x) - pos->x;
		const Real dy = (otherPos->y - crushPointOffset.y) - pos->y;
		const Real dist = dx * dx + dy * dy;
		if (dist < bestDist)
		{
			retval = frontCrushed ? TOTAL_CRUSH : BACK_END_CRUSH;
			bestDist = dist;
		}
	}

	return retval;
}
}

//-------------------------------------------------------------------------------------------------
void RA3CrushDieModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "TotalCrushSound",          INI::parseAudioEventRTS, nullptr, offsetof(RA3CrushDieModuleData, m_crushSounds[TOTAL_CRUSH]) },
		{ "BackEndCrushSound",        INI::parseAudioEventRTS, nullptr, offsetof(RA3CrushDieModuleData, m_crushSounds[BACK_END_CRUSH]) },
		{ "FrontEndCrushSound",       INI::parseAudioEventRTS, nullptr, offsetof(RA3CrushDieModuleData, m_crushSounds[FRONT_END_CRUSH]) },
		{ "TotalCrushSoundPercent",   INI::parseInt,           nullptr, offsetof(RA3CrushDieModuleData, m_crushSoundPercent[TOTAL_CRUSH]) },
		{ "BackEndCrushSoundPercent", INI::parseInt,           nullptr, offsetof(RA3CrushDieModuleData, m_crushSoundPercent[BACK_END_CRUSH]) },
		{ "FrontEndCrushSoundPercent",INI::parseInt,           nullptr, offsetof(RA3CrushDieModuleData, m_crushSoundPercent[FRONT_END_CRUSH]) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CrushDie::RA3CrushDie(Thing *thing, const ModuleData *moduleData)
	: RA3DieModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3CrushDie::~RA3CrushDie()
{
}

//-------------------------------------------------------------------------------------------------
void RA3CrushDie::onDie(const DamageInfo *damageInfo)
{
	if (!isDieApplicable(damageInfo))
		return;

	if (damageInfo->in.m_damageType != DAMAGE_CRUSH)
		return;

	Object *damageDealer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	const CrushEnum crushType = damageDealer ? ra3CrushLocationCheck(damageDealer, getObject()) : TOTAL_CRUSH;

	if (crushType != NO_CRUSH)
	{
		const RA3CrushDieModuleData *md = getRA3CrushDieModuleData();
		if (!md->m_crushSounds[crushType].getEventName().isEmpty())
		{
			if (GameLogicRandomValue(0, 99) < md->m_crushSoundPercent[crushType])
			{
				AudioEventRTS crushSound(md->m_crushSounds[crushType]);
				crushSound.setObjectID(getObject()->getID());
				TheAudio->addAudioEvent(&crushSound);
			}
		}
		if (Object *me = getObject())
		{
			me->getBodyModule()->setFrontCrushed(crushType == TOTAL_CRUSH || crushType == FRONT_END_CRUSH);
			me->getBodyModule()->setBackCrushed(crushType == TOTAL_CRUSH || crushType == BACK_END_CRUSH);

			ModelConditionFlags newCrushed;
			newCrushed.set(MODELCONDITION_FRONTCRUSHED, crushType == TOTAL_CRUSH || crushType == FRONT_END_CRUSH);
			newCrushed.set(MODELCONDITION_BACKCRUSHED, crushType == TOTAL_CRUSH || crushType == BACK_END_CRUSH);

			if (me->getDrawable())
				me->getDrawable()->clearAndSetModelConditionFlags(
					MAKE_MODELCONDITION_MASK2(MODELCONDITION_BACKCRUSHED, MODELCONDITION_FRONTCRUSHED),
					newCrushed);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CrushDie::crc(Xfer *xfer)
{
	RA3DieModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CrushDie::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3DieModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CrushDie::loadPostProcess()
{
	RA3DieModule::loadPostProcess();
}
