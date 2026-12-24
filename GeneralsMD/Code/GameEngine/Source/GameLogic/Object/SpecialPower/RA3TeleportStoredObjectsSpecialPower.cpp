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

#include "GameLogic/Module/RA3TeleportStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsUpdate.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include <algorithm>

namespace
{
void parseTpFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Bool ra3TpChronoSwitch(const char *v)
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TeleportStoredObjectsSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LinkID", INI::parseInt, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_linkID) },
		{ "Filter", parseTpFilter, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_filter) },
		{ "OCL", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_ocl) },
		{ "RA3TeleportOCL", INI::parseAsciiString, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_teleportOCL) },
		{ "RA3InitiateFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_initiateFX) },
		{ "RA3RiftTeleport", INI::parseBool, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_riftTeleport) },
		{ "SwapDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3TeleportStoredObjectsSpecialPowerModuleData, m_swapDelay) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TeleportStoredObjectsSpecialPower::RA3TeleportStoredObjectsSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

RA3TeleportStoredObjectsSpecialPower::~RA3TeleportStoredObjectsSpecialPower() {}

RA3TeleportStoredObjectsSpecialPower *RA3TeleportStoredObjectsSpecialPower::findByLink(const Object *obj, Int link)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3TeleportStoredObjectsSpecialPower");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() == key)
		{
			RA3TeleportStoredObjectsSpecialPower *p = static_cast<RA3TeleportStoredObjectsSpecialPower *>(*m);
			if (p->linkID() == link)
				return p;
		}
	}
	return nullptr;
}

RA3StoreObjectsSpecialPower *RA3TeleportStoredObjectsSpecialPower::linkedStore() const
{
	return RA3StoreObjectsSpecialPower::findByLink(getObject(), linkID());
}

RA3TeleportStoredObjectsUpdate *RA3TeleportStoredObjectsSpecialPower::linkedUpdate() const
{
	return RA3TeleportStoredObjectsUpdate::findForPower(getObject(), getSpecialPowerTemplate());
}

Bool RA3TeleportStoredObjectsSpecialPower::isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const
{
	if (data()->m_riftTeleport && !RA3StoreObjectsSpecialPower::ra3RiftTeleportOn())
		return FALSE;
	return RA3SpecialPowerModule::isModuleForPower(specialPowerTemplate);
}

void RA3TeleportStoredObjectsSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	const RA3TeleportStoredObjectsSpecialPowerModuleData *d = data();
	if (!obj || getObject()->isDisabled() || obj->isEffectivelyDead() || !ra3ConditionsAllow(obj))
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, getObject()))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	if (ra3TpChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")) && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, obj->getPosition());
	RA3TeleportStoredObjectsUpdate *chrono = linkedUpdate();
	if (RA3StoreObjectsSpecialPower::ra3TimeOn() && chrono && chrono->ra3HasTeleportData())
	{
		ra3AtObject(obj);
		return;
	}
	RA3StoreObjectsSpecialPower *store = linkedStore();
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	if (first && first != obj && !first->isEffectivelyDead() && chrono)
		chrono->startSwap(first->getID(), obj->getID(), d->m_swapDelay, linkID());
}

void RA3TeleportStoredObjectsSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3TeleportStoredObjectsSpecialPowerModuleData *d = data();
	if (!loc || getObject()->isDisabled() || !ra3ConditionsAllow(nullptr))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	if (ra3TpChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")) && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, loc);
	RA3TeleportStoredObjectsUpdate *chrono = linkedUpdate();
	if (RA3StoreObjectsSpecialPower::ra3TimeOn() && chrono && chrono->ra3HasTeleportData())
	{
		ra3AtLocation(*loc);
		return;
	}
	if (d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, getObject(), loc, loc, INVALID_ANGLE);
	RA3StoreObjectsSpecialPower *store = linkedStore();
	Coord3D from;
	if (store && store->storedPlace(from))
	{
		const RA3StoreObjectsSpecialPowerModuleData *sd = store->data();
		store->clearStored();
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&from, sd->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		std::vector<ObjectID> sent;
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
				continue;
			if (sd->m_filter.isSet() && !sd->m_filter.matches(o, getObject()))
				continue;
			Object *goes = o;
			if (Object *squad = CC3HordeMemberUpdate::squadOf(o))
				goes = squad;
			if (std::find(sent.begin(), sent.end(), goes->getID()) != sent.end())
				continue;
			sent.push_back(goes->getID());
			Coord3D to = *loc;
			to.x += goes->getPosition()->x - from.x;
			to.y += goes->getPosition()->y - from.y;
			if (chrono)
				chrono->startMove(goes->getID(), to, d->m_swapDelay, linkID());
		}
		return;
	}
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	if (first && !first->isEffectivelyDead() && chrono)
		chrono->startMove(first->getID(), *loc, d->m_swapDelay, linkID());
}

void RA3TeleportStoredObjectsSpecialPower::ra3AtObject(Object *obj)
{
	RA3StoreObjectsSpecialPower *store = linkedStore();
	RA3TeleportStoredObjectsUpdate *chrono = linkedUpdate();
	if (!store || !chrono || store->ra3Stored().empty() || !chrono->ra3HasTeleportData())
		return;
	const Object *first = TheGameLogic->findObjectByID(store->ra3Stored().front());
	if (ra3TpChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD")))
		store->ra3UseAgain();
	store->ra3Store(obj);
	const Coord3D a = *obj->getPosition();
	const Coord3D b = first ? *first->getPosition() : a;
	chrono->ra3StartTeleport(a, b, linkID(), FALSE);
	if (data()->m_ocl)
		RA3ObjectCreationList::create(data()->m_ocl, getObject(), &a, &a, INVALID_ANGLE);
}

void RA3TeleportStoredObjectsSpecialPower::ra3AtLocation(const Coord3D &loc)
{
	const RA3TeleportStoredObjectsSpecialPowerModuleData *d = data();
	RA3TeleportStoredObjectsUpdate *chrono = linkedUpdate();
	if (!chrono)
		return;
	Coord3D a = loc;
	Coord3D place;
	RA3StoreObjectsSpecialPower *store = linkedStore();
	if (store && ra3TpChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD")))
		store->ra3UseAgain();
	if (store && store->storedPlace(place) && !(place.x == 0.0f && place.y == 0.0f && place.z == 0.0f))
		a = place;
	chrono->ra3StartTeleport(a, loc, linkID(), FALSE);
	const RA3ObjectCreationList *ocl = d->m_ocl;
	if (d->m_teleportOCL.isNotEmpty() && TheRA3ObjectCreationListStore)
		ocl = TheRA3ObjectCreationListStore->findObjectCreationList(d->m_teleportOCL.str());
	if (ocl)
		RA3ObjectCreationList::create(ocl, getObject(), &loc, &loc, INVALID_ANGLE);
}

void RA3TeleportStoredObjectsSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }

void RA3TeleportStoredObjectsSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

void RA3TeleportStoredObjectsSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }
