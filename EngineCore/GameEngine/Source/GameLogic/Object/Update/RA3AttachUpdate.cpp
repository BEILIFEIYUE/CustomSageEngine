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

#define DEFINE_DEATH_NAMES

#include "GameLogic/Module/RA3AttachUpdate.h"
#include "Common/SageAssetManager.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3LineSegmentDamageUpdate.h"
#include "GameLogic/Module/RA3AssignSlavesPower.h"
#include "Common/BitFlagsIO.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/InGameUI.h"
#include "Common/PlayerList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include <cstdio>
#include <cstdlib>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/LogicSwitch.h"	// (M-36) the rules-4 switches
#include "GameLogic/RA3Pathfinder.h"	// (M-36: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Locomotor.h"	// (M-36: the follow's height)
#include "GameLogic/TerrainLogic.h"	// (M-36: the follow's height)
#include "GameLogic/Module/SageAttributeModifierPool.h"	// (rules 4, E154 12-05, B1: AM-13)
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"	// CustomSageEngine (rules 4, E238 12-12, L5b COLD_LEECH: the parent's +0x34)
#include "GameLogic/Module/SpawnBehavior.h"	// CustomSageEngine (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: the slaves' list)
#include "Common/GlobalData.h"	// (rules 4, E214 12-08, 9-2a: m_ra3Only)
#include "Common/RandomValue.h"	// (E214: the bounce's draw)
#include "Common/Team.h"	// (E214: the defect)
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"

namespace
{
/// CSE_RA3_ABILITY=1: the booby traps that go off, and why, in the log
bool logTraps()
{
	static const bool on = getenv("CSE_RA3_ABILITY") && getenv("CSE_RA3_ABILITY")[0] == '1';
	return on;
}

// Flags = ONE_ATTACH_PER_PARENT STICK_TO_PARENT ... (the ones it knows; the rest left out)
void parseFlags(INI *ini, void *, void *store, const void *)
{
	static const struct { const char *name; UnsignedInt bit; } FLAGS[] =
	{
		{ "ONE_ATTACH_PER_PARENT", RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT },
		{ "STICK_TO_PARENT", RA3AttachUpdateModuleData::STICK_TO_PARENT },
		{ "DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS },
		{ "DIE_WHEN_PARENT_DIES_FROM_NOT_ME", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME },
		{ "DETACH_WHEN_PARENT_UNMANNED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED },
		{ "MOVE_ORDER_FORCES_DETACH", RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH },
		{ "DETACH_WHEN_IDLE", RA3AttachUpdateModuleData::DETACH_WHEN_IDLE },
		{ "DETACH_WHEN_PARENT_HEALED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_HEALED },
		{ "PARENT_MUST_BE_FULL_HEALTH_TO_DETACH", RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH },
		{ "DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE },
		{ "FIND_BEST_PARENT", RA3AttachUpdateModuleData::FIND_BEST_PARENT },
		{ "SCAN_FOR_NEW_PARENT_WHEN_DETACHED", RA3AttachUpdateModuleData::SCAN_FOR_NEW_PARENT_WHEN_DETACHED },
		{ "UNCONTAINED_ONLY", RA3AttachUpdateModuleData::UNCONTAINED_ONLY },
		{ "USE_GEOMETRY", RA3AttachUpdateModuleData::USE_GEOMETRY },
		{ "TELEPORT", RA3AttachUpdateModuleData::TELEPORT },
	};
	UnsignedInt flags = 0;
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
		for (const auto &f : FLAGS)
			if (stricmp(token, f.name) == 0)
				flags |= f.bit;
	*static_cast<UnsignedInt *>(store) = flags;
}

// AttachedConditions = <model conditions>; HIDDEN (not one of the engine's): not drawn
void parseConditions(INI *ini, void *instance, void *store, const void *)
{
	RA3AttachUpdateModuleData *d = static_cast<RA3AttachUpdateModuleData *>(instance);
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (stricmp(token, "HIDDEN") == 0)
			d->m_hidden = TRUE;
		const Int bit = ModelConditionFlags::getSingleBitFromName(token);
		if (bit >= 0)
			static_cast<ModelConditionFlags *>(store)->set(bit);
	}
}

// a status on or off: Red Alert 3's (RA3WeaponStatuses) and the engine's of that name
void setStatus(Object *obj, const AsciiString &status, Bool on)
{
	RA3WeaponStatuses::setByData(obj, status.str(), on);
}

Bool hasStatus(const Object *obj, const AsciiString &status)
{
	return RA3WeaponStatuses::has(obj, status.str());
}

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

// IdleScanDelay (msec): its frames rounded up, as INI::parseDurationUnsignedInt; (rules 4, M-36; R39B-19 / R39B-33, E1 + E3:
// 7A9D30 sleeps int(seconds x 15), 0 -> 1: 0.35 s -> 5) also cut down, for CSE_RA3_ATTACH_SCAN_OLD's new way
void parseIdleScanDelay(INI *ini, void *instance, void *store, const void *)
{
	const UnsignedInt msec = INI::scanUnsignedInt(ini->getNextToken());
	*static_cast<UnsignedInt *>(store) = (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)msec));
	const UnsignedInt cut = (UnsignedInt)ConvertDurationFromMsecsToFrames((Real)msec);
	static_cast<RA3AttachUpdateModuleData *>(instance)->m_ra3IdleScanFrames = cut > 0 ? cut : 1;
}

Real distance2D(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy);
}

Bool healed(const Object *obj)
{
	const BodyModuleInterface *body = obj->getBodyModule();
	return body == nullptr || body->getHealth() >= body->getMaxHealth();
}

Real healthRatio(const Object *obj)
{
	const BodyModuleInterface *body = obj->getBodyModule();
	return body && body->getMaxHealth() > 0 ? body->getHealth() / body->getMaxHealth() : 1.0f;
}

// CustomSageEngine (rules 4, E214 12-08, 9-2a) RA3Flags = <the XSD's bits, decimal>: kept, and that it was given
void parseRA3Flags(INI *ini, void *instance, void *store, const void *)
{
	*static_cast<UnsignedInt *>(store) = INI::scanUnsignedInt(ini->getNextToken());
	static_cast<RA3AttachUpdateModuleData *>(instance)->m_ra3HasFlags = TRUE;
}

/// (E214) CSE_RA3_ATTACH_LOG=1: the leeched hits, the choices, the deaths at a detach, the bounce draws, the defects, the transfers
bool ra3AttachLog()
{
	static const bool on = getenv("CSE_RA3_ATTACH_LOG") && getenv("CSE_RA3_ATTACH_LOG")[0] == '1';
	return on;
}

Bool ra3AttachParity1B3On()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_PARITY_1B3_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3AttachSparkEvaOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_SPARK_EVA_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3AttachGeometryTopOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_GEOMETRY_TOP_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (70D990, E1) at the parent's own position, not the middle of its shapes; that is only for a commando on a bridge's gatehouse.
/// CSE_RA3_ATTACH_SPOT_OLD=1: the middle for every structure
static Bool sitsInMiddle(const Object *obj, const Object *parent)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_SPOT_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return parent->isKindOf(KINDOF_STRUCTURE);
	static const Int gatehouse = RA3GameObjectTemplate::kindOfBit("BRIDGE_GATEHOUSE"), commando = RA3GameObjectTemplate::kindOfBit("COMMANDO"),
		charges = RA3GameObjectTemplate::kindOfBit("CAN_PLACE_CHARGE"), sniper = RA3GameObjectTemplate::kindOfBit("SNIPER");
	const RA3GameObjectTemplate &own = RA3GameObjectTemplate::of(obj->getTemplate());
	return RA3GameObjectTemplate::of(parent->getTemplate()).hasKindOfBit(gatehouse) && parent->isKindOf(KINDOF_STRUCTURE) && own.hasKindOfBit(commando) &&
		own.hasKindOfBit(charges) && !own.hasKindOfBit(sniper);
}

/// (ra3ep1 1.0, 736500 with 526210, 6D7B50; E2) with USE_BONE_POSITION at that bone of its parent's model, as the model stands at rest; a model without it, or
/// one that is not drawn: as Red Alert 3's. CSE_RAU_ATTACH_BONE_OLD=1: always so
static Bool atBone(const RA3AttachUpdateModuleData *d, const Object *parent, Coord3D &out)
{
	if (d == nullptr || !d->ra3Bit(RA3AttachUpdateModuleData::RAU_USE_BONE_POSITION) || d->m_rauAttachBone.isEmpty())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RAU_ATTACH_BONE_OLD");
	const Drawable *draw = parent->getDrawable();
	if (draw == nullptr || !Sage::isUprisingData() || (old != nullptr && old[0] == '1'))
		return FALSE;
	Coord3D at;
	at.zero();
	if (draw->getPristineBonePositions(d->m_rauAttachBone.str(), 0, &at, nullptr, 1) != 1)
		return FALSE;
	parent->convertBonePosToWorldPos(&at, nullptr, &out, nullptr);
	return TRUE;
}

void ra3ComputeStickPos(const RA3AttachUpdateModuleData *d, const Object *obj, const Object *parent, Coord3D &out)
{
	if (atBone(d, parent, out))
		return;
	out = *parent->getPosition();
	if (!ra3AttachGeometryTopOn())
		return;
	const Bool middle = sitsInMiddle(obj, parent);
	// CustomSageEngine (Soviet Playtest-20 S19: retail 0x0070D990 + 0x006FDB80 + 0x00985C70):
	// Compute full multi-shape 3D AABB across RA3GeometryInfo::shapesOf() (so multi-shape buildings like
	// AlliedConstructionYard / SovietConstructionYard whose Shape[0] is a Height=5.0 foundation slab use their true
	// 3D AABB XY center and full tower top height = 84.9 / 72.9 instead of 5.0!).
	const GeometryInfo &g = parent->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	const Bool useGeom = d && ((d->m_flags & RA3AttachUpdateModuleData::USE_GEOMETRY) != 0 ||
	                           (d->m_ra3HasFlags && (d->m_ra3Flags & (1u << 6)) != 0));
	if (shapes != nullptr && !shapes->empty())
	{
		const Real ang = parent->getOrientation();
		const Real c = Cos(ang), sn = Sin(ang);
		Real minX = 1.0e9f, maxX = -1.0e9f, minY = 1.0e9f, maxY = -1.0e9f, maxH = 0.0f;
		for (size_t i = 0; i < shapes->size(); ++i)
		{
			const RA3GeometryShape &s = (*shapes)[i];
			const Real cx = out.x + c * s.x - sn * s.y;
			const Real cy = out.y + sn * s.x + c * s.y;
			Real extX = s.majorRadius, extY = s.majorRadius, topZ = s.z + s.height;
			if (s.type == GEOMETRY_BOX)
			{
				extX = fabsf(c) * s.majorRadius + fabsf(sn) * s.minorRadius;
				extY = fabsf(sn) * s.majorRadius + fabsf(c) * s.minorRadius;
			}
			else if (s.type == GEOMETRY_SPHERE)
			{
				topZ = s.z + s.majorRadius;
			}
			if (cx - extX < minX) minX = cx - extX;
			if (cx + extX > maxX) maxX = cx + extX;
			if (cy - extY < minY) minY = cy - extY;
			if (cy + extY > maxY) maxY = cy + extY;
			if (topZ > maxH) maxH = topZ;
		}
		if (middle && maxX >= minX && maxY >= minY)
		{
			out.x = 0.5f * (minX + maxX);
			out.y = 0.5f * (minY + maxY);
		}
		if (useGeom)
			out.z += maxH;
		return;
	}
	if (middle)
	{
		Coord3D center;
		g.getCenterPosition(*parent->getPosition(), center);
		out.x = center.x;
		out.y = center.y;
	}
	if (useGeom)
		out.z += g.getMaxHeightAbovePosition();
}

void playAttachParentEva(const Object *parent, const AsciiString &ownerEv, const AsciiString &allyEv, const AsciiString &enemyEv)
{
	if (!ra3AttachSparkEvaOn() || !TheEva || !ThePlayerList || !parent)
		return;
	const Player *localP = ThePlayerList->getLocalPlayer();
	const Player *parentP = parent->getControllingPlayer();
	if (!localP || !parentP)
		return;
	const AsciiString *chosen = nullptr;
	if (parentP == localP)
		chosen = &ownerEv;
	else if (localP->getDefaultTeam() && parentP->getRelationship(localP->getDefaultTeam()) == ALLIES)
		chosen = &allyEv;
	else if (localP->getDefaultTeam() && parentP->getRelationship(localP->getDefaultTeam()) == ENEMIES)
		chosen = &enemyEv;
	if (chosen && chosen->isNotEmpty())
		RA3Eva::get()->playRA3(*chosen);
}
} // namespace

//-------------------------------------------------------------------------------------------------
namespace
{
/// CSE_RA3_ATTACH_PICK_OLD=1: the best by a full order that ends with the nearest and the lowest id, near by their spheres in 3D, as before
Bool ra3AttachPickOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_PICK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_ATTACH_CHECKS_OLD=1: the parent's modifiers after the checks, reason 3 for all of them, as before
Bool ra3AttachChecksOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_CHECKS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** (73B5E0, 75AD30, 75AD70, 7A9D30, E1) the weapon's effect that attaches it tells it to do nothing: one that was attacking its parent goes on with that, by
	* the weapon it has once ATTACHED. CSE_RA3_ATTACH_ORDERS_OLD=1: it is stopped then and told to attack its parent, as before */
Bool ra3AttachOrders()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_ORDERS_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

/// CSE_RA3_ATTACHED_CHOSEN_OLD=1: ATTACHED only once it is on its parent, as before
Bool ra3AttachedWhenChosen()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACHED_CHOSEN_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// one it could go to, with what the choice asks of it
struct Candidate
{
	Object *object;
	Bool own, preferred, marked;
	Real price, health;

	/// (6F0670, 700610 E1) dearer OR more damaged is enough, so two can each go before the other: the order they are found in then counts
	Bool goesBefore(const Candidate &other, Bool byHealth) const
	{
		if (own != other.own)
			return own;
		if (preferred != other.preferred)
			return preferred;
		if (byHealth && marked == other.marked && (price > other.price || health < other.health))
			return TRUE;
		return !marked && other.marked;
	}
};

/// (7189B0 E1) on the ground, from the edge of its own footprint to the other's bounding circle; 0 when they touch
Real gapOnGround(const Object *from, const Object *to)
{
	const GeometryInfo &shape = from->getGeometryInfo();
	const Coord3D *a = from->getPosition(), *b = to->getPosition(), *ahead = from->getUnitDirectionVector2D();
	const Real dx = b->x - a->x, dy = b->y - a->y;
	const Real along = fabsf(dx * ahead->x + dy * ahead->y), across = fabsf(dy * ahead->x - dx * ahead->y);
	const Real length = shape.getMajorRadius(), width = shape.getMinorRadius();
	Real gap;
	if (along <= length)
		gap = across <= width ? 0.0f : across - width;		// beside it
	else if (across < width)
		gap = along - length;		// before or behind it
	else
	{
		const Real way = sqrtf(along * along + across * across);
		gap = way - (length * along + width * across) / way;		// off a corner
	}
	return std::max(0.0f, gap - to->getGeometryInfo().getBoundingCircleRadius());
}
} // namespace

void RA3AttachUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ParentStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_parentStatus) },
		{ "AttachedStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_attachedStatus) },
		{ "AttachedConditions", parseConditions, nullptr, offsetof(RA3AttachUpdateModuleData, m_attachedConditions) },
		{ "ForbiddenParentStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_forbiddenParentStatus) },
		{ "IgnoreForbiddenParentStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_ignoreForbiddenParentStatus) },
		{ "Flags", parseFlags, nullptr, offsetof(RA3AttachUpdateModuleData, m_flags) },
		{ "AttachFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3AttachUpdateModuleData, m_attachFX) },
		{ "DetachFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3AttachUpdateModuleData, m_detachFX) },
		{ "ParentStatusAttached", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_parentStatusAttached) },
		{ "ParentStatusToPrefer", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_parentStatusToPrefer) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3AttachUpdateModuleData, m_filter) },
		{ "Range", INI::parseReal, nullptr, offsetof(RA3AttachUpdateModuleData, m_range) },
		{ "CloseEnoughRange", INI::parseReal, nullptr, offsetof(RA3AttachUpdateModuleData, m_closeEnoughRange) },
		{ "InitialAttachDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AttachUpdateModuleData, m_initialAttachDelay) },
		{ "IdleScanDelay", parseIdleScanDelay, nullptr, offsetof(RA3AttachUpdateModuleData, m_idleScanDelay) },
		{ "SpecialWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3AttachUpdateModuleData, m_specialWeapon) },
		{ "FireConditionsOnParent", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_fireConditionsOnParent) },
		{ "PreventEnteringStatusOnParent", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_preventEnteringStatusOnParent) },
		{ "AllowTriggerOnAllies", INI::parseBool, nullptr, offsetof(RA3AttachUpdateModuleData, m_allowTriggerOnAllies) },
		{ "RA3LeechModifier", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3LeechModifiers) },	// (E154, B1)
		{ "RA3Flags", parseRA3Flags, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3Flags) },	// CustomSageEngine (rules 4, E214 12-08, 9-2a)
		{ "RA3NotLeechDamage", INI::parseDamageTypeFlags, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3NotLeechDamage) },
		{ "RA3NotLeechDeath", INI::parseDeathTypeFlags, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3NotLeechDeath) },
		{ "RA3ParentStatusToCopy", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentStatusToCopy) },
		{ "RA3ParentDeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3AttachUpdateModuleData, m_ra3ParentDeath) },
		{ "RA3ForbiddenDeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3AttachUpdateModuleData, m_ra3ForbiddenDeath) },
		{ "RA3NoDieIfStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3NoDieIfStatus) },
		{ "RA3BounceFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3BounceFrames) },
		{ "RA3BounceAmount", INI::parseReal, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3BounceAmount) },
		{ "RA3SourceId", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3SourceId) },
		{ "RAUAttachBone", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_rauAttachBone) },
		{ "RA3ParentOwnerAttachEva", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentOwnerAttachEva) },
		{ "RA3ParentAllyAttachEva", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentAllyAttachEva) },
		{ "RA3ParentEnemyAttachEva", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentEnemyAttachEva) },
		{ "RA3ParentOwnerDiedEva", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentOwnerDiedEva) },
		{ "RA3ParentAllyDiedEva", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentAllyDiedEva) },
		{ "RA3ParentEnemyDiedEva", INI::parseAsciiString, nullptr, offsetof(RA3AttachUpdateModuleData, m_ra3ParentEnemyDiedEva) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate::RA3AttachUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_parent(INVALID_ID), m_lastHitMine(FALSE), m_goingTo(INVALID_ID), m_nextScan(0), m_triggered(FALSE), m_ra3HasOrder(FALSE),
	m_ra3ChoseFrame(0)
{
	m_ra3LastOrder.zero();
	// (one that finds its parents: it looks first InitialAttachDelay after it is made)
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	if (d->scans())
	{
		m_nextScan = TheGameLogic->getFrame() + d->m_initialAttachDelay;
		// (6F0700 E1) InitialAttachDelay after it is made, the next frame when there is none. CSE_RA3_ATTACH_FIRST_OLD=1: a frame later
		const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_FIRST_OLD");
		const Bool late = !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
		const UnsignedInt delay = d->m_initialAttachDelay;
		setWakeFrame(getObject(), UPDATE_SLEEP(late ? delay + 1 : delay > 0 ? delay : 1));
	}
	else
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate::~RA3AttachUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::letGoToFly()
{
	if ((getRA3AttachUpdateModuleData()->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH) != 0)
		forceDetach();
}

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own way, unless its switch is 1. Not Command & Conquer 3's nor Kane's Wrath's
static Bool attachAsOriginal( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (75AD30 -> 73B5E0, E1) its weapon's effect writes down whom it puts it on (+48), as an order to take one does. It stays there while it is on it, and
/// 6DE1B0 lets such a one through where it asks whether the target is inside something (7FDA30, 7FE650, 7AC770). Only an order to go takes it off (820CB0,
/// 776A20, 76F8F0). CSE_RA3_ATTACH_TOLD_KEPT_OLD=1: only an order writes it down
static Bool keepsWhomTold()
{
	return attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_TOLD_KEPT_OLD") );
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::forceDetach()
{
	if (m_parent != INVALID_ID)
		detach(TheGameLogic->findObjectByID(m_parent));
	if (keepsWhomTold())
		m_ra3Assigned = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::placedAtOnce(Object *obj)
{
	if (obj == nullptr || Sage::isUprisingData() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_PLACED_TELLS_OLD")))
		return;
	static const NameKeyType trailKey = NAMEKEY("RA3LineSegmentDamageUpdate");
	if (UpdateModule *trail = obj->findUpdateModule(trailKey))
		static_cast<RA3LineSegmentDamageUpdate *>(trail)->startTrack(*obj->getPosition());
	std::vector<Object *> attached;
	for (Object *other = TheGameLogic->getFirstObject(); other != nullptr; other = other->getNextObject())
		if (const RA3AttachUpdate *attach = of(other); attach != nullptr && other != obj && attach->getParentID() == obj->getID() && !other->isDestroyed())
			attached.push_back(other);
	for (Object *other : attached)
		of(other)->goWithParent(obj);
}

/// 76F8F0 (E1): there, turned as its parent, its order over (745940). One whose parent is out of the world goes out too as it updates
void RA3AttachUpdate::goWithParent(Object *parent)
{
	Object *obj = getObject();
	static const Int drone = RA3GameObjectTemplate::kindOfBit("DRONE");
	if (drone >= 0 && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(drone))
	{
		detach(parent);
		setWakeFrame(obj, ra3AfterDetach(4, FALSE));
		if (keepsWhomTold())
			m_ra3Assigned = INVALID_ID;
		return;
	}
	if (RA3WeaponStatuses::isOn(parent, "NOT_IN_WORLD"))
		return;
	Coord3D at;
	stickPlace(parent, at);
	obj->setOrientation(parent->getOrientation());
	RA3OpenContain::placeAt(obj, at);
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::stickPlace(const Object *parent, Coord3D &out) const
{
	ra3ComputeStickPos(getRA3AttachUpdateModuleData(), getObject(), parent, out);
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate *RA3AttachUpdate::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3AttachUpdate");
	if (UpdateModule *u = obj->findUpdateModule(key))
		return static_cast<RA3AttachUpdate *>(u);
	static const NameKeyType moneyKey = NAMEKEY("RA3MoneyGainAttachUpdate");
	if (UpdateModule *u = obj->findUpdateModule(moneyKey))
		return static_cast<RA3AttachUpdate *>(u);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3ToldToTake(const Object *obj, const Object *target)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSIGNED_INSIDE_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	const RA3AttachUpdate *attach = of(obj);
	return attach != nullptr && target != nullptr && attach->m_ra3Assigned == target->getID();
}

//-------------------------------------------------------------------------------------------------
RA3AttachUpdate *RA3AttachUpdate::ofId(const Object *obj, const AsciiString &sourceId)
{
	if (!obj)
		return nullptr;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIREON_VICTIM_OBJ_OLD");
	if (sourceId.isNotEmpty() && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1'))
	{
		for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		{
			if (RA3AttachUpdate *au = dynamic_cast<RA3AttachUpdate *>(*m))
			{
				if (au->getRA3AttachUpdateModuleData()->m_ra3SourceId == sourceId)
					return au;
			}
		}
	}
	return of(obj);
}

//-------------------------------------------------------------------------------------------------
/// (73B690, 76F780, E1) what is on its host has what its data says and no more: it stays selected, A86A00 (who can be selected) asks for neither ENCLOSED nor
/// UNATTACKABLE nor HIDDEN, and the box (AC3290 -> AB90A0) goes by its place alone. A click meets a model's boxes (5E5E60 -> 9AE2C0), and the model of
/// HIDDEN has none: it takes the host. So the player tells it too (12-26). Who may not aim at it: UNATTACKABLE (7AC770, 7FE650). Its orders wait while it has
/// IGNORE_AI_COMMAND (787500, 6EFEA0). CSE_RA3_ATTACH_SELECTED_OLD=1: MASKED, UNSELECTABLE and NO_COLLISIONS as well, and nobody's selection has it any more
static Bool staysSelected()
{
	return attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_SELECTED_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** The statuses, conditions and the rest of being attached, on or off (on its parent too, while it lives) */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::setAttached( Object *parent, Bool on )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (parent)
	{
		for (const AsciiString &st : d->m_parentStatus)
		{
			setStatus(parent, st, on);
			if (!on && st.compareNoCase("IRRADIATED") == 0)
			{
				const char *tintOld = CSE_LOGIC_ENV("CSE_RA3_TINTOBJECTS_NUGGET_OLD");
				if (TheGlobalData && TheGlobalData->m_ra3Only && !(tintOld != nullptr && tintOld[0] == '1'))
					if (Drawable *pdraw = parent->getDrawable())
						RA3DrawableExtension::clearCustomTint(pdraw);
			}
		}
		for (const AsciiString &st : d->m_parentStatusAttached)
			setStatus(parent, st, on);
	}
	for (const AsciiString &st : d->m_attachedStatus)
		setStatus(obj, st, on);
	RA3WeaponStatuses::set(obj, "ATTACHED", on);
	// (inside it, or out of harm's way: not to be targeted, chosen nor bumped into)
	Bool untouchable = FALSE;
	for (const AsciiString &st : d->m_attachedStatus)
		if (st.compareNoCase("UNATTACKABLE") == 0 || st.compareNoCase("ENCLOSED") == 0)
			untouchable = TRUE;
	if (untouchable && !staysSelected())
		obj->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
	// 73B690 / 7A9BE0: the state ATTACHED itself, whatever the data adds to it (the burst drone's hold)
	if (RA3WeaponStatuses::setsReactionStates())
	{
		if (on)
			obj->setModelConditionState(MODELCONDITION_ATTACHED);
		else
			obj->clearModelConditionState(MODELCONDITION_ATTACHED);
	}
	if (d->m_attachedConditions.any())
	{
		if (on)
			obj->setModelConditionFlags(d->m_attachedConditions);
		else
			obj->clearModelConditionFlags(d->m_attachedConditions);
	}
	if (d->m_hidden)
	{
		if (on && !staysSelected())
			TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);
		const Bool keepHiddenModelVisible = ra3AttachSparkEvaOn() && d->m_attachedConditions.test(MODELCONDITION_HIDDEN);
		if (!keepHiddenModelVisible)
			if (Drawable *draw = obj->getDrawable())
				draw->setDrawableHidden(on);
	}
}

//-------------------------------------------------------------------------------------------------
/// (6F0AA0, E2: 6F0AC2) a status that lets it stay is its own, not the parent's. CSE_RA3_ATTACH_IGNORE_OWN_OLD=1: the parent's, as before
Bool RA3AttachUpdate::parentHasForbiddenStatus( const Object *parent ) const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	const Object *whose = attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_IGNORE_OWN_OLD") ) ? getObject() : parent;
	for (const AsciiString &st : d->m_ignoreForbiddenParentStatus)
		if (hasStatus(whose, st))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenParentStatus)
		if (hasStatus(parent, st))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Onto that parent (the Attach effect of one of its weapons) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::attachTo( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (!parent || parent == obj || parent->isEffectivelyDead() || obj->isEffectivelyDead() || m_parent != INVALID_ID)
		return FALSE;
	// (the parent it chose: marked by itself)
	const Bool chosen = parent->getID() == m_goingTo;
	if ((d->m_flags & RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT) && !chosen)
		for (const AsciiString &st : d->m_parentStatus)
			if (hasStatus(parent, st))
				return FALSE;
	if (parentHasForbiddenStatus(parent))
		return FALSE;
	m_goingTo = INVALID_ID;
	m_parent = parent->getID();
	if (!chosen && keepsWhomTold())
		m_ra3Assigned = m_parent;
	m_lastHitMine = FALSE;
	setAttached(parent, TRUE);
	// CustomSageEngine (rules 4, E214 12-08, 9-2a: R48B-2 3 / 7; 73B5E0 -> 7A9D30 at once -> 7980F0, then 73B7F0 -> 6F0860, E1) a parent it had not
	// chosen (the Attach effect's): chosen now -- the leech list, 198, the bounce's timer 0 (ATTACH_ABSORB / ATTACH_FLAGS2) -- and its first
	// bounce draw at once
	if (!chosen)
	{
		ra3Select(parent);
		ra3BounceStep(parent);
	}
	// (rules 4, M-36; R39B-20, E1: 73B7F0) without TELEPORT it flies onto its parent (ra3Follow), it is not put there
	if ((d->m_flags & RA3AttachUpdateModuleData::STICK_TO_PARENT) && !ra3GateOn())
	{
		Coord3D stickAt;
		ra3ComputeStickPos(d, obj, parent, stickAt);
		obj->setPosition(&stickAt);
	}
	if (d->m_attachFX)
		SageFXList::doFXObj(d->m_attachFX, obj);
	playAttachParentEva(parent, d->m_ra3ParentOwnerAttachEva, d->m_ra3ParentAllyAttachEva, d->m_ra3ParentEnemyAttachEva);
	// one that fights its parent from inside (the terror drone: its weapon once ATTACHED)
	// (rules 4, M-36; R39B-19 (5), E1 + E3: 7A9D30) a scanning one's attach gives no order (CSE_RA3_ATTACH_SCAN_OLD)
	if (AIUpdateInterface *ai = ra3ScanOn() || !ra3AttachOrders() ? nullptr : obj->getAI())
	{
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ATTACH, CMD_FROM_AI);
		if (obj->getWeaponInWeaponSlot(PRIMARY_WEAPON) && !(d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH))
			RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_ATTACH, parent, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3StartMoveOn()
{
	// (detach sends no order of its own then: this is asked from inside a state's enter)
	return RA3AIUpdateInterface::ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACHMOVE_OLD") ) && ra3AttachParity1B3On();
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3StartMove( Object *obj )
{
	RA3AttachUpdate *attach = of( obj );
	if (attach == nullptr || !attach->ra3HasParent() || !ra3StartMoveOn())
		return;
	const UnsignedInt until = TheGameLogic->getFrame() + (UnsignedInt)( (Real)LOGICFRAMES_PER_SECOND * 1.5f );	// (cut down: 22)
	const Bool letsGo = ( attach->getRA3AttachUpdateModuleData()->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH ) != 0;
	// (one that stays inside its parent has the status of ours for as long: setAttached)
	if (letsGo || !obj->testStatus( OBJECT_STATUS_NO_COLLISIONS ))
		RA3ObjectExtension::setNoCollisionsUntil( obj, until );
	if (!letsGo || attach->m_parent == INVALID_ID)
		return;
	Object *parent = TheGameLogic->findObjectByID( attach->m_parent );
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		ai->ra3IgnoreToo( attach->m_parent );
	if (parent != nullptr)
		RA3ObjectExtension::setNoCollisionsUntil( parent, until );
	attach->detach( parent );	// (7A9BE0 with 4)
	attach->setWakeFrame( obj, attach->ra3AfterDetach( 4 ) );
	if (keepsWhomTold())
		attach->m_ra3Assigned = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** Off its parent (still there, or gone): next to where it is */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::detach( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	// (7A9BE0 -> 722760, E1) none of the modifiers it had of its parent stays. CSE_RA3_ATTACH_LEECH_KEPT_OLD=1: they do, as before
	const char *kept = CSE_LOGIC_ENV("CSE_RA3_ATTACH_LEECH_KEPT_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(kept != nullptr && kept[0] == '1'))
		if (SageAttributeModifierPool *mine = SageAttributeModifierPool::of(obj))
			for (const AsciiString &name : d->m_ra3LeechModifiers)
				if (mine->hasModifier(name))
					mine->remove(name);
	ra3Unregister(parent);	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 7A9BE0 -> 76F780, E1) off its parent's leech list
	setAttached(parent && !parent->isDestroyed() ? parent : nullptr, FALSE);
	m_parent = INVALID_ID;
	// (rules 4, M-36; R39B-19 (6), E1 + E3: 7A9BE0; t22b-1 983 climbs from the next frame) one that flew onto its parent
	// stays where it is, its locomotor's height its template's again (CSE_RA3_ATTACH_MOVEGATE_OLD)
	m_ra3HasOrder = FALSE;
	if (ra3GateOn())
		ra3HeightBack();
	if (parent && !ra3GateOn())
	{
		// (beside it, not inside)
		Coord3D pos = *parent->getPosition();
		const Real out = parent->getGeometryInfo().getBoundingCircleRadius() + obj->getGeometryInfo().getBoundingCircleRadius();
		const Coord3D *dir = parent->getUnitDirectionVector2D();
		pos.x -= dir->x * out;
		pos.y -= dir->y * out;
		obj->setPosition(&pos);
	}
	if (d->m_detachFX)
		SageFXList::doFXObj(d->m_detachFX, obj);
	// (rules 4, S-B3 B3-1 / B3-3; r35 R35-05, E1 + E2: 7A9BE0 -> 71BB40 cmd 0x59, +88 = 0, source 2) 7A9BE0 sends aiIdle only
	// when +78 (m_ra3ParentAirborne) is set and the template has KindOf 275 ATTACH_ATTACK (+224 & 0x80000), else resets locomotor
	// preferred height only (Phase 1B-3: CSE_RA3_ATTACH_PARITY_1B3_OLD; =1: always idles, as before)
	Bool doIdle = TRUE;
	if (ra3AttachParity1B3On())
	{
		const Int attachAttack = RA3GameObjectTemplate::kindOfBit("ATTACH_ATTACK");
		doIdle = m_ra3ParentAirborne && attachAttack >= 0 && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(attachAttack);
		if (!doIdle)
			ra3HeightBack();
	}
	m_ra3ParentAirborne = FALSE;
	if (doIdle)
	{
		const Bool ra3Entry = RA3AIUpdateInterface::ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_ATTACH_OLD" );
		RA3AIUpdateInterface::Ra3DupOrderScope ra3Scope( ra3Entry );
		RA3AIUpdateInterface::Ra3DupDetachScope ra3As( ra3Entry );
		if (AIUpdateInterface *ai = obj->getAI())
			if (!obj->isEffectivelyDead())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ATTACH, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
/// (73B5E0 -> 7A9D30: 7980F0, 73B730, 73B690, 73B7F0; E1) one that does not look for its parents itself, but was told whom to take, is on it in the same
/// update. CSE_RA3_ATTACH_TOLD_TAKES_OLD=1: it only notes where it is going, and stays where it is
static Bool takesWhenTold()
{
	return attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_TOLD_TAKES_OLD") );
}

void RA3AttachUpdate::takeWhomTold()
{
	Object *target = TheGameLogic->findObjectByID(m_goingTo);
	if (attachTo(target))
		return;
	ra3LetGo(target);
	m_ra3Assigned = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/// (C282E8 and those of the modules made from it, slot 8: 702AC0 = 4, E2) it holds on, and lets go, while its object is under EMP. CSE_RA3_ATTACH_EMP_OLD=1: not
DisabledMaskType RA3AttachUpdate::getDisabledTypesToProcess() const
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ATTACH_EMP_OLD")) ? MAKE_DISABLED_MASK(DISABLED_EMP) : DISABLEDMASK_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::update()
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	// CustomSageEngine (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 2; 73B5E0's setWakeTick(next frame), E1) its pick run at once this frame by
	// ra3AssignAtOnce (the Repair Vehicle button): no update again this frame, the next frame's goes on (its follow)
	if (m_ra3PickedAtOnce == TheGameLogic->getFrame() + 1)
		return UPDATE_SLEEP_NONE;
	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 6; 7A9D30's start, E1) a death held off by NoDieIfStatusActive: once those are
	// gone, kill(NORMAL)
	if (m_ra3DieLater)
		return ra3DieLaterStep();
	// CustomSageEngine (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 3; 7980F0, E1) told to take one at this update's start (+0x30): see below
	const Bool ra3WasAssigned = m_ra3Assigned != INVALID_ID;
	// (R48B-1 3 / 4; 7A9D30 -> 7980F0 first, E1) a parent it was told to take (ra3Assign: TRANSFER_ON_REPLACE_SELF): 797AF0's assigned way
	if (m_ra3Assigned != INVALID_ID)
		ra3PickAssigned();
	if (m_parent == INVALID_ID && m_goingTo != INVALID_ID && !d->scans() && takesWhenTold())
		takeWhomTold();
	if (m_parent == INVALID_ID)
	{
		// CustomSageEngine (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 3 / B-ASL-2; 7980F0 -> 797AF0, E1) told to take one at this update's start:
		// 797AF0 took its assigned way only, no look of its own this time (none taken: kept, as one its Filter turns down -- the original's
		// B-ASL-2: no look while that one is there --, or forgotten: it looks at its next update), IdleScanDelay on (7A9D30's end,
		// E1). CSE_RA3_ASSIGN_SLAVES_OLD=1: as 9-2a's (it looks at once)
		if (ra3WasAssigned && m_goingTo == INVALID_ID && ra3ScanOn() && RA3AssignSlavesPower::ra3On())
			return UPDATE_SLEEP(d->m_ra3IdleScanFrames > 0 ? d->m_ra3IdleScanFrames : 1);
		if (ra3ScanOn())	// (rules 4, M-36: the original's scan and approach; CSE_RA3_ATTACH_SCAN_OLD=1: as before)
			return ra3Scan();
		return d->scans() ? scan() : afterDetach();
	}
	Object *parent = TheGameLogic->findObjectByID(m_parent);
	if (obj->isEffectivelyDead())
	{
		detach(parent);
		return UPDATE_SLEEP_FOREVER;
	}
	if (!parent || parent->isEffectivelyDead())
	{
		onParentDiedPayout(parent);
		// of its doing: it lets go; else (DIE_WHEN_PARENT_DIES_FROM_NOT_ME) it dies with it
		// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 6; 73BC40 reason 0, E1) DIE_WHEN_DETACH_ALWAYS, or DIE_WHEN_PARENT_DIES_FROM_NOT_ME
		// by its last hit's death (ParentDeathTypeToListenFor), not by whose hit it was
		if (ra3Flags2On())
		{
			if (parent)
				playAttachParentEva(parent, d->m_ra3ParentOwnerDiedEva, d->m_ra3ParentAllyDiedEva, d->m_ra3ParentEnemyDiedEva);
			return ra3ParentGone(parent);
		}
		if (parent)
			playAttachParentEva(parent, d->m_ra3ParentOwnerDiedEva, d->m_ra3ParentAllyDiedEva, d->m_ra3ParentEnemyDiedEva);
		Bool mine = m_lastHitMine;
		if (parent && parent->getBodyModule())
			if (const DamageInfo *di = parent->getBodyModule()->getLastDamageInfo())
				mine = di->in.m_sourceID == obj->getID();
		detach(parent);
		if (!mine && (d->m_flags & RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME))
		{
			obj->kill();
			return UPDATE_SLEEP_FOREVER;
		}
		return afterDetach();
	}
	// (multi-game 1.3.17c2) a booby trap: off when someone would get past it, or its parent has what sets it off
	m_ra3ParentAirborne = parent->testStatus(OBJECT_STATUS_AIRBORNE_TARGET) || RA3WeaponStatuses::isOn(parent, "AIRBORNE_TARGET");
	if (d->m_specialWeapon && (m_triggered || setOffBy(parent)))
	{
		goOff(parent);
		return UPDATE_SLEEP_FOREVER;
	}
	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 6; 7A9BE0 / 73BC40 reason 5, E1) its death ForbiddenParentStatusDieDeathType,
	// unless NoDieIfStatusActive holds it off
	if (ra3Flags2On() && (d->m_flags & RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS) && parentHasForbiddenStatus(parent))
	{
		detach(parent);
		return ra3AfterDetach(5);
	}
	if ((d->m_flags & RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS) && parentHasForbiddenStatus(parent))
	{
		detach(parent);
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	AIUpdateInterface *ai = obj->getAI();
	const Bool inTurn = ra3AttachChecksOn();
	if (inTurn)
	{
		// (7A9D30, 6F0AA0, 73BC40 E1) the parent's modifiers first, then: out of the master's range 3, inside something 0, forbidden 5
		ra3Leech(parent);
		const Bool inside = (d->m_flags & RA3AttachUpdateModuleData::UNCONTAINED_ONLY) && parent->isContained();
		const Int why = ra3OutOfSlaveRange(parent) ? 3 : inside ? 0 : parentHasForbiddenStatus(parent) ? 5 : -1;
		if (why >= 0)
		{
			const Bool listened = m_lastHitMine;
			detach(parent);
			return ra3AfterDetach(why, listened);
		}
	}
	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 6 / 8; 7A9D30 / 73BC40, E1) unmanned (+620 & 0x20) and idle: reason 5 (dies with
	// DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS, the terror drone in an emptied vehicle); a move order: 4 (DIE_WHEN_DETACH_ALWAYS only)
	if (ra3Flags2On())
	{
		const Bool unmanned = (d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED) && parent->isDisabledByType(DISABLED_UNMANNED);
		const Bool moved = (d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH) && ai && ai->isMoving() && !ra3StartMoveOn();	// (7A9D30 has none of this, E1)
		const Bool idle = (d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_IDLE) && ai && ai->isIdle();
		if (unmanned || moved || idle)
		{
			detach(parent);
			return ra3AfterDetach(unmanned ? 5 : moved ? 4 : 5);
		}
	}
	if (((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED) && parent->isDisabledByType(DISABLED_UNMANNED)) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH) && ai && ai->isMoving() && !ra3StartMoveOn()) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_IDLE) && ai && ai->isIdle()))
	{
		detach(parent);
		return afterDetach();
	}
	// (R6.6 (3)) healed; out of its master's reach (but not before it is healed, with PARENT_MUST_BE_FULL_HEALTH_TO_DETACH)
	// CustomSageEngine (rules 4, M-36; R39B-19 (5), E1 + E3: 7A9D30) a scanning one with its parent, the original's checks: out of its
	// master's Range (3D, less the parent's radius; whatever its health: t22b-3 1010 off the Vindicator at 226.2), inside
	// something (UNCONTAINED_ONLY), a ForbiddenParentStatus: let go; healed after its follow (below). CSE_RA3_ATTACH_SCAN_OLD=1:
	// as before
	if (!inTurn && ra3ScanOn() && (ra3OutOfSlaveRange(parent) || parentHasForbiddenStatus(parent) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::UNCONTAINED_ONLY) && parent->isContained())))
	{
		detach(parent);
		return ra3AfterDetach(3);	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: 73BC40; CSE_RA3_ATTACH_CHECKS_OLD=1 alone comes here)
	}
	if ((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_HEALED) && healed(parent) && !ra3ScanOn())
	{
		detach(parent);
		return ra3AfterDetach(1);	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: 73BC40 reason 1, healed)
	}
	if ((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE) && !ra3ScanOn())
	{
		const Object *center = scanCenter();
		if (center != obj && distance2D(parent, center) > d->m_range + parent->getGeometryInfo().getBoundingCircleRadius() &&
		    (!(d->m_flags & RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH) || healed(parent)))
		{
			detach(parent);
			return ra3AfterDetach(3);	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: 73BC40)
		}
	}
	if (!inTurn)
		ra3Leech(parent);	// (rules 4, E154 12-05, the package 10 B1: AM-13; 7227A0 from 7A9D30, each update with its parent)
	if (parent->getBodyModule())
		if (const DamageInfo *di = parent->getBodyModule()->getLastDamageInfo())
			m_lastHitMine = di->in.m_sourceID == obj->getID();
	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2) m_lastHitMine then says whether the parent's last hit's death is its
	// ParentDeathTypeToListenFor (for a parent gone before its next look); the defect (7B7CA0)
	if (ra3Flags2On())
		ra3EachUpdate(parent);
	// (rules 4, M-36; R39B-20 / R39B-36, E1 + E3: 73B7F0) without TELEPORT it keeps on its parent by its own flight
	// (ra3Follow), it is not put there each frame (CSE_RA3_ATTACH_MOVEGATE_OLD)
	if (ra3GateOn())
		ra3Follow(parent);
	else if (d->m_flags & RA3AttachUpdateModuleData::STICK_TO_PARENT)
	{
		// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 7; 73B7F0, E1) the bounce, ParentStatusToCopy, then put on it when it moved
		// and (TELEPORT_AND_ALIGN_WITH_PARENT only) its facing
		if (ra3Flags2On())
			ra3Stick(parent);
		else
		{
			Coord3D stickAt;
			ra3ComputeStickPos(d, obj, parent, stickAt);
			obj->setPosition(&stickAt);
			obj->setOrientation(parent->getOrientation());
		}
	}
	// (the terror drone keeps at its parent by the attack it came with; 7A9D30, 73B7F0 and 7980F0 give no attack, E1). CSE_RA3_ATTACH_ATTACK_OLD=1: told to
	// attack it when it stands idle
	const char *attackOld = CSE_LOGIC_ENV("CSE_RA3_ATTACH_ATTACK_OLD");
	if ((!Sage::isRedAlert3Family() || (attackOld != nullptr && attackOld[0] == '1')) && ai && ai->isIdle() && obj->getWeaponInWeaponSlot(PRIMARY_WEAPON) &&
	    !(d->m_flags & RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH))
		RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_ATTACH, parent, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	// (rules 4, M-36; R39B-35, E3: t22b-1 983 lets go of 987 in the frame its last pulse made it whole) healed
	if (ra3ScanOn() && ra3HealedDetach(parent))
	{
		detach(parent);
		return ra3AfterDetach(1);	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: 73BC40 reason 1, healed)
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (R6.6 (3)) After it let go: looking again (one that finds its parents), or nothing more */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::afterDetach()
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	if (!(d->m_flags & RA3AttachUpdateModuleData::SCAN_FOR_NEW_PARENT_WHEN_DETACHED))
	{
		// (7A9D30's end, 7980F0, E1) as long as one is written down it is asked for again each IdleScanDelay: gone, dead or forbidden, it is forgotten
		return m_ra3Assigned != INVALID_ID && keepsWhomTold() ? UPDATE_SLEEP(d->m_ra3IdleScanFrames) : UPDATE_SLEEP_FOREVER;
	}
	// (rules 4, M-36; R39B-35, E3: t22b-1 983's next look 5 frames after) IdleScanDelay cut down (CSE_RA3_ATTACH_SCAN_OLD)
	const UnsignedInt delay = ra3ScanOn() ? d->m_ra3IdleScanFrames : d->m_idleScanDelay;
	m_nextScan = TheGameLogic->getFrame() + delay;
	return UPDATE_SLEEP(delay);
}

//-------------------------------------------------------------------------------------------------
/// (7A9D30: 7A9EDB to 7A9EFB, 73BBC0; E2) let go for its master's range, or as the one it was going to died, it looks again in the next frame, not after
/// IdleScanDelay. CSE_RA3_ATTACH_LOOK_SOON_OLD=1: after IdleScanDelay
static Bool looksSoon()
{
	return attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_LOOK_SOON_OLD") );
}

UpdateSleepTime RA3AttachUpdate::lookNext()
{
	m_nextScan = TheGameLogic->getFrame() + 1;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (R6.6 (3)) Where it looks from: its master (a slave: the factory its repair drones serve), or itself */
//-------------------------------------------------------------------------------------------------
const Object *RA3AttachUpdate::scanCenter() const
{
	if (const RA3SlavedUpdate *slaved = RA3SlavedUpdate::of(getObject()))
		if (const Object *master = TheGameLogic->findObjectByID(slaved->getSlaverID()))
			if (!master->isEffectivelyDead())
				return master;
	return getObject();
}

//-------------------------------------------------------------------------------------------------
/** (R6.6 (3)) Whether it would attach to that object (mine: the one it chose, its own mark not counting) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::wanted( const Object *target, const Object *center, Bool mine, Bool ra3 ) const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	const Object *obj = getObject();
	if (target == nullptr || target == obj || target == center || target->isEffectivelyDead() ||
	    target->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return FALSE;
	if (d->m_filter.isSet() && !d->m_filter.matches(target, obj))
		return FALSE;
	if ((d->m_flags & RA3AttachUpdateModuleData::UNCONTAINED_ONLY) && target->isContained())
		return FALSE;
	if (parentHasForbiddenStatus(target))
		return FALSE;
	if ((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_HEALED) && healed(target))
		return FALSE;
	if (!mine && (d->m_flags & RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT))
		for (const AsciiString &st : d->m_parentStatus)
			if (hasStatus(target, st))
				return FALSE;
	// (rules 4, M-36; R39B-19 (2), E3: t22b-1 987 marked at 193.6 from the factory, not by the looks at about 212.6 / 208.8)
	// the original's scan (ra3): Range from its master's centre in XY, no edge
	const Bool rauTeleportExtents = (d->m_flags & RA3AttachUpdateModuleData::TELEPORT) != 0 &&
		!(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD") && CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD")[0] == '1') &&
		Sage::currentGame() == Sage::Game::Uprising;
	const Real edge = (!ra3 && ((d->m_flags & RA3AttachUpdateModuleData::USE_GEOMETRY) || rauTeleportExtents))
		? target->getGeometryInfo().getBoundingCircleRadius() : 0.0f;
	return d->m_range <= 0 || distance2D(target, center) <= d->m_range + edge;
}

//-------------------------------------------------------------------------------------------------
/** (R6.6 (3)) Its mark on the parent it chose (ParentStatus), on or off */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::claim( Object *target, Bool on )
{
	if (target)
		for (const AsciiString &st : getRA3AttachUpdateModuleData()->m_parentStatus)
			setStatus(target, st, on);
	// (7A9BE0 E1) given up before it got there: no longer ATTACHED (ra3Select)
	if (!on && m_parent == INVALID_ID && ra3AttachedWhenChosen() && !getObject()->isDestroyed())
		RA3WeaponStatuses::set(getObject(), "ATTACHED", FALSE);
}

//-------------------------------------------------------------------------------------------------
/** (R6.6 (3)) Without a parent: on its way to the one it chose (attaching once close enough), or looking for one */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::scan()
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		claim(TheGameLogic->findObjectByID(m_goingTo), FALSE);
		m_goingTo = INVALID_ID;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Object *center = scanCenter();
	AIUpdateInterface *ai = obj->getAI();
	const UnsignedInt STEP = 3;
	if (m_goingTo != INVALID_ID)
	{
		Object *target = TheGameLogic->findObjectByID(m_goingTo);
		if (!wanted(target, center, TRUE))
		{
			claim(target, FALSE);
			m_goingTo = INVALID_ID;
		}
		else
		{
			const Bool rauTeleportExtents = (d->m_flags & RA3AttachUpdateModuleData::TELEPORT) != 0 &&
				!(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
				!(CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD") && CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD")[0] == '1') &&
				Sage::currentGame() == Sage::Game::Uprising;
			const Real edge = ((d->m_flags & RA3AttachUpdateModuleData::USE_GEOMETRY) || rauTeleportExtents)
				? target->getGeometryInfo().getBoundingCircleRadius() : 0.0f;
			if (distance2D(obj, target) - edge <= d->m_closeEnoughRange)
			{
				if (attachTo(target))
					return UPDATE_SLEEP_NONE;
				claim(target, FALSE);
				m_goingTo = INVALID_ID;
			}
			else
			{
				// (after it as it moves)
				// (rules 4, S-B3 B3-1; r35 R35-05 / drone35.c 147-160, E1: 73B7F0 -> 54B0A0 cmd 5, then 571D90 cmd 0, source 2)
				// through 787500: its cmd 5 first (ra3DupNote5; E11's review B), so the move is never the same as the last one.
				// (Only CSE_RA3_ATTACH_SCAN_OLD=1 comes here: what looks for a parent in the data is the two repair drones.) The idle itself not sent; when ours sends it (idle, every half second) for the original's (its
				// landing point 20 or more away or its height off by more than 1, R39B-20: rules 4's ra3Follow, CSE_RA3_ATTACH_MOVEGATE_OLD)
				if (ra3GateOn())
				{
					ra3Follow(target);
					return UPDATE_SLEEP(STEP);
				}
				RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_ATTACH_OLD" ) );
				if (ra3Entry.m_on && ai && (ai->isIdle() || (now + obj->getID()) % (LOGICFRAMES_PER_SECOND / 2) == 0))
					RA3AIUpdateInterface::fromAI(ai)->ra3DupNote5();
				if (ai && (ai->isIdle() || (now + obj->getID()) % (LOGICFRAMES_PER_SECOND / 2) == 0))
					RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ATTACH, target->getPosition(), CMD_FROM_AI);
				return UPDATE_SLEEP(STEP);
			}
		}
	}
	if (now < m_nextScan)
		return UPDATE_SLEEP(m_nextScan - now);
	m_nextScan = now + std::max<UnsignedInt>(d->m_idleScanDelay, 1);
	// the best one within its range: one with a status it prefers, the most damaged, the nearest
	Object *best = nullptr;
	Bool bestPreferred = FALSE;
	Real bestRatio = 0, bestDist = 0;
	const Real reach = d->m_range > 0 ? d->m_range + 100.0f : 1000.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(center, reach, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (!wanted(o, center, FALSE))
			continue;
		Bool preferred = FALSE;
		for (const AsciiString &st : d->m_parentStatusToPrefer)
			if (hasStatus(o, st))
				preferred = TRUE;
		const Real ratio = healthRatio(o);
		const Real dist = distance2D(o, obj);
		if (best == nullptr || (preferred && !bestPreferred) ||
		    (preferred == bestPreferred && (ratio < bestRatio || (ratio == bestRatio && (dist < bestDist ||
		                                    (dist == bestDist && o->getID() < best->getID()))))))
		{
			best = o;
			bestPreferred = preferred;
			bestRatio = ratio;
			bestDist = dist;
		}
	}
	if (best == nullptr)
		return UPDATE_SLEEP(m_nextScan - now);
	m_goingTo = best->getID();
	claim(best, TRUE);
	if ((d->m_flags & RA3AttachUpdateModuleData::TELEPORT) != 0 &&
	    !(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
	    !(CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD") && CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD")[0] == '1') &&
	    Sage::currentGame() == Sage::Game::Uprising)
	{
		const Real edge = best->getGeometryInfo().getBoundingCircleRadius();
		if (distance2D(obj, best) - edge <= d->m_closeEnoughRange && attachTo(best))
			return UPDATE_SLEEP_NONE;
	}
	// (rules 4, S-B3 B3-1; r35 R35-05, E1: 73B7F0 -> cmd 5, then cmd 0) through 787500, its cmd 5 first (as above)
	// (rules 4, M-36) the gate's follow (CSE_RA3_ATTACH_MOVEGATE_OLD)
	if (ra3GateOn())
	{
		m_ra3HasOrder = FALSE;
		ra3Follow(best);
		return UPDATE_SLEEP(STEP);
	}
	RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_ATTACH_OLD" ) );
	if (ra3Entry.m_on && ai)
		RA3AIUpdateInterface::fromAI(ai)->ra3DupNote5();
	if (ai)
		RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ATTACH, best->getPosition(), CMD_FROM_AI);
	return UPDATE_SLEEP(STEP);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, M-36 / V-03; IDA round 39 B R39B-19 / R39B-33 / R39B-35, E1 + E3: 7A9D30 / 7980F0 / 797AF0 / 700610)
	* the original's scan and approach: one that looks for new parents (SCAN_FOR_NEW_PARENT_WHEN_DETACHED) without TELEPORT
	* (the repair drones), unless CSE_RA3_ATTACH_SCAN_OLD=1 */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3ScanOn() const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	return (d->m_flags & RA3AttachUpdateModuleData::SCAN_FOR_NEW_PARENT_WHEN_DETACHED) && !(d->m_flags & RA3AttachUpdateModuleData::TELEPORT) &&
	       RA3Pathfinder::ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_ATTACH_SCAN_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACH_SCAN_OLD")[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36; R39B-20 / R39B-36, E1 + E3: 73B7F0 / 70D990) a STICK_TO_PARENT one without TELEPORT flies after its
	* parent (ra3Follow) unless CSE_RA3_ATTACH_MOVEGATE_OLD=1 (put on it, as before; DEFERRED 264's name) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3GateOn() const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	return (d->m_flags & RA3AttachUpdateModuleData::STICK_TO_PARENT) && !(d->m_flags & RA3AttachUpdateModuleData::TELEPORT) &&
	       RA3Pathfinder::ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_ATTACH_MOVEGATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACH_MOVEGATE_OLD")[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E154 12-05, the package 10 B1: AM-13 / R43B-19; 7227A0, E1, called by 7A9D30 each update while its parent is there;
	* claude_docs/pkg10_1205.md) both with a modifier pool: each ModifierToLeechFromParent the parent has and it has not, added for good
	* (7181F0 with -1: our 0 frames); one it has and the parent has not, taken off (718300). "Has" is a record of that name (4D73A0 E1:
	* nothing else is asked); in 7A9D30 before the let-go checks (E1).
	* CSE_RA3_ATTACH_LEECHMOD_OLD=1 (or not rules 4): nothing, as before */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3Leech(Object *parent)
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	if (d->m_ra3LeechModifiers.empty() || parent == nullptr || !RA3Pathfinder::ra3Rules4Game() ||
		(CSE_LOGIC_ENV("CSE_RA3_ATTACH_LEECHMOD_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACH_LEECHMOD_OLD")[0] == '1'))
		return;
	SageAttributeModifierPool *mine = SageAttributeModifierPool::of(getObject());
	const SageAttributeModifierPool *theirs = SageAttributeModifierPool::of(parent);
	if (mine == nullptr || theirs == nullptr)
		return;
	for (const AsciiString &name : d->m_ra3LeechModifiers)
	{
		const Bool parentHas = theirs->hasModifier(name), has = mine->hasModifier(name);
		if (parentHas && !has)
			mine->add(name, 0);
		else if (!parentHas && has)
			mine->remove(name);
	}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36; 73B730) attached and within CloseEnoughRange of its parent: on the ground (7189B0 E1: gapOnGround).
	* CSE_RA3_ATTACH_PICK_OLD=1: their bounding spheres' distance in 3D */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3CloseToParent() const
{
	const Object *parent = m_parent != INVALID_ID ? TheGameLogic->findObjectByID(m_parent) : nullptr;
	if (parent == nullptr)
		return FALSE;
	const Real close = getRA3AttachUpdateModuleData()->m_closeEnoughRange;
	if (ra3AttachPickOn())
		return gapOnGround(getObject(), parent) < close;	// (73B730 -> 7189B0 E1)
	return ThePartitionManager->getDistanceSquared(getObject(), parent, FROM_BOUNDINGSPHERE_3D, nullptr) < close * close;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36; R39B-19 (5), E1 + E3: t22b-3's airfield drone off the Vindicator at z 375 at 226.2 / 226.2 / 227.4,
	* not at 224.5) DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE: its master to the parent in 3D, less the parent's radius, more than
	* Range, whatever the parent's health */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3OutOfSlaveRange( const Object *target ) const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	if (!(d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE))
		return FALSE;
	const Object *center = scanCenter();
	if (center == getObject())
		return FALSE;
	const Coord3D *a = center->getPosition(), *b = target->getPosition();
	const Real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
	return sqrtf(dx * dx + dy * dy + dz * dz) - target->getGeometryInfo().getBoundingCircleRadius() > d->m_range;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36; R39B-19 (5), E1: 6F0910) DETACH_WHEN_PARENT_HEALED: with PARENT_MUST_BE_FULL_HEALTH_TO_DETACH when the
	* parent is whole, else when it was hurt after it was chosen */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3HealedDetach( const Object *target ) const
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	if (!(d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_HEALED))
		return FALSE;
	if (d->m_flags & RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH)
		return healed(target);
	const BodyModuleInterface *body = target->getBodyModule();
	const UnsignedInt *hurt = body ? body->getLastDamageTimestamp() : nullptr;
	return hurt != nullptr && *hurt > m_ra3ChoseFrame;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36; R39B-19 (6), E1: 7A9BE0) its locomotor's height its template's again */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3HeightBack()
{
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(getObject()))
		if (RA3Locomotor *loco = ai->getRA3CurLocomotor())
			loco->restorePreferredHeightFromTemplate();
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36; R39B-20 / R39B-36, E1 + E3: 73B7F0) after its parent: to its position (USE_GEOMETRY: over its geometry's
	* top; t22b: z + 17 over the Guardian tank); unless it is there, when that is 20 or more (XY) from where its last follow
	* order sent it (none: its AI's goal) or its own height more than 1 off, its locomotor's height over the surface set to it,
	* then a cmd 5 and a cmd 0 (source 2) there (the cmd 0 takes the cmd 5's place at once: it is only noted, ra3DupNote5). t22b-1 983: each
	* frame while it comes down (3 a frame); t22b-3 983: again each time 21.3 from the last as 988 drives on. Not parsed by
	* ours: USE_PARENT_POSITION_ELEVATION, ParentStatusToCopy (none of Red Alert 3's repair drones has them) */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3Follow( Object *target )
{
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || target == nullptr)
		return;
	Coord3D at = *target->getPosition();
	if (getRA3AttachUpdateModuleData()->m_flags & RA3AttachUpdateModuleData::USE_GEOMETRY)
		at.z += target->getGeometryInfo().getMaxHeightAbovePosition();
	const Coord3D *me = obj->getPosition();
	if (at.x == me->x && at.y == me->y && at.z == me->z)
		return;
	Coord3D last = *me;
	if (m_ra3HasOrder)
		last = m_ra3LastOrder;
	else if (const Coord3D *goal = SageStateKernel::point( *ai->getRootStateMachine() ))
		last = *goal;
	const Real dx = last.x - at.x, dy = last.y - at.y;
	if (dx * dx + dy * dy < 400.0f && fabs(me->z - at.z) <= 1.0f)
		return;
	if (RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor())
	{
		Real ground = 0.0f, water = 0.0f;
		const Real surface = TheTerrainLogic->isUnderwater(at.x, at.y, &water, &ground) ? water : ground;
		loco->setPreferredHeight(at.z - surface);
	}
	RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_ATTACH_OLD" ) );
	if (ra3Entry.m_on)
		RA3AIUpdateInterface::fromAI(ai)->ra3DupNote5();
	RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ATTACH, &at, CMD_FROM_AI);
	m_ra3LastOrder = at;
	m_ra3HasOrder = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36) the approach given up (7A9BE0 as the detach's, no order: the original's 0x59 only with +0x4E and the
	* template's 0x80000; its height back): the next look IdleScanDelay (cut down) after */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::ra3LetGo( Object *target )
{
	claim(target, FALSE);
	ra3Unregister(target);	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 7A9BE0 -> 76F780, E1)
	m_goingTo = INVALID_ID;
	m_ra3HasOrder = FALSE;
	if (ra3GateOn())
		ra3HeightBack();
	const UnsignedInt delay = getRA3AttachUpdateModuleData()->m_ra3IdleScanFrames;
	m_nextScan = TheGameLogic->getFrame() + delay;
	return UPDATE_SLEEP(delay);
}

/// CSE_RA3_ATTACH_SAME_FRAME_OLD=1: the frame it attaches ends there, and one whose parent has died waits IdleScanDelay
static Bool ra3AttachSameFrame()
{
	return attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_SAME_FRAME_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, M-36 / V-03; IDA round 39 B R39B-19 / R39B-33 / R39B-35, E1 + E3) without a parent attached, the original's
	* way. None chosen: it looks every IdleScanDelay cut down (5 frames; t22b-1 983 f3160 / 3165, 982 f3161 / 3166; the first
	* InitialAttachDelay after it is made, as before), from its master's centre within Range in XY (wanted, ra3), for the best:
	* its own player's first, then one with a ParentStatusToPrefer, then (PARENT_MUST_BE_FULL_HEALTH_TO_DETACH) the most
	* damaged or the dearest, then one without a ParentStatus, then as they were found (Candidate); the one found is marked at once (ParentStatus; t22b-1 987 f3165), its status
	* 102 on (ra3HasParent), and the same update goes on. Chosen, each frame: gone, dead, out of its master's Range (3D, less
	* its radius), inside something (UNCONTAINED_ONLY), a ForbiddenParentStatus, idle with DETACH_WHEN_IDLE: given up;
	* within CloseEnoughRange (gapOnGround): attached (t22b-1 f3181); else after it
	* (ra3Follow; CSE_RA3_ATTACH_MOVEGATE_OLD=1: when idle and every half second, as before); healed: given up */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::ra3Scan()
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		claim(TheGameLogic->findObjectByID(m_goingTo), FALSE);
		m_goingTo = INVALID_ID;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Object *center = scanCenter();
	if (m_goingTo == INVALID_ID)
	{
		if (now < m_nextScan)
			return UPDATE_SLEEP(m_nextScan - now);
		m_nextScan = now + d->m_ra3IdleScanFrames;
		const Bool byHealth = (d->m_flags & RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH) != 0;
		const Bool usePurchasePrice = RA3ObjectExtension::purchasePriceOn();
		const Bool pickNew = ra3AttachPickOn();
		std::vector<Candidate> candidates;
		Object *best = nullptr;
		Bool bestOwn = FALSE, bestPreferred = FALSE, bestMarked = FALSE;
		Real bestRatio = 0, bestPrice = 0, bestDist = 0;
		const Real reach = d->m_range > 0 ? d->m_range + 100.0f : 1000.0f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(center, reach, FROM_CENTER_2D, nullptr);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (!wanted(o, center, FALSE, TRUE))
				continue;
			const Bool own = o->getControllingPlayer() == obj->getControllingPlayer();
			Bool preferred = FALSE, marked = FALSE;
			for (const AsciiString &st : d->m_parentStatusToPrefer)
				if (hasStatus(o, st))
					preferred = TRUE;
			for (const AsciiString &st : d->m_parentStatus)
				if (hasStatus(o, st))
					marked = TRUE;
			const Real ratio = byHealth ? healthRatio(o) : 0.0f;
			const Real price = usePurchasePrice ? RA3ObjectExtension::purchasePrice(o) : 0.0f;
			if (pickNew)
			{
				candidates.push_back({ o, own, preferred, marked, price, ratio });
				continue;
			}
			const Real dist = distance2D(o, obj);
			Bool better = TRUE;
			if (best == nullptr)
				better = TRUE;
			else if (own != bestOwn)
				better = own;
			else if (preferred != bestPreferred)
				better = preferred;
			else if (usePurchasePrice && marked != bestMarked)
				better = !marked;
			else if (usePurchasePrice && byHealth && price != bestPrice)
				better = price > bestPrice;
			else if (ratio != bestRatio)
				better = ratio < bestRatio;
			else if (marked != bestMarked)
				better = !marked;
			else if (dist != bestDist)
				better = dist < bestDist;
			else
				better = o->getID() < best->getID();
			if (better)
			{
				best = o;
				bestOwn = own;
				bestPreferred = preferred;
				bestMarked = marked;
				bestRatio = ratio;
				bestPrice = price;
				bestDist = dist;
			}
		}
		if (!candidates.empty())
		{
			// (797AF0 E1) sorted one by one as they were found; the first is taken
			for (size_t i = 1; i < candidates.size(); ++i)
				for (size_t k = i; k > 0 && candidates[k].goesBefore(candidates[k - 1], byHealth); --k)
					std::swap(candidates[k], candidates[k - 1]);
			best = candidates.front().object;
		}
		if (best == nullptr)
			return UPDATE_SLEEP(d->m_ra3IdleScanFrames);
		m_goingTo = best->getID();
		claim(best, TRUE);
		m_ra3HasOrder = FALSE;
		m_ra3ChoseFrame = now;
		ra3Select(best);	// CustomSageEngine (rules 4, E214 12-08, 9-2a: 7980F0, E1) the leech list, 198, the bounce's timer
	}
	Object *target = TheGameLogic->findObjectByID(m_goingTo);
	AIUpdateInterface *ai = obj->getAI();
	if (target != nullptr && ra3OutOfSlaveRange(target) && looksSoon())
	{
		ra3LetGo(target);
		return lookNext();
	}
	if (target == nullptr || target->isEffectivelyDead() || ra3OutOfSlaveRange(target) || parentHasForbiddenStatus(target) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::UNCONTAINED_ONLY) && target->isContained()) ||
	    ((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_IDLE) && ai && ai->isIdle()))
		return ra3LetGo(target);
	// (CSE_RA3_ATTACH_MOVEGATE_OLD=1: it keeps its height on the way, so the attach as before: XY less the parent's edge)
	const Real edge = (d->m_flags & RA3AttachUpdateModuleData::USE_GEOMETRY) ? target->getGeometryInfo().getBoundingCircleRadius() : 0.0f;
	const Bool within = ra3AttachPickOn() ? gapOnGround(obj, target) < d->m_closeEnoughRange : ra3GateOn() ?
		ThePartitionManager->getDistanceSquared(obj, target, FROM_BOUNDINGSPHERE_3D, nullptr) < d->m_closeEnoughRange * d->m_closeEnoughRange :
		distance2D(obj, target) - edge <= d->m_closeEnoughRange;
	if (within)
	{
		if (!attachTo(target))
			return ra3LetGo(target);
		if (ra3AttachSameFrame())		// (7A9D30, E1) the rest of its step, with its parent
		{
			if (ra3GateOn())
				ra3Follow(target);
			if (ra3HealedDetach(target))
			{
				detach(target);
				return ra3AfterDetach(1);
			}
		}
		return UPDATE_SLEEP_NONE;
	}
	if (ra3GateOn())
		ra3Follow(target);
	else if (ai)
	{
		RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_ATTACH_OLD" ) );
		if (ai->isIdle() || (now + obj->getID()) % (LOGICFRAMES_PER_SECOND / 2) == 0)
		{
			if (ra3Entry.m_on)
				RA3AIUpdateInterface::fromAI(ai)->ra3DupNote5();
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ATTACH, target->getPosition(), CMD_FROM_AI);
		}
	}
	if (ra3HealedDetach(target))
		return ra3LetGo(target);
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (multi-game 1.3.17c2) Whether that one (getting in, or whose the parent is) sets the trap off: not its player's allies,
	* unless AllowTriggerOnAllies */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::allows( const Object *who ) const
{
	return getRA3AttachUpdateModuleData()->m_allowTriggerOnAllies || who == nullptr || getObject()->getRelationship(who) != ALLIES;
}

//-------------------------------------------------------------------------------------------------
/** (multi-game 1.3.17c2) Whether its parent has one of the statuses that set it off (and is not its player's ally's) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::setOffBy( const Object *parent ) const
{
	for (const AsciiString &st : getRA3AttachUpdateModuleData()->m_fireConditionsOnParent)
		if (hasStatus(parent, st))
			return allows(parent);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (multi-game 1.3.17c2) A booby trap goes off: its weapon at its parent, then it is gone */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::goOff( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (logTraps())
		fprintf(stderr, "[cc3trap] frame %u %s %u goes off on %s %u (%s)\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (unsigned)obj->getID(), parent->getTemplate()->getName().str(), (unsigned)parent->getID(),
		        m_triggered ? "someone getting in" : "its status");
	TheWeaponStore->createAndFireTempWeapon(d->m_specialWeapon, obj, parent);
	for (const AsciiString &st : d->m_preventEnteringStatusOnParent)
		setStatus(parent, st, FALSE);
	m_triggered = FALSE;
	detach(parent);
	if (!obj->isEffectivelyDead())
		obj->kill();
}

//-------------------------------------------------------------------------------------------------
/** (multi-game 1.3.17c2) Whether a booby trap on the container keeps the rider out: one that does (PreventEnteringStatusOnParent),
	* attached to it, that the rider sets off, gives it that status and goes off */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::trapKeepsOut( Object *container, const Object *rider )
{
	if (container == nullptr || rider == nullptr || !container->testStatus(OBJECT_STATUS_BOOBY_TRAPPED))
		return FALSE;
	// (attached, it is where its parent is)
	const Real TRAP_REACH = 25.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(container,
		container->getGeometryInfo().getBoundingCircleRadius() + TRAP_REACH, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	Bool keepsOut = FALSE;
	for (Object *o = iter->first(); o; o = iter->next())
	{
		RA3AttachUpdate *trap = of(o);
		if (trap == nullptr || trap->m_parent != container->getID() || o->isEffectivelyDead())
			continue;
		const RA3AttachUpdateModuleData *d = trap->getRA3AttachUpdateModuleData();
		if (d->m_specialWeapon == nullptr || d->m_preventEnteringStatusOnParent.empty() || (!trap->m_triggered && !trap->allows(rider)))
			continue;
		if (!trap->m_triggered && logTraps())
			fprintf(stderr, "[cc3trap] frame %u %s %u keeps %s %u out of %s %u\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(),
			        (unsigned)o->getID(), rider->getTemplate()->getName().str(), (unsigned)rider->getID(),
			        container->getTemplate()->getName().str(), (unsigned)container->getID());
		for (const AsciiString &st : d->m_preventEnteringStatusOnParent)
			setStatus(container, st, TRUE);
		trap->m_triggered = TRUE;
		keepsOut = TRUE;
	}
	return keepsOut;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, the 12-07 order's 9-2a) the switches: ATTACH_ABSORB for the leech list, ATTACH_FLAGS2 for the other flags
	(that one only with RA3Flags given) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3AbsorbOn()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		   !(CSE_LOGIC_ENV("CSE_RA3_ATTACH_ABSORB_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACH_ABSORB_OLD")[0] == '1');
}

Bool RA3AttachUpdate::ra3Flags2On() const
{
	return getRA3AttachUpdateModuleData()->m_ra3HasFlags && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		   !(CSE_LOGIC_ENV("CSE_RA3_ATTACH_FLAGS2_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACH_FLAGS2_OLD")[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a: R48B-2 3 / 7; 7980F0, E1) the parent chosen: with LEECH_DAMAGE_FROM_PARENT on its leech list (765410:
	not itself, not twice; ATTACH_ABSORB), with ABSORB_ALL_DAMAGE too status 198 ABSORBED_DAMAGE on (never off: 7A9BE0 leaves it, as the
	original's); the bounce's timer 0 and the parent's team as of now (ATTACH_FLAGS2); the parent's SecondaryDamageTracker's +0x34
	is this drone (7981CB E2) */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3Select( Object *target )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (target == nullptr)
		return;
	if (ra3AttachedWhenChosen())
		RA3WeaponStatuses::set(obj, "ATTACHED", TRUE);		// (7980F0 E1: status 102 from the choice on, on the way too)
	if (d->ra3Bit(RA3AttachUpdateModuleData::RA3_LEECH_DAMAGE_FROM_PARENT) && ra3AbsorbOn())
	{
		RA3WeaponStatuses::ra3LeecherAdd(target, obj->getID());
		// CustomSageEngine (rules 4, E238 12-12, L5b COLD_LEECH: R50-21, 7981CB, E2) its tracker's +0x34: this drone, the last one (the cold's way)
		RA3SecondaryDamageTracker::ra3SetLeechDrone(target, obj->getID());
		if (d->ra3Bit(RA3AttachUpdateModuleData::RA3_ABSORB_ALL_DAMAGE))
			RA3WeaponStatuses::set(obj, "ABSORBED_DAMAGE", TRUE);
	}
	if (ra3Flags2On())
	{
		m_ra3BounceTimer = 0;
		m_ra3ParentTeam = target->getTeam() ? (UnsignedInt)target->getTeam()->getID() : 0;
	}
	if (ra3AttachLog())
		fprintf(stderr, "[ra3att2] frame %u %u %s chooses %u %s (flags %08x)%s%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (unsigned)target->getID(), target->getTemplate()->getName().str(), (unsigned)d->m_ra3Flags,
			d->ra3Bit(RA3AttachUpdateModuleData::RA3_LEECH_DAMAGE_FROM_PARENT) && ra3AbsorbOn() ? " leeches" : "",
			d->ra3Bit(RA3AttachUpdateModuleData::RA3_ABSORB_ALL_DAMAGE) && ra3AbsorbOn() ? " absorbs" : "");
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 7A9BE0 -> 76F780 -> 74DC80, E1) off that parent's leech list (none: nothing) */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3Unregister( Object *parent )
{
	if (parent && getRA3AttachUpdateModuleData()->ra3Bit(RA3AttachUpdateModuleData::RA3_LEECH_DAMAGE_FROM_PARENT))
		RA3WeaponStatuses::ra3LeecherRemove(parent, getObject()->getID());
	// CustomSageEngine (rules 4, E238 12-12, L5b COLD_LEECH: R50-21, 76F84E, E2) any LEECH drone leaving clears the parent's +0x34, whichever it held
	// (D-B2: the original's, kept)
	if (parent && getRA3AttachUpdateModuleData()->ra3Bit(RA3AttachUpdateModuleData::RA3_LEECH_DAMAGE_FROM_PARENT))
		RA3SecondaryDamageTracker::ra3SetLeechDrone(parent, INVALID_ID);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (Empire Playtest-2 E1, IDA 0x005389D0 -> 0x00538890 Object_scanFlag400000): scans parent's attached children for the first
	living child whose AttachUpdateModuleData Flags (+264) has bit 22 (0x400000 = ABSORB_ALL_DAMAGE, JapanPointDefenseDrone.xml) and
	returns child->getHealth() / child->getMaxHealth() when > 0. CSE_RA3_PDD_HEALTH_BAR_OLD=1: disabled. */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::activeAbsorbDroneRatioOf(const Object *obj, Real &outRatio)
{
	outRatio = 0.0f;
	const char *pddOld = CSE_LOGIC_ENV("CSE_RA3_PDD_HEALTH_BAR_OLD");
	if (!obj || obj->isEffectivelyDead() || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !RA3Pathfinder::ra3Rules4Game() || (pddOld != nullptr && pddOld[0] == '1'))
		return FALSE;
	const std::vector<ObjectID> *list = RA3WeaponStatuses::ra3Leechers(obj);
	if (!list || list->empty())
		return FALSE;
	for (ObjectID id : *list)
	{
		const Object *child = TheGameLogic ? TheGameLogic->findObjectByID(id) : nullptr;
		if (!child || child->isEffectivelyDead())
			continue;
		const RA3AttachUpdate *au = RA3AttachUpdate::of(child);
		if (!au || !au->getRA3AttachUpdateModuleData()->ra3Bit(RA3AttachUpdateModuleData::RA3_ABSORB_ALL_DAMAGE))
			continue;
		if (!au->ra3HasParent() || (au->getParentID() != obj->getID() && !au->isGoingTo()))
			continue;
		const BodyModuleInterface *body = child->getBodyModule();
		const Real maxH = body ? body->getMaxHealth() : 0.0f;
		const Real curH = body ? body->getHealth() : 0.0f;
		if (maxH > 0.0f && curH > 0.0f)
		{
			outRatio = curH / maxH;
			return TRUE;
		}
	}
	return FALSE;
}

/// CustomSageEngine (rules 4, E241 12-13, the third cycle's group 2 no. 15 LEECH_HEAL: R50-06 = R50B-5 / R50B-7; 7D2341-7D2347 skip type 6 only, E2)
/// CSE_RA3_LEECH_HEAL_OLD: a HEALING hit (a weapon's: the modules' healing never comes through attemptDamage, ours as the original's 745630)
/// goes through the leech list as any other, the drone's DamageTypesToNotLeech deciding (the point defence drone's CRUSH UNRESISTABLE:
/// taken whole, its parent healed nothing). No Red Alert 3 data reaches it. =1: the HEAD's (not leeched)
static Bool ra3LeechHealOn()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		   !(CSE_LOGIC_ENV("CSE_RA3_LEECH_HEAL_OLD") && CSE_LOGIC_ENV("CSE_RA3_LEECH_HEAL_OLD")[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: R48B-2 4; 7D2310 f 590-620 / 6F0B80 / 79EA10 / 78E360, E1): see the header. The hit is
	the victim's as it came (before its armor); a leecher not there skipped; one whose DamageTypesToNotLeech has the hit's type or whose
	DeathTypesToNotLeech its death skipped; one without 198 makes the hit delayed (+0x40 = 1.0 on the record: every one after it gets it
	delayed too), delivered at the frame after next (78E360 E1: its count goes 1, 0, -1; ours at its RA3WeaponStatuses update of frame f + 2); one with 198 gets it (at once unless delayed) and the victim nothing more (no shield, no armor, no hit). A HEALING hit is
	leeched too (7D2310 E1: only UNRESISTABLE is not); CSE_RA3_LEECH_HEAL_OLD=1: not. The absorber dying of it: the rest is not given
	back (the original's). (E260 12-14, the 51st round's: R51-64 = r51_result_E-cont2, 7D2341-7D2436: UNRESISTABLE (6) skipped, the two
	64-bit masks of DamageTypesToNotLeech / DeathTypesToNotLeech, and 6F0B80, E2: the filter E1 -> E2, as ours) */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3LeechDamage( Object *victim, DamageInfo *damageInfo )
{
	const std::vector<ObjectID> *list = RA3WeaponStatuses::ra3Leechers(victim);
	if (list == nullptr || list->empty() || damageInfo == nullptr || !ra3AbsorbOn())
		return FALSE;
	const DamageType type = damageInfo->in.m_damageType;
	// (E241 12-13, LEECH_HEAL: R50-06, E2) HEALING through the list too (=1: not, as before)
	if (type == DAMAGE_UNRESISTABLE || (type == DAMAGE_HEALING && !ra3LeechHealOn()))
		return FALSE;
	const std::vector<ObjectID> ids = *list;	// (what a hit does may change the lists)
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool delayed = FALSE;
	for (ObjectID id : ids)
	{
		Object *drone = TheGameLogic->findObjectByID(id);
		const RA3AttachUpdate *attach = drone ? of(drone) : nullptr;
		if (attach == nullptr)
			continue;
		const RA3AttachUpdateModuleData *d = attach->getRA3AttachUpdateModuleData();
		if (getDamageTypeFlag(d->m_ra3NotLeechDamage, type) || getDeathTypeFlag(d->m_ra3NotLeechDeath, damageInfo->in.m_deathType))
			continue;
		const Bool absorbs = RA3WeaponStatuses::isOn(drone, "ABSORBED_DAMAGE");
		if (!absorbs)
			delayed = TRUE;
		if (ra3AttachLog())
			fprintf(stderr, "[ra3leech] frame %u %u %s hit %.2f type %d death %d from %u -> %u %s %s %u\n", now, (unsigned)victim->getID(),
				victim->getTemplate()->getName().str(), damageInfo->in.m_amount, (int)type, (int)damageInfo->in.m_deathType,
				(unsigned)damageInfo->in.m_sourceID, (unsigned)drone->getID(), drone->getTemplate()->getName().str(),
				delayed ? "due" : "now", delayed ? now + 2 : now);
		if (delayed)
			RA3WeaponStatuses::ra3LeechQueue(drone, damageInfo->in, now + 2);
		else
		{
			DamageInfo copy;
			copy.in = damageInfo->in;
			drone->attemptDamage(&copy);
		}
		if (absorbs)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 6; 73BC40 / 7A9BE0, E1) whether it dies at this detach (reason 0 the parent gone
	or dead, 1 healed, 3 out of its master's range (0 inside something: 7A9D30 E1), 4 a move order, 5 a
	ForbiddenParentStatus / idle / unmanned): DIE_WHEN_DETACH_ALWAYS any; 0 with DIE_WHEN_PARENT_DIES_FROM_NOT_ME unless its last hit's death
	was ParentDeathTypeToListenFor (listened); 1 with DIE_WHEN_DETACH_FROM_PARENT_HEAL; 5 with DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS, its death
	ForbiddenParentStatusDieDeathType (the rest NORMAL); one of NoDieIfStatusActive on: held off (ra3DieLaterStep). Not dying: afterDetach.
	Without ATTACH_FLAGS2: afterDetach, as before */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::ra3AfterDetach( Int reason, Bool listened )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (!ra3Flags2On() || obj->isEffectivelyDead())
		return afterDetach();
	const Bool dies = d->ra3Bit(RA3AttachUpdateModuleData::RA3_DIE_WHEN_DETACH_ALWAYS) ||
		(reason == 0 && d->ra3Bit(RA3AttachUpdateModuleData::RA3_DIE_WHEN_PARENT_DIES_FROM_NOT_ME) && !listened) ||
		((reason == 1 || reason == 2) && d->ra3Bit(RA3AttachUpdateModuleData::RA3_DIE_WHEN_DETACH_FROM_PARENT_HEAL)) ||
		(reason == 5 && d->ra3Bit(RA3AttachUpdateModuleData::RA3_DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS));
	if (ra3AttachLog())
		fprintf(stderr, "[ra3att2] frame %u %u %s detached (reason %d%s): %s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (int)reason, listened ? ", the death listened for" : "",
			!dies ? "lives" : ra3NoDie() ? "dies later (NoDieIfStatusActive)" : "dies");
	if (!dies)
		return reason == 3 && ra3ScanOn() && looksSoon() ? lookNext() : afterDetach();
	if (ra3NoDie())
	{
		m_ra3DieLater = TRUE;
		return UPDATE_SLEEP_NONE;
	}
	obj->kill(DAMAGE_UNRESISTABLE, reason == 5 ? (DeathType)d->m_ra3ForbiddenDeath : DEATH_NORMAL);
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2) the parent gone or dead: its last hit's death (or, gone, as last seen: m_lastHitMine,
	ra3EachUpdate's) against ParentDeathTypeToListenFor; detached; reason 0 */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::ra3ParentGone( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	// (73BC40, E1) gone without a death: nobody to ask what hit it last, DIE_WHEN_PARENT_DIES_FROM_NOT_ME says nothing then.
	// CSE_RA3_ATTACH_GONE_OLD=1: as it was seen last
	Bool listened = m_lastHitMine || (parent == nullptr && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ATTACH_GONE_OLD")));
	if (parent && parent->getBodyModule())
		if (const DamageInfo *di = parent->getBodyModule()->getLastDamageInfo())
			listened = d->m_ra3ParentDeath >= 0 && (Int)di->in.m_deathType == d->m_ra3ParentDeath;
	detach(parent);
	return ra3AfterDetach(0, listened);
}

//-------------------------------------------------------------------------------------------------
/** (E214, ATTACH_FLAGS2) one of NoDieIfStatusActive on it */
//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3NoDie() const
{
	for (const AsciiString &st : getRA3AttachUpdateModuleData()->m_ra3NoDieIfStatus)
		if (hasStatus(getObject(), st))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 6; 7A9D30's start, E1) a death held off: each frame till none of
	NoDieIfStatusActive is on, then kill(NORMAL) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttachUpdate::ra3DieLaterStep()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		m_ra3DieLater = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	if (ra3NoDie())
		return UPDATE_SLEEP_NONE;
	m_ra3DieLater = FALSE;
	if (ra3AttachLog())
		fprintf(stderr, "[ra3att2] frame %u %u %s dies (held off till now)\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str());
	obj->kill();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 7; 6F0860 -> 51AEB0, E1 + E2) ADD_BOUNCE_TO_PARENT, once a frame (STICK_TO_PARENT's follow):
	its timer not 0: one less; 0: BounceTimeout's frames again, one logic draw Random(0, 2 pi) (600B10), and kick parent's drawable suspension
	pitch/roll angular rate (51AEB0: RA3DrawableExtension::applyBounce, Phase 1B-3 CSE_RA3_ATTACH_PARITY_1B3_OLD, 0-CRC). CSE_RA3_ATTACH_BOUNCE_OLD=1: no draw */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3BounceStep( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	if (!d->ra3Bit(RA3AttachUpdateModuleData::RA3_ADD_BOUNCE_TO_PARENT) || !(d->m_flags & RA3AttachUpdateModuleData::STICK_TO_PARENT) ||
		!ra3Flags2On() || (CSE_LOGIC_ENV("CSE_RA3_ATTACH_BOUNCE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACH_BOUNCE_OLD")[0] == '1'))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3BounceFrame == now + 1)
		return;
	m_ra3BounceFrame = now + 1;
	if (m_ra3BounceTimer != 0)
	{
		--m_ra3BounceTimer;
		return;
	}
	m_ra3BounceTimer = d->m_ra3BounceFrames;
	const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
	if (parent && ra3AttachParity1B3On())
		if (Drawable *dr = parent->getDrawable())
			RA3DrawableExtension::applyBounce(dr, d->m_ra3BounceAmount, angle);
	if (ra3AttachLog())
		fprintf(stderr, "[ra3att2] frame %u %u %s bounce draw %.4f (next in %u)\n", now, (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), angle, (unsigned)d->m_ra3BounceFrames + 1);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 7; 73B7F0, E1) ParentStatusToCopy: the parent has it -> on, has it not -> off */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3CopyStatus( Object *parent )
{
	Object *obj = getObject();
	for (const AsciiString &st : getRA3AttachUpdateModuleData()->m_ra3ParentStatusToCopy)
	{
		const Bool on = hasStatus(parent, st);
		if (on != hasStatus(obj, st))
			setStatus(obj, st, on);
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 7; 73B7F0, E1) STICK_TO_PARENT put on its parent (TELEPORT; CSE_RA3_ATTACH_MOVEGATE_OLD
	=1 every STICK_TO_PARENT one): the bounce, ParentStatusToCopy, then when its place is not the parent's or (TELEPORT_AND_ALIGN_WITH_PARENT)
	its facing is off (dot < 0.99): put there, with TELEPORT_AND_ALIGN_WITH_PARENT facing as the parent (the others keep their own). The
	point: ra3ComputeStickPos (70D990) */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3Stick( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	ra3BounceStep(parent);
	ra3CopyStatus(parent);
	Coord3D stickAt;
	ra3ComputeStickPos(d, obj, parent, stickAt);
	const Coord3D *me = obj->getPosition();
	const Bool moved = stickAt.x != me->x || stickAt.y != me->y || stickAt.z != me->z;
	const Bool align = d->ra3Bit(RA3AttachUpdateModuleData::RA3_TELEPORT_AND_ALIGN_WITH_PARENT);
	Bool turn = FALSE;
	if (align)
	{
		const Coord3D *a = obj->getUnitDirectionVector2D(), *b = parent->getUnitDirectionVector2D();
		turn = a->x * b->x + a->y * b->y < 0.99f;
	}
	if (moved || turn)
	{
		obj->setPosition(&stickAt);
		if (align)
			obj->setOrientation(parent->getOrientation());
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2) each update with its parent: m_lastHitMine = the parent's last hit's death is its
	ParentDeathTypeToListenFor; (R48B-2 8; 7AEDB0 -> 7B7CA0, E1 + E2) the parent's team changed: with DEFECT_WHEN_PARENT_DEFECTS it goes with it
	(synchronously forwarded via ra3OnParentTeamChanged for both attached and chosen children under CSE_RA3_ATTACH_DIE_SYNC_OLD). */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3EachUpdate( Object *parent )
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	if (parent->getBodyModule())
		if (const DamageInfo *di = parent->getBodyModule()->getLastDamageInfo())
			m_lastHitMine = d->m_ra3ParentDeath >= 0 && (Int)di->in.m_deathType == d->m_ra3ParentDeath;
	Team *team = parent->getTeam();
	const UnsignedInt id = team ? (UnsignedInt)team->getID() : 0;
	if (ra3FollowsDefect())
		m_ra3ParentTeam = id;
	if (id == m_ra3ParentTeam)
		return;
	const Bool first = m_ra3ParentTeam == 0;
	m_ra3ParentTeam = id;
	if (first || team == nullptr || !d->ra3Bit(RA3AttachUpdateModuleData::RA3_DEFECT_WHEN_PARENT_DEFECTS) || obj->getTeam() == team)
		return;
	if (ra3AttachLog())
		fprintf(stderr, "[ra3att2] frame %u %u %s defects with %u %s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (unsigned)parent->getID(), parent->getTemplate()->getName().str());
	RA3ObjectExtension::followTeam(obj, team);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a: R48B-1 2; 73B5E0, E1): see the header */
//-------------------------------------------------------------------------------------------------
static Bool ra3AssignRunsAtOnce()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_AT_ONCE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

void RA3AttachUpdate::ra3Assign( Object *target )
{
	if (target == nullptr)
		return;
	const Bool had = ra3HasParent();
	m_ra3Assigned = target->getID();
	claim(target, TRUE);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	if (ra3AttachLog())
		fprintf(stderr, "[ra3att2] frame %u %u %s told to take %u %s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), (unsigned)target->getID(), target->getTemplate()->getName().str());
	if (!had && ra3AssignRunsAtOnce() && !getObject()->isEffectivelyDead())
	{
		m_ra3PickedAtOnce = 0;
		update();
		m_ra3PickedAtOnce = TheGameLogic->getFrame() + 1;
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a: R48B-1 3 / 4; 797AF0's assigned way, then 7980F0, E1) the parent it was told to take (+0x30): gone ->
	forgotten; its present one, or its Filter turns it down -> nothing (kept); dead, SAME_PLAYER_ONLY not its player's, a ForbiddenParentStatus,
	inside something (UNCONTAINED_ONLY), itself idle (DETACH_WHEN_IDLE), out of Range of its master in 3D (DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE)
	or whole (PARENT_MUST_BE_FULL_HEALTH_TO_DETACH) -> forgotten; else taken: its parent (attached: the old one not let go, its statuses and
	the "attached" kept, the new one without ParentStatusAttached -- the original's B-ASL-3) or the one it goes to, ParentStatus on, chosen
	(ra3Select), the frame. ONE_ATTACH_PER_PARENT not looked at. +0x30 kept after (797AF0 then says "its present one") */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3PickAssigned()
{
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	Object *obj = getObject();
	Object *t = TheGameLogic->findObjectByID(m_ra3Assigned);
	if (t == nullptr)
	{
		m_ra3Assigned = INVALID_ID;
		return;
	}
	const ObjectID current = m_parent != INVALID_ID ? m_parent : m_goingTo;
	if (t->getID() == current)
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(t, obj))
		return;
	AIUpdateInterface *ai = obj->getAI();
	Bool ok = !t->isEffectivelyDead() && !parentHasForbiddenStatus(t) &&
		!(d->ra3Bit(RA3AttachUpdateModuleData::RA3_SAME_PLAYER_ONLY) && t->getControllingPlayer() != obj->getControllingPlayer()) &&
		!((d->m_flags & RA3AttachUpdateModuleData::UNCONTAINED_ONLY) && t->isContained()) &&
		!((d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_IDLE) && ai && ai->isIdle());
	if (ok && (d->m_flags & RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE))
	{
		const Coord3D *a = scanCenter()->getPosition(), *b = t->getPosition();
		const Real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
		ok = sqrtf(dx * dx + dy * dy + dz * dz) <= d->m_range;
	}
	if (ok && (d->m_flags & RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH))
		ok = healthRatio(t) < 1.0f;
	if (!ok)
	{
		m_ra3Assigned = INVALID_ID;
		return;
	}
	if (m_parent != INVALID_ID)
		m_parent = t->getID();
	else
		m_goingTo = t->getID();
	claim(t, TRUE);
	ra3Select(t);
	m_ra3ChoseFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 8; 7D8FA0 -> 73B5E0, E1): see the header */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3TransferOnReplace( Object *oldObj, Object *newObj )
{
	if (oldObj == nullptr || newObj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		RA3AttachUpdate *attach = of(o);
		if (attach == nullptr || attach->m_parent != oldObj->getID() || o->isEffectivelyDead() ||
			!attach->getRA3AttachUpdateModuleData()->ra3Bit(RA3AttachUpdateModuleData::RA3_TRANSFER_ON_REPLACE_SELF) || !attach->ra3Flags2On())
			continue;
		attach->ra3Assign(newObj);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttachUpdate::ra3AttachDieSyncOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_DIE_SYNC_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3OnParentDied( Object *parent, const DamageInfo *damageInfo )
{
	if (parent == nullptr || !ra3AttachDieSyncOn())
		return;
	const ObjectID parentId = parent->getID();
	const Bool syncOn = TRUE;
	std::vector<ObjectID> childIds;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o == parent || o->isEffectivelyDead())
			continue;
		RA3AttachUpdate *attach = of(o);
		if (attach != nullptr && (attach->m_parent == parentId || (syncOn && attach->m_goingTo == parentId)))
			childIds.push_back(o->getID());
	}
	for (ObjectID cid : childIds)
	{
		Object *o = TheGameLogic->findObjectByID(cid);
		if (o == nullptr || o == parent || o->isEffectivelyDead())
			continue;
		RA3AttachUpdate *attach = of(o);
		if (attach == nullptr)
			continue;
		const RA3AttachUpdateModuleData *d = attach->getRA3AttachUpdateModuleData();
		const DamageInfo *di = damageInfo != nullptr ? damageInfo :
			(parent->getBodyModule() ? parent->getBodyModule()->getLastDamageInfo() : nullptr);
		if (attach->m_parent == parentId)
		{
			attach->onParentDiedPayout(parent);
			if (attach->ra3Flags2On())
			{
				playAttachParentEva(parent, d->m_ra3ParentOwnerDiedEva, d->m_ra3ParentAllyDiedEva, d->m_ra3ParentEnemyDiedEva);
				Bool listened = attach->m_lastHitMine;
				if (di != nullptr)
					listened = d->m_ra3ParentDeath >= 0 && (Int)di->in.m_deathType == d->m_ra3ParentDeath;
				attach->detach(parent);
				attach->ra3AfterDetach(0, listened);
				if (ra3AttachSameFrame())		// (73BBC0, E1: what its detach says is not looked at) it looks at its next update
					attach->m_nextScan = TheGameLogic->getFrame();
			}
			else
			{
				Bool mine = attach->m_lastHitMine;
				if (di != nullptr)
					mine = di->in.m_sourceID == o->getID();
				attach->detach(parent);
				if (!mine && (d->m_flags & RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME))
					o->kill();
			}
		}
		else if (attach->m_goingTo == parentId)
		{
			attach->claim(parent, FALSE);
			attach->ra3Unregister(parent);
			attach->m_goingTo = INVALID_ID;
			attach->m_ra3HasOrder = FALSE;
			if (looksSoon())
				attach->m_nextScan = TheGameLogic->getFrame();
			if (attach->ra3GateOn())
				attach->ra3HeightBack();
			if (attach->ra3Flags2On())
			{
				playAttachParentEva(parent, d->m_ra3ParentOwnerDiedEva, d->m_ra3ParentAllyDiedEva, d->m_ra3ParentEnemyDiedEva);
				Bool listened = attach->m_lastHitMine;
				if (di != nullptr)
					listened = d->m_ra3ParentDeath >= 0 && (Int)di->in.m_deathType == d->m_ra3ParentDeath;
				const Bool dies = d->ra3Bit(RA3AttachUpdateModuleData::RA3_DIE_WHEN_DETACH_ALWAYS) ||
					(d->ra3Bit(RA3AttachUpdateModuleData::RA3_DIE_WHEN_PARENT_DIES_FROM_NOT_ME) && !listened);
				if (dies)
					attach->ra3AfterDetach(0, listened);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_ATTACH_DEFECT_ARGS_OLD=1: it goes along with every change of team, never undetected
Bool RA3AttachUpdate::ra3FollowsDefect()
{
	return attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_DEFECT_ARGS_OLD") );
}

/// (7AEDB0's end, 7B7CA0, E2) its parent, or the one it goes to, defects: with DEFECT_WHEN_PARENT_DEFECTS it does too, in the same way
void RA3AttachUpdate::ra3OnParentDefected( Object *parent, Team *newTeam, UnsignedInt detectionTime, Bool evenInside, Bool along, Bool turnsOut )
{
	std::vector<ObjectID> those;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const RA3AttachUpdate *attach = o != parent && !o->isEffectivelyDead() ? of(o) : nullptr;
		if (attach != nullptr && (attach->m_parent == parent->getID() || attach->m_goingTo == parent->getID()) &&
			attach->getRA3AttachUpdateModuleData()->ra3Bit(RA3AttachUpdateModuleData::RA3_DEFECT_WHEN_PARENT_DEFECTS))
			those.push_back(o->getID());
	}
	for (const ObjectID id : those)
		if (Object *o = TheGameLogic->findObjectByID(id))
			RA3ObjectExtension::defectWith(o, newTeam, detectionTime, evenInside, along, turnsOut);
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::ra3OnParentTeamChanged( Object *parent, Team *newTeam )
{
	if (parent == nullptr || newTeam == nullptr || !ra3AttachParity1B3On())
		return;
	const Bool includeGoingTo = ra3AttachDieSyncOn();
	const ObjectID parentId = parent->getID();
	const UnsignedInt newTeamId = (UnsignedInt)newTeam->getID();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o == parent || o->isEffectivelyDead())
			continue;
		RA3AttachUpdate *attach = of(o);
		if (attach == nullptr || (attach->m_parent != parentId && (!includeGoingTo || attach->m_goingTo != parentId)) || !attach->ra3Flags2On())
			continue;
		attach->m_ra3ParentTeam = newTeamId;
		if (!attach->getRA3AttachUpdateModuleData()->ra3Bit(RA3AttachUpdateModuleData::RA3_DEFECT_WHEN_PARENT_DEFECTS) || o->getTeam() == newTeam)
			continue;
		if (ra3AttachLog())
			fprintf(stderr, "[ra3att2] frame %u %u %s defects at once with %u %s\n", TheGameLogic->getFrame(), (unsigned)o->getID(),
				o->getTemplate()->getName().str(), (unsigned)parentId, parent->getTemplate()->getName().str());
		RA3ObjectExtension::followTeam(o, newTeam);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::onDelete()
{
	// (its parent's statuses, if it goes while attached; its mark on the one it was going to)
	const RA3AttachUpdateModuleData *d = getRA3AttachUpdateModuleData();
	// CustomSageEngine (rules 4, E214 12-08, 9-2a ATTACH_ABSORB) off its parent's leech list (gone without its detach)
	if (m_parent != INVALID_ID)
		ra3Unregister(TheGameLogic->findObjectByID(m_parent));
	if (m_parent != INVALID_ID)
		if (Object *parent = TheGameLogic->findObjectByID(m_parent))
		{
			// (788050 -> 76F780, E1) what is heard and seen as it lets go, also when it is shot off. CSE_RA3_ATTACH_GONE_FX_OLD=1: nothing then
			if (d->m_detachFX != nullptr && !parent->isDestroyed() && !TheGameLogic->isClearingGameData() &&
				attachAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACH_GONE_FX_OLD") ))
				SageFXList::doFXObj(d->m_detachFX, getObject());
			for (const AsciiString &st : d->m_parentStatus)
				setStatus(parent, st, FALSE);
			for (const AsciiString &st : d->m_parentStatusAttached)
				setStatus(parent, st, FALSE);
		}
	if (m_goingTo != INVALID_ID)
		claim(TheGameLogic->findObjectByID(m_goingTo), FALSE);
	m_parent = INVALID_ID;
	m_goingTo = INVALID_ID;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_parent );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the parent, whether its last damage was ours
	* 2: (R6.6 (3)) the parent it goes to, when it looks again
	* 3: (multi-game 1.3.17c2) a booby trap someone would get past
	* 4: (rules 4, M-36) its last follow order's point, the frame it chose its parent
	* 5: (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2) the parent it was told to take, the bounce's timer and frame, a death held off, its
	*    parent's team */
//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = (xfer->getXferMode() == XFER_LOAD || (ra3AttachParity1B3On() && m_ra3ParentAirborne)) ? 6 : 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_parent );
	xfer->xferBool( &m_lastHitMine );
	if (version >= 2)
	{
		xfer->xferObjectID( &m_goingTo );
		xfer->xferUnsignedInt( &m_nextScan );
	}
	if (version >= 3)
		xfer->xferBool( &m_triggered );
	if (version >= 4)
	{
		xfer->xferCoord3D( &m_ra3LastOrder );
		xfer->xferBool( &m_ra3HasOrder );
		xfer->xferUnsignedInt( &m_ra3ChoseFrame );
	}
	if (version >= 5)	// CustomSageEngine (rules 4, E214 12-08, 9-2a)
	{
		xfer->xferObjectID( &m_ra3Assigned );
		xfer->xferUnsignedInt( &m_ra3BounceTimer );
		xfer->xferUnsignedInt( &m_ra3BounceFrame );
		xfer->xferBool( &m_ra3DieLater );
		xfer->xferUnsignedInt( &m_ra3ParentTeam );
	}
	if (version >= 6)
		xfer->xferBool( &m_ra3ParentAirborne );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3ParentAirborne = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AttachUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 2; 73B5E0, E1): see the header. Not inlined: the pick's step alone */
//-------------------------------------------------------------------------------------------------
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void RA3AttachUpdate::ra3AssignAtOnce( Object *target )
{
	const Bool had = ra3HasParent();
	ra3Assign( target );
	if (had || ra3AssignRunsAtOnce() || m_ra3Assigned == INVALID_ID || getObject()->isEffectivelyDead())
		return;
	ra3PickAssigned();
	m_ra3PickedAtOnce = TheGameLogic->getFrame() + 1;
	if (ra3AttachLog())
		fprintf(stderr, "[ra3asl] frame %u %u %s picks at once: %s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), m_goingTo != INVALID_ID ? "chosen" : m_ra3Assigned != INVALID_ID ? "kept" : "forgotten");
}

