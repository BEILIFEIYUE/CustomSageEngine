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

// RA3SubObjectsUpgrade.cpp -- Red Alert 3's SubObjectsUpgrade (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3SubObjectsUpgrade.h"

#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
// Nugget = <UpgradeName_or_-> <HideOnRemoveYesNo> <UnhideOnRemoveYesNo>
void parseNugget(INI *ini, void *, void *store, const void *)
{
	std::vector<RA3SubObjectsUpgradeModuleData::Nugget> &list =
		*static_cast<std::vector<RA3SubObjectsUpgradeModuleData::Nugget> *>(store);
	RA3SubObjectsUpgradeModuleData::Nugget n;
	const char *up = ini->getNextToken();
	if (strcmp(up, "-") != 0)
		n.upgradeName = up;
	n.hideOnRemove = INI::scanBool(ini->getNextToken());
	n.unhideOnRemove = INI::scanBool(ini->getNextToken());
	list.push_back(n);
}

void parseNuggetShow(INI *, void *, void *store, const void *)
{
	std::vector<RA3SubObjectsUpgradeModuleData::Nugget> &list =
		*static_cast<std::vector<RA3SubObjectsUpgradeModuleData::Nugget> *>(store);
	if (list.empty())
		return;
	for (const char *tok = INI::getNextTokenOrNull(); tok; tok = INI::getNextTokenOrNull())
		list.back().showNames.push_back(AsciiString(tok));
}

void parseNuggetHide(INI *, void *, void *store, const void *)
{
	std::vector<RA3SubObjectsUpgradeModuleData::Nugget> &list =
		*static_cast<std::vector<RA3SubObjectsUpgradeModuleData::Nugget> *>(store);
	if (list.empty())
		return;
	for (const char *tok = INI::getNextTokenOrNull(); tok; tok = INI::getNextTokenOrNull())
		list.back().hideNames.push_back(AsciiString(tok));
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgradeModuleData::Nugget::resolveMask() const
{
	if (maskInit)
		return;
	maskInit = TRUE;
	mask.clear();
	if (upgradeName.isNotEmpty() && TheRA3UpgradeCenter != nullptr)
		if (const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(upgradeName))
			mask = ut->getUpgradeMask();
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Nugget", parseNugget, nullptr, offsetof(RA3SubObjectsUpgradeModuleData, m_nuggets) },
		{ "NuggetShow", parseNuggetShow, nullptr, offsetof(RA3SubObjectsUpgradeModuleData, m_nuggets) },
		{ "NuggetHide", parseNuggetHide, nullptr, offsetof(RA3SubObjectsUpgradeModuleData, m_nuggets) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	p.add(RA3UpgradeMuxData::getFieldParse(), offsetof(RA3SubObjectsUpgradeModuleData, m_upgradeMuxData));
}

//-------------------------------------------------------------------------------------------------
RA3SubObjectsUpgrade::RA3SubObjectsUpgrade( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
	m_nuggetActive.resize(getRA3SubObjectsUpgradeModuleData()->m_nuggets.size(), FALSE);
}

//-------------------------------------------------------------------------------------------------
RA3SubObjectsUpgrade::~RA3SubObjectsUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SubObjectsUpgrade::outerGateAllows( const RA3UpgradeMaskType &keyMask ) const
{
	const RA3SubObjectsUpgradeModuleData *d = getRA3SubObjectsUpgradeModuleData();
	RA3UpgradeMaskType outerAct, outerConf;
	d->m_upgradeMuxData.getUpgradeActivationMasks(outerAct, outerConf);
	if (outerConf.any() && keyMask.testForAny(outerConf))
		return FALSE;
	const Object *obj = getObject();
	if (outerConf.any())
	{
		if (RA3ObjectExtension::completedUpgrades(obj).testForAny(outerConf))
			return FALSE;
		if (obj->getControllingPlayer() && RA3Player::techManagerOf(obj->getControllingPlayer()) &&
		    RA3Player::techManagerOf(obj->getControllingPlayer())->getCompletedUpgradeMask().testForAny(outerConf))
			return FALSE;
	}
	if (outerAct.any())
	{
		if (d->m_upgradeMuxData.m_requiresAllTriggers)
		{
			if (!keyMask.testForAll(outerAct))
				return FALSE;
		}
		else if (!keyMask.testForAny(outerAct))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SubObjectsUpgrade::isAlreadyUpgraded() const
{
	if (m_nuggetActive.empty())
		return FALSE;
	for (Bool a : m_nuggetActive)
		if (!a)
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SubObjectsUpgrade::testUpgradeConditions( const RA3UpgradeMaskType &keyMask ) const
{
	if (!outerGateAllows(keyMask))
		return FALSE;
	const RA3SubObjectsUpgradeModuleData *d = getRA3SubObjectsUpgradeModuleData();
	for (size_t i = 0; i < d->m_nuggets.size(); ++i)
	{
		const RA3SubObjectsUpgradeModuleData::Nugget &n = d->m_nuggets[i];
		n.resolveMask();
		if (n.upgradeName.isEmpty() || (n.mask.any() && keyMask.testForAll(n.mask)))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SubObjectsUpgrade::wouldUpgrade( const RA3UpgradeMaskType &keyMask ) const
{
	if (!outerGateAllows(keyMask))
		return FALSE;
	const RA3SubObjectsUpgradeModuleData *d = getRA3SubObjectsUpgradeModuleData();
	for (size_t i = 0; i < d->m_nuggets.size(); ++i)
	{
		if (i < m_nuggetActive.size() && m_nuggetActive[i])
			continue;
		const RA3SubObjectsUpgradeModuleData::Nugget &n = d->m_nuggets[i];
		n.resolveMask();
		if (n.upgradeName.isEmpty() || (n.mask.any() && keyMask.testForAll(n.mask)))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SubObjectsUpgrade::attemptUpgrade( const RA3UpgradeMaskType &keyMask )
{
	if (!outerGateAllows(keyMask))
		return FALSE;
	const RA3SubObjectsUpgradeModuleData *d = getRA3SubObjectsUpgradeModuleData();
	if (m_nuggetActive.size() != d->m_nuggets.size())
		m_nuggetActive.resize(d->m_nuggets.size(), FALSE);
	Drawable *draw = getObject()->getDrawable();
	Bool anyActivated = FALSE;
	Bool updateSubObjects = FALSE;
	for (size_t i = 0; i < d->m_nuggets.size(); ++i)
	{
		if (m_nuggetActive[i])
			continue;
		const RA3SubObjectsUpgradeModuleData::Nugget &n = d->m_nuggets[i];
		n.resolveMask();
		const Bool matches = n.upgradeName.isEmpty() || (n.mask.any() && keyMask.testForAll(n.mask));
		if (!matches)
			continue;
		m_nuggetActive[i] = TRUE;
		anyActivated = TRUE;
		if (draw != nullptr)
		{
			for (const AsciiString &name : n.showNames)
			{
				draw->showSubObject(name, true);
				updateSubObjects = TRUE;
			}
			for (const AsciiString &name : n.hideNames)
			{
				draw->showSubObject(name, false);
				updateSubObjects = TRUE;
			}
		}
	}
	if (anyActivated)
	{
		d->m_upgradeMuxData.performUpgradeFX(getObject());
		d->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
		if (draw != nullptr && updateSubObjects)
			draw->updateSubObjects();
	}
	return anyActivated;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SubObjectsUpgrade::resetUpgrade( const RA3UpgradeMaskType &keyMask )
{
	const RA3SubObjectsUpgradeModuleData *d = getRA3SubObjectsUpgradeModuleData();
	if (m_nuggetActive.size() != d->m_nuggets.size())
		m_nuggetActive.resize(d->m_nuggets.size(), FALSE);
	RA3UpgradeMaskType outerAct, outerConf;
	d->m_upgradeMuxData.getUpgradeActivationMasks(outerAct, outerConf);
	const Bool outerRemoved = outerAct.any() && keyMask.testForAny(outerAct);
	Drawable *draw = getObject()->getDrawable();
	Bool anyReset = FALSE;
	Bool updateSubObjects = FALSE;
	for (size_t i = 0; i < d->m_nuggets.size(); ++i)
	{
		if (!m_nuggetActive[i])
			continue;
		const RA3SubObjectsUpgradeModuleData::Nugget &n = d->m_nuggets[i];
		n.resolveMask();
		const Bool removed = outerRemoved || (n.mask.any() && keyMask.testForAny(n.mask));
		if (!removed)
			continue;
		m_nuggetActive[i] = FALSE;
		anyReset = TRUE;
		if (draw != nullptr && !isPermanent() && (n.hideOnRemove || n.unhideOnRemove))
		{
			if (n.hideOnRemove)
				for (const AsciiString &name : n.showNames)
				{
					draw->showSubObject(name, false);
					updateSubObjects = TRUE;
				}
			if (n.unhideOnRemove)
				for (const AsciiString &name : n.hideNames)
				{
					draw->showSubObject(name, true);
					updateSubObjects = TRUE;
				}
		}
	}
	if (draw != nullptr && updateSubObjects)
		draw->updateSubObjects();
	return anyReset;
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::forceRefreshUpgrade()
{
	const RA3SubObjectsUpgradeModuleData *d = getRA3SubObjectsUpgradeModuleData();
	Drawable *draw = getObject()->getDrawable();
	if (draw == nullptr)
		return;
	Bool updateSubObjects = FALSE;
	for (size_t i = 0; i < d->m_nuggets.size() && i < m_nuggetActive.size(); ++i)
	{
		if (!m_nuggetActive[i])
			continue;
		const RA3SubObjectsUpgradeModuleData::Nugget &n = d->m_nuggets[i];
		for (const AsciiString &name : n.showNames)
		{
			draw->showSubObject(name, true);
			updateSubObjects = TRUE;
		}
		for (const AsciiString &name : n.hideNames)
		{
			draw->showSubObject(name, false);
			updateSubObjects = TRUE;
		}
	}
	if (updateSubObjects)
		draw->updateSubObjects();
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	UnsignedShort n = (UnsignedShort)m_nuggetActive.size();
	xfer->xferUnsignedShort(&n);
	if (xfer->getXferMode() == XFER_LOAD)
		m_nuggetActive.resize(n, FALSE);
	for (UnsignedShort i = 0; i < n; ++i)
	{
		Bool active = m_nuggetActive[i];
		xfer->xferBool(&active);
		m_nuggetActive[i] = active;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
