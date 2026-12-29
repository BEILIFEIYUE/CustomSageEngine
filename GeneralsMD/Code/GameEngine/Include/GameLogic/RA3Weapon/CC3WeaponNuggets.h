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

// ---------------------------------------------------------------------------
// CC3WeaponNuggets.h -- Command & Conquer 3 1.9 WeaponEffectNugget subclasses:
//   - CC3ContainedObjectAttackNugget (0x24575E0B, 0x625B09 -> 0x625AA0)
//   - CC3ScatterProjectileNugget (0xF64222BE, 0x64ECC9 -> 0x6475D7)
//   - CC3InformationWarfareNugget (0x3A4D3175, 0x603AD8 -> 0x4C0493)
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

//-------------------------------------------------------------------------------------------------
class CC3ContainedObjectAttackNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "ContainedObjectAttack"; }
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
};

//-------------------------------------------------------------------------------------------------
class CC3ScatterProjectileNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "ScatterProjectile"; }
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

private:
	void scatterVictim(Object *victim) const;

	Real m_scatterMin = 0.0f;
	Real m_scatterMax = 0.0f;
};

//-------------------------------------------------------------------------------------------------
class CC3InformationWarfareNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "InformationWarfare"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool countsAsAttack() const override { return FALSE; }

private:
	UnsignedInt m_infoWarMask = 0;
	Real m_radarJamRadius = 0.0f;
	Real m_radarJamDurationSeconds = 0.0f;
};
