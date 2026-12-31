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

// SageAttributeModifierPool.cpp -- Standalone RA3 AttributeModifierPoolUpdate
// (retail 0x004ECC60 / 0x004E5C10 / 0x004E8C40 / 0x004DAA10).

#include "PreRTS.h"

#include "GameLogic/Module/SageAttributeModifierPool.h"

#include "Common/Energy.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <cmath>

namespace
{

const RA3AttributeModifier *lookupModifier(const AsciiString &name)
{
	return TheRA3AttributeModifierStore ? TheRA3AttributeModifierStore->findModifier(name) : nullptr;
}

/// only: that one kind of them, or all it is disabled by
UnsignedInt mapEngineDisabledToRA3Mask(const Object *obj, Int only = -1)
{
	if (!obj || !obj->isDisabled())
		return 0u;
	const auto by = [obj, only](DisabledType type) { return (only < 0 || only == (Int)type) && obj->isDisabledByType(type); };
	UnsignedInt mask = 0u;
	// RA3 DisabledType: 0 DEFAULT, 1 USER_PARALYZED, 2 EMP, 3 HELD, 4 PARALYZED, 5 UNMANNED,
	// 6 UNDERPOWERED, 7 FREEFALL, 8 TEMPORARILY_BUSY, 9 SCRIPT_DISABLED, 10 SCRIPT_UNDERPOWERED, 11 INFILTRATED
	if (by(DISABLED_DEFAULT))             mask |= (1u << 0);
	if (by(DISABLED_SUBDUED))             mask |= (1u << 1);
	if (by(DISABLED_EMP))                 mask |= (1u << 2);
	if (by(DISABLED_HELD))                mask |= (1u << 3);
	if (by(DISABLED_PARALYZED))           mask |= (1u << 4);
	if (by(DISABLED_UNMANNED))            mask |= (1u << 5);
	if (by(DISABLED_UNDERPOWERED))        mask |= (1u << 6);
	if (by(DISABLED_FREEFALL))            mask |= (1u << 7);
	if (by(DISABLED_SCRIPT_DISABLED))     mask |= (1u << 9);
	if (by(DISABLED_SCRIPT_UNDERPOWERED)) mask |= (1u << 10);
	if (by(DISABLED_HACKED))              mask |= (1u << 11);
	return mask;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPoolModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LevelModifier", RA3AttributeModifierPoolModuleData::parseLevelThing, nullptr, offsetof(RA3AttributeModifierPoolModuleData, m_levelModifiers) },
		{ "LevelUpgrade", RA3AttributeModifierPoolModuleData::parseLevelThing, nullptr, offsetof(RA3AttributeModifierPoolModuleData, m_levelUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPoolModuleData::parseLevelThing(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	LevelThing t;
	t.level = INI::scanInt(ini->getNextToken());
	t.name = ini->getNextToken();
	static_cast<std::vector<LevelThing> *>(store)->push_back(t);
}

//-------------------------------------------------------------------------------------------------
SageAttributeModifierPool::SageAttributeModifierPool(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData),
	  m_healthMult(1.0f),
	  m_visionMult(1.0f),
	  m_shroudMult(1.0f),
	  m_speedMult(1.0f)
{
	RA3ObjectExtension::setAttributeModifierPool(getObject(), this);
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
SageAttributeModifierPool::~SageAttributeModifierPool()
{
	if (m_appliedPowerBoost != 0 && getObject() && getObject()->getControllingPlayer() && getObject()->getControllingPlayer()->getEnergy())
	{
		getObject()->getControllingPlayer()->getEnergy()->adjustPower(m_appliedPowerBoost, FALSE);
		m_appliedPowerBoost = 0;
	}
	if (getObject() && RA3ObjectExtension::attributeModifierPool(getObject()) == this)
		RA3ObjectExtension::setAttributeModifierPool(getObject(), nullptr);
}

//-------------------------------------------------------------------------------------------------
static Bool ra3AttrModPart(const char *old)
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool SageAttributeModifierPool::foldOn()      { return ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_FOLD_OLD")); }
/** (4ECC60, 4E5C10, 4E8C40, 4E8EA0, E1) the conditions, statuses and the armor set of a modifier go on once, as it comes, and off as its
	* last layer goes, though another has the same ones. Nor is a POWER_BOOST (31) put into the player's power as it comes: 84C730 asks for it
	* where the building is counted in (no data gives one to anything). CSE_RA3_ATTRMOD_DIRECT_OLD=1: what all of them together have */
Bool SageAttributeModifierPool::directOn()
{
	return foldOn() && ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_DIRECT_OLD"));
}
Bool SageAttributeModifierPool::framesOn()    { return ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_FRAMES_OLD")); }
Bool SageAttributeModifierPool::zeroOn()      { return ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_ZERO_OLD")); }
Bool SageAttributeModifierPool::armorStepOn() { return ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_ARMORSTEP_OLD")); }
Bool SageAttributeModifierPool::broadcastOn() { return ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_BROADCAST_OLD")); }
Bool SageAttributeModifierPool::resistEmpOn() { return ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_RESIST_EMP_OLD")); }

//-------------------------------------------------------------------------------------------------
SageAttributeModifierPool *SageAttributeModifierPool::of(const Object *obj)
{
	return obj ? RA3ObjectExtension::attributeModifierPool(obj) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool SageAttributeModifierPool::add(const AsciiString &name, Int frames)
{
	const RA3AttributeModifier *d = lookupModifier(name);
	if (!d)
		return FALSE;
	if (foldOn())
		return addFold(name, d, frames);

	const UnsignedInt length = frames >= 0 ? (UnsignedInt)frames : d->getDurationFrames(framesOn());
	const UnsignedInt until = length > 0 ? (TheGameLogic->getFrame() + length) : 0;
	UnsignedInt have = 0;
	Active *soonest = nullptr;
	for (Active &a : m_active)
	{
		if (a.name == name)
		{
			++have;
			if (!soonest || (a.until != 0 && (soonest->until == 0 || a.until < soonest->until)))
				soonest = &a;
		}
	}
	const UnsignedInt limit = d->getStackingLimit() > 0 ? d->getStackingLimit() : 1u;
	if (have >= limit)
	{
		if (soonest && soonest->until != 0 && (until == 0 || until > soonest->until))
			soonest->until = until;
	}
	else
	{
		Active a;
		a.name = name;
		a.data = d;
		a.until = until;
		m_active.push_back(a);
		if (have == 0)
			playFX(d->getStartFX());
	}
	apply();
	setWakeFrame(getObject(), nextWake());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (4ECC60, E1) not while its anticategory holds it (IgnoreIfAnticategoryActive); ReplaceInCategoryIfLongest: only if it lasts
	* longest; one that is there: its time anew, its StartFX, and with a StackingLimit above 1 a layer more */
Bool SageAttributeModifierPool::addFold(const AsciiString &name, const RA3AttributeModifier *d, Int frames)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt category = (UnsignedInt)d->getCategory();
	if (d->getIgnoreIfAnticategoryActive() && category <= 14u && now < m_heldUntil[category])
		return FALSE;

	const UnsignedInt length = frames >= 0 ? (UnsignedInt)frames : d->getDurationFrames(framesOn());
	const UnsignedInt until = length > 0 ? (now + length) : 0u;
	const UnsignedInt effectiveEnd = (until == 0u) ? 0x3FFFFFFFu : until;

	// Retail 0x004ECC60: ReplaceInCategoryIfLongest (+56)
	if (d->getReplaceInCategoryIfLongest() && !m_active.empty())
	{
		std::vector<AsciiString> toReplace;
		for (const Active &a : m_active)
		{
			if (!a.data || a.data == d || a.data->getCategory() != d->getCategory())
				continue;
			const UnsignedInt otherEnd = (a.until == 0u) ? 0x3FFFFFFFu : a.until;
			if (otherEnd >= effectiveEnd)
				return FALSE;
			toReplace.push_back(a.name);
		}
		if (!toReplace.empty() && !m_inCategoryReplace)
		{
			m_inCategoryReplace = TRUE;
			for (const AsciiString &oldName : toReplace)
				remove(oldName);
			m_inCategoryReplace = FALSE;
		}
	}

	Active *have = nullptr;
	for (Active &a : m_active)
	{
		if (a.name == name)
		{
			have = &a;
			break;
		}
	}
	if (have)
	{
		have->until = until;
		playFX(d->getStartFX());
		if (d->getStackingLimit() > 1)
		{
			const Bool healthFirst = directOn();		// (4ED0BA) HEALTH_MULT is asked for before this layer counts
			if (healthFirst)
				flatHealthLayer(d, TRUE);
			++have->layers;
			if (!healthFirst)
				flatHealthLayer(d, TRUE);
			armorForgets(d);
			healthLayer(d, TRUE);
		}
	}
	else
	{
		Active a;
		a.name = name;
		a.data = d;
		a.until = until;
		a.layers = 1;
		if (directOn())
		{
			putOwn(d, TRUE);
			playFX(d->getStartFX());
			flatHealthLayer(d, TRUE);
			armorForgets(d);
			healthLayer(d, TRUE);
			m_active.push_back(a);
			apply();
			setWakeFrame(getObject(), nextWake());
			return TRUE;
		}
		m_active.push_back(a);
		playFX(d->getStartFX());
		flatHealthLayer(d, TRUE);
		healthLayer(d, TRUE);
	}
	apply();
	setWakeFrame(getObject(), nextWake());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (4ECC60, 4ED0EA to 4ED122 -> 74DAF0, E1) one with ARMOR above 0, better or worse than none, put on or a layer more: the hits on their way to it were reckoned without it,
	* so it is worth a shot again. CSE_RA3_ATTRMOD_FORGETS_OLD=1: they count till they land */
void SageAttributeModifierPool::armorForgets(const RA3AttributeModifier *d)
{
	if (d == nullptr || !directOn() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_FORGETS_OLD")))
		return;
	for (const RA3AttributeModifier::Entry &mod : d->getModifiers())
	{
		if (mod.type != ARMOR)
			continue;
		if (mod.value > 0.0f)
			if (RA3ActiveBody *body = RA3ActiveBody::ra3Of(getObject()))
				body->ra3ForgetAllHits();
		return;		// (the first such entry alone)
	}
}

//-------------------------------------------------------------------------------------------------
/** (4ECC60, 4E5C10, E1) HEALTH (15), times HEALTH_MULT: on top of the most health; off again only from one that is alive */
void SageAttributeModifierPool::flatHealthLayer(const RA3AttributeModifier *d, Bool on)
{
	if (!d)
		return;
	Real v = 0.0f;
	for (const RA3AttributeModifier::Entry &mod : d->getModifiers())
	{
		if (mod.type == HEALTH)
		{
			v = mod.value;
			break;
		}
	}
	BodyModuleInterface *body = getObject()->getBodyModule();
	if (v <= 0.0f || !body)
		return;
	Real mult = 1.0f;
	const Bool hasMult = fold(HEALTH_MULT, mult);
	const Real delta = hasMult ? (v * mult) : v;
	if (on)
	{
		body->setMaxHealth(body->getMaxHealth() + delta, PRESERVE_RATIO);
	}
	else if (body->getHealth() > 0.0f)
	{
		const Real nextMax = body->getMaxHealth() - delta;
		if (nextMax > 0.0f)
			body->setMaxHealth(nextMax, PRESERVE_RATIO);
	}
}

//-------------------------------------------------------------------------------------------------
/** (4ECC60, 4E5C10, E1) HEALTH_MULT (16), the same way */
void SageAttributeModifierPool::healthLayer(const RA3AttributeModifier *d, Bool on)
{
	if (!d)
		return;
	Real v = 0.0f;
	for (const RA3AttributeModifier::Entry &mod : d->getModifiers())
	{
		if (mod.type == HEALTH_MULT)
		{
			v = mod.value;
			break;
		}
	}
	BodyModuleInterface *body = getObject()->getBodyModule();
	if (v <= 0.0f || !body)
		return;
	if (on)
		body->setMaxHealth(body->getMaxHealth() * v, PRESERVE_RATIO);
	else if (body->getHealth() > 0.0f)
		body->setMaxHealth(body->getMaxHealth() / v, PRESERVE_RATIO);
}

//-------------------------------------------------------------------------------------------------
/** (718300, 6DE0A0, 4E5C10, E1) a layer less; the last one: gone, with its EndFX. The loop below is CSE_RA3_ATTRMOD_FOLD_OLD=1's */
void SageAttributeModifierPool::remove(const AsciiString &name)
{
	if (foldOn())
	{
		for (size_t i = 0; i < m_active.size(); ++i)
		{
			if (m_active[i].name == name)
			{
				if (directOn())
				{
					dropLayer(i);
					break;
				}
				flatHealthLayer(m_active[i].data, FALSE);
				healthLayer(m_active[i].data, FALSE);
				if (m_active[i].layers > 1)
				{
					--m_active[i].layers;
				}
				else
				{
					const RA3AttributeModifier *gone = m_active[i].data;
					m_active.erase(m_active.begin() + i);
					if (gone)
						playFX(gone->getEndFX());
				}
				break;
			}
		}
		apply();
		setWakeFrame(getObject(), nextWake());
		return;
	}

	const RA3AttributeModifier *ended = nullptr;
	for (size_t i = 0; i < m_active.size();)
	{
		if (m_active[i].name == name)
		{
			ended = m_active[i].data;
			m_active.erase(m_active.begin() + i);
		}
		else
		{
			++i;
		}
	}
	if (ended)
		playFX(ended->getEndFX());
	apply();
	setWakeFrame(getObject(), nextWake());
}

//-------------------------------------------------------------------------------------------------
/// (4F1290 -> 4ECC60, E2) each with what is left of it, until less now, whatever that is: one that ends in this very frame has 0 left, which is for
/// good there, and one that is over already but not yet taken off begins anew for its own Duration. The original's error, kept
void SageAttributeModifierPool::takeFrom(const SageAttributeModifierPool &other)
{
	// (4F1290, E2: the list is emptied, 6DF730, and 4E5C10 is not called) what its own had put on, and the health they gave, stays
	if (!directOn())
		for (const Active &a : m_active)
			for (UnsignedInt i = 0; i < a.layers; ++i)
			{
				flatHealthLayer(a.data, FALSE);
				healthLayer(a.data, FALSE);
			}
	m_active.clear();
	apply();
	const UnsignedInt now = TheGameLogic->getFrame();
	const std::vector<Active> theirs = other.m_active;
	for (const Active &a : theirs)
		add(a.name, a.until == 0 ? 0 : (Int)(a.until - now));
}

//-------------------------------------------------------------------------------------------------
/** (4E5C10, E1) a layer less. The last: out of the list and what it had put on off, though another may have it on too. Then the health
	* it gave (HEALTH_MULT asked for without it), and, the last, its EndFX */
Bool SageAttributeModifierPool::dropLayer(size_t i)
{
	const RA3AttributeModifier *d = m_active[i].data;
	const Bool last = m_active[i].layers <= 1;
	if (last)
	{
		m_active.erase(m_active.begin() + i);
		putOwn(d, FALSE);
	}
	else
	{
		--m_active[i].layers;
	}
	flatHealthLayer(d, FALSE);
	healthLayer(d, FALSE);
	if (last && d)
		playFX(d->getEndFX());
	return last;
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::playFX(const Sage::Asset *fx) const
{
	const Object *obj = getObject();
	if (fx && obj)
		SageFXListStore::playFXListById(fx->instanceId, obj->getPosition(), obj->getTransformMatrix(), obj, nullptr, nullptr);
}

//-------------------------------------------------------------------------------------------------
const Sage::Asset *SageAttributeModifierPool::shaderOverride() const
{
	const Sage::Asset *best = nullptr;
	UnsignedInt bestPriority = 0;
	for (const Active &a : m_active)
	{
		const Sage::Asset *s = a.data ? a.data->getShader() : nullptr;
		if (!s || !s->data)
			continue;
		const UnsignedInt priority = Sage::TokenObject::root(*s).getU32("Priority");
		if (!best || priority >= bestPriority)
		{
			best = s;
			bestPriority = priority;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
/** (77DD90 -> 779840, E1) they are gone from the list; what they had put on, and the health they gave, stays. CSE_RA3_ATTRMOD_RUBBLE_OLD=1:
	* they stay */
void SageAttributeModifierPool::forgetAll(Object *obj)
{
	SageAttributeModifierPool *its = of(obj);
	if (its == nullptr || its->m_active.empty() || !directOn() || !Sage::isRedAlert3Family() ||
			!ra3AttrModPart(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_RUBBLE_OLD")))
		return;
	its->m_active.clear();
	its->applyValues();
	its->setWakeFrame(obj, its->nextWake());
}

//-------------------------------------------------------------------------------------------------
Real SageAttributeModifierPool::multiplier(Int attribute) const
{
	if (foldOn())
	{
		Real m = foldOf(attribute, nullptr, nullptr);
		if (attribute == DAMAGE_MULT && TheGameLogic->getFrame() < m_damageScaleUntil)
			m *= m_damageScale;
		return m;
	}
	Real m = 1.0f;
	for (const Active &a : m_active)
		if (a.data)
			for (const RA3AttributeModifier::Entry &mod : a.data->getModifiers())
				if (mod.type == attribute)
					m *= mod.value;
	if (attribute == DAMAGE_MULT && TheGameLogic->getFrame() < m_damageScaleUntil)
		m *= m_damageScale;
	return m;
}

//-------------------------------------------------------------------------------------------------
Real SageAttributeModifierPool::multiplier(Int attribute, const std::vector<Int> &excludedCategories) const
{
	Real m = 1.0f;
	if (foldOn())
	{
		m = foldOf(attribute, &excludedCategories, nullptr);
	}
	else
	{
		for (const Active &a : m_active)
			if (a.data && std::find(excludedCategories.begin(), excludedCategories.end(), a.data->getCategory()) == excludedCategories.end())
				for (const RA3AttributeModifier::Entry &mod : a.data->getModifiers())
					if (mod.type == attribute)
						m *= mod.value;
	}
	if (attribute == DAMAGE_MULT && TheGameLogic->getFrame() < m_damageScaleUntil)
		m *= m_damageScale;
	return m;
}

//-------------------------------------------------------------------------------------------------
/** (4DAA10, E1) what all of them make of an attribute, and whether any does */
Bool SageAttributeModifierPool::fold(Int attribute, Real &value) const
{
	if (!foldOn())
	{
		value = multiplier(attribute);
		return has(attribute);
	}
	Bool any = FALSE;
	value = foldOf(attribute, nullptr, &any);
	if (attribute == DAMAGE_MULT && TheGameLogic->getFrame() < m_damageScaleUntil)
		value *= m_damageScale;
	return any;
}

//-------------------------------------------------------------------------------------------------
Real SageAttributeModifierPool::additiveSum(Int attribute) const
{
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	Real sum = 0.0f;
	for (const Active &a : m_active)
	{
		if (!a.data || (foldOn() && !liveAt(a, now)))
			continue;
		const Int limit = (Int)a.data->getStackingLimit();
		const Int n = (foldOn() && limit > 1) ? (limit < (Int)a.layers ? limit : (Int)a.layers) : 1;
		for (const RA3AttributeModifier::Entry &mod : a.data->getModifiers())
		{
			if (mod.type == attribute)
			{
				sum += mod.value * (Real)n;
				if (foldOn())
					break;
			}
		}
	}
	return sum;
}

//-------------------------------------------------------------------------------------------------
/** (4DAA10, 4DA950, E1) those of 1 and more add what is over 1, a layer at a time; those under 1 multiply, by the power of their
	* layers; (sum + 1) x product. One entry of a modifier alone. The categories left out: its last argument */
Real SageAttributeModifierPool::foldOf(Int attribute, const std::vector<Int> *excluded, Bool *any) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	Real sum = 0.0f, product = 1.0f;
	Bool found = FALSE;
	for (const Active &a : m_active)
	{
		if (!a.data || !liveAt(a, now))
			continue;
		if (excluded && std::find(excluded->begin(), excluded->end(), a.data->getCategory()) != excluded->end())
			continue;
		const RA3AttributeModifier::Entry *first = nullptr;
		for (const RA3AttributeModifier::Entry &mod : a.data->getModifiers())
		{
			if (mod.type == attribute)
			{
				first = &mod;
				break;
			}
		}
		if (!first)
			continue;
		const Int limit = (Int)a.data->getStackingLimit();
		const Int n = limit > 1 ? (limit < (Int)a.layers ? limit : (Int)a.layers) : 1;
		const Real v = first->value;
		if (v >= 1.0f)
			sum = (v - 1.0f) * (Real)n + sum;
		else
			product = (n > 1 ? (Real)pow((double)v, (double)n) : v) * product;
		found = TRUE;
	}
	if (any)
		*any = found;
	return found ? (sum + 1.0f) * product : 1.0f;
}

//-------------------------------------------------------------------------------------------------
/** (4DAA10, E1) not over, and its category not held down (15 of them) */
Bool SageAttributeModifierPool::liveAt(const Active &a, UnsignedInt now) const
{
	if (a.until != 0 && now >= a.until)
		return FALSE;
	const UnsignedInt category = (UnsignedInt)a.data->getCategory();
	return category > 14u || now > m_heldUntil[category];
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::holdCategories(UnsignedInt categoryMask, UnsignedInt untilFrame)
{
	for (UnsignedInt c = 0; c < 15u; ++c)
		if ((categoryMask >> c) & 1u)
			m_heldUntil[c] = untilFrame;
}

//-------------------------------------------------------------------------------------------------
Int SageAttributeModifierPool::modifierCategory(const AsciiString &name)
{
	const RA3AttributeModifier *d = lookupModifier(name);
	return d ? d->getCategory() : -1;
}

//-------------------------------------------------------------------------------------------------
Int SageAttributeModifierPool::modifierFrames(const AsciiString &name)
{
	const RA3AttributeModifier *d = lookupModifier(name);
	return d ? (Int)d->getDurationFrames(framesOn()) : -1;
}

//-------------------------------------------------------------------------------------------------
/** ours: a modifier's own entry, for one who asks before it is on */
Real SageAttributeModifierPool::modifierValue(const AsciiString &name, Int attribute)
{
	const RA3AttributeModifier *d = lookupModifier(name);
	Real m = 1.0f;
	if (d)
		for (const RA3AttributeModifier::Entry &mod : d->getModifiers())
			if (mod.type == attribute)
				m *= mod.value;
	return m;
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::scaleDamageFor(Real scale, UnsignedInt frames)
{
	m_damageScale = scale;
	m_damageScaleUntil = TheGameLogic->getFrame() + frames;
}

//-------------------------------------------------------------------------------------------------
Bool SageAttributeModifierPool::hasModifier(const AsciiString &name) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const Active &a : m_active)
		if (a.name == name && (a.until == 0 || now < a.until))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool SageAttributeModifierPool::has(Int attribute) const
{
	if (foldOn())
	{
		Bool any = FALSE;
		foldOf(attribute, nullptr, &any);
		return any;
	}
	for (const Active &a : m_active)
		if (a.data)
			for (const RA3AttributeModifier::Entry &mod : a.data->getModifiers())
				if (mod.type == attribute)
					return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** ours: for the logs and the tests */
AsciiString SageAttributeModifierPool::describe() const
{
	AsciiString s;
	const Bool ra3Fold = foldOn();
	for (const Active &a : m_active)
	{
		if (ra3Fold && a.until && a.until <= TheGameLogic->getFrame())
			continue;
		if (!s.isEmpty())
			s.concat(", ");
		s.concat(a.name);
		if (a.until)
		{
			AsciiString left;
			left.format(" %+d", (Int)a.until - (Int)TheGameLogic->getFrame());
			s.concat(left);
		}
	}
	return s;
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::onVeterancyLevelChanged(Int newLevel)
{
	const RA3AttributeModifierPoolModuleData *d = getRA3AttributeModifierPoolModuleData();
	for (const RA3AttributeModifierPoolModuleData::LevelThing &m : d->m_levelModifiers)
	{
		Bool have = FALSE;
		for (const Active &a : m_active)
			have |= (a.name == m.name);
		if (m.level <= newLevel && !have)
			add(m.name);
		else if (m.level > newLevel && have)
			remove(m.name);
	}
	Object *obj = getObject();
	for (const RA3AttributeModifierPoolModuleData::LevelThing &u : d->m_levelUpgrades)
		if (u.level <= newLevel && TheRA3UpgradeCenter)
			if (const RA3UpgradeTemplate *t = TheRA3UpgradeCenter->findUpgrade(u.name))
				if (!RA3ObjectExtension::hasUpgrade(obj, t))
					RA3ObjectExtension::giveUpgrade(obj, t);
}

//-------------------------------------------------------------------------------------------------
/// (4E8EA0, E1) a kind of disabling begins. CSE_RA3_ATTRMOD_DISABLED_OLD=1: looked at when the first of all begins, and at each update
static Bool endsAsItBegins()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ATTRMOD_DISABLED_OLD"));
}

void SageAttributeModifierPool::disablingBegins(DisabledType type)
{
	if (endsAsItBegins())
		endThoseOf(mapEngineDisabledToRA3Mask(getObject(), type));
}

void SageAttributeModifierPool::purgeDisabledModifiers()
{
	if (!endsAsItBegins())
		endThoseOf(mapEngineDisabledToRA3Mask(getObject()));
}

void SageAttributeModifierPool::endThoseOf(UnsignedInt ra3DisMask)
{
	if (!ra3DisMask || m_active.empty())
		return;
	Bool changed = FALSE;
	for (size_t i = 0; i < m_active.size();)
	{
		const RA3AttributeModifier *d = m_active[i].data;
		if (d && (d->getRemoveWhenDisabledByTypes() & ra3DisMask) != 0)
		{
			if (directOn())
			{
				while (!dropLayer(i))
					;
				changed = TRUE;
				continue;
			}
			const Active ended = m_active[i];
			if (foldOn())
			{
				for (UnsignedInt k = 0; k < ended.layers; ++k)
				{
					flatHealthLayer(ended.data, FALSE);
					healthLayer(ended.data, FALSE);
				}
			}
			m_active.erase(m_active.begin() + i);
			changed = TRUE;
			Bool more = FALSE;
			for (const Active &a : m_active)
				more = more || (a.name == ended.name);
			if (!more && ended.data)
				playFX(ended.data->getEndFX());
		}
		else
		{
			++i;
		}
	}
	if (changed)
		apply();
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::onDisabledEdge(Bool becomingDisabled)
{
	UpdateModule::onDisabledEdge(becomingDisabled);
	if (becomingDisabled)
		purgeDisabledModifiers();
	if (m_appliedPowerBoost != 0 || has(POWER_BOOST))
		apply();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime SageAttributeModifierPool::nextWake() const
{
	if (m_speedMult != 1.0f || has(SPEED))
		return UPDATE_SLEEP_NONE;
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt next = 0;
	for (const Active &a : m_active)
		if (a.until && (next == 0 || a.until < next))
			next = a.until;
	if (next == 0)
		return UPDATE_SLEEP_FOREVER;
	return next > now ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (4E8C40, E1) those whose time is over go, every layer; then asleep until the next one's. (Awake while the speed is changed: ours,
	* the engine's locomotor asks for it) */
UpdateSleepTime SageAttributeModifierPool::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	purgeDisabledModifiers();

	Bool changed = FALSE;
	for (size_t i = 0; i < m_active.size();)
	{
		if (m_active[i].until && m_active[i].until <= now)
		{
			if (directOn())
			{
				while (!dropLayer(i))
					;
				changed = TRUE;
				continue;
			}
			const Active ended = m_active[i];
			if (foldOn())
			{
				for (UnsignedInt k = 0; k < ended.layers; ++k)
				{
					flatHealthLayer(ended.data, FALSE);
					healthLayer(ended.data, FALSE);
				}
			}
			m_active.erase(m_active.begin() + i);
			changed = TRUE;
			Bool more = FALSE;
			for (const Active &a : m_active)
				more = more || (a.name == ended.name);
			if (!more && ended.data)
				playFX(ended.data->getEndFX());
		}
		else
		{
			++i;
		}
	}
	if (changed || m_speedMult != 1.0f || has(SPEED))
		apply();
	return nextWake();
}

/// the names of the bits of a modifier's word list
static std::vector<const char *> namesOf(const std::vector<UnsignedInt> &words, const Sage::EnumName *names)
{
	std::vector<const char *> found;
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; words[w] != 0 && b < 32; ++b)
			if ((words[w] >> b) & 1u)
				if (const char *name = Sage::enumName(names, (Int)(w * 32 + b)))
					found.push_back(name);
	return found;
}

//-------------------------------------------------------------------------------------------------
/** (4ECC60: 6FB5C0 twice, 727530, 6DDA10; 4E5C10: 6FB5C0, 727530, 6DDA30; E1) coming: ModelConditionsSet on, ModelConditionsClear off,
	* ObjectStatusToSet on, its armor set on. Going: the first, the statuses and the armor set off; what it had cleared stays off */
void SageAttributeModifierPool::putOwn(const RA3AttributeModifier *d, Bool on)
{
	if (!d)
		return;
	Object *obj = getObject();
	std::vector<const char *> sets, clears, statuses;
	{
		Sage::ScopedGame sg(d->getGame());		// (for the names alone: not for what the object makes of them)
		sets = namesOf(d->getModelConditionsSet(), Sage::ModelConditionNames);
		if (on)
			clears = namesOf(d->getModelConditionsClear(), Sage::ModelConditionNames);
		statuses = namesOf(d->getObjectStatusToSet(), Sage::ObjectStatusNames);
	}
	const auto condition = [obj](const char *name, Bool set)
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(name);
		if (bit < 0)
			return;
		if (set)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		else
			obj->clearModelConditionState((ModelConditionFlagType)bit);
	};
	for (const char *name : sets)
		condition(name, on);
	for (const char *name : clears)
		condition(name, FALSE);
	for (const char *name : statuses)
	{
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(name);
		if (RA3WeaponStatuses::mirrorsToEngine(bit))
			obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), on);
		RA3WeaponStatuses::set(obj, name, on);
	}
	if (d->getArmorSetType() > RA3_ARMORSET_INVALID && d->getArmorSetType() < RA3_ARMORSET_COUNT)
		RA3ArmorTemplateSet::setObjectFlag(obj, d->getArmorSetType(), on);
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::apply()
{
	if (directOn())
		applyValues();
	else
		applyAll();
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_ATTRMOD_DIRECT_OLD=1, and the games without the rules
void SageAttributeModifierPool::applyAll()
{
	Object *obj = getObject();

	// 1. Engine-mirrored statuses
	ObjectStatusMaskType want;
	for (const Active &a : m_active)
	{
		if (!a.data)
			continue;
		Sage::ScopedGame sg(a.data->getGame());
		const std::vector<UnsignedInt> &stWords = a.data->getObjectStatusToSet();
		for (size_t w = 0; w < stWords.size(); ++w)
			for (Int b = 0; b < 32; ++b)
				if ((stWords[w] >> b) & 1u)
					if (const char *name = Sage::enumName(Sage::ObjectStatusNames, (Int)(w * 32 + b)))
					{
						const Int bit = ObjectStatusMaskType::getSingleBitFromName(name);
						if (RA3WeaponStatuses::mirrorsToEngine(bit))
							want.set(bit);
					}
	}
	for (Int i = 0; i < OBJECT_STATUS_COUNT; ++i)
	{
		const Bool on = want.test(i), mine = m_statusSet.test(i);
		if (on && !mine)
			obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)i), TRUE);
		else if (!on && mine)
			obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)i), FALSE);
	}
	m_statusSet = want;

	// 2. Native RA3 256-bit statuses
	UnsignedInt ra3Want[8] = {};
	for (const Active &a : m_active)
	{
		if (!a.data)
			continue;
		Sage::ScopedGame sg(a.data->getGame());
		const std::vector<UnsignedInt> &stWords = a.data->getObjectStatusToSet();
		for (size_t w = 0; w < stWords.size(); ++w)
			for (Int b = 0; b < 32; ++b)
				if ((stWords[w] >> b) & 1u)
					if (const char *name = Sage::enumName(Sage::ObjectStatusNames, (Int)(w * 32 + b)))
					{
						const Int idx = RA3WeaponStatuses::statusIndex(name);
						if (idx >= 0 && idx < 256)
							ra3Want[idx >> 5] |= 1u << (idx & 31);
					}
	}
	auto canonicalStatusName = [](Int idx) -> const char *
	{
		if (Sage::isRedAlert3Family())
		{
			if (idx == 250)
				return "IS_FLEEING";
			if (const char *n = Sage::enumName(Sage::Enums::RedAlert3::ObjectStatusNames, idx))
				return n;
			switch (idx)
			{
				case 223: return "BLATTED";
				case 224: return "BLAT_TRIGGER";
				case 225: return "REFLECTING";
				case 226: return "DESOLATION_ACTIVE";
				case 227: return "OPEN";
				case 228: return "SPECIAL_POWER_SELECTED";
				case 229: return "BRIDGE_DEAD";
				case 230: return "SKIP_PATH_CLAMPING";
				case 231: return "AIRBORNE_PULLED_FROM_SKY";
				case 232: return "DYNAMICS_SIMULATION_ACTIVE";
				case 233: return "DYNAMICS_DISABLED";
			}
			return nullptr;
		}
		return Sage::enumName(Sage::ObjectStatusNames, idx);
	};
	for (Int w = 0; w < 8; ++w)
	{
		if (ra3Want[w] != m_ra3StatusSet[w])
		{
			for (Int b = 0; b < 32; ++b)
			{
				const Bool on = ((ra3Want[w] >> b) & 1u) != 0;
				const Bool mine = ((m_ra3StatusSet[w] >> b) & 1u) != 0;
				if (on != mine)
					if (const char *name = canonicalStatusName(w * 32 + b))
						RA3WeaponStatuses::set(obj, name, on);
			}
		}
		m_ra3StatusSet[w] = ra3Want[w];
	}

	// 3. ModelConditionsClear & ModelConditionsSet (retail 0x004ECC60 / 0x004E5C10)
	ModelConditionFlags conditionsToClear;
	ModelConditionFlags conditions;
	for (const Active &a : m_active)
	{
		if (!a.data)
			continue;
		Sage::ScopedGame sg(a.data->getGame());
		const std::vector<UnsignedInt> &mcClear = a.data->getModelConditionsClear();
		for (size_t w = 0; w < mcClear.size(); ++w)
			for (Int b = 0; b < 32; ++b)
				if ((mcClear[w] >> b) & 1u)
					if (const char *name = Sage::enumName(Sage::ModelConditionNames, (Int)(w * 32 + b)))
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(name);
						if (bit >= 0)
							conditionsToClear.set(bit);
					}
		const std::vector<UnsignedInt> &mcSet = a.data->getModelConditionsSet();
		for (size_t w = 0; w < mcSet.size(); ++w)
			for (Int b = 0; b < 32; ++b)
				if ((mcSet[w] >> b) & 1u)
					if (const char *name = Sage::enumName(Sage::ModelConditionNames, (Int)(w * 32 + b)))
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(name);
						if (bit >= 0)
							conditions.set(bit);
					}
	}
	for (Int i = 0; i < MODELCONDITION_COUNT; ++i)
	{
		if (conditionsToClear.test(i) && !m_conditionsCleared.test(i))
			obj->clearModelConditionState((ModelConditionFlagType)i);
	}
	m_conditionsCleared = conditionsToClear;

	for (Int i = 0; i < MODELCONDITION_COUNT; ++i)
	{
		const Bool on = conditions.test(i), mine = m_conditionsSet.test(i);
		if (on && !mine)
			obj->setModelConditionState((ModelConditionFlagType)i);
		else if (!on && mine)
			obj->clearModelConditionState((ModelConditionFlagType)i);
	}
	m_conditionsSet = conditions;

	// 4. Native RA3 ArmorSet conditions
	RA3ArmorSetFlags armor;
	for (const Active &a : m_active)
	{
		if (a.data && a.data->getArmorSetType() > RA3_ARMORSET_INVALID && a.data->getArmorSetType() < RA3_ARMORSET_COUNT)
			armor.set((Int)a.data->getArmorSetType());
	}
	for (Int i = 1; i < (Int)RA3_ARMORSET_COUNT; ++i)
	{
		const Bool on = armor.test(i), mine = m_armorSetsSet.test(i);
		if (on != mine)
			RA3ArmorTemplateSet::setObjectFlag(obj, (RA3ArmorSetType)i, on);
	}
	m_armorSetsSet = armor;
	applyValues();
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::applyValues()
{
	Object *obj = getObject();
	// 5. Health, Vision, ShroudClearing, Speed, Geometry, PowerBoost
	const Real health = multiplier(HEALTH_MULT);
	if (health != m_healthMult && health > 0.0f && !foldOn())
	{
		if (BodyModuleInterface *body = obj->getBodyModule())
			body->setMaxHealth(body->getMaxHealth() / m_healthMult * health, PRESERVE_RATIO);
		m_healthMult = health;
	}

	const Real vision = multiplier(VISION);
	if (vision != m_visionMult && vision > 0.0f)
	{
		obj->setVisionRange(obj->getVisionRange() / m_visionMult * vision);
		m_visionMult = vision;
	}

	const Real shroud = multiplier(SHROUD_CLEARING);
	if (shroud != m_shroudMult && shroud > 0.0f)
	{
		obj->setShroudClearingRange(obj->getShroudClearingRange() / m_shroudMult * shroud);
		m_shroudMult = shroud;
	}

	const Int wantedPowerBoost = !(directOn() && Sage::isRedAlert3Family()) && (!obj->isDisabled() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		? (Int)additiveSum(POWER_BOOST)
		: 0;
	if (wantedPowerBoost != m_appliedPowerBoost)
	{
		if (Player *ctrl = obj->getControllingPlayer())
		{
			if (Energy *energy = ctrl->getEnergy())
			{
				const Int diff = wantedPowerBoost - m_appliedPowerBoost;
				if (diff > 0)
					energy->adjustPower(diff, TRUE);
				else if (diff < 0)
					energy->adjustPower(-diff, FALSE);
			}
		}
		m_appliedPowerBoost = wantedPowerBoost;
	}

	if (zeroOn())
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj))
			if (RA3Locomotor *loco = ra3Ai->getRA3CurLocomotor())
				loco->setRA3SpeedFrom(obj->getID());

	Real speed = multiplier(SPEED);
	speed = speed < 0.01f ? 0.01f : speed;
	if (AIUpdateInterface *ai = obj->getAI())
	{
		if (RA3Locomotor *ra3Loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor())
			ra3Loco->setSpeedMultiplier(speed);
	}
	m_speedMult = speed;

	const Bool geomScaleOld = CSE_LOGIC_ENV("CSE_RA3_GEOM_SCALE_OLD") && CSE_LOGIC_ENV("CSE_RA3_GEOM_SCALE_OLD")[0] == '1';
	if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !geomScaleOld)
	{
		Real g = multiplier(COLLISION_GEOMETRY_SIZE_MULT);
		if (g <= 0.0f)
			g = 1.0f;
		if (g != m_geomMult)
		{
			obj->setGeometryInfo(RA3GeometryInfo::scaled(obj->getTemplate()->getTemplateGeometryInfo(), g));
			m_geomMult = g;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 6;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	UnsignedShort count = (UnsignedShort)m_active.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_active.clear();
	for (UnsignedShort i = 0; i < count; ++i)
	{
		Active a;
		if (xfer->getXferMode() != XFER_LOAD)
			a = m_active[i];
		xfer->xferAsciiString(&a.name);
		xfer->xferUnsignedInt(&a.until);
		if (version >= 5)
			xfer->xferUnsignedInt(&a.layers);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			a.data = lookupModifier(a.name);
			if (a.data)
				m_active.push_back(a);
		}
	}

	xfer->xferReal(&m_healthMult);
	xfer->xferReal(&m_visionMult);
	xfer->xferReal(&m_shroudMult);
	if (version >= 2)
	{
		xfer->xferReal(&m_damageScale);
		xfer->xferUnsignedInt(&m_damageScaleUntil);
	}
	if (version >= 3 && version <= 5)
	{
		// Migrate legacy save DOT block into standalone TheRA3DOTManager
		if (TheRA3DOTManager && getObject())
			TheRA3DOTManager->xferObjectDOTs(xfer, getObject()->getID());
	}
	if (version >= 4)
		xfer->xferReal(&m_geomMult);
	if (version >= 5)
		for (Int c = 0; c < 15; ++c)
			xfer->xferUnsignedInt(&m_heldUntil[c]);
	if (version >= 6)
		xfer->xferInt(&m_appliedPowerBoost);
}

//-------------------------------------------------------------------------------------------------
void SageAttributeModifierPool::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	// (its shapes are saved as they are, scaled: whose they are is not)
	Object *obj = getObject();
	if (m_geomMult != 1.0f)
		if (RA3ObjectExtension *its = RA3ObjectExtension::get(obj))
			its->relinkShapes(RA3GeometryInfo::scaled(obj->getTemplate()->getTemplateGeometryInfo(), m_geomMult));
}
