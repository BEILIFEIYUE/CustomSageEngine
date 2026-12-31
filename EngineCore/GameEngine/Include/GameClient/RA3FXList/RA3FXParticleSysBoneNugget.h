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
// RA3FXParticleSysBoneNugget.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleSysBoneNugget (AssetTypeFXList.xsd, TypeId = 0xBA0B1771,
// retail create = 0x00521450, doFX = nullsub 0x00637400, vtable = 0x00BEC9AC).
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3FXList/RA3FXNugget.h"

#include <string>

class RA3FXParticleSysBoneNugget : public RA3FXNugget
{
public:
	static constexpr uint32_t kTypeId = 0xBA0B1771u;

	uint32_t getTypeId() const override { return kTypeId; }
	void initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);
	void doFX(const RA3FXPlayContext &ctx) const override;

	const std::string &getBoneName() const { return m_boneName; }
	int getTriggerType() const { return m_triggerType; }
	int getHoldBetweenStateID() const { return m_holdBetweenStateId; }
	int getActionType() const { return m_actionType; }
	uint32_t getParticleTemplateId() const { return m_particleTemplateId; }
	const float *getOffset() const { return m_offset; }
	bool isRequireFrequentUpdate() const { return m_requireFrequentUpdate; }

protected:
	std::string m_boneName;
	int m_triggerType = 0;
	int m_holdBetweenStateId = 0;
	int m_actionType = 0;
	uint32_t m_particleTemplateId = 0;
	float m_offset[3] = {0.0f, 0.0f, 0.0f};
	bool m_requireFrequentUpdate = false;
};
