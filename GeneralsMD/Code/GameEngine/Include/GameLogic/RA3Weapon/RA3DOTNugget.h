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


// RA3DOTNugget.h -- Red Alert 3's DOTNugget (0xEFBB5226): damage over time on what it hits (RA3DOTManager; the Irradiate Target protocol).

#pragma once

#include "GameLogic/RA3Weapon/RA3DamageNugget.h"

class RA3DOTNugget : public RA3DamageNugget
{
public:
	virtual const char *getTypeName() const override { return "DOT"; }
	virtual Bool fixesVictims() const override { return FALSE; }
	virtual Bool recordsWhole() const override { return FALSE; }

	UnsignedInt m_interval = 1;	///< DamageInterval, logic frames
	UnsignedInt m_duration = 0;	///< DamageDuration, logic frames; 0: until healed or dead
	Int m_intervalFrames = -1;		///< (NUGGET_FRAMES) the original's frames, trunc(15 x s); -1 none
	Int m_durationFrames = -1;
	Bool m_removeIfHealed = FALSE;

protected:
	virtual void beforeDealt(Object *victim, Real amount, ObjectID creditID) const override;
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
};
