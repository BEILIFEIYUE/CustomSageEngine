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
// RA3UpgradeModule.cpp -- Red Alert 3 RA3UpgradeMuxData and abstract
// RA3UpgradeModule base implementation.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3UpgradeModule.h"

#include "Common/Xfer.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMuxData::performUpgradeFX(Object *obj) const
{
	if (m_fxListUpgrade)
		FXList::doFXObj(m_fxListUpgrade, obj);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMuxData::muxDataProcessUpgradeRemoval(Object *obj) const
{
	if (!m_removalUpgradeNames.empty())
	{
		for (std::vector<AsciiString>::const_iterator it = m_removalUpgradeNames.begin();
		     it != m_removalUpgradeNames.end();
		     ++it)
		{
			const UpgradeTemplate *theTemplate = TheUpgradeCenter->findUpgrade(*it);
			if (!theTemplate)
			{
				DEBUG_CRASH(("An RA3 upgrade module references '%s', which is not an Upgrade", it->str()));
				throw INI_INVALID_DATA;
			}
			obj->removeUpgrade(theTemplate);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3UpgradeMuxData::isTriggeredBy(const std::string &upgrade) const
{
	for (std::vector<AsciiString>::const_iterator it = m_triggerUpgradeNames.begin();
	     it != m_triggerUpgradeNames.end();
	     ++it)
	{
		if (_stricmp(it->str(), upgrade.c_str()) == 0)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMuxData::getUpgradeActivationMasks(UpgradeMaskType &activation, UpgradeMaskType &conflicting) const
{
	if (!m_activationUpgradeNames.empty() || !m_conflictingUpgradeNames.empty())
	{
		m_activationMask.clear();
		m_conflictingMask.clear();

		for (std::vector<AsciiString>::const_iterator it = m_activationUpgradeNames.begin();
		     it != m_activationUpgradeNames.end();
		     ++it)
		{
			const UpgradeTemplate *theTemplate = TheUpgradeCenter->findUpgrade(*it);
			if (!theTemplate)
			{
				DEBUG_CRASH(("An RA3 upgrade module references '%s', which is not an Upgrade", it->str()));
				throw INI_INVALID_DATA;
			}
			m_activationMask.set(theTemplate->getUpgradeMask());
		}

		for (std::vector<AsciiString>::const_iterator it = m_conflictingUpgradeNames.begin();
		     it != m_conflictingUpgradeNames.end();
		     ++it)
		{
			const UpgradeTemplate *theTemplate = TheUpgradeCenter->findUpgrade(*it);
			if (!theTemplate)
			{
				DEBUG_CRASH(("An RA3 upgrade module references '%s', which is not an Upgrade", it->str()));
				throw INI_INVALID_DATA;
			}
			m_conflictingMask.set(theTemplate->getUpgradeMask());
		}

		m_triggerUpgradeNames = m_activationUpgradeNames;
		m_activationUpgradeNames.clear();
		m_conflictingUpgradeNames.clear();
	}
	activation = m_activationMask;
	conflicting = m_conflictingMask;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
	UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
	UpgradeMux::upgradeMuxXfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
	UpgradeMux::upgradeMuxLoadPostProcess();
}
