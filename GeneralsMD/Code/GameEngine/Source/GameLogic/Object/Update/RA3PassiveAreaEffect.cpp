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

#include "GameLogic/Module/RA3PassiveAreaEffect.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/RA3Pathfinder.h"	// (S-E2a: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Mover.h"	// (S-E1: RA3Mover::wingsOn)
#include "GameLogic/SageFsm.h"	// (F10 third: ra3NativeAircraft)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/RandomValue.h"
#include "GameLogic/Weapon.h"
#include <algorithm>
#include <set>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
const UnsignedInt HEAL_FRAMES = 5;
const UnsignedInt HEAL_FX_FRAMES = 30;
// (R6.9 (4)) how often the whole-map and the non-stacking ones heal (all on the same frames, so that the objects one
// healed this time are known to the others)
const UnsignedInt MAP_HEAL_FRAMES = 15;
// (R6.10 (2)) under attack: hurt in the last 3 s (as the units' "under fire" voices, R5.12)
#define UNDER_ATTACK_FRAMES ((UnsignedInt)(3 * LOGICFRAMES_PER_SECOND))

/// (R6.9 (4)) the objects a non-stacking effect healed this time, and by which (its module data)
struct HealedNow
{
	UnsignedInt frame = 0;
	std::set<std::pair<ObjectID, const void *> > healed;
};
HealedNow s_healedNow;

/// frames from now to the next multiple of MAP_HEAL_FRAMES (at least 1)
UnsignedInt toNextMapHeal()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return MAP_HEAL_FRAMES - now % MAP_HEAL_FRAMES;
}

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real distance2D(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x;
	const Real dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy);
}
}

// ================================================================================================
// RA3PassiveAreaEffect
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffectModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "EffectRadius", INI::parseReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_radius) },
		{ "HealingPointsPerSecond", INI::parseReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_pointsPerSecond) },
		{ "HealingPercentPerSecond", INI::parsePercentToReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_percentPerSecond) },
		{ "RA3HealingPercentRaw", INI::parseReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_ra3PercentRaw) },	// (E153 12-05, ARP-8)
		{ "MaxBeneficiaries", INI::parseUnsignedInt, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_maxBeneficiaries) },
		{ "AffectAttached", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_affectAttached) },
		{ "AffectWoundedOnly", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_woundedOnly) },
		{ "NonStackable", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_nonStackable) },
		{ "AffectContained", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_affectContained) },
		{ "AffectUnderAttack", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_affectUnderAttack) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_filter) },
		{ "ContainerFilter", parseFilter, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_containerFilter) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_forbiddenStatus) },
		{ "HealFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_healFX) },
		{ "DisabledTypesToProcess", DisabledMaskType::parseFromINI, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_disabledTypesToProcess) },
		{ "SurveyDelayFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_surveyDelayFrames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PassiveAreaEffect::RA3PassiveAreaEffect( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3PassiveAreaEffectModuleData *d = getRA3PassiveAreaEffectModuleData();
	setWakeFrame(getObject(), UPDATE_SLEEP(d->m_radius < 0 || d->m_nonStackable ? toNextMapHeal() : HEAL_FRAMES));
}

//-------------------------------------------------------------------------------------------------
RA3PassiveAreaEffect::~RA3PassiveAreaEffect()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PassiveAreaEffect::update()
{
	const RA3PassiveAreaEffectModuleData *d = getRA3PassiveAreaEffectModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (R6.9 (4)) the whole map's and the non-stacking ones heal on the same frames, more rarely
	const Bool aligned = d->m_radius < 0 || d->m_nonStackable;
	// OpenCNC (rules 4, M-36; IDA round 39 B R39B-21 / R39B-33, E1 + E3: 763BA0 / 7A2080 / 74C640) a local one (not the whole
	// map's, not a non-stacking one) looks every SurveyDelayFrames (20; its own phase, not set again when it attaches: t22b-1
	// 983 0, 981 10, 982 5 (mod 20)), each time healing (HealingPercentPerSecond x the maximum + HealingPointsPerSecond) / 15
	// x that (the repair drone's 26.67 a pulse); AffectAttached only a parent within CloseEnoughRange (73B730).
	// GGC_RA3_PASSIVE_PULSE_OLD=1: every HEAL_FRAMES (5), as before
	const Bool pulseNew = !aligned && RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_PASSIVE_PULSE_OLD") && GGC_LOGIC_ENV("GGC_RA3_PASSIVE_PULSE_OLD")[0] == '1');
	const UnsignedInt local = pulseNew ? std::max<UnsignedInt>(d->m_surveyDelayFrames, 1) : HEAL_FRAMES;
	const UnsignedInt frames = aligned ? MAP_HEAL_FRAMES : local;
	const UpdateSleepTime again = UPDATE_SLEEP(aligned ? toNextMapHeal() : local);
	if (aligned && TheGameLogic->getFrame() % MAP_HEAL_FRAMES != 0)
		return again;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return again;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return again;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return again;
	const Bool fx = d->m_healFX && TheGameLogic->getFrame() % HEAL_FX_FRAMES < frames;
	if (d->m_nonStackable && s_healedNow.frame != TheGameLogic->getFrame())
	{
		s_healedNow.frame = TheGameLogic->getFrame();
		s_healedNow.healed.clear();
	}
	auto heal = [&](Object *target)
	{
		BodyModuleInterface *body = target->getBodyModule();
		if (body == nullptr || target->isEffectivelyDead() || body->getHealth() >= body->getMaxHealth())
			return;
		// (R6.10 (2)) not the ones under attack (hurt in the last 3 s)
		if (!d->m_affectUnderAttack)
		{
			const UnsignedInt *hurt = body->getLastDamageTimestamp();
			const UnsignedInt now = TheGameLogic->getFrame();
			if (hurt && now >= *hurt && now - *hurt < UNDER_ATTACK_FRAMES)
				return;
		}
		// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) HealingPercentPerSecond as the data holds it;
		// GGC_RA3_RAWPCT_HEALPCT_OLD=1: the percent read back, as before
		const Bool rawPct = d->m_ra3PercentRaw >= 0.0f && RA3Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RA3_RAWPCT_HEALPCT_OLD") && GGC_LOGIC_ENV("GGC_RA3_RAWPCT_HEALPCT_OLD")[0] == '1');
		const Real amount = (d->m_pointsPerSecond + (rawPct ? d->m_ra3PercentRaw : d->m_percentPerSecond) * body->getMaxHealth()) * (Real)frames / (Real)LOGICFRAMES_PER_SECOND;
		if (amount <= 0)
			return;
		if (d->m_nonStackable && !s_healedNow.healed.insert(std::make_pair(target->getID(), (const void *)d)).second)
			return;
		target->attemptHealing(amount, obj);
		if (fx)
			SageFXList::doFXObj(d->m_healFX, target);
	};
	// (R6.9 (4)) the whole map: its player's (not the neutral one's) and his allies' that the filter takes, also inside
	// what the container filter takes
	if (d->m_radius < 0)
	{
		const Player *owner = obj->getControllingPlayer();
		if (!owner || !owner->isPlayableSide())
			return again;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o == obj || o->isEffectivelyDead() || (d->m_filter.isSet() && !d->m_filter.matches(o, obj)))
				continue;
			if (const Object *in = o->getContainedBy())
				if (!d->m_affectContained || (d->m_containerFilter.isSet() && !d->m_containerFilter.matches(in, obj)))
					continue;
			const BodyModuleInterface *body = o->getBodyModule();
			if (d->m_woundedOnly && (body == nullptr || body->getHealth() >= body->getMaxHealth()))
				continue;
			heal(o);
		}
		return again;
	}
	// the one it is attached to (a repair drone on its vehicle)
	if (d->m_affectAttached)
		if (const RA3AttachUpdate *attach = RA3AttachUpdate::of(obj))
			if (Object *parent = TheGameLogic->findObjectByID(attach->getParentID()))
				if (!pulseNew || attach->ra3CloseToParent())
					heal(parent);
	// the ones around it, the nearest first
	if (d->m_radius > 0)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D, nullptr,
		                                                                          ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		UnsignedInt count = 0;
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || (d->m_filter.isSet() && !d->m_filter.matches(o, obj)))
				continue;
			const BodyModuleInterface *body = o->getBodyModule();
			if (d->m_woundedOnly && (body == nullptr || body->getHealth() >= body->getMaxHealth()))
				continue;
			heal(o);
			if (d->m_maxBeneficiaries > 0 && ++count >= d->m_maxBeneficiaries)
				break;
		}
	}
	return again;
}

//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffect::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffect::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffect::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
