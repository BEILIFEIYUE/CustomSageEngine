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


// RA3ActivateLaserNugget.h -- Red Alert 3's ActivateLaserNugget (0xE96034A2): the shooter's beam of that id, to the target.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class SageFXList;

class RA3ActivateLaserNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "ActivateLaser"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual void onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *victim, const Coord3D *targetPos, const WeaponBonus &bonus) const override;
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	
	Int m_laserId = 0;						///< LaserId
	UnsignedInt m_lifetime = 0;				///< Lifetime, logic frames
	Real m_seconds = 0.0f;					///< Lifetime as the data has it
	Real m_overShoot = 0.0f;					///< OverShootDistance
	Bool m_onlyIfInactive = FALSE;			///< (Uprising) OnlyIfInactive
	const SageFXList *m_hitGroundFX = nullptr;	///< HitGroundFX

	/// (7CF5E0) how long the beam is drawn
	UnsignedInt beamFrames(const Object *shooter) const;

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
};
