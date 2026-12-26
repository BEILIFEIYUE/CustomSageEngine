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

// RA3RecallUnitsSpecialPower.cpp -- 1:1 module for RecallUnitsSpecialPower.xsd

#include "PreRTS.h"
#include "Common/SageGame.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Orders.h"
#include "Common/LogicSwitch.h"

#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3RecallUnitsSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3RecallUnitsSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxAircraftToRecall",    INI::parseInt,  nullptr, offsetof( RA3RecallUnitsSpecialPowerModuleData, m_maxAircraftToRecall ) },
		{ "RA3MaxAircraftToRecall", INI::parseInt,  nullptr, offsetof( RA3RecallUnitsSpecialPowerModuleData, m_maxAircraftToRecall ) },
		{ "PlayReturnVoice",        INI::parseBool, nullptr, offsetof( RA3RecallUnitsSpecialPowerModuleData, m_playReturnVoice ) },
		{ "RA3PlayReturnVoice",     INI::parseBool, nullptr, offsetof( RA3RecallUnitsSpecialPowerModuleData, m_playReturnVoice ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3RecallUnitsSpecialPower::RA3RecallUnitsSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3RecallUnitsSpecialPower::~RA3RecallUnitsSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_RECALL_POWER_OLD=1, and Command & Conquer 3's games: the aircraft return by themselves, disabled ones not
static Bool ownSteps()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_RECALL_POWER_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// (6FDE10) on its place, landing or taking off
static Bool atField( const Object *aircraft )
{
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( aircraft );
	return RA3WeaponStatuses::isOn( aircraft, "PARKED_AT_AIRFIELD" ) || RA3WeaponStatuses::isOn( aircraft, "LANDING_IN_PROGRESS" ) ||
		( jet != nullptr && jet->friend_isTakeoffOrLandingInProgress() );
}

/// (70A0B0, E1) one that is counted against its field, and is not disabled. GGC_RA3_RECALL_WHO_OLD=1: any aircraft, disabled too, as before
static Bool isCalled( const Object *aircraft )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_RECALL_WHO_OLD" );
	if( !Sage::isRedAlert3Family() || ( old != nullptr && old[0] == '1' ) )
		return aircraft->isKindOf( KINDOF_AIRCRAFT );
	static const Int counted = RA3GameObjectTemplate::kindOfBit( "LIMITED_PRODUCTION_AIRCRAFT" );
	return RA3GameObjectTemplate::of( aircraft->getTemplate() ).hasKindOfBit( counted ) && !aircraft->isDisabled();
}

/** (784BE0, 70A0B0, 755010) the first so many of its player's aircraft that came down on it last, are not on it, landing or taking off, and that
	* it takes: it works and is not being built, they are on its side */
std::vector<Object *> RA3RecallUnitsSpecialPower::outside( Int most ) const
{
	struct Search
	{
		const Object *field;
		std::vector<Object *> found;
	} search = { getObject(), {} };
	Player *player = getObject()->getControllingPlayer();
	if( player != nullptr && !getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		player->iterateObjects( []( Object *obj, void *with )
		{
			Search &s = *static_cast<Search *>( with );
			const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
			// (70A0B0: AI+1344) GGC_RA3_JET_FIELD_OLD=1: what made it (which was then the one it went to last)
			if( jet != nullptr && ( RA3JetAIUpdate::ra3OwnFields() ? jet->ra3LandedAt() : obj->getProducerID() ) == s.field->getID() && !obj->isEffectivelyDead() &&
				isCalled( obj ) && !atField( obj ) && RA3JetAIUpdate::ra3FieldTakes( s.field, obj ) )
				s.found.push_back( obj );
		}, &search );
	if( (Int)search.found.size() > ( most > 1 ? most : 1 ) )		// (its count goes down after the first)
		search.found.resize( most > 1 ? most : 1 );
	return search.found;
}

/// (76B0C0) only with one to call
Bool RA3RecallUnitsSpecialPower::ra3CanUse( const Coord3D *at ) const
{
	return RA3SpecialPowerModule::ra3CanUse( at ) && ( !ownSteps() || !outside( 1 ).empty() );
}

/// (7C9C10) the power goes off; those aircraft are told to go into it, but not one with leave to land; one of them answers
void RA3RecallUnitsSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	if( !ownSteps() )
		return;
	const RA3RecallUnitsSpecialPowerModuleData *d = getRA3RecallUnitsSpecialPowerModuleData();
	const AIUpdateInterface *own = getObject()->getAI();
	const Object *answers = nullptr;
	for( Object *aircraft : outside( d->m_maxAircraftToRecall ) )
	{
		if( RA3WeaponStatuses::isOn( aircraft, "CLEARED_FOR_LANDING" ) )
			continue;
		{
			const RA3Orders::AsCommand asCommand;	// (7C9C10 -> 787500)
			RA3Orders::aiEnter( aircraft->getAI(), RA3Orders::ORIGIN_EFFECT, getObject(), own != nullptr ? own->getLastCommandSource() : CMD_FROM_AI );
		}
		if( answers == nullptr )
			answers = aircraft;
	}
	if( answers == nullptr || !d->m_playReturnVoice )
		return;
	const AudioEventRTS *voice = answers->getTemplate()->getVoiceEnter();
	if( voice == nullptr || voice->getEventName().isEmpty() )
		voice = answers->getTemplate()->getVoiceMove();
	if( voice == nullptr || voice->getEventName().isEmpty() )
		return;
	AudioEventRTS said = *voice;
	said.setObjectID( answers->getID() );
	TheAudio->addAudioEvent( &said );
}

void RA3RecallUnitsSpecialPower::onTriggerSpecialPower( const Coord3D * )
{
	if( ownSteps() )
		return;
	Player *player = getObject()->getControllingPlayer();
	if (player == nullptr)
		return;

	const RA3RecallUnitsSpecialPowerModuleData *recallData = getRA3RecallUnitsSpecialPowerModuleData();
	const Bool fsmNew = RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1');
	const char *recallParkOld = GGC_LOGIC_ENV("GGC_RA3_RECALL_PARKABLE_ONLY_OLD");
	const Bool recallParkOnly = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(recallParkOld != nullptr && recallParkOld[0] == '1');
	const RA3ParkingPlaceBehavior *airfieldPPB = nullptr;
	if (recallParkOnly)
		for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
			if (const RA3ParkingPlaceBehavior *ppb = dynamic_cast<const RA3ParkingPlaceBehavior *>(*m))
			{
				airfieldPPB = ppb;
				break;
			}
	const Bool airfieldValid = !recallParkOnly ||
		(!getObject()->isEffectivelyDead() &&
		 !getObject()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
		 !getObject()->isDisabled() &&
		 airfieldPPB != nullptr);
	struct RecallCtx
	{
		const Object *airfield;
		const RA3ParkingPlaceBehavior *airfieldPPB;
		Bool recallParkOnly;
		Int maxCount;
		Int recalled;
		Object *firstRecalled;
		static void each(Object *obj, void *userData)
		{
			RecallCtx *ctx = static_cast<RecallCtx *>(userData);
			if (ctx->maxCount > 0 && ctx->recalled >= ctx->maxCount)
				return;
			if (obj->getProducerID() == ctx->airfield->getID() && !obj->isEffectivelyDead())
			{
				if (ctx->recallParkOnly &&
				    (obj->isDisabled() || ctx->airfieldPPB == nullptr || !ctx->airfieldPPB->canParkObject(obj)))
					return;
				if (AIUpdateInterface *ai = obj->getAI())
					if (RA3JetAIUpdate *jet = RA3AIUpdateInterface::fromAI(ai)->getRA3JetAIUpdate())
						if (!jet->ra3ParkedAtAirfield())
						{
							jet->ra3ReturnToBase();
							++ctx->recalled;
							if (ctx->firstRecalled == nullptr)
								ctx->firstRecalled = obj;
						}
			}
		}
	};
	RecallCtx ctx = {
		getObject(),
		airfieldPPB,
		recallParkOnly,
		fsmNew ? recallData->m_maxAircraftToRecall : 0,
		0,
		nullptr
	};
	if (airfieldValid)
		player->iterateObjects(RecallCtx::each, &ctx);
	if (fsmNew && recallData->m_playReturnVoice && ctx.firstRecalled != nullptr)
	{
		const AudioEventRTS *voice = ctx.firstRecalled->getTemplate()->getVoiceEnter();
		if (voice == nullptr || voice->getEventName().isEmpty())
			voice = ctx.firstRecalled->getTemplate()->getVoiceMove();
		if (voice != nullptr && voice->getEventName().isNotEmpty())
		{
			AudioEventRTS ev = *voice;
			ev.setObjectID(ctx.firstRecalled->getID());
			TheAudio->addAudioEvent(&ev);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RecallUnitsSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3RecallUnitsSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3RecallUnitsSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
