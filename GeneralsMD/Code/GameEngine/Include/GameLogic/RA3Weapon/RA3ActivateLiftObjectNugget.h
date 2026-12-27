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


// RA3ActivateLiftObjectNugget.h -- Red Alert 3's ActivateLiftObjectNugget (0xA514E7A2): the shooter's RA3LiftObjectUpdate takes hold of the target.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3ActivateLiftObjectNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "ActivateLiftObject"; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	/// (5B8550) nothing
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override {}
	
	UnsignedInt m_lifetime = 30;	///< Lifetime, logic frames
	Int m_linkId = 0;				///< (Uprising) LiftObjectLinkID: which of the shooter's modules; 0: its first

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
};
