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
// RA3CreateObjectNugget.cpp -- Standalone 1:1 CreateObjectNugget for
// Red Alert 3 & Uprising (AssetTypeObjectCreationList.xsd, TypeId=0xC01AF78E,
// exec=0x007C0650 / EP1 0x007E0D40).
// Zero mutual borrowing with Zero Hour UpgradeCenter, SpecialPowerStore,
// FXList, ExperienceTracker, or ObjectCreationList.
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "GameClient/ControlBar.h"
#include "Common/SageAssetManager.h"
#include "GameLogic/Module/RA3FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/RA3FireWeaponUpdate.h"

#define NO_DEBUG_CRC

#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/RA3TiberiumFieldBehavior.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/FloatUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3ShipSlowDeathBehavior.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3OCL/RA3CreateObjectNugget.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"

#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"

namespace
{
Bool ra3OclMoveOn()     { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_MOVE_OLD");     return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
Bool ra3OclBusyOn()     { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_BUSY_OLD");     return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
Bool ra3OclInheritOn()  { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_INHERIT_OLD");  return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
Bool ra3OclAngleOn()    { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_ANGLE_OLD");    return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
Bool ra3OclDrawsOn()    { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_DRAWS_OLD");    return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
Bool ra3OclLayerOn()    { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_LAYER_OLD");    return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
Bool ra3OclProducerOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_PRODUCER_OLD"); return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }

/// not Uprising's (not read)
Bool ra3OclAsksOwner( const char *old ) { return Sage::isRedAlert3Family() && !RA3Scripts::uprisingRules() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1'); }

/// REQUIRES_LIVE_PLAYER (7C0650, E1): outside a mission one with nothing left that keeps him in the game gets nothing either, so his last
/// building leaves no survivors. GGC_RA3_OCL_OWNER_OUT_OLD=1: he does till he is declared out
Bool ownerIsOut( const Object *source )
{
	if (!ra3OclAsksOwner( GGC_LOGIC_ENV("GGC_RA3_OCL_OWNER_OUT_OLD") ) || !(TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSkirmishGame()))
		return FALSE;
	const RA3Player *owner = RA3Player::of( static_cast<const Player *>( source->getControllingPlayer() ) );
	return owner != nullptr && owner->hasNothingLeft();
}

/// (7C0650, 844DF0, E1) the owner has all of these he may have (MaxSimultaneousOfType). GGC_RA3_OCL_LIMIT_OLD=1: not asked
Bool ownerHasAll( const Object *source, const ThingTemplate *what )
{
	if (source == nullptr || !ra3OclAsksOwner( GGC_LOGIC_ENV("GGC_RA3_OCL_LIMIT_OLD") ))
		return FALSE;
	const RA3Player *owner = RA3Player::of( static_cast<const Player *>( source->getControllingPlayer() ) );
	return owner != nullptr && owner->hasAllOfType( what );
}

const char *const kRA3DispositionNames[] =
{
	"LIKE_EXISTING",
	"ON_GROUND_ALIGNED",
	"SEND_IT_FLYING",
	"SEND_IT_UP",
	"SEND_IT_OUT",
	"RANDOM_FORCE",
	"FLOATING",
	"INHERIT_VELOCITY",
	"WHIRLING",
	"BUILDING_CHUNKS",
	nullptr
};

const char *const kRA3OclAngleModeNames[] =
{
	"UNSET",
	"ABSOLUTE",
	"RELATIVE",
	"NONE",
	nullptr
};

/// (9996C0, E1) a vector turned as the matrix is: its place in the matrix is left out
Coord3D turnedBy(const Matrix3D &m, const Coord3D &v)
{
	Coord3D out;
	out.x = m[0][1] * v.y + m[0][2] * v.z + v.x * m[0][0];
	out.y = m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z;
	out.z = m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z;
	return out;
}

/** (70F110, E1 + E2) RANDOM_FORCE: a yaw, then a pitch, then how hard, each a draw of the logic's; an empty range is no draw and its upper
	* end (600B10: so the data's MinForcePitch 90d, MaxForcePitch 75d is always 75d) */
Coord3D randomThrow(Real leastMag, Real mostMag, Real leastYaw, Real mostYaw, Real leastPitch, Real mostPitch)
{
	const Real yaw = GameLogicRandomValueReal(leastYaw, mostYaw);
	const Real up = -GameLogicRandomValueReal(leastPitch, mostPitch);
	const Real mag = GameLogicRandomValueReal(leastMag, mostMag);
	const Real flat = DETMATH_cosf(up);
	Coord3D out;
	out.x = flat * (DETMATH_cosf(yaw) * mag);
	out.y = flat * (DETMATH_sinf(yaw) * mag);
	out.z = -(DETMATH_sinf(up) * mag);
	return out;
}

/** (7BF320, E1) the draws of SEND_IT_OUT, SEND_IT_FLYING, SEND_IT_UP and RANDOM_FORCE are made for whatever is created, also for what
	* nothing can throw (a building's collapse: DynamicsDraw, no physics). GGC_RA3_OCL_THROW_DRAWS_OLD=1, Command & Conquer 3: not for it */
Bool ra3DrawsThrowFor(Object *obj)
{
	if (obj->getPhysics() != nullptr)
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_OCL_THROW_DRAWS_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3CreateObjectNugget::RA3CreateObjectNugget()
{
	m_offset.zero();
	m_maxForceYaw = 359.0f * (PI / 180.0f);
}

//-------------------------------------------------------------------------------------------------
/// 75C320, 7CFE10 (E1): none that is forbidden, and one of those required; each one is had by the object or by its player, whatever kind of upgrade it is; nobody
/// is asked when nobody makes it. (No list of the data names an upgrade.) GGC_RA3_OCL_UPGRADE_OLD=1, Uprising's and Command & Conquer 3's: by its kind
Bool RA3CreateObjectNugget::upgradesAllow(const Object *sourceObj) const
{
	if (m_requiredUpgrades.empty() && m_forbiddenUpgrades.empty())
		return TRUE;
	const Bool either = Sage::isRedAlert3Family() && !Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_OCL_UPGRADE_OLD"));
	if (!sourceObj)
		return either || m_requiredUpgrades.empty();

	const Player *player = sourceObj->getControllingPlayer();
	auto has = [&](const AsciiString &uName) -> Bool
	{
		const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(uName) : nullptr;
		if (!ut)
			return FALSE;
		if (either && RA3ObjectExtension::hasUpgrade(sourceObj, ut))
			return TRUE;
		if (either || ut->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
			return player != nullptr && RA3Player::of(player)->hasRA3UpgradeComplete(ut);
		return RA3ObjectExtension::hasUpgrade(sourceObj, ut);
	};

	for (const AsciiString &f : m_forbiddenUpgrades)
		if (has(f))
			return FALSE;

	if (!m_requiredUpgrades.empty())
	{
		Bool any = FALSE;
		for (const AsciiString &r : m_requiredUpgrades)
		{
			if (has(r))
			{
				any = TRUE;
				break;
			}
		}
		if (!any)
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_OCL_BRIDGE_AIM_OLD=1: none is
Bool RA3CreateObjectNugget::isShotAt( const Object *target )
{
	return (target->isKindOf(KINDOF_BRIDGE) || target->isKindOf(KINDOF_BRIDGE_SEGMENT) || target->isKindOf(KINDOF_BRIDGE_GATEHOUSE) ||
		target->isKindOf(KINDOF_BRIDGE_ENDCAP)) && !Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_OCL_BRIDGE_AIM_OLD"));
}

//-------------------------------------------------------------------------------------------------
Object *RA3CreateObjectNugget::create(const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames) const
{
	if (!primary)
	{
		DEBUG_CRASH(("RA3CreateObjectNugget requires a primary source"));
		return nullptr;
	}

	if (m_skipIfSignificantlyAirborne && RA3ObjectExtension::isAirborne( primary ))		// (7CFBB0)
		return nullptr;
	if (!upgradesAllow(primary))
		return nullptr;
	if (m_ordersR4Only && !ra3OclMoveOn())
		return nullptr;

	const Bool firePower = !m_fireSpecialPower.isEmpty() && ra3OclMoveOn();
	const Bool reflectToSource = m_reflectToSource && secondary != nullptr && RA3WeaponStatuses::isOn(secondary, "REFLECTING");
	const Bool atSecondary = m_createAtTarget && secondary != nullptr && !reflectToSource;
	if ((m_issueMove || firePower) && !atSecondary && ra3OclMoveOn())
		return create(primary, primary->getPosition(), secondary ? secondary->getPosition() : nullptr, INVALID_ANGLE, lifetimeFrames);
	if (atSecondary)
	{
		// (7CFBB0, E1) in the middle of its height. GGC_RA3_OCL_TARGET_MIDDLE_OLD=1: where it stands
		const char *old = GGC_LOGIC_ENV("GGC_RA3_OCL_TARGET_MIDDLE_OLD");
		Coord3D there = *secondary->getPosition();
		if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
			there.z += secondary->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
		// (7CFC7F - 7CFD5D, E2) at a bridge's part: the FireWeaponUpdate and the FireWeaponWhenDead of all it makes have that one as their target
		std::vector<Object *> made;
		const Bool atBridge = isShotAt(secondary);
		Object *first = reallyCreate(&there, secondary->getTransformMatrix(), secondary->getOrientation(), primary, lifetimeFrames, atBridge ? &made : nullptr);
		for (Object *obj : made)
		{
			RA3FireWeaponUpdate::aimAt(obj, secondary->getID());
			RA3FireWeaponWhenDeadBehavior::aimAt(obj, secondary->getID());
		}
		return first;
	}

	return reallyCreate(primary->getPosition(), primary->getTransformMatrix(), primary->getOrientation(), primary, lifetimeFrames);
}

//-------------------------------------------------------------------------------------------------
Object *RA3CreateObjectNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames) const
{
	if (!primary)
	{
		DEBUG_CRASH(("RA3CreateObjectNugget requires a primary position"));
		return nullptr;
	}

	if (m_ordersR4Only && !ra3OclMoveOn())
		return nullptr;
	if (!upgradesAllow(primaryObj))
		return nullptr;

	const Matrix3D *xfrm = nullptr;
	if (angle == INVALID_ANGLE)
		angle = 0.0f;

	Coord3D at = *primary;
	if (primaryObj != nullptr && (m_orientToPrimary || m_offsetLocal) && ra3OclInheritOn())
	{
		if (m_orientToPrimary)
			angle = primaryObj->getOrientation() + m_orientOffset;
		if (m_offsetLocal)
		{
			Coord3D turned = m_offset;
			turned = turnedBy(*primaryObj->getTransformMatrix(), turned);
			at.x += turned.x - m_offset.x;
			at.y += turned.y - m_offset.y;
			at.z += turned.z - m_offset.z;
		}
	}

	const Bool firePower = !m_fireSpecialPower.isEmpty() && ra3OclMoveOn();
	const Bool moves = (m_issueMove || firePower) && ra3OclMoveOn();
	const Bool orders = moves || m_orientToSecondary ||
		(!m_statusFromParent.isEmpty() && primaryObj != nullptr && ra3OclInheritOn());

	std::vector<Object *> made;
	Object *first = reallyCreate(&at, xfrm, angle, primaryObj, lifetimeFrames, orders ? &made : nullptr);
	if (orders)
		giveOrders(made, primaryObj, *primary, secondary ? *secondary : *primary);
	if (!moves && first && (m_strafeMove || m_fallSpeed > 0.0f))
		sendCreated(first, *primary, secondary ? *secondary : *primary);
	return first;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CreateObjectNugget::aroundOffset(Int number, Coord3D &offset, Real &angle) const
{
	offset.zero();
	angle = 0.0f;
	if (m_dispositionAngle == 0.0f || m_ra3DispositionIntensity == 0.0f)
		return FALSE;
	angle = number * m_dispositionAngle;
	offset.x = m_ra3DispositionIntensity * DETMATH_cosf(angle);
	offset.y = m_ra3DispositionIntensity * DETMATH_sinf(angle);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::sendCreated(Object *obj, const Coord3D &from, const Coord3D &to) const
{
	if (m_strafeMove)
	{
		if (RA3StrafeAreaUpdate *strafe = RA3StrafeAreaUpdate::of(obj))
		{
			const Coord3D &at = *obj->getPosition();
			const Real height = at.z - TheTerrainLogic->getGroundHeight(at.x, at.y);
			strafe->strafe(to, to, to.x - from.x, to.y - from.y, height > 0.0f ? height : 0.0f, 0, &from);
		}
	}
	if (m_fallSpeed > 0.0f)
	{
		if (RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(obj))
		{
			Coord3D down = *obj->getPosition();
			down.z = TheTerrainLogic->getGroundHeight(down.x, down.y);
			phys->ra3LaunchFlung(down, m_fallSpeed, 0, TRUE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::giveOrders(const std::vector<Object *> &made, const Object *primaryObj, const Coord3D &from, const Coord3D &target) const
{
	const Bool firePower = !m_fireSpecialPower.isEmpty() && ra3OclMoveOn();
	const Bool moves = (m_issueMove || firePower) && ra3OclMoveOn();
	const Bool copy = !m_statusFromParent.isEmpty() && primaryObj != nullptr && ra3OclInheritOn() &&
		RA3WeaponStatuses::isOn(primaryObj, m_statusFromParent.str());
	const RA3SpecialPowerTemplate *fireSpTmpl = (firePower && TheRA3SpecialPowerStore)
		? TheRA3SpecialPowerStore->findSpecialPowerTemplate(m_fireSpecialPower)
		: nullptr;

	Int number = -1;
	for (Object *obj : made)
	{
		++number;
		if (obj == nullptr || obj->isDestroyed())
			continue;
		if (copy)
			RA3WeaponStatuses::set(obj, m_statusFromParent.str(), TRUE);
		if (m_orientToSecondary)
			obj->setOrientation(DETMATH_atan2(target.y - obj->getPosition()->y, target.x - obj->getPosition()->x) + m_orientOffset);
		if (!moves)
			continue;

		Coord3D goal = target;
		if (m_moveTargetUsesDisposition && m_spawnAround)
		{
			Coord3D offset;
			Real angle;
			if (aroundOffset(number, offset, angle))
				goal.add( offset );
		}
		else if (m_moveTargetUsesOffset)
		{
			goal.x += m_offset.x;
			goal.y += m_offset.y;
		}
		AIUpdateInterface *ai = obj->getAI();
		if (fireSpTmpl != nullptr)
		{
			if (RA3SpecialPowerModule *mod = RA3ObjectExtension::specialPowerModule(obj, fireSpTmpl))
			{
				// (7CFE10 -> 7B5F30 with option 8, E1) neither its clock nor what disables it is asked. GGC_RA3_OCL_POWER_SURE_OLD=1: they are
				mod->doSpecialPowerAtLocation(&goal, INVALID_ANGLE,
					RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_OCL_POWER_SURE_OLD")) ? COMMAND_FIRED_BY_SCRIPT : 0);
				if (m_orientToMoveDest)
					obj->setOrientation(DETMATH_atan2(goal.y - obj->getPosition()->y, goal.x - obj->getPosition()->x));
				continue;
			}
		}

		// Retail 0x007CFE10 -> 0x00744BA0 / 0x006FAF10: FALL_TO_GROUND issues command 0 to own (x, y) on ground
		// and steps Z via the object's locomotor TakeOffAndLandingSpeed / SlowDown parameters, terminated by RA3HeightDieUpdate.
		if (m_moveToGround && m_fallSpeed > 0.0f)
		{
			RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(obj);
			if (phys != nullptr && phys->ra3CanLocomotorDescend())
			{
				Coord3D downGoal = *obj->getPosition();
				downGoal.z = TheTerrainLogic->getGroundHeight(downGoal.x, downGoal.y);
				if (ai != nullptr)
					{
						const RA3Orders::AsCommand asCommand;	// (7CFE10 -> 787500)
						ai->aiMoveToPosition(&downGoal, CMD_FROM_PLAYER);
					}
				if (ai == nullptr || !RA3HeightDieUpdate::fallsByMover())
					phys->ra3StartLocomotorDescent(downGoal);
				if (m_orientToMoveDest)
					obj->setOrientation(DETMATH_atan2(goal.y - obj->getPosition()->y, goal.x - obj->getPosition()->x));
				continue;
			}
		}
		if (m_moveToGround && m_fallSpeed > 0.0f && RA3PhysicsBehavior::of(obj) != nullptr)
		{
			sendCreated(obj, from, goal);
		}
		else if (m_strafeMove && RA3StrafeAreaUpdate::of(obj) != nullptr)
		{
			sendCreated(obj, from, goal);
		}
		else if (ai != nullptr)
		{
			if (m_moveToGround)
			{
				goal = *obj->getPosition();
				goal.z = TheTerrainLogic->getGroundHeight(goal.x, goal.y);
			}
			if (m_evacuateAndExit)
				{
					const RA3Orders::AsCommand asCommand;	// (7CFE10 -> 787500)
					ai->aiMoveToAndEvacuateAndExit(&goal, CMD_FROM_AI);
				}
			else
				{
					const RA3Orders::AsCommand asCommand;	// (7CFE10 -> 787500)
					ai->aiMoveToPosition(&goal, CMD_FROM_PLAYER);
				}
		}
		if (m_orientToMoveDest)
			obj->setOrientation(DETMATH_atan2(goal.y - obj->getPosition()->y, goal.x - obj->getPosition()->x));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::collectLaterObjects(std::vector<AsciiString> &out) const
{
	if (m_ordersR4Only)
	{
		out.insert(out.end(), m_names.begin(), m_names.end());
		if (!m_putInContainer.isEmpty())
			out.push_back(m_putInContainer);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::configureCreatedObject(
	Object *obj,
	const Coord3D *pos,
	const Matrix3D *mtx,
	Real orientation,
	const Object *sourceObj,
	UnsignedInt lifetimeFrames) const
{
	if (!(m_noProducer && ra3OclProducerOn()))
		obj->setProducer(sourceObj);

	if (RA3LifetimeUpdate *rlup = RA3LifetimeUpdate::of(obj))
	{
		if (lifetimeFrames)
			rlup->setLifetimeRange(lifetimeFrames, lifetimeFrames);
		else if (m_maxFrames > 0)
			rlup->setLifetimeRange(m_minFrames, m_maxFrames);
	}

	Coord3D offset = m_offset;
	if (mtx)
		if (mtx != nullptr)
			offset = turnedBy(*mtx, offset);

	Coord3D chunkPos;
	chunkPos.x = pos->x + offset.x;
	chunkPos.y = pos->y + offset.y;
	chunkPos.z = pos->z + offset.z;

	if (!m_particleSysName.isEmpty() && TheParticleSystemManager)
	{
		const ParticleSystemTemplate *tmp = TheParticleSystemManager->findTemplate(m_particleSysName);
		if (ParticleSystem *sys = TheParticleSystemManager->createParticleSystem(tmp))
			sys->attachToObject(obj);
	}

	if (m_ignorePrimaryObstacle)
	{
		if (PhysicsBehavior *p = obj->getPhysics())
			p->setIgnoreCollisionsWith(sourceObj);
	}

	BodyModuleInterface *body = obj->getBodyModule();
	Real healthPercent = GameLogicRandomValueReal(m_minHealth, m_maxHealth);
	if (body)
	{
		const BodyModuleInterface *srcBody = sourceObj ? sourceObj->getBodyModule() : nullptr;
		if (m_creatorsHealthAsBase && srcBody && srcBody->getHealth() > 0.0f)
			body->setMaxHealth(srcBody->getHealth());
		if (m_creatorsHealthPercent && srcBody && srcBody->getMaxHealth() > 0.0f)
			healthPercent = srcBody->getHealth() / srcBody->getMaxHealth();
		body->setInitialHealth(healthPercent * 100.0f);
	}

	for (BehaviorModule **update = obj->getBehaviorModules(); *update; ++update)
	{
		if (SlavedUpdateInterface *sdu = (*update)->getSlavedUpdateInterface())
		{
			sdu->onEnslave(sourceObj);
			break;
		}
	}

	if (m_inheritsVeterancy && sourceObj)
	{
		if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(obj))
		{
			if (ra3Xp->isTrainable())
			{
				ra3Xp->setVeterancyLevel(sourceObj->getVeterancyLevel(), FALSE);
				if (TheScriptEngine)
					RA3Scripts::transferObjectName(sourceObj->getName(), obj);
			}
		}
	}

	if (m_invulnerableTime > 0)
		obj->goInvulnerable(m_invulnerableTime);

	const Real ra3Intensity = m_ra3DispositionIntensity;
	// (7BF320 -> 777400 -> 771420) the parts of its velocity, distance a frame, added up and given to it once, at the end. What
	// is drawn as rigid pieces (DynamicsDraw; it has no physics) hands it on to them (908110); what is moved by a projectile module gets none
	Bool ra3Throws = RA3PhysicsBehavior::of(obj) != nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); ra3Throws && *m; ++m)
		if ((*m)->getProjectileUpdateInterface() != nullptr)
			ra3Throws = FALSE;
	Coord3D ra3Vel;
	ra3Vel.zero();
	if (BitIsSet(m_disposition, RA3_DISP_INHERIT_VELOCITY) && sourceObj)
	{
		{
			// (7BF320) along its front, VelocityScale times its locomotor's speed (0.1 when that is nothing)
			Real scale = m_velocityScale * RA3PhysicsBehavior::ra3CarrierSpeed(sourceObj);
			if (scale == 0.0f)
				scale = 0.1f;
			const Coord3D front = RA3PhysicsBehavior::ra3Facing(sourceObj);
			ra3Vel.x += front.x * scale;
			ra3Vel.y += front.y * scale;
			ra3Vel.z += front.z * scale;
		}
		RA3ShipSlowDeathBehavior::ra3WreckInherit(obj, sourceObj, m_velocityScale);
	}

	// (7BF320, E1) BUILDING_CHUNKS: out the way its Offset points, on the level, VelocityScale times DispositionIntensity.
	// GGC_RA3_OCL_CHUNKS_OLD=1: not
	const char *chunksOld = GGC_LOGIC_ENV("GGC_RA3_OCL_CHUNKS_OLD");
	const Real out = sqrtf(offset.x * offset.x + offset.y * offset.y);
	if (BitIsSet(m_disposition, RA3_DISP_BUILDING_CHUNKS) && out > 0.0f && !(chunksOld != nullptr && chunksOld[0] == '1'))
	{
		ra3Vel.x += offset.x / out * (ra3Intensity * m_velocityScale);
		ra3Vel.y += offset.y / out * (ra3Intensity * m_velocityScale);
	}

	const Bool ra3Angle = ra3OclAngleOn();
	const Bool ra3AngleMode = ra3Angle && m_angleMode != RA3_OCL_ANGLE_UNSET;
	if (ra3AngleMode)
	{
		if (m_angleMode == RA3_OCL_ANGLE_ABSOLUTE)
			obj->setOrientation(m_dispositionAngle);
		else if (m_angleMode == RA3_OCL_ANGLE_RELATIVE)
			obj->setOrientation(m_dispositionAngle + (sourceObj != nullptr ? sourceObj->getOrientation() : 0.0f));
		if (BitIsSet(m_disposition, RA3_DISP_LIKE_EXISTING))
			obj->setPosition(&chunkPos);
	}
	if (BitIsSet(m_disposition, RA3_DISP_LIKE_EXISTING) && !ra3AngleMode)
	{
		if (mtx)
			obj->setTransformMatrix(mtx);
		else
			obj->setOrientation(orientation);
		obj->setPosition(&chunkPos);
		if (sourceObj && sourceObj->isAboveTerrain())
		{
			if (PhysicsBehavior *physics = obj->getPhysics())
				physics->setAllowToFall(true);
		}
		if (obj->isKindOf(KINDOF_STRUCTURE) && !m_doNotTreatAsStructure)
		{
			TheTerrainLogic->flattenTerrain(obj);
			Coord3D adjustedPos = *obj->getPosition();
			adjustedPos.z = TheTerrainLogic->getGroundHeight(pos->x, pos->y);
			obj->setPosition(&adjustedPos);
			TheAI->pathfinder()->addObjectToPathfindMap(obj);
		}
	}

	if (BitIsSet(m_disposition, RA3_DISP_ON_GROUND_ALIGNED) || m_clampToGround)
	{
		chunkPos.z = 99999.0f;
		const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&chunkPos);
		if (!ra3Angle)
			obj->setOrientation(GameLogicRandomValueReal(0.0f, 2.0f * PI));
		chunkPos.z = TheTerrainLogic->getLayerHeight(chunkPos.x, chunkPos.y, layer);
		if (layer != LAYER_GROUND)
			chunkPos.z += 1.0f;
		Real seaZ = 0.0f;
		if (m_useWaterSurface && layer == LAYER_GROUND &&
		    TheTerrainLogic->isUnderwater(chunkPos.x, chunkPos.y, &seaZ) && seaZ > chunkPos.z)
		{
			chunkPos.z = seaZ;
		}
		obj->setLayer(layer);
		obj->setPosition(&chunkPos);
	}

	if (BitIsSet(m_disposition, RA3_DISP_SEND_IT_OUT))
	{
		obj->setOrientation(GameLogicRandomValueReal(0.0f, 2.0f * PI));
		chunkPos.z = TheTerrainLogic->getGroundHeight(chunkPos.x, chunkPos.y);
		obj->setPosition(&chunkPos);
		if (ra3DrawsThrowFor(obj))
		{
			const Real horizForce = 4.0f * ra3Intensity;
			ra3Vel.x += GameLogicRandomValueReal(-horizForce, horizForce);
			ra3Vel.y += GameLogicRandomValueReal(-horizForce, horizForce);
		}
	}

	if (BitIsSet(m_disposition, RA3_DISP_SEND_IT_FLYING | RA3_DISP_SEND_IT_UP | RA3_DISP_RANDOM_FORCE))
	{
		if (mtx)
			obj->setTransformMatrix(mtx);
		obj->setPosition(&chunkPos);
		if (ra3DrawsThrowFor(obj))
		{
			Coord3D force;
			if (BitIsSet(m_disposition, RA3_DISP_SEND_IT_FLYING))
			{
				const Real horizForce = 4.0f * ra3Intensity;
				const Real vertForce = 3.0f * ra3Intensity;
				force.x = GameLogicRandomValueReal(-horizForce, horizForce);
				force.y = GameLogicRandomValueReal(-horizForce, horizForce);
				force.z = GameLogicRandomValueReal(vertForce * 0.33f, vertForce);
			}
			else if (BitIsSet(m_disposition, RA3_DISP_SEND_IT_UP))
			{
				const Real horizForce = 2.0f * ra3Intensity;
				const Real vertForce = 4.0f * ra3Intensity;
				force.x = GameLogicRandomValueReal(-horizForce, horizForce);
				force.y = GameLogicRandomValueReal(-horizForce, horizForce);
				force.z = GameLogicRandomValueReal(vertForce * 0.75f, vertForce);
			}
			else
			{
				if (ra3OclDrawsOn())
				{
					const Real ra3Facing = sourceObj ? sourceObj->getOrientation() : 0.0f;
					force = randomThrow(m_minMag, m_maxMag, m_minForceYaw + ra3Facing, m_maxForceYaw + ra3Facing, m_minPitch, m_maxPitch);
				}
				else
				{
					force = randomThrow(m_minMag, m_maxMag, 0.0f, 2.0f * PI, m_minPitch, m_maxPitch);
				}
			}

			ra3Vel.x += force.x;
			ra3Vel.y += force.y;
			ra3Vel.z += force.z;
			if (m_orientInForceDirection)
				obj->setOrientation(DETMATH_atan2(force.y, force.x));
		}
	}

	if (BitIsSet(m_disposition, RA3_DISP_FLOATING))
	{
		static const NameKeyType key = NAMEKEY("FloatUpdate");
		if (FloatUpdate *floatUpdate = static_cast<FloatUpdate *>(obj->findUpdateModule(key)))
			floatUpdate->setEnabled(TRUE);
	}

	if (m_containInsideSourceObject)
	{
		if (sourceObj && sourceObj->getContain() && sourceObj->getContain()->isValidContainerFor(obj, TRUE))
		{
			sourceObj->getContain()->addToContain(obj);
			if (sourceObj->getDrawable() && obj->getDrawable() && sourceObj->getDrawable()->isDrawableEffectivelyHidden())
				obj->getDrawable()->setDrawableHidden(TRUE);
		}
		else
		{
			DEBUG_CRASH(("RA3CreateObjectNugget ContainInsideSourceObject failed; destroying created object"));
			TheGameLogic->destroyObject(obj);
		}
	}

	if (!obj->isDestroyed() && ra3Vel.x * ra3Vel.x + ra3Vel.y * ra3Vel.y + ra3Vel.z * ra3Vel.z > 0.0f)
	{
		if (RA3DrawableExtension::s_dynamicsFling != nullptr && obj->getDrawable() != nullptr)
			RA3DrawableExtension::s_dynamicsFling(obj->getDrawable(), ra3Vel);
		if (ra3Throws)
			RA3PhysicsBehavior::ra3Throw(obj, ra3Vel);
	}

	if (m_diesOnBadLand && obj)
	{
		const Coord3D *riderPos = obj->getPosition();
		Real waterZ = 0.0f, terrainZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(riderPos->x, riderPos->y, &waterZ, &terrainZ) &&
		    riderPos->z <= waterZ + 10.0f &&
		    obj->getLayer() == LAYER_GROUND)
		{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_WATER;
			damageInfo.in.m_deathType = DEATH_FLOODED;
			damageInfo.in.m_sourceID = INVALID_ID;
			damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
			obj->attemptDamage(&damageInfo);
		}

		const Int cellX = REAL_TO_INT(obj->getPosition()->x / PATHFIND_CELL_SIZE);
		const Int cellY = REAL_TO_INT(obj->getPosition()->y / PATHFIND_CELL_SIZE);
		PathfindCell *cell = TheAI->pathfinder()->getCell(obj->getLayer(), cellX, cellY);
		const PathfindCell::CellType cellType = cell ? cell->getType() : PathfindCell::CELL_IMPASSABLE;
		const Bool cells20 = RA3Pathfinder::get() != nullptr && !RA3Pathfinder::get()->ra3Map10();
		const Int type = cells20 ? RA3Pathfinder::get()->ra3TypeAt((Int)obj->getLayer(), *obj->getPosition()) : 0;
		if (obj->isOffMap() || (cells20 ? type < 0 || type == 1 || type == 2 || type == 5 || type == 6 || type == 7
		    : cellType == PathfindCell::CELL_CLIFF ||
		    cellType == PathfindCell::CELL_WATER ||
		    cellType == PathfindCell::CELL_IMPASSABLE))
		{
			obj->kill();
		}
	}

	if (ra3OclBusyOn() && !obj->isDestroyed())
	{
		if (m_tempConditionFrames > 0 && !m_tempCondition.isEmpty())
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(m_tempCondition.str());
			if (bit >= 0)
				RA3WeaponStatuses::setTimedCondition(obj, bit, TheGameLogic->getFrame() + m_tempConditionFrames);
		}
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		if (m_startBusyFrames > 0 && ai != nullptr)
		{
			ai->ra3BusyFor(m_startBusyFrames);
			if (m_disabledWhileBusy)
				ai->ra3StartFreeze(TheGameLogic->getFrame() + m_startBusyFrames);
		}
	}

	if (m_copyUpgrades && sourceObj != nullptr && ra3OclInheritOn() && !obj->isDestroyed())
	{
		if (TheRA3UpgradeCenter)
		{
			for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
			{
				if (u && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT &&
				    RA3ObjectExtension::hasUpgrade(sourceObj, u) && !RA3ObjectExtension::hasUpgrade(obj, u))
				{
					RA3ObjectExtension::giveUpgrade(obj, u);
				}
			}
		}
		if (RA3ExperienceTracker *ra3Mine = RA3ObjectExtension::experienceTracker(obj))
		{
			if (const RA3ExperienceTracker *ra3Theirs = RA3ObjectExtension::experienceTracker(sourceObj))
			{
				ra3Mine->setExperienceScalar(ra3Theirs->getExperienceScalar());
				ra3Mine->setExperienceAndLevel(ra3Theirs->getCurrentExperience(), FALSE);
			}
		}
	}

	if (!obj->isDestroyed())
	{
		if (!m_statusFromParent.isEmpty() && sourceObj != nullptr && ra3OclInheritOn() &&
		    RA3WeaponStatuses::isOn(sourceObj, m_statusFromParent.str()))
		{
			RA3WeaponStatuses::set(obj, m_statusFromParent.str(), TRUE);
		}
		if (m_veterancyLevel > 0)
		{
			if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(obj))
				ra3Xp->setVeterancyLevel((VeterancyLevel)m_veterancyLevel, FALSE);
		}
		for (const AsciiString &mcName : m_startingConditions)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(mcName.str());
			if (bit >= 0)
				obj->setModelConditionState((ModelConditionFlagType)bit);
		}
		if (m_justBuiltFrames > 0)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName("JUST_BUILT");
			if (bit >= 0)
				RA3WeaponStatuses::setTimedCondition(obj, bit, TheGameLogic->getFrame() + m_justBuiltFrames);
		}
		if (m_useUpgradedLocomotor && obj->getAI() != nullptr)
			obj->getAI()->chooseLocomotorSet(LOCOMOTORSET_NORMAL_UPGRADED);
		if (m_inheritScriptingName && m_count == 1 && sourceObj != nullptr && !sourceObj->getName().isEmpty() && TheScriptEngine)
			RA3Scripts::transferObjectName(sourceObj->getName(), obj);
		if (m_createFX != nullptr)
			SageFXList::doFXObj(m_createFX, obj, sourceObj);
	}
}

//-------------------------------------------------------------------------------------------------
Object *RA3CreateObjectNugget::reallyCreate(
	const Coord3D *pos,
	const Matrix3D *mtx,
	Real orientation,
	const Object *sourceObj,
	UnsignedInt lifetimeFrames,
	std::vector<Object *> *madeOut) const
{
	if (m_names.empty())
		return nullptr;

	if (m_requiresLivePlayer && (!sourceObj || !sourceObj->getControllingPlayer() || !sourceObj->getControllingPlayer()->isPlayerActive()))
		return nullptr;
	if (m_requiresLivePlayer && ownerIsOut(sourceObj))
		return nullptr;

	Team *ownerTeam = (ThePlayerList && ThePlayerList->getNeutralPlayer()) ? ThePlayerList->getNeutralPlayer()->getDefaultTeam() : nullptr;
	if (sourceObj && sourceObj->getControllingPlayer())
		ownerTeam = RA3Player::madeTeam(sourceObj);
	if (!m_destinationPlayer.isEmpty() && ThePlayerList)
	{
		if (Player *destP = ThePlayerList->findPlayerWithNameKey(NAMEKEY(m_destinationPlayer)))
			ownerTeam = RA3Player::givenTeam(destP);
	}

	Coord3D wpPos;
	if (!m_waypointSpawn.isEmpty() && TheTerrainLogic)
	{
		if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(m_waypointSpawn))
		{
			wpPos = *wp->getLocation();
			pos = &wpPos;
		}
	}

	// (7C087D, 7C0B72, E2) the constructor is given the place it is all about, whatever is done with what it makes afterwards
	RA3PartitionManager *partition = RA3PartitionManager::get();
	auto madeHere = [partition, pos](Object *obj)
	{
		if (partition != nullptr && pos != nullptr)
			partition->madeAt(obj, *pos);
		if (RA3Pathfinder::get() != nullptr && pos != nullptr)
			RA3Pathfinder::get()->ra3ClaimBirthPlace(obj, *pos);
	};

	Object *container = nullptr;
	Object *firstObject = nullptr;
	if (!m_putInContainer.isEmpty())
	{
		if (const ThingTemplate *containerTmpl = TheThingFactory->findTemplate(m_putInContainer))
		{
			container = TheThingFactory->newObject(containerTmpl, ownerTeam);
			if (!container)
			{
				DEBUG_CRASH(("RA3CreateObjectNugget::reallyCreate failed to create container %s", m_putInContainer.str()));
				return firstObject;
			}
			firstObject = container;
			madeHere(container);
			if (!(m_noProducer && ra3OclProducerOn()))
				container->setProducer(sourceObj);
		}
	}

	for (Int nn = 0; nn < m_count; ++nn)
	{
		const Int pick = GameLogicRandomValue(0, (Int)m_names.size() - 1);
		const ThingTemplate *tmpl = TheThingFactory->findTemplate(m_names[pick]);
		DEBUG_ASSERTCRASH(tmpl, ("RA3CreateObjectNugget: Object %s not found", m_names[pick].str()));
		if (!tmpl)
			continue;
		if (ownerHasAll(sourceObj, tmpl))		// (and none of the rest)
			return firstObject;

		Object *created = TheThingFactory->newObject(tmpl, ownerTeam);
		if (!created)
			return firstObject;
		if (!firstObject)
			firstObject = created;
		madeHere(created);
		if (m_scaleTiberiumField)
			RA3TiberiumFieldBehavior::takeMoneyFrom( created, sourceObj );

		if (!(m_noProducer && ra3OclProducerOn()))
			created->setProducer(sourceObj);
		if (madeOut != nullptr)
			madeOut->push_back(created);

		if ((ra3OclLayerOn() ? m_ra3PreserveLayer : m_preserveLayer) && sourceObj != nullptr && container == nullptr)
		{
			const PathfindLayerEnum layer = sourceObj->getLayer();
			if (layer != LAYER_GROUND)
				created->setLayer(layer);
		}

		if (container != nullptr && container->getContain() != nullptr && container->getContain()->isValidContainerFor(created, true))
			container->getContain()->addToContain(created);

		if (m_spreadFormation)
		{
			FindPositionOptions fpOptions;
			fpOptions.minRadius = GameLogicRandomValueReal(m_minDistanceAFormation, m_minDistanceBFormation);
			fpOptions.maxRadius = m_maxDistanceFormation;
			fpOptions.flags = FPF_USE_HIGHEST_LAYER;
			Coord3D resultPos = *pos;
			ThePartitionManager->findPositionAround(pos, &fpOptions, &resultPos);
			configureCreatedObject(created, &resultPos, mtx, orientation, sourceObj, lifetimeFrames);
		}
		else if (m_spawnAround)
		{
			Coord3D spot;
			Real angle;
			aroundOffset(nn, spot, angle);
			spot.add( *pos );
			configureCreatedObject(created, &spot, nullptr, angle, sourceObj, lifetimeFrames);
		}
		else
		{
			configureCreatedObject(created, pos, mtx, orientation, sourceObj, lifetimeFrames);
		}

		if (m_fadeIn)
		{
			AudioEventRTS fadeAudioEvent(m_fadeSoundName);
			if (sourceObj)
				fadeAudioEvent.setObjectID(sourceObj->getID());
			TheAudio->addAudioEvent(&fadeAudioEvent);
			if (created->getDrawable())
				created->getDrawable()->fadeIn(m_fadeFrames);
		}
		if (m_fadeOut)
		{
			AudioEventRTS fadeAudioEvent(m_fadeSoundName);
			if (sourceObj)
				fadeAudioEvent.setObjectID(sourceObj->getID());
			TheAudio->addAudioEvent(&fadeAudioEvent);
			if (created->getDrawable())
				created->getDrawable()->fadeOut(m_fadeFrames);
		}
		RA3Scripts::notifyObjectReady(created);
	}

#if !(RETAIL_COMPATIBLE_CRC || PRESERVE_NO_XP_FROM_OCL_KILLS)
	if (sourceObj && firstObject)
	{
		ObjectID sinkID = INVALID_ID;
		if (const RA3ExperienceTracker *srcRa3 = RA3ObjectExtension::experienceTracker(sourceObj))
			sinkID = srcRa3->getExperienceSink();
		const ObjectID targetSink = (sinkID != INVALID_ID) ? sinkID : sourceObj->getID();
		if (RA3ExperienceTracker *dstRa3 = RA3ObjectExtension::experienceTracker(firstObject))
			dstRa3->setExperienceSink(targetSink);
	}
#endif

	if (container)
		configureCreatedObject(container, pos, mtx, orientation, sourceObj, lifetimeFrames);

	return firstObject;
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::parseFrictionPerSec(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const Real fricPerSec = INI::scanReal(ini->getNextToken());
	*static_cast<Real *>(store) = fricPerSec * SECONDS_PER_LOGICFRAME_REAL;
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::parseObjectNames(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	// (one of them is drawn for each: reallyCreate)
	std::vector<AsciiString> &names = static_cast<RA3CreateObjectNugget *>(instance)->m_names;
	const char *name = ini->getNextToken();
	do
		names.push_back(AsciiString(name));
	while ((name = ini->getNextTokenOrNull()) != nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::parse(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	static const FieldParse kFieldParse[] =
	{
		{ "PutInContainer",             INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_putInContainer) },
		{ "ParticleSystem",             INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_particleSysName) },
		{ "Count",                      INI::parseInt,                     nullptr, offsetof(RA3CreateObjectNugget, m_count) },
		{ "IgnorePrimaryObstacle",      INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_ignorePrimaryObstacle) },
		{ "OrientInForceDirection",     INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_orientInForceDirection) },
		{ "ExtraBounciness",            INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_extraBounciness) },
		{ "ExtraFriction",              parseFrictionPerSec,               nullptr, offsetof(RA3CreateObjectNugget, m_extraFriction) },
		{ "Offset",                     INI::parseCoord3D,                 nullptr, offsetof(RA3CreateObjectNugget, m_offset) },
		{ "Disposition",                INI::parseBitString32,             kRA3DispositionNames, offsetof(RA3CreateObjectNugget, m_disposition) },
		{ "DispositionIntensity",       INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_dispositionIntensity) },
		{ "SpinRate",                   INI::parseAngularVelocityReal,     nullptr, offsetof(RA3CreateObjectNugget, m_spinRate) },
		{ "YawRate",                    INI::parseAngularVelocityReal,     nullptr, offsetof(RA3CreateObjectNugget, m_yawRate) },
		{ "RollRate",                   INI::parseAngularVelocityReal,     nullptr, offsetof(RA3CreateObjectNugget, m_rollRate) },
		{ "PitchRate",                  INI::parseAngularVelocityReal,     nullptr, offsetof(RA3CreateObjectNugget, m_pitchRate) },
		{ "MinForceMagnitude",          INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_minMag) },
		{ "MaxForceMagnitude",          INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_maxMag) },
		{ "MinForcePitch",              INI::parseAngleReal,               nullptr, offsetof(RA3CreateObjectNugget, m_minPitch) },
		{ "MaxForcePitch",              INI::parseAngleReal,               nullptr, offsetof(RA3CreateObjectNugget, m_maxPitch) },
		{ "MinLifetime",                INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_minFrames) },
		{ "MaxLifetime",                INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_maxFrames) },
		{ "SpreadFormation",            INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_spreadFormation) },
		{ "MinDistanceAFormation",      INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_minDistanceAFormation) },
		{ "MinDistanceBFormation",      INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_minDistanceBFormation) },
		{ "MaxDistanceFormation",       INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_maxDistanceFormation) },
		{ "FadeIn",                     INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_fadeIn) },
		{ "FadeOut",                    INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_fadeOut) },
		{ "FadeTime",                   INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_fadeFrames) },
		{ "FadeSound",                  INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_fadeSoundName) },
		{ "PreserveLayer",              INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_preserveLayer) },
		{ "DiesOnBadLand",              INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_diesOnBadLand) },
		{ "ContainInsideSourceObject",  INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_containInsideSourceObject) },
		{ "ObjectNames",                parseObjectNames,                  nullptr, 0 },
		{ "ObjectCount",                INI::parseInt,                     nullptr, offsetof(RA3CreateObjectNugget, m_objectCount) },
		{ "InheritsVeterancy",          INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_inheritsVeterancy) },
		{ "SkipIfSignificantlyAirborne", INI::parseBool,                   nullptr, offsetof(RA3CreateObjectNugget, m_skipIfSignificantlyAirborne) },
		{ "InvulnerableTime",           INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_invulnerableTime) },
		{ "MinHealth",                  INI::parsePercentToReal,           nullptr, offsetof(RA3CreateObjectNugget, m_minHealth) },
		{ "MaxHealth",                  INI::parsePercentToReal,           nullptr, offsetof(RA3CreateObjectNugget, m_maxHealth) },
		{ "CC3ScaleTiberiumField",      INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_scaleTiberiumField) },
		{ "RequiresLivePlayer",         INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_requiresLivePlayer) },
		{ "OkToChangeModelColor",       INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_okToChangeModelColor) },
		{ "RA3StrafeMove",              INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_strafeMove) },
		{ "RA3FallSpeed",               INI::parseVelocityReal,            nullptr, offsetof(RA3CreateObjectNugget, m_fallSpeed) },
		{ "RA3UseWaterSurface",         INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_useWaterSurface) },
		{ "RA3IssueMove",               INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_issueMove) },
		{ "RA3OrdersR4Only",            INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_ordersR4Only) },
		{ "RA3CreateAtTarget",          INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_createAtTarget) },
		{ "RA3MoveToGround",            INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_moveToGround) },
		{ "RA3OrientToMoveDest",        INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_orientToMoveDest) },
		{ "RA3StartBusy",               INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_startBusyFrames) },
		{ "RA3DisabledWhileBusy",       INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_disabledWhileBusy) },
		{ "RA3TempCondition",           INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_tempCondition) },
		{ "RA3TempConditionTime",       INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_tempConditionFrames) },
		{ "RA3CopyUpgrades",            INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_copyUpgrades) },
		{ "RA3StatusFromParent",        INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_statusFromParent) },
		{ "RA3OrientToPrimary",         INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_orientToPrimary) },
		{ "RA3OrientOffset",            INI::parseAngleReal,               nullptr, offsetof(RA3CreateObjectNugget, m_orientOffset) },
		{ "RA3OffsetLocal",             INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_offsetLocal) },
		{ "RA3AngleMode",               INI::parseIndexList,               kRA3OclAngleModeNames, offsetof(RA3CreateObjectNugget, m_angleMode) },
		{ "RA3DispositionAngle",        INI::parseAngleReal,               nullptr, offsetof(RA3CreateObjectNugget, m_dispositionAngle) },
		{ "RA3DispositionIntensity",    INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_ra3DispositionIntensity) },
		{ "RA3PreserveLayer",           INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_ra3PreserveLayer) },
		{ "RA3NoProducer",              INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_noProducer) },
		{ "RA3MinForceYaw",             INI::parseAngleReal,               nullptr, offsetof(RA3CreateObjectNugget, m_minForceYaw) },
		{ "RA3MaxForceYaw",             INI::parseAngleReal,               nullptr, offsetof(RA3CreateObjectNugget, m_maxForceYaw) },
		{ "RA3CreateFX",                SageFXListStore::parseRA3FXList,    nullptr, offsetof(RA3CreateObjectNugget, m_createFX) },
		{ "RA3MoveTargetUsesOffset",    INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_moveTargetUsesOffset) },
		{ "RA3MoveEvacuate",            INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_moveEvacuate) },
		{ "RA3FireSpecialPower",        INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_fireSpecialPower) },
		{ "RA3ReflectToSource",         INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_reflectToSource) },
		{ "RA3OrientToSecondary",       INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_orientToSecondary) },
		{ "RA3InheritScriptingName",    INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_inheritScriptingName) },
		{ "RA3DoNotTreatAsStructure",   INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_doNotTreatAsStructure) },
		{ "RA3CreatorsHealthAsBase",    INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_creatorsHealthAsBase) },
		{ "RA3CreatorsHealthPercent",   INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_creatorsHealthPercent) },
		{ "RA3DoNotCopyScale",          INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_doNotCopyScale) },
		{ "RA3StartingConditions",      INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3CreateObjectNugget, m_startingConditions) },
		{ "RA3DestinationPlayer",       INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_destinationPlayer) },
		{ "RA3WaypointSpawn",           INI::parseAsciiString,             nullptr, offsetof(RA3CreateObjectNugget, m_waypointSpawn) },
		{ "RA3JustBuiltTime",           INI::parseDurationUnsignedInt,     nullptr, offsetof(RA3CreateObjectNugget, m_justBuiltFrames) },
		{ "RA3VeterancyLevel",          INI::parseInt,                     nullptr, offsetof(RA3CreateObjectNugget, m_veterancyLevel) },
		{ "RA3UseUpgradedLocomotor",    INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_useUpgradedLocomotor) },
		{ "RA3VelocityScale",           INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_velocityScale) },
		{ "RA3MinHordeDensity",         INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_minHordeDensity) },
		{ "RA3MaxHordeDensity",         INI::parseReal,                    nullptr, offsetof(RA3CreateObjectNugget, m_maxHordeDensity) },
		{ "RA3ClampToGround",           INI::parseBool,                    nullptr, offsetof(RA3CreateObjectNugget, m_clampToGround) },
		{ "RA3RequiredUpgrades",        INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3CreateObjectNugget, m_requiredUpgrades) },
		{ "RA3ForbiddenUpgrades",       INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3CreateObjectNugget, m_forbiddenUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	RA3CreateObjectNugget *nugget = new RA3CreateObjectNugget();
	ini->initFromINI(nugget, kFieldParse);
	static_cast<RA3ObjectCreationList *>(instance)->addNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
void RA3CreateObjectNugget::bindFromSageBinary(const Sage::BinaryOCLCreateObjectNugget &cn)
{
	// (7C0650, E1: one of all of them is drawn. No list of the data has two)
	for (const std::string &name : cn.objectNames)
		m_names.push_back(AsciiString(name.c_str()));
	if (!cn.putInContainer.empty())
		m_putInContainer.set(cn.putInContainer.c_str());
	if (!cn.ra3CreateFX.empty())
		m_createFX = TheSageFXListStore ? TheSageFXListStore->findFXList(cn.ra3CreateFX.c_str()) : nullptr;
	m_count = cn.count;
	if (cn.hasOffset)
	{
		m_offset.x = SageBinaryBinder::iniQuantizeNum(cn.offsetX);
		m_offset.y = SageBinaryBinder::iniQuantizeNum(cn.offsetY);
		m_offset.z = SageBinaryBinder::iniQuantizeNum(cn.offsetZ);
	}
	m_disposition = (Int)cn.dispositionMask;
	if (cn.ra3UseWaterSurface)
		m_useWaterSurface = TRUE;
	if (cn.hasLifetime)
	{
		m_minFrames = SageBinaryBinder::msToFramesDuration(cn.minLifetimeMs);
		m_maxFrames = SageBinaryBinder::msToFramesDuration(cn.maxLifetimeMs);
	}
	if (cn.hasInvulnerableTime)
		m_invulnerableTime = SageBinaryBinder::msToFramesDuration(cn.invulnerableTimeMs);
	if (cn.hasHealth)
	{
		m_minHealth = SageBinaryBinder::percentToReal(cn.minHealthFraction);
		m_maxHealth = SageBinaryBinder::percentToReal(cn.maxHealthFraction);
	}
	if (cn.skipIfSignificantlyAirborne)
		m_skipIfSignificantlyAirborne = TRUE;
	if (cn.containInsideSourceObject)
		m_containInsideSourceObject = TRUE;
	if (cn.requiresLivePlayer)
		m_requiresLivePlayer = TRUE;
	if (cn.cc3ScaleTiberiumField)
		m_scaleTiberiumField = TRUE;
	if (cn.ra3StrafeMove)
		m_strafeMove = TRUE;
	if (cn.ra3FallSpeed > 0.0f)
		m_fallSpeed = SageBinaryBinder::velocityToPerFrame(cn.ra3FallSpeed);
	if (cn.ra3IssueMove)
		m_issueMove = TRUE;
	if (cn.ra3OrdersR4Only)
		m_ordersR4Only = TRUE;
	if (cn.ra3CreateAtTarget)
		m_createAtTarget = TRUE;
	if (cn.ra3MoveToGround)
		m_moveToGround = TRUE;
	if (cn.ra3OrientToMoveDest)
		m_orientToMoveDest = TRUE;
	if (cn.ra3MoveTargetUsesOffset)
		m_moveTargetUsesOffset = TRUE;
	if (cn.ra3MoveEvacuate)
		m_moveEvacuate = TRUE;
	m_spawnAround = cn.cc3SpawnAround ? TRUE : FALSE;
	m_moveTargetUsesDisposition = cn.cc3MoveTargetUsesDisposition ? TRUE : FALSE;
	m_evacuateAndExit = cn.cc3EvacuateAndExit ? TRUE : FALSE;
	if (!cn.ra3FireSpecialPower.empty())
		m_fireSpecialPower.set(cn.ra3FireSpecialPower.c_str());
	if (cn.ra3ReflectToSource)
		m_reflectToSource = TRUE;
	if (cn.hasStartBusy)
		m_startBusyFrames = SageBinaryBinder::msToFramesDuration(cn.ra3StartBusyMs);
	if (cn.ra3DisabledWhileBusy)
		m_disabledWhileBusy = TRUE;
	if (!cn.ra3TempCondition.empty())
	{
		m_tempCondition.set(cn.ra3TempCondition.c_str());
		m_tempConditionFrames = SageBinaryBinder::msToFramesDuration(cn.ra3TempConditionMs);
	}
	if (cn.ra3CopyUpgrades)
		m_copyUpgrades = TRUE;
	if (!cn.ra3StatusFromParent.empty())
		m_statusFromParent.set(cn.ra3StatusFromParent.c_str());
	if (cn.ra3OrientToPrimary)
		m_orientToPrimary = TRUE;
	if (cn.ra3OrientToSecondary)
		m_orientToSecondary = TRUE;
	if (cn.hasOrientOffset)
		m_orientOffset = SageBinaryBinder::degToRad(cn.ra3OrientOffsetDeg);
	if (cn.ra3OffsetLocal)
		m_offsetLocal = TRUE;
	if (cn.orientInForceDirection)
		m_orientInForceDirection = TRUE;
	if (cn.okToChangeModelColor)
		m_okToChangeModelColor = TRUE;
	if (cn.ra3InheritScriptingName)
		m_inheritScriptingName = TRUE;
	if (cn.ra3DoNotTreatAsStructure)
		m_doNotTreatAsStructure = TRUE;
	if (cn.ra3CreatorsHealthAsBase)
		m_creatorsHealthAsBase = TRUE;
	if (cn.ra3CreatorsHealthPercent)
		m_creatorsHealthPercent = TRUE;
	if (cn.ra3DoNotCopyScale)
		m_doNotCopyScale = TRUE;
	if (cn.spreadFormation)
	{
		m_spreadFormation = TRUE;
		m_minDistanceAFormation = SageBinaryBinder::iniQuantizeNum(cn.minDistanceAFormation);
		m_minDistanceBFormation = SageBinaryBinder::iniQuantizeNum(cn.minDistanceBFormation);
		m_maxDistanceFormation = SageBinaryBinder::iniQuantizeNum(cn.maxDistanceFormation);
	}
	if (cn.fadeIn)
		m_fadeIn = TRUE;
	if (cn.fadeOut)
		m_fadeOut = TRUE;
	if (cn.hasFadeTime)
		m_fadeFrames = SageBinaryBinder::msToFramesDuration(cn.fadeTimeMs);
	if (!cn.fadeSound.empty())
		m_fadeSoundName.set(cn.fadeSound.c_str());
	for (const std::string &mc : cn.ra3StartingConditions)
		m_startingConditions.push_back(AsciiString(mc.c_str()));
	if (!cn.ra3DestinationPlayer.empty())
		m_destinationPlayer.set(cn.ra3DestinationPlayer.c_str());
	if (!cn.ra3WaypointSpawn.empty())
		m_waypointSpawn.set(cn.ra3WaypointSpawn.c_str());
	if (cn.hasJustBuiltTime)
		m_justBuiltFrames = SageBinaryBinder::msToFramesDuration(cn.ra3JustBuiltMs);
	if (cn.ra3VeterancyLevel > 0)
		m_veterancyLevel = cn.ra3VeterancyLevel;
	if (cn.ra3UseUpgradedLocomotor)
		m_useUpgradedLocomotor = TRUE;
	if (cn.ra3VelocityScale != 1.0f)
		m_velocityScale = SageBinaryBinder::iniQuantizeNum(cn.ra3VelocityScale);
	if (cn.hasHordeDensity)
	{
		m_minHordeDensity = SageBinaryBinder::iniQuantizeNum(cn.ra3MinHordeDensity);
		m_maxHordeDensity = SageBinaryBinder::iniQuantizeNum(cn.ra3MaxHordeDensity);
	}
	if (cn.ra3ClampToGround)
		m_clampToGround = TRUE;
	for (const std::string &ru : cn.ra3RequiredUpgrades)
		m_requiredUpgrades.push_back(AsciiString(ru.c_str()));
	for (const std::string &fu : cn.ra3ForbiddenUpgrades)
		m_forbiddenUpgrades.push_back(AsciiString(fu.c_str()));
	if (cn.ra3DispositionIntensity != 0.0f)
		m_ra3DispositionIntensity = SageBinaryBinder::iniQuantizeNum(cn.ra3DispositionIntensity);
	if (cn.ra3PreserveLayer)
		m_ra3PreserveLayer = TRUE;
	if (cn.ra3NoProducer)
		m_noProducer = TRUE;
	if (cn.hasMinForceYaw)
		m_minForceYaw = SageBinaryBinder::degToRad(cn.ra3MinForceYawDeg);
	if (cn.hasMaxForceYaw)
		m_maxForceYaw = SageBinaryBinder::degToRad(cn.ra3MaxForceYawDeg);
	if (cn.ra3AngleMode != 0)
		m_angleMode = cn.ra3AngleMode;
	if (cn.hasDispositionAngle)
		m_dispositionAngle = SageBinaryBinder::degToRad(cn.ra3DispositionAngleDeg);
	if (cn.hasRandomForce)
	{
		m_minMag = SageBinaryBinder::iniQuantizeNum(cn.minForceMagnitude);
		m_maxMag = SageBinaryBinder::iniQuantizeNum(cn.maxForceMagnitude);
		m_minPitch = SageBinaryBinder::degToRad(cn.minForcePitchDeg);
		m_maxPitch = SageBinaryBinder::degToRad(cn.maxForcePitchDeg);
	}
}
