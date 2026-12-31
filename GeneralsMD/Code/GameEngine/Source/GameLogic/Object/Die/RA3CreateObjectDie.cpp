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

#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3CreateObjectDie.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectDieModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CreationList",           RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3CreateObjectDieModuleData, m_ocl) },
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
/** (769120, 6FDFC0, E1) when the death and the upgrades let it: its list is made by the dead one, with the killer as the second
	* object (a CREATE_AT_TARGET or a move goes to him). No health or selection goes over to what is made: 1.12 has neither */
void RA3CreateObjectDie::onDie(const DamageInfo *damageInfo)
{
	const RA3ObjectCreationList *list = getRA3CreateObjectDieModuleData()->m_ocl;
	if (!list || !isDieApplicable(damageInfo))
		return;
	const Object *killer = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DIE_OCL_KILLER_OLD"))
		? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
	RA3ObjectCreationList::create(list, getObject(), killer);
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
