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
// RA3ObjectCreationList.h -- Standalone 1:1 Red Alert 3 / Uprising
// ObjectCreationList asset & store (AssetTypeObjectCreationList.xsd,
// TypeId=0xE86E4D61, vtable=0x00C48C28, exec=0x00790AD0 / 0x0079F650).
// Zero mutual borrowing with Zero Hour ObjectCreationList.h.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

#include <map>
#include <vector>

class INI;
class Object;

namespace Sage { struct BinaryOCLItem; }

//-------------------------------------------------------------------------------------------------
class RA3ObjectCreationList
{
public:
	typedef std::vector<RA3OCNugget *> NuggetVector;

	RA3ObjectCreationList() = default;

	void clear();
	void addNugget(RA3OCNugget *nugget);

	void setChooseOne(Bool v) { m_chooseOne = v; }
	Bool isChooseOne() const { return m_chooseOne; }

	static Object *create(const RA3ObjectCreationList *ocl, const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Bool createOwner, UnsignedInt lifetimeFrames = 0)
	{
		return ocl ? ocl->createInternal(primaryObj, primary, secondary, createOwner, lifetimeFrames) : nullptr;
	}

	static Object *create(const RA3ObjectCreationList *ocl, const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0)
	{
		return ocl ? ocl->createInternal(primaryObj, primary, secondary, angle, lifetimeFrames) : nullptr;
	}

	static Object *create(const RA3ObjectCreationList *ocl, const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames = 0)
	{
		return ocl ? ocl->createInternal(primary, secondary, lifetimeFrames) : nullptr;
	}

	/// (714970) for a weapon's shot at a place
	static Object *createForShotAt(const RA3ObjectCreationList *ocl, const Object *shooter, const Coord3D &from, const Coord3D &place, Real angle);

	Bool m_chooseOne = FALSE; ///< @Flags CHOOSE_ONE_CREATE_NUGGET_FROM_LIST

private:
	Object *createInternal(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Bool createOwner, UnsignedInt lifetimeFrames = 0) const;
	Object *createInternal(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const;
	Object *createInternal(const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames = 0) const;

	template <class Make> Object *run(Make make) const;

	NuggetVector m_nuggets;
	NuggetVector m_ordered; ///< Retail 0x00790AD0 kind-sorted execution list
};

typedef std::vector<const RA3ObjectCreationList *> RA3OCLVec;

//-------------------------------------------------------------------------------------------------
class RA3ObjectCreationListStore : public SubsystemInterface
{
public:
	RA3ObjectCreationListStore();
	virtual ~RA3ObjectCreationListStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	const RA3ObjectCreationList *findObjectCreationList(const char *name) const;
	const RA3ObjectCreationList *findObjectCreationList(const AsciiString &name) const
	{
		return findObjectCreationList(name.str());
	}

	static void parseRA3ObjectCreationList(INI *ini, void *instance, void *store, const void *userData);
	static void parseRA3ObjectCreationListDefinition(INI *ini);

	void bindFromSageBinary(const Sage::BinaryOCLItem &item);
	void addOwnedNugget(RA3OCNugget *nugget);
	void laterObjects(std::vector<AsciiString> &out) const;
	void retireAll();	///< every list is empty till it is read again (a map with other data); their nuggets are kept till the end

private:
	typedef std::map<NameKeyType, RA3ObjectCreationList, std::less<NameKeyType>> OCLMap;
	OCLMap m_ocls;
	std::vector<RA3OCNugget *> m_ownedNuggets;
	std::vector<RA3OCNugget *> m_retiredNuggets;	///< retireAll's
};

extern RA3ObjectCreationListStore *TheRA3ObjectCreationListStore;
