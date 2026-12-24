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
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"

namespace
{
const Real BEGIN_MIDPOINT_RATIO = 0.35f;
const Real END_MIDPOINT_RATIO = 0.65f;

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
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOWDEATH_TRUNC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3SinkRateOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOWDEATH_SINKRATE_OLD");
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
Int RA3SlowDeathBehavior::getProbabilityModifier(const DamageInfo *damageInfo) const
{
	const Int overkillDamage = damageInfo->out.m_actualDamageDealt - damageInfo->out.m_actualDamageClipped;
	const Real overkillPercent = (float)overkillDamage / (float)getObject()->getBodyModule()->getMaxHealth();
	const Int overkillModifier = overkillPercent * getRA3SlowDeathBehaviorModuleData()->m_modifierBonusPerOverkillPercent;
	return max(getRA3SlowDeathBehaviorModuleData()->m_probabilityModifier + overkillModifier, 1);
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::beginSlowDeath(const DamageInfo *)
{
	if (isSlowDeathActivated())
		return;

	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	Object *obj = getObject();

	if (d->m_sinkRate && obj->isKindOf(KINDOF_INFANTRY))
	{
		if (Drawable *draw = obj->getDrawable())
		{
			draw->setShadowsEnabled(false);
			draw->setTerrainDecalFadeTarget(0.0f, -0.2f);
		}
	}

	const Real timeScale = TheGameLODManager->getSlowDeathScale();
	m_acceleratedTimeScale = 1.0f;

	if (timeScale == 0.0f && !d->hasNonLodEffects())
	{
		TheGameLogic->destroyObject(obj);
		return;
	}

	if (obj->isKindOf(KINDOF_HULK) && TheGameLogic->getHulkMaxLifetimeOverride() != -1)
	{
		m_sinkFrame = 1;
		m_midpointFrame = (LOGICFRAMES_PER_SECOND / 2) + 1;
		m_destructionFrame = LOGICFRAMES_PER_SECOND + 1;
		m_acceleratedTimeScale = 1.0f;
	}
	else
	{
		const Bool ra3Trunc = ra3SlowDeathTruncOn();
		const UnsignedInt sinkDelay = ra3Trunc && d->m_sinkDelayR4 != UINT_MAX ? d->m_sinkDelayR4 : d->m_sinkDelay;
		const UnsignedInt destructionDelay = ra3Trunc && d->m_destructionDelayR4 != UINT_MAX ? d->m_destructionDelayR4 : d->m_destructionDelay;
		m_sinkFrame = timeScale * (sinkDelay + GameLogicRandomValue(0, d->m_sinkDelayVariance));
		m_destructionFrame = timeScale * (destructionDelay + GameLogicRandomValue(0, d->m_destructionDelayVariance));
		m_midpointFrame = GameLogicRandomValue(BEGIN_MIDPOINT_RATIO * m_destructionFrame, END_MIDPOINT_RATIO * m_destructionFrame);
		m_acceleratedTimeScale = timeScale;
	}

	const UnsignedInt fadeDelay = d->m_fadeDelayR4 != UINT_MAX && ra3SlowDeathTruncOn() ? d->m_fadeDelayR4 : d->m_fadeDelay;
	const UnsignedInt now = TheGameLogic->getFrame();

	if (d->m_flingForce > 0.0f)
	{
		if (obj->isDisabledByType(DISABLED_HELD))
		{
			static NameKeyType key_SlavedUpdate = NAMEKEY("SlavedUpdate");
			if (SlavedUpdate *slave = static_cast<SlavedUpdate *>(obj->findUpdateModule(key_SlavedUpdate)))
				slave->onSlaverDie(nullptr);
		}

		if (PhysicsBehavior *physics = obj->getPhysics())
		{
			const Real MIN_ALTITUDE = 1.0f;
			if (obj->getHeightAboveTerrain() < MIN_ALTITUDE)
			{
				Coord3D pos = *obj->getPosition();
				pos.z += MIN_ALTITUDE;
				obj->setPosition(&pos);
			}
			Coord3D force;
			calcRandomForce(d->m_flingForce, d->m_flingForce + d->m_flingForceVariance,
				d->m_flingPitch, d->m_flingPitch + d->m_flingPitchVariance, force);
			const Real orientation = DETMATH_atan2(force.y, force.x);
			// (7C4790 -> 771420) thrown by that velocity, then turned the way it goes
			if (RA3PhysicsBehavior::ra3ThrowOn() && RA3PhysicsBehavior::ra3Throw(obj, force))
			{
				obj->setOrientation(orientation);
			}
			else
			{
				physics->setAllowToFall(true);
				physics->applyForce(&force);
				physics->setExtraBounciness(-1.0f);
				physics->setExtraFriction(-3 * SECONDS_PER_LOGICFRAME_REAL);
				physics->setAllowBouncing(true);
				physics->setAngles(orientation, 0.0f, 0.0f);
			}
			if (obj->getDrawable())
				obj->getDrawable()->setModelConditionState(MODELCONDITION_EXPLODED_FLAILING);
			m_flags |= (1 << FLUNG_INTO_AIR);
		}
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
	else
	{
		Int whenToWakeTime = m_sinkFrame;
		if (whenToWakeTime > (Int)m_destructionFrame)
			whenToWakeTime = m_destructionFrame;
		if (whenToWakeTime > (Int)m_midpointFrame)
			whenToWakeTime = m_midpointFrame;
		if (d->m_fade && whenToWakeTime > (Int)fadeDelay)
			whenToWakeTime = (Int)fadeDelay;
		setWakeFrame(obj, UPDATE_SLEEP(whenToWakeTime));
	}

	m_sinkFrame += now;
	m_destructionFrame += now;
	m_midpointFrame += now;
	m_fadeStart = now + fadeDelay;

	m_flags |= (1 << SLOW_DEATH_ACTIVATED);

	if (d->m_deathFlags.any())
		obj->setModelConditionFlags(d->m_deathFlags);

	doPhaseStuff(SDPHASE_INITIAL);
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::doPhaseStuff(SlowDeathPhaseType sdphase)
{
	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();

	for (size_t i = 0; i < d->m_sounds[sdphase].size(); ++i)
	{
		AudioEventRTS sound(d->m_sounds[sdphase][i]);
		if (sdphase == SDPHASE_FINAL)
			sound.setPosition(getObject()->getPosition());
		else
			sound.setObjectID(getObject()->getID());
		TheAudio->addAudioEvent(&sound);
	}

	if (!d->m_maskOfLoadedEffects)
		return;

	Int listSize = (Int)d->m_fx[sdphase].size();
	if (listSize > 0)
	{
		const Int idx = GameLogicRandomValue(0, listSize - 1);
		SageFXList::doFXObj(d->m_fx[sdphase][idx], getObject(), nullptr);
	}

	listSize = (Int)d->m_ocls[sdphase].size();
	if (listSize > 0)
	{
		const Int idx = GameLogicRandomValue(0, listSize - 1);
		RA3ObjectCreationList::create(d->m_ocls[sdphase][idx], getObject(), nullptr);
	}

	listSize = (Int)d->m_weapons[sdphase].size();
	if (listSize > 0)
	{
		const Int idx = GameLogicRandomValue(0, listSize - 1);
		if (const WeaponTemplate *wt = d->m_weapons[sdphase][idx])
			TheWeaponStore->createAndFireTempWeapon(wt, getObject(), getObject()->getPosition());
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SlowDeathBehavior::update()
{
	DEBUG_ASSERTCRASH(isSlowDeathActivated(), ("hmm, this should not be possible"));

	const RA3SlowDeathBehaviorModuleData *d = getRA3SlowDeathBehaviorModuleData();
	Object *obj = getObject();

	const Real timeScale = TheGameLODManager->getSlowDeathScale();
	if (timeScale != 1.0f && m_acceleratedTimeScale == 1.0f && !d->hasNonLodEffects())
	{
		if (timeScale == 0.0f)
		{
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_NONE;
		}
		m_sinkFrame = (Real)m_sinkFrame * timeScale;
		m_midpointFrame = (Real)m_midpointFrame * timeScale;
		m_destructionFrame = (Real)m_destructionFrame * timeScale;
		m_acceleratedTimeScale = timeScale;
	}

	const UnsignedInt now = TheGameLogic->getFrame();

	if ((m_flags & (1 << FLUNG_INTO_AIR)) != 0 && (m_flags & (1 << BOUNCED)) == 0)
	{
		++m_sinkFrame;
		++m_midpointFrame;
		++m_destructionFrame;
		if (!obj->isAboveTerrain())
		{
			obj->clearAndSetModelConditionFlags(
				MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_FLAILING),
				MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_BOUNCING));
			m_flags |= (1 << BOUNCED);
		}
		if (PhysicsBehavior *phys = obj->getPhysics())
		{
			if (Object *tree = TheGameLogic->findObjectByID(phys->getLastCollidee()))
			{
				if (tree->isKindOf(KINDOF_SHRUBBERY))
				{
					obj->setDisabled(DISABLED_HELD);
					obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_FLAILING));
					obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_BOUNCING));
					obj->setModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_PARACHUTING));
					obj->setPositionZ(obj->getPosition()->z - (d->m_sinkRate * 50.0f));
					if (!obj->isAboveTerrain())
						TheGameLogic->destroyObject(obj);
				}
			}
		}
	}

	if (now >= m_sinkFrame && d->m_sinkRate > 0.0f)
	{
		obj->setDisabled(DISABLED_HELD);
		Coord3D pos = *obj->getPosition();
		const Real sinkRate = d->m_sinkRatePerFrame >= 0.0f && ra3SinkRateOn() ? d->m_sinkRatePerFrame : d->m_sinkRate;
		pos.z -= sinkRate / m_acceleratedTimeScale;
		obj->setPosition(&pos);
	}

	if (now >= m_midpointFrame && (m_flags & (1 << MIDPOINT_EXECUTED)) == 0)
	{
		doPhaseStuff(SDPHASE_MIDPOINT);
		m_flags |= (1 << MIDPOINT_EXECUTED);
	}

	if (d->m_fade)
	{
		if (m_fadeStart == 0)
			m_fadeStart = now;
		if (Drawable *draw = obj->getDrawable())
		{
			Real gone = 0.0f;
			if (now >= m_fadeStart)
				gone = d->m_fadeTime > 0 ? (Real)(now - m_fadeStart) / (Real)d->m_fadeTime : 1.0f;
			draw->setDrawableOpacity(gone >= 1.0f ? 0.0f : 1.0f - gone);
		}
	}

	if (now >= m_destructionFrame)
	{
		doPhaseStuff(SDPHASE_FINAL);
		TheGameLogic->destroyObject(obj);
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::onDie(const DamageInfo *damageInfo)
{
	Object *obj = getObject();
	if (!isDieApplicable(damageInfo))
		return;

	if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
	{
		if (ai->isAiInDeadState())
			return;
		ai->markAsDead();
	}

	TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);

	Int total = 0;
	for (BehaviorModule **update = obj->getBehaviorModules(); *update; ++update)
	{
		SlowDeathBehaviorInterface *sdu = (*update)->getSlowDeathBehaviorInterface();
		if (sdu != nullptr && sdu->isDieApplicable(damageInfo))
			total += sdu->getProbabilityModifier(damageInfo);
	}
	DEBUG_ASSERTCRASH(total > 0, ("Hmm, this is wrong"));

	Int roll = GameLogicRandomValue(1, total);
	for (BehaviorModule **update = obj->getBehaviorModules(); *update; ++update)
	{
		SlowDeathBehaviorInterface *sdu = (*update)->getSlowDeathBehaviorInterface();
		if (sdu != nullptr && sdu->isDieApplicable(damageInfo))
		{
			roll -= sdu->getProbabilityModifier(damageInfo);
			if (roll <= 0)
			{
				sdu->beginSlowDeath(damageInfo);
				return;
			}
		}
	}

	DEBUG_CRASH(("We should never get here"));
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_sinkFrame);
	xfer->xferUnsignedInt(&m_midpointFrame);
	xfer->xferUnsignedInt(&m_destructionFrame);
	xfer->xferReal(&m_acceleratedTimeScale);
	xfer->xferUnsignedInt(&m_flags);
}

//-------------------------------------------------------------------------------------------------
void RA3SlowDeathBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
