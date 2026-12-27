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


// RA3GrapplingHookNugget.h -- Red Alert 3's GrapplingHookNugget (0x4127F7E0): its damage, then the shooter's RA3GrapplingHookUpdate hooks the
// target (the Apocalypse's harpoon).

#pragma once

#include "GameLogic/RA3Weapon/RA3DamageNugget.h"

class RA3GrapplingHookNugget : public RA3DamageNugget
{
public:
	virtual const char *getTypeName() const override { return "GrapplingHook"; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	/// (7BEE40) its damage alone
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override { RA3DamageNugget::executeOnImpact(hit); }

protected:
	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const override;
};
