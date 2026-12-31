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

// ---------------------------------------------------------------------------
// RA3AIUpdateInterface.cpp -- Standalone 1:1 RA3 AIUpdate implementation
// (AIUpdate.xsd, retail hash 0x99FA55D1).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/ActionManager.h"
#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/CustomSageRules.h"
#include "Common/PerfStats.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/UnitTrace.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameClient/Drawable.h"

#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Bridge.h"
#include "GameLogic/AI.h"
#include "GameLogic/AI/Steering/SteeringSystem.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/AI/NavMesh/NavMeshSystem.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstring>
#include <map>
#include <typeinfo>

#define SLEEPY_AI

namespace RA3FireRound
{
	void heldRequest( Object *obj, Object *victim, const Coord3D *pos = nullptr );
	void fireNow( Object *obj, Object *victim, const Coord3D *pos );
}

//-------------------------------------------------------------------------------------------------
RA3AIUpdateModuleData::RA3AIUpdateModuleData()
{
	m_ra3IdleScanDelay = -1.0f;
	m_ra3ReacquireDelay = 60.0f;
	m_ra3StartupDelay = 0.0f;
	m_ra3SympathyRange = 0.0f;
	m_ra3CanPickDynamicTargets = TRUE;
	m_ra3CanPickDynamicTargetType = 8; // ALWAYS
	m_ra3CanAutoAcquireNonAutoAcquirable = FALSE;
	m_ra3FirstAIModule = FALSE;
	m_ra3RotateToTarget = FALSE;
	m_ra3NoChooser = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 7E3ED0 (E1): a set by its number, or none
const RA3LocomotorSetTemplateVector *RA3AIUpdateModuleData::findRA3LocomotorSetVector(LocomotorSetType t) const
{
	if (m_ra3LocomotorSets.empty())
		return nullptr;
	RA3LocomotorSetTemplateMap::const_iterator it = m_ra3LocomotorSets.find(t);
	if (it == m_ra3LocomotorSets.end())
		return nullptr;
	return &it->second;
}

//-------------------------------------------------------------------------------------------------
static const char *const s_ra3LocomotorSetNames[] =
{
	"SET_NORMAL",
	"SET_NORMAL_UPGRADED",
	"SET_FREEFALL",
	"SET_WANDER",
	"SET_PANIC",
	"SET_TAXIING",
	"SET_SUPERSONIC",
	"SET_SLUGGISH",
	"SET_ATTACKING",
	"SET_EXITING_PRODUCTION",
	"SET_SPECIALABILITY_ACTIVE",
	nullptr
};
static_assert(ARRAY_SIZE(s_ra3LocomotorSetNames) == LOCOMOTORSET_COUNT + 1, "Incorrect array size");

/*static*/ void RA3AIUpdateModuleData::parseRA3LocomotorSet(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	ThingTemplate *tt = static_cast<ThingTemplate *>(instance);
	AIUpdateModuleData *baseAI = tt ? tt->friend_getAIModuleInfo() : nullptr;
	if (!baseAI)
	{
		DEBUG_CRASH(("Attempted to specify RA3LocomotorSet for object %s without an AIUpdate block.", tt ? tt->getName().str() : "?"));
		throw INI_INVALID_DATA;
	}
	RA3AIUpdateModuleData *self = static_cast<RA3AIUpdateModuleData *>(baseAI);
	const char *setTok = ini->getNextToken(" \t\r\n=");
	const Int setIdx = INI::scanIndexList(setTok, s_ra3LocomotorSetNames);
	const LocomotorSetType set = (LocomotorSetType)setIdx;
	self->m_ra3LocomotorSets[set].clear();
	for (const char *token = ini->getNextTokenOrNull(" \t\r\n"); token != nullptr; token = ini->getNextTokenOrNull(" \t\r\n"))
	{
		if (!*token || stricmp(token, "None") == 0)
			continue;
		const char *c1 = strchr(token, ':');
		const char *c2 = c1 ? strchr(c1 + 1, ':') : nullptr;
		AsciiString locoName;
		Real speed = 30.0f;
		Real gravityMult = 1.0f;
		if (c1)
		{
			locoName.set(token, (Int)(c1 - token));
			speed = (Real)atof(c1 + 1);
			if (c2)
				gravityMult = (Real)atof(c2 + 1);
		}
		else
		{
			locoName.set(token);
		}
		if (locoName.isEmpty() || stricmp(locoName.str(), "None") == 0)
			continue;
		const RA3LocomotorTemplate *lt = TheRA3LocomotorTemplateStore
			? TheRA3LocomotorTemplateStore->findLocomotorTemplate(NAMEKEY(locoName))
			: nullptr;
		if (!lt)
		{
			DEBUG_CRASH(("RA3LocomotorTemplate %s not found!", locoName.str()));
			throw INI_INVALID_DATA;
		}
		self->m_ra3LocomotorSets[set].push_back({lt, speed, gravityMult});
	}
	if (AIUpdateModuleData *otherBase = tt->friend_getAdditionalAIModuleInfo())
	{
		RA3AIUpdateModuleData *other = static_cast<RA3AIUpdateModuleData *>(otherBase);
		if (other != self)
			other->m_ra3LocomotorSets[set] = self->m_ra3LocomotorSets[set];
	}
}

//-------------------------------------------------------------------------------------------------
static const char *const TheRA3DynamicTargetTypeNames[] = { "NEVER", "ATTACK_MOVE", "AGGRESSIVE_STANCE", "ALWAYS", nullptr };

TurretAIData *RA3AIUpdateModuleData::newTurretData() const
{
	return newInstance(RA3TurretAIData);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3AIUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	AIUpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "RA3Turret3", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_3]) },
		{ "RA3Turret4", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_4]) },
		{ "RA3Turret5", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_5]) },
		{ "RA3Turret6", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_6]) },
		{ "RA3Turret7", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_7]) },
		{ "RA3Turret8", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_8]) },
		{ "RA3Turret9", AIUpdateModuleData::parseTurret, nullptr, offsetof(RA3AIUpdateModuleData, m_turretData[TURRET_9]) },
		{ "RA3MachineMode", INI::parseInt, nullptr, offsetof(RA3AIUpdateModuleData, m_stateMachineMode) },
		{ "RA3IdleScanDelay", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3IdleScanDelay) },
		{ "RA3ReacquireDelay", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3ReacquireDelay) },
		{ "RA3StartupDelay", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3StartupDelay) },
		{ "RA3OwnIdleScanDelay", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3OwnIdleScanDelay) },
		{ "RA3OwnReacquireDelay", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3OwnReacquireDelay) },
		{ "RA3OwnStartupDelay", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3OwnStartupDelay) },
		{ "RA3SympathyRange", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3SympathyRange) },
		{ "RA3CanPickDynamicTargets", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3CanPickDynamicTargets) },
		{ "RA3CanPickDynamicTargetType", INI::parseBitString32, TheRA3DynamicTargetTypeNames, offsetof(RA3AIUpdateModuleData, m_ra3CanPickDynamicTargetType) },
		{ "RA3CanAutoAcquireNonAutoAcquirable", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3CanAutoAcquireNonAutoAcquirable) },
		{ "RA3MaxCombineChildren", INI::parseInt, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3MaxCombineChildren) },
		{ "RA3FirstAIModule", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3FirstAIModule) },
		{ "RA3RotateToTargetWhenAiming", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3RotateToTarget) },
		{ "RA3NoTargetChooser", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3NoChooser) },
		{ "RA3WeaponSetActiveWhenDisabled", RA3AIUpdateModuleData::parseRA3WeaponSetActive, nullptr, 0 },
		{ "RA3DefaultLocomotorSet", INI::parseInt, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3DefaultLocomotorSet) },
		{ "RA3CanChaseAttack", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3CanChaseAttack) },
		{ "RA3CheckVisionRange", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3CheckVisionRange) },
		{ "RA3CanOnlyAttackTargetsInFront", INI::parseBool, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3CanOnlyAttackTargetsInFront) },
		{ "RA3ComboLocoAttackDistance", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3ComboLocoAttackDistance) },
		{ "RA3StopChaseDistance", INI::parseReal, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3StopChaseDistance) },
		{ "RA3TargetingCompare", INI::parseQuotedAsciiString, nullptr, offsetof(RA3AIUpdateModuleData, m_ra3CompareList) },
		{ "RA3ObjectVisionRule", RA3AIUpdateModuleData::parseRA3VisionRule, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3AIUpdateModuleData::parseRA3VisionRule(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3AIUpdateModuleData *self = static_cast<RA3AIUpdateModuleData *>(instance);
	const char *multTok = ini->getNextTokenOrNull();
	if (multTok == nullptr)
		return;
	RA3VisionRangeRule rule;
	rule.mult = (Real)atof(multTok);
	rule.filter.parse(ini);
	self->m_ra3VisionRules.push_back(rule);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3AIUpdateModuleData::parseRA3WeaponSetActive(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3AIUpdateModuleData *self = static_cast<RA3AIUpdateModuleData *>(instance);
	self->m_ra3WeaponSetActiveMask.clear();
	self->m_ra3WeaponSetActiveWhileBusy = FALSE;
	self->m_ra3HasWeaponSetActiveSpec = TRUE;
	for (const char *token = ini->getNextTokenOrNull(); token != nullptr; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "NONE") == 0)
			continue;
		if (stricmp(token, "TEMPORARILY_BUSY") == 0)
		{
			self->m_ra3WeaponSetActiveWhileBusy = TRUE;
			continue;
		}
		Int bit = DisabledMaskType::getSingleBitFromName(token);
		if (bit < 0)
		{
			AsciiString full;
			full.format("DISABLED_%s", token);
			bit = DisabledMaskType::getSingleBitFromName(full.str());
		}
		if (bit >= 0)
			self->m_ra3WeaponSetActiveMask.set((DisabledType)bit, 1);
	}
}

//-------------------------------------------------------------------------------------------------
RA3AIUpdateInterface::RA3AIUpdateInterface( Thing *thing, const ModuleData *moduleData )
	: AIUpdateInterface( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	m_hasExtendedAI = TRUE;
	m_ra3GuardPoint.zero();
	m_ra3DupPos.zero();
	m_ra3ExtendGoal.zero();
	m_ra3ScanBase = TheGameLogic ? TheGameLogic->getFrame() + 1 : 1;
	chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

//-------------------------------------------------------------------------------------------------
RA3AIUpdateInterface::~RA3AIUpdateInterface()
{
	if (RA3Pathfinder *grid = RA3Pathfinder::get())	// (7C2700 -> 6A0980: no claim of a deleted object stays in a cell)
		grid->giveBackAll( m_ra3PathRec );
	m_ra3LocomotorSet.clear();
	m_ra3CurLocomotor = nullptr;
	if (m_ra3Mover)
	{
		deleteInstance(m_ra3Mover);
		m_ra3Mover = nullptr;
	}
	deleteMachineAndTurrets();
}

//-------------------------------------------------------------------------------------------------
/// The one 6D9220 asks for (its virtual +676): by the kind the module data names
AIStateMachine *RA3AIUpdateInterface::makeStateMachine()
{
	if (const SageFsm::GameTable *fsm = CustomSageRules::fsmTable(getObject()))
	{
		const SageFsm::Site site = RA3OreMinerBehavior::of(getObject()) != nullptr ? SageFsm::SITE_SUPPLY_TRUCK : SageFsm::SITE_UNIT;
		if (AIStateMachine *machine = SageFsm::makeMachine(fsm, site, getObject(), getRA3AIUpdateModuleData()->m_stateMachineMode, "AIUpdateInterfaceMachine"))
			return machine;
	}
	return newInstance(RA3StateMachine)( getObject(), "AIUpdateInterfaceMachine" );
}

//-------------------------------------------------------------------------------------------------
static std::vector<ObjectID> s_newborn;		// (between two frames: those disabled since they were made, and those made after the updates)

/** (77D260 -> 7640F0 -> 609B20 -> 6016A0, E1 + E2) an object is made without a stance, its root in 0 (7C1C90 -> 6D9220; 7F23C0 finds none). Its stance module's first update, in
	* the same frame when it is made before the updates or in them (phase 2, the last), gives it the first one and its root goes 0 -> 16 or another stance's root, whose own
	* first state is entered then: so its AI's first update, the next frame, already updates that one. A jet made in the air has its goal over it then (8006A0 ends with its
	* update) and climbs in that update (test21 S2, E3: TAKING_OFF in the frame it is made in, 15 up in the next; t33c, E3: the refinery's miner). Ours: before the updates
	* begin, and once more when they are over. One with an order by then has left its first state. While anything disables it (a container: HELD) the module does not work
	* (6EAA50; Uprising's 6FBDC0, E2): it waits, without a stance (RA3StancesBehavior::hasStance). CSE_RA3_ROOT_AT_BIRTH_OLD=1: in its AI's first update, which does no more */
void RA3AIUpdateInterface::ra3BeginNewborn()
{
	const Bool waits = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_STANCE_UNTOLD_OLD"));
	std::vector<ObjectID> later;
	for (size_t i = 0; i < s_newborn.size(); ++i)		// (one may make another)
	{
		Object *obj = TheGameLogic->findObjectByID(s_newborn[i]);
		RA3AIUpdateInterface *ai = obj != nullptr && !obj->isDestroyed() ? RA3AIUpdateInterface::of(obj) : nullptr;
		if (ai == nullptr)
			continue;
		if (waits && (obj->isDisabled() || ai->ra3FrozenNow()))
		{
			later.push_back(s_newborn[i]);
			continue;
		}
		if (RA3StancesBehavior *stances = RA3StancesBehavior::of(obj))
			stances->giveFirst();
		if (SageMachine *root = dynamic_cast<SageMachine *>(ai->m_stateMachine))
			root->goOnFromBirth();
	}
	s_newborn.swap(later);
}

void RA3AIUpdateInterface::ra3NoteNewborn( const Object *obj )
{
	s_newborn.push_back(obj->getID());
}

void RA3AIUpdateInterface::ra3ForgetNewborn()
{
	s_newborn.clear();
}

/** 6D9220 (E1) makes the root machine, once, and starts it. (The original in the object's constructor, ours when it is made: s_ra3MachineCreating's
	note.) Its DefaultLocomotorSet is not taken here: only an aircraft's landing and take-off (8003C4, 800710) read that, its first set is 0 (7B71A0) */
void RA3AIUpdateInterface::onObjectCreated()
{
	if (m_stateMachine == nullptr)
	{
		if (!TheGameLogic->isLoadingSave() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ROOT_AT_BIRTH_OLD")))
		{
			ra3NoteNewborn(getObject());
			if (RA3StancesBehavior *stances = RA3StancesBehavior::of(getObject()))
				stances->waitForFirst();
		}
		m_stateMachine = makeStateMachine();
		static const Bool s_createOld = CSE_LOGIC_ENV("CSE_RA3_STANCE_ROOT_CREATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_STANCE_ROOT_CREATE_OLD")[0] == '1';
		s_ra3MachineCreating = !s_createOld;
		m_stateMachine->initDefaultState();
		s_ra3MachineCreating = FALSE;
		static const Bool s_fsmLog = getenv("CSE_RA3_FSM_LOG") != nullptr;
		if (s_fsmLog)
			fprintf(stderr, "[fsm] %s %s mode %d\n", getObject()->getTemplate()->getName().str(), typeid(*m_stateMachine).name(),
				getRA3AIUpdateModuleData()->m_stateMachineMode);
	}
	applyRA3LocomotorState();
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::crc( Xfer *x )
{
	UpdateModule::crc( x );
	xfer( x );
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::xfer( Xfer *xfer )
{
	xferShared( xfer );
	if (xfer->getXferMode() == XFER_CRC)
		return;

	XferVersion currentVersion = 25;	// 25: whom its path's request looks past, its weapon, a safe path's; 24: its path's request and the one it waits for; 23: the timed statuses; 22: the last command's facing; 21: the turrets on turrets; 20: the target choosers
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 18)
		xfer->xferBool( &m_ra3Asleep );

	if (version >= 16)
	{
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_ra3LocomotorSet.clear();
			m_ra3CurLocomotor = nullptr;
		}
		m_ra3LocomotorSet.xferSelfAndCurLocoPtr( xfer, &m_ra3CurLocomotor );
	}

	if (version >= 15)
	{
		for (Int i = 0; i < MAX_TURRETS; ++i)
		{
			if (m_turretAI[i] && RA3TurretAI::of(m_turretAI[i])->isRA3SlotTurret() && ( version >= 21 || !RA3TurretAI::of(m_turretAI[i])->ra3OnTurret() ))
				xfer->xferSnapshot(m_turretAI[i]);
		}
	}

	if (version >= 6)
	{
		UnsignedInt count = (UnsignedInt)m_ra3Disturbances.count();
		xfer->xferUnsignedInt(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Disturbances.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			RA3DisturbanceEntry e;
			if (xfer->getXferMode() != XFER_LOAD)
				e = m_ra3Disturbances.entry(i);
			UnsignedInt source = e.sourceID;
			UnsignedByte life = e.life;
			xfer->xferReal(&e.x);
			xfer->xferReal(&e.y);
			xfer->xferUnsignedInt(&source);
			xfer->xferUnsignedByte(&life);
			if (xfer->getXferMode() == XFER_LOAD)
			{
				e.sourceID = source;
				e.life = life;
				m_ra3Disturbances.push(e);
			}
		}
	}

	if (version >= 7)
	{
		RA3PushState &st = m_ra3Push;
		Int blockCount = st.blockCount, pauseFrames = st.pauseFrames;
		Bool mark = st.blockedMark, gaveUp = st.gaveUp, pausing = st.pausing;
		UnsignedByte capReason = st.capReason;
		UnsignedInt obstacle = st.obstacle, lastRepath = st.lastRepathFrame;
		xfer->xferInt(&blockCount);
		xfer->xferBool(&mark);
		xfer->xferBool(&gaveUp);
		xfer->xferUnsignedByte(&capReason);
		xfer->xferUnsignedInt(&obstacle);
		xfer->xferUnsignedInt(&lastRepath);
		xfer->xferInt(&pauseFrames);
		xfer->xferBool(&pausing);
		UnsignedInt n = (UnsignedInt)st.ignore.size();
		xfer->xferUnsignedInt(&n);
		if (xfer->getXferMode() == XFER_LOAD)
			st.ignore.clear();
		for (UnsignedInt i = 0; i < n; ++i)
		{
			RA3PushState::Ignore e = { 0, 0 };
			if (xfer->getXferMode() != XFER_LOAD)
				e = st.ignore[i];
			UnsignedInt id = e.id, until = e.until;
			xfer->xferUnsignedInt(&id);
			xfer->xferUnsignedInt(&until);
			if (xfer->getXferMode() == XFER_LOAD)
			{
				e.id = id;
				e.until = until;
				st.ignore.push_back(e);
			}
		}
		if (xfer->getXferMode() == XFER_LOAD)
		{
			st.blockCount = blockCount;
			st.blockedMark = mark;
			st.gaveUp = gaveUp;
			st.capReason = capReason;
			st.obstacle = obstacle;
			st.lastRepathFrame = lastRepath;
			st.pauseFrames = pauseFrames;
			st.pausing = pausing;
		}
	}
	if (version >= 8)
	{
		RA3PushState &st = m_ra3Push;
		UnsignedInt stalled = st.stalledOn;
		xfer->xferUnsignedInt(&stalled);
		UnsignedInt n = (UnsignedInt)st.ignore.size();
		xfer->xferUnsignedInt(&n);
		for (UnsignedInt i = 0; i < n; ++i)
		{
			Bool f = i < st.ignore.size() ? st.ignore[i].flagged : FALSE;
			xfer->xferBool(&f);
			if (xfer->getXferMode() == XFER_LOAD && i < st.ignore.size())
				st.ignore[i].flagged = f;
		}
		if (xfer->getXferMode() == XFER_LOAD)
			st.stalledOn = stalled;
	}
	if (version >= 9)
	{
		RA3PushState &st = m_ra3Push;
		UnsignedInt n = (UnsignedInt)st.ignore.size();
		xfer->xferUnsignedInt(&n);
		for (UnsignedInt i = 0; i < n; ++i)
		{
			Real x = i < st.ignore.size() ? st.ignore[i].x : 0.0f;
			Real y = i < st.ignore.size() ? st.ignore[i].y : 0.0f;
			xfer->xferReal(&x);
			xfer->xferReal(&y);
			if (xfer->getXferMode() == XFER_LOAD && i < st.ignore.size())
			{
				st.ignore[i].x = x;
				st.ignore[i].y = y;
			}
		}
	}
	if (version >= 10)
	{
		RA3PushState &st = m_ra3Push;
		Bool onPath = st.onPathFlag;
		Int formationPrio = st.formationPrio;
		xfer->xferBool(&onPath);
		xfer->xferInt(&formationPrio);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			st.onPathFlag = onPath;
			st.formationPrio = formationPrio;
		}
	}
	if (version >= 11)
	{
		xfer->xferInt(&m_ra3DupType);
		xfer->xferCoord3D(&m_ra3DupPos);
		xfer->xferObjectID(&m_ra3DupTarget);
		xfer->xferUnsignedInt(&m_ra3DupFrame);
	}
	if (version >= 12)
	{
		xfer->xferUnsignedInt(&m_ra3ReacqDue);
		xfer->xferUnsignedInt(&m_ra3IdleFrames);
		xfer->xferUnsignedInt(&m_ra3ReacqFrames);
		xfer->xferUnsignedInt(&m_ra3ScanBase);
		xfer->xferBool(&m_ra3SympathyTarget);
		xfer->xferUnsignedInt(&m_ra3FrozenSince);
	}
	if (version >= 13)
	{
		xfer->xferUnsignedInt(&m_ra3EngagedUntil);
	}
	if (version >= 14)
	{
		xfer->xferObjectID(&m_ra3AssistDropped);
	}
	else
	{
		m_ra3AssistDropped = INVALID_ID;
	}
	if (version >= 17)
		xfer->xferReal( &m_explicitGoalDistance );
	if (version >= 19)
	{
		xfer->xferObjectID( &m_combineParent );
		xfer->xferObjectID( &m_combineTarget );
		xfer->xferBool( &m_combineFought );
		UnsignedInt count = (UnsignedInt)m_combineChildren.size();
		xfer->xferUnsignedInt( &count );
		m_combineChildren.resize( count, INVALID_ID );
		for (ObjectID &id : m_combineChildren)
			xfer->xferObjectID( &id );
	}
	if (version >= 20)
	{
		// (its own, then each turret's: whether there is one, and it)
		for (Int i = -1; i < MAX_TURRETS; ++i)
		{
			RA3TargetRecord *chooser = i < 0 ? ra3TargetRecord() : m_turretAI[i] != nullptr ? RA3TurretAI::of(m_turretAI[i])->ra3TargetRecord() : nullptr;
			Bool there = chooser != nullptr;
			xfer->xferBool( &there );
			if (there && chooser != nullptr)
				chooser->xfer( xfer );
			else if (there)
				RA3TargetRecord( getObject(), RA3TargetChooserData(), nullptr, nullptr ).xfer( xfer );	// (saved with one, none now)
		}
	}
	if (version >= 22)
		xfer->xferReal( &m_ra3DupFacing );
	if (version >= 23)
	{
		UnsignedInt count = (UnsignedInt)m_ra3TimedStatuses.size();
		xfer->xferUnsignedInt( &count );
		m_ra3TimedStatuses.resize( count, { AsciiString::TheEmptyString, 0 } );
		for (RA3TimedStatus &timed : m_ra3TimedStatuses)
		{
			xfer->xferAsciiString( &timed.status );
			xfer->xferUnsignedInt( &timed.until );
		}
	}
	if (version >= 24)
		xferPathRequest( xfer );
	if (version >= 25)
		xferPathAsked( xfer );
}

/// (688780, E1: the request's +0x10, +0x44, +0x50, +0x5C, +0x68) xferPathRequest's rest, taken back as that is
void RA3AIUpdateInterface::xferPathAsked( Xfer *xfer )
{
	const Bool takes = xfer->getXferMode() == XFER_LOAD && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_SAVE_OLD") );
	const auto id = [&]( ObjectID &member ) { ObjectID v = member; xfer->xferObjectID( &v ); if (takes) member = v; };
	const auto weapon = [&]( const WeaponTemplate *&member )
	{
		AsciiString name = member != nullptr ? member->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &name );
		if (takes)
			member = name.isEmpty() ? nullptr : TheWeaponStore->findWeaponTemplate( name );
	};
	id( m_ra3RequestedIgnored );
	id( m_ra3PathIgnored );
	weapon( m_ra3RequestedWeapon );
	weapon( m_ra3PathWeapon );
	Int kind = m_ra3RequestedKind;
	Bool asked = m_ra3AttackAsked, safe = m_ra3PathOfSafe;
	Coord3D away[2] = { m_ra3PathAway[0], m_ra3PathAway[1] };
	Real radius = m_ra3PathRadius;
	xfer->xferInt( &kind );
	xfer->xferBool( &asked );
	xfer->xferBool( &safe );
	xfer->xferCoord3D( &away[0] );
	xfer->xferCoord3D( &away[1] );
	xfer->xferReal( &radius );
	Coord3D place = m_ra3RequestedPlace;
	xfer->xferCoord3D( &place );
	if (!takes)
		return;
	m_ra3RequestedPlace = place;
	m_ra3RequestedKind = kind;
	m_ra3AttackAsked = asked;
	m_ra3PathOfSafe = safe;
	m_ra3PathAway[0] = away[0];
	m_ra3PathAway[1] = away[1];
	m_ra3PathRadius = radius;
}

/// (796FD0 -> 6AD8D0 -> 6A3F80 -> 688A10: 688780, 688920; 689D00 -> 6B21A0, E1) a path has its request with it in 1.12, and the requests not served yet are
/// saved whole: from where and to where, held up or not, an attack's target, whether it gets there. How often it was made longer is not (+152). Here the unit
/// has them; RA3Pathfinder::requestsSnapshot has its place in the queue and the rings.
/// CSE_RA3_PATH_SAVE_OLD=1, and Command & Conquer 3's and Kane's Wrath's games: written, not taken back, so that it drops out of ring 1, as before
void RA3AIUpdateInterface::xferPathRequest( Xfer *xfer )
{
	const Bool takes = xfer->getXferMode() == XFER_LOAD && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_SAVE_OLD") );
	const auto flag = [&]( Bool &member ) { Bool v = member; xfer->xferBool( &v ); if (takes) member = v; };
	const auto point = [&]( Coord3D &member ) { Coord3D v = member; xfer->xferCoord3D( &v ); if (takes) member = v; };
	// (688920, 688A10, E1: the route a path's request found, +0xA4, is not among what is saved; 6988B0: one without a route, whose start was not in a
	// structure, gets there) once the game is loaded a path that ends short counts as one that gets there: it is not made longer near its end, and the unit stops
	// at it. The original's own mistake, kept
	Bool endsShort = m_ra3PathPartial;
	if (xfer->getXferMode() != XFER_LOAD && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_SAVE_OLD") ))
		endsShort = endsShort && !RA3Pathfinder::get()->ra3RouteLookedFor( getObject()->getID() );
	flag( endsShort );
	if (takes)
		m_ra3PathPartial = endsShort;
	flag( m_ra3PathFromSearch );
	flag( m_ra3ExtendNow );
	flag( m_ra3Extending );
	point( m_ra3ExtendGoal );
	flag( m_ra3PathOfAttack );
	ObjectID victim = m_ra3PathVictim;
	xfer->xferObjectID( &victim );
	if (takes)
		m_ra3PathVictim = victim;
	flag( m_ra3FromRequest );
	point( m_ra3RequestedFrom );
	flag( m_ra3RequestedHeldUp );
	flag( m_ra3LineRefused );
	point( m_ra3RequestedAway[0] );
	point( m_ra3RequestedAway[1] );
	Real radius = m_ra3RequestedRadius;
	xfer->xferReal( &radius );
	if (takes)
		m_ra3RequestedRadius = radius;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::loadPostProcess()
{
	if (m_ra3AirClaimN == 0 && RA3Pathfinder::ra3AirGoalSpreadOn() && RA3Mover::hoverFlyOn( getObject(), m_ra3CurLocomotor ))
		m_ra3AirClaimN = (UnsignedByte)RA3Pathfinder::ra3FootprintN( getObject() );
	UpdateModule::loadPostProcess();

	// its cells again: where it goes, and where it is
	if (!isMoving())
	{
		m_pathfindGoalCell.x = -1;
		m_pathfindGoalCell.y = -1;
		TheAI->pathfinder()->updateGoal( getObject(), getObject()->getPosition(), getObject()->getLayer() );
		m_pathfindCurCell.x = -1;
		m_pathfindCurCell.y = -1;
		TheAI->pathfinder()->updatePos( getObject(), getObject()->getPosition() );
	}
	else if (m_pathfindGoalCell.x >= 0 && m_pathfindGoalCell.y >= 0)
	{
		Coord3D goalPos;
		goalPos.x = m_pathfindGoalCell.x * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F * 0.5f;
		goalPos.y = m_pathfindGoalCell.y * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F * 0.5f;
		goalPos.z = 0.0f;
		m_pathfindGoalCell.x = -1;
		m_pathfindGoalCell.y = -1;
		TheAI->pathfinder()->updateGoal( getObject(), &goalPos, getObject()->getLayer() );
	}
	// (6B1ED0, after a load: both of the object's claims into the cells again) where it is, a moving one too
	if (RA3Pathfinder *grid = RA3Pathfinder::get())
		if (grid->claimsOn())
			grid->claimPos( getObject(), *getObject()->getPosition(), getObject()->getOrientation() );
}

//-------------------------------------------------------------------------------------------------

/// CustomSageEngine (P-D (4) EMPTYPATH; r31_results_B_p3.md 31.1.12, E1 + E2: 70D310 gp27.c 7113-7180) CSE_RA3_EMPTYPATH_OLD=1: an
/// empty delivery drops the path in hand, as before (computePath)
static Bool ra3EmptyPathOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_EMPTYPATH_OLD");
	return v != nullptr && v[0] == '1';
}
/// (P-D (4) EMPTYPATH) set by computePath: this request found none and the path in hand was kept (doPathfind reads it)
Bool RA3AIUpdateInterface::s_ra3EmptyKept = FALSE;
/// CustomSageEngine (rules 4, P2 LINE_NOW; the coordinator 11-22, the user 11-22 "as the original, the whole range"; IDA round 27
/// 786940 gp27.c 9890-10069, 7866A0, 70D310; round 18 801F90 / 7A9580, round 11 7A9510, E1; miner_issues_1122.md 8.1; t35d
/// 1922, E3): a move request (7A9580 -> 7A9510 -> 786940, called at once, in the commands as in the updates) whose line
/// goes through gets its straight path in the request (7866A0 -> 70D310), so 85's enter has its answer (7F51E0 -1) and
/// 37 / 86 follow in the same call (609B20); ours queued every request, and one asked in an object's update waited for
/// the frame's second batch, 85 seeing it the frame after (the miner's one-frame stop at each exit bone; DEFERRED 300).
/// 786940's tests before its query (ra3LineCase): the goal or the unit off the map: the straight path at once (the
/// pathfinder's extent, 786940's own: 5C6290, E1; both off too: CSE_RA3_OFFMAP_PATH_OLD); the unit's layer (the
/// object's +1108) or the goal's (85F8C0, getLayerForDestination) 2-15: no line query, queued; else the line query
/// (computePath's: 0x3E, 0x3C with AI+1084). computePath's straight branch takes the same tests, so what requestPath
/// serves at once is served without a search. Not here: a unit blocked and stuck (Generals' patch; 85 clears it only
/// after its request, friend_startingMove) and an extend (its seeded search) are queued as before, and requestPath's
/// three-frame wait (ra3QuickRepathWait, not in 7A9510 / 786940) comes first, as before. CSE_RA3_LINE_NOW_OLD=1: as before
enum { RA3_LINE_NONE = 0, RA3_LINE_QUERY = 1, RA3_LINE_OFFMAP = 2 };
static Int ra3LineCase( const Object *obj, const Coord3D *destination )
{
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(destination->asCoord2D()) || !extent.containsWithin(obj->getPosition()->asCoord2D()))
		return RA3_LINE_OFFMAP;
	const Int mine = (Int)obj->getLayer();
	const Int goal = (Int)TheTerrainLogic->getLayerForDestination(destination);
	if ((mine > LAYER_GROUND && mine <= LAYER_LAST) || (goal > LAYER_GROUND && goal <= LAYER_LAST))
		return RA3_LINE_NONE;
	return RA3_LINE_QUERY;
}
/// (P2 LINE_NOW) the doPathfind calls under way: a request asked for meanwhile is queued (as before)
Int RA3AIUpdateInterface::s_ra3InDoPathfind = 0;
/// (P2 LINE_NOW) the unit requestPath serves at once (computePath logs a mismatch: its line test refused)
ObjectID RA3AIUpdateInterface::s_ra3LineNowFor = INVALID_ID;
Bool RA3AIUpdateInterface::ra3LineNowOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LINE_NOW_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (aiwalls step 6, round 24 C 24.4.1 (7): 69D770 -> 698960, the path not complete (6988B0) and 600 or less of it left
/// -> ring 1; E1) RA3_PATH_EXTEND_DIST24; CSE_RA3_EXTEND600_OLD=1 (or
/// CSE_RA3_HIER24_OLD=1): 4 cells, as before
static const Real RA3_PATH_EXTEND_DIST = 4.0f * PATHFIND_CELL_SIZE_F;
static const Real RA3_PATH_EXTEND_DIST24 = 600.0f;
/// CustomSageEngine (push E change 1, round 25 A 25.1.5 (1), E1: 68C720) a path's length left as Red Alert 3 measures it: from pos
/// along the optimized chain to its end, each piece max(|dx|, |dy|) + min / 4; segStart: the node the piece nearest to pos
/// starts at (the first such on a tie)
static Real ra3PathLeft(Path *path, const Coord3D &pos, PathNode **segStart)
{
	PathNode *first = path->getFirstNode();
	if (segStart != nullptr)
		*segStart = first;
	if (first == nullptr)
		return 0.0f;
	PathNode *best = first;
	Real bestD2 = 1.0e30f;
	for (PathNode *a = first; a != nullptr; )
	{
		PathNode *b = a->getNextOptimized() != nullptr ? a->getNextOptimized() : a->getNext();
		if (b == nullptr)
			break;
		const Real abx = b->getPosition()->x - a->getPosition()->x, aby = b->getPosition()->y - a->getPosition()->y;
		const Real apx = pos.x - a->getPosition()->x, apy = pos.y - a->getPosition()->y;
		const Real len2 = abx * abx + aby * aby;
		Real t = len2 > 0.0f ? (apx * abx + apy * aby) / len2 : 0.0f;
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		const Real ox = apx - t * abx, oy = apy - t * aby;
		const Real d2 = ox * ox + oy * oy;
		if (d2 < bestD2)
		{
			bestD2 = d2;
			best = a;
		}
		a = b;
	}
	if (segStart != nullptr)
		*segStart = best;
	PathNode *next = best->getNextOptimized() != nullptr ? best->getNextOptimized() : best->getNext();
	Coord3D at = pos;
	Real left = 0.0f;
	for (PathNode *n = next; n != nullptr; )
	{
		const Real dx = fabs(n->getPosition()->x - at.x), dy = fabs(n->getPosition()->y - at.y);
		left += dx > dy ? dx + 0.25f * dy : dy + 0.25f * dx;
		at = *n->getPosition();
		n = n->getNextOptimized() != nullptr ? n->getNextOptimized() : n->getNext();
	}
	return left;
}

Real RA3AIUpdateInterface::ra3ChainLeft( Path *path, const Coord3D &pos ) { return ra3PathLeft( path, pos, nullptr ); }

/// CustomSageEngine (e5_r29; IDA round 29 A 29.1.1 (2), E1: 6B45F0's ring 1 -> 70D950 -> 6B4830) a cut route search's extend runs in
/// the pathfinder's ring 1 in the frame of the cut (RA3Pathfinder::ra3Ring1Run), as a queued extend would (doPathfind), a
/// complete path's too (6D9200 pushes on the cut whatever the NORMAL search gave; 70D950 / 6B4830 extend any path)
Bool RA3AIUpdateInterface::ra3RingExtendReady() const
{
	return m_path != nullptr && m_ra3ExtendNow && !m_waitingForPath && RA3Pathfinder::ra3PathCapOn();
}
void RA3AIUpdateInterface::ra3RunRingExtend( PathfindServicesInterface *pathfinder )
{
	m_ra3ExtendNow = FALSE;
	// (6B4830, 70D310, E1) a straight path's request names nobody: it is not made longer, only handed over again; an attack's is, by its own search
	// (ra3ExtendAttackPath), and so is a safe one's
	const Bool attackLonger = (m_ra3PathOfAttack && ra3ExtendsAttacks()) || m_ra3PathOfSafe;
	if ((!m_ra3PathFromSearch || (!attackLonger && (m_isAttackPath || m_isSafePath))) && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_RING_ANY_PATH_OLD") ))
	{
		m_ra3Push.blockCount = 0;
		m_ra3Push.blockedMark = FALSE;
		ra3IgnoreToo( INVALID_ID );
		if (ra3AsksRoom())
			TheAI->pathfinder()->moveAllies( getObject(), m_path );
		return;
	}
	if (attackLonger)	// (the path's own request, not what the unit asked for since and did not get)
		m_isApproachPath = m_isSafePath = FALSE;
	m_requestedDestination = m_ra3ExtendGoal;
	ra3NoteRequest( FALSE );	// (6B4830: from where it is)
	m_waitingForPath = TRUE;
	m_ra3Extending = TRUE;
	// (6B4830 on 6B3250's record, E1) an approach's way is made longer as any other, on from the path in hand (6A61A0), with its own 0.05; ours looked for
	// a new one from where it is
	const Bool approach = m_isApproachPath && ra3RequestStepsOn();
	if (approach)
	{
		m_isApproachPath = FALSE;
		RA3Pathfinder::get()->ra3SetBestFactor( RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_APPROACH_COST_OLD") ) ? 0.05f : 0.0f );
	}
	doPathfind(pathfinder);
	if (approach)
	{
		m_isApproachPath = TRUE;
		RA3Pathfinder::get()->ra3SetBestFactor( 0.0f );
	}
}

/** (70D950 -> 6B4830 -> 70D310, E1) the path in hand, an attack's, made longer: the same request from where it is now, the search begun with what is left of
	the path (its cursor moved there first), what it finds in the path's place. Nothing found: the path stays as it is, and is asked about again. Either way it
	is handed over anew: held up by nobody, those on it asked to make room, its end claimed if it gets there */
void RA3AIUpdateInterface::ra3ExtendAttackPath( PathfindServicesInterface *pathServices )
{
	Object *obj = getObject();
	RA3Pathfinder *pf = RA3Pathfinder::get();
	const Weapon *weapon = ra3AttackWeapon();
	const Bool safe = m_ra3PathOfSafe;
	const Coord3D away[2] = { m_ra3PathAway[0], m_ra3PathAway[1] };	// (the request's own places: not where they are by now)
	const Real radius = m_ra3PathRadius;
	const ObjectID victimID = m_ra3PathVictim;
	const Object *victim = victimID != INVALID_ID ? TheGameLogic->findObjectByID( victimID ) : nullptr;
	const Coord3D goal = m_ra3ExtendGoal;
	if (m_path == nullptr)
		return;
	Path *found = nullptr;
	if (safe || weapon != nullptr)
	{
		PathNode *from = nullptr;
		if (RA3Pathfinder::ra3SeedCursorOn())
		{
			RA3Path::of(m_path)->ra3UpdateSeedCursor( *obj->getPosition() );
			from = RA3Path::of(m_path)->ra3SeedCursorNode();
		}
		else
			ra3PathLeft( m_path, *obj->getPosition(), &from );
		pf->ra3TakePartial();
		const RA3AsAsked asAsked( *this, TRUE );
		pf->setIgnoreObstacleID( getIgnoredObstacleID() );
		pf->ra3SetSeed( m_path, from );
		if (safe)
			found = pathServices->findSafePath( obj, getPathfindLocoProps(), obj->getPosition(), &away[0], &away[1], radius );
		else
		{
			// (6B4830 copies the request: +0x44) the weapon it was asked for with, not the one it has by now. CSE_RA3_REQUEST_WEAPON_OLD=1: that, as before
			if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_REQUEST_WEAPON_OLD") ))
				pf->ra3SetAskedWeapon( m_ra3PathWeapon );
			found = pathServices->findAttackPath( obj, getPathfindLocoProps(), obj->getPosition(), victim, &goal, weapon );
			pf->ra3SetAskedWeapon( nullptr );
		}
		pf->ra3SetSeed( nullptr, nullptr );
		pf->setIgnoreObstacleID( INVALID_ID );
	}
	if (found != nullptr && found->getFirstNode() == nullptr)
	{
		deleteInstance( found );
		found = nullptr;
	}
	m_blockedFrames = 0;
	if (found != nullptr)
	{
		const LocoGoalType goalBefore = m_locomotorGoalType;
		const Coord3D goalDataBefore = m_locomotorGoalData;
		destroyPath();
		m_path = found;
		if (safe)
		{
			m_isSafePath = TRUE;
			m_requestedDestination = goal;
			ra3NoteSafePath( away, radius );
		}
		else
		{
			m_isAttackPath = TRUE;
			m_ra3PathVictim = victimID;
			ra3NoteAttackPath( goal );
		}
		RA3Path::of(m_path)->ra3ResetCursor();
		RA3Path::of(m_path)->ra3UpdateCursor( *obj->getPosition(), TRUE );
		if (m_ra3CurLocomotor != nullptr)
			m_ra3CurLocomotor->ra3NewPath( obj, m_path );
		if (RA3Path::of(m_path)->ra3Curved())
		{
			RA3Path::of(m_path)->ra3ResetCursor();
			RA3Path::of(m_path)->ra3UpdateCursor( *obj->getPosition(), TRUE );
			if (m_ra3Mover != nullptr)
				m_ra3Mover->ra3TakeCursor( m_path );
		}
		// (70D310, E1) it is the very path it has: what the locomotor makes for (AI vt+604) is not touched, as in computePath
		if (ra3RequestStepsOn())
		{
			m_locomotorGoalType = goalBefore;
			m_locomotorGoalData = goalDataBefore;
		}
		else
			setLocomotorGoalPositionOnPath();
	}
	if (RA3Push::logs( obj ))
		fprintf( stderr, safe ? "[yield] f%u %u %s: a safe path made longer toward %.0f %.0f: %s%s\n" : "[yield] f%u %u %s: an attack's path made longer toward %.0f %.0f: %s%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), goal.x, goal.y, found != nullptr ? "a path" : "none", m_ra3PathPartial ? " (partial)" : "" );
	m_ra3Push.blockCount = 0;
	m_ra3Push.blockedMark = FALSE;
	if (ra3AsksRoom())
		pf->moveAllies( obj, m_path );
	if (!m_ra3PathPartial && m_path->getLastNode() != nullptr)
		pf->updateGoalOfOrder( obj, m_path->getLastNode()->getPosition(), m_path->getLastNode()->getLayer() );
}

Bool RA3AIUpdateInterface::ra3Cursor600On() const
{
	const Bool extendOld = (CSE_LOGIC_ENV("CSE_RA3_EXTEND600_OLD") && CSE_LOGIC_ENV("CSE_RA3_EXTEND600_OLD")[0] == '1')
		|| (CSE_LOGIC_ENV("CSE_RA3_HIER24_OLD") && CSE_LOGIC_ENV("CSE_RA3_HIER24_OLD")[0] == '1');
	return RA3Pathfinder::ra3SeedCursorOn() && !extendOld && !RA3Pathfinder::ra3ExtendSeedOld() && RA3Pathfinder::ra3E1R4(getObject())
		&& m_ra3Mover != nullptr && m_ra3CurLocomotor != nullptr && RA3Mover::handles(getObject(), m_ra3CurLocomotor);
}

void RA3AIUpdateInterface::ra3PathStepped( Real speed )
{
	Path *path = m_path;
	if (path == nullptr || path->getFirstNode() == nullptr || !RA3Pathfinder::ra3Rules4Game())
		return;
	const Bool seedOn = ra3Cursor600On();
	const Bool ring2On = RA3Pathfinder::ra3Ring2CursorOn();
	if (!seedOn && !ring2On)
		return;	// (no reader of the cursor)
	Coord3D P;
	// (P-D PF-04) the curve in the path: one cursor, the mover's (its 691D70 point, then 69D770's node), not worked out again
	PathNode *moverNode = nullptr;
	Real moverT = 0.0f;
	if (m_ra3Mover != nullptr && m_ra3Mover->ra3CursorOnSource( path, moverNode, moverT, P ))
		RA3Path::of(path)->ra3SetCursor( moverNode, moverT );
	else
	{
		RA3Path::of(path)->ra3Lookahead( speed, P );
		RA3Path::of(path)->ra3UpdateCursor( P, TRUE );
	}
	Real left = -1.0f;
	Bool r600 = FALSE;
	if (speed > 0.0f)
	{
		// 698960: not complete (6988B0 false: ours the partial path) and 600 or less from P on
		if (m_ra3PathPartial)
		{
			left = RA3Path::of(path)->ra3LenFromCursor( P );
			r600 = left <= RA3_PATH_EXTEND_DIST24;
		}
		if (r600)
		{
			if (seedOn)
				ra3MaybeExtendPath( TRUE );
		}
		else if (ring2On && !RA3Path::of(path)->ra3Ring2Done())
			RA3Pathfinder::get()->ra3PushRing2Cursor( getObject()->getID() );
	}
	if (RA3Push::logs(getObject()))
	{
		// (diagnosis: prints only) P2, the point a step on from the new cursor (777DC0's step goal: not used, DEFERRED)
		Coord3D P2;
		RA3Path::of(path)->ra3Lookahead( speed, P2 );
		const PathNode *c = RA3Path::of(path)->ra3CursorNode();
		fprintf(stderr, "[cursor] f%u %u: speed %.2f P %.1f %.1f cursor %.1f %.1f t %.3f left %.1f%s P2 %.1f %.1f\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), speed, P.x, P.y, c->getPosition()->x, c->getPosition()->y,
			RA3Path::of(path)->ra3CursorT(), left, r600 ? " (600: extend)" : "", P2.x, P2.y);
	}
}

void RA3AIUpdateInterface::ra3MaybeExtendPath( Bool fromCursor )
{
	if (m_path == nullptr || !m_isMoving || m_waitingForPath || m_locomotorGoalType != POSITION_ON_PATH
		|| !RA3Pathfinder::ra3PathCapOn())
		return;
	// (e5_r29) in ring 1 (its extend this frame or the next): not asked again (692830: once in the ring)
	if (RA3Pathfinder::get()->ra3InRing1(getObject()->getID()))
		return;
	const Bool extendOld = (CSE_LOGIC_ENV("CSE_RA3_EXTEND600_OLD") && CSE_LOGIC_ENV("CSE_RA3_EXTEND600_OLD")[0] == '1')
		|| (CSE_LOGIC_ENV("CSE_RA3_HIER24_OLD") && CSE_LOGIC_ENV("CSE_RA3_HIER24_OLD")[0] == '1');
	// (round 25 C b4, E1: 6D9200 -> ring 1) after a cut hierarchical search the extend is asked for at once, not near the
	// partial path's end (its search resumes: Pathfinder::m_ra3HierResume). (push E change 1, round 25 A 25.1.5 (1)) else
	// 600 left along the optimized chain as Red Alert 3 measures it (ra3PathLeft); CSE_RA3_EXTEND_SEED_OLD=1: the
	// locomotor's distance to the goal, as before
	// (the four-switch package B, T6-2; r32 B R32-06 2 / 5) a unit the new mover moves: its 600 rule is the move step's
	// (ra3PathStepped: from the lookahead point along the path from its cursor), not here; here then only the cut's at once
	if (fromCursor || m_ra3ExtendNow)
	{
	}
	else if (ra3Cursor600On())
		return;
	else if (!extendOld && !RA3Pathfinder::ra3ExtendSeedOld() && RA3Pathfinder::ra3E1R4(getObject()))
	{
		if (ra3PathLeft(m_path, *getObject()->getPosition(), nullptr) > RA3_PATH_EXTEND_DIST24)
			return;
	}
	else if (getLocomotorDistanceToGoal() > (extendOld ? RA3_PATH_EXTEND_DIST : RA3_PATH_EXTEND_DIST24))
		return;
	// (698960 -> 6D9200 -> 692830, 6B45F0 -> 70D950, E1) it waits in the ring the cut ones wait in, first come first served, and goes on with the path it
	// has meanwhile: it is not waiting for one. A full ring does not take it: it asks again with its next step. CSE_RA3_EXTEND_RING_OLD=1: a request of
	// the queue, as before
	if (RA3Pathfinder::ra3ExtendRingOn())
	{
		m_ra3ExtendNow = RA3Pathfinder::get()->ra3PushRing1( getObject()->getID() );
		return;
	}
	m_ra3ExtendNow = FALSE;
	m_requestedDestination = m_ra3ExtendGoal;
	m_waitingForPath = TRUE;
	m_ra3Extending = TRUE;
	ra3NoteRequest( FALSE );
	if (!TheAI->pathfinder()->queueForPath(getObject()->getID()))
	{
		m_waitingForPath = FALSE;
		m_ra3Extending = FALSE;
		m_ra3PathPartial = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, P2 LINE_NOW: ra3LineCase's note) the request (m_requestedDestination, asked for now) goes straight through
/// as computePath would take it: its straight branch is ra3E1's (RA3Pathfinder::ra3E1R4; the others search: navmesh, grid);
/// not blocked and stuck (Generals' patch), no extend (the seeded search), no goal claim to be moved in doPathfind first
/// (CSE_RA3_GOALCLAIM_EARLY_OLD=1); 786940's tests (ra3LineCase); the line query with computePath's ignored obstacle
/// (setIgnoreObstacleID) and req+56 (its RA3LineMovingScope: blocked before, with a path in hand). Not inside a doPathfind
static Bool ra3GoalClaimEarlyOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_EARLY_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_EARLY_OLD")[0] == '1';
	return old;
}

Bool RA3AIUpdateInterface::ra3LineNow()
{
	if (s_ra3InDoPathfind > 0 || !ra3LineNowOn() || !RA3Pathfinder::ra3E1R4(getObject()))
		return FALSE;
	if (m_isBlockedAndStuck || m_ra3Extending)
		return FALSE;
	const Bool goalClaimOff = CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_OFF") && CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_OFF")[0] == '1';
	if (!goalClaimOff && ra3GoalClaimEarlyOld() && m_isFinalGoal && isDoingGroundMovement() && RA3Push::active(getObject()))
		return FALSE;
	const Int lineCase = ra3LineCase(getObject(), &m_requestedDestination);
	if (lineCase != RA3_LINE_QUERY)
		return lineCase == RA3_LINE_OFFMAP;
	RA3Pathfinder *pf = RA3Pathfinder::get();
	const ObjectID wasMoving = pf->ra3LineMovingId();
	// (786940, E1: 68B140's arg 5 is 0) its own line query looks at no moving friend. CSE_RA3_LINE56_OLD=1: by the request's req+56
	const Bool lineMoving = !ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_LINE56_OLD") )
		&& !RA3Pathfinder::ra3LineMovingOld() && m_ra3Push.blockCount > 0 && m_path != nullptr;
	pf->ra3SetLineMoving(lineMoving ? getObject()->getID() : INVALID_ID);
	pf->setIgnoreObstacleID(getIgnoredObstacleID());
	Bool passed = FALSE;
	// (rules 4, T38-1) AI+1084 as computePath's line query reads it (ra3Ai1084)
	const Bool through = pf->ra3LineQuery(getObject(), *getObject()->getPosition(), m_requestedDestination,
		ra3Ai1084() ? 0x3C : 0x3E, FALSE, &passed);
	pf->setIgnoreObstacleID(INVALID_ID);
	pf->ra3SetLineMoving(wasMoving);
	return through;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::s_ra3MachineCreating = FALSE;
/** CustomSageEngine (round 24 B, 2026-11-08): TRUE inside onObjectCreated's first initDefaultState. The creator (ThingFactory's
	callers: the map, scripts, OCLs, factories) places the object only after newObject returns, so a stance root entered
	there (Idle's 7F23C0 conditions: 16 / 93 take the owner's position as their point, 7F62C0 / 7F4540) would keep the
	origin as the guard point; with it the root is entered at the object's first update, where it stands. (Round 26 D 26.6.4
	and C 26.5.1, E1) the original builds the root machine in the Object constructor (7C1C90 -> each module's main vtable
	+24: the AI's 6D9220) and enters 0 there, before the registration (4EE040) and before it is placed; 0 -> 93 / 16 / 94 /
	95 at the AI's first update (the next frame), the guard point being where it is then (7F62C0); entering our root at the
	first update is the same for the stance roots (that frame, that point). 4EE150 is destroyObject and 787FB0 the AI's
	onDestroy: nothing to do with the root; round 25 D's "placed, then registered" is void. (Round 27 D 27.5.3, E1 + E2)
	6D9220 builds the root only when AI+60 is empty (vt+676 -> AI+60, then the root's vt+24: initialise, enter 0): it is
	idempotent, the root is built once (a load or another vt+24 call neither rebuilds it nor enters 0 again); only the +0x18
	slot of the ten AI vtables holds it (no direct call). The user (11-10) keeps our form. CSE_RA3_STANCE_ROOT_CREATE_OLD=1:
	always FALSE */
Bool RA3AIUpdateInterface::ra3MachineCreating()
{
	return s_ra3MachineCreating;
}


//-------------------------------------------------------------------------------------------------
//=============================================================================
/// 7FF2F0 (E1): one of the turret's InvalidIdleScanObjectStatus is on its owner
Bool RA3AIUpdateInterface::isTurretRA3Busy(WhichTurretType tur) const
{
	const RA3TurretAI *turret = tur != TURRET_INVALID ? RA3TurretAI::of(m_turretAI[tur]) : nullptr;
	return turret != nullptr && turret->isRA3Busy();
}

//=============================================================================
/// CustomSageEngine (rules 4, E235 12-12, the third cycle's P2 TURRET_ARC_AIM: 7F2940) RA3FsmTable's aimTurn asks it
Bool RA3AIUpdateInterface::isTurretRA3InArc(WhichTurretType tur, Real bodyAngle) const
{
	return tur == TURRET_INVALID || m_turretAI[tur] == nullptr || RA3TurretAI::of(m_turretAI[tur])->isRA3InArc(bodyAngle);
}

Bool RA3AIUpdateInterface::rauTurretArcForceOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *arcOld = CSE_LOGIC_ENV("CSE_RAU_TURRET_ARC_FORCE_OLD");
	return !(compatOld && compatOld[0] == '1') && !(arcOld && arcOld[0] == '1');
}

Bool RA3AIUpdateInterface::ra3TurretForcesBodyRotate(WhichTurretType tur) const
{
	if (tur == TURRET_INVALID || m_turretAI[tur] == nullptr || !rauTurretArcForceOn())
		return TRUE;
	return RA3TurretAI::of(m_turretAI[tur])->ra3ForcesBodyRotate();
}

Bool RA3AIUpdateInterface::ra3SetSyncsTargets( const Object *obj )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPONSYNC_PLACE_OLD");
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && RA3ObjectExtension::weaponsAreClaimed( obj ) && ra3FireRoundOn( obj );
}

Bool RA3AIUpdateInterface::ra3BusyStopsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BUSY_STOPS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3AIUpdateInterface::ra3WeaponsWorkWhileBusy() const
{
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	return (rauTurretArcForceOn() && d->m_ra3HasWeaponSetActiveSpec && d->m_ra3WeaponSetActiveWhileBusy) ||
		(m_ra3ReloadHeldAt != 0 && m_ra3ReloadHeldAt == TheGameLogic->getFrame());
}

Bool RA3AIUpdateInterface::ra3WeaponSetAllowsDisabled() const
{
	const Object *obj = getObject();
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	if (ra3BusyStopsOn() && ra3FrozenNow() && !ra3WeaponsWorkWhileBusy())
		return FALSE;
	if (!rauTurretArcForceOn() || !d->m_ra3HasWeaponSetActiveSpec)
		return MAKE_DISABLED_MASK(DISABLED_HELD).testForAll(obj->getDisabledFlags());
	if (!d->m_ra3WeaponSetActiveMask.testForAll(obj->getDisabledFlags()))
		return FALSE;
	if (ra3FrozenNow() && !d->m_ra3WeaponSetActiveWhileBusy)
		return FALSE;
	return TRUE;
}

Bool RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled(const Object *obj)
{
	if (obj == nullptr)
		return FALSE;
	if (const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
		return ai->ra3WeaponSetAllowsDisabled();
	return MAKE_DISABLED_MASK(DISABLED_HELD).testForAll(obj->getDisabledFlags());
}

//=============================================================================
/// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) AIUpdate.h: the slot turret whose Red Alert 3 slot ID the current
/// weapon set gives the engine slot (WeaponTemplateSet's RA3SlotOf: the importer's); none (no such turret made: rules 3, the switch =1, a
/// hardpoint's slot, the first turret's): nullptr
const RA3TurretAI *RA3AIUpdateInterface::ra3SlotTurretFor(WeaponSlotType wslot) const
{
	const Int id = RA3WeaponSet::of(getObject()).getRA3SlotIdOf(wslot);
	if (id <= 0)
		return nullptr;
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && RA3TurretAI::of(m_turretAI[i])->isRA3SlotTurret() && (Int)RA3TurretAI::of(m_turretAI[i])->getRA3SlotTurretId() == id)
			return RA3TurretAI::of(m_turretAI[i]);
	return nullptr;
}

Bool RA3AIUpdateInterface::ra3HasSlotTurretFor(WeaponSlotType wslot) const
{
	return ra3SlotTurretFor(wslot) != nullptr;
}

Bool RA3AIUpdateInterface::ra3SlotTurretAimedAt(WeaponSlotType wslot, const Object *victim) const
{
	const RA3TurretAI *t = ra3SlotTurretFor(wslot);
	return t != nullptr && t->ra3SlotAimedAt(victim);
}

Bool RA3AIUpdateInterface::ra3MainTurretSlotAimedAt(WeaponSlotType wslot, const Object *victim) const
{
	const RA3TurretAI *t = RA3TurretAI::of(m_turretAI[TURRET_MAIN]);
	if (t == nullptr || t->isRA3SlotTurret() || !t->isWeaponSlotOnTurret(wslot))
		return TRUE;
	return t->ra3SlotAimedAt(victim);
}

Bool RA3AIUpdateInterface::ra3SlotTurretAimedAtPos(WeaponSlotType wslot, const Coord3D *pos) const
{
	const RA3TurretAI *t = ra3SlotTurretFor(wslot);
	return t != nullptr && t->ra3SlotAimedAtPos(pos);
}

/// (E254, SLOT_TURRET_AIM: 717480 gives the AI's target to every slot's turret, not looking at its arc, R51C-29-2, E1 + E2) RA3FsmTable's
/// setAttackTarget; nullptr clears them (TurretAI::setTurretTargetObject: a slot turret takes it while a slot of its holds a weapon)
void RA3AIUpdateInterface::ra3SetSlotTurretTargets(Object *victim, Bool forceAttacking)
{
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && RA3TurretAI::of(m_turretAI[i])->isRA3SlotTurret())
			m_turretAI[i]->setTurretTargetObject(victim, forceAttacking);
}

/// (835610: a place that the unit's record holds its turrets take themselves, each if it may: ra3TargetRecordStep. None any more: nor the record)
void RA3AIUpdateInterface::ra3SetSlotTurretTargetPositions(const Coord3D *pos)
{
	RA3TargetRecord *record = ra3WeaponRecordOn() ? ra3TargetRecord() : nullptr;
	if (record != nullptr && record->atPlace())
	{
		if (pos != nullptr)
			return;
		record->drop();
	}
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && RA3TurretAI::of(m_turretAI[i])->isRA3SlotTurret())
			m_turretAI[i]->setTurretTargetPosition(pos);
}

/// (E254, TURRET_ARC_PICK) TurretAI's look filter: an aim at bodyAngle (from the body's facing) inside any of its turrets' arcs
/// (TurretAI::isRA3InArc; a turret without a MaxDeflection takes all); no turret: TRUE
Bool RA3AIUpdateInterface::ra3AnyTurretInArc(Real bodyAngle) const
{
	Bool any = FALSE;
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && !RA3TurretAI::of(m_turretAI[i])->ra3HasNoWeapon())
		{
			if (RA3TurretAI::of(m_turretAI[i])->isRA3InArc(bodyAngle))
				return TRUE;
			any = TRUE;
		}
	return !any;
}

//=============================================================================
// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets"; AIUpdate.h)
Int RA3AIUpdateInterface::s_ra3OnlySlotTurret = 0;

Bool RA3AIUpdateInterface::ra3AimHeldSlotOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AIM_HELD_SLOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// HELD_BY_RECORD. CSE_RA3_HELD_BY_RECORD_OLD=1, one of the older switches of the hull's aim, Command & Conquer 3's games: ra3HeldSlotTurret and what aimTurn
/// (RA3FsmTable.cpp) asks beside it
Bool RA3AIUpdateInterface::ra3SlotsByTargetOn()
{
	return RA3TargetRecord::on() && ra3AimHeldSlotOn() && ra3SlotBodyAimOn() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_HELD_BY_RECORD_OLD") ) &&
		RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_FIRST_HOLDER_OLD") ) && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_ROTATE_AIM_OLD") ) &&
		RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_TURRET_ARC_AIM_OLD") ) && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_MULTI_TURRET_POS_OLD") );
}

WhichTurretType RA3AIUpdateInterface::ra3TurretOfSlot( WeaponSlotType slot ) const
{
	const RA3WeaponSet &set = RA3WeaponSet::of(getObject());
	const Int id = set.getRA3SlotIdOf(slot);
	for (Int t = 0; t < MAX_TURRETS && !set.isRA3HardpointSlotOf(slot); ++t)
		if (const RA3TurretAI *turret = ra3TurretOf((WhichTurretType)t))
			if (turret->isRA3SlotTurret() ? id > 0 && (Int)turret->getRA3SlotTurretId() == id : turret->isWeaponSlotOnTurret(slot))
				return (WhichTurretType)t;
	return TURRET_INVALID;
}

/// (6DBF80, E1) what a slot is at is what its own turret has, the first one's too. CSE_RA3_SLOT_OWN_TARGET_OLD=1: for that one what the unit has
static Bool slotAsItsTurret()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOT_OWN_TARGET_OLD");
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** 6FB750 (E1). The weapon a slot has in use (6DBE80) holds a target when its +92 is not -1. That is written for all of a slot's weapons by 75A070, from its slot's
	target: a turret's slot has what its turret has (6DBF80: +120, an object or a place), a hardpoint's its unit's (712DF0: a place it was given, else whom its record
	has, else whom one of its turrets has; 6FC780); whether that weapon can hit it, or may fire now, is not asked. A weapon whose notify took its target away
	(7C475D) has none till another one comes. It is what the weapon set took from the records in its last update, after the AI's of the frame before: an order
	empties them (717480), but a gun that was on something still counts as the hull is asked first (E3: t52b f8752; none before: t52a f43755).
	CSE_RA3_HELD_AT_UPDATE_OLD=1: the records as they are now */
Bool RA3AIUpdateInterface::ra3FirstSlotWithTarget( WeaponSlotType &slot, WhichTurretType &turret ) const
{
	const Object *obj = getObject(), *target = ra3ChosenTarget();
	const RA3WeaponSet &set = RA3WeaponSet::of(obj);
	const RA3TargetRecord *own = ra3TargetRecord();
	const Bool unitHas = target != nullptr || (own != nullptr && own->atPlace());
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HELD_AT_UPDATE_OLD");
	const Bool asUpdated = !(old != nullptr && old[0] == '1') && RA3Weapon::ra3EachSlotNoted() && slotAsItsTurret();
	Int first = 0;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		const WeaponSlotType at = (WeaponSlotType)i;
		const Int id = set.getRA3SlotIdOf(at);
		if (id <= 0 || obj->getWeaponInWeaponSlot(at) == nullptr || (first != 0 && id >= first))
			continue;
		const WhichTurretType its = ra3TurretOfSlot(at);
		const RA3Weapon *weapon = asUpdated || (its != TURRET_INVALID ? ra3TurretHoldsTarget(its) : unitHas) ? set.ra3WeaponInUseOf(id, obj, target) : nullptr;
		if (weapon == nullptr || weapon->ra3TargetLost() || (asUpdated && !weapon->ra3HadTarget()))
			continue;
		first = id;
		slot = weapon->getWeaponSlot();
		turret = its;
	}
	return first != 0;
}

/// (before HELD_BY_RECORD)
/// (E267, AIM_HELD_SLOT: R52TB-3, 7F4650 asks 601580(1) -> 6FB750: the first slot in the slot table's order (by ID, 6DF2D0) whose
/// weapon holds a target, else the current weapon; E2 + E3 t52b: the Shogun's hull does not turn for a target astern, its rear
/// turret holds it) the lowest Red Alert 3 slot ID whose turret holds an object target: a slot turret by its ID, the first turret for
/// a slot it controls. Only of an object with a slot turret; a hardpoint's slot is asked before this one (E254's SLOT_BODY_AIM)
WhichTurretType RA3AIUpdateInterface::ra3HeldSlotTurret(WeaponSlotType *wslot) const
{
	if (!ra3AimHeldSlotOn() || !RA3TurretAI::ra3SlotTurretsOn())
		return TURRET_INVALID;
	Bool any = FALSE;
	for (int t = 0; t < MAX_TURRETS; ++t)
		any = any || (m_turretAI[t] != nullptr && RA3TurretAI::of(m_turretAI[t])->isRA3SlotTurret());
	if (!any)
		return TURRET_INVALID;
	const Object *obj = getObject();
	Int bestId = 0;
	WhichTurretType best = TURRET_INVALID;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		const Int id = RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)i);
		if (id <= 0 || obj->getWeaponInWeaponSlot((WeaponSlotType)i) == nullptr || (best != TURRET_INVALID && id >= bestId))
			continue;
		Int tur = -1;
		for (int t = 0; t < MAX_TURRETS; ++t)
			if (m_turretAI[t] != nullptr && RA3TurretAI::of(m_turretAI[t])->isRA3SlotTurret() && (Int)RA3TurretAI::of(m_turretAI[t])->getRA3SlotTurretId() == id)
				tur = t;
		if (tur < 0 && m_turretAI[TURRET_MAIN] != nullptr && !RA3TurretAI::of(m_turretAI[TURRET_MAIN])->isRA3SlotTurret() &&
				m_turretAI[TURRET_MAIN]->isWeaponSlotOnTurret((WeaponSlotType)i))
			tur = TURRET_MAIN;
		if (tur < 0 || !RA3TurretAI::of(m_turretAI[tur])->ra3HoldsTarget())
			continue;
		best = (WhichTurretType)tur;
		bestId = id;
		if (wslot != nullptr)
			*wslot = (WeaponSlotType)i;
	}
	return best;
}

Bool RA3AIUpdateInterface::ra3TurretHoldsTarget(WhichTurretType tur) const
{
	return tur != TURRET_INVALID && m_turretAI[tur] != nullptr && RA3TurretAI::of(m_turretAI[tur])->ra3HoldsTarget();
}

/// (E267, DROP: R52TB-2, the weapon of a turret that gave its assigned target up does not choose its contact point again)
/// (75A070, 712DF0, E1) its slot's target is what the turret's record has now, noted once as any other: with that, no slot is passed over. (A shot
/// asked for would be taken off again each update, and none would ever go)
Bool RA3AIUpdateInterface::ra3TurretDroppedFor(WeaponSlotType wslot) const
{
	if (!RA3TurretAI::ra3DropOn())
		return FALSE;
	for (int t = 0; t < MAX_TURRETS; ++t)
	{
		const RA3TurretAI *turret = m_turretAI[t] != nullptr ? RA3TurretAI::of(m_turretAI[t]) : nullptr;
		if (turret != nullptr && turret->ra3AssignedDropped() && turret->ra3OwnsSlot(wslot))
			return !ra3WeaponRecordOn() || turret->ra3TargetRecord() == nullptr || !ra3ShotsGo();
	}
	return FALSE;
}

Bool RA3AIUpdateInterface::ra3SlotTurretAngles(WeaponSlotType wslot, Real *angle, Real *pitch, Real *natural) const
{
	const RA3TurretAI *t = ra3SlotTurretFor(wslot);
	if (t == nullptr)
		return FALSE;
	*angle = t->getTurretAngle();
	*pitch = t->getTurretPitch();
	*natural = t->getNaturalTurretAngle();
	return TRUE;
}

Bool RA3AIUpdateInterface::rauMultiTurretOn(const Object *obj)
{
	if (obj == nullptr || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *multiOld = CSE_LOGIC_ENV("CSE_RAU_MULTITURRET_OLD");
	if ((compatOld != nullptr && compatOld[0] == '1') || (multiOld != nullptr && multiOld[0] == '1'))
		return FALSE;
	if (SageAssetManager::gameForEngineName(obj->getTemplate()->getName().str()) == Sage::Game::Uprising)
		return TRUE;
	// CustomSageEngine (Soviet Playtest-20 S4 + Empire Playtest-2 E5: 0x007AD200 / 0x0079A2D0 / 0x007AD3C0 WeaponSetUpdate::update independent
	// multi-turret slots in base RA3 1.12, matching SageObjectImport::ra3BaseMultiTurretObjectOn turretIds.size() >= 2 so 2-turret units
	// like JapanAntiStructureShip Shogun Battleship activate both TurretA and TurretB independently and simultaneously on broadside).
	const char *sickleOld = CSE_LOGIC_ENV("CSE_RA3_SICKLE_MULTITURRET_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && !(sickleOld != nullptr && sickleOld[0] == '1'))
	{
		const char *multi2Old = CSE_LOGIC_ENV("CSE_RA3_MULTITURRET_2PLUS_OLD");
		const Bool allow2Plus = !(multi2Old != nullptr && multi2Old[0] == '1');
		Int slotTurrets = 0;
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		if (ai != nullptr)
		{
			for (int t = 0; t < MAX_TURRETS; ++t)
				if (ai->m_turretAI[t] != nullptr && RA3TurretAI::of(ai->m_turretAI[t])->isRA3SlotTurret())
					++slotTurrets;
		}
		if (allow2Plus)
			return slotTurrets >= 1 && ai != nullptr && ai->m_turretAI[TURRET_MAIN] != nullptr;
		return slotTurrets >= 2;
	}
	return FALSE;
}

Bool RA3AIUpdateInterface::ra3TurretOnTurret(Int slotId) const
{
	for (Int t = 0; slotId > 0 && t < MAX_TURRETS; ++t)
		if (m_turretAI[t] != nullptr && (Int)RA3TurretAI::of(m_turretAI[t])->getRA3SlotTurretId() == slotId)
			return RA3TurretAI::of(m_turretAI[t])->ra3OnTurret();
	return FALSE;
}

Real RA3AIUpdateInterface::ra3TurretJiggle(Int slotId) const
{
	const RA3TurretAI *drawn = m_turretAI[TURRET_MAIN] != nullptr ? RA3TurretAI::of(m_turretAI[TURRET_MAIN]) : nullptr;
	for (int t = 0; slotId > 0 && t < MAX_TURRETS; ++t)
		if (m_turretAI[t] != nullptr && (Int)RA3TurretAI::of(m_turretAI[t])->getRA3SlotTurretId() == slotId)
			drawn = RA3TurretAI::of(m_turretAI[t]);
	return drawn != nullptr ? drawn->getHaltJiggle() : 0.0f;
}

Bool RA3AIUpdateInterface::ra3GetTurretRotAndPitchBySlotId(Int slotId, Real *angle, Real *pitch) const
{
	if (slotId > 0)
	{
		for (int t = 0; t < MAX_TURRETS; ++t)
		{
			if (m_turretAI[t] != nullptr && RA3TurretAI::of(m_turretAI[t])->isRA3SlotTurret() && (Int)RA3TurretAI::of(m_turretAI[t])->getRA3SlotTurretId() == slotId)
			{
				if (angle) *angle = m_turretAI[t]->getTurretAngle();
				if (pitch) *pitch = m_turretAI[t]->getTurretPitch();
				return TRUE;
			}
		}
		const Object *obj = getObject();
		if (obj != nullptr && m_turretAI[TURRET_MAIN] != nullptr && !RA3TurretAI::of(m_turretAI[TURRET_MAIN])->isRA3SlotTurret())
		{
			for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			{
				if (RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)i) == slotId && m_turretAI[TURRET_MAIN]->isWeaponSlotOnTurret((WeaponSlotType)i))
				{
					if (angle) *angle = m_turretAI[TURRET_MAIN]->getTurretAngle();
					if (pitch) *pitch = m_turretAI[TURRET_MAIN]->getTurretPitch();
					return TRUE;
				}
			}
		}
		return FALSE;
	}
	return getTurretRotAndPitch(TURRET_MAIN, angle, pitch);
}

/// (E267, SCAN: R52A-22, the slot fires at its turret record's target, the unit attacking or not, E1 + E3) each slot turret's own
/// target (RA3TurretAI::ra3OwnTarget), when it is not the victim the round's fireIndependentWeapons has just had: the independent
/// slots' way, let through for that turret's slot ID alone (ra3SlotAimPasses: its turret aimed at it), the slot in hand too (7AD200, E1: every slot has the
/// same update at its own target: RA3WeaponSet::ra3FireOtherSlots leaves the one in hand out only when no slot is named)
void RA3AIUpdateInterface::ra3FireSlotTurretsOwn( Int onlySlot, Bool othersRan )
{
	// (7AD200, 6DBF80; E1) what its turret has, given or picked. CSE_RA3_SLOT_OWN_ASKS_OLD=1: its own pick alone
	const Bool whateverItHas = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SLOT_OWN_ASKS_OLD"));
	if (!RA3TurretAI::ra3ScanOn() || !RA3TurretAI::ra3SlotTurretsOn())
		return;
	Object *obj = getObject();
	if (RA3WeaponSet::of(obj).getIndependentSlots() == 0)
		return;
	// (that round was for the place, when it attacks one)
	const Bool atPlace = whateverItHas && getStateMachine() != nullptr && getStateMachine()->getGoalObject() == nullptr && getAIStateType() == AI_ATTACK_POSITION;
	const Object *had = othersRan && !atPlace && obj->testStatus(OBJECT_STATUS_IS_ATTACKING) ? getCurrentVictim() : nullptr;
	const Bool multiOn = rauMultiTurretOn(obj);
	for (int t = 0; t < MAX_TURRETS; ++t)
	{
		if (m_turretAI[t] == nullptr)
			continue;
		Int slotId = 0;
		if (RA3TurretAI::of(m_turretAI[t])->isRA3SlotTurret())
		{
			slotId = (Int)RA3TurretAI::of(m_turretAI[t])->getRA3SlotTurretId();
		}
		else if (multiOn && t == TURRET_MAIN)
		{
			for (Int ws = 0; ws < RA3_WEAPONSLOT_COUNT; ++ws)
				if (m_turretAI[t]->isWeaponSlotOnTurret((WeaponSlotType)ws))
				{
					slotId = RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)ws);
					if (slotId > 0)
						break;
				}
		}
		if (slotId <= 0 || (onlySlot != 0 && slotId != onlySlot))
			continue;
		Object *own = nullptr;
		Coord3D place;
		if (!whateverItHas || m_turretAI[t]->friend_getTurretTarget(own, place, FALSE) != TARGET_OBJECT)
			own = RA3TurretAI::of(m_turretAI[t])->ra3OwnTarget();
		if (own == nullptr || own->isEffectivelyDead() || own == had)
			continue;
		if (!RA3TurretAI::of(m_turretAI[t])->ra3AllowsFireInAbility())
			continue;
		s_ra3OnlySlotTurret = slotId;
		RA3WeaponSet::fireIndependent(obj, own);
		s_ra3OnlySlotTurret = 0;
	}
}
/// (E254, ROTATE_AIM: R46B-12 / R51C-29-5, 7F4681 call 6D93A0 / jne, E2) its chooser's RotateToTargetWhenAiming in a rules-4 game;
/// CSE_RA3_ROTATE_AIM_OLD=1: never (RA3FsmTable's aimTurn as before)
Bool RA3AIUpdateInterface::ra3RotateToTargetOn() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ROTATE_AIM_OLD");
	// (6D93A0, E1) one without a chooser rotates too (the data's one turret object without one: AlliedSuperWeaponAdvanced, a structure).
	// CSE_RA3_AIM_HELD_SLOT_OLD=1: the chooser's alone, as before
	const Bool rotates = getRA3AIUpdateModuleData()->m_ra3RotateToTarget || ( getRA3AIUpdateModuleData()->m_ra3NoChooser && ra3AimHeldSlotOn() );
	return rotates && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E254, SLOT_BODY_AIM) AIUpdate.h
Bool RA3AIUpdateInterface::ra3SlotBodyAimOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOT_BODY_AIM_OLD");
	return RA3TurretAI::ra3SlotTurretsOn() && !(old != nullptr && old[0] == '1');
}


//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, the locomotor package E102 11-30; claude_docs/locopkg_1130.md, r42_result_C-continued five) its
	switches here: LC-1 CSE_RA3_AIRBORNE_ATH_OLD (73AEA0), LC-2 CSE_RA3_LOCO_FORBID_OLD (796890), LC-3
	CSE_RA3_ATTACKSET_AIM_OLD (7EE570 / 7EE650 / 7EE5B0); each =1: as before (R42C-3: Locomotor::ra3ResubmergeHoldOn) */
Bool RA3AIUpdateInterface::ra3AirborneAthOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_ATH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
static Bool ra3LocoForbidOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LOCO_FORBID_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
Bool RA3AIUpdateInterface::ra3AttackSetAimOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ATTACKSET_AIM_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, LC-2; r42_result_C one-Q1-1: 796890, E1) a locomotor its object may not take now: one of its
	ForbiddenObjectStatus (RA3LocoForbiddenStatus) is on (the Sea-Wing's water locomotors while it is an AIRBORNE_TARGET) */
static Bool ra3LocomotorForbidden(const Object *obj, const RA3LocomotorTemplate *lt)
{
	for (const AsciiString &s : lt->getRA3LocoForbiddenStatus())
		if (RA3WeaponStatuses::isOn(obj, s.str()))
			return TRUE;
	return FALSE;
}

/** 7861C0 (E1): 0 without a locomotor; else its top speed as it is now (75C8C0: in reverse its share, +208; MATCH_TARGETS_SPEED: no more than
	its target's), or its cap (+36) if that is less. CSE_RA3_SPEED_NOW_OLD=1: neither the reverse nor its target counts */
Real RA3AIUpdateInterface::getCurLocomotorSpeed() const
{
	if (m_ra3CurLocomotor == nullptr)
		return 0.0f;
	if (m_ra3CurLocomotor->hasRAUSpeedOverride() || !ra3PathRuleOn(CSE_LOGIC_ENV("CSE_RA3_SPEED_NOW_OLD")))
		return m_ra3CurLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
	const Real now = m_ra3CurLocomotor->ra3TopSpeedNow(getObject()), cap = m_ra3CurLocomotor->getRA3SpeedCap();
	return cap != -1.0f && cap <= now ? cap : now;
}

Real RA3AIUpdateInterface::getCurLocomotorMaxSpeedForCondition(BodyDamageType condition) const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getMaxSpeedForCondition(condition) : 0.0f;
}

Real RA3AIUpdateInterface::getCurLocomotorMinSpeed() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getMinSpeed() : 0.0f;
}

Real RA3AIUpdateInterface::getCurLocomotorPreferredHeight() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getPreferredHeight() : 0.0f;
}

Real RA3AIUpdateInterface::getCurLocomotorCloseEnoughDist() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getCloseEnoughDist() : 1.0f;
}

void RA3AIUpdateInterface::setCurLocomotorCloseEnoughDist(Real dist)
{
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->setCloseEnoughDist(dist);
}

Bool RA3AIUpdateInterface::isCurLocomotorCloseEnoughDist3D() const
{
	return m_ra3CurLocomotor != nullptr && m_ra3CurLocomotor->isCloseEnoughDist3D();
}

LocomotorSurfaceTypeMask RA3AIUpdateInterface::getCurLocomotorLegalSurfaces() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getLegalSurfaces() : NO_SURFACES;
}

LocomotorAppearance RA3AIUpdateInterface::getCurLocomotorAppearance() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getAppearance() : LOCO_OTHER;
}

LocomotorPriority RA3AIUpdateInterface::getCurLocomotorMovePriority() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getMovePriority() : LOCO_MOVES_MIDDLE;
}

Real RA3AIUpdateInterface::getCurLocomotorWanderWidthFactor() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getWanderWidthFactor() : 0.0f;
}

Real RA3AIUpdateInterface::getCurLocomotorWanderAboutPointRadius() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getWanderAboutPointRadius() : 0.0f;
}

Real RA3AIUpdateInterface::calcCurLocomotorMinTurnRadius(BodyDamageType condition, Real *timeToTravelThatDist) const
{
	if (m_ra3CurLocomotor != nullptr)
		return m_ra3CurLocomotor->calcMinTurnRadius(condition, timeToTravelThatDist);
	if (timeToTravelThatDist)
		*timeToTravelThatDist = 0.0f;
	return 0.0f;
}

UnsignedInt RA3AIUpdateInterface::getCurLocomotorResubmergeDelay() const
{
	return m_ra3CurLocomotor != nullptr ? m_ra3CurLocomotor->getResubmergeDelay() : 0;
}

Bool RA3AIUpdateInterface::isCurLocomotorUltraAccurate() const
{
	return m_ra3CurLocomotor != nullptr && m_ra3CurLocomotor->isUltraAccurate();
}

void RA3AIUpdateInterface::setCurLocomotorUltraAccurate(Bool u)
{
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->setUltraAccurate(u);
}

void RA3AIUpdateInterface::setCurLocomotorUsePreciseZPos(Bool u)
{
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->setUsePreciseZPos(u);
}

void RA3AIUpdateInterface::setCurLocomotorAllowInvalidPosition(Bool allow)
{
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->setAllowInvalidPosition(allow);
}

void RA3AIUpdateInterface::setCurLocomotorNoSlowDownAsApproachingDest(Bool u)
{
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->setNoSlowDownAsApproachingDest(u);
}

Bool RA3AIUpdateInterface::isCurLocomotorMovingBackwards() const
{
	return m_ra3CurLocomotor != nullptr && m_ra3CurLocomotor->isMovingBackwards();
}

void RA3AIUpdateInterface::startCurLocomotorMove()
{
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->startMove();
}

Bool RA3AIUpdateInterface::hasLocomotorForSurface(LocomotorSurfaceType surfaceType)
{
	return m_ra3LocomotorSet.findLocomotor((LocomotorSurfaceTypeMask)surfaceType) != nullptr;
}

/// SPEED_RISE (7A9750, 73ABC0, 715100, E1): a locomotor's height by its speed (+60) is its own. A new one begins at 0, so that one whose set changes at speed
/// (the Hydrofoil out of its yard) is down for a moment and rises again. CSE_RA3_SPEED_RISE_OLD=1: the next one goes on with it
static Bool speedRiseGoesOver()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SPEED_RISE_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

/** 7A9750 (E1): set 0 is 1 once upgraded (AI+1083); the set in use already: done. (Its lock, AI+1096, nothing sets.) 796890: a set that is not
	there, or of which each locomotor has a ForbiddenObjectStatus on, is refused and the old one stays; the new ones made, at a speed of 0.
	Then the one for where it is (73ABC0), with the time until which it may not submerge
	again (locomotor +168) */
Bool RA3AIUpdateInterface::chooseLocomotorSet(LocomotorSetType wst)
{
	DEBUG_ASSERTCRASH(wst != LOCOMOTORSET_NORMAL_UPGRADED, ("never pass LOCOMOTORSET_NORMAL_UPGRADED here"));
	const LocomotorSetType set = wst == LOCOMOTORSET_NORMAL && m_upgradedLocomotors ? LOCOMOTORSET_NORMAL_UPGRADED : wst;
	if (set == m_curLocomotorSet)
		return TRUE;

	const RA3Locomotor *before = m_ra3CurLocomotor;
	const UnsignedInt noDiveTill = before != nullptr ? before->ra3ResubmergeUntil() : 0;
	const Real bySpeed = before != nullptr ? before->getRA3SpeedHeightOffset() : 0.0f;
	const Bool onGround = isDoingGroundMovement();
	if (!chooseLocomotorSetExplicit(set))
		return FALSE;
	chooseGoodLocomotorFromCurrentSet();
	if (RA3Locomotor *now = m_ra3CurLocomotor)
	{
		if (RA3Locomotor::ra3ResubmergeHoldOn())
			now->ra3SetResubmergeUntil(noDiveTill);
		if (speedRiseGoesOver() && RA3Locomotor::ra3LocoXsdOn(getObject()))
			now->setRA3SpeedHeightOffset(bySpeed);
	}

	// (ours: the engine's cells know who stands on them) from the ground into the air, or back: out of its cells, or into them
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD");
	Object *me = getObject();
	Pathfinder *cells = TheAI != nullptr ? TheAI->pathfinder() : nullptr;
	if (cells != nullptr && me != nullptr && !me->isEffectivelyDead() && onGround != isDoingGroundMovement() &&
		RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1'))
	{
		cells->removePos(me);
		if (!onGround)
			cells->updatePos(me, me->getPosition());
	}
	return TRUE;
}

/// SET_SPEED (796890, E2: 79694F, 796957). The original means to give the new first one the speed of the old first when they are of one template, but
/// it empties the set before it looks for that one: it never finds it, and a unit that changes its set goes on from 0. Kept so.
/// CSE_RA3_SET_SPEED_OLD=1: the speed goes over, as it was meant
static Bool setLosesSpeed()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SET_SPEED_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// 796890 (E1): a set anew from its templates, less those forbidden now; none left, or no such set: as it was
Bool RA3AIUpdateInterface::chooseLocomotorSetExplicit(LocomotorSetType wst)
{
	const RA3LocomotorSetTemplateVector *set = getRA3AIUpdateModuleData()->findRA3LocomotorSetVector(wst);
	const Bool ra3Forbid = set != nullptr && ra3LocoForbidOn();
	if (ra3Forbid)
	{
		Bool ra3Any = FALSE;
		for (size_t i = 0; i < set->size(); ++i)
			if (set->at(i).m_template != nullptr && !ra3LocomotorForbidden(getObject(), set->at(i).m_template))
				ra3Any = TRUE;
		if (!ra3Any)
			return FALSE;
	}
	if (set)
	{
		const RA3Locomotor *firstWas = m_ra3LocomotorSet.getLocomotorAt(0);
		const RA3LocomotorTemplate *templateWas = firstWas != nullptr ? firstWas->getLocomotorTemplate() : nullptr;
		m_ra3LocomotorSet.clear();
		m_ra3CurLocomotor = nullptr;
		for (size_t i = 0; i < set->size(); ++i)
		{
			const RA3LocomotorSetTemplateEntry &entry = set->at(i);
			if (entry.m_template && ra3Forbid && ra3LocomotorForbidden(getObject(), entry.m_template))
				continue;
			if (entry.m_template)
				m_ra3LocomotorSet.addLocomotor(entry.m_template, entry.m_speed, entry.m_gravityMult);
		}
		if (m_ra3Mover != nullptr && RA3PhysicsBehavior::ra3NewUpdate())
		{
			const RA3Locomotor *first = m_ra3LocomotorSet.getLocomotorAt(0);
			m_ra3Mover->ra3NewLocomotor(!setLosesSpeed() && templateWas != nullptr && first != nullptr && first->getLocomotorTemplate() == templateWas);
		}
		m_curLocomotorSet = wst;
		return TRUE;
	}
	return FALSE;
}

void RA3AIUpdateInterface::chooseGoodLocomotorFromCurrentSet()
{
	RA3Locomotor *prevLoco = m_ra3CurLocomotor;

	RA3Locomotor *newLoco = RA3Pathfinder::get()->ra3ChooseBestLocomotor(
		getObject(), getObject()->getLayer(), &m_ra3LocomotorSet, getObject()->getPosition(), prevLoco);

	if (newLoco == nullptr)
	{
		if (prevLoco != nullptr)
		{
			newLoco = prevLoco;
		}
		else if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() &&
			!(CSE_LOGIC_ENV("CSE_RA3_LOCO_FALLBACK_OLD") && CSE_LOGIC_ENV("CSE_RA3_LOCO_FALLBACK_OLD")[0] == '1'))
		{
			// (73ABC0, 6FB240, E1) none fits where it is and it had none: the first for deep water of a SHIP (KindOf 181), for the ground of
			// any other. CSE_RA3_LOCO_FALLBACK_OLD=1: by whether it is over water
			newLoco = m_ra3LocomotorSet.findLocomotor(RA3GameObjectTemplate::isNamedKindOf(getObject()->getTemplate(), "SHIP")
				? LOCOMOTORSURFACE_WATER : LOCOMOTORSURFACE_GROUND);
		}
		else
		{
			const char *animFirstOld = CSE_LOGIC_ENV("CSE_RA3_ANIM_FIRSTMATCH_LASER_UV_OLD");
			const Coord3D *curPos = getObject()->getPosition();
			if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			    !(animFirstOld != nullptr && animFirstOld[0] == '1') &&
			    TheTerrainLogic && curPos && TheTerrainLogic->isUnderwater(curPos->x, curPos->y))
			{
				newLoco = m_ra3LocomotorSet.findLocomotor(LOCOMOTORSURFACE_WATER);
			}
			if (newLoco == nullptr)
				newLoco = m_ra3LocomotorSet.findLocomotor(LOCOMOTORSURFACE_GROUND);
		}
	}

	m_ra3CurLocomotor = newLoco;

	if (prevLoco != m_ra3CurLocomotor)
	{
		if (getGroup())
			getGroup()->recomputeGroupSpeed();

		if (m_ra3CurLocomotor != nullptr)
		{
			m_ra3CurLocomotor->setUsePreciseZPos(FALSE);
			m_ra3CurLocomotor->setNoSlowDownAsApproachingDest(FALSE);
			m_ra3CurLocomotor->setUltraAccurate(FALSE);
			if (prevLoco != nullptr && speedRiseGoesOver() && RA3Locomotor::ra3LocoXsdOn(getObject()))
				m_ra3CurLocomotor->setRA3SpeedHeightOffset(prevLoco->getRA3SpeedHeightOffset());
			m_ra3CurLocomotor->ra3BlendHeightFrom(prevLoco);
			if (prevLoco != nullptr && m_ra3Mover != nullptr)
				m_ra3Mover->ra3ChangeWithinSet(prevLoco, m_ra3CurLocomotor);
		}
	}
	applyRA3LocomotorState();
}

/** 73AAE0 (E1), and 7A9750 when the set changes: the old locomotor's ActiveModelConditions and ActiveObjectStatus off, the new one's on. A
	SEA_LEVEL_SMOOTH_Z one's data has SUBMERGED and SURFACED both; 744630 leaves the right one in the same update, here it is set at once */
void RA3AIUpdateInterface::applyRA3LocomotorState()
{
	const RA3LocomotorTemplate *now = m_ra3CurLocomotor ? m_ra3CurLocomotor->getLocomotorTemplate() : nullptr;
	if (!now || now == m_ra3AppliedLocomotorTemplate)
		return;
	const RA3LocomotorTemplate *was = m_ra3AppliedLocomotorTemplate;
	const Bool OLD = (CSE_LOGIC_ENV("CSE_RA3_LOCOSTATUS_OLD") && CSE_LOGIC_ENV("CSE_RA3_LOCOSTATUS_OLD")[0] == '1');
	const Bool seawingStatusNew = RA3Pathfinder::ra3Rules4Game() &&
		!(CSE_LOGIC_ENV("CSE_RA3_SKYWING_AIR_WEAPON_OLD") && CSE_LOGIC_ENV("CSE_RA3_SKYWING_AIR_WEAPON_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RA3_SEAWING_WEAPON_STATUS_OLD") && CSE_LOGIC_ENV("CSE_RA3_SEAWING_WEAPON_STATUS_OLD")[0] == '1');
	const Bool smoothZChanged = seawingStatusNew && ((was && was->getRA3SmoothZ()) || now->getRA3SmoothZ());
	// (7A9750, 73AAE0, E1) one that swims by both keeps what it is: the Akula's data names neither, and 744630 leaves it SURFACED while it is
	// held up after its attack. CSE_RA3_SEA_STATUS_KEEP_OLD=1: by the new one's surface at once, so it was SUBMERGED while it lay there
	const Bool swimsOn = was != nullptr && was->getRA3SmoothZ() && now->getRA3SmoothZ() &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SEA_STATUS_KEEP_OLD"));
	if (OLD || (!smoothZChanged && !now->hasRA3ActiveState() && !(was && was->hasRA3ActiveState())))
	{
		m_ra3AppliedLocomotorTemplate = now;
		return;
	}
	Object *obj = getObject();
	if (!RA3ObjectExtension::weaponStatuses(obj))
		return;
	m_ra3AppliedLocomotorTemplate = now;
	if (was)
	{
		for (const AsciiString &s : was->getRA3ActiveStatus())
			RA3WeaponStatuses::set(obj, s.str(), FALSE);
		if (was->getRA3ActiveModelConditions().any())
			obj->clearModelConditionFlags(was->getRA3ActiveModelConditions());
		if (was->getRA3ActiveModelConditions().test(MODELCONDITION_FLYING) && getRA3JetAIUpdate() != nullptr)
			getRA3JetAIUpdate()->ra3LocomotorFlies(FALSE);
		if (seawingStatusNew && was->getRA3SmoothZ() && !now->getRA3SmoothZ())
		{
			RA3WeaponStatuses::set(obj, "SUBMERGED", FALSE);
			RA3WeaponStatuses::set(obj, "SURFACED", FALSE);
		}
	}
	for (const AsciiString &s : now->getRA3ActiveStatus())
		RA3WeaponStatuses::set(obj, s.str(), TRUE);
	if (now->getRA3ActiveModelConditions().any())
		obj->setModelConditionFlags(now->getRA3ActiveModelConditions());
	if (now->getRA3ActiveModelConditions().test(MODELCONDITION_FLYING) && getRA3JetAIUpdate() != nullptr)
		getRA3JetAIUpdate()->ra3LocomotorFlies(TRUE);
	if (seawingStatusNew && now->getRA3SmoothZ() && !swimsOn)
	{
		Real seaZ = 0.0f;
		const Coord3D *pos = obj->getPosition();
		if (TheTerrainLogic && pos && TheTerrainLogic->isUnderwater(pos->x, pos->y, &seaZ))
		{
			const Bool under = fabs(pos->z - (seaZ + now->getRA3WaterSurfaceOffset())) >= 0.1f;
			RA3FXListBehavior::playSeaFX(obj, under);
			RA3WeaponStatuses::set(obj, "SUBMERGED", under);
			RA3WeaponStatuses::set(obj, "SURFACED", !under);
		}
	}
	if (RA3Locomotor::ra3OverWater744On())
	{
		if (was && was->getRA3ActiveOverWater() && !now->getRA3ActiveOverWater())
			obj->clearModelConditionState(MODELCONDITION_OVER_WATER);
		if (now->getRA3ActiveOverWater())
			obj->setModelConditionState(MODELCONDITION_OVER_WATER);
	}
}

//-------------------------------------------------------------------------------------------------
/** (73AAE0, E1) the conditions are its object's own (+160): one that got its first locomotor as it was made has its look too. Ours are its drawable's, which comes
	* after that. CSE_RA3_BORN_LOCO_LOOK_OLD=1: lost (one made at sea did not look, nor sound, as on the water till it had been on land) */
void RA3AIUpdateInterface::showLocomotorState()
{
	const RA3LocomotorTemplate *now = m_ra3AppliedLocomotorTemplate;
	const char *statusOld = CSE_LOGIC_ENV("CSE_RA3_LOCOSTATUS_OLD");
	if (now == nullptr || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_BORN_LOCO_LOOK_OLD") ) || (statusOld != nullptr && statusOld[0] == '1'))
		return;
	if (now->getRA3ActiveModelConditions().any())
		getObject()->setModelConditionFlags(now->getRA3ActiveModelConditions());
	if (RA3Locomotor::ra3OverWater744On() && now->getRA3ActiveOverWater())
		getObject()->setModelConditionState(MODELCONDITION_OVER_WATER);
}

/// (7DCFD0, E1) with the status PAUSING nothing moves it but a turn where it stands, whatever its goal: neither a place it goes straight to nor its stop.
/// (On a path: RA3Push::beforeStep.) CSE_RA3_PAUSE_ANY_GOAL_OLD=1: on a path alone, as before
static Bool pausedWhereItIs(const Object *obj)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PAUSE_ANY_GOAL_OLD");
	static const Int pausing = RA3WeaponStatuses::statusIndex("PAUSING");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') &&
		pausing >= 0 && RA3WeaponStatuses::isOn(obj, pausing);
}

static Bool ra3MoverImmobileHolds(const Object *obj, Bool turning)
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MOVER_IMMOBILE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	static const Int immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
	static const Int allowRotate = RA3WeaponStatuses::statusIndex("IMMOBILE_ALLOW_ROTATE");
	Int held = 0;
	if (immobile >= 0 && RA3WeaponStatuses::isOn(obj, immobile))
		held = 51;
	else if (!turning && allowRotate >= 0 && RA3WeaponStatuses::isOn(obj, allowRotate))
	{
		const char *rotateOld = CSE_LOGIC_ENV("CSE_RA3_MOVER_IMMOBILE_ROTATE_OLD");
		if (!(rotateOld != nullptr && rotateOld[0] == '1'))
			held = 52;
	}
	if (held == 0)
		return FALSE;
	static const Bool log = getenv("CSE_RA3_MOVER_IMMOBILE_LOG") != nullptr && getenv("CSE_RA3_MOVER_IMMOBILE_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[moverimmobile] f%u %u %s: status %d, no move this frame\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (int)held);
	return TRUE;
}

static Bool ra3AimIsGone( const AICommandParmsStorage &kept );

UpdateSleepTime RA3AIUpdateInterface::doLocomotor()
{
	if (getObject()->isKindOf(KINDOF_IMMOBILE))
		return UPDATE_SLEEP_FOREVER;

	// (7D7BA0, 7A9870) thrown, or lying: nothing moves it but its physics
	if (RA3PhysicsBehavior::ra3NewUpdate())
		if (const RA3PhysicsBehavior *thrown = RA3PhysicsBehavior::of(getObject()))
			if (thrown->ra3MovesItself())
				return UPDATE_SLEEP_NONE;

	if (RA3LiftObjectUpdate::isCrashingAirborne(getObject()))
	{
		if (PhysicsBehavior *phys = getObject()->getPhysics())
		{
			phys->scrubVelocity2D(0.0f);
			phys->scrubVelocityZ(0.0f);
		}
		if (m_ra3Mover != nullptr)
			m_ra3Mover->ra3HoverStop();
		return UPDATE_SLEEP_NONE;
	}

	RA3Push::countBlocked(getObject());	// (7DCFD0's start)
	if (ra3MoverImmobileHolds(getObject(), m_locomotorGoalType == ANGLE))
	{
		if (m_locomotorGoalType == NONE && m_ra3Mover != nullptr && RA3Mover::h0ClearOn(getObject()) && !RA3Mover::h0ClearNowOn(getObject()))
			m_ra3Mover->ra3H0Drop();
		if (RA3Pathfinder::ra3Rules4Game() &&
		    !(CSE_LOGIC_ENV("CSE_RA3_STASIS_VEL_SCRUB_OLD") && CSE_LOGIC_ENV("CSE_RA3_STASIS_VEL_SCRUB_OLD")[0] == '1') &&
		    !RA3Mover::wingSpeedCarry(getObject()))
		{
			if (PhysicsBehavior *phys = getObject()->getPhysics())
				phys->scrubVelocity2D(0.0f);
			if (m_ra3Mover != nullptr && getObject()->isDisabledByType(DISABLED_HELD))
				m_ra3Mover->ra3HoverStop();
		}
		return UPDATE_SLEEP_NONE;
	}

	if (m_locomotorGoalType != ANGLE && m_locomotorGoalType != POSITION_ON_PATH && pausedWhereItIs(getObject()))
		return UPDATE_SLEEP_NONE;

	chooseGoodLocomotorFromCurrentSet();

	if (TheSteering && m_path && getObject()->getLayer() == LAYER_GROUND && !RA3Push::active(getObject()))
		TheSteering->registerUnit(getObject());

	if (m_path && isMoving() && getObject()->isKindOf(KINDOF_VEHICLE) && !getObject()->isKindOf(KINDOF_AIRCRAFT)
		&& isDoingGroundMovement() && ra3YieldOn() && (!ra3FootprintYieldOn() || !RA3Push::rules3Up(getObject())))
		ra3ForwardYield();

	if (m_isBlocked)
		++m_blockedFrames;
	else
		m_blockedFrames = 0;

	m_isBlocked = FALSE;

	Bool blocked = m_blockedFrames > 0;
	Bool requiresConstantCalling = TRUE;

	if (m_ra3CurLocomotor)
	{
		m_ra3CurLocomotor->setPhysicsOptions(getObject());

		if (isAiInDeadState() && !m_ra3CurLocomotor->getLocomotorWorksWhenDead() &&
			!(RA3Locomotor::ra3LocoDeadOn() && m_ra3CurLocomotor->getRA3LocomotorWorksWhenDead()))
		{
			// Dead and locomotor does not run when dead.
			if (RA3PhysicsBehavior *dead = RA3PhysicsBehavior::of(getObject()))
				dead->ra3WakeToFall();
		}
		else
		{
			switch (m_locomotorGoalType)
			{
				case POSITION_EXPLICIT:
					{
						if (RA3BridgeBuilderBehavior::buildsBridges() && RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3UnitLayerOld() &&
							RA3Mover::handles(getObject(), m_ra3CurLocomotor))
							RA3Pathfinder::get()->ra3DirectLayer(getObject());
						const Real speed = ra3SpeedWanted();
						// (7DCFD0's cases 2 and 4) straight there by the same step, the whole way in space left
						const Coord3D *at = getObject()->getPosition();
						const Real gx = at->x - m_locomotorGoalData.x, gy = at->y - m_locomotorGoalData.y, gz = at->z - m_locomotorGoalData.z;
						m_ra3CurLocomotor->locoUpdate_ra3Mover(getObject(), ra3MoverForHold(), speed,
							sqrtf(gx * gx + gy * gy + gz * gz) + getPathExtraDistance(), FALSE, &m_locomotorGoalData);
						m_doFinalPosition = FALSE;
						// (7DCFD0's case 2, E1) a path still in hand goes, its goal stays. CSE_RA3_DIRECT_DROPS_PATH_OLD=1: kept, as before
						if (m_path != nullptr && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_DIRECT_DROPS_PATH_OLD") ))
						{
							const Coord3D goal = m_locomotorGoalData;
							const Bool waits = m_waitingForPath;
							destroyPath();
							m_locomotorGoalType = POSITION_EXPLICIT;
							m_locomotorGoalData = goal;
							m_waitingForPath = waits;
						}
					}
					break;

				case POSITION_ON_PATH:
					{
						if (!getPath())
						{
							if (m_waitingForPath)
							{
								if (rollsOnWaiting())
									rollOnWaiting();
								return UPDATE_SLEEP_FOREVER;
							}
							DEBUG_CRASH(("must have a path here (RA3AIUpdateInterface::doLocomotor)"));
							break;
						}
						doRA3MoverStep(blocked);
						m_doFinalPosition = FALSE;
					}
					break;

				case ANGLE:
					{
						m_ra3CurLocomotor->locoUpdate_moveTowardsAngle(getObject(), m_locomotorGoalData.x);
						m_doFinalPosition = FALSE;
					}
					break;

				case NONE:
					{
						if (m_doFinalPosition)
						{
							Coord3D pos = *getObject()->getPosition();
							Bool onGround = !getObject()->isAboveTerrain() && getObject()->getLayer() == LAYER_GROUND;
							Real seaZ;
							if (onGround && m_ra3CurLocomotor->getSeaLevelZ(pos.x, pos.y, &seaZ))
								onGround = FALSE;
							Real dx = m_finalPosition.x - pos.x;
							Real dy = m_finalPosition.y - pos.y;
							Real dSqr = dx * dx + dy * dy;
							const Real DARN_CLOSE = 0.25f;
							if (dSqr < DARN_CLOSE)
							{
								m_doFinalPosition = FALSE;
								if (onGround)
									m_finalPosition.z = TheTerrainLogic->getGroundHeight(m_finalPosition.x, m_finalPosition.y);
								else
									m_finalPosition.z = pos.z;
								getObject()->setPosition(&m_finalPosition);
							}
							else
							{
								Real dist = sqrtf(dSqr);
								if (dist < 1) dist = 1;
								pos.x += 2 * PATHFIND_CELL_SIZE_F * dx / (dist * LOGICFRAMES_PER_SECOND);
								pos.y += 2 * PATHFIND_CELL_SIZE_F * dy / (dist * LOGICFRAMES_PER_SECOND);
								if (onGround)
									pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
								getObject()->setPosition(&pos);
							}
						}
						requiresConstantCalling = m_ra3CurLocomotor->locoUpdate_maintainCurrentPosition(getObject());
					}
					break;
			}
		}

		if (!blocked && m_blockedFrames > 1)
			m_blockedFrames = 1;

		if (!ra3AirborneAthOn())
			ra3AirborneTargetStep(getObject(), m_ra3CurLocomotor);

		m_curMaxBlockedSpeed = FAST_AS_POSSIBLE;
	}

	if (m_ra3CurLocomotor != nullptr &&
			m_locomotorGoalType == NONE &&
			m_doFinalPosition == FALSE &&
			m_isBlocked == FALSE &&
			requiresConstantCalling == FALSE)
	{
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

void RA3AIUpdateInterface::ra3AirborneTargetStep(Object *obj, RA3Locomotor *loco)
{
	const RA3LocomotorTemplate *ra3Tmpl = loco->getLocomotorTemplate();
	const Bool ra3Ath = ra3AirborneAthOn() && ra3Tmpl != nullptr && ra3Tmpl->hasRA3AirborneTargetingHeight();
	const Bool ra3WasAirborneTarget = obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET );	// (result-A package 3 E)
	// (73AEA0, 7E2A90, E1) over the bridge it is on; else over the water, or the ground where there is none.
	// CSE_RA3_AIRBORNE_SURFACE_OLD=1: always over the ground
	Real up;
	if (!RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_SURFACE_OLD") ))
		up = obj->getHeightAboveTerrain();
	else if (obj->getLayer() > LAYER_GROUND)
	{
		const Coord3D *at = obj->getPosition();
		up = at->z - TheTerrainLogic->getLayerHeight( at->x, at->y, obj->getLayer() );
	}
	else
		up = obj->getHeightAboveTerrainOrWater();
	Bool ra3Above;
	if (ra3Ath)
		ra3Above = ra3Tmpl->getRA3AirborneTargetingHeight() < 10000 &&
		           up > (Real)ra3Tmpl->getRA3AirborneTargetingHeight();
	else
		ra3Above = up > loco->getAirborneTargetingHeight();
	// After our movement for the frame, update our AirborneTarget flag.
	if( ra3Above )
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
	else
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
	// CustomSageEngine (rules 4, result-A package 3 E; R40A-11: clear21.c 73AEA0, E1) as the bit changes, the armor flag AIRBORNE with it
	// (the body's vt+92 / +96): the AIRBORNE armor sets of the Jet Tengu, the Sea-Wing and the VX while they are lifted or
	// between their states. CSE_RA3_AIRBORNE_ARMOR_OLD=1: not, as before
	if ( ra3WasAirborneTarget != obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) )
	{
		loco->ra3PlayTransitionFX( obj );	// (73AEA0's end)
		// (merge 12-14) the weapon status only without a game info (the tutorials, the scripted single player maps): in a skirmish, a
		// network game or their replays as before (the frozen rules 3); in rules 4 skirmishes enabled unless CSE_RA3_SEAWING_WEAPON_STATUS_OLD=1
		const Bool seawingStatusOld = CSE_LOGIC_ENV("CSE_RA3_SEAWING_WEAPON_STATUS_OLD") && CSE_LOGIC_ENV("CSE_RA3_SEAWING_WEAPON_STATUS_OLD")[0] == '1';
		if ( TheGameInfo == nullptr || (RA3Pathfinder::ra3Rules4Game() && !seawingStatusOld) )
			RA3WeaponStatuses::setByEngine( obj, "AIRBORNE_TARGET", !ra3WasAirborneTarget );
		if ( RA3Pathfinder::ra3Rules4Game() &&
		     !( CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_ARMOR_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_ARMOR_OLD")[0] == '1' ) )
		{
			RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_AIRBORNE, ra3WasAirborneTarget ? FALSE : TRUE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, LC-3; r42_result_C one-Q1-3, E2 + E1) the aim states' locomotor set: 7EE570 / 7EE650 (the enter of
	91 / 92, the garrison's 10, the helicopters' 91: RA3AimFireState) keep the set the AI has (+0x20) and take 12 ATTACKING
	(7A9750); it fails where the object has none or LC-2 forbids it (the flying Sky-Wing): none kept. 7EE5B0 (their exit)
	gives the kept one back. Rules 4 and CSE_RA3_ATTACKSET_AIM_OLD unset; else none kept, and updateAttackingLocomotorSet
	takes ATTACKING while it attacks, as before */
Int RA3AIUpdateInterface::ra3AimEnterSet()
{
	if (!ra3AttackSetAimOn() || !getRA3AIUpdateModuleData()->findRA3LocomotorSetVector(LOCOMOTORSET_ATTACKING))
		return (Int)LOCOMOTORSET_INVALID;
	Int kept = (Int)m_curLocomotorSet;
	if (!chooseLocomotorSet(LOCOMOTORSET_ATTACKING))
		kept = (Int)LOCOMOTORSET_INVALID;
	return kept;
}

void RA3AIUpdateInterface::ra3AimExitSet(Int kept)
{
	if (kept == (Int)LOCOMOTORSET_INVALID)
		return;
	// (7A9750 takes the number as it is: set 1 was in use only with the upgrade, AI+1083, which nothing takes away, and 0 is 1 with it: the same)
	const LocomotorSetType back = (LocomotorSetType)kept;
	chooseLocomotorSet(back == LOCOMOTORSET_NORMAL_UPGRADED ? LOCOMOTORSET_NORMAL : back);
}


//-------------------------------------------------------------------------------------------------
//=============================================================================
/// 796890 (E1): all that set can go on now, the forbidden ones left out
Bool RA3AIUpdateInterface::ra3SurfacesOfSet(LocomotorSetType set, LocomotorSurfaceTypeMask &surfaces, UnsignedInt &ra3Surfaces) const
{
	surfaces = NO_SURFACES;
	ra3Surfaces = 0;
	const RA3LocomotorSetTemplateVector *templates = getRA3AIUpdateModuleData()->findRA3LocomotorSetVector(set);
	if (templates == nullptr)
		return FALSE;
	Bool any = FALSE;
	for (const RA3LocomotorSetTemplateEntry &entry : *templates)
		if (entry.m_template != nullptr && !(ra3LocoForbidOn() && ra3LocomotorForbidden( getObject(), entry.m_template )))
		{
			surfaces |= entry.m_template->getSurfaceMask();
			ra3Surfaces |= entry.m_template->getRA3Surfaces();
			any = TRUE;
		}
	return any;
}

/** 7A8350 (E1): could it move here with that set: 796890 makes it (no such set, or all of it forbidden now: no), 70CFF0 looks for one of it for
	the ground under it. CSE_RA3_SET_WORKS_OLD=1: yes when there is no such set or it flies, and what is forbidden counts */
/// (802610, E1: 7A9750 at once) the set for the way out of a factory (17) is taken wherever it is: with none fit the first that goes on the ground
/// is used (73ABC0). CSE_RA3_EXIT_SET_ASKED_OLD=1: only where one of it can go. A toggle's set is still asked for: not found in the original
Bool RA3AIUpdateInterface::ra3LocomotorSetWorksHere(LocomotorSetType set) const
{
	const char *askedOld = CSE_LOGIC_ENV("CSE_RA3_EXIT_SET_ASKED_OLD");
	if (set == LOCOMOTORSET_EXITING_PRODUCTION && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !(askedOld != nullptr && askedOld[0] == '1'))
		return TRUE;
	const RA3LocomotorSetTemplateVector *templates = getRA3AIUpdateModuleData()->findRA3LocomotorSetVector(set);
	if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SET_WORKS_OLD") ))
	{
		if (templates == nullptr)
			return FALSE;
		const Coord3D *at = getObject()->getPosition();
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( at );
		for (const RA3LocomotorSetTemplateEntry &entry : *templates)
			if (entry.m_template != nullptr && !(ra3LocoForbidOn() && ra3LocomotorForbidden( getObject(), entry.m_template )) &&
				RA3Pathfinder::get()->ra3LocomotorTemplateWorksAt( layer, entry.m_template, at ))
				return TRUE;
		return FALSE;
	}
	if (!templates || templates->empty())
		return TRUE;
	const Coord3D *pos = getObject()->getPosition();
	if (RA3Locomotor::ra3LocoXsdOn(getObject()) && TheAI != nullptr && TheAI->pathfinder() != nullptr)
	{
		for (const RA3LocomotorSetTemplateEntry &entry : *templates)
		{
			const RA3LocomotorTemplate *t = entry.m_template;
			if (t == nullptr)
				continue;
			if ((t->getSurfaceMask() & LOCOMOTORSURFACE_AIR) != 0)
				return TRUE;
			if (t->getRA3Surfaces() != 0)
			{
				if (RA3Pathfinder::get()->ra3LocomotorTemplateWorksAt(getObject()->getLayer(), t, pos))
					return TRUE;
			}
			else
			{
				const Bool water = TheTerrainLogic->isUnderwater(pos->x, pos->y);
				if (t->getSurfaceMask() & (water ? LOCOMOTORSURFACE_WATER : LOCOMOTORSURFACE_GROUND))
					return TRUE;
			}
		}
		return FALSE;
	}
	const Bool water = TheTerrainLogic->isUnderwater(pos->x, pos->y);
	for (const RA3LocomotorSetTemplateEntry &entry : *templates)
	{
		if (!entry.m_template)
			continue;
		const LocomotorSurfaceTypeMask surfaces = entry.m_template->getSurfaceMask();
		if ((surfaces & LOCOMOTORSURFACE_AIR) || (surfaces & (water ? LOCOMOTORSURFACE_WATER : LOCOMOTORSURFACE_GROUND)))
			return TRUE;
	}
	return FALSE;
}


//-------------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(RA3AIUpdateInterface_update)
// CustomSageEngine (new pathfinding survey) CSE_PATH_STUCKLOG=<seconds>: a unit moving on the ground along a path whose end is
// more than 20 away, that has not moved 15 from where it was in that long, is printed once ("[stuck]"); when it moves
// on, gets a new path or none, "[unstuck]" with how long. Only prints: nothing here goes into the game's state.
struct SurveyStuckRec { Coord3D end; Coord3D anchor; UnsignedInt bestFrame; Bool printed; };
static std::map<ObjectID, SurveyStuckRec> s_surveyStuck;
static void surveyStuck(const Object *obj, Path *path, Bool blocked, Bool retry, Int state, const Coord3D *requested,
	Int secs)
{
	const ObjectID id = obj->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	auto it = s_surveyStuck.find(id);
	auto release = [&](const char *why)
	{
		if (it != s_surveyStuck.end() && it->second.printed)
			fprintf(stderr, "[unstuck] f%u %u %s after %.1f s: %s\n", now, (unsigned)id, obj->getTemplate()->getName().str(),
				(now - it->second.bestFrame) / (double)LOGICFRAMES_PER_SECOND, why);
	};
	if (path == nullptr || path->getLastNode() == nullptr || obj->isEffectivelyDead() || obj->isContained()
		|| obj->isAirborneTarget())
	{
		release("no path");
		if (it != s_surveyStuck.end())
			s_surveyStuck.erase(it);
		return;
	}
	const Coord3D *end = path->getLastNode()->getPosition();
	const Coord3D *pos = obj->getPosition();
	const double dx = end->x - pos->x, dy = end->y - pos->y;
	const Real d = (Real)sqrt(dx * dx + dy * dy);
	if (it == s_surveyStuck.end() || fabs(it->second.end.x - end->x) + fabs(it->second.end.y - end->y) > 20.0f)
	{
		release("new path");
		SurveyStuckRec r = { *end, *pos, now, FALSE };
		s_surveyStuck[id] = r;
		return;
	}
	SurveyStuckRec &r = it->second;
	const double ax = pos->x - r.anchor.x, ay = pos->y - r.anchor.y;
	if (ax * ax + ay * ay > 15.0 * 15.0 || d <= 20.0f)
	{
		release("moving again");
		r.anchor = *pos;
		r.bestFrame = now;
		r.printed = FALSE;
		return;
	}
	if (!r.printed && now - r.bestFrame > (UnsignedInt)(secs * LOGICFRAMES_PER_SECOND))
	{
		const double rx = requested->x - pos->x, ry = requested->y - pos->y;
		fprintf(stderr, "[stuck] f%u %u %s player %d pos %.0f %.0f end %.0f %.0f dist %.0f asked %.0f blocked %d retry %d state %d\n",
			now, (unsigned)id, obj->getTemplate()->getName().str(),
			obj->getControllingPlayer() ? obj->getControllingPlayer()->getPlayerIndex() : -1, pos->x, pos->y, end->x, end->y,
			d, sqrt(rx * rx + ry * ry), blocked ? 1 : 0, retry ? 1 : 0, state);
		// CSE_PATH_STUCKDUMP=1: the grid round it (48 x 48 cells: . clear, ~ water, ^ cliff, r rubble, # structure,
		// x impassable, m a unit moving, u a unit standing, g a unit's goal; @ this unit) and its path's nodes
		static const Bool s_dump = getenv("CSE_PATH_STUCKDUMP") && getenv("CSE_PATH_STUCKDUMP")[0] == '1';
		if (s_dump && TheAI != nullptr && TheAI->pathfinder() != nullptr)
		{
			const Int cx = REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE_F), cy = REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE_F);
			const Int half = 24;
			fprintf(stderr, "[stuckgrid] %u x0 %d y0 %d w %d h %d\n", (unsigned)id, cx - half, cy - half, 2 * half, 2 * half);
			for (Int y = cy + half - 1; y >= cy - half; --y)
			{
				char row[2 * 24 + 1];
				for (Int x = cx - half; x < cx + half; ++x)
				{
					const PathfindCell *c = TheAI->pathfinder()->getCell(LAYER_GROUND, x, y);
					char ch = ' ';
					const RA3Pathfinder *cells = RA3Pathfinder::get();
					if (c == nullptr && cells != nullptr && !cells->ra3Map10() && x >= 0 && y >= 0)
					{
						const RA3PathGrid::RA3Cell *on = cells->ra3Cell(x / 2, y / 2);
						static const char types20[] = ".~^r#xx~?##";
						ch = on == nullptr ? ' ' : on->type <= 10 ? types20[on->type] : '?';
						if (ch == '.' && cells->firstClaim(1, x / 2, y / 2, RA3PathGrid::CLAIM_POS) != nullptr) ch = 'u';
						else if (ch == '.' && cells->firstClaim(1, x / 2, y / 2, RA3PathGrid::CLAIM_GOAL) != nullptr) ch = 'g';
					}
					if (c != nullptr)
					{
						static const char types[] = ".~^r#xx";
						const Int t = (Int)c->getType();
						ch = t >= 0 && t < 7 ? types[t] : '?';
						if (ch == '.')
						{
							const Int f = (Int)c->getFlags();
							if (f == PathfindCell::UNIT_PRESENT_FIXED) ch = 'u';
							else if (f == PathfindCell::UNIT_PRESENT_MOVING || f == PathfindCell::UNIT_GOAL_OTHER_MOVING) ch = 'm';
							else if (f == PathfindCell::UNIT_GOAL) ch = 'g';
						}
					}
					if (x == cx && y == cy)
						ch = '@';
					row[x - (cx - half)] = ch;
				}
				row[2 * half] = 0;
				fprintf(stderr, "[stuckgrid] %u %s\n", (unsigned)id, row);
			}
			fprintf(stderr, "[stuckpath] %u", (unsigned)id);
			for (PathNode *n = path->getFirstNode(); n != nullptr; n = n->getNext())
				fprintf(stderr, " %.0f,%.0f", n->getPosition()->x, n->getPosition()->y);
			fprintf(stderr, "\n");
		}
		r.printed = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E201 12-07, 8b-2 ENGAGED_MC: R47A-21 7215B0, E2 + XSD) a Red Alert 3 game of rules 4, CSE_RA3_ENGAGED_MC_OLD not 1
Bool RA3AIUpdateInterface::ra3EngagedMcOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENGAGED_MC_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E228 12-11, the third cycle's L3 ENGAGED_GOALDIST: R49-25 (1), r49_result_C 2 (1); 7215B0 7216C1-7216ED, E1 + E2)
/// CSE_RA3_ENGAGED_GOALDIST_OLD=1: ENGAGED renewed by distance as before (ATTACKING within 150 of its victim)
static Bool ra3EngagedGoalDistOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENGAGED_GOALDIST_OLD");
	return old != nullptr && old[0] == '1';
}

/// CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 ENGAGED_SLEEP: R51-50 = R51D-24, r51_result_D 13-2; E228-D3: EngagedStateTimeout is
/// the module data's +0x104 as a 32-bit integer (4B0D88 / 4B0D9B), logic frames (the XSD, default 30), E2; 7215B0 returns, its timer not
/// over, min(the frames left, trunc((T >> 1) x G) + 1) = 16 for 30, and 7D9F10 sleeps the smaller of it and the machine's sleep
/// (7DA13F-7DA148), E2) under ENGAGED_MC: the AI awake at least every (30 >> 1) + 1 = 16 frames while ENGAGED's timer runs (G
/// is 1 at the speed 100, the result 16 as read). CSE_RA3_ENGAGED_SLEEP_OLD=1: asleep to its timer's end, as before
/// (E265 12-16, a comment; R52B-24, r52_result_B-cont 10, E2: G is GameLogic +0x1BC = max(1, 100 / the game speed's percent), 1 at
/// the speed 100 every game of ours has; the end frame itself is not multiplied: E251-D4 final. A game speed option would bring G)
static Bool ra3EngagedSleepOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENGAGED_SLEEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

namespace RA3FireRound { void heldRequest( Object *obj, Object *victim, const Coord3D *pos ); void fireNow( Object *obj, Object *victim, const Coord3D *pos ); }	// (E252 12-14, KNOCK_AI_FREEZE; E274 KNOCK_AI_WAKE: RA3FsmTable.cpp)

//-------------------------------------------------------------------------------------------------
/** 7215B0 (E1, E2): the look ENGAGED (67). Off: on when it has USING_WEAPON_A, _B or _C or the status IS_ENGAGED (147), till now + EngagedStateTimeout. On:
	till then again while it has one of those, or while it is ATTACKING (64) and what is left of its way to its locomotor's goal is MORE than
	MaxDistanceForEngaged (the original's error, by the field's name, kept: one after a far target keeps it, one that stands and fires does not);
	else off once its time is up. Both are the defaults of GameObject, +0x104 and +0x100: no object of either game names them. What is left of its way
	is 70D500's: on a path 200 without one; for a CloseEnoughDist3D locomotor and a projectile straight to the path's last node, with none to the
	machine's goal; else along the path, or straight if that is more or the way is under 20 (for an aircraft if it is less); to a place straight; else 0
	(getLocomotorDistanceToGoal). While its time runs the AI looks again in (EngagedStateTimeout >> 1) x G + 1 frames at most, G 1 at the speed a
	game has. CSE_RA3_ENGAGED_MC_OLD=1: none of this; CSE_RA3_ENGAGED_GOALDIST_OLD=1: within 150 of its victim */
void RA3AIUpdateInterface::ra3EngagedStep( UpdateSleepTime &subMachineSleep )
{
	if (ra3EngagedMcOn() && getObject()->getDrawable() != nullptr)
	{
		static const Int engagedStatus = RA3WeaponStatuses::statusIndex("IS_ENGAGED");
		static const UnsignedInt ENGAGED_TIMEOUT = 30;
		static const Real ENGAGED_DISTANCE = 150.0f;
		Object *me = getObject();
		const UnsignedInt nowEg = TheGameLogic->getFrame();
		const ModelConditionFlags &mc = me->getDrawable()->getModelConditionFlags();
		const Bool usingWeapon = mc.test(MODELCONDITION_USING_WEAPON_A) || mc.test(MODELCONDITION_USING_WEAPON_B) ||
			mc.test(MODELCONDITION_USING_WEAPON_C) || (engagedStatus >= 0 && RA3WeaponStatuses::isOn(me, engagedStatus));
		static const Bool egLog = getenv("CSE_RA3_WEAPON_MC_LOG") != nullptr && getenv("CSE_RA3_WEAPON_MC_LOG")[0] == '1';
		// (rules 4, E228 12-11, L3 ENGAGED_GOALDIST) 70D500: the AI's way left to its locomotor goal (above)
		auto ra3GoalDistance = [this, me]() -> Real
		{
			switch (m_locomotorGoalType)
			{
				case POSITION_ON_PATH:
					return getPath() != nullptr ? getLocomotorDistanceToGoal() : 200.0f;
				case POSITION_EXPLICIT:
				{
					const Coord3D *p = me->getPosition();
					const Real dx = m_locomotorGoalData.x - p->x, dy = m_locomotorGoalData.y - p->y, dz = m_locomotorGoalData.z - p->z;
					return sqrtf(dx * dx + dy * dy + dz * dz);
				}
				default:
					return 0.0f;
			}
		};
		Real ra3GoalDist = 0.0f;	// (E228) its value when looked at (the log's)
		if (!mc.test(MODELCONDITION_ENGAGED))
		{
			if (usingWeapon)
			{
				me->setModelConditionState(MODELCONDITION_ENGAGED);
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
				if (egLog)
					fprintf(stderr, "[wmc] f%u %u %s ENGAGED on\n", nowEg, (unsigned)me->getID(), me->getTemplate()->getName().str());
			}
		}
		else
		{
			const Object *victim = getCurrentVictim();
			if (usingWeapon)
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
			else if (!ra3EngagedGoalDistOld() && mc.test(MODELCONDITION_ATTACKING) && (ra3GoalDist = ra3GoalDistance()) > ENGAGED_DISTANCE)
			{
				// (E228 12-11, L3 ENGAGED_GOALDIST) ATTACKING, its goal more than 150 away (7216C1-7216ED)
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
				if (egLog)
					fprintf(stderr, "[wmc] f%u %u %s ENGAGED kept: goal %.1f\n", nowEg, (unsigned)me->getID(), me->getTemplate()->getName().str(),
						(double)ra3GoalDist);
			}
			else if (ra3EngagedGoalDistOld() && mc.test(MODELCONDITION_ATTACKING) && victim != nullptr &&
					 ThePartitionManager->getDistanceSquared(me, victim, FROM_CENTER_2D) < ENGAGED_DISTANCE * ENGAGED_DISTANCE)
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
			else if (m_ra3EngagedUntil <= nowEg)
			{
				me->clearModelConditionState(MODELCONDITION_ENGAGED);
				m_ra3EngagedUntil = 0;
				if (egLog)
					fprintf(stderr, "[wmc] f%u %u %s ENGAGED off\n", nowEg, (unsigned)me->getID(), me->getTemplate()->getName().str());
			}
		}
		if (m_ra3EngagedUntil > nowEg)
		{
			UnsignedInt left = m_ra3EngagedUntil - nowEg;
			// CustomSageEngine (rules 4, E251 12-14, ENGAGED_SLEEP: R51-50, 7215B0 / 7D9F10, E2) at most (EngagedStateTimeout >> 1) + 1 (ra3EngagedSleepOn)
			if (ra3EngagedSleepOn() && left > (ENGAGED_TIMEOUT >> 1) + 1)
				left = (ENGAGED_TIMEOUT >> 1) + 1;
			if (left < (UnsignedInt)subMachineSleep)
				subMachineSleep = UPDATE_SLEEP(left);
		}
	}
}

static Bool thinksInFlight();

static Bool ra3KnockWakeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_KNOCK_AI_WAKE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3AIUpdateInterface::ra3KnockWake()
{
	if (ra3KnockWakeOn())
		wakeUpNow();
}

UpdateSleepTime RA3AIUpdateInterface::update()
{
	// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE; 722700 / 7AF220) not its object's AI (the Sea-wing's other module): asleep, its machine
	// as it is. An object with one AI module: never
	if (getObject()->getAI() != this && getObject()->getAI() != nullptr)
		return UPDATE_SLEEP_FOREVER;
	// (7D9F10, 7A9870; E1) the order of the whole. CSE_RA3_AFTER_MOVE_OLD=1: as it was, in each place below
	const Bool afterMove = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_AFTER_MOVE_OLD") );
	// one a script has put to sleep (AI+600): whatever has woken it, it does nothing and looks again in half a second
	if (afterMove && m_ra3Asleep)
		return UPDATE_SLEEP( 7 );
	const RA3ObjectExtension::AIUpdateScope updating( getObject() );	// (7D9F10: status 75)
	RA3OreMinerBehavior *ra3Miner = RA3OreMinerBehavior::of(getObject());
	if (ra3Miner != nullptr)
	{
		ra3Miner->preAIUpdate(this);
		ra3Miner->tickLegacyMachine(this);
	}
	//DEBUG_LOG(("AIUpdateInterface frame %d: %08lx",TheGameLogic->getFrame(),getObject()));
	{
		static const Int s_stuckSecs = getenv("CSE_PATH_STUCKLOG") ? atoi(getenv("CSE_PATH_STUCKLOG")) : 0;
		if (s_stuckSecs > 0)
			surveyStuck(getObject(), getPath(), m_isBlockedAndStuck, m_retryPath, (Int)getCurrentStateID(),
				&m_requestedDestination, s_stuckSecs);
	}

	USE_PERF_TIMER(RA3AIUpdateInterface_update)
	UnitTrace::AIScope unitTraceScope(this, getObject());	// CustomSageEngine (T1): the unit trace, after this update

	m_isInUpdate = TRUE;
	const Drawable *shown = getObject()->getDrawable();
	m_ra3ConditionsBefore = shown != nullptr ? shown->getModelConditionFlags() : ModelConditionFlags();

	m_completedWaypoint = nullptr; // Reset so state machine update can set it if we just completed the path.

	// assume we can sleep forever, unless the state machine (or turret, etc) demand otherwise
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;

	// CustomSageEngine (S3-2, IDA round 11 sec. 11.9): Red Alert 3's AI update runs the turrets first, then the order chain, the
	// pending command, the order chain again, the machine and the move (Generals': the machine first, the turrets after
	// it). So a target the machine gives the turret this frame is aimed at from the next. CSE_RA3_FSM_TURRET_OLD=1: as
	// Generals
	Object *self = getObject();
	auto turretsMayAct = [this, self]()
	{
		if (self->isEffectivelyDead())
			return false;
		if (rauTurretArcForceOn() && getRA3AIUpdateModuleData()->m_ra3HasWeaponSetActiveSpec)
			return ra3WeaponSetAllowsDisabled() == TRUE;
		return !self->isDisabledByType( DISABLED_PARALYZED ) &&
			!self->isDisabledByType( DISABLED_UNMANNED ) && !self->isDisabledByType( DISABLED_EMP ) &&
			!self->isDisabledByType( DISABLED_SUBDUED ) && !self->isDisabledByType( DISABLED_HACKED );
	};
	auto updateTurrets = [this, &subMachineSleep]()
	{
		for (int i = 0; i < MAX_TURRETS; ++i)
		{
			if (m_turretAI[i])
			{
				UpdateSleepTime tmp = m_turretAI[i]->updateTurretAI();
				if (tmp < subMachineSleep)
					subMachineSleep = tmp;
			}
		}
	};
	// CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md; CSE_RA3_FIRE_ROUND_OLD) nothing fires in this update:
	// what would is noted (below) and run in GameLogic's round after phase 2 (ra3RunFireRound), from where this frame's move put it
	// (r48_result_A 1, E1 + E2: 7D9F10 has no firing; R48T-1, E3: every shot after every AI update)
	const Bool ra3FireOn = ra3FireRoundOn(self);
	if (ra3FireOn)
		ra3FireRoundClear();
	// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18 742510 -> 7136A0 / 7BDF60, E1 + E2; R47T3-11, E3) without the fire round
	// (CSE_RA3_FIRE_ROUND_OLD=1) the owner's weapons whose shot's Fire is over enter their next state here, before anything fires (the
	// turrets, the machine), not while disabled by more than HELD (the weapon set's mask 0x8). With the round: its first step
	if (!ra3FireOn && RA3Weapon::ra3EnterPending(self) != 0 && TheGameLogic->getFrame() >= RA3Weapon::ra3EnterPending(self) &&
		ra3WeaponSetAllowsDisabled())
		RA3Weapon::ra3EnterStep(self);
	// CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a PREFIRE_ABORT / LOS-10-1 (b): 6F9100, the PreFire's own update in 7AD200 before
	// 759DF0, E1 + E2) without the fire round (CSE_RA3_FIRE_ROUND_OLD=1) the weapon step here, before anything fires (that switch's way: before the
	// move; with the round: its start, ra3RunFireRound). Both switches =1: nothing
	if (!ra3FireOn)
		RA3Weapon::ra3PreFireStep(self);
	const Bool turretsFirstOld = CSE_LOGIC_ENV("CSE_RA3_FSM_TURRET_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_FSM_TURRET_OLD")[0] == '1';
	const Bool turretsFirst = !turretsFirstOld && CustomSageRules::ruleSetOf(self) == CustomSageRules::RULESET_RA3;
	// (FIRE_ROUND; SM-15, r34 E / r48_result_A 1: 7AD3C0 runs the turret's AI 838150 in the weapon set, after every move) in the round
	if (ra3FireOn)
		m_ra3FireTurrets = turretsFirst && turretsMayAct();
	else
	if (turretsFirst && turretsMayAct())
		updateTurrets();

	// CustomSageEngine (rules 4, M3 commit C; IDA round 19 A correction 6, E1: aiupd.c 391-392) 7D9F10 clears AI+0x1A9 and culls
	// the ignore table (7560C0) first, before the order queue (419), the stored command (421-440) and the machine (443):
	// RA3Push::aiUpdateBefore; the countdowns after the move (RA3Push::aiUpdateAfter, after doLocomotor below).
	// CSE_RA3_AIUPD_ORDER_OLD=1: all of it just before the machine, as before
	const Bool ra3PushOn = RA3Push::active(getObject());
	const Bool ra3PushOrderOld = RA3Push::aiUpdateOrderOld();
	if (!afterMove && ra3PushOn && !ra3PushOrderOld)
		RA3Push::aiUpdateBefore(getObject());

	// CustomSageEngine (S3-1): Red Alert 3's order chain: a head order done gives way to the next, before and after the machine
	// (GameLogic/RA3OrderChain.h)
	if (!afterMove)
		RA3OrderChain::beforeAIUpdate(getObject(), this);

	// CustomSageEngine (IDA round 13, 13.5): the pending command: the stored one given back by an ability done.
	// (rules 4, M3 commit C; IDA round 19 A, E1: 7D9F10 aiupd.c 421-440, 6D3AD0 aiupd.c 996-1016) With the push part on it
	// is given back only when the unit has no path (AI+336: its mover's), or no locomotor goal (AI+548: m_locomotorGoalType
	// NONE), or the node after its path's cursor (the cursor's own at the end) is an ordinary one (+32 0x7FFFFFFF:
	// RA3_NODE_NORMAL), and it has neither status 77 IGNORE_AI_COMMAND nor 93 IS_LEAVING_FACTORY (Object+136 0x2000 /
	// 0x20000000); else it waits, looked at again each AI update (kept awake). Not mapped: Object+620's 0x100 (which of
	// ours is not known: taken as clear), the status 111 held round the command (74AD30 / 74AD80), AI+1188 = -1 and
	// AI+1284 = 0 after it. Rules 2 and 3, and CSE_RA3_STORED_GATE_OLD=1: at the next AI update whatever (68137d814)
	// (rules 4, E199 12-07, 8d; R48A-15 / R48A-17, E2: Object+620 is the disabled word, its 0x100 TEMPORARILY_BUSY = our frozen time,
	// ra3FrozenNow, looked at above; a command kept while disabled otherwise (aiDoCommand's ra3DisabledKeeps) needs no test here: this
	// update does not run while those types are on)
	auto ra3StoredWaits = [this]() -> Bool
	{
		if (ra3HoldsKeptOrder())
			return TRUE;
		const Bool gateOld = CSE_LOGIC_ENV("CSE_RA3_STORED_GATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_STORED_GATE_OLD")[0] == '1';
		Object *me = getObject();
		// CustomSageEngine (rules 4, F-21c) the one slot may hold a command kept while 77 / 93 / frozen: it waits for them whatever the
		// push part (given back at once it would only be kept again)
		if (ra3OneSlotOn() && (gateOld || !RA3Push::active(me)))
		{
			static const Int ignoreAI1 = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
			static const Int leaving1 = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
			return (ignoreAI1 >= 0 && RA3WeaponStatuses::isOn(me, ignoreAI1)) || (leaving1 >= 0 && RA3WeaponStatuses::isOn(me, leaving1)) ||
				ra3FrozenNow();
		}
		if (gateOld || !RA3Push::active(me))
			return FALSE;
		static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		if ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(me, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(me, leaving)) ||
		    ra3FrozenNow())	// (the BUSY package, B2)
			return TRUE;
		return ra3NextNodeSpecial();
	};
	// CustomSageEngine (rules 4, the BUSY package B1 / B2; 78E560 clears status 77, its time at Object+0x468, once the frame is past it: ">", E2) the busy time's end: IGNORE_AI_COMMAND off when the busy time put it on; the frozen time's end;
	// both over: the command kept meanwhile runs (ra3GiveKeptCommand: given back below, or later while 77 / 93 is on)
	// CustomSageEngine (rules 4, result-A package 2 A; R40A-2 / R41B-1, E1 + E2: 7BDF60 / 742590) a HoldDuringReload weapon's reload:
	// its frozen time begins once its shot's Fire is over (ra3StartFreezeFrom), and status 15 IS_RELOADING_WEAPON goes off at
	// the reload's end
	if (m_ra3FreezeAtFrom != 0 || m_ra3Reloading15Until != 0)
	{
		const UnsignedInt ra3Now = TheGameLogic->getFrame();
		if (m_ra3FreezeAtFrom != 0 && ra3Now >= m_ra3FreezeAtFrom)
		{
			const UnsignedInt ra3Until = m_ra3FreezeAtUntil;
			m_ra3FreezeAtFrom = 0;
			m_ra3FreezeAtUntil = 0;
			ra3StartFreezeFrom(ra3Now, ra3Until);
			m_ra3ReloadHeldAt = ra3Now;		// (7BDF60: its weapon set still runs in this frame, and begins it)
		}
		if (m_ra3Reloading15Until != 0 && ra3Now >= m_ra3Reloading15Until)
		{
			m_ra3Reloading15Until = 0;
			RA3WeaponStatuses::set(getObject(), "IS_RELOADING_WEAPON", FALSE);
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	Bool ra3ClipCheckAfter = FALSE;	// (rules 4, E103 AP2-4: below, and after the machine)
	if (m_ra3BusyUntil != 0 || m_ra3FreezeUntil != 0)
	{
		const UnsignedInt ra3Now = TheGameLogic->getFrame();
		Bool ra3Ended = FALSE;
		// (S-A1 v3, B1; R34-01 (b), E1+E2: 78E560 at segment 1's end clears 77 once the frame is past the deadline, strictly,
		// whoever put 77 on; t33cE (E3): the Yari 1021 told at cf2207, unpacked 7, busy 45 from the trigger, the command kept
		// meanwhile run at 2207 + 7 + 45 + 1 = 2260)
		// CustomSageEngine (rules 4, E103 11-30, the ability leftovers package AP2-4; R42A-11: 742510, WeaponFireState's update, reacq34.c,
		// E1: once now >= its start + its FiringDuration the Fire is over and a FORCE_EMPTY_ENTIRE_CLIP weapon's 77 off, on the
		// deadline's frame, not after it as 78E560's) a busy time that is such a shot's (ra3NoteClipBusy: no later deadline on)
		// ends on its deadline's frame. Not here when the weapon may fire again on it (742510 -> 3 WeaponCoolDownState, 0 frames
		// -> the Fire again inside the weapon's own machine while the weapon is asked to fire, +96, 6DC1F0 / 7136A0, E1: 77 off
		// and on again before a command is looked at; ours: ra3ClipFiresOn): after the machine, if no shot came (below).
		// CSE_RA3_CLIP77_END_OLD=1: after the deadline, as before
		const Bool ra3ClipDue = m_ra3BusyClipUntil != 0 && m_ra3BusyClipUntil == m_ra3BusyUntil && ra3Now >= m_ra3BusyUntil;
		ra3ClipCheckAfter = ra3ClipDue && ra3ClipFiresOn();
		// CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND; CSE_RA3_FIRE_ROUND_CLIPBACK_OLD; the coordinator 12-07) a clip's deadline with no shot to
		// come (742510 in the weapon set, phase 2, E1: 77 off there, after this AI update; the kept command at the next one, 7DA034): not
		// here, in the round (ra3RunFireRound's step 4), the command a frame later. CLIPBACK_OLD=1: here, as before
		if (ra3FireOn && ra3ClipDue && !ra3ClipCheckAfter && !(ra3Now > m_ra3BusyUntil) &&
			!(CSE_LOGIC_ENV("CSE_RA3_FIRE_ROUND_CLIPBACK_OLD") && CSE_LOGIC_ENV("CSE_RA3_FIRE_ROUND_CLIPBACK_OLD")[0] == '1'))
			m_ra3ClipCheckDue = TRUE;
		else
		if (m_ra3BusyUntil != 0 && (ra3Now > m_ra3BusyUntil || (ra3ClipDue && !ra3ClipCheckAfter)))
		{
			m_ra3BusyUntil = 0;
			m_ra3BusyOwnsIgnore = FALSE;
			m_ra3BusyClipUntil = 0;	// (rules 4, E103 AP2-4)
			RA3SpecialAbilityUpdate::setNamedStatus(getObject(), "IGNORE_AI_COMMAND", FALSE);
			ra3Ended = TRUE;
		}
		if (m_ra3FreezeUntil != 0 && ra3Now >= m_ra3FreezeUntil)
		{
			m_ra3FreezeUntil = 0;
			ra3Ended = TRUE;
			if (RA3Pathfinder *grid = RA3Pathfinder::get())
				grid->claimNotedGoal(getObject());	// (745E10 -> 745A50 -> 6B1E60)
		}
		if (ra3Ended && ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: busy / frozen time over (busy %u, frozen %u left)\n", ra3Now,
				(unsigned)getObject()->getID(), m_ra3BusyUntil, m_ra3FreezeUntil);
		if (ra3Ended && m_ra3BusyUntil == 0 && m_ra3FreezeUntil == 0)
			ra3GiveKeptCommand();
		subMachineSleep = UPDATE_SLEEP_NONE;
		// (S-A1 v3, B2; R34-04, E1+E2: a TEMPORARILY_BUSY unit's AI update, moving, firing and the stored command, does not
		// run; nor do its physics and its weapon set: BUSY_STOPS, RA3GameLogic's worksThrough. The turrets are its weapon set's)
		// CSE_RA3_BUSY_STOPS_OLD=1: both run on, its turrets in the round
		if (ra3FrozenNow() && rauTurretArcForceOn() && getRA3AIUpdateModuleData()->m_ra3HasWeaponSetActiveSpec &&
		    getRA3AIUpdateModuleData()->m_ra3WeaponSetActiveWhileBusy && ra3WeaponSetAllowsDisabled())
		{
			Object *victim = getCurrentVictim();
			if (victim != nullptr && !victim->isEffectivelyDead() && self->isAbleToAttack())
			{
				if (Weapon *cur = self->getCurrentWeapon())
				{
					if (cur->isWithinAttackRange(self, victim))
					{
						if (ra3FireOn)
						{
							m_ra3FireSet = TRUE;
							m_ra3FireIndependent = TRUE;
							m_ra3FireVictimID = victim->getID();
							m_ra3FireHasPos = FALSE;
						}
						else
						{
							RA3FireRound::fireNow(self, victim, nullptr);
						}
					}
				}
			}
		}
		if (ra3FireOn && ra3FrozenNow())
			ra3FireRoundEnqueue();
		if (ra3FrozenNow())
			return UPDATE_SLEEP_NONE;
	}
	// CustomSageEngine (rules 4, E103 11-30, the ability leftovers package AP1-7; R42A-9: 7D9F10 calls 837E90 at each AI update that runs
	// (forget35.c 413), whatever state its machine is in (the ability's 96 too), but not with the model condition 16 FREEFALL
	// on; 837E90 neither adds nor scans while 7FE520 is false, E1) the target chooser's freeze noted at each AI update that runs
	// (a frozen unit's does not, above), not only at the looks (FREEFALL is one of ra3ScanMayRun's gates: the timer stands
	// still then, as with 837E90 not called); also at status 25's edges (RA3SpecialAbilityUpdate), our AI sleeping between.
	// CSE_RA3_SCAN_FREEZE_EDGE_OLD=1: at the looks only, as before
	// CSE_RA3_CHOOSER_OLD unset: 837E90 itself
	if (afterMove && ra3PushOn && !ra3PushOrderOld)
		RA3Push::aiUpdateBefore(getObject());		// (7560C0; one whose AI does not run counts nothing: the return above)
	ra3RunTimedStatuses(subMachineSleep);
	if (!ra3RunTargetRecord(subMachineSleep))
		ra3ScanFreezeEdge();
	// (7D9F10: 7560C0, 7558B0, 837E90, then 4E8BF0) an order whose turn comes now finds the target record as this frame has left it
	if (afterMove)
		RA3OrderChain::beforeAIUpdate(getObject(), this);
	// CustomSageEngine (rules 4, G-17; 7D9F10 aiupd.c 421-440 with 802690, E1; t22d 1027 / t22c 1021, E3: the toggle the frame after
	// the exit flags went) what was kept while it left its factory (status 93: aiDoCommand's gate, ra3HoldWhileLeaving) runs
	// at the first AI update after 7 ended (ra3LeftFactory), before the machine: a power's order through its module, a command
	// given back below (ra3GiveKeptCommand). While 93, 77 or the frozen time is on again it waits; a busy time's end gives it
	// itself (above)
	// CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND; CSE_RA3_FIRE_ROUND_CLIPBACK_OLD) a clip's busy time the round ended (AP2-4's check after the
	// shots): what was kept meanwhile is given at this next AI update (742510 takes 77 off in the weapon set, phase 2; the kept command
	// runs at the next 7D9F10, 7DA034). Set by the round only
	if (m_ra3GiveKeptNextUpdate)
	{
		m_ra3GiveKeptNextUpdate = FALSE;
		if (m_ra3BusyUntil == 0 && m_ra3FreezeUntil == 0 && !getObject()->isEffectivelyDead())
			ra3GiveKeptCommand();
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	if (m_ra3GiveKeptAfterExit)
	{
		static const Int ra3Ignore77 = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int ra3Leaving93 = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		Object *ra3Me = getObject();
		if (ra3Me->isEffectivelyDead() || !m_ra3KeptWhileIgnoring || m_ra3BusyUntil != 0)
			m_ra3GiveKeptAfterExit = FALSE;
		else if (!((ra3Ignore77 >= 0 && RA3WeaponStatuses::isOn(ra3Me, ra3Ignore77)) ||
		           (ra3Leaving93 >= 0 && RA3WeaponStatuses::isOn(ra3Me, ra3Leaving93)) || ra3FrozenNow()))
		{
			m_ra3GiveKeptAfterExit = FALSE;
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: out of its factory: the command kept meanwhile runs\n",
					TheGameLogic->getFrame(), (unsigned)ra3Me->getID());
			ra3GiveKeptCommand();
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	if (m_ra3RestorePending && m_ra3HasStored && !getObject()->isEffectivelyDead() && ra3StoredWaits())
	{
		subMachineSleep = UPDATE_SLEEP_NONE;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: given back later (status 77 / 93, or on a special path node)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID());
	}
	else if (m_ra3RestorePending)
	{
		m_ra3RestorePending = FALSE;
		if (m_ra3HasStored && !getObject()->isEffectivelyDead() && ra3AimIsGone( m_ra3Stored ))
			m_ra3HasStored = FALSE;
		else if (m_ra3HasStored && !getObject()->isEffectivelyDead())
		{
			m_ra3HasStored = FALSE;
			AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
			m_ra3Stored.reconstitute(parms);
			// (76D5D0: backwards again if its locomotor is going backwards now)
			const Bool reversing = !ra3GivesBackwards() && m_ra3ReverseMove;
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d given back\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), (int)parms.m_cmd);
			ra3DupForget();	// (S-B; r34 A (c), E1: 7D9F10)
			// CustomSageEngine (rules 4, F-21a; R37-21 (a), E1: 7DA0D9 gives it through 787500 -> 6EFC50) through the filter as an entry:
			// never dropped (forgotten above), remembered as its type is, the frame stamped. CSE_RA3_GIVEBACK_REMEMBER_OLD=1: not
			Ra3DupOrderScope ra3Entry( ra3GiveBackRememberOn() );
			ra3RunKept(parms);
			if (reversing && m_ra3CurLocomotor && m_ra3CurLocomotor->ra3CanReverseMove())
				m_ra3ReverseMove = TRUE;
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// (7DA0FF, E2) the order chain is looked at once more, now that the command that waited has been given
	RA3OrderChain::secondLook(getObject(), this);

	// CustomSageEngine (IDA round 14, 14.3.2: 7A9870) Red Alert 3: in the air on a physics curve (thrown, lifted, sucked up) its AI
	// keeps its state but neither runs it nor moves: its path and move requests go (it finds its way again on the
	// ground); the turrets go on (above), new shots do not. Landed, it goes on with what it was doing (7CE130: no
	// idling)
	const Bool ra3Aloft = ra3InFlightNow() || RA3LiftObjectUpdate::isCrashingAirborne(getObject());
	const Bool ra3KnockWake = ra3KnockWakeOn();
	if (ra3Aloft)
	{
		destroyPath();
		setLocomotorGoalNone();
		if (ra3KnockWake)
		{
			TheAI->pathfinder()->removeGoal(getObject());
			subMachineSleep = UPDATE_SLEEP_NONE;
		}
	}
	// CustomSageEngine (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_AI_FREEZE: R51-05 = R51A-18, r51_result_A-cont 4-2 (b): 7A9870-7A99A0, called
	// at 7DA106, E2; E274 12-18, KNOCK_AI_WAKE: R52A-14 / -15 = R52-06, kfr52 E2: 778D00 wakes AI for next frame via 6EF560, 7A9870 calls
	// 69D5F0 releasing goal claim even when idle and returns 1; current state vt+0x18 is no-op across 286/287 states, dying handled by death
	// check -- promoted final) knocked down (the physics' +0xE0: lying and getting up; in the air the hold above): its machine is not updated; a
	// state other than idle drops its path and locomotor goal; moving looks go (MC 143 MOVING, 157 BACKING_UP).
	// CSE_RA3_KNOCK_AI_FREEZE_OLD=1: its machine runs, as before
	const Bool ra3KnockFrozen = !ra3Aloft && RA3ObjectExtension::knockFreezesAi(getObject()) && RA3StateMachine::usedFor(getObject()) &&
		!getObject()->isEffectivelyDead();
	if (ra3KnockFrozen)
	{
		const Bool ra3WasIdle = isIdle();
		if (!ra3WasIdle)
		{
			destroyPath();
			setLocomotorGoalNone();
		}
		if (ra3KnockWake)
		{
			TheAI->pathfinder()->removeGoal(getObject());
			subMachineSleep = UPDATE_SLEEP_NONE;
		}
		getObject()->clearModelConditionState(MODELCONDITION_MOVING);
		getObject()->clearModelConditionState(MODELCONDITION_BACKING_UP);
		if (getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
		{
			if (Object *ra3Victim = getCurrentVictim())
			{
				if (!ra3Victim->isEffectivelyDead())
					RA3FireRound::heldRequest(getObject(), ra3Victim);
			}
			else if (ra3KnockWake && getMachineStateID() == RA3States::ATTACK_POSITION && getStateMachine()->getGoalPosition() != nullptr)
			{
				RA3FireRound::heldRequest(getObject(), nullptr, getStateMachine()->getGoalPosition());
			}
		}
		static const Bool s_knockLog = getenv("CSE_RA3_KNOCK_LOG") != nullptr && getenv("CSE_RA3_KNOCK_LOG")[0] == '1';
		if (s_knockLog)	// (prints only)
			fprintf(stderr, "[ra3knock] frame %u %s %u: AI frozen (state %d%s)\n", TheGameLogic->getFrame(),
				getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), (int)getCurrentStateID(),
				ra3WasIdle ? ", idle" : ", its path dropped");
	}

	// CustomSageEngine (rules 4, M3) 7D9F10: AI+0x1A9 cleared, Red Alert 3's pause (73B040) and cap (AI+0x1A8) counted down before
	// the machine with CSE_RA3_AIUPD_ORDER_OLD=1 (M3 commit C: else the first part above, the countdowns after the move);
	// 76F200's status 201 (a path made again: RA3PushState::rebuildPath) lasts to this machine update (the move states
	// take it; the original clears it after the countdowns, aiupd.c 492-495: nothing in between reads it)
	if (ra3PushOn && ra3PushOrderOld)
	{
		RA3Push::aiUpdateBefore(getObject());
		RA3Push::aiUpdateAfter(getObject());
	}
	const Bool ra3Had201 = m_ra3Push.rebuildPath;
	StateReturnType stRet = ( ra3Aloft || ra3KnockFrozen ) ? STATE_CONTINUE : getStateMachine()->updateStateMachine();	// (E252: KNOCK_AI_FREEZE)
	// CustomSageEngine (rules 4, E103 11-30, AP2-4; R42A-11: 742510, E1) a shot's busy time on its deadline's frame with its weapon due
	// to fire again (above): its machine has run; no shot came (the deadline not moved on: the bomber past its target) -> over
	// now (742510's exit with no fire asked for: 77 off on the deadline's frame), the command kept meanwhile given back now.
	// CSE_RA3_CLIP77_END_OLD=1: never set (ra3NoteClipBusy)
	// (FIRE_ROUND) the check after the shots: in the round, after its firing (ra3RunFireRound's step 4)
	if (ra3FireOn)
		m_ra3ClipCheckDue = m_ra3ClipCheckDue || ra3ClipCheckAfter;
	else
	if (ra3ClipCheckAfter && m_ra3BusyClipUntil != 0 && m_ra3BusyClipUntil == m_ra3BusyUntil && TheGameLogic->getFrame() >= m_ra3BusyUntil)
	{
		m_ra3BusyUntil = 0;
		m_ra3BusyClipUntil = 0;
		m_ra3BusyOwnsIgnore = FALSE;
		RA3SpecialAbilityUpdate::setNamedStatus(getObject(), "IGNORE_AI_COMMAND", FALSE);
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: busy time over after its machine (a shot's deadline, no shot)\n",
			    TheGameLogic->getFrame(), (unsigned)getObject()->getID());
		if (m_ra3FreezeUntil == 0)
			ra3GiveKeptCommand();
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	// (M3 commit D, round 20 A item 10: t12_merge) the status 201: taken by the move machine (803CB0's 37 / 86 -> 83) or not
	if (ra3Had201 && RA3Push::logs(getObject()))
		fprintf(stderr, "[push] f%u %u %s: status 201 %s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), m_ra3Push.rebuildPath ? "not taken" : "taken: back to 83, a new path");
	m_ra3Push.rebuildPath = FALSE;

	if (IS_STATE_SLEEP(stRet))
	{
		Int frames = GET_STATE_SLEEP_FRAMES(stRet);
		if (frames < subMachineSleep)
			subMachineSleep = UPDATE_SLEEP(frames);
	}
	else
	{
		// it's STATE_CONTINUE, STATE_SUCCESS, or STATE_FAILURE,
		// any of which will probably require next frame
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// (7A99D1-7A99DF, E2) in a state that is busy (42; 107, under its parachute) that is all: no path is asked for, the dead are not sent into 13 yet, nothing
	// moves it
	const Bool busyState = afterMove && !ra3Aloft && !ra3KnockFrozen && ( isBusy() || ra3UnderChute() );
	// (7D9F10, E1) the original has this after the move. CSE_RA3_AFTER_MOVE_OLD=1: here
	if (!afterMove)
		ra3EngagedStep( subMachineSleep );
	if (m_ra3MovingPersistUntil != 0)
	{
		const UnsignedInt nowMv = TheGameLogic->getFrame();
		Object *meMv = getObject();
		if (meMv != nullptr && meMv->getDrawable() != nullptr && meMv->getDrawable()->getModelConditionFlags().test(MODELCONDITION_MOVING))
		{
			if (nowMv >= m_ra3MovingPersistUntil)
			{
				meMv->clearModelConditionState(MODELCONDITION_MOVING);
				m_ra3MovingPersistUntil = 0;
			}
			else
			{
				const UnsignedInt left = m_ra3MovingPersistUntil - nowMv;
				if (left < (UnsignedInt)subMachineSleep)
					subMachineSleep = UPDATE_SLEEP(left);
			}
		}
		else
		{
			m_ra3MovingPersistUntil = 0;
		}
	}

	// CustomSageEngine (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: R47A-1..5 75A070 / 6F9110, E1 + E2; R48T-13 / R48T-14, E3) after the machine (its
	// target for this frame chosen): a weapon the notify tail left without its target (+0x5C = -1) finds it again only when the target
	// changes, else its PreFire ends (Weapon::ra3TargetSyncStep). CSE_RA3_WEAPON_TARGETSYNC_OLD=1: nothing
	// (7AD200, E1) in its weapon set's update (RA3WeaponSetUpdate); here only for an object whose weapons no such module runs, and with
	// CSE_RA3_WEAPONSYNC_PLACE_OLD=1
	const Bool ra3SyncsHere = !ra3SetSyncsTargets(getObject());
	if (ra3SyncsHere && RA3Weapon::ra3TargetSyncStep(getObject()))
		subMachineSleep = UPDATE_SLEEP_NONE;
	// CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b R47B-17: 75A070 at the weapon set's update start, E1) after the machine (its
	// target for this frame chosen): the target changed -> each weapon's contact point again (an object) or dropped (Weapon::
	// ra3ReacquireStep); the same place. CSE_RA3_REACQUIRE_ORDER_OLD=1: nothing
	if (ra3SyncsHere)
		RA3Weapon::ra3ReacquireStep(getObject());
	// CustomSageEngine (rules 4, E221 12-12, 10'-a PREFIRE_ABORT / LOS-10-1 (b)) a PreFire under way, or a weapon marked (Weapon::ra3PreFirePending):
	// awake each frame (the original's weapon set never sleeps, 6F7B30 returns 1, E1) and, with the round, in it (its step: ra3RunFireRound)
	if (RA3Weapon::ra3PreFirePending(self))
	{
		subMachineSleep = UPDATE_SLEEP_NONE;
		if (ra3FireOn)
			RA3GameLogic::get()->fireQueuePush(self->getID());
	}

	// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) a shot's Fire under way (Weapon::ra3EnterPending): awake each frame (its fire
	// requests noted: RELOAD_STOPS reads them); over now: the fire round's first step enters its next state. Not saved (the round's)
	m_ra3EnterDueNow = FALSE;
	{
		const UnsignedInt ra3EnterAt = RA3Weapon::ra3EnterPending(self);
		if (ra3EnterAt != 0)
		{
			subMachineSleep = UPDATE_SLEEP_NONE;
			if (ra3FireOn && TheGameLogic->getFrame() >= ra3EnterAt)
			{
				m_ra3EnterDueNow = TRUE;
				RA3GameLogic::get()->fireQueuePush(self->getID());
			}
		}
	}

	// CustomSageEngine (rules 4, E154 12-05, the package 10D: OCP2-14; 742510, E1: the Fire state's update takes 14 off once now >= its start +
	// FiringDuration, and the next shot's Fire, cooling down 0 frames, puts it on again in the same weapon update) IS_FIRING_WEAPON off on
	// its deadline's frame, after the machine (a shot it fired now moved the deadline on: no frame without it while firing on).
	// CSE_RA3_FIRE_ROUND_OLD=1: here, and a turret's weapon fires after this (off between the two on such a frame); not saved
	// (FIRE_ROUND) off in the round, before its shots there (742510 takes 14 off, the next shot's Fire puts it on in the same weapon update)
	if (ra3FireOn)
	{
		if (m_ra3Firing14Until != 0)
		{
			m_ra3Firing14Due = TRUE;
			if (TheGameLogic->getFrame() < m_ra3Firing14Until)
				subMachineSleep = UPDATE_SLEEP_NONE;
		}
	}
	else
	if (m_ra3Firing14Until != 0)
	{
		if (TheGameLogic->getFrame() >= m_ra3Firing14Until)
		{
			ra3FiringOver();
			RA3OCLMonitorUpdate::ra3MonitorFiringOff(getObject());	// (rules 4, E219 12-08 / 12-09, 10'-d MONITOR_SAME_FRAME: its monitor now)
		}
		else
			subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// note that this is all OK with sleepiness, since m_movementComplete can
	// only be set via our statemachine (via friend_startingMove or friend_endMove),
	// which we just called. thus we should
	// never have worry about waking ourselves up when this changes, since
	// if it changes the code will always flow thru here anyway. (srj)
	// CustomSageEngine (R39-03 (d) / R39A-21, E3: t22d-2 995 / 996, t22c 1024) miners told to go on with nothing (the empty 6) drove the way they had to
	// its end. No rule of its own: 7EDCA0, leaving 2003 / 2010, puts status 157 on, so neither 802FD0 nor 7F6D30 drops that way (E1), and
	// nothing reads AI+1080 (E2): m_ra3MoveEndKeep below has it; without 157 it is gone. Only with CSE_RA3_MOVE86_DROP_OLD=1 any path a
	// move left for the empty 6 is kept here; CSE_RA3_STORED_ONESLOT_OLD=1: not
	if (!ra3Move86DropsOn() && m_movementComplete && getPath() != nullptr && ra3OneSlotOn() && getStateMachine() != nullptr &&
	    getAIStateType() == AI_FOLLOW_PATH && getStateMachine()->getGoalPathPosition( 0 ) == nullptr)
	{
		m_ra3ReverseMove = FALSE;
		setQueueForPathTime(0);
		m_movementComplete = FALSE;
	}
	// CustomSageEngine (rules 4, R40D-6; the user 11-27 23:51: as the original) a move's end drops no path by itself: 6D9320
	// (friend_endingMove) sets AI+0x438, which nothing in the original reads (E2: 6D9322 sets it, 76D473 clears it, 797449
	// saves it); a path goes where a state's cleanup drops it (7F6D30 / 802FD0 without status 157 RESET_GOAL_POSITION, E1;
	// ours: RA3UnitMoveToGoalState, RA3MoveToAttackState and 86 drop it themselves: ra3MoveEndDropped). A move whose cleanup keeps
	// it (AIInternalMoveToState's, 808370 / 80BA70, E1; an 86 with status 157, 802FD0, E1: ra3SetMoveEndKeep) keeps its path and
	// the locomotor's goal here: the mover drives it to its end, nothing else starts or stops it. Its moving look goes (808370:
	// model condition 143). Whatever that goal is: none of these cleanups asks (808370 takes off its own angle alone, E1).
	// CSE_RA3_MOVE_END_GOAL_OLD=1: only while it is still the path, else both go below.
	// CSE_RA3_MOVEEND_KEEPPATH_OLD=1: dropped below, as before
	const Bool ra3GoalStays = ra3MoveEndGoalOn();
	if (m_movementComplete && m_ra3MoveEndKeep && getPath() != nullptr && (ra3GoalStays || m_locomotorGoalType == POSITION_ON_PATH) &&
		ra3MoveEndKeepPathOn())
	{
		static const Bool s_keepLog = getenv("CSE_RA3_KEEPPATH_LOG") != nullptr;
		if (s_keepLog)
			fprintf(stderr, "[keeppath] f%u %u %s: the move ended, its path kept (state %d, waiting %d, goal %d)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
				(int)getAIStateType(), (int)m_waitingForPath, (int)m_locomotorGoalType);
		m_ra3ReverseMove = FALSE;
		setQueueForPathTime(0);
		getObject()->clearModelConditionState(MODELCONDITION_MOVING);
		m_movementComplete = FALSE;
	}
	m_ra3MoveEndKeep = FALSE;
	// (802FD0, 7F6D30, E1) its cleanup has dropped both already, and nothing in the original does so again at the update's end: a turn (87, 1013's
	// 8004B0 -> 7EF080) or a place the next state has asked for in this same update stays, so it begins now. CSE_RA3_MOVE_END_GOAL_OLD=1:
	// it went, and began a frame late
	const Bool ra3Dropped = ra3GoalStays && m_ra3MoveEndDropped;
	m_ra3MoveEndDropped = FALSE;
	if (m_movementComplete)
	{
		m_ra3ReverseMove = FALSE;	// CustomSageEngine (R11.3): there
		setQueueForPathTime(0);

		// (6D9320, E1; E3 e3_sickle_leap) and one an ability asked for: its state 1 is left, its move ended, in the very frame of the order, and the
		// turn (87) comes after it. Cleared here, it began a frame late
		const Bool ra3HitTurn = m_locomotorGoalType == ANGLE &&	// (rules 4, E195 12-07, NBM-6)
			(RA3HitReactionBehavior::ra3HitTurnPending(getObject()) || RA3SpecialAbilityUpdate::turnsNow(getObject()));
		// destroy path
		if (!ra3Dropped)
		{
			destroyPath();
			setLocomotorGoalNone();
		}
		// CustomSageEngine (rules 4, E195 12-07, the damage package: NBM-6; 6EFBF0 only writes AI +0x224 / +0x228, E1) a turn a HitReactionBehavior
		// asked for after this move ended (the conscript's GoIdleWhenDamaged stopped it, then turned it: the same hit) is kept: its angle
		// still in m_locomotorGoalData (destroyPath and setLocomotorGoalNone change only the type). CSE_RA3_HIT_REACTION_OLD=1: cleared
		if (ra3HitTurn)
			m_locomotorGoalType = ANGLE;
		// (rules 4, E226 12-11, the third cycle's L2; R49-11, r49_result_B 1: AI +0x224's writers, E2; 72C4F0 sends command 5 first, 787500 ->
		// 721AD0 changes the state at once and the move state's exit 70D440 clears the goal, then 6EFBF0 sets the angle, E1; the original has
		// no "the move done, the goal cleared") the angle kept here is the original's result: settled. Still
		// E1 only (R49B-3, a prediction; the recording's segment E): a command 5 kept while disabled (a dog's bite) and given back later
		// clears the original's angle (70D440); ours keeps it
		// (E249 12-13, the third cycle's group 2 no. 20 L9: t50a e-2 = r50_t50a_result_B 3-2, E3: a bitten conscript is not disabled (the
		// dog is), it stops and turns at once: no command 5 kept, so that case does not come; t50a e-1 = R50TB-14, E3: the turn from F+1's
		// AI update, 45 degrees a frame, as hit_react's) E1 -> E3 (the comment only)

		getObject()->clearModelConditionState(MODELCONDITION_MOVING);

		// (6D9320 has none of this, E1: the goal it had stays claimed till the next state's entry claims, ra3ClaimOwnPlace)
		Coord3D goalPos;
		if (!RA3Pathfinder::ra3MoveEndClaimOn() && TheAI->pathfinder()->goalPosition(getObject(), &goalPos))
		{
			// Pop to goal - This shouldn't happen (often), but make sure we got to where we're going.
			Real dx = goalPos.x-getObject()->getPosition()->x;
			Real dy = goalPos.y-getObject()->getPosition()->y;
			if (dx*dx+dy*dy>=PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F)
			{
				// Too far, so just grid current pos.
				goalPos = *getObject()->getPosition();
				TheAI->pathfinder()->snapPosition(getObject(), &goalPos);
			}
			setFinalPosition(&goalPos);
			TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
		m_movementComplete = FALSE;
		ignoreObstacle(nullptr);
	}

	// CustomSageEngine (Red Alert 3, S3): there after a move dragged to face: it turns to the facing (before the order chain:
	// the order is done when the turn is)
	if (m_ra3HasFinalFacing && isIdle() && !getObject()->isEffectivelyDead())
	{
		m_ra3HasFinalFacing = FALSE;
		// (S3-3, IDA round 13 13.2.1: the move machine's RotateToAngle, 87) within 9 degrees it takes the facing at once
		const Bool snapOld = CSE_LOGIC_ENV("CSE_RA3_STARTTURN_OLD") && CSE_LOGIC_ENV("CSE_RA3_STARTTURN_OLD")[0] == '1';
		const Real off = stdAngleDiff(m_ra3FinalFacing, getObject()->getOrientation());
		// (rules 4, M2: not with the new mover, RA3Mover::handles)
		if (!snapOld && !RA3Mover::handles(getObject(), m_ra3CurLocomotor) && fabs(off) < PI / 20.0f)
			getObject()->setOrientation(normalizeAngle(m_ra3FinalFacing));
		else if (getenv("CSE_RA3_FACING_LOG") && (UnsignedInt)atoi(getenv("CSE_RA3_FACING_LOG")) == (UnsignedInt)getObject()->getID())
			fprintf(stderr, "[facing] f%u %u S3-3 final facing: face %.0f degrees (from %.0f)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), m_ra3FinalFacing * 180.0f / PI, getObject()->getOrientation() * 180.0f / PI);
		else
		{
			Coord3D toward = *getObject()->getPosition();
			toward.x += 100.0f * Cos(m_ra3FinalFacing);
			toward.y += 100.0f * Sin(m_ra3FinalFacing);
			aiFacePosition(&toward, getLastCommandSource());
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// CustomSageEngine (S3-1): the order chain again, after the machine (an object with a chain does not sleep)
	if (RA3OrderChain::afterAIUpdate(getObject(), this))
		subMachineSleep = UPDATE_SLEEP_NONE;

	// CustomSageEngine (P0-5 path cap, rules 4): a partial path near its end is asked for again (ra3MaybeExtendPath)
	if (m_ra3PathPartial)
		ra3MaybeExtendPath();

	UnsignedInt now = TheGameLogic->getFrame();
	// (7A9870, E1) a stunned one's waits till it is on its feet
	if (m_queueForPathFrame != 0 && !busyState && !( afterMove && ( ra3Aloft || ra3KnockFrozen ) ))
	{
		if (now >= m_queueForPathFrame)
		{
			// (7A9870 -> 7A9510, E1) the last one it asked for, whether anything still waits for it or not. CSE_RA3_SAFE_WAIT_OLD=1: only then
			if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SAFE_WAIT_OLD") ))
				m_waitingForPath = TRUE;
			ra3NoteRequest( TRUE );	// (7A9510 makes the request now)
			TheAI->pathfinder()->queueForPath(getObject()->getID());
			setQueueForPathTime(0);
		}
		else
		{
			UnsignedInt sleepForPathDelta = m_queueForPathFrame - now;
			if (sleepForPathDelta < subMachineSleep)
				subMachineSleep = UPDATE_SLEEP(sleepForPathDelta);
		}
	}

	Object *obj = getObject();

	if (! obj->isEffectivelyDead() &&
			! obj->isDisabledByType( DISABLED_PARALYZED ) &&
			! obj->isDisabledByType( DISABLED_UNMANNED ) &&
			! obj->isDisabledByType( DISABLED_EMP ) &&
			! obj->isDisabledByType( DISABLED_SUBDUED ) &&
			! obj->isDisabledByType( DISABLED_HACKED ) )
	{
		// If we are dead, don't let the turrets do anything anymore, or else they will keep attacking
		// (CustomSageEngine S3-2: Red Alert 3's turrets ran before the machine)
		if (ra3FireOn)
			m_ra3FireTurrets = m_ra3FireTurrets || !turretsFirst;	// (FIRE_ROUND: CSE_RA3_FSM_TURRET_OLD=1's turrets in the round too)
		else
		if (!turretsFirst)
			updateTurrets();

		// CustomSageEngine: Red Alert 3's weapon slots fire at the same time: while attacking, the slots besides the
		// current weapon fire at the victim whenever they are ready (WeaponSet::fireIndependentWeapons)
		// (FIRE_ROUND) the other slots in the round, at the victim it has then
		if (ra3FireOn)
		{
			const char *multiPosOld = CSE_LOGIC_ENV("CSE_RA3_MULTI_TURRET_POS_OLD");
			const Bool allowIndepPos = !(multiPosOld != nullptr && multiPosOld[0] == '1') && getCurrentVictimPos() != nullptr;
			Bool hasSlotOwnTarget = FALSE;
			if (!ra3Aloft && RA3WeaponSet::of(obj).getIndependentSlots() != 0 && rauMultiTurretOn(obj))
			{
				for (int t = 0; t < MAX_TURRETS; ++t)
					if (m_turretAI[t] != nullptr && RA3TurretAI::of(m_turretAI[t])->ra3OwnTarget() != nullptr)
						hasSlotOwnTarget = TRUE;
			}
			if (RA3WeaponSet::of(obj).getIndependentSlots() != 0 && !ra3Aloft &&
			    ((obj->testStatus(OBJECT_STATUS_IS_ATTACKING) && (getCurrentVictim() != nullptr || allowIndepPos)) || hasSlotOwnTarget))
			{
				m_ra3FireIndependent = TRUE;
				subMachineSleep = UPDATE_SLEEP_NONE;
			}
		}
		else
		if (RA3WeaponSet::of(obj).getIndependentSlots() != 0 && obj->testStatus(OBJECT_STATUS_IS_ATTACKING) && !ra3Aloft)
		{
			const char *multi2Old = CSE_LOGIC_ENV("CSE_RA3_MULTITURRET_2PLUS_OLD");
			const Bool atGroundPos = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!(multi2Old != nullptr && multi2Old[0] == '1') && getStateMachine() != nullptr &&
				getStateMachine()->getGoalObject() == nullptr && getAIStateType() == AI_ATTACK_POSITION;
			if (atGroundPos)
			{
				if (const Coord3D *vPos = getCurrentVictimPos())
				{
					RA3WeaponSet::fireIndependent(obj, vPos);
					subMachineSleep = UPDATE_SLEEP_NONE;
				}
			}
			else if (Object *victim = getCurrentVictim())
			{
				RA3WeaponSet::fireIndependent(obj, victim);
				subMachineSleep = UPDATE_SLEEP_NONE;
			}
			else if (const Coord3D *vPos = getCurrentVictimPos())
			{
				RA3WeaponSet::fireIndependent(obj, vPos);
				subMachineSleep = UPDATE_SLEEP_NONE;
			}
		}
	}

	// must do death check outside of the state machine update, to avoid corruption
	// (CustomSageEngine S3-0) the state asked for in Generals' numbers (getCurrentStateID: Red Alert 3's machine has its own)
	if (isAiInDeadState() && !(getCurrentStateID() == AI_DEAD) && !busyState)
	{
		/// @todo Yikes! If we are not interruptible, and we die, what do we do? (MSB)
		getStateMachine()->clear();
		getStateMachine()->setState( AI_DEAD );
		getStateMachine()->lock("RA3AIUpdateInterface::update");
		// strangely, dead things need to NOT sleep at all. (but they don't stay dead for long,
		// so this is not too bad.)
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// CustomSageEngine (Red Alert 3): the ATTACKING locomotor set (for what has one) before moving
	if (!busyState && getRA3AIUpdateModuleData()->findRA3LocomotorSetVector(LOCOMOTORSET_ATTACKING))
	{
		UpdateSleepTime attackSleep = updateAttackingLocomotorSet();
		if (attackSleep < subMachineSleep)
			subMachineSleep = attackSleep;
	}

	if (!afterMove && ra3AirborneAthOn() && m_ra3CurLocomotor != nullptr)
		ra3AirborneTargetStep(getObject(), m_ra3CurLocomotor);
	// do this objects movement
	// (7A9870, E2: no state but 107 says so) under its parachute it does not move by itself
	// (7A9870's return, E1) nor one that is stunned
	UpdateSleepTime tmp = ra3Aloft || busyState || ra3UnderChute() || (ra3KnockFrozen && thinksInFlight()) ? UPDATE_SLEEP_NONE : doLocomotor();
	if (tmp < subMachineSleep)
		subMachineSleep = tmp;

	// (7D9F10, E1: 7A9870 with the move, then 73AEA0, 7215B0 and the counts) by the height and the way left it has after its move
	if (afterMove)
	{
		if (ra3AirborneAthOn() && m_ra3CurLocomotor != nullptr)
			ra3AirborneTargetStep(getObject(), m_ra3CurLocomotor);
		ra3EngagedStep( subMachineSleep );
	}

	if (ra3PushOn && !ra3PushOrderOld)
		RA3Push::aiUpdateAfter(getObject());

	if (TheGlobalData->m_ra3Only && !obj->isEffectivelyDead() && RA3Locomotor::ra3SubmergeOld())
	{
		const Coord3D *pos = obj->getPosition();
		const Real RA3_SUBMERGED_DEPTH = 10.0f;	// as WeaponSet's getVictimAntiMask
		const Bool submerged = obj->getHeightAboveTerrain() < -RA3_SUBMERGED_DEPTH && TheTerrainLogic->isUnderwater(pos->x, pos->y);
		RA3WeaponStatuses::set(obj, "SUBMERGED", submerged);
		RA3WeaponStatuses::set(obj, "SURFACED", !submerged);
	}

#ifdef ALLOW_DEMORALIZE
	RELEASE_CRASH(("If ALLOW_DEMORALIZE is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	// update the demoralized frames if present
	if( m_demoralizedFramesLeft > 0 )
	{
		setDemoralized( m_demoralizedFramesLeft - 1 );
	}
#endif

#ifdef ALLOW_SURRENDER
	RELEASE_CRASH(("If ALLOW_SURRENDER is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	doSurrenderUpdateStuff();
#endif

	// (G-17) 7 ended in this update with a command kept: the next frame's update gives it (ra3LeftFactory)
	if (m_ra3GiveKeptAfterExit)
		subMachineSleep = UPDATE_SLEEP_NONE;

	// (FIRE_ROUND) anything noted: to the round (GameLogic::ra3FireRound). (7AD3C0 runs each frame.) So does ours: a turret that is enabled asks for the
	// next frame each time (RA3TurretAI::updateTurretAI), and its AI does not sleep longer than that. Not so for a unit a script has put to sleep (722700):
	// its AI does not come here, and its turrets stay as they are; the original's go home
	if (ra3FireOn)
	{
		if (m_ra3FireTurrets && m_ra3TurretSleepLast < subMachineSleep)
			subMachineSleep = m_ra3TurretSleepLast;
		ra3FireRoundEnqueue();
	}

	m_isInUpdate = FALSE;

	if (m_combineParent != INVALID_ID && isIdle())
		updateCombined();
	if (m_combineParent != INVALID_ID)
		subMachineSleep = UPDATE_SLEEP_NONE;

	if (ra3Miner != nullptr)
	{
		ra3Miner->postAIUpdate(this);
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	if (ra3OwnMovesKept() && m_ra3RestorePending && m_ra3HasStored)
		subMachineSleep = UPDATE_SLEEP_NONE;	// (what its states asked for just now: at the next one)

	if (m_completedWaypoint != nullptr)
	{
		// sleep NONE here so that it will get reset next frame.
		// this happen infrequently, so it shouldn't be an issue.
		return UPDATE_SLEEP_NONE;
	}
	else
	{
#ifdef SLEEPY_AI
		return subMachineSleep;
#else
		return UPDATE_SLEEP_NONE;
#endif
	}
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to the desired location.
 */
Bool RA3AIUpdateInterface::computePath( PathfindServicesInterface *pathServices, Coord3D *destination )
{
	// CustomSageEngine (e4_r28, r28 B 8.8: 786940 reads AI+336) the path in hand as the request is made (ours drops it just below)
	const Bool ra3HadPath = m_path != nullptr;
	RA3Pathfinder::get()->ra3TakeG20NoProgress();	// (e5_r29: this request's own, below)
	RA3Pathfinder::get()->ra3TakeG20NoBest();	// (the pathfinding small package: this request's own, below)

	// CustomSageEngine (P0-5 path cap): an extend keeps the partial path until the new one is there (6B4830 swaps it in)
	// (P-D (4) EMPTYPATH; r31_results_B_p3.md 31.1.12 (1), E1 + E2: 70D310 gp27.c 7113-7180; 7A9580 -> 7A9510 -> 786940 ->
	// 6B3150 / 6B3360 / 6B3250 drop no path) rules 4 (ra3E1R4) and CSE_RA3_EMPTYPATH_OLD unset: the path in hand is held
	// aside, not dropped, while the request searches (m_path none, its partial flag and the locomotor's goal as
	// destroyPath leaves them, so the search is as before); a new path replaces it as before; none found: it is put back
	// (AI+336 untouched) and AI+400 / AI+1082 (the push's blockCount and blocked mark) go to 0. The move states then go on
	// along it (AIInternalMoveToState after its wait, 8084B0; 85's answer, 7F51E0) or, with none, fail at once (as before).
	// The quick paths drop it first, as before. CSE_RA3_EMPTYPATH_OLD=1: dropped first, as before
	s_ra3EmptyKept = FALSE;
	Path *ra3Held = nullptr;
	Bool ra3HeldPartial = FALSE;
	LocoGoalType ra3HeldGoalType = NONE;
	Coord3D ra3HeldGoalData;
	ra3HeldGoalData.zero();
	auto ra3DropHeld = [&]()
	{
		if (ra3Held != nullptr)
		{
			m_path = ra3Held;
			ra3Held = nullptr;
			destroyPath();
		}
	};
	if (!m_isBlockedAndStuck && !m_ra3Extending)	{
		if (m_path != nullptr && RA3Pathfinder::ra3Rules4Game() && RA3Pathfinder::ra3E1R4(getObject()) && !ra3EmptyPathOld())
		{
			ra3Held = m_path;
			ra3HeldPartial = m_ra3PathPartial;
			ra3HeldGoalType = m_locomotorGoalType;
			ra3HeldGoalData = m_locomotorGoalData;
			m_path = nullptr;
			m_ra3PathPartial = FALSE;
			m_waitingForPath = FALSE;
			m_isAttackPath = FALSE;
			setLocomotorGoalNone();
		}
		else
			destroyPath();
	}

	if (canComputeQuickPath())
	{
		ra3DropHeld();
		return computeQuickPath(destination);
	}
	m_retryPath = false;
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(destination->asCoord2D())) {
		// We're going off the map.
		Coord3D pos = *getObject()->getPosition();
		// (786940, E1) both off the map: 7866A0's straight path as for one off it (below: its curve, its scan, an obstacle to ignore
		// done with). CSE_RA3_OFFMAP_PATH_OLD=1: the quick path, as before
		const Bool ra3OffMap = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_OFFMAP_PATH_OLD") ) && ra3LineNowOn()
			&& RA3Pathfinder::ra3E1R4(getObject()) && !m_isBlockedAndStuck && !m_ra3Extending;
		if (!ra3OffMap && !extent.containsWithin(pos.asCoord2D()))	{
			// We're starting off the map.  Since we're off the map, we can't pathfind so just build a path.
			ra3DropHeld();	// (P-D (4) EMPTYPATH)
			return computeQuickPath(destination);
		}
	}

	// Special case of exit factory. jba.
	// (802610, 8026D0, 801F90 -> 7A9580, E1; t38m's three exit queries, E3) a way out of the factory is asked for as any other, with
	// AI+0x43C (ra3Ai1084): the line query through friends, else the search. CSE_RA3_EXIT_QUICKPATH_OLD=1: the first straight there
	// whatever stands in the way, as before
	const Bool ra3ExitAsAny = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_EXIT_QUICKPATH_OLD") ) && RA3Pathfinder::ra3E1R4(getObject());
	if (!ra3ExitAsAny && (getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH) && canPathThroughUnits()) {	// (S3-0) in Generals' numbers
		ra3DropHeld();	// (P-D (4) EMPTYPATH)
		Bool ok = computeQuickPath(destination);
		if (ok) {
			// CustomSageEngine (push E change 1, round 24 A 24.1.1.4: AI+1084 is set while leaving the factory, and 7866A0 flags the
			// path with it): the path flagged and scanned (70CD00); Generals' push of the units at the destination is not
			// done (rules 4: RA3Pathfinder::ra3E1R4). CSE_RA3_PUSH_E1_OLD=1: Generals', as before
			if (RA3Pathfinder::ra3E1R4(getObject())) {
				if (m_path != nullptr) {
					m_path->setBlockedByAlly(TRUE);
					if (ra3AsksRoom())
						TheAI->pathfinder()->moveAllies(getObject(), m_path);
				}
			} else
			TheAI->pathfinder()->moveAlliesAwayFromDestination(getObject(), *destination);
			setCanPathThroughUnits(false);
			setGoalPositionClipped(destination, CMD_FROM_AI);
			return ok;
		}
	}

	Path *theNewPath = nullptr;
	RA3AsAsked ra3AsAsked( *this, m_ra3Extending );
	TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );
	Bool ra3Partial = FALSE;	// CustomSageEngine (P0-5 path cap): the new path is partial
	Bool ra3HierCut = FALSE;	// (round 25 C b4) its hierarchical search was cut (RA3Pathfinder::ra3TakeHierCut)

	Coord3D originalDestination = *destination;
	// sanity check - if destination cell is invalid, don't bother pathing

	LocomotorSurfaceTypeMask surfaces = m_ra3LocomotorSet.getValidSurfaces();
	// CustomSageEngine (push E change 1, round 24 A 24.1.1, E1: 786940): Red Alert 3 asks its line query first, for every goal
	// (0x3E; 0x3C with AI+1084: one asked refused, RA3PushState::yieldRefused); through: the straight path (7866A0),
	// flagged (+31) when it let a friend through or with AI+1084, and scanned. A goal on another layer, or blocked and
	// stuck: as before. CSE_RA3_PUSH_E1_OLD=1: Generals' test for a goal not final, as before. (Round 25 A section 8.0: rules
	// 4 only, RA3Pathfinder::ra3E1R4; under rules 3 the path as before, ra3PathOverStandingAllies' +31)
	const Bool ra3E1 = RA3Pathfinder::ra3E1R4(getObject());
	// (e4_r28; IDA round 28 B 8.8, 28.2.2, E1 + E2: 786940 -> 6B3360) a unit blocked before (AI+400: the push's blockCount
	// > 0) with a path in hand asks with req+56 = 1: this request's line tests (the line query below and the optimizer's)
	// look at moving friends too (69BBF0's ctx+17: one not at its goal cell, not still moving, within 2 s, by 0x20); a
	// first path, an extend (6B4830) and a giving way (6B4CF0) with 0.
	// CSE_RA3_LINE_MOVING_OLD=1: never, as before
	struct RA3LineMovingScope
	{
		ObjectID m_was;
		RA3LineMovingScope( ObjectID id ) : m_was( RA3Pathfinder::get()->ra3LineMovingId() ) { RA3Pathfinder::get()->ra3SetLineMoving( id ); }
		~RA3LineMovingScope() { RA3Pathfinder::get()->ra3SetLineMoving( m_was ); }
	};
	// (786940, E1) without one in hand it is 1 too when the goal's cell is not one to stand on (69BB70 -> 6B3250); and 786940's own line
	// query has none of it (68B140's arg 5 is 0). CSE_RA3_LINE56_OLD=1: only with a path in hand, the line query too, as before
	const Bool ra3Line56New = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_LINE56_OLD") );
	Bool ra3LineMoving = ra3E1 && !RA3Pathfinder::ra3LineMovingOld() && !m_ra3Extending && ra3AskedHeldUp();
	if (ra3LineMoving && !ra3HadPath)
		ra3LineMoving = ra3Line56New && !RA3Pathfinder::get()->ra3MoverCellPassable(getObject(), *destination,
			(Int)TheTerrainLogic->getLayerForDestination(destination), RA3Pathfinder::get()->ra3SurfMask(getObject()));
	RA3LineMovingScope ra3LineMovingScope( ra3LineMoving ? getObject()->getID() : INVALID_ID );
	// (e4_bridge; only where the bridges' layers are not made, CSE_RA3_G20_LAYERS_OLD=1) under rules 4 on a map with Red Alert 3 bridges, a unit that goes
	// on the ground alone (no water, no air: a ship, an amphibious unit or an aircraft is never sent back for a line over a
	// bridge) whose line to the goal crosses a bridge's quadrangle, or whose navmesh path (the mesh has the bridges' layers)
	// goes over a bridge's layer: this request takes the way before E4. Decided for each request from its input alone (the
	// unit, its position, the goal, the bridges as they stand: a broken one has its gaps in the mesh); nothing is kept
	struct RA3BridgeScope
	{
		ObjectID m_was;
		RA3BridgeScope( ObjectID id ) : m_was( RA3Pathfinder::get()->ra3BridgeRequestId() ) { RA3Pathfinder::get()->ra3SetBridgeRequest( id ); }
		~RA3BridgeScope() { RA3Pathfinder::get()->ra3SetBridgeRequest( m_was ); }
	};
	Bool ra3NeedsBridge = FALSE;
	{
		const LocomotorSurfaceTypeMask ra3Surf = m_ra3LocomotorSet.getValidSurfaces();
		// (e6_r30; r30 A B6 9) with the bridges' layers on the 20-unit cells (rules 4, CSE_RA3_G20_LAYERS_OLD unset) no request
		// is sent this way: the 20-unit search crosses the bridges itself
		if (ra3E1 && !RA3Pathfinder::ra3G20BridgeOld() && !RA3Pathfinder::get()->ra3G20LayersBuilt() && (ra3Surf & LOCOMOTORSURFACE_GROUND) != 0
			&& (ra3Surf & (LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_AIR)) == 0
			&& getObject()->getLayer() == LAYER_GROUND && TheTerrainLogic->getLayerForDestination(destination) == LAYER_GROUND
			&& RA3Bridge::any() && RA3Pathfinder::get()->ra3Grid20On(getObject(), ra3Surf))
		{
			ra3NeedsBridge = RA3Bridge::anyCrossesLine(getObject()->getPosition(), destination);
			if (!ra3NeedsBridge && CustomSageRules::pathPart(CustomSageRules::PATH_NAVQUERY) && TheNavMesh != nullptr
				&& NavMeshSystem::kindOf(getObject()) >= 0)
			{
				Bool toNearest = FALSE;
				Path *nav = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
				if (nav != nullptr)
				{
					for (PathNode *q = nav->getFirstNode(); q != nullptr && !ra3NeedsBridge; q = q->getNext())
						if (q->getLayer() != LAYER_GROUND)
							ra3NeedsBridge = TRUE;
					deleteInstance(nav);
				}
			}
			if (ra3NeedsBridge && RA3Push::logs(getObject()))
				fprintf(stderr, "[g20] f%u %u: toward %.0f %.0f over a bridge: the way before E4\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), destination->x, destination->y);
		}
	}
	RA3BridgeScope ra3BridgeScope( ra3NeedsBridge ? getObject()->getID() : RA3Pathfinder::get()->ra3BridgeRequestId() );
	if (ra3LineMoving && RA3Push::logs(getObject()))
		fprintf(stderr, "[yield] f%u %u %s: a request with req+56 (blocked count %d): its line tests see moving friends\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), m_ra3Push.blockCount);
	// (push E change 1, round 25 A 25.1.5 (2) / (3), E1: 70D950 -> 6B4830 -> 6A61A0) an extend of a partial path Red Alert
	// 3's NORMAL search gave (the cost mode: m_ra3PathFromSearch) searches on from the old path: seeded with it from the node
	// the unit's piece of it starts at (RA3Pathfinder::ra3SeedSearch), straight into that search (no line query, no navmesh);
	// its +31 its own; none found: as any extend (the closest path, below). CSE_RA3_EXTEND_SEED_OLD=1: as before
	Bool ra3FromSearch = FALSE;
	Bool ra3SeedTried = FALSE;
	if (ra3E1 && m_ra3Extending && m_ra3PathFromSearch && m_path != nullptr && !m_isBlockedAndStuck
		&& !RA3Pathfinder::ra3ExtendSeedOld())
	{
		PathNode *segStart = nullptr;
		// (the four-switch package B, T6-2; r32 B section 6, E1 + E3: 6B4830 -> 69D770 on the raw chain's copy, then 6A61A0 from
		// its cursor) the seeds from the path's seed cursor, moved now to the unit's position on the raw chain (speed 0);
		// CSE_RA3_G20_SEED_OLD=1: the node of the piece nearest the unit (ra3PathLeft), as before
		if (RA3Pathfinder::ra3SeedCursorOn())
		{
			RA3Path::of(m_path)->ra3UpdateSeedCursor( *getObject()->getPosition() );
			segStart = RA3Path::of(m_path)->ra3SeedCursorNode();
		}
		else
			ra3PathLeft(m_path, *getObject()->getPosition(), &segStart);
		ra3SeedTried = TRUE;
		RA3Pathfinder::get()->ra3SetAllyCostMode(TRUE);
		RA3Pathfinder::get()->ra3SetWantPartial(TRUE);
		RA3Pathfinder::get()->ra3SetSeed(m_path, segStart);
		theNewPath = pathServices->findPath(getObject(), m_ra3LocomotorSet, getObject()->getPosition(), destination);
		RA3Pathfinder::get()->ra3SetSeed(nullptr, nullptr);
		RA3Pathfinder::get()->ra3SetWantPartial(FALSE);
		RA3Pathfinder::get()->ra3SetAllyCostMode(FALSE);
		const Bool seededPartial = RA3Pathfinder::get()->ra3TakePartial();
		ra3HierCut = RA3Pathfinder::get()->ra3TakeHierCut(getObject()->getID());	// (e4_r28) its route search cut again: the extend at once
		if (theNewPath != nullptr && theNewPath->getFirstNode() == nullptr)
		{
			deleteInstance(theNewPath);
			theNewPath = nullptr;
		}
		ra3Partial = theNewPath != nullptr && seededPartial;
		ra3FromSearch = theNewPath != nullptr;
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[yield] f%u %u %s: extend seeded from %.0f %.0f: %s%s%s\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
				segStart != nullptr ? segStart->getPosition()->x : 0.0f, segStart != nullptr ? segStart->getPosition()->y : 0.0f,
				theNewPath != nullptr ? "a path" : "none", ra3Partial ? " (partial)" : "",
				theNewPath != nullptr ? (theNewPath->getBlockedByAlly() ? ", flagged" : "") : "");
	}
	// CustomSageEngine (rules 4, P2 LINE_NOW) 786940's tests before its line query (ra3LineCase; requestPath's at once takes the same):
	// the goal or the unit off the map: the straight path; a layer 2-15 (the unit's or the goal's): no line query (the search
	// below); CSE_RA3_LINE_NOW_OLD=1: the line query when the goal's layer is the unit's, as before
	const Bool ra3LineNew = ra3E1 && ra3LineNowOn();
	Bool ra3Straight = FALSE;	// (7866A0) the straight path
	const Int ra3Line = ra3LineNew ? ra3LineCase(getObject(), destination) : RA3_LINE_QUERY;
	if (ra3SeedTried) {
		// (above)
	}
	else if (ra3E1 && !m_isBlockedAndStuck && (TheTerrainLogic->getLayerForDestination(destination) == getObject()->getLayer() || (ra3LineNew && ra3Line != RA3_LINE_NONE))) {
		// CustomSageEngine (rules 4, T38-1) AI+1084: one asked refused, or leaving its factory (the root in 7: 802610 / 802690; t38m's three
		// exit queries b26 = 1, E3) unless CSE_RA3_EXIT_1084_OLD=1 (ra3Ai1084). The first request in 7 comes here as any other (ra3ExitAsAny)
		const Bool ai1084 = ra3Ai1084();
		Bool passed = FALSE;
		const UnsignedInt flags = ai1084 ? 0x3C : 0x3E;
		auto ra3LineGoes = [&]() -> Bool
		{
			RA3LineMovingScope ra3LineScope( ra3Line56New ? INVALID_ID : RA3Pathfinder::get()->ra3LineMovingId() );
			return RA3Pathfinder::get()->ra3LineQuery(getObject(), *getObject()->getPosition(), originalDestination, flags, FALSE, &passed);
		};
		if (ra3Line == RA3_LINE_OFFMAP || (ra3Line == RA3_LINE_QUERY && !m_ra3LineRefused && ra3LineGoes())) {
			// (7866A0's head, E1) the path in hand ends there already (within 0.5, in 3-D): it stays as it is, nothing is delivered (no new
			// curve, no scan, AI+0x184, +0x190 and +0x43A as they are). CSE_RA3_SAMEPATH_KEEP_OLD=1: made anew, as before
			if (ra3Held != nullptr && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SAMEPATH_KEEP_OLD") ) && ra3LeadsTo( ra3Held, destination ))
			{
				m_path = ra3Held;
				ra3Held = nullptr;
				m_ra3PathPartial = ra3HeldPartial;
				m_locomotorGoalType = ra3HeldGoalType;
				m_locomotorGoalData = ra3HeldGoalData;
				s_ra3SamePathKept = TRUE;
				TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
				return TRUE;
			}
			ra3Straight = TRUE;
			// the straight path (computeQuickPath's two nodes), handed over below as the others are (the curve, the goal
			// on the path, the scan: 70D310)
			// (7866A0, E1: KindOf AIRCRAFT and not PROJECTILE -> 6A56E0) an aircraft that rolls goes round the tall buildings on its way as one
			// that flies. CSE_RA3_STRAIGHT_AIRCRAFT_OLD=1: straight through, as before
			if (getObject()->isKindOf( KINDOF_AIRCRAFT ) && !getObject()->isKindOf( KINDOF_PROJECTILE ) && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_STRAIGHT_AIRCRAFT_OLD") ))
				theNewPath = TheAI->pathfinder()->getAircraftPath( getObject(), destination );
			else
			{
				theNewPath = Path::create();
				theNewPath->prependNode( destination, LAYER_GROUND );
				Coord3D from = *getObject()->getPosition();
				from.z = destination->z;
				theNewPath->prependNode( &from, getObject()->getLayer() );
				theNewPath->getFirstNode()->setNextOptimized(theNewPath->getFirstNode()->getNext());
			}
			theNewPath->setBlockedByAlly(passed || ai1084);
			if (RA3Push::logs(getObject()))
				fprintf(stderr, "[yield] f%u %u %s: line query 0x%X through%s\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), flags,
					(passed || ai1084) ? ", flagged" : "");
		}
	}
	// (786940, E1) its layer or the goal's 2 to 15: never straight there, the search alone, whatever the way is for. Ours asked our cells of 10, which
	// this game has none of, and they answer yes: a way to shoot from went off the bridge's side. CSE_RA3_BRIDGE_STRAIGHT_OLD=1: so, as before
	else if (!(ra3LineNew && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_STRAIGHT_OLD") )) && !m_isFinalGoal && TheAI->pathfinder()->isLinePassable( getObject(), surfaces,
			getObject()->getLayer(), *getObject()->getPosition(), originalDestination, false, true)) {
		ra3DropHeld();	// (P-D (4) EMPTYPATH)
		return computeQuickPath(destination);
	}

	// (P2 LINE_NOW) requestPath served this one at once for its line: computePath's line test must have said so too (else
	// it searches in the request; a log, nothing else)
	if (s_ra3LineNowFor == getObject()->getID() && theNewPath == nullptr)
		fprintf(stderr, "[linenow] f%u %u %s: MISMATCH: served at once but computePath's line test refused\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str());
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(destination);
	// CustomSageEngine (rules 4, SG2 11-22, E30; IDA r27 gp27.c 786940, w27.c 6B26E0, r18 fsm_child.c 801F90 / 7F51E0, E1;
	// claude_docs/r37_result_A.md 2.7) the original has no navmesh: a goal Generals' cells refuse goes to the 20-unit search as
	// any other for a unit it serves (the goal snapped first: 690F20 / pick with 696FC0), whose failure gives its best cell's
	// partial path (6B26E0), not (C3)'s navmesh line (nor SURFGOAL (b)'s cut of it). A unit the 20-unit search does not serve
	// keeps (C3) and (b): none of Red Alert 3's (ra3Grid20On). At first a goal on a bridge's layer, or under a bridge's deck, kept (C3) too
	// (t30_bridge: the scenario's order on the
	// deck (z 280) reaches 85 at z 80, layer 1, and our search's extend backs it off to the bridge's end; sg2_rows G-11 /
	// G-16).
	// CSE_RA3_NAVMESH_GOAL_OLD=1: (C3) for every unit, as before
	// CustomSageEngine (rules 4, bridge package 2, E45 11-24; CSE_RA3_DECK_GOAL_OLD; claude_docs/bridge2_plan_1123.md, bridge2_1124.md)
	// no longer: a goal on a bridge's layer (2..14; the layers built) goes to the 20-unit layered search as
	// any other, not (C3). The original has no navmesh: t38d (E3, 4 / 4: units in the water ordered onto bridge 1's deck: the
	// goal kept on the bridge's layer at z 280, no line query, the NORMAL search, which failed, its partial path (6B26E0)) and
	// t22e (E3: two dogs in the water under the deck ordered onto it went round to the south ramp and stopped on the deck at the
	// clicked cell's centre, z 280; no stop under the click). A ground goal under a deck too (DECKSHADE_GOAL, below).
	// CSE_RA3_DECK_GOAL_OLD=1 (or the layers not built, CSE_RA3_G20_LAYERS_OLD=1): a goal on a bridge's layer keeps (C3)
	const Bool ra3NoC3 = ra3E1 && RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3NavMeshGoalOld() && !m_isBlockedAndStuck
		// (786940, E1: one search, whatever is over the goal) CSE_RA3_DECKSHADE_GOAL_OLD=1: a goal under a deck by the navmesh, as before
		&& (destinationLayer == LAYER_GROUND ? ( TheTerrainLogic->findBridgeAt(destination) == nullptr || ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_DECKSHADE_GOAL_OLD") ) )
			: (destinationLayer > LAYER_GROUND && !RA3Pathfinder::ra3DeckGoalOld()
				// (693DE0, E1: 2 to 15 are all bridges', the last one too) CSE_RA3_BRIDGE15_OLD=1: 15 is the walls', as before
				&& (destinationLayer < LAYER_WALL || (!RA3Pathfinder::get()->ra3Map10() && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_BRIDGE15_OLD") )))
				&& RA3Pathfinder::get()->ra3G20LayersBuilt()))	// (bridge package 2, DECK_GOAL: above)
		&& RA3Pathfinder::get()->ra3Grid20On(getObject(), m_ra3LocomotorSet.getValidSurfaces(), TRUE)
		&& !RA3Pathfinder::get()->ra3G20FallbackOn(getObject(), destination);
	if (ra3NoC3 && destinationLayer != LAYER_GROUND && theNewPath == nullptr && !ra3SeedTried && RA3Push::logs(getObject()))
		fprintf(stderr, "[deckgoal] f%u %u %s: goal %.2f %.2f %.1f on layer %d: the 20-unit search, not (C3)%s\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), destination->x, destination->y, destination->z,
			(int)destinationLayer, "");
	if (theNewPath != nullptr || ra3SeedTried)
	{
		// (push E change 1) the line query's straight path, or the extend's seeded search (above)
	}
	else if (!ra3NoC3	// (SG2, NAVMESH_GOAL: above)
		&& TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, destinationLayer, m_ra3LocomotorSet,
			destination ) == FALSE)
	{
		theNewPath = nullptr;
		// (C3) a goal where the unit cannot stand (a ship's on the shore): the navmesh's nearest point, if it has one near;
		// else the grid's closest path searches (for ships: often the whole sea). CSE_NAVMESH_INVALIDGOAL_OLD=1: the grid
		const Bool s_invalidGoalOld = CSE_LOGIC_ENV("CSE_NAVMESH_INVALIDGOAL_OLD") && CSE_LOGIC_ENV("CSE_NAVMESH_INVALIDGOAL_OLD")[0] == '1';
		if (!s_invalidGoalOld && CustomSageRules::pathPart(CustomSageRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& NavMeshSystem::kindOf(getObject()) >= 0 && NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(destinationLayer) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			theNewPath = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
			// CustomSageEngine (rules 4, pt1 11-22, E14; CSE_RA3_INVALIDGOAL_SURF_OLD) a path ending on a cell the unit's surfaces
			// cannot use (the navmesh's near search: the goal itself) cut before it (RA3Pathfinder::ra3HoldPathToSurfaces)
			theNewPath = RA3Pathfinder::get()->ra3HoldPathToSurfaces(getObject(), theNewPath);
			if (theNewPath != nullptr)
			{
				theNewPath->markOptimized();
				m_retryPath = true;
			}
		}
	}
	else if (ra3E1 && !m_isBlockedAndStuck && (destinationLayer == LAYER_GROUND || RA3Pathfinder::get()->ra3G20LayersBuilt())
		&& RA3Pathfinder::get()->ra3Grid20On(getObject(), m_ra3LocomotorSet.getValidSurfaces(), TRUE)
		&& !RA3Pathfinder::get()->ra3G20FallbackOn(getObject(), destination))
	{
		// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 A section 8, rules 4): the line query refused, Red Alert 3's
		// NORMAL search (6B3150) on its 20-unit cells with its optimizer (RA3Pathfinder::ra3Grid20Search): no navmesh, no band
		// test; capped: its best cell's path, partial (extended as P0-5's). None: the closest path below.
		// CSE_RA3_GRID20_OLD=1: as before (the navmesh, then the band's grid search)
		// (23, CSE_RA3_PATCH_SEARCH_OLD; 786940, E1) held up before (AI+400) with a path in hand, and the goal's cell one it can be on (69BB70):
		// the way back onto that path (6B3360, type 5) in place of a new one; none: the path stays (70D310)
		Path *const inHand = m_path != nullptr ? m_path : ra3Held;
		const Bool patch = RA3Pathfinder::ra3PatchSearchOn() && !m_ra3Extending && ra3AskedHeldUp() && inHand != nullptr
			&& RA3Pathfinder::get()->ra3MoverCellPassable(getObject(), *destination, (Int)destinationLayer, RA3Pathfinder::get()->ra3SurfMask(getObject()));
		RA3Pathfinder::get()->ra3SetAllyCostMode(TRUE);
		RA3Pathfinder::get()->ra3SetWantPartial(TRUE);
		Path *grid = patch ? RA3Pathfinder::get()->ra3G20Patch(getObject(), m_ra3LocomotorSet.getValidSurfaces(), inHand)
			: pathServices->findPath(getObject(), m_ra3LocomotorSet, ra3PathFrom(), destination);
		RA3Pathfinder::get()->ra3SetWantPartial(FALSE);
		RA3Pathfinder::get()->ra3SetAllyCostMode(FALSE);
		const Bool gridPartial = RA3Pathfinder::get()->ra3TakePartial();
		ra3HierCut = RA3Pathfinder::get()->ra3TakeHierCut(getObject()->getID());	// (e4_r28) its route search cut: the extend at once
		if (grid != nullptr && grid->getFirstNode() == nullptr)
		{
			deleteInstance(grid);
			grid = nullptr;
		}
		// (6A3CD0; 6AD3A0's callers, E2) the way back onto the old path (ra3G20Patch) is not rounded; ring 2 straightens it as it goes.
		// CSE_RA3_PATCH_CURVE_OLD=1: rounded as any
		if (patch && grid != nullptr && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_PATCH_CURVE_OLD") ))
			RA3Path::of(grid)->ra3KeepAsIs( TRUE );
		theNewPath = grid;
		ra3Partial = grid != nullptr && gridPartial;
		ra3FromSearch = grid != nullptr;
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[yield] f%u %u %s: grid20 search: %s%s%s (count %d)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
				grid != nullptr ? "a path" : "none", ra3Partial ? " (partial)" : "",
				grid != nullptr && grid->getBlockedByAlly() ? ", flagged" : "", RA3Pathfinder::get()->ra3SearchCount());
	}
	else
	{
		// compute a ground-based path
		// CustomSageEngine nav redesign P2-3: the Detour navmesh serves the query first;
		// any miss falls through to the grid pathfinder exactly as before.
		// (B1, pathfinding bug 5) The navmesh is the ground layer's land: only
		// for units that go on land alone, on the ground layer both ends; a unit
		// blocked and stuck keeps the grid's patched path.
		// (C3) and the water's: ships and amphibious units too (CSE_NAVMESH_WATER_OLD=1: land alone, as before)
		const Bool s_navWaterOld = CSE_LOGIC_ENV("CSE_NAVMESH_WATER_OLD") && CSE_LOGIC_ENV("CSE_NAVMESH_WATER_OLD")[0] == '1';
		if (CustomSageRules::pathPart(CustomSageRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& (s_navWaterOld ? surfaces == LOCOMOTORSURFACE_GROUND : NavMeshSystem::kindOf(getObject()) >= 0)
			&& NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(destinationLayer) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			theNewPath = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
			if (theNewPath != nullptr)
				theNewPath->markOptimized();
			// CustomSageEngine (rules 4, M3; round 17 fresh check: 70CD00 scans only a path flagged blocked by an ally; test11 crowd
			// / S2 and test12 B, E3: the original goes round standing friends where it can and asks them to give way where it
			// cannot): the navmesh does not see units, so its path over a standing friend
			// (RA3Pathfinder::ra3PathOverStandingAllies) is planned on the grid instead, whose cells of standing friends cost
			// 3 x COST_DIAGONAL more and which flags the path blocked by an ally only when it goes over them; the grid
			// finding none, the navmesh's path stays, so flagged. Only with Red Alert 3's giving way (ra3YieldOn)
			// The cost (3 x COST_DIAGONAL a cell, Generals' grid's) is ours: round 18 (18.2.1) found none in the original, nor
			// that it routes round standing friends (only test11 / test12 B, E3, by their outcome). CSE_RA3_PLAN_ALLY_COST_OFF=1:
			// the navmesh's path as it is (never flagged: no scan on it)
			const Bool s_planCostOff = CSE_LOGIC_ENV("CSE_RA3_PLAN_ALLY_COST_OFF") && CSE_LOGIC_ENV("CSE_RA3_PLAN_ALLY_COST_OFF")[0] == '1';
			// CustomSageEngine (push E change 1, round 24 A 24.1.2 / section 7.2, E1 + E2): the line query said no; the original's
			// NORMAL search (6B3150) never lets friends block: they cost (+50, +30 a claimed goal) and mark the cells; its
			// optimizer (6ADDD0, 0x3C) straightens past lower-priority ones (+31 when it does). Ours: the navmesh's path when
			// its band holds no standing friend (RA3Pathfinder::ra3BandHasStandingFriends), else the grid's search in the cost
			// mode with Red Alert 3's optimizer; none: the navmesh's, flagged (as E); a capped one: partial, extended (P0-5)
			if (theNewPath != nullptr && !toNearest && ra3E1)
			{
				if (RA3Pathfinder::get()->ra3BandHasStandingFriends(getObject(), theNewPath))
				{
					RA3Pathfinder::get()->ra3SetAllyCostMode(TRUE);
					RA3Pathfinder::get()->ra3SetWantPartial(TRUE);
					Path *grid = pathServices->findPath(getObject(), m_ra3LocomotorSet, getObject()->getPosition(), destination);
					RA3Pathfinder::get()->ra3SetWantPartial(FALSE);
					RA3Pathfinder::get()->ra3SetAllyCostMode(FALSE);
					const Bool gridPartial = RA3Pathfinder::get()->ra3TakePartial();
					ra3HierCut = RA3Pathfinder::get()->ra3TakeHierCut(getObject()->getID());	// (e4_r28) its route search cut: the extend at once
					const Bool useGrid = grid != nullptr && grid->getFirstNode() != nullptr;
					if (RA3Push::logs(getObject()))
						fprintf(stderr, "[yield] f%u %u %s: standing friends in the band: %s%s%s (count %d)\n", TheGameLogic->getFrame(),
							(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
							useGrid ? "grid" : "no grid path, the navmesh's flagged", useGrid && gridPartial ? " (partial)" : "",
							useGrid ? (grid->getBlockedByAlly() ? ", flagged" : ", round them") : "", RA3Pathfinder::get()->ra3SearchCount());
					if (useGrid)
					{
						deleteInstance(theNewPath);
						theNewPath = grid;
						ra3Partial = gridPartial;
						ra3FromSearch = TRUE;
					}
					else
					{
						if (grid != nullptr)
							deleteInstance(grid);
						theNewPath->setBlockedByAlly(TRUE);
					}
				}
			}
			else if (theNewPath != nullptr && !toNearest && !s_planCostOff && ra3YieldOn()
				&& RA3Pathfinder::get()->ra3PathOverStandingAllies(getObject(), theNewPath))
			{
				Path *grid = pathServices->findPath(getObject(), m_ra3LocomotorSet, getObject()->getPosition(), destination);
				const Bool useGrid = grid != nullptr && grid->getFirstNode() != nullptr;
				if (RA3Push::logs(getObject()))
					fprintf(stderr, "[yield] f%u %u %s: path over standing friends: %s\n", TheGameLogic->getFrame(),
						(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
						useGrid ? (grid->getBlockedByAlly() ? "grid, through them" : "grid, round them") : "no grid path, through them");
				if (useGrid)
				{
					deleteInstance(theNewPath);
					theNewPath = grid;
				}
				else
				{
					if (grid != nullptr)
						deleteInstance(grid);
					theNewPath->setBlockedByAlly(TRUE);
				}
			}
			// (C2) the goal cannot be reached: the path goes to the nearest point; try again later, as after the grid's
			// closest path
			if (toNearest)
				m_retryPath = true;
			// (2026-11-02) just out of its factory, in a pocket its own base closes in: the grid only through the
			// building to just beyond it (NavMeshSystem::findPocketExit), the navmesh on from there; before, the grid
			// searched the whole way (about 18000 cells, 40-50 ms: the rules-3 baseline's worst frames).
			// CSE_NAVMESH_POCKET_EXIT_OLD=1: the grid the whole way, as before
			const Bool s_pocketExitOld = CSE_LOGIC_ENV("CSE_NAVMESH_POCKET_EXIT_OLD") && CSE_LOGIC_ENV("CSE_NAVMESH_POCKET_EXIT_OLD")[0] == '1';
			Coord3D exitPos;
			if (theNewPath == nullptr && !s_pocketExitOld && getIgnoredObstacleID() != INVALID_ID
				&& TheNavMesh->findPocketExit(getObject(), getObject()->getPosition(), destination, &exitPos))
			{
				Path *out = pathServices->findPath(getObject(), m_ra3LocomotorSet, getObject()->getPosition(), &exitPos);
				if (out != nullptr && out->getFirstNode() != nullptr)
				{
					Bool onNearest = FALSE;
					Path *on = TheNavMesh->findPath(getObject(), &exitPos, destination, &onNearest);
					if (on != nullptr && on->getFirstNode() != nullptr)
					{
						for (PathNode *n = on->getFirstNode()->getNext(); n != nullptr; n = n->getNext())
							out->appendNode(n->getPosition(), n->getLayer());
						out->markOptimized();
						theNewPath = out;
						out = nullptr;
						if (onNearest)
							m_retryPath = true;
						static const Bool s_exitLog = getenv("CSE_NAVMESH_STATS") && getenv("CSE_NAVMESH_STATS")[0] == '2';
						if (s_exitLog)
							fprintf(stderr, "[navexit] f%u %s %u: out of its pocket at %.0f %.0f, on to %.0f %.0f\n", TheGameLogic->getFrame(),
								getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), exitPos.x, exitPos.y,
								destination->x, destination->y);
					}
					if (on != nullptr)
						deleteInstance(on);
				}
				if (out != nullptr)
					deleteInstance(out);
			}
		}
		if (theNewPath == nullptr)
		{
			if (m_isBlockedAndStuck) {
				theNewPath = pathServices->patchPath( getObject(), m_ra3LocomotorSet,
					getPath(), m_isBlockedAndStuck);
			}	else {
				// CustomSageEngine (P0-5 path cap, rules 4): Red Alert 3's NORMAL search may give a partial path (6B26E0)
				RA3Pathfinder::get()->ra3SetWantPartial( TRUE );
				theNewPath = pathServices->findPath( getObject(), m_ra3LocomotorSet, getObject()->getPosition(),
					destination);
				RA3Pathfinder::get()->ra3SetWantPartial( FALSE );
				const Bool ra3FindPartial = RA3Pathfinder::get()->ra3TakePartial();
				ra3Partial = theNewPath != nullptr && ra3FindPartial;
				// (round 25 C b4) its hierarchical search was cut and kept: the extend at once
				ra3HierCut = RA3Pathfinder::get()->ra3TakeHierCut( getObject()->getID() );
			}
		}
	}
	// CustomSageEngine (P0-5 path cap, p05f gap ii; the user's decision of 2026-11-07): an extend toward a goal the main search
	// cannot reach (its quick test says no way, so it gives none) takes the closest path too, as the first request did;
	// the partial path stays meanwhile. Before, the extend found none and the unit stopped at the first partial path's
	// end (naval: the Naginata 415 from mk). CSE_RA3_PATHCAP_EXTEND_OLD=1: as before
	const Bool ra3ExtendOld = CSE_LOGIC_ENV("CSE_RA3_PATHCAP_EXTEND_OLD") && CSE_LOGIC_ENV("CSE_RA3_PATHCAP_EXTEND_OLD")[0] == '1';
	// CustomSageEngine (P-B PF-09; CSE_RA3_GENERALS_ZONES_OLD) without Generals' zones the closest path searches our cells without them
	// (Pathfinder::findClosestPath: no hierarchical search). A unit the 20-unit search serves comes here only when that search
	// gave nothing (6B1820's back-off and the partial path came first), with CSE_RA3_CLOSEST_FALLBACK_OLD=1: the original gives no path then (pbs2: a
	// miner's dock goal the 20-unit search cannot reach, powers6 line 88, needed it)
	// (P-D (4) EMPTYPATH) a unit with its path held aside has one in hand: no closest path for it (the original delivers none)
	// CustomSageEngine (rules 4, the pathfinding small package, E49 11-27, the user's decision of 11-27; claude_docs/pf3_1127.md) the
	// 20-unit search served this request and gave no path for want of a best cell (6B26E0 gp27.c 4802-4913: this+204 0 -> no
	// path, E1; RA3Pathfinder::ra3TakeG20NoBest: 1, 2 when its count had reached the cap):
	// - an extend, CSE_RA3_EXTEND_NONE_KEEP_OLD unset: no closest path (p05f gap ii, above, undone for it); the path in hand
	//   stays as it was, partial still (below), followed, and its extend asked for again by the move step's 600 rule
	//   (ra3PathStepped). 6B4830 swaps in a path found only (E1). t22e (E3; claude_docs/r39_result_A_p2.md section 6): the dog
	//   A's extends found no best cell in 11 frames running (f1937-1947, n 500-503), its path kept, the dog swimming on along
	//   it; one again at f1948; up the south ramp, on the deck at f2310. =1: the closest path, as before
	// - a new request with no path in hand (none held aside: EMPTYPATH's above), its search at the cap,
	//   CSE_RA3_NEWREQ_FAIL_IDLE_OLD unset: no closest path, no path; the move fails, the unit idle. t21r5 f7102 (E3;
	//   claude_docs/r39_result_B_p2.md section 7.1): the Guardian 1002 ordered into deep water: the NORMAL search n 501, best 0,
	//   no partial path, no extend, 85 failed (999998 -> 0), it stayed at (1001, 1341). Below the cap (as the start's box
	//   refused: pbs2, powers6 line 88): the closest path only with CSE_RA3_CLOSEST_FALLBACK_OLD=1. =1: the closest path, as before
	const Int ra3NoBest = RA3Pathfinder::get()->ra3TakeG20NoBest();
	const Bool ra3NoBestR4 = theNewPath == nullptr && ra3NoBest != 0 && RA3Pathfinder::ra3Rules4Game();
	const Bool ra3ExtendKeep = ra3NoBestR4 && m_ra3Extending && !ra3ExtendOld
		&& !(CSE_LOGIC_ENV("CSE_RA3_EXTEND_NONE_KEEP_OLD") && CSE_LOGIC_ENV("CSE_RA3_EXTEND_NONE_KEEP_OLD")[0] == '1');
	const Bool ra3NewFailIdle = ra3NoBestR4 && ra3NoBest == 2 && !m_ra3Extending && m_path == nullptr && ra3Held == nullptr
		&& !(CSE_LOGIC_ENV("CSE_RA3_NEWREQ_FAIL_IDLE_OLD") && CSE_LOGIC_ENV("CSE_RA3_NEWREQ_FAIL_IDLE_OLD")[0] == '1');
	{
		static const Bool s_pf3Log = getenv("CSE_RA3_PF3_LOG") != nullptr;	// (a log, not a logic switch)
		if (ra3NoBestR4 && (s_pf3Log || RA3Push::logs(getObject())))
			fprintf(stderr, "[pf3] f%u %u %s at %.1f %.1f to %.1f %.1f: %s, no best cell (%s): %s\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), getObject()->getPosition()->x,
				getObject()->getPosition()->y, destination->x, destination->y, m_ra3Extending ? "an extend"
				: (m_path != nullptr || ra3Held != nullptr ? "a new request, a path in hand" : "a new request"),
				ra3NoBest == 2 ? "at the cap" : "below the cap", ra3ExtendKeep ? "no closest path, the path in hand kept"
				: (ra3NewFailIdle ? "no closest path, no path (the move fails)" : "as before"));
	}
	// (786940 -> 6B3150 / 6B3250 -> 70D310, E1) one search and no other after it: it gave nothing, there is no path (an extend, 6B4830:
	// the one in hand stays, unfinished as it was). CSE_RA3_CLOSEST_FALLBACK_OLD=1: the closest path on our 10-unit cells, as before
	const Bool ra3NoClosest = theNewPath == nullptr && ra3E1 && !m_isBlockedAndStuck && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_CLOSEST_FALLBACK_OLD") )
		&& RA3Pathfinder::get()->ra3Grid20On(getObject(), m_ra3LocomotorSet.getValidSurfaces(), TRUE)
		&& !RA3Pathfinder::get()->ra3G20FallbackOn(getObject(), destination);
	if (theNewPath==nullptr && !ra3NoClosest && !ra3ExtendKeep && !ra3NewFailIdle && ((m_path==nullptr && ra3Held==nullptr) || (m_ra3Extending && !ra3ExtendOld))) {
		Real pathCostFactor = 0.0f;
		theNewPath = pathServices->findClosestPath( getObject(), m_ra3LocomotorSet, getObject()->getPosition(),
			destination, m_isBlockedAndStuck, pathCostFactor, FALSE );
		m_retryPath = true;
		const Bool ra3ClosestCut = RA3Pathfinder::get()->ra3TakePartial();	// (CustomSageEngine P0-5 path cap) cut by the cap
		ra3Partial = theNewPath != nullptr && ra3ClosestCut;
		// CustomSageEngine (rules 4, SG2 11-22, E30; CSE_RA3_CLOSEST_SURF_OLD; IDA r27 w27.c 6B26E0, E1: the original's partial
		// path holds only expanded cells, each through 696FC0) the closest path, ending on a 20-unit cell the unit's surfaces
		// cannot use, cut before the first such cell (RA3Pathfinder::ra3HoldPathToSurfaces; t21r5 step 3 f5637: our hydrofoil's
		// into a type 1 cell, the original's stop at the deep water's edge, E3); none left: no path
		theNewPath = RA3Pathfinder::get()->ra3HoldPathToSurfaces(getObject(), theNewPath, TRUE);
		if (theNewPath == nullptr)
			ra3Partial = FALSE;
	}
	// (P-D (4) EMPTYPATH) the path held aside: dropped for a new one (below, as before), else put back (70D310)
	if (ra3Held != nullptr)
	{
		m_path = ra3Held;
		ra3Held = nullptr;
		if (theNewPath == nullptr)
		{
			m_ra3PathPartial = ra3HeldPartial;
			m_locomotorGoalType = ra3HeldGoalType;
			m_locomotorGoalData = ra3HeldGoalData;
			m_ra3Push.blockCount = 0;
			m_ra3Push.blockedMark = FALSE;
			s_ra3EmptyKept = TRUE;
			static const Bool s_emptyLog = getenv("CSE_RA3_EMPTYPATH_LOG") != nullptr;	// (a log, not a logic switch)
			if (s_emptyLog || RA3Push::logs(getObject()))
				fprintf(stderr, "[emptypath] f%u %u %s at %.1f %.1f: none to %.1f %.1f, the path in hand to %.1f %.1f kept (70D310)\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
					getObject()->getPosition()->x, getObject()->getPosition()->y, destination->x, destination->y,
					m_path->getLastNode() != nullptr ? m_path->getLastNode()->getPosition()->x : 0.0f,
					m_path->getLastNode() != nullptr ? m_path->getLastNode()->getPosition()->y : 0.0f);
		}
	}
	TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	ra3AsAsked.end();
	// CustomSageEngine (diagnosis, 2026-11-04): CSE_PATH_LOG=<object ID>: each path computePath gives that unit, with the layer of
	// each node ("[pathlog]"); only prints
	static const UnsignedInt s_pathLogId = getenv("CSE_PATH_LOG") ? (UnsignedInt)atoi(getenv("CSE_PATH_LOG")) : 0u;
	if (s_pathLogId != 0u && (UnsignedInt)getObject()->getID() == s_pathLogId)
	{
		const Coord3D *p = getObject()->getPosition();
		Int count = 0;
		for (PathNode *n = theNewPath != nullptr ? theNewPath->getFirstNode() : nullptr; n != nullptr; n = n->getNext())
			++count;
		fprintf(stderr, "[pathlog] f%u %u state %d at %.0f %.0f %.0f layer %d to %.0f %.0f %.0f (layer %d)%s%s, %d nodes:",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)getCurrentStateID(), p->x, p->y, p->z,
			(int)getObject()->getLayer(), originalDestination.x, originalDestination.y, originalDestination.z,
			(int)TheTerrainLogic->getLayerForDestination(&originalDestination), theNewPath == nullptr ? " none" : "",
			m_retryPath ? " retry" : "", count);
		Int k = 0, lastLayer = -1;
		for (PathNode *n = theNewPath != nullptr ? theNewPath->getFirstNode() : nullptr; n != nullptr; n = n->getNext(), ++k)
			if (k % 8 == 0 || n->getNext() == nullptr || (int)n->getLayer() != lastLayer)
			{
				fprintf(stderr, " %d(%.0f %.0f L%d)", k, n->getPosition()->x, n->getPosition()->y, (int)n->getLayer());
				lastLayer = (int)n->getLayer();
			}
		fprintf(stderr, "\n");
	}
	if (theNewPath) {
		const LocoGoalType ra3GoalBefore = m_locomotorGoalType;
		const Coord3D ra3GoalDataBefore = m_locomotorGoalData;
		// destroy previous path
		destroyPath();
		m_path = theNewPath;
		if (!m_ra3Extending)
			ra3NotePathRequest();
		// (the four-switch package B; r32 B R32-08 4: 6B4830) an extend's path: its cursor the head, t 0, then 69D770 with the
		// unit's position (no speed: no 600 rule)
		if (m_ra3Extending && RA3Pathfinder::ra3SeedCursorOn() && ra3E1)
		{
			RA3Path::of(m_path)->ra3ResetCursor();
			RA3Path::of(m_path)->ra3UpdateCursor( *getObject()->getPosition(), TRUE );
		}
		// CustomSageEngine (P0-5 path cap, rules 4): a partial path is asked for again near its end (ra3MaybeExtendPath), for the
		// goal asked now; one ending where the unit is (no way on) is taken as complete
		// (e4_r28, the coordinator's (c); off in a rules-4 game: RA3Pathfinder::ra3G20NoteStuck) a 20-unit search's path: one such turns the
		// unit's requests toward this goal to the way before E4, asked again at once; any other clears the net
		// (e5_r29) the 20-unit search's path (not the net's, not a bridge's)
		const Bool ra3G20Searched = ra3E1 && ra3FromSearch
			&& RA3Pathfinder::get()->ra3Grid20On(getObject(), m_ra3LocomotorSet.getValidSurfaces(), TRUE)
			&& !RA3Pathfinder::get()->ra3G20FallbackOn(getObject(), &originalDestination);
		const Bool ra3G20Path = ra3G20Searched && !RA3Pathfinder::ra3G20FallbackOld();
		Bool ra3G20Stuck = FALSE;
		// (e5_r29; IDA round 29 A 29.1.3, E1: 6B26E0 has no distance rule) the 20-unit search's partial path is complete only
		// as 6B26E0 / 6988B0 say (RA3Pathfinder::ra3Grid20Search) with CSE_RA3_G20_COMPLETE_OLD=0: no 40 here (off by default:
		// within 40 of the unit too, and the net, as before). Complete by 6B26E0 (its best cell the old path's end:
		// no way on found) sets the net off where there is one (CSE_RA3_G20_NET_OLD=1). CSE_RA3_G20_FALLBACK_OLD=1: never
		if (ra3G20Searched && !RA3Pathfinder::ra3G20CompleteOld() && RA3Pathfinder::get()->ra3TakeG20NoProgress())
			ra3G20Stuck = TRUE;
		if (ra3Partial && theNewPath->getLastNode() != nullptr && (!ra3G20Searched || RA3Pathfinder::ra3G20CompleteOld()))
		{
			const Coord3D *end = theNewPath->getLastNode()->getPosition();
			const Coord3D *at = getObject()->getPosition();
			const Real ex = end->x - at->x;
			const Real ey = end->y - at->y;
			if (ex * ex + ey * ey <= RA3_PATH_EXTEND_DIST * RA3_PATH_EXTEND_DIST)
			{
				ra3Partial = FALSE;
				ra3G20Stuck = TRUE;
			}
		}
		if (ra3G20Path && RA3Pathfinder::get()->ra3G20NoteStuck(getObject(), &originalDestination, ra3G20Stuck))
		{
			ra3Partial = TRUE;	// (the net: asked again at once, the way before E4: not seeded, the navmesh's first)
			ra3HierCut = TRUE;
			ra3FromSearch = FALSE;
			if (RA3Push::logs(getObject()))
				fprintf(stderr, "[g20] f%u %u: the 20-unit search is stuck (its partial path ends where the unit is): the way before E4 toward %.0f %.0f\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), originalDestination.x, originalDestination.y);
		}
		m_ra3PathPartial = ra3Partial;
		m_ra3PathFromSearch = ra3Partial && ra3FromSearch;	// (push E change 1: its extend is seeded)
		m_ra3ExtendNow = ra3Partial && ra3HierCut;	// (round 25 C b4)
		// (70D950 -> 6B4830, E1) one that waits in ring 1 gets the path longer that it has when its turn comes, a new one too, be it whole or not.
		// CSE_RA3_RING_ANY_PATH_OLD=1: a new path takes it out, as before
		if (RA3Pathfinder::ra3ExtendRingOn() && RA3Pathfinder::get()->ra3InRing1( getObject()->getID() )
			&& ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_RING_ANY_PATH_OLD") ))
		{
			m_ra3ExtendNow = TRUE;
			m_ra3PathFromSearch = ra3FromSearch && ra3G20Searched;
			m_ra3ExtendGoal = originalDestination;
		}
		// (e5_r29; r29 A 29.1.1 (1), E1: 6ABD90 -> 6D9200) the 20-unit route search cut: its extend in ring 1, this frame while
		// the frame's count is under its budget, the path partial or not (6D9200 is the cut's; 6B4830 extends any path: seeded,
		// toward this goal). Unless CSE_RA3_ROUTE_RESUME_OLD=1 (on by default in a rules-4 game since the four-switch package B;
		// =1: a partial path's, through the queue, as before)
		if (ra3HierCut && ra3FromSearch && ra3G20Searched && RA3Pathfinder::ra3Ring1On())
		{
			m_ra3ExtendNow = TRUE;
			m_ra3PathFromSearch = TRUE;
			m_ra3ExtendGoal = originalDestination;
			RA3Pathfinder::get()->ra3PushRing1(getObject()->getID());
		}
		if (ra3Partial)
		{
			m_ra3ExtendGoal = originalDestination;
			m_retryPath = true;
		}
		if (m_ra3CurLocomotor && m_ra3CurLocomotor->isUltraAccurate() && !ra3ExactEndLate()) {
			// Move exactly to the destination.  Normal ground pathfinding moves to a gridded location.
			theNewPath->updateLastNode(&originalDestination);
		}
		// CustomSageEngine (IDA round 14, 14.4.1) Red Alert 3: a path with straight lines stops it if too sharp a step ahead
		if (m_ra3CurLocomotor)
			m_ra3CurLocomotor->ra3NewPath(getObject(), m_path);
		if (!m_ra3Extending && ra3ExactEndLate())
			ra3ExactEnd();
		// (P-D PF-04) the curve written into the path there (the original's 6AD3A0 comes before 6B4830): an extend's cursor put
		// on it again as 6B4830 puts it (the head, t 0, then 69D770 with the unit's position, no speed), the mover's with it
		if (m_ra3Extending && RA3Pathfinder::ra3SeedCursorOn() && ra3E1 && RA3Path::of(m_path)->ra3Curved())
		{
			RA3Path::of(m_path)->ra3ResetCursor();
			RA3Path::of(m_path)->ra3UpdateCursor( *getObject()->getPosition(), TRUE );
			if (m_ra3Mover != nullptr)
				m_ra3Mover->ra3TakeCursor( m_path );
		}
		// (7866A0 -> 6A0A10, 6B1F50, E1) ring 2 works on a searched path alone: this one's request has no object (its +0x3C, +0xC 0).
		// CSE_RA3_STRAIGHT_RING2_OLD=1: on it too, as before
		if (ra3Straight && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_STRAIGHT_RING2_OLD") ))
			RA3Path::of(m_path)->ra3SetRing2Done();
		setLocomotorGoalPositionOnPath();
		// (70D310, E1) but for one made longer: 70D950 hands over the very path it has, and what the locomotor makes for (AI vt+604) is not touched
		if (m_ra3Extending && ra3RequestStepsOn())
		{
			m_locomotorGoalType = ra3GoalBefore;
			m_locomotorGoalData = ra3GoalDataBefore;
		}
 		if( ra3AsksRoom())// If I don't collide with things, I don't need to tell them to get out of the way
			TheAI->pathfinder()->moveAllies(getObject(), theNewPath);
	} else {
		// CustomSageEngine (P0-5 path cap): an extend that found none: the partial path is all there is (no more extends)
		// (the pathfinding small package, CSE_RA3_EXTEND_NONE_KEEP_OLD unset: above) one the 20-unit search found no best cell
		// for: as it was (partial, extended again)
		if (m_ra3Extending && !ra3ExtendKeep && !ra3NoClosest)
			m_ra3PathPartial = FALSE;
		// (70D950 -> 70D310, E1) one that got no longer is handed over again all the same: it counts as held up by nobody (AI+0x190, +0x43A),
		// and those on it are asked to make room once more (70CD00). CSE_RA3_EXTEND_DELIVER_OLD=1: not, as before
		if (m_ra3Extending && m_path != nullptr && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_EXTEND_DELIVER_OLD") ))
		{
			m_ra3Push.blockCount = 0;
			m_ra3Push.blockedMark = FALSE;
			if (ra3AsksRoom())
				TheAI->pathfinder()->moveAllies( getObject(), m_path );
		}
		// Keep using the old path.
 		if (m_path && m_isBlockedAndStuck) {
			destroyPath();
			// Stop and wait one second.

			setQueueForPathTime(LOGICFRAMES_PER_SECOND);
			// (the place set here goes nowhere: nothing of the SAGE games' sets m_doFinalPosition)
			if (!RA3Pathfinder::ra3MoveEndClaimOn())
			{
				Coord3D goalPos;
				Object *obj = getObject();
				goalPos = *obj->getPosition();
				TheAI->pathfinder()->snapPosition(obj, &goalPos);
				setFinalPosition(&goalPos);
			}
			setLocomotorGoalNone();

			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
	}
	ra3StampPath( ra3Straight );

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	if (m_path)
		return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to attack the current victim.
 */
Bool RA3AIUpdateInterface::ra3CirclePathOn( const Object *obj )
{
	if (CSE_LOGIC_ENV("CSE_RA3_W_ATTACKPATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_W_ATTACKPATH_OLD")[0] == '1')
		return FALSE;
	if (obj == nullptr || !RA3Mover::wingsOn(obj))
		return FALSE;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of(obj);
	return jet != nullptr && jet->friend_ra3CirclesForAttack();
}


//-------------------------------------------------------------------------------------------------
/** (S-E1) the winged hold's mover (RA3Mover::holdStep): the one the path moves use, made here if there is none yet */
RA3Mover *RA3AIUpdateInterface::ra3MoverForHold()
{
	if (m_ra3Mover == nullptr)
		m_ra3Mover = newInstance(RA3Mover);
	return m_ra3Mover;
}

//-------------------------------------------------------------------------------------------------
Real RA3AIUpdateInterface::ra3LocomotorCurrentSpeed() const
{
	if (m_ra3CurLocomotor == nullptr)
		return 0.0f;
	const Object *obj = getObject();
	if (m_ra3Mover != nullptr && (RA3Mover::handles(obj, m_ra3CurLocomotor) || RA3Mover::wingsOn(obj) || RA3Mover::hoverFlyOn(obj, m_ra3CurLocomotor)))
	{
		if (RA3Mover::keepsSpeed())		// (Locomotor+56 itself)
			return m_ra3Mover->getLoco().speed;
		const UnsignedInt now = TheGameLogic->getFrame();
		const Bool activeNow = m_ra3Mover->takePose(now, nullptr, nullptr, nullptr);
		if (m_locomotorGoalType == NONE && !activeNow)
			return 0.0f;
		if (activeNow || m_ra3Mover->steppedBefore(now))
			return m_ra3Mover->getLoco().speed;
		return 0.0f;
	}
	return obj->getPhysics() != nullptr ? obj->getPhysics()->getVelocityMagnitude() : 0.0f;
}

Bool RA3AIUpdateInterface::ra3LocomotorSpeedAbove( Real threshold ) const
{
	return m_ra3CurLocomotor != nullptr && ra3LocomotorCurrentSpeed() > threshold;
}

Bool RA3AIUpdateInterface::ra3WeaponSlotAllowsFireInAbility( WeaponSlotType wslot ) const
{
	if (!RA3TurretAI::ra3AbilityActiveOn())
		return TRUE;
	const Object *obj = getObject();
	if (!RA3WeaponStatuses::isOn(obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING"))
		return TRUE;
	for (int t = 0; t < MAX_TURRETS; ++t)
		if (m_turretAI[t] != nullptr && RA3TurretAI::of(m_turretAI[t])->ra3OwnsSlot(wslot))
			return RA3TurretAI::of(m_turretAI[t])->ra3AllowsFireInAbility();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::rollsOnWaiting()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WAIT_ROLL_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// 7DCFD0's case 1 without a path: two frames' way ahead of it is its goal, at the speed it has; what it showed of its move stays shown
void RA3AIUpdateInterface::rollOnWaiting()
{
	const Real FAR_OFF = 999999.0f, LEAST_SHARE = 0.25f;
	Object *obj = getObject();
	const Real speed = m_ra3Mover != nullptr ? m_ra3Mover->getLoco().speed : 0.0f;
	if (speed > RA3Push::arrivalSpeed(obj) * LEAST_SHARE && m_queueForPathFrame == 0)
	{
		const Real facing = obj->getOrientation();
		Coord3D ahead = *obj->getPosition();
		ahead.x += Cos(facing) * (speed * 2.0f);
		ahead.y += Sin(facing) * (speed * 2.0f);
		if (RA3Pathfinder::get()->ra3QuickReach("waitroll", obj, getPathfindLocoProps(), obj->getPosition(), &ahead))
			m_ra3CurLocomotor->locoUpdate_ra3Mover(obj, m_ra3Mover, speed, FAR_OFF, FALSE, &ahead);
	}
	static const ModelConditionFlagType OF_A_MOVE[] =
	{
		MODELCONDITION_MOVING, MODELCONDITION_ACCELERATE, MODELCONDITION_DECELERATE, MODELCONDITION_WALKING, MODELCONDITION_TURN_LEFT, MODELCONDITION_TURN_RIGHT,
		MODELCONDITION_TURN_LEFT_HIGH_SPEED, MODELCONDITION_TURN_RIGHT_HIGH_SPEED, MODELCONDITION_WADING, MODELCONDITION_SWIMMING, MODELCONDITION_BACKING_UP
	};
	ModelConditionFlags kept;
	for (ModelConditionFlagType one : OF_A_MOVE)
		if (m_ra3ConditionsBefore.test(one))
			kept.set(one);
	obj->setModelConditionFlags(kept);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isBridgeBrokenAhead() const
{
	const Real LOOK_AHEAD = 40.0f, ABOVE = 20.0f;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_AHEAD_OLD");
	const PathfindLayerEnum layer = getObject()->getLayer();
	if (!Sage::isRedAlert3Family() || layer <= LAYER_GROUND || layer > 15 || (old != nullptr && old[0] == '1'))
		return FALSE;
	RA3MoverPath &path = m_ra3Mover->getPath();
	if (path.head() < 0)
		return FALSE;
	RA3MoverGameEnv env;
	const RA3PathSample ahead = path.sampleAhead(LOOK_AHEAD, env);
	const Coord3D at = { ahead.pos.x, ahead.pos.y, ahead.pos.z + ABOVE };
	return RA3Pathfinder::isBridgeBrokenUnder(at);
}

//-------------------------------------------------------------------------------------------------
/// STEP_PACE (7DCFD0 -> 777A40, E1) what it wants to go at (AI+76), at most what it may go at now: in reverse its share, no faster than the target whose speed
/// it keeps to. CSE_RA3_STEP_PACE_OLD=1: neither counts here
Real RA3AIUpdateInterface::ra3SpeedWanted() const
{
	const Real most = !Sage::tiberiumGame() && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_STEP_PACE_OLD") ) ? m_ra3CurLocomotor->ra3PaceNow( getObject() )
		: m_ra3CurLocomotor->getMaxSpeedForCondition( getObject()->getBodyModule()->getDamageState() );
	return m_desiredSpeed == FAST_AS_POSSIBLE || m_desiredSpeed > most ? most : m_desiredSpeed;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, M2): doLocomotor's path move with Red Alert 3's mover. 7DCFD0's path case: the speed it wants (its
	top speed at most), held down while blocked (x 0.95 a frame from the blocked speed) and let up after (from 0.3 of it,
	x 1.4 a frame) -- Zero Hour's bump limit with the original's numbers; then Locomotor::locoUpdate_ra3Mover (7D7BA0).
	A path the mover was not made from (one that came another way than Locomotor::ra3NewPath) becomes its curve first. */
void RA3AIUpdateInterface::doRA3MoverStep(Bool &blocked)
{
	Object *obj = getObject();
	if (m_ra3Mover == nullptr)
		m_ra3Mover = newInstance(RA3Mover);
	// (P-D PF-04) the curved path changed in place (ring 2, 6B1F50): taken again as it is, the following goes on (no 76D470)
	if (getPath() != nullptr && getPath() == m_ra3Mover->ra3Source() && m_ra3Mover->ra3TakesAsIs(getPath())
		&& !m_ra3Mover->madeFrom(getPath()))
		m_ra3Mover->ra3Resync(getPath());
	if (!m_ra3Mover->madeFrom(getPath()))
	{
		m_ra3Mover->newPath(obj, m_ra3CurLocomotor, getPath());
		if (getPath() != nullptr)
			RA3Push::onPathEnter(obj);	// (M3 commit D) 76D470: the path following starts
	}
	Bool stepBlocked = blocked;	// (7DCFD0's +400 > 0, as 7D7BA0 gets it)
	// (M3 item 2) with the push part on, 7DCFD0's own count (RA3Push::beforeStep): its blocked frames, and no step while
	// it pauses (PAUSING, counted down by the AI's update: RA3Push::aiUpdate); Generals' blocked (processCollision) is not set for it
	if (RA3Push::active(obj))
	{
		Bool ra3Blocked = FALSE;
		if (!RA3Push::beforeStep(obj, &ra3Blocked))
			return;
		stepBlocked = ra3Blocked;
		blocked = ra3Blocked;
	}
	Real speed = ra3SpeedWanted();
	if (blocked && speed > m_curMaxBlockedSpeed)
	{
		if (m_bumpSpeedLimit > m_curMaxBlockedSpeed)
			m_bumpSpeedLimit = m_curMaxBlockedSpeed;
		m_bumpSpeedLimit *= 0.95f;
		speed = m_bumpSpeedLimit;
	}
	else
	{
		blocked = FALSE;
		if (m_bumpSpeedLimit < FAST_AS_POSSIBLE)
		{
			if (speed * 0.3f > m_bumpSpeedLimit)
				m_bumpSpeedLimit = speed * 0.3f;
			m_bumpSpeedLimit *= 1.4f;
		}
		if (speed > m_bumpSpeedLimit)
			speed = m_bumpSpeedLimit;
	}
	switch (m_ra3Mover->portalStep(obj, m_ra3CurLocomotor, speed))
	{
		case RA3Mover::PORTAL_TAKEN:
			return;
		case RA3Mover::PORTAL_ENDS:
			destroyPath();
			return;
		default:
			break;
	}
	// CustomSageEngine (Red Alert 3, bridges, commit 3): the layer from the path, as Generals' path follower takes it (doLocomotor:
	// Path::computePointOnPath, then Pathfinder::updateLayer, which this case does not reach): the bridge layer of the
	// mover's node, of the one before it or of the next one (its nodes keep the pathfinder's layers: RA3Mover::setPath);
	// updateLayer keeps the ground until the unit is on that bridge at its deck's height. With Red Alert 3's bridges
	// (P-D PF-07 (1); r31_trace_T2RR.md section 4, E3: the 16 crossings of T2 / T2R / T2RR) under rules 4 7DCFD0's path case
	// for a unit able to go on the ground (6EFC10): the point this frame's speed (0.1 at least) ahead on its path (691A70: the
	// mover's own sample of this frame, the same call RA3Mover's step makes) classified (85F8C0) inside a segment, else the
	// node's layer (6D3A60), then 69F000 / 6DD870 / 695E80 (RA3Pathfinder::ra3UnitLayerStep). CSE_RA3_UNIT_LAYER_OLD=1: below
	if (RA3BridgeBuilderBehavior::buildsBridges() && RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3UnitLayerOld())
	{
		if (RA3Push::canMoveOnGround(obj))
		{
			RA3MoverPath &mp = m_ra3Mover->getPath();
			Int nodeLayer = 1;
			Coord3D at;
			Bool inSegment = FALSE;
			if (mp.head() >= 0)
			{
				RA3MoverGameEnv env;
				const RA3PathSample s = mp.sampleAhead(speed, env);
				if (s.node >= 0 && mp.node(s.node).next >= 0)
				{
					inSegment = TRUE;
					at.x = s.pos.x;
					at.y = s.pos.y;
					at.z = s.pos.z;
				}
				else if (s.node >= 0)
					nodeLayer = mp.node(s.node).layer;
			}
			RA3Pathfinder::get()->ra3UnitLayerStep(obj, inSegment ? &at : nullptr, nodeLayer);
		}
	}
	else if (RA3BridgeBuilderBehavior::buildsBridges())
	{
		const RA3MoverPath &mp = m_ra3Mover->getPath();
		const int at = mp.cursor() >= 0 ? mp.cursor() : mp.head();
		PathfindLayerEnum layer = LAYER_GROUND;
		if (at >= 0)
		{
			const RA3MoverNode &n = mp.node(at);
			if (n.prev >= 0 && mp.node(n.prev).layer > LAYER_GROUND)
				layer = (PathfindLayerEnum)n.layer;
			if (n.layer > LAYER_GROUND)
				layer = (PathfindLayerEnum)n.layer;
			if (n.next >= 0 && mp.node(n.next).layer > LAYER_GROUND)
				layer = (PathfindLayerEnum)mp.node(n.next).layer;
		}
		TheAI->pathfinder()->updateLayer(obj, layer);
	}
	// (7D7BA0) not one that is blocked with nothing pushing it: it only turns
	const Bool turnsOnly = stepBlocked && RA3Push::active(obj) && getRA3Disturbances().empty();
	if (!turnsOnly && isBridgeBrokenAhead())
	{
		destroyPath();
		return;
	}
	m_ra3CurLocomotor->locoUpdate_ra3Mover(obj, m_ra3Mover, speed, getPathExtraDistance(), stepBlocked);
	// (78E670 -> 6B1C90, E2; t20p1_decode 2-2, E3) its position claim goes with the step, when a coordinate's whole part changed: the
	// units that step after it this frame see where it is now (the physics moves the object there later in the frame)
	RA3Pathfinder *const grid = RA3Pathfinder::get();
	Coord3D stepped;
	Real axisX = 0.0f, axisY = 0.0f;
	if (grid != nullptr && grid->claimsOn() && RA3Push::posClaimOn() && m_ra3Mover->takePose(TheGameLogic->getFrame(), &stepped, &axisX, &axisY)
		&& ((Int)stepped.x != (Int)obj->getPosition()->x || (Int)stepped.y != (Int)obj->getPosition()->y))
		grid->claimPos(obj, stepped, (Real)DetMath::atan2((double)axisY, (double)axisX));
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, M3): 76F200's splice (round 17 fresh check, E1 fsm_frame.c 3997-4119): the way round a unit
	(RA3Push) becomes the path; the curve made anew from it (Locomotor::ra3NewPath, 6AD3A0) */
void RA3AIUpdateInterface::ra3SetDetourPath(Path *path)
{
	if (path == nullptr)
		return;
	// (push E change 2, round 24 A 24.1.3.3, E1: 76F200 splices the detour into the main path, whose +31 stays, and scans
	// it) the path's blocked-by-a-friend flag carried to the detour; CSE_RA3_PUSH_E1_OLD=1: dropped, as before
	// (round 25 A section 8.0: rules 4 only, RA3Pathfinder::ra3E1R4; rules 3 has the scan and its candidate test alone)
	const Bool keepFlag = RA3Pathfinder::ra3E1R4(getObject()) && m_path != nullptr && m_path->getBlockedByAlly();
	// (the four-switch package B, the coordinator 11-16; E1: 76F200 splices into the same path object, its record kept) a
	// partial path stays partial (and its extend's goal and kind): destroyPath cleared it, and the unit stopped at the old
	// partial end for good (game_soviet's Conscript 991, e6b4). Rules 4; CSE_RA3_DETOUR_KEEP_PARTIAL_OLD=1: cleared, as before
	const Bool keepPartial = RA3Pathfinder::ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_DETOUR_KEEP_PARTIAL_OLD")
		&& CSE_LOGIC_ENV("CSE_RA3_DETOUR_KEEP_PARTIAL_OLD")[0] == '1');
	const Bool wasPartial = m_ra3PathPartial, wasFromSearch = m_ra3PathFromSearch, wasOfAttack = m_ra3PathOfAttack, wasOfSafe = m_ra3PathOfSafe;
	const Coord3D extendGoal = m_ra3ExtendGoal;
	// (76F200, E1: 69E810 splices it into the path in hand) a path asked for and not there yet (AI+1072) is still waited for, and its kind stays.
	// CSE_RA3_DETOUR_WAIT_OLD=1: no longer waited for, as before
	const Bool stillWaits = m_waitingForPath && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_DETOUR_WAIT_OLD") );
	const Bool wasAttack = m_isAttackPath;
	destroyPath();
	if (stillWaits)
	{
		m_waitingForPath = TRUE;
		m_isAttackPath = wasAttack;
	}
	m_path = path;
	if (keepPartial)
	{
		m_ra3PathPartial = wasPartial;
		m_ra3PathFromSearch = wasFromSearch;
		m_ra3PathOfAttack = wasOfAttack;
		m_ra3PathOfSafe = wasOfSafe;
		m_ra3ExtendGoal = extendGoal;
	}
	if (keepFlag)
		m_path->setBlockedByAlly(TRUE);
	if (m_ra3CurLocomotor)
		m_ra3CurLocomotor->ra3NewPath(getObject(), m_path);
	setLocomotorGoalPositionOnPath();
	m_blockedFrames = 0;
	// (70CD00 on the new path too, round 18: the scan, behind its blocked-by-an-ally gate)
	if (ra3AsksRoom())
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3MoverNewPath(Path *path)
{
	if (path == nullptr)
		return;
	if (m_ra3Mover == nullptr)
		m_ra3Mover = newInstance(RA3Mover);
	m_ra3Mover->newPath(getObject(), m_ra3CurLocomotor, path);
	// CustomSageEngine (rules 4, M3 commit D) 76D470: the path following starts (RA3Push::onPathEnter)
	RA3Push::onPathEnter(getObject());
}


//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (IDA round 13, 13.5): CSE_RA3_STORED_OLD=1: no stored commands (an ability done leaves the unit idle, as
	before); CSE_RA3_STORED_LOG=1 prints them */
Bool RA3AIUpdateInterface::ra3StoredCommandsOn()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_STORED_OLD") && CSE_LOGIC_ENV("CSE_RA3_STORED_OLD")[0] == '1';
	return !old;
}

Bool RA3AIUpdateInterface::ra3StoredLog()
{
	static const Bool on = getenv("CSE_RA3_STORED_LOG") != nullptr;
	return on;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, S-A4b) the root at rest, by its AIStateType: idle, guard or a stance's state (the original's 0 / 16 /
	93 / 94 / 95, as ra3OrderStance's), where a command's end or failure leaves a unit, a stance's own fight in it included.
	Only CSE_RA3_STORED_ONESLOT_OLD=1 asks (e12sa4bdiag2, 11-21): the Tank Bounty Hunter's move or attack given back in its hole fails into 95 the frame
	after and is given back again when it comes out (as before S-A4b, the original's: tbmove, togglegive); the miner's
	loop (105 / 14 / 2000-2003) is not at rest: its exit path or an old order is not given back (mining 66) */
static Bool ra3RootAtRest( StateID t )
{
	return t == (StateID)AI_IDLE || t == (StateID)AI_GUARD ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::GUARD_AREA ) ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::AGGRESSIVE ) ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::HOLD_GROUND ) ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::HOLD_FIRE );
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::guardArea( const PolygonTrigger *area, const Coord3D *from, GuardMode mode, CommandSourceType source )
{
	// 7223C0 (E1): may it be sent (717410), no PROJECTILE; the second kind of what it guards if that is free, else the first; the area and the
	// place, its middle unless one is given; no object; the root cleared, its goal the place, AI+80, state 79.
	// The area is its target record's too (+168): it looks there from now on
	if (area == nullptr || !mayBeSent() || getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	m_guardTargetType[m_guardTargetType[1] == GUARDTARGET_NONE ? 1 : 0] = GUARDTARGET_AREA;
	m_areaToGuard = area;
	m_guardMode = mode;
	if (RA3TargetRecord *record = ra3TargetRecord())
		record->setArea(area);
	if (from != nullptr)
		m_locationToGuard = *from;
	else
		area->getCenterPoint(&m_locationToGuard);
	m_objectToGuard = INVALID_ID;
	getStateMachine()->clear();
	getStateMachine()->setGoalPosition(&m_locationToGuard);
	setLastCommandSource(source);
	getStateMachine()->setState((StateID)(RA3States::RA3_ONLY_BASE + RA3States::GUARD_AREA));
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3StoreCommand()
{
	// CustomSageEngine (rules 4, F-21c; R37-21 (c), E1: 787EC0, case 85: 76D500(AI+0x3D0, AI+0x370), the last command run kept whatever
	// the unit is doing now: no state looked at, #79; R39-03 (a) / (b), E3: a working miner's, its ore loop not through 787500,
	// is its birth's cmd 9; the command 85 itself run with its b byte set clears the stored slot at 787500's end).
	// CSE_RA3_STORED_ONESLOT_OLD=1: as before (below)
	if (ra3OneSlotOn())
	{
		m_ra3Has976 = m_ra3HasCurrent && m_ra3Current.getCommandType() != AICMD_NO_COMMAND;
		if (m_ra3Has976)
			m_ra3Kept976 = m_ra3Current;
		m_ra3HasStored = FALSE;
		m_ra3RestorePending = FALSE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: command %d kept to give back (976; the one slot cleared)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), m_ra3Has976 ? (int)m_ra3Current.getCommandType() : -1);
		return;
	}
	m_ra3HasStored = m_ra3HasCurrent && m_ra3Current.getCommandType() != AICMD_NO_COMMAND;
	// CustomSageEngine (rules 4, S-A4b) CSE_RA3_STORED_LOG: the state the switch sees and the one noted (reads only)
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: at the switch command %d, current state %d (AI type %d), noted %d, pending %d\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), m_ra3HasStored ? (int)m_ra3Current.getCommandType() : -1,
			getStateMachine() != nullptr ? (int)getMachineStateID() : -1, getStateMachine() != nullptr ? (int)getAIStateType() : -1,
			(int)m_ra3CurrentState, (int)m_ra3CurrentPending);
	// CustomSageEngine (rules 4, S-A4b; 7DA0D9 gives back the command running before the switch, E3) none when the unit's own machine
	// has put its root in a working state of its own since its last command (a miner's ore loop): neither the state that
	// command put it in nor a rest state (ra3RootAtRest: a failed move in a hole leaves it there; e12sa4bdiag2).
	// CSE_RA3_GIVEBACK_CURRENT_OLD=1: as before
	if ( m_ra3HasStored && !m_ra3CurrentPending && getStateMachine() != nullptr && RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_GIVEBACK_CURRENT_OLD") && CSE_LOGIC_ENV("CSE_RA3_GIVEBACK_CURRENT_OLD")[0] == '1' ) &&
		getMachineStateID() != m_ra3CurrentState && !ra3RootAtRest( (StateID)getAIStateType() ) )
		m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	if (m_ra3HasStored)
		m_ra3Stored = m_ra3Current;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: command %d stored\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), m_ra3HasStored ? (int)m_ra3Current.getCommandType() : -1);
}

//-------------------------------------------------------------------------------------------------
/// TRUE: done here, nothing after the order
Bool RA3AIUpdateInterface::ra3GivesBackwards()
{
	if (!ra3OneSlotOn() || !ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_GIVEBACK_REVERSE_OLD") ))
		return FALSE;
	if (m_ra3StoredBackwards)
		RA3WeaponStatuses::set( getObject(), "NEXT_MOVE_IS_REVERSE", TRUE );
	return TRUE;
}

void RA3AIUpdateInterface::ra3RestoreStoredCommand()
{
	// CustomSageEngine (rules 4, F-21c; 773E10 -> 76D5D0 only with AI+0x3D0 set: 76D500 copies it over the stored slot, whatever was
	// kept there, and 0x3D0 = -1) CSE_RA3_STORED_ONESLOT_OLD=1: as before (below)
	if (ra3OneSlotOn())
	{
		if (!m_ra3Has976)
			return;
		m_ra3Stored = m_ra3Kept976;
		m_ra3StoredBackwards = m_ra3ReverseMove;
		m_ra3Has976 = FALSE;
		m_ra3HasStored = TRUE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: 976 over the one slot (command %d)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), (int)m_ra3Stored.getCommandType());
	}
	if (!m_ra3HasStored)
		return;
	m_ra3RestorePending = TRUE;
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
/** (S-A4 = SM-08 (2)) see AIUpdate.h. 7AF220 -> 7CB909 -> 7AF308 in the message's segment: the old module's command run by the
	new one; ours gives the current command (the last one it was given, ra3StoreCommand's) again as it was, its source too */
void RA3AIUpdateInterface::ra3HandOverCommand()
{
	m_ra3HasStored = FALSE;
	m_ra3Has976 = FALSE;	// (rules 4, F-21c: 7AF220 clears AI+0x3D0)
	m_ra3RestorePending = FALSE;
	// CustomSageEngine (rules 4, E148 12-05, the launch-point and garrison package B: the Sea-wing's two AI modules, SWITCH_CMD; 7AF220,
	// E1 + E2 + E3: r44_result_B-cont 8-2, R45B-10) the old module's last command is not handed over when it is an attack (the
	// original's -1 / 11 / 12 / 13 / 14 = ours NO_COMMAND / ATTACK_OBJECT / FORCE_ATTACK_OBJECT / ATTACK_TEAM / ATTACK_POSITION:
	// the same numbers, as AICMD_EXIT's 0x19) or when its object is gone (828ED0 (5, 2, 1): idle, from the AI); the new module
	// starts with no command. (CSE_RA3_AI_FIRSTMODULE_OLD=1's way, one AI module: it is put idle; else ra3SwapTo)
	// CSE_RA3_AI_SWITCH_CMD_OLD=1: every command handed over, as before
	{
		const char *switchOld = CSE_LOGIC_ENV("CSE_RA3_AI_SWITCH_CMD_OLD");
		if (RA3Pathfinder::ra3Rules4Game() && !(switchOld != nullptr && switchOld[0] == '1') && !getObject()->isEffectivelyDead())
		{
			const AICommandType t = m_ra3HasCurrent ? m_ra3Current.getCommandType() : AICMD_NO_COMMAND;
			Bool drop = t == AICMD_NO_COMMAND || t == AICMD_ATTACK_OBJECT || t == AICMD_FORCE_ATTACK_OBJECT ||
				t == AICMD_ATTACK_TEAM || t == AICMD_ATTACK_POSITION;
			if (!drop && m_ra3Current.getCommandObjectID() != INVALID_ID && TheGameLogic->findObjectByID(m_ra3Current.getCommandObjectID()) == nullptr)
				drop = TRUE;
			if (drop)
			{
				if (ra3StoredLog())
					fprintf(stderr, "[ra3stored] frame %u object %u: command %d not handed over (an attack, none, or its object gone): idle\n",
						TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)t);
				ra3DupForget();
				aiIdle(CMD_FROM_AI);
				return;
			}
		}
	}
	if (!m_ra3HasCurrent || m_ra3Current.getCommandType() == AICMD_NO_COMMAND || getObject()->isEffectivelyDead())
		return;
	AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
	m_ra3Current.reconstitute(parms);
	const Bool reversing = m_ra3ReverseMove;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: command %d handed over (the switch's new AI module)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), (int)parms.m_cmd);
	ra3DupForget();	// (one AI module here: it stands for the new one; ra3SwapTo has the two)
	aiDoCommand(&parms);
	if (reversing && m_ra3CurLocomotor && m_ra3CurLocomotor->ra3CanReverseMove())
		m_ra3ReverseMove = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E168 12-06, FIRSTMODULE) see AIUpdate.h */
Bool RA3AIUpdateInterface::ra3FirstModuleOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_FIRSTMODULE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIUpdateInterface::ra3IsFirstAIModule() const
{
	return getRA3AIUpdateModuleData()->m_ra3FirstAIModule;
}

void RA3AIUpdateInterface::ra3SleepForGood()
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

void RA3AIUpdateInterface::ra3SetAsleep(Bool asleep)
{
	m_ra3Asleep = asleep;
	setWakeFrame(getObject(), asleep ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE);
}

/** 755AF0 (E1): not a dead one, nor the module that sleeps (AI+600); not a player's order to one whose emotion takes none (AI+1094, 4DE410; model condition 362:
	RA3EmotionTrackerUpdate, asked first in aiDoCommand); not a player's to go to a place or an object (0, 1) when it has no speed: no locomotor, or a set
	that gives it 0 (755850). Left out, for nothing in the original or its data brings them about: a player's to a HORDE or to one that is one with
	another (status 132: no unit of Red Alert 3's or Uprising's combines; Command & Conquer 3's leaves the other then, aiDoCommand); AI+1095 with a
	script's order (only 7B71A0 writes it, 0), a temporary state without an end (only an emotion's AIState gives one, 6D9810: none has it), and an AIRCRAFT that
	is SELECTABLE taking 10 alone while GameLogic +164 is off (4F7B20 puts it on as a game begins and nothing takes it off).
	CSE_RA3_SPEEDLESS_MOVE_OLD=1: the speed is not asked, and what it was at lets go before it finds it cannot move */
Bool RA3AIUpdateInterface::isAllowedToRespondToAiCommands(const AICommandParms* parms) const
{
	if (m_ra3Asleep || getObject()->isEffectivelyDead())
		return FALSE;
	// (755850 -> 7435B0 of AI+428, E1) those that circle round one place have the mean of their speeds. CSE_RA3_RING_SPEED_ASKED_OLD=1: its own alone
	if (parms->m_cmdSource == CMD_FROM_PLAYER && (parms->m_cmd == AICMD_MOVE_TO_POSITION || parms->m_cmd == AICMD_MOVE_TO_OBJECT) &&
		(m_ra3CurLocomotor == nullptr || (m_ra3CurLocomotor->getSetSpeed() == 0.0f && (!ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_RING_SPEED_ASKED_OLD") ) ||
			m_ra3CurLocomotor->ra3HoldMean( RA3Locomotor::HOLD_SPEED ) == 0.0f))) && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SPEEDLESS_MOVE_OLD") ))
		return FALSE;
	const Player *player = getObject()->getControllingPlayer();
	if (isAsleep() && player != nullptr && player->getPlayerType() != PLAYER_HUMAN && parms->m_cmd != AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING)
		return FALSE;
	return parms->m_cmdSource != CMD_FROM_PLAYER || !getRA3AIUpdateModuleData()->m_forbidPlayerCommands;
}

void RA3AIUpdateInterface::ra3BecomeObjectsAI()
{
	getObject()->setAI(this);
	SageFsm::ra3SetObjectMachine(getObject(), getStateMachine());
}

/** What the original keeps in the object and ours in its AI goes with the object to its other module: how long status 77 IGNORE_AI_COMMAND lasts (+1128:
	78E560), TEMPORARILY_BUSY (+620, +656: 745E10), and its weapons' statuses 14 and 15 (7AD5F0, 7BDF60: their own machines). The slot of an order that waits
	(AI+784) is the module's in the original too: 7AF220 leaves it, and 7D9F10 gives it when that module has the object again, unless what it is handed
	then takes its place. CSE_RA3_SWITCH_OBJECT_OLD=1: the times stay with the module that sleeps, so that a status 77 of its is never over, and its
	waiting order is dropped */
void RA3AIUpdateInterface::ra3GiveObjectsTimes( RA3AIUpdateInterface &to )
{
	to.m_ra3BusyUntil = m_ra3BusyUntil;
	to.m_ra3BusyOwnsIgnore = m_ra3BusyOwnsIgnore;
	to.m_ra3BusyClipUntil = m_ra3BusyClipUntil;
	to.m_ra3BusyClipSlot = m_ra3BusyClipSlot;
	to.m_ra3FreezeUntil = m_ra3FreezeUntil;
	to.m_ra3FreezeAtFrom = m_ra3FreezeAtFrom;
	to.m_ra3FreezeAtUntil = m_ra3FreezeAtUntil;
	to.m_ra3Reloading15Until = m_ra3Reloading15Until;
	to.m_ra3Firing14Until = m_ra3Firing14Until;
	to.m_ra3Firing14Owns = m_ra3Firing14Owns;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		to.m_ra3FiringTill[i] = m_ra3FiringTill[i];
		m_ra3FiringTill[i] = 0;
	}
	m_ra3BusyUntil = m_ra3BusyClipUntil = m_ra3FreezeUntil = m_ra3FreezeAtFrom = m_ra3FreezeAtUntil = m_ra3Reloading15Until = m_ra3Firing14Until = 0;
	m_ra3BusyOwnsIgnore = m_ra3Firing14Owns = FALSE;
}

/** (rules 4, E168 12-06, FIRSTMODULE; r47_result_C 1-(a) / 1-(b) / 3-3, E1 + E2) see AIUpdate.h. 7AF220: rec = 828ED0(5, 2, 1); 830320
	takes the old module's +0x3D0 (ours m_ra3Current: an ability's 85 copies +0x370 there, the Sea-wing's toggle hands over with no
	store in between); +0x3D0 = -1; the old one asleep (+0x258 = -2); 76F6B0 (the timed statuses moved, the same-way groups left);
	obj+0x374 = new; new +0x258 = 0, awake at now + 1; 7A9750(new, set); rec not -1 / 11-14 -> new's +0x24 vt+0 (rec) now. The old
	module's machine is not touched (no exit, no path dropped, no locomotor goal changed): frozen in 96 till a switch wakes it */
void RA3AIUpdateInterface::ra3SwapTo( AIUpdateInterface *newAIBase, Int set )
{
	RA3AIUpdateInterface *newAI = RA3AIUpdateInterface::fromAI(newAIBase);
	Object *obj = getObject();
	if (newAI == nullptr || newAI == this || obj->getAI() != this)
		return;
	// the command handed over (7AF220 / 830320, E1: the old module's +0x3D0, ours m_ra3Current; its object gone -> 828ED0's default
	// (5, 2, 1): idle from the AI; -1 / 11-14 not given). CSE_RA3_AI_SWITCH_CMD_OLD=1: any but none, as it was (ra3HandOverCommand's)
	// (AI+976 is its own: what was kept as the ability began, m_ra3Kept976, since an ability's order is the last command now;
	// CSE_RA3_MODULE_LASTCMD_OLD=1: m_ra3Current)
	const Bool by976 = ra3ModuleLastOn();
	const Bool hasOne = by976 ? m_ra3Has976 : m_ra3HasCurrent;
	const AICommandParmsStorage &kept = by976 ? m_ra3Kept976 : m_ra3Current;
	const AICommandType t = hasOne ? kept.getCommandType() : AICMD_NO_COMMAND;
	const char *switchOld = CSE_LOGIC_ENV("CSE_RA3_AI_SWITCH_CMD_OLD");
	const Bool gone = t != AICMD_NO_COMMAND && kept.getCommandObjectID() != INVALID_ID &&
		TheGameLogic->findObjectByID(kept.getCommandObjectID()) == nullptr;
	Int give = 0;	// 0 nothing, 1 the command, 2 idle from the AI
	if (t != AICMD_NO_COMMAND && !obj->isEffectivelyDead())
	{
		if (switchOld != nullptr && switchOld[0] == '1')
			give = 1;
		else if (gone)
			give = 2;
		else if (t != AICMD_ATTACK_OBJECT && t != AICMD_FORCE_ATTACK_OBJECT && t != AICMD_ATTACK_TEAM && t != AICMD_ATTACK_POSITION)
			give = 1;
	}
	AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
	if (give == 1)
		kept.reconstitute(parms);
	const Bool reversing = m_ra3ReverseMove;
	// the old module: its stored command cleared, asleep for good, its machine as it is (a path request of ours waiting dropped:
	// the original's is the module's own, AI+508 (786C80 -> 6B3580, E1), and that one sleeps: its answer moves nothing)
	const Bool asObjects = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SWITCH_OBJECT_OLD") );
	if (!asObjects)
		m_ra3HasStored = m_ra3RestorePending = FALSE;
	m_ra3Has976 = FALSE;
	m_waitingForPath = FALSE;
	setWakeFrame(obj, UPDATE_SLEEP_FOREVER);
	if (asObjects)
		ra3GiveObjectsTimes( *newAI );
	// 76F6B0: the timed statuses go with the object
	newAI->m_ra3NoAutoAcquireUntil = m_ra3NoAutoAcquireUntil;
	m_ra3NoAutoAcquireUntil = 0;
	newAI->m_ra3TimedStatuses = m_ra3TimedStatuses;
	m_ra3TimedStatuses.clear();
	// the pathfinder's cells: the original's are the object's (+0x10C), ours the module's: handed over
	newAI->m_pathfindCurCell = m_pathfindCurCell;
	newAI->m_pathfindGoalCell = m_pathfindGoalCell;
	if (RA3Pathfinder *grid = RA3Pathfinder::get())
		grid->giveBackAll( newAI->m_ra3PathRec );
	newAI->m_ra3PathRec = m_ra3PathRec;
	m_ra3PathRec = RA3PathUnitRec();
	newAI->m_ra3AirClaimN = m_ra3AirClaimN;	// (E266 12-16, AIR_GOAL_SPREAD) with the goal cell: the air goal's claim's size
	m_ra3AirClaimN = 0;
	m_pathfindCurCell.x = m_pathfindCurCell.y = -1;
	m_pathfindGoalCell.x = m_pathfindGoalCell.y = -1;
	newAI->ra3BecomeObjectsAI();
	newAI->setWakeFrame(obj, UPDATE_SLEEP(1));
	// (7F23C0, E1) the stance is its StancesBehavior's (+896), the object's: whichever module is awake. CSE_RA3_SWITCH_STANCE_OLD=1: each module
	// has its own, GUARD the first time
	if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SWITCH_STANCE_OLD") ))
		newAI->setUnitStance(m_unitStance);
	newAI->ra3TakingOver();
	if (set >= 0)
		newAI->chooseLocomotorSet((LocomotorSetType)set);
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: AI module handed over (FIRSTMODULE), command %d %s\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), (int)t, give == 1 ? "given to the new module" : give == 2 ? "its object gone: idle given" : "not handed over");
	if (give == 1)
	{
		// (7AF220 -> 787500, E1) a command as any other to the new module, which has kept what it remembered itself.
		// CSE_RA3_SWITCH_MEMORY_OLD=1: it forgets first, and does not remember this one
		const Bool keepsMemory = !Sage::tiberiumGame() && ra3DupModuleOn( "CSE_RA3_SWITCH_MEMORY_OLD" );
		if (!keepsMemory)
			newAI->ra3DupForget();
		{
			Ra3DupOrderScope asCommand( keepsMemory );
			newAI->ra3RunKept(parms);
		}
		if (reversing && newAI->m_ra3CurLocomotor && newAI->m_ra3CurLocomotor->ra3CanReverseMove())
			newAI->m_ra3ReverseMove = TRUE;
	}
	else if (give == 2)
	{
		const Bool keepsMemory = !Sage::tiberiumGame() && ra3DupModuleOn( "CSE_RA3_SWITCH_MEMORY_OLD" );
		if (!keepsMemory)
			newAI->ra3DupForget();
		Ra3DupOrderScope asCommand( keepsMemory );
		newAI->aiIdle(CMD_FROM_AI);
	}
	// (81D5E0, E1) an ability ordered while status 77 was on waits at the head of its object's orders till that is over, whichever module the object has then.
	// It is carried out before what waits in the module's slot, and takes its place (787500's end)
	if (asObjects && m_ra3KeptWhileIgnoring && m_ra3KeptPower != nullptr)
	{
		newAI->m_ra3KeptPower = m_ra3KeptPower;
		newAI->m_ra3KeptPowerTarget = m_ra3KeptPowerTarget;
		newAI->m_ra3KeptPowerAtPos = m_ra3KeptPowerAtPos;
		newAI->m_ra3KeptPowerPos = m_ra3KeptPowerPos;
		newAI->m_ra3KeptPowerAngle = m_ra3KeptPowerAngle;
		newAI->m_ra3KeptPowerOptions = m_ra3KeptPowerOptions;
		newAI->m_ra3KeptWhileIgnoring = TRUE;
		newAI->m_ra3HasStored = newAI->m_ra3RestorePending = FALSE;
		newAI->m_ra3GiveKeptNextUpdate = m_ra3GiveKeptNextUpdate || ( newAI->m_ra3BusyUntil == 0 && newAI->m_ra3FreezeUntil == 0 );
		m_ra3KeptPower = nullptr;
		m_ra3KeptWhileIgnoring = m_ra3GiveKeptNextUpdate = FALSE;
	}
	// 7CB660's tail: the object's AI takes the set again; its ground movement changed: out of the pathfinder's cells, in again
	AIUpdateInterface *now = obj->getAI();
	if (now != nullptr && set >= 0 && !obj->isEffectivelyDead())
	{
		const Bool ground = now->isDoingGroundMovement();
		now->chooseLocomotorSet((LocomotorSetType)set);
		if (ground != now->isDoingGroundMovement() && TheAI != nullptr && TheAI->pathfinder() != nullptr)
		{
			TheAI->pathfinder()->removePos(obj);
			TheAI->pathfinder()->updatePos(obj, obj->getPosition());
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (S-A4) see AIUpdate.h */
Bool RA3AIUpdateInterface::ra3GiveBackNowOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_GIVEBACK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (F-21a / F-21b / F-13) see AIUpdate.h */
Bool RA3AIUpdateInterface::ra3GiveBackRememberOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_GIVEBACK_REMEMBER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIUpdateInterface::ra3GiveBackSegmentOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_GIVEBACK_SEGMENT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, F-21c corrected) see AIUpdate.h */
Bool RA3AIUpdateInterface::ra3OneSlotOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STORED_ONESLOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, R40D-6) see AIUpdate.h */
Bool RA3AIUpdateInterface::ra3MoveEndKeepPathOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_MOVEEND_KEEPPATH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIUpdateInterface::ra3Move86DropsOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_MOVE86_DROP_OLD");
	return Sage::isRedAlert3Family() && ra3MoveEndKeepPathOn() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIUpdateInterface::ra3MoveEndGoalOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_MOVE_END_GOAL_OLD");
	return Sage::isRedAlert3Family() && ra3MoveEndKeepPathOn() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, result-A package 1) see AIUpdate.h */
Bool RA3AIUpdateInterface::ra3AttackMoveMc153On()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_MC153_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, R40D-6) see AIUpdate.h */
void RA3AIUpdateInterface::ra3MoveEndAs7F6D30()
{
	static const Int resetGoal = RA3WeaponStatuses::statusIndex("RESET_GOAL_POSITION");
	m_ra3MoveEndKeep = resetGoal >= 0 && RA3WeaponStatuses::isOn(getObject(), resetGoal);
}

/** (rules 4, R40D-6) see AIUpdate.h */
void RA3AIUpdateInterface::ra3AbilityDropsKeptPath()
{
	if (m_path == nullptr || m_isMoving || !ra3MoveEndKeepPathOn())
		return;
	static const Int resetGoal = RA3WeaponStatuses::statusIndex("RESET_GOAL_POSITION");
	if (resetGoal >= 0 && RA3WeaponStatuses::isOn(getObject(), resetGoal))
		return;
	static const Bool s_keepLog = getenv("CSE_RA3_KEEPPATH_LOG") != nullptr;
	if (s_keepLog)
		fprintf(stderr, "[keeppath] f%u %u %s: an ability starts, the path kept past its move dropped (state %d, goal %d)\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
			(int)getAIStateType(), (int)m_locomotorGoalType);
	destroyPath();
}

/// ABILITY_GIVE_PHASE. CSE_RA3_ABILITY_GIVE_PHASE_OLD=1: at once, when the ability ends in its own update or in the AI's
Bool RA3AIUpdateInterface::ra3SlotWaitsForUpdate()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ABILITY_GIVE_PHASE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && ra3OneSlotOn() && ra3OwnMovesKept() && !(old != nullptr && old[0] == '1');
}

/// (ours) 7D9F10 looks at its kept order (AI+784) each frame (E1: 7DA034), before its root; our update sleeps, so it is woken for this frame,
/// or in its own update gives it where that looks: in this one when it has not yet, else in the next
Bool RA3AIUpdateInterface::ra3WakeForGiveBack()
{
	Object *me = getObject();
	if (!m_ra3RestorePending || !m_ra3HasStored || me->isEffectivelyDead())
		return FALSE;
	if (m_isInUpdate)
		return !ra3SlotWaitsForUpdate() && ra3GiveStoredNow();
	const UnsignedInt now = TheGameLogic->getFrame();
	TheGameLogic->friend_awakenUpdateModule(me, this, now);
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: its AI update woken for this frame (the give-back before its machine)\n", now,
			(unsigned)me->getID());
	return TRUE;
}

/// command 0x2D with frames: 6F0310 (E1): state 42 for that long, then the one before; whose order it was before stays so (AI+80 is written
/// by the one without frames alone). The dead are not busy. CSE_RA3_BUSY_SOURCE_OLD=1: its own (CMD_FROM_AI) from here on
static Bool ra3LastBusyOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LAST_BUSY_OLD");
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

void RA3AIUpdateInterface::ra3BusyFor( UnsignedInt frames )
{
	AIStateMachine *root = getStateMachine();
	if (frames == 0 || root == nullptr || getObject()->isEffectivelyDead())
		return;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BUSY_SOURCE_OLD");
	if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		setLastCommandSource( CMD_FROM_AI );
	ra3LastCommandIsNone( (Int)AICMD_BUSY );	// (71B640: it is a command, 45)
	// (787500's end, 830220, E1) and kept as the last one with its frames (+68): an ability that gives back what was before it gives the wait again, as long
	// as it was. CSE_RA3_LAST_BUSY_OLD=1: nothing to give back
	if (ra3LastBusyOn() && ra3ModuleLastOn() && RA3StateMachine::usedFor( getObject() ))
	{
		AICommandParms wait( AICMD_BUSY, CMD_FROM_AI );
		wait.m_intValue = (Int)frames;
		m_ra3Current.store( wait );
		m_ra3HasCurrent = TRUE;
	}
	root->setTemporaryState( AI_BUSY, (Int)frames );
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: busy for %u frames (an ability's abort)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), frames);
}

//-------------------------------------------------------------------------------------------------
/** (S-A4) see AIUpdate.h. The gate is update()'s ra3StoredWaits (7DA0D9's), the give-back its pending branch's */
Bool RA3AIUpdateInterface::ra3GiveStoredNow()
{
	Object *me = getObject();
	if (!m_ra3RestorePending || !m_ra3HasStored || me->isEffectivelyDead())
		return FALSE;
	const Bool gateOld = CSE_LOGIC_ENV("CSE_RA3_STORED_GATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_STORED_GATE_OLD")[0] == '1';
	if (!gateOld && RA3Push::active(me))
	{
		static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		if ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(me, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(me, leaving)) ||
			ra3FrozenNow())
			return FALSE;
		if (m_ra3Mover != nullptr && m_locomotorGoalType != NONE)
		{
			const RA3MoverPath &p = m_ra3Mover->getPath();
			if (p.head() >= 0 && p.cursor() >= 0)
			{
				const Int next = p.node(p.cursor()).next;
				if (p.node(next >= 0 ? next : p.cursor()).special != RA3_NODE_NORMAL)
					return FALSE;
			}
		}
	}
	m_ra3RestorePending = FALSE;
	m_ra3HasStored = FALSE;
	if (ra3AimIsGone( m_ra3Stored ))
		return FALSE;
	AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
	m_ra3Stored.reconstitute(parms);
	const Bool reversing = !ra3GivesBackwards() && m_ra3ReverseMove;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: command %d given back at once (the switch's or the ability's frame)\n",
			TheGameLogic->getFrame(), (unsigned)me->getID(), (int)parms.m_cmd);
	ra3DupForget();	// (S-B; r34 A (c), E1: 7D9F10)
	// CustomSageEngine (rules 4, F-21a) through the filter as one of 787500's entries (update()'s pending branch). CSE_RA3_GIVEBACK_REMEMBER_OLD=1: not
	Ra3DupOrderScope ra3Entry( ra3GiveBackRememberOn() );
	ra3RunKept(parms);
	if (reversing && m_ra3CurLocomotor && m_ra3CurLocomotor->ra3CanReverseMove())
		m_ra3ReverseMove = TRUE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (S-B = SM-04 W-3a) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3DupOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (S-B) CSE_RA3_DUPCMD_LOG=1: each command dropped ("[dupcmd]"; prints only)
static Bool ra3DupLog()
{
	static const Bool on = getenv("CSE_RA3_DUPCMD_LOG") != nullptr && getenv("CSE_RA3_DUPCMD_LOG")[0] == '1';
	return on;
}

/// (S-B step 2) the original's 787500 entries only (AIUpdate.h ra3DupDrops); CSE_RA3_DUPCMD_ALL_OLD=1: step 1's scope
static Bool ra3DupAllOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_ALL_OLD");
	return !(v != nullptr && v[0] == '1');
}

Int RA3AIUpdateInterface::s_ra3DupOrders = 0;	// (S-B step 2) Ra3DupOrderScope
Int RA3AIUpdateInterface::s_ra3DupAs = 0;	// (S-B3 B3-3) Ra3DupDetachScope

/// (S-B3 B3-3) the original's 0x59 (the detach, 6F0050) as a type of ours: none of Generals' AICMD
static const Int RA3_DUP_CMD89 = 0x10000 + 0x59;

Bool RA3AIUpdateInterface::ra3DupModuleOn( const char *modOld )
{
	const char *all = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_MODULES_OLD");
	if ( all != nullptr && all[0] == '1' )
		return FALSE;
	const char *one = modOld != nullptr ? ggcLogicEnv( modOld ) : nullptr;
	return !( one != nullptr && one[0] == '1' );
}

Bool RA3AIUpdateInterface::ra3DupForgetOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_FORGET_OLD");
	return ra3DupOn() && !( v != nullptr && v[0] == '1' );
}

void RA3AIUpdateInterface::ra3DupForgetB3()
{
	if ( ra3DupForgetOn() && RA3StateMachine::usedFor( getObject() ) )
		ra3DupForget();
}

void RA3AIUpdateInterface::ra3DupNote5()
{
	if ( !ra3DupOn() || !RA3StateMachine::usedFor( getObject() ) )
		return;
	ra3DupPassed( (Int)AICMD_IDLE, nullptr, INVALID_ID, FALSE );
}

/// (S-B3 B3-4; E11's review A; r20 A 20.1.4, E1: 755E20 (0x19, order38), 755F10 (0x39, order51) write -1 to 784 / 880 /
/// 976 themselves, +88 or not) ours AICMD_EXIT / AICMD_EXIT_INSTANTLY
Bool RA3AIUpdateInterface::ra3DupExitType( Int type )
{
	return type == (Int)AICMD_EXIT || type == (Int)AICMD_EXIT_INSTANTLY;
}

/// (S-B3 B3-3) CSE_RA3_DUPCMD_NOREMEMBER_OLD=1: only command 48 not remembered (S-B step 2)
static Bool ra3DupNoRememberOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_NOREMEMBER_OLD");
	return v != nullptr && v[0] == '1';
}

/// (S-B3 B3-4) CSE_RA3_DUPCMD_LASTSLOT_OLD=1: every command run writes the stored and last-command slots, as before
Bool RA3AIUpdateInterface::ra3DupLastSlotOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_LASTSLOT_OLD");
	return v != nullptr && v[0] == '1';
}

/// (S-B step 2) CSE_RA3_DUPCMD_NOPOINT_OLD=1: the remembered point compared for a command without a point too (as before
/// 6EFC50's point rule, E2)
static Bool ra3DupNoPointOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_NOPOINT_OLD");
	return v != nullptr && v[0] == '1';
}

/// (S-B step 2, CMD48) whether 6EFC50 remembers this type: the original's command record +88 byte, 828ED0's third argument
/// (the author's E2 reading, r35_tools/builders_out.tsv; to be checked by IDA r35). 1 but in 71B6C0 (command 85: its
/// argument) and ten builders that clear it after the constructor; of those only command 48 (693960, 6939A3) is ours yet
/// (AICMD_MOVE_AWAY_FROM_UNIT): the other nine wait for S-B3. CSE_RA3_DUPCMD_48_OLD=1: every type remembered (sb2c)
Bool RA3AIUpdateInterface::ra3DupRemembers( Int type )
{
	// (S-B3 B3-3; r35 R35-01 (a), E1 + E2: the builders that clear +88) the exits: 4DDBD0 0x19 (order38, 38
	// UnitAIExitGoalState) = ours AICMD_EXIT (the same number, the same state); the detach 71BB40 0x59: RA3_DUP_CMD89
	// (RA3AttachUpdate::detach). (E11's review C; for these games only CSE_RA3_HELI_EVACUATE28_OLD=1 gives it) AICMD_EXIT_INSTANTLY (53) is not the original's 0x39 (57, order51
	// UnitAIHordeExitGoalState, a horde's exit; our 53 is the original's 0x35, which has no order function of its own,
	// a_cmdb_out.tsv): not remembered all the same, as every exit of the original clears +88 (0x19 / 0x39 / 0x46-0x50); 0x52
	// (572D80, 6D97D0) and the evacuation's five (0x46-0x50, 82A3A0 / 82A440 / 82A570: the evacuate states' own calls) not
	// matched to ours (our evacuation has its passengers exit by AICMD_EXIT: not remembered as well)
	if ( !ra3DupNoRememberOld() && ( type == (Int)AICMD_EXIT || type == (Int)AICMD_EXIT_INSTANTLY || type == RA3_DUP_CMD89 ) )
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_48_OLD");
	return (v != nullptr && v[0] == '1') || type != (Int)AICMD_MOVE_AWAY_FROM_UNIT;
}

/// The original's command 85 (state 96) as a type of ours, only to tell it from the others: none of Generals' AICMD
static const Int RA3_DUP_CMD85 = 0x10000 + 85;
static const Int RA3_DUP_FACING = 0x20000;		///< a move with a facing
Real RA3AIUpdateInterface::s_ra3OrderFacing = FLT_MAX;
Int RA3AIUpdateInterface::ra3DupAbilityType() { return RA3_DUP_CMD85; }	// (E47) the scenario tool's

Bool RA3AIUpdateInterface::ra3DupDrops( const AICommandParms *parms )
{
	Object *me = getObject();
	if (!ra3DupOn() || !RA3StateMachine::usedFor(me))
		return FALSE;
	// (S-B step 2) only the original's 787500 commands reach 6EFC50: those given in a Ra3DupOrderScope (a player's unit
	// order message, a script action, a scenario's order), the AI player's and the drones' (RA3Orders' origin), command 48
	// from anyone, and an ability's (773E10, 7D3E80, 7840E0 and 738230 give theirs through 54B0A0 / 571D90 / 71B640 -> 787500, E1;
	// CSE_RA3_DUPCMD_ABILITY_OLD=1: not those), and those of the containers, the airfield, the exits, the recall, the chrono and the
	// nuggets whose caller in the original was found (RA3Orders::AsCommand, the address beside each). OPEN: any other is neither dropped
	// nor remembered; which of 787500's callers it is (54B0A0's 54, 571D90's 37, 4DDBD0's 13, 71B640's 15) was not looked for one by one. CSE_RA3_DUPCMD_ALL_OLD=1: step 1's (every command passed remembered)
	const Bool all = ra3DupAllOn();
	const Bool byAbility = RA3Orders::givingAbilityOrder() && !Sage::tiberiumGame() && ra3DupModuleOn( "CSE_RA3_DUPCMD_ABILITY_OLD" );
	if (all && !ra3IsCommand() && parms->m_cmd != AICMD_MOVE_AWAY_FROM_UNIT)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	// (74, 77) a move with a facing. CSE_RA3_DUPCMD_FACING_OLD=1: as one without
	const char *facingOld = CSE_LOGIC_ENV("CSE_RA3_DUPCMD_FACING_OLD");
	const Bool faces = s_ra3OrderFacing != FLT_MAX && !Sage::tiberiumGame() && !(facingOld != nullptr && facingOld[0] == '1');
	const Int type = (s_ra3DupAs != 0 ? s_ra3DupAs : (Int)parms->m_cmd) + (faces ? RA3_DUP_FACING : 0);	// (S-B3 B3-3: the detach as 0x59)
	const Coord3D &p = parms->m_pos;
	const Object *target = parms->m_obj;
	// 6EFC50 (r29 C 29.4.2, E1): the same type (a2+0 == AI+1188); the same object (one given, its id AI+1208's)
	const Bool sameType = type == m_ra3DupType;
	const Bool sameTarget = sameType && target != nullptr && target->getID() == m_ra3DupTarget;
	// the distance: AIIgnore..., or HumanIgnore... for a human player's unit (player +144 == 0) whose last command run was its
	// player's (AI+80 == FROM_PLAYER: r30 C 30.4.4, E1 + E2), the point not zero and within ConsiderHuman... of it in XY
	Real limit = SageUnitAISettings::get().m_aiIgnoreDuplicateMoveCommandDistance;
	if (sameType && !sameTarget && p.x * p.x + p.y * p.y + p.z * p.z > 1.0e-4f)
	{
		const Player *owner = me->getControllingPlayer();
		const Real dx = p.x - me->getPosition()->x, dy = p.y - me->getPosition()->y;
		const Real consider = SageUnitAISettings::get().m_considerHumanDuplicateMoveCommandDistance;
		if (owner != nullptr && owner->getPlayerType() == PLAYER_HUMAN && getLastCommandSource() == CMD_FROM_PLAYER &&
			dx * dx + dy * dy < consider * consider)
			limit = SageUnitAISettings::get().m_humanIgnoreDuplicateMoveCommandDistance;
	}
	// near the remembered point in 3D (AI+1196), compared only when the new point is not zero: |p|^2 > [C1C6F8] = 1e-4 (6EFC8E-
	// 6EFCCD), else not near (6EFCD5 -> 6EFD9B), so a command without a point is the same only by the same object (S-B step 2,
	// NOPOINT: the author's E2 reading, to be checked by IDA r35 #27 (b); CSE_RA3_DUPCMD_NOPOINT_OLD=1: any point). The
	// angle (a2+72 against AI+1264, within 10 degrees: [CB1658] x [BE66D4], as the numbers are, not round the circle) is one only of a move with
	// a facing (74, 77: other types than 0 and 0x17's); 828ED0 gives the others 0
	const Bool pointGiven = p.x * p.x + p.y * p.y + p.z * p.z > 1.0e-4f;
	const Real ex = p.x - m_ra3DupPos.x, ey = p.y - m_ra3DupPos.y, ez = p.z - m_ra3DupPos.z;
	const Bool nearPoint = (pointGiven || ra3DupNoPointOld()) && ex * ex + ey * ey + ez * ez <= limit * limit;
	const Bool turned = faces && fabs( s_ra3OrderFacing - m_ra3DupFacing ) >= 10.0f * PI / 180.0f;
	const Bool same = sameType && (sameTarget || (nearPoint && !turned));
	// within 6D8E40() x 5 = 75 frames of the last one passed (AI+1284): dropped, the frame not changed. Step 2: any command
	// that reaches here; CSE_RA3_DUPCMD_ALL_OLD=1: only the drones' (ORIGIN_SLAVE: step 1)
	if (same && now - m_ra3DupFrame < (UnsignedInt)(5 * LOGICFRAMES_PER_SECOND) && (all || RA3Orders::givingSlaveOrder()))
	{
		if (ra3DupLog())
			fprintf(stderr, "[dupcmd] frame %u object %u %s: command %d from %d%s dropped (the same as the last one passed, %u frames before; target %u, point %.1f %.1f %.1f)\n",
				now, (unsigned)me->getID(), me->getTemplate()->getName().str(), type, (int)parms->m_cmdSource,
				RA3Orders::givingSlaveOrder() ? " (a drone's order)" : RA3Orders::givingAIPlayerOrder() ? " (the AI player's order)" :
				byAbility ? " (an ability's order)" : s_ra3DupOrders > 0 ? " (an entry's order)" : " (command 48)", now - m_ra3DupFrame,
				target != nullptr ? (unsigned)target->getID() : 0u, p.x, p.y, p.z);
		++m_ra3DupDropped;	// (E47) the scenario tool's count (reads only)
		// (6EFE60, E1) with no goal claimed (its group's order gave it back) the noted one claimed again: it goes on as it was
		if (RA3Pathfinder *grid = RA3Pathfinder::get())
			if (RA3PathGrid::goalClaimOf( me ) == nullptr)
				grid->claimNotedGoal( me );
		return TRUE;
	}
	// (CMD48) a type not remembered (+88 byte 0): passed as "the same", so only the frame is stamped (6EFE35 skips 830220,
	// 6EFE43 writes AI+1284)
	ra3DupPassed(type, &p, target != nullptr ? target->getID() : INVALID_ID, same || !ra3DupRemembers(type));
	if (!same && (ra3DupRemembers(type) || (facingOld != nullptr && facingOld[0] == '1')))
		m_ra3DupFacing = faces ? s_ra3OrderFacing : 0.0f;
	return FALSE;
}

void RA3AIUpdateInterface::ra3DupPassed( Int type, const Coord3D *pos, ObjectID target, Bool same )
{
	// (6EFC50 step 5: one not the same is remembered, 830220; the frame in any case, the same one past 75 frames too)
	if (!same)
	{
		m_ra3DupType = type;
		if (pos != nullptr)
			m_ra3DupPos = *pos;
		else
			m_ra3DupPos.zero();
		m_ra3DupTarget = target;
	}
	m_ra3DupFrame = TheGameLogic->getFrame();
}

/// (787500's callers) in a scope of its own, the AI player's, a drone's, an ability's, or a module's marked so
Bool RA3AIUpdateInterface::ra3IsCommand()
{
	return s_ra3DupOrders > 0 || RA3Orders::givingAIPlayerOrder() || RA3Orders::givingSlaveOrder() ||
		( Sage::isRedAlert3Family() && RA3Orders::givingAbilityOrder() && ra3DupModuleOn( "CSE_RA3_DUPCMD_ABILITY_OLD" ) ) ||
		( Sage::isRedAlert3Family() && RA3Orders::givingCommand() && ra3DupModuleOn( "CSE_RA3_DUPCMD_SITES_OLD" ) );
}

Bool RA3AIUpdateInterface::ra3ModuleLastOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MODULE_LASTCMD_OLD");
	return ra3OneSlotOn() && ra3DupOn() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (787500's end, E1: AI+880 is whatever ran with its +88 on) an ability begun after an 85, or after a 45 without frames, keeps nothing to give back. (The
/// original keeps that itself, and gives it: state 96 with no ability at work, or 42, both over in one step. A 45 with frames: ra3BusyFor)
void RA3AIUpdateInterface::ra3LastCommandIsNone( Int type )
{
	if (!ra3ModuleLastOn() || !RA3StateMachine::usedFor(getObject()))
		return;
	m_ra3HasCurrent = FALSE;
	m_ra3CurrentPending = FALSE;
	ra3DupPassed( type, nullptr, INVALID_ID, m_ra3DupType == type );
}

void RA3AIUpdateInterface::ra3DupForget()
{
	m_ra3DupType = -1;
	m_ra3DupFrame = 0;
}

void RA3AIUpdateInterface::ra3DupNote85()
{
	if (!ra3DupOn() || !RA3StateMachine::usedFor(getObject()))
		return;
	// (its point zero, no object: the same as the last one when that was one too)
	ra3DupPassed(RA3_DUP_CMD85, nullptr, INVALID_ID, m_ra3DupType == RA3_DUP_CMD85);
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B1) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3StartBusy( UnsignedInt until )
{
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	Object *me = getObject();
	if (ignoreAI >= 0 && !RA3WeaponStatuses::isOn(me, ignoreAI))
	{
		RA3SpecialAbilityUpdate::setNamedStatus(me, "IGNORE_AI_COMMAND", TRUE);
		m_ra3BusyOwnsIgnore = TRUE;
	}
	if (until > m_ra3BusyUntil)
		m_ra3BusyUntil = until;
	setWakeFrame(me, UPDATE_SLEEP_NONE);
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: busy till %u (IGNORE_AI_COMMAND %s)\n", TheGameLogic->getFrame(),
			(unsigned)me->getID(), m_ra3BusyUntil, m_ra3BusyOwnsIgnore ? "put on" : "on already");
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E103 11-30, AP2-4) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3NoteClipBusy( UnsignedInt until, Int slot )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_CLIP77_END_OLD");
	if ( !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) || until < m_ra3BusyUntil )
		return;
	m_ra3BusyClipUntil = until;
	m_ra3BusyClipSlot = slot;
}

Bool RA3AIUpdateInterface::ra3ClipFiresOn() const
{
	if ( m_ra3BusyClipSlot < 0 || m_ra3BusyClipSlot >= RA3_WEAPONSLOT_COUNT )
		return FALSE;
	const Weapon *w = getObject()->getWeaponInWeaponSlot( (WeaponSlotType)m_ra3BusyClipSlot );
	return w != nullptr && w->getPossibleNextShotFrame() <= TheGameLogic->getFrame() && w->getRemainingAmmo() > 0 && isAttacking();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E154 12-05, the package 10D: OCP2-14; claude_docs/pkg10_1205.md) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
/// CSE_RA3_FIRING_EACH_OLD=1: one time for all its weapons, the latest, and status 14 left on if another had put it on
static Bool ra3FiringEachOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIRING_EACH_OLD");
	return Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

static void ra3FiringLog( const Object *me, const char *what, UnsignedInt until )
{
	if (getenv("CSE_RA3_FIRING_LOG") && getenv("CSE_RA3_FIRING_LOG")[0] == '1')
		fprintf(stderr, "[ra3firing] f%u %u %s: IS_FIRING_WEAPON %s %u\n", TheGameLogic->getFrame(), (unsigned)me->getID(),
			me->getTemplate()->getName().str(), what, until);
}

/** 727740, a PreFire begins, and 7AD5F0, a Fire (E1): status 14 IS_FIRING_WEAPON on, whatever it was; until: when that state is over */
void RA3AIUpdateInterface::ra3NoteFiring( UnsignedInt until, Int slot )
{
	Object *me = getObject();
	const Bool old = ra3FiringEachOld();
	if (m_ra3Firing14Until == 0)
		m_ra3Firing14Owns = !old || !me->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON);
	me->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
	if (old)
		m_ra3Firing14Until = max( m_ra3Firing14Until, until );
	else
	{
		m_ra3FiringTill[slot] = until;
		m_ra3Firing14Until = until;
		for (UnsignedInt till : m_ra3FiringTill)
			if (till != 0 && till < m_ra3Firing14Until)
				m_ra3Firing14Until = till;
	}
	setWakeFrame(me, UPDATE_SLEEP_NONE);
	ra3FiringLog( me, "on till", m_ra3Firing14Until );
}

/** 7424D0, a PreFire is left, and 75A4C0, a Fire (E1): each puts 14 off, though another weapon is still in its own */
void RA3AIUpdateInterface::ra3FiringOver()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3Firing14Owns)
		getObject()->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
	ra3FiringLog( getObject(), m_ra3Firing14Owns ? "off at" : "not ours: left on at", now );
	m_ra3Firing14Until = 0;
	const RA3WeaponSet &set = RA3WeaponSet::of(getObject());
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		UnsignedInt &till = m_ra3FiringTill[i];
		if (till <= now && (till == 0 || set.ra3StepTakes(i)))
			till = 0;
		else if (m_ra3Firing14Until == 0 || till < m_ra3Firing14Until)
			m_ra3Firing14Until = till;
	}
	m_ra3Firing14Owns = m_ra3Firing14Until != 0;
}

Bool RA3AIUpdateInterface::ra3FiringStatusOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_FIRING_STATUS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E202 12-07, 8b-3: PREFIRE_STATUS, WEAPON_TARGETSYNC, ASSIST_EXACT) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
/// (7424D0, 75A4C0, E1) a weapon's PreFire or Fire is cut short
void RA3AIUpdateInterface::ra3EndPreFireFiring( Int slot )
{
	if (m_ra3Firing14Until == 0 || (!ra3FiringEachOld() && m_ra3FiringTill[slot] == 0))
		return;
	m_ra3FiringTill[slot] = 0;
	ra3FiringOver();
	RA3OCLMonitorUpdate::ra3MonitorFiringOff(getObject());	// (its monitor now)
}

Bool RA3AIUpdateInterface::ra3WeaponRecordOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_RECORD_OLD");
	return RA3TargetRecord::on() && !( old != nullptr && old[0] == '1' );
}

Int RA3AIUpdateInterface::ra3SlotTarget( WeaponSlotType slot, ObjectID &id, Coord3D &pos ) const
{
	if (!ra3WeaponRecordOn())
		return ra3SyncTarget( id, pos );
	const RA3TurretAI *turret = ra3SlotTurretFor( slot );
	const WhichTurretType its = turret == nullptr && slotAsItsTurret() ? ra3TurretOfSlot( slot ) : TURRET_INVALID;
	if (its != TURRET_INVALID && RA3TurretAI::of( m_turretAI[its] )->ra3TargetRecord() != nullptr)
		turret = RA3TurretAI::of( m_turretAI[its] );
	const RA3TargetRecord *record = turret != nullptr ? turret->ra3TargetRecord() : ra3TargetRecord();
	Object *target = nullptr;
	if (record != nullptr && record->aim( target, pos ))
	{
		if (target == nullptr)
			return 2;
		id = target->getID();
		return 1;
	}
	if (its != TURRET_INVALID && record != nullptr && RA3TurretAI::of( m_turretAI[its] )->friend_getTurretTarget( target, pos, FALSE ) == TARGET_POSITION &&
		ra3TurretHoldsTarget( its ))
		return 2;		// (a place that no record holds, given to it by its AI: ra3TargetRecordStep; in its arc only: 835610)
	return record != nullptr && turret != nullptr ? 0 : ra3SyncTarget( id, pos );	// (a unit's without one: its turrets', 6FC780)
}

Int RA3AIUpdateInterface::ra3SyncTarget( ObjectID &id, Coord3D &pos ) const
{
	// (712DF0: the manager's +0x70 == 1 -> its point, else its object) attacking a point (no goal object: root 9, the ground) -> the
	// point the weapon set fires at (weaponSetFire's pos), whatever victim the AI still holds (e202dg1: ours keeps it); else its victim
	// (712DF0, E1) a place only when it is one that it attacks: the root of an attack move or a guard has a place too, where it goes, and that is no
	// target; without one of its own its turrets' (6F7D90), a dead one has none. CSE_RA3_SYNC_PLACE_OLD=1: any place its root has
	const Bool noPlace = ra3WeaponRecordOn() && ra3TargetRecord() != nullptr && getAIStateType() != AI_ATTACK_POSITION &&
		ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SYNC_PLACE_OLD") );
	if (!noPlace && getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING) && getStateMachine()->getGoalObject() == nullptr)
	{
		pos = *getStateMachine()->getGoalPosition();
		return 2;
	}
	if (const Object *v = getCurrentVictim())
	{
		id = v->getID();
		return 1;
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 "the target and the PreFire": PREFIRE_CMD_CLEAR) see AIUpdate.h. R52TB-14 (t52a,
	E3: 35 scans by three rules): a command clears the record's assigned target (+0x28) and its own (+0x24), not the timer (+0x18); with
	no target a scan every 13 frames (0.8 s); with a target the timer runs on and no scan; while an attack command holds (7FE520 false)
	it stands still. R52TB-15: the same frame's scan finds the same target -> the PreFire goes on (35926 -> 35928); no scan, or another
	target -> 75A070 ends it that frame (35860 -> 35862). Ours: one victim for the command and the chooser, kept or not by the command's
	state; so the command itself is taken as the clearing, and the scan is tried here without moving the timer (the states' own looks
	keep their frames). With the target records on (RA3TargetRecord, the default) none of that is worked out: the order has taken the targets away (717480,
	below) and ra3OrderClearedFor asks what 837E90 has given the records since. Not noted: the AI's own commands (source 2: the idle's
	11, the stance's 5, the computer player's), a module's order, an ability's button (96's entry writes its own target:
	ABILITY_REACQUIRE), a command kept and not run (77 / 93 / frozen / disabled) and a repeated one dropped (6EFC50): they return
	before this. The rest is CSE_RA3_CHOOSER_OLD=1's and Command & Conquer 3's alone: the timer standing still under an attack command is counted here
	only, and only for a PreFire at that command's object; a command given after its AI update of the frame is judged by the next frame's step. The
	notes are not saved */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3NoteOrder( const AICommandParms *parms )
{
	// (787500, E1: 717480(0) before its switch) every order but an AI's own lets go of the targets first
	if ( parms != nullptr && parms->m_cmdSource != CMD_FROM_AI && RA3TargetRecord::on() )
	{
		setCurrentVictim( nullptr );
		ra3ForgetShots();
		// (717480: 6F8A20 for every weapon slot's turret; E1) the states leave them alone. CSE_RA3_EXIT_TARGET_OLD=1: a state's end lets them go
		if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_EXIT_TARGET_OLD") ))
		{
			for (Int i = 0; i < MAX_TURRETS; ++i)
			{
				setTurretTargetObject( (WhichTurretType)i, nullptr, FALSE );
				setTurretTargetPosition( (WhichTurretType)i, nullptr );
			}
			ra3SetSlotTurretTargets( nullptr, FALSE );
			ra3SetSlotTurretTargetPositions( nullptr );
		}
		// (6DD080) and so do those inside it, but not a HORDE's. CSE_RA3_ORD_RIDERS_OLD=1: they keep theirs
		const ContainModuleInterface *contain = getObject()->getContain();
		const ContainedItemsList *inside = contain != nullptr && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ORD_RIDERS_OLD") ) &&
			!RA3GameObjectTemplate::of( getObject()->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE )
			? contain->getContainedItemsList() : nullptr;
		if ( inside != nullptr )
			for ( Object *rider : *inside )
				if ( AIUpdateInterface *its = rider != nullptr ? rider->getAI() : nullptr )
					its->setCurrentVictim( nullptr );
	}
	if ( parms == nullptr || parms->m_cmdSource == CMD_FROM_AI || !RA3Weapon::ra3PreFireCmdClearOn() || RA3Orders::givingModuleOrder() ||
		 !RA3StateMachine::usedFor( getObject() ) )
		return;
	if ( parms->m_cmd == AICMD_COMMANDBUTTON || parms->m_cmd == AICMD_COMMANDBUTTON_POS || parms->m_cmd == AICMD_COMMANDBUTTON_OBJ )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool atObject = ( parms->m_cmd == AICMD_ATTACK_OBJECT || parms->m_cmd == AICMD_FORCE_ATTACK_OBJECT ) && parms->m_obj != nullptr;
	RA3OrderClear &oc = m_ra3Oc;
	oc.clearAt = now;
	oc.attack = atObject || parms->m_cmd == AICMD_ATTACK_OBJECT || parms->m_cmd == AICMD_FORCE_ATTACK_OBJECT ||
		parms->m_cmd == AICMD_ATTACK_POSITION || parms->m_cmd == AICMD_ATTACK_TEAM || parms->m_cmd == AICMD_ATTACK_AREA;
	oc.object = atObject ? parms->m_obj->getID() : INVALID_ID;
	oc.timer = ra3ScanTimerOn();
	oc.setUp = m_ra3IdleFrames != ~0u;
	oc.moodWas = m_nextMoodCheckTime;
	oc.frozenWas = m_ra3FrozenSince;
	oc.prevAttackAt = oc.attackAt;
	oc.prevAttackObject = oc.attackObject;
	oc.scansWas = oc.scans;
	oc.dryAt = 0;
	oc.dryGot = INVALID_ID;
	oc.kept = INVALID_ID;
	oc.keptBegun = 0;
	if ( !atObject )
	{
		oc.attackAt = 0;
		oc.attackObject = INVALID_ID;
	}
	else if ( oc.attackAt == 0 || oc.attackObject != oc.object )
	{
		oc.attackAt = now;
		oc.attackObject = oc.object;
	}
}

void RA3AIUpdateInterface::ra3NoteSpecialPowerOrder( Object *assignedGoal, CommandSourceType cmdSource )
{
	if ( cmdSource == CMD_FROM_AI || !RA3Weapon::ra3PreFireCmdClearOn() || !RA3Weapon::ra3AbilityPostTargetExactOn() ||
		 !RA3StateMachine::usedFor( getObject() ) )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool atObject = assignedGoal != nullptr;
	RA3OrderClear &oc = m_ra3Oc;
	oc.clearAt = now;
	oc.attack = atObject;
	oc.object = atObject ? assignedGoal->getID() : INVALID_ID;
	oc.timer = ra3ScanTimerOn();
	oc.setUp = m_ra3IdleFrames != ~0u;
	oc.moodWas = m_nextMoodCheckTime;
	oc.frozenWas = m_ra3FrozenSince;
	oc.prevAttackAt = oc.attackAt;
	oc.prevAttackObject = oc.attackObject;
	oc.scansWas = oc.scans;
	oc.dryAt = 0;
	oc.dryGot = INVALID_ID;
	oc.kept = INVALID_ID;
	oc.keptBegun = 0;
	if ( !atObject )
	{
		oc.attackAt = 0;
		oc.attackObject = INVALID_ID;
	}
	else if ( oc.attackAt == 0 || oc.attackObject != oc.object )
	{
		oc.attackAt = now;
		oc.attackObject = oc.object;
	}
}

Int RA3AIUpdateInterface::ra3OrderClearedFor( ObjectID aimed, UnsignedInt begun, UnsignedInt *note )
{
	RA3OrderClear &oc = m_ra3Oc;
	// (the log's: how it was judged (1 an attack command, 2 a scan since, 3 the scan tried, 4 the timer not due, 5 no scan allowed),
	// the command's frame, the scan's due frame then, the frames the timer had stood still)
	UnsignedInt how = 0, stoodFor = 0;
	struct Tell { UnsignedInt *n; const RA3OrderClear &o; const UnsignedInt &h, &s; ~Tell() { if ( n ) { n[0] = h; n[1] = o.clearAt; n[2] = o.moodWas; n[3] = s; } } } tell = { note, oc, how, stoodFor };
	if ( oc.clearAt == 0 || oc.clearAt <= begun || aimed == INVALID_ID )
		return 0;
	// (75A070) an attack command: the same object assigned again -> no change for the weapon; another object, or a point: the request
	// of its own state ends the PreFire (Weapon::ra3PreFireRetarget, E221: the latch cleared, the new PreFire not before the next
	// frame; e268xk1: ended here the new one began a frame early): not judged here
	if ( oc.attack )
	{
		how = 1;
		return oc.object == aimed ? 2 : 0;
	}
	if ( RA3TargetRecord::on() )
	{
		// what its choosers have now, after this frame's 837E90
		const Object *has = ra3ChosenTarget();
		if ( has == nullptr || has->getID() != aimed )
			return 1;
		oc.kept = aimed;
		oc.keptBegun = begun;
		return 2;
	}
	if ( !oc.timer )
		return 0;	// (no chooser's timer: not judged, as before)
	ObjectID got = INVALID_ID;
	if ( oc.scans != oc.scansWas )
	{
		// a look of the command's state has scanned since (lookRound: what it found is the victim now)
		how = 2;
		const Object *v = getCurrentVictim();
		if ( v != nullptr && !v->isEffectivelyDead() )
			got = v->getID();
	}
	else if ( ra3ScanMayRun() )
	{
		if ( !oc.setUp )
		{
			ra3SetUpScan();
			oc.moodWas = m_nextMoodCheckTime;
			oc.setUp = TRUE;
		}
		// (837E90: +0x18 neither added to nor scanned while 7FE520 is false) the frames the timer had stood still by the command's frame
		UnsignedInt stood = ( oc.frozenWas != ~0u && oc.clearAt > oc.frozenWas ) ? oc.clearAt - oc.frozenWas : 0;
		if ( oc.prevAttackAt != 0 && oc.prevAttackObject == aimed && oc.clearAt > oc.prevAttackAt && oc.clearAt - oc.prevAttackAt > stood )
			stood = oc.clearAt - oc.prevAttackAt;
		stoodFor = stood;
		how = 4;
		if ( oc.clearAt >= oc.moodWas + stood )
		{
			how = 3;
			const UnsignedInt now = TheGameLogic->getFrame();
			if ( oc.dryAt != now )
			{
				// 8378F0 tried: the chooser's own look, the timer's fields put back after it (the states' looks keep their frames)
				const UnsignedInt mood = m_nextMoodCheckTime, reacq = m_ra3ReacqDue, frozen = m_ra3FrozenSince, scans = oc.scans;
				const Bool friendly = m_ra3SympathyTarget, offset = m_randomlyOffsetMoodCheck;
				m_nextMoodCheckTime = now;
				m_ra3FrozenSince = ~0u;
				const Object *found = getNextMoodTarget( TRUE, FALSE, 0.0f );
				m_nextMoodCheckTime = mood;
				m_ra3ReacqDue = reacq;
				m_ra3FrozenSince = frozen;
				m_ra3SympathyTarget = friendly;
				m_randomlyOffsetMoodCheck = offset;
				oc.scans = scans;
				oc.dryAt = now;
				oc.dryGot = found != nullptr ? found->getID() : INVALID_ID;
			}
			got = oc.dryGot;
		}
	}
	else
		how = 5;
	if ( got != aimed )
		return 1;
	oc.kept = aimed;
	oc.keptBegun = begun;
	return 2;
}

Bool RA3AIUpdateInterface::ra3OrderKeeps( ObjectID aimed, UnsignedInt begun )
{
	RA3OrderClear &oc = m_ra3Oc;
	if ( aimed == INVALID_ID || oc.kept != aimed || oc.keptBegun != begun )
		return FALSE;
	// (837E90 -> 831810: the record's own target tested again each frame, dropped when it no longer passes: t52a 35801 / 35814, the
	// unit walking away). With CSE_RA3_CHOOSER_OLD=1: alive and POSSIBLE by our attack test (in range from where it is now)
	const Object *target = TheGameLogic->findObjectByID( aimed );
	if ( target == nullptr || target->isEffectivelyDead() || ( RA3TargetRecord::on() ? ra3ChosenTarget() != target :
		 getObject()->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, target, CMD_FROM_AI ) != ATTACKRESULT_POSSIBLE ) )
	{
		oc.kept = INVALID_ID;
		oc.keptBegun = 0;
		return FALSE;
	}
	return TRUE;
}

void RA3AIUpdateInterface::ra3WakeNow()
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

Bool RA3AIUpdateInterface::ra3AssistDropped( const Object *victim ) const
{
	return victim != nullptr && m_ra3AssistDropped != INVALID_ID && victim->getID() == m_ra3AssistDropped;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
namespace RA3FireRound { void fireNow( Object *obj, Object *victim, const Coord3D *pos ); }	// (RA3FsmTable.cpp: weaponSetFire's half)

Bool RA3AIUpdateInterface::ra3FireRoundOn( const Object *obj )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_FIRE_ROUND_OLD");
	return obj != nullptr && !(v != nullptr && v[0] == '1') && RA3Pathfinder::ra3Rules4Game() && TheGlobalData->m_ra3Only &&
		RA3GameLogic::get()->fireRoundRuns();
}

void RA3AIUpdateInterface::ra3FireRoundClear()
{
	m_ra3FireTurrets = FALSE;
	m_ra3FireSet = FALSE;
	m_ra3FireIndependent = FALSE;
	m_ra3ClipCheckDue = FALSE;
	m_ra3Firing14Due = FALSE;
	m_ra3FireHasPos = FALSE;
	m_ra3FireVictimID = INVALID_ID;
}

void RA3AIUpdateInterface::ra3FireRoundEnqueue()
{
	if (m_ra3FireTurrets || m_ra3FireSet || m_ra3FireIndependent || m_ra3ClipCheckDue || m_ra3Firing14Due)
		RA3GameLogic::get()->fireQueuePush(getObject()->getID());
}

Bool RA3AIUpdateInterface::ra3QueueWeaponSetFire( Object *victim, const Coord3D *pos )
{
	if (!m_isInUpdate || !ra3FireRoundOn(getObject()))
		return FALSE;
	m_ra3FireSet = TRUE;
	m_ra3FireVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
	m_ra3FireHasPos = victim == nullptr && pos != nullptr;
	if (m_ra3FireHasPos)
		m_ra3FirePos = *pos;
	return TRUE;
}

Int RA3AIUpdateInterface::ra3SlotOfTurret( Int turret ) const
{
	if (m_turretAI[turret] == nullptr)
		return 0;
	if (RA3TurretAI::of(m_turretAI[turret])->isRA3SlotTurret())
		return (Int)RA3TurretAI::of(m_turretAI[turret])->getRA3SlotTurretId();
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_turretAI[turret]->isWeaponSlotOnTurret((WeaponSlotType)i))
			if (const Int id = RA3WeaponSet::of(getObject()).getRA3SlotIdOf((WeaponSlotType)i))
				return id;
	return 0;
}

/// SLOT_BY_SLOT. CSE_RA3_SLOT_BY_SLOT_OLD=1, the other games, and one that does not fire by its slots' numbers: every slot's weapons step before any fires
Bool RA3AIUpdateInterface::ra3RunsSlotBySlot() const
{
	const Object *obj = getObject();
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOT_BY_SLOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && RA3WeaponSet::of(obj).ra3RunsByNumber() &&
		ra3SetSyncsTargets(obj) && RA3TurretAI::ra3OnlyAsks(obj) && !obj->isEffectivelyDead() && ra3WeaponSetAllowsDisabled();
}

/// SHOT_GOES. CSE_RA3_SHOT_GOES_OLD=1 (and where a shot is not asked for an update before, or the slots do not run one by one): the shot is asked for again in
/// the update it goes, its range, aim and view too
Bool RA3AIUpdateInterface::ra3ShotsGo() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOT_GOES_OLD"), *next = CSE_LOGIC_ENV("CSE_RA3_REQUEST_NEXT_OLD");
	return !(old != nullptr && old[0] == '1') && !(next != nullptr && next[0] == '1') && Sage::isRedAlert3Family() && ra3RunsSlotBySlot();
}

/** (7AD200 up to its request, E1) of the slot RA3WeaponSet::s_ra3StepGroup: its target (75A070), then its weapons' machines, every one: a Fire that is over
	(742510, with 75A4C0's 14 off), the next state, a PreFire and the shot it ends in. firing: it is the slot in hand */
void RA3AIUpdateInterface::ra3StepSlot( Bool firing, Bool entersDue, Bool &off14 )
{
	Object *obj = getObject();
	RA3WeaponSet &set = RA3WeaponSet::of(obj);
	RA3Weapon::ra3TargetSyncStep(obj);
	RA3Weapon::ra3ReacquireStep(obj);
	if (set.ra3TakePlaceDue() && getCurrentVictimPos() != nullptr)
		obj->chooseBestWeaponForTarget( nullptr, PREFER_MOST_DAMAGE, getLastCommandSource() );
	if (RA3WeaponSet::s_ra3StepGroup < RA3WeaponSet::STEP_REST)
		set.ra3ChooseFirst(obj, RA3WeaponSet::s_ra3StepGroup);
	set.ra3RunWeapons(obj);
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool over = ra3FiringEachOld();
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_ra3FiringTill[i] != 0 && m_ra3FiringTill[i] <= now && set.ra3StepTakes(i))
			over = TRUE;
	if (over && m_ra3Firing14Until != 0 && now >= m_ra3Firing14Until)
	{
		ra3FiringOver();
		off14 = TRUE;
	}
	if (entersDue)
		RA3Weapon::ra3EnterStep(obj);
	const Bool shotsGo = ra3ShotsGo();
	if (shotsGo)
	{
		if (RA3WeaponSet::s_ra3StepGroup < RA3WeaponSet::STEP_REST)
			set.ra3NoteInUse(RA3WeaponSet::s_ra3StepGroup);
		RA3Weapon::ra3ReadyStep(obj);
	}
	if (firing)
		set.ra3InterleavePick(obj);
	RA3Weapon::ra3PreFireStep(obj);
	if (firing)
		set.ra3InterleaveRepick(obj);
	if (shotsGo && !obj->isEffectivelyDead())
		set.ra3HandedAsks(obj);
}

void RA3AIUpdateInterface::ra3RunFireRound( Bool slotBySlot )
{
	Object *obj = getObject();
	const Bool turrets = m_ra3FireTurrets, set = m_ra3FireSet, indep = m_ra3FireIndependent, clip = m_ra3ClipCheckDue;
	const Bool f14 = m_ra3Firing14Due, hasPos = m_ra3FireHasPos;
	const ObjectID victimID = m_ra3FireVictimID;
	const Coord3D firePos = m_ra3FirePos;
	ra3FireRoundClear();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (4-4; R48A-16, E2: 6F7B30's mask 0x8; R48T-13, E3: no weapon set update while disabled) dead, or disabled by anything but HELD:
	// the whole round skipped this frame (not asleep: it comes again with its next AI update)
	const Bool mayRun = ra3WeaponSetAllowsDisabled();
	static const Bool s_log = getenv("CSE_RA3_FIRE_ROUND_LOG") != nullptr && getenv("CSE_RA3_FIRE_ROUND_LOG")[0] == '1';
	if (s_log)
		fprintf(stderr, "[fireround] f%u %u %s turrets %d set %d indep %d clip %d f14 %d from %.4f %.4f %.4f%s\n", now,
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (int)turrets, (int)set, (int)indep, (int)clip, (int)f14,
			obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z,
			obj->isEffectivelyDead() ? " (dead: skipped)" : mayRun ? "" : " (disabled: skipped)");
	if (obj->isEffectivelyDead() || !mayRun)
		return;
	Bool ra3Off14 = FALSE;	// (rules 4, E219 12-08 / 12-11, 10'-d MONITOR_SAME_FRAME) 14 taken off at step 1
	// 1 (742510: 14 off once its FiringDuration is over, before the next shot's Fire) as update() did after its machine
	if (!slotBySlot && f14 && m_ra3Firing14Until != 0 && now >= m_ra3Firing14Until)
	{
		ra3FiringOver();
		ra3Off14 = TRUE;	// (rules 4, E219 12-08 / 12-11, 10'-d MONITOR_SAME_FRAME: its monitor after the round's shots, below)
	}
	// (E203, 8c WEAPON_DRAW_ENTER: 742510 and the next state's entry, 7136A0 / 7BDF60's draws) the weapons whose shot's Fire is over, before
	// this round's shots (Weapon::ra3EnterStep)
	const Bool entersDue = m_ra3EnterDueNow;
	m_ra3EnterDueNow = FALSE;
	if (entersDue && !slotBySlot)
		RA3Weapon::ra3EnterStep(obj);
	// CustomSageEngine (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8 INTERLEAVE_PICK: R49-15 (1), 78B5F0, E1 + E2; 7AD200 calls it per slot
	// before 759DF0's request, R49B-11) an interleaved slot's weapon to ask this round, after the Fire ends' entries (the states as they are
	// now): the current weapon for the PreFire step (its due shot is the current weapon's), the base slot's and the turrets' steps below, the
	// AI's own put back after them (WeaponSet::ra3InterleavePick / ra3InterleaveRestore). Before the PreFire step; made again after the
	// machines' push below (ra3InterleaveRepick), where the original's is (7AD2DA). Only here (the fire round: CSE_RA3_FIRE_ROUND_OLD=1, none).
	// CSE_RA3_INTERLEAVE_PICK_OLD=1: nothing, as before
	if (!slotBySlot)
		RA3WeaponSet::of(obj).ra3InterleavePick(obj);
	// CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a PREFIRE_ABORT / LOS-10-1 (b): 7AD200 pushes the weapons' machines (6F9100, the
	// PreFire's update) before 759DF0's request, E1 + E2; R50TA-2, E3: a PreFire due as the unit starts to move fires after its step) the
	// weapon step, before this round's requests and shots (Weapon::ra3PreFireStep). Both switches =1: nothing
	if (!slotBySlot)
		RA3Weapon::ra3PreFireStep(obj);
	// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, 7AD200: every weapon's machine pushed
	// (7AD291-7AD2CB), then 78B5F0 (7AD2DA), then 759DF0 (7AD2F6), nothing between, E2) the interleaved slot's pick made again from the states
	// the PreFire step left (a PreFire ended this frame reads 0: the substitute above gone); the first pick stays, putting the weapon whose
	// PreFire is due current for the step (ours fires through the current weapon). CSE_RA3_INTERLEAVE_PICK_AFTER_OLD=1: the first only, as
	// before (WeaponSet::ra3InterleaveRepick)
	if (!slotBySlot)
		RA3WeaponSet::of(obj).ra3InterleaveRepick(obj);
	// 2 the base slot: 759DF0's request and its weapon's own machine (weaponSetFire's half, unchanged), at the victim (by its id: gone,
	// no shot) or the point noted; then the slots firing at the same time (fireIndependentWeapons) at the victim it has now
	auto fireInHand = [&]()
	{
		Object *victim = victimID != INVALID_ID ? TheGameLogic->findObjectByID(victimID) : nullptr;
		if (victim != nullptr || (victimID == INVALID_ID && hasPos))
			RA3FireRound::fireNow(obj, victim, victim != nullptr ? nullptr : &firePos);
	};
	auto fireOthers = [&]()
	{
	if (indep && !obj->isEffectivelyDead() && RA3WeaponSet::of(obj).getIndependentSlots() != 0 && obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		const char *multi2Old = CSE_LOGIC_ENV("CSE_RA3_MULTITURRET_2PLUS_OLD");
		const Bool atGroundPos = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(multi2Old != nullptr && multi2Old[0] == '1') && getStateMachine() != nullptr &&
			getStateMachine()->getGoalObject() == nullptr && getAIStateType() == AI_ATTACK_POSITION;
		if (atGroundPos)
		{
			if (hasPos)
				RA3WeaponSet::fireIndependent(obj, &firePos);
			else if (const Coord3D *vPos = getCurrentVictimPos())
				RA3WeaponSet::fireIndependent(obj, vPos);
		}
		else if (Object *victim = getCurrentVictim())
			RA3WeaponSet::fireIndependent(obj, victim);
		else if (hasPos)
			RA3WeaponSet::fireIndependent(obj, &firePos);
		else if (const Coord3D *vPos = getCurrentVictimPos())
			RA3WeaponSet::fireIndependent(obj, vPos);
	}
	};
	// SLOT_ORDER (7AD200, 7AD3C0; E1) slot by slot, by their numbers: its turret turns, then it fires. Before (=1): the one in hand, the others,
	// then all turrets
	const Bool byNumber = RA3WeaponSet::of(obj).ra3RunsByNumber();
	Bool turned[MAX_TURRETS] = {};
	UpdateSleepTime soonest = UPDATE_SLEEP_FOREVER;
	for (Int g = 0; byNumber && g < RA3_WEAPONSLOT_COUNT && !obj->isEffectivelyDead(); ++g)
	{
		if (slotBySlot && !RA3WeaponSet::of(obj).ra3HasGroup(g))
			continue;
		const Int id = RA3WeaponSet::of(obj).ra3SlotIdOfGroup(g);
		UnsignedInt turnedNow = 0;
		for (Int t = 0; id != 0 && turrets && t < MAX_TURRETS; ++t)
			if (!turned[t] && ra3SlotOfTurret(t) == id)
			{
				turned[t] = TRUE;
				soonest = min(soonest, slotBySlot ? RA3TurretAI::of(m_turretAI[t])->ra3UpdateAskLater() : m_turretAI[t]->updateTurretAI());
				turnedNow |= 1u << t;
			}
		if (obj->isEffectivelyDead())
			break;
		if (slotBySlot)
		{
			// (7AD200, E1) this slot's weapons, before it asks for a shot: what the slots before it have done, a target gone too, is known to them
			RA3WeaponSet::s_ra3StepGroup = g;
			ra3StepSlot(g == RA3WeaponSet::of(obj).ra3GroupInHand(), entersDue, ra3Off14);
			RA3WeaponSet::s_ra3StepGroup = RA3WeaponSet::STEP_ALL;
			for (Int t = 0; t < MAX_TURRETS && !obj->isEffectivelyDead(); ++t)
				if (turnedNow >> t & 1)
				{
					RA3TurretAI::of(m_turretAI[t])->ra3AskNow();
				}
			if (obj->isEffectivelyDead())
				break;
		}
		if (g == RA3WeaponSet::of(obj).ra3GroupInHand())
		{
			if (set)
				fireInHand();
		}
		else
		{
			RA3WeaponSet::s_ra3OnlyGroup = g;
			fireOthers();
			RA3WeaponSet::s_ra3OnlyGroup = -1;
		}
		// SLOT_OWN_ASKS (7AD3C0, E1): one whose turret has just had its step asks for its target, whatever the AI had in its own step
		const Bool asksItself = turnedNow != 0 && !ra3InFlightNow() && !RA3LiftObjectUpdate::isCrashingAirborne(obj) && rauMultiTurretOn(obj) &&
			RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SLOT_OWN_ASKS_OLD"));
		if (id != 0 && ( indep || asksItself ) && !obj->isEffectivelyDead())
			ra3FireSlotTurretsOwn(id, indep);
	}
	if (slotBySlot)
	{
		RA3WeaponSet::s_ra3StepGroup = RA3WeaponSet::STEP_REST;
		ra3StepSlot(FALSE, entersDue, ra3Off14);
		RA3WeaponSet::s_ra3StepGroup = RA3WeaponSet::STEP_ALL;
	}
	if (!byNumber)
	{
		if (set)
			fireInHand();
		fireOthers();
	}
	// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": SCAN, R52A-22) the slot turrets' own targets
	// (ra3FireSlotTurretsOwn; CSE_RA3_SLOT_TURRET_SCAN_OLD=1: nothing)
	if (!byNumber && indep && !obj->isEffectivelyDead())
		ra3FireSlotTurretsOwn();
	// 3 the turrets (SM-15: 7AD3C0 runs the turret's AI 838150, then the slot's 7AD200): they turn and fire from here; their sleep kept
	// for the AI's (update(): at most this), and the AI woken sooner when they ask
	if (turrets && !obj->isEffectivelyDead())
	{
		UpdateSleepTime ts = soonest;
		for (int t = 0; t < MAX_TURRETS; ++t)
		{
			if (m_turretAI[t] && !turned[t])
			{
				const UpdateSleepTime tmp = m_turretAI[t]->updateTurretAI();
				if (tmp < ts)
					ts = tmp;
			}
		}
		m_ra3TurretSleepLast = ts;
		if (ts < getWakeFrame())
			setWakeFrame(obj, ts);
	}
	// (rules 4, E240 12-12, L8 INTERLEAVE_PICK) the AI's own current weapon back (the original's +20 the pick does not change)
	RA3WeaponSet::of(obj).ra3InterleaveRestore();
	// (rules 4, E219 12-08 / 12-11, 10'-d MONITOR_SAME_FRAME) 14 taken off at step 1 and not put on again by this round's shots: its
	// monitor looks now, after the weapon's update (7AB730; not at step 1: the next shot's Fire puts 14 on again in this round)
	if (ra3Off14 && !obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON))
		RA3OCLMonitorUpdate::ra3MonitorFiringOff(obj);
	// 4 AP2-4's check after the shots (update() did it after its machine): no shot moved the deadline on -> its busy time over now.
	// The command kept meanwhile: at the next AI update (CSE_RA3_FIRE_ROUND_CLIPBACK_OLD=1: given here, as before after the machine)
	if (clip && m_ra3BusyClipUntil != 0 && m_ra3BusyClipUntil == m_ra3BusyUntil && now >= m_ra3BusyUntil)
	{
		m_ra3BusyUntil = 0;
		m_ra3BusyClipUntil = 0;
		m_ra3BusyOwnsIgnore = FALSE;
		RA3SpecialAbilityUpdate::setNamedStatus(obj, "IGNORE_AI_COMMAND", FALSE);
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: busy time over after the fire round (a shot's deadline, no shot)\n", now,
				(unsigned)obj->getID());
		if (m_ra3FreezeUntil == 0)
		{
			const char *cb = CSE_LOGIC_ENV("CSE_RA3_FIRE_ROUND_CLIPBACK_OLD");
			if (cb != nullptr && cb[0] == '1')
				ra3GiveKeptCommand();
			else
				m_ra3GiveKeptNextUpdate = TRUE;
		}
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
}

void RA3AIUpdateInterface::ra3FireRoundNeutralNote( const Object *obj, const char *where )
{
	static const Bool s_log = getenv("CSE_RA3_FIRE_ROUND_LOG") != nullptr && getenv("CSE_RA3_FIRE_ROUND_LOG")[0] == '1';
	if (s_log && ra3FireRoundOn(obj))
		fprintf(stderr, "[fireround] f%u %u %s: a Generals neutral attack state fires in the AI update (%s)\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), where);
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B2) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
/** 7AE860 for TEMPORARILY_BUSY (8), E1 + E2: nothing when that frame is not ahead; the cell it stands on claimed as its goal, each time; the
	frame written over, sooner or later as it is; those inside with it (ra3FreezeRiders). (Type 8 has no sound, no look and no event) */
/** (7AE860 -> 6DD630, E1 + E2) its modules hear of the type 8 when it is new on it, as of any other: a hook lets go (7CD790: all but HELD), what is
	* called in is called off (771250: it goes on under HELD alone), a dash ends (7C8B60). Not a magnet (73D490: 1, 2 and 5). A lifter is told by who takes
	* it (RA3GatherEjectUpdate::take); a field of invisibility looks for itself. CSE_RA3_BUSY_TELLS_OLD=1: they are not told */
static void tellOfBusy( Object *obj )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BUSY_TELLS_OLD");
	if (Sage::tiberiumGame() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	RA3GrapplingHookUpdate::ra3NoteDisabled(obj, DISABLED_COUNT);		// (none of the engine's types)
	RA3OCLMonitorUpdate::ra3NoteBusy(obj);
	RA3MovementSpecialPower::ra3NoteDisabled(obj);
}

void RA3AIUpdateInterface::ra3StartFreeze( UnsignedInt until )
{
	Object *me = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (until <= now)
		return;
	const Bool isNew = !ra3FrozenNow();
	// a reload waiting to begin is its weapon set's step, which does not run from here on (7114B0): it does not cut this one short
	if (ra3BusyStopsOn() && m_ra3FreezeAtFrom > now)
		m_ra3FreezeAtFrom = m_ra3FreezeAtUntil = 0;
	if (RA3Pathfinder *grid = RA3Pathfinder::get())
		grid->noteGoal(me);		// (7AE860: 688470, then 6B1B40)
	if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
		TheAI->pathfinder()->updateGoal(me, me->getPosition(), me->getLayer());
	const Bool other = m_ra3FreezeUntil != until;
	m_ra3FreezeUntil = until;
	if (isNew)
		tellOfBusy(me);
	if (other)
		ra3FreezeRiders(until);
	setWakeFrame(me, UPDATE_SLEEP_NONE);
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: frozen till %u\n", now, (unsigned)me->getID(), until);
}

/** (7AE860, 745A50: the container's slot 4, 6E8C60, E1) with PassDisabilityToRiders those inside have the same time (0: none), unless
	IgnoreDisabledBitsForRiders names the type: the data's three leave it as it is, UNDERPOWERED and EMP (asked by PARALYZED, which is none of
	them: the engine has no bit for TEMPORARILY_BUSY). CSE_RA3_FREEZE_RIDERS_OLD=1: they are not frozen */
void RA3AIUpdateInterface::ra3FreezeRiders( UnsignedInt until )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FREEZE_RIDERS_OLD");
	ContainModuleInterface *contain = getObject()->getContain();
	const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr;
	if (inside == nullptr || Sage::tiberiumGame() || (old != nullptr && old[0] == '1') ||
		!RA3OpenContain::passesDisabledToRiders( contain, DISABLED_PARALYZED ))
		return;
	for (Object *rider : *inside)
		if (RA3AIUpdateInterface *its = RA3AIUpdateInterface::of( rider ))
		{
			if (until != 0)
				its->ra3StartFreeze( until );
			else
				its->ra3ClearFreeze();
		}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, result-A package 2 A) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3StartFreezeFrom( UnsignedInt from, UnsignedInt until )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (until <= now || until <= from)
		return;
	if (from > now)
	{
		m_ra3FreezeAtFrom = from;
		m_ra3FreezeAtUntil = until;
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: frozen from %u till %u (a HoldDuringReload weapon's reload)\n", now,
				(unsigned)getObject()->getID(), from, until);
		return;
	}
	ra3StartFreeze(until);
	RA3WeaponStatuses::set(getObject(), "IS_RELOADING_WEAPON", TRUE);
	m_ra3Reloading15Until = until;
}

//-------------------------------------------------------------------------------------------------
/// (Object +620 bit 8, TEMPORARILY_BUSY) from the frame it is given (a reload's: from the one it was given for) up to its last, which 745E10
/// takes off as that frame begins (E1)
Bool RA3AIUpdateInterface::ra3FrozenNow() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool byReload = m_ra3FreezeAtFrom != 0 && m_ra3FreezeAtFrom <= now && now < m_ra3FreezeAtUntil;
	return byReload || now < m_ra3FreezeUntil;
}

//-------------------------------------------------------------------------------------------------
/// 745A50 for the same (E1): off now, and those inside with it
void RA3AIUpdateInterface::ra3ClearFreeze()
{
	const Bool was = m_ra3FreezeUntil != 0;
	m_ra3FreezeUntil = m_ra3FreezeAtFrom = m_ra3FreezeAtUntil = 0;
	if (!was)
		return;
	if (RA3Pathfinder *grid = RA3Pathfinder::get())
		grid->claimNotedGoal(getObject());	// (745A50 -> 6B1E60)
	ra3FreezeRiders( 0 );
	// an ability's order kept meanwhile runs at its next update, as it does when the time runs out (7D9F10, 7DA034)
	if (ra3BusyStopsOn() && m_ra3KeptWhileIgnoring)
	{
		m_ra3GiveKeptNextUpdate = TRUE;
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B3) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3GiveKeptCommand()
{
	if (!m_ra3KeptWhileIgnoring)
		return;
	m_ra3KeptWhileIgnoring = FALSE;
	// (S-A2, K) a power's order kept (ra3KeepPowerOrder): through its module (gone with its module or its target)
	if (m_ra3KeptPower != nullptr)
	{
		const RA3SpecialPowerTemplate *power = m_ra3KeptPower;
		m_ra3KeptPower = nullptr;
		Object *me = getObject();
		RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(me, power);
		Object *target = m_ra3KeptPowerTarget != INVALID_ID ? TheGameLogic->findObjectByID(m_ra3KeptPowerTarget) : nullptr;
		const Bool gone = spm == nullptr || (m_ra3KeptPowerTarget != INVALID_ID && (target == nullptr || target->isEffectivelyDead()));
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: the power %s kept meanwhile %s\n", TheGameLogic->getFrame(),
				(unsigned)me->getID(), power->getName().str(), gone ? "dropped (its module or target gone)" : "given");
		if (gone)
			return;
		ra3DupForget();	// (S-B; r34 A (c), E1: 7D9F10)
		// CustomSageEngine (rules 4, S-A1b; t35a, E3: 1021's kamikaze re-sent at 2260 unpacks from 2261, triggers 2268 = the re-send
		// + 1 + its UnpackTime) the power given back starts its steps the next frame. CSE_RA3_REEXEC_DELAY_OLD=1: this frame.
		// Only RA3SpecialAbilityUpdateOld.inl asks (its own machine, 73F6E0, begins as it is ordered)
		const Bool ra3Delay = RA3Pathfinder::ra3Rules4Game() &&
			!( CSE_LOGIC_ENV("CSE_RA3_REEXEC_DELAY_OLD") && CSE_LOGIC_ENV("CSE_RA3_REEXEC_DELAY_OLD")[0] == '1' );
		RA3SpecialAbilityUpdate::setReexecDelay(ra3Delay);
		if (target != nullptr)
			spm->doSpecialPowerAtObject(target, m_ra3KeptPowerOptions);
		else if (m_ra3KeptPowerAtPos)
			spm->doSpecialPowerAtLocation(&m_ra3KeptPowerPos, m_ra3KeptPowerAngle, m_ra3KeptPowerOptions);
		else
			spm->doSpecialPower(m_ra3KeptPowerOptions);
		RA3SpecialAbilityUpdate::setReexecDelay(FALSE);
		return;
	}
	// (rules 4, F-21c) with the one slot a kept command is there already, given back by update() once the gate lets it
	if (ra3OneSlotOn())
		return;
	if (!m_ra3HasCurrent || m_ra3Current.getCommandType() == AICMD_NO_COMMAND)
		return;
	m_ra3Stored = m_ra3Current;
	m_ra3HasStored = TRUE;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: the command kept while ignoring given\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID());
	ra3RestoreStoredCommand();
}

//-------------------------------------------------------------------------------------------------
/** (S-A2, K) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3KeepPowerOrder( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle,
	UnsignedInt options )
{
	if (power == nullptr || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) || RA3Orders::givingModuleOrder())
		return FALSE;
	if (CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD")[0] == '1')
		return FALSE;
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	const Bool ignoring = (ignoreAI >= 0 && RA3WeaponStatuses::isOn(getObject(), ignoreAI)) ||
		(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving));
	if (ra3FrozenNow())
	{
		const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
		const char *grinderOld = CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD");
		if (!(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
			if (const RA3SpecialPowerModule *ra3sp = RA3ObjectExtension::specialPowerModule(getObject(), power))
				if (ra3sp->ignoresTemporarilyBusy())
					return FALSE;
	}
	if (!ignoring && ra3FrozenNow() && RA3SpecialPowerModule::ra3DisabledGateOn())
	{
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: power %s dropped (frozen: the gate, 70AB10)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), power->getName().str());
		return TRUE;
	}
	if (!((ignoring && m_ra3BusyUntil != 0) || ra3FrozenNow()))
		return FALSE;
	m_ra3KeptPower = power;
	m_ra3KeptPowerTarget = target != nullptr ? target->getID() : INVALID_ID;
	m_ra3KeptPowerAtPos = target == nullptr && pos != nullptr;
	if (m_ra3KeptPowerAtPos)
		m_ra3KeptPowerPos = *pos;
	m_ra3KeptPowerAngle = angle;
	m_ra3KeptPowerOptions = options;
	// (the one slot: over the command kept before; rules 4, F-21c: that is m_ra3Stored, m_ra3Current is the last command run,
	// AI+0x370, which a kept order does not touch)
	if (!ra3OneSlotOn())
		m_ra3HasCurrent = FALSE;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = TRUE;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: power %s at %s kept, not run (busy / frozen)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), power->getName().str(), target != nullptr ? "an object" : pos != nullptr ? "a place" : "none");
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, G-17) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3Leaving93On()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LEAVING93_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3ExitLeg1On()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_EXIT_LEG1_OLD");
	return ra3Leaving93On() && !(v != nullptr && v[0] == '1');
}

void RA3AIUpdateInterface::ra3ExitLegEnded()
{
	if (!ra3ExitLeg1On())
		return;
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	if (!(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving)))
		return;	// (the second leg's end: 746B00 finds nothing on)
	RA3WeaponStatuses::set(getObject(), "IS_LEAVING_FACTORY", FALSE);
	setCanPathThroughUnits(FALSE);	// (AI+0x43C = 0)
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: the exit path's first leg ended: 93 off (EXIT_LEG1)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID());
	ra3LeftFactory();
}
Bool RA3AIUpdateInterface::ra3HoldWhileLeaving( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle,
	UnsignedInt options )
{
	if (power == nullptr || !ra3Leaving93On() || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) ||
	    RA3Orders::givingModuleOrder() || getObject()->isEffectivelyDead())
		return FALSE;
	if (CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD")[0] == '1')
		return FALSE;
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	if (!(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving)))
		return FALSE;
	// (as ra3KeepPowerOrder's slot: over the command kept before; a command after it drops it, aiDoCommand's gate)
	m_ra3KeptPower = power;
	m_ra3KeptPowerTarget = target != nullptr ? target->getID() : INVALID_ID;
	m_ra3KeptPowerAtPos = target == nullptr && pos != nullptr;
	if (m_ra3KeptPowerAtPos)
		m_ra3KeptPowerPos = *pos;
	m_ra3KeptPowerAngle = angle;
	m_ra3KeptPowerOptions = options;
	if (!ra3OneSlotOn())	// (rules 4, F-21c: AI+0x370, the last command run, not touched by a kept order)
		m_ra3HasCurrent = FALSE;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = TRUE;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: power %s at %s kept, not run (IS_LEAVING_FACTORY)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), power->getName().str(), target != nullptr ? "an object" : pos != nullptr ? "a place" : "none");
	return TRUE;
}

/// (ours, as above) 802690 (E1), the way out of a factory is over: 746B00 puts status 93 IS_LEAVING_FACTORY off, and what was kept for it is
/// given by the next 7D9F10
void RA3AIUpdateInterface::ra3LeftFactory()
{
	const Object *me = getObject();
	if (me->isEffectivelyDead() || !m_ra3KeptWhileIgnoring)
		return;
	m_ra3GiveKeptAfterExit = TRUE;
	wakeUpNow();
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: out of its factory (7 ended): the kept one at the next AI update\n",
			TheGameLogic->getFrame(), (unsigned)me->getID());
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, T38-1) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3Ai1084() const
{
	if (m_ra3Push.yieldRefused)
		return TRUE;
	// (7F5F50, 7F5FC0, E1 + E2) on as long as it goes along waypoints exactly (4 and 5). CSE_RA3_EXACT_1084_OLD=1: not
	if (canPathThroughUnits() && getStateMachine() != nullptr && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_EXACT_1084_OLD") ))
	{
		const StateID state = getCurrentStateID();
		if (state == AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT || state == AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT)
			return TRUE;
	}
	const char *v = CSE_LOGIC_ENV("CSE_RA3_EXIT_1084_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || getStateMachine() == nullptr)
		return FALSE;
	// CustomSageEngine (rules 4, E265 12-16, EXIT_LEG1; R52TA-4: 746B00 clears AI+1084's source with 93 at the first leg's end, E2; t39x, E3) the
	// root in 7 and 93 still on: the first leg only (the second leg's line queries 0x3E, a standing friend blocks them).
	// CSE_RA3_EXIT_LEG1_OLD=1: all of 7, as before (below)
	if (ra3ExitLeg1On())
	{
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		return getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH && leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving);
	}
	return getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E199 12-07, the 12-07 order's 8d, DISABLED_CMD_KEEP; CSE_RA3_DISABLED_CMD_KEEP_OLD) TRUE: aiDoCommand keeps this
	command in the one slot, not run (787500 -> 6EFEA0: the object has a disabled type its AI module does not process, 6DEDC0's subset
	test against the module's mask, vt+8; R48-A2 / R48A-16, E2: 0x8 HELD for the AI family; ours getDisabledTypesToProcess). Not with
	CSE_RA3_STORED_ONESLOT_OLD=1 (no slot of the original's), not for one dead,
	nor an ability's approach (the original's ability machine, no command), nor a module's command with
	CSE_RA3_MODULE_CMD_STORE_OLD=1 (as the 77 / 93 slot). (An order can have a path of its own, +0x50, which the slot keeps too: 830220. None is
	given one, and none of 787500's cases reads it, E1.) 787500 also puts status 167 on one with 168: only state 68's child of a ship does (7EF4B0) */
// (rules 4, E226 12-11, the third cycle's L2; R49-24 (b), r49_result_C 1 (b): 787500's entry vt+0x29C = 755AF0 refuses a dying object
// (+0x471 bit 0) before the slot, 787527 -> 787D42; one kept is refused again when 7DA034 gives it, the slot -1, E1 + E2) "not for one dead"
// here and update()'s pending branch's "not given to one dead" are the original's: settled
Bool RA3AIUpdateInterface::ra3DisabledKeeps( const Object *obj, const DisabledMaskType &aiMask, const AICommandParms *parms )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DISABLED_CMD_KEEP_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || !RA3AIUpdateInterface::ra3OneSlotOn())
		return FALSE;
	if (obj == nullptr || obj->isEffectivelyDead())
		return FALSE;
	DisabledMaskType dis = obj->getDisabledFlags();
	// (CSE_RA3_KNOCKDOWN_NODISABLE_OLD=1's way; E199 phase B: e199dg1 / dg2, debris_t22g2 and ai_combat_assign) our knock-down's lying (ShockEffect: PARALYZED till it
	// stands up, setRA3KnockdownUntil) is not a disabled type of the original's: 778D00 / 757950 (round 27 sm27, round 32 ms32, E1)
	// call no 7AE860, and t39b (E3: debris_t22g2's split lines) has the Peacekeepers' moves run then; so a PARALYZED that ends no
	// later than the knock-down under way keeps nothing. (The original's knock-down puts no disabled type on: it holds the fire request and its AI's
	// machine, R51A-17 / -18, E2)
	const UnsignedInt knock = RA3ObjectExtension::knockdownUntil(obj);
	// (rules 4, E226 12-11, KNOCKDOWN_NODISABLE: the knock-down puts no PARALYZED now, R49-10; a PARALYZED then is another source's: kept)
	if (!RA3ObjectExtension::knockNoDisableOn() && dis.test(DISABLED_PARALYZED) && knock != 0 && TheGameLogic->getFrame() < knock &&
		obj->getDisabledUntil(DISABLED_PARALYZED) <= knock)
		dis.set(DISABLED_PARALYZED, 0);
	if (!dis.any() || aiMask.testForAll(dis))
		return FALSE;
	if (RA3Orders::givingModuleOrder())
	{
		if (RA3Orders::givingAbilityApproach())
			return FALSE;
		const char *m = CSE_LOGIC_ENV("CSE_RA3_MODULE_CMD_STORE_OLD");
		if (m != nullptr && m[0] == '1')
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E226 12-11, the third cycle's L2: DISABLED_TOGGLE_KEEP) see AIUpdate.h. The original's quirk kept (DEVLOG's own
	section; R49-24, r49_result_C-cont 7-1: 787500 -> 6EFEA0 -> 787D36, 830220's one slot): a press kept so is dropped by any command after
	it (the toggle not switched: aiDoCommand's gates drop m_ra3KeptPower), and it drops a command kept before it. What 73F6E0 puts on at the press is
	RA3SpecialAbilityUpdate's; 77 without a busy time (the spider hole's): RA3OrderChain waits with it (81D5E0) */
// (rules 4, E256 12-14, R51-16 = R51B-52, r51_result_B-cont 16-4: 81D5E0 -> 7176C0 -> 70AB10, E2 gate + E1 path) its disabled branch (below:
// ra3DisabledKeeps) is out of reach in the original too, but for HELD with another type (one bit in common lets a press through the gate,
// the original's quirk): a press with a disabled bit its power does not ignore is refused at the gate (SpecialPowerModule::ra3GateBlocks)
// and makes no 85; kept as it is (dead code there, no CRC). Its frozen branch (ra3KeepPowerOrder): with SP_DISABLED_GATE on, dropped
//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3KeepToggleOrder( const RA3SpecialPowerTemplate *power, UnsignedInt options )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DISABLED_TOGGLE_KEEP_OLD");
	if (power == nullptr || !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || getObject()->isEffectivelyDead())
		return FALSE;
	// 77 with a busy time, the frozen time: as an ability's order (S-A2), given at their end
	if (ra3KeepPowerOrder(power, nullptr, nullptr, INVALID_ANGLE, options))
		return TRUE;
	// a disabled type its AI does not process: aiDoCommand's ra3DisabledKeeps, as for a command with no path
	if (!ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) || RA3Orders::givingModuleOrder())
		return FALSE;
	AICommandParms none(AICMD_NO_COMMAND, CMD_FROM_AI);
	if (!ra3DisabledKeeps(getObject(), getDisabledTypesToProcess(), &none))
		return FALSE;
	m_ra3KeptPower = power;
	m_ra3KeptPowerTarget = INVALID_ID;
	m_ra3KeptPowerAtPos = FALSE;
	m_ra3KeptPowerAngle = INVALID_ANGLE;
	m_ra3KeptPowerOptions = options;
	if (!ra3OneSlotOn())
		m_ra3HasCurrent = FALSE;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = TRUE;
	m_ra3GiveKeptNextUpdate = TRUE;	// (7DA034: the first AI update after the disable; it does not run before)
	wakeUpNow();
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: toggle %s kept, not switched (disabled)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), power->getName().str());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (787500, 6D3AD0, E1) it is under way along a path (AI+336, +548) whose next node, or the last one at its end, is not an ordinary one (+32)
Bool RA3AIUpdateInterface::ra3NextNodeSpecial() const
{
	if (m_ra3Mover == nullptr || m_locomotorGoalType == NONE)
		return FALSE;
	const RA3MoverPath &path = m_ra3Mover->getPath();
	if (path.head() < 0 || path.cursor() < 0)
		return FALSE;
	const Int next = path.node( path.cursor() ).next;
	return path.node( next >= 0 ? next : path.cursor() ).special != RA3_NODE_NORMAL;
}

/// CSE_RA3_ORD_RUNNING_KEEP_OLD=1: an order from the unit's own states runs at once, a move of its own as a temporary one of 20 seconds;
/// CSE_RA3_ORD_NODE_KEEP_OLD=1: one on a special node runs at once
Bool RA3AIUpdateInterface::ra3OwnMovesKept()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ORD_RUNNING_KEEP_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && ra3StoredCommandsOn() && !(old != nullptr && old[0] == '1');
}

Bool RA3AIUpdateInterface::ra3KeepsForNow() const
{
	const char *nodeOld = CSE_LOGIC_ENV("CSE_RA3_ORD_NODE_KEEP_OLD"), *gateOld = CSE_LOGIC_ENV("CSE_RA3_STORED_GATE_OLD");
	if (RA3Orders::givingAbilityApproach())
		return FALSE;	// (an ability's machine goes near by itself, it gives no order)
	return (ra3OwnMovesKept() && SageFsm::rootIsRunning( this )) ||
		(RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(nodeOld != nullptr && nodeOld[0] == '1') &&
		 !(gateOld != nullptr && gateOld[0] == '1') && ra3StoredCommandsOn() && RA3Push::active( getObject() ) &&
		 ra3NextNodeSpecial());
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3KeepOrder( const AICommandParms &parms )
{
	m_ra3Stored.store(parms);
	m_ra3HasStored = m_ra3RestorePending = TRUE;
	m_ra3KeptWhileIgnoring = FALSE;
	m_ra3KeptPower = nullptr;
	wakeUpNow();
}

/** (73F6E0, 787500, 6EFEA0, 7DA034, E1) an ability begins as it is ordered; its order 85 to its unit goes through the same gate as any other: with
	* status 77 or 93 on, a disabled type its AI does not process (TEMPORARILY_BUSY too), its root in its own update or its next path node a special
	* one, it takes the one slot, and the unit goes on with what it does till its AI update may run it. (77 in a hole, with a vehicle on top of it: a
	* player's order to come out waits for that as well, 81D5E0, RA3OrderChain.) CSE_RA3_ABILITY_START_FIRST_OLD=1: the unit into 96 at once, and
	* what a script fires at a unit that is held is kept whole or dropped */
static const AICommandType RA3_CMD_DO_SPECIAL_POWER = (AICommandType)85;	///< (the original's number; the engine's own list ends before it)

Bool RA3AIUpdateInterface::ra3AbilityStartsFirst()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ABILITY_START_FIRST_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && ra3OneSlotOn() && ra3StoredCommandsOn();
}

Bool RA3AIUpdateInterface::ra3KeepPowerState( UnsignedInt power, Object *target, Bool byScript )
{
	const Object *me = getObject();
	if (!ra3AbilityStartsFirst() || !RA3StateMachine::usedFor( me ) || me->isEffectivelyDead())
		return FALSE;
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND"), leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	AICommandParms parms(RA3_CMD_DO_SPECIAL_POWER, CMD_FROM_AI);
	parms.m_intValue = (Int)power;
	parms.m_obj = target;
	const Bool waits = (leaving >= 0 && RA3WeaponStatuses::isOn( me, leaving )) ||
		(ignoreAI >= 0 && RA3WeaponStatuses::isOn( me, ignoreAI )) ||
		(ra3FrozenNow() && (byScript || TheGlobalData->m_ra3Only)) || ra3KeepsForNow() || ra3DisabledKeeps( me, getDisabledTypesToProcess(), &parms );
	if (!waits)
		return FALSE;
	ra3KeepOrder( parms );
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: its ability %u began, the order 96 kept\n", TheGameLogic->getFrame(), (unsigned)me->getID(), power);
	return TRUE;
}

/** (572D80 -> 787500, 6EFEA0, E1) command 82, given to one that was just taken in, waits as any other: status 77 or 93 on, a disabled type its AI does not
	* process (HELD it does), its next path node a special one. It walks on meanwhile, and its state 15 sends it to 77 too (7F2430).
	* CSE_RA3_GARRISON_KEPT_OLD=1: at once */
static const AICommandType RA3_CMD_GARRISON = (AICommandType)82;	///< (the original's number)

Bool RA3AIUpdateInterface::ra3KeepGarrison( CommandSourceType cmdSource )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GARRISON_KEPT_OLD");
	const Object *me = getObject();
	if ((old != nullptr && old[0] == '1') || !Sage::isRedAlert3Family() || !ra3OneSlotOn() || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor( me ))
		return FALSE;
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND"), leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	const AICommandParms parms(RA3_CMD_GARRISON, cmdSource);
	if (!(leaving >= 0 && RA3WeaponStatuses::isOn( me, leaving )) && !(ignoreAI >= 0 && RA3WeaponStatuses::isOn( me, ignoreAI ))
		&& !ra3FrozenNow() && !ra3KeepsForNow() && !ra3DisabledKeeps( me, getDisabledTypesToProcess(), &parms ))
		return FALSE;
	ra3KeepOrder( parms );
	return TRUE;
}

/// (830320, E1) what waited was aimed at something that is no more: nothing is run. CSE_RA3_STORED_GONE_OLD=1: run without it
static Bool ra3AimIsGone( const AICommandParmsStorage &kept )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_STORED_GONE_OLD");
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && kept.getCommandObjectID() != INVALID_ID &&
		TheGameLogic->findObjectByID( kept.getCommandObjectID() ) == nullptr;
}

/// what waited in the slot is run: an ability's order 96, or a command as any other
void RA3AIUpdateInterface::ra3RunKept( const AICommandParms &parms )
{
	// (7D9F10: 74AD30 with 0x6F, 74AD80; E1) status 111 is on while it is carried out: a path begins where the unit is on it (7F5AC0, 7F5D90).
	// CSE_RA3_PATH_RESUME_OLD=1: not
	struct Carried
	{
		explicit Carried(Object *obj) : m_obj(ra3PathRuleOn(CSE_LOGIC_ENV("CSE_RA3_PATH_RESUME_OLD")) ? obj : nullptr) { set(TRUE); }
		~Carried() { set(FALSE); }
		void set(Bool on) { if (m_obj != nullptr) RA3WeaponStatuses::set(m_obj, "EXECUTING_STORED_COMMAND", on); }
		Object *m_obj;
	} carried(getObject());
	if (parms.m_cmd == RA3_CMD_DO_SPECIAL_POWER)
		RA3SpecialAbilityUpdate::takeUnitFor( getObject(), (UnsignedInt)parms.m_intValue, parms.m_obj );
	else if (parms.m_cmd == AICMD_BUSY && parms.m_intValue > 0 && ra3LastBusyOn())
		ra3BusyFor( (UnsignedInt)parms.m_intValue );	// (6F0310)
	else if (parms.m_cmd == RA3_CMD_GARRISON)
		ra3Garrison( parms.m_cmdSource );
	else
		aiDoCommand( &parms );
}

void RA3AIUpdateInterface::ra3ForgetKeptOrder()
{
	m_ra3HasStored = m_ra3RestorePending = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::aiDoCommand(const AICommandParms* parms)
{
	RA3OreMinerBehavior *ra3Miner = RA3OreMinerBehavior::of(getObject());
	Bool ra3MinerWasInExit = FALSE;
	if (ra3Miner != nullptr)
		ra3Miner->onAIDoCommandBefore(this, ra3MinerWasInExit);
	struct RA3MinerCmdGuard
	{
		RA3OreMinerBehavior *miner;
		AIUpdateInterface *ai;
		Bool wasInExit;
		~RA3MinerCmdGuard() { if (miner != nullptr) miner->onAIDoCommandAfter(ai, wasInExit); }
	} ra3MinerCmdGuard = { ra3Miner, this, ra3MinerWasInExit };
	if (parms->m_cmdSource == CMD_FROM_PLAYER && RA3EmotionTrackerUpdate::ra3IsEmotionPreventingPlayerCommands(getObject()))
		return;
	// (Command & Conquer 3, 60B99D) one that is with another is not any more once the player tells it something
	if (parms->m_cmdSource == CMD_FROM_PLAYER && m_combineParent != INVALID_ID)
		uncombine();
	// (Command & Conquer 3, 61BD26) a squad: its members hear of it first
	if (getObject()->isKindOf(KINDOF_MOB_NEXUS))
		if (RA3HordeContain *horde = RA3HordeContain::of(getObject()))
			horde->onOrder(parms->m_cmd, parms->m_obj);
	m_ra3AssistDropped = INVALID_ID;	// (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: a new command; only ever set with the switch on)
	if (parms->m_cmdSource == CMD_FROM_AI)
		PerfStats::count(PerfStats::CNT_AI_COMMANDS);	// (e12_ai) -perfReport (reads only)
	// TheSuperHackers @info The AiCommandParms for m_obj, m_otherObj and m_team should be null tested before use.
	// These variables could relate to a deleted object when a pending command is reconstituted.

	// CustomSageEngine (IDA round 17, E1: 787500, the AI's command entry; test11b T3): while its object has Red Alert 3's status
	// IGNORE_AI_COMMAND (77: Object+136 0x2000, counted from Object+128 bit 0; ours: RA3SpiderHoleUpdate's, a Tank Bounty
	// Hunter in its hole with a vehicle on top of it) or IS_LEAVING_FACTORY (93: Object+136 0x20000000; nothing of ours
	// sets it), a command is not run: it only becomes its current one (AI+784; the last one wins), given back by a toggle
	// with RECONSTITUTE_STORED_COMMAND (RA3ToggleAbilityUpdate: out of the hole). The original's exception, its
	// command 45 with +68 above 0 (busy for so many frames: 71B640), runs all the same: ra3BusyFor, which does not come here. Not here its
	// disabled bits (ours refuse a command, isAllowedToRespondToAiCommands). CSE_RA3_DIG_KEEP_ORDER_OLD=1: run, as before
	// (rules 4, E199 12-07, 8d: those disabled bits are kept now, below the 77 / 93 slot: ra3DisabledKeeps; ours never refused them,
	// isAllowedToRespondToAiCommands does not look. CSE_RA3_DISABLED_CMD_KEEP_OLD=1: run, as before)
	// CustomSageEngine (rules 4, the BUSY package B1 / B2; the coordinator 11-18; 787500 -> 6EFEA0, E1; R34-01 (c), R34-03,
	// R34-04, E2) the same for an ability's busy time (its IGNORE_AI_COMMAND: ra3StartBusy) and frozen time (the
	// original's DISABLED TEMPORARILY_BUSY, a disabled unit's command kept too: ra3StartFreeze, ra3FrozenNow); the kept one
	// runs at the end (update: ra3GiveKeptCommand). CSE_RA3_ABILITY_BUSY_OLD=1 / CSE_RA3_ABILITY_FREEZE_OLD=1: neither starts
	// (S-A1 v3, the store slot; R34-01 (c), E1+E2: 787500 keeps every command, any source, in one slot (AI+784, the last one
	// wins), but command 45 with frames; t33cE (E3): the Yari's second kamikaze kept over five moves, the ability started
	// again at the end) an ability's command too, given back at the end (ra3GiveKeptCommand: through the ability's module).
	// Rules 4; CSE_RA3_ABILITY_STORESLOT_OLD=1: an ability's command passes, as before
	// (787500 -> 755AF0, E1) what it does not listen to at all is not kept either. CSE_RA3_REFUSE_FIRST_OLD=1: kept, and refused when it is given
	const char *refuseOld = CSE_LOGIC_ENV("CSE_RA3_REFUSE_FIRST_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(refuseOld != nullptr && refuseOld[0] == '1') && !isAllowedToRespondToAiCommands(parms))
		return;
	const Bool ra3StoreSlotOn = RA3Pathfinder::ra3Rules4Game() &&
		!(CSE_LOGIC_ENV("CSE_RA3_ABILITY_STORESLOT_OLD") && CSE_LOGIC_ENV("CSE_RA3_ABILITY_STORESLOT_OLD")[0] == '1');
	if (ra3StoredCommandsOn() && RA3StateMachine::usedFor(getObject()) && (ra3StoreSlotOn || (parms->m_cmd != AICMD_COMMANDBUTTON &&
	    parms->m_cmd != AICMD_COMMANDBUTTON_POS && parms->m_cmd != AICMD_COMMANDBUTTON_OBJ)))
	{
		const Bool keepOld = CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD")[0] == '1';
		static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		if (!keepOld && ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(getObject(), ignoreAI)) ||
		                 (leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving)) || ra3FrozenNow()))
		{
			// CustomSageEngine (rules 4, F-21c; 787500 cmdb35.c 84-86, E1: 830220 writes the command over AI+0x310, the last one wins;
			// AI+0x370 / 0x3D0 not touched) into the one slot, given back by update() once the gate lets it (7D9F10 489-505)
			// CustomSageEngine (rules 4, R40D-9 / EX2-4; r40 D-cont 7.1, E1: 54B0A0 (cmd 5), 71B640 (cmd 45), 73B320 build their record and
			// call [AI+0x24]'s slot 0 = 787500) a module's command goes in through the same entry: kept in the one slot too (the last
			// one wins), not dropped. Not an ability's approach (RA3Orders::givingAbilityApproach: the original's ability machine, no
			// command). The original's exception, cmd 45 with frames (run all the same), has no command of ours (as before).
			// CSE_RA3_MODULE_CMD_STORE_OLD=1: dropped, as before
			const Bool ra3ModuleKept = RA3Orders::givingModuleOrder() && !RA3Orders::givingAbilityApproach() &&
			  RA3Pathfinder::ra3Rules4Game() &&
			  !(CSE_LOGIC_ENV("CSE_RA3_MODULE_CMD_STORE_OLD") && CSE_LOGIC_ENV("CSE_RA3_MODULE_CMD_STORE_OLD")[0] == '1');
			if ((!RA3Orders::givingModuleOrder() || ra3ModuleKept) && ra3OneSlotOn())
			{
				m_ra3HasStored = TRUE;
				m_ra3Stored.store(*parms);
				m_ra3RestorePending = TRUE;
				m_ra3KeptWhileIgnoring = FALSE;
				m_ra3KeptPower = nullptr;
				ra3TakesOrder(*parms, TRUE);
				wakeUpNow();
			}
			else if (!RA3Orders::givingModuleOrder())
			{
				ra3TakesOrder(*parms, TRUE);
				m_ra3HasCurrent = TRUE;
				m_ra3Current.store(*parms);
				m_ra3CurrentPending = TRUE;	// (rules 4, S-A4b) not run yet
				m_ra3HasStored = FALSE;
				m_ra3RestorePending = FALSE;
				m_ra3KeptWhileIgnoring = TRUE;	// (the BUSY package, B3: ra3GiveKeptCommand)
				m_ra3KeptPower = nullptr;	// (S-A2, K: the last one wins)
			}
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d kept, not run (IGNORE_AI_COMMAND / IS_LEAVING_FACTORY)\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)parms->m_cmd);
			return;
		}
		// (787500, E1, before 6EFC50 and its switch) any order that comes while the root machine is in its own update (+121), or while the
		// next node of its path is a special one, waits in the slot; 7D9F10 gives it (update()'s pending branch)
		if (ra3KeepsForNow())
		{
			m_ra3HasStored = TRUE;
			m_ra3Stored.store(*parms);
			m_ra3RestorePending = TRUE;
			m_ra3KeptWhileIgnoring = FALSE;
			m_ra3KeptPower = nullptr;
			ra3TakesOrder(*parms, TRUE);
			wakeUpNow();
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d (source %d) kept, not run (%s)\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), (int)parms->m_cmd, (int)parms->m_cmdSource,
					SageFsm::rootIsRunning(this) ? "its root is running" : "on a special path node");
			return;
		}
		// CustomSageEngine (rules 4, E199 12-07, the 12-07 order's 8d, DISABLED_CMD_KEEP; R47T-8 / R48-A3 / R48T-12 / R48A-17: 787500 -> 6EFEA0 ->
		// 787D36 -> 830220, E1 + E2; E3 t48t: the coil 996's idle kept on each of its 31 underpowered frames, given 3 / 3 by the first AI
		// update after the lift, 7DA034 -> 830320 -> 787500 caller 7DA0D9) a disabled type the AI does not process (ra3DisabledKeeps):
		// the command into the one slot (AI+0x310, the last one wins), not run; update()'s pending branch gives it back at its first AI
		// update, which does not run while so disabled (GameLogic::ra3UpdatePhases' gate = 4F81F0's: F + 1 after a lift in frame F).
		// CSE_RA3_DISABLED_CMD_KEEP_OLD=1: run, as before
		if (ra3DisabledKeeps(getObject(), getDisabledTypesToProcess(), parms))
		{
			m_ra3HasStored = TRUE;
			m_ra3Stored.store(*parms);
			m_ra3RestorePending = TRUE;
			m_ra3KeptWhileIgnoring = FALSE;
			m_ra3KeptPower = nullptr;
			ra3TakesOrder(*parms, TRUE);
			wakeUpNow();
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d (source %d) kept, not run (disabled %s)\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)parms->m_cmd, (int)parms->m_cmdSource,
					getObject()->isDisabledByType(DISABLED_EMP) ? "EMP" : getObject()->isDisabledByType(DISABLED_UNDERPOWERED) ?
					"UNDERPOWERED" : "another type");
			return;
		}
	}
	if (!isAllowedToRespondToAiCommands(parms))
		return;
	// CustomSageEngine (rules 4, S-B = SM-04 W-3a; r34 A (c), E1: 787500 keeps a command in its slot first, then 6EFC50, then runs it)
	// a repeated command dropped: not run, nothing changed (ra3DupDrops)
	if (ra3DupDrops(parms))
		return;
	// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14, 787613-787618 after 6EFC50, E3 + E1) the command
	// is run: noted for the weapon step (ra3NoteOrder; nothing else changes here). CSE_RA3_PREFIRE_CMD_CLEAR_OLD=1: nothing
	ra3NoteOrder(parms);
	// (an ability's button is command 85: it empties the slot as any other)
	ra3TakesOrder(*parms, parms->m_cmd == AICMD_COMMANDBUTTON || parms->m_cmd == AICMD_COMMANDBUTTON_POS || parms->m_cmd == AICMD_COMMANDBUTTON_OBJ);
	// CustomSageEngine (rules 4, SM-18; r34 R34-45, E1: cmdsrc34.c + gs27 787500) the original's 787500 has two branches by the
	// command's source here, after 6EFC50 and before its switch: (1) AI+0x40 set and the source not 2 (the computer):
	// 6D9920 puts the pending root machine AI+0x40 in AI+0x3C (the old one deleted unless AI+0x50C) and calls vt+0x1AC
	// (its other callers: 7C2C60, a team change / defect; 7D0A00, TEMPORARILY_DEFECTED cleared); (2) the source 0 (a
	// player) and AI+0x510 set: 7562A0 first detaches a combined child from its parent (the parent's id table +0x514,
	// statuses 131 / 132 COMBINED_PARENT / COMBINED_CHILD cleared with their messages). Neither is here: our root machine
	// is built once from AIUpdateModuleData::m_ra3MachineMode and never swapped, and 81 UnitAICombinedUnitState is not
	// built (SM-01: missing), so both would do nothing for us: no code. Not known: who writes AI+0x40 (a scan found only
	// the constructor 7B71A0 and 6D9920 itself, both 0). When 81 is built: a player's command to a combined child detaches
	// it first (7562A0's four steps); if a root machine swap is ever made: at the next command not from the computer, or
	// at the team change (6D9920)
	// CustomSageEngine (Red Alert 3, R11.3): a new command ends a reverse move (its order sets it again after the move), and
	// (S3) the turn to a facing once there
	m_ra3ReverseMove = FALSE;
	m_ra3HasFinalFacing = FALSE;
	// CustomSageEngine (rules 4, M3 commit D; IDA round 20 A 20.1.4, E1: 755E20, 755F10, 6D9630, 6D97D0, 6F0110-6F0290, the AI's
	// order functions, all write -1 to 784 / 880 / 976) a new command drops a stored or pending one. Every command here
	// did already (below) but an ability's button, which now does too, before the ability keeps the current one
	// (RA3SpecialAbilityUpdate / RA3ToggleAbilityUpdate store as the button runs: after this). Not a module's own order
	// (an ability's approach: the original's ability machine, no order function). From rules 3 on (RA3Push::rules3Up, the
	// user's decision of 2026-11-05; rules 2 as before). CSE_RA3_NEWCMD_CLEAR_OLD=1: as before
	const Bool newCmdClearOld = CSE_LOGIC_ENV("CSE_RA3_NEWCMD_CLEAR_OLD") && CSE_LOGIC_ENV("CSE_RA3_NEWCMD_CLEAR_OLD")[0] == '1';
	if (!newCmdClearOld && (m_ra3HasStored || m_ra3RestorePending) && ra3StoredCommandsOn() &&
		RA3StateMachine::usedFor(getObject()) && !RA3Orders::givingModuleOrder() && RA3Push::rules3Up(getObject()) &&
		(parms->m_cmd == AICMD_COMMANDBUTTON || parms->m_cmd == AICMD_COMMANDBUTTON_POS || parms->m_cmd == AICMD_COMMANDBUTTON_OBJ))
	{
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: stored command dropped by a new command (button, %d)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)parms->m_cmd);
		m_ra3HasStored = FALSE;
		m_ra3RestorePending = FALSE;
	}
	// (IDA round 13, 13.5) its current command (see ra3StoreCommand); one of its own drops a stored one (the ability it
	// was for is called off: the original's abort, which does not give it back)
	// (rules 4, S-B3 B3-4 = SM-04 W-3a step 3; r35 R35-01 (c), E1: cmdb35.c 525-539) only a command whose +88 byte is set
	// writes 787500's two slots as it runs (the stored one AI+0x310 = -1, the last command AI+0x370 = this one): one not
	// remembered (ra3DupRemembers: 48, the detach) leaves ours (m_ra3Current, m_ra3HasStored and the fields kept with them)
	// as they were. The exits (ra3DupExitType; E11's review A) are not left alone: their run functions (755E20 / 755F10,
	// r20 A 20.1.4, E1) write -1 to all three slots themselves: the stored one dropped as before, and no last command (after
	// it, below). 48's run function 755CD0 (gs27.c 29444, E1) writes none of the three in its own body (its vt+0x3E0 callee
	// not read); 0x59's 6F0050 not exported: r36 13. 0x370's "10 copied as 9": below. A module's order
	// (RA3Orders::givingModuleOrder) that goes through 787500 (ra3IsCommand) writes both as any other (54B0A0, 571D90 and 71B640 give +88 = 1,
	// E1); CSE_RA3_MODULE_LASTCMD_OLD=1: neither. CSE_RA3_DUPCMD_LASTSLOT_OLD=1: as before
	const Int ra3SlotType = s_ra3DupAs != 0 ? s_ra3DupAs : (Int)parms->m_cmd;
	const Bool ra3SlotKept = ra3DupOn() && !ra3DupLastSlotOld() && !ra3DupRemembers( ra3SlotType ) && !ra3DupExitType( ra3SlotType );
	const Bool ra3ByModule = RA3Orders::givingModuleOrder();
	if (ra3StoredCommandsOn() && RA3StateMachine::usedFor(getObject()) && (!ra3ByModule || (ra3ModuleLastOn() && ra3IsCommand())) &&
	    parms->m_cmd != AICMD_COMMANDBUTTON && parms->m_cmd != AICMD_COMMANDBUTTON_POS && parms->m_cmd != AICMD_COMMANDBUTTON_OBJ && !ra3SlotKept)
	{
		m_ra3HasCurrent = TRUE;
		m_ra3Current.store(*parms);
		// CustomSageEngine (rules 4, F-21c corrected; GB-5; R39-03 (a), E3: t22d-2 / t22c, every working miner's last = 9, dupt 10, from its
		// birth, given back with no point and no target) 787500 keeps an exit path (10) in AI+0x370 as a plain path (9), with no
		// point, path or target. CSE_RA3_STORED_ONESLOT_OLD=1: as it came, as before
		if (m_ra3HasCurrent && ra3OneSlotOn() && parms->m_cmd == AICMD_FOLLOW_EXITPRODUCTION_PATH)
		{
			AICommandParms ra3As9 = *parms;
			ra3As9.m_cmd = AICMD_FOLLOW_PATH;
			ra3As9.m_coords.clear();
			ra3As9.m_pos.zero();
			ra3As9.m_obj = nullptr;
			ra3As9.m_otherObj = nullptr;
			m_ra3Current.store(ra3As9);
		}
		m_ra3CurrentPending = m_ra3HasCurrent;	// (rules 4, S-A4b) its state noted once it has run (the end of this function)
		// CustomSageEngine (rules 4, F-21c; 787500 cmdb35.c 525-539, E1) with the one slot only a command given through one of 787500's
		// entries clears the stored slot as it runs: a Ra3DupOrderScope's (the give-back's too), the AI player's, the drones', and
		// any the player's or a script's (their messages and actions are entries; the scope's allow-list is only the filter's,
		// DEFERRED 250: stop, guard, waypoints are entries too); an exit's run function clears all three slots itself (755E20 /
		// 755F10); a call of ours outside them (the original's own calls without 787500, DEFERRED 250) leaves it.
		// CSE_RA3_STORED_ONESLOT_OLD=1: any command here clears it, as before
		const Bool ra3SlotStays = ra3OneSlotOn() && !ra3DupExitType( ra3SlotType ) &&
			!( ra3ModuleLastOn() ? ra3IsCommand() : s_ra3DupOrders > 0 || RA3Orders::givingAIPlayerOrder() || RA3Orders::givingSlaveOrder() ) &&
			parms->m_cmdSource != CMD_FROM_PLAYER &&
			parms->m_cmdSource != CMD_FROM_SCRIPT;
		if (ra3OneSlotOn() && ra3DupExitType( ra3SlotType ))
			m_ra3Has976 = FALSE;
		if (!ra3SlotStays)
		{
			// (F-21c corrected) the original leaves 976 as it is, but the ability it was kept for is called off by this command (787D27,
			// 773E10's abort: no 76D5D0) and the next one writes it anew (787EC0's 85): nothing gives it. So it goes here. Not for a
			// module's own order, which calls nothing off
			if (ra3OneSlotOn() && !ra3ByModule)
				m_ra3Has976 = FALSE;
			m_ra3HasStored = FALSE;
			ra3TakesOrder(*parms, TRUE);
			m_ra3RestorePending = FALSE;
			m_ra3KeptWhileIgnoring = FALSE;	// (the BUSY package, B3: it runs)
			m_ra3KeptPower = nullptr;	// (S-A2, K)
		}
		// (S-B3 B3-4; E11's review A) an exit: no last command (its run function's 880 = -1)
		if (ra3DupOn() && !ra3DupLastSlotOld() && ra3DupExitType( ra3SlotType ))
			m_ra3HasCurrent = FALSE;
	}
	// (S3-3, IDA round 11 11.6) a command of the player's or a script's (not its own modules', not an ability's button) while
	// an ability goes on: the original's main machine leaves state 96 and calls the ability off when it may be, without
	// packing first (RA3SpecialAbilityUpdate::onCommand). The skirmish AI's own commands do not (787D27: the source is not 2)
	// CustomSageEngine (rules 4, E256 12-14, the fourth cycle's no. 6 CANCEL_ABILITY_CMD; R51-18 = R51B-63 / -65, 787D27: status 73 and the command's
	// source (+4, AI+0x50) not 2, the computer's (8051A0's unit-list branch writes 2), E2 + E1 for the name) a command of any source but the
	// computer's: the dozer's (3) and the weapon switch's (4) too. Once the command has run (787D14-787D27, E2: below): onCommand answers to
	// the unit leaving 96 (7EEA40), then with status 73 on whatever is at work is called off (727AC0). CSE_RA3_CANCEL_ABILITY_CMD_OLD=1: the player's and a script's only, as before
	// CSE_RA3_CANCEL_AFTER_OLD=1: called off before the command runs
	const char *ra3AfterOld = CSE_LOGIC_ENV("CSE_RA3_CANCEL_AFTER_OLD");
	const Bool ra3CallsOff = RA3StateMachine::usedFor(getObject()) && !RA3Orders::givingModuleOrder() &&
	    (RA3SpecialAbilityUpdate::ra3CancelCmdOn() ? parms->m_cmdSource != CMD_FROM_AI :
	     (parms->m_cmdSource == CMD_FROM_PLAYER || parms->m_cmdSource == CMD_FROM_SCRIPT)) &&
	    parms->m_cmd != AICMD_COMMANDBUTTON && parms->m_cmd != AICMD_COMMANDBUTTON_POS && parms->m_cmd != AICMD_COMMANDBUTTON_OBJ;
	const Bool ra3CallsOffFirst = Sage::tiberiumGame() || !RA3Pathfinder::ra3Rules4Game() || (ra3AfterOld != nullptr && ra3AfterOld[0] == '1');
	if (ra3CallsOff && ra3CallsOffFirst)
		RA3SpecialAbilityUpdate::onCommand(getObject());
	// (S3-4, IDA round 11 11.8) the GUARD stance's guard point: the original's guard machine goes back to the point it
	// saved (MoveToGuardGoal), not to wherever its last fight began. Ours: where it stood when it first took a target
	// of its own after its last command (AIIdleState's mood targeting, or a friend hurt: ActiveBody); later fights come
	// back there too, even if it was pushed or thrown meanwhile. Any other command forgets it
	const Coord3D *guardAt = &parms->m_pos;
	if (ra3StancesApply())
	{
		if (parms->m_cmd != AICMD_GUARD_RETALIATE)
			m_ra3HasGuardPoint = FALSE;
		else
		{
			if (!m_ra3HasGuardPoint)
			{
				m_ra3GuardPoint = parms->m_pos;
				m_ra3HasGuardPoint = TRUE;
			}
			guardAt = &m_ra3GuardPoint;
		}
	}

#ifdef ALLOW_SURRENDER
	// surrendered items have very limited options, and only via AI cmds
	if (isSurrendered())
	{
		if (parms->m_cmdSource != CMD_FROM_AI)
			return;

		switch (parms->m_cmd)
		{
			case AICMD_MOVE_TO_POSITION:
			case AICMD_MOVE_TO_OBJECT:
			case AICMD_IDLE:
			case AICMD_ENTER:
			case AICMD_EXIT:
				break;

			default:
				DEBUG_LOG(("ignoring ai cmd due to surrender condition"));
				return;
		}
	}
#endif


	switch (parms->m_cmd)
	{
		case AICMD_MOVE_TO_POSITION:
		case AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING:
			privateMoveToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_OBJECT:
			privateMoveToObject(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_TIGHTEN_TO_POSITION:
			privateTightenToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE:
			privateMoveToAndEvacuate(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE_AND_EXIT:
			privateMoveToAndEvacuateAndExit(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_IDLE:
			// CustomSageEngine (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36; 721AD0, E2) an object whose
			// StrafeAreaUpdate has CANNOT_IDLE (the Final Squadron's planes) does not take "stop" from anyone: not done
			// (RA3StrafeAreaUpdate::ra3IgnoresIdle). CSE_RA3_STRAFE_NOIDLE_OLD=1: done, as before
			// (E251 12-14: R51-59 = R51E-95, E2: every command 5 is 54B0A0's or 7AF220's and goes 787500 -> the AI's vt+140 = 721AD0, the gate:
			// ours here covers them all; settled)
			if (RA3StrafeAreaUpdate::ra3IgnoresIdle(getObject()))
				break;
			privateIdle(parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH:
			privateFollowWaypointPath(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateFollowWaypointPathAsTeam(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_EXACT:
			privateFollowWaypointPathExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT:
			privateFollowWaypointPathAsTeamExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, FALSE);
			break;
		}
		case AICMD_FOLLOW_PATH_APPEND:
			privateFollowPathAppend(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_ATTACKMOVE_FOLLOW_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateAttackFollowPath(&coords, parms->m_cmdSource);
			break;
		}
		case AICMD_FOLLOW_EXITPRODUCTION_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, TRUE);
			break;
		}
		case AICMD_ATTACK_OBJECT:
			privateAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_FORCE_ATTACK_OBJECT:
			privateForceAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_GUARD_RETALIATE:
			privateGuardRetaliate( parms->m_obj, guardAt, parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_ATTACK_TEAM:
			privateAttackTeam(parms->m_team, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACK_POSITION:
			privateAttackPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKMOVE_TO_POSITION:
			privateAttackMoveToPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, FALSE, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, TRUE, parms->m_cmdSource);
			break;
		case AICMD_ATTACK_AREA:
			privateAttackArea(parms->m_polygon, parms->m_cmdSource);
			break;
		case AICMD_REPAIR:
			privateRepair(parms->m_obj, parms->m_cmdSource);
			break;
#ifdef ALLOW_SURRENDER
		case AICMD_PICK_UP_PRISONER:
			privatePickUpPrisoner( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_RETURN_PRISONERS:
			privateReturnPrisoners( parms->m_obj, parms->m_cmdSource );
			break;
#endif
		case AICMD_RESUME_CONSTRUCTION:
			privateResumeConstruction(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_HEALED:
			privateGetHealed(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_REPAIRED:
			privateGetRepaired(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_ENTER://///////////////////////////////////////////////////////////////
			privateEnter(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_DOCK:
			privateDock(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT:////////////////////////////////////////////////////////////////////
			privateExit(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT_INSTANTLY://///////////////////////////////////////////////////////
			privateExitInstantly( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_EVACUATE://///////////////////////////////////////////////////////////
			privateEvacuate(parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_EVACUATE_INSTANTLY:////////////////////////////////////////////////////
			privateEvacuateInstantly( parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_EXECUTE_RAILED_TRANSPORT:
			privateExecuteRailedTransport( parms->m_cmdSource );
			break;
		case AICMD_GO_PRONE:
			privateGoProne(&parms->m_damage, parms->m_cmdSource);
			break;
		case AICMD_GUARD_POSITION:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardPosition(&parms->m_pos, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_OBJECT:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardObject(parms->m_obj, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_TUNNEL_NETWORK:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardTunnelNetwork((GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_AREA:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			if (RA3Scripts::checkedOpsOn() && RA3Pathfinder::ra3Rules4Game())
				guardArea(parms->m_polygon, parms->m_coords.empty() ? nullptr : &parms->m_coords.front(), (GuardMode)parms->m_intValue, parms->m_cmdSource);
			else
				privateGuardArea(parms->m_polygon, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_HACK_INTERNET:
			privateHackInternet( parms->m_cmdSource );
			break;
		case AICMD_FACE_OBJECT:
			privateFaceObject( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_FACE_POSITION:
			privateFacePosition( &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_RAPPEL_INTO:
			privateRappelInto( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMBATDROP:
			privateCombatDrop( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON:
			privateCommandButton( parms->m_commandButton, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_OBJ:
			privateCommandButtonObject( parms->m_commandButton, parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_POS:
			privateCommandButtonPosition( parms->m_commandButton, &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_WANDER:
			privateWander( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_WANDER_IN_PLACE:
			privateWanderInPlace(parms->m_cmdSource);
			break;
		case AICMD_PANIC:
			privatePanic( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_BUSY:
			privateBusy( parms->m_cmdSource );
			break;
		case AICMD_MOVE_AWAY_FROM_UNIT:
			privateMoveAwayFromUnit( parms->m_obj, parms->m_cmdSource );
			break;
		default:
			DEBUG_CRASH(("unhandled AI command!"));
			break;
	}
	if (ra3CallsOff && !ra3CallsOffFirst && !getObject()->isDestroyed())
	{
		RA3SpecialAbilityUpdate::onCommand(getObject());	// (7EEA40)
		// (787D14, 727AC0, E2 + E1) one that never sent its unit to 96 (DO_NOT_DO_AI) too. CSE_RA3_CANCEL_STATUS73_OLD=1: not those
		const char *old73 = CSE_LOGIC_ENV("CSE_RA3_CANCEL_STATUS73_OLD");
		if (!(old73 != nullptr && old73[0] == '1') && !getObject()->isDestroyed() &&
			RA3WeaponStatuses::isOn(getObject(), "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING"))
		{
			RA3SpecialAbilityUpdate::ra3CancelForFreeze(getObject());
			RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(getObject());
		}
	}

	// CustomSageEngine (rules 4, S-A4b) the root's state the command kept in m_ra3Current put the unit in (ra3StoreCommand)
	if ( m_ra3CurrentPending && getStateMachine() != nullptr )
	{
		m_ra3CurrentPending = FALSE;
		m_ra3CurrentState = getMachineStateID();
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: command %d run, state %d (AI type %d) noted\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), (int)parms->m_cmd, (int)m_ra3CurrentState, (int)getAIStateType());
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (IDA round 14, 14.3): CSE_RA3_TOSS14_OLD=1, a thrown unit's AI as before (its machine runs in the air, its
	stored command stays stored) */
static Bool ra3Toss14On()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_TOSS14_OLD") && CSE_LOGIC_ENV("CSE_RA3_TOSS14_OLD")[0] == '1';
	return !old;
}

/// (7A9870, E1) only one stunned (+224) has its state held, in the air as where it lies (RA3ObjectExtension::knockFreezesAi). One that flies unstunned
/// (thrown out of a building or a factory, backing off from a ram) goes on thinking; its place is the curve's, whose update comes after this.
/// CSE_RA3_CURVE_AI_OLD=1: whoever flies is held
static Bool thinksInFlight()
{
	return RA3PhysicsBehavior::ra3Own(CSE_LOGIC_ENV("CSE_RA3_CURVE_AI_OLD")) && RA3ObjectExtension::knockAiFreezeOn();
}

Bool RA3AIUpdateInterface::ra3InFlightNow() const
{
	if (thinksInFlight())
		return FALSE;
	const Object *obj = getObject();
	const RA3PhysicsBehavior *ra3Phys = RA3PhysicsBehavior::of(obj);
	return ra3Toss14On() && RA3StateMachine::usedFor(obj) && ra3Phys != nullptr && ra3Phys->ra3InFlight() &&
		!obj->isEffectivelyDead();
}

//----------------------------------------------------------------------------------------
/** CustomSageEngine (IDA round 14, 14.3.1: 771420, 6D9380, 76D5D0) thrown with a velocity: unless its state is a panic, its stored
	command becomes the pending one (none stored: none pending), the current one stays; given back at its next update
	(it runs in the air too), and carried out once it has landed. (The original's one-step Busy on top, internal command
	45, is not done: the flight hides it.) */
// (E252 12-14, R51-17 = R51B-60, r51_result_B-cont 13 (d): 787C38 -> 6F0310, the 45's busy of one frame, E2) still not done: hidden by the
// flight (the comment only)
// CustomSageEngine (rules 4, E252 12-14, the fourth cycle's no. 2 THROWN_SLOT_DROP: R51-17 = R51B-59..61, r51_result_B-cont 13: 771420 -> 76D5D0 copies
// the 976 back to the slot (AI+0x310) and clears it, then 71B640(AI+0x24, 1, 2) gives itself command 45 (+88 = 1, source 2), whose run ends
// at 787CC1 with the slot -1 and at 787D05 with AI+0x370 = that 45 (the slot's way: the 45 written over it, then run the same), E2 + E1) a Red
// Alert 3 game of rules 4 with CSE_RA3_THROWN_SLOT_DROP_OLD not 1: thrown (not in a panic), the command kept for an ability (976) and the
// one kept in the slot both go, nothing given back once it lands; the last command run (m_ra3Current, AI+0x370) is that 45 (ra3BusyFor).
// =1: given back once it has landed, as before
static Bool ra3ThrownSlotDropOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_THROWN_SLOT_DROP_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3AIUpdateInterface::ra3OnThrown()
{
	if (!ra3Toss14On() || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) || getObject()->isEffectivelyDead())
		return;
	if (getCurrentStateID() == AI_PANIC)
		return;
	// CustomSageEngine (rules 4, E274 12-18, THROWN_KEEP: R52C-32 = R52-71, 771420 -> 6D9380 current state vt+0x38, E2) all 8 states whose
	// vt+0x38 returns true (AIPanic, AIWander, AIFollowWaypointPath / Exact / AsTeam, AIAttackFollowWaypointPath, AIAttackMoveTo on
	// mode 0 AIStateMachine -- NOT UnitAI/JetAI's 33 UnitAIAttackMoveToGoalState / JetAIAttackMoveToGoalState -- and AIAttackArea)
	// preserve stored commands when thrown. CSE_RA3_THROWN_KEEP_OLD=1: only AI_PANIC, as before
	const char *thrownKeepOld = CSE_LOGIC_ENV("CSE_RA3_THROWN_KEEP_OLD");
	if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(thrownKeepOld != nullptr && thrownKeepOld[0] == '1'))
	{
		const StateID ms = getMachineStateID();
		const SageMachine *sm = dynamic_cast<const SageMachine *>(ra3RootMachine());
		const Int mode = sm != nullptr ? sm->getMode() : -1;
		if (ms == RA3States::PANIC || ms == RA3States::WANDER ||
			ms == RA3States::FOLLOW_WAYPOINT_PATH || ms == RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM ||
			ms == RA3States::FOLLOW_WAYPOINT_PATH_EXACT || ms == RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT ||
			ms == RA3States::FOLLOW_PATH_AS_TEAM ||
			ms == RA3States::ATTACKFOLLOW_WAYPOINT_PATH || ms == RA3States::ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM ||
			ms == RA3States::ATTACK_AREA ||
			(ms == RA3States::ATTACK_MOVE_TO && mode == 0))
			return;
	}
	// CustomSageEngine (rules 4, E252 12-14, THROWN_SLOT_DROP: R51-17, 76D5D0 then the 45's 787CC1 / 787D05, E2 + E1) both kept commands go, none
	// given back, the last command run none (ra3ThrownSlotDropOn). =1: below, as before
	if (ra3ThrownSlotDropOn())
	{
		const Bool hadKept = m_ra3Has976 || m_ra3HasStored;
		m_ra3Has976 = FALSE;
		m_ra3HasStored = FALSE;
		m_ra3RestorePending = FALSE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
		m_ra3HasCurrent = FALSE;
		m_ra3CurrentPending = FALSE;
		if (thinksInFlight())
			ra3BusyFor( 1 );	// (71B640: command 45 for a frame, then on with what it did)
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: thrown, the slot and 976 dropped (%s), nothing to give back (THROWN_SLOT_DROP)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), hadKept ? "a command" : "none");
		return;
	}
	// (rules 4, F-21c; 76D5D0) the command kept to give back over the one slot (none kept: the slot as it is)
	if (ra3OneSlotOn() && m_ra3Has976)
	{
		m_ra3Stored = m_ra3Kept976;
		m_ra3Has976 = FALSE;
		m_ra3HasStored = TRUE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
	}
	m_ra3RestorePending = m_ra3HasStored;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: thrown, stored -> pending (%s)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), m_ra3HasStored ? "a command" : "none");
	if (m_ra3RestorePending)
		wakeUpNow();
}

//----------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3NoAutoAcquireFor(UnsignedInt frames)
{
	const UnsignedInt until = TheGameLogic->getFrame() + frames;
	if (until > m_ra3NoAutoAcquireUntil)
		m_ra3NoAutoAcquireUntil = until;
}

Bool RA3AIUpdateInterface::ra3TimedStatusesOn()
{
	return ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_AI_TIMED_STATUS_OLD") );
}

/// 76CC20 (E1): one in the list lasts to the later of the two ends; one on by something else is left to that; else it is on, and in the list
void RA3AIUpdateInterface::ra3StatusFor( const char *status, UnsignedInt frames )
{
	if (!ra3TimedStatusesOn() || RA3WeaponStatuses::statusIndex( status ) < 0)
		return;
	const UnsignedInt until = TheGameLogic->getFrame() + frames;
	for (RA3TimedStatus &timed : m_ra3TimedStatuses)
		if (timed.status == status)
		{
			timed.until = max( timed.until, until );
			return;
		}
	if (RA3WeaponStatuses::isOn( getObject(), status ))
		return;
	if (frames != 0)	// (73A8B0)
		RA3WeaponStatuses::set( getObject(), status, TRUE );
	m_ra3TimedStatuses.push_back( { status, until } );
	wakeUpNow();
}

/// 7558B0 (E1): one whose time is over is off, whoever else wants it, and leaves the list; the others are on again, whoever took them off.
/// (Ours sleeps between its updates: not while the list has any)
void RA3AIUpdateInterface::ra3RunTimedStatuses( UpdateSleepTime &sleep )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (size_t i = 0; i < m_ra3TimedStatuses.size(); )
	{
		const Bool lasts = m_ra3TimedStatuses[i].until > now;
		RA3WeaponStatuses::set( getObject(), m_ra3TimedStatuses[i].status.str(), lasts );
		if (lasts)
			++i;
		else
			m_ra3TimedStatuses.erase( m_ra3TimedStatuses.begin() + i );
	}
	if (!m_ra3TimedStatuses.empty())
		sleep = UPDATE_SLEEP_NONE;
}

//----------------------------------------------------------------------------------------
/** CustomSageEngine (S3-4, IDA round 11 11.8): CSE_RA3_STANCE_OLD=1: the stances as before (no guard point kept, a stance change
	only changes how the unit picks targets from then on) */
Bool RA3AIUpdateInterface::ra3StancesOn()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_STANCE_OLD") && CSE_LOGIC_ENV("CSE_RA3_STANCE_OLD")[0] == '1';
	return !old;
}

Bool RA3AIUpdateInterface::ra3StancesApply() const
{
	return ra3StancesOn() && RA3StateMachine::usedFor(getObject());
}

/** CustomSageEngine (rules 4, F8): on AGGRESSIVE / HOLD_POSITION / HOLD_FIRE, the root of the unit's stance (93 / 94 / 95) is a
	native row of its SageMachine. Not GUARD: with 16 native (F5) a turreted unit's idle look still sends it after its
	target as Generals' guard-retaliate, which test9.1 (E3: out about 210 and back) matches, while 16's own child leashes
	it after about 80 (836700 and 7FDB60 without their gaps: F5's, DEFERRED.md); so on GUARD fix 1 and the turret's look
	stay as F5 left them. CSE_RA3_STANCE_ROOTS_OLD=1: FALSE (as before F8) */
Bool RA3AIUpdateInterface::ra3StanceRootNative() const
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_STANCE_ROOTS_OLD") && CSE_LOGIC_ENV("CSE_RA3_STANCE_ROOTS_OLD")[0] == '1';
	// (round 24 B 24.3: 16's leash completed) GUARD's root 16 counts too: the turret's idle look and fix 1 stand aside on
	// GUARD as on the other stances; CSE_RA3_GUARD_LEASH_WEAPON_OLD=1: not on GUARD, as after F8
	const Bool leashOld = CSE_LOGIC_ENV("CSE_RA3_GUARD_LEASH_WEAPON_OLD") && CSE_LOGIC_ENV("CSE_RA3_GUARD_LEASH_WEAPON_OLD")[0] == '1';
	const Int lowest = leashOld ? RA3_STANCE_GUARD + 1 : RA3_STANCE_GUARD;
	if (old || !ra3StancesApply() || m_unitStance < lowest || m_unitStance >= RA3_STANCE_COUNT)
		return FALSE;
	static const StateID roots[RA3_STANCE_COUNT] =
		{ RA3States::GUARD, RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE };
	return SageFsm::nativeRow(getObject(), roots[m_unitStance]);
}

//----------------------------------------------------------------------------------------
/** CustomSageEngine (S3-4, IDA round 11 11.8): a stance set by the player or a script. In the original a unit's stance has its
	own machine in the main one (GUARD 16 GuardPosition, AGGRESSIVE 93, HOLD_POSITION 94, HOLD_FIRE 95); a change
	resets the unit only when it is in its idle, guard or stance state, so an explicit move or attack carries on. Ours:
	a unit going after a target it took by itself (guard-retaliate, or an attack from CMD_FROM_AI) goes idle, and picks
	targets by the new stance from there; an idle one does so at its next look round. Either way its guard point is
	forgotten (the next one is where it then stands) */
void RA3AIUpdateInterface::ra3OrderStance(Int stance)
{
	const Int was = m_unitStance;
	setRA3Stance(stance);
	if (!ra3StancesApply() || was == m_unitStance)
		return;
	m_ra3HasGuardPoint = FALSE;
	if (getObject()->isEffectivelyDead())
		return;
	// (rules 4, S-B3 B3-1; r35 R35-02 (1), E1: 7640F0 -> 54B0A0 cmd 5, source 2) the stance's idle goes through 787500
	Ra3DupOrderScope ra3Entry( ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_STANCE_OLD" ) );
	// (7640F0, 6D9520, 755BD0, E1) HOLD_FIRE ends what one on an attack move fights where it stands, with that order's own source; then one that is
	// idle or in a stance's root starts over. One ordered to attack something goes on with it: its states 9, 10 and 11 answer 6D9520 with no (their
	// vtables' +40, E2). CSE_RA3_HOLDFIRE_ORDERED_OLD=1: that too ends. One without a root for its stance: also a target it took by itself.
	// CSE_RA3_HOLDFIRE_STOPS_OLD=1: only an attack that was not the player's, whatever the new stance
	const char *stopsOld = CSE_LOGIC_ENV("CSE_RA3_HOLDFIRE_STOPS_OLD");
	if (Sage::isRedAlert3Family() && !(stopsOld != nullptr && stopsOld[0] == '1'))
	{
		const char *orderedOld = CSE_LOGIC_ENV("CSE_RA3_HOLDFIRE_ORDERED_OLD");
		const Bool fights = orderedOld != nullptr && orderedOld[0] == '1' ? isAttacking() : RA3Push::attacksOnItsWay(getObject());
		if (m_unitStance == RA3_STANCE_HOLD_FIRE && fights && !RA3Push::stillMoving(getObject(), TRUE))
			aiIdle(getLastCommandSource());
		const StateID at = getCurrentStateID();
		Bool startsOver = at == AI_IDLE || (at == AI_GUARD && SageFsm::nativeRow(getObject(), RA3States::GUARD));
		for (const StateID root : { RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE })
			startsOver = startsOver || (at == (StateID)(RA3States::RA3_ONLY_BASE + root) && SageFsm::nativeRow(getObject(), root));
		if (!startsOver && !ra3StanceRootNative())
			startsOver = at == AI_GUARD_RETALIATE || (at == AI_ATTACK_OBJECT && getLastCommandSource() == CMD_FROM_AI);
		if (startsOver)
			aiIdle(CMD_FROM_AI);
		return;
	}
	const StateID now = getCurrentStateID();
	// CustomSageEngine (rules 4, F5 seam, 2026-11-07): an idle unit given the GUARD stance leaves its idle for 16 at once in the
	// original (0's 7F23C0 asked every frame); ours sleeps in Generals' idle until its next look round: reset it too
	// (the rule above: "in its idle, guard or stance state"), once 16 is native
	// (F8) the same for AGGRESSIVE / HOLD_POSITION / HOLD_FIRE once their roots 93 / 94 / 95 are native
	static const StateID stanceRoots[RA3_STANCE_COUNT] =
		{ RA3States::GUARD, RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE };
	if (now == AI_IDLE && m_unitStance >= 0 && m_unitStance < RA3_STANCE_COUNT &&
			SageFsm::nativeRow(getObject(), stanceRoots[m_unitStance]))
	{
		aiIdle(CMD_FROM_AI);
		return;
	}
	// CustomSageEngine (rules 4, F5): with the GUARD stance's root 16 native (its guard state), a unit in it is reset too; (F8) and
	// one in a native 93 / 94 / 95 (Red Alert 3's own states: RA3_ONLY_BASE + the number as an AIStateType)
	Bool inStanceRoot = FALSE;
	for (Int s = RA3_STANCE_AGGRESSIVE; s < RA3_STANCE_COUNT; ++s)
		if (now == (StateID)(RA3States::RA3_ONLY_BASE + stanceRoots[s]) && SageFsm::nativeRow(getObject(), stanceRoots[s]))
			inStanceRoot = TRUE;
	if (now == AI_GUARD_RETALIATE || (now == AI_ATTACK_OBJECT && getLastCommandSource() == CMD_FROM_AI) ||
			(now == AI_GUARD && SageFsm::nativeRow(getObject(), RA3States::GUARD)) || inStanceRoot)
		aiIdle(CMD_FROM_AI);
}


//-------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3YieldOn() const
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_YIELD_OLD") && CSE_LOGIC_ENV("CSE_RA3_YIELD_OLD")[0] == '1';
	return !old && (RA3Push::active(getObject()) || SageFsm::nativeRow(getObject(), RA3States::MOVE_OUT_OF_THE_WAY));
}

//----------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3FootprintYieldOn()
{
	// (push E change 1, round 24 A section 7.3) item 7 always (from rules 3 on: the callers ask RA3Push::rules3Up too);
	// CSE_RA3_PUSH_E1_OLD=1: as before (off unless CSE_RA3_FOOTPRINT_YIELD_ON=1)
	if (!RA3Pathfinder::ra3PushE1Old())
		return TRUE;
	const Bool on = CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_YIELD_ON") && CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_YIELD_ON")[0] == '1';
	return on;
}

//----------------------------------------------------------------------------------------
/// 755CD0 (E1) keeps the last two askers (+488, +492), as here. The question itself is ours
Bool RA3AIUpdateInterface::ra3GivingWayTo( ObjectID id ) const
{
	const Bool root = m_stateMachine->aiStateTypeOf(m_stateMachine->getCurrentStateID()) == AI_MOVE_OUT_OF_THE_WAY;
	const Bool temp = m_stateMachine->aiStateTypeOf(m_stateMachine->getTemporaryState()) == AI_MOVE_OUT_OF_THE_WAY;
	return (root || temp) && id != INVALID_ID && (m_moveOutOfWay1 == id || m_moveOutOfWay2 == id);
}

//----------------------------------------------------------------------------------------
/** 68BCB0 (IDA round 17, our check 5), this unit the one asked: not the asker; an AI; not moving (755BD0, taken as
	isMoving); friendly (relationship 2, its own player's too); not the asker's target nor its goal object; not in the
	asker's group (6DD310 / AI+468, taken as the AIGroup); not both PATH_THROUGH_EACH_OTHER; not MOVE_FOR_NOONE; on the
	same layer; no path (AI+336); idle (the AI's virtual +520; the caller's flag is not used here); not using an ability
	(status 73: IS_USING_ABILITY). Not mapped: AI+1072 (M3 commit D2: m_waitingForPath, below), 6D9590, 6DDA90 (a category: the locomotor template's +8 bit
	0x8 alike on both sides, round 17 fresh check E2). No infantry / vehicle test (E2): test11's standing Hammer that
	Conscripts went round (E3) is the planner's (a way round: computePath, ra3PathOverStandingAllies); test12 B (E3), none:
	the parked Hammers gave way to Conscripts. (Before: an infantry asker did not ask a unit not infantry) */
Bool RA3AIUpdateInterface::ra3YieldCandidate( const Object *requester ) const
{
	const Object *me = getObject();
	if (requester == nullptr || me == requester || isAiInDeadState())
		return FALSE;
	if (RA3Push::stillMoving(me))	// (M3 commit D: 755BD0, RA3Push::stillMoving; rules 2: isMoving())
		return FALSE;
	if (requester->getRelationship(me) != ALLIES)
		return FALSE;
	const RA3AIUpdateInterface *rai = RA3AIUpdateInterface::of(requester);
	if (rai != nullptr)
	{
		if (rai->getCurrentVictim() == me)
			return FALSE;
		if (const_cast<RA3AIUpdateInterface *>(rai)->getGoalObject() == me)
			return FALSE;
		if (RA3Pathfinder::ra3SentTogether(requester, me))	// (6DD310)
			return FALSE;
		if (RA3Pathfinder::ra3OrderClaimOn() && rai->getRA3GroupOrder() != 0 && rai->getRA3GroupOrder() == getRA3GroupOrder())	// (AI+468)
			return FALSE;
	}
	const ThingTemplate *mt = me->getTemplate(), *rt = requester->getTemplate();
	if (RA3GameObjectTemplate::of(mt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER) && RA3GameObjectTemplate::of(rt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER))
		return FALSE;
	if (RA3GameObjectTemplate::of(mt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_MOVE_FOR_NOONE))
		return FALSE;
	// (push E change 1, round 24 A 24.1.4.1, E1: 68BCB0 in full) not the asker's spawner (AI+1296), not one the asker is
	// giving way to (6D9590), not the asker's ignored obstacle; both SUBMERGED or neither (6FC5D0); no layer test (the
	// locomotors' category bit, 6DDA90: not mapped). CSE_RA3_PUSH_E1_OLD=1: the same layer, as before
	const Bool e1 = !RA3Pathfinder::ra3PushE1Old() && RA3Push::rules3Up(me);
	if (e1)
	{
		// AI+1296 is the one it is combined with (status 132; 77CC40 with CombineOnCreate, 7562A0), not the one that made it; and one in
		// the air and one on the ground (their locomotors, 6DDA90) do not ask each other. CSE_RA3_PUSH_FILTERS_OLD=1: as before
		const char *filtersOld = CSE_LOGIC_ENV("CSE_RA3_PUSH_FILTERS_OLD");
		if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(filtersOld != nullptr && filtersOld[0] == '1'))
		{
			if (rai != nullptr && rai->getCombineParent() == me->getID())
				return FALSE;
			const AIUpdateInterface *asker = requester->getAI();
			const Bool askerFlies = asker != nullptr && (asker->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
			if (askerFlies != ((getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0))
				return FALSE;
		}
		else if (requester->getProducerID() == me->getID())
			return FALSE;
		if (rai != nullptr && (rai->ra3GivingWayTo(me->getID()) || rai->getIgnoredObstacleID() == me->getID()))
			return FALSE;
		static const Int s_submerged = RA3WeaponStatuses::statusIndex("SUBMERGED");
		if (s_submerged >= 0 && RA3WeaponStatuses::isOn(me, s_submerged) != RA3WeaponStatuses::isOn(requester, s_submerged))
			return FALSE;
	}
	else if (me->getLayer() != requester->getLayer())
		return FALSE;
	if (getPath() != nullptr)
		return FALSE;
	// (M3 commit D2, round 20 A item 7: 68BCB0 crush20.c 1879-1914, E1) nor a path asked for and not there yet (AI+1072),
	// nor in the asker's formation (AI+468). only with item 7 (CSE_RA3_FOOTPRINT_YIELD_ON=1, from rules 3 on;
	// E1 mechanism, but something else in the original produces test11 S2: asked in IDA round 22)
	if (ra3FootprintYieldOn() && RA3Push::rules3Up(me))
	{
		if (m_waitingForPath)
			return FALSE;
		if (!RA3Pathfinder::ra3OrderClaimOn() && me->getFormationID() != NO_FORMATION_ID && me->getFormationID() == requester->getFormationID())
			return FALSE;
	}
	if (!isIdle())
		return FALSE;
	if (me->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return FALSE;
	return TRUE;
}

//----------------------------------------------------------------------------------------
/** 85's search (7EECB0 -> 73B350 -> 6B4CF0, type 7; 17.1.3.4): off the way of the last asker's path and the one before
	it (AI+488 / 492): RA3PathAway.cpp's (the first acceptable 20-unit cell in the original's order of neighbours, up to 500 cells, the box's half
	width 10 x (my cells + the asker's) - 5: 6A6CC0, 6AE650), CSE_RA3_AWAY_SEARCH_OLD=1: Generals' order and budget; none: once more with AI+1084 on (73B350). The new path: the path scan
	runs on it (a third unit may be asked: 17.1.3.8). (M3 commit D, round 20 A item 12, record: command 48's machine,
	MoveOutOfTheWay 803120, is 37 RotateToPath -> 86 MoveOnPath -> done: it turns to its path first and has no last turn;
	only a move with a facing ends with 87 RotateToAngle) */
/// (73B350's a2+12) asker: whom it is for; none given: the last one noted (AI+488)
Bool RA3AIUpdateInterface::ra3FindMoveAwayPath( Object *asker )
{
	Object *unit = asker != nullptr ? asker : TheGameLogic->findObjectByID(m_moveOutOfWay1);
	// (73B350, E1) one who asks without a way of his own is got out of the way of all the same (his place alone: 6AE650); and where nobody asked before
	// him, it is off the way of the one he himself was asked by last (his AI+488). CSE_RA3_AWAY_SECOND_OLD=1: neither, as before
	const Bool second = RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AWAY_SECOND_OLD") ) && !RA3Pathfinder::ra3MoveAwaySearchOld()
		&& RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AWAY_SEARCH_OLD") ) && RA3Pathfinder::ra3E1R4(getObject());
	if (unit == nullptr || (!second && (unit->getAI() == nullptr || unit->getAI()->getPath() == nullptr)))
		return FALSE;
	Object *obj2 = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	const RA3AIUpdateInterface *his = second && obj2 == nullptr ? RA3AIUpdateInterface::of(unit) : nullptr;
	if (his != nullptr)
		obj2 = TheGameLogic->findObjectByID(his->m_moveOutOfWay1);
	Path *path2 = (obj2 && obj2->getAI()) ? obj2->getAI()->getPath() : nullptr;
	Path *unitPath = unit->getAI() != nullptr ? unit->getAI()->getPath() : nullptr;
	Path *newPath = RA3Pathfinder::get()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2, TRUE);
	if (newPath == nullptr && !canPathThroughUnits())
	{
		setCanPathThroughUnits(TRUE);
		newPath = RA3Pathfinder::get()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2, TRUE);
		// (push E, round 26 B 8.1; r25 A 25.2.1) rules 4: AI+1084 back to 0 after the second search;
		// CSE_RA3_MOVEAWAY_SEARCH_OLD=1: left on, as before
		if (RA3Pathfinder::ra3E1R4(getObject()) && !RA3Pathfinder::ra3MoveAwaySearchOld())
			setCanPathThroughUnits(FALSE);
	}
	if (newPath == nullptr)
		return FALSE;
	destroyPath();
	m_path = newPath;
	// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 B 8.5: 70D310 -> 6B3100 -> 6B1B40) rules 4: the way off's end is
	// claimed as my goal at once, so that those who search after me in this frame see it (ra3GoalFits); over the frame's
	// budget the search is refused and 85 asks again (ra3TakeAwayOverBudget). CSE_RA3_MOVEAWAY_CLAIM_OLD=1: the
	// claim when the move begins, as before
	if (RA3Pathfinder::ra3E1R4(getObject()) && m_path->getLastNode() != nullptr
		&& !(CSE_LOGIC_ENV("CSE_RA3_MOVEAWAY_CLAIM_OLD") && CSE_LOGIC_ENV("CSE_RA3_MOVEAWAY_CLAIM_OLD")[0] == '1'))
		RA3Pathfinder::get()->updateGoalOfOrder(getObject(), m_path->getLastNode()->getPosition(), m_path->getLastNode()->getLayer());
	wakeUpNow();
	if (ra3AsksRoom())
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
	return TRUE;
}

//----------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3EndMoveOutOfTheWay()
{
	destroyPath();
	setCanPathThroughUnits(false);
	clearMoveOutOfWay();
	m_ra3Push.yieldRefused = FALSE;
}

//----------------------------------------------------------------------------------------
/** Only with CSE_RA3_PUSH_E1_OLD=1 (and in Command & Conquer 3's games with it): nothing of the original's. Those on a path are asked by 70CD00 -> 6A05F0 ->
	694930 -> 68BCB0 (RA3Pathfinder::moveAllies). E1 (round 18): 77C090 is the gate (GateOpenAndCloseBehavior), not a unit query.
	The real source of test11's late make-way (S2: the second Conscript on the Hammer's way stepped aside with the tank's
	front 15-20 from it, before they touched) and of test12's dead-ahead dodge (G c0) is unknown (the crush
	notification module, NotifyTargetsOfImminentProbableCrushingUpdate, is unused in Red Alert 3's data); this is an
	guess of before that: each update of a moving crusher on the ground, the area ahead (its centre forward x 0.66 x its
	radius, of 1.1 x its radius): each idle friend there it could crush (its CrusherLevel above the friend's
	CrushableLevel, the relationship not asked) that passes the gate (ra3YieldCandidate) is asked to give way, unless it
	gives way to this one already. CSE_RA3_CRUSHNOTE_OLD=1: any idle friend there (M3 item 3's reading of 77C090) */
void RA3AIUpdateInterface::ra3ForwardYield()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_CRUSHNOTE_OLD") && CSE_LOGIC_ENV("CSE_RA3_CRUSHNOTE_OLD")[0] == '1';
	Object *obj = getObject();
	const UnsignedByte crusher = obj->getCrusherLevel();
	if (!old && crusher == 0)
		return;
	const Real r = obj->getGeometryInfo().getBoundingCircleRadius();
	const Coord3D *dir = obj->getUnitDirectionVector2D();
	Coord3D c = *obj->getPosition();
	c.x += dir->x * 0.66f * r;
	c.y += dir->y * 0.66f * r;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, 1.1f * r, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		RA3AIUpdateInterface *oai = RA3AIUpdateInterface::of(o);

		if (o == obj || oai == nullptr || !oai->ra3YieldCandidate(obj) || oai->ra3GivingWayTo(obj->getID()))
			continue;
		if (!old && !(crusher > o->getCrushableLevel()))
			continue;
		oai->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
	}
}


//-------------------------------------------------------------------------------------------------
/// (S-C3) 8264F0's test from an accumulated time a, frame by frame as 837E90 adds the float 1/15 (CDBC94): how many
/// frames' adds before it scans (idle: a >= limit; with a target, strict: a > limit)
static UnsignedInt ra3ScanAdds( Real a, Real limit, Bool strict )
{
	const Real dt = 1.0f / 15.0f;
	UnsignedInt k = 0;
	while ( strict ? !( a > limit ) : ( limit > a ) )
	{
		a = a + dt;
		if ( ++k >= 1000000u )
			break;
	}
	return k;
}

/// (S-C3) the original's logic frames as ours (15 a second: the same)
static UnsignedInt ra3ScanScale()
{
	return LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3ChooserData() const
{
	return getRA3AIUpdateModuleData()->m_ra3IdleScanDelay >= 0.0f;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, S-C3; IDA round 34 R34-07 (80E310, 7FE4C0, E1), round 27 gs27 837E90 and tu27 8264F0 (E1), round 25
// A (CDBC94 = 1/15 s, E1 + E2)) the target chooser's scan timer. The original's record (AI+1156) keeps +24 (0x18), the
// time since its last scan: 837E90 runs each frame; while 7FE520 lets the owner pick targets itself, 8264F0 asks
// whether to scan: with no target (or none it accepts) when +24 >= IdleScanDelay x G, with an accepted target when
// +24 > ReacquireDelay x G; a scan (8378F0) sets +24 to 0, else +24 += 1/15 (float). 80E310 starts it at
// -(G x StartupDelay) when that is above 0, else at (the object's ID mod P) x 1/15, P = trunc(G x 15 x IdleScanDelay)
// (G, the game's speed: 1). Ours: the frames from a scan to the next found once by adding the float 1/15 as 837E90 does
// (0.8 s: 13 frames, not Generals' 12; 0: every frame), the next scans as frames (m_nextMoodCheckTime: no scan, as
// before; m_ra3ReacqDue: with a live target, RA3FsmTable's lookRound), no random offset and no reset when a state goes
// idle (Generals' resetNextMoodCheckTime / wakeUpAndAttemptToTarget: nothing). IDA round 35 R35-12 (scan35, E1): the
// AI's first update (837E90's first run) is the frame after it is made (7B71A0 wakes it at now + 1): the dues count from
// that frame (m_ra3ScanBase); P = 0 (IdleScanDelay 0): the phase 0 (80E310: no modulo), every update a scan; 7FE520
// false freezes +24 (837E90 neither adds nor scans, the record's own target +0x24 dropped): ra3ScanMayRun / ra3ScanFrozen
// (CSE_RA3_SCAN_FREEZE_OLD=1: the timer runs on, as before). All of it is for CSE_RA3_CHOOSER_OLD=1 and Command & Conquer 3's games: else 837E90 itself runs,
// each frame, for the unit and for each of its turrets (RA3TargetRecord). Not as the original here: the freeze seen at the looks, not each frame (our
// AI update sleeps, SLEEPY_AI: no hook each frame; a look that finds it may run again moves the dues on by the frames it
// stood still); of 7FE520's tests left out: the emotion (model condition 362), the repair-allies branch (7FE450, status
// 196), an ordered victim (+0x28 / +0x70: ours is one victim for the order and the chooser), status 73's record test,
// (r36); its own stealth taken (RA3Visibility::looksForTargets); NO_AUTO_ACQUIRE and the FREEFALL
// model condition taken (E11, r35_result_B.md sec. 4); 837E90 counts its calls (1/15 each), ours frames (the
// original's AI update each
// frame or not: r36); our object's ID for the original's; one timer for the object and its turrets (the original's
// turret records have their own, 81C600 / 80E310 by the same rule, the importer gives the shortest chooser's)
Bool RA3AIUpdateInterface::ra3ScanTimerOn() const
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TURRET_TIMER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' ) && ra3ChooserData();
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3SetUpScan()
{
	if ( m_ra3IdleFrames != ~0u )
		return;
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	const UnsignedInt scale = ra3ScanScale();
	m_ra3IdleFrames = ( ra3ScanAdds( 0.0f, d->m_ra3IdleScanDelay, FALSE ) + 1 ) * scale;
	m_ra3ReacqFrames = ( ra3ScanAdds( 0.0f, d->m_ra3ReacquireDelay, TRUE ) + 1 ) * scale;
	// (80E310) the first: -StartupDelay, else the ID's phase
	Real first = 0.0f;
	if ( d->m_ra3StartupDelay > 0.0f )
		first = -d->m_ra3StartupDelay;
	else
	{
		const Int p = (Int)( 15.0 * (double)d->m_ra3IdleScanDelay );
		if ( p > 0 )
			first = (Real)( (UnsignedInt)getObject()->getID() % (UnsignedInt)p ) * ( 1.0f / 15.0f );
	}
	m_nextMoodCheckTime = m_ra3ScanBase + ra3ScanAdds( first, d->m_ra3IdleScanDelay, FALSE ) * scale;
	m_ra3ReacqDue = m_ra3ScanBase + ra3ScanAdds( first, d->m_ra3ReacquireDelay, TRUE ) * scale;
	m_randomlyOffsetMoodCheck = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3ReacquireDue()
{
	ra3SetUpScan();
	return TheGameLogic->getFrame() >= m_ra3ReacqDue;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3NoteScan()
{
	ra3SetUpScan();
	const UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now + m_ra3IdleFrames;
	m_ra3ReacqDue = now + m_ra3ReacqFrames;
	m_ra3SympathyTarget = FALSE;	// (8378F0: +156 off at each scan)
	++m_ra3Oc.scans;	// (rules 4, E268 12-16, PREFIRE_CMD_CLEAR: a scan made, for ra3OrderClearedFor; not saved, not in the CRC)
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3ScanDueNow()
{
	ra3SetUpScan();
	m_nextMoodCheckTime = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, S-C3; R35-12 (a), scan35 7FE520, E1) whether the target chooser's timer may run now: A = the record's +0x9E
	(off on HOLD_FIRE: the stance module 7640F0 / the hold-fire states 7EED50 / 7FF3B0 through 836840) or +0x9F (on on
	HOLD_FIRE) with the owner attack-moving (model condition 153 ATTACK_MOVING; ours AI_ATTACK_MOVE_TO); then 7FE4C0
	(ra3MayPickDynamic), not dead, not status 5 NO_ATTACK, and (its record's target +0x24, ours the current victim, or
	not status 25 NO_AUTO_ACQUIRE: RA3WeaponStatuses). Not 7FE520 but the same here: the owner's model condition 16
	FREEFALL (7D9F10, forget35 481-485, E1: the AI update does not run 837E90 then: no add, no scan; ours the drawable's
	flags, as DockUpdate reads them). The rest of 7FE520 is RA3TargetRecord's (CSE_RA3_CHOOSER_OLD=1 and Command & Conquer 3's games: without it) */
Bool RA3AIUpdateInterface::ra3ScanMayRun() const
{
	// CustomSageEngine (rules 4, result-A package 1; R40B-18 / R41A-4: 7FE520 reads the owner's model condition 153, E1 + E2) attack-
	// moving is the drawable's ATTACK_MOVING (the attack-moves' enter / exit: ra3AttackMoveMc153On), not the AI state type (the
	// substitute before). CSE_RA3_ATTACKMOVE_MC153_OLD=1: AI_ATTACK_MOVE_TO, as before
	if ( ra3StancesApply() && m_unitStance == RA3_STANCE_HOLD_FIRE && !( ra3AttackMoveMc153On()
	     ? ( getObject()->getDrawable() != nullptr && getObject()->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACK_MOVING ) )
	     : getAIStateType() == AI_ATTACK_MOVE_TO ) )
		return FALSE;
	if ( !ra3MayPickDynamic() )
		return FALSE;
	const Object *obj = getObject();
	if ( obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_NO_ATTACK ) )
		return FALSE;
	if ( getCurrentVictim() == nullptr && RA3WeaponStatuses::isOn( obj, "NO_AUTO_ACQUIRE" ) )
		return FALSE;
	if ( !RA3Visibility::looksForTargets( obj ) )
		return FALSE;
	const Drawable *draw = obj->getDrawable();
	if ( draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_FREEFALL ) )
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, S-C3; R35-12 (a), 837E90, E1) the timer stands still while ra3ScanMayRun is false: the first look that finds
	it false notes the frame, the first that finds it true again moves both dues on by the frames between. TRUE: frozen
	now (no scan). CSE_RA3_SCAN_FREEZE_OLD=1: never (the timer runs on, as before R35) */
Bool RA3AIUpdateInterface::ra3ScanFrozen()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SCAN_FREEZE_OLD");
	if ( v != nullptr && v[0] == '1' )
		return FALSE;
	ra3SetUpScan();
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( !ra3ScanMayRun() )
	{
		if ( m_ra3FrozenSince == ~0u )
			m_ra3FrozenSince = now;
		return TRUE;
	}
	if ( m_ra3FrozenSince != ~0u )
	{
		const UnsignedInt stood = now > m_ra3FrozenSince ? now - m_ra3FrozenSince : 0;
		m_nextMoodCheckTime += stood;
		m_ra3ReacqDue += stood;
		m_ra3FrozenSince = ~0u;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E103 11-30, AP1-7) see AIUpdate.h */
void RA3AIUpdateInterface::ra3ScanFreezeEdge()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SCAN_FREEZE_EDGE_OLD");
	if ( !( v != nullptr && v[0] == '1' ) && !ra3TargetRecordsEdge() && ra3ScanTimerOn() )
		ra3ScanFrozen();
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::ra3CanChaseAttack() const
{
	return getRA3AIUpdateModuleData()->m_ra3CanChaseAttack;
}

//-------------------------------------------------------------------------------------------------
Real RA3AIUpdateInterface::ra3VisionMultiplierFor( const Object *candidate ) const
{
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	if ( d == nullptr || candidate == nullptr || d->m_ra3VisionRules.empty() )
		return 1.0f;
	for ( const RA3AIUpdateModuleData::RA3VisionRangeRule &r : d->m_ra3VisionRules )
		if ( !r.filter.isSet() || r.filter.matches( candidate, getObject() ) )
			return r.mult;
	return 1.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3ClearMovingModelCondition()
{
	Object *obj = getObject();
	if ( obj == nullptr )
		return;
	const char *aiFsmOld = CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD");
	if ( !( aiFsmOld != nullptr && aiFsmOld[0] == '1' ) && RA3Pathfinder::ra3Rules4Game() )
	{
		const Int persist15 = SageUnitAISettings::get().m_attackMovementPersistFrames;
		const Bool attacking = obj->testStatus( OBJECT_STATUS_IS_ATTACKING ) ||
			( obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACKING ) );
		if ( persist15 > 0 && attacking && obj->getDrawable() != nullptr &&
			obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_MOVING ) )
		{
			const UnsignedInt scale = LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
			const UnsignedInt until = TheGameLogic->getFrame() + (UnsignedInt)persist15 * scale;
			if ( m_ra3MovingPersistUntil == 0 )
				m_ra3MovingPersistUntil = until;
			return;
		}
	}
	m_ra3MovingPersistUntil = 0;
	obj->clearModelConditionState( MODELCONDITION_MOVING );
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, S-C3; R34-07, E1: 7FE4C0) whether the owner may pick targets itself: CanPickDynamicTargetType's bit 0x2
	(ATTACK_MOVE) while it moves attacking (the owner's +0xB0 bit 25: model condition 153),
	its bit 0x4 (AGGRESSIVE_STANCE) on that stance, else CanPickDynamicTargets. Only for an object without a turret: one
	with turrets lets them pick (the original's Alt_or892 takes the turret record's target; ours: one look for the object
	and its turrets: this is CSE_RA3_CHOOSER_OLD=1's and Command & Conquer 3's look alone, RA3TargetRecord has 7FE4C0). CSE_RA3_DYNPICK_OLD=1: always */
Bool RA3AIUpdateInterface::ra3MayPickDynamic() const
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DYNPICK_OLD");
	if ( !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) || !ra3ChooserData() )
		return TRUE;
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	if ( d->m_ra3CanPickDynamicTargets )
		return TRUE;
	for ( Int i = 0; i < MAX_TURRETS; ++i )
		if ( m_turretAI[i] != nullptr && !( RA3TurretAI::ra3AbilityActiveOn() && RA3TurretAI::of(m_turretAI[i])->isRA3ActiveInAbility() ) )
			return TRUE;
	// CustomSageEngine (rules 4, result-A package 1, AP1-2b; R34-07 / r36: 7FE4C0 reads the owner's +0xB0 bit 25, the model condition 153,
	// E1 + E2) attack-moving is the drawable's ATTACK_MOVING, not the AI state type (the substitute before).
	// CSE_RA3_ATTACKMOVE_MC153_OLD=1: AI_ATTACK_MOVE_TO, as before
	if ( ( d->m_ra3CanPickDynamicTargetType & 0x2 ) != 0 && ( ra3AttackMoveMc153On()
	     ? ( getObject()->getDrawable() != nullptr && getObject()->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACK_MOVING ) )
	     : getAIStateType() == AI_ATTACK_MOVE_TO ) )
		return TRUE;
	if ( ( d->m_ra3CanPickDynamicTargetType & 0x4 ) != 0 && ra3StancesApply() && m_unitStance == RA3_STANCE_AGGRESSIVE )
		return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// command 0x34: +124, 76DDC0 (E1): may it be sent; the root cleared; the goal (70CBA0); AI+400 and AI+1082 0; AI+80; state 30. 7A2790 gives it
void RA3AIUpdateInterface::moveToAndDelete( const Coord3D &to, CommandSourceType cmdSource )
{
	if (!mayBeSent())
		return;
	getStateMachine()->clear();
	setGoalPositionClipped( &to, cmdSource );
	clearBlocked();
	startRoot( AI_MOVE_AND_DELETE, cmdSource );
}

//-------------------------------------------------------------------------------------------------
Real RA3AIUpdateInterface::getRA3SympathyRange() const
{
	return getRA3AIUpdateModuleData()->m_ra3SympathyRange;
}


//-------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/// Ours: the CirclingRadius of a set not in use (7440D0 reads it, template +88, of the one in use)
Real RA3AIUpdateInterface::ra3LocomotorSetCirclingRadius(LocomotorSetType set) const
{
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	if (d == nullptr)
		return 0.0f;
	const RA3LocomotorSetTemplateVector *vec = d->findRA3LocomotorSetVector(set);
	if (vec != nullptr && !vec->empty() && (*vec)[0].m_template != nullptr)
		return (*vec)[0].m_template->getCirclingRadius();
	return 0.0f;
}

// ------------------------------------------------------------------------------------------------
