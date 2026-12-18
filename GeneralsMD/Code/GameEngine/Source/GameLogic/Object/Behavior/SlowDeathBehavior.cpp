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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: SlowDeathBehavior.cpp ///////////////////////////////////////////////////////////////////////
// Author:
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#define DEFINE_SLOWDEATHPHASE_NAMES
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/INI.h"
#include "Common/RandomValue.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13)
#include "GameLogic/AIPathfind.h"	// (rules 4, E153 12-05) Pathfinder::ra3Rules4Game
#include "GameLogic/TerrainLogic.h"	// (rules 4, E258 12-14, WRECK_DETONATE) the ground / the sea under a wreck
#include <cstdio>	// (E258) the log
#include <cstdlib>


const Real BEGIN_MIDPOINT_RATIO = 0.35f;
const Real END_MIDPOINT_RATIO = 0.65f;

//-------------------------------------------------------------------------------------------------
SlowDeathBehaviorModuleData::SlowDeathBehaviorModuleData()
{
	m_sinkRate = 0;
	m_probabilityModifier = 10;
	m_modifierBonusPerOverkillPercent = 0;
	m_sinkDelay = 0;
	m_sinkDelayVariance = 0;
	m_destructionDelay = 0;
	m_destructionDelayVariance = 0;
	m_destructionAltitude = -10;
	m_maskOfLoadedEffects = 0; //assume no ocl, fx, or weapons.
	m_flingForce = 0;
	m_flingForceVariance = 0;
	m_flingPitch = 0;
	m_flingPitchVariance = 0;
	m_ra3Fade = FALSE;
	m_ra3FadeTime = 0;
	m_ra3FadeDelay = 0;
	m_ra3ShipSeconds = -1.0f;	// (rules 4, E153 12-05, NBM-13) not a ShipSlowDeath
	m_ra3WreckDetonate = -1.0f;	// (rules 4, E258 12-14, WRECK_DETONATE) none
	m_ra3WreckFallAccel = -1.0f;	// (rules 4, E270 12-16, WRECK_FALL) none
	m_ra3WreckFallTerminal = -1.0f;
	m_ra3WreckFallDamping = -1.0f;
	m_ra3SinkDelayR4 = UINT_MAX;			// (rules 4, E179 12-06, MCA-1) none
	m_ra3DestructionDelayR4 = UINT_MAX;
	m_ra3FadeDelayR4 = UINT_MAX;
	m_ra3SinkRatePerFrame = -1.0f;			// (R32-28) none
	// redundant.
	//m_fx.clear();
	//m_ocls.clear();
	//m_weapons.clear();
}

//-------------------------------------------------------------------------------------------------
static void parseFX( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	SlowDeathBehaviorModuleData* self = (SlowDeathBehaviorModuleData*)instance;
	SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		const FXList *fxl = TheFXListStore->findFXList((token));	// could be null! this is OK!
		self->m_fx[sdphase].push_back(fxl);
		if (fxl)
			self->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_FX;
	}
}

//-------------------------------------------------------------------------------------------------
static void parseOCL( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	SlowDeathBehaviorModuleData* self = (SlowDeathBehaviorModuleData*)instance;
	SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		const ObjectCreationList *ocl = TheObjectCreationListStore->findObjectCreationList(token);	// could be null! this is OK!
		self->m_ocls[sdphase].push_back(ocl);
		if (ocl)
			self->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_OCL;
	}
}

//-------------------------------------------------------------------------------------------------
static void parseWeapon( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	SlowDeathBehaviorModuleData* self = (SlowDeathBehaviorModuleData*)instance;
	SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		const WeaponTemplate *wt = TheWeaponStore->findWeaponTemplate(token);	// could be null! this is OK!
		self->m_weapons[sdphase].push_back(wt);
		if (wt)
			self->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_WEAPON;
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, R5.12): RA3Sound = <phase> <audio event> ...: each plays at that phase (a voice dying...)
static void parseRA3Sound( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	SlowDeathBehaviorModuleData* self = (SlowDeathBehaviorModuleData*)instance;
	SlowDeathPhaseType sdphase = (SlowDeathPhaseType)INI::scanIndexList(ini->getNextToken(), TheSlowDeathPhaseNames);
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
		self->m_ra3Sounds[sdphase].push_back(AsciiString(token));
}

//-------------------------------------------------------------------------------------------------
/*static*/ void SlowDeathBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "SinkRate",													INI::parseVelocityReal,						nullptr, offsetof( SlowDeathBehaviorModuleData, m_sinkRate ) },
		{ "ProbabilityModifier",							INI::parseInt,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_probabilityModifier ) },
		{ "ModifierBonusPerOverkillPercent",	INI::parsePercentToReal,					nullptr, offsetof( SlowDeathBehaviorModuleData, m_modifierBonusPerOverkillPercent ) },
		{ "SinkDelay",												INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_sinkDelay ) },
		{ "SinkDelayVariance",								INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_sinkDelayVariance ) },
		{ "DestructionDelay",									INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_destructionDelay ) },
		{ "DestructionDelayVariance",					INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_destructionDelayVariance ) },
		{ "DestructionAltitude",							INI::parseReal,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_destructionAltitude ) },
		{ "FX",																parseFX,													nullptr, 0 },
		{ "OCL",															parseOCL,													nullptr, 0 },
		{ "Weapon",														parseWeapon,											nullptr, 0 },
		{ "FlingForce",												INI::parseReal,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_flingForce) },
		{ "FlingForceVariance",								INI::parseReal,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_flingForceVariance) },
		{ "FlingPitch",												INI::parseAngleReal,							nullptr, offsetof( SlowDeathBehaviorModuleData, m_flingPitch) },
		{ "FlingPitchVariance",								INI::parseAngleReal,							nullptr, offsetof( SlowDeathBehaviorModuleData, m_flingPitchVariance) },
		{ "RA3DeathFlags",										ModelConditionFlags::parseFromINI,	nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3DeathFlags) },
		{ "RA3Sound",													parseRA3Sound,										nullptr, 0 },
		{ "RA3Fade",													INI::parseBool,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3Fade) },
		{ "RA3FadeTime",											INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3FadeTime) },
		{ "RA3FadeDelay",											INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3FadeDelay) },
		{ "RA3ShipSlowDeath",									INI::parseReal,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3ShipSeconds) },	// (E153 12-05, NBM-13)
		{ "RA3WreckDetonate", INI::parseReal, nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3WreckDetonate) },	// (E258 12-14, WRECK_DETONATE)
		{ "RA3WreckFallAccel", INI::parseReal, nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3WreckFallAccel) },	// (E270 12-16, WRECK_FALL)
		{ "RA3WreckFallTerminal", INI::parseReal, nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3WreckFallTerminal) },
		{ "RA3WreckFallDamping", INI::parseReal, nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3WreckFallDamping) },
		{ "RA3SinkDelayR4",										INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3SinkDelayR4) },	// (E179 12-06, MCA-1)
		{ "RA3DestructionDelayR4",						INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3DestructionDelayR4) },	// (MCA-1)
		{ "RA3FadeDelayR4",										INI::parseDurationUnsignedInt,		nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3FadeDelayR4) },	// (MCA-1)
		{ "RA3SinkRatePerFrame",							INI::parseReal,										nullptr, offsetof( SlowDeathBehaviorModuleData, m_ra3SinkRatePerFrame) },	// (R32-28)
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
	p.add(DieMuxData::getFieldParse(), offsetof( SlowDeathBehaviorModuleData, m_dieMuxData ));
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SlowDeathBehavior::SlowDeathBehavior( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_flags = 0;
	m_ra3FadeStart = 0;
	m_sinkFrame = 0;
	m_midpointFrame = 0;
	m_destructionFrame = 0;
	m_acceleratedTimeScale = 1.0f;

	if (getSlowDeathBehaviorModuleData()->m_probabilityModifier < 1)
	{
		DEBUG_CRASH(("ProbabilityModifier must be >= 1."));
		throw INI_INVALID_DATA;
	}

	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);

	// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13 / R46B-16; 705020 sets +0x58 = 1 and wakes it the next frame, E1 + E2;
	// claude_docs/pkg9_1205.md) a ShipSlowDeath (the Kirov's wreck) calls its own death the frame after it is made (update). Under
	// rules 3, or GGC_RA3_SHIP_SLOWDEATH_OLD=1: asleep and inert (isDieApplicable), as before
	m_ra3ShipPending = FALSE;
	m_ra3ShipRate[0] = 0.0f;
	m_ra3ShipRate[1] = 0.0f;
	m_ra3WreckDue = FALSE;	// (rules 4, E258 12-14, WRECK_DETONATE)
	if (getSlowDeathBehaviorModuleData()->m_ra3ShipSeconds >= 0.0f && ra3ShipOn())
	{
		m_ra3ShipPending = TRUE;
		setWakeFrame(getObject(), UPDATE_SLEEP(1));
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SlowDeathBehavior::~SlowDeathBehavior()
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Int SlowDeathBehavior::getProbabilityModifier( const DamageInfo *damageInfo ) const
{
	// Calculating how far past dead we were allows us to pick more spectacular deaths when
	// severely killed, and more sedate ones when only slightly killed.
	// eg ( 200 hp max, had 10 left, took 50 damage, 40 overkill, (40/200) * 100 = 20 overkill %)
	Int overkillDamage = damageInfo->out.m_actualDamageDealt - damageInfo->out.m_actualDamageClipped;
	Real overkillPercent = (float)overkillDamage / (float)getObject()->getBodyModule()->getMaxHealth();
	Int overkillModifier = overkillPercent * getSlowDeathBehaviorModuleData()->m_modifierBonusPerOverkillPercent;

	return max( getSlowDeathBehaviorModuleData()->m_probabilityModifier + overkillModifier, 1 );
}

//-------------------------------------------------------------------------------------------------
static void calcRandomForce(Real minMag, Real maxMag, Real minPitch, Real maxPitch, Coord3D& force)
{
	Real angle = GameLogicRandomValueReal(-PI, PI);
	Real pitch = GameLogicRandomValueReal(minPitch, maxPitch);
	Real mag = GameLogicRandomValueReal(minMag, maxMag);

	Matrix3D mtx(1);
	mtx.Scale(mag);
	mtx.Rotate_Z(angle);
	mtx.Rotate_Y(-pitch);

	Vector3 v = mtx.Get_X_Vector();

	force.x = v.X;
	force.y = v.Y;
	force.z = v.Z;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E179 12-06, the seconds-to-frames package: MCA-1 / R32-28; claude_docs/pkg_s2f_1206.md) GGC_RA3_SLOWDEATH_TRUNC_OLD:
	the delays as the original's frames (7C4790 E1 + E2: (s + R(0, variance)) x G x 15 truncated, x87 PC_24 = single precision; 8.5 s
	127, ours 128); GGC_RA3_SLOWDEATH_SINKRATE_OLD: the sink a frame as the asset's SinkRate (7C4E40's 7C5240-7C5264, E2: the stored
	XML / 5 over the time scale; 2.4 -> 0.48, ours 0.16) */
//-------------------------------------------------------------------------------------------------
static Bool ra3SlowDeathTruncOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOWDEATH_TRUNC_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3SinkRateOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOWDEATH_SINKRATE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 "the Final Squadron and the wrecks": R52-23 = R52B-19 / -20, r52_result_B 7)
	under WRECK_DETONATE's new way, each with its own switch not 1.
	GGC_RA3_WRECK_REDRAW_OLD (R52B-19: 792F40 has no "begun already" test, 7D1DE0 draws after its base whatever the base did, E1 + E2):
	a ShipSlowDeath begun again (the wreck going off: its second death) takes its two turn rates anew and draws their two signs
	again; ours drew the module's pick alone, 2 draws short. (R52B-18: the going-off's death is 33, 7ABDD4's `push 21h`, "the shell
	destroys itself", taken by DeathTypes ALL alone, E2 + E3: our DETONATED stands for it, the same for the wreck's four ALL modules;
	E258-D7's "its name E0" closed, the comment only.)
	GGC_RA3_WRECK_FALL_OLD (R52B-20: 7BB7D0 + MoveToGround, the bombs' formula BOMB_FALL, E1 + the data E2; the frames to be checked by
	the recording R-E258-2): a wreck handed its maker's speed (ra3WreckInherit) falls, see ra3WreckFallStep. =1: it stays in the air and
	its slow death takes it, as before */
//-------------------------------------------------------------------------------------------------
static Bool ra3WreckDetonateOn();	// (below)
static Bool ra3WreckLog();	// (below)
static Bool ra3WreckRedrawOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WRECK_REDRAW_OLD");
	return ra3WreckDetonateOn() && !(old != nullptr && old[0] == '1');
}
static Bool ra3WreckFallOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WRECK_FALL_OLD");
	return ra3WreckDetonateOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SlowDeathBehavior::beginSlowDeath(const DamageInfo *damageInfo)
{
	if (!isSlowDeathActivated())
	{
		const SlowDeathBehaviorModuleData* d = getSlowDeathBehaviorModuleData();
		Object* obj = getObject();

		if (d->m_sinkRate && obj->isKindOf(KINDOF_INFANTRY))
		{

			Drawable *draw = getObject()->getDrawable();
			if ( draw )
			{
				// this object sinks slowly after it dies so don't draw a
				// floating shadow decal on the ground above it.
				obj->getDrawable()->setShadowsEnabled(false);
				draw->setTerrainDecalFadeTarget( 0.0f, -0.2f );
			}



		}


		// Ask game detail manager if we need to speedup all deaths to improve performance
		Real timeScale = TheGameLODManager->getSlowDeathScale();
		m_acceleratedTimeScale = 1.0f;	// assume normal death speed.

		if (timeScale == 0.0f && !d->hasNonLodEffects())
		{
			// Deaths happen instantly so just delete the object and return
			TheGameLogic->destroyObject(obj);
			return;
		}
		else
		{
			// timescale is some non-zero value so we may need to speed up death
			if( getObject()->isKindOf( KINDOF_HULK ) && TheGameLogic->getHulkMaxLifetimeOverride() != -1 )
			{
				//Scripts don't want hulks around, so start sinking immediately!
				m_sinkFrame = 1;
				m_midpointFrame = (LOGICFRAMES_PER_SECOND/2) + 1;
				m_destructionFrame = LOGICFRAMES_PER_SECOND + 1;
				m_acceleratedTimeScale = 1.0f;
			}
			else
			{
				// OpenCNC (rules 4, E179 12-06, MCA-1: 7C4790 E1 + E2) the delays as the original's frames (the import's R4 keys: trunc(15 x s));
				// STAND-IN: a variance's frames added after the truncation, not before (the data's variances are all 0).
				// GGC_RA3_SLOWDEATH_TRUNC_OLD=1: the milliseconds rounded up, as before
				const Bool ra3Trunc = ra3SlowDeathTruncOn();
				const UnsignedInt sinkDelay = ra3Trunc && d->m_ra3SinkDelayR4 != UINT_MAX ? d->m_ra3SinkDelayR4 : d->m_sinkDelay;
				const UnsignedInt destructionDelay = ra3Trunc && d->m_ra3DestructionDelayR4 != UINT_MAX ? d->m_ra3DestructionDelayR4 : d->m_destructionDelay;
				m_sinkFrame = timeScale * (sinkDelay + GameLogicRandomValue(0, d->m_sinkDelayVariance));
				m_destructionFrame = timeScale * (destructionDelay + GameLogicRandomValue(0, d->m_destructionDelayVariance));
				m_midpointFrame = GameLogicRandomValue( BEGIN_MIDPOINT_RATIO * m_destructionFrame, END_MIDPOINT_RATIO * m_destructionFrame );
				m_acceleratedTimeScale = timeScale;
			}
		}

		// OpenCNC (rules 4, E179 12-06, MCA-1: 7C4790, trunc(FadeDelay x LOD scale x 15)) the fade's delay as the original's frames
		const UnsignedInt ra3FadeDelay = d->m_ra3FadeDelayR4 != UINT_MAX && ra3SlowDeathTruncOn() ? d->m_ra3FadeDelayR4 : d->m_ra3FadeDelay;
		UnsignedInt now = TheGameLogic->getFrame();

		if (d->m_flingForce > 0)
		{


			//Just in case this is a stingersoldier or other HELD object, lets set them free so they will fly
			// with their own physics during slow death
			if( obj->isDisabledByType( DISABLED_HELD ) )
			{
				static NameKeyType key_SlavedUpdate = NAMEKEY( "SlavedUpdate" );
				SlavedUpdate* slave = (SlavedUpdate*)obj->findUpdateModule( key_SlavedUpdate );
				if( slave )
				{
					slave->onSlaverDie( nullptr );
				}
			}

			PhysicsBehavior* physics = obj->getPhysics();
			if (physics)
			{
				// make sure we are at least a bit above the ground
				const Real MIN_ALTITUDE = 1.0f;
				Real altitude = obj->getHeightAboveTerrain();
				if (altitude < MIN_ALTITUDE)
				{
					Coord3D pos = *obj->getPosition();
					pos.z += MIN_ALTITUDE;
					obj->setPosition(&pos);
				}

				Coord3D force;
				calcRandomForce(d->m_flingForce, d->m_flingForce + d->m_flingForceVariance,
												d->m_flingPitch, d->m_flingPitch + d->m_flingPitchVariance, force);
				physics->setAllowToFall(true);
				physics->applyForce(&force);
				physics->setExtraBounciness(-1.0);					// we don't want this guy to bounce at all
				physics->setExtraFriction(-3 * SECONDS_PER_LOGICFRAME_REAL);							// reduce his ground friction a bit
				physics->setAllowBouncing(true);
				Real orientation = DETMATH_atan2(force.y, force.x);
				physics->setAngles(orientation, 0, 0);
				obj->getDrawable()->setModelConditionState(MODELCONDITION_EXPLODED_FLAILING);
				m_flags |= (1<<FLUNG_INTO_AIR);
			}
			setWakeFrame(obj, UPDATE_SLEEP_NONE);
		}
		else
		{
			// we don't need to wake up immediately, but only when the first of these
			// counters wants to trigger....
			Int whenToWakeTime = m_sinkFrame;
			if (whenToWakeTime > m_destructionFrame)
				whenToWakeTime = m_destructionFrame;
			if (whenToWakeTime > m_midpointFrame)
				whenToWakeTime = m_midpointFrame;
			// (OpenCNC, V4 step 4: and when its fade starts)
			if (d->m_ra3Fade && whenToWakeTime > (Int)ra3FadeDelay)
				whenToWakeTime = (Int)ra3FadeDelay;
			setWakeFrame(obj, UPDATE_SLEEP(whenToWakeTime));
		}
		m_sinkFrame += now;
		m_destructionFrame += now;
		m_midpointFrame += now;
		m_ra3FadeStart = now + ra3FadeDelay;

		m_flags |= (1<<SLOW_DEATH_ACTIVATED);

		// OpenCNC (Red Alert 3, R5.11): how this death looks (a Tesla's: DEATH_1...)
		if (d->m_ra3DeathFlags.any())
			obj->setModelConditionFlags(d->m_ra3DeathFlags);

		doPhaseStuff(SDPHASE_INITIAL);

		// OpenCNC (rules 4, E153 12-05, package 9 Kirov: R45C-10 / R46B-16; 7D1DE0 E1, after its base 7C4790 = the above) a
		// ShipSlowDeath's two turn rates (about x, about z): pi / (15 x DestructionDelay s, 0: 1 s) x 0.5 a frame, each made negative
		// by a draw (Rand_rangeInt(0, 1) == 1; SD-7); every frame from now (7D1EB0)
		if (d->m_ra3ShipSeconds >= 0.0f && ra3ShipOn())
		{
			const Real secs = d->m_ra3ShipSeconds == 0.0f ? 1.0f : d->m_ra3ShipSeconds;
			const Real frames = (Real)(15.0 * (double)secs);
			const Real rate = (Real)(3.1415927 / (double)frames) * 0.5f;
			m_ra3ShipRate[0] = rate;
			m_ra3ShipRate[1] = rate;
			if (GameLogicRandomValue(0, 1) == 1)
				m_ra3ShipRate[0] = -0.0f - m_ra3ShipRate[0];
			if (GameLogicRandomValue(0, 1) == 1)
				m_ra3ShipRate[1] = -0.0f - m_ra3ShipRate[1];
			setWakeFrame(obj, UPDATE_SLEEP_NONE);
		}

	}
	// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 WRECK_REDRAW: R52-23 = R52B-19; 792F40 -> 7C4790 skipped as begun -> 7D1DE0's
	// draws all the same, E1 + E2) a ShipSlowDeath begun again (the wreck going off, SlowDeathBehavior::update's kill): its two turn
	// rates anew, their signs by two draws, as the first time. GGC_RA3_WRECK_REDRAW_OLD=1: nothing, as before
	else if (getSlowDeathBehaviorModuleData()->m_ra3ShipSeconds >= 0.0f && ra3ShipOn() && ra3WreckRedrawOn())
	{
		const Real secs = getSlowDeathBehaviorModuleData()->m_ra3ShipSeconds == 0.0f ? 1.0f : getSlowDeathBehaviorModuleData()->m_ra3ShipSeconds;
		const Real frames = (Real)(15.0 * (double)secs);
		const Real rate = (Real)(3.1415927 / (double)frames) * 0.5f;
		m_ra3ShipRate[0] = rate;
		m_ra3ShipRate[1] = rate;
		if (GameLogicRandomValue(0, 1) == 1)
			m_ra3ShipRate[0] = -0.0f - m_ra3ShipRate[0];
		if (GameLogicRandomValue(0, 1) == 1)
			m_ra3ShipRate[1] = -0.0f - m_ra3ShipRate[1];
		if (ra3WreckLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: begun again: its two turn signs drawn again (WRECK_REDRAW)\n", TheGameLogic->getFrame(),
				getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID());
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SlowDeathBehavior::doPhaseStuff(SlowDeathPhaseType sdphase)
{
	const SlowDeathBehaviorModuleData* d = getSlowDeathBehaviorModuleData();
	Int idx, listSize;

	// OpenCNC (Red Alert 3, R5.12): its sounds, all of them; with the object until the last phase, where it is about
	// to go (then where it was). Sounds only: no random number is drawn
	for (size_t i = 0; i < d->m_ra3Sounds[sdphase].size(); ++i)
	{
		AudioEventRTS sound(d->m_ra3Sounds[sdphase][i]);
		if (sdphase == SDPHASE_FINAL)
			sound.setPosition(getObject()->getPosition());
		else
			sound.setObjectID(getObject()->getID());
		TheAudio->addAudioEvent(&sound);
	}

	if (!d->m_maskOfLoadedEffects)
		return;	//has no ocl, fx, or weapons.

	listSize = d->m_fx[sdphase].size();
	if (listSize > 0)
	{
		idx = GameLogicRandomValue(0, listSize-1);
		const FXListVec& v = d->m_fx[sdphase];
		DEBUG_ASSERTCRASH(idx>=0&&idx<v.size(),("bad idx"));
		const FXList* fxl = v[idx];
		FXList::doFXObj(fxl, getObject(), nullptr);
	}

	listSize = d->m_ocls[sdphase].size();
	if (listSize > 0)
	{
		idx = GameLogicRandomValue(0, listSize-1);
		const OCLVec& v = d->m_ocls[sdphase];
		DEBUG_ASSERTCRASH(idx>=0&&idx<v.size(),("bad idx"));
		const ObjectCreationList* ocl = v[idx];
		ObjectCreationList::create(ocl, getObject(), nullptr);
	}

	listSize = d->m_weapons[sdphase].size();
	if (listSize > 0)
	{
		idx = GameLogicRandomValue(0, listSize-1);
		const WeaponTemplateVec& v = d->m_weapons[sdphase];
		DEBUG_ASSERTCRASH(idx>=0&&idx<v.size(),("bad idx"));
		const WeaponTemplate* wt = v[idx];
		if (wt)
		{
			TheWeaponStore->createAndFireTempWeapon(wt, getObject(), getObject()->getPosition());
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 WRECK_DETONATE) GGC_RA3_WRECK_DETONATE_OLD (=1: as before)
static Bool ra3WreckDetonateOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WRECK_DETONATE_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E258, WRECK_DETONATE: 709610 -> 7E2A90, E1, as DumbProjectileBehavior::ra3BombHeight) its height above the sea's surface where there is
/// water, else the ground; on a bridge's layer above its deck
static Real ra3WreckHeight(const Object *obj)
{
	const Coord3D *p = obj->getPosition();
	const PathfindLayerEnum layer = obj->getLayer();
	Real floorZ = TheTerrainLogic->getLayerHeight(p->x, p->y, layer);
	Real waterZ;
	if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(p->x, p->y, &waterZ) && waterZ > floorZ)
		floorZ = waterZ;
	return p->z - floorZ;
}

/// (E258) GGC_RA3_ABILITY=1: the wreck going off (prints only, an existing name)
static Bool ra3WreckLog()
{
	static const Bool on = getenv("GGC_RA3_ABILITY") != nullptr && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime SlowDeathBehavior::update()
{
	// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13 / R46B-16; 7D1EB0 E1 (deb39)) a ShipSlowDeath: the frame after it is
	// made its own death (an UNRESISTABLE, NORMAL, lethal record to onDie = 792F40: DieMux, the slow death picked by a draw, begun);
	// then each frame turned about x, then about z (ra3ShipTurn), the slow death's own steps as before (STAND-IN: the turn before
	// them, the original's after; the same but the frame it goes)
	if (getSlowDeathBehaviorModuleData()->m_ra3ShipSeconds >= 0.0f)
	{
		// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 WRECK_DETONATE: R51-65 = R51TE-11, t51e segment y, three Kirovs, E3: made at F,
		// F + 2 killed by the shell's detonation 79EA50(6, 33) from 7ABDDD, its death modules then (the _Collapse, the death weapon on the
		// infantry near); the data, E2) found low the update before (below): it goes off now as a shell does: killed UNRESISTABLE, its death
		// modules all (DieMux ALL): the _Collapse (CreateObjectDie), SovietBomberAircraftDeathWeapon (FireWeaponWhenDead: 500, r 50, its
		// allies 50 %), gone (DestroyDie), its FX. STAND-IN: DETONATED for the trace's death 33 (its name E0; its modules take ALL)
		if (m_ra3WreckDue)
		{
			m_ra3WreckDue = FALSE;
			Object *ra3Wreck = getObject();
			if (ra3WreckDetonateOn() && !ra3Wreck->isEffectivelyDead())
			{
				if (ra3WreckLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: the wreck goes off (WRECK_DETONATE), %.2f above the ground\n", TheGameLogic->getFrame(),
						ra3Wreck->getTemplate()->getName().str(), (unsigned)ra3Wreck->getID(), ra3WreckHeight(ra3Wreck));
				ra3Wreck->kill(DAMAGE_UNRESISTABLE, DEATH_DETONATED);
			}
		}
		if (m_ra3ShipPending)
		{
			m_ra3ShipPending = FALSE;
			if (!ra3ShipOn())
				return UPDATE_SLEEP_FOREVER;
			DamageInfo damage;
			damage.in.m_damageType = DAMAGE_UNRESISTABLE;
			damage.in.m_deathType = DEATH_NORMAL;
			damage.in.m_sourceID = INVALID_ID;
			damage.in.m_kill = TRUE;
			onDie(&damage);
		}
		// OpenCNC (rules 4, E258 12-14, WRECK_DETONATE: MoveToGround's update 7D3BE0 tests first 709610: at most MinDetonationHeight above the
		// sea's surface or the ground -> -1, no step (R471-A1, E1 + E2); the DetonateState's update goes off the next (6EA390 -> 7ABC50, R47T5-2,
		// E1 + E3); the trace's F + 1 / F + 2, R51TE-11) low now: due at the next update. Ours does not fall (R47-K2: an OCL object's
		// ProjectileUpdate not made): one left in the air stays there and its slow death takes it, as before
		if (!m_ra3WreckDue && getSlowDeathBehaviorModuleData()->m_ra3WreckDetonate >= 0.0f && !getObject()->isEffectivelyDead() &&
			ra3WreckDetonateOn() && ra3WreckHeight(getObject()) <= getSlowDeathBehaviorModuleData()->m_ra3WreckDetonate)
			m_ra3WreckDue = TRUE;
		// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 WRECK_FALL: R52-23 = R52B-20; MoveToGround's update 7D3BE0: the height's
		// test first, then the step, E1) not low: a frame of its fall, from the update after it was made. GGC_RA3_WRECK_FALL_OLD=1: not
		if (m_ra3FallArmed && !m_ra3WreckDue && !getObject()->isEffectivelyDead() && ra3WreckFallOn())
			ra3WreckFallStep();
		if (!isSlowDeathActivated())
			return UPDATE_SLEEP_FOREVER;
		ra3ShipTurn();
	}
	//DEBUG_LOG(("updating SlowDeathBehavior %08lx",this));
	DEBUG_ASSERTCRASH(isSlowDeathActivated(), ("hmm, this should not be possible"));

	const SlowDeathBehaviorModuleData* d = getSlowDeathBehaviorModuleData();
	Object* obj = getObject();

	Real timeScale = TheGameLODManager->getSlowDeathScale();

	// Check if we have normal time scale but LODManager is requesting acceleration
	if (timeScale != 1.0f && m_acceleratedTimeScale == 1.0f && !d->hasNonLodEffects())
	{
		// speed of deaths has been increased since beginning of death
		// so adjust it to current levels.
		if (timeScale == 0)
		{
			// instant death
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_NONE;
		}

		m_sinkFrame = (Real)m_sinkFrame * timeScale;
		m_midpointFrame = (Real)m_midpointFrame * timeScale;
		m_destructionFrame = (Real)m_destructionFrame * timeScale;
		m_acceleratedTimeScale = timeScale;
	};

	UnsignedInt now = TheGameLogic->getFrame();


	if ((m_flags & (1<<FLUNG_INTO_AIR)) != 0)
	{
		if ((m_flags & (1<<BOUNCED)) == 0)
		{
			++m_sinkFrame;
			++m_midpointFrame;
			++m_destructionFrame;
			if (!obj->isAboveTerrain())
			{
				obj->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_FLAILING),
																						MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_BOUNCING));
				m_flags |= (1<<BOUNCED);
			}

			// Here we want to make sure we die if we collide with a tree on the way down
			PhysicsBehavior *phys = obj->getPhysics();
			if ( phys )
			{
				ObjectID treeID = phys->getLastCollidee();
				Object *tree = TheGameLogic->findObjectByID( treeID );
				if ( tree )
				{
					if (tree->isKindOf( KINDOF_SHRUBBERY ) )
					{
						obj->setDisabled( DISABLED_HELD );
						obj->clearModelConditionFlags( MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_FLAILING) );
						obj->clearModelConditionFlags( MAKE_MODELCONDITION_MASK(MODELCONDITION_EXPLODED_BOUNCING) );
						obj->setModelConditionFlags(   MAKE_MODELCONDITION_MASK(MODELCONDITION_PARACHUTING) ); //looks like he is snagged in a tree
						obj->setPositionZ( obj->getPosition()->z - (d->m_sinkRate * 50.0f) );// make him sink faster
						if ( !obj->isAboveTerrain() )
							TheGameLogic->destroyObject(obj);

					}
				}
			}



		}
	}

	if ( (now >= m_sinkFrame && d->m_sinkRate > 0.0f) )
	{
		// disable Physics (if any) so that we can control the sink...
		obj->setDisabled( DISABLED_HELD );
		Coord3D pos = *obj->getPosition();
		// OpenCNC (rules 4, E179 12-06, R32-28: 7C4E40's 7C5240 movss [+8] / divss [+0x2C] / subss, E2; r32_results_C 1.3) the original
		// takes off the asset's SinkRate as it is stored (the XML's / 5: 2.4 -> 0.48 a frame), ours SinkRate's second / 15 (0.16): under
		// rules 4 RA3SinkRatePerFrame, still over the time scale. GGC_RA3_SLOWDEATH_SINKRATE_OLD=1: as before
		const Real sinkRate = d->m_ra3SinkRatePerFrame >= 0.0f && ra3SinkRateOn() ? d->m_ra3SinkRatePerFrame : d->m_sinkRate;
		pos.z -= sinkRate / m_acceleratedTimeScale;
		obj->setPosition( &pos );
	}

	if( now >= m_midpointFrame && (m_flags & (1<<MIDPOINT_EXECUTED)) == 0 )
	{
		doPhaseStuff(SDPHASE_MIDPOINT);
		m_flags |= (1<<MIDPOINT_EXECUTED);
	}

	// OpenCNC (Red Alert 3, V4 step 4): Fade: its drawable fades out after FadeDelay over FadeTime (the Chronosphere's
	// sphere, AlliedSuperWeaponEffect: 2 s; dogs, engineers, spies, Tanya, the Dolphin). Only for the eye
	if (d->m_ra3Fade)
	{
		if (m_ra3FadeStart == 0)
			m_ra3FadeStart = now;
		if (Drawable *draw = obj->getDrawable())
		{
			Real gone = 0.0f;
			if (now >= m_ra3FadeStart)
				gone = d->m_ra3FadeTime > 0 ? (Real)(now - m_ra3FadeStart) / (Real)d->m_ra3FadeTime : 1.0f;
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
/// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13; claude_docs/pkg9_1205.md) GGC_RA3_SHIP_SLOWDEATH_OLD (=1: as before)
Bool SlowDeathBehavior::ra3ShipOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHIP_SLOWDEATH_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13; 7D1EB0 E1, deb39) the frame's turns of its matrix: rows 1 and 2 mixed by
	the first rate (about the world's x), then rows 0 and 1 by the second (about z); its place kept; written back */
void SlowDeathBehavior::ra3ShipTurn()
{
	Object *obj = getObject();
	Matrix3D mx = *obj->getTransformMatrix();
	const Real c1 = DETMATH_cosf(m_ra3ShipRate[0]), s1 = DETMATH_sinf(m_ra3ShipRate[0]);
	for (Int k = 0; k < 3; ++k)
	{
		const Real r1 = mx[1][k], r2 = mx[2][k];
		mx[1][k] = r1 * c1 - r2 * s1;
		mx[2][k] = r2 * c1 + s1 * r1;
	}
	const Real c2 = DETMATH_cosf(m_ra3ShipRate[1]), s2 = DETMATH_sinf(m_ra3ShipRate[1]);
	for (Int k = 0; k < 3; ++k)
	{
		const Real r0 = mx[0][k], r1 = mx[1][k];
		mx[0][k] = c2 * r0 - r1 * s2;
		mx[1][k] = r1 * c2 + s2 * r0;
	}
	obj->setTransformMatrix(&mx);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 WRECK_FALL: R52-23 = R52B-20, r52_result_B 7 (3); the bombs' 6EA600, R47 E1 + t24
	E3 for the bombs; the wreck's own frames E1 + E2, the recording R-E258-2 to check: about 77 steps from 174 up) a frame of the wreck's
	fall: its fall speed up by Acceleration (0.1) to TerminalVelocity (2.5), down by it; moved by its sideways speed, which then
	loses ForwardVelocityDamping (5 %). Its turn (ra3ShipTurn) goes on. STAND-IN: the sideways step before the damping (the order E1) */
//-------------------------------------------------------------------------------------------------
void SlowDeathBehavior::ra3WreckFallStep()
{
	const SlowDeathBehaviorModuleData *d = getSlowDeathBehaviorModuleData();
	if (d->m_ra3WreckFallAccel < 0.0f || d->m_ra3WreckFallTerminal < 0.0f)
		return;
	Object *obj = getObject();
	m_ra3FallSpeed = m_ra3FallSpeed + d->m_ra3WreckFallAccel;
	if (m_ra3FallSpeed > d->m_ra3WreckFallTerminal)
		m_ra3FallSpeed = d->m_ra3WreckFallTerminal;
	Coord3D pos = *obj->getPosition();
	pos.x += m_ra3FallVelX;
	pos.y += m_ra3FallVelY;
	pos.z -= m_ra3FallSpeed;
	if (d->m_ra3WreckFallDamping > 0.0f)
	{
		m_ra3FallVelX *= 1.0f - d->m_ra3WreckFallDamping;
		m_ra3FallVelY *= 1.0f - d->m_ra3WreckFallDamping;
	}
	obj->setPosition(&pos);
	if (ra3WreckLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: falls %.3f to %.2f %.2f %.2f, sideways %.3f %.3f (WRECK_FALL)\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_ra3FallSpeed, pos.x, pos.y, pos.z, m_ra3FallVelX, m_ra3FallVelY);
}

//-------------------------------------------------------------------------------------------------
/** (E270 12-16, WRECK_FALL: 777400 -> 7BB7D0, E1) see the header */
//-------------------------------------------------------------------------------------------------
void SlowDeathBehavior::ra3WreckInherit( Object *wreck, const Object *source )
{
	if (wreck == nullptr || source == nullptr || !ra3WreckFallOn())
		return;
	for (BehaviorModule **m = wreck->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		// (every SlowDeathBehaviorInterface is a SlowDeathBehavior: the one class with it)
		SlowDeathBehaviorInterface *sdi = (*m)->getSlowDeathBehaviorInterface();
		if (sdi == nullptr)
			continue;
		SlowDeathBehavior *sd = static_cast<SlowDeathBehavior *>(sdi);
		const SlowDeathBehaviorModuleData *d = sd->getSlowDeathBehaviorModuleData();
		if (d->m_ra3ShipSeconds < 0.0f || d->m_ra3WreckDetonate < 0.0f || d->m_ra3WreckFallAccel < 0.0f)
			continue;
		Real speed = 0.0f;
		if (const AIUpdateInterface *ai = source->getAIUpdateInterface())
			speed = ai->getCurLocomotorSpeed();
		if (speed == 0.0f)
			speed = 0.1f;
		const Coord3D *dir = source->getUnitDirectionVector2D();
		sd->m_ra3FallArmed = TRUE;
		sd->m_ra3FallSpeed = 0.0f;
		sd->m_ra3FallVelX = dir->x * speed;
		sd->m_ra3FallVelY = dir->y * speed;
		if (ra3WreckLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: handed its maker %u's speed %.3f: sideways %.3f %.3f (WRECK_FALL)\n", TheGameLogic->getFrame(),
				wreck->getTemplate()->getName().str(), (unsigned)wreck->getID(), (unsigned)source->getID(), speed, sd->m_ra3FallVelX, sd->m_ra3FallVelY);
		return;
	}
}

//-------------------------------------------------------------------------------------------------
void SlowDeathBehavior::onDie( const DamageInfo *damageInfo )
{
	Object *obj = getObject();

	if (!isDieApplicable(damageInfo))
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai)
	{
		// has another AI already handled us. (hopefully another SlowDeathBehavior)
		if (ai->isAiInDeadState())
			return;
		ai->markAsDead();
	}

	// deselect this unit for all players.
	TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);

	Int total = 0;
	BehaviorModule** update = obj->getBehaviorModules();
	for (; *update; ++update)
	{
		SlowDeathBehaviorInterface* sdu = (*update)->getSlowDeathBehaviorInterface();
		if (sdu != nullptr && sdu->isDieApplicable(damageInfo))
		{
			total += sdu->getProbabilityModifier( damageInfo );
		}
	}
	DEBUG_ASSERTCRASH(total > 0, ("Hmm, this is wrong"));


	// this returns a value from 1...total, inclusive
	Int roll = GameLogicRandomValue(1, total);

	for (/* UpdateModuleInterface** */ update = obj->getBehaviorModules(); *update; ++update)
	{
		SlowDeathBehaviorInterface* sdu = (*update)->getSlowDeathBehaviorInterface();
		if (sdu != nullptr && sdu->isDieApplicable(damageInfo))
		{
			roll -= sdu->getProbabilityModifier( damageInfo );
			if (roll <= 0)
			{
				sdu->beginSlowDeath(damageInfo);
				return;
			}
		}
	}

	DEBUG_CRASH(("We should never get here"));
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SlowDeathBehavior::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (OpenCNC, rules 4, E153 12-05, NBM-13) a ShipSlowDeath's own death due, its two turn rates
	* 3: (OpenCNC, rules 4, E258 12-14, WRECK_DETONATE) its wreck due to go off; in a rules-4 game's save, the switch on */
// ------------------------------------------------------------------------------------------------
void SlowDeathBehavior::xfer( Xfer *xfer )
{

	// version
	// (OpenCNC, rules 4, E258 12-14, WRECK_DETONATE) version 3 saved in a rules-4 game with the switch's new way only, read back from any; the
	// HEAD's 2 saved elsewhere (rules 3, GGC_RA3_WRECK_DETONATE_OLD=1: the HEAD's save)
	XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || ra3WreckDetonateOn()) ? 3 : 2);
	// (OpenCNC, rules 4, E270 12-16, WRECK_FALL) version 4: a falling wreck's state; saved in a rules-4 game with WRECK_FALL's new way
	// only, read back from any (GGC_RA3_WRECK_FALL_OLD=1: the HEAD's 3 / 2 above)
	if (xfer->getXferMode() == XFER_LOAD || ra3WreckFallOn())
		currentVersion = (XferVersion)4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// sink frame
	xfer->xferUnsignedInt( &m_sinkFrame );

	// midpoint frame
	xfer->xferUnsignedInt( &m_midpointFrame );

	// destruction frame
	xfer->xferUnsignedInt( &m_destructionFrame );

	// accelerated time scale
	xfer->xferReal( &m_acceleratedTimeScale );

	// flags
	xfer->xferUnsignedInt( &m_flags );

	// (OpenCNC, rules 4, E153 12-05, package 9 Kirov: NBM-13) a ShipSlowDeath's
	if (version >= 2)
	{
		xfer->xferBool( &m_ra3ShipPending );
		xfer->xferReal( &m_ra3ShipRate[0] );
		xfer->xferReal( &m_ra3ShipRate[1] );
	}
	// (OpenCNC, rules 4, E258 12-14, WRECK_DETONATE) due to go off
	if (version >= 3)
		xfer->xferBool( &m_ra3WreckDue );
	// (OpenCNC, rules 4, E270 12-16, WRECK_FALL) its fall
	if (version >= 4)
	{
		xfer->xferBool( &m_ra3FallArmed );
		xfer->xferReal( &m_ra3FallSpeed );
		xfer->xferReal( &m_ra3FallVelX );
		xfer->xferReal( &m_ra3FallVelY );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SlowDeathBehavior::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

}
