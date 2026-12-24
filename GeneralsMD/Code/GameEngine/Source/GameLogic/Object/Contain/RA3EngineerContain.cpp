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
#include "GameLogic/Module/RA3EngineerContain.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
Bool ra3EngineerContainerParalyzed(const Object *us)
{
	if (us == nullptr)
		return FALSE;
	return us->isDisabledByType(DISABLED_PARALYZED) ||
	       (RA3ObjectExtension::freezeTypeOn() && us->isDisabledByType(DISABLED_SUBDUED)) ||
	       RA3WeaponStatuses::isOn(us, "USER_PARALYZED");
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3EngineerContainModuleData::RA3EngineerContainModuleData()
	: m_fxForCapture(nullptr), m_fxForRepair(nullptr)
{
	m_containMax = 1;
	const char *pipsOld = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	if (!(pipsOld && pipsOld[0] == '1'))
		m_showPips = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3OpenContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FXForCapture", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3EngineerContainModuleData, m_fxForCapture) },
		{ "FXForRepair", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3EngineerContainModuleData, m_fxForRepair) },
		{ "EvaForCapture", INI::parseAsciiString, nullptr, offsetof(RA3EngineerContainModuleData, m_evaForCapture) },
		{ "EvaForRepair", INI::parseAsciiString, nullptr, offsetof(RA3EngineerContainModuleData, m_evaForRepair) },
		{ "CaptureStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3EngineerContainModuleData, m_captureStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EngineerContain::RA3EngineerContain( Thing *thing, const ModuleData *moduleData )
	: RA3OpenContain( thing, moduleData )
{
}

RA3EngineerContain::~RA3EngineerContain() {}

Bool RA3EngineerContain::isFriendly( const Object *engineer ) const
{
	const Object *us = getObject();
	return engineer->getControllingPlayer() == us->getControllingPlayer() || engineer->getRelationship(us) == ALLIES;
}

Bool RA3EngineerContain::ra3EngineerContainExactOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_CONTAIN_EXACT_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3EngineerContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (!obj || !RA3OpenContain::isValidContainerFor(obj, checkCapacity))
		return FALSE;
	const Object *us = getObject();
	if (us->isEffectivelyDead() || us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || us->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (ra3EngineerContainExactOn() && (ra3EngineerContainerParalyzed(us) ||
	                                    RA3WeaponStatuses::isOn(obj, "CLONED") ||
	                                    RA3WeaponStatuses::isOn(obj, "OUT_OF_PHASE")))
		return FALSE;
	if (checkCapacity && getContainCount() > 0)
		return FALSE;
	if (const RA3BridgeBuilderBehavior *bridge = RA3BridgeBuilderBehavior::gateOf(us))
		return bridge->needsRepair();
	if (isFriendly(obj))
	{
		const BodyModuleInterface *body = us->getBodyModule();
		return body && body->getHealth() < body->getMaxHealth();
	}
	return TRUE;
}

UpdateSleepTime RA3EngineerContain::update()
{
	RA3OpenContain::update();
	Object *us = getObject();
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	ContainedItemsList::const_iterator it = getContainList().begin();
	RA3BridgeBuilderBehavior *bridge = RA3BridgeBuilderBehavior::gateOf(us);
	while (it != getContainList().end())
	{
		Object *engineer = *it;
		++it;
		if (bridge != nullptr)
		{
			if (bridge->needsRepair())
			{
				bridge->repair();
				SageFXList::doFXObj(d->m_fxForRepair, us);
				if (TheEva && TheGlobalData->m_ra3Only && engineer->getControllingPlayer() == rts::getObservedOrLocalPlayer())
					RA3Eva::get()->playRA3(d->m_evaForRepair);
				removeFromContain(engineer);
				TheGameLogic->destroyObject(engineer);
			}
			else
				removeFromContain(engineer);
			continue;
		}
		if (!us->isEffectivelyDead())
		{
			if (isFriendly(engineer))
			{
				if (BodyModuleInterface *body = us->getBodyModule())
				{
					DamageInfo heal;
					heal.in.m_damageType = DAMAGE_HEALING;
					heal.in.m_deathType = DEATH_NONE;
					heal.in.m_sourceID = engineer->getID();
					heal.in.m_amount = body->getMaxHealth();
					body->attemptHealing(&heal);
				}
				SageFXList::doFXObj(d->m_fxForRepair, us);
				if (TheEva && TheGlobalData->m_ra3Only && engineer->getControllingPlayer() == rts::getObservedOrLocalPlayer())
					RA3Eva::get()->playRA3(d->m_evaForRepair);
			}
			else if (Player *p = engineer->getControllingPlayer())
			{
				Player *was = us->getControllingPlayer();
				us->defect(p->getDefaultTeam(), 0);
				SageFXList::doFXObj(d->m_fxForCapture, us);
				if (RA3WeaponStatuses::engineStatuses())
					for (const AsciiString &st : d->m_captureStatus)
						RA3WeaponStatuses::set(us, st.str(), TRUE);
				if (TheEva && TheGlobalData->m_ra3Only)
				{
					const Player *local = rts::getObservedOrLocalPlayer();
					if (local == p)
					{
						if (RA3GameObjectTemplate::of(us->getTemplate()).hasEva("defectingTowards"))
							RA3Eva::get()->playRA3Of(us->getTemplate(), "defectingTowards", nullptr);
						else
							RA3Eva::get()->playRA3(d->m_evaForCapture);
					}
					else if (local == was)
						RA3Eva::get()->playRA3Of(us->getTemplate(), "defectingAway", nullptr);
				}
			}
		}
		removeFromContain(engineer);
		TheGameLogic->destroyObject(engineer);
	}
	return UPDATE_SLEEP_NONE;
}

void RA3EngineerContain::crc( Xfer *xfer ) { RA3OpenContain::crc( xfer ); }

void RA3EngineerContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OpenContain::xfer( xfer );
}

void RA3EngineerContain::loadPostProcess() { RA3OpenContain::loadPostProcess(); }
