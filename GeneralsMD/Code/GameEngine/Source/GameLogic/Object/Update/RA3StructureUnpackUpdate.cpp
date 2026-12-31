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

#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageGame.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"	// (the miner package 2, MR-12 / MR-12b: wakeOnUnpack)
#include "GameLogic/Module/RA3SpecialPowerModule.h"	// (rules 4, E248 12-13, BUILT_POWER_CHARGE: ra3ChargeOnBuilt)
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// --- RA3StructureUnpackUpdate --------------------------------------------------------------------

/// (S-A3b; Red Alert 3, rules 4; DEFERRED 238) the unpack counts frames from its begin, as the original's 758F70 (E2: N
/// truncated at +0x38, the begin's frame at +0x3C, woken at the begin + N), unless CSE_RA3_UNPACK_FRAMES_OLD=1: the float
/// sum of 100 / N a frame, as before (a frame more where it falls short of 100: 23, 38, 45, 60, 150, 450)
static Bool ra3UnpackFramesOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_FRAMES_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (S-A3; Red Alert 3, rules 4) a building's unpack and sale times as the original's frames, truncated (UnpackTimeR4 /
/// SellTimeR4, the import's; IDA R34-06, E2: 1.5 s 22 frames, before 23; G, GameLogic +0x1BC, is 1: see 6D9C10 in RA3AttributeModifierAuraUpdate.cpp), unless
/// CSE_RA3_TIME_TRUNC_OLD=1; not given (~0u): as before
static UnsignedInt ra3TruncTime(UnsignedInt before, UnsignedInt r4)
{
	if (r4 == ~0u || !RA3Pathfinder::ra3Rules4Game())
		return before;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIME_TRUNC_OLD");
	return (old != nullptr && old[0] == '1') ? before : r4;
}

/// (rules 4, S-A3c; r35 B R35-07, E1 + E2: 705F00, 741020 / 7410F0, 6F70A0 / 6F7160, 758F70 / 775270) the unpack's pause,
/// its types and its model conditions as the original's, unless CSE_RA3_UNPACK_PAUSE_OLD=1 (as S-A3b left it: every
/// disabled type processed, no pause, the four construction model conditions)
static Bool ra3UnpackPauseOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_PAUSE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E147 12-04, the RP11 package 12: claude_docs/rp11pkg_1204.md; DEFERRED YD12 / update YD12) a Soviet building
/// put down unpacks at its full health: the user's test in the original (12-04 13:43, E3: full health while it unpacks); the
/// original's unpack (758F70 / 775270) does not touch the health (r35 B R35-07, E1). CSE_RA3_UNPACK_FULLHP_OLD=1: from 1 up by its
/// full health / its frames, as before (Generals' dozer construction)
static Bool ra3UnpackFullHpOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_FULLHP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E147 12-04, RP11 12; the coordinator 12-04) the others likewise: a BuildTime > 0 building put down (the
/// Allies': their placement is the Soviets' 7CE3C0), what a ReplaceSelf becomes (7D8FA0 writes no health of the new object, E1);
/// no InitialHealth in the data (E2). The bunker and the wall pieces: the next two. CSE_RA3_UNPACK_FULLHP_ALL_OLD=1: as before
static Bool ra3UnpackFullHpAllOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_FULLHP_ALL_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E218 12-08, the 10' leftovers package 10'-c; R47B-8, E1: 7C6690 -> 7694F0 makes the bunker by Object_create, no
/// health written, not UNDER_CONSTRUCTION) the bunker an AssembleStructure ability puts up unpacks at its full health (RA3_FULLHP_ASSEMBLE).
/// CSE_RA3_ASSEMBLE_FULLHP_OLD=1: from 1 up, as before
/// (E249 12-13, the third cycle's group 2 no. 20 L9: t50e W-b = r50_trace_result-cont R50T-13, the user's screen recording, E3: the
/// bunker full as it comes up, no one let in while it is built) E1 -> E3 (the comment only)
static Bool ra3AssembleFullHpOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSEMBLE_FULLHP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E218 12-08, 10'-c; R47B-8 / R48C-27, E1: the pieces go by the yard's placement 7CE3C0 -> 7AB840, whose 15 callees
/// write no health; the coordinator 12-08: in, not waiting for E3) the wall pieces a yard puts down along a line unpack at their full
/// health (RA3_FULLHP_WALL). CSE_RA3_WALL_FULLHP_OLD=1: from 1 up, as before
/// (E249 12-13, the third cycle's group 2 no. 20 L9: the user 12-11, test28-1-wa.mp4, R50T-14's question, E3: the wall pieces full as
/// they are put down) E1 -> E3 (the comment only)
static Bool ra3WallFullHpOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WALL_FULLHP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (S-A3c; 758F70 / 775270, E1: Object+0x90 bits 6 / 21) statuses 134 LOADED_FROM_MAP / 149 IS_MOVING_TO_RALLY_POINT: the
/// unpack neither begins nor finishes (134: under rules 4 the map's objects and the start yards, GameLogic's ra3LoadedFromMap, E207
/// 12-08, 9-6: never begun, R48C-20; 149: a unit just produced, RA3ProductionUpdate::makeUnit)
static Bool ra3UnpackHeld(const Object *obj)
{
	return RA3WeaponStatuses::isOn(obj, "LOADED_FROM_MAP") || RA3WeaponStatuses::isOn(obj, "IS_MOVING_TO_RALLY_POINT");
}

//-------------------------------------------------------------------------------------------------
/// The unpacking in the original's own steps (758F70, 7411C0, 775270 with 6F71C0, 741020, 6F70D0). CSE_RA3_UNPACK_STEPS_OLD=1, one of the older
/// switches, Command & Conquer 3 and Kane's Wrath: as before
Bool RA3StructureUnpackUpdate::ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_STEPS_OLD");
	return Sage::isRedAlert3Family() && ra3UnpackPauseOn() && !(old != nullptr && old[0] == '1');
}

/// (6F7160, E2: 6F718A..6F71AE) resumed after a pause, it is finished when it would have been by the frames it had: they are reckoned anew by his
/// power (6F6F20), but the wake up is set last, from the old ones. CSE_RA3_UNPACK_RESUME_OLD=1: when the new ones are over
static Bool ra3ResumeDueOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_RESUME_OLD");
	return RA3StructureUnpackUpdate::ownStepsOn() && !(old != nullptr && old[0] == '1');
}

/// (6F6F20, E2: 6F6FE8..6F705A; 985060, E1: controlfp( _PC_24 )) each step of it rounded to a float: 10 s at 0.3 of the power's speed are 255
/// frames. CSE_RA3_UNPACK_X87_OLD=1: worked out in doubles (254)
static Bool ra3UnpackFloatsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_X87_OLD");
	return RA3StructureUnpackUpdate::ownStepsOn() && !(old != nullptr && old[0] == '1');
}

static Bool rauUnitUnpackOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *unpackOld = CSE_LOGIC_ENV("CSE_RAU_UNIT_UNPACK_OLD");
	return !(compatOld && compatOld[0] == '1') && !(unpackOld && unpackOld[0] == '1');
}

void RA3StructureUnpackUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackTime) },
		{ "UnpackTimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackTimeR4) },	// (S-A3)
		{ "OffsetHeightAboveWater", INI::parseReal, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_offsetHeightAboveWater) },
		{ "UnpackCompleteSound", INI::parseAsciiString, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackCompleteSound) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3StructureUnpackUpdate::RA3StructureUnpackUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_active = FALSE;
	m_builder = INVALID_ID;
	m_frames = 0;
	m_startFrame = ~0u;	// (S-A3b)
	m_paused = FALSE;	// (S-A3c)
	m_pauseFrame = 0;
	m_ra3BaseFrames = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

/// (rules 4, S-A3c; 705F00 -> 4DABC0(6, 8, 1, 2), E2) the types it is updated under: UNDERPOWERED, TEMPORARILY_BUSY (no
/// bit of ours: a deadline on the AI), USER_PARALYZED (ours PARALYZED), EMP; CSE_RA3_UNPACK_PAUSE_OLD=1: all, as before
DisabledMaskType RA3StructureUnpackUpdate::getDisabledTypesToProcess() const
{
	if (!ra3UnpackPauseOn())
		return DISABLEDMASK_ALL;
	// CustomSageEngine (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) type 1 is the freeze too
	if (RA3ObjectExtension::userParalyzed() == DISABLED_SUBDUED)
		return MAKE_DISABLED_MASK3(DISABLED_SUBDUED, DISABLED_EMP, DISABLED_UNDERPOWERED);
	if (RA3ObjectExtension::freezeTypeOn())
		return MAKE_DISABLED_MASK4(DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNDERPOWERED, DISABLED_SUBDUED);
	return MAKE_DISABLED_MASK3(DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNDERPOWERED);
}

/// (rules 4, S-A3c; 741020 / 7410F0, E1; 6F70A0 / 6F7160, E2) a disable's start / end, by type: while it unpacks, any
/// type but UNDERPOWERED (TEMPORARILY_BUSY: no bit of ours) pauses it (paused, the frame; asleep) or resumes it (not
/// paused; if 0 < the pause's frame < now, the begin moves on by the frames between, the frame 0; woken: finished at the
/// begin + the time). As the original: a second start moves the pause's frame on, any end resumes it. The list it
/// came from is asked first (717A60, its vt+152 / vt+144 = 757C30 / 757C10: RA3ConstructionQueue::takesHalt); told only as the type comes on /
/// goes off (r36 12 (a))
void RA3StructureUnpackUpdate::ra3NoteDisabled( Object *obj, DisabledType type, Bool on )
{
	RA3ConstructionQueue::noteDisabled(obj, type, on);
	if (obj == nullptr || type == DISABLED_UNDERPOWERED || !ra3UnpackPauseOn())
		return;
	RA3StructureUnpackUpdate *u = of(obj);
	if (u == nullptr || !u->m_active)
		return;
	if (u->isUnitUnpack() && !rauUnitUnpackOn())
		return;
	if (!u->isUnitUnpack() && ownStepsOn() && RA3ConstructionQueue::takesHalt(obj, on))
		return;
	if (on)
	{
		u->hold();
		if (u->isUnitUnpack())
			if (AIUpdateInterface *ai = obj->getAI())
				RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(FOREVER);
		return;
	}
	u->goOn();
}

/// CSE_RA3_UNPACK_RESUME_OLD=1: one that goes on does so at the pace his power gives him now, and 6F6F20's sums are in double precision
static Bool resumeAsOriginal()
{
	return Sage::isRedAlert3Family() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_UNPACK_RESUME_OLD"));
}

/// Uprising's own way with one that is held (703AB0, 708CA0, 708D40, E2). CSE_RAU_UNPACK_HOLD_OLD=1: as Red Alert 3's
static Bool holdsAsUprising()
{
	return Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RAU_UNPACK_HOLD_OLD"));
}

/// 6F70A0 (E2): the frame of the last hold alone counts, what it stood before that is as if built. Uprising's 703AB0 (E2) leaves that out as well
void RA3StructureUnpackUpdate::hold()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_paused && m_startFrame != ~0u && holdsAsUprising())
		m_startFrame += now - m_pauseFrame;
	m_paused = TRUE;
	m_pauseFrame = now;
}

UnsignedInt RA3StructureUnpackUpdate::framesInAll() const
{
	const RA3StructureUnpackUpdateModuleData *d = getRA3StructureUnpackUpdateModuleData();
	return m_frames > 0 ? m_frames : ra3TruncTime(d->m_unpackTime, d->m_unpackTimeR4);
}

/// 6F7160 (E2): what it has done is reckoned anew by his power, but it is finished after the frames it had left before that (till his power
/// changes again, or it is held again). Uprising's 708D40 (E2) wakes it by 6F6F20's sum, which comes last there: at the pace he has now
void RA3StructureUnpackUpdate::goOn()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	m_paused = FALSE;
	if (m_pauseFrame > 0 && m_pauseFrame < now)
	{
		if (m_startFrame != ~0u)
			m_startFrame += now - m_pauseFrame;
		m_pauseFrame = 0;
	}
	ra3Resumed();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3StructureUnpackUpdate::~RA3StructureUnpackUpdate()
{
	stopSound();
}

void RA3StructureUnpackUpdate::stopSound()
{
	if (m_sound != AHSV_NoSound && TheAudio)
		TheAudio->removeAudioEvent(m_sound);
	m_sound = AHSV_NoSound;
}

RA3StructureUnpackUpdate *RA3StructureUnpackUpdate::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3StructureUnpackUpdate");
	if (UpdateModule *u = obj->findUpdateModule(key))
		return static_cast<RA3StructureUnpackUpdate *>(u);
	static const NameKeyType unitKey = NAMEKEY("RA3UnitUnpackUpdate");
	if (UpdateModule *u = obj->findUpdateModule(unitKey))
		return static_cast<RA3StructureUnpackUpdate *>(u);
	return nullptr;
}

const RA3StructureUnpackUpdateModuleData *RA3StructureUnpackUpdate::dataOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3StructureUnpackUpdate") == 0 ||
		    mi.getNthName(i).compareNoCase("RA3UnitUnpackUpdate") == 0)
			return static_cast<const RA3StructureUnpackUpdateModuleData *>(mi.getNthData(i));
	return nullptr;
}

void RA3StructureUnpackUpdate::begin(Object *builder, UnsignedInt frames, Int ra3FullHealth)
{
	// (S-A3c; 758F70, E1) not with 134 / 149 on, not while paused
	if (ra3UnpackPauseOn() && (m_paused || ra3UnpackHeld(getObject())))
		return;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	m_ra3StatusCleared = FALSE;
	m_frames = frames;
	m_ra3BaseFrames = frames > 0 ? frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	m_startFrame = TheGameLogic->getFrame();	// (S-A3b)
	m_ra3DueFrame = 0;
	Object *obj = getObject();
	obj->setConstructionPercent(0.0f);
	// CustomSageEngine (rules 4, E147 RP11 12; ra3UnpackFullHpOn / ra3UnpackFullHpAllOn) its health as it was made (full), not 1
	m_ra3FullHealth = (ra3FullHealth == RA3_FULLHP_SOVIET && ra3UnpackFullHpOn()) || (ra3FullHealth == RA3_FULLHP_OTHER && ra3UnpackFullHpAllOn());
	// CustomSageEngine (rules 4, E218 12-08, 10'-c) the bunker (ra3AssembleFullHpOn) and the wall pieces (ra3WallFullHpOn) likewise
	if ((ra3FullHealth == RA3_FULLHP_ASSEMBLE && ra3AssembleFullHpOn()) || (ra3FullHealth == RA3_FULLHP_WALL && ra3WallFullHpOn()))
		m_ra3FullHealth = TRUE;
	if (BodyModuleInterface *body = m_ra3FullHealth ? nullptr : obj->getBodyModule())
		body->internalChangeHealth(-body->getHealth() + 1.0f);
	m_ra3RampHealth = 1.0f;	// (E134: ra3UndamagedHealth)
	// (S-A3c; 758F70, E1) STRUCTURE_UNPACKING only (OVER_WATER: RA3BuildabilityGrid::settleOnWater); the old way the four
	if (ra3UnpackPauseOn())
		obj->setModelConditionState(MODELCONDITION_STRUCTURE_UNPACKING);
	else
		obj->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_AWAITING_CONSTRUCTION),
		                                    MAKE_MODELCONDITION_MASK3(MODELCONDITION_PARTIALLY_CONSTRUCTED,
		                                                              MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED,
		                                                              MODELCONDITION_STRUCTURE_UNPACKING));
	m_active = TRUE;
	m_builder = builder ? builder->getID() : INVALID_ID;
	// (Red Alert 3's UNPACKING status: destroyed meanwhile, no one comes out)
	RA3WeaponStatuses::set(obj, "UNPACKING", TRUE);
	RA3ObjectExtension::unpackingChanged(obj);
	if (isUnitUnpack())
	{
		if (!rauUnitUnpackOn())
		{
			m_active = FALSE;
			complete(obj, builder);
			return;
		}
		// Uprising UnitUnpackUpdate (0x00752720 / 0x0076F5A0): settle on water (+OffsetHeightAboveWater) and set NO_ATTACK, NO_SPECIAL_ABILITY, IMMOBILE
		RA3BuildabilityGrid::settleOnWater(obj);
		Real waterZ = 0.0f;
		const Real offWater = getRA3StructureUnpackUpdateModuleData()->m_offsetHeightAboveWater;
		if (offWater != 0.0f && TheTerrainLogic && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y, &waterZ))
		{
			Coord3D wp = *obj->getPosition();
			wp.z = waterZ + offWater;
			obj->setPosition(&wp);
		}
		obj->setStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_IMMOBILE));
		RA3WeaponStatuses::set(obj, "NO_ATTACK", TRUE);
		RA3WeaponStatuses::set(obj, "NO_SPECIAL_ABILITY", TRUE);
		RA3WeaponStatuses::set(obj, "IMMOBILE", TRUE);
		if (AIUpdateInterface *ai = obj->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(TheGameLogic->getFrame() + 2u);
	}
	else
	{
		static const Sage::EnumName *s_kinds = nullptr;
		static Int s_activateAfterUnpack = -1;
		if (s_kinds != Sage::KindOfNames)
		{
			s_kinds = Sage::KindOfNames;
			s_activateAfterUnpack = RA3GameObjectTemplate::kindOfBit("ACTIVATE_AFTER_UNPACK");
		}
		// (7411C0: every one, by its player's power)
		if ((ownStepsOn() || RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(s_activateAfterUnpack)) &&
			!(ra3FullHealth == RA3_FULLHP_ASSEMBLE && assembledUntold()))
			ra3RecomputeForPower();
		if (ownStepsOn())
		{
			// (758F70: JUST_BUILT for its JustBuiltTime, cut to frames; 6F7260: its soundUnderConstruction till it is done)
			const Int stands = (Int)(RA3GameObjectTemplate::of(obj->getTemplate()).getJustBuiltTime() * 15.0f);
			if (stands > 0)
				RA3WeaponStatuses::setTimedCondition(obj, MODELCONDITION_JUST_BUILT, TheGameLogic->getFrame() + stands);
			stopSound();
			const AudioEventRTS *sound = obj->getTemplate()->getPerUnitSound("UnderConstruction");
			if (sound != nullptr && sound->getEventName().isNotEmpty() && TheAudio)
			{
				AudioEventRTS going = *sound;
				going.setObjectID(obj->getID());
				m_sound = TheAudio->addAudioEvent(&going);
			}
		}
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

UpdateSleepTime RA3StructureUnpackUpdate::update()
{
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (obj->testStatus(OBJECT_STATUS_SOLD))
	{
		// (sold while it unpacks: it unpacks no further)
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	// (S-A3c; 775270, E1) paused (ra3NoteDisabled) or 134 / 149 on: nothing, asleep (a disable's end wakes it)
	if (ra3UnpackPauseOn() && (m_paused || ra3UnpackHeld(obj)))
	{
		if (isUnitUnpack() && rauUnitUnpackOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y, &waterZ))
			{
				Coord3D wp = *obj->getPosition();
				wp.z = waterZ + getRA3StructureUnpackUpdateModuleData()->m_offsetHeightAboveWater;
				obj->setPosition(&wp);
				if (PhysicsBehavior *phys = obj->getPhysics())
					phys->scrubVelocityZ(0.0f);
			}
			return UPDATE_SLEEP_NONE;
		}
		return UPDATE_SLEEP_FOREVER;
	}
	// (rules 4, E134) the yard's pause (ra3YardPause) under CSE_RA3_UNPACK_PAUSE_OLD=1 too
	if (m_paused && RA3ConstructionQueue::ra3YardUnpackOn())
		return UPDATE_SLEEP_FOREVER;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);	// (S-A3)
	const Int frames = time > 0 ? (Int)time : 1;
	// (S-A3b; 758F70, E2) rules 4: the frames since begin() against the time, the percentage from them; finished in
	// the update at the begin + the time (E1, r35 B R35-07: 775270 finishes in the one call it is woken for; S-A3c)
	const Bool byFrames = m_startFrame != ~0u && ra3UnpackFramesOn();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt elapsed = now > m_startFrame ? now - m_startFrame : 0;
	if (byFrames)
		obj->setConstructionPercent(elapsed >= (UnsignedInt)frames ? 100.0f : (Real)elapsed * 100.0f / frames);
	else
		obj->setConstructionPercent(obj->getConstructionPercent() + 100.0f / frames);
	// CustomSageEngine (rules 4, E147 RP11 12) at its full health: no ramp (hurt meanwhile it keeps its loss, finished it keeps what it has)
	if (BodyModuleInterface *body = m_ra3FullHealth ? nullptr : obj->getBodyModule())
		body->internalChangeHealth(body->getMaxHealth() / frames);
	if (BodyModuleInterface *body = obj->getBodyModule())
		m_ra3RampHealth = std::min(body->getMaxHealth(), m_ra3RampHealth + body->getMaxHealth() / frames);	// (E134)
	if (byFrames ? (m_ra3DueFrame != 0 ? now < m_ra3DueFrame : elapsed < (UnsignedInt)frames) : obj->getConstructionPercent() < 100.0f)
	{
		if (isUnitUnpack() && rauUnitUnpackOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y, &waterZ))
			{
				Coord3D wp = *obj->getPosition();
				wp.z = waterZ + ud->m_offsetHeightAboveWater;
				obj->setPosition(&wp);
				if (PhysicsBehavior *phys = obj->getPhysics())
					phys->scrubVelocityZ(0.0f);
			}
			if (AIUpdateInterface *ai = obj->getAI())
				RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(now + 2u);
		}
		return UPDATE_SLEEP_NONE;
	}
	m_active = FALSE;
	complete(obj, TheGameLogic->findObjectByID(m_builder));
	return UPDATE_SLEEP_FOREVER;
}

/// (rules 4, E134; 6F6E80, E1 + E2) 0 not begun; (now - begin, or the pause's frame - begin while paused) / its frames, the
/// unsigned frames divided as doubles, stored as a float, within 0..1
Real RA3StructureUnpackUpdate::ra3Fraction() const
{
	if (m_startFrame == ~0u)
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	const UnsignedInt n = time > 0 ? time : 1;
	const UnsignedInt e = m_paused ? m_pauseFrame - m_startFrame : TheGameLogic->getFrame() - m_startFrame;
	Real f = (Real)((double)e / (double)n);
	if (f < 0.0f)
		f = 0.0f;
	if (f > 1.0f)
		f = 1.0f;
	return f;
}

/// Retail RA3 1.12 IDA 0x006FD550 -> 0x006F6CB0 (StructureUnpackUpdate::getUnpackProgress with a3=0 render-clock query):
/// interpolates unpack progress smoothly across render frames between 15 Hz GameLogic ticks while active and unpaused.
Real RA3StructureUnpackUpdate::ra3ClientSmoothFraction(Real subFrameAlpha) const
{
	if (m_startFrame == ~0u || !TheGameLogic)
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	const UnsignedInt n = time > 0 ? time : 1;
	const Object *obj = getObject();
	const Bool halted = !m_active || m_paused || (obj && (obj->testStatus(OBJECT_STATUS_SOLD) || ra3UnpackHeld(obj)));
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt baseElapsed = m_paused
		? (m_pauseFrame > m_startFrame ? m_pauseFrame - m_startFrame : 0u)
		: (now > m_startFrame ? now - m_startFrame : 0u);
	const double alpha = halted ? 0.0 : (double)std::max(0.0f, std::min(1.0f, subFrameAlpha));
	Real f = (Real)(((double)baseElapsed + alpha) / (double)n);
	if (f < 0.0f)
		f = 0.0f;
	if (f > 1.0f)
		f = 1.0f;
	return f;
}

/// Retail RA3 1.12 IDA 0x008F3850 -> 0x006DD920 -> 0x007E2E90: construction percent delta per 15 Hz logic tick (0 when paused).
Real RA3StructureUnpackUpdate::ra3ClientPercentPerFrame() const
{
	const Object *obj = getObject();
	if (!m_active || m_paused || !obj || obj->testStatus(OBJECT_STATUS_SOLD) || ra3UnpackHeld(obj))
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	const UnsignedInt n = time > 0 ? time : 1;
	return 100.0f / (Real)n;
}

/// (rules 4, E134; 746730 -> 6F70D0, E1) paused, the frame noted; its update sleeps (as a disable's pause, S-A3c). It is announced
void RA3StructureUnpackUpdate::ra3YardPause()
{
	if (TheEva && ownStepsOn())
		RA3Eva::get()->playRA3Of(getObject()->getTemplate(), "buildOnHold", getObject()->getControllingPlayer(), getObject()->getPosition());
	hold();
}

/// (rules 4, E134; 7467A0 -> 6F7160, E1) as a disable's end (ra3NoteDisabled): not paused; the begin moved on by the pause's
/// frames; woken (finished at the begin + its time)
void RA3StructureUnpackUpdate::ra3YardResume()
{
	goOn();
}

/// 6F7160 (E2), its last steps; Uprising's 708D40 (E2) wakes by 6F6F20's sum last
void RA3StructureUnpackUpdate::ra3Resumed()
{
	const UnsignedInt frames = framesInAll();
	const UnsignedInt due = m_active && m_startFrame != ~0u && !isUnitUnpack() && ra3ResumeDueOn() && !holdsAsUprising() ? m_startFrame + frames : 0;
	ra3RecomputeForPower();
	m_ra3DueFrame = due;
}

/// 6F6F20 (E2): his power's rate makes the whole longer; what it has done of it stays the same part; single precision, whole frames cut
void RA3StructureUnpackUpdate::ra3RecomputeForPower()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_LOWPOWER_OLD");
	if (!m_active || m_paused || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	if (isUnitUnpack())
		return;
	const UnsignedInt baseFrames = m_ra3BaseFrames > 0 ? m_ra3BaseFrames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	if (baseFrames == 0)
		return;
	Object *obj = getObject();
	const Player *p = obj ? obj->getControllingPlayer() : nullptr;
	const Real rate = p ? RA3Player::of(p)->ra3PowerRate() : 1.0f;
	const Real fraction = ra3Fraction();
	UnsignedInt newFrames = (UnsignedInt)((double)baseFrames + (1.0 - (double)rate) * (double)baseFrames);
	UnsignedInt elapsedNew = (UnsignedInt)((double)newFrames * (double)fraction);
	if (ra3UnpackFloatsOn())
	{
		const Real lacks = 1.0f - rate, more = lacks * (Real)baseFrames, all = (Real)baseFrames + more;
		newFrames = (UnsignedInt)all;
		const Real gone = (Real)newFrames * fraction;
		elapsedNew = (UnsignedInt)gone;
	}
	m_frames = newFrames;
	m_ra3DueFrame = 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	m_startFrame = now > elapsedNew ? (now - elapsedNew) : 0u;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

Real RA3StructureUnpackUpdate::ra3UndamagedHealth() const
{
	const BodyModuleInterface *body = getObject()->getBodyModule();
	if (!body)
		return 0.0f;
	// (rules 4, E147 RP11 12) at its full health (m_ra3FullHealth): its maximum, so the cancel's ratio is health / max (7ABA60)
	return m_active && !m_ra3FullHealth ? m_ra3RampHealth : body->getMaxHealth();
}

void RA3StructureUnpackUpdate::complete(Object *obj, Object *builder)
{
	RA3WeaponStatuses::set(obj, "UNPACKING", FALSE);
	RA3ObjectExtension::unpackingChanged(obj);
	if (const RA3StructureUnpackUpdate *u = of(obj))
		if (u->isUnitUnpack())
		{
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_IMMOBILE));
			RA3WeaponStatuses::set(obj, "NO_ATTACK", FALSE);
			RA3WeaponStatuses::set(obj, "NO_SPECIAL_ABILITY", FALSE);
			RA3WeaponStatuses::set(obj, "IMMOBILE", FALSE);
			RA3BuildabilityGrid::settleOnWater(obj);
			if (PhysicsBehavior *phys = obj->getPhysics())
				phys->scrubVelocityZ(0.0f);
			if (AIUpdateInterface *ai = obj->getAI())
				RA3AIUpdateInterface::fromAI(ai)->ra3ClearFreeze();
		}
	const Bool ra3WasBuilding = obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);	// (rules 4, E248 12-13, BUILT_POWER_CHARGE) put down under construction
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	// (S-A3c; 775270, E1) STRUCTURE_UNPACKING only; the old way the four
	if (ra3UnpackPauseOn())
		obj->clearModelConditionState(MODELCONDITION_STRUCTURE_UNPACKING);
	else
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK4(MODELCONDITION_AWAITING_CONSTRUCTION, MODELCONDITION_PARTIALLY_CONSTRUCTED,
		                                                        MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED, MODELCONDITION_STRUCTURE_UNPACKING));
	obj->setConstructionPercent(CONSTRUCTION_COMPLETE);
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->evaluateVisualCondition();
	if (CC3KWBodyFilterExtensions::prodDrawExtGateOn() && RA3DrawableExtension::s_constructionComplete)
		RA3DrawableExtension::s_constructionComplete(obj->getDrawable());
	if (Player *player = obj->getControllingPlayer())
	{
		if (obj->isKindOf(KINDOF_STRUCTURE))
			player->onStructureConstructionComplete(builder, obj, FALSE);
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (CreateModuleInterface *create = (*m)->getCreate())
				create->onBuildComplete();
		// CustomSageEngine (rules 4, E248 12-13, the third cycle's group 2 no. 18: BUILT_POWER_CHARGE; R50-12: 775270 -> 6FB280 -> 737EE0 -> 720300, E2 +
		// E1) its powers' charge from its finish (its constructor skipped them: under construction; Red Alert 3's data has no
		// SpecialPowerCreate). CSE_RA3_BUILT_POWER_CHARGE_OLD=1: not (ready at once, as before)
		if (ra3WasBuilding)
		{
			RA3SpecialPowerModule::ra3ChargeOnBuilt(obj);
			const char *evaOld = CSE_LOGIC_ENV("CSE_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const char *tname = obj->getTemplate() ? obj->getTemplate()->getName().str() : "";
			const Bool isEmpireEggStructure = !ownStepsOn() && (builder == nullptr && RA3ConstructionQueue::of(obj) == nullptr &&
			                                   (_strnicmp(tname, "Japan", 5) == 0 || _strnicmp(tname, "RAU_Japan", 9) == 0));
			if (TheEva && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			    !(evaOld != nullptr && evaOld[0] == '1') && obj->isKindOf(KINDOF_STRUCTURE) && isEmpireEggStructure)
				RA3Eva::get()->playRA3Of(obj->getTemplate(), "productionComplete", player);
		}
	}
	// (6F71C0: an ACTIVATE_AFTER_UNPACK one says here that it is done, the others as they are ready to be put down, 7BA770)
	if (ownStepsOn() && TheEva && RA3GameObjectTemplate::isNamedKindOf(obj->getTemplate(), "ACTIVATE_AFTER_UNPACK"))
		RA3Eva::get()->playRA3Of(obj->getTemplate(), "productionComplete", obj->getControllingPlayer(), obj->getPosition());
	if (RA3StructureUnpackUpdate *u = of(obj))
		u->stopSound();
	if (const RA3StructureUnpackUpdate *u = of(obj))
		if (u->getRA3StructureUnpackUpdateModuleData()->m_unpackCompleteSound.isNotEmpty() && TheAudio)
		{
			AudioEventRTS ev(u->getRA3StructureUnpackUpdateModuleData()->m_unpackCompleteSound);
			ev.setObjectID(obj->getID());
			TheAudio->addAudioEvent(&ev);
		}
	obj->handlePartitionCellMaintenance();
	obj->updateUpgradeModules();
	// CustomSageEngine (rules 4, MR-12; IDA round 38 R38-03 (b): 775270 -> 6FB280 -> each module's build interface vt+12, 6E5470:
	// a SpawnOnUnpack spawner wakes at now + InitialDelay (0 for the refineries), its first run checks at once, E1; the
	// free miners 3/3 at the placing + 300, E3) the spawners woken here, not at their next 7-frame poll (ours 3/3 at +304);
	// MR-12b: their check run here at once (7B1AC0 in the same frame), not left to the modules' order in the frame.
	// CSE_RA3_SPAWN_UNPACK_WAKE_OLD=1 (and rules 2 / 3): as before
	if (RA3Pathfinder::ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_SPAWN_UNPACK_WAKE_OLD") && CSE_LOGIC_ENV("CSE_RA3_SPAWN_UNPACK_WAKE_OLD")[0] == '1'))
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (RA3SpawnBehavior *spawn = dynamic_cast<RA3SpawnBehavior *>(*m))
				spawn->wakeOnUnpack(TheGameLogic->getFrame());
	if (ownStepsOn())		// (775270's last step)
		RA3ConstructionQueue::placedIsUp(obj);
}

void RA3StructureUnpackUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: unpacking, who put it down, how long this time
	* 2: (S-A3b) the frame it began
	* 3: (S-A3c) paused, the pause's frame
	* 4: (rules 4, E134) its health undamaged (ra3UndamagedHealth)
	* 5: (rules 4, E147 12-04, RP11 12) at its full health (m_ra3FullHealth)
	* 6: its frames before the power counts
	* 7: its status cleared before it has unpacked
	* 8: resumed: the frame it is finished in */
void RA3StructureUnpackUpdate::xfer( Xfer *xfer )
{
	const char *lowPowOld = CSE_LOGIC_ENV("CSE_RA3_UNPACK_LOWPOWER_OLD");
	const Bool lowPowOn = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(lowPowOld != nullptr && lowPowOld[0] == '1');
	XferVersion currentVersion = (xfer->getXferMode() == XFER_LOAD || m_ra3DueFrame != 0) ? 8 : m_ra3StatusCleared ? 7 : (lowPowOn && m_ra3BaseFrames > 0) ? 6 : 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferObjectID( &m_builder );
	xfer->xferUnsignedInt( &m_frames );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_startFrame );	// (S-A3b)
	else if (xfer->getXferMode() == XFER_LOAD)
		m_startFrame = ~0u;	// (S-A3b) not known: this unpack the old way
	if (version >= 3)
	{
		xfer->xferBool( &m_paused );	// (S-A3c)
		xfer->xferUnsignedInt( &m_pauseFrame );
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_paused = FALSE;
		m_pauseFrame = 0;
	}
	// (4: rules 4, E134)
	if (version >= 4)
		xfer->xferReal( &m_ra3RampHealth );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3RampHealth = getObject()->getBodyModule() ? getObject()->getBodyModule()->getHealth() : 0.0f;
	// (5: rules 4, E147 RP11 12)
	if (version >= 5)
		xfer->xferBool( &m_ra3FullHealth );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3FullHealth = FALSE;
	if (version >= 6)
		xfer->xferUnsignedInt( &m_ra3BaseFrames );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3BaseFrames = m_frames;
	// (7: only one whose status the original has cleared)
	if (version >= 7)
		xfer->xferBool( &m_ra3StatusCleared );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3StatusCleared = FALSE;
	// (8: only one that has been resumed)
	if (version >= 8)
		xfer->xferUnsignedInt( &m_ra3DueFrame );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3DueFrame = 0;
}

Bool RA3StructureUnpackUpdate::assembledUntold()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSEMBLE_TOLD_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (one that never had status 2, and whose builder is known: a ReplaceSelf's has none, a yard's keeps its status)
Bool RA3StructureUnpackUpdate::wasAssembled(const Object *obj)
{
	const RA3StructureUnpackUpdate *unpack = of(obj);
	return unpack != nullptr && unpack->m_ra3StatusCleared && unpack->m_builder != INVALID_ID && assembledUntold();
}

Bool RA3StructureUnpackUpdate::ra3UnderConstruction(const Object *obj)
{
	if (!obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return FALSE;
	const RA3StructureUnpackUpdate *unpack = of(obj);
	return !(unpack && unpack->m_active && unpack->m_ra3StatusCleared);
}

void RA3StructureUnpackUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if (m_active)
		RA3ObjectExtension::unpackingChanged(getObject());
}

UnsignedInt RA3StructureUnpackUpdate::truncTime(UnsignedInt before, UnsignedInt r4) { return ra3TruncTime(before, r4); }
