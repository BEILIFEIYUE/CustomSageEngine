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


// RA3DamageContainedNugget.h -- Red Alert 3's DamageContainedNugget (0x929B5398): damages at most MaxUnitsToDamage of those inside what it hits
// (the molotov in a garrison).

#pragma once

#include "GameLogic/RA3Weapon/RA3DamageNugget.h"

class RA3DamageContainedNugget : public RA3DamageNugget
{
public:
	virtual const char *getTypeName() const override { return "DamageContained"; }
	virtual Bool fixesVictims() const override { return TRUE; }
	virtual Bool recordsWhole() const override { return FALSE; }
	virtual Real estimateOnTemplate(const RA3ArmorTemplate *, const ThingTemplate *) const override { return 0.0f; }	///< (6DC290)
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override;
	
	Int m_maxUnits = 100;				///< MaxUnitsToDamage
	RA3ObjectFilter m_damageObjectFilter;	///< DamageObjectFilter: which of those inside

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const override;

private:
	static Bool blastOn();
	Bool takesRider(const Object *rider, const Object *source) const;
	void hurtInside(const RA3WeaponHitContext &hit, Object *container, Object *source, ObjectID creditID) const;
	void hurtRider(const RA3WeaponHitContext &hit, Object *container, Object *rider, Object *source, ObjectID creditID) const;
	// as before GGC_RA3_CONTAINED_BLAST_OLD
	Bool legalAgainstOld(const Object *source, const Object *victim) const;
	void executeOnImpactOld(const RA3WeaponHitContext &hit) const;
};
