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
// RA3FXParticleAlpha.h -- Standalone 1:1 Red Alert 3 / Uprising FXParticleAlpha
// subcomponent (AssetTypeFXParticleSystem.xsd, TypeId = 0x94D7BE9D, builder =
// 0x006B8280 / 0x006B85F0, vtable = 0x00C19160, sizeof = 152B).
// Preserves full RandomAlphaKeyframe ClientRandomVariable per-particle ranges.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleAlpha
{
public:
	struct Keyframe
	{
		float time = 0.0f;
		RA3FXParticleRandomValue alpha;
	};

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	const std::vector<Keyframe> &getKeyframes() const { return m_keyframes; }
	bool isEmpty() const { return m_keyframes.empty(); }
	bool hasRandomSpread() const { return m_hasRandomSpread; }

	/// Mean alpha at relativeAge in [0, 1] (used for GPU uniform 3-segment piecewise fit)
	float evaluateMeanAt(float relativeAge, float fallback = 1.0f) const;

	/// Per-particle randomized alpha at relativeAge using deterministic particle seed (retail 0x006B85F0)
	float evaluateForSeed(float relativeAge, float particleSeed, float fallback = 1.0f) const;

private:
	std::vector<Keyframe> m_keyframes;
	bool m_hasRandomSpread = false;
};
