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

// RA3SwitchLocomotorsSpecialAbilityUpdate.cpp -- Red Alert 3 1.12 (0x76BBF0) /
// CC3 1.9 (0x66FECB, 0x631CA4, 0x631D39, 0x631D60)
// SwitchLocomotorsSpecialAbilityUpdate.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3SwitchLocomotorsSpecialAbilityUpdate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorsSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UseUpgradedLocomotor", INI::parseBool, nullptr, offsetof(RA3SwitchLocomotorsSpecialAbilityUpdateModuleData, m_useUpgradedLocomotor) },
		{ "TriggersFlight", INI::parseBool, nullptr, offsetof(RA3SwitchLocomotorsSpecialAbilityUpdateModuleData, m_triggersFlight) },
		{ "TriggersLanding", INI::parseBool, nullptr, offsetof(RA3SwitchLocomotorsSpecialAbilityUpdateModuleData, m_triggersLanding) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SwitchLocomotorsSpecialAbilityUpdate::RA3SwitchLocomotorsSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3SpecialAbilityUpdate(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3SwitchLocomotorsSpecialAbilityUpdate::~RA3SwitchLocomotorsSpecialAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
// KW 1.02 0x00613D40 / CC3 1.9 0x631D60: block when locomotor upgrade state already matches
// UseUpgradedLocomotor, or TriggersLanding while grounded, or TriggersFlight while airborne.
Bool RA3SwitchLocomotorsSpecialAbilityUpdate::ra3CanUseAt(const Coord3D *at, Real angle) const
{
	if (Sage::cc3UnitAbilityGateOn())
	{
		const RA3SwitchLocomotorsSpecialAbilityUpdateModuleData *d = getRA3SwitchLocomotorsSpecialAbilityUpdateModuleData();
		const Object *obj = getObject();
		const RA3AIUpdateInterface *ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAIUpdateInterface()) : nullptr;
		if ((ai != nullptr && (ai->hasLocomotorUpgrade() != FALSE) == (d->m_useUpgradedLocomotor != FALSE)) ||
		    (d->m_triggersLanding && (obj == nullptr || !obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET))) ||
		    (d->m_triggersFlight && obj != nullptr && obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET)))
		{
			return FALSE;
		}
	}
	return RA3SpecialAbilityUpdate::ra3CanUseAt(at, angle);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x631CA4 / RA3 1.12 0x76BBF0: switch between upgraded and normal locomotor sets on trigger.
// Flight/landing glider transitions (SWITCH_FLY / SWITCH_LAND) remain driven by base RA3SpecialAbilityUpdate.
void RA3SwitchLocomotorsSpecialAbilityUpdate::onTriggered(Object *target, const Coord3D &at)
{
	RA3SpecialAbilityUpdate::onTriggered(target, at);

	const RA3SwitchLocomotorsSpecialAbilityUpdateModuleData *d = getRA3SwitchLocomotorsSpecialAbilityUpdateModuleData();
	if (d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_NONE &&
		!d->m_triggersFlight && !d->m_triggersLanding)
	{
		Object *obj = getObject();
		AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
		if (ai != nullptr)
			ai->setLocomotorUpgrade(d->m_useUpgradedLocomotor ? TRUE : FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorsSpecialAbilityUpdate::crc(Xfer *xfer)
{
	RA3SpecialAbilityUpdate::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorsSpecialAbilityUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3SpecialAbilityUpdate::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorsSpecialAbilityUpdate::loadPostProcess()
{
	RA3SpecialAbilityUpdate::loadPostProcess();
}
