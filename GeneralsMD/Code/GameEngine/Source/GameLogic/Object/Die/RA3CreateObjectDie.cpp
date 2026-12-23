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

// RA3CreateObjectDie.cpp -- 1:1 module for CreateObjectDie.xsd

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3CreateObjectDie.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectDieModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CreationList",           RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3CreateObjectDieModuleData, m_ocl) },
		{ "TransferPreviousHealth", INI::parseBool,               nullptr, offsetof(RA3CreateObjectDieModuleData, m_transferPreviousHealth) },
		{ "TransferSelection",      INI::parseBool,               nullptr, offsetof(RA3CreateObjectDieModuleData, m_transferSelection) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CreateObjectDie::RA3CreateObjectDie(Thing *thing, const ModuleData *moduleData)
	: RA3DieModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3CreateObjectDie::~RA3CreateObjectDie()
{
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectDie::onDie(const DamageInfo *damageInfo)
{
	const RA3CreateObjectDieModuleData *data = getRA3CreateObjectDieModuleData();
	if (!isDieApplicable(damageInfo))
		return;

	// Red Alert 3: objects spawned on death are created around the dead object, not its killer.
	Object *newObject = RA3ObjectCreationList::create(data->m_ocl, getObject(), nullptr);
	if (!newObject)
		return;

	if (data->m_transferPreviousHealth)
	{
		Object *oldObject = getObject();
		BodyModuleInterface *oldBody = oldObject->getBodyModule();
		BodyModuleInterface *newBody = newObject->getBodyModule();
		if (oldBody && newBody)
		{
			DamageInfo damInfo;
			const Real subdualDamageAmount = oldBody->getCurrentSubdualDamageAmount();
			if (subdualDamageAmount > 0.0f)
			{
				damInfo.in.m_amount = subdualDamageAmount;
				damInfo.in.m_damageType = DAMAGE_SUBDUAL_UNRESISTABLE;
				damInfo.in.m_sourceID = INVALID_ID;
				newBody->attemptDamage(&damInfo);
			}
			damInfo.in.m_amount = oldBody->getMaxHealth() - oldBody->getPreviousHealth();
			damInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
			damInfo.in.m_sourceID = oldBody->getLastDamageInfo()->in.m_sourceID;
			if (damInfo.in.m_amount > 0.0f)
				newBody->attemptDamage(&damInfo);
		}

		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (AIUpdateInterface *ai = obj->getAI())
				ai->transferAttack(oldObject->getID(), newObject->getID());
	}

	if (data->m_transferSelection && TheInGameUI)
	{
		Object *oldObject = getObject();
		Drawable *selectedDrawable = TheInGameUI->getFirstSelectedDrawable();
		const Bool oldObjectSelected = selectedDrawable && oldObject->getDrawable() &&
		                               selectedDrawable->getID() == oldObject->getDrawable()->getID();
		if (oldObjectSelected && newObject->getDrawable())
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND);
			msg->appendBooleanArgument(TRUE);
			msg->appendObjectIDArgument(newObject->getID());
			TheInGameUI->selectDrawable(newObject->getDrawable());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectDie::crc(Xfer *xfer)
{
	RA3DieModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectDie::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3DieModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectDie::loadPostProcess()
{
	RA3DieModule::loadPostProcess();
}
