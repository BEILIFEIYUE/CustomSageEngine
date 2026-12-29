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

#include "Common/INI.h"
#include "GameClient/Eva.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Object.h"

static const char *const s_cc3StealthLevelNames[] =
{
	"ATTACKING",
	"MOVING",
	"USING_ABILITY",
	"FIRING_PRIMARY",
	"FIRING_SECONDARY",
	"FIRING_TERTIARY",
	"NO_BLACK_MARKET",
	"TAKING_DAMAGE",
	"RIDERS_ATTACKING",
	"REALLY_DAMAGED",
	nullptr
};

void CC3StealthUpdateOldModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	static const FieldParse dataFieldParse[] =
	{
		{ "StealthForbiddenConditions", INI::parseBitString32, s_cc3StealthLevelNames, offsetof( StealthUpdateModuleData, m_stealthLevel ) },
		{ "CC3Camouflage", INI::parseBool, nullptr, offsetof( CC3StealthUpdateOldModuleData, m_cc3Camouflage ) },
		{ "KWRequiresUpgrade", INI::parseAsciiStringVectorAppend, nullptr, offsetof( CC3StealthUpdateOldModuleData, m_kwRequiredUpgrades ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
	StealthUpdateModuleData::buildFieldParse( p );
}

CC3StealthUpdateOld::CC3StealthUpdateOld( Thing *thing, const ModuleData *moduleData ) :
	StealthUpdate( thing, moduleData )
{
}

CC3StealthUpdateOld::~CC3StealthUpdateOld()
{
}

Bool CC3StealthUpdateOld::allowedToStealth( Object *stealthOwner ) const
{
	if (!StealthUpdate::allowedToStealth( stealthOwner ))
		return FALSE;
	const Object *self = getObject();
	const CC3StealthUpdateOldModuleData *data = getCC3StealthUpdateOldModuleData();
	UnsignedInt flags = data->m_stealthLevel;
	if (self != stealthOwner && stealthOwner->getStealth() != nullptr)
		flags = stealthOwner->getStealth()->getStealthLevel();
	if ((flags & CC3_STEALTH_NOT_WHILE_REALLY_DAMAGED) && self->getBodyModule()->getDamageState() >= BODY_REALLYDAMAGED)
		return FALSE;
	if (!isTemporaryGrant() && !CC3KWBodyFilterExtensions::invisibilityRequiresUpgradesSatisfied( self, data->m_kwRequiredUpgrades ))
		return FALSE;
	return TRUE;
}

void CC3StealthUpdateOld::crc( Xfer *xfer )
{
	StealthUpdate::crc( xfer );
}

void CC3StealthUpdateOld::xfer( Xfer *xfer )
{
	StealthUpdate::xfer( xfer );
}

void CC3StealthUpdateOld::loadPostProcess()
{
	StealthUpdate::loadPostProcess();
}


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
