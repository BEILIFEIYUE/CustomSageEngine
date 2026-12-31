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

// RA3SlowDeathBehavior.cpp -- 1:1 module for SlowDeath.xsd

#include "PreRTS.h"
#include "Common/SageGame.h"
#define DEFINE_SLOWDEATHPHASE_NAMES

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3SlowDeathBehavior.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"

namespace
{
const Real BEGIN_MIDPOINT_RATIO = 0.35f;
const Real END_MIDPOINT_RATIO = 0.65f;
const Real LANDED_HEIGHT = 0.0001f;	// (7C4E40)

Bool isNew(const char *old) { return RA3ObjectExtension::isNew(old); }
Bool landsAtRest() { return isNew(CSE_LOGIC_ENV("CSE_RA3_FLUNG_LAND_OLD")); }
Bool fadesWhenAwake() { return isNew(CSE_LOGIC_ENV("CSE_RA3_FADE_WAKE_OLD")); }
/// CSE_RA3_DEATH_STEPS_OLD=1: all sounds of a phase, the height over the water where it is thrown, the fade's time whatever the detail
Bool stepsOf112() { return isNew(CSE_LOGIC_ENV("CSE_RA3_DEATH_STEPS_OLD")); }

/// (7DF6D0, 6FC130, 5C6500, E1) over the ground, the sea's bed too, or over its bridge
Real heightOverGround(const Object *obj)
{
	const Coord3D *at = obj->getPosition();
	return at->z - TheTerrainLogic->getLayerHeight(at->x, at->y, obj->getLayer());
}

void parseRA3SlowDeathFX(INI *ini, void *instance, void *, const void *)
{
	RA3SlowDeathBehaviorModuleData *self = static_cast<RA3SlowDeathBehaviorModuleData *>(instance);
	const SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char *token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		const SageFXList *fxl = TheSageFXListStore->findFXList(token);
		self->m_fx[sdphase].push_back(fxl);
		if (fxl)
			self->m_maskOfLoadedEffects |= RA3SlowDeathBehaviorModuleData::HAS_FX;
	}
}

void parseRA3SlowDeathOCL(INI *ini, void *instance, void *, const void *)
{
	RA3SlowDeathBehaviorModuleData *self = static_cast<RA3SlowDeathBehaviorModuleData *>(instance);
	const SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char *token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		const RA3ObjectCreationList *ocl = TheRA3ObjectCreationListStore ? TheRA3ObjectCreationListStore->findObjectCreationList(token) : nullptr;
		self->m_ocls[sdphase].push_back(ocl);
		if (ocl)
			self->m_maskOfLoadedEffects |= RA3SlowDeathBehaviorModuleData::HAS_OCL;
	}
}

void parseRA3SlowDeathWeapon(INI *ini, void *instance, void *, const void *)
{
	RA3SlowDeathBehaviorModuleData *self = static_cast<RA3SlowDeathBehaviorModuleData *>(instance);
	const SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char *token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		const WeaponTemplate *wt = TheWeaponStore->findWeaponTemplate(token);
		self->m_weapons[sdphase].push_back(wt);
		if (wt)
			self->m_maskOfLoadedEffects |= RA3SlowDeathBehaviorModuleData::HAS_WEAPON;
	}
}

void parseRA3SlowDeathSound(INI *ini, void *instance, void *, const void *)
{
	RA3SlowDeathBehaviorModuleData *self = static_cast<RA3SlowDeathBehaviorModuleData *>(instance);
	const SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char *token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
		self->m_sounds[sdphase].push_back(AsciiString(token));
}

/// (7C4790's, E1) its angle, its pitch, its size: by chance in that order
void calcRandomForce(Real minMag, Real maxMag, Real minPitch, Real maxPitch, Coord3D &force)
{
	const Real angle = GameLogicRandomValueReal(-PI, PI);
	const Real pitch = GameLogicRandomValueReal(minPitch, maxPitch);
	const Real mag = GameLogicRandomValueReal(minMag, maxMag);

	Matrix3D mtx(1);
	mtx.Scale(mag);
	mtx.Rotate_Z(angle);
	mtx.Rotate_Y(-pitch);

	const Vector3 v = mtx.Get_X_Vector();
	force.x = v.X;
	force.y = v.Y;
	force.z = v.Z;
}

Bool ra3SlowDeathTruncOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOWDEATH_TRUNC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3SinkRateOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOWDEATH_SINKRATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
RA3SlowDeathBehaviorModuleData::RA3SlowDeathBehaviorModuleData()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SinkRate",                        INI::parseVelocityReal,          nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_sinkRate) },
		{ "ProbabilityModifier",             INI::parseInt,                   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_probabilityModifier) },
		{ "ModifierBonusPerOverkillPercent", INI::parsePercentToReal,         nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_modifierBonusPerOverkillPercent) },
		{ "SinkDelay",                       INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_sinkDelay) },
		{ "SinkDelayVariance",               INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_sinkDelayVariance) },
		{ "DestructionDelay",                INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_destructionDelay) },
		{ "DestructionDelayVariance",        INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_destructionDelayVariance) },
		{ "DestructionAltitude",             INI::parseReal,                  nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_destructionAltitude) },
		{ "FX",                              parseRA3SlowDeathFX,             nullptr, 0 },
		{ "OCL",                             parseRA3SlowDeathOCL,            nullptr, 0 },
		{ "Weapon",                          parseRA3SlowDeathWeapon,         nullptr, 0 },
		{ "FlingForce",                      INI::parseReal,                  nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_flingForce) },
		{ "FlingForceVariance",              INI::parseReal,                  nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_flingForceVariance) },
		{ "FlingPitch",                      INI::parseAngleReal,             nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_flingPitch) },
		{ "FlingPitchVariance",              INI::parseAngleReal,             nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_flingPitchVariance) },
		{ "DeathFlags",                      ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_deathFlags) },
		{ "RA3DeathFlags",                   ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_deathFlags) },
		{ "Sound",                           parseRA3SlowDeathSound,          nullptr, 0 },
		{ "RA3Sound",                        parseRA3SlowDeathSound,          nullptr, 0 },
		{ "Fade",                            INI::parseBool,                  nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fade) },
		{ "RA3Fade",                         INI::parseBool,                  nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fade) },
		{ "FadeTime",                        INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fadeTime) },
		{ "RA3FadeTime",                     INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fadeTime) },
		{ "FadeDelay",                       INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fadeDelay) },
		{ "RA3FadeDelay",                    INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fadeDelay) },
		{ "RA3SinkDelayR4",                  INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_sinkDelayR4) },
		{ "RA3DestructionDelayR4",           INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_destructionDelayR4) },
		{ "RA3FadeDelayR4",                  INI::parseDurationUnsignedInt,   nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_fadeDelayR4) },
		{ "RA3SinkRatePerFrame",             INI::parseReal,                  nullptr, offsetof(RA3SlowDeathBehaviorModuleData, m_sinkRatePerFrame) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	p.add(RA3DieMuxData::getFieldParse(), offsetof(RA3SlowDeathBehaviorModuleData, m_dieMuxData));
}

//-------------------------------------------------------------------------------------------------
RA3SlowDeathBehavior::RA3SlowDeathBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	if (getRA3SlowDeathBehaviorModuleData()->m_probabilityModifier < 1)
	{
		DEBUG_CRASH(("ProbabilityModifier must be >= 1."));
		throw INI_INVALID_DATA;
	}
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SlowDeathBehavior::~RA3SlowDeathBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/** (6E5070, E1) its own weight, and more by the whole points of the last hit that were too many, as a part of all its
	* health; at least 1 */
Int RA3SlowDeathBehavior::getProbabilityModifier(const DamageInfo *damageInfo) const
{
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	const Real all = getObject()->getBodyModule()->getMaxHealth();
	Int extra = 0;
	if (all > 0.0f && d->m_modifierBonusPerOverkillPercent != 0.0f)
	{
		const Int tooMany = (Int)(damageInfo->out.m_actualDamageDealt - damageInfo->out.m_actualDamageClipped);
		extra = (Int)((Real)tooMany / all * d->m_modifierBonusPerOverkillPercent);
	}
	return max(d->m_probabilityModifier + extra, 1);
}

//-------------------------------------------------------------------------------------------------
/** (7C4790, E1) once: its look, its shadow, the frames of its phases, the throw, when it wakes, the first phase.
	* DeathObjectStatusBits, ShadowWhenDead and DecayBeginTime have no data; the variances are 0 in all of it */
void RA3SlowDeathBehavior::beginSlowDeath(const DamageInfo *)
{
	if (isSlowDeathActivated())
		return;
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	Object *obj = getObject();
	Drawable *draw = obj->getDrawable();

	// (7C4790: it attacks no longer; DYING_WASATTACKING, which it has instead, no data asks for)
	const Int attacking = ModelConditionFlags::getSingleBitFromName("ATTACKING");
	if (attacking >= 0 && isNew(CSE_LOGIC_ENV("CSE_RA3_DEATH_ATTACKING_OLD")))
		obj->clearModelConditionState((ModelConditionFlagType)attacking);
	if (d->m_deathFlags.any())
		obj->setModelConditionFlags(d->m_deathFlags);
	const Bool sinkingMan = d->m_sinkRate && obj->isKindOf(KINDOF_INFANTRY);
	if (draw && (sinkingMan || isNew(CSE_LOGIC_ENV("CSE_RA3_DEATH_SHADOW_OLD"))))
		draw->setShadowsEnabled(false);
	if (draw && sinkingMan)
		draw->setTerrainDecalFadeTarget(0.0f, -0.2f);	// (ours: the selection ring goes too)

	const Real scale = TheGameLODManager->getSlowDeathScale();
	m_acceleratedTimeScale = 1.0f;
	if (scale == 0.0f && !d->hasNonLodEffects())
	{
		TheGameLogic->destroyObject(obj);
		return;
	}

	// frames from now, all of them
	const Bool cut = ra3SlowDeathTruncOn();
	UnsignedInt fadeDelay = cut && d->m_fadeDelayR4 != UINT_MAX ? d->m_fadeDelayR4 : d->m_fadeDelay;
	if (scale != 1.0f && stepsOf112())
		fadeDelay = scale * fadeDelay;
	if (obj->isKindOf(KINDOF_HULK) && TheGameLogic->getHulkMaxLifetimeOverride() != -1)
	{
		m_sinkFrame = 1;
		m_midpointFrame = LOGICFRAMES_PER_SECOND / 2 + 1;
		m_destructionFrame = LOGICFRAMES_PER_SECOND + 1;
	}
	else
	{
		const UnsignedInt toSink = cut && d->m_sinkDelayR4 != UINT_MAX ? d->m_sinkDelayR4 : d->m_sinkDelay;
		const UnsignedInt toEnd = cut && d->m_destructionDelayR4 != UINT_MAX ? d->m_destructionDelayR4 : d->m_destructionDelay;
		m_sinkFrame = scale * (toSink + GameLogicRandomValue(0, d->m_sinkDelayVariance));
		m_destructionFrame = scale * (toEnd + GameLogicRandomValue(0, d->m_destructionDelayVariance));
		m_midpointFrame = GameLogicRandomValue(BEGIN_MIDPOINT_RATIO * m_destructionFrame, END_MIDPOINT_RATIO * m_destructionFrame);
		m_acceleratedTimeScale = scale;
	}

	if (d->m_flingForce > 0.0f)
	{
		if (obj->isDisabledByType(DISABLED_HELD))
		{
			static const NameKeyType slaved = NAMEKEY("SlavedUpdate");
			if (SlavedUpdate *slave = static_cast<SlavedUpdate *>(obj->findUpdateModule(slaved)))
				slave->onSlaverDie(nullptr);
		}
		if (obj->getPhysics())
		{
			if ((stepsOf112() ? heightOverGround(obj) : obj->getHeightAboveTerrain()) < 1.0f)
			{
				Coord3D up = *obj->getPosition();
				up.z += 1.0f;
				obj->setPosition(&up);
			}
			Coord3D thrown;
			calcRandomForce(d->m_flingForce, d->m_flingForce + d->m_flingForceVariance,
				d->m_flingPitch, d->m_flingPitch + d->m_flingPitchVariance, thrown);
			RA3PhysicsBehavior::ra3Throw(obj, thrown);	// (771420)
			obj->setOrientation(DETMATH_atan2(thrown.y, thrown.x));
			if (draw)
				draw->setModelConditionState(MODELCONDITION_EXPLODED_FLAILING);
			m_flags |= (1 << FLUNG_INTO_AIR);
		}
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
	else
	{
		Int first = min((Int)m_sinkFrame, min((Int)m_destructionFrame, (Int)m_midpointFrame));
		if (d->m_fade && !fadesWhenAwake())
			first = min(first, (Int)fadeDelay);
		setWakeFrame(obj, UPDATE_SLEEP(first));
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	m_sinkFrame += now;
	m_midpointFrame += now;
	m_destructionFrame += now;
	m_fadeStart = now + fadeDelay;
	m_flags |= (1 << SLOW_DEATH_ACTIVATED);
	doPhaseStuff(SDPHASE_INITIAL);
}

//-------------------------------------------------------------------------------------------------
/// one of them by chance; no chance taken where there are none
template <class List> static Int anyOf(const List &list)
{
	return list.empty() ? -1 : GameLogicRandomValue(0, (Int)list.size() - 1);
}

//-------------------------------------------------------------------------------------------------
/** (6E51D0, 705220, 7A2A90, 6E5260, E1) a phase: one of its effects, one of its object lists, one of its weapons, one of its sounds ("NoSound" is
	* none) */
void RA3SlowDeathBehavior::doPhaseStuff(SlowDeathPhaseType sdphase)
{
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	Object *obj = getObject();
	if (d->m_maskOfLoadedEffects)
	{
		Int n = anyOf(d->m_fx[sdphase]);
		if (n >= 0)
			SageFXList::doFXObj(d->m_fx[sdphase][n], obj, nullptr);
		n = anyOf(d->m_ocls[sdphase]);
		if (n >= 0)
			RA3ObjectCreationList::create(d->m_ocls[sdphase][n], obj, nullptr);
		n = anyOf(d->m_weapons[sdphase]);
		if (n >= 0 && d->m_weapons[sdphase][n])
			TheWeaponStore->createAndFireTempWeapon(d->m_weapons[sdphase][n], obj, obj->getPosition());
	}
	const std::vector<AsciiString> &sounds = d->m_sounds[sdphase];
	const Int one = stepsOf112() ? anyOf(sounds) : -1;
	for (Int i = max(one, 0); i < (one >= 0 ? one + 1 : (Int)sounds.size()); ++i)
	{
		const AsciiString &name = sounds[i];
		if (one >= 0 && name.compareNoCase("NoSound") == 0)
			break;
		AudioEventRTS sound(name);
		if (sdphase == SDPHASE_FINAL)	// (it is gone by then)
			sound.setPosition(obj->getPosition());
		else
			sound.setObjectID(obj->getID());
		TheAudio->addAudioEvent(&sound);
	}
}

//-------------------------------------------------------------------------------------------------
#include "RA3SlowDeathBehaviorOld.inl"

//-------------------------------------------------------------------------------------------------
/** (7C4E40, E1) a thrown one: every phase waits, until it is down: at the ground, or nothing moves it any more */
void RA3SlowDeathBehavior::flungStep()
{
	Object *obj = getObject();
	++m_sinkFrame;
	++m_midpointFrame;
	++m_destructionFrame;
	Bool down = !obj->isAboveTerrain();
	if (landsAtRest())
	{
		++m_fadeStart;
		const RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(obj);
		down = obj->getHeightAboveTerrain() <= LANDED_HEIGHT || (physics && !physics->ra3MovesItself());
	}
	if (down)
	{
		obj->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_FLAILING),
			MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_BOUNCING));
		m_flags |= (1 << BOUNCED);
	}
	if (!landsAtRest())
		heldByTreeOld(obj, getRA3SlowDeathBehaviorModuleData());
}

//-------------------------------------------------------------------------------------------------
/** (7C4E40, E1) a frame of its sinking: held once nothing throws it and it is not in the air, SINKING, and lower by its rate */
void RA3SlowDeathBehavior::sinkStep()
{
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	Object *obj = getObject();
	if (isNew(CSE_LOGIC_ENV("CSE_RA3_SINK_STATUS_OLD")))
	{
		static const Int airborne = RA3WeaponStatuses::statusIndex("AIRBORNE_TARGET");
		const RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(obj);
		if (!obj->isDisabledByType(DISABLED_HELD) && !(physics && physics->ra3InFlight()) &&
		    !obj->isAirborneTarget() && !RA3WeaponStatuses::isOn(obj, airborne))
			obj->setDisabled(DISABLED_HELD);
		if (!RA3WeaponStatuses::isOn(obj, "SINKING"))
			RA3WeaponStatuses::set(obj, "SINKING", TRUE);
	}
	else
		obj->setDisabled(DISABLED_HELD);
	Coord3D lower = *obj->getPosition();
	lower.z -= (d->m_sinkRatePerFrame >= 0.0f && ra3SinkRateOn() ? d->m_sinkRatePerFrame : d->m_sinkRate) / m_acceleratedTimeScale;
	obj->setPosition(&lower);
}

//-------------------------------------------------------------------------------------------------
/** (7C4E40, E1) the drawable fades out over FadeTime, from the first look at it at or after its time */
void RA3SlowDeathBehavior::fadeStep(UnsignedInt now)
{
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	if (m_fadeStart == 0)
		m_fadeStart = now;
	if (now >= m_fadeStart && !(m_flags & (1 << FADING)) && fadesWhenAwake())
	{
		m_flags |= (1 << FADING);
		m_fadeStart = now;
	}
	Drawable *draw = getObject()->getDrawable();
	if (!draw)
		return;
	Real left = 1.0f;
	if (now >= m_fadeStart)
		left = d->m_fadeTime > 0 ? 1.0f - (Real)(now - m_fadeStart) / (Real)d->m_fadeTime : 0.0f;
	draw->setDrawableOpacity(left > 0.0f ? left : 0.0f);
}

//-------------------------------------------------------------------------------------------------
/** (7C4E40, E1) a frame of a slow death: the detail setting, a throw, the fade, the sinking, the middle, the end. HIT_GROUND,
	* its fourth phase, and DecayBeginTime have no data */
UpdateSleepTime RA3SlowDeathBehavior::update()
{
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	Object *obj = getObject();
	const Real scale = TheGameLODManager->getSlowDeathScale();
	if (scale != 1.0f && m_acceleratedTimeScale == 1.0f && !d->hasNonLodEffects())
	{
		if (scale == 0.0f)
		{
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_NONE;
		}
		m_acceleratedTimeScale = scale;
		for (UnsignedInt *frame : { &m_sinkFrame, &m_midpointFrame, &m_destructionFrame })
			*frame = (Real)*frame * scale;
		if (stepsOf112())		// (it too, 7C4E40)
			m_fadeStart = (Real)m_fadeStart * scale;
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	const Int thrown = m_flags & ((1 << FLUNG_INTO_AIR) | (1 << BOUNCED));
	if (thrown == (1 << FLUNG_INTO_AIR))
		flungStep();
	if (d->m_fade)
		fadeStep(now);
	if (d->m_sinkRate > 0.0f && now >= m_sinkFrame)
		sinkStep();
	if (now >= m_midpointFrame && !(m_flags & (1 << MIDPOINT_EXECUTED)))
	{
		doPhaseStuff(SDPHASE_MIDPOINT);
		m_flags |= (1 << MIDPOINT_EXECUTED);
	}
	if (now >= m_destructionFrame)
	{
		doPhaseStuff(SDPHASE_FINAL);
		TheGameLogic->destroyObject(obj);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (792F40, E1) the first of its slow deaths that hears of it: the AI is dead, nobody has it selected, and one of those that
	* apply begins, by chance and their weights. (7A8B70: 1.12 asks the one it drew whether it can begin; these always can) */
void RA3SlowDeathBehavior::onDie(const DamageInfo *damageInfo)
{
	if (!isDieApplicable(damageInfo))
		return;
	Object *obj = getObject();
	if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
	{
		if (ai->isAiInDeadState())
			return;
		ai->markAsDead();
	}
	TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);

	std::vector<std::pair<SlowDeathBehaviorInterface *, Int> > those;
	Int all = 0;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		SlowDeathBehaviorInterface *one = (*m)->getSlowDeathBehaviorInterface();
		if (!one || !one->isDieApplicable(damageInfo))
			continue;
		those.push_back({ one, one->getProbabilityModifier(damageInfo) });
		all += those.back().second;
	}
	Int drawn = GameLogicRandomValue(1, all);
	for (const auto &one : those)
	{
		drawn -= one.second;
		if (drawn <= 0)
		{
			one.first->beginSlowDeath(damageInfo);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/** (6E50F0, E1) version 2: when its fade begins, too */
void RA3SlowDeathBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_sinkFrame);
	xfer->xferUnsignedInt(&m_midpointFrame);
	xfer->xferUnsignedInt(&m_destructionFrame);
	xfer->xferReal(&m_acceleratedTimeScale);
	xfer->xferUnsignedInt(&m_flags);
	if (version >= 2)
		xfer->xferUnsignedInt(&m_fadeStart);
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
