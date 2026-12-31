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


// RA3FireOnObjectsNugget.h -- Red Alert 3's FireOnObjectsNugget (0x7814DAF0): another weapon fired at each object around (the player powers
// that do something to every unit in an area: Emperor's Rage, Point Defense Drones, Production Kickbacks).

#pragma once

#include "GameLogic/RA3Weapon/RA3DamageNugget.h"

class RA3FireOnObjectsNugget : public RA3DamageNugget
{
public:
	virtual const char *getTypeName() const override { return "FireOnObjects"; }
	virtual Bool fixesVictims() const override { return FALSE; }
	virtual Bool recordsWhole() const override { return FALSE; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int depth) const override { return byFilter(m_filter, victim, source); }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override;
	
	RA3ObjectFilter m_filter;			///< Filter: whom it fires at
	AsciiString m_weaponName;			///< Weapon
	Bool m_aliveOnly = TRUE;			///< VictimMustBeAlive
	Bool m_fireOnVictimObject = TRUE;	///< FireOnVictimObject (0x7ADB90, E1)

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

private:
	mutable const RA3WeaponTemplate *m_weapon = nullptr;
};
