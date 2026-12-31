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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawTrail.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include "gfxprogram.h"

#include <cstddef>
#include <cstdio>
#include <set>

namespace
{

struct TrailRibbonVertex
{
	float position[3];
	float color[4];
	float uv[2];
};

} // namespace

void RA3FXParticleDrawTrail::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	const int life = (int)RA3FXBinary::u32(a, offset + 4);
	m_trailLife = life > 0 ? (float)life : 1.0f;
	for (int k = 0; k < 2; ++k)
	{
		m_tile[k] = RA3FXBinary::f32(a, offset + 8 + 4 * k);
		m_scroll[k] = RA3FXBinary::f32(a, offset + 16 + 4 * k);
	}
}

void RA3FXParticleDrawTrail::drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                       const RA3Render::View &view, const RA3Render::Mat & /*viewMat*/,
                                       const RA3Render::Mat & /*proj*/, const RA3Render::Mat & /*projInverse*/,
                                       float clockFrame, unsigned long long /*softDepth*/) const
{
	renderRibbonBatch(systems, count, view, clockFrame, m_trailLife, m_tile, m_scroll);
}

void RA3FXParticleDrawTrail::renderRibbonBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                               const RA3Render::View &view, float clockFrame,
                                               float trailLife, const float tile[2], const float scroll[2])
{
	if (count == 0)
		return;
	const RA3FXParticleSystemTemplate &t = *systems[0]->t;
	static std::vector<TrailRibbonVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();

	static const bool old = getenv("CSE_RA3_TRAIL_OLD") && getenv("CSE_RA3_TRAIL_OLD")[0] == '1';
	const int segments = old ? (int)std::min(24.0f, std::max(2.0f, ceilf(trailLife)))
	                         : (int)std::min(128.0f, std::max(1.0f, floorf(trailLife) - 1.0f));
	const float step = old ? trailLife / segments : 1.0f;
	const bool perSeedAlpha = t.alphas.hasRandomSpread();

	for (size_t i = 0; i < count; ++i)
	{
		const RA3FXParticleSystem &s = *systems[i];
		const float scrollTime = old ? clockFrame : s.age / RA3FXBinary::kParticleFramesPerSecond;
		for (const RA3FXParticle &p : s.particles)
		{
			const float age = clockFrame - p.created;
			if (age < 0.0f || age > p.life || vertices.size() > 60000)
				continue;

			uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 7u;
			auto rnd = [&r](const RA3FXParticleRandomValue &v) {
				r = r * 1664525u + 1013904223u;
				return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
			};
			const float damping = rnd(t.damping);
			const float size0 = rnd(t.size) + p.sizeBonus;
			const float sizeRate = rnd(t.sizeRate);
			const float sizeDamping = rnd(t.sizeDamping);
			const float scale = rnd(t.colorScale);

			float points[129][3], ages[129];
			int n = 0;
			for (int k = 0; k <= segments && n < 129; ++k)
			{
				float a = age - step * k;
				const bool last = a <= 0.0f;
				if (last)
					a = 0.0f;
				const float moved = RA3FXBinary::dampedIntegral(damping, a);
				float local[3];
				for (int c = 0; c < 3; ++c)
					local[c] = p.position[c] + p.velocity[c] * moved + t.drift[c] * a;
				local[2] += 0.5f * t.gravity * a * a;
				if (t.attachToBone)
				{
					const RA3Render::Xform x = s.placeAt(clockFrame - (age - a));
					RA3Render::qrot(x.q, local, points[n]);
					for (int c = 0; c < 3; ++c)
						points[n][c] += x.t[c];
				}
				else
				{
					memcpy(points[n], local, sizeof(local));
				}
				ages[n++] = a;
				if (last)
					break;
			}
			if (n < 2)
				continue;

			const uint32_t first = (uint32_t)vertices.size();
			for (int k = 0; k < n; ++k)
			{
				const float *ahead = points[k > 0 ? k - 1 : 0];
				const float *behind = old ? points[k + 1 < n ? k + 1 : n - 1] : points[k > 0 ? k : 1];
				const float along[3] = {ahead[0] - behind[0], ahead[1] - behind[1], ahead[2] - behind[2]};
				const float sign = old ? 1.0f : -1.0f;
				const float toEye[3] = {
					sign * (view.eye[0] - points[k][0]),
					sign * (view.eye[1] - points[k][1]),
					sign * (view.eye[2] - points[k][2])
				};
				float side[3] = {
					along[1] * toEye[2] - along[2] * toEye[1],
					along[2] * toEye[0] - along[0] * toEye[2],
					along[0] * toEye[1] - along[1] * toEye[0]
				};
				const float len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
				const float half = 0.5f * std::max(0.0f, size0 + sizeRate * RA3FXBinary::dampedIntegral(sizeDamping, ages[k]));
				for (int c = 0; c < 3; ++c)
					side[c] = len > 1e-6f ? side[c] / len * half : 0.0f;

				const float rel = p.life > 0.0f ? ages[k] / p.life : 1.0f;
				const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
				TrailRibbonVertex v;
				for (int c = 0; c < 4; ++c)
					v.color[c] = std::max(0.0f, t.colorFunctions[seg * 2][c] * rel + t.colorFunctions[seg * 2 + 1][c]) * scale;
				if (perSeedAlpha)
					v.color[3] = t.alphas.evaluateForSeed(rel, p.seed, 1.0f) * scale;

				v.uv[1] = (float)k / (float)(n - 1) * tile[1] + scroll[1] * scrollTime;
				for (int e = 0; e < 2; ++e)
				{
					for (int c = 0; c < 3; ++c)
						v.position[c] = points[k][c] + (e ? -side[c] : side[c]);
					v.uv[0] = e * tile[0] + scroll[0] * scrollTime;
					vertices.push_back(v);
				}
			}

			static std::set<const RA3FXParticleSystemTemplate *> logged;
			// (perf) getenv is slow on Windows: read once; env vars are start-up settings
			static const char *logOn = getenv("CSE_RA3_PARTICLES");
			if (logOn && logged.insert(&t).second)
			{
				float length = 0.0f;
				for (int k = 0; k + 1 < n; ++k)
				{
					length += sqrtf((points[k][0] - points[k + 1][0]) * (points[k][0] - points[k + 1][0]) +
					                (points[k][1] - points[k + 1][1]) * (points[k][1] - points[k + 1][1]) +
					                (points[k][2] - points[k + 1][2]) * (points[k][2] - points[k + 1][2]));
				}
				fprintf(stderr, "[ra3particles] %s: trail of %d points, %.1f long (life %.0f frames, age %.1f, %s, %u places), width %.2f, "
				        "colour %.2f %.2f %.2f %.2f, tile %.2f %.2f\n",
				        t.name.c_str(), n, length, trailLife, age, t.attachToBone ? "attached" : "free",
				        (unsigned)s.history.size(), size0, vertices[first].color[0], vertices[first].color[1],
				        vertices[first].color[2], vertices[first].color[3], tile[0], tile[1]);
				fflush(stderr);
			}

			for (int k = 0; k + 1 < n; ++k)
			{
				const uint32_t q = first + 2 * k;
				const uint32_t quad[6] = {q, q + 1, q + 2, q + 1, q + 3, q + 2};
				indices.insert(indices.end(), quad, quad + 6);
			}
		}
	}

	if (indices.empty())
		return;

	RA3Render::EffectDraw fx;
	if (!fx.begin("Trail", "Default", view))
		return;

	float draw[11 * 4] = {};
	memcpy(draw, t.videoTexture, 16);
	memcpy(draw + 4, t.colorFunctions, sizeof(t.colorFunctions));
	memcpy(draw + 28, t.timeKeys, 16);
	draw[32] = (float)t.shaderType;
	draw[36] = t.speedMultiplier;
	draw[40] = t.colorScale.low;
	draw[41] = t.colorScale.high - t.colorScale.low;
	fx.set("Particle.Draw", draw, 44);
	fx.define("Draw.ShaderType", (float)t.shaderType);
	fx.texture("Particle.Draw.Texture", RA3Render::assetTexture(t.texture));

	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(TrailRibbonVertex, position)},
		{"COLOR0", VK8_ATTR_FLOAT4, offsetof(TrailRibbonVertex, color)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(TrailRibbonVertex, uv)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(TrailRibbonVertex), vertices.data(), (unsigned)vertices.size(),
	              indices.data(), (unsigned)indices.size(), 4);
}
