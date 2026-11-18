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

// RA3AttributeModifierPool.cpp -- see RA3AttributeModifierPool.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3AttributeModifierPool.h"

#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameClient/FXList.h"
#include "Common/Upgrade.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "Common/GlobalData.h"	// (P-B PF-08, GEOM_SCALE)
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

namespace
{

/// the modifiers read so far, by name ("#XXXXXXXX": by hash); kept to the end (the pools point at them)
const Sage::AttributeModifierData *findModifier(const AsciiString &name)
{
	static std::map<std::string, Sage::AttributeModifierData> s_read;
	static std::set<std::string> s_missing;
	const std::string key = name.str();
	std::map<std::string, Sage::AttributeModifierData>::const_iterator it = s_read.find(key);
	if (it != s_read.end())
		return &it->second;
	if (s_missing.count(key) || !TheSageAssetManager)
		return nullptr;
	const Sage::Asset *a = key.size() == 9 && key[0] == '#'
		? TheSageAssetManager->find(Sage::hash("AttributeModifier"), (UnsignedInt)strtoul(key.c_str() + 1, nullptr, 16))
		: TheSageAssetManager->find("AttributeModifier", key.c_str());
	Sage::AttributeModifierData d;
	if (!a || !Sage::readAttributeModifier(*a, d))
	{
		s_missing.insert(key);
		DEBUG_LOG(("RA3AttributeModifierPool: no AttributeModifier %s", key.c_str()));
		return nullptr;
	}
	return &(s_read[key] = d);
}

UnsignedInt framesOf(Real seconds)
{
	const Int f = (Int)ceilf(seconds * LOGICFRAMES_PER_SECOND - 0.001f);
	return f > 0 ? (UnsignedInt)f : 1u;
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
/** "<level> <name>" */
void RA3AttributeModifierPoolModuleData::parseLevelThing(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	LevelThing t;
	t.level = INI::scanInt(ini->getNextToken());
	t.name = ini->getNextToken();
	static_cast<std::vector<LevelThing> *>(store)->push_back(t);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierPool::RA3AttributeModifierPool( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_healthMult(1.0f), m_visionMult(1.0f), m_shroudMult(1.0f), m_speedMult(1.0f)
{
	getObject()->setRA3AttributeModifierPool(this);
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierPool::~RA3AttributeModifierPool()
{
	if (getObject() && getObject()->getRA3AttributeModifierPool() == this)
		getObject()->setRA3AttributeModifierPool(nullptr);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierPool *RA3AttributeModifierPool::of(const Object *obj)
{
	return obj ? obj->getRA3AttributeModifierPool() : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttributeModifierPool::add(const AsciiString &name)
{
	const Sage::AttributeModifierData *d = findModifier(name);
	if (!d)
		return FALSE;
	const UnsignedInt until = d->duration > 0 ? TheGameLogic->getFrame() + framesOf(d->duration) : 0;
	UnsignedInt have = 0;
	Active *soonest = nullptr;
	for (Active &a : m_active)
		if (a.name == name)
		{
			++have;
			if (!soonest || (a.until != 0 && (soonest->until == 0 || a.until < soonest->until)))
				soonest = &a;
		}
	if (have >= (d->stackingLimit > 0 ? d->stackingLimit : 1u))
	{
		// as many as it may have: the one that ends first lasts as long as the new one would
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
			playFX(d->startFX);
	}
	apply();
	setWakeFrame(getObject(), nextWake());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::remove(const AsciiString &name)
{
	const Sage::AttributeModifierData *ended = nullptr;
	for (size_t i = 0; i < m_active.size();)
		if (m_active[i].name == name)
		{
			ended = m_active[i].data;
			m_active.erase(m_active.begin() + i);
		}
		else
			++i;
	if (ended)
		playFX(ended->endFX);
	apply();
	setWakeFrame(getObject(), nextWake());
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::playFX(const Sage::Asset *fx) const
{
	const Object *obj = getObject();
	if (fx && obj && TheRA3FXListPlayer)
		TheRA3FXListPlayer(fx->instanceId, obj->getPosition(), obj->getTransformMatrix(), obj, nullptr);
}

//-------------------------------------------------------------------------------------------------
const Sage::Asset *RA3AttributeModifierPool::shaderOverride() const
{
	// (IDA round 8, 8.7.2) the highest Priority (unsigned); of equal ones the later
	const Sage::Asset *best = nullptr;
	UnsignedInt bestPriority = 0;
	for (const Active &a : m_active)
	{
		const Sage::Asset *s = a.data ? a.data->shader : nullptr;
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
Real RA3AttributeModifierPool::multiplier(Int attribute) const
{
	Real m = 1.0f;
	for (const Active &a : m_active)
		for (const Sage::AttributeModifierData::Modifier &mod : a.data->modifiers)
			if (mod.type == attribute)
				m *= mod.value;
	if (attribute == DAMAGE_MULT && TheGameLogic->getFrame() < m_damageScaleUntil)
		m *= m_damageScale;
	return m;
}

//-------------------------------------------------------------------------------------------------
Real RA3AttributeModifierPool::modifierValue(const AsciiString &name, Int attribute)
{
	const Sage::AttributeModifierData *d = findModifier(name);
	Real m = 1.0f;
	if (d)
		for (const Sage::AttributeModifierData::Modifier &mod : d->modifiers)
			if (mod.type == attribute)
				m *= mod.value;
	return m;
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::scaleDamageFor(Real scale, UnsignedInt frames)
{
	m_damageScale = scale;
	m_damageScaleUntil = TheGameLogic->getFrame() + frames;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttributeModifierPool::has(Int attribute) const
{
	for (const Active &a : m_active)
		for (const Sage::AttributeModifierData::Modifier &mod : a.data->modifiers)
			if (mod.type == attribute)
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3AttributeModifierPool::describe() const
{
	AsciiString s;
	for (const Active &a : m_active)
	{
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
/** (R5.7) A level brings its modifiers on top of those of the levels below; going down takes the higher levels'
	away. Its upgrades are given once (an object keeps its upgrades). */
void RA3AttributeModifierPool::onVeterancyLevelChanged(Int newLevel)
{
	const RA3AttributeModifierPoolModuleData *d = getRA3AttributeModifierPoolModuleData();
	for (const RA3AttributeModifierPoolModuleData::LevelThing &m : d->m_levelModifiers)
	{
		Bool have = FALSE;
		for (const Active &a : m_active)
			have |= a.name == m.name;
		if (m.level <= newLevel && !have)
			add(m.name);
		else if (m.level > newLevel && have)
			remove(m.name);
	}
	Object *obj = getObject();
	for (const RA3AttributeModifierPoolModuleData::LevelThing &u : d->m_levelUpgrades)
		if (u.level <= newLevel)
			if (const UpgradeTemplate *t = TheUpgradeCenter->findUpgrade(u.name))
				if (!obj->hasUpgrade(t))
					obj->giveUpgrade(t);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttributeModifierPool::nextWake() const
{
	// (while a SPEED one lasts: every frame, for the locomotor the object uses now)
	if (m_speedMult != 1.0f || has(SPEED))
		return UPDATE_SLEEP_NONE;
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt next = 0;
	for (const Active &a : m_active)
		if (a.until && (next == 0 || a.until < next))
			next = a.until;
	for (const Dot &d : m_dots)
		if (next == 0 || d.next < next)
			next = d.next;
	if (next == 0)
		return UPDATE_SLEEP_FOREVER;
	return next > now ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttributeModifierPool::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool changed = FALSE;
	for (size_t i = 0; i < m_active.size();)
		if (m_active[i].until && m_active[i].until <= now)
		{
			// (R10.15) the last of its name: its EndFX
			const Active ended = m_active[i];
			m_active.erase(m_active.begin() + i);
			changed = TRUE;
			Bool more = FALSE;
			for (const Active &a : m_active)
				more = more || a.name == ended.name;
			if (!more && ended.data)
				playFX(ended.data->endFX);
		}
		else
			++i;
	if (changed || m_speedMult != 1.0f || has(SPEED))
		apply();
	// (R6.7) damage over time: each when it is due; over when its time is up, or the object was healed since the last
	Object *obj = getObject();
	for (size_t i = 0; i < m_dots.size() && !obj->isEffectivelyDead();)
	{
		Dot &d = m_dots[i];
		const BodyModuleInterface *body = obj->getBodyModule();
		const Real health = body ? body->getHealth() : 0.0f;
		if ((d.until && now >= d.until) || (d.removeIfHealed && health > d.health))
		{
			m_dots.erase(m_dots.begin() + i);
			continue;
		}
		if (now >= d.next)
		{
			DamageInfo info;
			info.in.m_damageType = (DamageType)d.damageType;
			info.in.m_deathType = (DeathType)d.deathType;
			info.in.m_sourceID = d.source;
			const Object *source = TheGameLogic->findObjectByID(d.source);
			info.in.m_sourcePlayerMask = source && source->getControllingPlayer() ? source->getControllingPlayer()->getPlayerMask() : 0;
			info.in.m_amount = d.damage;
			obj->attemptDamage(&info);
			// GGC_RA3_DAMAGE=1: each in the log too
			static const bool log = getenv("GGC_RA3_DAMAGE") && getenv("GGC_RA3_DAMAGE")[0] == '1';
			if (log)
				fprintf(stderr, "[ra3damage] frame %u DOT on %s %u: %.2f, dealt %.2f\n", now, obj->getTemplate()->getName().str(),
				        (unsigned)obj->getID(), d.damage, info.out.m_actualDamageDealt);
			d.next = now + d.interval;
			d.health = obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f;
		}
		++i;
	}
	if (obj->isEffectivelyDead())
		m_dots.clear();
	return nextWake();
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::addDamageOverTime(Real damage, UnsignedInt interval, UnsignedInt frames, ObjectID sourceID,
	Int damageType, Int deathType, Bool removeIfHealed)
{
	Dot d;
	d.damage = damage;
	d.interval = interval ? interval : 1;
	d.next = TheGameLogic->getFrame();
	d.until = frames ? TheGameLogic->getFrame() + frames : 0;
	d.source = sourceID;
	d.damageType = damageType;
	d.deathType = deathType;
	d.removeIfHealed = removeIfHealed;
	d.health = getObject()->getBodyModule() ? getObject()->getBodyModule()->getHealth() : 0.0f;
	m_dots.push_back(d);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::apply()
{
	Object *obj = getObject();

	// statuses: those the engine has (by name)
	ObjectStatusMaskType want;
	for (const Active &a : m_active)
		for (size_t w = 0; w < a.data->statusToSet.size(); ++w)
			for (Int b = 0; b < 32; ++b)
				if (a.data->statusToSet[w] >> b & 1)
					if (const char *name = Sage::enumName(Sage::ObjectStatusNames, (Int)(w * 32 + b)))
					{
						const Int bit = ObjectStatusMaskType::getSingleBitFromName(name);
						if (RA3WeaponStatuses::mirrorsToEngine(bit))
							want.set(bit);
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
	// (R5.9 (4)) and all of them as Red Alert 3's (RA3WeaponStatuses: for its weapons, and what checks a status)
	UnsignedInt ra3Want[8] = {};
	for (const Active &a : m_active)
		for (size_t w = 0; w < a.data->statusToSet.size() && w < 8; ++w)
			ra3Want[w] |= a.data->statusToSet[w];
	for (Int w = 0; w < 8; ++w)
		if (ra3Want[w] != m_ra3StatusSet[w])
			for (Int b = 0; b < 32; ++b)
			{
				const Bool on = (ra3Want[w] >> b & 1) != 0, mine = (m_ra3StatusSet[w] >> b & 1) != 0;
				if (on != mine)
					if (const char *name = Sage::enumName(Sage::ObjectStatusNames, w * 32 + b))
						RA3WeaponStatuses::set(obj, name, on);
			}
	for (Int w = 0; w < 8; ++w)
		m_ra3StatusSet[w] = ra3Want[w];

	// model conditions (for the eye): those the engine has
	ModelConditionFlags conditions;
	for (const Active &a : m_active)
		for (size_t w = 0; w < a.data->modelConditionsSet.size(); ++w)
			for (Int b = 0; b < 32; ++b)
				if (a.data->modelConditionsSet[w] >> b & 1)
					if (const char *name = Sage::enumName(Sage::ModelConditionNames, (Int)(w * 32 + b)))
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(name);
						if (bit >= 0)
							conditions.set(bit);
					}
	for (Int i = 0; i < MODELCONDITION_COUNT; ++i)
	{
		const Bool on = conditions.test(i), mine = m_conditionsSet.test(i);
		if (on && !mine)
			obj->setModelConditionState((ModelConditionFlagType)i);
		else if (!on && mine)
			obj->clearModelConditionState((ModelConditionFlagType)i);
	}
	m_conditionsSet = conditions;

	// armor set conditions (ArmorSetType; 0 is INVALID): those the engine has
	ArmorSetFlags armor;
	for (const Active &a : m_active)
		if (a.data->armorSetType > 0)
			if (const char *name = Sage::enumName(Sage::ArmorSetNames, a.data->armorSetType))
			{
				const Int bit = ArmorSetFlags::getSingleBitFromName(name);
				if (bit >= 0)
					armor.set(bit);
			}
	if (BodyModuleInterface *body = obj->getBodyModule())
		for (Int i = 0; i < ARMORSET_COUNT; ++i)
		{
			const Bool on = armor.test(i), mine = m_armorSetsSet.test(i);
			if (on && !mine)
				body->setArmorSetFlag((ArmorSetType)i);
			else if (!on && mine)
				body->clearArmorSetFlag((ArmorSetType)i);
		}
	m_armorSetsSet = armor;

	// full health, vision, shroud clearing: in proportion
	const Real health = multiplier(HEALTH_MULT);
	if (health != m_healthMult && health > 0.0f)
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

	// top speed (no less than 1%: speeds are divided by)
	Real speed = multiplier(SPEED);
	speed = speed < 0.01f ? 0.01f : speed;
	if (AIUpdateInterface *ai = obj->getAI())
		if (Locomotor *loco = ai->getCurLocomotor())
			loco->setSpeedMultiplier(speed);
	m_speedMult = speed;

	// OpenCNC (P-B PF-08, GEOM_SCALE; IDA round 33 R33-11 3 (3) / R33-15 (4), r33_results_C.md section 2.3, E1 + E2: 4E5C10 / 4ECC60 ->
	// 6DE100(obj, 0x21) -> 6FCD60 -> 989690: each shape's +36 = the product of its COLLISION_GEOMETRY_SIZE_MULT modifiers, then
	// 987FE0) the object's geometry is its template's with every shape's offset, radii and height times that (the bounding
	// circle and sphere made again: the Cryocopter's shrink ray halves them), in a Red Alert 3 game of rules 4;
	// GGC_RA3_GEOM_SCALE_OLD=1: the geometry stays (drawn that size only, RA3ModelDraw), as before. STAND-IN: the scale's
	// other writers and what the geometry's height changes (989760) are not mapped (the template's geometry is taken)
	const Bool geomScaleOld = GGC_LOGIC_ENV("GGC_RA3_GEOM_SCALE_OLD") && GGC_LOGIC_ENV("GGC_RA3_GEOM_SCALE_OLD")[0] == '1';
	if (TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !geomScaleOld)
	{
		Real g = multiplier(COLLISION_GEOMETRY_SIZE_MULT);
		if (g <= 0.0f)
			g = 1.0f;
		if (g != m_geomMult)
		{
			obj->setGeometryInfo(obj->getTemplate()->getTemplateGeometryInfo().scaledRA3(g));
			m_geomMult = g;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R5.10) the damage scale for a while (scaleDamageFor) */
//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 4;	// (P-B PF-08: 4, the geometry's scale)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_active.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_active.clear();
	for (UnsignedShort i = 0; i < count; ++i)
	{
		Active a;
		if (xfer->getXferMode() != XFER_LOAD)
			a = m_active[i];
		xfer->xferAsciiString( &a.name );
		xfer->xferUnsignedInt( &a.until );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			a.data = findModifier(a.name);
			if (a.data)
				m_active.push_back(a);
		}
	}
	xfer->xferReal( &m_healthMult );
	xfer->xferReal( &m_visionMult );
	xfer->xferReal( &m_shroudMult );
	if (version >= 2)
	{
		xfer->xferReal( &m_damageScale );
		xfer->xferUnsignedInt( &m_damageScaleUntil );
	}
	// (R6.7) the damage over time
	if (version >= 3)
	{
		UnsignedShort dots = (UnsignedShort)m_dots.size();
		xfer->xferUnsignedShort( &dots );
		if (xfer->getXferMode() == XFER_LOAD)
			m_dots.resize(dots);
		for (Dot &d : m_dots)
		{
			xfer->xferReal( &d.damage );
			xfer->xferUnsignedInt( &d.interval );
			xfer->xferUnsignedInt( &d.next );
			xfer->xferUnsignedInt( &d.until );
			xfer->xferObjectID( &d.source );
			xfer->xferInt( &d.damageType );
			xfer->xferInt( &d.deathType );
			xfer->xferBool( &d.removeIfHealed );
			xfer->xferReal( &d.health );
		}
	}
	// (P-B PF-08, GEOM_SCALE) the geometry's scale (the geometry itself is the object's, saved with it)
	if (version >= 4)
		xfer->xferReal( &m_geomMult );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierPool::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
