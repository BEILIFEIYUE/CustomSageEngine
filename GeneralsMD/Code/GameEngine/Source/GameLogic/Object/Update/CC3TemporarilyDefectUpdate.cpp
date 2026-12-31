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
// CC3TemporarilyDefectUpdate.cpp -- Command & Conquer 3 / Kane's Wrath
// TemporarilyDefectUpdate overrides (KW 1.02 IDA: 0x0069A300, 0x0069B3FF,
// 0x0069B5CF, 0x0069BA7C, 0x0069F363, 0x0069F65F).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3TemporarilyDefectUpdate.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
CC3TemporarilyDefectUpdate::CC3TemporarilyDefectUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3TemporarilyDefectUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3TemporarilyDefectUpdate::~CC3TemporarilyDefectUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool CC3TemporarilyDefectUpdate::cc3TempDefectOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_CC3_TEMP_DEFECT_OLD" );
	return TheGlobalData && TheGlobalData->m_ra3Only && Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Bool CC3TemporarilyDefectUpdate::tempDefectEnabled() const
{
	return cc3TempDefectOn();
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069A33F: push dword ptr [edi+348h]; call sub_6960A7)
Team *CC3TemporarilyDefectUpdate::resolveDefectorTeam( Object *sourceObj ) const
{
	return sourceObj != nullptr ? sourceObj->getTeam() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069B4D9: mov eax, [edi+348h]; ... call sub_691F16)
Team *CC3TemporarilyDefectUpdate::resolvePermanentTeam( Object *caster ) const
{
	return caster != nullptr ? caster->getTeam() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069B5FD..0x0069B617) Fallback to original creation player's default team if named team is missing.
Team *CC3TemporarilyDefectUpdate::resolveFallbackOriginalTeam( Object *obj ) const
{
	if( obj == nullptr || ThePlayerList == nullptr )
		return nullptr;
	const Int firstOwner = RA3ObjectExtension::firstOwner( obj );
	if( firstOwner < 0 || firstOwner >= ThePlayerList->getPlayerCount() )
		return nullptr;
	Player *player = ThePlayerList->getNthPlayer( firstOwner );
	return player != nullptr ? player->getDefaultTeam() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069B4FE..0x0069B518 -> HordeContain::onContainDefected 0x0069BA7C)
/// Unlike RA3 0x007C2DAB, KW explicitly tests KindOf bit 15 (KINDOF_HORDE): non-horde transport/garrison
/// passengers do NOT defect with their container, whereas all living squad members defect with their squad.
void CC3TemporarilyDefectUpdate::propagateDefectionToContained( Object *target, Object *caster ) const
{
	if( target == nullptr || caster == nullptr )
		return;
	RA3HordeContain *squad = RA3HordeContain::of( target );
	if( squad == nullptr )
		return;
	squad->makeNow();
	for( Int i = 0; i < squad->getMemberCount(); ++i )
	{
		Object *member = TheGameLogic->findObjectByID( squad->getMember( i ) );
		if( member != nullptr && !member->isEffectivelyDead() )
			changeHandsOrDefect( member, caster, FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069B408..0x0069B43C) Skips HORDE_MEMBER (status 38 = [esi+80h] bit 6) for ability/machine swap;
/// in CustomSageEngine CC3Horde, each member also has an independent AIUpdateInterface whose prior target is cleared.
void CC3TemporarilyDefectUpdate::onDefectionEnteredAI( Object *target, Bool permanentlyConvert ) const
{
	if( target == nullptr )
		return;
	AIUpdateInterface *ai = target->getAI();
	if( ai == nullptr )
		return;
	const Bool isHordeMember = RA3HordeMemberUpdate::of( target ) != nullptr || RA3WeaponStatuses::isOn( target, "HORDE_MEMBER" );
	if( !isHordeMember )
	{
		static const Int busy = RA3WeaponStatuses::statusIndex( "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" );
		if( busy >= 0 && RA3WeaponStatuses::isOn( target, busy ) )
		{
			RA3SpecialAbilityUpdate::ra3CancelForFreeze( target );
			RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( target );
		}
	}
	if( !permanentlyConvert )
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069F3D6..0x0069F40A) Cancels active ability on non-HORDE_MEMBER and idles AI on restoration.
void CC3TemporarilyDefectUpdate::onDefectionStoppedAI( Object *obj ) const
{
	if( obj == nullptr )
		return;
	AIUpdateInterface *ai = obj->getAI();
	if( ai == nullptr )
		return;
	const Bool isHordeMember = RA3HordeMemberUpdate::of( obj ) != nullptr || RA3WeaponStatuses::isOn( obj, "HORDE_MEMBER" );
	if( !isHordeMember )
	{
		static const Int busy = RA3WeaponStatuses::statusIndex( "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" );
		if( busy >= 0 && RA3WeaponStatuses::isOn( obj, busy ) )
		{
			RA3SpecialAbilityUpdate::ra3CancelForFreeze( obj );
			RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( obj );
		}
	}
	RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
}
