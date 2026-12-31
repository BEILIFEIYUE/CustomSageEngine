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

// RA3AttributeCrateCollide.cpp -- Red Alert 3's AttributeCrateCollide (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3AttributeCrateCollide.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3AttributeCrateCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3CrateCollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_attributeModifier) },
		{ "ApplyToSelf", INI::parseBool, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_applyToSelf) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeCrateCollide::RA3AttributeCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3AttributeCrateCollide::~RA3AttributeCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
/// (71E300, E1) the modifier on the collector (ApplyToSelf is Uprising's: on the crate), then the crate's sound
Bool RA3AttributeCrateCollide::executeCrateBehavior(Object *other)
{
	const RA3AttributeCrateCollideModuleData *d = getRA3AttributeCrateCollideModuleData();
	Object *target = d->m_applyToSelf ? getObject() : other;
	if (target != nullptr && !d->m_attributeModifier.isEmpty())
	{
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(target))
			pool->add(d->m_attributeModifier);
	}
	if (ownEffect())
		soundFor(other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
