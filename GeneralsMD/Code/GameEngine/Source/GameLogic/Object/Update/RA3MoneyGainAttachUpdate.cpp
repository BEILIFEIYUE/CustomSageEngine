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
#include "GameLogic/Module/RA3MoneyGainAttachUpdate.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"

namespace
{
Bool hasMoneyStatus(const Object *obj, const AsciiString &status)
{
	return RA3WeaponStatuses::has(obj, status.str());
}
} // namespace

void RA3MoneyGainAttachUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3AttachUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MoneyOnParentDeath", INI::parsePercentToReal, nullptr, offsetof(RA3MoneyGainAttachUpdateModuleData, m_moneyOnParentDeath) },
		{ "MoneyRequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3MoneyGainAttachUpdateModuleData, m_moneyRequiredStatus) },
		{ "MoneyForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3MoneyGainAttachUpdateModuleData, m_moneyForbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3MoneyGainAttachUpdate::RA3MoneyGainAttachUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3AttachUpdate( thing, moduleData )
{
}

RA3MoneyGainAttachUpdate::~RA3MoneyGainAttachUpdate() {}

void RA3MoneyGainAttachUpdate::onParentDiedPayout( Object *parent )
{
	if (!parent)
		return;
	const RA3MoneyGainAttachUpdateModuleData *d = getRA3MoneyGainAttachUpdateModuleData();
	Object *obj = getObject();
	Bool pays = TRUE;
	// (73D810, E1) nothing for one that killed itself or was taken back from its factory (18, SLAUGHTERED, is in no data and not one of ours); nor without the hit
	// it died of. CSE_RA3_KICKBACK_DEATH_OLD=1: for any
	if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_KICKBACK_DEATH_OLD")))
	{
		const BodyModuleInterface *body = parent->getBodyModule();
		const DamageInfo *last = body != nullptr ? body->getLastDamageInfo() : nullptr;
		pays = last != nullptr && last->in.m_deathType != DEATH_SUICIDED && last->in.m_deathType != DEATH_PRODUCTION_CANCELLED;
	}
	if (RA3WeaponStatuses::engineStatuses())
	{
		for (const AsciiString &st : d->m_moneyForbiddenStatus)
			if (hasMoneyStatus(parent, st))
				pays = FALSE;
		if (!d->m_moneyRequiredStatus.empty())
		{
			Bool any = FALSE;
			for (const AsciiString &st : d->m_moneyRequiredStatus)
				any = any || hasMoneyStatus(parent, st);
			pays = pays && any;
		}
	}
	if (pays && d->m_moneyOnParentDeath > 0.0f && obj && obj->getControllingPlayer() && obj->getControllingPlayer()->getMoney())
	{
		const Real parentPrice = RA3ObjectExtension::purchasePriceOn()
			? RA3ObjectExtension::purchasePrice(parent)
			: (Real)RA3ObjectResourceInfo::of(parent->getTemplate()).getBuildCost();
		const UnsignedInt amount = (UnsignedInt)REAL_TO_INT_FLOOR(d->m_moneyOnParentDeath * parentPrice);
		if (amount > 0)
		{
			RA3Player::gain(obj->getControllingPlayer(), amount);
			if (TheInGameUI)
				RA3InGameUI::addCashFloatingText(RA3InGameUI::screenTextOn() ? obj : parent, (Int)amount, obj->getControllingPlayer());	// (6F3A20: over itself)
		}
	}
}

void RA3MoneyGainAttachUpdate::crc( Xfer *xfer ) { RA3AttachUpdate::crc( xfer ); }
void RA3MoneyGainAttachUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3AttachUpdate::xfer( xfer );
}
void RA3MoneyGainAttachUpdate::loadPostProcess() { RA3AttachUpdate::loadPostProcess(); }
