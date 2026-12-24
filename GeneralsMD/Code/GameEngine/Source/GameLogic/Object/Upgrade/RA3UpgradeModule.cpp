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
// RA3UpgradeModule.cpp -- Standalone Red Alert 3 RA3UpgradeMuxData,
// RA3UpgradeMux, and abstract RA3UpgradeModule base implementation.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3UpgradeModule.h"

#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMuxData::performUpgradeFX(Object *obj) const
{
	if (m_fxListUpgrade)
		SageFXList::doFXObj(m_fxListUpgrade, obj);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMuxData::muxDataProcessUpgradeRemoval(Object *obj) const
{
	if (!m_removalUpgradeNames.empty() && TheRA3UpgradeCenter)
	{
		for (std::vector<AsciiString>::const_iterator it = m_removalUpgradeNames.begin();
		     it != m_removalUpgradeNames.end();
		     ++it)
		{
			const RA3UpgradeTemplate *theTemplate = TheRA3UpgradeCenter->findUpgrade(*it);
			if (!theTemplate)
			{
				DEBUG_CRASH(("An RA3 upgrade module references '%s', which is not an RA3UpgradeTemplate", it->str()));
				continue;
			}
			RA3ObjectExtension::removeUpgrade(obj, theTemplate);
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
void RA3UpgradeMuxData::getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const
{
	if (!m_activationUpgradeNames.empty() || !m_conflictingUpgradeNames.empty())
	{
		m_activationMask.clear();
		m_conflictingMask.clear();

		for (std::vector<AsciiString>::const_iterator it = m_activationUpgradeNames.begin();
		     it != m_activationUpgradeNames.end();
		     ++it)
		{
			const RA3UpgradeTemplate *theTemplate = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(*it) : nullptr;
			if (!theTemplate && TheRA3UpgradeCenter)
				theTemplate = TheRA3UpgradeCenter->createOrGet(it->str());
			if (!theTemplate)
				continue;
			m_activationMask.set(theTemplate->getUpgradeMask());
		}

		for (std::vector<AsciiString>::const_iterator it = m_conflictingUpgradeNames.begin();
		     it != m_conflictingUpgradeNames.end();
		     ++it)
		{
			const RA3UpgradeTemplate *theTemplate = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(*it) : nullptr;
			if (!theTemplate && TheRA3UpgradeCenter)
				theTemplate = TheRA3UpgradeCenter->createOrGet(it->str());
			if (!theTemplate)
				continue;
			m_conflictingMask.set(theTemplate->getUpgradeMask());
		}

		m_triggerUpgradeNames = m_activationUpgradeNames;
		m_activationUpgradeNames.clear();
		m_conflictingUpgradeNames.clear();
	}
	activation = m_activationMask;
	conflicting = m_conflictingMask;
}

//=================================================================================================
// RA3UpgradeMux
//=================================================================================================

RA3UpgradeMux::RA3UpgradeMux()
	: m_upgradeExecuted(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::forceRefreshUpgrade()
{
	if (m_upgradeExecuted)
		upgradeImplementation();
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::giveSelfUpgrade()
{
	performUpgradeFX();
	processUpgradeRemoval();
	upgradeImplementation();
	setUpgradeExecuted(TRUE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3UpgradeMux::attemptUpgrade(const RA3UpgradeMaskType &keyMask)
{
	if (testUpgradeConditions(keyMask))
	{
		giveSelfUpgrade();
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UpgradeMux::wouldUpgrade(const RA3UpgradeMaskType &keyMask) const
{
	RA3UpgradeMaskType activation, conflicting;
	getUpgradeActivationMasks(activation, conflicting);

	if (keyMask.testForNone(conflicting) && activation.any() && !m_upgradeExecuted)
	{
		if (requiresAllActivationUpgrades())
		{
			if (keyMask.testForAll(activation))
				return TRUE;
		}
		else
		{
			if (keyMask.testForAny(activation))
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UpgradeMux::testUpgradeConditions(const RA3UpgradeMaskType &keyMask) const
{
	RA3UpgradeMaskType activation, conflicting;
	getUpgradeActivationMasks(activation, conflicting);

	if (keyMask.testForNone(conflicting))
	{
		if (activation.any())
		{
			if (requiresAllActivationUpgrades())
			{
				if (keyMask.testForAll(activation))
					return TRUE;
			}
			else
			{
				if (keyMask.testForAny(activation))
					return TRUE;
			}
		}
		else
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UpgradeMux::resetUpgrade(const RA3UpgradeMaskType &keyMask)
{
	RA3UpgradeMaskType activation, conflicting;
	getUpgradeActivationMasks(activation, conflicting);
	if (keyMask.testForAny(activation) && m_upgradeExecuted)
	{
		m_upgradeExecuted = FALSE;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::upgradeMuxCRC(Xfer *xfer)
{
	xfer->xferBool(&m_upgradeExecuted);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::upgradeMuxXfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	xfer->xferBool(&m_upgradeExecuted);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::upgradeMuxLoadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
	RA3UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
	RA3UpgradeMux::upgradeMuxXfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
	RA3UpgradeMux::upgradeMuxLoadPostProcess();
}
