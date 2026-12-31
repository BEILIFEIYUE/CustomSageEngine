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


// RA3ReportWeaponFiredStatNugget.h -- Red Alert 3's ReportWeaponFiredStatNugget (0x63D90F36, vtable 0xC2DDB8): a statistic of the weapon fired
// (SovietVacuumBomb, ParticleCannonWeapon). It has no data of its own.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3ReportWeaponFiredStatNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "ReportWeaponFiredStat"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual void onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *victim, const Coord3D *targetPos, const WeaponBonus &bonus) const override;
	
	/// how many shots of it this game counted for that player (a statistic: no part of the game's state)
	static Int firedCount(Int playerIndex);
};
