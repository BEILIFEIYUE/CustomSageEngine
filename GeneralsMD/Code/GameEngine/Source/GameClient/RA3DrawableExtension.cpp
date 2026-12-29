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

// FILE: RA3DrawableExtension.cpp //////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 drawable has over a Zero Hour one: its look, its steps in Drawable's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

#include "GameClient/RA3DrawableExtension.h"

#include "Common/DrawModule.h"
#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/FXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/RA3HotKeys.h"
#include "GameClient/RA3UIData.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3SupplyTruckAIUpdate.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/Weapon.h"
#include "WW3D2/ww3d.h"

// OpenCNC (Red Alert 3, 2026-10-29): Red Alert 3's tints multiply the colour (its shaders' TintColor; its envelope rests at
// 1 1 1), ours add to it from 0: these are its colours less one (RA3ModelDraw's lookOf adds the one back). Disabled (an EMP,
// unpowered) a quarter as bright (0.25 0.25 0.25 at 0xCAD734), a sniped pilot's vehicle 0.8 (0xCAD758), each over 30 frames
static const RGBColor DISABLED_COLOR						= {-0.75f, -0.75f, -0.75f};
static const RGBColor UNMANNED_COLOR						= {-0.2f, -0.2f, -0.2f};

//-------------------------------------------------------------------------------------------------
const Bool RA3DrawableExtension::s_registered = (DrawableExtension::setCreator(RA3DrawableExtension::createFor), TRUE);

RA3DrawableExtension::SubObjectShower RA3DrawableExtension::s_subObjectShower = nullptr;
RA3DrawableExtension::SubObjectQuery RA3DrawableExtension::s_subObjectQuery = nullptr;
RA3DrawableExtension::DestructionVisual RA3DrawableExtension::s_destructionVisual = nullptr;
RA3DrawableExtension::DestructionBoneQuery RA3DrawableExtension::s_destructionBoneQuery = nullptr;
RA3DrawableExtension::ConstructionCompleteHook RA3DrawableExtension::s_constructionComplete = nullptr;
RA3DrawableExtension::DynamicsQuery RA3DrawableExtension::s_dynamicsQuery = nullptr;

//-------------------------------------------------------------------------------------------------
/** in a SAGE 2 game every drawable; in Zero Hour those whose template has SAGE 2 data (an imported object) */
/*static*/ DrawableExtension *RA3DrawableExtension::createFor(Drawable *draw, const ThingTemplate *tt, Bool always)
{
	if (!always && !(TheGlobalData != nullptr && TheGlobalData->m_ra3Only) && (tt == nullptr || tt->getExtension() == nullptr))
		return nullptr;
	return NEW RA3DrawableExtension(draw);
}

//-------------------------------------------------------------------------------------------------
RA3DrawableExtension::~RA3DrawableExtension()
{
	stopSounds();
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::drawsAtItsScale()
{
	static const char *const old = getenv("GGC_RA3_MAP_SCALE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

Real RA3DrawableExtension::mapScale(const Dict *properties)
{
	static const NameKeyType key = NAMEKEY("objectPrototypeScale");
	if (!drawsAtItsScale() || properties == nullptr || properties->getType(key) != Dict::DICT_REAL)
		return 1.0f;
	return properties->getReal(key);
}

//-------------------------------------------------------------------------------------------------
Real RA3DrawableExtension::getScaleFactor(const ThingTemplate *tt)
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
	{
		const Real scaleFuzziness = tt->getInstanceScaleFuzziness();
		if (scaleFuzziness > 0.0f)
			return 1.0f + GameClientRandomValueReal(-scaleFuzziness, scaleFuzziness);
	}
	return 1.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 CREATE_FX: the playtest 12-09 issue 43; FXListBehavior's onCreate events, E2
	data) the object's onCreate effects (the importer's UnitSpecificFX RA3CreateFX1, 2...: Importer::ra3CreateFXBlock), played once at
	its place and facing (FXList::doFXObj: OrientToObject's default). Rules 4 in the Red Alert 3 mode only; GGC_RA3_CREATE_FX_OLD=1 (read
	once): none, as before. The client's effects (TheRA3FXListPlayer: no logic random, 0 CRC). At the drawable's
	first update: 7C1C90 plays them as the object is made, its place known already; ours gets its place a moment later in the same logic
	frame, and nothing is drawn between the two. 2: played, 1: none */
//-------------------------------------------------------------------------------------------------
static Int ra3PlayCreateFX( const Object *obj )
{
	static const Bool s_old = getenv("GGC_RA3_CREATE_FX_OLD") != nullptr && getenv("GGC_RA3_CREATE_FX_OLD")[0] == '1';
	if (s_old || obj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return 1;
	if (RA3FXListBehavior::playCreateFX(obj) == 2)
		return 2;
	const ThingTemplate *tmpl = obj->getTemplate();
	Int played = 1;
	for (Int n = 1; n <= 8; ++n)
	{
		AsciiString key;
		key.format("RA3CreateFX%d", n);
		if (!tmpl->hasPerUnitFX(key))
			break;
		if (const FXList *fx = tmpl->getPerUnitFX(key))
		{
			FXList::doFXObj(fx, obj);
			played = 2;
		}
	}
	return played;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::loading()
{
	// (E243 12-13, V1 CREATE_FX) a loaded drawable has played its onCreate effects (not saved: the format as it is)
	m_createFXState = 1;
	stopSounds();
	m_loopAfterLoad = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::updating()
{
	m_clientClock += TheFramePacer->getActualLogicTimeScaleOverFpsRatio() * 30.0f / (Real)LOGICFRAMES_PER_SECOND;
	m_clientSteps = std::min(30, (Int)m_clientClock);
	m_clientClock -= (Int)m_clientClock;
	stepStealth();

	// (E243 12-13, V1 CREATE_FX) the first update: its object's onCreate effects (rules 4; GGC_RA3_CREATE_FX_OLD=1: none)
	if (m_createFXState == 0)
		m_createFXState = ra3PlayCreateFX( m_drawable->getObject() );

	if (bodyPoseOn())
		trackPosition();

	// (moveLoopOn: the moves start and stop it; one under way in a loaded game, from here once)
	if (TheGlobalData && TheGlobalData->m_ra3Only && TheAudio && (m_loopAfterLoad || !moveLoopOn()))
		updateMoveLoop();
	m_loopAfterLoad = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::updateMoveLoop()
{
	const Object *obj = m_drawable->getObject();
	const ModelConditionFlags dc = getDrawConditions(m_drawable);
	Int wantedMoveLoop = 0;
	const AudioEventRTS *moveSound = nullptr;
	if (dc.test(MODELCONDITION_MOVING) && !dc.test(MODELCONDITION_DYING))
	{
		if (dc.anyIntersectionWith(MAKE_MODELCONDITION_MASK2(MODELCONDITION_DAMAGED, MODELCONDITION_REALLY_DAMAGED)))
		{
			moveSound = obj ? RA3SoundSelectorClientUpdate::find(obj, "SoundMoveLoopDamaged") : m_drawable->getTemplate()->getSoundMoveLoopDamaged();
			if (moveSound && !moveSound->getEventName().isEmpty())
				wantedMoveLoop = 2;
		}
		if (wantedMoveLoop == 0)
		{
			moveSound = obj ? RA3SoundSelectorClientUpdate::find(obj, "SoundMoveLoop") : m_drawable->getTemplate()->getSoundMoveLoop();
			if (moveSound && !moveSound->getEventName().isEmpty())
				wantedMoveLoop = 1;
		}
	}
	if (wantedMoveLoop != m_moveLoopState)
	{
		stopSounds();
		m_moveLoopState = wantedMoveLoop;
		if (wantedMoveLoop != 0 && moveSound)
		{
			AudioEventRTS sound(*moveSound);
			sound.setDrawableID(m_drawable->getID());
			RA3PlaySoundParts(sound, &m_moveLoops);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::moveLoopOn()
{
	static const Bool s_old = getenv("GGC_RA3_MOVE_LOOP_OLD") != nullptr && getenv("GGC_RA3_MOVE_LOOP_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

/** 80D950 (E1; 7F8EC0 / 817C90 and 8136B0 begin a move, 808370 and 802FD0 end it): the loop of a unit REALLYDAMAGED or worse, else, or
	* with none, the usual one; the one before it stops */
void RA3DrawableExtension::startMoveLoop(const Object *obj)
{
	Drawable *draw = obj != nullptr ? const_cast<Object *>(obj)->getDrawable() : nullptr;
	if (draw == nullptr || TheAudio == nullptr)
		return;
	const BodyModuleInterface *body = obj->getBodyModule();
	const AudioEventRTS *loop = nullptr;
	if (body != nullptr && body->getDamageState() > BODY_DAMAGED)
		loop = RA3SoundSelectorClientUpdate::find(obj, "SoundMoveLoopDamaged");
	if (loop == nullptr || loop->getEventName().isEmpty())
		loop = RA3SoundSelectorClientUpdate::find(obj, "SoundMoveLoop");
	if (loop == nullptr || loop->getEventName().isEmpty())
		return;
	RA3DrawableExtension &x = make(draw);
	x.stopSounds();
	AudioEventRTS sound(*loop);
	sound.setObjectID(obj->getID());
	RA3PlaySoundParts(sound, &x.m_moveLoops);
}

void RA3DrawableExtension::stopMoveLoop(const Object *obj)
{
	if (RA3DrawableExtension *x = obj != nullptr ? get(obj->getDrawable()) : nullptr)
		x->stopSounds();
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::stopSounds()
{
	for (size_t ml = 0; ml < m_moveLoops.size(); ++ml)
		if (TheAudio)
			TheAudio->removeAudioEvent(m_moveLoops[ml]);
	m_moveLoops.clear();
	m_moveLoopState = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::conditionsChanged()
{
	// (R11.1) the model conditions drawables have had, for the gap log
	if (RA3Game::gapLogging())
		RA3Game::gapConditionsSet(m_drawable->getModelConditionFlags());
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::showSubObject(const AsciiString &name, Bool show)
{
	// (R6.5) the Red Alert 3 model's parts (SubObjectsUpgrade: a factory's tech level)
	if (s_subObjectShower)
		s_subObjectShower( m_drawable, name, show );
}

//-------------------------------------------------------------------------------------------------
// model conditions, animation
// OpenCNC (Playtest-6 #1) GGC_RA3_MINER_DOCK_ORE_DRAW_OLD=1: a miner's load drawn by its boxes, as before
/// (5292B0, E1) a part of a whole, a mine's or a miner's: CARRYING with any, and every quarter it reaches
static void showPart(ModelConditionFlags &now, Real part)
{
	if (part <= 0.0f)
		return;
	now.set(MODELCONDITION_CARRYING);
	now.set(MODELCONDITION_MONEY_STORED_AMOUNT_1);
	if (part >= 0.25f)
		now.set(MODELCONDITION_MONEY_STORED_AMOUNT_2);
	if (part >= 0.5f)
		now.set(MODELCONDITION_MONEY_STORED_AMOUNT_3);
	if (part >= 0.75f)
		now.set(MODELCONDITION_MONEY_STORED_AMOUNT_4);
}

static Bool minerDockOreDrawOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MINER_DOCK_ORE_DRAW_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** The mover of an object that moved this logic frame or the last; its model conditions are those of its last step (777DC0, 7788C0),
	* gone when it stands (7D8120, 802EE0) */
static const RA3Mover *moverUnderWay(const Object *obj)
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const RA3Mover *mover = ai ? ai->getRA3Mover() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	return mover != nullptr && (mover->takePose(now, nullptr, nullptr, nullptr) || mover->steppedBefore(now)) ? mover : nullptr;
}

/// (7DB200 -> 7C1330 -> 78D1D0 -> 7788C0, E1) the one that turns where it stands shows it too, on the move or not.
/// GGC_RA3_TURN_PLACE_LOOK_OLD=1: only while it is MOVING, as before
static const RA3Mover *moverTurning(const Object *obj)
{
	static const Bool s_old = getenv("GGC_RA3_TURN_PLACE_LOOK_OLD") != nullptr && getenv("GGC_RA3_TURN_PLACE_LOOK_OLD")[0] == '1';
	const RA3AIUpdateInterface *ai = s_old || Sage::tiberiumGame() ? nullptr : RA3AIUpdateInterface::of(obj);
	const RA3Mover *mover = ai != nullptr && ai->hasLocomotorGoal() ? ai->getRA3Mover() : nullptr;
	return mover != nullptr && mover->turnedLately(TheGameLogic->getFrame()) ? mover : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** The way its TURN_* conditions say it turns (7788C0's, RA3MoverStep::showTurn), 1 left, -1 right, 0: it has none */
static Int turnShownOf(const RA3Mover *mover)
{
	const unsigned shown = mover != nullptr ? mover->getLoco().turnShown : 0;
	return (shown & RA3_TURN_SHOWN_LEFT) ? 1 : (shown & RA3_TURN_SHOWN_RIGHT) ? -1 : 0;
}

//-------------------------------------------------------------------------------------------------
static Bool turnConditionsOn()
{
	static const Bool s_old = getenv("GGC_RA3_TURN_CONDITIONS_OLD") != nullptr && getenv("GGC_RA3_TURN_CONDITIONS_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
ModelConditionFlags RA3DrawableExtension::getDrawConditions(const Drawable *draw)
{
	ModelConditionFlags now = draw->getModelConditionFlags();
	const RA3DrawableExtension *x = get(draw);
	if (x && x->m_timedModelCondition != MODELCONDITION_INVALID && x->m_timedModelConditionUntil != 0 &&
	    TheGameLogic && TheGameLogic->getFrame() < x->m_timedModelConditionUntil)
		now.set(x->m_timedModelCondition);
	const Object *obj = draw->getObject();
	const Bool moving = now.test(MODELCONDITION_MOVING);
	const RA3Mover *mover = obj && turnConditionsOn() ? moverUnderWay(obj) : nullptr;
	if (mover == nullptr && obj && turnConditionsOn())
		mover = moverTurning(obj);
	if (mover != nullptr)
	{
		// (79CFA0, 79C930: going backwards; 777DC0 sets ACCELERATE and DECELERATE itself)
		if (mover->getLoco().flags & RA3_LOCO_BACKWARDS)
			now.set(MODELCONDITION_BACKING_UP);
		const unsigned turn = mover->getLoco().turnShown;
		if (turn & RA3_TURN_SHOWN_LEFT)
			now.set(MODELCONDITION_TURN_LEFT);
		if (turn & RA3_TURN_SHOWN_RIGHT)
			now.set(MODELCONDITION_TURN_RIGHT);
		if (turn & RA3_TURN_SHOWN_LEFT_FAST)
			now.set(MODELCONDITION_TURN_LEFT_HIGH_SPEED);
		if (turn & RA3_TURN_SHOWN_RIGHT_FAST)
			now.set(MODELCONDITION_TURN_RIGHT_HIGH_SPEED);
	}
	else if (const PhysicsBehavior *phys = obj ? obj->getPhysics() : nullptr)
	{
		if (turnConditionsOn())	// (7D8120: gone as it stands)
		{
			now.clear(MAKE_MODELCONDITION_MASK2(MODELCONDITION_ACCELERATE, MODELCONDITION_DECELERATE));
		}
		const Real speed = phys->getForwardSpeed2D();
		if (moving && speed < -0.01f)
			now.set(MODELCONDITION_BACKING_UP);
		// at speed: three quarters of the locomotor's top speed or more (both the turn and its fast version are set: the
		// state with the most conditions is the one)
		Real top = 0;
		if (const AIUpdateInterface *ai = obj->getAI())
			if (ai->hasCurLocomotor())
				top = ai->getCurLocomotorMaxSpeedForCondition(BODY_PRISTINE);
		const Bool fast = top > 0 && fabs(speed) >= 0.75f * top;
		if (moving && phys->getTurning() != TURN_NONE)
		{
			const Bool left = phys->getTurning() == TURN_POSITIVE;	// (the angle grows anticlockwise)
			now.set(left ? MODELCONDITION_TURN_LEFT : MODELCONDITION_TURN_RIGHT);
			if (fast)
				now.set(left ? MODELCONDITION_TURN_LEFT_HIGH_SPEED : MODELCONDITION_TURN_RIGHT_HIGH_SPEED);
		}
		const Coord3D *a = phys->getAcceleration();
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		const Real along = a->x * dir->x + a->y * dir->y;
		if (moving && along > 0.001f)
			now.set(MODELCONDITION_ACCELERATE);
		else if (moving && along < -0.001f)
			now.set(MODELCONDITION_DECELERATE);
	}
	if (draw->isSelected())
		now.set(MODELCONDITION_SELECTED);
	// OpenCNC (Red Alert 3, R10.10): an airfield's hangar doors (PARKINGPLACE_<n>_DOOR_*): opening and closing as its doors
	// do (DOOR_<n>_*: an aircraft coming out), open while the place has an aircraft, else closed (the original: one
	// aircraft, three hangars shut)
	if (obj && TheGlobalData->m_ra3Only && !RA3ParkingPlaceBehavior::parkingDoorsFilterOn())
		for (BehaviorModule **b = obj->getBehaviorModules(); b && *b; ++b)
			if (const ParkingPlaceBehaviorInterface *pp = (*b)->getParkingPlaceBehaviorInterface())
			{
				static const ModelConditionFlagType DOOR_OPENING[4] = {MODELCONDITION_DOOR_1_OPENING, MODELCONDITION_DOOR_2_OPENING,
				                                                       MODELCONDITION_DOOR_3_OPENING, MODELCONDITION_DOOR_4_OPENING};
				static const ModelConditionFlagType DOOR_CLOSING[4] = {MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_2_CLOSING,
				                                                       MODELCONDITION_DOOR_3_CLOSING, MODELCONDITION_DOOR_4_CLOSING};
				static const ModelConditionFlagType DOOR_OPEN[4] = {MODELCONDITION_DOOR_1_WAITING_OPEN, MODELCONDITION_DOOR_2_WAITING_OPEN,
				                                                    MODELCONDITION_DOOR_3_WAITING_OPEN, MODELCONDITION_DOOR_4_WAITING_OPEN};
				for (Int i = 0; i < pp->getSpaceCount() && i < 4; ++i)
				{
					Int st;	// 0 opening, 1 open, 2 closing, 3 closed: PARKINGPLACE_1_DOOR_OPENING + 4 * st + i
					if (now.test(DOOR_OPENING[i]))
						st = 0;
					else if (now.test(DOOR_CLOSING[i]))
						st = 2;
					else if (now.test(DOOR_OPEN[i]) || pp->getSpaceOccupant(i) != INVALID_ID)
						st = 1;
					else
						st = 3;
					now.set((ModelConditionFlagType)(MODELCONDITION_PARKINGPLACE_1_DOOR_OPENING + 4 * st + i));
				}
				break;
			}
	if (now.test(MODELCONDITION_ATTACKING))
		now.set(MODELCONDITION_ENGAGED);
	// OpenCNC (Red Alert 3, 2026-10-29): AFFECTED_BY_EMP while an EMP disables it (Red Alert 3 sets it with the disabling,
	// 0x7AE860; here for the model states only): the infantry a dog's bark or a bear's roar stuns cower with sparks
	// (Allied_DogStun01), the buildings' lights go out. GGC_RA3_EMP_CONDITION_OLD=1: never, as before
	static const Bool empConditionOld = getenv("GGC_RA3_EMP_CONDITION_OLD") && getenv("GGC_RA3_EMP_CONDITION_OLD")[0] == '1';
	if (obj && TheGlobalData->m_ra3Only && !empConditionOld && obj->isDisabledByType(DISABLED_EMP))
		now.set(MODELCONDITION_AFFECTED_BY_EMP);
	// three more the original sets with an object's state, for the model states only: PARALYZED with the disabled type
	// USER_PARALYZED, that is with status 145 (RA3 0x007AE860 / 0x00745A50; CC3 1.9 0x005F494B / 0x005F4CB0); UNDERPOWERED
	// while low power or manual power-off disables a building (RA3 0x00841E40, 0x007C2E80: showsLowPower; CC3 1.9 0x0049C13F / 0x00605823);
	// INSIDE_GARRISON while it is in one (RA3 0x00802AD0 / 0x00802B20; CC3 1.9 0x00589602 / 0x00589662)
	if (obj && (Sage::isRedAlert3Family() || (TheGlobalData->m_ra3Only && RA3GameObjectTemplate::cc3KindOfModelCondOn())))
	{
		static const Int USER_PARALYZED = RA3WeaponStatuses::statusIndex("USER_PARALYZED");
		static const Int INSIDE_GARRISON = RA3WeaponStatuses::statusIndex("INSIDE_GARRISON");
		static const Int USER_POWERED_DOWN = RA3WeaponStatuses::statusIndex("USER_POWERED_DOWN");
		if (RA3WeaponStatuses::isOn(obj, USER_PARALYZED) ||
		    (!Sage::isRedAlert3Family() && RA3GameObjectTemplate::cc3KindOfModelCondOn() && RA3ObjectExtension::isUserParalyzed(obj)))
			now.set(MODELCONDITION_PARALYZED);
		if (Sage::isRedAlert3Family()
		    ? RA3ObjectExtension::showsLowPower(obj)
		    : ((obj->isKindOf(KINDOF_POWERED) && obj->isDisabledByType(DISABLED_UNDERPOWERED)) ||
		       (RA3GameObjectTemplate::cc3KindOfModelCondOn() && RA3WeaponStatuses::isOn(obj, USER_POWERED_DOWN))))
			now.set(MODELCONDITION_UNDERPOWERED);
		if (RA3WeaponStatuses::isOn(obj, INSIDE_GARRISON))
			now.set(MODELCONDITION_INSIDE_GARRISON);
	}
	// OpenCNC (Red Alert 3, V4 step 3): MONEY_STORED_AMOUNT_1..4, how much ore an ore mine has left or a miner carries, a
	// quarter each (none: empty). The mine's states drain its pile a quarter at a time (AMOUNT_4 its first frame: full,
	// the original's test3 f736; AMOUNT_3 to AMOUNT_1: NBOreNode1_VAL4..VAL2 to their ends; none: VAL1, empty); a miner
	// shows its load in any of them (Ore_Gold_AHIDL)
	if (obj && TheGlobalData->m_ra3Only)
	{
		Real full = -1;
		static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
		if (const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of(obj))
		{
			if (oreNode->getStartingBoxes() > 0)
				full = (Real)oreNode->getBoxesStored() / (Real)oreNode->getStartingBoxes();
			const char *old = GGC_LOGIC_ENV("GGC_RA3_NODE_LOOK_OLD");
			if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
			{
				showPart(now, full);
				full = -1;
			}
		}
		else if (const SupplyWarehouseDockUpdate *w = static_cast<const SupplyWarehouseDockUpdate *>(obj->findUpdateModule(warehouseKey)))
		{
			if (w->getStartingBoxes() > 0)
				full = (Real)w->getBoxesStored() / (Real)w->getStartingBoxes();
		}
		else if (const AIUpdateInterface *ai = obj->getAI())
			if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
			{
				// OpenCNC (Playtest-6 #1, 0x71C8D0 -> 0x5292B0, E1) a miner's load as the original shows it: CARRYING with any,
				// MONEY_STORED_AMOUNT_1..4 all set at once (> 0, >= 1/4, >= 1/2, >= 3/4 of its DeliveryCapacity), from what
				// its load is worth frame by frame (the mine's loading, the refinery's unloading; the Japanese miner has
				// AMOUNT_1 only); GGC_RA3_MINER_DOCK_ORE_DRAW_OLD=1: one of them by the boxes, as before
				const RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of(obj);
				if (minerDockOreDrawOn() && miner != nullptr && miner->getDeliveryCapacity() > 0)
				{
					const Real load = (Real)miner->getCargoValue() / (Real)miner->getDeliveryCapacity();
					showPart(now, load);
				}
				else if (truck->getMaxBoxes() > 0)
					full = (Real)truck->getNumberBoxes() / (Real)truck->getMaxBoxes();
			}
		if (full > 0)
			now.set(full > 0.75f ? MODELCONDITION_MONEY_STORED_AMOUNT_4 : full > 0.5f ? MODELCONDITION_MONEY_STORED_AMOUNT_3 :
			        full > 0.25f ? MODELCONDITION_MONEY_STORED_AMOUNT_2 : MODELCONDITION_MONEY_STORED_AMOUNT_1);
	}
	// OpenCNC (multi-game 1.3.10b): Command & Conquer 3's and Kane's Wrath's FLYING: in the air (an airborne target: the
	// Shadows on their gliders, the Orcas); LOCOMOTOR_NORMAL_UPGRADED: with its upgraded locomotor set (the Shadows'
	// gliders open)
	if (obj && TheGlobalData->m_ra3Only && Sage::structuredGame(Sage::currentGame()))
	{
		if (obj->isAirborneTarget())
			now.set(MODELCONDITION_FLYING);
		if (const AIUpdateInterface *ai = obj->getAI())
		{
			if (ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL_UPGRADED)
				now.set(MODELCONDITION_LOCOMOTOR_NORMAL_UPGRADED);
		}
	}
	if (obj && TheGlobalData->m_ra3Only)
	{
		if (const AIUpdateInterface *ai = obj->getAI())
		{
			// OpenCNC (Soviet Playtest-20 S15: retail bit 394 LOCOMOTOR_TAXIING, 0x00BE0F20)
			// Suppresses MiG (SovietFighterAircraft) airborne hover/sway idle animation while parked/taxiing on airfield!
			const char *migParkedOld = GGC_LOGIC_ENV("GGC_RA3_MIG_PARKED_ANIM_OLD");
			if (!(migParkedOld != nullptr && migParkedOld[0] == '1') && ai->getCurLocomotorSetType() == LOCOMOTORSET_TAXIING)
				now.set(MODELCONDITION_LOCOMOTOR_TAXIING);
		}
	}
	if (const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr)
		if (const Object *victim = ai->getCurrentVictim())
			if (victim->isAirborneTarget())
				now.set(MODELCONDITION_AIM_HIGH);
	static const ModelConditionFlagType FIRING[3] = {MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C};
	static const ModelConditionFlagType PREATTACK[3] = {MODELCONDITION_PREATTACK_A, MODELCONDITION_PREATTACK_B, MODELCONDITION_PREATTACK_C};
	static const ModelConditionFlagType BETWEEN[3] = {MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
	                                             MODELCONDITION_BETWEEN_FIRING_SHOTS_C};
	static const ModelConditionFlagType RELOADING[3] = {MODELCONDITION_RELOADING_A, MODELCONDITION_RELOADING_B, MODELCONDITION_RELOADING_C};
	static const ModelConditionFlagType OR_PREATTACK[3] = {MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
	                                                  MODELCONDITION_FIRING_OR_PREATTACK_C};
	static const ModelConditionFlagType OR_RELOADING[3] = {MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_FIRING_OR_RELOADING_B,
	                                                  MODELCONDITION_FIRING_OR_RELOADING_C};
	for (Int k = 0; k < 3; ++k)
	{
		if (now.test(FIRING[k]) || now.test(PREATTACK[k]))
			now.set(OR_PREATTACK[k]);
		if (now.test(FIRING[k]) || now.test(BETWEEN[k]) || now.test(RELOADING[k]))
			now.set(OR_RELOADING[k]);
	}
	return now;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::setTimedModelCondition(Drawable *draw, ModelConditionFlagType mc, UnsignedInt untilFrame)
{
	RA3DrawableExtension &x = make(draw);
	x.m_timedModelCondition = mc;
	x.m_timedModelConditionUntil = untilFrame;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 ANIM_PAUSE: R51-78 = r51_result_C-cont2, 51E010 / 90EDAE / 8EED80, E2; the
	user's 12-13 playtest no. 28: a unit frozen full stops its animation) see the header. 8EED80 keeps the frame it stops at and goes on from
	it (RA3ModelDraw: its clock not advanced meanwhile). GGC_RA3_ANIM_PAUSE_OLD=1 (and rules 2 / 3): TRUE, as before (Red Alert 3's draws
	never stopped) */
//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::mayAnimate( const Drawable *draw, Bool requirePower )
{
	static const Bool old = getenv("GGC_RA3_ANIM_PAUSE_OLD") && getenv("GGC_RA3_ANIM_PAUSE_OLD")[0] == '1';
	const Object *obj = draw->getObject();
	// (51E010, E1) what its script has unpowered (+1136's 2), for a draw module that needs power; one its player switched off (107). And only
	// USER_PARALYZED (type 1) stops it, PARALYZED (type 4) does not: status 145 goes with the first. GGC_RA3_ANIM_STOPS_OLD=1: as before
	static const Bool stopsOld = getenv("GGC_RA3_ANIM_STOPS_OLD") && getenv("GGC_RA3_ANIM_STOPS_OLD")[0] == '1';
	const Bool stops = !stopsOld && !Sage::tiberiumGame();
	if (old || obj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return TRUE;
	if (stops && requirePower && obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED))
		return FALSE;
	if (!obj->isDisabled())
		return TRUE;
	static const Bool pantOld = getenv("GGC_RA3_PANT_ANIM_OLD") && getenv("GGC_RA3_PANT_ANIM_OLD")[0] == '1';
	if (!pantOld && draw->getModelConditionFlags().anyIntersectionWith(MAKE_MODELCONDITION_MASK5(
		MODELCONDITION_PACKING_TYPE_1,
		MODELCONDITION_STUNNED_FLAILING,
		MODELCONDITION_IMPENDING_DOOM,
		MODELCONDITION_BUILD_VARIATION_ONE,
		MODELCONDITION_BUILD_VARIATION_TWO)))
		return TRUE;
	static const Int s_userParalyzed = RA3WeaponStatuses::statusIndex("USER_PARALYZED"), s_switchedOff = RA3WeaponStatuses::statusIndex("USER_POWERED_DOWN");
	if (stops && s_switchedOff >= 0 && RA3WeaponStatuses::isOn(obj, s_switchedOff))
		return FALSE;
	const Bool paralyzed = stops && s_userParalyzed >= 0 ? RA3WeaponStatuses::isOn(obj, s_userParalyzed) : obj->isDisabledByType(DISABLED_PARALYZED);
	if (obj->isDisabledByType(DISABLED_EMP) || paralyzed || obj->isDisabledByType(DISABLED_UNMANNED))
		return FALSE;
	return !(requirePower && obj->isDisabledByType(DISABLED_UNDERPOWERED));
}

//-------------------------------------------------------------------------------------------------
// weapons and bones
//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::weaponFired(WeaponSlotType wslot, Int specificBarrelToUse)
{
	if (wslot >= 0 && wslot < RA3_WEAPONSLOT_COUNT)
		m_lastFiredBarrel[wslot] = specificBarrelToUse >= 0 ? specificBarrelToUse : 0;
}

//-------------------------------------------------------------------------------------------------
Int RA3DrawableExtension::lastFiredBarrel(const Drawable *draw, WeaponSlotType wslot)
{
	const RA3DrawableExtension *x = get(draw);
	return x && wslot >= 0 && wslot < RA3_WEAPONSLOT_COUNT ? x->m_lastFiredBarrel[wslot] : 0;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::kick(Drawable *draw, Real amount, Real angle)
{
	if (amount == 0.0f)
		return;
	// adjust from absolute to relative.
	if (draw->getObject())
		angle -= draw->getObject()->getOrientation();
	// flip direction 180 degrees.
	angle += PI;
	if (DrawableLocoInfo *loco = locoInfoOf(draw))
	{
		loco->m_accelerationPitchRate += amount * Cos(angle);
		loco->m_accelerationRollRate += amount * Sin(angle);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::applyBounce(Drawable *draw, Real bounceAmount, Real bounceAngle)
{
	kick(draw, bounceAmount, bounceAngle);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::handleWeaponFireFX(Drawable *draw, WeaponSlotType wslot, Int specificBarrelToUse, const FXList *fxl, Real weaponSpeed,
	Real recoilAmount, Real recoilAngle, const Coord3D *victimPos, Real damageRadius, const SageFXList *ra3Fxl)
{
	// 51AF20 (E1): the kick (51AEB0), then the first module that shows the shot
	if (RA3DrawableExtension *x = get(draw))
		x->weaponFired(wslot, specificBarrelToUse);
	kick(draw, recoilAmount, recoilAngle);

	Bool shown = FALSE;
	for (DrawModule **module = draw->getDrawModules(); *module != nullptr && !shown; ++module)
	{
		if (WeaponBoneDrawInterface *model = (*module)->getWeaponBoneDrawInterface())
			shown = model->handleWeaponFireFX(wslot, specificBarrelToUse, ra3Fxl, weaponSpeed, victimPos, damageRadius);
		else if (ObjectDrawInterface *zhModel = (*module)->getObjectDrawInterface())	// (a Generals object with one of its weapons)
			shown = zhModel->handleWeaponFireFX(wslot, specificBarrelToUse, fxl, weaponSpeed, victimPos, damageRadius);
	}
	return shown;
}

//-------------------------------------------------------------------------------------------------
Int RA3DrawableExtension::launchTurretPivot(const Drawable *draw, WeaponSlotType wslot, Coord3D *turretPos)
{
	for (const DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
	{
		const WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		const Int r = wi ? wi->getLaunchTurretPivot(draw->getModelConditionFlags(), wslot, turretPos) : -1;
		if (r >= 0)
			return r;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1; claude_docs/pkg10_1205.md) see the header: the module
	* the BuildingDestruction names (no name: the first, 6E1E20), its default states; none there: no bones */
Int RA3DrawableExtension::defaultBonePositions(const Drawable *draw, Int drawIndex, const char *boneNamePrefix, Coord3D *positions, Matrix3D *transforms, Int maxBones)
{
	const Int want = drawIndex >= 0 ? drawIndex : 0;
	for (const DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
	{
		const WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		if (wi && wi->getDrawIndex() == want)
			return wi->getRestBonePositionsFor(ModelConditionFlags(), boneNamePrefix, 1, positions, transforms, maxBones);
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
// tint and opacity
//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::hasTintStatus() const
{
	return m_drawable->testTintStatus(TINT_STATUS_DISABLED) || m_drawable->testTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE) ||
	       m_drawable->testTintStatus(TINT_STATUS_FRENZY) || m_drawable->testTintStatus(TINT_STATUS_UNMANNED);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::hasActiveTint() const
{
	const TintEnvelope *tint = colorTintOf(m_drawable);
	return hasTintStatus() || (tint != nullptr && tint->isEffective());
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::playCustomTint( Drawable *draw, const RGBColor *multColor, Real preSec, Real postSec, Real sustainSec, Real frequency, Real amplitude )
{
	RA3DrawableExtension &x = make(draw);
	if (tintLadderOn())
	{
		// (6DCAE0, E1) not while one waits; the seconds in whole client frames
		if (multColor == nullptr || x.m_tintAsked)
			return;
		const Real colour[3] = {multColor->red, multColor->green, multColor->blue};
		askTint(draw, colour, (UnsignedInt)(30.0f * preSec), (UnsignedInt)(30.0f * postSec), (UnsignedInt)(30.0f * sustainSec), frequency, amplitude);
		return;
	}
	if (!multColor || x.hasActiveTint())
		return;
	TintEnvelope *&tint = colorTintOf(draw);
	if (tint == nullptr)
		tint = newInstance(TintEnvelope);
	// Retail 0x006DCAE0 / 0x0052E280: shaders multiply by (1 + envelopeColor), so retail multiplicative (R,G,B) -> delta (R-1, G-1, B-1);
	// TintEnvelope steps at 30 client Hz (stepMult = 2.0f at 15Hz logic, matching selection flash 0x0053A730).
	RGBColor delta;
	delta.red   = multColor->red   - 1.0f;
	delta.green = multColor->green - 1.0f;
	delta.blue  = multColor->blue  - 1.0f;
	x.m_customTintBaseDelta = delta;
	x.m_customTintFreq = frequency;
	x.m_customTintAmp = amplitude;
	x.m_customTintPhase = 0.0f;
	x.m_customTintActive = TRUE;
	const UnsignedInt attackFrames  = (UnsignedInt)ceilf(std::max(0.0f, preSec) * 30.0f);
	const UnsignedInt decayFrames   = std::max<UnsignedInt>(1u, (UnsignedInt)ceilf(std::max(0.0f, postSec) * 30.0f));
	const UnsignedInt sustainFrames = (UnsignedInt)ceilf(std::max(0.0f, sustainSec) * 30.0f);
	tint->play(&delta, attackFrames, decayFrames, sustainFrames);
}

//-------------------------------------------------------------------------------------------------
/** 51B0C0 with the tint's bit 0x80 (E1, by 7CEB90): toward that colour, times its own, over so many client frames, and it stays until
	* clearCustomTint, whatever tint it had */
void RA3DrawableExtension::keepTint(Drawable *draw, const RGBColor &multColor, UnsignedInt attackFrames)
{
	if (tintLadderOn())
	{
		const Real colour[3] = {multColor.red, multColor.green, multColor.blue};
		askTint(draw, colour, attackFrames, 0, SUSTAIN_INDEFINITELY, 0.0f, 0.0f);
		return;
	}
	RA3DrawableExtension &x = make(draw);
	TintEnvelope *&tint = colorTintOf(draw);
	if (tint == nullptr)
		tint = newInstance(TintEnvelope);
	x.m_customTintBaseDelta.red = multColor.red - 1.0f;
	x.m_customTintBaseDelta.green = multColor.green - 1.0f;
	x.m_customTintBaseDelta.blue = multColor.blue - 1.0f;
	x.m_customTintFreq = 0.0f;
	x.m_customTintAmp = 0.0f;
	x.m_customTintActive = TRUE;
	tint->play(&x.m_customTintBaseDelta, attackFrames, 1, SUSTAIN_INDEFINITELY);
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::clearCustomTint(Drawable *draw)
{
	RA3DrawableExtension *x = get(draw);
	if (x != nullptr && tintLadderOn())
	{
		// (525FC0 with 0x80, E1) whatever tint is on goes back
		x->m_tintAsked = FALSE;
		if (TintEnvelope *tint = colorTintOf(draw))
			tint->m_envState = TintEnvelope::ENVELOPE_STATE_DECAY;
		return;
	}
	if (!x || !x->m_customTintActive)
		return;
	x->m_customTintActive = FALSE;
	x->m_customTintFreq = 0.0f;
	x->m_customTintAmp = 0.0f;
	if (TintEnvelope *tint = colorTintOf(draw))
		if (!x->hasTintStatus())
			tint->release();
}

//-------------------------------------------------------------------------------------------------
// The tints of 1.12 (E1): 52E280 chooses, 529450 begins one, 529500 is a client frame of it, 5261A0 and 51FBC0 what it does to the
// colour. Its colours are multiplied, ours (TintEnvelope) are those less one. GGC_RA3_TINT_LADDER_OLD=1: Zero Hour's
//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::tintLadderOn()
{
	static const Bool s_old = getenv("GGC_RA3_TINT_LADDER_OLD") != nullptr && getenv("GGC_RA3_TINT_LADDER_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

namespace
{
const Real TINT_NEAR = 0.001f;		// (of the squared way: 529450, 529500)
const Real TINT_DISABLED[3] = {0.25f, 0.25f, 0.25f};		// CAD734
const Real TINT_CLONED[3] = {1.8f, 1.5f, 1.7f};				// CAD74C
const Real TINT_UNMANNED[3] = {0.8f, 0.8f, 0.8f};			// CAD758
const Real TINT_REFUSED[3] = {1.0f, 0.0f, 0.0f};			// CC9EB0

enum { TINT_BIT_DISABLED = 0x01, TINT_BIT_CLONED = 0x10, TINT_BIT_ASKED = 0x20, TINT_BIT_UNMANNED = 0x40 };
}

TintEnvelope &RA3DrawableExtension::tintEnvelope()
{
	TintEnvelope *&tint = colorTintOf(m_drawable);
	if (tint == nullptr)
		tint = newInstance(TintEnvelope);
	return *tint;
}

void RA3DrawableExtension::playEnvelope(TintEnvelope &e, const Real colour[3], UnsignedInt attack, UnsignedInt decay, UnsignedInt sustain, Real frequency, Real amplitude)
{
	e.m_peakColor.Set(colour[0] - 1.0f, colour[1] - 1.0f, colour[2] - 1.0f);
	e.m_attackRate = (e.m_peakColor - e.m_currentColor) * (1.0f / (Real)std::max(attack, 1u));
	e.m_decayRate = e.m_peakColor * (-1.0f / (Real)std::max(decay, 1u));
	e.m_sustainCounter = sustain;
	e.m_envState = TintEnvelope::ENVELOPE_STATE_ATTACK;
	e.m_affect = TRUE;
	if ((e.m_currentColor - e.m_peakColor).Length2() <= TINT_NEAR)
		e.m_envState = TintEnvelope::ENVELOPE_STATE_SUSTAIN;
	m_tintFrequency = frequency;
	m_tintAmplitude = amplitude;
}

void RA3DrawableExtension::stepEnvelope(TintEnvelope &e)
{
	switch (e.m_envState)
	{
		case TintEnvelope::ENVELOPE_STATE_REST:
			e.m_currentColor.Set(0.0f, 0.0f, 0.0f);
			e.m_affect = FALSE;
			break;
		case TintEnvelope::ENVELOPE_STATE_ATTACK:
		{
			const Real left = (e.m_currentColor - e.m_peakColor).Length2();
			if (left > TINT_NEAR && e.m_attackRate.Length2() <= left)
			{
				e.m_currentColor += e.m_attackRate;
				e.m_affect = TRUE;
			}
			else
				e.m_envState = e.m_sustainCounter > 0.0 ? TintEnvelope::ENVELOPE_STATE_SUSTAIN : TintEnvelope::ENVELOPE_STATE_DECAY;
			break;
		}
		case TintEnvelope::ENVELOPE_STATE_DECAY:
		{
			const Real left = e.m_currentColor.Length2();
			if (left <= TINT_NEAR || e.m_decayRate.Length2() > left)
			{
				e.m_envState = TintEnvelope::ENVELOPE_STATE_REST;
				e.m_affect = FALSE;
			}
			else
			{
				e.m_currentColor += e.m_decayRate;
				e.m_affect = TRUE;
			}
			break;
		}
		case TintEnvelope::ENVELOPE_STATE_SUSTAIN:
			if (e.m_sustainCounter > 0.0)
				e.m_sustainCounter -= 1.0;
			else
				e.m_envState = TintEnvelope::ENVELOPE_STATE_DECAY;
			break;
	}
}

/** 52E280: only when one of them came or went. A clone's and an asked one are played once, and with them all the others are forgotten (the
	* original's own: a pilotless vehicle struck by a TintObjectsNugget loses its 0.8). Its bit 8 (the clone's colour, pulsing) nothing sets */
void RA3DrawableExtension::chooseTint()
{
	static const Int cloned = RA3WeaponStatuses::statusIndex("CLONED");
	const Object *obj = m_drawable->getObject();
	if (!m_cloneSeen && obj != nullptr && cloned >= 0 && RA3WeaponStatuses::isOn(obj, cloned))
	{
		// (784320, 716E00) for its player and his allies
		const Player *me = ThePlayerList->getLocalPlayer();
		m_cloneSeen = TRUE;
		m_cloneTint = me != nullptr && (obj->getControllingPlayer() == me || me->getRelationship(obj->getTeam()) == ALLIES);
	}
	const UnsignedInt now = (m_drawable->testTintStatus(TINT_STATUS_DISABLED) ? TINT_BIT_DISABLED : 0) | (m_cloneTint ? TINT_BIT_CLONED : 0) |
		(m_tintAsked ? TINT_BIT_ASKED : 0) | (m_drawable->testTintStatus(TINT_STATUS_UNMANNED) ? TINT_BIT_UNMANNED : 0);
	if (now == m_tintShown)
		return;
	m_tintShown = now;
	TintEnvelope &e = tintEnvelope();
	if (now & TINT_BIT_DISABLED)
	{
		playEnvelope(e, TINT_DISABLED, 30, 30, SUSTAIN_INDEFINITELY, 0.0f, 0.0f);
	}
	else if (now & (TINT_BIT_CLONED | TINT_BIT_ASKED))
	{
		if (now & TINT_BIT_CLONED)
			playEnvelope(e, TINT_CLONED, 30, 30, 9999999, 0.0f, 0.0f);
		else
			playEnvelope(e, m_askedColour, m_askedAttack, m_askedDecay, m_askedSustain, m_askedFrequency, m_askedAmplitude);
		m_cloneTint = FALSE;
		m_tintAsked = FALSE;
		m_drawable->clearTintStatus(TINT_STATUS_UNMANNED);
		m_tintShown = 0;
	}
	else if (now & TINT_BIT_UNMANNED)
	{
		playEnvelope(e, TINT_UNMANNED, 30, 30, SUSTAIN_INDEFINITELY, 0.0f, 0.0f);
	}
	else
	{
		e.m_envState = TintEnvelope::ENVELOPE_STATE_DECAY;
	}
}

Bool RA3DrawableExtension::stepTint()
{
	if (!tintLadderOn())
		return FALSE;
	chooseTint();
	if (TintEnvelope *tint = colorTintOf(m_drawable))
		for (Int k = 0; k < m_clientSteps; ++k)
			stepEnvelope(*tint);
	return TRUE;
}

Bool RA3DrawableExtension::tintOf(const Drawable *draw, Real out[3])
{
	if (!tintLadderOn())
		return FALSE;
	out[0] = out[1] = out[2] = 1.0f;
	const TintEnvelope *tint = colorTintOf(const_cast<Drawable *>(draw));
	if (tint == nullptr || !tint->m_affect)
		return TRUE;
	Real wave = 1.0f;
	const RA3DrawableExtension *x = get(draw);
	if (x != nullptr && x->m_tintFrequency != 0.0f && x->m_tintAmplitude != 0.0f)
		wave = sinf((Real)TheGameLogic->getFrame() * x->m_tintFrequency) * x->m_tintAmplitude * 0.5f + 0.5f;
	out[0] = (tint->m_currentColor.X + 1.0f) * wave;
	out[1] = (tint->m_currentColor.Y + 1.0f) * wave;
	out[2] = (tint->m_currentColor.Z + 1.0f) * wave;
	return TRUE;
}

void RA3DrawableExtension::askTint(Drawable *draw, const Real colour[3], UnsignedInt attack, UnsignedInt decay, UnsignedInt sustain, Real frequency, Real amplitude)
{
	RA3DrawableExtension &x = make(draw);
	for (Int k = 0; k < 3; ++k)
		x.m_askedColour[k] = colour[k];
	x.m_askedAttack = attack;
	x.m_askedDecay = decay;
	x.m_askedSustain = sustain;
	x.m_askedFrequency = frequency;
	x.m_askedAmplitude = amplitude;
	x.m_tintAsked = TRUE;
}

void RA3DrawableExtension::tintPlaced(Drawable *draw, Bool refused)
{
	if (!tintLadderOn())
	{
		static const RGBColor s_red = {1.0f, 0.0f, 0.0f};
		draw->colorTint(refused ? &s_red : nullptr);
		return;
	}
	RA3DrawableExtension &x = make(draw);
	if (refused)
		x.playEnvelope(x.tintEnvelope(), TINT_REFUSED, 0, 0, SUSTAIN_INDEFINITELY, 0.0f, 0.0f);
	else
		x.tintEnvelope().m_envState = TintEnvelope::ENVELOPE_STATE_REST;
}

//-------------------------------------------------------------------------------------------------
// How stealth looks (E1): 52E8E0 a new look, 532AC0 a client frame of it, 51B360 the going and the coming back.
// GGC_RA3_STEALTH_FADE_OLD=1: at once, and as clear as Zero Hour's
//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::stealthFadeOn()
{
	static const Bool s_old = getenv("GGC_RA3_STEALTH_FADE_OLD") != nullptr && getenv("GGC_RA3_STEALTH_FADE_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

static const Int STEALTH_HIDE_FRAMES = 22;		// (51B360) 30 a second for 0.75 (CAF8EC)

static Int stealthCycle()
{
	return std::max(1, SageUnitAISettings::get().m_invisibilityOpacityCycleFrames);	// (CE9808 + 76)
}

void RA3DrawableExtension::showStealth(Drawable *draw, StealthLookType look)
{
	RA3DrawableExtension &x = make(draw);
	if (x.m_stealthShown == look)
		return;
	const Bool hid = x.m_stealthShown == STEALTHLOOK_INVISIBLE, hides = look == STEALTHLOOK_INVISIBLE;
	x.m_stealthShown = look;
	x.m_stealthFrom = x.m_stealthNow;
	x.m_stealthLeft = stealthCycle();
	x.m_stealthLow = x.m_stealthHigh = 1.0f;
	if (look == STEALTHLOOK_VISIBLE_FRIENDLY || look == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED)
	{
		RA3UIData::invisibilityOpacity(draw->getTemplate(), x.m_stealthLow, x.m_stealthHigh);
		x.m_stealthLow = std::min(x.m_stealthLow, x.m_stealthHigh);
	}
	if (hides != hid)
		x.m_hideLeft = STEALTH_HIDE_FRAMES;
	if (!hides)		// (else once it is gone: stepStealth)
		draw->setStealthLook(look);
}

void RA3DrawableExtension::stepStealth()
{
	if ((m_stealthShown == STEALTHLOOK_NONE && m_stealthLeft == 0 && m_hideLeft == 0) || m_clientSteps == 0 || !stealthFadeOn())
		return;
	const Object *obj = m_drawable->getObject();
	if (obj != nullptr && obj->isEffectivelyDead() && m_stealthShown != STEALTHLOOK_NONE)
		showStealth(m_drawable, STEALTHLOOK_NONE);
	const Int cycle = stealthCycle();
	for (Int k = 0; k < m_clientSteps; ++k)
	{
		const Real t = (Real)(cycle - m_stealthLeft) / (Real)cycle;
		if (m_stealthLow != m_stealthHigh)
		{
			const Int at = (Int)(TheGameLogic->getFrame() * 30 / LOGICFRAMES_PER_SECOND % cycle);
			const Real wave = sinf((Real)at / (Real)cycle * 2.0f * PI) * (m_stealthHigh - m_stealthLow) * 0.5f + (m_stealthHigh + m_stealthLow) * 0.5f;
			m_stealthNow = (1.0f - t) * m_stealthFrom + t * wave;
		}
		else if (m_stealthNow < 1.0f)
			m_stealthNow = (1.0f - t) * m_stealthFrom + t;
		if (m_stealthLeft > 0)
			--m_stealthLeft;
		if (m_hideLeft > 0 && --m_hideLeft == 0 && m_stealthShown == STEALTHLOOK_INVISIBLE)
			m_drawable->setStealthLook(STEALTHLOOK_INVISIBLE);
	}
	const Real gone = (Real)m_hideLeft / (Real)STEALTH_HIDE_FRAMES;
	m_drawable->setEffectiveOpacity(0.0f, m_stealthNow * (m_stealthShown == STEALTHLOOK_INVISIBLE ? gone : 1.0f - gone));
}

//-------------------------------------------------------------------------------------------------
const RGBColor &RA3DrawableExtension::getDisabledTint(const RGBColor &tint) const
{
	return TheGlobalData->m_ra3Only ? DISABLED_COLOR : tint;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::playTint()
{
	if (m_drawable->testTintStatus(TINT_STATUS_UNMANNED))
	{
		TintEnvelope *&tint = colorTintOf(m_drawable);
		if (tint == nullptr)
			tint = newInstance(TintEnvelope);
		tint->play( &UNMANNED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
		return TRUE;
	}
	return m_customTintActive;		// (a TintObjectsNugget's goes on)
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::tintUnchanged()
{
	if (hasTintStatus())
		m_customTintActive = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::updateColorTint(TintEnvelope &envelope)
{
	if (tintLadderOn())		// (stepTint)
		return;
	// (52E280, by 53A730 each client frame, E1: every tint's frames are client frames, 30 a second; GGC_RA3_TINT_STEPS_OLD=1: only a
	// TintObjectsNugget's)
	static const Bool s_stepsOld = getenv("GGC_RA3_TINT_STEPS_OLD") != nullptr && getenv("GGC_RA3_TINT_STEPS_OLD")[0] == '1';
	const Bool clientSteps = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		(m_customTintActive || (!s_stepsOld && !Sage::tiberiumGame()));
	envelope.update( clientSteps ? 2.0f : 1.0f );
	if (!m_customTintActive)
		return;
	if (!envelope.isEffective())
	{
		m_customTintActive = FALSE;
	}
	else if (m_customTintFreq > 0.0f && m_customTintAmp != 0.0f)
	{
		// Retail 0x0052E280: sinusoidal modulation around custom tint color during sustain/fade
		const Real dtSec = (1.0f / (Real)LOGICFRAMES_PER_SECOND);
		m_customTintPhase += dtSec * m_customTintFreq * 6.2831853f;
		const Real osc = 1.0f + sinf(m_customTintPhase) * m_customTintAmp;
		RGBColor modPeak;
		modPeak.red   = (m_customTintBaseDelta.red   + 1.0f) * osc - 1.0f;
		modPeak.green = (m_customTintBaseDelta.green + 1.0f) * osc - 1.0f;
		modPeak.blue  = (m_customTintBaseDelta.blue  + 1.0f) * osc - 1.0f;
		envelope.setModulatedColor(&modPeak);
	}
}

//-------------------------------------------------------------------------------------------------
/** (E273 SELECT_FLASH_MULT, 53A730: 30 client steps/s in RA3) */
Real RA3DrawableExtension::getFlashRate() const
{
	static const Bool flashMultOld = getenv("GGC_RA3_SELECT_FLASH_MULT_OLD") && getenv("GGC_RA3_SELECT_FLASH_MULT_OLD")[0] == '1';
	return !flashMultOld && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() ? 2.0f : 1.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::getFriendlyOpacity(Real &opacity) const
{
	const Object *obj = m_drawable->getObject();
	if( const RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of( obj ) )
		opacity = disguise->getFriendlyOpacity();
	else if( RA3InvisibilityManager::getCC3FriendlyOpacity( obj, opacity ) )
		return;
	else if( RA3WeaponStatuses::hasFieldInvisibilityGrant( obj ) )
		opacity = RA3WeaponStatuses::getFieldInvisibilityFriendlyOpacity( obj );
	else
		CC3Stealth::getFriendlyOpacity( obj, opacity );
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::setTimedOpacity(Drawable *draw, Real opacity, UnsignedInt untilFrame)
{
	RA3DrawableExtension &x = make(draw);
	x.m_timedOpacity = opacity;
	x.m_timedOpacityUntil = untilFrame;
}

Real RA3DrawableExtension::timedOpacity(const Drawable *draw)
{
	const RA3DrawableExtension *x = get(draw);
	return x && TheGameLogic && TheGameLogic->getFrame() < x->m_timedOpacityUntil ? x->m_timedOpacity : 1.0f;
}

//-------------------------------------------------------------------------------------------------
Int RA3DrawableExtension::createFXState(const Drawable *draw)
{
	const RA3DrawableExtension *x = get(draw);
	return x ? x->m_createFXState : 1;
}

void RA3DrawableExtension::setRiftShader(Drawable *draw, const Sage::Asset *shader) { make(draw).m_riftShader = shader; }

const Sage::Asset *RA3DrawableExtension::riftShader(const Drawable *draw)
{
	const RA3DrawableExtension *x = get(draw);
	return x ? x->m_riftShader : nullptr;
}

void RA3DrawableExtension::setBoneArcs(Drawable *draw, const std::vector<BoneArc> &arcs) { make(draw).m_boneArcs = arcs; }

const std::vector<RA3DrawableExtension::BoneArc> *RA3DrawableExtension::boneArcs(const Drawable *draw)
{
	const RA3DrawableExtension *x = get(draw);
	return x && !x->m_boneArcs.empty() ? &x->m_boneArcs : nullptr;
}

void RA3DrawableExtension::setStoreReplacementTemplate(Drawable *draw, const AsciiString &name) { make(draw).m_storeReplacementTemplate = name; }

const AsciiString &RA3DrawableExtension::storeReplacementTemplate(const Drawable *draw)
{
	const RA3DrawableExtension *x = get(draw);
	return x ? x->m_storeReplacementTemplate : AsciiString::TheEmptyString;
}

UnsignedInt RA3DrawableExtension::nextVoiceSelectUnderFireFrame(const Drawable *draw)
{
	const RA3DrawableExtension *x = get(draw);
	return x ? x->m_nextVoiceSelectUnderFireFrame : 0;
}

void RA3DrawableExtension::setNextVoiceSelectUnderFireFrame(Drawable *draw, UnsignedInt frame) { make(draw).m_nextVoiceSelectUnderFireFrame = frame; }

//-------------------------------------------------------------------------------------------------
// the body on its locomotor
//-------------------------------------------------------------------------------------------------
const RA3Locomotor *RA3DrawableExtension::getLocomotor() const
{
	const Object *obj = m_drawable->getObject();
	const RA3AIUpdateInterface *ai = obj ? RA3AIUpdateInterface::of(obj) : nullptr;
	return ai ? ai->getRA3CurLocomotor() : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::calcPhysicsXform(PhysicsXformInfo &info, Bool &calculated)
{
	const RA3Locomotor *locomotor = getLocomotor();
	if (locomotor == nullptr)
		return FALSE;
	calculated = TRUE;
	if (bodyPoseOn())
	{
		calcBodyPose(locomotor, info);
		return TRUE;
	}
	switch (locomotor->getAppearance())
	{
		case LOCO_WHEELS_FOUR:
			calcPhysicsXformWheelsOld(locomotor, info);
			break;
		case LOCO_TREADS:
			calcPhysicsXformTreadsOld(locomotor, info);
			break;
		case LOCO_HOVER:
		case LOCO_WINGS:
			calcPhysicsXformHoverOrWingsOld(locomotor, info);
			break;
		default:
			calculated = FALSE;
			break;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E92 11-30, AM-5) a top speed of 0 (an attribute modifier's SPEED 0: curSpeed / 0) */
Bool RA3DrawableExtension::skipsBounce(Real maxSpeed) const
{
	return maxSpeed <= 0.0f && SageAttributeModifierPool::zeroOn();
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::bodyPoseOn()
{
	static const Bool s_old = getenv("GGC_RA3_BODY_POSE_OLD") != nullptr && getenv("GGC_RA3_BODY_POSE_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** 535DD0 (E1): an object that is HELD has no pose, but while it docks */
Bool RA3DrawableExtension::posesWhileHeld() const
{
	return bodyPoseOn() && m_drawable->getModelConditionFlags().test(MODELCONDITION_DOCKING);
}

//-------------------------------------------------------------------------------------------------
/** 5296B0, by 78E560 each logic frame (E1): where its object is and was, the last three logic frames. An object put somewhere (745940)
	* has the new place in all three: ours says no such thing, so a way longer than Drawable::interpolateTransform draws counts as that */
void RA3DrawableExtension::trackPosition()
{
	const Object *obj = m_drawable->getObject();
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (obj == nullptr || (m_bankCount != 0 && m_bankFrame == frame))
		return;
	const Real PUT_THERE = 60.0f;
	const Coord3D now = *obj->getPosition();
	const Bool anew = m_bankCount == 0 || frame != m_bankFrame + 1 || sqr(now.x - m_bankPos[2].x) + sqr(now.y - m_bankPos[2].y) > sqr(PUT_THERE);
	m_bankPos[0] = anew ? now : m_bankPos[1];
	m_bankPos[1] = anew ? now : m_bankPos[2];
	m_bankPos[2] = now;
	m_bankCount = 3;
	m_bankFrame = frame;
}

//-------------------------------------------------------------------------------------------------
/** 519DA0 (E1): a new one's swings start anywhere, the ailerons' first */
DrawableLocoInfo *RA3DrawableExtension::bodyInfo()
{
	DrawableLocoInfo *&body = locoInfoOf(m_drawable);
	if (body == nullptr)
		body = newInstance(DrawableLocoInfo);
	if (!m_bodyInfoMade)
	{
		m_bodyInfoMade = TRUE;
		m_rollModulator = GameClientRandomValueReal(0.0f, 2.0f * PI);
		body->m_pitchModulator = GameClientRandomValueReal(0.0f, 2.0f * PI);
	}
	return body;
}

//-------------------------------------------------------------------------------------------------
static inline void holdWithin(Real &v, Real limit)
{
	if (v > limit)
		v = limit;
	else if (v < -limit)
		v = -limit;
}

//-------------------------------------------------------------------------------------------------
static inline Real arcSine(Real v)
{
	return asinf(v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v));
}

//-------------------------------------------------------------------------------------------------
/** 987FE0 with 987B70 (E1): half the length and the width of all its shapes (the object's +308 and +312: the further end each way), and
	* 985C70 how high the highest is over its place */
struct BodyExtents
{
	Real length = 0.0f;
	Real width = 0.0f;
	Real top = 0.0f;

	explicit BodyExtents(const Object *obj)
	{
		const GeometryInfo &geom = obj->getGeometryInfo();
		Coord3D at = { 0.0f, 0.0f, 0.0f };
		if (geom.getShapes() == nullptr)
			add(geom, at);
		else
			for (Int i = 0; i < geom.getShapeCount(); ++i)
			{
				GeometryInfo shape = geom;
				const Coord3D origin = { 0.0f, 0.0f, 0.0f };
				geom.placeShape(i, origin, 0.0f, shape, at);
				add(shape, at);
			}
	}
	void add(const GeometryInfo &shape, const Coord3D &at)
	{
		const Real x = shape.getMajorRadius(), y = shape.getGeomType() == GEOMETRY_BOX ? shape.getMinorRadius() : x;
		length = std::max(length, (Real)fabs(at.x) + x);
		width = std::max(width, (Real)fabs(at.y) + y);
		top = std::max(top, at.z + shape.getMaxHeightAbovePosition());
	}
};

//-------------------------------------------------------------------------------------------------
/** 525AA0 (E1): how the ground lies under it, its pitch and roll. With UseTerrainSmoothing by its four corners, half its geometry's
	* extents out (the object's +308 and +312, 987FE0: its box's half sizes): the water's surface there, else the ground of its layer, a
	* SEA_LEVEL one's lower by its height (+68) and its blend (+84); a crushed one's bump on it (6EF990), at most (extents) / 2 over it. A
	* corner further off than that before the bump, or no smoothing: the ground's normal under its middle */
static void groundUnder(const Object *obj, const BodyExtents &size, const RA3Locomotor *locomotor, const Coord3D *pos, const Coord3D *dir, Real &pitch, Real &roll)
{
	const RA3LocomotorTemplate *t = locomotor->getLocomotorTemplate();
	Coord3D n;
	Bool corners = FALSE;
	if (t->getRA3UseTerrainSmoothing())
	{
		const Real reach = (size.length + size.width) * 0.5f;
		const Int SEA_LEVEL = 1;	// (RA3LocomotorTemplate.cpp, kRA3LocoZNames)
		const Real lower = t->getRA3BehaviorZ() == SEA_LEVEL ? locomotor->ra3HeightBlend() + locomotor->getPreferredHeight() : 0.0f;
		// rear left, rear right, front left, front right
		static const Real ALONG[4] = { -0.5f, -0.5f, 0.5f, 0.5f };
		static const Real LEFT[4] = { 0.5f, -0.5f, 0.5f, -0.5f };
		Coord3D c[4];
		corners = TRUE;
		for (Int i = 0; i < 4; ++i)
		{
			const Real along = ALONG[i] * size.length, left = LEFT[i] * size.width;
			c[i].x = pos->x + along * dir->x - left * dir->y;
			c[i].y = pos->y + along * dir->y + left * dir->x;
			c[i].z = pos->z;
			Real z = 0.0f;
			if (!TheTerrainLogic->isUnderwater(c[i].x, c[i].y, &z))
				z = TheTerrainLogic->getLayerHeight(c[i].x, c[i].y, obj->getLayer()) - lower;
			if (fabs(z - obj->getPosition()->z) > reach)
				corners = FALSE;
			z += RA3Crush::bumpAt(obj, c[i]);
			c[i].z = z > obj->getPosition()->z + reach ? obj->getPosition()->z + reach : z;
		}
		if (corners)
		{
			// the normals of the two triangles at the rear left and the front right corner, added
			auto add = [&n](const Coord3D &o, const Coord3D &a, const Coord3D &b)
			{
				const Coord3D u = { a.x - o.x, a.y - o.y, a.z - o.z }, v = { b.x - o.x, b.y - o.y, b.z - o.z };
				n.x += u.y * v.z - u.z * v.y;
				n.y += u.z * v.x - u.x * v.z;
				n.z += u.x * v.y - u.y * v.x;
			};
			n.zero();
			add(c[0], c[1], c[2]);
			add(c[3], c[2], c[1]);
			const Real len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
			const Real inv = len == 0.0f ? 0.0f : 1.0f / len;
			n.x *= inv;
			n.y *= inv;
		}
	}
	if (!corners)
	{
		n.x = n.y = 0.0f;
		n.z = 1.0f;
		TheTerrainLogic->getLayerHeight(pos->x, pos->y, obj->getLayer(), &n);
	}
	pitch = arcSine(n.x * dir->x + n.y * dir->y);
	roll = arcSine(n.y * dir->x - n.x * dir->y);
}

//-------------------------------------------------------------------------------------------------
/** The push its speeding up and slowing down gives it, along its way of the last logic frame (526BD0, 5262D0). moved: that way. The
	* model conditions of the object say which (777DC0) */
static Bool wayOf(const Coord3D &moved, Real &x, Real &y)
{
	x = moved.x;
	y = moved.y;
	const Real d2 = moved.z * moved.z + moved.y * moved.y + moved.x * moved.x;
	if (d2 <= 0.0001f)
		return FALSE;
	const Real inv = 1.0f / sqrtf(d2);
	x *= inv;
	y *= inv;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 51A2D0 (E1): the turn's pull on its yaw. No locomotor in the data has a YawStiffness */
static void pullYaw(const RA3LocomotorTemplate *t, DrawableLocoInfo *body, Real pull)
{
	if (t->getRA3YawStiffness() == 0.0f || t->getRA3YawDamping() == 0.0f)
		return;
	body->m_yaw += t->getRA3YawStiffness() * pull;
	body->m_yaw *= 1.0f - t->getRA3YawDamping();
	holdWithin(body->m_yaw, PI / 2.0f);
}

//-------------------------------------------------------------------------------------------------
/** 51A220 (E1): the ailerons' and the elevator's slow swings on top */
void RA3DrawableExtension::sway(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info)
{
	if (locomotor->getRA3AeleronCorrectionDegree() != 0.0f || locomotor->getRA3AeleronCorrectionRate() != 0.0f)
	{
		m_rollModulator += locomotor->getRA3AeleronCorrectionRate();
		info.m_totalRoll += Sin(m_rollModulator) * locomotor->getRA3AeleronCorrectionDegree();
	}
	if (locomotor->getElevatorCorrectionDegree() != 0.0f || locomotor->getElevatorCorrectionRate() != 0.0f)
	{
		body->m_pitchModulator += locomotor->getElevatorCorrectionRate();
		info.m_totalPitch += Cos(body->m_pitchModulator) * locomotor->getElevatorCorrectionDegree();
	}
}

//-------------------------------------------------------------------------------------------------
/** 532CA0 (E1): its pose by its locomotor's Appearance, once a client frame: 30 a second (CAF9D4), ours all of a logic frame's at once.
	* The other appearances (legs) have none */
void RA3DrawableExtension::calcBodyPose(const RA3Locomotor *locomotor, PhysicsXformInfo &info)
{
	const Int CLIENT_FRAMES_PER_SECOND = 30;
	info.m_totalPitch = info.m_totalRoll = info.m_totalYaw = info.m_totalZ = 0.0f;
	const Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;
	trackPosition();
	enum { FOUR_WHEELS = 1, HOVER = 2, HOVER_TANK = 3, WINGS = 4, TREADS = 7, SHIP = 8 };	// (AppearanceType, the XSD's order)
	const Int appearance = locomotor->getLocomotorTemplate()->getRA3Appearance();
	const Int steps = std::max(1, CLIENT_FRAMES_PER_SECOND / LOGICFRAMES_PER_SECOND);
	for (Int i = 0; i < steps; ++i)
	{
		info.m_totalPitch = info.m_totalRoll = info.m_totalYaw = info.m_totalZ = 0.0f;
		switch (appearance)
		{
			case FOUR_WHEELS:
			case TREADS:
				poseOnSuspension(locomotor, bodyInfo(), info);
				break;
			case HOVER:
			case HOVER_TANK:
			case WINGS:
				poseInAir(locomotor, bodyInfo(), info);
				break;
			case SHIP:
				poseOnWaves(locomotor, bodyInfo(), info);
				break;
			default:
				return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** 5269C0 (E1): over a tenth of its top speed a kick any of four ways, while its rates are small beside it; the ground's kind
	* (BounceKickTerrainMap) weighs the kick, not the test */
void RA3DrawableExtension::bounce(const RA3Locomotor *locomotor, DrawableLocoInfo *body, Real speed, Real topSpeed) const
{
	Real part = topSpeed <= 0.0001f ? 0.01f : speed / topSpeed;
	Real kick = locomotor->getBounceKick();		// (a frame's)
	if (!(0.25f * (kick * part) > fabs(body->m_pitchRate) && (kick * part) * 0.125f > fabs(body->m_rollRate)))
		return;
	part *= locomotor->getRA3BounceKickTerrainMult(m_drawable->getPosition());
	kick *= part;
	const Int way = GameClientRandomValue(0, 3);
	body->m_pitchRate += (way & 1) != 0 ? kick : -kick;
	body->m_rollRate += way >= 2 ? kick * 0.5f : -(kick * 0.5f);
}

//-------------------------------------------------------------------------------------------------
/** 526BD0 (E1, the way it speeds up E2): the body of FOUR_WHEELS and TREADS on its springs. pitch, roll: toward the ground's lie;
	* accelerationPitch, accelerationRoll: what speeding up and turning do to it. Its order: the bounce, the ground's springs, the push along
	* its way, that push's springs, the swings, the wheels, the height */
void RA3DrawableExtension::poseOnSuspension(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info)
{
	const Object *obj = m_drawable->getObject();
	const RA3LocomotorTemplate *t = locomotor->getLocomotorTemplate();
	const Coord3D *pos = m_drawable->getPosition();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Real pitchStiffness = locomotor->getPitchStiffness(), rollStiffness = locomotor->getRollStiffness();
	const Real pitchDamping = locomotor->getPitchDamping(), rollDamping = locomotor->getRollDamping();
	const Real wheelDrop = locomotor->getMaxWheelExtension();
	const BodyExtents size(obj);
	const Real speed = std::max(0.0f, RA3AIUpdateInterface::of(obj)->ra3LocomotorCurrentSpeed());

	Real groundPitch = 0.0f, groundRoll = 0.0f;
	groundUnder(obj, size, locomotor, pos, dir, groundPitch, groundRoll);

	if (obj->isAirborneTarget())
	{
		// in the air it keeps its pose; the rear wheels hang down once there is room for them
		if (locomotor->hasSuspension())
		{
			TWheelInfo &w = body->m_wheelInfo;
			w.m_framesAirborne = 0;
			++w.m_framesAirborneCounter;
			const Real over = pos->z - TheTerrainLogic->getLayerHeight(pos->x, pos->y, obj->getLayer());
			const Real hang = over <= -wheelDrop ? 0.0f : wheelDrop;
			w.m_rearLeftHeightOffset += (hang - w.m_rearLeftHeightOffset) * 0.5f;
			w.m_rearRightHeightOffset += (hang - w.m_rearRightHeightOffset) * 0.5f;
		}
		info.m_totalPitch = body->m_accelerationPitch + body->m_pitch;
		info.m_totalRoll = body->m_accelerationRoll + body->m_roll;
		return;
	}

	const Real topSpeed = locomotor->ra3TopSpeedNow(obj);
	if (speed > 0.1f * topSpeed)
		bounce(locomotor, body, speed, topSpeed);

	body->m_pitchRate += -((body->m_pitch - groundPitch) * pitchStiffness) - body->m_pitchRate * pitchDamping;
	body->m_rollRate += -((body->m_roll - groundRoll) * rollStiffness) - body->m_rollRate * rollDamping;
	body->m_pitch += body->m_pitchRate * t->getRA3UniformAxialDamping();
	body->m_roll += body->m_rollRate * t->getRA3UniformAxialDamping();

	// speeding up; slowing down or standing 0.8 of it the other way. (The original's: one that stands and moved less than 0.01 in the frame
	// has the y of that as its push, one that slows down over it none)
	const ModelConditionFlags &mc = m_drawable->getModelConditionFlags();
	const RA3Mover *mover = moverUnderWay(obj);
	const Coord3D moved = { m_bankPos[2].x - m_bankPos[1].x, m_bankPos[2].y - m_bankPos[1].y, m_bankPos[2].z - m_bankPos[1].z };
	Real pushX = 0.0f, pushY = 0.0f, x, y;
	if (mover != nullptr && mc.test(MODELCONDITION_ACCELERATE))
	{
		wayOf(moved, x, y);
		const Real accel = locomotor->ra3AccelPerStep(obj);
		pushX = x * accel;
		pushY = y * accel;
	}
	else if (speed == 0.0f || (mover != nullptr && mc.test(MODELCONDITION_DECELERATE)))
	{
		if (wayOf(moved, x, y))
		{
			const Real accel = locomotor->ra3AccelPerStep(obj) * -0.8f;
			pushX = x * accel;
			pushY = y * accel;
		}
		else
			pushY = y;
	}
	body->m_accelerationPitchRate -= (dir->y * pushY + dir->x * pushX) * locomotor->getForwardAccelCoef();

	// turning
	const Int turn = turnShownOf(mover);
	const Real radius = std::max(1.0f, locomotor->ra3FastTurnRadiusNow(obj));
	const Real pull = turn * (1.0f / radius * sqrtf(moved.z * moved.z + moved.y * moved.y + moved.x * moved.x));
	pullYaw(t, body, pull);

	body->m_accelerationPitchRate += -(body->m_accelerationPitch * pitchStiffness) - body->m_accelerationPitchRate * pitchDamping;
	body->m_accelerationPitch += body->m_accelerationPitchRate;
	body->m_accelerationRollRate -= pull * locomotor->getLateralAccelCoef();
	body->m_accelerationRollRate += -(body->m_accelerationRoll * rollStiffness) - body->m_accelerationRollRate * rollDamping;
	body->m_accelerationRoll += body->m_accelerationRollRate;

	info.m_totalPitch = body->m_accelerationPitch + body->m_pitch;
	info.m_totalRoll = body->m_accelerationRoll + body->m_roll;
	info.m_totalYaw = body->m_yaw;
	sway(locomotor, body, info);

	holdWithin(body->m_accelerationPitch, locomotor->getAccelPitchLimit());
	holdWithin(body->m_accelerationRoll, locomotor->getAccelPitchLimit());

	const Real offPitch = info.m_totalPitch - groundPitch;
	const Real pitchHeight = Sin(offPitch) * size.length;
	const Real rollHeight = Sin(info.m_totalRoll - groundRoll) * size.width;
	if (locomotor->hasSuspension())
		moveWheels(locomotor, body, pitchHeight, rollHeight);

	// up by a quarter of what it leans, more when it leans over 22.5 degrees
	Real divisor = 4.0f;
	const Real lean = fabs(offPitch);
	if (lean > PI / 8.0f)
		divisor = ((lean - PI / 8.0f) + PI / 2.0f) / lean;
	info.m_totalZ = 1.0f / divisor * (fabs(rollHeight) + fabs(pitchHeight));
}

//-------------------------------------------------------------------------------------------------
/** The end of 526BD0 (E1): the wheels of a body that leans by that much, front to rear and side to side: down on the lower side 3/4 of
	* it, up on the other a quarter; one going down goes half the way, none lower than MaximumWheelExtension. The front ones turn a tenth of
	* the way to WheelTurnAngle, the way its object's TURN_* condition says */
void RA3DrawableExtension::moveWheels(const RA3Locomotor *locomotor, DrawableLocoInfo *body, Real pitchHeight, Real rollHeight) const
{
	TWheelInfo &w = body->m_wheelInfo;
	w.m_framesAirborne = w.m_framesAirborneCounter;
	w.m_framesAirborneCounter = 0;

	const Object *obj = m_drawable->getObject();
	const RA3Mover *mover = moverUnderWay(obj);
	const Int turn = turnShownOf(mover);
	w.m_wheelAngle += (turn * locomotor->getWheelTurnAngle() - w.m_wheelAngle) * 0.1f;

	const Real UP = 0.25f, DOWN = 0.83333331f * 0.89999998f;
	const Real front = pitchHeight >= 0.0f ? pitchHeight * UP : pitchHeight * DOWN;
	const Real rear = pitchHeight >= 0.0f ? -(pitchHeight * DOWN) : -(pitchHeight * UP);
	const Real left = rollHeight > 0.0f ? rollHeight * UP : rollHeight * DOWN;
	const Real right = rollHeight > 0.0f ? -(rollHeight * DOWN) : -(rollHeight * UP);

	const Real lowest = locomotor->getMaxWheelExtension();
	auto move = [lowest](Real &wheel, Real to)
	{
		if (wheel > to)
			to = (to - wheel) * 0.5f + wheel;
		wheel = lowest > to ? lowest : to;
	};
	move(w.m_frontLeftHeightOffset, left + front);
	move(w.m_frontRightHeightOffset, right + front);
	move(w.m_rearLeftHeightOffset, left + rear);
	move(w.m_rearRightHeightOffset, right + rear);
}

//-------------------------------------------------------------------------------------------------
/** 51E800 (E1): HOVER, HOVER_TANK and WINGS only roll: into the bend of their way over the last three logic frames times
	* LateralVelocityRollFactor, at most 72 degrees, on the roll's spring. No pitch, no yaw, no swings (Rudder-, ElevatorCorrection) */
void RA3DrawableExtension::poseInAir(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info)
{
	const RA3LocomotorTemplate *t = locomotor->getLocomotorTemplate();
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame > m_bankTargetFrame)
	{
		const Coord3D &a = m_bankPos[0], &b = m_bankPos[1], &c = m_bankPos[2];
		m_bankTarget = ((b.y - a.y) * (c.x - b.x) - (c.y - b.y) * (b.x - a.x)) * t->getRA3LateralRollFactor();
		holdWithin(m_bankTarget, 1.2566371f);
		m_bankTargetFrame = frame;
	}
	body->m_rollRate += (m_bankTarget - body->m_roll) * locomotor->getRollStiffness() - body->m_rollRate * locomotor->getRollDamping();
	body->m_roll += body->m_rollRate * t->getRA3UniformAxialDamping();
	body->m_pitch = 0.0f;
	info.m_totalRoll = body->m_roll;
	holdWithin(body->m_accelerationPitch, locomotor->getAccelPitchLimit());
	holdWithin(body->m_accelerationRoll, locomotor->getAccelPitchLimit());
}

//-------------------------------------------------------------------------------------------------
/** 5262D0 (E1): a SHIP is its own cradle: each spring's pull times 1 - its damping, toward level, whatever the water. Its way is a client
	* frame's (CAF9D0 / CAF9D4), its speed pitches it too (ForwardVelocityPitchFactor), its turn counts 12 times. It lifts by 0.7 of what it
	* leans less half its height, if that is over 0 */
void RA3DrawableExtension::poseOnWaves(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info)
{
	const Object *obj = m_drawable->getObject();
	const RA3LocomotorTemplate *t = locomotor->getLocomotorTemplate();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Real pitchDamping = locomotor->getPitchDamping(), rollDamping = locomotor->getRollDamping();
	const Real pitchPull = (1.0f - pitchDamping) * locomotor->getPitchStiffness(), rollPull = (1.0f - rollDamping) * locomotor->getRollStiffness();
	const Real CLIENT_FRAME = 0.5f;

	// the push of its speeding up or slowing down (this way or that by DontNegateDeceleratePitchFactor)
	const ModelConditionFlags &mc = m_drawable->getModelConditionFlags();
	const RA3Mover *mover = moverUnderWay(obj);
	Coord3D moved = { m_bankPos[2].x - m_bankPos[1].x, m_bankPos[2].y - m_bankPos[1].y, m_bankPos[2].z - m_bankPos[1].z };
	Real pushX = 0.0f, pushY = 0.0f;
	const Bool faster = mover != nullptr && mc.test(MODELCONDITION_ACCELERATE);
	if (faster || (mover != nullptr && mc.test(MODELCONDITION_DECELERATE)))
	{
		wayOf(moved, pushX, pushY);
		Real accel = locomotor->ra3AccelPerStep(obj);
		if (!faster)
			accel *= locomotor->getRA3DontNegateDecelPitch() ? 0.8f : -0.8f;
		pushX *= accel;
		pushY *= accel;
	}
	moved.scale(CLIENT_FRAME);
	pushX *= CLIENT_FRAME;
	pushY *= CLIENT_FRAME;

	body->m_pitchRate += -(body->m_pitch * pitchPull) - body->m_pitchRate * pitchDamping;
	body->m_rollRate += -(body->m_roll * rollPull) - body->m_rollRate * rollDamping;
	body->m_pitch += body->m_pitchRate * t->getRA3UniformAxialDamping();
	body->m_roll += body->m_rollRate * t->getRA3UniformAxialDamping();
	body->m_accelerationPitchRate += -(body->m_accelerationPitch * pitchPull) - body->m_accelerationPitchRate * pitchDamping;
	body->m_accelerationPitch += body->m_accelerationPitchRate;
	body->m_accelerationRollRate += -(body->m_accelerationRoll * rollPull) - body->m_accelerationRollRate * rollDamping;
	body->m_accelerationRoll += body->m_accelerationRollRate;
	info.m_totalPitch = body->m_accelerationPitch + body->m_pitch;
	info.m_totalRoll = body->m_accelerationRoll + body->m_roll;

	if (!obj->isEffectivelyDead())
	{
		body->m_pitchRate -= (moved.x * dir->x + dir->y * moved.y) * locomotor->getForwardVelCoef();
		body->m_accelerationPitchRate -= (pushX * dir->x + dir->y * pushY) * locomotor->getForwardAccelCoef();
		const Int turn = turnShownOf(mover);
		const Real radius = std::max(1.0f, locomotor->ra3FastTurnRadiusNow(obj));
		const Real pull = turn * (1.0f / radius * sqrtf(moved.z * moved.z + moved.y * moved.y + moved.x * moved.x) * 12.0f);
		body->m_accelerationRollRate -= pull * locomotor->getLateralAccelCoef();
		pullYaw(t, body, pull);
	}
	holdWithin(body->m_accelerationPitch, locomotor->getAccelPitchLimit());
	holdWithin(body->m_accelerationRoll, locomotor->getAccelPitchLimit());
	sway(locomotor, body, info);
	info.m_totalYaw = body->m_yaw;

	const BodyExtents size(obj);
	info.m_totalZ = (fabs(Sin(info.m_totalRoll) * size.width) + fabs(Sin(info.m_totalPitch) * size.length)) * 0.69999999f - size.top * 0.5f;
	if (info.m_totalZ < 0.0f)
		info.m_totalZ = 0.0f;
}

#include "RA3DrawableExtensionOld.inl"

//-------------------------------------------------------------------------------------------------
// what is drawn over it
static Bool ra3UiSelCursorOverlayOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3ContainPipsRepairAnchorOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static void ra3GetInterpolatedHealthBoxPosition(const Drawable *draw, const Object *obj, Coord3D &p)
{
	obj->getHealthBoxPosition(p);
	if (ra3UiSelCursorOverlayOn() && draw != nullptr)
	{
		Coord3D interp;
		draw->getInterpolatedPosition(&interp);
		const Coord3D *raw = obj->getPosition();
		p.x += interp.x - raw->x;
		p.y += interp.y - raw->y;
		p.z += interp.z - raw->z;
	}
}

/// Retail 0x00527850 (called by 0x00528860 for structure Repair/Power/Infiltrated status icons):
/// pos.z + HealthBoxHeightOffset + 0.25f * maxHealthBoxShapeHeight (on building body, not 1.0f rooftop).
static void ra3GetInterpolatedStatusIconPosition(const Drawable *draw, const Object *obj, Coord3D &p)
{
	p = *obj->getPosition();
	if (ra3UiSelCursorOverlayOn() && draw != nullptr)
		draw->getInterpolatedPosition(&p);
	const ThingTemplate *tt = obj->getTemplate();
	const Real hbOffset = tt ? RA3GameObjectTemplate::of(tt).getHealthBoxOffset() : 10.0f;
	const Real shapeTop = (tt && RA3GameObjectTemplate::of(tt).getHealthBoxHeight() >= 0.0f)
		? std::max(0.0f, RA3GameObjectTemplate::of(tt).getHealthBoxHeight() - hbOffset)
		: std::max(0.0f, obj->getGeometryInfo().getMaxHeightAbovePosition());
	p.z += hbOffset + 0.25f * shapeTop;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::adjustOverheadPosition(const Object *obj, Coord3D &pos) const
{
	if (ra3UiSelCursorOverlayOn())
	{
		Coord3D interp;
		m_drawable->getInterpolatedPosition(&interp);
		const Coord3D *raw = obj->getPosition();
		pos.x += interp.x - raw->x;
		pos.y += interp.y - raw->y;
		pos.z += interp.z - raw->z;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::adjustHealthRegion(const Object *obj, const ICoord2D &center, Real width, Real height, IRegion2D &region) const
{
	if (!TheGlobalData->m_ra3Only)
		return;
	// OpenCNC (E231 12-12, UI-4: the playtest 12-09 issue 36, Q36-1 E3; 52EA60 E1) Red Alert 3's: its HealthBarTemplate's Length times
	// the interface's scale (the camera's zoom not in it), centred over it (RA3UIData::healthBarWidth; 0, or
	// GGC_RA3_HEALTHBAR_TEMPLATE_OLD=1: as before)
	const Real ownWidth = RA3UIData::healthBarWidth(obj);
	if (ownWidth > 0.0f)
	{
		width = ownWidth;
		region.lo.x = center.x - width * 0.5f;	// (E231 12-12, UI-4: 52EA60 centres it)
	}
	// (R10.2) Red Alert 3's are taller (Object::getHealthBoxDimensions)
	region.lo.y = center.y - height * 0.5f;
	region.hi.x = region.lo.x + width;
	region.hi.y = region.lo.y + height;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEAL_ICON: R51-35 = r51_result_C-cont2, 527900-527B38, E2; the user's 12-09
	playtest no. 41) see the header. The client's look only */
//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::healIconWanted( const Drawable *draw )
{
	static const Bool old = getenv("GGC_RA3_HEAL_ICON_OLD") && getenv("GGC_RA3_HEAL_ICON_OLD")[0] == '1';
	const Object *obj = draw->getObject();
	if (old || obj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || TheGameLogic == nullptr)
		return FALSE;
	// 527900: the template's KindOf 9 STRUCTURE or 43 NO_HEAL_ICON, or reckoned dead (+0x471 bit 0): none
	if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_NO_HEAL_ICON) || obj->isEffectivelyDead())
		return FALSE;
	// 8498C0(the local player, it) == 2: its own or an ally's (E1: the value 2 as the relationship's ALLIES, the owner's own in it)
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	// (838E70: who only watches sees everybody's.) GGC_RA3_HEAL_SEEN_OLD=1: he does not
	static const Bool seenOld = getenv("GGC_RA3_HEAL_SEEN_OLD") && getenv("GGC_RA3_HEAL_SEEN_OLD")[0] == '1';
	const Bool watches = Sage::isRedAlert3Family() && !seenOld && me && me->isPlayerObserver();
	if (me && !watches && obj->getControllingPlayer() != me && (obj->getTeam() == nullptr || me->getRelationship(obj->getTeam()) != ALLIES))
		return FALSE;
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body == nullptr || body->getHealth() >= body->getMaxHealth())
		return FALSE;
	// now - the body's last healing <= round(HealingIconDisplayTime x [CDBC58] + 0.5) (CDBC58: the logic frames of a second; the frame
	// itself 764E20 writes at each healing)
	const UnsignedInt *healed = body->getLastHealingTimestamp();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real secs = RA3UIData::overlayIcons().healingIconDisplayTime;
	const UnsignedInt n = static_cast<UnsignedInt>(static_cast<Int>(secs * LOGICFRAMES_PER_SECOND + 0.5f));
	return healed != nullptr && *healed <= now && now - *healed <= n;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEAL_ICON: R51-35 = 527900, E2) Red Alert 3's heal / repair icon over a unit
	(healIconWanted): a VEHICLE's RepairVehicleIconImageSequence, else HealUnitIconImageSequence (UnitOverlayIconSettings),
	its image's size x HealingIconScale x the interface's scale (51A3B0: RA3UIData::interfaceScale), centred, its bottom 2.5 pixels over the
	anchor (5277A0: the drawable's place, the template's +192 and its geometry's top, 985D00, over it); 1 / the view's zoom (its vt+0xEC); the
	sequence there and back, 15 of its images a second (51A4D0, CAD5F4).
	TRUE: the Red Alert 3 way is on (drawn or not); FALSE: as before (not rules 4, GGC_RA3_HEAL_ICON_OLD=1) */
// ------------------------------------------------------------------------------------------------
static Bool ra3DrawHealIcon(const Drawable *draw, const IRegion2D *region)
{
	static const Bool old = getenv("GGC_RA3_HEAL_ICON_OLD") && getenv("GGC_RA3_HEAL_ICON_OLD")[0] == '1';
	if (old || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	if (region == nullptr && !RA3VisualSettings6::drawParityOn())
		return TRUE;
	if (!RA3UIData::overlayDrawer)
		return TRUE;
	const Object *obj = draw->getObject();
	Bool structureRepair = FALSE;
	if (ra3UiSelCursorOverlayOn() && obj != nullptr && obj->isKindOf(KINDOF_STRUCTURE) &&
	    !obj->isKindOf(KINDOF_NO_HEAL_ICON) && !obj->isEffectivelyDead() &&
	    obj->testStatus(OBJECT_STATUS_UNDERGOING_REPAIR) && !obj->testStatus(OBJECT_STATUS_SOLD))
	{
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (!me || obj->getControllingPlayer() == me || (obj->getTeam() != nullptr && me->getRelationship(obj->getTeam()) == ALLIES))
			structureRepair = TRUE;
	}
	if (!structureRepair && !RA3DrawableExtension::healIconWanted(draw))
		return TRUE;
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const std::vector<const Sage::Asset *> &seq = structureRepair ? icons.repairStructure
	                                            : (draw->isKindOf(KINDOF_VEHICLE) ? icons.repairVehicle : icons.healUnit);
	if (seq.empty())
		return TRUE;
	const Sage::Asset *texture = nullptr;
	float rect[4];
	// OpenCNC (rules 4, E273 12-18, HEAL_ICON_SEQ: R52-31 = R52C-5, 527900 -> 51A4D0, E2 + E3) ping-pong sequence: k = frame % 2n,
	// k >= n -> 2n - 1 - k (15 images/s; GGC_RA3_HEAL_ICON_SEQ_OLD=1: frame % n)
	static const Bool seqOld = getenv("GGC_RA3_HEAL_ICON_SEQ_OLD") && getenv("GGC_RA3_HEAL_ICON_SEQ_OLD")[0] == '1';
	const size_t n = seq.size();
	size_t seqIdx = TheGameLogic->getFrame() % n;
	if (!seqOld && n > 0)
	{
		const char *repSpdOld = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
		const Bool halfRate = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(repSpdOld != nullptr && repSpdOld[0] == '1');
		const size_t animTick = halfRate
			? static_cast<size_t>((TheGameLogic->getFrame() * 15u) / static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND))
			: static_cast<size_t>(TheGameLogic->getFrame());
		const size_t k = animTick % (2 * n);
		seqIdx = k >= n ? 2 * n - 1 - k : k;
	}
	if (!RA3UIData::packedImage(seq[seqIdx], texture, rect))
		return TRUE;
	const Real iconScale = structureRepair ? icons.statusIconScale : icons.healingIconScale;
	// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 527900 -> 5277A0 + 1 / display vt+0xEC, E1 + E2):
	// project 3D anchor (getHealthBoxPosition) directly without requiring healthBarRegion, bottom = ic.y - 2.5f,
	// and multiply icon scale by 1 / zoom.
	if (RA3VisualSettings6::drawParityOn())
	{
		if (!obj || !TheTacticalView)
			return TRUE;
		const Bool bodyCentered = structureRepair && ra3ContainPipsRepairAnchorOn();
		Coord3D anchor3D;
		if (bodyCentered)
			ra3GetInterpolatedStatusIconPosition(draw, obj, anchor3D);
		else
			ra3GetInterpolatedHealthBoxPosition(draw, obj, anchor3D);
		ICoord2D screenAnchor;
		if (!TheTacticalView->worldToScreen(&anchor3D, &screenAnchor))
			return TRUE;
		const Real invZoom = 1.0f / std::max(0.01f, TheTacticalView->getZoom());
		const Real k = iconScale * RA3UIData::interfaceScale() * invZoom;
		const Real w = rect[2] * k, h = rect[3] * k;
		const Real cx = static_cast<Real>(screenAnchor.x);
		const float uv[4] = {rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]};
		if (bodyCentered)
		{
			// Retail 0x00528860 lines 427-430: vertically centered on 0x00527850 anchor
			const Real y0 = static_cast<Real>(screenAnchor.y) - 0.5f * h;
			const float box[4] = {cx - 0.5f * w, y0, cx + 0.5f * w, y0 + h};
			RA3UIData::overlayDrawer(texture, uv, box, 0xFFFFFFFFu);
			return TRUE;
		}
		const Real bottom = static_cast<Real>(static_cast<Int>(static_cast<Real>(screenAnchor.y) - 2.5f));
		const float box[4] = {cx - 0.5f * w, bottom - h, cx + 0.5f * w, bottom};
		RA3UIData::overlayDrawer(texture, uv, box, 0xFFFFFFFFu);
		return TRUE;
	}
	const Real k = iconScale * RA3UIData::interfaceScale();
	const Real w = rect[2] * k, h = rect[3] * k;
	const Real cx = 0.5f * (region->lo.x + region->hi.x), bottom = region->lo.y - 2.5f;
	const float uv[4] = {rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]};
	const float box[4] = {cx - 0.5f * w, bottom - h, cx + 0.5f * w, bottom};
	RA3UIData::overlayDrawer(texture, uv, box, 0xFFFFFFFFu);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::drawHealing(const IRegion2D *healthBarRegion)
{
	return ra3DrawHealIcon(m_drawable, healthBarRegion);
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; r47_result_D-cont 1, E2; the user's screenshots
// 12-06 01 / 02 / 06, E3) Red Alert 3's overhead bars (5389D0's stack): the health bar by its ratio alone (51A9D0: from 2/3 green,
// from 1/3 yellow, else red; building, unpacking, disabled, low power change nothing: R47D-9), then under it, a pixel apart and
// as wide and high, the rows RA3UIData::overheadRows gives: production (5282A0, R47D-8), a miner's load or an ore node's ore
// (528500, R47D-10), ammo (528680, R47D-11: a bar, or pips of UnitOverlayIconSettings' images). The client only (nothing of the
// logic changes: 0 CRC). GGC_RA3_HUD_BARS_OLD=1: as before (Zero Hour's health bar and colours, blue to cyan while building or
// disabled, none of the rows)
// ------------------------------------------------------------------------------------------------
static Bool ra3HudBarsOn()
{
	static const Bool old = getenv("GGC_RA3_HUD_BARS_OLD") && getenv("GGC_RA3_HUD_BARS_OLD")[0] == '1';
	return TheGlobalData->m_ra3Only && !old;
}

namespace
{

const Int RA3_BAR_HEIGHT = 5;		// (52EA60: 5 high; a pixel of black, three of colour, a pixel of black: 01 / 02 / 06)

/// a bar (523B90 / 524020 / 524370 / 5246C0), as the screenshots 09 / 02 / 01 show it pixel by pixel (E3): its frame a pixel of
/// black on each side, not at the corners; inside it three rows, the top and the bottom one a pixel shorter at each end (those end
/// pixels black: a rounded end), the middle one the inside's whole width; each 60 % black (0x9A000000) under, as much of it as it is
/// full in its colour (rows: the top's, the middle's, the bottom's; a taller bar: the middle colour between)
void ra3Bar(Int x, Int y, Int w, Int h, Real ratio, const Color rows[3])
{
	if (w < 5 || h < 3)
		return;
	ratio = ratio < 0.0f ? 0.0f : ratio > 1.0f ? 1.0f : ratio;
	const Int inner = w - 2;
	const Int fill = REAL_TO_INT_FLOOR(inner * ratio);
	const Color black = GameMakeColor(0, 0, 0, 255), shade = GameMakeColor(0, 0, 0, 0x9A);
	TheDisplay->drawFillRect(x + 1, y, w - 2, 1, black);
	TheDisplay->drawFillRect(x + 1, y + h - 1, w - 2, 1, black);
	TheDisplay->drawFillRect(x, y + 1, 1, h - 2, black);
	TheDisplay->drawFillRect(x + w - 1, y + 1, 1, h - 2, black);
	for (Int r = 0; r < h - 2; ++r)
	{
		const Bool edge = r == 0 || r == h - 3;
		const Int from = x + 1 + (edge ? 1 : 0), length = inner - (edge ? 2 : 0);
		if (edge)
		{
			TheDisplay->drawFillRect(x + 1, y + 1 + r, 1, 1, black);
			TheDisplay->drawFillRect(x + w - 2, y + 1 + r, 1, 1, black);
		}
		TheDisplay->drawFillRect(from, y + 1 + r, length, 1, shade);
		const Int part = min(fill - (edge ? 1 : 0), length);
		if (part > 0)
			TheDisplay->drawFillRect(from, y + 1 + r, part, 1, rows[r == 0 ? 0 : r == h - 3 ? 2 : 1]);
	}
}

/// 51EAE0: the clip's AmmoPipFrames, the first `left` of them with an AmmoPip in, AmmoPipScale big, a pixel (scaled) apart, all
/// narrowed to the bar's width when wider; the row's height (0: not drawn: no images, no drawer), by the interface's size (51A3B0) and
/// 1 / the view's zoom (GGC_RA3_DRAW_PARITY_P6_OLD=1: at the images' size)
Int ra3Pips(Int x, Int y, Int barWidth, Int clip, Int left)
{
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const Sage::Asset *frameTexture = nullptr, *pipTexture = nullptr;
	float fr[4], pr[4];
	if (!RA3UIData::overlayDrawer || clip <= 0 || !RA3UIData::packedImage(icons.ammoPipFrame, frameTexture, fr) ||
	    !RA3UIData::packedImage(icons.ammoPip, pipTexture, pr))
		return 0;
	const Bool parityP6 = RA3VisualSettings6::drawParityOn();
	const Real invZoom = (parityP6 && TheTacticalView) ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	Real k = parityP6 ? (RA3UIData::interfaceScale() * invZoom * icons.ammoPipScale) : icons.ammoPipScale;
	Real fw = fr[2] * k, fh = fr[3] * k, pw = pr[2] * k, ph = pr[3] * k, gap = k;
	Real cw = max(fw, pw), ch = max(fh, ph);
	const Real total = clip * cw + (clip - 1) * gap;
	if (total > barWidth && total > 0)
	{
		const Real f = barWidth / total;
		if (parityP6)
		{
			// 51EAE0 lines 173-180: narrows horizontal widths and horizontal spacing only; height and top pad stay unshrunk.
			fw *= f, pw *= f, cw *= f, gap *= f;
		}
		else
		{
			fw *= f, fh *= f, pw *= f, ph *= f, cw *= f, ch *= f, gap *= f;
		}
	}
	const Real vGap = parityP6 ? k : gap;
	const Real top = y + vGap;
	for (Int i = 0; i < clip; ++i)
	{
		const Real cx = x + i * (cw + gap);
		const float fuv[4] = {fr[0], fr[1], fr[0] + fr[2], fr[1] + fr[3]};
		const float fbox[4] = {cx + (cw - fw) * 0.5f, top + (ch - fh) * 0.5f, cx + (cw + fw) * 0.5f, top + (ch + fh) * 0.5f};
		RA3UIData::overlayDrawer(frameTexture, fuv, fbox, 0xFFFFFFFFu);
		if (i < left)
		{
			const float puv[4] = {pr[0], pr[1], pr[0] + pr[2], pr[1] + pr[3]};
			const float pbox[4] = {cx + (cw - pw) * 0.5f, top + (ch - ph) * 0.5f, cx + (cw + pw) * 0.5f, top + (ch + ph) * 0.5f};
			RA3UIData::overlayDrawer(pipTexture, puv, pbox, 0xFFFFFFFFu);
		}
	}
	return static_cast<Int>(ceilf(vGap + ch));
}

/// OpenCNC (Allied Playtest-17 #5, GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x0051EDC0, E1 + E2)
/// overhead passenger/garrison pip slots (ContainPipFrame / GarrisonPipFrame, occupied = 0xFFFFFFFF + rider UnitTypeIcon, empty = 0xFF464646)
Int ra3ContainPips(const Object *obj, Int x, Int y, Int barWidth)
{
	if (!RA3UIData::overlayPipsTypeIconOn() || !RA3UIData::overlayDrawer)
		return 0;
	bool isGarrison = false;
	std::vector<RA3UIData::ContainPipSlot> slots;
	if (!RA3UIData::containPipsOf(obj, isGarrison, slots) || slots.empty())
		return 0;
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const char *pipUnifyOld = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIP_UNIFY_OLD");
	const Bool pipUnified = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(pipUnifyOld != nullptr && pipUnifyOld[0] == '1');
	const Sage::Asset *frameImg = (pipUnified || isGarrison)
		? (icons.garrisonPipFrame ? icons.garrisonPipFrame : icons.containPipFrame)
		: (icons.containPipFrame ? icons.containPipFrame : icons.garrisonPipFrame);
	const Sage::Asset *frameTex = nullptr;
	float fr[4];
	if (!RA3UIData::packedImage(frameImg, frameTex, fr))
		return 0;
	const Real invZoom = TheTacticalView ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	const Real scale = (!pipUnified && isGarrison) ? icons.garrisonPipScale : icons.containPipScale;
	Real k = RA3UIData::interfaceScale() * invZoom * scale;
	Real fw = fr[2] * k, fh = fr[3] * k;
	Real gap = 1.5f * k; // 0x51EDC0 line 547: v12 = v9 * 1.5
	const Int n = static_cast<Int>(slots.size());
	const Real total = n * fw + (n - 1) * gap;
	// Retail 0x0051EDC0 never shrinks contain/garrison pips to barWidth (unlike 0x0051EAE0 ammo pips);
	// shrinking crushed 5-slot Riptide ACV (HealthBar Length=40) pips to ~50% linear size.
	if (!ra3ContainPipsRepairAnchorOn() && total > barWidth && total > 0.0f)
	{
		const Real f = barWidth / total;
		k *= f;
		fw *= f;
		fh *= f;
		gap *= f;
	}
	const Real top = static_cast<Real>(y) + std::max(0.0f, 0.5f * k);
	const float fuv[4] = {fr[0], fr[1], fr[0] + fr[2], fr[1] + fr[3]};
	for (Int i = 0; i < n; ++i)
	{
		const Real cx = static_cast<Real>(x) + i * (fw + gap);
		const float fbox[4] = {cx, top, cx + fw, top + fh};
		const RA3UIData::ContainPipSlot &sl = slots[static_cast<size_t>(i)];
		if (sl.occupied)
		{
			RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFFFFFFFFu);
			const Sage::Asset *riderImg = sl.icon ? sl.icon : icons.containPip;
			const Sage::Asset *riderTex = nullptr;
			float ir[4];
			if (RA3UIData::packedImage(riderImg, riderTex, ir))
			{
				const Real iw = ir[2] * k, ih = ir[3] * k;
				const Real ix = cx + (fw - iw) * 0.5f + sl.offX * k;
				const Real iy = top + (fh - ih) * 0.5f + sl.offY * k;
				const float iuv[4] = {ir[0], ir[1], ir[0] + ir[2], ir[1] + ir[3]};
				const float ibox[4] = {ix, iy, ix + iw, iy + ih};
				RA3UIData::overlayDrawer(riderTex, iuv, ibox, 0xFFFFFFFFu);
			}
		}
		else
		{
			// 0x51EDC0 line 594: -12171706 = 0xFF464646
			RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFF464646u);
		}
	}
	return static_cast<Int>(ceilf(fh + 2.0f * k));
}

/// OpenCNC (Allied Playtest-17 #12, GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x0051F1C0, E1 + E2)
/// overhead UnitTypeIcon badge (UnitTypeIconBackground + UnitTypeIcon.Image) drawn beneath the bar stack on the left,
/// shifting x right and narrowing remaining width w for any ammo pips beside it.
void ra3UnitTypeBadge(const Object *obj, Int &x, Int y, Int &w)
{
	if (!RA3UIData::overlayPipsTypeIconOn() || !RA3UIData::overlayDrawer || w <= 4)
		return;
	const Sage::Asset *iconImg = nullptr;
	float offX = 0.0f, offY = 0.0f;
	if (!RA3UIData::unitTypeIconOf(obj, iconImg, offX, offY))
		return;
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const Sage::Asset *bgTex = nullptr, *iconTex = nullptr;
	float br[4], ir[4];
	if (!RA3UIData::packedImage(icons.unitTypeIconBg, bgTex, br) || !RA3UIData::packedImage(iconImg, iconTex, ir))
		return;
	const Real invZoom = TheTacticalView ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	Real k = RA3UIData::interfaceScale() * invZoom * icons.unitTypeIconScale;
	Real bgW = br[2] * k;
	if (bgW > static_cast<Real>(w) && bgW > 0.0f)
	{
		k *= static_cast<Real>(w) / bgW;
		bgW = static_cast<Real>(w);
	}
	const Real bgH = br[3] * k;
	const Real bx = static_cast<Real>(x) - k;
	const Real by = static_cast<Real>(y) - k;
	const float buv[4] = {br[0], br[1], br[0] + br[2], br[1] + br[3]};
	const float bbox[4] = {bx, by, bx + bgW, by + bgH};
	RA3UIData::overlayDrawer(bgTex, buv, bbox, 0xFFFFFFFFu);

	const Real iw = ir[2] * k, ih = ir[3] * k;
	const Real ix = bx + (bgW - iw) * 0.5f + offX * k;
	const Real iy = by + (bgH - ih) * 0.5f + offY * k;
	const float iuv[4] = {ir[0], ir[1], ir[0] + ir[2], ir[1] + ir[3]};
	const float ibox[4] = {ix, iy, ix + iw, iy + ih};
	RA3UIData::overlayDrawer(iconTex, iuv, ibox, 0xFFFFFFFFu);

	const Int shift = static_cast<Int>(ceilf(bgW));
	x += shift;
	w = std::max(0, w - shift);
}

Bool ra3TimeBombProgressOf(const Object *obj, Real &outRatio)
{
	const char *tbOld = GGC_LOGIC_ENV("GGC_RA3_TIMEBOMB_BAR_OLD");
	if (!obj || obj->isEffectivelyDead() || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !RA3Pathfinder::ra3Rules4Game() || (tbOld != nullptr && tbOld[0] == '1'))
		return FALSE;
	const ThingTemplate *tt = obj->getTemplate();
	const Int tbBit = RA3GameObjectTemplate::kindOfBit("TIME_BOMB");
	if (!tt || !RA3GameObjectTemplate::of(tt).hasKindOf() || tbBit < 0 || !RA3GameObjectTemplate::of(tt).hasKindOfBit(tbBit))
		return FALSE;
	const RA3LifetimeUpdate *lu = RA3LifetimeUpdate::of(obj);
	if (!lu)
		return FALSE;
	outRatio = lu->getLifetimeProgress();
	return TRUE;
}

/// Red Alert 3's bars, and the switch not set to 1
static Bool barAsOriginal(const char *old)
{
	return !(old != nullptr && old[0] == '1') && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

/// the health bar and the rows under it (the health bar's own test before: seen, selected or under the mouse)
void ra3DrawBars(const Object *obj, const IRegion2D *region)
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real health = body ? body->getHealth() : 0.0f, maxHealth = body ? body->getMaxHealth() : 0.0f;
	// (as before: none at no health or none at all; 52EEA0 draws none for a maximum of 0)
	if (maxHealth <= 0.0f || (health <= 0.0f && !(obj->isEffectivelyDead() && barAsOriginal(getenv("GGC_RA3_DEAD_BAR_OLD")))))
		return;
	static const Color GREEN[3] = {GameMakeColor(205, 255, 205, 255), GameMakeColor(0, 255, 0, 255), GameMakeColor(77, 180, 3, 255)};
	static const Color YELLOW[3] = {GameMakeColor(254, 254, 202, 255), GameMakeColor(253, 193, 1, 255), GameMakeColor(184, 97, 2, 255)};
	static const Color RED[3] = {GameMakeColor(255, 203, 203, 255), GameMakeColor(255, 79, 79, 255), GameMakeColor(182, 0, 0, 255)};
	static const Color BLUE[3] = {GameMakeColor(201, 237, 253, 255), GameMakeColor(1, 166, 255, 255), GameMakeColor(0, 118, 181, 255)};
	static const Color ORE[3] = {GameMakeColor(255, 255, 198, 255), GameMakeColor(255, 255, 6, 255), GameMakeColor(128, 128, 0, 255)};
	static const Color WHITE[3] = {GameMakeColor(255, 255, 255, 255), GameMakeColor(200, 200, 200, 255), GameMakeColor(150, 150, 150, 255)};
	static const Color PDD_SHIELD[3] = {GameMakeColor(255, 255, 255, 255), GameMakeColor(187, 232, 255, 255), GameMakeColor(98, 200, 255, 255)};
	static const Color SHIELD[3] = {GameMakeColor(255, 255, 255, 255), GameMakeColor(249, 255, 0, 255), GameMakeColor(255, 128, 0, 255)};
	const Real ratio = health / maxHealth;
	Int x = region->lo.x, w = region->hi.x - region->lo.x;
	Int y = region->lo.y;
	// (BEC2C0 / BEC2BC: the floats 2/3 and 1/3, compared with >=)
	ra3Bar(x, y, w, RA3_BAR_HEIGHT, ratio, ratio >= 2.0f / 3.0f ? GREEN : ratio >= 1.0f / 3.0f ? YELLOW : RED);
	y += RA3_BAR_HEIGHT + 1;
	if (obj->isEffectivelyDead())
		return;
	// 0x005389D0 -> 0x00538890 (Object_scanFlag400000) -> 0x0052CE00 (CDBA44..CDBA4F cyan gradient), before ShieldSphereUpdate (0x00528070)
	Real pddRatio = 0.0f;
	if (RA3AttachUpdate::activeAbsorbDroneRatioOf(obj, pddRatio))
	{
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, pddRatio, PDD_SHIELD);
		y += RA3_BAR_HEIGHT + 1;
	}
	Real shieldRatio = 0.0f;
	if (RA3ShieldSphereUpdate::activeShieldRatioOf(obj, shieldRatio))
	{
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, shieldRatio, SHIELD);
		y += RA3_BAR_HEIGHT + 1;
	}
	Real tbRatio = 0.0f;
	if (ra3TimeBombProgressOf(obj, tbRatio))
	{
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, tbRatio, BLUE);
		y += RA3_BAR_HEIGHT + 1;
	}
	std::vector<RA3UIData::BarRow> rows;
	RA3UIData::overheadRows(obj, rows);
	// 0x005389D0 order: UNPACK (0x5280C0) -> PRODUCTION (0x5282A0) -> CONTAIN_PIPS (0x51EDC0) -> CARGO -> UNIT_TYPE_ICON (0x51F1C0) -> AMMO (0x528680)
	for (const RA3UIData::BarRow &r : rows)
	{
		if (r.kind != RA3UIData::BarRow::UNPACK && r.kind != RA3UIData::BarRow::PRODUCTION)
			continue;
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, r.ratio, BLUE);
		y += RA3_BAR_HEIGHT + 1;
	}
	y += ra3ContainPips(obj, x, y, w);
	for (const RA3UIData::BarRow &r : rows)
	{
		if (r.kind != RA3UIData::BarRow::CARGO)
			continue;
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, r.ratio, ORE);
		y += RA3_BAR_HEIGHT + 1;
	}
	ra3UnitTypeBadge(obj, x, y, w);
	for (const RA3UIData::BarRow &r : rows)
	{
		if (r.kind == RA3UIData::BarRow::UNPACK || r.kind == RA3UIData::BarRow::PRODUCTION || r.kind == RA3UIData::BarRow::CARGO)
			continue;
		if (r.kind == RA3UIData::BarRow::AMMO_PIPS)
		{
			y += ra3Pips(x, y, w, r.clip, r.left);
			continue;
		}
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, r.ratio, WHITE);
		y += RA3_BAR_HEIGHT + 1;
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_HEALTHBAR_KINDS_OLD=1 (and Command & Conquer 3, Kane's Wrath): a bar over whatever is selected or under the mouse, but
/// Generals' FORCEATTACKABLE things
static Bool healthBarKindsOn()
{
	static const Bool s_old = getenv("GGC_RA3_HEALTHBAR_KINDS_OLD") != nullptr && getenv("GGC_RA3_HEALTHBAR_KINDS_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** 52EB70 (E1): which objects have a health bar, once they are to show one: no stranger's that is invisible (but to one who only looks on);
	* the living, SELECTABLE, of one of these kinds; a DEFENSIVE_WALL only with HAS_HEALTH_BAR; nothing UNATTACKABLE, no ROCK_VENDOR */
static Bool hasHealthBar(const Object *obj)
{
	const Player *listener = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (listener != nullptr && !listener->isPlayerObserver() && obj->getControllingPlayer() != nullptr && obj->getDrawable() != nullptr &&
		obj->getControllingPlayer() != listener && obj->getControllingPlayer()->getRelationship(listener->getDefaultTeam()) != ALLIES)
	{
		const ModelConditionFlags &mc = obj->getDrawable()->getModelConditionFlags();
		if (mc.test(MODELCONDITION_INVISIBLE_STEALTH) || mc.test(MODELCONDITION_INVISIBLE_CAMOUFLAGE))
			return FALSE;
	}
	static const Int s_any[] = { RA3GameObjectTemplate::kindOfBit("MACHINE"), RA3GameObjectTemplate::kindOfBit("MONSTER"),
		RA3GameObjectTemplate::kindOfBit("MINE"), RA3GameObjectTemplate::kindOfBit("STRUCTURE"), RA3GameObjectTemplate::kindOfBit("HAS_HEALTH_BAR"),
		RA3GameObjectTemplate::kindOfBit("HORDE"), RA3GameObjectTemplate::kindOfBit("HUSK"), RA3GameObjectTemplate::kindOfBit("INFANTRY"),
		RA3GameObjectTemplate::kindOfBit("VEHICLE"), RA3GameObjectTemplate::kindOfBit("CAVALRY") };
	static const Int s_selectable = RA3GameObjectTemplate::kindOfBit("SELECTABLE"), s_wall = RA3GameObjectTemplate::kindOfBit("DEFENSIVE_WALL"),
		s_bar = RA3GameObjectTemplate::kindOfBit("HAS_HEALTH_BAR"), s_unattackable = RA3GameObjectTemplate::kindOfBit("UNATTACKABLE"),
		s_rockVendor = RA3GameObjectTemplate::kindOfBit("ROCK_VENDOR");
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of(obj->getTemplate());
	if (!t.hasKindOf())
		return TRUE;		// (none of the data's objects)
	if (!t.hasKindOfBit(s_selectable) || obj->isEffectivelyDead())
		return FALSE;
	Bool any = FALSE;
	for (size_t i = 0; i < ARRAY_SIZE(s_any); ++i)
		any = any || t.hasKindOfBit(s_any[i]);
	return any && (!t.hasKindOfBit(s_wall) || t.hasKindOfBit(s_bar)) && !t.hasKindOfBit(s_unattackable) && !t.hasKindOfBit(s_rockVendor);
}

//-------------------------------------------------------------------------------------------------
/// (53A8F0, E1: +200 bit 10) no bar, no number of its group, no rank over one with the model condition HIDDEN. GGC_RA3_HIDDEN_ICONS_OLD=1: as any other
Bool RA3DrawableExtension::showsNothingOver() const
{
	static const Bool s_old = getenv("GGC_RA3_HIDDEN_ICONS_OLD") != nullptr && getenv("GGC_RA3_HIDDEN_ICONS_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && m_drawable->getModelConditionFlags().test(MODELCONDITION_HIDDEN);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::drawHealthBar(const IRegion2D *healthBarRegion, Bool &show)
{
	if (!TheGlobalData->m_ra3Only)
		return FALSE;
	// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad's member, while its squad is selected or under the mouse
	const Drawable *self = RA3HordeMemberUpdate::standIn(m_drawable);
	// OpenCNC (R11.3): Red Alert 3's ShowAllHealthBars key: every unit's and building's (what can be selected, anyone's;
	// not the trees and the props: GameClient/RA3HotKeys.h)
	const Bool all = RA3HotKeys::allHealthBars() && ((healthBarKindsOn() && barAsOriginal(getenv("GGC_RA3_ALL_BARS_OLD"))) || self->isSelectable());
	show = TheGlobalData->m_showObjectHealth &&
		(all || self->isSelected() || (TheInGameUI && (TheInGameUI->getMousedOverDrawableID() == self->getID())));
	if (!ra3HudBarsOn())
		return FALSE;
	const Object *obj = m_drawable->getObject();
	if (show && healthBarKindsOn())
		show = obj != nullptr && hasHealthBar(obj);
	if (healthBarKindsOn() && barAsOriginal(getenv("GGC_RA3_DEAD_BAR_OLD")))
	{
		if (obj != nullptr && obj->isEffectivelyDead())
			show = m_barShown;
		else
			m_barShown = show;
	}
	if (!show)
	{
		Real tbRatio = 0.0f;
		const Object *tbObj = m_drawable->getObject();
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (tbObj && ra3TimeBombProgressOf(tbObj, tbRatio) &&
		    (!me || tbObj->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR))
		{
			static const Color TB_BLUE[3] = {GameMakeColor(201, 237, 253, 255), GameMakeColor(1, 166, 255, 255), GameMakeColor(0, 118, 181, 255)};
			ra3Bar(healthBarRegion->lo.x, healthBarRegion->lo.y + RA3_BAR_HEIGHT + 1,
			       healthBarRegion->hi.x - healthBarRegion->lo.x, RA3_BAR_HEIGHT, tbRatio, TB_BLUE);
		}
		return TRUE;
	}
	// (E182 12-07, the interface package: R47D-8 .. -11) Red Alert 3's bars; GGC_RA3_HUD_BARS_OLD=1: Zero Hour's, as before
	if (obj && (healthBarKindsOn() || !obj->isKindOf( KINDOF_FORCEATTACKABLE )))
		ra3DrawBars(obj, healthBarRegion);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::adjustHealthBarOutline(Color &color) const
{
	// (R10.2) Red Alert 3's has a black edge
	if (TheGlobalData->m_ra3Only)
		color = GameMakeColor( 0, 0, 0, 255 );
}

//-------------------------------------------------------------------------------------------------
/** (V3 of the comparison with the original) Red Alert 3 draws no "under construction NN%" text over a building
	(its data has no CONTROLBAR:UnderConstructionDesc either: "MISSING: ..." was drawn across each one) */
Bool RA3DrawableExtension::hidesConstructPercent() const
{
	return TheGlobalData->m_ra3Only;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 IDA overhead health/progress bars & overlay icons (GGC_CC3_SELECTION_FEEDBACK_OLD):
//   0x00482042 Drawable::computeHealthRegion (7px tall bar, 0x0047F663 HORDE representative anchor, 0x0047CA3B, 0x005DF693)
//   0x0047FE65 Drawable::drawIconUI, 0x0047F710 shouldDrawHealthBar, 0x00470EE3 isHovered
//   0x004703DB / 0x004705B5 7px double-bordered bars (0x9A000000 outer, 0xFF000000 inner, 0x9A000000 bg, 0x00A38EC0..0x00A38FA4 lerp)
//   0x0047FD02 HORDE summed squad health, 0x00472BD6 always-shown construction progress bar
//   0x00472E23 UnitTypeIcon badge, 0x0047F9C8 ContainPipFrame, 0x0047F8D5 AmmoPip, 0x004726D6 FactionVeterancy, 0x0047FF5D Power/Repair
//-------------------------------------------------------------------------------------------------
namespace
{

Bool cc3SelectionFeedbackOn()
{
	const char *v = getenv("GGC_CC3_SELECTION_FEEDBACK_OLD");
	return Sage::tiberiumGame() && TheGlobalData && TheGlobalData->m_ra3Only && !(v != nullptr && v[0] == '1');
}

/// 0x0047F663: representative drawable for anchor (banner carrier else first member for HORDE; nullptr for individual squad members)
const Drawable *cc3RepresentativeDrawable(const Drawable *draw)
{
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!obj)
		return nullptr;
	if (RA3HordeMemberUpdate::squadOf(obj) != nullptr)
		return nullptr;
	if (const RA3HordeContain *hc = RA3HordeContain::of(obj))
	{
		if (hc->getBannerCarrierID() != INVALID_ID)
			if (const Object *bc = TheGameLogic ? TheGameLogic->findObjectByID(hc->getBannerCarrierID()) : nullptr)
				if (!bc->isEffectivelyDead() && bc->getDrawable())
					return bc->getDrawable();
		for (Int i = 0; i < hc->getMemberCount(); ++i)
			if (const Object *m = TheGameLogic ? TheGameLogic->findObjectByID(hc->getMember(i)) : nullptr)
				if (!m->isEffectivelyDead() && m->getDrawable())
					return m->getDrawable();
		return nullptr;
	}
	return draw;
}

/// 0x00470EE3: true if hoverDrawableID is this drawable or a squad member contained inside this HORDE
Bool cc3IsHovered(const Drawable *draw)
{
	if (!draw || !TheInGameUI)
		return FALSE;
	const DrawableID hoverId = TheInGameUI->getMousedOverDrawableID();
	if (hoverId == INVALID_DRAWABLE_ID)
		return FALSE;
	if (draw->getID() == hoverId)
		return TRUE;
	const Object *obj = draw->getObject();
	if (!obj || RA3HordeContain::of(obj) == nullptr)
		return FALSE;
	const Drawable *hoverDraw = TheGameClient ? TheGameClient->findDrawableByID(hoverId) : nullptr;
	const Object *hoverObj = hoverDraw ? hoverDraw->getObject() : nullptr;
	return hoverObj != nullptr && RA3HordeMemberUpdate::squadOf(hoverObj) == obj;
}

/// 0x00482042 + 0x0047CA3B + 0x005DF693: compute CC3 7px tall health bar region
Bool cc3ComputeHealthRegion(const Drawable *draw, IRegion2D &region)
{
	region.lo.x = region.lo.y = region.hi.x = region.hi.y = 0;
	const Object *obj = draw ? draw->getObject() : nullptr;
	const Drawable *repDraw = cc3RepresentativeDrawable(draw);
	const Object *repObj = repDraw ? repDraw->getObject() : nullptr;
	if (!obj || !repObj || !TheTacticalView)
		return FALSE;
	if (obj->isKindOf(KINDOF_IGNORED_IN_GUI))
		return FALSE;

	float objScale = 1.5f, objOffset = 10.0f;
	RA3UIData::cc3HealthBoxParams(obj->getTemplate(), objScale, objOffset);
	float repScale = 1.5f, repOffset = 10.0f;
	RA3UIData::cc3HealthBoxParams(repObj->getTemplate(), repScale, repOffset);

	// 0x005DF693: v5 = clamp(boundingCircleRadius * HealthBoxScale, 20, 150); baseW = max(20, v5 * 2)
	Real radius = obj->getGeometryInfo().getBoundingCircleRadius();
	if (radius <= 0.0f)
		radius = std::max(obj->getGeometryInfo().getMajorRadius(), obj->getGeometryInfo().getMinorRadius());
	Real v5 = radius * objScale;
	if (v5 < 20.0f)
		v5 = 20.0f;
	else if (v5 > 150.0f)
		v5 = 150.0f;
	const Real baseW = std::max(20.0f, v5 * 2.0f);

	// 0x0047CA3B: repPos + repTemplate->HealthBoxHeightOffset + repObj->maxHeightAbovePosition
	Coord3D anchor;
	repDraw->getInterpolatedPosition(&anchor);
	const Coord3D basePos = anchor;
	anchor.z += repOffset + repObj->getGeometryInfo().getMaxHeightAbovePosition();

	ICoord2D screenCenter;
	if (!TheTacticalView->worldToScreen(&anchor, &screenCenter))
	{
		if (!obj->isKindOf(KINDOF_AIRCRAFT))
			return FALSE;
		anchor.z = anchor.z - (anchor.z - basePos.z) * 0.333f;
		if (!TheTacticalView->worldToScreen(&anchor, &screenCenter))
			return FALSE;
	}

	const Real invZoom = 1.0f / std::max(0.01f, TheTacticalView->getZoom());
	const Real barW = baseW * RA3UIData::interfaceScale() * invZoom + 4.0f;
	const Int loX = static_cast<Int>(static_cast<Real>(screenCenter.x) - barW * 0.5f);
	const Int loY = static_cast<Int>(static_cast<Real>(screenCenter.y) - 3.5f);
	region.lo.x = loX;
	region.lo.y = loY;
	region.hi.x = static_cast<Int>(static_cast<Real>(loX) + barW);
	region.hi.y = static_cast<Int>(static_cast<Real>(loY) + 7.0f);
	return TRUE;
}

/// 0x0046D3C9: linear RGBA interpolation
Color cc3LerpColor(const unsigned char a[4], const unsigned char b[4], float t)
{
	if (t < 0.0f)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	const float omt = 1.0f - t;
	const Int r = static_cast<Int>(a[0] * omt + b[0] * t);
	const Int g = static_cast<Int>(a[1] * omt + b[1] * t);
	const Int bl = static_cast<Int>(a[2] * omt + b[2] * t);
	const Int al = static_cast<Int>(a[3] * omt + b[3] * t);
	return GameMakeColor(r, g, bl, al);
}

/// 0x004703DB & 0x004705B5: 7px double-bordered bar (0x9A000000 outer, 0xFF000000 inner, 0x9A000000 bg, 3 horizontal 1px fill lines)
void cc3DrawDoubleBorderBar(Int x, Int y, Int w, Int h, Real ratio, const Color rows[3])
{
	if (!TheDisplay || w < 6 || h < 5)
		return;
	if (ratio < 0.0f)
		ratio = 0.0f;
	else if (ratio > 1.0f)
		ratio = 1.0f;
	const Color outer = GameMakeColor(0, 0, 0, 0x9A); // -1711276032 = 0x9A000000
	const Color mid   = GameMakeColor(0, 0, 0, 0xFF); // -16777216   = 0xFF000000
	TheDisplay->drawOpenRect(x, y, w, h, 1.0f, outer);
	TheDisplay->drawOpenRect(x + 1, y + 1, w - 2, h - 2, 1.0f, mid);
	const Int innerW = w - 4;
	const Int innerH = h - 4;
	TheDisplay->drawFillRect(x + 2, y + 2, innerW, innerH, outer);
	const Int fillW = REAL_TO_INT_FLOOR(static_cast<Real>(innerW) * ratio);
	if (fillW > 0)
	{
		for (Int r = 0; r < 3 && r < innerH; ++r)
			TheDisplay->drawFillRect(x + 2, y + 2 + r, fillW, 1, rows[r]);
	}
}

/// 0x0046D4D0 + 0x00A38F20..0x00A38FA4: health bar 3-row colors
void cc3HealthColors(Real ratio, Color out[3])
{
	static const unsigned char RED[3][4]    = {{128, 0, 0, 255}, {192, 0, 0, 255}, {128, 0, 0, 255}};
	static const unsigned char YELLOW[3][4] = {{128, 128, 0, 255}, {192, 192, 0, 255}, {128, 128, 0, 255}};
	static const unsigned char GREEN[3][4]  = {{0, 128, 0, 255}, {0, 192, 0, 255}, {0, 128, 0, 255}};
	if (ratio < 0.33333334f)
	{
		for (int i = 0; i < 3; ++i)
			out[i] = GameMakeColor(RED[i][0], RED[i][1], RED[i][2], RED[i][3]);
	}
	else if (ratio < 0.66666669f)
	{
		const float t = (ratio - 0.33333334f) * 3.0f;
		for (int i = 0; i < 3; ++i)
			out[i] = cc3LerpColor(RED[i], YELLOW[i], t);
	}
	else
	{
		const float t = (ratio - 0.66666669f) * 3.0f;
		for (int i = 0; i < 3; ++i)
			out[i] = cc3LerpColor(YELLOW[i], GREEN[i], t);
	}
}

/// 0x0046D492 + 0x00A38EC0..0x00A38F10: secondary structure/progress bar 3-row blue->cyan colors
void cc3ProgressColors(Real ratio, Color out[3])
{
	static const unsigned char BLUE[3][4] = {{21, 86, 173, 255}, {107, 224, 245, 255}, {18, 154, 220, 255}};
	static const unsigned char CYAN[3][4] = {{28, 207, 251, 255}, {172, 255, 254, 255}, {16, 223, 229, 255}};
	for (int i = 0; i < 3; ++i)
		out[i] = cc3LerpColor(BLUE[i], CYAN[i], ratio);
}

void cc3DrawProgressRow(Int x, Int &y, Int w, Int h, Real ratio)
{
	y += 1;
	Color cols[3];
	cc3ProgressColors(ratio, cols);
	cc3DrawDoubleBorderBar(x, y, w, h, ratio, cols);
	y += h;
}

/// 0x0047F710: KindOf & stealth/construction filter for CC3 health bars
Bool cc3ShouldDrawBars(const Drawable *draw)
{
	if (!draw || !TheGlobalData || !TheGlobalData->m_showObjectHealth)
		return FALSE;
	const Object *obj = draw->getObject();
	if (!obj || obj->isEffectivelyDead() || !obj->isSelectable() || RA3HordeMemberUpdate::squadOf(obj) != nullptr)
		return FALSE;
	if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return FALSE;
	const Bool all = RA3HotKeys::allHealthBars();
	if (!all && !draw->isSelected() && !cc3IsHovered(draw))
		return FALSE;
	const Player *listener = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (listener && !listener->isPlayerObserver() && obj->getControllingPlayer() && obj->getControllingPlayer() != listener &&
	    obj->getTeam() && listener->getRelationship(obj->getTeam()) != ALLIES)
	{
		const ModelConditionFlags &mc = draw->getModelConditionFlags();
		if (mc.test(MODELCONDITION_INVISIBLE_STEALTH) || mc.test(MODELCONDITION_INVISIBLE_CAMOUFLAGE))
			return FALSE;
		if (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED) && !obj->testStatus(OBJECT_STATUS_DISGUISED))
			return FALSE;
	}
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of(obj->getTemplate());
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_any[12] = {};
	static Int bSel = -1, bWall = -1, bBar = -1, bUnattack = -1, bRock = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_any[0]  = RA3GameObjectTemplate::gameKindOfBit("HERO");
		s_any[1]  = RA3GameObjectTemplate::gameKindOfBit("MACHINE");
		s_any[2]  = RA3GameObjectTemplate::gameKindOfBit("MONSTER");
		s_any[3]  = RA3GameObjectTemplate::gameKindOfBit("MINE");
		s_any[4]  = RA3GameObjectTemplate::gameKindOfBit("STRUCTURE");
		s_any[5]  = RA3GameObjectTemplate::gameKindOfBit("HAS_HEALTH_BAR");
		s_any[6]  = RA3GameObjectTemplate::gameKindOfBit("HORDE");
		s_any[7]  = RA3GameObjectTemplate::gameKindOfBit("HUSK");
		s_any[8]  = RA3GameObjectTemplate::gameKindOfBit("INFANTRY");
		s_any[9]  = RA3GameObjectTemplate::gameKindOfBit("VEHICLE");
		s_any[10] = RA3GameObjectTemplate::gameKindOfBit("CAVALRY");
		s_any[11] = RA3GameObjectTemplate::gameKindOfBit("AIRCRAFT");
		bSel      = RA3GameObjectTemplate::gameKindOfBit("SELECTABLE");
		bWall     = RA3GameObjectTemplate::gameKindOfBit("DEFENSIVE_WALL");
		bBar      = RA3GameObjectTemplate::gameKindOfBit("HAS_HEALTH_BAR");
		bUnattack = RA3GameObjectTemplate::gameKindOfBit("UNATTACKABLE");
		bRock     = RA3GameObjectTemplate::gameKindOfBit("ROCK_VENDOR");
	}
	if (bSel >= 0 && !t.hasGameKindOfBit(bSel))
		return FALSE;
	Bool any = FALSE;
	for (size_t i = 0; i < ARRAY_SIZE(s_any); ++i)
		if (s_any[i] >= 0 && t.hasGameKindOfBit(s_any[i]))
			any = TRUE;
	if (!any)
		return FALSE;
	if (bWall >= 0 && t.hasGameKindOfBit(bWall) && !(bBar >= 0 && t.hasGameKindOfBit(bBar)))
		return FALSE;
	if ((bUnattack >= 0 && t.hasGameKindOfBit(bUnattack)) || (bRock >= 0 && t.hasGameKindOfBit(bRock)))
		return FALSE;
	return TRUE;
}

/// 0x0047FD02: summed HORDE squad health (or normal BodyModule health)
void cc3GetHealth(const Object *obj, Real &outMax, Real &outCur)
{
	outMax = outCur = 0.0f;
	if (!obj)
		return;
	if (const RA3HordeContain *hc = RA3HordeContain::of(obj))
	{
		Real memberMax = 0.0f;
		for (Int i = 0; i < hc->getMemberCount(); ++i)
		{
			if (const Object *m = TheGameLogic ? TheGameLogic->findObjectByID(hc->getMember(i)) : nullptr)
			{
				if (const BodyModuleInterface *mb = m->getBodyModule())
				{
					outCur += mb->getHealth();
					if (mb->getMaxHealth() > memberMax)
						memberMax = mb->getMaxHealth();
					outMax += mb->getMaxHealth();
				}
			}
		}
		// 0x0047FD02 vt[+632]: full squad max health across initial member count (includes dead slots)
		if (const RA3HordeContainModuleData *md = hc->getCC3HordeContainModuleData())
		{
			Int fullSlots = 0;
			for (const RA3HordeContainModuleData::Member &ms : md->m_members)
				fullSlots += ms.count;
			if (hc->isBannerCarrierGranted())
				fullSlots += 1;
			if (fullSlots > hc->getMemberCount() && memberMax > 0.0f)
				outMax += static_cast<Real>(fullSlots - hc->getMemberCount()) * memberMax;
		}
		return;
	}
	if (const BodyModuleInterface *b = obj->getBodyModule())
	{
		outMax = b->getMaxHealth();
		outCur = b->getHealth();
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::computeOwnHealthRegion(IRegion2D &region) const
{
	if (!cc3SelectionFeedbackOn())
		return FALSE;
	cc3ComputeHealthRegion(m_drawable, region);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DrawableExtension::drawOwnIconUI()
{
	if (!cc3SelectionFeedbackOn())
		return FALSE;
	const Object *obj = m_drawable ? m_drawable->getObject() : nullptr;
	if (!obj || RA3HordeMemberUpdate::squadOf(obj) != nullptr)
		return TRUE;

	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Bool localOrObserver = !me || me->isPlayerObserver() || obj->getControllingPlayer() == me;
	const Real invZoom = TheTacticalView ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	const Real uiScale = RA3UIData::interfaceScale();

	// 0x0047FF5D: structure Power / Repair status icons (not while under construction, local or observer only)
	if (!obj->isEffectivelyDead() && !obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	    obj->isKindOf(KINDOF_STRUCTURE) && localOrObserver && RA3UIData::overlayDrawer && TheTacticalView)
	{
		const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
		const std::vector<const Sage::Asset *> *seqs[2] = {nullptr, nullptr};
		int seqCount = 0;
		static const Int s_cc3UserParalyzed = RA3WeaponStatuses::statusIndex("USER_PARALYZED");
		static const Int s_cc3UserPoweredDown = RA3WeaponStatuses::statusIndex("USER_POWERED_DOWN");
		const Bool unpowered = obj->isDisabledByType(DISABLED_UNDERPOWERED) ||
		                       obj->isDisabledByType(DISABLED_PARALYZED) ||
		                       (s_cc3UserParalyzed >= 0 && RA3WeaponStatuses::isOn(obj, s_cc3UserParalyzed)) ||
		                       (s_cc3UserPoweredDown >= 0 && RA3WeaponStatuses::isOn(obj, s_cc3UserPoweredDown)) ||
		                       obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED);
		if (unpowered && !icons.powerStructure.empty())
			seqs[seqCount++] = &icons.powerStructure;
		if (obj->testStatus(OBJECT_STATUS_UNDERGOING_REPAIR) && !obj->testStatus(OBJECT_STATUS_SOLD) && !icons.repairStructure.empty())
			seqs[seqCount++] = &icons.repairStructure;
		if (seqCount > 0)
		{
			// 0x0047CAA0: pos.z + HealthBoxHeightOffset + 0.25 * maxHeightAbovePosition
			Coord3D statusPos;
			m_drawable->getInterpolatedPosition(&statusPos);
			float hbScale = 1.5f, hbOff = 10.0f;
			RA3UIData::cc3HealthBoxParams(obj->getTemplate(), hbScale, hbOff);
			statusPos.z += hbOff + 0.25f * obj->getGeometryInfo().getMaxHeightAbovePosition();
			ICoord2D sc;
			if (TheTacticalView->worldToScreen(&statusPos, &sc))
			{
				const Real k = uiScale * icons.statusIconScale * invZoom;
				const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
				Real totalW = 0.0f;
				const Sage::Asset *texs[2] = {nullptr, nullptr};
				float rects[2][4] = {};
				int validCount = 0;
				for (int s = 0; s < seqCount; ++s)
				{
					const std::vector<const Sage::Asset *> &sq = *seqs[s];
					const size_t idx = frame % sq.size();
					if (RA3UIData::packedImage(sq[idx], texs[validCount], rects[validCount]))
					{
						totalW += rects[validCount][2] * k;
						++validCount;
					}
				}
				Real curX = static_cast<Real>(sc.x) - 0.5f * totalW;
				for (int s = 0; s < validCount; ++s)
				{
					const Real iw = rects[s][2] * k, ih = rects[s][3] * k;
					const Real iy = static_cast<Real>(sc.y) - 0.5f * ih;
					const float uv[4] = {rects[s][0], rects[s][1], rects[s][0] + rects[s][2], rects[s][1] + rects[s][3]};
					const float box[4] = {curX, iy, curX + iw, iy + ih};
					RA3UIData::overlayDrawer(texs[s], uv, box, 0xFFFFFFFFu);
					curX += iw;
				}
			}
		}
	}

	IRegion2D region;
	if (!cc3ComputeHealthRegion(m_drawable, region))
		return TRUE;

	Int x = region.lo.x;
	Int y = region.lo.y;
	Int w = region.hi.x - region.lo.x;
	const Int barH = region.hi.y - region.lo.y; // 7px
	const Bool showBars = cc3ShouldDrawBars(m_drawable);

	if (showBars)
	{
		// 0x0047FDB1 -> 0x0047FD02 -> 0x004703DB: main health bar
		Real maxHp = 0.0f, curHp = 0.0f;
		cc3GetHealth(obj, maxHp, curHp);
		if (maxHp > 0.0f)
		{
			Color hpCols[3];
			cc3HealthColors(curHp / maxHp, hpCols);
			cc3DrawDoubleBorderBar(x, y, w, barH, curHp / maxHp, hpCols);
			y += barH;
		}
		// 0x00472800: ShieldBody (Scrin forcefield shield)
		if (const RA3ShieldBody *sb = RA3ShieldBody::of(obj))
		{
			const Real maxShield = sb->getMaxShield();
			if (maxShield > 0.0f && sb->getShield() > 0.0f)
				cc3DrawProgressRow(x, y, w, barH, sb->getShield() / maxShield);
		}
		// 0x004728D0: StructureUnpackUpdate
		if (const RA3StructureUnpackUpdate *su = RA3StructureUnpackUpdate::of(obj))
		{
			if (su->isActive())
				cc3DrawProgressRow(x, y, w, barH, su->ra3Fraction());
		}
		// 0x0047297A: LifetimeUpdate (summoned / timed units)
		if (const RA3LifetimeUpdate *lu = RA3LifetimeUpdate::of(obj))
		{
			const Real prog = lu->getLifetimeProgress();
			if (prog > 0.0f && prog < 1.0f)
				cc3DrawProgressRow(x, y, w, barH, 1.0f - prog);
		}
		// 0x00472A84: Production queues (local player or observer only)
		if (localOrObserver)
		{
			std::vector<RA3UIData::BarRow> rows;
			RA3UIData::overheadRows(obj, rows);
			for (const RA3UIData::BarRow &r : rows)
				if (r.kind == RA3UIData::BarRow::PRODUCTION)
					cc3DrawProgressRow(x, y, w, barH, r.ratio);
		}
	}

	// 0x00472BD6: Under-construction building progress bar (drawn unconditionally even when unselected/unhovered)
	if (!obj->isEffectivelyDead() && obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	    !obj->getStatusBits().test(OBJECT_STATUS_SOLD))
	{
		cc3DrawProgressRow(x, y, w, barH, obj->getConstructionPercent() * 0.01f);
	}

	if (!showBars)
		return TRUE;

	// 0x00472CA0: Harvester cargo bar (numberBoxes / maxBoxes, or minerLoad)
	if (const AIUpdateInterface *ai = obj->getAI())
	{
		if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
		{
			const Int maxBoxes = truck->getMaxBoxes();
			if (maxBoxes > 0)
			{
				const Real cargoRatio = static_cast<Real>(truck->getNumberBoxes()) / static_cast<Real>(maxBoxes);
				cc3DrawProgressRow(x, y, w, barH, cargoRatio);
			}
		}
	}

	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	if (RA3UIData::overlayDrawer)
	{
		// 0x00472E23: UnitTypeIconBackground + UnitTypeIcon beneath the bar stack on the left
		const Sage::Asset *typeImg = nullptr;
		float offX = 0.0f, offY = 0.0f;
		if (!RA3UIData::unitTypeIconOf(obj, typeImg, offX, offY))
			if (const RA3HordeContain *hc = RA3HordeContain::of(obj))
				if (const Object *sp = hc->getSpeaker())
					RA3UIData::unitTypeIconOf(sp, typeImg, offX, offY);
		const Sage::Asset *bgTex = nullptr, *iconTex = nullptr;
		float br[4], ir[4];
		if (typeImg && w > 4 && RA3UIData::packedImage(icons.unitTypeIconBg, bgTex, br) && RA3UIData::packedImage(typeImg, iconTex, ir))
		{
			Real k = uiScale * icons.unitTypeIconScale * invZoom;
			Real bgW = br[2] * k;
			if (bgW > static_cast<Real>(w) && bgW > 0.0f)
			{
				k *= static_cast<Real>(w) / bgW;
				bgW = static_cast<Real>(w);
			}
			const Real bgH = br[3] * k;
			const Real bx = static_cast<Real>(x) - k;
			const Real by = static_cast<Real>(y) - k;
			const float buv[4] = {br[0], br[1], br[0] + br[2], br[1] + br[3]};
			const float bbox[4] = {bx, by, bx + bgW, by + bgH};
			RA3UIData::overlayDrawer(bgTex, buv, bbox, 0xFFFFFFFFu);

			const Real iw = ir[2] * k, ih = ir[3] * k;
			const Real ix = bx + (bgW - iw) * 0.5f + offX * k;
			const Real iy = by + (bgH - ih) * 0.5f + offY * k;
			const float iuv[4] = {ir[0], ir[1], ir[0] + ir[2], ir[1] + ir[3]};
			const float ibox[4] = {ix, iy, ix + iw, iy + ih};
			RA3UIData::overlayDrawer(iconTex, iuv, ibox, 0xFFFFFFFFu);

			const Int shift = static_cast<Int>(ceilf(bgW));
			x += shift;
			w = std::max(0, w - shift);
		}

		// 0x0047F9C8: ContainPipFrame passenger / garrison pips
		bool isGarr = false;
		std::vector<RA3UIData::ContainPipSlot> slots;
		if (w > 0 && RA3UIData::containPipsOf(obj, isGarr, slots) && !slots.empty())
		{
			const Sage::Asset *frameTex = nullptr;
			float fr[4];
			if (RA3UIData::packedImage(icons.containPipFrame, frameTex, fr))
			{
				Real k = uiScale * icons.containPipScale * invZoom;
				Real fw = fr[2] * k, fh = fr[3] * k, gap = 1.5f * k;
				const Int n = static_cast<Int>(slots.size());
				const Real total = n * fw + (n - 1) * gap;
				if (total > static_cast<Real>(w) && total > 0.0f)
				{
					const Real f = static_cast<Real>(w) / total;
					k *= f;
					fw *= f;
					fh *= f;
					gap *= f;
				}
				const Real top = static_cast<Real>(y) + 0.5f * k;
				const float fuv[4] = {fr[0], fr[1], fr[0] + fr[2], fr[1] + fr[3]};
				for (Int i = 0; i < n; ++i)
				{
					const Real cx = static_cast<Real>(x) + i * (fw + gap);
					const float fbox[4] = {cx, top, cx + fw, top + fh};
					const RA3UIData::ContainPipSlot &sl = slots[static_cast<size_t>(i)];
					if (sl.occupied)
					{
						RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFFFFFFFFu);
						const Sage::Asset *riderImg = sl.icon ? sl.icon : icons.containPip;
						const Sage::Asset *riderTex = nullptr;
						float rir[4];
						if (RA3UIData::packedImage(riderImg, riderTex, rir))
						{
							const Real iw = rir[2] * k, ih = rir[3] * k;
							const Real ix = cx + (fw - iw) * 0.5f + sl.offX * k;
							const Real iy = top + (fh - ih) * 0.5f + sl.offY * k;
							const float iuv[4] = {rir[0], rir[1], rir[0] + rir[2], rir[1] + rir[3]};
							const float ibox[4] = {ix, iy, ix + iw, iy + ih};
							RA3UIData::overlayDrawer(riderTex, iuv, ibox, 0xFFFFFFFFu);
						}
					}
					else
					{
						RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFF464646u);
					}
				}
				y += static_cast<Int>(ceilf(fh + 2.0f * k));
			}
		}

		// 0x0047F8D5: AmmoPipFrame + AmmoPip for RETURN_TO_BASE_TO_RELOAD weapons (local player only)
		if (me && obj->getControllingPlayer() == me && w > 0)
		{
			const Sage::Asset *aFrameTex = nullptr, *aPipTex = nullptr;
			float afr[4], apr[4];
			if (RA3UIData::packedImage(icons.ammoPipFrame, aFrameTex, afr) && RA3UIData::packedImage(icons.ammoPip, aPipTex, apr))
			{
				for (Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot)
				{
					const Weapon *wp = obj->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
					if (!wp || wp->getReloadType() != RETURN_TO_BASE_TO_RELOAD || wp->getClipSize() <= 0)
						continue;
					const Int clip = wp->getClipSize();
					const Int left = static_cast<Int>(RA3Weapon::orNone(wp).ra3ShownAmmo(TheGameLogic ? TheGameLogic->getFrame() : 0));
					Real k = uiScale * icons.ammoPipScale * invZoom;
					Real fw = afr[2] * k, fh = afr[3] * k, pw = apr[2] * k, ph = apr[3] * k, gap = k;
					Real cw = std::max(fw, pw), ch = std::max(fh, ph);
					const Real total = clip * cw + (clip - 1) * gap;
					if (total > static_cast<Real>(w) && total > 0.0f)
					{
						const Real f = static_cast<Real>(w) / total;
						fw *= f;
						pw *= f;
						cw *= f;
						gap *= f;
					}
					const Real top = static_cast<Real>(y) + k;
					const float fuv[4] = {afr[0], afr[1], afr[0] + afr[2], afr[1] + afr[3]};
					const float puv[4] = {apr[0], apr[1], apr[0] + apr[2], apr[1] + apr[3]};
					for (Int i = 0; i < clip; ++i)
					{
						const Real cx = static_cast<Real>(x) + i * (cw + gap);
						const float fbox[4] = {cx + (cw - fw) * 0.5f, top + (ch - fh) * 0.5f, cx + (cw + fw) * 0.5f, top + (ch + fh) * 0.5f};
						RA3UIData::overlayDrawer(aFrameTex, fuv, fbox, 0xFFFFFFFFu);
						if (i < left)
						{
							const float pbox[4] = {cx + (cw - pw) * 0.5f, top + (ch - ph) * 0.5f, cx + (cw + pw) * 0.5f, top + (ch + ph) * 0.5f};
							RA3UIData::overlayDrawer(aPipTex, puv, pbox, 0xFFFFFFFFu);
						}
					}
					y += static_cast<Int>(ceilf(k + ch));
				}
			}
		}

		// 0x004726D6: Faction veterancy rank chevron immediately to the left of the health bar (region.lo.x - iconW, region.lo.y)
		Int rank = static_cast<Int>(obj->getVeterancyLevel()) + 1;
		if (const RA3ExperienceTracker *rxp = RA3ObjectExtension::experienceTracker(const_cast<Object *>(obj)))
			if (rxp->getCurrentRank() > rank)
				rank = rxp->getCurrentRank();
		if (rank >= 2)
		{
			const char *side = (obj->getControllingPlayer() && !obj->getControllingPlayer()->getSide().isEmpty())
				? obj->getControllingPlayer()->getSide().str()
				: obj->getTemplate()->getDefaultOwningSide().str();
			const Sage::Asset *vetImg = RA3UIData::cc3VeterancyIcon(side, rank);
			const Sage::Asset *vetTex = nullptr;
			float vr[4];
			if (RA3UIData::packedImage(vetImg, vetTex, vr))
			{
				const Real k = uiScale * icons.veterancyIconScale * invZoom;
				const Real vw = vr[2] * k, vh = vr[3] * k;
				const Real vx = static_cast<Real>(region.lo.x) - vw;
				const Real vy = static_cast<Real>(region.lo.y);
				const float vuv[4] = {vr[0], vr[1], vr[0] + vr[2], vr[1] + vr[3]};
				const float vbox[4] = {vx, vy, vx + vw, vy + vh};
				RA3UIData::overlayDrawer(vetTex, vuv, vbox, 0xFFFFFFFFu);
			}
		}
	}
	return TRUE;
}
