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

// RA3AttachUpdate.cpp -- Red Alert 3's AttachUpdate (RA3AttachUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/BitFlagsIO.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

namespace
{
// Flags = ONE_ATTACH_PER_PARENT STICK_TO_PARENT ... (the ones it knows; the rest left out)
void parseFlags(INI *ini, void *, void *store, const void *)
{
	static const struct { const char *name; UnsignedInt bit; } FLAGS[] =
	{
		{ "ONE_ATTACH_PER_PARENT", RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT },
		{ "STICK_TO_PARENT", RA3AttachUpdateModuleData::STICK_TO_PARENT },
		{ "DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS },
		{ "DIE_WHEN_PARENT_DIES_FROM_NOT_ME", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME },
		{ "DETACH_WHEN_PARENT_UNMANNED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED },
		{ "MOVE_ORDER_FORCES_DETACH", RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH },
		{ "DETACH_WHEN_IDLE", RA3AttachUpdateModuleData::DETACH_WHEN_IDLE },
	};
	UnsignedInt flags = 0;
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
		for (const auto &f : FLAGS)
			if (stricmp(token, f.name) == 0)
				flags |= f.bit;
	*static_cast<UnsignedInt *>(store) = flags;
}

// AttachedConditions = <model conditions>; HIDDEN (not one of the engine's): not drawn
void parseConditions(INI *ini, void *instance, void *store, const void *)
{
	RA3AttachUpdateModuleData *d = static_cast<RA3AttachUpdateModuleData *>(instance);
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (stricmp(token, "HIDDEN") == 0)
			d->m_hidden = TRUE;
		const Int bit = ModelConditionFlags::getSingleBitFromName(token);
		if (bit >= 0)
			static_cast<ModelConditionFlags *>(store)->set(bit);
	}
}

// a status on or off: Red Alert 3's (RA3WeaponStatuses) and the engine's of that name
void setStatus(Object *obj, const AsciiString &status, Bool on)
{
	RA3WeaponStatuses::set(obj, status.str(), on);
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status.str());
	if (bit >= 0)
		obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), on);
}

Bool hasStatus(const Object *obj, const AsciiString &status)
{
	if (RA3WeaponStatuses::isOn(obj, status.str()))
		return TRUE;
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status.str());
	return bit >= 0 && obj->getStatusBits().test((ObjectStatusTypes)bit);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ParentStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_parentStatus) },
		{ "AttachedStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_attachedStatus) },
		{ "AttachedConditions", parseConditions, nullptr, offsetof(RA3AttachUpdateModuleData, m_attachedConditions) },
		{ "ForbiddenParentStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_forbiddenParentStatus) },
		{ "IgnoreForbiddenParentStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_ignoreForbiddenParentStatus) },
		{ "Flags", parseFlags, nullptr, offsetof(RA3AttachUpdateModuleData, m_flags) },
		{ "AttachFX", INI::parseFXList, nullptr, offsetof(RA3AttachUpdateModuleData, m_attachFX) },
		{ "DetachFX", INI::parseFXList, nullptr, offsetof(RA3AttachUpdateModuleData, m_detachFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate::RA3AttachUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_parent(INVALID_ID), m_lastHitMine(FALSE)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate::~RA3AttachUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate *RA3AttachUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3AttachUpdate");
	return obj ? static_cast<RA3AttachUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** The statuses, conditions and the rest of being attached, on or off (on its parent too, while it lives) */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::setAttached( Object *parent, Bool on )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (parent)
		for (const AsciiString &st : d->m_parentStatus)
			setStatus(parent, st, on);
	for (const AsciiString &st : d->m_attachedStatus)
		setStatus(obj, st, on);
	RA3WeaponStatuses::set(obj, "ATTACHED", on);
	// (inside it, or out of harm's way: not to be targeted, chosen nor bumped into)
	Bool untouchable = FALSE;
	for (const AsciiString &st : d->m_attachedStatus)
		if (st.compareNoCase("UNATTACKABLE") == 0 || st.compareNoCase("ENCLOSED") == 0)
			untouchable = TRUE;
	if (untouchable)
		obj->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
	if (d->m_attachedConditions.any())
	{
		if (on)
			obj->setModelConditionFlags(d->m_attachedConditions);
		else
			obj->clearModelConditionFlags(d->m_attachedConditions);
	}
	if (d->m_hidden)
	{
		if (on)
			TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);
		if (Drawable *draw = obj->getDrawable())
			draw->setDrawableHidden(on);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::parentHasForbiddenStatus( const Object *parent ) const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	for (const AsciiString &st : d->m_ignoreForbiddenParentStatus)
		if (hasStatus(parent, st))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenParentStatus)
		if (hasStatus(parent, st))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Onto that parent (the Attach effect of one of its weapons) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::attachTo( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (!parent || parent == obj || parent->isEffectivelyDead() || obj->isEffectivelyDead() || m_parent != INVALID_ID)
		return FALSE;
	if ((d->m_flags & RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT))
		for (const AsciiString &st : d->m_parentStatus)
			if (hasStatus(parent, st))
				return FALSE;
	if (parentHasForbiddenStatus(parent))
		return FALSE;
	m_parent = parent->getID();
	m_lastHitMine = FALSE;
	setAttached(parent, TRUE);
	if (d->m_flags & RA3AttachUpdateModuleData::STICK_TO_PARENT)
		obj->setPosition(parent->getPosition());
	if (d->m_attachFX)
		FXList::doFXObj(d->m_attachFX, obj);
	// one that fights its parent from inside (the terror drone: its weapon once ATTACHED)
	if (AIUpdateInterface *ai = obj->getAI())
	{
		ai->aiIdle(CMD_FROM_AI);
		if (obj->getWeaponInWeaponSlot(PRIMARY_WEAPON) && !(d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH))
			ai->aiAttackObject(parent, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Off its parent (still there, or gone): next to where it is */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::detach( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	setAttached(parent && !parent->isDestroyed() ? parent : nullptr, FALSE);
	m_parent = INVALID_ID;
	if (parent)
	{
		// (beside it, not inside)
		Coord3D pos = *parent->getPosition();
		const Real out = parent->getGeometryInfo().getBoundingCircleRadius() + obj->getGeometryInfo().getBoundingCircleRadius();
		const Coord3D *dir = parent->getUnitDirectionVector2D();
		pos.x -= dir->x * out;
		pos.y -= dir->y * out;
		obj->setPosition(&pos);
	}
	if (d->m_detachFX)
		FXList::doFXObj(d->m_detachFX, obj);
	if (AIUpdateInterface *ai = obj->getAI())
		if (!obj->isEffectivelyDead())
			ai->aiIdle(CMD_FROM_AI);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::update()
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (m_parent == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	Object *parent = TheGameLogic->findObjectByID(m_parent);
	if (obj->isEffectivelyDead())
	{
		detach(parent);
		return UPDATE_SLEEP_FOREVER;
	}
	if (!parent || parent->isEffectivelyDead())
	{
		// of its doing: it lets go; else (DIE_WHEN_PARENT_DIES_FROM_NOT_ME) it dies with it
		Bool mine = m_lastHitMine;
		if (parent && parent->getBodyModule())
			if (const DamageInfo *di = parent->getBodyModule()->getLastDamageInfo())
				mine = di->in.m_sourceID == obj->getID();
		detach(parent);
		if (!mine && (d->m_flags & RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME))
			obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	if ((d->m_flags & RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS) && parentHasForbiddenStatus(parent))
	{
		detach(parent);
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	AIUpdateInterface *ai = obj->getAI();
	if (((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED) && parent->isDisabledByType(DISABLED_UNMANNED)) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH) && ai && ai->isMoving()) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_IDLE) && ai && ai->isIdle()))
	{
		detach(parent);
		return UPDATE_SLEEP_FOREVER;
	}
	if (parent->getBodyModule())
		if (const DamageInfo *di = parent->getBodyModule()->getLastDamageInfo())
			m_lastHitMine = di->in.m_sourceID == obj->getID();
	if (d->m_flags & RA3AttachUpdateModuleData::STICK_TO_PARENT)
	{
		obj->setPosition(parent->getPosition());
		obj->setOrientation(parent->getOrientation());
	}
	// (the terror drone keeps at its parent)
	if (ai && ai->isIdle() && obj->getWeaponInWeaponSlot(PRIMARY_WEAPON) &&
	    !(d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH))
		ai->aiAttackObject(parent, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::onDelete()
{
	// (its parent's statuses, if it goes while attached)
	if (m_parent != INVALID_ID)
		if (Object *parent = TheGameLogic->findObjectByID(m_parent))
			for (const AsciiString &st : getRA3AttachUpdateModuleData()->m_parentStatus)
				setStatus(parent, st, FALSE);
	m_parent = INVALID_ID;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_parent );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the parent, whether its last damage was ours */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_parent );
	xfer->xferBool( &m_lastHitMine );
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
