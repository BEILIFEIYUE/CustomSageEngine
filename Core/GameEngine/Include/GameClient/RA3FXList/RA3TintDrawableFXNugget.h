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
// RA3TintDrawableFXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// TintDrawableFXNugget (AssetTypeFXList.xsd, TypeId = 0x7D926E58,
// retail create = 0x00521650, runtime = 0x00529CD0, vtable = 0x00BEC9FC).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "GameClient/RA3FXList/RA3FXNugget.h"

class RA3TintDrawableFXNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0x7D926E58u;

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);
	void doFX(const RA3FXPlayContext &ctx) const override;

protected:
	float m_preColorTimeSec = 2.0f;
	float m_postColorTimeSec = 2.0f;
	float m_sustainedColorTimeSec = 1.0f;
	float m_frequency = 1.0f;
	float m_amplitude = 1.0f;
	RGBColor m_color = {0.0f, 0.0f, 0.0f};
};
