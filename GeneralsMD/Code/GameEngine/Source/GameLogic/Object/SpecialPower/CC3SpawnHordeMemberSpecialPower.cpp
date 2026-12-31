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
// CC3SpawnHordeMemberSpecialPower.cpp -- Kane's Wrath 1.02 dynamic horde
// segment growth special power (Mechapede: AlienCustomizableVehicle,
// Reaper17CustomizableVehicle, Traveler59CustomizableVehicle).
//
// Retail KW 1.02 IDA evidence:
// - ModuleHandler: 0x006A470D (asset 0xA9778E00, sizeof 0x48 = 72)
// - Constructors / Destructor: 0x0061DE67, 0x0061DE77 / 0x0061DED0
// - canUse (vt20[19] +0x4C): 0x00655CF6 -> checks KINDOF_HORDE (bit 111),
//   HordeContain (0x0060C27F), maxSlots (0x005ECB7E, +212 = 8),
//   curCountExcludingBanner (0x005ECB5D), curCount + sum(Count) <= maxSlots,
//   then SpecialPowerModule::canUse (0x0064130B).
// - doSpecialPower (vt20[11] +0x2C): 0x0066964D -> sets backwards reform
//   (0x00665A6A) if none reforming (0x006104C4), re-checks slot capacity,
//   rotates optional SpawnOffset by caster orientation (+0x44), spawns via
//   HordeContain::spawnNewMember (0x0069B849 -> next spot 0x00652891),
//   grants GrantUpgradeOnSpawn (0x0063811F), plays SpawnFX (0x004B5F0D),
//   then calls SpecialPowerModule::doSpecialPower (0x006562C6).
// - RECHARGE_ALL_OBJECT_POWERS_ON_USE (SpecialPowerTemplate Flag bit 26):
//   0x00655F01 -> Object::rechargeAllSpecialPowers(1.0f, false) 0x005F652D
//   -> SpecialPowerModule::onRechargeSpecialPowers 0x00600CB5 ->
//   startPowerRecharge(1.0f) 0x0060024A for all non-IS_PLAYER_POWER modules.
// - HordeContain BannerCarrier / FollowTheLeader / DestroyHordeOnBannerDeath:
//   0x0069BAF2 (spawn banner), 0x00651F31 / 0x0060BAC4 (snake follow),
//   0x0068C1FB (kill remaining segments when banner carrier dies).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3SpawnHordeMemberSpecialPower.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "GameClient/ControlBar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace
{
const Real kDefaultMechapedeSegmentSpacing = 18.0f;
const Int kDefaultMechapedeMaxSlots = 8;

Coord3D rotateOffset2D( const Coord3D &origin, const Coord2D &offset, Real heading )
{
	const Real c = Cos( heading );
	const Real s = Sin( heading );
	Coord3D out = origin;
	out.x += c * offset.x - s * offset.y;
	out.y += s * offset.x + c * offset.y;
	if (TheTerrainLogic != nullptr)
		out.z = TheTerrainLogic->getGroundHeight( out.x, out.y );
	return out;
}

Real dist2D( const Coord3D &a, const Coord3D &b )
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return sqrtf( dx * dx + dy * dy );
}

Bool isHordeObject( const Object *obj )
{
	if (obj == nullptr || obj->getTemplate() == nullptr)
		return FALSE;
	return RA3GameObjectTemplate::of( obj->getTemplate() ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "HORDE" ) ) ||
		RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "HORDE" ) || obj->isKindOf( KINDOF_MOB_NEXUS );
}

void initSpawnedHordeMember( Object *squad, Object *member )
{
	if (squad == nullptr || member == nullptr)
		return;
	member->setProducer( squad );
	if (RA3HordeMemberUpdate *mu = RA3HordeMemberUpdate::of( member ))
		mu->onEnslave( squad );
	// KW 1.02 0x0069B946 -> 0x0062E3EB: sync experience sink and min veterancy level
	if (ExperienceTracker *xp = member->getExperienceTracker())
	{
		xp->setExperienceSink( squad->getID() );
		xp->setMinVeterancyLevel( squad->getVeterancyLevel(), FALSE );
	}
	// KW 1.02 0x0069B959 (vt_contain[+0x1A8]): copy horde object upgrades to spawned member
	RA3ObjectExtension::giveUpgradesOf( member, squad );
	// KW 1.02 0x0069B996 -> 0x004BC9B2: copy active attribute modifiers from horde to member
	if (const SageAttributeModifierPool *srcPool = SageAttributeModifierPool::of( squad ))
		if (SageAttributeModifierPool *dstPool = SageAttributeModifierPool::of( member ))
			dstPool->takeFrom( *srcPool );
	for (BehaviorModule **bm = member->getBehaviorModules(); bm != nullptr && *bm != nullptr; ++bm)
		if (CreateModuleInterface *create = (*bm)->getCreate())
			create->onBuildComplete();
}

template <typename SP>
Bool checkTemplateRechargeFlag( const SP *sp )
{
	if (sp == nullptr)
		return FALSE;
	if constexpr (requires { sp->kwRechargeAllObjectPowersOnUse(); })
	{
		if (sp->kwRechargeAllObjectPowersOnUse())
			return TRUE;
	}
	// Direct binary asset lookup for KW SpecialPowerTemplateBitFlag bit 26 (0x04000000)
	if (sp->getGame() != Sage::Game::KanesWrath && Sage::currentGame() != Sage::Game::KanesWrath)
		return FALSE;
	static std::map<const RA3SpecialPowerTemplate *, Bool> s_cache;
	const auto it = s_cache.find( sp );
	if (it != s_cache.end())
		return it->second;
	Bool hasBit26 = FALSE;
	SageAssetManager *mgr = SageAssetManager::forEngineName( sp->getName().str() );
	if (mgr != nullptr && mgr->game() == Sage::Game::KanesWrath)
	{
		Sage::ScopedGame sg( mgr->game() );
		const std::string rawName = Sage::stripDefinitionPrefix( sp->getName().str() );
		const Sage::Asset *a = mgr->find( "SpecialPowerTemplate", rawName.c_str() );
		if (a != nullptr && a->data != nullptr)
		{
			const std::vector<uint32_t> words = Sage::TokenObject::root( *a ).getFlags( "Flags", 1 );
			if (!words.empty() && (words[0] & (1u << 26)) != 0)
				hasBit26 = TRUE;
		}
	}
	s_cache[sp] = hasBit26;
	return hasBit26;
}
} // namespace

// ================================================================================================
// CC3SpawnHordeMemberSpecialPowerModuleData
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "AllowBackwardsReformMovement", INI::parseBool, nullptr, offsetof( CC3SpawnHordeMemberSpecialPowerModuleData, m_allowBackwardsReformMovement ) },
		{ "SpawnMemberEntry", CC3SpawnHordeMemberSpecialPowerModuleData::parseSpawnMemberEntry, nullptr, offsetof( CC3SpawnHordeMemberSpecialPowerModuleData, m_spawnEntries ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
/** Syntax:
	* SpawnMemberEntry = <Object> <Count> [Upgrade:<UpgradeName>] [FX:<FXListName>] [Offset:<X>,<Y>] [NextSpot:<Yes|No>]
	*/
void CC3SpawnHordeMemberSpecialPowerModuleData::parseSpawnMemberEntry( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	SpawnMemberEntry entry;
	const char *objTok = ini->getNextTokenOrNull();
	if (objTok == nullptr)
		return;
	entry.m_objectName = objTok;
	const char *cntTok = ini->getNextTokenOrNull();
	entry.m_count = cntTok != nullptr ? (UnsignedInt)std::max( 0, INI::scanInt( cntTok ) ) : 0u;

	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (_strnicmp( tok, "Upgrade:", 8 ) == 0)
		{
			entry.m_grantUpgradeOnSpawn = tok + 8;
		}
		else if (_strnicmp( tok, "FX:", 3 ) == 0)
		{
			entry.m_spawnFX = tok + 3;
		}
		else if (_strnicmp( tok, "Offset:", 7 ) == 0)
		{
			float ox = 0.0f, oy = 0.0f;
			if (sscanf( tok + 7, "%f,%f", &ox, &oy ) == 2)
			{
				entry.m_hasSpawnOffset = TRUE;
				entry.m_spawnOffset.x = ox;
				entry.m_spawnOffset.y = oy;
			}
		}
		else if (_strnicmp( tok, "NextSpot:", 9 ) == 0)
		{
			entry.m_spawnAtNextAvailableSpot = (_stricmp( tok + 9, "Yes" ) == 0 || _stricmp( tok + 9, "true" ) == 0 || strcmp( tok + 9, "1" ) == 0) ? TRUE : FALSE;
		}
	}

	static_cast<std::vector<SpawnMemberEntry> *>( store )->push_back( entry );
}

// ================================================================================================
// CC3SpawnHordeMemberSpecialPower
// ================================================================================================

//-------------------------------------------------------------------------------------------------
CC3SpawnHordeMemberSpecialPower::CC3SpawnHordeMemberSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3SpawnHordeMemberSpecialPower::~CC3SpawnHordeMemberSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
Bool CC3SpawnHordeMemberSpecialPower::kwSpawnHordeMemberOn()
{
	if (!Sage::tiberiumGame())
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_KW_SPAWN_HORDE_MEMBER_OLD" );
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool CC3SpawnHordeMemberSpecialPower::templateRechargesAllObjectPowers( const RA3SpecialPowerTemplate *sp )
{
	if (!kwSpawnHordeMemberOn() || sp == nullptr)
		return FALSE;
	return checkTemplateRechargeFlag( sp );
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x00655F01 -> 0x005F652D -> 0x00600CB5 -> 0x0060024A:
	* Iterates all BehaviorModules on `obj` and calls startPowerRecharge(1.0f) on every
	* non-player-power SpecialPowerModule so sibling segment powers share the recharge cooldown.
	*/
void CC3SpawnHordeMemberSpecialPower::rechargeAllObjectPowers( Object *obj )
{
	if (!kwSpawnHordeMemberOn() || obj == nullptr)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		RA3SpecialPowerModule *spm = RA3SpecialPowerModule::fromBehavior( *m );
		if (spm == nullptr)
			continue;
		const RA3SpecialPowerTemplate *tmpl = spm->getSpecialPowerTemplate();
		if (tmpl != nullptr && !tmpl->ra3IsPlayerPower())
			spm->startPowerRecharge( 1.0f );
	}
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3SpawnHordeMemberSpecialPower::totalMembersToSpawn() const
{
	UnsignedInt total = 0;
	for (const CC3SpawnHordeMemberSpecialPowerModuleData::SpawnMemberEntry &e : getCC3SpawnHordeMemberSpecialPowerModuleData()->m_spawnEntries)
		total += e.m_count;
	return total;
}

//-------------------------------------------------------------------------------------------------
template <typename H>
Int CC3SpawnHordeMemberSpecialPower::queryMaxBodySlots( const H *horde )
{
	if (horde == nullptr)
		return 0;
	const auto *d = horde->getCC3HordeContainModuleData();
	if constexpr (requires { d->m_maxSlots; })
	{
		if (d != nullptr && d->m_maxSlots > 0)
			return d->m_maxSlots;
	}
	if (d != nullptr && !d->m_ranks.empty())
	{
		Int rankPlaces = 0;
		for (const auto &r : d->m_ranks)
			rankPlaces += (Int)r.places.size();
		if (rankPlaces > 0)
			return rankPlaces;
	}
	return kDefaultMechapedeMaxSlots;
}

//-------------------------------------------------------------------------------------------------
template <typename H>
Int CC3SpawnHordeMemberSpecialPower::queryBodyMemberCount( const H *horde )
{
	if (horde == nullptr)
		return 0;
	if (!horde->hasMembers())
	{
		const auto *d = horde->getCC3HordeContainModuleData();
		Int initial = 0;
		if (d != nullptr)
			for (const auto &m : d->m_members)
				initial += m.count;
		return initial;
	}
	if constexpr (requires { horde->m_bannerCarrierID; horde->m_members; })
	{
		Int count = 0;
		for (const auto &slot : horde->m_members)
		{
			if (slot.id == INVALID_ID || slot.id == horde->m_bannerCarrierID)
				continue;
			const Object *member = TheGameLogic ? TheGameLogic->findObjectByID( slot.id ) : nullptr;
			if (member != nullptr && !member->isDestroyed() && !member->isEffectivelyDead())
				++count;
		}
		return count;
	}
	else
	{
		return horde->getMemberCount();
	}
}

//-------------------------------------------------------------------------------------------------
template <typename H>
void CC3SpawnHordeMemberSpecialPower::applyBackwardsReformSetting( H *horde, Bool allowBackwards )
{
	if (horde == nullptr)
		return;
	if constexpr (requires { horde->m_allowBackwardsReform; })
	{
		// KW 1.02 0x006696CC -> 0x006104C4 / 0x00665A6A
		horde->m_allowBackwardsReform = allowBackwards;
	}
}

//-------------------------------------------------------------------------------------------------
template <typename H>
Object *CC3SpawnHordeMemberSpecialPower::spawnMemberInHorde( H *horde, Object *squad, const ThingTemplate *memberTmpl,
                                                             const Coord3D &basePos, Real baseAngle, Bool spawnAtNextSpot )
{
	if (horde == nullptr || squad == nullptr || memberTmpl == nullptr || TheThingFactory == nullptr)
		return nullptr;

	Coord3D spawnPos = basePos;
	Real spawnAngle = baseAngle;
	const Int bodyIndex = queryBodyMemberCount( horde );
	const Int targetRank = bodyIndex + 1;
	Coord2D slotPlace = { -kDefaultMechapedeSegmentSpacing * (Real)targetRank, 0.0f };

	const auto *hd = horde->getCC3HordeContainModuleData();
	if (hd != nullptr)
	{
		for (const auto &r : hd->m_ranks)
			if (r.id == targetRank && !r.places.empty())
			{
				slotPlace = r.places[0];
				break;
			}
	}

	// KW 1.02 0x0069B8C4 -> 0x00652891: compute next available formation/leader spot
	if (spawnAtNextSpot)
	{
		Bool placedBehindLeader = FALSE;
		if constexpr (requires { hd->m_followTheLeader; horde->m_members; })
		{
			if (hd != nullptr && hd->m_followTheLeader && !horde->m_members.empty() && TheGameLogic != nullptr)
			{
				Object *leader = nullptr;
				Coord2D prevPlace = { 0.0f, 0.0f };
				if (!hd->m_bannerCarrierPositions.empty())
					prevPlace = hd->m_bannerCarrierPositions.front().pos;
				for (size_t i = horde->m_members.size(); i-- > 0;)
				{
					Object *cand = TheGameLogic->findObjectByID( horde->m_members[i].id );
					if (cand != nullptr && !cand->isDestroyed() && !cand->isEffectivelyDead())
					{
						leader = cand;
						prevPlace = horde->m_members[i].place;
						break;
					}
				}
				if (leader != nullptr)
				{
					const Real dxp = slotPlace.x - prevPlace.x;
					const Real dyp = slotPlace.y - prevPlace.y;
					const Real spacing = (dxp * dxp + dyp * dyp > 1.0f) ? sqrtf( dxp * dxp + dyp * dyp ) : kDefaultMechapedeSegmentSpacing;
					spawnAngle = leader->getOrientation();
					spawnPos = *leader->getPosition();
					spawnPos.x -= spacing * Cos( spawnAngle );
					spawnPos.y -= spacing * Sin( spawnAngle );
					if (TheTerrainLogic != nullptr)
						spawnPos.z = TheTerrainLogic->getGroundHeight( spawnPos.x, spawnPos.y );
					placedBehindLeader = TRUE;
				}
			}
		}
		if (!placedBehindLeader)
		{
			spawnAngle = squad->getOrientation();
			spawnPos = rotateOffset2D( *squad->getPosition(), slotPlace, spawnAngle );
		}
	}

	Object *member = TheThingFactory->newObject( memberTmpl, squad->getTeam() );
	if (member == nullptr)
		return nullptr;

	member->setOrientation( spawnAngle );
	member->setPosition( &spawnPos );
	initSpawnedHordeMember( squad, member );

	if constexpr (requires { horde->m_members; horde->m_gaps; horde->m_goalSent; })
	{
		typename H::Slot slot;
		slot.id = member->getID();
		slot.rank = targetRank;
		slot.place = slotPlace;
		slot.away = FALSE;
		for (size_t g = 0; g < horde->m_gaps.size(); ++g)
		{
			if (horde->m_gaps[g].rank == targetRank)
			{
				horde->m_gaps.erase( horde->m_gaps.begin() + g );
				break;
			}
		}
		horde->m_members.push_back( slot );
		horde->m_goalSent = FALSE;
	}

	return member;
}

//-------------------------------------------------------------------------------------------------
Bool CC3SpawnHordeMemberSpecialPower::hasRoomInHorde( const RA3HordeContain *horde ) const
{
	if (horde == nullptr)
		return FALSE;
	const Int maxSlots = queryMaxBodySlots( horde );
	const Int curCount = queryBodyMemberCount( horde );
	const Int addCount = (Int)totalMembersToSpawn();
	return maxSlots > 0 && (curCount + addCount <= maxSlots);
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 vt20[19] (+0x4C) = 0x00655CF6 */
Bool CC3SpawnHordeMemberSpecialPower::ra3CanUse( const Coord3D *at ) const
{
	if (!kwSpawnHordeMemberOn())
		return RA3SpecialPowerModule::ra3CanUse( at );

	const Object *obj = getObject();
	if (!isHordeObject( obj ))
		return FALSE;

	const RA3HordeContain *horde = RA3HordeContain::of( obj );
	if (!hasRoomInHorde( horde ))
		return FALSE;

	return RA3SpecialPowerModule::ra3CanUse( at );
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 vt20[11] (+0x2C) = 0x0066964D */
void CC3SpawnHordeMemberSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if (!kwSpawnHordeMemberOn())
	{
		RA3SpecialPowerModule::doSpecialPower( commandOptions );
		return;
	}

	Object *obj = getObject();
	if (!isHordeObject( obj ))
		return;

	RA3HordeContain *horde = RA3HordeContain::of( obj );
	if (horde == nullptr)
		return;

	const Bool byScript = BitIsSet( commandOptions, COMMAND_FIRED_BY_SCRIPT );
	if (!byScript && (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )))
		return;

	// Ensure initial banner carrier (AlienMillipedeHead) is created before checking/adding body slots
	horde->makeNow();

	const CC3SpawnHordeMemberSpecialPowerModuleData *d = getCC3SpawnHordeMemberSpecialPowerModuleData();
	applyBackwardsReformSetting( horde, d->m_allowBackwardsReformMovement );

	if (!hasRoomInHorde( horde ))
		return;

	for (const CC3SpawnHordeMemberSpecialPowerModuleData::SpawnMemberEntry &entry : d->m_spawnEntries)
	{
		if (entry.m_objectName.isEmpty() || entry.m_count == 0)
			continue;
		const ThingTemplate *memberTmpl = TheThingFactory ? TheThingFactory->findTemplate( entry.m_objectName ) : nullptr;
		if (memberTmpl == nullptr)
			continue;

		for (UnsignedInt j = 0; j < entry.m_count; ++j)
		{
			const Real baseAngle = obj->getOrientation();
			Coord3D basePos = *obj->getPosition();
			if (entry.m_hasSpawnOffset)
				basePos = rotateOffset2D( basePos, entry.m_spawnOffset, baseAngle );

			Object *member = spawnMemberInHorde( horde, obj, memberTmpl, basePos, baseAngle, entry.m_spawnAtNextAvailableSpot );
			if (member == nullptr)
				continue;

			// KW 1.02 0x00669823 -> 0x0063811F: grant weapon/segment upgrade on newly spawned segment
			if (!entry.m_grantUpgradeOnSpawn.isEmpty() && TheRA3UpgradeCenter != nullptr)
			{
				if (const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter->findUpgrade( entry.m_grantUpgradeOnSpawn ))
					RA3ObjectExtension::giveUpgrade( member, upg );
			}

			// KW 1.02 0x0066985C -> 0x004B5F0D: play SpawnFX on newly spawned segment
			if (!entry.m_spawnFX.isEmpty() && TheSageFXListStore != nullptr)
			{
				if (const SageFXList *fx = TheSageFXListStore->findFXList( entry.m_spawnFX.str() ))
					SageFXList::doFXObj( fx, member, nullptr );
			}
		}
	}

	// KW 1.02 0x0066989E -> 0x006562C6: deduct Money, play initiate audio/FX, start cooldown & bit 26 recharge
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::doSpecialPowerAtObject( Object * /*obj*/, UnsignedInt commandOptions )
{
	doSpecialPower( commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::doSpecialPowerAtLocation( const Coord3D * /*loc*/, Real /*angle*/, UnsignedInt commandOptions )
{
	doSpecialPower( commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::onTriggerSpecialPower( const Coord3D *location )
{
	RA3SpecialPowerModule::onTriggerSpecialPower( location );
	if (templateRechargesAllObjectPowers( getSpecialPowerTemplate() ))
		rechargeAllObjectPowers( getObject() );
}

// ================================================================================================
// Mechapede HordeContain Static Helpers (BannerCarrier, FollowTheLeader, DestroyHordeOnBannerDeath)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
template <typename H>
void CC3SpawnHordeMemberSpecialPower::makeBannerCarrierImpl( H *horde )
{
	if (!kwSpawnHordeMemberOn() || horde == nullptr || TheThingFactory == nullptr)
		return;
	if constexpr (requires { horde->getCC3HordeContainModuleData()->m_bannerThing; horde->m_bannerCarrierID; horde->m_members; })
	{
		const auto *d = horde->getCC3HordeContainModuleData();
		if (d == nullptr || d->m_bannerThing.isEmpty() || horde->m_bannerCarrierID != INVALID_ID)
			return;
		const ThingTemplate *tt = TheThingFactory->findTemplate( d->m_bannerThing );
		if (tt == nullptr)
			return;
		Object *squad = horde->getObject();
		Object *banner = TheThingFactory->newObject( tt, squad->getTeam() );
		if (banner == nullptr)
			return;
		const Real angle = squad->getOrientation();
		const Coord3D pos = rotateOffset2D( *squad->getPosition(), d->m_bannerPlace, angle );
		banner->setOrientation( angle );
		banner->setPosition( &pos );
		initSpawnedHordeMember( squad, banner );

		horde->m_bannerCarrierID = banner->getID();
		typename H::Slot slot;
		slot.id = banner->getID();
		slot.rank = 0;
		slot.place = d->m_bannerPlace;
		slot.away = FALSE;
		horde->m_members.insert( horde->m_members.begin(), slot );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::makeBannerCarrier( RA3HordeContain *horde )
{
	makeBannerCarrierImpl( horde );
}

//-------------------------------------------------------------------------------------------------
template <typename H>
Bool CC3SpawnHordeMemberSpecialPower::placeFollowTheLeaderImpl( H *horde )
{
	if (!kwSpawnHordeMemberOn() || horde == nullptr || TheGameLogic == nullptr)
		return FALSE;
	if constexpr (requires { horde->getCC3HordeContainModuleData()->m_followTheLeader; horde->m_members; horde->driveMember( nullptr, Coord3D{}, 0.0f ); })
	{
		const auto *d = horde->getCC3HordeContainModuleData();
		if (d == nullptr || !d->m_followTheLeader)
			return FALSE;
		Object *squad = horde->getObject();
		AIUpdateInterface *squadAI = squad ? squad->getAI() : nullptr;
		if (squadAI == nullptr)
			return TRUE;

		const Bool squadMoves = squadAI->isMoving();
		const Real squadHeading = squad->getOrientation();
		const Bool busyMode = H::attackOn();
		Object *prevLeader = nullptr;
		Coord2D prevPlace = { 0.0f, 0.0f };

		for (size_t i = 0; i < horde->m_members.size(); ++i)
		{
			const auto &slot = horde->m_members[i];
			Object *member = TheGameLogic->findObjectByID( slot.id );
			AIUpdateInterface *mai = member ? member->getAI() : nullptr;
			if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType( DISABLED_HELD ))
				continue;

			Coord3D targetPlace;
			Real targetAngle = squadHeading;

			if (prevLeader == nullptr)
			{
				// Head / BannerCarrier leads at the squad nexus position and heading
				targetPlace = rotateOffset2D( *squad->getPosition(), slot.place, squadHeading );
				targetAngle = squadHeading;
			}
			else
			{
				// KW 1.02 0x00651F31 / 0x0060BAC4: segment k follows segment k-1 at rank spacing
				const Real dxp = slot.place.x - prevPlace.x;
				const Real dyp = slot.place.y - prevPlace.y;
				const Real spacing = (dxp * dxp + dyp * dyp > 1.0f) ? sqrtf( dxp * dxp + dyp * dyp ) : kDefaultMechapedeSegmentSpacing;
				const Coord3D leaderPos = *prevLeader->getPosition();
				const Coord3D curPos = *member->getPosition();
				const Real dx = leaderPos.x - curPos.x;
				const Real dy = leaderPos.y - curPos.y;
				const Real dist = sqrtf( dx * dx + dy * dy );
				if (dist > 1.0f)
				{
					targetAngle = DETMATH_atan2f( dy, dx );
					targetPlace.x = leaderPos.x - (dx / dist) * spacing;
					targetPlace.y = leaderPos.y - (dy / dist) * spacing;
				}
				else
				{
					targetAngle = prevLeader->getOrientation();
					targetPlace.x = leaderPos.x - Cos( targetAngle ) * spacing;
					targetPlace.y = leaderPos.y - Sin( targetAngle ) * spacing;
				}
				targetPlace.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight( targetPlace.x, targetPlace.y ) : leaderPos.z;
			}

			prevLeader = member;
			prevPlace = slot.place;

			const Coord3D pos = *member->getPosition();
			if (squadMoves && (busyMode ? !mai->isBusy() : !mai->isIdle()))
			{
				const Real apart = std::max( 0.0f, dist2D( pos, *squad->getPosition() ) -
					member->getGeometryInfo().getBoundingCircleRadius() - squad->getGeometryInfo().getBoundingCircleRadius() );
				if (std::min( apart, dist2D( pos, targetPlace ) ) > d->m_leashDistance)
				{
					if (busyMode)
						RA3Orders::aiBusy( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );
					else
						RA3Orders::aiIdle( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );
				}
			}
			if (mai->isAttacking())
			{
				if (Sage::cc3HordeMoveAnimOn() && !mai->isMoving())
					member->clearModelConditionState( MODELCONDITION_MOVING );
				continue;
			}
			if (busyMode && !mai->isBusy() && (squadMoves || mai->isIdle()))
				RA3Orders::aiBusy( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );

			horde->driveMember( member, targetPlace, targetAngle );
		}
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3SpawnHordeMemberSpecialPower::placeFollowTheLeader( RA3HordeContain *horde )
{
	return placeFollowTheLeaderImpl( horde );
}

//-------------------------------------------------------------------------------------------------
template <typename H>
void CC3SpawnHordeMemberSpecialPower::onBannerOrMemberDeathImpl( H *horde, ObjectID deadMember )
{
	if (!kwSpawnHordeMemberOn() || horde == nullptr || deadMember == INVALID_ID || TheGameLogic == nullptr)
		return;
	if constexpr (requires { horde->getCC3HordeContainModuleData()->m_destroyHordeOnBannerDeath; horde->m_bannerCarrierID; horde->m_members; })
	{
		if (deadMember != horde->m_bannerCarrierID)
			return;
		horde->m_bannerCarrierID = INVALID_ID;
		const auto *d = horde->getCC3HordeContainModuleData();
		if (d == nullptr || !d->m_destroyHordeOnBannerDeath)
			return;
		// KW 1.02 0x0068C1FB: DestroyHordeOnBannerDeath kills all remaining segments (DAMAGE_UNRESISTABLE, DEATH_NORMAL)
		std::vector<ObjectID> remaining;
		remaining.reserve( horde->m_members.size() );
		for (const auto &slot : horde->m_members)
			if (slot.id != INVALID_ID && slot.id != deadMember)
				remaining.push_back( slot.id );
		for (ObjectID segId : remaining)
		{
			Object *seg = TheGameLogic->findObjectByID( segId );
			if (seg != nullptr && !seg->isDestroyed() && !seg->isEffectivelyDead())
				seg->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::onBannerOrMemberDeath( RA3HordeContain *horde, ObjectID deadMember )
{
	onBannerOrMemberDeathImpl( horde, deadMember );
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (no extra runtime fields beyond RA3SpecialPowerModule, sizeof 0x48 in KW 1.02) */
//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3SpawnHordeMemberSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
