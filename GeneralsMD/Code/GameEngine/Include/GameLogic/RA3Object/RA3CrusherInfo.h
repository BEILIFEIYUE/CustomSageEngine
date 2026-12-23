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

// FILE: RA3CrusherInfo.h //////////////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 object crushes and how it is crushed (XSD CrusherInfo and SquishCollide)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>
#include "Common/AsciiString.h"

class INI;
class ThingTemplate;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
/** RA3GameObjectTemplate::applyToEngine gives the levels to the ThingTemplate */
//-------------------------------------------------------------------------------------------------
class RA3CrusherInfo
{
	friend class SageBinaryBinder;
	friend class RA3GameObjectTemplate;

public:

	/// other levels while the object is in all of some model conditions (ExtraCrushLevels: the King Oni charging)
	struct ExtraLevels
	{
		UnsignedByte crusher;
		UnsignedByte crushable;
		std::vector<Int> conditions;    ///< model condition bits
		AsciiString filter;             ///< Uprising's ObjectFilter, as INI tokens (empty: any)
	};
	/// (Uprising, 0x006D7F40 / 0x006D7FB0) the kill delay and slowing for the objects of a filter
	struct ExtraKillDelay
	{
		Int delayMs;
		Real deceleratePct;
		AsciiString filter;
	};

	static const RA3CrusherInfo &of(const ThingTemplate *tt);

	/// it crushes what has a crushable level under its crusher level
	UnsignedByte getCrusherLevel() const { return m_crusherLevel; }
	UnsignedByte getCrushableLevel() const { return m_crushableLevel; }
	const std::vector<ExtraLevels> &getExtraLevels() const { return m_extraLevels; }
	const std::vector<ExtraKillDelay> &getExtraKillDelays() const { return m_extraKillDelays; }
	/// SquishCollide's CrushKillDelay in ms (-1: no SquishCollide), UseDirectionCheck, UseVehicleStyleCrush
	Int getKillDelayMs() const { return m_killDelayMs; }
	Bool getUseDirectionCheck() const { return m_useDirectionCheck; }
	Bool getVehicleStyleCrush() const { return m_vehicleStyleCrush; }
	/// the crush ally rule: SquishCollide's AllowAllyCrush (+18; walls); CrusherInfo's CrushAllies (template +784),
	/// CrushWhileStationary (+785), MinCrushVelocityPercent (+744, a fraction; the XSD's default 1 %). 7EC920 copies
	/// CrusherInfo +0x21 / +0x22 to the template's +784 / +785 as it loads (machine code 7ED478 / 7ED488)
	Bool getAllowAllyCrush() const { return m_allowAllyCrush; }
	Bool getCrushAllies() const { return m_crushAllies; }
	Bool getCrushWhileStationary() const { return m_crushWhileStationary; }
	Real getMinCrushVelocity() const { return m_minCrushVelocity; }
	/// CrushWeapon (nullptr: none)
	const WeaponTemplate *getCrushWeapon() const { return m_crushWeapon; }
	Bool getCannotCrushTarget() const { return m_cannotCrushTarget; }
	Bool getCrushAircraftWhileStationary() const { return m_crushAircraftWhileStationary; }
	Bool getShouldSquishOnCollide() const { return m_shouldSquishOnCollide; }
	Bool getDecelerateForAllCollides() const { return m_decelerateForAllCollides; }

private:

	void parseExtraLevels(INI *ini);		///< "<crusher> <crushable> <model condition>... [| <filter>...]"
	void parseExtraKillDelay(INI *ini);		///< "<delay in ms> <decelerate> | <filter>..."

	UnsignedByte m_crusherLevel = 0;
	UnsignedByte m_crushableLevel = 127;	///< (0x00716690) an object with no CrusherInfo is never crushed
	std::vector<ExtraLevels> m_extraLevels;
	std::vector<ExtraKillDelay> m_extraKillDelays;
	const WeaponTemplate *m_crushWeapon = nullptr;
	Int m_killDelayMs = -1;
	Real m_minCrushVelocity = 0.01f;
	Bool m_useDirectionCheck = TRUE;
	Bool m_vehicleStyleCrush = FALSE;
	Bool m_allowAllyCrush = FALSE;
	Bool m_crushAllies = FALSE;
	Bool m_crushWhileStationary = FALSE;
	Bool m_cannotCrushTarget = FALSE;
	Bool m_crushAircraftWhileStationary = FALSE;
	Bool m_shouldSquishOnCollide = FALSE;
	Bool m_decelerateForAllCollides = FALSE;
};
