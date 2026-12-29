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
// RA3ParticleSystemFXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// ParticleSystemFXNugget (AssetTypeFXList.xsd, TypeId = 0x2CCC1572,
// retail create = 0x00521200, vtable = 0x00BEC998).
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3FXList/RA3FXNugget.h"

#include <string>

class RA3ParticleSystemFXNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0x2CCC1572u;

	struct RandVar
	{
		int type = 0;
		float low = 0.0f;
		float high = 0.0f;
	};

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);

	bool passesFilter(const RA3FXPlayContext &ctx) const override;
	bool asksLandItself() const override;
	void doFX(const RA3FXPlayContext &ctx) const override;

protected:
	void doFXOld(const RA3FXPlayContext &ctx) const;	///< GGC_RA3_FX_PLACE_OLD=1
	uint32_t m_particleTemplateId = 0;
	int m_count = 1;
	std::string m_createBone;
	std::string m_targetBone;
	float m_targetCoeff = 1.0f;
	float m_systemLifeFrames = 0.0f;
	float m_rotAngles[3] = {0.0f, 0.0f, 0.0f};
	float m_offset[3] = {0.0f, 0.0f, 0.0f};
	bool m_hasTargetOffset = false;
	float m_targetOffset[3] = {0.0f, 0.0f, 0.0f};
	RandVar m_radius;
	RandVar m_height;
	RandVar m_delay;
	bool m_orientToObject = false;
	bool m_ricochet = false;
	bool m_createAtGroundHeight = false;
	bool m_useTarget = false;
	bool m_setTargetMatrix = false;
	bool m_onlyIfOnWater = false;
};
