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

// FILE: RA3WeaponSet.cpp ///////////////////////////////////////////////////////////////////////////
// Desc:   the weapon set of an object with SAGE 2 weapons: up to twelve slots, their groups and choice
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/WeaponSet.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/BitFlagsIO.h"
#include "Common/RA3Game.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/Upgrade.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions


///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
RA3WeaponTemplateSet::RA3WeaponTemplateSet(const WeaponTemplateSet &zh)
{
	clear();
	static_cast<WeaponTemplateSet &>(*this) = zh;	// the template, the conditions, the two shared flags
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_template[i] = zh.getNth((WeaponSlotType)i);
		m_autoChooseMask[i] = zh.getNthCommandSourceMask((WeaponSlotType)i);
		m_preferredAgainst[i] = zh.getNthPreferredAgainstMask((WeaponSlotType)i);
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ WeaponSet *RA3WeaponSet::create(const ThingTemplate *tt)
{
	if (TheGlobalData->m_ra3Only || RA3GameObjectTemplate::has(tt) || !RA3GameObjectTemplate::of(tt).getWeaponSlots().empty())
		return NEW RA3WeaponSet;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/*static*/ RA3WeaponSet *RA3WeaponSet::cast(WeaponSet *s)
{
	return s != nullptr && s->getSetClass() == RA3WeaponTemplateSet::SET_CLASS ? static_cast<RA3WeaponSet *>(s) : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3WeaponTemplateSet *RA3WeaponSet::takeSet(const WeaponTemplateSet *set)
{
	if (set == nullptr || set->getSetClass() == RA3WeaponTemplateSet::SET_CLASS)
		return RA3WeaponTemplateSet::cast(set);
	for (Int i = 0; i < 2; ++i)
		if (m_zhFrom[i] == set)
			return &m_zhSets[i];
	const Int i = m_curWeaponTemplateSet == &m_zhSets[0] ? 1 : 0;
	m_zhSets[i] = RA3WeaponTemplateSet(*set);
	m_zhFrom[i] = set;
	return &m_zhSets[i];
}

//-------------------------------------------------------------------------------------------------
/*static*/ RA3WeaponSet &RA3WeaponSet::of(const Object *obj)
{
	if (RA3WeaponSet *own = cast(obj->getWeaponSet()))
		return *own;
	static RA3WeaponSet none;
	return none;
}

//-------------------------------------------------------------------------------------------------
namespace RA3FireRound { void fireNow( Object *obj, Object *victim, const Coord3D *pos ); }	// 759DF0 and the weapon's machine: RA3FsmTable.cpp

/*static*/ void RA3WeaponSet::fireIndependent(Object *source, Object *victim)
{
	if (!RA3ObjectExtension::knockHoldsFire(source))
		of(source).fireIndependentWeapons(source, victim);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3WeaponSet::fireIndependent(Object *source, const Coord3D *pos)
{
	if (!RA3ObjectExtension::knockHoldsFire(source))
		of(source).fireIndependentWeapons(source, pos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateSet::clear()
{
	m_isReloadTimeShared = false;
	m_isWeaponLockSharedAcrossSets = FALSE;
	m_independentSlots = 0;
	m_noInterleavedFiring = FALSE;
	m_ra3Grouped = FALSE;
	m_ra3HardpointSlots = 0;	// (E254, SLOT_TURRET_AIM)
	m_types.clear();
	for (int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		m_ra3Group[i] = -1;
		m_ra3Criteria[i] = RA3_PREFER_MOST_DAMAGE;
		m_ra3SlotId[i] = 0;	// (E254, SLOT_TURRET_AIM)
		m_template[i] = nullptr;
		m_autoChooseMask[i] = 0xffffffff;					// by default, allow autochoosing from any CommandSource
		CLEAR_KINDOFMASK(m_preferredAgainst[i]);	// by default, weapon isn't preferred against anything in particular
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplateSet::hasAnyWeapons() const
{
	for (int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		if (m_template[i])
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateSet::buildFromRA3LiveSlots(
	const ThingTemplate *tt,
	const WeaponTemplate *const templates[RA3_WEAPONSLOT_COUNT],
	const Int groups[RA3_WEAPONSLOT_COUNT],
	const Int criteria[RA3_WEAPONSLOT_COUNT],
	const Int slotIds[RA3_WEAPONSLOT_COUNT],
	UnsignedInt hardpointMask,
	UnsignedInt independentMask,
	Bool grouped,
	Bool noInterleaved )
{
	clear();
	m_thingTemplate = tt;
	m_ra3HardpointSlots = hardpointMask;
	m_independentSlots = independentMask;
	m_ra3Grouped = grouped;
	m_noInterleavedFiring = noInterleaved;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		m_template[i] = templates[i];
		m_ra3Group[i] = groups[i];
		m_ra3Criteria[i] = criteria[i];
		m_ra3SlotId[i] = slotIds[i];
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplateSet::matchesRA3Layout( const RA3WeaponTemplateSet &other ) const
{
	if (m_thingTemplate != other.m_thingTemplate ||
	    m_independentSlots != other.m_independentSlots ||
	    m_noInterleavedFiring != other.m_noInterleavedFiring ||
	    m_ra3Grouped != other.m_ra3Grouped ||
	    m_ra3HardpointSlots != other.m_ra3HardpointSlots)
		return FALSE;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		if (m_template[i] != other.m_template[i] ||
		    m_ra3Group[i] != other.m_ra3Group[i] ||
		    m_ra3Criteria[i] != other.m_ra3Criteria[i] ||
		    m_ra3SlotId[i] != other.m_ra3SlotId[i])
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
RA3WeaponSet::RA3WeaponSet()
{
	m_curWeapon = PRIMARY_WEAPON;
	m_curWeaponLockedStatus = NOT_LOCKED;
	m_curWeaponTemplateSet = nullptr;
	m_filledWeaponSlotMask = 0;
	m_totalAntiMask = 0;
	m_totalDamageTypeMask.clear();
	m_hasPitchLimit = false;
	m_hasDamageWeapon = false;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		m_weapons[i] = nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3WeaponSet::~RA3WeaponSet()
{
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		deleteInstance(m_weapons[i]);
	// (rules 4, E253 12-14, WEAPON_CACHE) the parked ones
	for (RA3Weapon *w : m_ra3Cache)
		deleteInstance(w);
	m_ra3Cache.clear();
}

//-------------------------------------------------------------------------------------------------
/// the owners with a shot handed to them, in the order they got it
static std::vector<ObjectID> s_ra3Handed;

void RA3WeaponSet::ra3HandShot( const Object *owner, WeaponSlotType slot, ObjectID victim, const Coord3D &place )
{
	if (!m_ra3Handed)
		s_ra3Handed.push_back( owner->getID() );
	m_ra3Handed = TRUE;
	m_ra3HandedSlot = slot;
	m_ra3HandedAt = victim;
	m_ra3HandedPlace = place;
	m_ra3HandedSeen = 0;
}

void RA3WeaponSet::ra3RunWeapons( Object *owner )
{
	m_ra3Runs = RA3Weapon::ra3MachineOn();
	if (!m_ra3Runs)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool asks = RA3MagneticEffectUpdate::ra3AskedWhenReady();
	auto step = [now, asks, owner]( RA3Weapon *weapon )
	{
		if (weapon == nullptr)
			return;
		weapon->m_ra3SetSteps = TRUE;
		if (weapon->m_ra3Waiting >= 0)
			weapon->ra3StepMachine( now );
		if (asks && weapon->getStatus() == READY_TO_FIRE)
			RA3MagneticEffectUpdate::ra3WeaponIsReady( owner, weapon );
	};
	for (RA3Weapon *weapon : m_weapons)
		step( weapon );
	for (RA3Weapon *weapon : m_ra3Cache)
		step( weapon );
	if (m_ra3Handed)
		ra3FireHanded( owner );
}

void RA3WeaponSet::ra3TakeShotBack()
{
	m_ra3Handed = FALSE;	// (its owner leaves the list at the next step)
}

/// HAND_GATES. GGC_RA3_HAND_GATES_OLD=1, and the other games: it goes off whatever 759DF0 would say
static Bool handGatesOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HAND_GATES_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** (7576E0 gives the target; 75A070 takes the request off again as that is a new one; then 759DF0, each update; E1) asked for with that weapon in
	* hand, till it has gone off. TRUE: it has. (All of the data that are given one have a clip of one round) */
Bool RA3WeaponSet::ra3AskHanded( Object *owner, Object *victim )
{
	const RA3Weapon *weapon = m_weapons[m_ra3HandedSlot];
	const UnsignedInt before = weapon->getLastShotFrame();
	const Int hand = ra3TakeInHand( m_ra3HandedSlot );
	RA3FireRound::fireNow( owner, victim, victim != nullptr ? nullptr : &m_ra3HandedPlace );
	if ((Int)m_curWeapon == m_ra3HandedSlot)
		ra3TakeInHand( hand );
	if (m_weapons[m_ra3HandedSlot] == weapon && weapon->getLastShotFrame() == before)
		return FALSE;
	m_ra3Handed = FALSE;
	return TRUE;
}

Bool RA3WeaponSet::ra3FireHanded( Object *owner )
{
	RA3Weapon *weapon = m_ra3Handed ? m_weapons[m_ra3HandedSlot] : nullptr;
	Object *victim = m_ra3HandedAt != INVALID_ID ? TheGameLogic->findObjectByID( m_ra3HandedAt ) : nullptr;
	if (weapon == nullptr || (victim == nullptr && m_ra3HandedAt != INVALID_ID))
	{
		m_ra3Handed = FALSE;
		return TRUE;
	}
	if (handGatesOn())
		return RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled( owner ) && ra3AskHanded( owner, victim );
	if (!RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled( owner ) || ++m_ra3HandedSeen < 2 || weapon->getStatus() != READY_TO_FIRE)
		return FALSE;
	m_ra3Handed = FALSE;
	Weapon *base = weapon;
	if (victim != nullptr)
		base->fireWeapon( owner, victim );
	else
		base->fireWeapon( owner, &m_ra3HandedPlace );
	return TRUE;
}

/*static*/ void RA3WeaponSet::ra3ListHandedShots( Object *first )
{
	s_ra3Handed.clear();
	for (Object *obj = first; obj != nullptr; obj = obj->getNextObject())
		if (of( obj ).ra3HasShotHanded())
			s_ra3Handed.push_back( obj->getID() );
}

/*static*/ void RA3WeaponSet::ra3RunHandedShots()
{
	if (s_ra3Handed.empty())
		return;
	std::vector<ObjectID> now;
	now.swap( s_ra3Handed );	// (a shot may hand another)
	std::vector<ObjectID> waiting;
	for (ObjectID id : now)
	{
		Object *owner = TheGameLogic->findObjectByID( id );
		if (owner == nullptr || owner->isEffectivelyDead() || owner->isDestroyed())
			continue;
		RA3WeaponSet &set = of( owner );
		if (set.m_ra3Runs ? set.m_ra3Handed : !set.ra3FireHanded( owner ))	// (one that its module runs fires there)
			waiting.push_back( id );
	}
	s_ra3Handed.insert( s_ra3Handed.begin(), waiting.begin(), waiting.end() );
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3WeaponSet::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Upgrade damage type flags from integer to BitFlags for Generals.
	*    Zero Hour already had this at version 1.
	* 3: TheSuperHackers @bugfix bobtista 14/08/2026 Now serialize m_hasPitchLimit instead of m_hasDamageWeapon twice
	*/
// ------------------------------------------------------------------------------------------------
void RA3WeaponSet::xfer( Xfer *xfer )
{
	// version
	// Version 4: OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE / MAGNET_MARK_WEAPON): and the interleaved slot's
	// remembered weapon (E240-D5), each weapon's mark (7911D0 saves +0x3C, R51C-72-1, E2), the parked weapons (template, slot, the weapon,
	// its mark). 5: all 12 weapon slots. 6: the live-evaluated native RA3 weapon slot layout, when m_usingRA3LiveSet is active. 7: the name
	// of each slot's weapon (one kept from another set, or without a set, is made from it). A saved game is always the latest: Zero
	// Hour, which RETAIL_COMPATIBLE_XFER_SAVE is for, reads none of Red Alert 3's. The CRC has the version it always had
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	XferVersion currentVersion = 3;
#endif
	// 8: the shot handed to it
	if (xfer->getXferMode() != XFER_CRC)
		currentVersion = 8;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_usingRA3LiveSet = FALSE;
		AsciiString ttName;
		WeaponSetFlags wsFlags;

		xfer->xferAsciiString(&ttName);
		wsFlags.xfer( xfer );

		const ThingTemplate* tt = nullptr;
		if (ttName.isEmpty())
		{
			m_curWeaponTemplateSet = nullptr;
		}
		else
		{
			tt = TheThingFactory->findTemplate(ttName);
			if (tt == nullptr)
				throw INI_INVALID_DATA;

			// TheSuperHackers @fix bobtista 27/01/2026 Use the same final override as Object.
			tt = static_cast<const ThingTemplate*>(tt->getFinalOverride());

			m_curWeaponTemplateSet = takeSet(tt->findWeaponTemplateSet(wsFlags));
			if (m_curWeaponTemplateSet == nullptr && version < 6)
				throw INI_INVALID_DATA;
		}
		if (version >= 6)
		{
			xfer->xferBool(&m_usingRA3LiveSet);
			if (m_usingRA3LiveSet)
			{
				UnsignedInt hardpointMask = 0;
				UnsignedInt independentMask = 0;
				Bool grouped = FALSE;
				Bool noInterleaved = FALSE;
				xfer->xferUnsignedInt(&hardpointMask);
				xfer->xferUnsignedInt(&independentMask);
				xfer->xferBool(&grouped);
				xfer->xferBool(&noInterleaved);
				const WeaponTemplate *templates[RA3_WEAPONSLOT_COUNT] = {};
				Int groups[RA3_WEAPONSLOT_COUNT];
				Int criteria[RA3_WEAPONSLOT_COUNT];
				Int slotIds[RA3_WEAPONSLOT_COUNT];
				for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
				{
					AsciiString wtName;
					xfer->xferAsciiString(&wtName);
					xfer->xferInt(&groups[i]);
					xfer->xferInt(&criteria[i]);
					xfer->xferInt(&slotIds[i]);
					if (wtName.isNotEmpty())
					{
						templates[i] = TheWeaponStore->findWeaponTemplate(wtName);
						if (templates[i] == nullptr)
							throw INI_INVALID_DATA;
					}
				}
				m_ra3LiveSetIdx = 0;
				m_ra3LiveSets[0].buildFromRA3LiveSlots(tt, templates, groups, criteria, slotIds, hardpointMask, independentMask, grouped, noInterleaved);
				m_curWeaponTemplateSet = &m_ra3LiveSets[0];
			}
			else if (tt != nullptr && m_curWeaponTemplateSet == nullptr)
			{
				throw INI_INVALID_DATA;
			}
		}
	}
	else if (xfer->getXferMode() == XFER_SAVE)
	{
		AsciiString ttName;				// leave 'em empty in case we're null
		WeaponSetFlags wsFlags;
		if (m_curWeaponTemplateSet != nullptr)
		{
			const ThingTemplate* tt = m_curWeaponTemplateSet->friend_getThingTemplate();
			if (tt == nullptr)
				throw INI_INVALID_DATA;

			ttName = tt->getName();
			wsFlags = m_curWeaponTemplateSet->friend_getWeaponSetFlags();
		}
		xfer->xferAsciiString(&ttName);
		wsFlags.xfer( xfer );
		if (version >= 6)
		{
			Bool live = m_usingRA3LiveSet && m_curWeaponTemplateSet != nullptr;
			xfer->xferBool(&live);
			if (live)
			{
				UnsignedInt hardpointMask = 0;
				for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
					if (m_curWeaponTemplateSet->isRA3HardpointSlot((WeaponSlotType)i))
						hardpointMask |= (1u << i);
				UnsignedInt independentMask = m_curWeaponTemplateSet->getIndependentSlots();
				Bool grouped = m_curWeaponTemplateSet->hasRA3Groups();
				Bool noInterleaved = m_curWeaponTemplateSet->isNoInterleavedFiring();
				xfer->xferUnsignedInt(&hardpointMask);
				xfer->xferUnsignedInt(&independentMask);
				xfer->xferBool(&grouped);
				xfer->xferBool(&noInterleaved);
				for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
				{
					const WeaponTemplate *wt = m_curWeaponTemplateSet->getNth((WeaponSlotType)i);
					AsciiString wtName = wt ? wt->getName() : AsciiString::TheEmptyString;
					Int grp = m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i);
					Int crit = m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i);
					Int slotId = m_curWeaponTemplateSet->getRA3SlotId((WeaponSlotType)i);
					xfer->xferAsciiString(&wtName);
					xfer->xferInt(&grp);
					xfer->xferInt(&crit);
					xfer->xferInt(&slotId);
				}
			}
		}
	}

	const Int xferSlotCount = version >= 5 ? RA3_WEAPONSLOT_COUNT : 3;
	for (Int i = 0; i < xferSlotCount; ++i)
	{
		Bool hasWeaponInSlot = (m_weapons[i] != nullptr);
		xfer->xferBool(&hasWeaponInSlot);
		if (!hasWeaponInSlot && m_weapons[i] != nullptr)		// (loading: the one it was made with)
		{
			deleteInstance(m_weapons[i]);
			m_weapons[i] = nullptr;
		}
		if (hasWeaponInSlot)
		{
			AsciiString name = m_weapons[i] != nullptr ? m_weapons[i]->getTemplate()->getName() : AsciiString::TheEmptyString;
			if (version >= 7)
				xfer->xferAsciiString(&name);
			if (xfer->getXferMode() == XFER_LOAD && m_weapons[i] == nullptr)
			{
				const WeaponTemplate* wt = version >= 7 ? TheWeaponStore->findWeaponTemplate(name) : m_curWeaponTemplateSet->getNth((WeaponSlotType)i);
				if (wt==nullptr && version >= 7)
					throw INI_INVALID_DATA;
				if (wt==nullptr) {
					DEBUG_CRASH(("xfer backwards compatibility code - old save file??? jba."));
					wt = m_curWeaponTemplateSet->getNth((WeaponSlotType)0);
				}
				m_weapons[i] = RA3Weapon::of(TheWeaponStore->allocateNewWeapon(wt, (WeaponSlotType)i));
			}
			xfer->xferSnapshot(m_weapons[i]);
		}
	}
	if (version >= 8)
	{
		xfer->xferBool(&m_ra3Handed);
		xfer->xferInt(&m_ra3HandedSlot);
		xfer->xferObjectID(&m_ra3HandedAt);
		xfer->xferCoord3D(&m_ra3HandedPlace);
		xfer->xferUnsignedInt(&m_ra3HandedSeen);
	}
	xfer->xferUser(&m_curWeapon, sizeof(m_curWeapon));
	xfer->xferUser(&m_curWeaponLockedStatus, sizeof(m_curWeaponLockedStatus));
	xfer->xferUnsignedInt(&m_filledWeaponSlotMask);
	xfer->xferInt(&m_totalAntiMask);

#if RTS_GENERALS
	if (version < 2)
	{
		UnsignedInt totalDamageTypeMask = m_totalDamageTypeMask.toUnsignedInt();
		xfer->xferUnsignedInt(&totalDamageTypeMask);
		m_totalDamageTypeMask = DamageTypeFlags(totalDamageTypeMask);
	}
#endif

	xfer->xferBool(version >= 3 ? &m_hasPitchLimit : &m_hasDamageWeapon);
	xfer->xferBool(&m_hasDamageWeapon);

#if RTS_GENERALS
	if (version >= 2)
#endif
	{
		m_totalDamageTypeMask.xfer(xfer);// BitSet has built in xfer
	}

	// OpenCNC: include occupied extended weapon slots (3..11) in rules-4 XFER_CRC without altering 0..3-slot CRCs
	if (xfer->getXferMode() == XFER_CRC && RA3Pathfinder::ra3Rules4Game() && (m_filledWeaponSlotMask & ~0x7u) != 0)
	{
		for (Int i = 3; i < RA3_WEAPONSLOT_COUNT; ++i)
		{
			if (m_weapons[i] != nullptr)
				xfer->xferSnapshot(m_weapons[i]);
		}
	}

	// OpenCNC (rules 4, E253 12-14, version 4) see the version's note
	if (version >= 4)
	{
		xfer->xferInt(&m_ra3IlMem);
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			if (m_weapons[i] != nullptr)
				m_weapons[i]->ra3XferMark(xfer);
		UnsignedShort parked = (UnsignedShort)m_ra3Cache.size();
		xfer->xferUnsignedShort(&parked);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			for (RA3Weapon *w : m_ra3Cache)
				deleteInstance(w);
			m_ra3Cache.clear();
		}
		for (UnsignedShort k = 0; k < parked; ++k)
		{
			AsciiString name;
			WeaponSlotType wslot = PRIMARY_WEAPON;
			if (xfer->getXferMode() != XFER_LOAD)
			{
				name = m_ra3Cache[k]->getTemplate()->getName();
				wslot = m_ra3Cache[k]->getWeaponSlot();
			}
			xfer->xferAsciiString(&name);
			xfer->xferUser(&wslot, sizeof(wslot));
			if (xfer->getXferMode() == XFER_LOAD)
			{
				const WeaponTemplate *wt = TheWeaponStore->findWeaponTemplate(name);
				if (wt == nullptr)
					throw INI_INVALID_DATA;
				m_ra3Cache.push_back(RA3Weapon::of(TheWeaponStore->allocateNewWeapon(wt, wslot)));
			}
			xfer->xferSnapshot(m_ra3Cache[k]);
			m_ra3Cache[k]->ra3XferMark(xfer);
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3WeaponSet::loadPostProcess()
{

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, WEAPON_CACHE) GGC_RA3_WEAPON_CACHE_LOG=1: [wcache] a line for each weapon kept in its slot, taken back or
/// parked (prints only)
static void ra3CacheNote(const Object *obj, const RA3Weapon *w, const char *what)
{
	static const Bool s_log = getenv("GGC_RA3_WEAPON_CACHE_LOG") != nullptr && getenv("GGC_RA3_WEAPON_CACHE_LOG")[0] == '1';
	if (s_log && obj != nullptr && w != nullptr)
		fprintf(stderr, "[wcache] f%u %u %s: %s %s (slot %d, rounds %u, next shot %u)\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), what, w->getName().str(), (int)w->getWeaponSlot(), w->ra3ClipRounds(),
			w->getPossibleNextShotFrame());
}

/// (E253, WEAPON_CACHE: 6F8B20 finds the slot's weapon by its template, R51-82, E2; 78B830 makes only the entries not made, R51C-72-2, E2) the
/// weapon a set's engine slot wslot of template t takes back: the slot's own (old) of that template; else a parked one of that template in
/// that slot, else in another (its slot made wslot); out of the parked ones. None: nullptr. 6F8B20 looks in the entry's own slot only: the
/// same in the data, where the units with one weapon in several slots (the Sickle, the Shogun Battleship, the King Oni of the campaign)
/// number them alike in each of their combinations, so each finds its own first
RA3Weapon *RA3WeaponSet::ra3Reuse(RA3Weapon *old, const WeaponTemplate *t, WeaponSlotType wslot)
{
	if (t == nullptr)
		return nullptr;
	if (old != nullptr && old->getTemplate() == t)
		return old;
	for (Int pass = 0; pass < 2; ++pass)
		for (size_t k = 0; k < m_ra3Cache.size(); ++k)
		{
			RA3Weapon *w = m_ra3Cache[k];
			if (w->getTemplate() != t || (pass == 0 && w->getWeaponSlot() != wslot))
				continue;
			m_ra3Cache.erase(m_ra3Cache.begin() + k);
			w->ra3SetSlot(wslot);
			return w;
		}
	return nullptr;
}

Bool RA3WeaponSet::ra3NativeWeaponSlotsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NATIVE_WEAPONSLOTS_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only)
		return FALSE;
	if (!RA3Pathfinder::ra3Rules4Game() && Sage::currentGame() == Sage::Game::RedAlert3)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::evaluateRA3LiveSlots(const Object *obj, RA3WeaponTemplateSet &outSet)
{
	const ThingTemplate *tt = obj->getTemplate();
	const std::vector<RA3GameObjectTemplate::WeaponSlotSpec> &specs = RA3GameObjectTemplate::of(tt).getWeaponSlots();
	const Player *controller = obj->getControllingPlayer();

	struct ActiveSlot
	{
		Int slotId = 0;
		Bool isTurret = FALSE;
		Bool interleaved = FALSE;
		Int criteria = 0;
		std::vector<const WeaponTemplate *> weapons;
	};

	auto entryStatusesPass = [&](const RA3GameObjectTemplate::WeaponSlotEntry &entry) -> Bool
	{
		for (size_t r = 0; r < entry.requiredStatuses.size(); ++r)
			if (!RA3WeaponStatuses::isOnForWeaponSlot(obj, entry.requiredStatuses[r].str()))
				return FALSE;
		for (size_t f = 0; f < entry.forbiddenStatuses.size(); ++f)
			if (RA3WeaponStatuses::isOnForWeaponSlot(obj, entry.forbiddenStatuses[f].str()))
				return FALSE;
		return TRUE;
	};

	auto entryRequiresCombined = [](const RA3GameObjectTemplate::WeaponSlotEntry &entry) -> Bool
	{
		for (size_t r = 0; r < entry.requiredStatuses.size(); ++r)
			if (entry.requiredStatuses[r].compare("COMBINED_ATTACHED") == 0)
				return TRUE;
		return FALSE;
	};

	auto rankOf = [](const RA3GameObjectTemplate::WeaponSlotEntry &entry) -> Int
	{
		return entry.upgradeName.isNotEmpty() ? 3 : !entry.requiredStatuses.empty() || !entry.forbiddenStatuses.empty() ? 2 : 1;
	};

	std::vector<ActiveSlot> activeSlots;
	activeSlots.reserve(specs.size());

	for (size_t s = 0; s < specs.size(); ++s)
	{
		const RA3GameObjectTemplate::WeaponSlotSpec &spec = specs[s];
		Bool combinedOnly = FALSE;
		if (spec.checkCombinedAttached && RA3WeaponStatuses::isOnForWeaponSlot(obj, "COMBINED_ATTACHED"))
		{
			for (size_t e = 0; e < spec.entries.size(); ++e)
			{
				if (entryRequiresCombined(spec.entries[e]) && entryStatusesPass(spec.entries[e]))
				{
					combinedOnly = TRUE;
					break;
				}
			}
		}

		ActiveSlot active;
		active.slotId = spec.slotId;
		active.isTurret = spec.isTurret;
		active.interleaved = spec.interleaved;
		active.criteria = spec.criteria;

		const char *banzaiOverrideOld = GGC_LOGIC_ENV("GGC_RA3_BANZAI_GROUND_OVERRIDE_OLD");
		const Bool dedupOrdering = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(banzaiOverrideOld != nullptr && banzaiOverrideOld[0] == '1');
		// OpenCNC (Empire Playtest-2 E3, IDA 0x007AD200 -> 0x007768A0 / 0x0079B8D0 _this+148[0..5]): each WeaponSlot holds at most ONE
		// active weapon per Ordering (0..5), where a later matching conditional <Weapon> (e.g. JapanAntiInfantryInfantryWeaponBonzai on
		// WEAPON_UPGRADED_02) overwrites an earlier unconditional <Weapon> sharing Ordering="PRIMARY_WEAPON".
		// ORDERING_BEST (776710, E1): of those that may be, the most particular: 3 one with an upgrade, 2 one with a status, 1 any other; the first
		// written of equals. Before (=1): the last written
		const char *bestOld = GGC_LOGIC_ENV("GGC_RA3_ORDERING_BEST_OLD");
		const Bool best = !Sage::tiberiumGame() && !(bestOld != nullptr && bestOld[0] == '1');
		Int orderingPos[6] = { -1, -1, -1, -1, -1, -1 };
		Int orderingRank[6] = { 0, 0, 0, 0, 0, 0 };

		for (size_t e = 0; e < spec.entries.size(); ++e)
		{
			const RA3GameObjectTemplate::WeaponSlotEntry &entry = spec.entries[e];
			if (entry.upgradeName.isNotEmpty())
			{
				if (TheGlobalData && TheGlobalData->m_ra3Only)
				{
					const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(entry.upgradeName) : nullptr;
					if (ut == nullptr || (!RA3ObjectExtension::hasUpgrade(obj, ut) && !(controller && RA3Player::of(controller)->hasRA3UpgradeComplete(ut))))
						continue;
				}
				else
				{
					const UpgradeTemplate *ut = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(entry.upgradeName) : nullptr;
					if (ut == nullptr || (!obj->hasUpgrade(ut) && !(controller && controller->hasUpgradeComplete(ut))))
						continue;
				}
			}
			if (combinedOnly && !entryRequiresCombined(entry))
				continue;
			if (!entryStatusesPass(entry))
				continue;
			const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(entry.weaponName) : nullptr;
			if (wt != nullptr)
			{
				if (dedupOrdering && entry.ordering >= 0 && entry.ordering < 6 && orderingPos[entry.ordering] >= 0)
				{
					if (!best || rankOf(entry) > orderingRank[entry.ordering])
					{
						active.weapons[(size_t)orderingPos[entry.ordering]] = wt;
						orderingRank[entry.ordering] = rankOf(entry);
					}
				}
				else
				{
					if (dedupOrdering && entry.ordering >= 0 && entry.ordering < 6)
					{
						orderingPos[entry.ordering] = (Int)active.weapons.size();
						orderingRank[entry.ordering] = rankOf(entry);
					}
					active.weapons.push_back(wt);
				}
			}
		}

		if (!active.weapons.empty())
			activeSlots.push_back(active);
	}

	const WeaponTemplate *templates[RA3_WEAPONSLOT_COUNT] = {};
	Int groups[RA3_WEAPONSLOT_COUNT];
	Int criteria[RA3_WEAPONSLOT_COUNT];
	Int slotIds[RA3_WEAPONSLOT_COUNT];
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		groups[i] = -1;
		criteria[i] = RA3_PREFER_MOST_DAMAGE;
		slotIds[i] = 0;
	}

	UnsignedInt hardpointMask = 0;
	UnsignedInt independentMask = 0;
	const Int maxEngineSlots = std::min((Int)RA3_WEAPONSLOT_COUNT, std::max(1, RA3GameObjectTemplate::of(tt).getMaxEngineWeaponSlots()));
	const Bool slotChoice = RA3GameObjectTemplate::of(tt).getWeaponSlotChoice();
	const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const Bool rau3SlotCompress = (maxEngineSlots <= 3 && Sage::isUprisingData() && !(rauCompatOld && rauCompatOld[0] == '1'));

	Int used = 0;
	Int groupIdx = -1;
	Int lastGroupK = -1;

	for (size_t k = 0; k < activeSlots.size(); ++k)
	{
		const ActiveSlot &rs = activeSlots[k];
		if (rau3SlotCompress && activeSlots.size() > 3 && k > 0 && !rs.weapons.empty())
		{
			auto samePod = [](const ActiveSlot &a, const ActiveSlot &b) -> Bool {
				if (a.weapons.size() != b.weapons.size() || a.weapons.empty())
					return FALSE;
				for (size_t w = 0; w < a.weapons.size(); ++w)
					if (a.weapons[w] != b.weapons[w])
						return FALSE;
				return TRUE;
			};
			Bool earlierTwin = FALSE;
			for (size_t j = 0; j < k; ++j)
				if (samePod(rs, activeSlots[j]))
					earlierTwin = TRUE;
			Int laterDistinctWeapons = 0;
			for (size_t mIdx = k + 1; mIdx < activeSlots.size(); ++mIdx)
			{
				if (activeSlots[mIdx].weapons.empty())
					continue;
				Bool seenBefore = FALSE;
				for (size_t j = 0; j < mIdx; ++j)
					if (samePod(activeSlots[mIdx], activeSlots[j]))
						seenBefore = TRUE;
				if (!seenBefore)
					laterDistinctWeapons += (Int)activeSlots[mIdx].weapons.size();
			}
			if (earlierTwin && (used >= 3 || used + (Int)rs.weapons.size() + laterDistinctWeapons > 3))
				continue;
		}
		for (size_t i = 0; i < rs.weapons.size(); ++i)
		{
			if (rau3SlotCompress && i > 0 && used < 3)
			{
				Int laterDistinctPods = 0;
				for (size_t mIdx = k + 1; mIdx < activeSlots.size(); ++mIdx)
				{
					if (activeSlots[mIdx].weapons.empty())
						continue;
					Bool seenBefore = FALSE;
					for (size_t j = 0; j < mIdx; ++j)
						if (!activeSlots[j].weapons.empty() && activeSlots[mIdx].weapons[0] == activeSlots[j].weapons[0])
							seenBefore = TRUE;
					if (!seenBefore)
						++laterDistinctPods;
				}
				if (used + 1 + laterDistinctPods > 3)
					continue;
			}
			if ((!slotChoice && k > 0 && i > 0) || used >= maxEngineSlots)
				continue;
			templates[used] = rs.weapons[i];
			slotIds[used] = rs.slotId;
			if (!rs.isTurret)
				hardpointMask |= (1u << used);
			if (k > 0)
				independentMask |= (1u << used);
			if (slotChoice)
			{
				if ((Int)k != lastGroupK)
				{
					lastGroupK = (Int)k;
					++groupIdx;
				}
				groups[used] = groupIdx;
				criteria[used] = (rs.criteria >= 0 && rs.criteria < RA3_WEAPON_CHOICE_COUNT) ? rs.criteria : 0;
			}
			++used;
		}
	}

	const Bool noInterleaved = (!activeSlots.empty() && !activeSlots[0].interleaved);
	const Bool grouped = (slotChoice && used > 0);
	outSet.buildFromRA3LiveSlots(tt, templates, groups, criteria, slotIds, hardpointMask, independentMask, grouped, noInterleaved);
}

//-------------------------------------------------------------------------------------------------
/** BIRTH_WEAPONS (79B860, 78B830; E1): slot by slot, in each ordering by ordering, in each as written, one of a template once an ordering; whatever
	upgrade or status it waits for. Each begins as a new one does: empty and reloading, its time drawn then, or full with InstantLoadClipOnActivate.
	(ours: it stands in the engine slot of its slot while it begins, as its reload's statuses are its slot's own weapon's) */
void RA3WeaponSet::ra3MakeAll( const Object *owner, const RA3WeaponTemplateSet &first )
{
	Bool given[RA3_WEAPONSLOT_COUNT] = {};
	for (const RA3GameObjectTemplate::WeaponSlotSpec &slot : RA3GameObjectTemplate::of( owner->getTemplate() ).getWeaponSlots())
		for (Int ordering = 0; ordering < 6; ++ordering)
		{
			std::vector<const WeaponTemplate *> made;
			for (const RA3GameObjectTemplate::WeaponSlotEntry &entry : slot.entries)
			{
				const WeaponTemplate *kind = entry.ordering == ordering ? TheWeaponStore->findWeaponTemplate( entry.weaponName ) : nullptr;
				if (kind == nullptr || std::find( made.begin(), made.end(), kind ) != made.end())
					continue;
				made.push_back( kind );
				// the engine slot that holds it now, else one of its slot's
				Int at = -1, beside = -1;
				for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
				{
					if (first.getNth( (WeaponSlotType)i ) == nullptr || first.getRA3SlotId( (WeaponSlotType)i ) != slot.slotId)
						continue;
					if (beside < 0)
						beside = i;
					if (at < 0 && !given[i] && first.getNth( (WeaponSlotType)i ) == kind)
						at = i;
				}
				if (at >= 0)
					given[at] = TRUE;
				const Int stands = at >= 0 ? at : beside >= 0 ? beside : (Int)PRIMARY_WEAPON;
				RA3Weapon *weapon = RA3Weapon::of( TheWeaponStore->allocateNewWeapon( kind, (WeaponSlotType)stands ) );
				m_weapons[stands] = weapon;
				weapon->ra3StartNew( owner );
				m_weapons[stands] = nullptr;
				m_ra3Cache.push_back( weapon );
				ra3CacheNote( owner, weapon, "made with its unit" );
			}
		}
}

static Bool birthWeaponsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BIRTH_WEAPONS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && RA3Weapon::ra3InstantClipOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::updateWeaponSet(const Object* obj)
{
	const RA3WeaponTemplateSet* set = nullptr;
	if (ra3NativeWeaponSlotsOn() && !RA3GameObjectTemplate::of(obj->getTemplate()).getWeaponSlots().empty())
	{
		const Byte candidateIdx = (m_curWeaponTemplateSet == nullptr) ? 0 : (Byte)(1 - m_ra3LiveSetIdx);
		RA3WeaponTemplateSet &candidate = m_ra3LiveSets[candidateIdx];
		evaluateRA3LiveSlots(obj, candidate);
		if (m_curWeaponTemplateSet != nullptr && candidate.matchesRA3Layout(*m_curWeaponTemplateSet))
		{
			set = m_curWeaponTemplateSet;
		}
		else
		{
			m_ra3LiveSetIdx = candidateIdx;
			m_usingRA3LiveSet = TRUE;
			set = &candidate;
		}
	}
	else
	{
		m_usingRA3LiveSet = FALSE;
		set = takeSet(obj->getTemplate()->findWeaponTemplateSet(obj->getWeaponSetFlags()));
	}
	DEBUG_ASSERTCRASH(set, ("findWeaponSet should never return null"));
	if (set && set != m_curWeaponTemplateSet)
	{
		if( ! set->isWeaponLockSharedAcrossSets() )
		{
			DEBUG_ASSERTLOG(!isCurWeaponLocked(), ("changing WeaponSet while Weapon is Locked... implicit unlock occurring!"));
			releaseWeaponLock(LOCKED_PERMANENTLY);	// release all locks. sorry!
			m_curWeapon = PRIMARY_WEAPON;
		}
		m_filledWeaponSlotMask = 0;
		m_totalAntiMask = 0;
		m_totalDamageTypeMask.clear();
		m_hasPitchLimit = false;
		m_hasDamageWeapon = false;
		// OpenCNC (2026-10-29, test4): Red Alert 3's slot reloads as one, whichever of its weapons it has (the V4's rocket
		// and its MIRV, by GENERIC_TOGGLE_STATE: after the toggle the MIRV waits for the reload). From one Red Alert 3 set
		// to another the weapon in the same slot (its RA3SlotGroups) goes on with the one before's next shot and status.
		// GGC_RA3_KEEP_RELOAD_OLD=1: every one with a full clip, ready (as Zero Hour)
		const Bool keepReloadOld = GGC_LOGIC_ENV("GGC_RA3_KEEP_RELOAD_OLD") && GGC_LOGIC_ENV("GGC_RA3_KEEP_RELOAD_OLD")[0] == '1';
		const RA3WeaponTemplateSet *before = m_curWeaponTemplateSet;
		const Bool keepReload = !keepReloadOld && before && before->hasRA3Groups() && set->hasRA3Groups();
		// OpenCNC (rules 4, E222 12-12, 10'-b R50-28 (2): 75A070's cache is the slot's (+32 / +36..+44 / +48), its weapons made once and
		// kept (78B830), so a weapon set change chooses nothing again, E1 + E2) the reacquire cache carried to the new weapons (read only
		// by Weapon::ra3ReacquireStep under GGC_RA3_REACQUIRE_ORDER_OLD's new way; not saved, not in the CRC)
		Int ra3SetKind = 0;
		ObjectID ra3SetID = INVALID_ID;
		Coord3D ra3SetPos;
		ra3SetPos.zero();
		for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
			if (m_weapons[k] != nullptr)
			{
				m_weapons[k]->ra3GetSetCache(ra3SetKind, ra3SetID, ra3SetPos);
				break;
			}
		// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE: R47B-14 = R47-12 Q1, 78B830, E1; R51C-72-2 / R51-82, E2) the
		// weapons leaving their slots (another template there now, or none) parked first, so that any slot of the new set finds them
		// (ra3Reuse); the old weapons never deleted. GGC_RA3_WEAPON_CACHE_OLD=1: none parked, all new below, the old ones deleted, as before
		const Bool ra3Cache = RA3Weapon::ra3WeaponCacheFor(obj);
		if (before == nullptr && m_usingRA3LiveSet && ra3Cache && birthWeaponsOn())
			ra3MakeAll(obj, *set);
		// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28; 75A460, E2) the weapons parked before this change:
		// each one's Ready entry since its mark lets the mark go, before one of them is taken back (Weapon::ra3ParkedReadyMark; E253-D6's
		// substitute gone). GGC_RA3_PARKED_STEP_OLD=1: the mark stays till it is back and fires, as before
		if (ra3Cache && RA3Weapon::ra3ParkedStepOn())
			for (RA3Weapon *ra3W : m_ra3Cache)
				ra3W->ra3ParkedReadyMark(obj);
		if (ra3Cache)
			for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
				if (m_weapons[k] != nullptr && m_weapons[k]->getTemplate() != set->getNth((WeaponSlotType)k))
				{
					m_ra3Cache.push_back(m_weapons[k]);
					ra3CacheNote(obj, m_weapons[k], "parked");
				}
		// OpenCNC (Empire Playtest-2 E6, JapanAntiAirShip.xml): when an RA3 weapon set transitions (e.g. Sky-Wing ordering B gun ->
		// Sea-Wing ordering A missiles), clear orphaned _A/_B/_C weapon firing/using model conditions from replaced slots.
		const char *seawingTracerOld = GGC_LOGIC_ENV("GGC_RA3_SEAWING_TRACER_SLOT_OLD");
		if (before != nullptr && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(seawingTracerOld != nullptr && seawingTracerOld[0] == '1'))
		{
			Bool anySlotChanged = FALSE;
			for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
				if ((m_weapons[k] ? m_weapons[k]->getTemplate() : nullptr) != set->getNth((WeaponSlotType)k))
				{
					anySlotChanged = TRUE;
					break;
				}
			if (anySlotChanged)
				RA3ObjectExtension::clearWeaponFiringConditions(const_cast<Object *>(obj));
		}
		for (Int i = RA3_WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
		{
			RA3Weapon *old = m_weapons[i];
			m_weapons[i] = nullptr;

			if (set->getNth((WeaponSlotType)i))
			{
				// OpenCNC (rules 4, E253 12-14, WEAPON_CACHE) the weapon kept from before: the slot's own of the same template (no change for
				// it: the original's +0x94 stays), else a parked one (ra3Reuse); none: a new one as before. A kept one goes on as it was (its
				// rounds, timers, reload, mark, lost target: E240-D1), no KEEP_RELOAD from the one before
				RA3Weapon *ra3Kept = ra3Cache ? ra3Reuse(old, set->getNth((WeaponSlotType)i), (WeaponSlotType)i) : nullptr;
				m_weapons[i] = ra3Kept != nullptr ? ra3Kept : RA3Weapon::of(TheWeaponStore->allocateNewWeapon(set->getNth((WeaponSlotType)i), (WeaponSlotType)i));
				m_weapons[i]->ra3PutSetCache(ra3SetKind, ra3SetID, ra3SetPos);	// OpenCNC (rules 4, E222 12-12, 10'-b R50-28 (2)) the slot's cache
				// OpenCNC (rules 4, E145 12-04, the weapon package one: WPN-3; claude_docs/wpnpkg_1204.md) the weapons of a Red Alert 3
				// object made with it (its first weapon set) start empty and reload first, unless InstantLoadClipOnActivate or without a
				// clip (Weapon::ra3StartNew). Later weapon sets as before (full; KEEP_RELOAD's going on from the one before): STAND-IN
				// for the original's weapons kept per slot and ordering, made empty when first needed (78B830) and keeping their state
				// after (the Tesla trooper's gun back loaded after its toggle, which reloads nothing; the toggles that reload do it at
				// the switch: RA3ToggleAbilityUpdate::ra3ReloadAll). GGC_RA3_INSTANT_CLIP_OLD=1: all full, as before. (BHR-1, the calibrations wpc1 / wpc2) with the toggles' reload
				// (GGC_RA3_TOGGLE_RELOAD_OLD unset) a weapon without a clip takes no reload from the one before: it never reloads
				// in the original (the Guardian's painter fires at once, test26 W-3-2, not after its cannon's reload)
				// (E253 12-14, WEAPON_CACHE) the substitute above: "kept per slot and ordering ... keeping their state after" made (ra3Kept);
				// (BIRTH_WEAPONS: all are made with the unit, ra3MakeAll above, so that here one is always kept; =1: a weapon never made before is made
				// now, full)
				const Bool ra3GoesOn = ra3Kept == nullptr && keepReload &&
					!(RA3Weapon::ra3ToggleReloadOn() && set->getNth((WeaponSlotType)i)->getClipSize() <= 0) &&
					old && before->getRA3Group((WeaponSlotType)i) >= 0 &&
					before->getRA3Group((WeaponSlotType)i) == set->getRA3Group((WeaponSlotType)i);
				if (ra3Kept != nullptr)
					ra3CacheNote(obj, ra3Kept, ra3Kept == old ? "kept in its slot" : "taken back");
				else if (ra3GoesOn || before != nullptr || !RA3Weapon::ra3InstantClipOn())
					m_weapons[i]->loadAmmoNow(obj);	// start 'em all with full clips.
				else
					m_weapons[i]->ra3StartNew(obj);
				if (ra3GoesOn)
					m_weapons[i]->transferNextShotStatsFrom(*old);
				// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15, 75A210 as the slot's weapon changes,
				// E2) a weapon put in the slot (new or kept) whose template has SYNC_AMMO_ON_ACTIVATE takes the rounds of the one before in its
				// slot (its RA3 group), at most its clip (Weapon::ra3SyncAmmoFrom: the Century bomber 6 / 6 -> 6 / 9 with Air Power).
				// GGC_RA3_SYNC_AMMO_OLD=1: its rounds as made (a new one full), as before
				if (old != nullptr && m_weapons[i] != old && before != nullptr && RA3Weapon::ra3SyncAmmoOn() &&
					RA3WeaponTemplate::of(set->getNth((WeaponSlotType)i)).isRA3SyncAmmoOnActivate() &&
					before->getRA3Group((WeaponSlotType)i) == set->getRA3Group((WeaponSlotType)i))
					m_weapons[i]->ra3SyncAmmoFrom(obj, *old);
				m_filledWeaponSlotMask |= (1 << i);
				m_totalAntiMask |= m_weapons[i]->getAntiMask();
				m_totalDamageTypeMask.set(m_weapons[i]->getDamageType());
				if (m_weapons[i]->isPitchLimited())
					m_hasPitchLimit = true;
				if (m_weapons[i]->isDamageWeapon())
					m_hasDamageWeapon = true;

				// no, do NOT do this; always start with the cur weapon being primary, even if there is no primary
				// weapon. this is by design, to allow us to have units that have only "spell" weapons and no
				// "normal" weapons. (srj)
				// m_curWeapon = (WeaponSlotType)i;
			}
			// (E253, WEAPON_CACHE) parked above or kept in its slot, not deleted; =1: deleted, as before
			if (!ra3Cache)
				deleteInstance(old);
		}
		m_curWeaponTemplateSet = set;
		//DEBUG_LOG(("WeaponSet::updateWeaponSet -- changed curweapon to %s",getCurWeapon()->getName().str()));
	}
}

//-------------------------------------------------------------------------------------------------
ModelConditionFlags RA3WeaponSet::getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a) const
{
	static const ModelConditionFlagType Nothing[RA3_WEAPONSLOT_COUNT] = {
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Firing[RA3_WEAPONSLOT_COUNT] = {
		MODELCONDITION_FIRING_A,
		MODELCONDITION_FIRING_B,
		MODELCONDITION_FIRING_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Betweening[RA3_WEAPONSLOT_COUNT] = {
		MODELCONDITION_BETWEEN_FIRING_SHOTS_A,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Reloading[RA3_WEAPONSLOT_COUNT] = {
		MODELCONDITION_RELOADING_A,
		MODELCONDITION_RELOADING_B,
		MODELCONDITION_RELOADING_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType PreAttack[RA3_WEAPONSLOT_COUNT] = {
		MODELCONDITION_PREATTACK_A,
		MODELCONDITION_PREATTACK_B,
		MODELCONDITION_PREATTACK_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType* Lookup[WSF_COUNT] = {
		Nothing,
		Firing,
		Betweening,
		Reloading,
		PreAttack
	};

	ModelConditionFlags flags;	// defaults to all clear

	ModelConditionFlagType f = Lookup[a][wslot];
	if (f != MODELCONDITION_INVALID)
		flags.set(f);

	static const ModelConditionFlagType Using[RA3_WEAPONSLOT_COUNT] = {
		MODELCONDITION_USING_WEAPON_A,
		MODELCONDITION_USING_WEAPON_B,
		MODELCONDITION_USING_WEAPON_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	if (a != WSF_NONE && Using[wslot] != MODELCONDITION_INVALID)
		flags.set(Using[wslot]);

	return flags;
}

//-------------------------------------------------------------------------------------------------
static Int getZeroHourVictimAntiMask(const Object* victim);

/// VICTIM_CLASSES. Before (=1, one of the older switches of the classes, Command & Conquer 3's and Kane's Wrath's): Zero Hour's classes first
static Bool ra3VictimClassesOn()
{
	const char *own = GGC_LOGIC_ENV("GGC_RA3_VICTIM_CLASSES_OLD"), *second = GGC_LOGIC_ENV("GGC_RA3_ANTI2_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(own != nullptr && own[0] == '1') && !(second != nullptr && second[0] == '1') &&
		!RA3WeaponSet::ra3AntiOld() && !RA3Locomotor::ra3SubmergeOld();
}

/// (6DDAC0) its locomotor goes on the water and keeps it up there; WATER_ANTIMASK_SWEEP (ours): not one of land and water that stands on land
static Bool swims(const Object *victim)
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(victim->getAI());
	const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	if (loco == nullptr || !loco->isRA3OnWater())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
	const Coord3D *at = victim->getPosition();
	return (old != nullptr && old[0] == '1') || (loco->getLegalSurfaces() & LOCOMOTORSURFACE_GROUND) == 0 ||
		RA3WeaponStatuses::isOn(victim, "OVER_WATER") || TheTerrainLogic->isUnderwater(at->x, at->y);
}

/** (711780, E1) the classes a weapon's masks are held against. A mine, a small missile, a ballistic missile or another projectile is that and nothing else
	(a mine: on land too). In the air: LIFTED_INTO_AIR; a vehicle or an aircraft, else infantry, else a parachute. Else under the water, on it, a building (on
	land or in the water, and no more), or on land; then infantry, else a vehicle. (Its CAVALRY counts as a vehicle in the air: none in the data) */
static Int ra3VictimClasses(const Object *victim)
{
	if (victim->isKindOf(KINDOF_MINE))
		return WEAPON_ANTI_MINE | WEAPON_ANTI_LAND;
	if (victim->isKindOf(KINDOF_SMALL_MISSILE))
		return WEAPON_ANTI_SMALL_MISSILE;
	if (victim->isKindOf(KINDOF_BALLISTIC_MISSILE))
		return WEAPON_ANTI_BALLISTIC_MISSILE;
	if (victim->isKindOf(KINDOF_PROJECTILE))
		return WEAPON_ANTI_PROJECTILE;

	const Bool infantry = victim->isKindOf(KINDOF_INFANTRY), vehicle = victim->isKindOf(KINDOF_VEHICLE);
	if (victim->isAirborneTarget())
	{
		const Int lifted = RA3WeaponStatuses::isOn(victim, "LIFTED_INTO_AIR") ? WEAPON_ANTI_LIFTED_GROUND_UNIT : 0;
		if (vehicle || victim->isKindOf(KINDOF_AIRCRAFT))
			return lifted | WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_VEHICLE;
		if (infantry)
			return lifted | WEAPON_ANTI_AIRBORNE_INFANTRY | WEAPON_ANTI_INFANTRY;
		return victim->isKindOf(KINDOF_PARACHUTE) ? lifted | WEAPON_ANTI_PARACHUTE : lifted;
	}

	Int where = WEAPON_ANTI_LAND;
	if (RA3WeaponStatuses::isOn(victim, "SUBMERGED"))
		where = WEAPON_ANTI_SUBMERGED;
	else if (RA3WeaponStatuses::isOn(victim, "SURFACED") || RA3WeaponStatuses::isOn(victim, "SURFACED_IMMOBILE") || swims(victim))
		where = WEAPON_ANTI_WATER;
	else if (victim->isKindOf(KINDOF_STRUCTURE))
	{
		const Coord3D *at = victim->getPosition();
		return WEAPON_ANTI_STRUCTURE | (TheTerrainLogic->isUnderwater(at->x, at->y) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND);
	}
	return where | (infantry ? WEAPON_ANTI_INFANTRY : vehicle ? WEAPON_ANTI_VEHICLE : 0);
}

//-------------------------------------------------------------------------------------------------
/** What a weapon must be able to target to target this victim. OpenCNC: for weapon sets with Red Alert 3's
	weapons (ra3), also Red Alert 3's class of what is not in the air (Weapon.h, WEAPON_ANTI_RA3_SURFACE):
	a building, a unit on the water, one under it, a unit on land; and infantry or vehicle. Zero Hour's weapons never have
	those bits, so what they can target does not change. */
static Int getVictimAntiMask(const Object* victim, Bool ra3 = false)
{
	if (ra3VictimClassesOn())
		return ra3VictimClasses(victim);
	Int mask = getZeroHourVictimAntiMask(victim);
	if (!ra3 || victim->isKindOf(KINDOF_PROJECTILE) || victim->isKindOf(KINDOF_SMALL_MISSILE) ||
		victim->isKindOf(KINDOF_BALLISTIC_MISSILE))
		return mask;
	// (R11.2 (3)) Red Alert 3's classes, as its data uses them: a building on land is ANTI_GROUND too (the Riptide's and
	// the dolphin's torpedoes forbid ANTI_GROUND to keep off buildings on land), one on the water ANTI_WATER; a vehicle in
	// the air is ANTI_VEHICLE too (the terror drone forbids ANTI_AIRBORNE_VEHICLE to keep off aircraft), infantry
	// ANTI_INFANTRY. GGC_RA3_ANTI_OLD=1: as before (a building only ANTI_STRUCTURE, the air nothing more)
	const Bool old = RA3WeaponSet::ra3AntiOld();
	// (R11.2 (4)) as the original's code has them (IDA round 5, 0x711780): in the air a vehicle or an aircraft is
	// AIRBORNE_VEHICLE and VEHICLE, else infantry AIRBORNE_INFANTRY and INFANTRY; one lifted (LIFTED_INTO_AIR) also
	// LIFTED_GROUND_UNIT; a building no INFANTRY or VEHICLE; on the ground INFANTRY, else VEHICLE (not both).
	// GGC_RA3_ANTI2_OLD=1: as R11.2 (3)
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_ANTI2_OLD") && GGC_LOGIC_ENV("GGC_RA3_ANTI2_OLD")[0] == '1';
	if (victim->isAirborneTarget())
	{
		if (!old && !old2)
		{
			static const Int LIFTED = RA3WeaponStatuses::statusIndex("LIFTED_INTO_AIR");
			if (RA3WeaponStatuses::isOn(victim, LIFTED))
				mask |= WEAPON_ANTI_LIFTED_GROUND_UNIT;
			if (victim->isKindOf(KINDOF_VEHICLE) || victim->isKindOf(KINDOF_AIRCRAFT))
				mask = (mask & ~(WEAPON_ANTI_AIRBORNE_INFANTRY | WEAPON_ANTI_PARACHUTE)) | WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_VEHICLE;
			else if (victim->isKindOf(KINDOF_INFANTRY))
				mask |= WEAPON_ANTI_AIRBORNE_INFANTRY | WEAPON_ANTI_INFANTRY;
		}
		else if (!old)
		{
			if (victim->isKindOf(KINDOF_INFANTRY))
				mask |= WEAPON_ANTI_INFANTRY;
			if (victim->isKindOf(KINDOF_VEHICLE))
				mask |= WEAPON_ANTI_VEHICLE;
		}
		return mask;
	}
	const Coord3D *pos = victim->getPosition();
	// (R11.2 (6)) under the water, on it, a building, on land, as the original has them (0x711780): SUBMERGED its status
	// (the submarines' locomotors set it, Locomotor::handleBehaviorZ); on the water its status SURFACED or
	// SURFACED_IMMOBILE, or its locomotor is a water one (Locomotor::isRA3OnWater); else a building (on land or on the
	// water); else on land. Then infantry, or a vehicle. GGC_RA3_SUBMERGE_OLD=1: by its height and the ground under it
	if (!old && !old2 && !RA3Locomotor::ra3SubmergeOld())
	{
		static const Int SUBMERGED = RA3WeaponStatuses::statusIndex("SUBMERGED");
		static const Int SURFACED = RA3WeaponStatuses::statusIndex("SURFACED");
		static const Int SURFACED_IMMOBILE = RA3WeaponStatuses::statusIndex("SURFACED_IMMOBILE");
		static const Int OVER_WATER_ST = RA3WeaponStatuses::statusIndex("OVER_WATER");
		const char *waterAntiOld = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
		const Bool waterAntiFix = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(waterAntiOld != nullptr && waterAntiOld[0] == '1');
		const AIUpdateInterface *ai = victim->getAI();
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
		const RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		const Bool posIsWater = TheTerrainLogic && pos && TheTerrainLogic->isUnderwater(pos->x, pos->y);
		const Bool locoOnWaterNow = (loco && loco->isRA3OnWater()) &&
			(!waterAntiFix || posIsWater || RA3WeaponStatuses::isOn(victim, OVER_WATER_ST) ||
			 (loco->getLegalSurfaces() & LOCOMOTORSURFACE_GROUND) == 0);
		if (RA3WeaponStatuses::isOn(victim, SUBMERGED))
			mask |= WEAPON_ANTI_SUBMERGED;
		else if (RA3WeaponStatuses::isOn(victim, SURFACED) || RA3WeaponStatuses::isOn(victim, SURFACED_IMMOBILE) ||
		         locoOnWaterNow)
			mask |= WEAPON_ANTI_WATER;
		else if (victim->isKindOf(KINDOF_STRUCTURE))
			return mask | WEAPON_ANTI_STRUCTURE |
			       (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND);
		else
			mask |= WEAPON_ANTI_LAND;
		if (victim->isKindOf(KINDOF_INFANTRY))
			mask |= WEAPON_ANTI_INFANTRY;
		else if (victim->isKindOf(KINDOF_VEHICLE))
			mask |= WEAPON_ANTI_VEHICLE;
		return mask;
	}
	if (victim->isKindOf(KINDOF_STRUCTURE))
	{
		mask |= WEAPON_ANTI_STRUCTURE;
		if (!old)
			mask |= TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
		if (!old && !old2)
			return mask;
	}
	else if (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y))
	{
		// (R5.6) under the surface (a submarine down at its depth: Object's height is above the sea), else on it
		const Real RA3_SUBMERGED_DEPTH = 10.0f;
		mask |= victim->getHeightAboveTerrain() < -RA3_SUBMERGED_DEPTH ? WEAPON_ANTI_SUBMERGED : WEAPON_ANTI_WATER;
	}
	else
		mask |= WEAPON_ANTI_LAND;
	if (victim->isKindOf(KINDOF_INFANTRY))
		mask |= WEAPON_ANTI_INFANTRY;
	if (victim->isKindOf(KINDOF_VEHICLE) && (old || old2 || !victim->isKindOf(KINDOF_INFANTRY)))
		mask |= WEAPON_ANTI_VEHICLE;
	return mask;
}

//-------------------------------------------------------------------------------------------------
/// (GGC_RA3_VICTIM_CLASSES_OLD=1, Command & Conquer 3's games) Zero Hour's
static Int getZeroHourVictimAntiMask(const Object* victim)
{
	if( victim->isKindOf( KINDOF_SMALL_MISSILE ) )
	{
		//All missiles are also projectiles!
		return WEAPON_ANTI_SMALL_MISSILE;
	}
	else if( victim->isKindOf( KINDOF_BALLISTIC_MISSILE ) )
	{
		return WEAPON_ANTI_BALLISTIC_MISSILE;
	}
	else if( victim->isKindOf( KINDOF_PROJECTILE ) )
	{
		return WEAPON_ANTI_PROJECTILE;
	}
	else if( victim->isKindOf( KINDOF_MINE ) || victim->isKindOf( KINDOF_DEMOTRAP ) )
	{
		return WEAPON_ANTI_MINE | WEAPON_ANTI_GROUND;
	}
	else if( victim->isAirborneTarget() )
	{
		if( victim->isKindOf( KINDOF_VEHICLE ) )
		{
			return WEAPON_ANTI_AIRBORNE_VEHICLE;
		}
		else if( victim->isKindOf( KINDOF_INFANTRY ) )
		{
			return WEAPON_ANTI_AIRBORNE_INFANTRY;
		}
		else if( victim->isKindOf( KINDOF_PARACHUTE ) )
		{
			return WEAPON_ANTI_PARACHUTE;
		}
		else if( !victim->isKindOf( KINDOF_UNATTACKABLE ) )
		{
			DEBUG_CRASH( ("Object %s is being targeted as airborne, but is not infantry, nor vehicle. Is this legit? -- tell Kris", victim->getTemplate()->getName().str() ) );
		}
		return 0;
	}
	else
	{
		return WEAPON_ANTI_GROUND;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::antiMaskTakes(Int antiMask, const Object *victim, Int forbiddenMask)
{
	if (ra3AntiOld())
		forbiddenMask = 0;
	return victim && antiAllows(antiMask, forbiddenMask,
	                            getVictimAntiMask(victim, ((antiMask | forbiddenMask) & WEAPON_ANTI_RA3_SURFACE) != 0));
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponSet::victimAntiMask(const Object *victim, Bool ra3)
{
	return victim ? getVictimAntiMask(victim, ra3) : 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::ra3AntiOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_ANTI_OLD") && GGC_LOGIC_ENV("GGC_RA3_ANTI_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::ra3ChoiceOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD") && GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD")[0] == '1';
	return old;
}

Bool RA3WeaponSet::ra3FriendWeaponTargetOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FRIEND_WEAPON_TARGET_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool RA3WeaponSet::ra3ForceAttackFriendOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FORCE_ATTACK_FRIEND_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool RA3WeaponSet::ra3ForceAttackHoverClickOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FORCE_ATTACK_HOVER_CLICK_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool RA3WeaponSet::ra3IsTargetForceAttacked(const Object *source, const Object *victim)
{
	if (!ra3ForceAttackFriendOn() || source == nullptr)
		return FALSE;
	if (!ra3IsSourceForceAttacking(source, FALSE))
		return FALSE;
	if (!ra3ForceAttackHoverClickOn())
		return TRUE;
	// (6FB7D0, E1) the unit alone is asked, not the target. GGC_RA3_FORCE_ANY_TARGET_OLD=1: only the one it is at, or was given
	if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_FORCE_ANY_TARGET_OLD")))
		return TRUE;
	const AIUpdateInterface *ai = source->getAI();
	if (!ai)
		return TRUE;
	// WEAPON_RECORD (833580, 6FB7D0; E1): by force it is only at what its record is at, or was given
	const RA3AIUpdateInterface *own = RA3AIUpdateInterface::ra3WeaponRecordOn() ? RA3AIUpdateInterface::fromAI(const_cast<AIUpdateInterface *>(ai)) : nullptr;
	if (const RA3TargetRecord *record = own != nullptr ? own->ra3TargetRecord() : nullptr)
		return victim != nullptr && (victim == ai->getCurrentVictim() || victim == record->given(TRUE));
	return victim != nullptr && (victim == ai->getCurrentVictim() || victim == const_cast<AIUpdateInterface *>(ai)->getGoalObject());
}

/// (831410, TURRET_AIMPOINT) the weapon a slot has in use: the current one when it is that slot's, else what the slot would take for that
/// target (not asked of one that picks at random: that draws), else its first
const RA3Weapon *RA3WeaponSet::ra3WeaponInUseOf(Int slotId, const Object *owner, const Object *victim) const
{
	if (m_curWeaponTemplateSet == nullptr)
		return nullptr;
	if (m_weapons[m_curWeapon] != nullptr && getRA3SlotIdOf(m_curWeapon) == slotId)
		return m_weapons[m_curWeapon];
	const RA3Weapon *first = nullptr;
	Int firstSlot = -1, several = 0;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr && getRA3SlotIdOf((WeaponSlotType)i) == slotId && several++ == 0)
		{
			first = m_weapons[i];
			firstSlot = i;
		}
	if (several < 2 || victim == nullptr || m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)firstSlot) == RA3_SELECT_AT_RANDOM)
		return first;
	Bool found = FALSE;
	const AIUpdateInterface *ai = owner->getAI();
	const Int slot = ra3ChooseInGroup(m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)firstSlot), owner, victim,
		ai != nullptr ? ai->getLastCommandSource() : CMD_FROM_AI, found);
	return found && slot >= 0 ? m_weapons[slot] : first;
}

Bool RA3WeaponSet::ra3IsSourceForceAttacking(const Object *source, Bool explicitForced)
{
	if (!ra3ForceAttackFriendOn())
		return FALSE;
	if (explicitForced)
		return TRUE;
	if (source != nullptr && source->isKindOf(KINDOF_PROJECTILE))
	{
		ObjectID launcherID = source->getProducerID();
		for (BehaviorModule **u = const_cast<Object *>(source)->getBehaviorModules(); u && *u; ++u)
			if (ProjectileUpdateInterface *pui = (*u)->getProjectileUpdateInterface())
			{
				if (pui->projectileGetLauncherID() != INVALID_ID)
					launcherID = pui->projectileGetLauncherID();
				break;
			}
		source = (launcherID != INVALID_ID && TheGameLogic) ? TheGameLogic->findObjectByID(launcherID) : nullptr;
	}
	if (source == nullptr)
		return FALSE;
	if (RA3WeaponStatuses::isOn(source, "FORCE_ATTACKING"))
		return TRUE;
	// GROUND_FORCED (6FB7D0, 6017A0; E1 + E2) that status alone: only the two states of a forced attack on an object put it on (7EE650, 7F6040). The states of an
	// attack on a place do not (801AA0, 7EE570), and no state its machine is in itself says so (vt+60: 76C230). So a shot at the ground hurts
	// its own side only with a weapon whose RadiusDamageAffects has ALLIES. GGC_RA3_GROUND_FORCED_OLD=1: an attack on a place is by force too
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GROUND_FORCED_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return FALSE;
	const AIUpdateInterface *ai = source->getAI();
	return ai != nullptr && (ai->getAIStateType() == AI_FORCE_ATTACK_OBJECT || ai->getAIStateType() == AI_ATTACK_POSITION);
}

static Bool weaponTakes(const RA3Weapon *weapon, const Object *source, const Object *victim, Bool isForced = FALSE);

/// CHOICE_PREFIRE: 79B8D0 has a weapon in its states 0 and 1 (Ready, PreFire) as ready. Before (=1): the state 0 alone, so one that had
/// begun to aim lost to another that had not
static Bool ra3ReadyForChoice(const RA3Weapon *weapon)
{
	const WeaponStatus status = weapon->getStatus();
	if (status == READY_TO_FIRE)
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHOICE_PREFIRE_OLD");
	return status == PRE_ATTACK && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (5)) Red Alert 3: what one of its weapon slots chooses (IDA round 5: 0x79B8D0, 0x712FE0, 0x6DED20, 0x6F8B60).
	The candidates are the slot's weapons, in their Ordering, that can target the victim (its classes, its nuggets:
	weaponTakes). Those at least their minimum range (MinimumAttackRange - 5) away that are ready (for a slot without
	AllowInterleavedFiring: not out of ammo) come first; the others only when there is none of those. Among them, by
	the slot's WeaponChoiceCriteria: MOST_DAMAGE and GRAB_OVER_DAMAGE (which compare whether they can target it, not
	their damage: the last one), LONGEST_RANGE (the longest attack range; a tie: the first), LEAST_MOVEMENT (the least
	way to go to be in range: too far, too near, a MeleeWeapon the whole distance; a tie: the last), SELECT_AT_RANDOM (a
	random score; a tie: the first), USE_WEAPONSET_DEFAULT_CRITERIA (none of these: the first). None: the slot's first. */
//-------------------------------------------------------------------------------------------------
/// PLACE_CHOICE. Before (=1, and Command & Conquer 3's and Kane's Wrath's): by the criteria as at an object, where a tie goes to the last one
static Bool ra3PlaceChoiceOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PLACE_CHOICE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// PLACE_STATUS (725530, E1): the statuses a weapon needs are not asked here but of its request (759DF0): one that may not fire now is still
/// chosen, and does not fire. Before (=1): the next one that may
static Bool ra3PlaceStatusOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PLACE_STATUS_OLD");
	return ra3PlaceChoiceOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (725530, E1 + E2) what a slot takes to fire at a place: the first of its weapons, in their Ordering, that may: not out of ammo for good, no
	MeleeWeapon, one that attacks what is on the ground. Two criteria compare them: PREFER_LONGEST_RANGE, the longest reach (a tie: the first);
	PREFER_LEAST_MOVEMENT, the least way to go to be in range (a tie: the last). -1: none may. place: nullptr, not known: as from where it is */
Int RA3WeaponSet::ra3ChooseForPlace(Int group, const Object *obj, const Coord3D *place) const
{
	const Coord3D &own = *obj->getPosition();
	const Coord3D at = place != nullptr ? *place : own;
	Int best = -1;
	Real score = 0.0f;
	const Bool anyStatus = ra3PlaceStatusOn();
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		const RA3Weapon *weapon = m_weapons[i];
		if (weapon == nullptr || m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != group ||
			(!anyStatus && !weapon->getTemplate()->ra3ChoiceStatusAllows(obj)))
			continue;
		if (weapon->ra3PickSkipsEmpty() || weapon->getTemplate()->isRA3MeleeWeapon() ||
			(weapon->getAntiMask() & (WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND)) == 0)
			continue;

		const Int criteria = m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i);
		if (criteria != RA3_PREFER_LONGEST_RANGE && criteria != RA3_PREFER_LEAST_MOVEMENT)
			return i;
		const Real reach = weapon->getRA3Reach(obj, at.z - own.z);
		if (criteria == RA3_PREFER_LONGEST_RANGE)
		{
			if (reach > score)
			{
				best = i;
				score = reach;
			}
			continue;
		}
		const Real away = sqrtf(sqr(own.x - at.x) + sqr(own.y - at.y) + sqr(own.z - at.z)), least = weapon->getTemplate()->getRA3MinimumAttackRange();
		const Real way = away < least ? least - away : away > reach ? away - reach : 0.0f;
		if (best < 0 || way <= score)
		{
			best = i;
			score = way;
		}
	}
	return best;
}

/// CHOICE_ONCE. Before (=1, and Command & Conquer 3's and Kane's Wrath's): chosen each time it is asked, and so in a slot without
/// AllowInterleavedFiring a weapon that reloads had to count as ready, not to be swapped
Bool RA3WeaponSet::ra3ChoiceOnceOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHOICE_ONCE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Int RA3WeaponSet::ra3ChooseInGroup(Int group, const Object *obj, const Object *victim, CommandSourceType cmdSource, Bool &found) const
{
	found = FALSE;
	Int first = -1;
	if (!m_curWeaponTemplateSet || !obj || !victim)
		return -1;
	Int best[2] = { -1, -1 };     // [0]: ready and not too near, [1]: the others
	Real score[2] = { 0.0f, 0.0f };
	const Coord3D *a = obj->getPosition(), *b = victim->getPosition();
	const Real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
	const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
	Int criteria = RA3_PREFER_MOST_DAMAGE;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != group)
			continue;
		const RA3Weapon *weapon = m_weapons[i];
		if (!weapon)
			continue;
		// OpenCNC (rules 4, E275 12-18, FIRE_STATUS: WPN-6, 6FEB30, E1 + E2) both 79B8D0 candidate pick and 712FE0 fallback require
		// RequiredFiringObjectStatus all held and ForbiddenFiringObjectStatus all clear (e.g. Jet Tengu ground gun forbids AIRBORNE_TARGET)
		if (!weapon->getTemplate()->ra3ChoiceStatusAllows(obj))
			continue;
		if (first < 0)
			first = i;
		criteria = m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i);
		// weapon not allowed to be specified via this command source (the engine's)
		const CommandSourceMask okSrcs = m_curWeaponTemplateSet->getNthCommandSourceMask((WeaponSlotType)i);
		if ((okSrcs & (1 << cmdSource)) == 0 && !(okSrcs & CMD_DEFAULT_SWITCH_WEAPON))
			continue;
		// OpenCNC (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8 AMMO_PICK: R49-07 = R49A-24, 79B8D0 79BA6E-79BA93: a weapon whose
		// machine is in 4 (6DED70) is a candidate only with AutoReloadsClip AUTO (+0xB8 0, R50-38) and IdleAfterFiringDelaySeconds < 0, E2)
		// one out of ammo, not AUTO, is left out once its last shot's Fire is over (4), not from the shot on (the original's 2 till then). The
		// AUTO half is not reachable (an AUTO weapon never rests in 4: 75A540 -> 5 at once, R50-38 E2; ours reloads at once): not read, its
		// IdleAfterFiringDelaySeconds not imported. GGC_RA3_AMMO_PICK_OLD=1: from the shot on, as before
		if (RA3Weapon::ra3AmmoPickOn())
		{
			if (weapon->ra3PickSkipsEmpty())
				continue;
		}
		else
		if (weapon->getStatus() == OUT_OF_AMMO && !weapon->getAutoReloadsClip())
			continue;
		if (!weaponTakes(weapon, obj, victim, ra3IsTargetForceAttacked(obj, victim)))
			continue;
		const Bool ready = m_curWeaponTemplateSet->isNoInterleavedFiring() && !ra3ChoiceOnceOn() ? weapon->getStatus() != OUT_OF_AMMO
		                                                                    : ra3ReadyForChoice(weapon);
		const Int bucket = dist >= weapon->getTemplate()->getRA3MinimumAttackRange() && ready ? 0 : 1;
		const Real maxRange = weapon->getAttackRange(obj);
		Real v = 0.0f;
		Bool take = FALSE;
		switch (criteria)
		{
			case RA3_PREFER_MOST_DAMAGE:
			case RA3_PREFER_GRAB_OVER_DAMAGE:
				v = 1.0f;
				take = best[bucket] < 0 || v >= score[bucket];
				break;
			case RA3_PREFER_LONGEST_RANGE:
				v = maxRange;
				take = best[bucket] < 0 ? v > 0.0f : v > score[bucket];
				break;
			case RA3_PREFER_LEAST_MOVEMENT:
			{
				const Real minRange = weapon->getTemplate()->getRA3MinimumAttackRange();
				if (weapon->getTemplate()->isRA3MeleeWeapon())
					v = dist;
				else if (minRange > dist)
					v = minRange - dist;
				else if (dist > maxRange)
					v = dist - maxRange;
				// (E253 12-14, comments only: R51-71 = r51_result_C, 79BC7D-79BCAB, "jb" skipped = new <= best takes it, E2) a tie to the later
				// one: the original's (E245-D5: the Hammer's leeched weapon first)
				take = best[bucket] < 0 || v <= score[bucket];
				break;
			}
			case RA3_SELECT_AT_RANDOM:
				v = GameLogicRandomValueReal(0.0f, 1.0f);
				take = best[bucket] < 0 ? v > 0.0f : v > score[bucket];
				break;
			default:
				break;
		}
		if (take)
		{
			best[bucket] = i;
			score[bucket] = v;
		}
	}
	if (best[0] >= 0 || best[1] >= 0)
	{
		found = TRUE;
		return best[0] >= 0 ? best[0] : best[1];
	}
	return first;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8 INTERLEAVE_PICK: R49-15 (1) = r49_result_B 3-1 (R49B-7), 78B5F0
	(bz32.c, E1); 78B651-78B65C (bz32.asm, E2): call 6DED70 / test eax / jz -> the current one, so a remembered weapon not the current one
	is kept only while it is NOT Ready (r49's "6DED70 says it is usable" the other way round); 7AD200 calls it per slot after its machines
	are pushed, before 759DF0 (R49B-11)) WeaponSet.h. The slot's +20 (the current index) = our current weapon as the AI chose it
	(79B8D0: chooseBestWeaponForTarget); +24 the remembered one (m_ra3IlMem). The slot = the current weapon's RA3 group, only
	those on the current weapon's turret (or none); FIRST_AVAILABLE always (RANDOM, the XSD's default and the infiltrator's: with the
	game's data at most one Ready candidate here, Rand_rangeInt(0, 0) draws nothing, R45A-12 / RANDINT_EQ: the same); slot vt+44 (asked
	first, false: no request): the slot has a weapon (6DBEA0), as below. The pick asks; whether it fires is the request's own test (759DF0: range, aim, the view) */
// (E253 12-14, comments only: the 51st round) the slot = the current weapon's group on its turret: the original's (R51-70 = r51_result_C
// R51-70: 78B5F0 walks +0x94, each Ordering's one whose condition passed, 776800 empties the others, E2 + E1; our weapon set is chosen by
// its statuses and upgrades already: E245-D1); slot vt+44 is 6DBEA0 "the slot has a weapon" (R51-82 = R51E-12,
// cmp byte [ecx+0A4h],0 / setg, E2): ours picks nothing from an empty slot either, equivalent. FIRST_AVAILABLE
// always stays one (E240-D3). Its place in the round: AIUpdate.cpp (E253, INTERLEAVE_PICK_AFTER: ra3InterleaveRepick)
//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::ra3InterleavePick(const Object *obj)
{
	m_ra3IlRestore = -1;
	m_ra3IlPicked = -1;
	m_ra3IlBefore = -2;    // (E253, INTERLEAVE_PICK_AFTER) not run yet
	if (obj == nullptr || m_curWeaponTemplateSet == nullptr || !m_curWeaponTemplateSet->hasRA3Groups() || !isRA3InterleavedFiring() ||
		isCurWeaponLocked() || !RA3Weapon::ra3InterleavePickOn())
		return;
	const Int cur = (Int)m_curWeapon;
	if (cur < 0 || cur >= RA3_WEAPONSLOT_COUNT || m_weapons[cur] == nullptr || !m_weapons[cur]->getTemplate()->hasRA3Times())
		return;
	const Int group = m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)cur);
	const AIUpdateInterface *ai = obj->getAI();
	const WhichTurretType tur = ai != nullptr ? ai->getWhichTurretForWeaponSlot((WeaponSlotType)cur, nullptr) : TURRET_INVALID;
	auto inSlot = [&](Int i) -> Bool
	{
		if (i < 0 || i >= RA3_WEAPONSLOT_COUNT || m_weapons[i] == nullptr || !m_weapons[i]->getTemplate()->hasRA3Times() ||
			m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != group)
			return FALSE;
		return (ai != nullptr ? ai->getWhichTurretForWeaponSlot((WeaponSlotType)i, nullptr) : TURRET_INVALID) == tur;
	};
	m_ra3IlBefore = m_ra3IlMem;    // (E253, INTERLEAVE_PICK_AFTER) where this pick starts from
	// 78B614: none remembered -> the current one
	if (m_ra3IlMem < 0)
		m_ra3IlMem = cur;
	const Int mem = m_ra3IlMem;
	Int pick = -1;
	// 78B622-78B666: the remembered one there, not in its Reload, and the current one or not Ready (or mid-clip burst:
	// Retail 0x0078B5F0 checks `v3 != v2 && !Slot_or999(v5)`, where Slot_or999 != 0 whenever a multi-round clip weapon
	// like Hammer Tank's Leech_AutoCannon ClipSize=5 has fired >=1 round in its current clip and is in state 0 between shots!)
	const char *hammerIlOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_INTERLEAVE_OLD");
	const Bool keepMidClip = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hammerIlOld != nullptr && hammerIlOld[0] == '1');
	if (inSlot(mem))
	{
		const RA3Weapon *mw = m_weapons[mem];
		const Int s = mw->ra3MachineStateNow();
		const Int clipCap = mw->getTemplate() ? mw->getTemplate()->getClipSize() : 0;
		// INTERLEAVE_KEEP (78B5F0 asks the state alone; 6DC1F0: a CoolDown that is over goes straight on to the PreFire or the Fire while the shot
		// is asked for, else to Ready; E1). Ours goes by Ready: such a one is kept, only while asked. Before (=1): asked or not
		const char *keepOld = GGC_LOGIC_ENV("GGC_RA3_INTERLEAVE_KEEP_OLD");
		const UnsignedInt now = TheGameLogic->getFrame();
		const Bool asked = Sage::tiberiumGame() || (keepOld != nullptr && keepOld[0] == '1') || mw->ra3RequestedAt(now) || (now > 0 && mw->ra3RequestedAt(now - 1));
		const Bool midClip = keepMidClip && asked && clipCap > 1 && mw->getRemainingAmmo() > 0 && (Int)mw->getRemainingAmmo() < clipCap;
		if (s != 5 && (mem == cur || s != 0 || midClip))
			pick = mem;
	}
	// 78B668-78B68E: else the current one when Ready
	if (pick < 0 && m_weapons[cur]->ra3MachineStateNow() == 0)
		pick = cur;
	// 78B6B5 on: else (style 0, FIRST_AVAILABLE) the first Ready one of the slot's
	if (pick < 0)
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT && pick < 0; ++i)
			if (inSlot(i) && m_weapons[i]->ra3MachineStateNow() == 0)
				pick = i;
	// LABEL_23 / LABEL_52: +24 = the pick, or 5 (none)
	m_ra3IlMem = pick;
	static const Bool s_log = getenv("GGC_RA3_INTERLEAVE_LOG") != nullptr && getenv("GGC_RA3_INTERLEAVE_LOG")[0] == '1';
	if (s_log && (pick != cur || mem != cur))
		fprintf(stderr, "[interleave] f%u %u %s: the pick (78B5F0) %s (slot %d; the current %s, state %d; remembered %d)\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
			pick >= 0 ? m_weapons[pick]->getName().str() : "none", pick, m_weapons[cur]->getName().str(),
			m_weapons[cur]->ra3MachineStateNow(), mem);
	if (pick >= 0 && pick != cur)
	{
		m_ra3IlRestore = cur;
		m_ra3IlPicked = pick;
		m_curWeapon = (WeaponSlotType)pick;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::ra3InterleaveRestore()
{
	if (m_ra3IlRestore >= 0 && (Int)m_curWeapon == m_ra3IlPicked)
		m_curWeapon = (WeaponSlotType)m_ra3IlRestore;
	m_ra3IlRestore = -1;
	m_ra3IlPicked = -1;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER) WeaponSet.h; GGC_RA3_INTERLEAVE_PICK_AFTER_OLD=1: nothing (the
/// first pick only, before the PreFire step: E240-D4's STAND-IN, as before)
void RA3WeaponSet::ra3InterleaveRepick(const Object *obj)
{
	if (m_ra3IlBefore == -2 || !RA3Weapon::ra3InterleavePickAfterOn())
		return;
	if (m_ra3IlRestore >= 0 && (Int)m_curWeapon == m_ra3IlPicked)
		m_curWeapon = (WeaponSlotType)m_ra3IlRestore;
	m_ra3IlMem = m_ra3IlBefore;
	ra3InterleavePick(obj);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON) WeaponSet.h
void RA3WeaponSet::ra3ClearMarks(ObjectID armor)
{
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr && m_weapons[i]->ra3MarkTo(nullptr) == armor)
			m_weapons[i]->ra3MarkSet(INVALID_ID, 0);
	for (RA3Weapon *w : m_ra3Cache)
		if (w->ra3MarkTo(nullptr) == armor)
			w->ra3MarkSet(INVALID_ID, 0);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28 = R52-46, 7AD288-7AD2CB, E2 + E3) WeaponSet.h
void RA3WeaponSet::ra3ParkedStep(const Object *obj)
{
	if (obj == nullptr || !RA3Weapon::ra3ParkedStepOn())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (RA3Weapon *w : m_ra3Cache)
	{
		if (w->ra3EnterDueFrame() != 0 && now >= w->ra3EnterDueFrame())
		{
			RA3Weapon::ra3ParkedEnter(w, obj);
			ra3CacheNote(obj, w, "parked, its Fire over: stepped");
		}
		w->ra3ParkedReadyMark(obj);
	}
}

UnsignedInt RA3WeaponSet::ra3ParkedEnterPending() const
{
	UnsignedInt soonest = 0;
	if (RA3Weapon::ra3ParkedStepOn())
		for (const RA3Weapon *w : m_ra3Cache)
		{
			if (w->ra3EnterDueFrame() != 0 && (soonest == 0 || w->ra3EnterDueFrame() < soonest))
				soonest = w->ra3EnterDueFrame();
			const UnsignedInt readyDue = w->ra3ParkedReadyDueFrame();
			if (readyDue != 0 && (soonest == 0 || readyDue < soonest))
				soonest = readyDue;
		}
	return soonest;
}

RA3Weapon *RA3WeaponSet::ra3ParkedTake(const AsciiString &name, std::vector<RA3Weapon *> &taken)
{
	if (!RA3Weapon::ra3ParkedStepOn())
		return nullptr;
	for (RA3Weapon *w : m_ra3Cache)
	{
		if (!(w->getName() == name))
			continue;
		Bool had = FALSE;
		for (const RA3Weapon *t : taken)
			had = had || t == w;
		if (had)
			continue;
		taken.push_back(w);
		return w;
	}
	return nullptr;
}

Int RA3WeaponSet::ra3ShotsFiredAtTarget(const Object *victim, const Coord3D *pos) const
{
	Int total = 0;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr)
			total += m_weapons[i]->ra3ShotsAtTarget(victim, pos);
	// PARKED_SHOTS: a parked weapon keeps its own count (75A210) but 6F8A80 adds only those now in the slots (+148; E1). Before (=1): all
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PARKED_SHOTS_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return total;
	for (const RA3Weapon *w : m_ra3Cache)
		if (w != nullptr)
			total += w->ra3ShotsAtTarget(victim, pos);
	return total;
}

void RA3WeaponSet::ra3LeftAimAll()
{
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr)
			m_weapons[i]->ra3LeftAim();
	for (RA3Weapon *w : m_ra3Cache)
		if (w != nullptr)
			w->ra3LeftAim();
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::ra3AbleSetGateOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ABLE_SET_GATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3WeaponSet::ra3CarriedReachOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CARRIED_REACH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::ra3ReachOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_REACH_OLD") && GGC_LOGIC_ENV("GGC_RA3_REACH_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::antiAllows(Int antiMask, Int forbiddenMask, Int victimMask)
{
	if (ra3AntiOld())
		forbiddenMask = 0;
	return (antiMask & victimMask) != 0 && (forbiddenMask & victimMask) == 0;
}

//-------------------------------------------------------------------------------------------------
/// ATTACK_REFUSED. Before (=1, and Command & Conquer 3's and Kane's Wrath's): none of the three
static Bool ra3AttackRefusedOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ATTACK_REFUSED_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** (R11.2 (3)) whether a weapon may target the victim: one of its RequiredAntiMask classes, none of its ForbiddenAntiMask
	ones (Red Alert 3), and, for Red Alert 3's weapons, not every one of its effects refusing it */
static Bool weaponHits(const RA3Weapon *weapon, const Object *source, const Object *victim, Bool isForced)
{
	const Int anti = weapon->getAntiMask(), forbidden = RA3WeaponSet::ra3AntiOld() ? 0 : weapon->getForbiddenAntiMask();
	const Int mask = getVictimAntiMask(victim, ((anti | forbidden) & WEAPON_ANTI_RA3_SURFACE) != 0);
	// (747260, E1) a weapon that a black hole armor draws (its +60) fires at whatever class of target
	const Bool drawn = ra3AttackRefusedOn() && weapon->ra3MarkTo(nullptr) != INVALID_ID;
	if (!drawn && !RA3WeaponSet::antiAllows(anti, forbidden, mask))
		return false;
	return !weapon->getTemplate()->ra3EffectsRefuse(victim, source, 0, isForced);
}

static Bool weaponTakes(const RA3Weapon *weapon, const Object *source, const Object *victim, Bool isForced)
{
	return weapon->getTemplate()->ra3ChoiceStatusAllows(source) && weaponHits(weapon, source, victim, isForced);
}

Bool RA3WeaponSet::ra3CanHit( const RA3Weapon *weapon, const Object *source, const Object *victim )
{
	return weaponHits( weapon, source, victim, ra3IsTargetForceAttacked( source, victim ) );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM / SLOT_BODY_AIM: R51-29 = R51C-29-3, 759DF0 asks its slot's aim
	before the request, 759FE9-759FF5 slot vt+0x40, E2; a turret slot's 6DBFF0 -> 835540 (its turret machine in 3 or 10 at this target), a
	base slot's 712EE0 (the body's angle to the target within max(AcceptableAimDelta, 0.035), 0.3 HELD), E2 + E1; skipped (759FBD-759FE7) for
	an INFANTRY one INSIDE_GARRISON or a HORDE one (no such KindOf in ours, none in the data)) an independent slot's weapon may fire at victim:
	a slot turret aims its slot (RA3AIUpdateInterface::ra3SlotTurretAimedAt); else a hardpoint's slot (RA3SlotOf ... HARDPOINT) when the body
	faces the victim (SLOT_BODY_AIM); else (a turret slot without a turret of its own: past the third; an older import with no RA3SlotOf)
	as before. GGC_RA3_SLOT_TURRET_AIM_OLD=1 (and rules 3): as before; GGC_RA3_SLOT_BODY_AIM_OLD=1: the hardpoints' slots as before.
	GGC_RA3_SLOT_TURRET_LOG=1: [slotturret] for each test made (prints only) */
//-------------------------------------------------------------------------------------------------
static Bool ra3SlotAimPasses(const RA3WeaponTemplateSet *set, Object *source, Int slot, const RA3Weapon *weapon, const Object *victim)
{
	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": SCAN, R52A-22) a slot turret's own target's round
	// (RA3AIUpdateInterface::ra3FireSlotTurretsOwn): that turret's slot alone
	if (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 &&
			(set == nullptr || set->getRA3SlotId((WeaponSlotType)slot) != RA3AIUpdateInterface::s_ra3OnlySlotTurret))
		return FALSE;
	if (set == nullptr || !RA3TurretAI::ra3SlotTurretsOn())
		return TRUE;
	if (source->isKindOf(KINDOF_INFANTRY) && RA3WeaponStatuses::isOn(source, "INSIDE_GARRISON"))
		return TRUE;
	static const Bool s_log = getenv("GGC_RA3_SLOT_TURRET_LOG") != nullptr && getenv("GGC_RA3_SLOT_TURRET_LOG")[0] == '1';
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(source);
	if (ai != nullptr && ai->ra3HasSlotTurretFor((WeaponSlotType)slot))
	{
		const Bool aimed = ai->ra3SlotTurretAimedAt((WeaponSlotType)slot, victim);
		if (s_log)
			fprintf(stderr, "[slotturret] f%u %u %s: slot %d (RA3 slot %d) %s at %u: its turret %s\n", TheGameLogic->getFrame(),
				(unsigned)source->getID(), source->getTemplate()->getName().str(), slot, set->getRA3SlotId((WeaponSlotType)slot),
				weapon->getName().str(), (unsigned)victim->getID(), aimed ? "aimed: fires" : "not aimed: held");
		return aimed;
	}
	if (ai != nullptr && !set->isRA3HardpointSlot((WeaponSlotType)slot) && RA3AIUpdateInterface::rauMultiTurretOn(source))
		return ai->ra3MainTurretSlotAimedAt((WeaponSlotType)slot, victim);
	const char *bodyOld = GGC_LOGIC_ENV("GGC_RA3_SLOT_BODY_AIM_OLD");
	if (!set->isRA3HardpointSlot((WeaponSlotType)slot) || (bodyOld != nullptr && bodyOld[0] == '1'))
		return TRUE;
	Real tolerance = weapon->getAimDelta();
	if (tolerance < 0.035f)
		tolerance = 0.035f;
	// (as RA3FsmTable's bodyAimed, E148 HELD: 712EE0's 0.30 with the owner HELD)
	const char *heldOld = GGC_LOGIC_ENV("GGC_RA3_HELD_BODYAIM_OLD");
	if (tolerance < 0.3f && !(heldOld != nullptr && heldOld[0] == '1') && source->isDisabledByType(DISABLED_HELD))
		tolerance = 0.3f;
	Real angle = ThePartitionManager->getRelativeAngle2D(source, victim);
	// (712EE0's end, E1) one with an AimDirection to the side: the victim has to be there. GGC_RA3_SLOT_AIM_ASIDE_OLD=1: in front all the same
	const char *asideOld = GGC_LOGIC_ENV("GGC_RA3_SLOT_AIM_ASIDE_OLD");
	const Real aside = weapon->getTemplate()->getRA3AimAside();
	if (aside > 0.0f && !Sage::tiberiumGame() && !(asideOld != nullptr && asideOld[0] == '1'))
		angle = normalizeAngle(angle - aside);
	const Bool faces = fabs(angle) <= tolerance;
	if (s_log)
		fprintf(stderr, "[slotturret] f%u %u %s: slot %d (RA3 slot %d, a hardpoint) %s at %u: the body %.1f deg off, at most %.1f: %s\n",
			TheGameLogic->getFrame(), (unsigned)source->getID(), source->getTemplate()->getName().str(), slot,
			set->getRA3SlotId((WeaponSlotType)slot), weapon->getName().str(), (unsigned)victim->getID(), angle * 57.29578f,
			tolerance * 57.29578f, faces ? "fires" : "held");
	return faces;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3WeaponSet::getIndependentSlots() const
{
	return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getIndependentSlots() : 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: Red Alert 3's weapon slots fire on their own. The slots that are not independent are alternatives
	(the current weapon is one of them); each independent slot is a group of its own. Every weapon of another
	group than the current weapon's that is ready, may target the victim and reaches it fires at it (without
	waiting for a turret or an aiming delay). */
/// EVERY_SLOT (7AD200, E1: each slot has the same update; 759DF0 for its own weapon). GGC_RA3_EVERY_SLOT_OLD=1: as below
Bool RA3WeaponSet::ra3EverySlotOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_EVERY_SLOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3WeaponSet::ra3SlotsAsk() const
{
	return m_curWeaponTemplateSet != nullptr && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld() && ra3EverySlotOn();
}

Int RA3WeaponSet::ra3TakeInHand(Int slot)
{
	const Int before = (Int)m_curWeapon;
	if (slot >= 0 && slot < RA3_WEAPONSLOT_COUNT)
		m_curWeapon = (WeaponSlotType)slot;
	return before;
}

/// (75A070, 7768A0, 6F88F0, 79B8D0) chosen for another target or with other weapons, and each time while one that is picked at random is Ready
Int RA3WeaponSet::ra3SlotsChoice(Int group, const Object *source, const Object *victim, const Coord3D *pos)
{
	SlotChoice &kept = m_ra3SlotChoice[group];
	const ObjectID target = victim != nullptr ? victim->getID() : INVALID_ID;
	const RA3Weapon *weapon = kept.slot >= 0 ? m_weapons[kept.slot] : nullptr;
	const Bool random = weapon != nullptr && m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)kept.slot) == RA3_SELECT_AT_RANDOM;
	const Bool samePlace = victim != nullptr || ( kept.place.x == pos->x && kept.place.y == pos->y && kept.place.z == pos->z );
	if (weapon != nullptr && kept.in == m_curWeaponTemplateSet && kept.target == target && samePlace && !( random && weapon->getStatus() == READY_TO_FIRE ))
		return kept.slot;
	Bool found = FALSE;
	kept.in = m_curWeaponTemplateSet;
	kept.target = target;
	if (pos != nullptr)
		kept.place = *pos;
	kept.slot = victim != nullptr ? ra3ChooseInGroup(group, source, victim, ra3IsTargetForceAttacked(source, victim) ? CMD_FROM_PLAYER : CMD_FROM_AI, found)
		: ra3ChooseForPlace(group, source, pos);
	return kept.slot;
}

/// GGC_RA3_SLOT_ORDER_OLD=1, and the other games: not by number
Bool RA3WeaponSet::ra3RunsByNumber() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOT_ORDER_OLD");
	return ra3SlotsAsk() && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Int RA3WeaponSet::ra3GroupInHand() const
{
	return m_curWeaponTemplateSet != nullptr ? m_curWeaponTemplateSet->getRA3Group(m_curWeapon) : -1;
}

Int RA3WeaponSet::ra3SlotIdOfGroup(Int group) const
{
	for (Int i = 0; m_curWeaponTemplateSet != nullptr && i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr && m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) == group)
			return m_curWeaponTemplateSet->getRA3SlotId((WeaponSlotType)i);
	return 0;
}

/*static*/ Int RA3WeaponSet::s_ra3OnlyGroup = -1;

void RA3WeaponSet::ra3FireOtherSlots(Object *source, Object *victim, const Coord3D *pos)
{
	const Int only = RA3AIUpdateInterface::s_ra3OnlySlotTurret;
	const RA3WeaponTemplateSet *set = m_curWeaponTemplateSet;
	const Int hand = (Int)m_curWeapon, inHand = set->getRA3Group(m_curWeapon);
	const WeaponLockType lock = m_curWeaponLockedStatus;
	for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
	{
		if ((only == 0 && g == inHand) || (s_ra3OnlyGroup >= 0 && g != s_ra3OnlyGroup))
			continue;
		const Int slot = ra3SlotsChoice(g, source, victim, pos);
		if (slot < 0 || m_weapons[slot] == nullptr || (only != 0 && set->getRA3SlotId((WeaponSlotType)slot) != only))
			continue;
		ra3TakeInHand(slot);
		RA3FireRound::fireNow(source, victim, victim != nullptr ? nullptr : pos);
		// (ours fires what is in hand) and back; its lock is not that slot's
		if (m_curWeaponTemplateSet != set)
			return;
		if ((Int)m_curWeapon == slot)
			ra3TakeInHand(hand);
		m_curWeaponLockedStatus = lock;
		if (source->isEffectivelyDead())
			return;
	}
}

void RA3WeaponSet::fireIndependentWeapons(Object *source, Object *victim)
{
	const UnsignedInt independent = getIndependentSlots();
	if (!independent || !source || !victim || victim->isEffectivelyDead())
		return;
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld() && ra3EverySlotOn())
	{
		ra3FireOtherSlots(source, victim, nullptr);
		return;
	}
	auto group = [independent](Int slot) { return (independent >> slot & 1) ? slot + 1 : 0; };
	const Bool onlySlotOwn = (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 && RA3AIUpdateInterface::rauMultiTurretOn(source));
	// (R11.2 (5)) Red Alert 3's slots: each fires the weapon it chooses (ra3ChooseInGroup)
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld())
	{
		const Int current = m_curWeaponTemplateSet->getRA3Group(m_curWeapon);
		for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
		{
			if (!onlySlotOwn && g == current)
				continue;
			Bool chosen = FALSE;
			const CommandSourceType indepCmdSrc = ra3IsTargetForceAttacked(source, victim) ? CMD_FROM_PLAYER : CMD_FROM_AI;
			const Int slot = ra3ChooseInGroup(g, source, victim, indepCmdSrc, chosen);
			if (!chosen || (!onlySlotOwn && slot == m_curWeapon))
				continue;
			RA3Weapon *weapon = m_weapons[slot];
			if (!weapon || weapon->getStatus() != READY_TO_FIRE)
				continue;
			if (!weapon->isWithinAttackRange(source, victim) || !weapon->isWithinTargetPitch(source, victim))
				continue;
			// OpenCNC (rules 4, Route 1 R1-2 TURRET_ABILITY_ACTIVE: 0x759DF0 -> 0x6FB7A0(owner, slot->getTurretChooser()), E1 + E2)
			if (RA3AIUpdateInterface::of(source) != nullptr && !RA3AIUpdateInterface::of(source)->ra3WeaponSlotAllowsFireInAbility((WeaponSlotType)slot))
				continue;
			// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM / SLOT_BODY_AIM: 759DF0's slot aim) its turret aimed, or the body (ra3SlotAimPasses)
			if (!ra3SlotAimPasses(m_curWeaponTemplateSet, source, slot, weapon, victim))
				continue;
			weapon->fireWeapon(source, victim);
			source->notifyFiringTrackerShotFired(weapon, victim->getID());
		}
		return;
	}
	const Int currentGroup = group(m_curWeapon);
	for (Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot)
	{
		RA3Weapon *weapon = m_weapons[slot];
		if (!weapon || (!onlySlotOwn && (slot == m_curWeapon || group(slot) == currentGroup)))
			continue;
		if (weapon->getStatus() != READY_TO_FIRE)
			continue;
		if (!weaponTakes(weapon, source, victim, ra3IsTargetForceAttacked(source, victim)))
			continue;
		if (!weapon->isWithinAttackRange(source, victim) || !weapon->isWithinTargetPitch(source, victim))
			continue;
		// (E254, SLOT_TURRET_AIM / SLOT_BODY_AIM) as above
		if (!ra3SlotAimPasses(m_curWeaponTemplateSet, source, slot, weapon, victim))
			continue;
		weapon->fireWeapon(source, victim);
		source->notifyFiringTrackerShotFired(weapon, victim->getID());
	}
}

//-------------------------------------------------------------------------------------------------
static Bool ra3SlotAimPassesPos(const RA3WeaponTemplateSet *set, Object *source, Int slot, const RA3Weapon *weapon, const Coord3D *pos)
{
	if (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 &&
			(set == nullptr || set->getRA3SlotId((WeaponSlotType)slot) != RA3AIUpdateInterface::s_ra3OnlySlotTurret))
		return FALSE;
	if (set == nullptr || !RA3TurretAI::ra3SlotTurretsOn() || pos == nullptr)
		return TRUE;
	if (source->isKindOf(KINDOF_INFANTRY) && RA3WeaponStatuses::isOn(source, "INSIDE_GARRISON"))
		return TRUE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(source);
	if (ai != nullptr && ai->ra3HasSlotTurretFor((WeaponSlotType)slot))
		return ai->ra3SlotTurretAimedAtPos((WeaponSlotType)slot, pos);
	const char *bodyOld = GGC_LOGIC_ENV("GGC_RA3_SLOT_BODY_AIM_OLD");
	if (!set->isRA3HardpointSlot((WeaponSlotType)slot) || (bodyOld != nullptr && bodyOld[0] == '1'))
		return TRUE;
	Real tolerance = weapon->getAimDelta();
	if (tolerance < 0.035f)
		tolerance = 0.035f;
	const char *heldOld = GGC_LOGIC_ENV("GGC_RA3_HELD_BODYAIM_OLD");
	if (tolerance < 0.3f && !(heldOld != nullptr && heldOld[0] == '1') && source->isDisabledByType(DISABLED_HELD))
		tolerance = 0.3f;
	const Real angle = ThePartitionManager->getRelativeAngle2D(source, pos);
	return fabs(angle) <= tolerance;
}

void RA3WeaponSet::fireIndependentWeapons(Object *source, const Coord3D *pos)
{
	const char *multiPosOld = GGC_LOGIC_ENV("GGC_RA3_MULTI_TURRET_POS_OLD");
	if (multiPosOld != nullptr && multiPosOld[0] == '1')
		return;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	const UnsignedInt independent = getIndependentSlots();
	if (!independent || !source || !pos)
		return;
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld() && ra3EverySlotOn())
	{
		ra3FireOtherSlots(source, nullptr, pos);
		return;
	}
	const Int pointMask = (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y)) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
	auto weaponTakesPoint = [pointMask, source](const RA3Weapon *w) -> Bool
	{
		if (!w || !w->getTemplate()->ra3FiringStatusAllows(source))
			return FALSE;
		if ((w->getTemplate()->getForbiddenAntiMask() & pointMask) != 0)
			return FALSE;
		return (w->getAntiMask() & (pointMask | WEAPON_ANTI_GROUND)) != 0;
	};
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld())
	{
		const Int current = m_curWeaponTemplateSet->getRA3Group(m_curWeapon);
		for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
		{
			if (g == current)
				continue;
			Int chosenSlot = -1;
			for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			{
				if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != g)
					continue;
				const RA3Weapon *w = m_weapons[i];
				if (!weaponTakesPoint(w))
					continue;
				if (chosenSlot < 0 || m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i) == RA3_PREFER_MOST_DAMAGE ||
				    m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i) == RA3_PREFER_GRAB_OVER_DAMAGE)
					chosenSlot = i;
			}
			if (chosenSlot < 0 || chosenSlot == m_curWeapon)
				continue;
			RA3Weapon *weapon = m_weapons[chosenSlot];
			if (!weapon || weapon->getStatus() != READY_TO_FIRE)
				continue;
			if (!weapon->isWithinAttackRange(source, pos))
				continue;
			if (RA3AIUpdateInterface::of(source) != nullptr && !RA3AIUpdateInterface::of(source)->ra3WeaponSlotAllowsFireInAbility((WeaponSlotType)chosenSlot))
				continue;
			if (!ra3SlotAimPassesPos(m_curWeaponTemplateSet, source, chosenSlot, weapon, pos))
				continue;
			weapon->fireWeapon(source, pos);
			source->notifyFiringTrackerShotFired(weapon, INVALID_ID);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::weaponSetOnWeaponBonusChange(const Object *source)
{
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		RA3Weapon *weapon = m_weapons[ i ];
		if( weapon )
		{
			weapon->onWeaponBonusChange(source);
		}
	}
	// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, E2 + E3) the parked weapons too (E253-D3's STAND-IN
	// gone). GGC_RA3_PARKED_STEP_OLD=1: the slots' only, as before
	if (RA3Weapon::ra3ParkedStepOn())
		for (RA3Weapon *ra3W : m_ra3Cache)
			ra3W->onWeaponBonusChange(source);
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::isAnyWithinTargetPitch(const Object* obj, const Object* victim) const
{
	if (!m_hasPitchLimit)
		return true;

	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		const RA3Weapon* weapon = m_weapons[ i ];
		if (weapon && weapon->isWithinTargetPitch(obj, victim))
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/// (7AC770, E1) UNATTACKABLE is a status too: a bridge at its last point of health has it, and what clings to a unit. And who is NOT_IN_WORLD
/// attacks nobody. GGC_RA3_UNATTACKABLE_STATUS_OLD=1, and the other games: not asked
static Bool shutByStatus( const Object *source, const Object *victim )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNATTACKABLE_STATUS_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	return RA3WeaponStatuses::isOn(victim, "UNATTACKABLE") || RA3WeaponStatuses::isOn(source, "NOT_IN_WORLD");
}

/// (83AEE0's first gates, E1; the statuses and the enclosing container are the target record's there, 7FE650) both alive and two, the victim
/// one that can be shot at by that kind of order
static Bool victimOpen( const Object *source, const Object *victim, CommandSourceType commandSource )
{
	if (source == nullptr || victim == nullptr || source == victim)
		return FALSE;
	for (const Object *each : { source, victim })
		if (each->isEffectivelyDead() || each->isDestroyed())
			return FALSE;
	// (7AC822, E2: 6DE1B0) hidden in what holds it, but for the one that was told to attach to it
	if (victim->isKindOf( KINDOF_UNATTACKABLE ) ||
		( victim->testStatus( OBJECT_STATUS_MASKED ) && !( victim->getContainedBy() != nullptr && RA3AttachUpdate::ra3ToldToTake( source, victim ) ) ))
		return FALSE;
	if (shutByStatus( source, victim ))
		return FALSE;
	return commandSource != CMD_FROM_AI || !victim->testStatus( OBJECT_STATUS_NO_ATTACK_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/** whom a player's plain order may be aimed at: an enemy, what a script made targetable, a mine not an ally's; with FRIEND_WEAPON_TARGET an
	ally, left to its weapons' RadiusDamageAffects (E272; R52-79 = R52C-16: 83AEE0 -> 79A620 -> 713950). The AI's and the scripts' orders
	are not asked. NEUTRAL_AIM (6F9410, E1): a neutral too, by their NEUTRALS bit. Before (=1): refused here */
static Bool playerMayAim( const Object *victim, Relationship seen, Relationship real )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NEUTRAL_AIM_OLD");
	if (seen == NEUTRAL && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return TRUE;
	if (seen == ENEMIES || ( seen == ALLIES && RA3WeaponSet::ra3FriendWeaponTargetOn() ))
		return TRUE;
	return real != ALLIES && victim->testScriptStatusBit( OBJECT_STATUS_SCRIPT_TARGETABLE );
}

//-------------------------------------------------------------------------------------------------
/** DOME_AIM (7D1670, asked by 83AEE0 before the weapons, E1): the victim stands in another dome than the one the shooter belongs to, or one of
	them in none. Only of a player's order: what looks for a target by itself asks the weapons alone (7AE610). Before (=1): not asked */
static Bool acrossDome( const Object *source, const Object *victim )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DOME_AIM_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ))
		return FALSE;
	return RA3EncloseUpdate::placeInOtherZone( source, *victim->getPosition() );
}

//-------------------------------------------------------------------------------------------------
CanAttackResult RA3WeaponSet::getAbleToAttackSpecificObject( AbleToAttackType attackType, const Object* source, const Object* victim, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{
	const Bool forced = isForcedAttack( attackType );
	if (!victimOpen( source, victim, commandSource ) || RA3Visibility::preventsAttack( source, victim, forced ))
		return ATTACKRESULT_NOT_POSSIBLE;
	if (ra3AttackRefusedOn())
	{
		// (83AEE0, E1) one NOT_IN_WORLD (55); (7AE610, E1) one ATTACHED (102) to the shooter itself
		if (RA3WeaponStatuses::isOn( victim, "NOT_IN_WORLD" ))
			return ATTACKRESULT_NOT_POSSIBLE;
		const RA3AttachUpdate *clings = RA3WeaponStatuses::isOn( victim, "ATTACHED" ) ? RA3AttachUpdate::of( victim ) : nullptr;
		if (clings != nullptr && clings->getParentID() == source->getID())
			return ATTACKRESULT_NOT_POSSIBLE;
	}

	if (commandSource == CMD_FROM_PLAYER && acrossDome( source, victim ))
		return ATTACKRESULT_NOT_POSSIBLE;

	const Bool plainOrder = !forced && commandSource == CMD_FROM_PLAYER;
	const Relationship real = source->getRelationship( victim );
	const Bool looseMine = victim->isKindOf( KINDOF_MINE ) && real != ALLIES;
	if (plainOrder && !looseMine && !playerMayAim( victim, real, real ))
		return ATTACKRESULT_NOT_POSSIBLE;

	const Object *inside = victim->getContainedBy();
	if (inside != nullptr && inside->getContain()->isEnclosingContainerFor( victim ) && !RA3AttachUpdate::ra3ToldToTake( source, victim ))
		return ATTACKRESULT_NOT_POSSIBLE;

	// a building held by others is taken for whose it looks
	const ContainModuleInterface *holds = plainOrder ? victim->getContain() : nullptr;
	const Player *looks = holds != nullptr ? holds->getApparentControllingPlayer( source->getControllingPlayer() ) : nullptr;
	if (looks != nullptr)
	{
		const Relationship seen = source->getTeam() != nullptr ? source->getTeam()->getRelationship( RA3Player::givenTeam( looks ) ) : real;		// (7AC987)
		if (!playerMayAim( victim, seen, real ))
			return ATTACKRESULT_NOT_POSSIBLE;
	}

	const CanAttackResult can = getAbleToUseWeaponAgainstTarget( attackType, source, victim, victim->getPosition(), commandSource, specificSlot );
	// (E272, FRIEND_WEAPON_TARGET: R52-79 = R52C-18, B107E0 line 160 E2 + test29-1-p40 E3) outside force-attack mode, a player hover/click
	// that no weapon accepts falls back to the plain arrow / move handler (NOT_POSSIBLE), never the cant-attack cursor (INVALID_SHOT)
	return can == ATTACKRESULT_INVALID_SHOT && plainOrder && ra3FriendWeaponTargetOn() ? ATTACKRESULT_NOT_POSSIBLE : can;
}

//-------------------------------------------------------------------------------------------------
namespace RA3LosShot { Bool blocks( const Object *obj, const Object *victim, const Weapon *weapon ); }	// RA3FsmTable.cpp

/** IMMOBILE_VIEW (7AE610, E1): whatever its weapons say, one that is IMMOBILE attacks nothing it does not see. 7F7990 asked without a weapon:
	an armed one skips the terrain's line (6F7ED0) and is left with the cells' view (719630), that of a weapon which needs one: what
	RA3LosShot::blocks tells of its current weapon. Before (=1): asked only as it fires */
static Bool seesFromItsPlace(const Object *source, const Object *victim, AbleToAttackType attackType)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_IMMOBILE_VIEW_OLD");
	if (!source->isKindOf(KINDOF_IMMOBILE) || victim == nullptr || attackType == ATTACK_TUNNEL_NETWORK_GUARD || (old != nullptr && old[0] == '1'))
		return TRUE;
	return source->getCurrentWeapon() == nullptr || !RA3LosShot::blocks(source, victim, source->getCurrentWeapon());
}

//-------------------------------------------------------------------------------------------------
/// (7169B0) one of those who may fire out of it hits that place without going anywhere
static Bool anyInsideHits(AbleToAttackType attackType, const Object *source, const Coord3D *pos, CommandSourceType commandSource)
{
	const ContainModuleInterface *contain = source->getContain();
	const ContainedItemsList *inside = contain != nullptr && contain->isPassengerAllowedToFire() ? contain->getContainedItemsList() : nullptr;
	if (inside != nullptr)
		for (const Object *man : *inside)
			if (man->getAbleToUseWeaponAgainstTarget(attackType, nullptr, pos, commandSource) == ATTACKRESULT_POSSIBLE)
				return TRUE;
	return FALSE;
}

/// ABLE_PER_WEAPON. Before (=1, Command & Conquer 3's and Kane's Wrath's): one weapon's reach with another's leave to hurt
static Bool ra3AblePerWeaponOn(const Object *source)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ABLE_PER_WEAPON_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && RA3WeaponSet::cast(source->getWeaponSet()) != nullptr &&
		!(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// a weapon may be fired at a place: one that takes land or water at all, and what is there (759680)
static Bool weaponTakesPlace(const RA3Weapon *weapon, const Object *source, const Coord3D *pos)
{
	const Int anti = weapon->getAntiMask();
	if ((anti & (WEAPON_ANTI_LAND | WEAPON_ANTI_WATER)) == 0 || !weapon->getTemplate()->ra3ChoiceStatusAllows(source))
		return FALSE;
	const Bool onWater = TheTerrainLogic != nullptr && TheTerrainLogic->isUnderwater(pos->x, pos->y);
	return RA3WeaponSet::antiAllows(anti, weapon->getForbiddenAntiMask(), onWater ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND);
}

//-------------------------------------------------------------------------------------------------
/// in reach from where it stands; one in a garrison, from the window it would fire at (ours: 759420 asks from its own place)
static Bool weaponReaches(const RA3Weapon *weapon, const Object *source, const Object *victim, const Coord3D *pos)
{
	// GARRISON_REACH (759420, 725950; E1): from the window where he stands (6E8340). =1, with GGC_RA3_GARRISON_POINTS_OLD=1 (he stands in the
	// middle then) and in the other games: from the one nearest to the target
	const char *reachOld = GGC_LOGIC_ENV("GGC_RA3_GARRISON_REACH_OLD"), *pointsOld = GGC_LOGIC_ENV("GGC_RA3_GARRISON_POINTS_OLD");
	const Bool fromWhereHeIs = RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(reachOld != nullptr && reachOld[0] == '1') &&
		!(pointsOld != nullptr && pointsOld[0] == '1');
	const Object *inside = fromWhereHeIs ? nullptr : source->getContainedBy();
	ContainModuleInterface *contain = inside != nullptr ? inside->getContain() : nullptr;
	if (contain != nullptr && contain->isGarrisonable() && contain->isEnclosingContainerFor(source))
	{
		Coord3D at = *pos, window;
		return contain->calcBestGarrisonPosition(&window, &at) &&
			weapon->isSourceObjectWithGoalPositionWithinAttackRange(source, &window, victim, &at);
	}
	return victim != nullptr ? weapon->isWithinAttackRange(source, victim) : weapon->isWithinAttackRange(source, pos);
}

//-------------------------------------------------------------------------------------------------
/** what one weapon can do about the target (759420, a place 759680; E1): nothing when it does not take it or is out of ammo and does not
	reload by itself (747260: its state 4); no clear shot while its clip is empty and it does not reload by itself; now, when in reach; else
	after moving, but nothing for one that cannot move. Neither the damage to expect nor MinTargetPitch / MaxTargetPitch is asked */
static CanAttackResult weaponCan(const RA3Weapon *weapon, AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos)
{
	const Bool selfReloads = weapon->getAutoReloadsClip();
	if (!selfReloads && weapon->getStatus() == OUT_OF_AMMO)
		return ATTACKRESULT_NOT_POSSIBLE;
	if (!(victim != nullptr ? weaponTakes(weapon, source, victim, isForcedAttack(attackType)) : weaponTakesPlace(weapon, source, pos)))
		return ATTACKRESULT_NOT_POSSIBLE;
	if (!selfReloads && weapon->ra3ClipRounds() == 0)
		return ATTACKRESULT_INVALID_SHOT;
	if (weaponReaches(weapon, source, victim, pos))
		return ATTACKRESULT_POSSIBLE;
	const Bool stays = source->isKindOf(KINDOF_IMMOBILE) || (source->getContainedBy() != nullptr && !RA3WeaponSet::ra3CarriedReachOn());
	return stays && attackType != ATTACK_TUNNEL_NETWORK_GUARD ? ATTACKRESULT_NOT_POSSIBLE : ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

//-------------------------------------------------------------------------------------------------
/** (79A620, E1) the best any of its weapons can do, else of its riders that may fire out (759820). None while it is UNPACKING (+148 bit 2,
	status 162). INVALID_SHOT when nothing can: our callers' word for the original's 0 here */
CanAttackResult RA3WeaponSet::ra3AbleAgainst( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{
	if (RA3WeaponStatuses::isOn(source, "UNPACKING"))
		return ATTACKRESULT_INVALID_SHOT;
	if (ra3AbleSetGateOn())
	{
		// (7169B0) without any weapons of its own it says no; but a building whose men can fire at a place from where they are does
		if (victim == nullptr && source->isKindOf(KINDOF_STRUCTURE) && RA3GameObjectTemplate::of(source->getTemplate()).getWeaponSlots().empty())
			return anyInsideHits(attackType, source, pos, commandSource) ? ATTACKRESULT_POSSIBLE : ATTACKRESULT_INVALID_SHOT;
		const Int classes = victim != nullptr ? getVictimAntiMask(victim, (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0)
			: WEAPON_ANTI_LAND | WEAPON_ANTI_WATER;
		if ((m_totalAntiMask & classes) == 0)
			return ATTACKRESULT_INVALID_SHOT;
	}
	CanAttackResult best = ATTACKRESULT_NOT_POSSIBLE;
	// ABLE_LOCKED (79A620, E1): all its weapons, whichever it has been told to use. Before (=1): the locked one alone
	const char *lockedOld = GGC_LOGIC_ENV("GGC_RA3_ABLE_LOCKED_OLD");
	const Bool lockedAlone = isCurWeaponLocked() && (Sage::tiberiumGame() || (lockedOld != nullptr && lockedOld[0] == '1'));
	const Int only = lockedAlone ? (Int)m_curWeapon : (Int)specificSlot;	// (-1: any)
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT && best != ATTACKRESULT_POSSIBLE; ++i)
		if (m_weapons[i] != nullptr && (only < 0 || only == i))
			best = max(best, weaponCan(m_weapons[i], attackType, source, victim, pos));

	ContainModuleInterface *contain = source->getContain();
	const ContainedItemsList *riders = contain != nullptr && contain->isPassengerAllowedToFire() ? contain->getContainedItemsList() : nullptr;
	if (riders != nullptr)
		for (ContainedItemsList::const_iterator it = riders->begin(); it != riders->end() && best != ATTACKRESULT_POSSIBLE; ++it)
			if ((*it)->isAbleToAttack())
				best = max(best, (*it)->getAbleToUseWeaponAgainstTarget(attackType, victim, pos, commandSource));
	if (best > ATTACKRESULT_INVALID_SHOT && !seesFromItsPlace(source, victim, attackType))
		return ATTACKRESULT_INVALID_SHOT;
	return max(best, ATTACKRESULT_INVALID_SHOT);
}

//-------------------------------------------------------------------------------------------------
/// (759420, E1) the original's 1, apart from its 0: ra3AbleAgainst says INVALID_SHOT for both
Bool RA3WeaponSet::ra3OnlyEmpty( AbleToAttackType attackType, const Object *source, const Object *victim ) const
{
	if (victim == nullptr || RA3WeaponStatuses::isOn(source, "UNPACKING") || !seesFromItsPlace(source, victim, attackType))
		return FALSE;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr && weaponCan(m_weapons[i], attackType, source, victim, victim->getPosition()) == ATTACKRESULT_INVALID_SHOT)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
//This is formerly the 2nd half of getAbleToAttackSpecificObject
//This function is responsible for determining if our object is physically capable of attacking the target and it
//supports both victim or position.
CanAttackResult RA3WeaponSet::getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{
	if (ra3AblePerWeaponOn(source) && (victim != nullptr || pos != nullptr))
		return ra3AbleAgainst(attackType, source, victim, victim != nullptr ? victim->getPosition() : pos, commandSource, specificSlot);

	//First determine if we are attacking an object or the ground and get the
	//appropriate weapon anti mask.
	WeaponAntiMaskType targetAntiMask;
	const char *waterAntiOld = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
	const Bool waterAntiFix = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(waterAntiOld != nullptr && waterAntiOld[0] == '1');
	if( victim )
	{
		//Attacking a specific object -- get the victim's anti weapon mask!
		targetAntiMask = (WeaponAntiMaskType)getVictimAntiMask( victim, (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0 );

		//Make sure that the pos matches the victim!
		pos = victim->getPosition();
	}
	else
	{
		//Attacking the ground/water coordinate (IDA 0x007421B0: water point -> ANTI_WATER, dry land -> ANTI_GROUND | ANTI_LAND).
		targetAntiMask = WEAPON_ANTI_GROUND;
		if (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE)
		{
			if (waterAntiFix && pos != nullptr)
			{
				const Bool posOnWater = TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y);
				targetAntiMask = (WeaponAntiMaskType)(posOnWater ? WEAPON_ANTI_WATER : (WeaponAntiMaskType)(WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND));
			}
			else
			{
				targetAntiMask = (WeaponAntiMaskType)(targetAntiMask | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER);
			}
		}
	}


	// Special Case test for turreted weapons on buildings... since they cannot move, they must be within range of target
	//Kris: Actually -- let's just do this for all immobile objects. If we can give it orders to attack, then we must check
	// the range anyways. This will also fix stinger soldiers.
	//Kris: ***NOTE*** KINDOF_SPAWNS_ARE_THE_WEAPONS was added here because initially I tried to get this to work by
	//      making stinger soldiers immobile. However, doing so prevents them from attacking because they can't turn without
	//      a locomotor! In anycase, the stinger site when ordered to attack will pass the spawn member closest to the target
	//      to this function for evaluation in it's place. So to get that code into this area, giving it the kindof bit will
	//      accomplish that. This is fine because only these two units have this set. Should that change in the future, this
	//      will need re-evaluation (can be solved with a new kindof).
	//
	// srj sez: contained soldiers are a lot like turrets in this sense. they should only attempt to acquire targets
	// within range, even if their container is mobile. otherwise they end up resetting their mood-check
	// times in odd ways in some cases. hence the getContainedBy() check.
	//Kris: Dec 28 -- Now we're testing this for ALL objects, but we only abort if the object is immobile. We'll use the
	//		  information later to determine if the unit must move before firing (cursor reasons).
	Bool withinAttackRange = FALSE;
	const Object *containedBy = source->getContainedBy();
	Bool hasAWeaponInRange = FALSE;
	Bool hasAWeapon				 = FALSE;
	const char *ykAirOld = GGC_LOGIC_ENV("GGC_RA3_YURIKO_AIRBORNE_KILL_OLD");
	const Bool ra3AllSlotsRange = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(ykAirOld != nullptr && ykAirOld[0] == '1');
	const Int slotEnd = ra3AllSlotsRange ? (Int)RA3_WEAPONSLOT_COUNT : (Int)(RA3_WEAPONSLOT_COUNT - 1);
	for (Int slot = 0; slot < slotEnd; ++slot)
	{
		if (ra3AllSlotsRange && specificSlot != (WeaponSlotType)-1 && slot != (Int)specificSlot)
			continue;
		RA3Weapon *weaponToTestForRange = ra3AllSlotsRange ? m_weapons[ slot ] : m_weapons[ m_curWeapon ];
		if ( weaponToTestForRange )
		{
			hasAWeapon = TRUE;
			if (ra3AllSlotsRange)
			{
				if ((weaponToTestForRange->getAntiMask() & targetAntiMask) == 0 ||
				    (!ra3AntiOld() && (weaponToTestForRange->getForbiddenAntiMask() & targetAntiMask) != 0))
					continue;
			}
			else if ((m_totalAntiMask & targetAntiMask) == 0)//we don't care to check for this weapon
				continue;

			Bool handled = FALSE;
			ContainModuleInterface *contain = containedBy ? containedBy->getContain() : nullptr;
			if( contain && contain->isGarrisonable() && contain->isEnclosingContainerFor( source ))
			{
				// non enclosing garrison containers do not use firepoints. Lorenzen, 6/11/03
				//For contained things, we need to fake-move objects to the best garrison point in order
				//to get precise range checks.
				Coord3D targetPos = *pos;
				Coord3D goalPos;
				if( contain->calcBestGarrisonPosition( &goalPos, &targetPos) )
				{
					withinAttackRange = weaponToTestForRange->isSourceObjectWithGoalPositionWithinAttackRange( source, &goalPos, victim, &targetPos );
					handled = TRUE;
				}
			}
			else if( victim )
				withinAttackRange = weaponToTestForRange->isWithinAttackRange( source, victim );
			else
				withinAttackRange = weaponToTestForRange->isWithinAttackRange( source, pos );
			if( withinAttackRange )
			{
				hasAWeaponInRange = TRUE;
				break;
			}
		}
	}

	if( source->isKindOf( KINDOF_IMMOBILE ) || source->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) || containedBy )
	{
		if ( hasAWeapon && !hasAWeaponInRange && attackType != ATTACK_TUNNEL_NETWORK_GUARD )
			return ATTACKRESULT_INVALID_SHOT;

	}

	CanAttackResult okResult = withinAttackRange ? ATTACKRESULT_POSSIBLE : ATTACKRESULT_POSSIBLE_AFTER_MOVING;


// ----- things we examine about SOURCE to determine legality of attack

	if (hasAnyDamageWeapon())
	{
		if ((m_totalAntiMask & targetAntiMask) == 0)
			return ATTACKRESULT_INVALID_SHOT;

		//If we don't have a victim, we are force attacking a position.
		if( !victim )
		{
			if (waterAntiFix && (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0 && !ra3AntiOld())
			{
				Int pFirst = isCurWeaponLocked() ? m_curWeapon : (specificSlot != (WeaponSlotType)-1 ? specificSlot : RA3_WEAPONSLOT_COUNT - 1);
				Int pLast  = isCurWeaponLocked() ? m_curWeapon : (specificSlot != (WeaponSlotType)-1 ? specificSlot : PRIMARY_WEAPON);
				Bool anySlotTakesPos = FALSE;
				for (Int i = pFirst; i >= pLast; --i)
				{
					const RA3Weapon *w = m_weapons[i];
					if (!w)
						continue;
					if ((w->getAntiMask() & targetAntiMask) != 0 && (w->getForbiddenAntiMask() & targetAntiMask) == 0)
					{
						anySlotTakesPos = TRUE;
						break;
					}
				}
				if (!anySlotTakesPos)
					return ATTACKRESULT_INVALID_SHOT;
			}
			return okResult;
		}

		if (!isAnyWithinTargetPitch(source, victim))
			return ATTACKRESULT_INVALID_SHOT;

		Int first, last;
		if( isCurWeaponLocked() )
		{
			first = m_curWeapon;
			last = m_curWeapon;
		}
		else if( specificSlot != (WeaponSlotType)-1 )
		{
			first = specificSlot;
			last = specificSlot;
		}
		else
		{
			first = RA3_WEAPONSLOT_COUNT - 1;
			last = PRIMARY_WEAPON;
		}

		//Check each weapon, until we find one that can do damage (or fail)
		// OpenCNC (R11.2 (3)): of a Red Alert 3 weapon set, one that may target it (the aggregate mask above is not enough
		// with ForbiddenAntiMask)
		// (GGC_RA3_ANTI_OLD=1: as before)
		const Bool ra3Set = (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0 && !ra3AntiOld();
		const Bool forcedAttack = isForcedAttack(attackType);
		for( Int i = first; i >= last ; --i )
		{
			RA3Weapon *weapon = m_weapons[ i ];
			if (weapon && ra3Set && !weaponTakes(weapon, source, victim, forcedAttack))
				continue;
			if (weapon && weapon->estimateWeaponDamage( source, victim, forcedAttack ))
			{
				//Kris: Aug 22, 2003
				//Surgical fix so Jarmen Kell doesn't get a targeting cursor on enemy vehicles unless he is in snipe mode.
				if( weapon->getDamageType() == DAMAGE_KILLPILOT && source->isKindOf( KINDOF_HERO ) && m_curWeapon == PRIMARY_WEAPON && specificSlot == (WeaponSlotType)-1 )
				{
					continue;
				}

				return okResult;
			}
		}
	}

	// Do a check to see if we have an occupied container (garrisoned building, transport that allows passengers to fire).
	ContainModuleInterface *contain = source->getContain();
	if (contain && contain->isPassengerAllowedToFire())
	{
		// Loop through each member and if just one of them can attack the specific target, then
		// we are good to go!
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				Object* garrisonedMember = *it;
				if( garrisonedMember->isAbleToAttack() )
				{
					CanAttackResult result = garrisonedMember->getAbleToUseWeaponAgainstTarget( attackType, victim, pos, commandSource );
					if( result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
					{
						return result;
					}
				}
			}
		}
	}


	// Do a check to see if we have a hive object that has slaved objects.
	SpawnBehaviorInterface* spawnInterface = source->getSpawnBehaviorInterface();
	if( spawnInterface &&
		spawnInterface->getCanAnySlavesUseWeaponAgainstTarget( attackType, victim, pos, commandSource ) == ATTACKRESULT_POSSIBLE )
	{

// srj sez: this bit is intended to fix the situation where you have a stinger site
// selected and get the "attack if I move" cursor against an enemy. since the stinger site can't
// move or fire, you shouldn't really EVER get this cursor for it. and since we just verified above
// that our slaves (the soldiers) can attack correctly, just nork it.
		if (source->isKindOf( KINDOF_IMMOBILE ) &&
				source->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) &&
				okResult == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			okResult = ATTACKRESULT_POSSIBLE;

		return okResult;
	}

	// Oh well... guess not!
	return ATTACKRESULT_INVALID_SHOT;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::chooseBestWeaponForTarget(const Object* obj, const Object* victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource)
{
	/*
		1) The first criteria is weapon fitness.  If the object has two weapons that can fire concurrently,
			find the set of weapons that can hit the given target.  If two weapons can hit the given target,
		2) Figure potential damage. If both weapons have the same potential damage (should never happen) then,
		3) Pick one.

		Another consideration is reloading.  A weapon that is not ready to fire right this moment should
		never be returned if there is another weapon that could be fired.  Readiness trumps Criteria.

		Note that this will never result in being locked into a wrong choice (ie "If only I had waited one
		more frame, I would have gotten the better weapon") because the AI is recomputing this choice
		every frame.  Picture a tank with a slow reloading missile and a fast low damage gun.  This function
		will choose the missile, then choose the gun, then want to choose the missile until the gun reloads,
		then choose the gun and go back to wanting to choose the missile, etc
	*/

	if( isCurWeaponLocked() )
		return TRUE; // I have been forced into choosing a specific weapon, so it is right until someone says otherwise

	if (victim == nullptr)
	{
		const char *banzaiOld = GGC_LOGIC_ENV("GGC_RA3_BANZAI_GROUND_WEAPON_OLD");
		if (obj != nullptr && m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld() &&
		    TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(banzaiOld != nullptr && banzaiOld[0] == '1'))
		{
			const Coord3D *vPos = obj->getAI() ? obj->getAI()->getCurrentVictimPos() : nullptr;
			const Int posMask = vPos
				? ((TheTerrainLogic && TheTerrainLogic->isUnderwater(vPos->x, vPos->y)) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND)
				: (WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER);
			const Real dist = vPos ? sqrtf(sqr(obj->getPosition()->x - vPos->x) + sqr(obj->getPosition()->y - vPos->y) + sqr(obj->getPosition()->z - vPos->z)) : 0.0f;
			if (ra3PlaceChoiceOn())
			{
				Int taken = -1;
				for (Int g = 0; taken < 0 && g < RA3_WEAPONSLOT_COUNT; ++g)
					taken = ra3ChooseForPlace(g, obj, vPos);
				// (before PLACE_STATUS: none may: the first its status lets it have. 1.12: the first)
				for (Int i = 0; taken < 0 && !ra3PlaceStatusOn() && i < RA3_WEAPONSLOT_COUNT; ++i)
					if (m_weapons[i] != nullptr && m_weapons[i]->getTemplate()->ra3ChoiceStatusAllows(obj))
						taken = i;
				m_curWeapon = taken >= 0 ? (WeaponSlotType)taken : PRIMARY_WEAPON;
				return TRUE;
			}
			Int fallback = -1;
			for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
			{
				Int best[2] = { -1, -1 };
				Real score[2] = { 0.0f, 0.0f };
				for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
				{
					if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != g)
						continue;
					const RA3Weapon *w = m_weapons[i];
					if (!w || !w->getTemplate()->ra3ChoiceStatusAllows(obj))
						continue;
					if (fallback < 0)
						fallback = i;
					if (vPos && (w->getTemplate()->getForbiddenAntiMask() & posMask) != 0)
						continue;
					if ((w->getAntiMask() & (posMask | WEAPON_ANTI_GROUND)) == 0)
						continue;
					if (RA3Weapon::ra3AmmoPickOn() ? w->ra3PickSkipsEmpty() : (w->getStatus() == OUT_OF_AMMO && !w->getAutoReloadsClip()))
						continue;
					const Bool ready = m_curWeaponTemplateSet->isNoInterleavedFiring() ? w->getStatus() != OUT_OF_AMMO : w->getStatus() == READY_TO_FIRE;
					const Int bucket = (!vPos || dist >= w->getTemplate()->getRA3MinimumAttackRange()) && ready ? 0 : 1;
					const Int crit = m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i);
					const Real maxR = w->getAttackRange(obj);
					Real v = 1.0f;
					Bool take = FALSE;
					if (crit == RA3_PREFER_LONGEST_RANGE)
					{
						v = maxR;
						take = best[bucket] < 0 ? v > 0.0f : v > score[bucket];
					}
					else
					{
						take = best[bucket] < 0 || v >= score[bucket];
					}
					if (take)
					{
						best[bucket] = i;
						score[bucket] = v;
					}
				}
				if (best[0] >= 0 || best[1] >= 0)
				{
					m_curWeapon = (WeaponSlotType)(best[0] >= 0 ? best[0] : best[1]);
					return TRUE;
				}
			}
			m_curWeapon = fallback >= 0 ? (WeaponSlotType)fallback : PRIMARY_WEAPON;
			return TRUE;
		}
		// Weapon lock is checked first for specific attack- ground powers.  Otherwise, we will reproduce the old behavior
		// and make only Primary attack the ground.
		m_curWeapon = PRIMARY_WEAPON;
		return TRUE;
	}

	// OpenCNC (R11.2 (5)): Red Alert 3: the first of its slots (in their order) that has a weapon for the victim gives the
	// current weapon, by its WeaponChoiceCriteria (ra3ChooseInGroup); none: the first slot's first. GGC_RA3_CHOICE_OLD=1
	// (the importer then writes no RA3SlotGroups): as Zero Hour
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld())
	{
		// (7AD200, E1) again only for another target (75A070) or other weapons (7768A0), and while one a slot picks at random is Ready (6F88F0)
		if (ra3ChoiceOnceOn())
		{
			const RA3Weapon *cur = m_weapons[m_curWeapon];
			const Bool random = m_curWeaponTemplateSet->getRA3Criteria(m_curWeapon) == RA3_SELECT_AT_RANDOM;
			if (cur != nullptr && m_ra3ChosenFor == victim->getID() && m_ra3ChosenIn == m_curWeaponTemplateSet && !(random && cur->getStatus() == READY_TO_FIRE))
				return m_ra3ChosenFound;
			m_ra3ChosenFor = victim->getID();
			m_ra3ChosenIn = m_curWeaponTemplateSet;
			m_ra3ChosenFound = FALSE;
		}
		Int fallback = -1;
		for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
		{
			Bool chosen = FALSE;
			const Int slot = ra3ChooseInGroup(g, obj, victim, cmdSource, chosen);
			if (chosen)
			{
				m_curWeapon = (WeaponSlotType)slot;
				m_ra3ChosenFound = TRUE;
				return TRUE;
			}
			if (fallback < 0)
				fallback = slot;
		}
		m_curWeapon = fallback >= 0 ? (WeaponSlotType)fallback : PRIMARY_WEAPON;
		return FALSE;
	}

	Bool found = FALSE;				// A Ready weapon has been found
	Bool foundBackup = FALSE;	// An unready, but valid weapon has been found

	Real longestRange = 0.0f;
	Real bestDamage = 0.0f;
	Real longestRangeBackup = 0.0f;
	Real bestDamageBackup = 0.0f;

	WeaponSlotType currentDecision = PRIMARY_WEAPON;
	WeaponSlotType currentDecisionBackup = PRIMARY_WEAPON;

	// go backwards, so that in the event of ties, the primary weapon is preferred
	for (Int i = RA3_WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
	{
		/*
			First: eliminate the weapons that cannot be used.
		*/

		// no weapon in this slot.
		if (!m_weapons[i])
			continue;

		// weapon not allowed to be specified via this command source.
		CommandSourceMask okSrcs = m_curWeaponTemplateSet->getNthCommandSourceMask((WeaponSlotType)i);
		if( ( okSrcs & (1 << cmdSource) ) == 0 )
		{
			if( !( okSrcs & CMD_DEFAULT_SWITCH_WEAPON ) )
			{
				continue;
			}
		}

		RA3Weapon* weapon = m_weapons[i];
		if (weapon == nullptr)
			continue;

		// No bad wrong!  Being out of range does not mean this weapon can not affect the target!
		// weapon out of range.
//		if (!weapon->isWithinAttackRange(obj, victim))
//			continue;

		// weapon out of ammo.
		if (weapon->getStatus() == OUT_OF_AMMO && !weapon->getAutoReloadsClip())
			continue;

		// weapon not allowed to target this kind of thing.
		// OpenCNC (R11.2 (3)): nor one Red Alert 3 forbids it (ForbiddenAntiMask), nor one whose effects all refuse it
		if (!weaponTakes(weapon, obj, victim, ra3IsTargetForceAttacked(obj, victim)))
			continue;

		if (!weapon->isWithinTargetPitch(obj, victim))
			continue;

		Real damage = weapon->estimateWeaponDamage(obj, victim);
		Real attackRange = weapon->getAttackRange(obj);
		Bool weaponIsReady = (weapon->getStatus() == READY_TO_FIRE);

		const AIUpdateInterface* ai = obj->getAI();
		if (ai && ai->isWeaponSlotOnTurretAndAimingAtTarget((WeaponSlotType)i, victim))
			weaponIsReady = false;

		// OpenCNC: Red Alert 3 picks a slot's weapon by the criteria alone: one that is reloading is kept, not
		// swapped for another one that is ready (NoInterleavedFiring)
		if (m_curWeaponTemplateSet->isNoInterleavedFiring())
			weaponIsReady = (weapon->getStatus() != OUT_OF_AMMO);

		// weapon would do no damage against this target.
		// exception: 'unresistable' weapons are allowed to do zero damage.
		if (damage <= 0.0f && weapon->getDamageType() != DAMAGE_UNRESISTABLE)
			continue;
		// OpenCNC (R11.1): a Red Alert 3 weapon kept by Zero Hour's exception (the dogs' bite at a tank: issue 34)
		if (damage <= 0.0f && RA3Game::gapLogging() && (weapon->getAntiMask() & WEAPON_ANTI_RA3_SURFACE) != 0)
			RA3Game::gapNote("rule", "zero damage estimate kept (UNRESISTABLE: Zero Hour's exception)", weapon->getName().str());

		/*
			now that we've eliminated the impossible ones, let's decide which
			one we will prefer.
		*/

		/*
			if a weapon matches the magic "preferred" bits, it's ALWAYS preferred over other weapons, regardless
			of actual damage/range. (eg, the Comanche cannon, which is always preferred against infantry, rather
			than its antitank missiles.) we accomplish this cheesily, by magnifying the damage/range, and by declaring
			the weapon "ready" in a more liberal manner.
		*/
		const KindOfMaskType& preferredAgainst = m_curWeaponTemplateSet->getNthPreferredAgainstMask((WeaponSlotType)i);
		if (KINDOFMASK_ANY_SET(preferredAgainst) && victim->isKindOfMulti(preferredAgainst, KINDOFMASK_NONE))
		{
			const Real HUGE_DAMAGE = 1e10;		// wow, that's a lot of damage.
			const Real HUGE_RANGE = 1e10;
			damage = HUGE_DAMAGE;
			attackRange = HUGE_RANGE;
			// preferred weapons are also kept if they are merely reloading. (if out of ammo, we can punt.)
			weaponIsReady = (weapon->getStatus() != OUT_OF_AMMO);
		}

		switch (criteria)
		{
			case PREFER_MOST_DAMAGE:
				if( !weaponIsReady )
				{
					// If this weapon is not ready, the best it can do is qualify as the Best Backup choice
					if (damage >= bestDamageBackup)
					{
						bestDamageBackup = damage;
						currentDecisionBackup = (WeaponSlotType)i;
						foundBackup = true;
					}
				}
				else
				{
					if (damage >= bestDamage)
					{
						bestDamage = damage;
						currentDecision = (WeaponSlotType)i;
						found = true;
					}
				}
				break;
			case PREFER_LONGEST_RANGE:
				{
					if( !weaponIsReady )
					{
						if (attackRange > longestRangeBackup)
						{
							longestRangeBackup = attackRange;
							currentDecisionBackup = (WeaponSlotType)i;
							foundBackup = true;
						}
					}
					else
					{
						if (attackRange > longestRange)
						{
							longestRange = attackRange;
							currentDecision = (WeaponSlotType)i;
							found = true;
						}
					}
				}
				break;
		}
	}

	if ( found )
	{
		// If we found a good best one, then just use it
		m_curWeapon = currentDecision;
	}
	else if ( foundBackup )
	{
		// No ready weapon was found, so return the most suitable unready one.
		m_curWeapon = currentDecisionBackup;
		found = TRUE;
	}
	else
	{
		// No weapon at all was found, so we go back to primary.
		m_curWeapon = PRIMARY_WEAPON;
	}

	//DEBUG_LOG(("WeaponSet::chooseBestWeaponForTarget -- changed curweapon to %s",getCurWeapon()->getName().str()));

	return found;
}


//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::reloadAllAmmo(const Object *obj, Bool now)
{
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		RA3Weapon* weapon = m_weapons[i];
		if (weapon != nullptr)
		{
			if (now)
				weapon->loadAmmoNow(obj);
			else
				weapon->reloadAmmo(obj);
		}
	}
	// OpenCNC (rules 4, E268 12-16, PARKED_STEP: R52TB-28) the parked weapons too. GGC_RA3_PARKED_STEP_OLD=1: the slots' only, as before
	if (RA3Weapon::ra3ParkedStepOn())
		for (RA3Weapon *ra3W : m_ra3Cache)
		{
			if (now)
				ra3W->loadAmmoNow(obj);
			else
				ra3W->reloadAmmo(obj);
		}
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::isOutOfAmmo() const
{
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		const RA3Weapon* weapon = m_weapons[i];
		if (weapon == nullptr)
			continue;
		if (weapon->getStatus() != OUT_OF_AMMO)
		{
			return false;
		}
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
/** (528680, E1) nobody asks for a weapon's ShowsAmmoPips: each one that is reloaded at its base shows its clip (RA3UIData::overheadRows). So the icons every
	engine's objects share show none of a SAGE 2 weapon's */
const RA3Weapon* RA3WeaponSet::findAmmoPipShowingWeapon() const
{
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3Weapon* RA3WeaponSet::findWaypointFollowingCapableWeapon()
{
	for( Int i = RA3_WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON; i-- )
	{
		if( m_weapons[i] && m_weapons[i]->isCapableOfFollowingWaypoint() )
		{
			return m_weapons[i];
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3WeaponSet::getMostPercentReadyToFireAnyWeapon() const
{
	UnsignedInt mostReady = 0;
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		if( m_weapons[ i ] )
		{
			UnsignedInt percentage = (UnsignedInt)(m_weapons[ i ]->getPercentReadyToFire() * 100.0f);
			if( percentage > mostReady )
			{
				mostReady = percentage;
			}
			if( mostReady >= 100 )
			{
				return mostReady;
			}
		}
	}
	return mostReady;
}

//-------------------------------------------------------------------------------------------------
/** WEAPON_LOCK (7AD200, 7768A0, 776710, 79B8D0, 712FE0, 79A620, E1; E2: LockWhenUsing, +320, is only ever read in): Red Alert 3 has no lock, a slot's choice follows its
	target, its criteria and the statuses its weapons ask for (7C34D0: an assisting tower gets its statuses and its target, WeaponSlotType is not looked at).
	So nothing is locked, and releaseWeaponLock has nothing to release. Before (=1), Command & Conquer 3's and Kane's Wrath's: that slot's weapon till it is released */
static Bool ra3LocksWeapons()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WEAPON_LOCK_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

/// whether it has a weapon there
Bool RA3WeaponSet::setWeaponLock( WeaponSlotType weaponSlot, WeaponLockType lockType )
{
	if (!ra3LocksWeapons())
		return m_weapons[weaponSlot] != nullptr;
	if (lockType == NOT_LOCKED)
	{
		DEBUG_CRASH(("calling setWeaponLock with NOT_LOCKED, so I am doing nothing... did you mean to use releaseWeaponLock()?"));
		return false;
	}

	// Verify the asked for weapon exists , choose it, and then lock it as chosen until unlocked
	// the old code was just plain wrong. (look at it in perforce and you'll see...)
	if (m_weapons[weaponSlot] != nullptr)
	{
		if( lockType == LOCKED_PERMANENTLY )
		{
			m_curWeapon = weaponSlot;
			m_curWeaponLockedStatus = lockType;
			//DEBUG_LOG(("WeaponSet::setWeaponLock permanently -- changed curweapon to %s",getCurWeapon()->getName().str()));
		}
		else if( lockType == LOCKED_TEMPORARILY && m_curWeaponLockedStatus != LOCKED_PERMANENTLY )
		{
			m_curWeapon = weaponSlot;
			m_curWeaponLockedStatus = lockType;
			//DEBUG_LOG(("WeaponSet::setWeaponLock temporarily -- changed curweapon to %s",getCurWeapon()->getName().str()));
		}

		return true;
	}

	DEBUG_CRASH(("setWeaponLock: weapon %d not found (missing an upgrade?)", (Int)weaponSlot));
	return false;
}

//-------------------------------------------------------------------------------------------------
/// (GGC_RA3_WEAPON_LOCK_OLD=1, Command & Conquer 3's games) a temporary release leaves a permanent lock
void RA3WeaponSet::releaseWeaponLock(WeaponLockType lockType)
{
	if (lockType == LOCKED_PERMANENTLY || m_curWeaponLockedStatus == lockType)
		m_curWeaponLockedStatus = NOT_LOCKED;
}

//-------------------------------------------------------------------------------------------------
RA3Weapon* RA3WeaponSet::getWeaponInWeaponSlot(WeaponSlotType wslot) const
{
	return m_weapons[wslot];
}

//-------------------------------------------------------------------------------------------------
	//When an AIAttackState is over, it needs to clean up any weapons that might be in leech range mode
	//or else those weapons will have unlimited range!
void RA3WeaponSet::clearLeechRangeModeForAllWeapons()
{
	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		RA3Weapon* weapon = m_weapons[ i ];
		if( weapon )
		{
			//Just clear the leech range active flag.
			weapon->setLeechRangeActive( FALSE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::isSharedReloadTime() const
{
	if (m_curWeaponTemplateSet)
		return m_curWeaponTemplateSet->isSharedReloadTime();
	return false;
}
