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
// RA3ObjectCreationList.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// ObjectCreationList asset & store (AssetTypeObjectCreationList.xsd,
// TypeId=0xE86E4D61, vtable=0x00C48C28, exec=0x00790AD0 / 0x0079F650).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageObjectImport.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/RA3OCL/RA3AttackOCNugget.h"
#include "GameLogic/RA3OCL/RA3CreateObjectNugget.h"
#include "GameLogic/RA3OCL/RA3FireWeaponOCNugget.h"
#include "GameLogic/RA3OCL/RA3FlingObjectNugget.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3OCL/RA3ParabolicCurveNugget.h"
#include "GameLogic/RA3OCL/RA3StrafeAreaOCNugget.h"
#include "GameLogic/Weapon.h"

RA3ObjectCreationListStore *TheRA3ObjectCreationListStore = nullptr;

namespace
{
Bool ra3OclNuggetOrderOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_NUGGET_ORDER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

const FieldParse kRA3ObjectCreationListFieldParse[] =
{
	{ "CreateObject",       RA3CreateObjectNugget::parse,   nullptr, 0 },
	{ "FireWeapon",         RA3FireWeaponOCNugget::parse,   nullptr, 0 },
	{ "Attack",             RA3AttackOCNugget::parse,       nullptr, 0 },
	{ "RA3ChooseOne",       INI::parseBool,                 nullptr, offsetof(RA3ObjectCreationList, m_chooseOne) },
	{ "ChooseOne",          INI::parseBool,                 nullptr, offsetof(RA3ObjectCreationList, m_chooseOne) },
	{ "RA3FlingObject",     RA3FlingObjectNugget::parse,    nullptr, 0 },
	{ "FlingObject",        RA3FlingObjectNugget::parse,    nullptr, 0 },
	{ "RA3ParabolicCurve",  RA3ParabolicCurveNugget::parse, nullptr, 0 },
	{ "ParabolicCurve",     RA3ParabolicCurveNugget::parse, nullptr, 0 },
	{ "RA3StrafeAreaSquad", RA3StrafeAreaOCNugget::parse,   nullptr, 0 },
	{ "StrafeAreaSquad",    RA3StrafeAreaOCNugget::parse,   nullptr, 0 },
	{ nullptr, nullptr, nullptr, 0 }
};
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationList::clear()
{
	m_nuggets.clear();
	m_ordered.clear();
	m_chooseOne = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationList::addNugget(RA3OCNugget *nugget)
{
	if (!nugget)
		return;
	m_nuggets.push_back(nugget);

	// Retail 0x00790AD0 stable kind ordering:
	// CreateObject (0), FireWeapon (1), Attack (2), FlingObject (3), StrafeArea (4), ParabolicCurve (5)
	NuggetVector::iterator pos = m_ordered.end();
	while (pos != m_ordered.begin() && (*(pos - 1))->orderKind() > nugget->orderKind())
		--pos;
	m_ordered.insert(pos, nugget);

	if (TheRA3ObjectCreationListStore)
		TheRA3ObjectCreationListStore->addOwnedNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
/** (6FDFC0, E1) with ChooseOne one of them at random (one number of the logic's), else all in turn; what the first that makes something made */
template <class Make>
Object *RA3ObjectCreationList::run(Make make) const
{
	const NuggetVector &all = ra3OclNuggetOrderOn() ? m_ordered : m_nuggets;
	const Int count = (Int)all.size();
	if (m_chooseOne && count > 1)
		return make(*all[GameLogicRandomValue(0, count - 1)]);
	Object *made = nullptr;
	for (const RA3OCNugget *nugget : all)
	{
		Object *his = make(*nugget);
		if (made == nullptr)
			made = his;
	}
	return made;
}

//-------------------------------------------------------------------------------------------------
Object *RA3ObjectCreationList::createInternal(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Bool createOwner, UnsignedInt lifetimeFrames) const
{
	return run([&](const RA3OCNugget &nugget) { return nugget.create(primaryObj, primary, secondary, createOwner, lifetimeFrames); });
}

//-------------------------------------------------------------------------------------------------
Object *RA3ObjectCreationList::createInternal(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames) const
{
	return run([&](const RA3OCNugget &nugget) { return nugget.create(primaryObj, primary, secondary, angle, lifetimeFrames); });
}

//-------------------------------------------------------------------------------------------------
/*static*/ Object *RA3ObjectCreationList::createForShotAt(const RA3ObjectCreationList *ocl, const Object *shooter, const Coord3D &from, const Coord3D &place,
	Real angle)
{
	return ocl ? ocl->run([&](const RA3OCNugget &nugget) { return nugget.createForShotAt(shooter, from, place, angle); }) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *RA3ObjectCreationList::createInternal(const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames) const
{
	return run([&](const RA3OCNugget &nugget) { return nugget.create(primary, secondary, lifetimeFrames); });
}

//-------------------------------------------------------------------------------------------------
RA3ObjectCreationListStore::RA3ObjectCreationListStore() = default;

//-------------------------------------------------------------------------------------------------
RA3ObjectCreationListStore::~RA3ObjectCreationListStore()
{
	for (RA3OCNugget *nugget : m_ownedNuggets)
		delete nugget;
	m_ownedNuggets.clear();
	for (RA3OCNugget *nugget : m_retiredNuggets)
		delete nugget;
	m_retiredNuggets.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationListStore::retireAll()
{
	for (OCLMap::iterator it = m_ocls.begin(); it != m_ocls.end(); ++it)
		it->second.clear();
	m_retiredNuggets.insert(m_retiredNuggets.end(), m_ownedNuggets.begin(), m_ownedNuggets.end());
	m_ownedNuggets.clear();
}

//-------------------------------------------------------------------------------------------------
const RA3ObjectCreationList *RA3ObjectCreationListStore::findObjectCreationList(const char *name) const
{
	if (name == nullptr || name[0] == '\0' || _stricmp(name, "None") == 0)
		return nullptr;

	OCLMap::const_iterator it = m_ocls.find(NAMEKEY(name));
	return (it != m_ocls.end()) ? &it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationListStore::parseRA3ObjectCreationList(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *token = ini->getNextToken();
	const RA3ObjectCreationList *ocl = TheRA3ObjectCreationListStore ? TheRA3ObjectCreationListStore->findObjectCreationList(token) : nullptr;
	DEBUG_ASSERTCRASH(ocl || _stricmp(token, "None") == 0, ("RA3ObjectCreationList %s not found!", token));
	*static_cast<const RA3ObjectCreationList **>(store) = ocl;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationListStore::parseRA3ObjectCreationListDefinition(INI *ini)
{
	const char *name = ini->getNextToken();
	if (!TheRA3ObjectCreationListStore)
		return;
	NameKeyType key = TheNameKeyGenerator->nameToKey(name);
	RA3ObjectCreationList &ocl = TheRA3ObjectCreationListStore->m_ocls[key];
	ocl.clear();
	ini->initFromINI(&ocl, kRA3ObjectCreationListFieldParse);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationListStore::addOwnedNugget(RA3OCNugget *nugget)
{
	if (nugget)
		m_ownedNuggets.push_back(nugget);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationListStore::laterObjects(std::vector<AsciiString> &out) const
{
	for (const RA3OCNugget *nugget : m_ownedNuggets)
		nugget->collectLaterObjects(out);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationListStore::bindFromSageBinary(const Sage::BinaryOCLItem &item)
{
	NameKeyType key = TheNameKeyGenerator->nameToKey(item.name.c_str());
	RA3ObjectCreationList &ocl = m_ocls[key];
	ocl.clear();
	ocl.m_chooseOne = item.chooseOne ? TRUE : FALSE;

	for (const std::string &wn : item.fireWeapons)
	{
		RA3FireWeaponOCNugget *nugget = new RA3FireWeaponOCNugget();
		nugget->setWeapon(TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(wn.c_str())) : nullptr);
		ocl.addNugget(nugget);
	}

	for (const Sage::BinaryOCLAttackNugget &an : item.attacks)
	{
		RA3AttackOCNugget *nugget = new RA3AttackOCNugget();
		nugget->bindFromSageBinary(an);
		ocl.addNugget(nugget);
	}

	for (const Sage::BinaryOCLStrafeNugget &sn : item.strafes)
	{
		RA3StrafeAreaOCNugget *nugget = new RA3StrafeAreaOCNugget();
		nugget->bindFromSageBinary(sn);
		ocl.addNugget(nugget);
	}

	for (const Sage::BinaryOCLParabolicNugget &pn : item.parabolics)
	{
		RA3ParabolicCurveNugget *nugget = new RA3ParabolicCurveNugget();
		nugget->bindFromSageBinary(pn);
		ocl.addNugget(nugget);
	}

	for (const Sage::BinaryOCLFlingNugget &fn : item.flings)
	{
		RA3FlingObjectNugget *nugget = new RA3FlingObjectNugget();
		nugget->bindFromSageBinary(fn);
		ocl.addNugget(nugget);
	}

	for (const Sage::BinaryOCLCreateObjectNugget &cn : item.creates)
	{
		RA3CreateObjectNugget *nugget = new RA3CreateObjectNugget();
		nugget->bindFromSageBinary(cn);
		ocl.addNugget(nugget);
	}
}
