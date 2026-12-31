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

#include "GameClient/RA3InGameUI.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/CC3KWContainExtensions.h"
#include "GameLogic/Module/RA3SlaughterHordeContain.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
void parseSlaughterHordeFilter(INI *ini, void *instance, void *, const void *)
{
	static_cast<RA3SlaughterHordeContainModuleData *>(instance)->m_slaughterFilter.parse(ini);
}

Bool slaughterHordeLog()
{
	static const Bool on = getenv("CSE_RA3_SLAUGHTER_LOG") != nullptr && getenv("CSE_RA3_SLAUGHTER_LOG")[0] == '1';
	return on;
}

Bool slaughterHordeFrozenOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SLAUGHTER_FROZEN_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3SlaughterHordeContainModuleData::RA3SlaughterHordeContainModuleData()
	: m_cashBackPercent(0.0f), m_slaughterFX(nullptr)
{
	m_containMax = 0;
	m_showPips = FALSE;
}

void RA3SlaughterHordeContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3OpenContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3SlaughterFilter", parseSlaughterHordeFilter, nullptr, 0 },
		{ "RA3CashBackPercent", INI::parseReal, nullptr, offsetof(RA3SlaughterHordeContainModuleData, m_cashBackPercent) },
		{ "RA3SlaughterFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3SlaughterHordeContainModuleData, m_slaughterFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SlaughterHordeContain::RA3SlaughterHordeContain( Thing *thing, const ModuleData *moduleData )
	: RA3OpenContain( thing, moduleData )
{
}

RA3SlaughterHordeContain::~RA3SlaughterHordeContain() {}

Bool RA3SlaughterHordeContain::ra3On()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SLAUGHTER_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3SlaughterHordeContain::isVictim( const Object *obj ) const
{
	const RA3SlaughterHordeContainModuleData *d = getRA3SlaughterHordeContainModuleData();
	return obj != nullptr && obj != getObject() && d->m_slaughterFilter.isSet() && ra3On() && d->m_slaughterFilter.matches(obj, getObject());
}

/** (6E7F90, E1) not into one that is packing or disabled; what can drive on the ground, or into one over water what can swim; and the filter.
	* (CanAlwaysEnterStatus: no data has it.) CSE_RA3_CONTAIN_WHO_OLD=1: any locomotor, and a dead one, one that is built or sold takes none.
	* (7E37A0, 7E37D0 -> 7E3720, E1) any locomotor of any set of its template counts. CSE_RA3_SLAUGHTER_SETS_OLD=1: of the set it uses now */
Bool RA3SlaughterHordeContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (CC3KWContainExtensions::kwContainUpgradeOn())
	{
		const RA3SlaughterHordeContainModuleData *d = getRA3SlaughterHordeContainModuleData();
		return CC3KWContainExtensions::canTiberiumSlaughterAccept(
			getObject(), d, obj, checkCapacity, m_kwUpgradesGranted, d->m_kwUpgradeOnContain );
	}
	if (!isVictim(obj))
		return FALSE;
	const Object *us = getObject();
	if (slaughterHordeFrozenOn() && us->isDisabled())
		return FALSE;
	if (!whoOn())
		return !us->isEffectivelyDead() && !us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !us->testStatus(OBJECT_STATUS_SOLD);
	const Bool atSea = RA3WeaponStatuses::isOn(us, "OVER_WATER");
	if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SLAUGHTER_SETS_OLD")))
	{
		const UnsignedInt GROUND = 1u << 0, SEA = (1u << 1) | (1u << 7);		// (the data's: WATER, DEEP_WATER)
		return !RA3WeaponStatuses::isOn(us, "UNPACKING") && (RA3ConquerMetrics::locomotorSurfaces(obj->getTemplate()) & (atSea ? SEA : GROUND)) != 0;
	}
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const LocomotorSurfaceTypeMask needed = atSea ? LOCOMOTORSURFACE_WATER : LOCOMOTORSURFACE_GROUND;
	return !RA3WeaponStatuses::isOn(us, "UNPACKING") && ai != nullptr && (ai->getLocomotorSetValidSurfaces() & needed) != 0;
}

Bool RA3SlaughterHordeContain::canAlwaysEnter( const Object *obj ) const
{
	if (CC3KWContainExtensions::kwContainUpgradeOn())
	{
		const RA3SlaughterHordeContainModuleData *d = getRA3SlaughterHordeContainModuleData();
		return CC3KWContainExtensions::canTiberiumSlaughterAccept(
			getObject(), d, obj, TRUE, m_kwUpgradesGranted, d->m_kwUpgradeOnContain );
	}
	return isVictim(obj);
}

/** (750090, E1) not one that is in something, nor while it is disabled */
void RA3SlaughterHordeContain::addToContain( Object *obj )
{
	if (CC3KWContainExtensions::kwContainUpgradeOn())
	{
		if (obj == nullptr || obj->isDestroyed() || (whoOn() && obj->getContainedBy() != nullptr))
			return;
		const RA3SlaughterHordeContainModuleData *d = getRA3SlaughterHordeContainModuleData();
		CC3KWContainExtensions::slaughterTiberiumObject(
			getObject(), d, obj, m_kwUpgradesGranted, d->m_kwUpgradeOnContain );
		return;
	}
	if (!isVictim(obj) || obj->isDestroyed() || (whoOn() && obj->getContainedBy() != nullptr))
		return;
	const Object *us = getObject();
	if (!slaughterHordeFrozenOn() || !us->isDisabled())
	{
		slaughter(obj);
		return;
	}
	if (slaughterHordeLog())
		fprintf(stderr, "[ra3slaughter] f=%u %s %u disabled: %s %u not taken\n", TheGameLogic->getFrame(), us->getTemplate()->getName().str(),
			(unsigned)us->getID(), obj->getTemplate()->getName().str(), (unsigned)obj->getID());
}

/** (7D37F0, E1) CashBackPercent of its price, rounded up, times the building's PRODUCTION, rounded up again: money for its player, experience for the
	* building; it is not seen any more; the effect where the building is; it is killed and gone. (Not here: OnSlaughtered, no script of the data's
	* has it; the statistics, 84DF90) */
void RA3SlaughterHordeContain::slaughter( Object *obj )
{
	const RA3SlaughterHordeContainModuleData *d = getRA3SlaughterHordeContainModuleData();
	Object *us = getObject();
	Player *owner = obj->getControllingPlayer();
	if (owner == nullptr)
		return;
	const Int price = RA3ObjectResourceInfo::of(obj->getTemplate()).getBuildCost();
	Real back = 0.0f, fold = 1.0f;
	Int cash = 0, experience = 0;
	if (price > 0 && d->m_cashBackPercent > 0.0f)
	{
		back = (Real)(Int)ceilf((Real)price * d->m_cashBackPercent);
		if (owner->getMoney() != nullptr)
		{
			const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(us);
			Real f = 1.0f;
			if (pool != nullptr && pool->fold(SageAttributeModifierPool::PRODUCTION, f))
			{
				back = f * back;
				fold = f;
			}
			cash = (Int)ceilf(back);
			if (cash > 0)
			{
				RA3Player::gain(owner, (UnsignedInt)cash, TRUE, FALSE);
				if (TheInGameUI)
					RA3InGameUI::addCashFloatingText(us, cash, owner, RA3InGameUI::CASH_ABOUT, obj);		// (86A860)
			}
		}
		experience = (Int)ceilf(back);
		RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(us);
		if (experience > 0 && tracker != nullptr && tracker->isAcceptingExperiencePoints())
			tracker->addExperiencePoints(experience, TRUE);
		else
			experience = 0;
	}
	if (slaughterHordeLog())
		fprintf(stderr, "[ra3slaughter] f=%u %s %u takes %s %u (player %d, health %.1f): price %d x %.9g, fold %.9g -> money %d, xp %d, fx %s\n",
			TheGameLogic->getFrame(), us->getTemplate()->getName().str(), (unsigned)us->getID(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), (int)owner->getPlayerIndex(), obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f, price,
			d->m_cashBackPercent, fold, cash, experience, d->m_slaughterFX ? "yes" : "none");
	if (Drawable *draw = whoOn() ? obj->getDrawable() : nullptr)
		draw->setDrawableHidden(TRUE);
	SageFXList::doFXPos(d->m_slaughterFX, us->getPosition());
	if (obj->getBodyModule() != nullptr)
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_EXTRA_7);
	TheGameLogic->destroyObject(obj);
}

void RA3SlaughterHordeContain::crc( Xfer *xfer ) { RA3OpenContain::crc( xfer ); }

void RA3SlaughterHordeContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OpenContain::xfer( xfer );
}

void RA3SlaughterHordeContain::loadPostProcess() { RA3OpenContain::loadPostProcess(); }
