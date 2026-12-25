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
// RA3RedAlertManager.cpp -- Standalone 1:1 Red Alert 3 / Uprising per-player
// RedAlert & Threat runtime manager (retail 0x008557A0 / 0x008397A0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3RedAlertTemplate.h"

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
RA3RedAlertManager::RA3RedAlertManager(Player *owner)
	: m_owner(owner),
	  m_template(nullptr),
	  m_threat(0.0f),
	  m_redAlertStartFrame(0),
	  m_deposit(0)
{
}

//-------------------------------------------------------------------------------------------------
RA3RedAlertManager::~RA3RedAlertManager()
{
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::init(const RA3RedAlertTemplate *tmpl)
{
	m_template = tmpl;
	m_threat = 0.0f;
	m_redAlertStartFrame = 0;
	m_deposit = 0;
}

//-------------------------------------------------------------------------------------------------
Int RA3RedAlertManager::getThreatLevel() const
{
	if (!m_template)
		return 0;
	const Real red = m_template->getRedAreaThreatThreshold();
	if (red > 0.0f && m_threat >= red)
		return 2;
	const Real orange = m_template->getOrangeAreaThreatThreshold();
	if (orange > 0.0f && m_threat >= orange)
		return 1;
	return 0;
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getTechPointMultiplier() const
{
	return m_template ? m_template->getTechPointMultiplier(getThreatLevel()) : 1.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::setThreat(Real threat)
{
	if (threat < 0.0f)
		threat = 0.0f;
	if (m_template && m_template->getMaxAllowedThreat() > 0.0f && threat > m_template->getMaxAllowedThreat())
		threat = m_template->getMaxAllowedThreat();
	m_threat = threat;
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::addThreat(Real amount)
{
	if (!m_template || amount <= 0.0f)
		return;
	setThreat(m_threat + amount);
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::onUnitKilled(Player *loser, Real victimBuildCost)
{
	if (m_template && victimBuildCost > 0.0f)
		addThreat(victimBuildCost * m_template->getKillThreatMultiplier());
	if (loser && RA3Player::of(loser)->getRA3RedAlertManager() && RA3Player::of(loser)->getRA3RedAlertManager()->getTemplate() && victimBuildCost > 0.0f)
		RA3Player::of(loser)->getRA3RedAlertManager()->addThreat(victimBuildCost * RA3Player::of(loser)->getRA3RedAlertManager()->getTemplate()->getDeathThreatMultiplier());
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getThreatModifier(Int attribute) const
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !m_template)
		return 1.0f;
	if (m_owner && RA3Scripts::threatBonusDisabled(m_owner->getPlayerIndex()))
		return 1.0f;
	const AsciiString &name = m_template->getAreaEffect(getThreatLevel());
	return name.isEmpty() ? 1.0f : SageAttributeModifierPool::modifierValue(name, attribute);
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getRedAlertModifier(Int attribute) const
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !m_template || m_redAlertStartFrame == 0)
		return 1.0f;
	const AsciiString &name = m_template->getRedAlertEffect();
	return name.isEmpty() ? 1.0f : SageAttributeModifierPool::modifierValue(name, attribute);
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getProductionCostScale() const
{
	return m_redAlertStartFrame == 0 ? 1.0f : getRedAlertModifier(SageAttributeModifierPool::PRODUCTION_COST);
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertManager::isStructureBuildingDisabled() const
{
	return m_redAlertStartFrame != 0 && m_template && m_template->isDisableStructureBuilding();
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertManager::isNonRepairabilityDisabled() const
{
	return m_redAlertStartFrame != 0 && m_template && m_template->isDisableNonRepairability();
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertManager::isShowAllActive() const
{
	return m_redAlertStartFrame != 0 && m_template && m_template->isShowAllUnitsAndStructures();
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3RedAlertManager::getMaxDepositChunkSize() const
{
	return m_template ? m_template->getMaxDepositChunkSize() : 100u;
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::updateOneSecond()
{
	if (m_template)
	{
		const Int level = getThreatLevel();
		m_threat -= m_template->getThreatDecayPerSecond(level);
		if (m_threat < 0.0f)
			m_threat = 0.0f;
	}

	if (m_redAlertStartFrame != 0 && m_template && TheGameLogic && !Sage::isUprisingData())	// 0x85F120: no damage there
	{
		const UnsignedInt increaseFrames = (UnsignedInt)REAL_TO_INT_FLOOR(m_template->getBuildingDamageIncreaseTime() * LOGICFRAMES_PER_SECOND);
		const Bool later = TheGameLogic->getFrame() - m_redAlertStartFrame >= increaseFrames;
		const Real damage = later ? m_template->getUpdatedBuildingDamagePerSecond() : m_template->getBuildingDamagePerSecond();
		if (damage > 0.0f)
		{
			std::vector<Object *> structures;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->getControllingPlayer() == m_owner && o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() &&
				    !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				{
					structures.push_back(o);
				}
			}
			for (size_t i = 0; i < structures.size(); ++i)
			{
				DamageInfo di;
				di.in.m_damageType = DAMAGE_UNRESISTABLE;
				di.in.m_deathType = DEATH_NORMAL;
				di.in.m_sourceID = INVALID_ID;
				di.in.m_amount = damage;
				structures[i]->attemptDamage(&di);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::startDeposit(UnsignedInt amount)
{
	if (!m_owner || !m_template || !TheGameLogic || amount == 0 || m_redAlertStartFrame != 0 || getThreatLevel() < 2)
		return;
	m_redAlertStartFrame = std::max(TheGameLogic->getFrame(), 1u);
	m_deposit = amount;
	// 0x84B260
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_owner || !o->isKindOf(KINDOF_CAN_ATTACK) || o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead())
			continue;
		RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(o);
		for (Int rank = -1; tracker && tracker->canGainExpForLevel(1) && tracker->getCurrentRank() != rank; )
		{
			rank = tracker->getCurrentRank();
			tracker->setMinVeterancyLevel(static_cast<VeterancyLevel>(rank), TRUE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::updateDeposit()
{
	if (m_deposit == 0)
		return;
	const UnsignedInt chunk = std::min(m_deposit, std::max(getMaxDepositChunkSize(), 1u));
	RA3Player::of(m_owner)->depositRA3Category(chunk, 20);
	m_deposit -= chunk;
	if (m_deposit == 0)
	{
		m_redAlertStartFrame = 0;
		m_threat = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::activateRedAlert()
{
	// 0x854F10: Uprising's has no other than a challenge's
	if (Sage::isUprisingData())
		return;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !m_owner || !m_template || m_redAlertStartFrame != 0 || !m_owner->isPlayableSide())
		return;

	m_redAlertStartFrame = (TheGameLogic && TheGameLogic->getFrame() > 0) ? TheGameLogic->getFrame() : 1;

	const Real recharge = getRedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME);
	if (recharge != 1.0f && TheGameLogic)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() == m_owner)
			{
				for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				{
					if (RA3SpecialPowerModule *spm = RA3SpecialPowerModule::fromBehavior(*m))
					{
						const UnsignedInt ready = spm->getReadyFrame();
						if (ready > now && ready != 0xFFFFFFFF)
							spm->setReadyFrame(now + (UnsignedInt)REAL_TO_INT_CEIL((ready - now) * recharge));
					}
				}
			}
		}
	}

	if (m_template->isShowAllUnitsAndStructures() && TheGameLogic)
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == m_owner)
				o->handlePartitionCellMaintenance();
	}

	const Player *local = rts::getObservedOrLocalPlayer();
	if (TheEva && local)
	{
		const Relationship r = local->getRelationship(m_owner->getDefaultTeam());
		RA3Eva::get()->playRA3(local == m_owner ? m_template->getEvaInitiateOwner()
		               : r == ALLIES ? m_template->getEvaInitiateAlly()
		               : r == ENEMIES ? m_template->getEvaInitiateEnemy()
		               : AsciiString::TheEmptyString);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::crc(Xfer *xfer)
{
	xfer->xferReal(&m_threat);
	xfer->xferUnsignedInt(&m_redAlertStartFrame);
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	xfer->xferReal(&m_threat);
	xfer->xferUnsignedInt(&m_redAlertStartFrame);
}
