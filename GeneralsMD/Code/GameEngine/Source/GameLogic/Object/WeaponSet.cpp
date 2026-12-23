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

// FILE: WeaponSet.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, March 2002
// Desc:   Weapon descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#define DEFINE_WEAPONSLOTTYPE_NAMES
#define DEFINE_COMMANDSOURCEMASK_NAMES

#include "GameLogic/WeaponSet.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/BitFlagsIO.h"
#include "Common/RA3Game.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/Upgrade.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"

#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"	// OpenCNC (rules 4, E240 12-12, L8 INTERLEAVE_PICK: its log's frame)
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/AIPathfind.h"	// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM: Pathfinder::ra3Rules4Game)
#include "GameLogic/PartitionManager.h"	// (E254: the body's angle to the victim)
#include "GameLogic/TurretAI.h"	// (E254: TurretAI::ra3SlotTurretsOn)
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/TerrainLogic.h"

#include "GameLogic/Weapon.h"



///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

template<>
const char* const WeaponSetFlags::s_bitNameList[] =
{
	"VETERAN",
	"ELITE",
	"HERO",
	"PLAYER_UPGRADE",
	"CRATEUPGRADE_ONE",
	"CRATEUPGRADE_TWO",
	"VEHICLE_HIJACK",
	"CARBOMB",
	"MINE_CLEARING_DETAIL",
	"WEAPON_RIDER1", //Kris: Added these for different combat-bike riders.
	"WEAPON_RIDER2",
	"WEAPON_RIDER3",
	"WEAPON_RIDER4",
	"WEAPON_RIDER5",
	"WEAPON_RIDER6",
	"WEAPON_RIDER7",
	"WEAPON_RIDER8",
	"RA3_STATUS_1",
	"RA3_STATUS_2",
	"RA3_STATUS_3",
	"RA3_STATUS_4",
	"RA3_STATUS_5",
	"RA3_STATUS_6",
	"RA3_STATUS_7",
	"RA3_STATUS_8",
	"RA3_UPGRADE_BIT0",
	"RA3_UPGRADE_BIT1",
	"RA3_UPGRADE_BIT2",
	"RA3_UPGRADE_BIT3",
	"RA3_UPGRADE_BIT4",

	nullptr
};
static_assert(ARRAY_SIZE(WeaponSetFlags::s_bitNameList) == WeaponSetFlags::NumBits + 1, "Incorrect array size");
// (OpenCNC) the CRC takes the flags' first bytes (BitFlags xfer): past 32 flags the storage grows and the retail CRC changes
static_assert(WEAPONSET_COUNT <= 32, "the weapon set flags must fit in 32 bits");

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::clear()
{
	m_isReloadTimeShared = false;
	m_isWeaponLockSharedAcrossSets = FALSE;
	m_independentSlots = 0;
	m_noInterleavedFiring = FALSE;
	m_ra3Grouped = FALSE;
	m_ra3HardpointSlots = 0;	// (E254, SLOT_TURRET_AIM)
	m_types.clear();
	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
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
Bool WeaponTemplateSet::hasAnyWeapons() const
{
	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		if (m_template[i])
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseWeapon(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	INI::parseWeaponTemplate(ini, instance, &self->m_template[wslot], nullptr);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (R11.2 (5)): "RA3SlotGroups = <group> ...", one for each engine slot (PRIMARY first; -1 none) */
//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseRA3SlotGroups(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	self->m_ra3Grouped = TRUE;
	Int n = 0;
	for (const char *token = ini->getNextTokenOrNull(); token && n < WEAPONSLOT_COUNT; token = ini->getNextTokenOrNull())
		self->m_ra3Group[n++] = INI::scanInt(token);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (R11.2 (5)): "RA3SlotCriteria = <WeaponChoiceCriteria> ...", one for each engine slot */
//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseRA3SlotCriteria(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	static const char *const NAMES[RA3_WEAPON_CHOICE_COUNT] =
	{
		"PREFER_MOST_DAMAGE", "PREFER_LONGEST_RANGE", "PREFER_GRAB_OVER_DAMAGE", "PREFER_LEAST_MOVEMENT",
		"SELECT_AT_RANDOM", "USE_WEAPONSET_DEFAULT_CRITERIA"
	};
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	Int n = 0;
	for (const char *token = ini->getNextTokenOrNull(); token && n < WEAPONSLOT_COUNT; token = ini->getNextTokenOrNull(), ++n)
		for (Int c = 0; c < RA3_WEAPON_CHOICE_COUNT; ++c)
			if (stricmp(token, NAMES[c]) == 0)
				self->m_ra3Criteria[n] = c;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM): "RA3SlotOf = <engine slot> <Red Alert 3 slot ID>
	TURRET|HARDPOINT" (the importer's, one for each weapon it lays in an engine slot) */
//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseRA3SlotOf(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	const WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	self->m_ra3SlotId[wslot] = INI::scanInt(ini->getNextToken());
	const char *kind = ini->getNextTokenOrNull();
	if (kind != nullptr && stricmp(kind, "HARDPOINT") == 0)
		self->m_ra3HardpointSlots |= 1u << wslot;
	else
		self->m_ra3HardpointSlots &= ~(1u << wslot);
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseAutoChoose(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	INI::parseBitString32(ini, instance, &self->m_autoChooseMask[wslot], TheCommandSourceMaskNames);
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parsePreferredAgainst(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	KindOfMaskType::parseFromINI(ini, instance, &self->m_preferredAgainst[wslot], nullptr);
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseWeaponTemplateSet( INI* ini, const ThingTemplate* tt )
{
	static const FieldParse myFieldParse[] =
	{
		{ "Conditions", WeaponSetFlags::parseFromINI, nullptr, offsetof( WeaponTemplateSet, m_types ) },
		{ "Weapon",	WeaponTemplateSet::parseWeapon,	nullptr, 0 },
		{ "AutoChooseSources",	WeaponTemplateSet::parseAutoChoose, nullptr, 0 },
		{ "PreferredAgainst", WeaponTemplateSet::parsePreferredAgainst, nullptr, 0 },
		{ "ShareWeaponReloadTime", INI::parseBool, nullptr, offsetof( WeaponTemplateSet, m_isReloadTimeShared ) },
		{ "WeaponLockSharedAcrossSets", INI::parseBool, nullptr, offsetof( WeaponTemplateSet, m_isWeaponLockSharedAcrossSets ) },
		// OpenCNC: Red Alert 3's weapon slots fire at the same time (WeaponSet::fireIndependentWeapons)
		{ "IndependentSlots", INI::parseBitString32, TheWeaponSlotTypeNames, offsetof( WeaponTemplateSet, m_independentSlots ) },
		// OpenCNC: Red Alert 3's slot keeps its weapon while it reloads (unless AllowInterleavedFiring)
		{ "NoInterleavedFiring", INI::parseBool, nullptr, offsetof( WeaponTemplateSet, m_noInterleavedFiring ) },
		// OpenCNC (R11.2 (5)): Red Alert 3's slots: each engine slot's slot and its WeaponChoiceCriteria
		{ "RA3SlotGroups", WeaponTemplateSet::parseRA3SlotGroups, nullptr, 0 },
		{ "RA3SlotCriteria", WeaponTemplateSet::parseRA3SlotCriteria, nullptr, 0 },
		// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM): each engine slot's Red Alert 3 slot ID and kind
		{ "RA3SlotOf", WeaponTemplateSet::parseRA3SlotOf, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};

	ini->initFromINI(this, myFieldParse);
	this->m_thingTemplate = tt;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::buildFromRA3LiveSlots(
	const ThingTemplate *tt,
	const WeaponTemplate *const templates[WEAPONSLOT_COUNT],
	const Int groups[WEAPONSLOT_COUNT],
	const Int criteria[WEAPONSLOT_COUNT],
	const Int slotIds[WEAPONSLOT_COUNT],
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
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_template[i] = templates[i];
		m_ra3Group[i] = groups[i];
		m_ra3Criteria[i] = criteria[i];
		m_ra3SlotId[i] = slotIds[i];
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplateSet::matchesRA3Layout( const WeaponTemplateSet &other ) const
{
	if (m_thingTemplate != other.m_thingTemplate ||
	    m_independentSlots != other.m_independentSlots ||
	    m_noInterleavedFiring != other.m_noInterleavedFiring ||
	    m_ra3Grouped != other.m_ra3Grouped ||
	    m_ra3HardpointSlots != other.m_ra3HardpointSlots)
		return FALSE;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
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
Bool WeaponTemplateSet::testWeaponSetFlag( WeaponSetType wst ) const
{
	return m_types.test( wst );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
WeaponSet::WeaponSet()
{
	m_curWeapon = PRIMARY_WEAPON;
	m_curWeaponLockedStatus = NOT_LOCKED;
	m_curWeaponTemplateSet = nullptr;
	m_filledWeaponSlotMask = 0;
	m_totalAntiMask = 0;
	m_totalDamageTypeMask.clear();
	m_hasPitchLimit = false;
	m_hasDamageWeapon = false;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		m_weapons[i] = nullptr;
}

//-------------------------------------------------------------------------------------------------
WeaponSet::~WeaponSet()
{
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		deleteInstance(m_weapons[i]);
	// (rules 4, E253 12-14, WEAPON_CACHE) the parked ones
	for (Weapon *w : m_ra3Cache)
		deleteInstance(w);
	m_ra3Cache.clear();
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void WeaponSet::crc( Xfer *xfer )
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
void WeaponSet::xfer( Xfer *xfer )
{
	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	const XferVersion currentVersion = 1;
#else
	XferVersion currentVersion = 3;
	// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE / MAGNET_MARK_WEAPON) version 4: and the interleaved slot's remembered
	// weapon (E240-D5), each weapon's mark (7911D0 saves +0x3C, R51C-72-1, E2), the parked weapons (template, slot, the weapon, its mark);
	// written only in a rules-4 game with WEAPON_CACHE or MAGNET_MARK_WEAPON on (the others write 3, as before).
	// Version 5: serializes all 12 weapon slots when slots 3..11 are occupied; XFER_LOAD must accept up to 6.
	// Version 6: serializes live-evaluated native RA3 weapon slot layout when m_usingRA3LiveSet is active.
	if (xfer->getXferMode() == XFER_LOAD)
	{
		currentVersion = 6;
	}
	else if (xfer->getXferMode() == XFER_SAVE)
	{
		if (Weapon::ra3WeaponCacheOn() || Weapon::ra3MagnetMarkWeaponOn())
			currentVersion = 4;
		Bool hasExtendedSlot = (m_filledWeaponSlotMask & ~0x7u) != 0;
		for (Int i = 3; i < WEAPONSLOT_COUNT && !hasExtendedSlot; ++i)
			hasExtendedSlot = (m_weapons[i] != nullptr);
		if (hasExtendedSlot)
			currentVersion = 5;
		if (m_usingRA3LiveSet)
			currentVersion = 6;
	}
#endif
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

			m_curWeaponTemplateSet = tt->findWeaponTemplateSet(wsFlags);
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
				const WeaponTemplate *templates[WEAPONSLOT_COUNT] = {};
				Int groups[WEAPONSLOT_COUNT];
				Int criteria[WEAPONSLOT_COUNT];
				Int slotIds[WEAPONSLOT_COUNT];
				for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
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
			xfer->xferBool(&m_usingRA3LiveSet);
			if (m_usingRA3LiveSet && m_curWeaponTemplateSet != nullptr)
			{
				UnsignedInt hardpointMask = 0;
				for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
					if (m_curWeaponTemplateSet->isRA3HardpointSlot((WeaponSlotType)i))
						hardpointMask |= (1u << i);
				UnsignedInt independentMask = m_curWeaponTemplateSet->getIndependentSlots();
				Bool grouped = m_curWeaponTemplateSet->hasRA3Groups();
				Bool noInterleaved = m_curWeaponTemplateSet->isNoInterleavedFiring();
				xfer->xferUnsignedInt(&hardpointMask);
				xfer->xferUnsignedInt(&independentMask);
				xfer->xferBool(&grouped);
				xfer->xferBool(&noInterleaved);
				for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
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

	const Int xferSlotCount = version >= 5 ? WEAPONSLOT_COUNT : 3;
	for (Int i = 0; i < xferSlotCount; ++i)
	{
		Bool hasWeaponInSlot = (m_weapons[i] != nullptr);
		xfer->xferBool(&hasWeaponInSlot);
		if (hasWeaponInSlot)
		{
			if (xfer->getXferMode() == XFER_LOAD && m_weapons[i] == nullptr)
			{
				const WeaponTemplate* wt = m_curWeaponTemplateSet->getNth((WeaponSlotType)i);
				if (wt==nullptr) {
					DEBUG_CRASH(("xfer backwards compatibility code - old save file??? jba."));
					wt = m_curWeaponTemplateSet->getNth((WeaponSlotType)0);
				}
				m_weapons[i] = TheWeaponStore->allocateNewWeapon(wt, (WeaponSlotType)i);
			}
			xfer->xferSnapshot(m_weapons[i]);
		}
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
	if (xfer->getXferMode() == XFER_CRC && Pathfinder::ra3Rules4Game() && (m_filledWeaponSlotMask & ~0x7u) != 0)
	{
		for (Int i = 3; i < WEAPONSLOT_COUNT; ++i)
		{
			if (m_weapons[i] != nullptr)
				xfer->xferSnapshot(m_weapons[i]);
		}
	}

	// OpenCNC (rules 4, E253 12-14, version 4) see the version's note
	if (version >= 4)
	{
		xfer->xferInt(&m_ra3IlMem);
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			if (m_weapons[i] != nullptr)
				m_weapons[i]->ra3XferMark(xfer);
		UnsignedShort parked = (UnsignedShort)m_ra3Cache.size();
		xfer->xferUnsignedShort(&parked);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			for (Weapon *w : m_ra3Cache)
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
				m_ra3Cache.push_back(TheWeaponStore->allocateNewWeapon(wt, wslot));
			}
			xfer->xferSnapshot(m_ra3Cache[k]);
			m_ra3Cache[k]->ra3XferMark(xfer);
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void WeaponSet::loadPostProcess()
{

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, WEAPON_CACHE) GGC_RA3_WEAPON_CACHE_LOG=1: [wcache] a line for each weapon kept in its slot, taken back or
/// parked (prints only)
static void ra3CacheNote(const Object *obj, const Weapon *w, const char *what)
{
	static const Bool s_log = getenv("GGC_RA3_WEAPON_CACHE_LOG") != nullptr && getenv("GGC_RA3_WEAPON_CACHE_LOG")[0] == '1';
	if (s_log && obj != nullptr && w != nullptr)
		fprintf(stderr, "[wcache] f%u %u %s: %s %s (slot %d, rounds %u, next shot %u)\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), what, w->getName().str(), (int)w->getWeaponSlot(), w->ra3ClipRounds(),
			w->getPossibleNextShotFrame());
}

/// (E253, WEAPON_CACHE: 6F8B20 finds the slot's weapon by its template, R51-82, E2; 78B830 makes only the entries not made, R51C-72-2, E2) the
/// weapon a set's engine slot wslot of template t takes back: the slot's own (old) of that template; else a parked one of that template in
/// that slot, else in another (its slot made wslot: STAND-IN for the original's (slot, entry), which our engine slots do not keep: the
/// importer numbers a combination's weapons in order); out of the parked ones. None: nullptr
Weapon *WeaponSet::ra3Reuse(Weapon *old, const WeaponTemplate *t, WeaponSlotType wslot)
{
	if (t == nullptr)
		return nullptr;
	if (old != nullptr && old->getTemplate() == t)
		return old;
	for (Int pass = 0; pass < 2; ++pass)
		for (size_t k = 0; k < m_ra3Cache.size(); ++k)
		{
			Weapon *w = m_ra3Cache[k];
			if (w->getTemplate() != t || (pass == 0 && w->getWeaponSlot() != wslot))
				continue;
			m_ra3Cache.erase(m_ra3Cache.begin() + k);
			w->ra3SetSlot(wslot);
			return w;
		}
	return nullptr;
}

Bool WeaponSet::ra3NativeWeaponSlotsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NATIVE_WEAPONSLOTS_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only)
		return FALSE;
	if (!Pathfinder::ra3Rules4Game() && Sage::currentGame() == Sage::Game::RedAlert3)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void WeaponSet::evaluateRA3LiveSlots(const Object *obj, WeaponTemplateSet &outSet)
{
	const ThingTemplate *tt = obj->getTemplate();
	const std::vector<ThingTemplate::RA3WeaponSlotSpec> &specs = tt->getRA3WeaponSlots();
	const Player *controller = obj->getControllingPlayer();

	struct ActiveSlot
	{
		Int slotId = 0;
		Bool isTurret = FALSE;
		Bool interleaved = FALSE;
		Int criteria = 0;
		std::vector<const WeaponTemplate *> weapons;
	};

	auto entryStatusesPass = [&](const ThingTemplate::RA3WeaponSlotEntry &entry) -> Bool
	{
		for (size_t r = 0; r < entry.requiredStatuses.size(); ++r)
			if (!RA3WeaponStatuses::isOnForWeaponSlot(obj, entry.requiredStatuses[r].str()))
				return FALSE;
		for (size_t f = 0; f < entry.forbiddenStatuses.size(); ++f)
			if (RA3WeaponStatuses::isOnForWeaponSlot(obj, entry.forbiddenStatuses[f].str()))
				return FALSE;
		return TRUE;
	};

	auto entryRequiresCombined = [](const ThingTemplate::RA3WeaponSlotEntry &entry) -> Bool
	{
		for (size_t r = 0; r < entry.requiredStatuses.size(); ++r)
			if (entry.requiredStatuses[r].compare("COMBINED_ATTACHED") == 0)
				return TRUE;
		return FALSE;
	};

	std::vector<ActiveSlot> activeSlots;
	activeSlots.reserve(specs.size());

	for (size_t s = 0; s < specs.size(); ++s)
	{
		const ThingTemplate::RA3WeaponSlotSpec &spec = specs[s];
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
		const Bool dedupOrdering = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(banzaiOverrideOld != nullptr && banzaiOverrideOld[0] == '1');
		// OpenCNC (Empire Playtest-2 E3, IDA 0x007AD200 -> 0x007768A0 / 0x0079B8D0 _this+148[0..5]): each WeaponSlot holds at most ONE
		// active weapon per Ordering (0..5), where a later matching conditional <Weapon> (e.g. JapanAntiInfantryInfantryWeaponBonzai on
		// WEAPON_UPGRADED_02) overwrites an earlier unconditional <Weapon> sharing Ordering="PRIMARY_WEAPON".
		Int orderingPos[6] = { -1, -1, -1, -1, -1, -1 };

		for (size_t e = 0; e < spec.entries.size(); ++e)
		{
			const ThingTemplate::RA3WeaponSlotEntry &entry = spec.entries[e];
			if (entry.upgradeName.isNotEmpty())
			{
				if (TheGlobalData && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
				{
					const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(entry.upgradeName) : nullptr;
					if (ut == nullptr || (!obj->hasRA3Upgrade(ut) && !(controller && controller->hasRA3UpgradeComplete(ut))))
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
					active.weapons[(size_t)orderingPos[entry.ordering]] = wt;
				}
				else
				{
					if (dedupOrdering && entry.ordering >= 0 && entry.ordering < 6)
						orderingPos[entry.ordering] = (Int)active.weapons.size();
					active.weapons.push_back(wt);
				}
			}
		}

		if (!active.weapons.empty())
			activeSlots.push_back(active);
	}

	const WeaponTemplate *templates[WEAPONSLOT_COUNT] = {};
	Int groups[WEAPONSLOT_COUNT];
	Int criteria[WEAPONSLOT_COUNT];
	Int slotIds[WEAPONSLOT_COUNT];
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		groups[i] = -1;
		criteria[i] = RA3_PREFER_MOST_DAMAGE;
		slotIds[i] = 0;
	}

	UnsignedInt hardpointMask = 0;
	UnsignedInt independentMask = 0;
	const Int maxEngineSlots = std::min((Int)WEAPONSLOT_COUNT, std::max(1, tt->getRA3MaxEngineWeaponSlots()));
	const Bool slotChoice = tt->getRA3WeaponSlotChoice();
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
void WeaponSet::updateWeaponSet(const Object* obj)
{
	const WeaponTemplateSet* set = nullptr;
	if (ra3NativeWeaponSlotsOn() && !obj->getTemplate()->getRA3WeaponSlots().empty())
	{
		const Byte candidateIdx = (m_curWeaponTemplateSet == nullptr) ? 0 : (Byte)(1 - m_ra3LiveSetIdx);
		WeaponTemplateSet &candidate = m_ra3LiveSets[candidateIdx];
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
		set = obj->getTemplate()->findWeaponTemplateSet(obj->getWeaponSetFlags());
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
		const WeaponTemplateSet *before = m_curWeaponTemplateSet;
		const Bool keepReload = !keepReloadOld && before && before->hasRA3Groups() && set->hasRA3Groups();
		// OpenCNC (rules 4, E222 12-12, 10'-b R50-28 (2): 75A070's cache is the slot's (+32 / +36..+44 / +48), its weapons made once and
		// kept (78B830), so a weapon set change chooses nothing again, E1 + E2) the reacquire cache carried to the new weapons (read only
		// by Weapon::ra3ReacquireStep under GGC_RA3_REACQUIRE_ORDER_OLD's new way; not saved, not in the CRC)
		Int ra3SetKind = 0;
		ObjectID ra3SetID = INVALID_ID;
		Coord3D ra3SetPos;
		ra3SetPos.zero();
		for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
			if (m_weapons[k] != nullptr)
			{
				m_weapons[k]->ra3GetSetCache(ra3SetKind, ra3SetID, ra3SetPos);
				break;
			}
		// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE: R47B-14 = R47-12 Q1, 78B830, E1; R51C-72-2 / R51-82, E2) the
		// weapons leaving their slots (another template there now, or none) parked first, so that any slot of the new set finds them
		// (ra3Reuse); the old weapons never deleted. GGC_RA3_WEAPON_CACHE_OLD=1: none parked, all new below, the old ones deleted, as before
		const Bool ra3Cache = Weapon::ra3WeaponCacheFor(obj);
		// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28; 75A460, E2) the weapons parked before this change:
		// each one's Ready entry since its mark lets the mark go, before one of them is taken back (Weapon::ra3ParkedReadyMark; E253-D6's
		// STAND-IN gone). GGC_RA3_PARKED_STEP_OLD=1: the mark stays till it is back and fires, as before
		if (ra3Cache && Weapon::ra3ParkedStepOn())
			for (Weapon *ra3W : m_ra3Cache)
				ra3W->ra3ParkedReadyMark(obj);
		if (ra3Cache)
			for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
				if (m_weapons[k] != nullptr && m_weapons[k]->getTemplate() != set->getNth((WeaponSlotType)k))
				{
					m_ra3Cache.push_back(m_weapons[k]);
					ra3CacheNote(obj, m_weapons[k], "parked");
				}
		// OpenCNC (Empire Playtest-2 E6, JapanAntiAirShip.xml): when an RA3 weapon set transitions (e.g. Sky-Wing ordering B gun ->
		// Sea-Wing ordering A missiles), clear orphaned _A/_B/_C weapon firing/using model conditions from replaced slots.
		const char *seawingTracerOld = GGC_LOGIC_ENV("GGC_RA3_SEAWING_TRACER_SLOT_OLD");
		if (before != nullptr && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(seawingTracerOld != nullptr && seawingTracerOld[0] == '1'))
		{
			Bool anySlotChanged = FALSE;
			for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
				if ((m_weapons[k] ? m_weapons[k]->getTemplate() : nullptr) != set->getNth((WeaponSlotType)k))
				{
					anySlotChanged = TRUE;
					break;
				}
			if (anySlotChanged)
				const_cast<Object *>(obj)->clearRA3WeaponFiringConditions();
		}
		for (Int i = WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
		{
			Weapon *old = m_weapons[i];
			m_weapons[i] = nullptr;

			if (set->getNth((WeaponSlotType)i))
			{
				// OpenCNC (rules 4, E253 12-14, WEAPON_CACHE) the weapon kept from before: the slot's own of the same template (no change for
				// it: the original's +0x94 stays), else a parked one (ra3Reuse); none: a new one as before. A kept one goes on as it was (its
				// rounds, timers, reload, mark, lost target: E240-D1), no KEEP_RELOAD from the one before
				Weapon *ra3Kept = ra3Cache ? ra3Reuse(old, set->getNth((WeaponSlotType)i), (WeaponSlotType)i) : nullptr;
				m_weapons[i] = ra3Kept != nullptr ? ra3Kept : TheWeaponStore->allocateNewWeapon(set->getNth((WeaponSlotType)i), (WeaponSlotType)i);
				m_weapons[i]->ra3PutSetCache(ra3SetKind, ra3SetID, ra3SetPos);	// OpenCNC (rules 4, E222 12-12, 10'-b R50-28 (2)) the slot's cache
				// OpenCNC (rules 4, E145 12-04, the weapon package one: WPN-3; claude_docs/wpnpkg_1204.md) the weapons of a Red Alert 3
				// object made with it (its first weapon set) start empty and reload first, unless InstantLoadClipOnActivate or without a
				// clip (Weapon::ra3StartNew). Later weapon sets as before (full; KEEP_RELOAD's going on from the one before): STAND-IN
				// for the original's weapons kept per slot and ordering, made empty when first needed (78B830) and keeping their state
				// after (the Tesla trooper's gun back loaded after its toggle, which reloads nothing; the toggles that reload do it at
				// the switch: RA3ToggleAbilityUpdate::ra3ReloadAll). GGC_RA3_INSTANT_CLIP_OLD=1: all full, as before. (BHR-1, the calibrations wpc1 / wpc2) with the toggles' reload
				// (GGC_RA3_TOGGLE_RELOAD_OLD unset) a weapon without a clip takes no reload from the one before: it never reloads
				// in the original (the Guardian's painter fires at once, test26 W-3-2, not after its cannon's reload)
				// (E253 12-14, WEAPON_CACHE) the STAND-IN above: "kept per slot and ordering ... keeping their state after" made (ra3Kept);
				// "made empty when first needed" stays one: a weapon never made before is made now, full (the original's made with its unit,
				// 79B860, its first reload long over: the same but for its birth draw and a change within that reload: E228-D4)
				const Bool ra3GoesOn = ra3Kept == nullptr && keepReload &&
					!(Weapon::ra3ToggleReloadOn() && set->getNth((WeaponSlotType)i)->getClipSize() <= 0) &&
					old && before->getRA3Group((WeaponSlotType)i) >= 0 &&
					before->getRA3Group((WeaponSlotType)i) == set->getRA3Group((WeaponSlotType)i);
				if (ra3Kept != nullptr)
					ra3CacheNote(obj, ra3Kept, ra3Kept == old ? "kept in its slot" : "taken back");
				else if (ra3GoesOn || before != nullptr || !Weapon::ra3InstantClipOn())
					m_weapons[i]->loadAmmoNow(obj);	// start 'em all with full clips.
				else
					m_weapons[i]->ra3StartNew(obj);
				if (ra3GoesOn)
					m_weapons[i]->transferNextShotStatsFrom(*old);
				// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15, 75A210 as the slot's weapon changes,
				// E2) a weapon put in the slot (new or kept) whose template has SYNC_AMMO_ON_ACTIVATE takes the rounds of the one before in its
				// slot (its RA3 group), at most its clip (Weapon::ra3SyncAmmoFrom: the Century bomber 6 / 6 -> 6 / 9 with Air Power).
				// GGC_RA3_SYNC_AMMO_OLD=1: its rounds as made (a new one full), as before
				if (old != nullptr && m_weapons[i] != old && before != nullptr && Weapon::ra3SyncAmmoOn() &&
					set->getNth((WeaponSlotType)i)->isRA3SyncAmmoOnActivate() &&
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
/*static*/ ModelConditionFlags WeaponSet::getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a)
{
	static const ModelConditionFlagType Nothing[WEAPONSLOT_COUNT] = {
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Firing[WEAPONSLOT_COUNT] = {
		MODELCONDITION_FIRING_A,
		MODELCONDITION_FIRING_B,
		MODELCONDITION_FIRING_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Betweening[WEAPONSLOT_COUNT] = {
		MODELCONDITION_BETWEEN_FIRING_SHOTS_A,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Reloading[WEAPONSLOT_COUNT] = {
		MODELCONDITION_RELOADING_A,
		MODELCONDITION_RELOADING_B,
		MODELCONDITION_RELOADING_C,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType PreAttack[WEAPONSLOT_COUNT] = {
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

	static const ModelConditionFlagType Using[WEAPONSLOT_COUNT] = {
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

//-------------------------------------------------------------------------------------------------
/** What a weapon must be able to target to target this victim. OpenCNC: for weapon sets with Red Alert 3's
	weapons (ra3), also Red Alert 3's class of what is not in the air (Weapon.h, WEAPON_ANTI_RA3_SURFACE):
	a building, a unit on the water, one under it, a unit on land; and infantry or vehicle. Zero Hour's weapons never have
	those bits, so what they can target does not change. */
static Int getVictimAntiMask(const Object* victim, Bool ra3 = false)
{
	Int mask = getZeroHourVictimAntiMask(victim);
	if (!ra3 || victim->isKindOf(KINDOF_PROJECTILE) || victim->isKindOf(KINDOF_SMALL_MISSILE) ||
		victim->isKindOf(KINDOF_BALLISTIC_MISSILE))
		return mask;
	// (R11.2 (3)) Red Alert 3's classes, as its data uses them: a building on land is ANTI_GROUND too (the Riptide's and
	// the dolphin's torpedoes forbid ANTI_GROUND to keep off buildings on land), one on the water ANTI_WATER; a vehicle in
	// the air is ANTI_VEHICLE too (the terror drone forbids ANTI_AIRBORNE_VEHICLE to keep off aircraft), infantry
	// ANTI_INFANTRY. GGC_RA3_ANTI_OLD=1: as before (a building only ANTI_STRUCTURE, the air nothing more)
	const Bool old = WeaponSet::ra3AntiOld();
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
		const Bool waterAntiFix = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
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
Bool WeaponSet::antiMaskTakes(Int antiMask, const Object *victim, Int forbiddenMask)
{
	if (ra3AntiOld())
		forbiddenMask = 0;
	return victim && antiAllows(antiMask, forbiddenMask,
	                            getVictimAntiMask(victim, ((antiMask | forbiddenMask) & WEAPON_ANTI_RA3_SURFACE) != 0));
}

//-------------------------------------------------------------------------------------------------
Int WeaponSet::victimAntiMask(const Object *victim, Bool ra3)
{
	return victim ? getVictimAntiMask(victim, ra3) : 0;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::ra3AntiOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_ANTI_OLD") && GGC_LOGIC_ENV("GGC_RA3_ANTI_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::ra3ChoiceOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD") && GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD")[0] == '1';
	return old;
}

Bool WeaponSet::ra3FriendWeaponTargetOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FRIEND_WEAPON_TARGET_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool WeaponSet::ra3ForceAttackFriendOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FORCE_ATTACK_FRIEND_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool WeaponSet::ra3ForceAttackHoverClickOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FORCE_ATTACK_HOVER_CLICK_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool WeaponSet::ra3IsTargetForceAttacked(const Object *source, const Object *victim)
{
	if (!ra3ForceAttackFriendOn() || source == nullptr)
		return FALSE;
	if (!ra3IsSourceForceAttacking(source, FALSE))
		return FALSE;
	if (!ra3ForceAttackHoverClickOn())
		return TRUE;
	const AIUpdateInterface *ai = source->getAI();
	if (!ai)
		return TRUE;
	return victim != nullptr && (victim == ai->getCurrentVictim() || victim == const_cast<AIUpdateInterface *>(ai)->getGoalObject());
}

Bool WeaponSet::ra3IsSourceForceAttacking(const Object *source, Bool explicitForced)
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
	const AIUpdateInterface *ai = source->getAI();
	return ai != nullptr && (ai->getAIStateType() == AI_FORCE_ATTACK_OBJECT || ai->getAIStateType() == AI_ATTACK_POSITION);
}

static Bool weaponTakes(const Weapon *weapon, const Object *source, const Object *victim, Bool isForced = FALSE);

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
Int WeaponSet::ra3ChooseInGroup(Int group, const Object *obj, const Object *victim, CommandSourceType cmdSource, Bool &found) const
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
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != group)
			continue;
		const Weapon *weapon = m_weapons[i];
		if (!weapon)
			continue;
		// OpenCNC (rules 4, E275 12-18, FIRE_STATUS: WPN-6, 6FEB30, E1 + E2) both 79B8D0 candidate pick and 712FE0 fallback require
		// RequiredFiringObjectStatus all held and ForbiddenFiringObjectStatus all clear (e.g. Jet Tengu ground gun forbids AIRBORNE_TARGET)
		if (!weapon->getTemplate()->ra3FiringStatusAllows(obj))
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
		if (Weapon::ra3AmmoPickOn())
		{
			if (weapon->ra3PickSkipsEmpty())
				continue;
		}
		else
		if (weapon->getStatus() == OUT_OF_AMMO && !weapon->getAutoReloadsClip())
			continue;
		if (!weaponTakes(weapon, obj, victim, ra3IsTargetForceAttacked(obj, victim)))
			continue;
		const Bool ready = m_curWeaponTemplateSet->isNoInterleavedFiring() ? weapon->getStatus() != OUT_OF_AMMO
		                                                                    : weapon->getStatus() == READY_TO_FIRE;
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
	(79B8D0: chooseBestWeaponForTarget); +24 the remembered one (m_ra3IlMem). STAND-IN: the slot = the current weapon's RA3 group, only
	those on the current weapon's turret (or none); FIRST_AVAILABLE always (RANDOM, the XSD's default and the infiltrator's: with the
	game's data at most one Ready candidate here, Rand_rangeInt(0, 0) draws nothing, R45A-12 / RANDINT_EQ: the same); slot vt+44 (asked
	first, false: no request) not ours (E0). The pick asks; whether it fires is the request's own test (759DF0: range, aim, the view) */
// (E253 12-14, comments only: the 51st round) the slot = the current weapon's group on its turret: the original's (R51-70 = r51_result_C
// R51-70: 78B5F0 walks +0x94, each Ordering's one whose condition passed, 776800 empties the others, E2 + E1; our weapon set is chosen by
// its statuses and upgrades already: E245-D1, no longer a STAND-IN); slot vt+44 is 6DBEA0 "the slot has a weapon" (R51-82 = R51E-12,
// cmp byte [ecx+0A4h],0 / setg, E2): ours picks nothing from an empty slot either, equivalent, no longer a STAND-IN. FIRST_AVAILABLE
// always stays one (E240-D3). Its place in the round: AIUpdate.cpp (E253, INTERLEAVE_PICK_AFTER: ra3InterleaveRepick)
//-------------------------------------------------------------------------------------------------
void WeaponSet::ra3InterleavePick(const Object *obj)
{
	m_ra3IlRestore = -1;
	m_ra3IlPicked = -1;
	m_ra3IlBefore = -2;    // (E253, INTERLEAVE_PICK_AFTER) not run yet
	if (obj == nullptr || m_curWeaponTemplateSet == nullptr || !m_curWeaponTemplateSet->hasRA3Groups() || !isRA3InterleavedFiring() ||
		isCurWeaponLocked() || !Weapon::ra3InterleavePickOn())
		return;
	const Int cur = (Int)m_curWeapon;
	if (cur < 0 || cur >= WEAPONSLOT_COUNT || m_weapons[cur] == nullptr || !m_weapons[cur]->getTemplate()->hasRA3Times())
		return;
	const Int group = m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)cur);
	const AIUpdateInterface *ai = obj->getAI();
	const WhichTurretType tur = ai != nullptr ? ai->getWhichTurretForWeaponSlot((WeaponSlotType)cur, nullptr) : TURRET_INVALID;
	auto inSlot = [&](Int i) -> Bool
	{
		if (i < 0 || i >= WEAPONSLOT_COUNT || m_weapons[i] == nullptr || !m_weapons[i]->getTemplate()->hasRA3Times() ||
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
	const Bool keepMidClip = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(hammerIlOld != nullptr && hammerIlOld[0] == '1');
	if (inSlot(mem))
	{
		const Weapon *mw = m_weapons[mem];
		const Int s = mw->ra3MachineStateNow();
		const Int clipCap = mw->getTemplate() ? mw->getTemplate()->getClipSize() : 0;
		const Bool midClip = keepMidClip && clipCap > 1 && mw->getRemainingAmmo() > 0 && (Int)mw->getRemainingAmmo() < clipCap;
		if (s != 5 && (mem == cur || s != 0 || midClip))
			pick = mem;
	}
	// 78B668-78B68E: else the current one when Ready
	if (pick < 0 && m_weapons[cur]->ra3MachineStateNow() == 0)
		pick = cur;
	// 78B6B5 on: else (style 0, FIRST_AVAILABLE) the first Ready one of the slot's
	if (pick < 0)
		for (Int i = 0; i < WEAPONSLOT_COUNT && pick < 0; ++i)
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
void WeaponSet::ra3InterleaveRestore()
{
	if (m_ra3IlRestore >= 0 && (Int)m_curWeapon == m_ra3IlPicked)
		m_curWeapon = (WeaponSlotType)m_ra3IlRestore;
	m_ra3IlRestore = -1;
	m_ra3IlPicked = -1;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER) WeaponSet.h; GGC_RA3_INTERLEAVE_PICK_AFTER_OLD=1: nothing (the
/// first pick only, before the PreFire step: E240-D4's STAND-IN, as before)
void WeaponSet::ra3InterleaveRepick(const Object *obj)
{
	if (m_ra3IlBefore == -2 || !Weapon::ra3InterleavePickAfterOn())
		return;
	if (m_ra3IlRestore >= 0 && (Int)m_curWeapon == m_ra3IlPicked)
		m_curWeapon = (WeaponSlotType)m_ra3IlRestore;
	m_ra3IlMem = m_ra3IlBefore;
	ra3InterleavePick(obj);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON) WeaponSet.h
void WeaponSet::ra3ClearMarks(ObjectID armor)
{
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr && m_weapons[i]->ra3MarkTo(nullptr) == armor)
			m_weapons[i]->ra3MarkSet(INVALID_ID, 0);
	for (Weapon *w : m_ra3Cache)
		if (w->ra3MarkTo(nullptr) == armor)
			w->ra3MarkSet(INVALID_ID, 0);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28 = R52-46, 7AD288-7AD2CB, E2 + E3) WeaponSet.h
void WeaponSet::ra3ParkedStep(const Object *obj)
{
	if (obj == nullptr || !Weapon::ra3ParkedStepOn())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Weapon *w : m_ra3Cache)
	{
		if (w->ra3EnterDueFrame() != 0 && now >= w->ra3EnterDueFrame())
		{
			Weapon::ra3ParkedEnter(w, obj);
			ra3CacheNote(obj, w, "parked, its Fire over: stepped");
		}
		w->ra3ParkedReadyMark(obj);
	}
}

UnsignedInt WeaponSet::ra3ParkedEnterPending() const
{
	UnsignedInt soonest = 0;
	if (Weapon::ra3ParkedStepOn())
		for (const Weapon *w : m_ra3Cache)
		{
			if (w->ra3EnterDueFrame() != 0 && (soonest == 0 || w->ra3EnterDueFrame() < soonest))
				soonest = w->ra3EnterDueFrame();
			const UnsignedInt readyDue = w->ra3ParkedReadyDueFrame();
			if (readyDue != 0 && (soonest == 0 || readyDue < soonest))
				soonest = readyDue;
		}
	return soonest;
}

Weapon *WeaponSet::ra3ParkedTake(const AsciiString &name, std::vector<Weapon *> &taken)
{
	if (!Weapon::ra3ParkedStepOn())
		return nullptr;
	for (Weapon *w : m_ra3Cache)
	{
		if (!(w->getName() == name))
			continue;
		Bool had = FALSE;
		for (const Weapon *t : taken)
			had = had || t == w;
		if (had)
			continue;
		taken.push_back(w);
		return w;
	}
	return nullptr;
}

Int WeaponSet::ra3ShotsFiredAtTarget(const Object *victim, const Coord3D *pos) const
{
	Int total = 0;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr)
			total += m_weapons[i]->ra3ShotsAtTarget(victim, pos);
	for (const Weapon *w : m_ra3Cache)
		if (w != nullptr)
			total += w->ra3ShotsAtTarget(victim, pos);
	return total;
}

void WeaponSet::ra3LeftAimAll()
{
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		if (m_weapons[i] != nullptr)
			m_weapons[i]->ra3LeftAim();
	for (Weapon *w : m_ra3Cache)
		if (w != nullptr)
			w->ra3LeftAim();
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::ra3ReachOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_REACH_OLD") && GGC_LOGIC_ENV("GGC_RA3_REACH_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::antiAllows(Int antiMask, Int forbiddenMask, Int victimMask)
{
	if (ra3AntiOld())
		forbiddenMask = 0;
	return (antiMask & victimMask) != 0 && (forbiddenMask & victimMask) == 0;
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (3)) whether a weapon may target the victim: one of its RequiredAntiMask classes, none of its ForbiddenAntiMask
	ones (Red Alert 3), and, for Red Alert 3's weapons, not every one of its effects refusing it */
static Bool weaponTakes(const Weapon *weapon, const Object *source, const Object *victim, Bool isForced)
{
	if (!weapon->getTemplate()->ra3FiringStatusAllows(source))
		return false;
	const Int anti = weapon->getAntiMask(), forbidden = WeaponSet::ra3AntiOld() ? 0 : weapon->getForbiddenAntiMask();
	const Int mask = getVictimAntiMask(victim, ((anti | forbidden) & WEAPON_ANTI_RA3_SURFACE) != 0);
	if (!WeaponSet::antiAllows(anti, forbidden, mask))
		return false;
	return !weapon->getTemplate()->ra3EffectsRefuse(victim, source, 0, isForced);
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
static Bool ra3SlotAimPasses(const WeaponTemplateSet *set, Object *source, Int slot, const Weapon *weapon, const Object *victim)
{
	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": SCAN, R52A-22) a slot turret's own target's round
	// (RA3AIUpdateInterface::ra3FireSlotTurretsOwn): that turret's slot alone
	if (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 &&
			(set == nullptr || set->getRA3SlotId((WeaponSlotType)slot) != RA3AIUpdateInterface::s_ra3OnlySlotTurret))
		return FALSE;
	if (set == nullptr || !TurretAI::ra3SlotTurretsOn())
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
	const Real angle = ThePartitionManager->getRelativeAngle2D(source, victim);
	const Bool faces = fabs(angle) <= tolerance;
	if (s_log)
		fprintf(stderr, "[slotturret] f%u %u %s: slot %d (RA3 slot %d, a hardpoint) %s at %u: the body %.1f deg off, at most %.1f: %s\n",
			TheGameLogic->getFrame(), (unsigned)source->getID(), source->getTemplate()->getName().str(), slot,
			set->getRA3SlotId((WeaponSlotType)slot), weapon->getName().str(), (unsigned)victim->getID(), angle * 57.29578f,
			tolerance * 57.29578f, faces ? "fires" : "held");
	return faces;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt WeaponSet::getIndependentSlots() const
{
	return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getIndependentSlots() : 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: Red Alert 3's weapon slots fire on their own. The slots that are not independent are alternatives
	(the current weapon is one of them); each independent slot is a group of its own. Every weapon of another
	group than the current weapon's that is ready, may target the victim and reaches it fires at it (without
	waiting for a turret or an aiming delay). */
void WeaponSet::fireIndependentWeapons(Object *source, Object *victim)
{
	const UnsignedInt independent = getIndependentSlots();
	if (!independent || !source || !victim || victim->isEffectivelyDead())
		return;
	auto group = [independent](Int slot) { return (independent >> slot & 1) ? slot + 1 : 0; };
	const Bool onlySlotOwn = (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 && RA3AIUpdateInterface::rauMultiTurretOn(source));
	// (R11.2 (5)) Red Alert 3's slots: each fires the weapon it chooses (ra3ChooseInGroup)
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld())
	{
		const Int current = m_curWeaponTemplateSet->getRA3Group(m_curWeapon);
		for (Int g = 0; g < WEAPONSLOT_COUNT; ++g)
		{
			if (!onlySlotOwn && g == current)
				continue;
			Bool chosen = FALSE;
			const CommandSourceType indepCmdSrc = ra3IsTargetForceAttacked(source, victim) ? CMD_FROM_PLAYER : CMD_FROM_AI;
			const Int slot = ra3ChooseInGroup(g, source, victim, indepCmdSrc, chosen);
			if (!chosen || (!onlySlotOwn && slot == m_curWeapon))
				continue;
			Weapon *weapon = m_weapons[slot];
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
	for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		Weapon *weapon = m_weapons[slot];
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
static Bool ra3SlotAimPassesPos(const WeaponTemplateSet *set, Object *source, Int slot, const Weapon *weapon, const Coord3D *pos)
{
	if (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 &&
			(set == nullptr || set->getRA3SlotId((WeaponSlotType)slot) != RA3AIUpdateInterface::s_ra3OnlySlotTurret))
		return FALSE;
	if (set == nullptr || !TurretAI::ra3SlotTurretsOn() || pos == nullptr)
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

void WeaponSet::fireIndependentWeapons(Object *source, const Coord3D *pos)
{
	const char *multiPosOld = GGC_LOGIC_ENV("GGC_RA3_MULTI_TURRET_POS_OLD");
	if (multiPosOld != nullptr && multiPosOld[0] == '1')
		return;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return;
	const UnsignedInt independent = getIndependentSlots();
	if (!independent || !source || !pos)
		return;
	const Int pointMask = (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y)) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
	auto weaponTakesPoint = [pointMask, source](const Weapon *w) -> Bool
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
		for (Int g = 0; g < WEAPONSLOT_COUNT; ++g)
		{
			if (g == current)
				continue;
			Int chosenSlot = -1;
			for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			{
				if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != g)
					continue;
				const Weapon *w = m_weapons[i];
				if (!weaponTakesPoint(w))
					continue;
				if (chosenSlot < 0 || m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i) == RA3_PREFER_MOST_DAMAGE ||
				    m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i) == RA3_PREFER_GRAB_OVER_DAMAGE)
					chosenSlot = i;
			}
			if (chosenSlot < 0 || chosenSlot == m_curWeapon)
				continue;
			Weapon *weapon = m_weapons[chosenSlot];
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
void WeaponSet::weaponSetOnWeaponBonusChange(const Object *source)
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		Weapon *weapon = m_weapons[ i ];
		if( weapon )
		{
			weapon->onWeaponBonusChange(source);
		}
	}
	// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, E2 + E3) the parked weapons too (E253-D3's STAND-IN
	// gone). GGC_RA3_PARKED_STEP_OLD=1: the slots' only, as before
	if (Weapon::ra3ParkedStepOn())
		for (Weapon *ra3W : m_ra3Cache)
			ra3W->onWeaponBonusChange(source);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::isAnyWithinTargetPitch(const Object* obj, const Object* victim) const
{
	if (!m_hasPitchLimit)
		return true;

	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon* weapon = m_weapons[ i ];
		if (weapon && weapon->isWithinTargetPitch(obj, victim))
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
CanAttackResult WeaponSet::getAbleToAttackSpecificObject( AbleToAttackType attackType, const Object* source, const Object* victim, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{

	// basic sanity checks.
	if (!source ||
			!victim ||
			source->isEffectivelyDead() ||
			victim->isEffectivelyDead() ||
			source->isDestroyed() ||
			victim->isDestroyed() ||
			victim == source)
		return ATTACKRESULT_NOT_POSSIBLE;

	Bool sameOwnerForceAttack = ((source->getControllingPlayer() == victim->getControllingPlayer()) && isForcedAttack(attackType));

// ----- examine VICTIM to determine legality of attack

	//
	// an "OBJECT_STATUS_MASKED" object is not really a valid target for attacking, this masked
	// status is an "override" that can be applied to objects that are otherwise totally
	// valid targets when we really really really don't want anything in the world
	// being able to attack stuff
	//
	if (victim->testStatus(OBJECT_STATUS_MASKED))
		return ATTACKRESULT_NOT_POSSIBLE;

	// And this is the KINDOF version, for things that aren't really game objects, but need to have "life"
	// so they can have lifetimeupdates and vision
	if (victim->isKindOf(KINDOF_UNATTACKABLE))
		return ATTACKRESULT_NOT_POSSIBLE;

	// this object is not currently auto-acquireable
	if (victim->testStatus(OBJECT_STATUS_NO_ATTACK_FROM_AI) && commandSource == CMD_FROM_AI)
		return ATTACKRESULT_NOT_POSSIBLE;

  Bool allowStealthToPreventAttacks = TRUE;
	if (source->testStatus(OBJECT_STATUS_IGNORING_STEALTH) || sameOwnerForceAttack)
		allowStealthToPreventAttacks = FALSE;
  if( isForcedAttack( attackType ) && victim->isKindOf( KINDOF_DISGUISER ) )
  {
    // force-attack allows you to attack disguised things, which also happen to be stealthed.
    // since we normally disallow attacking stealthed things (even via force-fire), we check
    // for disguised and explicitly ignore stealth in that case
		if( victim->testStatus( OBJECT_STATUS_DISGUISED ) )
  	  allowStealthToPreventAttacks = FALSE;
  }

	// If an object is stealthed and hasn't been detected yet, then it is not a valid target to fire
	// on.
	if (allowStealthToPreventAttacks &&
				victim->testStatus(OBJECT_STATUS_STEALTHED) &&
				!victim->testStatus(OBJECT_STATUS_DETECTED))
	{
		if( !victim->isKindOf( KINDOF_DISGUISER ) )
		{
			return ATTACKRESULT_NOT_POSSIBLE;
		}
		else
		{
			//Exception case -- don't return false if we are a bomb truck disguised as an enemy vehicle.
			if( victim->isDisguised() )
			{
				Player *ourPlayer = source->getControllingPlayer();
				Player *otherPlayer = ThePlayerList->getNthPlayer( victim->getDisguisedPlayerIndex() );
				if( ourPlayer && otherPlayer )
				{
					if( ourPlayer->getRelationship( otherPlayer->getDefaultTeam() ) != ENEMIES )
					{
						//Our stealthed & undetected object is disguised as a unit not perceived to be our enemy.
						return ATTACKRESULT_NOT_POSSIBLE;
					}
				}
			}
		}
	}

	// If the victim is fully fogged or fully shrouded, then we cannot attack them
	// GS -- Shroud only applies in decision making to Player owned objects and when the source is not from script
	// SRJ -- ignore shroud checks if mode is CONTINUED and the target is immobile, since presumably
	// we know where it is (and it's not going anywhere); this prevents wonky behavior if you have planes attack
	// a deshrouded thing, which becomes reshrouded before they get there (basically the planes circle once in order
	// to deshroud it again, and get nailed by AA fire in the meantime)

	// GS -- Fog no longer prevents attacking at all.  it prevents targeting in findClosestEnemy.  Leaving this
	// here commented out to show that shroud should not be checked.
//  const Player* sourceController = source->getControllingPlayer();
//	if( sourceController
 //   && sourceController->getPlayerType() == PLAYER_HUMAN
//		&& commandSource != CMD_FROM_SCRIPT
//		&& !(isContinuedAttack(attackType) && victim->isKindOf(KINDOF_IMMOBILE))
//		&&  victim->getShroudedStatus(sourceController->getPlayerIndex()) >= OBJECTSHROUD_FOGGED
//		)
//	{
//		return ATTACKRESULT_NOT_POSSIBLE;
//	}

	//
	// At least one of the following must be true:
	//
	// -- victim is our enemy
	// -- victim is a Bridge Tower (they are always neutral)
	// -- victim is a non-allied Mine
	// -- attack mode is force attack
	//
	// if none of the above is true, we can't attack. sorry!
	//
	Relationship r = source->getRelationship(victim);
	const Bool ra3FriendTarget = ra3FriendWeaponTargetOn();
	if (r != ENEMIES &&
			!isForcedAttack(attackType) &&
// GS			!victim->isKindOf( KINDOF_BRIDGE_TOWER ) && // Repairing bridges cut 12/12/02, so attacking is too
			!(victim->isKindOf( KINDOF_MINE ) && r != ALLIES))
	{
		//Only reject this if the command is from a player. If scripts or AI order attacks, they don't
		//care about relationships (and fixes broken scripts).
		// OpenCNC (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-16, 83AEE0 -> 79A620 -> 713950, E2 + test29-1-p40 E3) an ally is
		// passed on to the weapons' own RadiusDamageAffects (ALLIES) and nugget tests instead of being rejected here
		if( commandSource == CMD_FROM_PLAYER && !(ra3FriendTarget && r == ALLIES) &&
				(!victim->testScriptStatusBit( OBJECT_STATUS_SCRIPT_TARGETABLE ) || r == ALLIES) )
		{
			//Unless the object has a map property that sets it to be targetable (and not allied), then give up.
			return ATTACKRESULT_NOT_POSSIBLE;
		}
	}

	// if the victim is contained within an enclosing container, it cannot be attacked directly
	const Object* victimsContainer = victim->getContainedBy();
	if (victimsContainer != nullptr && victimsContainer->getContain()->isEnclosingContainerFor(victim) == TRUE)
	{
		return ATTACKRESULT_NOT_POSSIBLE;
	}

	// check if the container has an apparent controller, that controller must be an enemy
	// (unless this is a force-attack)
	if (!isForcedAttack(attackType))
	{
		const ContainModuleInterface* victimContain = victim->getContain();
		if (victimContain)
		{
			const Player* victimApparentController = victimContain->getApparentControllingPlayer(source->getControllingPlayer());
			const Relationship appRel = (victimApparentController && source->getTeam())
				? source->getTeam()->getRelationship(victimApparentController->getDefaultTeam()) : r;
			if (victimApparentController && appRel != ENEMIES)
			{
				//Only reject this if the command is from a player. If scripts or AI order attacks, they don't
				//care about relationships (and fixes broken scripts).
				if( commandSource == CMD_FROM_PLAYER && !(ra3FriendTarget && appRel == ALLIES) &&
						(!victim->testScriptStatusBit( OBJECT_STATUS_SCRIPT_TARGETABLE ) || r == ALLIES) )
				{
					//Unless the object has a map property that sets it to be targetable (and not allied), then give up.
					return ATTACKRESULT_NOT_POSSIBLE;
				}
			}
		}
	}

	//Check if the shot itself is valid!
	CanAttackResult shotRes = getAbleToUseWeaponAgainstTarget( attackType, source, victim, victim->getPosition(), commandSource, specificSlot );
	// (E272, FRIEND_WEAPON_TARGET: R52-79 = R52C-18, B107E0 line 160 E2 + test29-1-p40 E3) outside force-attack mode, a player hover/click
	// that no weapon accepts falls back to the plain arrow / move handler (NOT_POSSIBLE), never the cant-attack cursor (INVALID_SHOT)
	if (ra3FriendTarget && commandSource == CMD_FROM_PLAYER && !isForcedAttack(attackType) && shotRes == ATTACKRESULT_INVALID_SHOT)
		return ATTACKRESULT_NOT_POSSIBLE;
	return shotRes;
}

//-------------------------------------------------------------------------------------------------
//This is formerly the 2nd half of getAbleToAttackSpecificObject
//This function is responsible for determining if our object is physically capable of attacking the target and it
//supports both victim or position.
CanAttackResult WeaponSet::getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{

	//First determine if we are attacking an object or the ground and get the
	//appropriate weapon anti mask.
	WeaponAntiMaskType targetAntiMask;
	const char *waterAntiOld = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
	const Bool waterAntiFix = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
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
				targetAntiMask = posOnWater ? WEAPON_ANTI_WATER : (WeaponAntiMaskType)(WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND);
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
	const Bool ra3AllSlotsRange = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(ykAirOld != nullptr && ykAirOld[0] == '1');
	const Int slotEnd = ra3AllSlotsRange ? (Int)WEAPONSLOT_COUNT : (Int)(WEAPONSLOT_COUNT - 1);
	for (Int slot = 0; slot < slotEnd; ++slot)
	{
		if (ra3AllSlotsRange && specificSlot != (WeaponSlotType)-1 && slot != (Int)specificSlot)
			continue;
		Weapon *weaponToTestForRange = ra3AllSlotsRange ? m_weapons[ slot ] : m_weapons[ m_curWeapon ];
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
				Int pFirst = isCurWeaponLocked() ? m_curWeapon : (specificSlot != (WeaponSlotType)-1 ? specificSlot : WEAPONSLOT_COUNT - 1);
				Int pLast  = isCurWeaponLocked() ? m_curWeapon : (specificSlot != (WeaponSlotType)-1 ? specificSlot : PRIMARY_WEAPON);
				Bool anySlotTakesPos = FALSE;
				for (Int i = pFirst; i >= pLast; --i)
				{
					const Weapon *w = m_weapons[i];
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
			first = WEAPONSLOT_COUNT - 1;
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
			Weapon *weapon = m_weapons[ i ];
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
Bool WeaponSet::chooseBestWeaponForTarget(const Object* obj, const Object* victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource)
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
		    TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(banzaiOld != nullptr && banzaiOld[0] == '1'))
		{
			const Coord3D *vPos = obj->getAI() ? obj->getAI()->getCurrentVictimPos() : nullptr;
			const Int posMask = vPos
				? ((TheTerrainLogic && TheTerrainLogic->isUnderwater(vPos->x, vPos->y)) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND)
				: (WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER);
			const Real dist = vPos ? sqrtf(sqr(obj->getPosition()->x - vPos->x) + sqr(obj->getPosition()->y - vPos->y) + sqr(obj->getPosition()->z - vPos->z)) : 0.0f;
			Int fallback = -1;
			for (Int g = 0; g < WEAPONSLOT_COUNT; ++g)
			{
				Int best[2] = { -1, -1 };
				Real score[2] = { 0.0f, 0.0f };
				for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
				{
					if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != g)
						continue;
					const Weapon *w = m_weapons[i];
					if (!w || !w->getTemplate()->ra3FiringStatusAllows(obj))
						continue;
					if (fallback < 0)
						fallback = i;
					if (vPos && (w->getTemplate()->getForbiddenAntiMask() & posMask) != 0)
						continue;
					if ((w->getAntiMask() & (posMask | WEAPON_ANTI_GROUND)) == 0)
						continue;
					if (Weapon::ra3AmmoPickOn() ? w->ra3PickSkipsEmpty() : (w->getStatus() == OUT_OF_AMMO && !w->getAutoReloadsClip()))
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
		Int fallback = -1;
		for (Int g = 0; g < WEAPONSLOT_COUNT; ++g)
		{
			Bool chosen = FALSE;
			const Int slot = ra3ChooseInGroup(g, obj, victim, cmdSource, chosen);
			if (chosen)
			{
				m_curWeapon = (WeaponSlotType)slot;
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
	for (Int i = WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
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

		Weapon* weapon = m_weapons[i];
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
void WeaponSet::reloadAllAmmo(const Object *obj, Bool now)
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		Weapon* weapon = m_weapons[i];
		if (weapon != nullptr)
		{
			if (now)
				weapon->loadAmmoNow(obj);
			else
				weapon->reloadAmmo(obj);
		}
	}
	// OpenCNC (rules 4, E268 12-16, PARKED_STEP: R52TB-28) the parked weapons too. GGC_RA3_PARKED_STEP_OLD=1: the slots' only, as before
	if (Weapon::ra3ParkedStepOn())
		for (Weapon *ra3W : m_ra3Cache)
		{
			if (now)
				ra3W->loadAmmoNow(obj);
			else
				ra3W->reloadAmmo(obj);
		}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::isOutOfAmmo() const
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon* weapon = m_weapons[i];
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
const Weapon* WeaponSet::findAmmoPipShowingWeapon() const
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon *weapon = m_weapons[ i ];
		if (weapon && weapon->isShowsAmmoPips())
		{
			return weapon;
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Weapon* WeaponSet::findWaypointFollowingCapableWeapon()
{
	for( Int i = WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON; i-- )
	{
		if( m_weapons[i] && m_weapons[i]->isCapableOfFollowingWaypoint() )
		{
			return m_weapons[i];
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt WeaponSet::getMostPercentReadyToFireAnyWeapon() const
{
	UnsignedInt mostReady = 0;
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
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
// A special type of command demands that you use this (normally unchooseable) weapon
// until told otherwise.
Bool WeaponSet::setWeaponLock( WeaponSlotType weaponSlot, WeaponLockType lockType )
{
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
// Either we have successfully fired a full clip of our special attack, or we have switched
// weaponsets entirely, or any Player issued command besides special attack has been given.
void WeaponSet::releaseWeaponLock(WeaponLockType lockType)
{
	if( m_curWeaponLockedStatus == NOT_LOCKED )
		return;// Nothing to do

	if (lockType == LOCKED_PERMANENTLY)
	{
		// all locks released.
		m_curWeaponLockedStatus = NOT_LOCKED;
	}
	else if (lockType == LOCKED_TEMPORARILY)
	{
		// only unlocked if the current lock is temporary.
		if (m_curWeaponLockedStatus == LOCKED_TEMPORARILY)
			m_curWeaponLockedStatus = NOT_LOCKED;
	}
	else
	{
		DEBUG_CRASH(("calling releaseWeaponLock with NOT_LOCKED makes no sense. why did you do this?"));
	}
}

//-------------------------------------------------------------------------------------------------
Weapon* WeaponSet::getWeaponInWeaponSlot(WeaponSlotType wslot) const
{
	return m_weapons[wslot];
}

//-------------------------------------------------------------------------------------------------
	//When an AIAttackState is over, it needs to clean up any weapons that might be in leech range mode
	//or else those weapons will have unlimited range!
void WeaponSet::clearLeechRangeModeForAllWeapons()
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		Weapon* weapon = m_weapons[ i ];
		if( weapon )
		{
			//Just clear the leech range active flag.
			weapon->setLeechRangeActive( FALSE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::isSharedReloadTime() const
{
	if (m_curWeaponTemplateSet)
		return m_curWeaponTemplateSet->isSharedReloadTime();
	return false;
}

