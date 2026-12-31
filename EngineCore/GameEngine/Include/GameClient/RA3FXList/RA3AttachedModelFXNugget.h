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
// RA3AttachedModelFXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// AttachedModelFXNugget (AssetTypeFXList.xsd, TypeId = 0x86E8845F,
// retail create = 0x00521100, runtime = 0x005297A0, vtable = 0x00BEC910).
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3FXList/RA3FXNugget.h"

class RA3AttachedModelFXNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0x86E8845Fu;

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);
	void doFX(const RA3FXPlayContext &ctx) const override;

protected:
	uint32_t m_modelId = 0;
	float m_expireSec = 8.0f;
	bool m_randomlyRotate = false;
};
