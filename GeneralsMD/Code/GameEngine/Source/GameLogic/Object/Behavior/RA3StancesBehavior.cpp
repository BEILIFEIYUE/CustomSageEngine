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

// RA3StancesBehavior.cpp -- Red Alert 3's StancesBehavior (RA3StancesBehavior.h, R5.7)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3StancesBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Stances", INI::parseAsciiStringVector, nullptr, offsetof(RA3StancesBehaviorModuleData, m_stances) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StancesBehavior::RA3StancesBehavior( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	m_stance = initialStance();
}

//-------------------------------------------------------------------------------------------------
RA3StancesBehavior::~RA3StancesBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3StancesBehavior *RA3StancesBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StancesBehavior");
	return obj ? static_cast<RA3StancesBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3StancesBehavior::allows(Int stance) const
{
	for (const AsciiString &s : getRA3StancesBehaviorModuleData()->m_stances)
		if (AIUpdateInterface::ra3StanceByName(s.str()) == stance)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** GUARD when it has all four (Red Alert 3's Generic), else the first one listed */
Int RA3StancesBehavior::initialStance() const
{
	const std::vector<AsciiString> &list = getRA3StancesBehaviorModuleData()->m_stances;
	if (list.empty() || list.size() >= AIUpdateInterface::RA3_STANCE_COUNT)
		return AIUpdateInterface::RA3_STANCE_GUARD;
	const Int s = AIUpdateInterface::ra3StanceByName(list.front().str());
	return s >= 0 ? s : AIUpdateInterface::RA3_STANCE_GUARD;
}

//-------------------------------------------------------------------------------------------------
Bool RA3StancesBehavior::setStance(const char *name)
{
	return setStance(AIUpdateInterface::ra3StanceByName(name));
}
Bool RA3StancesBehavior::setStance(Int s)
{
	if (s < 0 || s >= AIUpdateInterface::RA3_STANCE_COUNT || !allows(s))
		return FALSE;
	m_stance = s;
	if (AIUpdateInterface *ai = getObject()->getAI())
		ai->ra3OrderStance(s);	// (S3-4) the player's or a script's: may reset the unit
	return TRUE;
}
Int RA3StancesBehavior::currentStance() const
{
	const AIUpdateInterface *ai = getObject()->getAI();
	return ai ? ai->getRA3Stance() : m_stance;
}

//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::onObjectCreated()
{
	if (AIUpdateInterface *ai = getObject()->getAI())
		ai->setRA3Stance(initialStance());
}

//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the stance (AIUpdateInterface keeps it, unsaved) */
//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	AIUpdateInterface *ai = getObject()->getAI();
	Int stance = currentStance();
	xfer->xferInt( &stance );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_stance = stance;
		if (ai)
			ai->setRA3Stance(stance);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
