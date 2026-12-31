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


// RA3TintObjectsNugget.h -- Red Alert 3's TintObjectsNugget (0xDA74D739; 0x469300 -> 0x714890 -> 0x6DCAE0 -> 0x52E280): a colour over what it
// reaches, for the eye only.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3TintObjectsNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "TintObjects"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_ACCEPTS; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override;
	/// (7DB1D0) only with a Radius
	virtual Bool takesPlace(const RA3WeaponHitContext &hit) const override { return m_radius > 0.0f && RA3WeaponEffectNugget::takesPlace(hit); }
	
	Real m_preColorSec = 2.0f;		///< PreColorTime
	Real m_postColorSec = 2.0f;		///< PostColorTime
	Real m_sustainedColorSec = 1.0f;	///< SustainedColorTime
	Real m_frequency = 1.0f;
	Real m_amplitude = 1.0f;
	RGBColor m_tintColor = {0.5f, 0.0f, 0.5f};

private:
	void tint(Object *victim) const;		///< 714890

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool countsAsAttack() const override { return FALSE; }
};
