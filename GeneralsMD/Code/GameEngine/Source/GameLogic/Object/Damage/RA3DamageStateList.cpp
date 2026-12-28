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
// RA3DamageStateList.cpp -- Red Alert 3 1.12 DamageStateList (0x7E1E80 create,
// 0x734D40 -> 0x734BB0; CC3 1.9 0x671B48 create, 0x5FC6C0 -> 0x5FC5D6).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <cstring>

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3DamageStateList.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
/** "Data = <minFrac> <maxFrac> [STATUS:<name> ...] [COND:<name> ...]" */
void RA3DamageStateListModuleData::parseDataEntry(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Entry e;
	e.minHealth = INI::scanReal(ini->getNextToken());
	e.maxHealth = INI::scanReal(ini->getNextToken());
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (strncmp(tok, "STATUS:", 7) == 0 && tok[7] != '\0')
		{
			e.objectStatuses.push_back(AsciiString(tok + 7));
		}
		else if (strncmp(tok, "COND:", 5) == 0 && tok[5] != '\0')
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(tok + 5);
			if (bit >= 0)
				e.modelConditions.set((ModelConditionFlagType)bit);
		}
	}
	static_cast<std::vector<Entry> *>(store)->push_back(e);
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateListModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	DamageModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Data", RA3DamageStateListModuleData::parseDataEntry, nullptr, offsetof(RA3DamageStateListModuleData, m_entries) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DamageStateList::RA3DamageStateList(Thing *thing, const ModuleData *moduleData)
	: DamageModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3DamageStateList::~RA3DamageStateList()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3DamageStateList::damageStateListOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_DAMAGE_STATE_LIST_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_DAMAGE_STATE_LIST_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateList::onBuildComplete()
{
	if (!m_needToRunOnBuildComplete)
		return;
	m_needToRunOnBuildComplete = FALSE;
	applyDamageStates();
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateList::onDamage(DamageInfo * /*damageInfo*/)
{
	applyDamageStates();
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateList::onHealing(DamageInfo * /*damageInfo*/)
{
	applyDamageStates();
}

//-------------------------------------------------------------------------------------------------
/// 0x5FC5D6 (CC3 E2) / 0x734BB0 (RA3 E2): evaluate health ratio against each Data bracket,
/// accumulate clear vs set masks across all brackets, then clear first and set second.
void RA3DamageStateList::applyDamageStates()
{
	if (!damageStateListOn())
		return;
	Object *obj = getObject();
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	if (body == nullptr)
		return;
	const Real maxHealth = body->getMaxHealth();
	if (maxHealth <= 0.0f)
		return;

	const Real ratio = body->getHealth() / maxHealth;
	const RA3DamageStateListModuleData *d = getRA3DamageStateListModuleData();

	std::vector<AsciiString> toClear;
	std::vector<AsciiString> toSet;
	ModelConditionFlags clearMC;
	ModelConditionFlags setMC;

	for (const RA3DamageStateListModuleData::Entry &e : d->m_entries)
	{
		if (ratio < e.minHealth || ratio > e.maxHealth)
		{
			for (const AsciiString &st : e.objectStatuses)
				toClear.push_back(st);
			for (Int b = 0; b < MODELCONDITION_COUNT; ++b)
				if (e.modelConditions.test((ModelConditionFlagType)b))
					clearMC.set((ModelConditionFlagType)b);
		}
		else
		{
			for (const AsciiString &st : e.objectStatuses)
				toSet.push_back(st);
			for (Int b = 0; b < MODELCONDITION_COUNT; ++b)
				if (e.modelConditions.test((ModelConditionFlagType)b))
					setMC.set((ModelConditionFlagType)b);
		}
	}

	for (const AsciiString &st : toClear)
		RA3WeaponStatuses::setByData(obj, st.str(), FALSE);
	for (const AsciiString &st : toSet)
		RA3WeaponStatuses::setByData(obj, st.str(), TRUE);

	obj->clearAndSetModelConditionFlags(clearMC, setMC);
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateList::crc(Xfer *xfer)
{
	DamageModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateList::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	DamageModule::xfer(xfer);
	xfer->xferBool(&m_needToRunOnBuildComplete);
}

//-------------------------------------------------------------------------------------------------
void RA3DamageStateList::loadPostProcess()
{
	DamageModule::loadPostProcess();
}
