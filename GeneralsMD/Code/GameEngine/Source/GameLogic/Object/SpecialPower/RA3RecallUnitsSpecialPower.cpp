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
void RA3RecallUnitsSpecialPower::onTriggerSpecialPower( const Coord3D * )
{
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
