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


// RA3ShieldSphereUpdate.cpp -- the Athena cannon's shield (RA3ShieldSphereUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"


#include "Common/NameKeyGenerator.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <cmath>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
/// the objects whose shield is up, in the order they went up
std::vector<ObjectID> s_up;

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real distance2D(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_specialPowerTemplate) },
		{ "RadiusMin", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_radiusMin) },
		{ "RadiusMax", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_radiusMax) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_duration) },
		{ "MaxDamage", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_maxDamage) },
		{ "NotAbsorbed", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_notAbsorbed) },
		{ "Status", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_status) },
		{ "ModelCondition", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_modelConditions) },
		{ "ShieldBone", INI::parseAsciiString, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_shieldBone) },
		{ "ShieldSize", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_shieldSize) },
		{ "AlliesPass", INI::parseBool, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_alliesPass) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_filter) },
		{ "InsideFilter", parseFilter, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_insideFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ShieldSphereUpdate::RA3ShieldSphereUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_started(0), m_until(0), m_absorbed(0.0f)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ShieldSphereUpdate::~RA3ShieldSphereUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Real RA3ShieldSphereUpdate::getRadius() const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	if (m_until == 0)
		return 0.0f;
	// (V4, step 4) RadiusMax when it goes up, shrinking to RadiusMin over its Duration: the original's test2 (f8058 up:
	// the dome at its largest at once, at f8200, 9.4 s of 20, about 0.62 of it; the satellite beam with it, thick to
	// thin). Before: RadiusMin to RadiusMax in the first second, then the largest
	const Real span = (Real)(m_until > m_started ? m_until - m_started : 1);
	const Real gone = std::min((Real)(TheGameLogic->getFrame() - m_started) / span, 1.0f);
	return d->m_radiusMax - (d->m_radiusMax - d->m_radiusMin) * gone;
}

//-------------------------------------------------------------------------------------------------
Real RA3ShieldSphereUpdate::getDrawnSize() const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const Real radius = getRadius();
	return radius > 0.0f && d->m_radiusMax > 0.0f ? d->m_shieldSize * radius / d->m_radiusMax : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** Its statuses on or off: Red Alert 3's (RA3WeaponStatuses), and the engine's of that name; (R10.18, the user's issue 24)
	* its ModelCondition with them (the Athena's animation state for it shows its dome, ATHENASHIELD) */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::setStatus(Bool on)
{
	Object *obj = getObject();
	for (const AsciiString &st : getRA3ShieldSphereUpdateModuleData()->m_status)
	{
		if (RA3WeaponStatuses::statusIndex(st.str()) >= 0)
			RA3WeaponStatuses::set(obj, st.str(), on);
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(st.str());
		if (RA3WeaponStatuses::mirrorsToEngine(bit))
			obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), on);
	}
	for (const AsciiString &mc : getRA3ShieldSphereUpdateModuleData()->m_modelConditions)
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(mc.str());
		if (bit < 0)
			continue;
		if (on)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		else
			obj->clearModelConditionState((ModelConditionFlagType)bit);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::down()
{
	if (m_until == 0)
		return;
	m_until = 0;
	setStatus(FALSE);
	const ObjectID id = getObject()->getID();
	s_up.erase(std::remove(s_up.begin(), s_up.end(), id), s_up.end());
}

//-------------------------------------------------------------------------------------------------
/** Its special power (the ActivateModuleSpecialPower's): up for Duration */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead() || m_until != 0)
		return FALSE;
	m_started = TheGameLogic->getFrame();
	m_until = m_started + std::max<UnsignedInt>(d->m_duration, 1);
	m_absorbed = 0.0f;
	setStatus(TRUE);
	// (V3 of the comparison with the original) the shield's order replaces what the Athena was doing: an attack stops (the
	// original's test2: one beam at the ground, none once the shield was up; ours fired 7 more, one every 110 frames).
	// GGC_RA3_SHIELDFIRE=1: as before
	const Bool shieldFire = GGC_LOGIC_ENV("GGC_RA3_SHIELDFIRE") && GGC_LOGIC_ENV("GGC_RA3_SHIELDFIRE")[0] == '1';
	if (AIUpdateInterface *ai = obj->getAI())
		if (!shieldFire && ai->isAttacking())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	s_up.push_back(obj->getID());
	setWakeFrame(obj, UPDATE_SLEEP(m_until - m_started));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ShieldSphereUpdate::update()
{
	if (m_until == 0)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (getObject()->isEffectivelyDead() || now >= m_until)
	{
		down();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(m_until - now);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::onDelete()
{
	down();
	SpecialPowerUpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
/** Whether this shield takes that damage: the victim inside it and one Filter takes; the source outside (or one
	* InsideFilter takes); not a damage type it lets through, nor (AlliesPass) an ally's shot */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::takes(const Object *victim, const DamageInfo *damage) const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const Object *obj = getObject();
	if (m_until == 0 || obj->isEffectivelyDead())
		return FALSE;
	const Real radius = getRadius();
	if (distance2D(victim, obj) > radius)
		return FALSE;
	if (d->m_filter.isSet() && !d->m_filter.matches(victim, obj))
		return FALSE;
	const DamageType type = damage->in.m_damageType;
	if (type >= 0 && type < DAMAGE_NUM_TYPES)
	{
		const char *name = DamageTypeFlags::getBitNames()[type];
		for (const AsciiString &n : d->m_notAbsorbed)
			if (name && n.compareNoCase(name) == 0)
				return FALSE;
	}
	const Object *source = TheGameLogic->findObjectByID(damage->in.m_sourceID);
	if (!source || source == victim)
		return FALSE;
	if (d->m_alliesPass && obj->getRelationship(source) == ALLIES)
		return FALSE;
	if (distance2D(source, obj) <= radius && !(d->m_insideFilter.isSet() && d->m_insideFilter.matches(source, obj)))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::absorbs(const Object *victim, const DamageInfo *damage)
{
	if (s_up.empty() || !victim || !damage || damage->in.m_damageType == DAMAGE_UNRESISTABLE || damage->in.m_amount <= 0.0f)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3ShieldSphereUpdate");
	for (size_t i = 0; i < s_up.size(); ++i)
	{
		Object *owner = TheGameLogic->findObjectByID(s_up[i]);
		RA3ShieldSphereUpdate *shield = owner ? static_cast<RA3ShieldSphereUpdate *>(owner->findUpdateModule(key)) : nullptr;
		if (!shield || !shield->takes(victim, damage))
			continue;
		shield->m_absorbed += damage->in.m_amount;
		const Real maxDamage = shield->getRA3ShieldSphereUpdateModuleData()->m_maxDamage;
		if (maxDamage > 0.0f && shield->m_absorbed >= maxDamage)
			shield->down();
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: since when, till when, what it has taken */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_started );
	xfer->xferUnsignedInt( &m_until );
	xfer->xferReal( &m_absorbed );
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
	const ObjectID id = getObject()->getID();
	if (m_until != 0 && std::find(s_up.begin(), s_up.end(), id) == s_up.end())
		s_up.push_back(id);
}
