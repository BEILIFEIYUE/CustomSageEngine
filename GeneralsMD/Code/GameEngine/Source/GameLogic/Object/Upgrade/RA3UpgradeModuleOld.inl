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

// RA3UpgradeModuleOld.inl -- RA3UpgradeModule before its steps were Red Alert 3's own (CSE_RA3_UPGRADE_STEPS_OLD=1), and Command & Conquer 3's
// and Kane's Wrath's. Part of RA3UpgradeModule.cpp; to go with the switch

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
