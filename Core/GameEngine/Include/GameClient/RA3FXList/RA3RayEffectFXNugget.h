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
// RA3RayEffectFXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// RayEffectFXNugget (AssetTypeFXList.xsd, TypeId = 0x8E39BC26,
// retail create = 0x00520E20, runtime = 0x005295A0, vtable = 0x00BEC8C0).
// Resolves @Thing GameObject draw parameters (color, width, texture, lifetime).
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3FXList/RA3FXNugget.h"

class RA3RayEffectFXNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0x8E39BC26u;

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);
	void doFX(const RA3FXPlayContext &ctx) const override;

protected:
	float m_primaryOffset[3] = {0.0f, 0.0f, 0.0f};
	float m_secondaryOffset[3] = {0.0f, 0.0f, 0.0f};
	float m_color[4] = {1.0f, 0.6f, 0.3f, 1.0f};
	float m_width = 4.0f;
	double m_durationSec = 0.35;
	const Sage::Asset *m_texture = nullptr;
};
