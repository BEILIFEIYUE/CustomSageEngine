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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawLightning.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include "gfxprogram.h"

#include <cstddef>
#include <cstdio>
#include <set>

namespace
{

struct LightningLineVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

} // namespace

void RA3FXParticleDrawLightning::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	for (int k = 0; k < 3; ++k)
	{
		m_startPoint[k] = RA3FXBinary::f32(a, offset + 4 + 4 * k);
		m_endPoint[k] = RA3FXBinary::f32(a, offset + 16 + 4 * k);
	}
	const uint32_t sets = std::min(2u, RA3FXBinary::u32(a, offset + 28));
	const uint32_t at = RA3FXBinary::follow(a, offset + 32);
	for (uint32_t k = 0; at && k < sets; ++k)
		for (int f = 0; f < 6; ++f)
			m_randomSets[k][f] = RA3FXBinary::randomAt(a, at + 72 * k + 12 * f);
}

void RA3FXParticleDrawLightning::onSystemCreated(RA3FXParticleSystem &sys) const
{
	for (int k = 0; k < 2; ++k)
	{
		const RA3FXParticleRandomValue *r = m_randomSets[k];
		sys.bolt[k][0] = sys.sample(r[0]);
		sys.bolt[k][1] = sys.bolt[k][0] + sys.sample(r[1]);
		sys.bolt[k][2] = sys.sample(r[2]);
		sys.bolt[k][3] = sys.bolt[k][2] + sys.sample(r[3]);
		sys.bolt[k][4] = -sys.sample(r[4]);
		sys.bolt[k][5] = sys.bolt[k][4] - sys.sample(r[5]);
	}
}

void RA3FXParticleDrawLightning::drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                           const RA3Render::View &view, const RA3Render::Mat & /*viewMat*/,
                                           const RA3Render::Mat & /*proj*/, const RA3Render::Mat & /*projInverse*/,
                                           float clockFrame, unsigned long long /*softDepth*/) const
{
	if (count == 0)
		return;
	const RA3FXParticleSystemTemplate &t = *systems[0]->t;
	static std::vector<LightningLineVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	const bool perSeedAlpha = t.alphas.hasRandomSpread();

	for (size_t i = 0; i < count; ++i)
	{
		const RA3FXParticleSystem &s = *systems[i];
		const size_t n = std::min<size_t>(512, s.particles.size());
		if (n < 2)
			continue;

		float start[3], end[3];
		if (s.aimed)
		{
			memcpy(start, s.where.t, sizeof(start));
			memcpy(end, s.target, sizeof(end));
		}
		else
		{
			RA3Render::qrot(s.where.q, m_startPoint, start);
			RA3Render::qrot(s.where.q, m_endPoint, end);
			for (int c = 0; c < 3; ++c)
			{
				start[c] += s.where.t[c];
				end[c] += s.where.t[c];
			}
		}

		const float d[3] = {end[0] - start[0], end[1] - start[1], end[2] - start[2]};
		const float length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (length < 1e-3f)
			continue;

		const float across[2] = {-d[1] / length, d[0] / length};
		const RA3FXParticle &first = s.particles[0];
		const float along = first.life > 0.0f ? std::min(1.0f, std::max(0.0f, (clockFrame - first.created) / first.life)) : 0.0f;

		float wave[2][3];
		for (int k = 0; k < 2; ++k)
			for (int f = 0; f < 3; ++f)
				wave[k][f] = (s.bolt[k][2 * f] + (s.bolt[k][2 * f + 1] - s.bolt[k][2 * f]) * along) * length * 0.01f;

		const uint32_t base = (uint32_t)vertices.size();
		float points[512][3];
		for (size_t k = 0; k < n; ++k)
		{
			const float u = (float)k / (float)(n - 1);
			const float envelope = 0.5f - fabsf(0.5f - u);
			const float off = envelope * (wave[0][0] * sinf(wave[0][1] * u + wave[0][2]) +
			                              wave[1][0] * sinf(wave[1][1] * u + wave[1][2]));
			points[k][0] = start[0] + d[0] * u + across[0] * off;
			points[k][1] = start[1] + d[1] * u + across[1] * off;
			points[k][2] = start[2] + d[2] * u;
		}

		for (size_t k = 0; k < n; ++k)
		{
			const RA3FXParticle &p = s.particles[k];
			uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 7u;
			auto rnd = [&r](const RA3FXParticleRandomValue &v) {
				r = r * 1664525u + 1013904223u;
				return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
			};
			(void)rnd(t.damping);
			const float size0 = rnd(t.size);
			const float sizeRate = rnd(t.sizeRate);
			const float sizeDamping = rnd(t.sizeDamping);
			const float scale = rnd(t.colorScale);
			const float age = std::max(0.0f, clockFrame - p.created);
			const float half = std::max(0.0f, size0 + sizeRate * RA3FXBinary::dampedIntegral(sizeDamping, age));
			const float rel = p.life > 0.0f ? std::min(1.0f, age / p.life) : 1.0f;
			const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;

			const float *ahead = points[k + 1 < n ? k + 1 : k];
			const float *behind = points[k + 1 < n ? k : k - 1];
			const float tangent[3] = {ahead[0] - behind[0], ahead[1] - behind[1], ahead[2] - behind[2]};
			const float toEye[3] = {view.eye[0] - points[k][0], view.eye[1] - points[k][1], view.eye[2] - points[k][2]};
			float side[3] = {
				tangent[1] * toEye[2] - tangent[2] * toEye[1],
				tangent[2] * toEye[0] - tangent[0] * toEye[2],
				tangent[0] * toEye[1] - tangent[1] * toEye[0]
			};
			const float len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
			for (int c = 0; c < 3; ++c)
				side[c] = len > 1e-6f ? side[c] / len * half : 0.0f;

			LightningLineVertex v;
			for (int c = 0; c < 4; ++c)
			{
				v.color[c] = std::min(1.0f, std::max(0.0f, t.colorFunctions[seg * 2][c] * rel + t.colorFunctions[seg * 2 + 1][c]) *
				                                (c < 3 ? scale : 1.0f));
			}
			if (perSeedAlpha)
				v.color[3] = std::min(1.0f, t.alphas.evaluateForSeed(rel, p.seed, 1.0f));

			v.uv[1] = length * (float)k / (float)(n - 1);
			for (int e = 0; e < 2; ++e)
			{
				for (int c = 0; c < 3; ++c)
					v.position[c] = points[k][c] + (e ? -side[c] : side[c]);
				v.uv[0] = (float)e;
				vertices.push_back(v);
			}
		}

		for (uint32_t k = 0; k + 1 < n; ++k)
		{
			const uint32_t q = base + 2 * k;
			const uint32_t quad[6] = {q, q + 1, q + 2, q + 1, q + 3, q + 2};
			indices.insert(indices.end(), quad, quad + 6);
		}

		static std::set<const RA3FXParticleSystemTemplate *> logged;
		// (perf) getenv is slow on Windows: read once; env vars are start-up settings
		static const char *logOn = getenv("CSE_RA3_PARTICLES");
		if (logOn && logged.insert(&t).second)
		{
			fprintf(stderr, "[ra3particles] %s: bolt of %u points, %.1f long (%s), waves %.1f %.2f %.2f / %.1f %.2f %.2f at %.2f, colour "
			        "%.2f %.2f %.2f %.2f\n",
			        t.name.c_str(), (unsigned)n, length, s.aimed ? "at its target" : "start to end point",
			        wave[0][0], wave[0][1], wave[0][2], wave[1][0], wave[1][1], wave[1][2], along,
			        vertices[base].color[0], vertices[base].color[1], vertices[base].color[2], vertices[base].color[3]);
			fflush(stderr);
		}
	}

	if (indices.empty())
		return;

	static const char *const kTechniques[] = {
		"Additive", "Additive", "AdditiveAlphaTest", "Alpha", "AlphaTest",
		"Multiplicative", "AdditiveNoDepthTest", "AlphaNoDepthTest"
	};
	const char *technique = (t.rawShader >= RA3_FXSHADER_ADDITIVE && t.rawShader <= RA3_FXSHADER_ALPHA_NO_DEPTH_TEST)
		? kTechniques[t.rawShader]
		: (t.rawShader == RA3_FXSHADER_W3D_ALPHA ? "Alpha" : "Additive");

	RA3Render::View v = view;
	v.time = RA3Render::effectTime();
	RA3Render::EffectDraw fx;
	if (!fx.begin("LineRenderers", technique, v))
		return;

	fx.setMatrix("Projection", view.viewProj, 4);
	fx.texture("WW3D.MiscTexture", RA3Render::assetTexture(t.texture));

	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(LightningLineVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(LightningLineVertex, uv)},
		{"COLOR0", VK8_ATTR_FLOAT4, offsetof(LightningLineVertex, color)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(LightningLineVertex), vertices.data(), (unsigned)vertices.size(),
	              indices.data(), (unsigned)indices.size(), 4);
}
