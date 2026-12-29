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
// RA3EvaEventFXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// EvaEventFXNugget (AssetTypeFXList.xsd, TypeId = 0x907FB364,
// retail create = 0x00523B50, runtime = 0x0053D790, vtable = 0x00BEC8AC).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameClient/RA3FXList/RA3FXNugget.h"

class RA3EvaEventFXNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0x907FB364u;

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);
	void doFX(const RA3FXPlayContext &ctx) const override;

protected:
	AsciiString m_evaOwner;
	AsciiString m_evaAlly;
	AsciiString m_evaEnemy;
};
