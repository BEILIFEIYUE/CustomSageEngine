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
// RA3FXParticleDrawStreak.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawStreak module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0xE30B2280, retail builder = 0x006B6F30, sizeof = 4B).
// IMPORTANT: FXParticleDrawStreak has NO extra fields beyond the 4-byte
// polymorphic TypeId (must NOT read Trail's +4..+20 fields out-of-bounds).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawStreak : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0xE30B2280u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_STREAK; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	void drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
	               const RA3Render::View &view, const RA3Render::Mat &viewMat,
	               const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
	               float clockFrame, unsigned long long softDepth) const override;
};
