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


// RA3ParalyzeNugget.h -- Red Alert 3's ParalyzeNugget (0x0A19EADB, 0x7CFA60): disabled for a while (or no longer).

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class SageFXList;

class RA3ParalyzeNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "Paralyze"; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override;
	
	static const Int kTypeTemporarilyBusy = -2;
	Real m_arc = 360.0f;				///< EffectArc, degrees
	UnsignedInt m_duration = 0;		///< DurationSeconds, logic frames
	Int m_durationFrames = -1;			///< (NUGGET_FRAMES) the original's, trunc(15 x s); -1 none
	Int m_type = -1;					///< ParalyzeType: a DisabledType (EMP, PARALYZED, UNMANNED, HELD), kTypeTemporarilyBusy, or -1 none
	Int m_remove = -1;				///< RemoveParalyzeType: the one it ends instead
	const SageFXList *m_fx = nullptr;	///< ParalyzeFX: on each one it paralyses
	Bool m_onlyAffectOwner = FALSE;	///< (Uprising) OnlyAffectOwnerWhenTriggered

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const override;

private:
	void paralyze(const RA3WeaponHitContext &hit, Object *victim) const;	///< 7D78E0, 7CFA60
	UnsignedInt duration() const;
};
