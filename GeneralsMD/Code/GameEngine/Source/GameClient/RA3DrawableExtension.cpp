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
#include "Common/SageGame.h"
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
#include "GameLogic/Module/CC3Horde.h"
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
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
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
	once): none, as before. The client's effects (TheRA3FXListPlayer: no logic random, 0 CRC). STAND-IN: at the drawable's first update
	(the original's in the creation, its place given before its modules: r26 7C1C90; ours is placed after it is made, so the first
	update, the same logic frame). 2: played, 1: none */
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
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::updating()
{
	// (E243 12-13, V1 CREATE_FX) the first update: its object's onCreate effects (rules 4; GGC_RA3_CREATE_FX_OLD=1: none)
	if (m_createFXState == 0)
		m_createFXState = ra3PlayCreateFX( m_drawable->getObject() );

	if (TheGlobalData && TheGlobalData->m_ra3Only && TheAudio)
		updateMoveLoop();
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
static Bool minerDockOreDrawOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MINER_DOCK_ORE_DRAW_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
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
	if (const PhysicsBehavior *phys = obj ? obj->getPhysics() : nullptr)
	{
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
	// USER_PARALYZED, that is with status 145 (0x007AE860; off 0x00745A50); UNDERPOWERED while the low power has a building
	// that needs it off (0x00841E40); INSIDE_GARRISON while it is in one (UnitAIGarrisonedState, 0x00802AD0 / 0x00802B20)
	if (obj && Sage::isRedAlert3Family())
	{
		static const Int USER_PARALYZED = RA3WeaponStatuses::statusIndex("USER_PARALYZED");
		static const Int INSIDE_GARRISON = RA3WeaponStatuses::statusIndex("INSIDE_GARRISON");
		if (RA3WeaponStatuses::isOn(obj, USER_PARALYZED))
			now.set(MODELCONDITION_PARALYZED);
		if (obj->isKindOf(KINDOF_POWERED) && obj->isDisabledByType(DISABLED_UNDERPOWERED))
			now.set(MODELCONDITION_UNDERPOWERED);
		if (RA3WeaponStatuses::isOn(obj, INSIDE_GARRISON))
			now.set(MODELCONDITION_INSIDE_GARRISON);
	}
	// OpenCNC (Red Alert 3, V4 step 3): MONEY_STORED_AMOUNT_1..4, how much ore an ore mine has left or a miner carries, a
	// quarter each (none: empty). The mine's states drain its pile a quarter at a time (AMOUNT_4 its first frame: full,
	// the original's test3 f736; AMOUNT_3 to AMOUNT_1: NBOreNode1_VAL4..VAL2 to their ends; none: VAL1, empty); a miner
	// shows its load in any of them (Ore_Gold_AHIDL)
	if (obj && TheGlobalData->m_ra3Only && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
	{
		Real full = -1;
		static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
		if (const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of(obj))
		{
			if (oreNode->getStartingBoxes() > 0)
				full = (Real)oreNode->getBoxesStored() / (Real)oreNode->getStartingBoxes();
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
					if (load > 0)
					{
						now.set(MODELCONDITION_CARRYING);
						now.set(MODELCONDITION_MONEY_STORED_AMOUNT_1);
						if (load >= 0.25f)
							now.set(MODELCONDITION_MONEY_STORED_AMOUNT_2);
						if (load >= 0.5f)
							now.set(MODELCONDITION_MONEY_STORED_AMOUNT_3);
						if (load >= 0.75f)
							now.set(MODELCONDITION_MONEY_STORED_AMOUNT_4);
					}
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
	if (obj && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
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
	if (old || obj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || !obj->isDisabled())
		return TRUE;
	static const Bool pantOld = getenv("GGC_RA3_PANT_ANIM_OLD") && getenv("GGC_RA3_PANT_ANIM_OLD")[0] == '1';
	if (!pantOld && draw->getModelConditionFlags().anyIntersectionWith(MAKE_MODELCONDITION_MASK5(
		MODELCONDITION_PACKING_TYPE_1,
		MODELCONDITION_STUNNED_FLAILING,
		MODELCONDITION_IMPENDING_DOOM,
		MODELCONDITION_BUILD_VARIATION_ONE,
		MODELCONDITION_BUILD_VARIATION_TWO)))
		return TRUE;
	if (obj->isDisabledByType(DISABLED_EMP) || obj->isDisabledByType(DISABLED_PARALYZED) || obj->isDisabledByType(DISABLED_UNMANNED))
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
	if (RA3DrawableExtension *x = get(draw))
		x->weaponFired(wslot, specificBarrelToUse);
	kick(draw, recoilAmount, recoilAngle);

	for (DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di && di->handleWeaponFireFX(wslot, specificBarrelToUse, fxl, weaponSpeed, victimPos, damageRadius))
			return true;
	}
	for (DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
	{
		WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		if (wi && wi->handleWeaponFireFX(wslot, specificBarrelToUse, ra3Fxl, weaponSpeed, victimPos, damageRadius))
			return true;
	}
	return false;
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
void RA3DrawableExtension::clearCustomTint(Drawable *draw)
{
	RA3DrawableExtension *x = get(draw);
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
	const Bool flash30Hz = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && m_customTintActive;
	envelope.update( flash30Hz ? 2.0f : 1.0f );	// (TintObjectsNugget: 30 client steps/s)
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
Bool RA3DrawableExtension::getFriendlyOpacity(Real &opacity) const
{
	const Object *obj = m_drawable->getObject();
	if( const RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of( obj ) )
	{
		const Real friendlyOpacity = disguise->getFriendlyOpacity();
		if( friendlyOpacity != INVALID_OPACITY )
			opacity = friendlyOpacity;
		return TRUE;
	}
	if( RA3WeaponStatuses::hasFieldInvisibilityGrant( obj ) )
	{
		opacity = RA3WeaponStatuses::getFieldInvisibilityFriendlyOpacity( obj );
		return TRUE;
	}
	return FALSE;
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
// the body on its locomotor (as Drawable's, with what RA3Locomotor has over it)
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
	switch (locomotor->getAppearance())
	{
		case LOCO_WHEELS_FOUR:
			calcPhysicsXformWheels(locomotor, info);
			break;
		case LOCO_MOTORCYCLE:
			calcPhysicsXformMotorcycle(locomotor, info);
			break;
		case LOCO_TREADS:
			calcPhysicsXformTreads(locomotor, info);
			break;
		case LOCO_HOVER:
		case LOCO_WINGS:
			calcPhysicsXformHoverOrWings(locomotor, info);
			break;
		case LOCO_THRUST:
			calcPhysicsXformThrust(locomotor, info);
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
Real RA3DrawableExtension::moverAccel(const RA3AIUpdateInterface *ai)
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Real curSpd = ai->getRA3Mover()->getLoco().speed * (ai->isRA3ReverseMove() ? -1.0f : 1.0f);
	if (m_prevMoverFrame != frame)
	{
		m_moverAccel = (m_prevMoverFrame == frame - 1) ? (curSpd - m_prevMoverSpeed) : 0.0f;
		m_prevMoverSpeed = curSpd;
		m_prevMoverFrame = frame;
	}
	return m_moverAccel;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::addCorrections(const RA3Locomotor *locomotor, PhysicsXformInfo &info)
{
	DrawableLocoInfo *loco = locoInfoOf(m_drawable);
	if (locomotor->getRudderCorrectionDegree() != 0.0f)
		info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(loco->m_yawModulator += locomotor->getRudderCorrectionRate());
	if (locomotor->getElevatorCorrectionDegree() != 0.0f)
		info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(loco->m_pitchModulator += locomotor->getElevatorCorrectionRate());
	if (locomotor->getRA3AeleronCorrectionDegree() != 0.0f)
		info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_rollModulator += locomotor->getRA3AeleronCorrectionRate());
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformThrust( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	Real THRUST_ROLL = locomotor->getThrustRoll();
	Real WOBBLE_RATE = locomotor->getWobbleRate();
	Real MAX_WOBBLE  = locomotor->getMaxWobble();
	Real MIN_WOBBLE  = locomotor->getMinWobble();

	//
	// this is a kind of quick thrust implementation cause we need scud missiles to wobble *now*,
	// we deal with just adjusting pitch, yaw, and roll just a little bit
	//

	if( WOBBLE_RATE )
	{

		if( loco->m_wobble >= 1.0f )
		{

			if( loco->m_pitch < MAX_WOBBLE - WOBBLE_RATE * 2 )
			{

				loco->m_pitch += WOBBLE_RATE;
				loco->m_yaw += WOBBLE_RATE;

			}
			else
			{

				loco->m_pitch += (WOBBLE_RATE / 2.0f);
				loco->m_yaw += (WOBBLE_RATE / 2.0f);

			}

			if( loco->m_pitch >= MAX_WOBBLE )
				loco->m_wobble = -1.0f;

		}
		else
		{

			if( loco->m_pitch >= MIN_WOBBLE + WOBBLE_RATE * 2.0f )
			{

				loco->m_pitch -= WOBBLE_RATE;
				loco->m_yaw -= WOBBLE_RATE;

			}
			else
			{

				loco->m_pitch -= (WOBBLE_RATE / 2.0f);
				loco->m_yaw -= (WOBBLE_RATE / 2.0f);

			}
			if( loco->m_pitch <= MIN_WOBBLE )
				loco->m_wobble = 1.0f;

		}

		info.m_totalPitch = loco->m_pitch;
		info.m_totalYaw = loco->m_yaw;

	}

	if( THRUST_ROLL )
	{

		loco->m_roll += THRUST_ROLL;
		info.m_totalRoll = loco->m_roll;

	}

}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformHoverOrWings( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real Z_VEL_PITCH_COEFF = locomotor->getPitchByZVelCoef();
	const Real FORWARD_VEL_COEFF = locomotor->getForwardVelCoef();
	const Real LATERAL_VEL_COEFF = locomotor->getLateralVelCoef();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	// OpenCNC (E181 12-06, the aircraft move package; GGC_RA3_AIR_BANK_OLD, read once, the client only; r47_result_C (continued) 4 (c),
	// E1: 532CA0 -> 51E800 for the appearances HOVER / HOVER_TANK / WINGS) a Red Alert 3 one: once a logic frame its roll goes toward
	// -cross(P1 - P0, P2 - P1) x LateralVelocityRollFactor of its last three positions (held to +-72 degrees: its path's bend, no slip
	// or acceleration in it) on the spring (RollStiffness, RollDamping) times UniformAxialDamping; the pitch 0 (51E800 only holds it
	// within AccelPitchLimit, nothing drives it), no yaw (no rudder or elevator read), no height. The Apollo's factor is the XSD's 0:
	// the original's does not roll. The sign: into the turn (E0). GGC_RA3_AIR_BANK_LOG=<object id>: its values each logic frame
	static const Bool s_ra3BankOld = getenv("GGC_RA3_AIR_BANK_OLD") != nullptr && getenv("GGC_RA3_AIR_BANK_OLD")[0] == '1';
	static const Int s_ra3BankLog = getenv("GGC_RA3_AIR_BANK_LOG") != nullptr ? atoi(getenv("GGC_RA3_AIR_BANK_LOG")) : 0;
	const Int ra3App = locomotor->getLocomotorTemplate()->getRA3Appearance();
	if (!s_ra3BankOld && (ra3App == 2 || ra3App == 3 || ra3App == 4))	// (RA3MoverPath.h: HOVER, HOVER_TANK, WINGS)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (m_bankCount == 0 || m_bankFrame != frame)
		{
			if (m_bankCount > 0 && frame != m_bankFrame + 1)
				m_bankCount = 0;	// (not drawn a while: its positions anew)
			m_bankFrame = frame;
			m_bankPos[0] = m_bankPos[1];
			m_bankPos[1] = m_bankPos[2];
			m_bankPos[2] = *obj->getPosition();
			if (m_bankCount < 3)
				++m_bankCount;
			Real target = 0.0f;
			if (m_bankCount >= 3)
			{
				const Coord3D &p0 = m_bankPos[0], &p1 = m_bankPos[1], &p2 = m_bankPos[2];
				const Real cross = (p1.x - p0.x) * (p2.y - p1.y) - (p1.y - p0.y) * (p2.x - p1.x);
				target = -cross * locomotor->getLocomotorTemplate()->getRA3LateralRollFactor();
				const Real limit = 1.2566371f;	// (72 degrees)
				if (target > limit)
					target = limit;
				else if (target < -limit)
					target = -limit;
			}
			loco->m_rollRate += (target - loco->m_roll) * ROLL_STIFFNESS - loco->m_rollRate * ROLL_DAMPING;
			loco->m_roll += loco->m_rollRate * locomotor->getLocomotorTemplate()->getRA3UniformAxialDamping();
			if (RA3Locomotor::ra3LocoXsdOn(obj))
			{
				loco->m_yawModulator += locomotor->getRudderCorrectionRate();
				loco->m_pitchModulator += locomotor->getElevatorCorrectionRate();
				m_rollModulator += locomotor->getRA3AeleronCorrectionRate();
			}
			if (s_ra3BankLog != 0 && s_ra3BankLog == (Int)obj->getID())
				fprintf(stderr, "[ra3bank] f%u %u %s target %.4f roll %.4f rate %.4f (factor %.3f, K %.3f, D %.3f, U %.3f)\n", frame,
					(unsigned)obj->getID(), obj->getTemplate()->getName().str(), target, loco->m_roll, loco->m_rollRate,
					locomotor->getLocomotorTemplate()->getRA3LateralRollFactor(), ROLL_STIFFNESS, ROLL_DAMPING, locomotor->getLocomotorTemplate()->getRA3UniformAxialDamping());
		}
		info.m_totalRoll = loco->m_roll;
		info.m_totalPitch = 0.0f;
		info.m_totalYaw = 0.0f;
		if (RA3Locomotor::ra3LocoXsdOn(obj))
		{
			info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(loco->m_yawModulator);
			info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(loco->m_pitchModulator);
			info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_rollModulator);
		}
		info.m_totalZ = 0.0f;
		return;
	}

	// get our position and direction vector
//const Coord3D *pos = m_drawable->getPosition();
	const Coord3D* dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D* accel = physics->getAcceleration();
	const Coord3D* vel = physics->getVelocity();

	loco->m_pitchRate += ((-PITCH_STIFFNESS * loco->m_pitch) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
	loco->m_rollRate += ((-ROLL_STIFFNESS * loco->m_roll) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;
	info.m_totalRoll = loco->m_roll + loco->m_accelerationRoll;

	if (physics->isMotive())
  {
		if (Z_VEL_PITCH_COEFF != 0.0f)
		{
			const Real TINY_DZ = 0.001f;
			if (fabs(vel->z) > TINY_DZ)
			{
				Real pitch = atan2(vel->z, sqrt(sqr(vel->x)+sqr(vel->y)));
				loco->m_pitch -= Z_VEL_PITCH_COEFF * pitch;
			}
		}

		// cause the chassis to pitch & roll in reaction to current speed
		Real forwardVel = dir->x * vel->x + dir->y * vel->y;
		loco->m_pitch += -(FORWARD_VEL_COEFF * forwardVel);

		Real lateralVel = -dir->y * vel->x + dir->x * vel->y;
		loco->m_roll += -(LATERAL_VEL_COEFF * lateralVel);

		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}

	// limit acceleration pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;



	const Real RUDDER_CORRECTION_DEGREE   = locomotor->getRudderCorrectionDegree();
	const Real RUDDER_CORRECTION_RATE     = locomotor->getRudderCorrectionRate();
	const Real ELEVATOR_CORRECTION_DEGREE = locomotor->getElevatorCorrectionDegree();
	const Real ELEVATOR_CORRECTION_RATE   = locomotor->getElevatorCorrectionRate();
	const Real AELERON_CORRECTION_DEGREE  = locomotor->getRA3AeleronCorrectionDegree();
	const Real AELERON_CORRECTION_RATE    = locomotor->getRA3AeleronCorrectionRate();

  info.m_totalYaw = RUDDER_CORRECTION_DEGREE * sin( loco->m_yawModulator += RUDDER_CORRECTION_RATE );
  info.m_totalPitch += ELEVATOR_CORRECTION_DEGREE * cos( loco->m_pitchModulator += ELEVATOR_CORRECTION_RATE );
	if (AELERON_CORRECTION_DEGREE != 0.0f && RA3Locomotor::ra3LocoXsdOn(obj))
		info.m_totalRoll += AELERON_CORRECTION_DEGREE * sin( m_rollModulator += AELERON_CORRECTION_RATE );


	info.m_totalZ = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E194 12-07, the playtest package: PT7-1 / PT6-B1; 525AA0 from 526BD0, E1 cl30 (r48_result_C 4-1) + E2 data;
	claude_docs/pkg_playtest_1207.md 1) the ground under a Red Alert 3 body whose locomotor has UseTerrainSmoothing, as the original's:
	four corners (pos +- L/2 dir +- W/2 perp), each over the water at the water's surface (85A780; ours isUnderwater), else at its
	layer's height, held to z + (L+W)/2; any corner more than (L+W)/2 off the body's z: FALSE (the centre's normal, the caller's own);
	else the corners' normal n: pitch = asin(n.dir), roll = asin(n.perp). On the sea all four corners are on the surface: level (the
	Riptide ACV rocked on the sea floor's slope before). STAND-IN: L / W = the geometry's major / minor radius x 2 (the original's
	obj+0x134 / +0x138, E0); 6FDD90's term 0 (E0); a SEA_LEVEL locomotor's corner on land not lowered by loco+0x54 + loco+0x44 (E0);
	n = the cross of the diagonals (the original sums the corners' pairwise crosses: the same direction for four points in a plane) */
// OpenCNC (E243 12-13, V1 WHEELS_SEA_CORNER: R50-45 Q4) landLower: a corner on land lowered by it (ra3SeaCornerLower; 0: as before)
static Bool ra3TerrainSmoothPose( const Object *obj, const Coord3D *pos, const Coord3D *dir, Real &pitch, Real &roll, Real h[4], Bool water[4],
		Real landLower )
{
	const Real L = obj->getGeometryInfo().getMajorRadius() * 2.0f;
	const Real W = obj->getGeometryInfo().getMinorRadius() * 2.0f;
	const Real limit = (L + W) * 0.5f;
	if (limit <= 0.0f)
		return FALSE;
	// the corners in turn round the body: front left, front right, rear right, rear left (perp = (-dir.y, dir.x): left)
	static const Real SL[4] = { 1.0f, 1.0f, -1.0f, -1.0f };
	static const Real SW[4] = { 1.0f, -1.0f, -1.0f, 1.0f };
	Coord3D c[4];
	Bool fallBack = FALSE;
	for (Int k = 0; k < 4; ++k)
	{
		c[k].x = pos->x + SL[k] * 0.5f * L * dir->x - SW[k] * 0.5f * W * dir->y;
		c[k].y = pos->y + SL[k] * 0.5f * L * dir->y + SW[k] * 0.5f * W * dir->x;
		Real waterZ = 0.0f;
		water[k] = TheTerrainLogic->isUnderwater( c[k].x, c[k].y, &waterZ );
		Real z = water[k] ? waterZ : TheTerrainLogic->getLayerHeight( c[k].x, c[k].y, obj->getLayer() );
		if (!water[k])
			z -= landLower;	// OpenCNC (E243 12-13, V1 WHEELS_SEA_CORNER) 525AA0: a SEA_LEVEL locomotor's corner on land
		if (z > pos->z + limit)
			z = pos->z + limit;
		if (fabs(z - pos->z) > limit)
			fallBack = TRUE;
		c[k].z = h[k] = z;
	}
	if (fallBack)
		return FALSE;
	const Coord3D d1 = { c[2].x - c[0].x, c[2].y - c[0].y, c[2].z - c[0].z };
	const Coord3D d2 = { c[3].x - c[1].x, c[3].y - c[1].y, c[3].z - c[1].z };
	Coord3D n;
	n.x = d1.y * d2.z - d1.z * d2.y;
	n.y = d1.z * d2.x - d1.x * d2.z;
	n.z = d1.x * d2.y - d1.y * d2.x;
	if (n.z < 0.0f)
	{
		n.x = -n.x;
		n.y = -n.y;
		n.z = -n.z;
	}
	const Real len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
	if (len <= 0.0f)
		return FALSE;
	Real sp = (n.x * dir->x + n.y * dir->y) / len;
	Real sr = (n.y * dir->x - n.x * dir->y) / len;
	sp = sp > 1.0f ? 1.0f : (sp < -1.0f ? -1.0f : sp);
	sr = sr > 1.0f ? 1.0f : (sr < -1.0f ? -1.0f : sr);
	pitch = asinf(sp);
	roll = asinf(sr);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 WHEELS_SEA_CORNER: R50-45 Q4, r50_result_D; 715180-7151B4 E2, 525AA0 E1) how
	much 525AA0 lowers a corner on land (not over the water): a SEA_LEVEL locomotor's (Red Alert 3's BehaviorZ 1) preferred height now
	(+0x44) plus +0x54 (0: no other writer, E1): the Tsunami's water locomotor (PreferredHeight -4) ground + 4; the others 0. Rules 4 in the
	Red Alert 3 mode (WATER_WHEELS' new way); GGC_RA3_WHEELS_SEA_CORNER_OLD=1 (read once): 0, as before. The client's pose (0 CRC) */
//-------------------------------------------------------------------------------------------------
static Real ra3SeaCornerLower( const RA3Locomotor *locomotor )
{
	static const Bool s_old = getenv("GGC_RA3_WHEELS_SEA_CORNER_OLD") != nullptr && getenv("GGC_RA3_WHEELS_SEA_CORNER_OLD")[0] == '1';
	const Int SEA_LEVEL = 1;	// (Locomotor.cpp TheRA3LocoZNames: NO_MOTIVE_FORCE 0, SEA_LEVEL 1)
	if (s_old || locomotor == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return 0.0f;
	return locomotor->getLocomotorTemplate()->getRA3BehaviorZ() == SEA_LEVEL ? locomotor->getPreferredHeight() : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 WHEELS_OVERLAP: R50-45 Q6, r50_result_D; 526BD0 E1 cl30: 525AA0 at its start
	whatever it overlaps, no other branch) the treads take the four corners while they ride on what they crush too. Rules 4 in the Red
	Alert 3 mode (ra3TerrainSmoothGround asks the rest); GGC_RA3_WHEELS_OVERLAP_OLD=1 (read once): not while it overlaps, as before. The
	client's pose (0 CRC) */
//-------------------------------------------------------------------------------------------------
static Bool ra3SmoothOverlapOn()
{
	static const Bool s_old = getenv("GGC_RA3_WHEELS_OVERLAP_OLD") != nullptr && getenv("GGC_RA3_WHEELS_OVERLAP_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DrawSmoothDecalR3On()
{
	const char *v = getenv("GGC_RA3_DRAW_SMOOTH_DECAL_R3_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Real RA3DrawableExtension::centerSmoothAngleForTest( Real dot )
{
	if (ra3DrawSmoothDecalR3On())
	{
		const Real clamped = dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot);
		return asinf( clamped );
	}
	return dot * (PI / 2.0f);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E194 12-07, PT7-1; Route 3 R3-3 0x525AA0 LABEL_17) the wheels' and the treads' ground pitch / roll (526BD0 =
	FOUR_WHEELS / TREADS): a Red Alert 3 locomotor with UseTerrainSmoothing under rules 4 takes ra3TerrainSmoothPose's 4-corner
	pose when valid, and on !UseTerrainSmoothing or corner height fallback takes 0x525AA0 LABEL_17's asinf(n . dir) / asinf(n . perp)
	from the centre layer normal (GGC_RA3_DRAW_SMOOTH_DECAL_R3_OLD=1: Zero Hour's dot * pi/2, as before). Client only (0 CRC). */
static void ra3TerrainSmoothGround( const Object *obj, const RA3Locomotor *locomotor, const Coord3D *pos, const Coord3D *dir,
	Real &groundPitch, Real &groundRoll, Real bodyPitch, Real bodyRoll, const char *kind )
{
	static const Bool s_old = getenv("GGC_RA3_WATER_WHEELS_OLD") != nullptr && getenv("GGC_RA3_WATER_WHEELS_OLD")[0] == '1';
	static const char *s_log = getenv("GGC_RA3_WHEELS_LOG");
	const Bool smoothing = locomotor->getLocomotorTemplate()->getRA3UseTerrainSmoothing();
	const Bool rules4On = !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
	const Bool on = smoothing && rules4On;
	const Bool centerAsinOn = rules4On && ra3DrawSmoothDecalR3On();
	Bool logIt = FALSE;
	if (s_log != nullptr)	// (a comma-separated list of template names)
	{
		const AsciiString &name = obj->getTemplate()->getName();
		for (const char *p = s_log; !logIt && *p; )
		{
			const char *e = strchr(p, ',');
			const size_t n = e ? (size_t)(e - p) : strlen(p);
			logIt = n == (size_t)name.getLength() && strncmp(p, name.str(), n) == 0;
			p = e ? e + 1 : p + n;
		}
	}
	if (!on && !centerAsinOn && !logIt)
		return;
	Real pitch = groundPitch, roll = groundRoll, h[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	Bool water[4] = { FALSE, FALSE, FALSE, FALSE };
	const Bool corners = smoothing && ra3TerrainSmoothPose( obj, pos, dir, pitch, roll, h, water, ra3SeaCornerLower( locomotor ) );	// (E243, Q4)
	if (logIt)
		fprintf(stderr, "[wheels] f%u %u %s %s smoothing %d on %d xyz %.2f %.2f %.2f centre %.4f %.4f corners %d %.4f %.4f body %.4f %.4f h %.2f%s %.2f%s %.2f%s %.2f%s\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), kind, (int)smoothing, (int)on,
			pos->x, pos->y, pos->z, groundPitch, groundRoll, (int)corners, pitch, roll, bodyPitch, bodyRoll,
			h[0], water[0] ? "w" : "", h[1], water[1] ? "w" : "", h[2], water[2] ? "w" : "", h[3], water[3] ? "w" : "");
	if (on && corners)
	{
		groundPitch = pitch;
		groundRoll = roll;
	}
	else if (centerAsinOn)
	{
		// IDA 0x525AA0 LABEL_17: centre layer normal -> pitch = asin(nx*dir.x + ny*dir.y), roll = asin(ny*dir.x - nx*dir.y)
		Coord3D n = { 0.0f, 0.0f, 1.0f };
		TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &n );
		Real sp = n.x * dir->x + n.y * dir->y;
		Real sr = n.y * dir->x - n.x * dir->y;
		sp = sp > 1.0f ? 1.0f : (sp < -1.0f ? -1.0f : sp);
		sr = sr > 1.0f ? 1.0f : (sr < -1.0f ? -1.0f : sr);
		groundPitch = asinf( sp );
		groundRoll = asinf( sr );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformTreads( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real OVERLAP_SHRINK_FACTOR = 0.8f;
	const Real FLATTENED_OBJECT_HEIGHT = 0.5f;
	const Real LEAVE_OVERLAP_PITCH_KICK = PI/128;
	const Real OVERLAP_ROUGH_VIBRATION_FACTOR = 5.0f;
	const Real MAX_ROUGH_VIBRATION = 0.5f;
	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	const Bool xsdOn = RA3Locomotor::ra3LocoXsdOn(obj);

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	// get our position and direction vector
	const Coord3D *pos = m_drawable->getPosition();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();
	const Coord3D *vel = physics->getVelocity();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
/*	Real hheight = */ TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	// override surface normal if we are overlapping another object - crushing it
	Real overlapZ = 0.0f;

	// get object we are currently overlapping, if any
	Object* overlapped = TheGameLogic->findObjectByID(physics->getCurrentOverlap());
	if (overlapped && overlapped->isKindOf(KINDOF_SHRUBBERY)) {
		overlapped = nullptr; // We just smash through shrubbery.  jba.
	}

	if (overlapped)
	{
		const Coord3D *overPos = overlapped->getPosition();
		Real dx = overPos->x - pos->x;
		Real dy = overPos->y - pos->y;
		Real centerDistSqr = sqr(dx) + sqr(dy);

		// compute maximum distance between objects, if their edges just touched
		Real ourSize = m_drawable->getDrawableGeometryInfo().getBoundingCircleRadius();
		Real otherSize = overlapped->getGeometryInfo().getBoundingCircleRadius();
		Real maxCenterDist = otherSize + ourSize;

		// shrink the overlap distance a bit to avoid floating
		maxCenterDist *= OVERLAP_SHRINK_FACTOR;
		if (centerDistSqr < sqr(maxCenterDist))
		{
			Real centerDist = sqrtf(centerDistSqr);
			Real amount = 1.0f - centerDist/maxCenterDist;
			if (amount < 0.0f)
				amount = 0.0f;
			else if (amount > 1.0f)
				amount = 1.0f;

			// rough vibrations proportional to speed when we drive over something
			Real rough = (vel->x*vel->x + vel->y*vel->y) * OVERLAP_ROUGH_VIBRATION_FACTOR;
			if (rough > MAX_ROUGH_VIBRATION)
				rough = MAX_ROUGH_VIBRATION;

			Real height = overlapped->getGeometryInfo().getMaxHeightAbovePosition();

			// do not "go up" flattened crushed things
			Bool flat = false;
			if (overlapped->isKindOf(KINDOF_LOW_OVERLAPPABLE) ||
					overlapped->isKindOf(KINDOF_INFANTRY) ||
					(overlapped->getBodyModule()->getFrontCrushed() && overlapped->getBodyModule()->getBackCrushed()))
			{
				flat = true;
				height = FLATTENED_OBJECT_HEIGHT;
			}

			if (amount < FLATTENED_OBJECT_HEIGHT && flat == false)
			{
				overlapZ = height * 2.0f * amount;

				// compute vector along "surface"
				// not proportional to actual geometry to avoid overlay steep inclines, etc
				Coord3D v;
				v.x = dx/centerDist;
				v.y = dy/centerDist;
				v.z = 0.2f;		// 0.25

				Coord3D up;
				up.x = GameClientRandomValueReal( -rough, rough );
				up.y = GameClientRandomValueReal( -rough, rough );
				up.z = 1.0f;
				up.normalize();

				Coord3D prp;
				prp.crossProduct( v, up, prp );
				normal.crossProduct( prp, v, normal );

				// compute unit normal
				normal.normalize();
			}
			else
			{
				// sitting on top of object
				overlapZ = height;

				normal.x = GameClientRandomValueReal( -rough, rough );
				normal.y = GameClientRandomValueReal( -rough, rough );
				normal.z = 1.0f;
				normal.normalize();
			}
		}
	}
	else	// no overlap this frame
	{
		// if we had an overlap last frame, and we're now in the air, give a
		// kick to the pitch for effect
		if (physics->getPreviousOverlap() != INVALID_ID && loco->m_overlapZ > 0.0f)
			loco->m_pitchRate += LEAVE_OVERLAP_PITCH_KICK;
	}



	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);
	// OpenCNC (E194 12-07, the playtest package: PT7-1) UseTerrainSmoothing (526BD0 takes the treads too): the four corners, not while
	// it rides on what it crushes (Zero Hour's normal above). GGC_RA3_WATER_WHEELS_OLD=1: as before
	// OpenCNC (E243 12-13, V1 WHEELS_OVERLAP: R50-45 Q6, 526BD0 E1) while it overlaps too (GGC_RA3_WHEELS_OVERLAP_OLD=1: not, as before)
	if (overlapped == nullptr || ra3SmoothOverlapOn())
		ra3TerrainSmoothGround( obj, locomotor, pos, dir, groundPitch, groundRoll, loco->m_pitch, loco->m_roll, "treads" );

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (overlapped || loco->m_overlapZ <= 0.0f)
	{
		loco->m_pitchRate += ((-PITCH_STIFFNESS * (loco->m_pitch - groundPitch)) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
		if (loco->m_pitchRate > 0.0f)
			loco->m_pitchRate *= 0.5f;

		loco->m_rollRate += ((-ROLL_STIFFNESS * (loco->m_roll - groundRoll)) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper
	}

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis recoil dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;
	info.m_totalRoll = loco->m_roll + loco->m_accelerationRoll;

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		const RA3AIUpdateInterface *ownAi = RA3AIUpdateInterface::fromAI(ai);
		if (xsdOn && RA3Mover::handles(obj, locomotor) && ownAi != nullptr && ownAi->getRA3Mover() != nullptr)
		{
			forwardAccel = moverAccel(ownAi);
		}
		if (forwardAccel < 0.0f && xsdOn && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (xsdOn)
		addCorrections(locomotor, info);

	// limit recoil pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	// adjust z
	if (overlapZ > loco->m_overlapZ)
	{
		loco->m_overlapZ = overlapZ;
		/// @todo Z needs to accelerate/decelerate, not be directly set (MSB)
		// loco->m_overlapZ += 0.4f;
		loco->m_overlapZVel = 0.0f;
	}

	Real ztmp = loco->m_overlapZ/2.0f;

	// do fake Z physics
	if (loco->m_overlapZ > 0.0f)
	{
		loco->m_overlapZVel -= 0.2f;
		loco->m_overlapZ += loco->m_overlapZVel;
	}

	if (loco->m_overlapZ <= 0.0f)
	{
		loco->m_overlapZ = 0.0f;
		loco->m_overlapZVel = 0.0f;
	}
	info.m_totalZ = ztmp;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformWheels( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	const Bool xsdOn = RA3Locomotor::ra3LocoXsdOn(obj);

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return ;

	// get our position and direction vector
	const Coord3D *pos = m_drawable->getPosition();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);
	// OpenCNC (E194 12-07, the playtest package: PT7-1) UseTerrainSmoothing: the four corners, the water's surface under a corner over
	// the water (ra3TerrainSmoothGround; hheight, the suspension's and airborne's, as before). GGC_RA3_WATER_WHEELS_OLD=1: as before
	ra3TerrainSmoothGround( obj, locomotor, pos, dir, groundPitch, groundRoll, loco->m_pitch, loco->m_roll, "wheels" );

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne)
	{
		if (DO_WHEELS)
		{
			// Wheels extend when airborne.
			loco->m_wheelInfo.m_framesAirborne = 0;
			loco->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION)
			{
				loco->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				loco->m_wheelInfo.m_rearRightHeightOffset += (MAX_SUSPENSION_EXTENSION - loco->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
			else
			{
				loco->m_wheelInfo.m_rearLeftHeightOffset += (0 - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				loco->m_wheelInfo.m_rearRightHeightOffset += (0 - loco->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(loco->m_pitch + loco->m_accelerationPitch - groundPitch);
		Real rollHeight = width*Sin(loco->m_roll + loco->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4 + fabs(rollHeight)/4;
		return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	const RA3AIUpdateInterface *ownAi = RA3AIUpdateInterface::fromAI(ai);
	const Bool useMover = xsdOn && RA3Mover::handles(obj, locomotor) && ownAi != nullptr && ownAi->getRA3Mover() != nullptr;
	Real curSpeed = useMover ? ownAi->getRA3Mover()->getLoco().speed : physics->getVelocityMagnitude();
#if 1
	Real maxSpeed = ai->getCurLocomotorSpeed();
	// (OpenCNC, rules 4, E92 11-30, AM-5) not with a top speed of 0 (an attribute modifier's SPEED 0: curSpeed / 0)
	if (!airborne && curSpeed > maxSpeed/10 && !(maxSpeed <= 0.0f && SageAttributeModifierPool::zeroOn()))
	{
		Real factor = curSpeed/maxSpeed;
		if (xsdOn)
			factor *= locomotor->getRA3BounceKickTerrainMult(pos);
		if (fabs(loco->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(loco->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8)
		{
			// do the bouncy.
			switch (GameClientRandomValue(0,3))
			{
			case 0:
				loco->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				loco->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				loco->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				loco->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		loco->m_pitchRate += ((-PITCH_STIFFNESS * (loco->m_pitch - groundPitch)) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
		if (loco->m_pitchRate > 0.0f)
			loco->m_pitchRate *= 0.5f;

		loco->m_rollRate += ((-ROLL_STIFFNESS * (loco->m_roll - groundRoll)) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper
	}

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;
	info.m_totalRoll = loco->m_roll + loco->m_accelerationRoll;

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		if (useMover)
		{
			forwardAccel = moverAccel(ownAi);
		}
		if (forwardAccel < 0.0f && xsdOn && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (xsdOn)
		addCorrections(locomotor, info);

	// limit acceleration pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS)
	{
		// calculate each wheel position
		loco->m_wheelInfo.m_framesAirborne = loco->m_wheelInfo.m_framesAirborneCounter;
		loco->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = loco->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f || (useMover && ownAi->isRA3ReverseMove())) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		loco->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - loco->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0) {
			// Front raising up
			newInfo.m_frontLeftHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = -pitchHeight/2 + pitchHeight/4;
			newInfo.m_rearRightHeightOffset = -pitchHeight/2 + pitchHeight/4;
		}	else {
			// Back rasing up.
			newInfo.m_frontLeftHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_rearRightHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
		}
		if (rollHeight>0) {
			// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
			newInfo.m_frontLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {
			// Left rasing up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_frontLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		if (newInfo.m_frontLeftHeightOffset < loco->m_wheelInfo.m_frontLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - loco->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_frontRightHeightOffset < loco->m_wheelInfo.m_frontRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_frontRightHeightOffset += (newInfo.m_frontRightHeightOffset - loco->m_wheelInfo.m_frontRightHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontRightHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < loco->m_wheelInfo.m_rearLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		if (newInfo.m_rearRightHeightOffset < loco->m_wheelInfo.m_rearRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_rearRightHeightOffset += (newInfo.m_rearRightHeightOffset - loco->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearRightHeightOffset;
		}
		//loco->m_wheelInfo = newInfo;
		if (loco->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_frontRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_rearRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
/*
		if (loco->m_wheelInfo.m_frontLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (loco->m_wheelInfo.m_frontRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (loco->m_wheelInfo.m_rearLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (loco->m_wheelInfo.m_rearRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		*/
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	}
	info.m_totalZ += fabs(pitchHeight)/divisor;
	info.m_totalZ += fabs(rollHeight)/divisor;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformMotorcycle( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	const Bool xsdOn = RA3Locomotor::ra3LocoXsdOn(obj);

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return ;

	// get our position and direction vector
	const Coord3D *pos = m_drawable->getPosition();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne)
	{
		if (DO_WHEELS)
		{
			// Wheels extend when airborne.
			loco->m_wheelInfo.m_framesAirborne = 0;
			loco->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION)
			{
				loco->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				loco->m_wheelInfo.m_rearRightHeightOffset = loco->m_wheelInfo.m_rearLeftHeightOffset;
			}
			else
			{
				loco->m_wheelInfo.m_rearLeftHeightOffset += (0 - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				loco->m_wheelInfo.m_rearRightHeightOffset = loco->m_wheelInfo.m_rearLeftHeightOffset;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		//Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(loco->m_pitch + loco->m_accelerationPitch - groundPitch);
		//Real rollHeight = width*Sin(loco->m_roll + loco->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4;// + fabs(rollHeight)/4;
		//return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	const RA3AIUpdateInterface *ownAi = RA3AIUpdateInterface::fromAI(ai);
	const Bool useMover = xsdOn && RA3Mover::handles(obj, locomotor) && ownAi != nullptr && ownAi->getRA3Mover() != nullptr;
	Real curSpeed = useMover ? ownAi->getRA3Mover()->getLoco().speed : physics->getVelocityMagnitude();
#if 1
	Real maxSpeed = ai->getCurLocomotorSpeed();
	// (OpenCNC, rules 4, E92 11-30, AM-5) not with a top speed of 0 (an attribute modifier's SPEED 0: curSpeed / 0)
	if (!airborne && curSpeed > maxSpeed/10 && !(maxSpeed <= 0.0f && SageAttributeModifierPool::zeroOn()))
	{
		Real factor = curSpeed/maxSpeed;
		if (xsdOn)
			factor *= locomotor->getRA3BounceKickTerrainMult(pos);
		if (fabs(loco->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(loco->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8)
		{
			// do the bouncy.
			switch (GameClientRandomValue(0,3))
			{
			case 0:
				loco->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				loco->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				loco->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				loco->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		loco->m_pitchRate += ((-PITCH_STIFFNESS * (loco->m_pitch - groundPitch)) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
		loco->m_rollRate += ((-ROLL_STIFFNESS * (loco->m_roll - groundRoll)) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper
	}
	else
	{
		//Autolevel
		loco->m_pitchRate += ( (-PITCH_STIFFNESS * loco->m_pitch) + (-PITCH_DAMPING * loco->m_pitchRate) );		// spring/damper
		loco->m_rollRate += ( (-ROLL_STIFFNESS * loco->m_roll) + (-ROLL_DAMPING * loco->m_rollRate) );		// spring/damper
	}

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;


  // THis logic had recently been added to Drawable::applyPhysicsXform(), which was naughty, since it clamped the roll in every drawable in the game
  // Now only motorcycles enjoy this constraint
  Real unclampedRoll = loco->m_roll + loco->m_accelerationRoll;
  info.m_totalRoll = (unclampedRoll > 0.5f && unclampedRoll < -0.5f ? unclampedRoll : 0.0f);

	if( airborne )
	{
	}

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		if (useMover)
		{
			forwardAccel = moverAccel(ownAi);
		}
		if (forwardAccel < 0.0f && xsdOn && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (xsdOn)
		addCorrections(locomotor, info);

	// limit acceleration pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS)
	{
		// calculate each wheel position
		loco->m_wheelInfo.m_framesAirborne = loco->m_wheelInfo.m_framesAirborneCounter;
		loco->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = loco->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f || (useMover && ownAi->isRA3ReverseMove())) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		loco->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - loco->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0)
		{
			// Front raising up
			newInfo.m_frontLeftHeightOffset		= SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset		= -pitchHeight/2 + pitchHeight/4;
			newInfo.m_frontRightHeightOffset	= newInfo.m_frontLeftHeightOffset;
			newInfo.m_rearRightHeightOffset		= newInfo.m_rearLeftHeightOffset;
		}
		else
		{
			// Back raising up.
			newInfo.m_frontLeftHeightOffset		= (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset		= SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_frontRightHeightOffset	= newInfo.m_frontLeftHeightOffset;
			newInfo.m_rearRightHeightOffset		= newInfo.m_rearLeftHeightOffset;
		}
		/*
		if (rollHeight>0) {
			// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {
			// Left raising up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		*/
		if (newInfo.m_frontLeftHeightOffset < loco->m_wheelInfo.m_frontLeftHeightOffset)
		{
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - loco->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
			loco->m_wheelInfo.m_frontRightHeightOffset = loco->m_wheelInfo.m_frontLeftHeightOffset;
		}
		else
		{
			loco->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
			loco->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < loco->m_wheelInfo.m_rearLeftHeightOffset)
		{
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
			loco->m_wheelInfo.m_rearRightHeightOffset = loco->m_wheelInfo.m_rearLeftHeightOffset;
		}
		else
		{
			loco->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
			loco->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		//loco->m_wheelInfo = newInfo;
		if (loco->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION)
		{
			loco->m_wheelInfo.m_frontLeftHeightOffset = MAX_SUSPENSION_EXTENSION;
			loco->m_wheelInfo.m_frontRightHeightOffset = MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION)
		{
			loco->m_wheelInfo.m_rearLeftHeightOffset = MAX_SUSPENSION_EXTENSION;
			loco->m_wheelInfo.m_rearRightHeightOffset = MAX_SUSPENSION_EXTENSION;
		}
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	}

	if( !airborne )
	{
		info.m_totalZ += fabs(pitchHeight)/divisor;
		info.m_totalZ += fabs(rollHeight)/divisor;
	}
}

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
	if (me && obj->getControllingPlayer() != me && (obj->getTeam() == nullptr || me->getRelationship(obj->getTeam()) != ALLIES))
		return FALSE;
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body == nullptr || body->getHealth() >= body->getMaxHealth())
		return FALSE;
	// now - the body's last healing <= round(HealingIconDisplayTime x [CDBC58] + 0.5) ([CDBC58] the frame rate: 15, E0)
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
	anchor. STAND-INs: the anchor the health bar's top (527900's 5277A0: the drawable's place + its draw data's +0xC0 offset + its
	geometry's top, E0 here); 1 / the display's vt+0xEC left out (as the ammo pips'); the sequence a frame a logic frame (51A4D0's rate E0).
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
/// narrowed to the bar's width when wider; the row's height (0: not drawn: no images, no drawer). STAND-IN: 51EAE0 also scales them
/// by the interface's size (1 / display vt+0xEC x 51A3B0, E0); ours are drawn at the images' size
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

/// the health bar and the rows under it (the health bar's own test before: seen, selected or under the mouse)
void ra3DrawBars(const Object *obj, const IRegion2D *region)
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real health = body ? body->getHealth() : 0.0f, maxHealth = body ? body->getMaxHealth() : 0.0f;
	// (as before: none at no health or none at all; 52EEA0 draws none for a maximum of 0)
	if (maxHealth <= 0.0f || health <= 0.0f)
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
Bool RA3DrawableExtension::drawHealthBar(const IRegion2D *healthBarRegion, Bool &show)
{
	if (!TheGlobalData->m_ra3Only)
		return FALSE;
	// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad's member, while its squad is selected or under the mouse
	const Drawable *self = CC3HordeMemberUpdate::standIn(m_drawable);
	// OpenCNC (R11.3): Red Alert 3's ShowAllHealthBars key: every unit's and building's (what can be selected, anyone's;
	// not the trees and the props: GameClient/RA3HotKeys.h)
	const Bool all = RA3HotKeys::allHealthBars() && self->isSelectable();
	show = TheGlobalData->m_showObjectHealth &&
		(all || self->isSelected() || (TheInGameUI && (TheInGameUI->getMousedOverDrawableID() == self->getID())));
	if (!ra3HudBarsOn())
		return FALSE;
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
	const Object *obj = m_drawable->getObject();
	if (obj && !obj->isKindOf( KINDOF_FORCEATTACKABLE ))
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
