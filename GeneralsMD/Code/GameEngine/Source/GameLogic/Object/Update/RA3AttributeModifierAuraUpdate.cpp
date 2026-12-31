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

#include "PreRTS.h"

#include "GameLogic/Module/RA3AttributeModifierAuraUpdate.h"
#include "Common/GlobalData.h"	// (rules 4, E101 11-30, the garrison aura package)
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

}

// ================================================================================================
// RA3AttributeModifierAuraUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Modifier", INI::parseAsciiString, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_modifier) },
		{ "RefreshDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_refreshDelay) },
		{ "Range", INI::parseReal, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_range) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_filter) },
		{ "AllowSelf", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_allowSelf) },
		{ "AllowPowerWhenAttacking", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_allowPowerWhenAttacking) },
		// CustomSageEngine (rules 4, E101 11-30, the garrison aura package)
		{ "RA3ContainedOnly", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3ContainedOnly) },
		{ "RA3AttacheeOnly", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3AttacheeOnly) },
		{ "RA3HordeMembersOnly", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3HordeMembersOnly) },
		{ "RA3RequiredStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3RequiredStatus) },
		{ "RA3RunWhileDead", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3RunWhileDead) },
		{ "RA3MaxActiveRank", INI::parseInt, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3MaxActiveRank) },
		{ "RA3AntiCategory", INI::parseUnsignedInt, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3AntiCategory) },
		{ "RA3RefreshSeconds", INI::parseReal, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3RefreshSeconds) },
		{ "RA3ShowDebugCircle", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_ra3ShowDebugCircle) },
		{ "RA3StartsActive", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_startsActive) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	p.add(RA3UpgradeMuxData::getFieldParse(), offsetof(RA3AttributeModifierAuraUpdateModuleData, m_upgradeMuxData));
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierAuraUpdate::RA3AttributeModifierAuraUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setUpgradeExecuted( getRA3AttributeModifierAuraUpdateModuleData()->m_startsActive );		// (70DAA0)
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierAuraUpdate::~RA3AttributeModifierAuraUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E101 11-30, the garrison aura package: r42 result B part 2 six-2, claude_docs/aurapkg_1130.md) its parts: the
	new way in a Red Alert 3 game of rules 4 (RA3Pathfinder::ra3Rules4Game) unless the part's _OLD switch is 1 */
static Bool ra3AuraPart(const char *old)
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
Bool RA3AttributeModifierAuraUpdate::containedOn() { return ra3AuraPart(CSE_LOGIC_ENV("CSE_RA3_AURA_CONTAINED_OLD")); }
Bool RA3AttributeModifierAuraUpdate::condOn() { return ra3AuraPart(CSE_LOGIC_ENV("CSE_RA3_AURA_COND_OLD")); }
Bool RA3AttributeModifierAuraUpdate::staggerOn() { return ra3AuraPart(CSE_LOGIC_ENV("CSE_RA3_AURA_STAGGER_OLD")); }

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttributeModifierAuraUpdate::update()
{
	const RA3AttributeModifierAuraUpdateModuleData *d = getRA3AttributeModifierAuraUpdateModuleData();
	Object *obj = getObject();
	// CustomSageEngine (rules 4, E101 11-30, AM-8; 756520, E1) RequiredObjectStatusFlags: while none of those Red Alert 3 statuses is on,
	// nothing, again after the refresh (before the dying test, as the original's order); dying, it goes on with RunWhileDead.
	// CSE_RA3_AURA_COND_OLD=1: always on, asleep for good once dying, as before
	const Bool ra3Cond = condOn();
	if (ra3Cond && !d->m_ra3RequiredStatus.empty())
	{
		Bool on = FALSE;
		for (const AsciiString &st : d->m_ra3RequiredStatus)
			if (RA3WeaponStatuses::isOn(obj, st.str()))
				on = TRUE;
		if (!on)
			return ra3AuraSleep();
	}
	if (!d->m_startsActive && !isAlreadyUpgraded())		// (756520: +97)
		return UPDATE_SLEEP_FOREVER;
	if (!d->m_allowPowerWhenAttacking && obj->getStatusBits().test(OBJECT_STATUS_IS_ATTACKING))
		return ra3AuraSleep();
	if (obj->isEffectivelyDead() && !(ra3Cond && d->m_ra3RunWhileDead))
		return UPDATE_SLEEP_FOREVER;
	// CustomSageEngine (rules 4, E101 11-30, AM-2; 756520, E1) its targets as the original's: ContainedOnly the riders of its container,
	// whatever their distance (722860 with the container's mode; a rider that is a horde: its members too, no
	// Red Alert 3 data); AttacheeOnly the parent it is attached to (6DDD60, +44: the one
	// its first attach module is on); HordeMembersOnly the members of its horde (no data has a horde); else the scan below.
	// CSE_RA3_AURA_CONTAINED_OLD=1: the scan within Range always, as before (a garrison's Range 0: nobody)
	if (containedOn() && (d->m_ra3ContainedOnly || d->m_ra3AttacheeOnly || d->m_ra3HordeMembersOnly))
	{
		if (d->m_ra3AttacheeOnly)
		{
			const RA3AttachUpdate *attach = RA3AttachUpdate::of(obj);
			if (Object *parent = attach ? TheGameLogic->findObjectByID(attach->getParentID()) : nullptr)
				ra3Affect(parent);
		}
		else if (d->m_ra3HordeMembersOnly)
		{
			// (Red Alert 3's data has no horde)
		}
		else if (ContainModuleInterface *contain = obj->getContain())
			contain->iterateContained(ra3AffectRider, this, FALSE);
		return ra3AuraSleep();
	}
	// (756520: its filters 6DEB20 and 6DE850, 9968A0, E1 + E2) whoever is there but itself, dead or not, on or off the map as it is; with
	// AllowSelf itself after them. CSE_RA3_AURA_SCAN_OLD=1: nobody dead, whoever is off the map too, itself never (the scan leaves it out)
	if (ra3AuraPart(CSE_LOGIC_ENV("CSE_RA3_AURA_SCAN_OLD")))
	{
		PartitionFilterSameMapStatus sameMap(obj);
		PartitionFilter *filters[] = { &sameMap, nullptr };
		SimpleObjectIterator *there = ThePartitionManager->iterateObjectsInRange(obj, d->m_range, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder holdThem(there);
		for (Object *o = there->first(); o; o = there->next())
			if (o != obj)
				ra3Affect(o);
		if (d->m_allowSelf)
			ra3Affect(obj);
		return ra3AuraSleep();
	}
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_range, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if ((o == obj && !d->m_allowSelf) || o->isEffectivelyDead())
			continue;
		// (rules 4, E101 11-30) the filter and the modifier: ra3Affect (with CSE_RA3_AURA_COND_OLD=1 just those, as before)
		ra3Affect(o);
	}
	return ra3AuraSleep();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E101 11-30, the garrison aura package; 722860, E1) its modifier on one target: not one whose Red Alert 3
	KindOf has IGNORED_IN_GUI (48); its filter (the emitter's player); not itself without AllowSelf; not one above MaxActiveRank
	(its tracker's rank, 0 at first: our veterancy level; no data has it); AntiCategory: the target pool's categories held till
	the modifier would end (now + its frames, 999999 for good; no data has it; 4D73D0); then the modifier for its own Duration
	(7181F0(target, modifier, -1)). Not here, as neither game's data has them: the wall-top test (an emitter that is WALK_ON_TOP_OF_WALL) and AntiFX.
	CSE_RA3_AURA_COND_OLD=1: the filter and the modifier only, as before */
void RA3AttributeModifierAuraUpdate::ra3Affect(Object *target)
{
	const RA3AttributeModifierAuraUpdateModuleData *d = getRA3AttributeModifierAuraUpdateModuleData();
	Object *obj = getObject();
	const Bool ra3Cond = condOn();
	static const Int s_ignoredInGui = RA3GameObjectTemplate::kindOfBit("IGNORED_IN_GUI");
	if (ra3Cond && RA3GameObjectTemplate::of(target->getTemplate()).hasKindOfBit(s_ignoredInGui))
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(target, obj))
		return;
	if (ra3Cond && target == obj && !d->m_allowSelf)
		return;
	if (ra3Cond && d->m_ra3MaxActiveRank > 0 && (Int)target->getVeterancyLevel() > d->m_ra3MaxActiveRank)
		return;
	SageAttributeModifierPool *pool = SageAttributeModifierPool::of(target);
	if (!pool)
		return;
	if (ra3Cond && d->m_ra3AntiCategory != 0)
	{
		const Int frames = SageAttributeModifierPool::modifierFrames(d->m_modifier);
		if (frames >= 0)
			pool->holdCategories(d->m_ra3AntiCategory, TheGameLogic->getFrame() + (frames > 0 ? (UnsignedInt)frames : 999999u));
	}
	pool->add(d->m_modifier);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::ra3AffectRider(Object *rider, void *aura)
{
	if (rider)
		static_cast<RA3AttributeModifierAuraUpdate *>(aura)->ra3Affect(rider);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E101 11-30, R42B-16; 6D9C10, E2) the frames till the next refresh: trunc(G x 15 x RefreshDelay) (the x87's
	PC_24: a float product, truncated; G, GameLogic +0x1BC, 1: below) + (its id mod (15 >> 1)): the
	garrisons' 0.5 s 7..13 frames, the short circuit's 0.2 s 3..9, the burst drone's 0.25 s 3..9, the Iron Curtain's 0.1 s 1..7;
	0: 1 (4F81F0, E1: whatever answers less than 1 is asked again the next frame). CSE_RA3_AURA_STAGGER_OLD=1 (or no RA3RefreshSeconds):
	RefreshDelay's frames (rounded up), as before.
	G: 604D90 alone sets it (4D5840; the constructor, 4E2EC6, 1.0), as a game begins: 100 / the lobby's GameSpeed in a skirmish or a network game,
	1 in any other. GameSpeed is 100 at first (8505F0), and none of the original's lobby screens has the slider that would change it: 1 in every game */
UpdateSleepTime RA3AttributeModifierAuraUpdate::ra3AuraSleep() const
{
	const RA3AttributeModifierAuraUpdateModuleData *d = getRA3AttributeModifierAuraUpdateModuleData();
	if (staggerOn() && d->m_ra3RefreshSeconds >= 0.0f)
	{
		const Real scaled = (Real)LOGICFRAMES_PER_SECOND * d->m_ra3RefreshSeconds;
		const UnsignedInt frames = (UnsignedInt)(Int)scaled + (UnsignedInt)getObject()->getID() % 7u;
		return UPDATE_SLEEP(frames > 0 ? frames : 1);
	}
	return UPDATE_SLEEP(d->m_refreshDelay != 0 ? d->m_refreshDelay : 1);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: one that an upgrade starts: whether it is started */
//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = getRA3AttributeModifierAuraUpdateModuleData()->m_startsActive ? 1 : 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
		upgradeMuxXfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
