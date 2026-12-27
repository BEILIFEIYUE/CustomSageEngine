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

// ---------------------------------------------------------------------------
// RA3CompositeStructureInfoModule.cpp -- Red Alert 3 1.12
// CompositeStructureInfoModule (0x709070 ctor, 0x795040 addChild, 0x75A4F0 xfer;
// CC3 1.9 0x671A0D ctor, 0x62F963 addChild, 0x5D367A matchesTemplate).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <algorithm>

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3CompositeStructureInfoModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ThingTemplate", INI::parseAsciiString, nullptr, offsetof(RA3CompositeStructureInfoModuleData, m_thingTemplate) },
		{ "Count", INI::parseUnsignedInt, nullptr, offsetof(RA3CompositeStructureInfoModuleData, m_count) },
		{ "BuildableDistance", INI::parseReal, nullptr, offsetof(RA3CompositeStructureInfoModuleData, m_buildableDistance) },
		{ "HasConnectionShadow", INI::parseBool, nullptr, offsetof(RA3CompositeStructureInfoModuleData, m_hasConnectionShadow) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CompositeStructureInfoModule::RA3CompositeStructureInfoModule(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3CompositeStructureInfoModule::~RA3CompositeStructureInfoModule()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3CompositeStructureInfoModule::compositeHuskOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_COMPOSITE_HUSK_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_COMPOSITE_HUSK_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3CompositeStructureInfoModule *RA3CompositeStructureInfoModule::of(const Object *obj)
{
	if (obj == nullptr || !compositeHuskOn())
		return nullptr;
	static const NameKeyType ra3Key = NAMEKEY("RA3CompositeStructureInfoModule");
	static const NameKeyType cc3Key = NAMEKEY("CC3CompositeStructureInfoModule");
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		const NameKeyType k = (*m)->getModuleNameKey();
		if (k == ra3Key || k == cc3Key)
			return static_cast<RA3CompositeStructureInfoModule *>(*m);
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3CompositeStructureInfoModuleData *RA3CompositeStructureInfoModule::dataOf(const ThingTemplate *tmpl)
{
	if (tmpl == nullptr || !compositeHuskOn())
		return nullptr;
	const ModuleInfo &mi = tmpl->getBehaviorModuleInfo();
	for (UnsignedInt i = 0; i < mi.getCount(); ++i)
	{
		const AsciiString &name = mi.getNthName(i);
		if (name == "RA3CompositeStructureInfoModule" || name == "CC3CompositeStructureInfoModule")
			return static_cast<const RA3CompositeStructureInfoModuleData *>(mi.getNthData(i));
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 0x5D367A (CC3 E2) / 0x7988D8 (RA3 E2)
Bool RA3CompositeStructureInfoModule::matchesTemplate(const ThingTemplate *tmpl) const
{
	const RA3CompositeStructureInfoModuleData *d = getRA3CompositeStructureInfoModuleData();
	if (tmpl == nullptr || d->m_thingTemplate.isEmpty())
		return FALSE;
	if (TheThingFactory != nullptr)
	{
		if (const ThingTemplate *want = TheThingFactory->findTemplate(d->m_thingTemplate))
			return tmpl->isEquivalentTo(want);
	}
	return tmpl->getName().compareNoCase(d->m_thingTemplate) == 0;
}

//-------------------------------------------------------------------------------------------------
/// 0x795040 (RA3 E2) / 0x62F963 (CC3 E2): records childID once if not already present.
void RA3CompositeStructureInfoModule::addChild(ObjectID childID)
{
	if (childID == INVALID_ID)
		return;
	if (std::find(m_children.begin(), m_children.end(), childID) == m_children.end())
		m_children.push_back(childID);
}

//-------------------------------------------------------------------------------------------------
void RA3CompositeStructureInfoModule::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CompositeStructureInfoModule::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);

	UnsignedShort count = (UnsignedShort)m_children.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_children.assign(count, INVALID_ID);
	for (ObjectID &id : m_children)
		xfer->xferObjectID(&id);
}

//-------------------------------------------------------------------------------------------------
void RA3CompositeStructureInfoModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
