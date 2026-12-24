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

#include "PreRTS.h"

#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3StoreCurrentStateUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

namespace
{
Bool ra3ReconstituteRestoreOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_RESTORE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
} // namespace

void RA3ReconstituteStateSpecialAbilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_specialPowerTemplate) },
		{ "UpdateModuleId", INI::parseAsciiString, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_updateModuleId) },
		{ "TimeStepsBack", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_stepsBack) },
		{ "LeaveFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_leaveFX) },
		{ "ReturnFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_returnFX) },
		{ "Modifier", INI::parseAsciiString, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_modifier) },
		{ "AbilityOptions", RA3SpecialAbilityUpdateModuleData::parseAbilityOptions, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_abilityOptions) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ReconstituteStateSpecialAbility::RA3ReconstituteStateSpecialAbility( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3ReconstituteStateSpecialAbility::~RA3ReconstituteStateSpecialAbility() {}

Bool RA3ReconstituteStateSpecialAbility::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3ReconstituteStateSpecialAbilityModuleData *d = getRA3ReconstituteStateSpecialAbilityModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead())
		return FALSE;
	RA3StoreCurrentStateUpdate *store = RA3StoreCurrentStateUpdate::of(obj, d->m_updateModuleId);
	if (!store)
		return FALSE;
	const RA3StoreCurrentStateUpdate::Snapshot *backPtr = store->findSnapshotStepsBack(d->m_stepsBack);
	if (!backPtr)
		return FALSE;
	const RA3StoreCurrentStateUpdate::Snapshot back = *backPtr;
	const Bool ra3Restore = ra3ReconstituteRestoreOn() && RA3SpecialAbilityUpdate::optParseOn() && ((d->m_abilityOptions[0] >> 26) & 1u) != 0;
	if (ra3Restore)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	if (d->m_leaveFX)
		SageFXList::doFXObj(d->m_leaveFX, obj);
	obj->setPosition(&back.pos);
	if (BodyModuleInterface *body = obj->getBodyModule())
		if (back.health > 0.0f && back.health != body->getHealth())
			body->internalChangeHealth(back.health - body->getHealth());
	if (AIUpdateInterface *ai = obj->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	if (d->m_returnFX)
		SageFXList::doFXObj(d->m_returnFX, obj);
	if (d->m_modifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->add(d->m_modifier);
	if (ra3Restore)
		RA3SpecialAbilityUpdate::ra3GiveBackStored(obj);
	store->resetSnapshotsAndWake();
	return TRUE;
}

void RA3ReconstituteStateSpecialAbility::crc( Xfer *xfer ) { UpdateModule::crc( xfer ); }
void RA3ReconstituteStateSpecialAbility::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}
void RA3ReconstituteStateSpecialAbility::loadPostProcess() { UpdateModule::loadPostProcess(); }
