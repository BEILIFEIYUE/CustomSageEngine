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

// -------------------------------------------------------------------------------------------------
// CC3TiberiumFieldModBehavior.cpp -- Kane's Wrath 1.02 TiberiumFieldModBehavior implementation.
// -------------------------------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3TiberiumFieldModBehavior.h"

#include "Common/BitFlagsIO.h"
#include "Common/Geometry.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/CC3TiberiumFieldBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include <algorithm>

namespace
{

// KW 0x00623F28: fadd ds:dword_A116EC (2.0f added to template geometry bounding circle radius)
static const Real FIELD_SEARCH_RADIUS_PAD = 2.0f;

// Per-field non-refcounted active crystal modifier masks (KW TiberiumFieldBehavior +0xA0 ObjectStatus
// 24-byte bitset and +0xB8 ModelCondition 84-byte bitset; mutated by 0x00650E08 / 0x00650E61 and
// 0x00623D7D / 0x00623DD4, read on new crystal growth in 0x00650BF0 @ 0x00650D11..0x00650D2A).
// Storing fieldPtr alongside fieldID guarantees stale entries from destroyed fields or previous
// matches are pruned automatically without requiring any fields on CC3TiberiumFieldBehavior.h.
struct ActiveFieldModEntry
{
	ObjectID fieldID = INVALID_ID;
	const Object *fieldPtr = nullptr;
	std::vector<AsciiString> statuses;
	ModelConditionFlags modelConditions;
};

static std::vector<ActiveFieldModEntry> s_activeFieldMods;

static void pruneStaleActiveFieldMods()
{
	if (TheGameLogic == nullptr)
	{
		s_activeFieldMods.clear();
		return;
	}
	s_activeFieldMods.erase(
		std::remove_if(
			s_activeFieldMods.begin(),
			s_activeFieldMods.end(),
			[](const ActiveFieldModEntry &e)
			{
				if (e.fieldID == INVALID_ID || e.fieldPtr == nullptr)
					return true;
				const Object *live = TheGameLogic->findObjectByID(e.fieldID);
				return live != e.fieldPtr;
			}),
		s_activeFieldMods.end());
}

// KW 0x00650E08 (-> 0x004B9B65 bitwise OR) + 0x00623D7D (-> 0x005A92E8 bitwise OR)
static void addFieldActiveMods(const Object *fieldObj, const std::vector<AsciiString> &statuses, const ModelConditionFlags &modelCond)
{
	if (fieldObj == nullptr)
		return;
	pruneStaleActiveFieldMods();
	const ObjectID fid = fieldObj->getID();
	ActiveFieldModEntry *entry = nullptr;
	for (ActiveFieldModEntry &e : s_activeFieldMods)
	{
		if (e.fieldID == fid && e.fieldPtr == fieldObj)
		{
			entry = &e;
			break;
		}
	}
	if (entry == nullptr)
	{
		if (statuses.empty() && !modelCond.any())
			return;
		ActiveFieldModEntry created;
		created.fieldID = fid;
		created.fieldPtr = fieldObj;
		s_activeFieldMods.push_back(created);
		entry = &s_activeFieldMods.back();
	}
	for (const AsciiString &s : statuses)
	{
		if (s.isEmpty())
			continue;
		if (std::find(entry->statuses.begin(), entry->statuses.end(), s) == entry->statuses.end())
			entry->statuses.push_back(s);
	}
	if (modelCond.any())
		entry->modelConditions.set(modelCond);
}

// KW 0x00650E61 (-> 0x005F7C53 bitwise AND-NOT) + 0x00623DD4 (-> 0x005F7C38 bitwise AND-NOT):
// Retail KW does NOT reference-count overlapping TiberiumFieldModBehaviors on the same field;
// the first Hive to die clears its configured bits from the field mask (1:1 per Redline #10).
static void removeFieldActiveMods(const Object *fieldObj, const std::vector<AsciiString> &statuses, const ModelConditionFlags &modelCond)
{
	if (fieldObj == nullptr)
		return;
	pruneStaleActiveFieldMods();
	const ObjectID fid = fieldObj->getID();
	for (size_t i = 0; i < s_activeFieldMods.size(); ++i)
	{
		ActiveFieldModEntry &e = s_activeFieldMods[i];
		if (e.fieldID != fid || e.fieldPtr != fieldObj)
			continue;
		for (const AsciiString &s : statuses)
		{
			e.statuses.erase(std::remove(e.statuses.begin(), e.statuses.end(), s), e.statuses.end());
		}
		if (modelCond.any())
			e.modelConditions.clear(modelCond);
		if (e.statuses.empty() && !e.modelConditions.any())
			s_activeFieldMods.erase(s_activeFieldMods.begin() + (ptrdiff_t)i);
		return;
	}
}

static Bool isTiberiumFieldObject(const Object *obj)
{
	return obj != nullptr && (CC3TiberiumFieldBehavior::of(obj) != nullptr || CC3TiberiumField::of(obj) != nullptr);
}

// KW 0x00623F48: PartitionFilterDisallowSelf (vtable 0x00A24BE0)
class PartitionFilterDisallowObject : public PartitionFilter
{
public:
	explicit PartitionFilterDisallowObject(const Object *self) : m_self(self) {}
	virtual Bool allow(Object *objOther) override { return objOther != nullptr && objOther != m_self; }
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "PartitionFilterDisallowObject"; }
#endif
private:
	const Object *m_self;
};

// KW 0x00623F37..0x00623F5E: PartitionFilterAcceptByKindOf with KindOf bit 115 (0x73 = TIBERIUM_FIELD)
class PartitionFilterTiberiumFieldKindOf : public PartitionFilter
{
public:
	virtual Bool allow(Object *objOther) override
	{
		if (objOther == nullptr)
			return FALSE;
		if (isTiberiumFieldObject(objOther))
			return TRUE;
		const ThingTemplate *tt = objOther->getTemplate();
		return tt != nullptr &&
			(RA3GameObjectTemplate::of(tt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_TIBERIUM_FIELD) ||
			 RA3GameObjectTemplate::of(tt).hasGameKindOfBit(RA3GameObjectTemplate::kindOfBit("TIBERIUM_FIELD")) ||
			 RA3GameObjectTemplate::isNamedKindOf(tt, "TIBERIUM_FIELD"));
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "PartitionFilterTiberiumFieldKindOf"; }
#endif
};

} // namespace

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	p.add(DieMuxData::getFieldParse(), offsetof(CC3TiberiumFieldModBehaviorModuleData, m_dieMuxData));
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3ExemptStatus", INI::parseAsciiStringVector, nullptr, offsetof(CC3TiberiumFieldModBehaviorModuleData, m_ra3ExemptStatus) },
		{ "RA3RequiredStatus", INI::parseAsciiStringVector, nullptr, offsetof(CC3TiberiumFieldModBehaviorModuleData, m_ra3RequiredStatus) },
		{ "ObjectStatus", INI::parseAsciiStringVector, nullptr, offsetof(CC3TiberiumFieldModBehaviorModuleData, m_objectStatus) },
		{ "ModelCondition", ModelConditionFlags::parseFromINI, nullptr, offsetof(CC3TiberiumFieldModBehaviorModuleData, m_modelCondition) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumFieldModBehavior::isEnabled()
{
	const char *old = GGC_LOGIC_ENV("GGC_KW_TIB_FIELD_MOD_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// KW 0x005EBA0E..0x005EBA47: initializes m_fieldID (this+0x1C) = 0
//-------------------------------------------------------------------------------------------------
CC3TiberiumFieldModBehavior::CC3TiberiumFieldModBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	  m_fieldID(INVALID_ID),
	  m_needToRunOnBuildComplete(TRUE)
{
	setWakeFrame(getObject(), isEnabled() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumFieldModBehavior::~CC3TiberiumFieldModBehavior()
{
}

//-------------------------------------------------------------------------------------------------
// KW 0x00623EF0..0x00623FE8 (E2 plaintext .text, single jmp ds:off_164940C = sub esp, 88h):
//   - Requires getObject() != nullptr and getObject()->getTemplate() != nullptr.
//   - If explicitFieldID == INVALID_ID (onBuildComplete 0x00650F7E):
//       searchRadius = template->getTemplateGeometryInfo().getBoundingCircleRadius() + 2.0f;
//       queries ThePartitionManager->getClosestObject(self->getPosition(), searchRadius,
//         FROM_BOUNDINGSPHERE_2D, { DisallowSelf, Alive, KindOf(TIBERIUM_FIELD) })
//       (KW distance mode 1 = 2D bounding sphere -> OpenCNC FROM_BOUNDINGSPHERE_2D = 2).
//   - If explicitFieldID != INVALID_ID (onDie 0x00650FDD):
//       resolves TheGameLogic->findObjectByID(explicitFieldID).
//   - Verifies the resolved object has a TiberiumField behavior ([obj+0x2EC] != nullptr at 0x00623FA9).
//-------------------------------------------------------------------------------------------------
Object *CC3TiberiumFieldModBehavior::resolveTargetField( ObjectID explicitFieldID ) const
{
	const Object *self = getObject();
	if (self == nullptr || self->getTemplate() == nullptr)
		return nullptr;

	if (explicitFieldID != INVALID_ID)
	{
		Object *byID = TheGameLogic != nullptr ? TheGameLogic->findObjectByID(explicitFieldID) : nullptr;
		return isTiberiumFieldObject(byID) ? byID : nullptr;
	}

	if (ThePartitionManager == nullptr)
		return nullptr;

	const Real searchRadius = self->getTemplate()->getTemplateGeometryInfo().getBoundingCircleRadius() + FIELD_SEARCH_RADIUS_PAD;
	PartitionFilterDisallowObject filterDisallowSelf(self);
	PartitionFilterAlive filterAlive;
	PartitionFilterTiberiumFieldKindOf filterKind;
	PartitionFilter *filters[] = { &filterDisallowSelf, &filterAlive, &filterKind, nullptr };

	Object *closest = ThePartitionManager->getClosestObject(
		self->getPosition(),
		searchRadius,
		FROM_BOUNDINGSPHERE_2D,
		filters);

	return isTiberiumFieldObject(closest) ? closest : nullptr;
}

//-------------------------------------------------------------------------------------------------
// KW 0x00650EBA..0x00650F19:
//   1. 0x00650EDA -> 0x00650E08: ORs ObjectStatus into field+0xA0 and sets statuses on all field crystals
//   2. 0x00650EE9 -> 0x0064AAD1(..., 1): sets ObjectStatus on fieldObj itself
//   3. 0x00650EFE -> 0x00623D7D: ORs ModelCondition into field+0xB8 and sets flags on all field crystals
//   4. 0x00650F0B -> 0x004BB011: sets ModelCondition on fieldObj itself
// Note: Every crystal spawned by CC3TiberiumFieldBehavior::spawn (line 271) and CC3TiberiumField::spawn
// (line 190) sets crystal->setProducer(fieldObj), matching KW 0x00650D0C.
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::applyFieldModifiers( Object *fieldObj )
{
	if (fieldObj == nullptr || TheGameLogic == nullptr)
		return;

	const CC3TiberiumFieldModBehaviorModuleData *d = getCC3TiberiumFieldModBehaviorModuleData();
	const ObjectID fid = fieldObj->getID();

	addFieldActiveMods(fieldObj, d->m_objectStatus, d->m_modelCondition);

	if (!d->m_objectStatus.empty())
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		{
			if (obj == fieldObj || obj->isEffectivelyDead() || obj->getProducerID() != fid)
				continue;
			for (const AsciiString &status : d->m_objectStatus)
				RA3WeaponStatuses::setByData(obj, status.str(), TRUE);
		}
		for (const AsciiString &status : d->m_objectStatus)
			RA3WeaponStatuses::setByData(fieldObj, status.str(), TRUE);
	}

	if (d->m_modelCondition.any())
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		{
			if (obj == fieldObj || obj->isEffectivelyDead() || obj->getProducerID() != fid)
				continue;
			obj->setModelConditionFlags(d->m_modelCondition);
		}
		fieldObj->setModelConditionFlags(d->m_modelCondition);
	}
}

//-------------------------------------------------------------------------------------------------
// KW 0x00650F1C..0x00650F7B:
//   1. 0x00650F3C -> 0x00650E61: clears ObjectStatus from field+0xA0 and clears statuses on all field crystals
//   2. 0x00650F4B -> 0x0064AAD1(..., 0): clears ObjectStatus on fieldObj itself
//   3. 0x00650F60 -> 0x00623DD4: clears ModelCondition from field+0xB8 and clears flags on all field crystals
//   4. 0x00650F6D -> 0x0049E17D: clears ModelCondition on fieldObj itself
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::removeFieldModifiers( Object *fieldObj )
{
	if (fieldObj == nullptr || TheGameLogic == nullptr)
		return;

	const CC3TiberiumFieldModBehaviorModuleData *d = getCC3TiberiumFieldModBehaviorModuleData();
	const ObjectID fid = fieldObj->getID();

	removeFieldActiveMods(fieldObj, d->m_objectStatus, d->m_modelCondition);

	if (!d->m_objectStatus.empty())
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		{
			if (obj == fieldObj || obj->isEffectivelyDead() || obj->getProducerID() != fid)
				continue;
			for (const AsciiString &status : d->m_objectStatus)
				RA3WeaponStatuses::setByData(obj, status.str(), FALSE);
		}
		for (const AsciiString &status : d->m_objectStatus)
			RA3WeaponStatuses::setByData(fieldObj, status.str(), FALSE);
	}

	if (d->m_modelCondition.any())
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		{
			if (obj == fieldObj || obj->isEffectivelyDead() || obj->getProducerID() != fid)
				continue;
			obj->clearModelConditionFlags(d->m_modelCondition);
		}
		fieldObj->clearModelConditionFlags(d->m_modelCondition);
	}
}

//-------------------------------------------------------------------------------------------------
// KW 0x00650BF0 @ 0x00650D11..0x00650D2A: applies active field+0xA0 ObjectStatus and field+0xB8
// ModelCondition to each newly grown crystal immediately upon spawn.
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::onCrystalSpawned( const Object *fieldObj, Object *crystal )
{
	if (!isEnabled() || fieldObj == nullptr || crystal == nullptr)
		return;

	pruneStaleActiveFieldMods();
	const ObjectID fid = fieldObj->getID();
	for (const ActiveFieldModEntry &e : s_activeFieldMods)
	{
		if (e.fieldID != fid || e.fieldPtr != fieldObj)
			continue;
		for (const AsciiString &status : e.statuses)
			RA3WeaponStatuses::setByData(crystal, status.str(), TRUE);
		if (e.modelConditions.any())
			crystal->setModelConditionFlags(e.modelConditions);
		return;
	}
}

//-------------------------------------------------------------------------------------------------
// Bridges KW 1.02 CreateObjectNugget::create (0x0054BC78 / 0x0054BD8D / 0x0054C0C8 -> 0x0060A568
// Object::onBuildComplete) for OCL-summoned AlienTibHive (OCL_AlienTibHive sets DisabledWhileBusy="true",
// not UNDER_CONSTRUCTION / UNPACKING), while letting structure-built instances wait for
// RA3StructureUnpackUpdate::complete() to invoke onBuildComplete().
//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3TiberiumFieldModBehavior::update()
{
	if (!isEnabled() || !m_needToRunOnBuildComplete)
		return UPDATE_SLEEP_FOREVER;

	Object *self = getObject();
	if (self == nullptr)
		return UPDATE_SLEEP_FOREVER;

	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || RA3WeaponStatuses::isOn(self, "UNPACKING"))
		return UPDATE_SLEEP_FOREVER;

	onBuildComplete();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
// KW 0x00650F7E..0x00650FDC (CreateModuleInterface::onBuildComplete):
//   Finds nearest TIBERIUM_FIELD within templateBoundingCircleRadius + 2.0f; if found, caches
//   fieldObj->getID() in m_fieldID and applies ObjectStatus + ModelCondition to field & crystals.
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::onBuildComplete()
{
	if (!m_needToRunOnBuildComplete)
		return;

	Object *self = getObject();
	if (self == nullptr)
		return;
	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || RA3WeaponStatuses::isOn(self, "UNPACKING"))
		return;

	if (!isEnabled())
	{
		m_needToRunOnBuildComplete = FALSE;
		return;
	}

	Object *fieldObj = resolveTargetField(INVALID_ID);
	if (fieldObj != nullptr)
	{
		m_needToRunOnBuildComplete = FALSE;
		m_fieldID = fieldObj->getID();
		applyFieldModifiers(fieldObj);
		return;
	}

	// ThingFactory::newObject invokes CreateModuleInterface::onBuildComplete() at (0,0,0) before
	// callers (RA3ObjectCreationList / scenario spawn) call setPosition(); defer to update() once placed.
	const Coord3D *pos = self->getPosition();
	if (pos != nullptr && pos->x == 0.0f && pos->y == 0.0f && pos->z == 0.0f)
	{
		setWakeFrame(self, UPDATE_SLEEP_NONE);
		return;
	}
	m_needToRunOnBuildComplete = FALSE;
}

//-------------------------------------------------------------------------------------------------
// KW 0x00650FDD..0x0065102E (DieModuleInterface::onDie):
//   Retail KW checks ONLY m_fieldID != 0 and resolveTargetField(m_fieldID) != nullptr; it does NOT
//   call DieMuxData::isDieApplicable (replicated 1:1 per Redline #10).
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::onDie( const DamageInfo * /*damageInfo*/ )
{
	if (!isEnabled() || m_fieldID == INVALID_ID)
		return;

	Object *fieldObj = resolveTargetField(m_fieldID);
	if (fieldObj != nullptr)
		removeFieldModifiers(fieldObj);
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
// KW 0x005FC3D7..0x005FC404: serializes version 1 + m_fieldID (plus OpenCNC m_needToRunOnBuildComplete)
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_fieldID );
	xfer->xferBool( &m_needToRunOnBuildComplete );
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();

	if (!isEnabled() || m_fieldID == INVALID_ID)
		return;

	const Object *self = getObject();
	if (self == nullptr || self->isEffectivelyDead())
		return;

	Object *fieldObj = resolveTargetField(m_fieldID);
	if (fieldObj != nullptr)
	{
		const CC3TiberiumFieldModBehaviorModuleData *d = getCC3TiberiumFieldModBehaviorModuleData();
		addFieldActiveMods(fieldObj, d->m_objectStatus, d->m_modelCondition);
	}
}
