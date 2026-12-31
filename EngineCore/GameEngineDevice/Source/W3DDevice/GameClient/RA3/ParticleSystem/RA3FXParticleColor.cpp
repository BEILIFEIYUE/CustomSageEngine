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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleColor.h"

#include <array>

RA3FXParticleColor::RA3FXParticleColor()
{
	m_colorScale.low = 1.0f;
	m_colorScale.high = 1.0f;
}

void RA3FXParticleColor::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_keyframes.clear();
	m_colorScale.type = RA3_FXDIST_CONSTANT;
	m_colorScale.low = 1.0f;
	m_colorScale.high = 1.0f;
	m_useHouseColor = false;
	m_houseSaturation = 1.0f;

	if (!offset || offset + 25 > a.size)
		return;

	// FXParticleColor (0x006B8760): HouseColorSaturation (+0), Color {count @4, pointer @8} of RGBColorKeyframe (20 bytes),
	// ColorScale (+12), UseHouseColor (+24).
	m_houseSaturation = RA3FXBinary::f32(a, offset);
	m_useHouseColor = (RA3FXBinary::u32(a, offset + 24) & 0xFFu) != 0;

	const uint32_t n = RA3FXBinary::u32(a, offset + 4);
	const uint32_t arr = RA3FXBinary::follow(a, offset + 8);
	Keyframe slots[8] = {};
	bool used[8] = {};
	bool anySlot = false;

	for (uint32_t i = 0; arr && i < n && i < 16; ++i)
	{
		const uint32_t k = arr + i * 20;
		const uint32_t frame = RA3FXBinary::u32(a, k + 4);
		if (frame >= 1 && frame <= 8)
		{
			Keyframe &dst = slots[frame - 1];
			dst.time = std::max(0.0f, RA3FXBinary::f32(a, k));
			dst.rgb[0] = std::max(0.0f, RA3FXBinary::f32(a, k + 8));
			dst.rgb[1] = std::max(0.0f, RA3FXBinary::f32(a, k + 12));
			dst.rgb[2] = std::max(0.0f, RA3FXBinary::f32(a, k + 16));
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
	}

	const RA3FXParticleRandomValue scale = RA3FXBinary::randomAt(a, offset + 12);
	if (scale.low != 0.0f || scale.high != 0.0f)
		m_colorScale = scale;
}

void RA3FXParticleColor::evaluateRgbAt(float relativeAge, float outRgb[3], float fallback) const
{
	if (m_keyframes.empty())
	{
		outRgb[0] = outRgb[1] = outRgb[2] = fallback;
		return;
	}
	if (relativeAge <= m_keyframes.front().time)
	{
		for (int c = 0; c < 3; ++c)
			outRgb[c] = m_keyframes.front().rgb[c];
		return;
	}
	for (size_t i = 1; i < m_keyframes.size(); ++i)
	{
		if (relativeAge <= m_keyframes[i].time)
		{
			const float span = m_keyframes[i].time - m_keyframes[i - 1].time;
			const float u = span > 1e-6f ? (relativeAge - m_keyframes[i - 1].time) / span : 1.0f;
			for (int c = 0; c < 3; ++c)
				outRgb[c] = m_keyframes[i - 1].rgb[c] + (m_keyframes[i].rgb[c] - m_keyframes[i - 1].rgb[c]) * u;
			return;
		}
	}
	for (int c = 0; c < 3; ++c)
		outRgb[c] = m_keyframes.back().rgb[c];
}

void RA3FXParticleColor::compileGpuSegments(const RA3FXParticleAlpha &alpha,
                                            float outColorFunctions[6][4],
                                            float outTimeKeys[4]) const
{
	std::vector<float> allTimes;
	for (const Keyframe &k : m_keyframes)
		allTimes.push_back(k.time);
	for (const RA3FXParticleAlpha::Keyframe &k : alpha.getKeyframes())
		allTimes.push_back(k.time);

	std::sort(allTimes.begin(), allTimes.end());
	allTimes.erase(std::unique(allTimes.begin(), allTimes.end(),
	                           [](float x, float y) { return fabsf(x - y) < 1e-4f; }),
	               allTimes.end());
	if (allTimes.empty())
		allTimes.push_back(0.0f);

	auto evalRgba = [&](float time, float out[4]) {
		evaluateRgbAt(time, out, 1.0f);
		out[3] = alpha.evaluateMeanAt(time, 1.0f);
	};

	std::vector<float> times = allTimes;
	if (times.size() > 4)
	{
		const size_t m = allTimes.size();
		std::vector<std::array<float, 4>> exact(m);
		for (size_t k = 0; k < m; ++k)
			evalRgba(allTimes[k], exact[k].data());
		size_t bestI = 1, bestJ = m - 2;
		float bestErr = 1e30f;
		for (size_t i = 1; i + 1 < m - 1; ++i)
		{
			for (size_t j = i + 1; j < m - 1; ++j)
			{
				const float cand[4] = {allTimes[0], allTimes[i], allTimes[j], allTimes[m - 1]};
				const float *cv[4] = {exact[0].data(), exact[i].data(), exact[j].data(), exact[m - 1].data()};
				float err = 0.0f;
				for (size_t k = 1; k + 1 < m; ++k)
				{
					const float tk = allTimes[k];
					const int seg = tk <= cand[1] ? 0 : tk <= cand[2] ? 1 : 2;
					const float span = cand[seg + 1] - cand[seg];
					const float u = span > 1e-6f ? (tk - cand[seg]) / span : 1.0f;
					for (int c = 0; c < 4; ++c)
					{
						const float approx = cv[seg][c] + (cv[seg + 1][c] - cv[seg][c]) * u;
						err = std::max(err, fabsf(approx - exact[k][c]));
					}
				}
				if (err < bestErr)
				{
					bestErr = err;
					bestI = i;
					bestJ = j;
				}
			}
		}
		times = {allTimes[0], allTimes[bestI], allTimes[bestJ], allTimes[m - 1]};
	}

	float value[4][4];
	for (size_t i = 0; i < times.size(); ++i)
		evalRgba(times[i], value[i]);

	for (int s = 0; s < 3; ++s)
	{
		const size_t k0 = (size_t)s < times.size() ? (size_t)s : times.size() - 1;
		const size_t k1 = k0 + 1 < times.size() ? k0 + 1 : k0;
		const float span = times[k1] - times[k0];
		const float tLo = s == 0 ? std::min(times[k0], -0.02f) : times[k0];
		const float tHi = (s == 2 || k1 + 1 >= times.size()) ? std::max(times[k1], 1.02f) : times[k1];
		for (int c = 0; c < 4; ++c)
		{
			const float slope = span > 1e-6f ? (value[k1][c] - value[k0][c]) / span : 0.0f;
			float offset = value[k0][c] - slope * times[k0];
			if (c < 3)
			{
				const float end0 = slope * tLo + offset;
				const float end1 = slope * tHi + offset;
				const float minEnd = std::min(end0, end1);
				if (minEnd < 5e-4f)
					offset += 5e-4f - minEnd;
			}
			outColorFunctions[s * 2][c] = slope;
			outColorFunctions[s * 2 + 1][c] = offset;
		}
	}

	outTimeKeys[0] = times[0];
	outTimeKeys[1] = times.size() > 1 ? times[1] : 1.0f;
	outTimeKeys[2] = times.size() > 2 ? times[2] : (times.size() > 1 ? times[1] : 1.0f);
	outTimeKeys[3] = times.size() > 3 ? times[3] : outTimeKeys[2];
	if (times.size() <= 1)
		outTimeKeys[1] = outTimeKeys[2] = outTimeKeys[3] = 2.0f;
}
