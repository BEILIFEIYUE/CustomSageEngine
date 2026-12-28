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
// RA3TemporarilyDefectUpdate.cpp -- 1:1 SAGE 2.0 base implementation for
// TemporarilyDefectUpdate.xsd (RA3 1.12 IDA: 0x006F7710, 0x006F77B0,
// 0x007BC870, 0x00741390, 0x007D7740, 0x007C2C60, 0x007D0A00).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3TemporarilyDefectUpdate.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"

namespace
{
// (RA3 0x007BC941: 2.0f * 15.0f = 30; KW 0x0069A384..0x0069A39C: sub_472FBB(2.0f, 0) = 30)
const UnsignedInt INITIAL_WAKE_FRAMES = 30;
// (RA3 0x007D78A8: 10.0f; KW 0x0069F73F: sub_47B374(10, 0) = 10)
const UnsignedInt POLL_WAKE_FRAMES = 10;

void deselectIfLocalPlayerOwned( Object *obj )
{
	if( obj == nullptr || TheInGameUI == nullptr || ThePlayerList == nullptr )
		return;
	Drawable *draw = obj->getDrawable();
	if( draw != nullptr && obj->getControllingPlayer() == ThePlayerList->getLocalPlayer() && draw->isSelected() )
		TheInGameUI->deselectDrawable( draw );
}

void collectContainPassengers( Object *obj, void *userData )
{
	if( obj != nullptr )
		static_cast<std::vector<Object *> *>( userData )->push_back( obj );
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TemporarilyDefectUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "DefectionFrameCount", INI::parseUnsignedInt, nullptr, offsetof( RA3TemporarilyDefectUpdateModuleData, m_defectionFrameCount ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x006F7710, KW 0x00607ED6) Starts asleep (UPDATE_SLEEP_FOREVER = 0x3FFFFFFF).
RA3TemporarilyDefectUpdate::RA3TemporarilyDefectUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	  m_returnFrame( 0 ),
	  m_startFrame( 0 ),
	  m_defectorSourceID( INVALID_ID ),
	  m_externallyRestored( FALSE )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3TemporarilyDefectUpdate::~RA3TemporarilyDefectUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3TemporarilyDefectUpdate *RA3TemporarilyDefectUpdate::of( const Object *obj )
{
	if( obj == nullptr )
		return nullptr;
	static const NameKeyType ra3Key = NAMEKEY( "RA3TemporarilyDefectUpdate" );
	if( UpdateModule *u = obj->findUpdateModule( ra3Key ) )
		return static_cast<RA3TemporarilyDefectUpdate *>( u );
	static const NameKeyType cc3Key = NAMEKEY( "CC3TemporarilyDefectUpdate" );
	if( UpdateModule *u = obj->findUpdateModule( cc3Key ) )
		return static_cast<RA3TemporarilyDefectUpdate *>( u );
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3TemporarilyDefectUpdate::ra3TempDefectOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TEMP_DEFECT_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && Sage::isRedAlert3Family() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Bool RA3TemporarilyDefectUpdate::tempDefectEnabled() const
{
	return ra3TempDefectOn();
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007BC8B8 -> Slot_or1044) Uses caster player's givenTeam in RA3 1.12.
Team *RA3TemporarilyDefectUpdate::resolveDefectorTeam( Object *sourceObj ) const
{
	if( sourceObj == nullptr )
		return nullptr;
	if( Team *given = RA3Player::givenTeam( sourceObj->getControllingPlayer() ) )
		return given;
	return sourceObj->getTeam();
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007C2D79..0x007C2DA6) Permanent conversion team in RA3 1.12.
Team *RA3TemporarilyDefectUpdate::resolvePermanentTeam( Object *caster ) const
{
	return resolveDefectorTeam( caster );
}

//-------------------------------------------------------------------------------------------------
Team *RA3TemporarilyDefectUpdate::resolveFallbackOriginalTeam( Object * ) const
{
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007C2DAB..0x007C2DD5 -> OpenContain::onContainDefected 0x007C6010, HordeContain 0x007C5330)
void RA3TemporarilyDefectUpdate::propagateDefectionToContained( Object *target, Object *caster ) const
{
	if( target == nullptr || caster == nullptr )
		return;
	if( ContainModuleInterface *contain = target->getContain() )
	{
		std::vector<Object *> passengers;
		contain->iterateContained( collectContainPassengers, &passengers, FALSE );
		for( Object *p : passengers )
			if( p != nullptr && !p->isEffectivelyDead() )
				changeHandsOrDefect( p, caster, FALSE );
	}
	if( RA3HordeContain *squad = RA3HordeContain::of( target ) )
	{
		squad->makeNow();
		for( Int i = 0; i < squad->getMemberCount(); ++i )
		{
			Object *m = TheGameLogic->findObjectByID( squad->getMember( i ) );
			if( m != nullptr && !m->isEffectivelyDead() )
				changeHandsOrDefect( m, caster, FALSE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007C2C69..0x007C2C95) Cancels active special ability; idles AI when temporary (!permanentlyConvert).
void RA3TemporarilyDefectUpdate::onDefectionEnteredAI( Object *target, Bool permanentlyConvert ) const
{
	if( target == nullptr )
		return;
	AIUpdateInterface *ai = target->getAI();
	if( ai == nullptr )
		return;
	static const Int busy = RA3WeaponStatuses::statusIndex( "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" );
	if( busy >= 0 && RA3WeaponStatuses::isOn( target, busy ) )
	{
		RA3SpecialAbilityUpdate::ra3CancelForFreeze( target );
		RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( target );
	}
	if( !permanentlyConvert )
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007D0A9B..0x007D0AC6) Cancels active special ability and restores/idles AI on defection end.
void RA3TemporarilyDefectUpdate::onDefectionStoppedAI( Object *obj ) const
{
	if( obj == nullptr )
		return;
	AIUpdateInterface *ai = obj->getAI();
	if( ai == nullptr )
		return;
	static const Int busy = RA3WeaponStatuses::statusIndex( "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" );
	if( busy >= 0 && RA3WeaponStatuses::isOn( obj, busy ) )
	{
		RA3SpecialAbilityUpdate::ra3CancelForFreeze( obj );
		RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( obj );
	}
	RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007BC870, KW 0x0069A300)
void RA3TemporarilyDefectUpdate::temporarilyDefect( Object *sourceObj, UnsignedInt overrideReturnFrame )
{
	if( !tempDefectEnabled() )
		return;
	if( m_returnFrame != 0 || sourceObj == nullptr )
		return;
	Object *obj = getObject();
	if( obj == nullptr || RA3WeaponStatuses::isOn( obj, "TEMPORARILY_DEFECTED" ) )
		return;

	m_defectorSourceID = sourceObj->getID();
	Team *newTeam = resolveDefectorTeam( sourceObj );

	// (RA3 0x007AE230, KW 0x006960A7) Sets TEMPORARILY_DEFECTED and switches team without overwriting original team.
	if( newTeam != nullptr && !RA3WeaponStatuses::isOn( obj, "TEMPORARILY_DEFECTED" ) && newTeam != obj->getTeam() )
	{
		m_savedOriginalTeamName = obj->getTeam() != nullptr ? obj->getTeam()->getName() : AsciiString::TheEmptyString;
		RA3WeaponStatuses::set( obj, "TEMPORARILY_DEFECTED", TRUE );
		obj->setTemporaryTeam( newTeam );
	}

	// (RA3 0x007BC8C5..0x007BC8E6 bit 25, KW 0x0069A34A..0x0069A36A bit 30: KINDOF_SPELL_BOOK)
	static const Int s_spellBook = RA3GameObjectTemplate::kindOfBit( "SPELL_BOOK" );
	if( s_spellBook >= 0 && RA3GameObjectTemplate::of( sourceObj->getTemplate() ).hasGameKindOfBit( s_spellBook ) )
	{
		setWakeFrame( obj, UPDATE_SLEEP_FOREVER );
		return;
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	m_startFrame = now;
	m_returnFrame = overrideReturnFrame > 0 ? overrideReturnFrame : ( now + defectData()->m_defectionFrameCount );
	m_externallyRestored = FALSE;
	setWakeFrame( obj, UPDATE_SLEEP( INITIAL_WAKE_FRAMES ) );
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x00741390, KW 0x0062CCE5)
Bool RA3TemporarilyDefectUpdate::isDefectionOver()
{
	if( m_defectorSourceID != INVALID_ID )
	{
		Object *caster = TheGameLogic->findObjectByID( m_defectorSourceID );
		if( caster != nullptr )
		{
			static const Int s_spellBook = RA3GameObjectTemplate::kindOfBit( "SPELL_BOOK" );
			if( s_spellBook >= 0 && RA3GameObjectTemplate::of( caster->getTemplate() ).hasGameKindOfBit( s_spellBook ) )
			{
				Player *casterPlayer = caster->getControllingPlayer();
				if( casterPlayer != nullptr && casterPlayer->isPlayerActive() )
					return FALSE;
			}
			else if( !caster->isEffectivelyDead() && TheGameLogic->getFrame() < m_returnFrame )
			{
				return FALSE;
			}
		}
	}
	m_defectorSourceID = INVALID_ID;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007C2DF0, KW 0x0069B5CF)
void RA3TemporarilyDefectUpdate::restoreSavedOriginalTeam( Object *obj )
{
	if( obj == nullptr || obj->getTeam() == nullptr )
		return;
	Team *origTeam = nullptr;
	if( m_savedOriginalTeamName.isNotEmpty() && TheTeamFactory != nullptr )
		origTeam = TheTeamFactory->findTeam( m_savedOriginalTeamName );
	if( origTeam == nullptr )
		origTeam = resolveFallbackOriginalTeam( obj );
	if( origTeam != nullptr )
	{
		if( origTeam != obj->getTeam() )
			obj->setTeam( origTeam );
	}
	else
	{
		obj->restoreOriginalTeam();
	}
	m_savedOriginalTeamName.clear();
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007D7740, KW 0x0069F65F)
UpdateSleepTime RA3TemporarilyDefectUpdate::update()
{
	if( !tempDefectEnabled() )
		return UPDATE_SLEEP_FOREVER;

	Object *obj = getObject();
	if( m_externallyRestored )
	{
		m_startFrame = 0;
		m_returnFrame = 0;
		m_externallyRestored = FALSE;
		deselectIfLocalPlayerOwned( obj );
		return UPDATE_SLEEP_FOREVER;
	}

	if( isDefectionOver() )
	{
		m_startFrame = 0;
		m_returnFrame = 0;
		m_externallyRestored = FALSE;
		deselectIfLocalPlayerOwned( obj );
		// (RA3 0x007D786E, KW 0x0069F717) Contained units / squad members let their container / squad restore them.
		if( obj != nullptr && obj->getContainedBy() == nullptr && RA3HordeMemberUpdate::squadOf( obj ) == nullptr )
			stopTemporarilyDefecting( obj );
		return UPDATE_SLEEP_FOREVER;
	}

	return UPDATE_SLEEP( POLL_WAKE_FRAMES );
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007C2C60, KW 0x0069B3FF)
void RA3TemporarilyDefectUpdate::changeHandsOrDefect( Object *target, Object *caster, Bool permanentlyConvert )
{
	if( target == nullptr || caster == nullptr )
		return;

	RA3TemporarilyDefectUpdate *td = of( target );
	const Bool isTiberium = Sage::tiberiumGame();
	if( td != nullptr )
	{
		if( !td->tempDefectEnabled() )
			return;
		td->onDefectionEnteredAI( target, permanentlyConvert );
	}
	else
	{
		const char *cc3Old = GGC_LOGIC_ENV( "GGC_CC3_TEMP_DEFECT_OLD" );
		const Bool enabled = isTiberium
			? ( TheGlobalData && TheGlobalData->m_ra3Only && !( cc3Old != nullptr && cc3Old[0] == '1' ) )
			: ra3TempDefectOn();
		if( !enabled )
			return;
		if( AIUpdateInterface *ai = target->getAI() )
		{
			const Bool isHordeMember = isTiberium && ( RA3HordeMemberUpdate::of( target ) != nullptr || RA3WeaponStatuses::isOn( target, "HORDE_MEMBER" ) );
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
	}

	if( Drawable *draw = target->getDrawable() )
		if( draw->isSelected() && TheInGameUI != nullptr )
			TheInGameUI->deselectDrawable( draw );

	for( BehaviorModule **m = target->getBehaviorModules(); m != nullptr && *m != nullptr; ++m )
	{
		if( RA3SpawnBehavior *spawner = dynamic_cast<RA3SpawnBehavior *>( *m ) )
		{
			spawner->stopSpawning();
			break;
		}
	}
	for( BehaviorModule **m = target->getBehaviorModules(); m != nullptr && *m != nullptr; ++m )
	{
		SlavedUpdateInterface *slave = ( *m )->getSlavedUpdateInterface();
		if( slave != nullptr && dynamic_cast<RA3HordeMemberUpdate *>( *m ) == nullptr )
		{
			slave->onSlaverDie( nullptr );
			break;
		}
	}

	if( !permanentlyConvert )
	{
		if( td != nullptr )
			td->temporarilyDefect( caster, 0 );
	}
	else
	{
		Team *newTeam = td != nullptr ? td->resolvePermanentTeam( caster )
			: ( isTiberium ? caster->getTeam()
				: ( RA3Player::givenTeam( caster->getControllingPlayer() ) != nullptr
					? RA3Player::givenTeam( caster->getControllingPlayer() )
					: caster->getTeam() ) );
		if( newTeam != nullptr && newTeam != target->getTeam() )
			target->setTeam( newTeam );
	}

	if( td != nullptr )
	{
		td->propagateDefectionToContained( target, caster );
	}
	else if( isTiberium )
	{
		if( RA3HordeContain *squad = RA3HordeContain::of( target ) )
		{
			squad->makeNow();
			for( Int i = 0; i < squad->getMemberCount(); ++i )
			{
				Object *m = TheGameLogic->findObjectByID( squad->getMember( i ) );
				if( m != nullptr && !m->isEffectivelyDead() )
					changeHandsOrDefect( m, caster, FALSE );
			}
		}
	}
	else if( ContainModuleInterface *contain = target->getContain() )
	{
		std::vector<Object *> passengers;
		contain->iterateContained( collectContainPassengers, &passengers, FALSE );
		for( Object *p : passengers )
			if( p != nullptr && !p->isEffectivelyDead() )
				changeHandsOrDefect( p, caster, FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x007D0A00, KW 0x0069F363)
void RA3TemporarilyDefectUpdate::stopTemporarilyDefecting( Object *obj )
{
	if( obj == nullptr || !RA3WeaponStatuses::isOn( obj, "TEMPORARILY_DEFECTED" ) )
		return;

	RA3TemporarilyDefectUpdate *td = of( obj );
	if( td != nullptr && !td->tempDefectEnabled() )
		return;

	ContainModuleInterface *contain = obj->getContain();
	RA3HordeContain *squad = RA3HordeContain::of( obj );

	RA3WeaponStatuses::set( obj, "TEMPORARILY_DEFECTED", FALSE );

	if( td != nullptr )
	{
		td->restoreSavedOriginalTeam( obj );
		td->markExternallyRestored();
	}
	else
	{
		obj->restoreOriginalTeam();
	}

	// (RA3 0x007D3B10 / 0x007D3580, KW 0x0069F5CB / 0x0069F563) Propagate restoration to contained / squad members.
	if( contain != nullptr )
	{
		std::vector<Object *> passengers;
		contain->iterateContained( collectContainPassengers, &passengers, FALSE );
		for( Object *p : passengers )
			if( p != nullptr )
				stopTemporarilyDefecting( p );
	}
	if( squad != nullptr )
	{
		for( Int i = 0; i < squad->getMemberCount(); ++i )
		{
			Object *m = TheGameLogic->findObjectByID( squad->getMember( i ) );
			if( m != nullptr && !m->isEffectivelyDead() )
				stopTemporarilyDefecting( m );
		}
	}

	if( td != nullptr )
		td->onDefectionStoppedAI( obj );
	else if( AIUpdateInterface *ai = obj->getAI() )
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );

	// (RA3 0x007D0AE6 status 85, KW 0x0069F410 status 82: END_FIRE_STATE)
	RA3WeaponStatuses::set( obj, "END_FIRE_STATE", TRUE );
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069B52A) Transfers active temporary defection from a squad to a newly added member.
void RA3TemporarilyDefectUpdate::transferMemberDefection( Object *squad, Object *member )
{
	if( squad == nullptr || member == nullptr )
		return;
	RA3TemporarilyDefectUpdate *squadTd = of( squad );
	RA3TemporarilyDefectUpdate *memberTd = of( member );
	if( squadTd == nullptr || memberTd == nullptr || !squadTd->tempDefectEnabled() )
		return;
	if( squadTd->m_defectorSourceID == INVALID_ID || squadTd->m_returnFrame == 0 )
		return;
	Object *caster = TheGameLogic->findObjectByID( squadTd->m_defectorSourceID );
	if( caster == nullptr )
		return;
	if( squadTd->m_savedOriginalTeamName.isNotEmpty() )
	{
		if( Team *origTeam = TheTeamFactory ? TheTeamFactory->findTeam( squadTd->m_savedOriginalTeamName ) : nullptr )
			if( origTeam != member->getTeam() )
				member->setTeam( origTeam );
	}
	memberTd->temporarilyDefect( caster, squadTd->m_returnFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporarilyDefectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferUnsignedInt( &m_returnFrame );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferObjectID( &m_defectorSourceID );
}

//-------------------------------------------------------------------------------------------------
/// (RA3 0x006F77B0, KW 0x00607F39)
void RA3TemporarilyDefectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_returnFrame );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferObjectID( &m_defectorSourceID );
	xfer->xferBool( &m_externallyRestored );
	xfer->xferAsciiString( &m_savedOriginalTeamName );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporarilyDefectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
