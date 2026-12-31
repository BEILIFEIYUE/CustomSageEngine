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
// CC3TemporarilyDefectUpdate.h -- Command & Conquer 3 / Kane's Wrath derived
// TemporarilyDefectUpdate module (KW 1.02 IDA: ModuleHandler 0x006A3765,
// ctor 0x00607ED6, xfer 0x00607F39, update 0x0069F65F, temporarilyDefect 0x0069A300,
// isDefectionOver 0x0062CCE5, changeHandsOrDefect 0x0069B3FF,
// stopTemporarilyDefecting 0x0069F363, HordeContain::onContainDefected 0x0069BA7C).
// Gated by CSE_LOGIC_ENV("CSE_CC3_TEMP_DEFECT_OLD").
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3TemporarilyDefectUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3TemporarilyDefectUpdate : public RA3TemporarilyDefectUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TemporarilyDefectUpdate, "CC3TemporarilyDefectUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3TemporarilyDefectUpdate )

public:
	CC3TemporarilyDefectUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Bool cc3TempDefectOn();

protected:
	virtual Bool tempDefectEnabled() const override;
	/// (KW 0x0069A33F) Uses sourceObj->getTeam() ([edi+348h]) directly.
	virtual Team *resolveDefectorTeam( Object *sourceObj ) const override;
	/// (KW 0x0069B4D9) Uses caster->getTeam() ([edi+348h]) directly.
	virtual Team *resolvePermanentTeam( Object *caster ) const override;
	/// (KW 0x0069B5FD..0x0069B617) Falls back to original creation player's default team if named team is gone.
	virtual Team *resolveFallbackOriginalTeam( Object *obj ) const override;
	/// (KW 0x0069B4FE..0x0069B518 -> 0x0069BA7C) Propagates ONLY when target is KINDOF_HORDE (CC3HordeContain).
	virtual void propagateDefectionToContained( Object *target, Object *caster ) const override;
	/// (KW 0x0069B408..0x0069B43C) Skips AI machine swap on HORDE_MEMBER (status 38), cancels ability and idles others.
	virtual void onDefectionEnteredAI( Object *target, Bool permanentlyConvert ) const override;
	/// (KW 0x0069F3D6..0x0069F40A) Restores/idles AI on defection end (and stops CustomSageEngine squad member attacks).
	virtual void onDefectionStoppedAI( Object *obj ) const override;
};
