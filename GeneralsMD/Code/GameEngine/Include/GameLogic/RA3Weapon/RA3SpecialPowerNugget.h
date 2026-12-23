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


// RA3SpecialPowerNugget.h -- Red Alert 3's SpecialPowerNugget (0x5BE957A9; 0x726AB0 / 0x726AF0 -> 0x7176C0): the shooter uses its power at what
// it hits.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class SpecialPowerTemplate;
class RA3SpecialPowerTemplate;

class RA3SpecialPowerNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "SpecialPower"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return m_nuggetPower ? SAY_NEUTRAL : byFilter(m_powerFilter, victim, source); }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	
	AsciiString m_powerName;		///< SpecialPowerTemplate
	RA3ObjectFilter m_powerFilter;	///< the power's targets (its template's ObjectFilter)
	Bool m_nuggetPower = FALSE;	///< the shooter's own power, used as the nugget says (its module's checks alone)

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

private:
	mutable const SpecialPowerTemplate *m_power = nullptr;
	mutable const RA3SpecialPowerTemplate *m_ra3Power = nullptr;
	mutable Bool m_looked = FALSE;
};
