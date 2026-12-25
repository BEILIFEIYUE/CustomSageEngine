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
#include "Common/SageGame.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

namespace
{
Bool ra3ReconstituteRestoreOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_RESTORE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// GGC_RA3_TIMEBELT_LAND_OLD=1: the ground's height alone, and it lives wherever it comes back to, as before
Bool ra3BeltLandsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_LAND_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (7D42E0, 866350, 85B3A0 E1) not onto the stored place itself but the nearest free one, within 1000 of it, under water too: one logic
/// draw, the search's first angle. Nothing is searched for when it has not moved. GGC_RA3_TIMEBELT_SPOT_OLD=1: the stored place, as before
/// GGC_RA3_TIMEBELT_STATE_OLD=1: it keeps its statuses, its layer is worked out from the place, as before
Bool ra3BeltStateOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_STATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Coord3D ra3PlaceToReturnTo( const Object *obj, const Coord3D &stored, Int storedLayer, Bool *cannotStand )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_SPOT_OLD");
	const Coord3D *now = obj->getPosition();
	if ((old != nullptr && old[0] == '1') || (stored.x == now->x && stored.y == now->y && stored.z == now->z))
		return stored;
	FindPositionOptions search;
	search.flags = FPF_IGNORE_WATER;
	search.maxRadius = 1000.0f;
	Coord3D place = stored;
	ThePartitionManager->findPositionAround(&stored, &search, &place);
	if (ra3BeltLandsOn())
	{
		// (7D42E0 E1) on the surface it was on, a bridge or the ground; higher only when it was higher, and never over water: there
		// it is on the bottom
		const PathfindLayerEnum layer = storedLayer != 0 && ra3BeltStateOn() ? (PathfindLayerEnum)storedLayer :
			TheTerrainLogic->getLayerForDestination(&stored);
		place.z = TheTerrainLogic->getLayerHeight(place.x, place.y, layer);
		if (stored.z > place.z && !TheTerrainLogic->isUnderwater(place.x, place.y))
			place.z = stored.z;
		if (cannotStand != nullptr)
			if (AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI())
				*cannotStand = !TheAI->pathfinder()->validMovementPosition(obj->getCrusherLevel() > 0, layer, ai->getLocomotorSet(), &place);
		return place;
	}
	// (one stored above the ground there keeps its height)
	const Real ground = TheTerrainLogic->getGroundHeight(place.x, place.y);
	place.z = stored.z > ground ? stored.z : ground;
	return place;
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
	if (store->ringOn())
	{
		obj->setOrientation(back.facing);	// (7D42E0 E1) the health, the facing, the statuses, the layer, then the place
		if (ra3BeltStateOn())
		{
			RA3WeaponStatuses::takeAllOff(obj);
			if (back.layer != 0)
				obj->setLayer((PathfindLayerEnum)back.layer);
		}
	}
	Bool cannotStand = FALSE;
	const Coord3D place = store->ringOn() ? ra3PlaceToReturnTo(obj, back.pos, back.layer, &cannotStand) : back.pos;
	if (cannotStand)
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);	// (7D42E0 E1: where it was, before it is put there)
	obj->setPosition(&place);
	if (cannotStand)
	{
		if (d->m_returnFX)
			SageFXList::doFXObj(d->m_returnFX, obj);
		return TRUE;
	}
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
	if (!store->ringOn())	// (7D42E0 E1: nothing empties the store)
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
