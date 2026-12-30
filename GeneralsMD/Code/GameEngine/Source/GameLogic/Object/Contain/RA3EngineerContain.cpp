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
#include "Common/RA3Player.h"
#include "Common/ScoreKeeper.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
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
	return RA3ObjectExtension::isUserParalyzed(us) || RA3WeaponStatuses::isOn(us, "USER_PARALYZED");
}

/// 0x5C20CD (CC3 E2) / 0x750290 (RA3 E2)
Bool compositeNeedsEngineerRepair(const Object *us)
{
	const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(us);
	if (comp == nullptr || TheGameLogic == nullptr)
		return FALSE;
	for (ObjectID cid : comp->getChildren())
	{
		const Object *child = TheGameLogic->findObjectByID(cid);
		const BodyModuleInterface *cb = child ? child->getBodyModule() : nullptr;
		if (cb != nullptr && cb->getMaxHealth() > cb->getHealth())
			return TRUE;
	}
	return FALSE;
}

/// 0x5E5335 (CC3 E2) / 0x7A50F0 (RA3 E2)
void healCompositeChildren(Object *us, Object *engineer)
{
	const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(us);
	if (comp == nullptr || TheGameLogic == nullptr)
		return;
	for (ObjectID cid : comp->getChildren())
	{
		Object *child = TheGameLogic->findObjectByID(cid);
		if (child == nullptr || child->getBodyModule() == nullptr)
			continue;
		if (child->isEffectivelyDead())
			RA3ObjectExtension::resurrectHusk(child, 100);
		else
			child->attemptHealing(child->getBodyModule()->getMaxHealth(), engineer);
	}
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

//-------------------------------------------------------------------------------------------------
/// (7C5990, E1) EvaEventForCapture is asked for whatever the building itself says (7AEDB0). GGC_RA3_CAPTURE_EVA_OLD=1: only when it says nothing
static Bool bothAnnounce()
{
	return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_CAPTURE_EVA_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** GGC_RA3_ENGINEER_OLD=1: he goes in first, and what he does comes a frame later, as before */
Bool RA3EngineerContain::atOnceOn()
{
	return RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_ENGINEER_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** (750290, E1) what an engineer would do in it: a bridge's end, or an ally's (own) that is hurt: repair it; another's: take it. (ReplaceWith,
	* two more: no data has it. An ally's that is composed of parts, one of them hurt: that module is not ours) */
RA3EngineerContain::Work RA3EngineerContain::workFor( const Object *engineer ) const
{
	const Object *us = getObject();
	if (const RA3BridgeBuilderBehavior *bridge = RA3BridgeBuilderBehavior::gateOf(us))
		return bridge->needsRepair() ? REPAIR : NOTHING;
	if (!isFriendly(engineer))
		return CAPTURE;
	const BodyModuleInterface *body = us->getBodyModule();
	if (body != nullptr && body->getMaxHealth() > body->getHealth())
		return REPAIR;
	return compositeNeedsEngineerRepair(us) ? REPAIR : NOTHING;
}

//-------------------------------------------------------------------------------------------------
/** (7673A0, E1) not into one that is USER_PARALYZED, gone or sold; no clone, none out of phase; whom CanEnterFilter takes, when there is work; under
	* the iron curtain only an ally. (Whether he gets there, 6AFFC0, 6AF940: whoever orders him asks. One that is being built is not ruled out here:
	* 7AEDB0 leaves it whose it is) */
Bool RA3EngineerContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (!atOnceOn())
		return isValidContainerForOld(obj, checkCapacity);
	const Object *us = getObject();
	if (obj == nullptr || isParalyzed(us) || us->isDestroyed() || us->testStatus(OBJECT_STATUS_SOLD) ||
		RA3WeaponStatuses::isOn(obj, "CLONED") || RA3WeaponStatuses::isOn(obj, "OUT_OF_PHASE"))
		return FALSE;
	const WeaponObjectFilter &filter = getRA3EngineerContainModuleData()->m_passengerFilter;
	if (filter.isSet() && !filter.matches(obj, us))
		return FALSE;
	return workFor(obj) != NOTHING && (!RA3WeaponStatuses::isOn(us, "UNDER_IRON_CURTAIN") || obj->getRelationship(us) == ALLIES);
}

//-------------------------------------------------------------------------------------------------
/** (750200, E1) whom his order sends in here, when he may */
void RA3EngineerContain::onCollide( Object *other, const Coord3D *loc, const Coord3D *normal )
{
	if (!atOnceOn())
	{
		if (CC3KWBodyFilterExtensions::captureTimeGateOn() && other != nullptr)
		{
			AIUpdateInterface *ai = other->getAIUpdateInterface();
			Object *us = getObject();
			if (ai != nullptr && ai->getEnterTarget() == us && other->getContainedBy() != us)
			{
				if (!isValidContainerFor(other, TRUE))
				{
					CC3KWBodyFilterExtensions::onEngineerCollideInvalidated(other, us);
					return;
				}
				if (!RA3AttachUpdate::trapKeepsOut(us, other) && workFor(other) == CAPTURE)
				{
					const Real capSec = RA3GameObjectTemplate::of(other->getTemplate()).getCaptureTime();
					if (!CC3KWBodyFilterExtensions::updateEngineerCaptureTimer(other, us, capSec))
						return;
				}
			}
		}
		RA3OpenContain::onCollide(other, loc, normal);
		return;
	}
	AIUpdateInterface *ai = other != nullptr ? other->getAIUpdateInterface() : nullptr;
	// (its status 137) he still waits before it (801BB0, CaptureWaitTime): not yet. GGC_RA3_ENGINEER_WAIT_OLD=1: the touch is enough
	if (ai != nullptr && RA3WeaponStatuses::isOn(other, "DELAYED_ENTER_STRUCTURE") && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_ENGINEER_WAIT_OLD")))
		return;
	if (ai != nullptr && ai->getEnterTarget() == getObject() && other->getContainedBy() != getObject())
	{
		if (isValidContainerFor(other, TRUE))
			addToContain(other);
		else
			CC3KWBodyFilterExtensions::onEngineerCollideInvalidated(other, getObject());
	}
}

//-------------------------------------------------------------------------------------------------
/** (7C5990, E1) at once, he never is inside: what there is to do; ObjectStatusToSet on him (the building stays free of it: it can be sold); his
	* player hears of it; the effect; he is gone. Something on the building keeps him out (746660: a burst drone): he is gone for nothing */
void RA3EngineerContain::addToContain( Object *engineer )
{
	if (!atOnceOn())
	{
		RA3OpenContain::addToContain(engineer);
		return;
	}
	if (engineer == nullptr)
		return;
	const Work work = workFor(engineer);
	if (work == NOTHING)
		return;
	Object *us = getObject();
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	const Bool local = engineer->getControllingPlayer() == rts::getObservedOrLocalPlayer();
	const Bool keptOut = RA3AttachUpdate::trapKeepsOut(us, engineer);
	if (!keptOut && work == CAPTURE)
	{
		const Real capSec = RA3GameObjectTemplate::of(engineer->getTemplate()).getCaptureTime();
		if (!CC3KWBodyFilterExtensions::updateEngineerCaptureTimer(engineer, us, capSec))
			return;
	}
	for (const AsciiString &status : d->m_captureStatus)
		RA3WeaponStatuses::set(engineer, status.str(), TRUE);
	if (!keptOut && work == REPAIR)
	{
		repair(engineer);
		if (local)
			RA3Eva::get()->playRA3(d->m_evaForRepair);
		SageFXList::doFXObj(d->m_fxForRepair, us, engineer);
	}
	else if (!keptOut)
	{
		const Player *was = us->getControllingPlayer();
		Team *his = RA3Player::givenTeam(engineer->getControllingPlayer());		// (7C5A53)
		us->defect(his, 0);		// (7B38F0, 7AEDB0)
		// (84DF30; 84DF60 notes it for its old owner too)
		if (RA3ObjectExtension::engineersCaptureCounts() && us->getControllingPlayer() == engineer->getControllingPlayer()
			&& !RA3WeaponStatuses::isOn(us, "DO_NOT_SCORE"))
		{
			engineer->getControllingPlayer()->getScoreKeeper()->addObjectCaptured(us);
			if (ScoreKeeper::ra3PostGameStatsOn() && was != nullptr)
				const_cast<Player *>(was)->getScoreKeeper()->addObjectCapturedByEnemy(us);
		}
		for (ContainModuleInterface *contain : us->getContains())
			if (RA3GarrisonContain *garrison = dynamic_cast<RA3GarrisonContain *>(contain))
				garrison->setOriginalTeam(his);
		tellOfCapture(engineer->getControllingPlayer(), was);
		if (local && bothAnnounce())
			RA3Eva::get()->playRA3(d->m_evaForCapture, engineer->getPosition());
		SageFXList::doFXObj(d->m_fxForCapture, us, engineer);
	}
	TheGameLogic->destroyObject(engineer);
}

//-------------------------------------------------------------------------------------------------
/** (7A50F0, E1) the bridge, else all its health */
void RA3EngineerContain::repair( Object *engineer )
{
	Object *us = getObject();
	if (RA3BridgeBuilderBehavior *bridge = RA3BridgeBuilderBehavior::gateOf(us))
		bridge->repair();
	else
	{
		if (us->getBodyModule() != nullptr)
			us->attemptHealing(us->getBodyModule()->getMaxHealth(), engineer);
		healCompositeChildren(us, engineer);
	}
}

//-------------------------------------------------------------------------------------------------
/** (7AEDB0 -> 87C1D0 with 19, E1) voiceDefectingTowards of the building ("hospital captured"), to his player. voiceDefectingAway (87C1D0 with 18) 7AEDB0 asks for only when there is a detection time, an engineer's has none: who else
	* plays BuildingStolen was not found; it stays */
void RA3EngineerContain::tellOfCapture( const Player *now, const Player *was )
{
	const ThingTemplate *us = getObject()->getTemplate();
	const Player *local = rts::getObservedOrLocalPlayer();
	if (local == was)
		RA3Eva::get()->playRA3Of(us, "defectingAway", nullptr);
	else if (local == now && RA3GameObjectTemplate::of(us).hasEva("defectingTowards"))
		RA3Eva::get()->playRA3Of(us, "defectingTowards", nullptr);
	else if (local == now && !bothAnnounce())
		RA3Eva::get()->playRA3(getRA3EngineerContainModuleData()->m_evaForCapture);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EngineerContain::update()
{
	RA3OpenContain::update();
	updateOld();		// (none is in it with the new)
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
// as before GGC_RA3_ENGINEER_OLD
//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::isValidContainerForOld( const Object *obj, Bool checkCapacity ) const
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
		return (body && body->getHealth() < body->getMaxHealth()) || compositeNeedsEngineerRepair(us);
	}
	return TRUE;
}

void RA3EngineerContain::updateOld()
{
	Object *us = getObject();
	if (CC3KWBodyFilterExtensions::captureTimeGateOn() && us != nullptr && TheGameLogic != nullptr)
	{
		const ObjectID captorID = RA3ObjectExtension::captorOf(us);
		if (captorID != INVALID_ID)
		{
			Object *captor = TheGameLogic->findObjectByID(captorID);
			if (captor == nullptr || captor->isEffectivelyDead() || captor->getContainedBy() != nullptr ||
			    !CC3KWBodyFilterExtensions::isEngineerCapturing(captor) ||
			    CC3KWBodyFilterExtensions::captureTargetOf(captor) != us->getID() ||
			    !isValidContainerFor(captor, TRUE) || workFor(captor) != CAPTURE)
			{
				CC3KWBodyFilterExtensions::onCaptureTargetInvalidated(us);
			}
			else
			{
				const Real capSec = RA3GameObjectTemplate::of(captor->getTemplate()).getCaptureTime();
				if (CC3KWBodyFilterExtensions::updateEngineerCaptureTimer(captor, us, capSec))
					addToContain(captor);
			}
		}
	}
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
				healCompositeChildren(us, engineer);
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
