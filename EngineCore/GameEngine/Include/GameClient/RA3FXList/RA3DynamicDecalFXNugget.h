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
// RA3DynamicDecalFXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// DynamicDecalFXNugget (AssetTypeFXList.xsd, TypeId = 0x33A6DCEE,
// retail create = 0x005214E0, vtable = 0x00BEC9D4).
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3FXList/RA3FXNugget.h"

#include <string>

class RA3DynamicDecalFXNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0x33A6DCEEu;

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);
	void doFX(const RA3FXPlayContext &ctx) const override;

protected:
	std::string m_texture;
	bool m_additive = false;
	bool m_orientToObject = true;
	bool m_allowOnObjects = true;
	float m_size = 10.0f;
	float m_opacityStart = 0.0f;
	float m_opacityPeak = 1.0f;
	float m_opacityEnd = 0.0f;
	float m_fadeOne = 0.0f;
	float m_fadeTwo = 0.0f;
	float m_peakTime = 0.0f;
	float m_delay = 0.0f;
	float m_lifetime = 1.0f;
	float m_color[3] = {1.0f, 1.0f, 1.0f};
	float m_offset[2] = {0.0f, 0.0f};
};
