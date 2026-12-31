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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleAlpha.h"

void RA3FXParticleAlpha::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_keyframes.clear();
	m_hasRandomSpread = false;
	if (!offset || offset + 8 > a.size)
		return;

	// FXParticleAlpha (0x006B85F0): Alpha {count @0, pointer @4} of RandomAlphaKeyframe
	// (20 bytes: type @0, low @4, high @8, relativeAge @12, frame @16).
	// SAGE zero-initializes 8 slots (Frame 1..8 -> index 0..7) so an omitted Frame="1" starts at {time 0, alpha 0}.
	const uint32_t n = RA3FXBinary::u32(a, offset);
	const uint32_t arr = RA3FXBinary::follow(a, offset + 4);
	Keyframe slots[8] = {};
	bool used[8] = {};
	bool anySlot = false;

	for (uint32_t i = 0; arr && i < n && i < 16; ++i)
	{
		const uint32_t k = arr + i * 20;
		const uint32_t frame = RA3FXBinary::u32(a, k + 16);
		if (frame >= 1 && frame <= 8)
		{
			Keyframe &dst = slots[frame - 1];
			dst.alpha.type = (int)RA3FXBinary::u32(a, k);
			dst.alpha.low = std::max(0.0f, RA3FXBinary::f32(a, k + 4));
			dst.alpha.high = std::max(0.0f, RA3FXBinary::f32(a, k + 8));
			dst.time = std::max(0.0f, RA3FXBinary::f32(a, k + 12));
			used[frame - 1] = true;
			anySlot = true;
		}
	}

	if (anySlot)
	{
		m_keyframes.push_back(slots[0]);
		for (int i = 1; i < 8; ++i)
		{
			if (!used[i])
				continue;
			if (m_keyframes.back().time >= 1.0f - 1e-5f || slots[i].time + 1e-5f < m_keyframes.back().time)
				break;
			m_keyframes.push_back(slots[i]);
		}
		for (const Keyframe &kf : m_keyframes)
		{
			if (kf.alpha.type != RA3_FXDIST_CONSTANT && fabsf(kf.alpha.high - kf.alpha.low) > 1e-5f)
			{
				m_hasRandomSpread = true;
				break;
			}
		}
	}
}

float RA3FXParticleAlpha::evaluateMeanAt(float relativeAge, float fallback) const
{
	if (m_keyframes.empty())
		return fallback;
	if (relativeAge <= m_keyframes.front().time)
		return std::max(0.0f, m_keyframes.front().alpha.mean());
	for (size_t i = 1; i < m_keyframes.size(); ++i)
	{
		if (relativeAge <= m_keyframes[i].time)
		{
			const float v0 = std::max(0.0f, m_keyframes[i - 1].alpha.mean());
			const float v1 = std::max(0.0f, m_keyframes[i].alpha.mean());
			const float span = m_keyframes[i].time - m_keyframes[i - 1].time;
			const float u = span > 1e-6f ? (relativeAge - m_keyframes[i - 1].time) / span : 1.0f;
			return v0 + (v1 - v0) * u;
		}
	}
	return std::max(0.0f, m_keyframes.back().alpha.mean());
}

float RA3FXParticleAlpha::evaluateForSeed(float relativeAge, float particleSeed, float fallback) const
{
	if (m_keyframes.empty())
		return fallback;

	auto sampleKey = [particleSeed](const Keyframe &kf, size_t idx) -> float {
		if (kf.alpha.type == RA3_FXDIST_CONSTANT || fabsf(kf.alpha.high - kf.alpha.low) < 1e-6f)
			return std::max(0.0f, kf.alpha.low);
		uint32_t rng = (uint32_t)(particleSeed * 268435456.0f) * 2654435761u + (uint32_t)idx * 131u + 53u;
		return std::max(0.0f, kf.alpha.sampleWithSeed(rng));
	};

	if (relativeAge <= m_keyframes.front().time)
		return sampleKey(m_keyframes.front(), 0);
	for (size_t i = 1; i < m_keyframes.size(); ++i)
	{
		if (relativeAge <= m_keyframes[i].time)
		{
			const float v0 = sampleKey(m_keyframes[i - 1], i - 1);
			const float v1 = sampleKey(m_keyframes[i], i);
			const float span = m_keyframes[i].time - m_keyframes[i - 1].time;
			const float u = span > 1e-6f ? (relativeAge - m_keyframes[i - 1].time) / span : 1.0f;
			return v0 + (v1 - v0) * u;
		}
	}
	return sampleKey(m_keyframes.back(), m_keyframes.size() - 1);
}
