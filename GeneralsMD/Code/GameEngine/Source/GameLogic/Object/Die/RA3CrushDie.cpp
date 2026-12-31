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
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3CrushDie.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
/** (6E99D0, E1) which of three points of the victim the crusher is nearest to: its middle, or half its radius before or behind
	* it. An end that is crushed already is not asked; nearest to an end while the other one is crushed: all of it */
CrushEnum ra3CrushLocationCheck(Object *crusher, Object *victim)
{
	if (!crusher || !victim)
		return NO_CRUSH;
	const Bool frontGone = victim->getBodyModule()->getFrontCrushed();
	const Bool backGone = victim->getBodyModule()->getBackCrushed();
	const Bool own = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRUSH_POINT_OLD"));

	Coord3D from = *crusher->getPosition();
	if (!own && crusher->getPhysics() && !RA3Crush::crushesOnContact(crusher, victim))
	{
		const Coord3D *speed = crusher->getPhysics()->getVelocity();
		from.x -= 0.5f * speed->x;
		from.y -= 0.5f * speed->y;
	}
	const GeometryInfo &shape = victim->getGeometryInfo();
	const Real half = (own ? shape.getBoundingCircleRadius() : shape.getMajorRadius()) * 0.5f;
	const Coord3D *at = victim->getPosition();
	const Coord3D *ahead = victim->getUnitDirectionVector2D();
	const Real ox = ahead->x * half, oy = ahead->y * half;
	const auto far2 = [&](Real x, Real y) { const Real dx = x - from.x, dy = y - from.y; return dx * dx + dy * dy; };

	CrushEnum where = NO_CRUSH;
	Real nearest = 99999.0f;
	if (!frontGone && !backGone)
	{
		where = TOTAL_CRUSH;
		nearest = far2(at->x, at->y);
	}
	const Real front = far2(at->x + ox, at->y + oy);
	if (!frontGone && front < nearest)
	{
		where = backGone ? TOTAL_CRUSH : FRONT_END_CRUSH;
		nearest = front;
	}
	if (!backGone && far2(at->x - ox, at->y - oy) < nearest)
		where = frontGone ? TOTAL_CRUSH : BACK_END_CRUSH;
	return where;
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
/** (7520C0, E1) crushed: which end, or all of it (without a crusher too); its body keeps it, its model shows it. The sounds are
	* Command & Conquer 3's data: 1.12's CrushDie has none, and takes no chance */
void RA3CrushDie::onDie(const DamageInfo *damageInfo)
{
	if (!isDieApplicable(damageInfo) || damageInfo->in.m_damageType != DAMAGE_CRUSH)
		return;
	Object *me = getObject();
	Object *crusher = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	const CrushEnum where = crusher ? ra3CrushLocationCheck(crusher, me) : TOTAL_CRUSH;
	if (where == NO_CRUSH)
		return;

	const RA3CrushDieModuleData *d = getRA3CrushDieModuleData();
	if (!d->m_crushSounds[where].getEventName().isEmpty() && GameLogicRandomValue(0, 99) < d->m_crushSoundPercent[where])
	{
		AudioEventRTS sound(d->m_crushSounds[where]);
		sound.setObjectID(me->getID());
		TheAudio->addAudioEvent(&sound);
	}

	const Bool front = where != BACK_END_CRUSH, back = where != FRONT_END_CRUSH;
	me->getBodyModule()->setFrontCrushed(front);
	me->getBodyModule()->setBackCrushed(back);
	if (Drawable *draw = me->getDrawable())
	{
		ModelConditionFlags look;
		look.set(MODELCONDITION_FRONTCRUSHED, front);
		look.set(MODELCONDITION_BACKCRUSHED, back);
		draw->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_BACKCRUSHED, MODELCONDITION_FRONTCRUSHED), look);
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
