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
/// (759A80, E1) the first of its TriggeredBy that the object or its player holds
const AsciiString &RA3SubObjectsUpgrade::firstHeld() const
{
	const Object *us = getObject();
	RA3UpgradeMaskType held = RA3ObjectExtension::completedUpgrades(us);
	if (const RA3PlayerTechManager *player = RA3Player::techManagerOf(us->getControllingPlayer()))
		held.set(player->getCompletedUpgradeMask());
	const RA3UpgradeMuxData &d = getRA3SubObjectsUpgradeModuleData()->m_upgradeMuxData;
	RA3UpgradeMaskType start, conflict;
	d.getUpgradeActivationMasks(start, conflict);
	for (const AsciiString &name : d.m_triggerUpgradeNames)
	{
		const RA3UpgradeTemplate *known = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr;
		if (known != nullptr && held.testForAny(known->getUpgradeMask()))
			return name;
	}
	return AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/// (78ADD0) each Nugget of the upgrade it stands for
template <class F> void RA3SubObjectsUpgrade::eachNuggetOf(const AsciiString &upgrade, F f) const
{
	for (const RA3SubObjectsUpgradeModuleData::Nugget &n : getRA3SubObjectsUpgradeModuleData()->m_nuggets)
		if (n.upgradeName.isNotEmpty() && n.upgradeName.compareNoCase(upgrade) == 0)
			f(n);
}

//-------------------------------------------------------------------------------------------------
/// (7ACCA0, E1; undone 7ACD60) HideSubObjects away and ShowSubObjects there; undone, each only if the Nugget says so. Its condition of the
/// model with it. (FadeTime: ours change at once)
void RA3SubObjectsUpgrade::show(const RA3SubObjectsUpgradeModuleData::Nugget &n, Bool on)
{
	Object *us = getObject();
	Drawable *draw = us->getDrawable();
	const Bool shown = on || n.hideOnRemove, hidden = on || n.unhideOnRemove;
	if (draw != nullptr && (shown || hidden))
	{
		const std::vector<AsciiString> &first = on ? n.hideNames : n.showNames, &then = on ? n.showNames : n.hideNames;
		if (on ? hidden : shown)
			for (const AsciiString &name : first)
				draw->showSubObject(name, FALSE);
		if (on ? shown : hidden)
			for (const AsciiString &name : then)
				draw->showSubObject(name, TRUE);
		if (!first.empty() || !then.empty())
			draw->updateSubObjects();
	}
	n.customAnim.show(us, on);
}

//-------------------------------------------------------------------------------------------------
/// (6DB980, E1)
Bool RA3SubObjectsUpgrade::isAlreadyUpgraded() const
{
	return RA3UpgradeMuxData::ownSteps() ? m_executed : isAlreadyUpgradedOld();
}

//-------------------------------------------------------------------------------------------------
/// (775EF0, E1)
Bool RA3SubObjectsUpgrade::testUpgradeConditions( const RA3UpgradeMaskType &keyMask ) const
{
	return RA3UpgradeMuxData::ownSteps() ? wouldUpgrade(keyMask) : testUpgradeConditionsOld(keyMask);
}

//-------------------------------------------------------------------------------------------------
/// (775EF0 -> 759D80, E1) one that is drawn, as any other upgrade module
Bool RA3SubObjectsUpgrade::wouldUpgrade( const RA3UpgradeMaskType &keyMask ) const
{
	if (!RA3UpgradeMuxData::ownSteps())
		return wouldUpgradeOld(keyMask);
	return !m_executed && getObject()->getDrawable() != nullptr && getRA3SubObjectsUpgradeModuleData()->m_upgradeMuxData.allows(keyMask);
}

//-------------------------------------------------------------------------------------------------
/// (6DBE30 -> 7BDC40, E1) it stands for the first of its upgrades that is held: only the Nuggets of that one
Bool RA3SubObjectsUpgrade::attemptUpgrade( const RA3UpgradeMaskType &keyMask )
{
	if (!RA3UpgradeMuxData::ownSteps())
		return attemptUpgradeOld(keyMask);
	if (!wouldUpgrade(keyMask))
		return FALSE;
	m_upgrade = firstHeld();
	showNuggets();
	getRA3SubObjectsUpgradeModuleData()->m_upgradeMuxData.m_customAnim.show(getObject(), TRUE);
	m_executed = TRUE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (78B5A0, E1) one of its upgrades is taken away: its condition of the model goes. Its caller undoes the rest, but not a Permanent one's
Bool RA3SubObjectsUpgrade::resetUpgrade( const RA3UpgradeMaskType &keyMask )
{
	if (!RA3UpgradeMuxData::ownSteps())
		return resetUpgradeOld(keyMask);
	const RA3UpgradeMuxData &d = getRA3SubObjectsUpgradeModuleData()->m_upgradeMuxData;
	RA3UpgradeMaskType start, conflict;
	d.getUpgradeActivationMasks(start, conflict);
	if (!m_executed || !keyMask.testForAny(start))
		return FALSE;
	d.m_customAnim.show(getObject(), FALSE);
	if (isPermanent())
		return FALSE;
	m_executed = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (7BDD40, E1)
void RA3SubObjectsUpgrade::undoUpgrade()
{
	if (RA3UpgradeMuxData::ownSteps())
		eachNuggetOf(m_upgrade, [this](const RA3SubObjectsUpgradeModuleData::Nugget &n) { show(n, FALSE); });
}

//-------------------------------------------------------------------------------------------------
/// (6E8580, 7279C0 -> 7BDD40, E1) its Nuggets' part undone, its condition of the model off, and it may stand for one anew
void RA3SubObjectsUpgrade::takeBack()
{
	if (!RA3UpgradeMuxData::ownTakeBack() || isPermanent())
		return;
	undoUpgrade();
	getRA3SubObjectsUpgradeModuleData()->m_upgradeMuxData.m_customAnim.show(getObject(), FALSE);
	m_executed = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (6DBE10 -> 7BDC40, E1) done already: its Nuggets, once more
void RA3SubObjectsUpgrade::forceRefreshUpgrade()
{
	if (!RA3UpgradeMuxData::ownSteps())
		forceRefreshUpgradeOld();
	else if (m_executed || !RA3UpgradeMuxData::ownTakeBack())
		showNuggets();
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::showNuggets()
{
	if (getObject()->getDrawable() == nullptr)
		return;
	eachNuggetOf(m_upgrade, [this](const RA3SubObjectsUpgradeModuleData::Nugget &n) { show(n, TRUE); });
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (7128D0, E1: the upgrade it stands for, and whether it is done) Version Info:
	* 1: which of its Nuggets are on
	* 2: Red Alert 3's own steps: the upgrade it stands for, whether it is done */
void RA3SubObjectsUpgrade::xfer( Xfer *xfer )
{
	const XferVersion newest = RA3UpgradeMuxData::ownSteps() || xfer->getXferMode() == XFER_LOAD ? 2 : 1;
	XferVersion version = newest;
	xfer->xferVersion( &version, newest );
	BehaviorModule::xfer( xfer );
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedShort nuggets = static_cast<UnsignedShort>(m_nuggetActive.size());
	xfer->xferUnsignedShort(&nuggets);
	if (loading)
		m_nuggetActive.assign(nuggets, FALSE);
	for (std::vector<Bool>::reference slot : m_nuggetActive)
	{
		Bool on = slot;
		xfer->xferBool(&on);
		slot = on;
	}
	if (version >= 2)
	{
		xfer->xferAsciiString(&m_upgrade);
		xfer->xferBool(&m_executed);
		return;
	}
	if (!loading)
		return;
	m_executed = FALSE;	// (a file of before: the first Nugget that was on)
	const std::vector<RA3SubObjectsUpgradeModuleData::Nugget> &all = getRA3SubObjectsUpgradeModuleData()->m_nuggets;
	for (size_t i = 0; i < m_nuggetActive.size() && i < all.size() && !m_executed; ++i)
		if (m_nuggetActive[i])
		{
			m_upgrade = all[i].upgradeName;
			m_executed = TRUE;
		}
}

//-------------------------------------------------------------------------------------------------
void RA3SubObjectsUpgrade::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_UPGRADE_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3SubObjectsUpgradeOld.inl"
