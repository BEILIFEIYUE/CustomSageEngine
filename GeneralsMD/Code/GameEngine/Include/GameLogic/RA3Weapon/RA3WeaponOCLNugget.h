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


// RA3WeaponOCLNugget.h -- Red Alert 3's WeaponOCLNugget (0xC6067C3F): an ObjectCreationList where the shot lands, or at the shooter.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class ObjectCreationList;
class RA3ObjectCreationList;

class RA3WeaponOCLNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "WeaponOCL"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_ACCEPTS; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	
	AsciiString m_oclName;				///< WeaponOCL
	Bool m_atTarget = FALSE;				///< where the shot lands (the target's middle), not at the shooter (CREATE_AT_TARGET)
	Bool m_attackVictim = FALSE;			///< what it makes attacks the shot's victim (ISSUE_ATTACK_AFTER_CREATION)
	Bool m_returnToSource = FALSE;		///< then comes back to the shooter and goes in (RETURN_TO_SOURCE: the carrier's drones)
	Bool m_primaryIsVictim = FALSE;		///< TargetAsPrimaryObject: the objects are the victim's player's, made at it
	Bool m_attachToPrimary = FALSE;		///< what it makes attaches to the primary object (ATTACH_TO_SOURCE)
	Bool m_ownedBySecondary = FALSE;		///< ... and is the shooter's (OWNED_BY_SECONDARY_OBJECT)
	Bool m_reflectToSource = FALSE;		///< (Uprising) CREATE_AT_SOURCE_IF_TARGET_REFLECTS

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

private:
	mutable const RA3ObjectCreationList *m_ra3Ocl = nullptr;
	mutable const ObjectCreationList *m_ocl = nullptr;
};
