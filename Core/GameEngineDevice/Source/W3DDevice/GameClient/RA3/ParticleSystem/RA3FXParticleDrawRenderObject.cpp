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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawRenderObject.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include "GameLogic/TerrainLogic.h"

#include <cstdio>

void RA3FXParticleDrawRenderObject::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	// SinkRate (+4), ObjectSet {count @8, ptr @12} of 16-byte {RenderGroup string @0, NumObjects @8, Percent @12},
	// MultiRenderObjects (+16), SinkOnTerrainCollision (+17)
	m_weightedDrawables.clear();
	m_sinkRate = RA3FXBinary::f32(a, offset + 4);
	m_multiRenderObjects = offset + 17 <= a.size && a.data[offset + 16] != 0;
	m_sinkOnTerrainCollision = offset + 18 <= a.size && a.data[offset + 17] != 0;

	const uint32_t osCount = std::min(8u, RA3FXBinary::u32(a, offset + 8));
	const uint32_t osArr = RA3FXBinary::follow(a, offset + 12);

	struct PendingItem
	{
		uint32_t id;
		float weight;
	};
	std::vector<PendingItem> items;
	float totalWeight = 0.0f;

	for (uint32_t i = 0; osArr && i < osCount; ++i)
	{
		const uint32_t os = osArr + 16 * i;
		const std::string grp = RA3FXBinary::stringAt(a, os);
		const int numObj = std::max(1, std::min(16, (int)RA3FXBinary::u32(a, os + 8)));
		const float pct = RA3FXBinary::f32(a, os + 12);
		if (grp.empty())
			continue;

		std::vector<uint32_t> setModels;
		const uint32_t bareId = Sage::instanceHash(grp.c_str());
		if (RA3Render::model(bareId))
			setModels.push_back(bareId);

		for (int idx = 1; idx <= numObj; ++idx)
		{
			char cand[128];
			snprintf(cand, sizeof(cand), "%s%02d", grp.c_str(), idx);
			uint32_t cid = Sage::instanceHash(cand);
			if (!RA3Render::model(cid))
			{
				snprintf(cand, sizeof(cand), "%s%d", grp.c_str(), idx);
				cid = Sage::instanceHash(cand);
			}
			if (RA3Render::model(cid))
				setModels.push_back(cid);
		}

		if (setModels.empty())
			continue;

		const float setWeight = pct > 0.0f ? pct : 1.0f;
		const float perModelWeight = setWeight / (float)setModels.size();
		for (uint32_t mid : setModels)
		{
			items.push_back({mid, perModelWeight});
			totalWeight += perModelWeight;
		}
	}

	if (!items.empty())
	{
		float running = 0.0f;
		const float invTotal = totalWeight > 1e-6f ? (1.0f / totalWeight) : (1.0f / (float)items.size());
		for (size_t i = 0; i < items.size(); ++i)
		{
			running += totalWeight > 1e-6f ? items[i].weight * invTotal : invTotal;
			if (i + 1 == items.size())
				running = 1.0f;
			m_weightedDrawables.push_back({items[i].id, running});
		}
	}
}

uint32_t RA3FXParticleDrawRenderObject::selectDrawableForSeed(float particleSeed, uint32_t fallbackId) const
{
	if (!m_multiRenderObjects || m_weightedDrawables.size() <= 1)
		return fallbackId;

	uint32_t rng = (uint32_t)(particleSeed * 268435456.0f) * 2654435761u + 997u;
	rng = rng * 1664525u + 1013904223u;
	const float u = (rng >> 8) / 16777216.0f;
	for (const WeightedDrawable &wd : m_weightedDrawables)
	{
		if (u <= wd.cumulativeWeight)
			return wd.drawableId;
	}
	return m_weightedDrawables.back().drawableId;
}

unsigned RA3FXParticleDrawRenderObject::drawSingleBudgeted(const RA3FXParticleSystem &sys, float clockFrame,
                                                           const RA3Render::View &view, unsigned budget) const
{
	const RA3FXParticleSystemTemplate &t = *sys.t;
	const RA3Render::Model *baseModel = RA3Render::model(t.drawable);
	if (!baseModel)
		return 0;

	static RA3Render::Pose pivots;
	const bool perSeedAlpha = t.alphas.hasRandomSpread();
	unsigned drawn = 0;

	for (const RA3FXParticle &p : sys.particles)
	{
		if (drawn >= budget)
			break;
		const RA3Render::Model *m = baseModel;
		if (m_multiRenderObjects && m_weightedDrawables.size() > 1)
		{
			const uint32_t altId = selectDrawableForSeed(p.seed, t.drawable);
			if (const RA3Render::Model *alt = RA3Render::model(altId))
				m = alt;
		}

		const float age = std::max(0.0f, clockFrame - p.created);
		const float rel = p.life > 0.0f ? age / p.life : 1.0f;
		float alpha = 1.0f;
		if (perSeedAlpha)
		{
			alpha = std::min(1.0f, t.alphas.evaluateForSeed(rel, p.seed, 1.0f));
		}
		else
		{
			const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
			alpha = std::min(1.0f, t.colorFunctions[seg * 2][3] * rel + t.colorFunctions[seg * 2 + 1][3]);
		}
		if (alpha <= 0.01f)
			continue;

		uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 1u;
		auto rnd = [&r](const RA3FXParticleRandomValue &v) {
			r = r * 1664525u + 1013904223u;
			return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
		};

		RA3Render::DrawOptions o;
		bool flat = false;
		for (int k = 0; k < 3; ++k)
		{
			const float s0 = rnd(t.startSize3[k]);
			const float rate = rnd(t.sizeRate3[k]);
			const float damp = rnd(t.sizeDamping3[k]);
			o.axisScale[k] = s0 + rate * RA3FXBinary::dampedSum(damp, age);
			flat = flat || o.axisScale[k] <= 0.001f;
		}
		if (flat)
			continue;

		const float angularDamping = rnd(t.angularDamping);
		float angle[3];
		for (int k = 0; k < 3; ++k)
			angle[k] = rnd(t.angle3[k]) + rnd(t.angularRate3[k]) * RA3FXBinary::dampedSum(angularDamping, age);

		static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
		const float moved = (particleParityOld || t.hasPhysics) ? RA3FXBinary::dampedSum(rnd(t.damping), age) : 0.0f;
		RA3Render::Xform w;
		for (int k = 0; k < 3; ++k)
			w.t[k] = p.position[k] + p.velocity[k] * moved + t.drift[k] * age;
		w.t[2] += 0.5f * t.gravity * age * age;

		if (m_sinkOnTerrainCollision && TheTerrainLogic)
		{
			const float gz = TheTerrainLogic->getGroundHeight(w.t[0], w.t[1], nullptr);
			if (w.t[2] < gz)
				w.t[2] = m_sinkRate > 0.0f ? std::max(gz - 20.0f, gz - m_sinkRate * 0.1f * (gz - w.t[2])) : gz;
		}

		float qx[4], qy[4], qz[4], qyx[4], turn[4];
		RA3Render::qaxis(1, 0, 0, angle[0], qx);
		RA3Render::qaxis(0, 1, 0, angle[1], qy);
		RA3Render::qaxis(0, 0, 1, angle[2], qz);
		RA3Render::qmul(qy, qx, qyx);
		RA3Render::qmul(qz, qyx, turn);

		static const bool turnOld = getenv("GGC_RA3_DRAWABLE_TURN_OLD") && getenv("GGC_RA3_DRAWABLE_TURN_OLD")[0] == '1';
		if (turnOld || t.rotationType == RA3_FXROT_IN_WORLD_SPACE)
		{
			memcpy(w.q, turn, sizeof(w.q));
		}
		else if (t.rotationType == RA3_FXROT_AROUND_VELOCITY)
		{
			float base[4];
			memcpy(base, sys.where.q, sizeof(base));
			const float v[3] = {p.velocity[0], p.velocity[1], p.velocity[2] + t.gravity * age};
			const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
			if (len > 1e-5f)
			{
				const float one[3] = {1.0f, 0.0f, 0.0f};
				float ex[3];
				RA3Render::qrot(base, one, ex);
				const float d[3] = {v[0] / len, v[1] / len, v[2] / len};
				const float dot = ex[0] * d[0] + ex[1] * d[1] + ex[2] * d[2];
				float arc[4];
				if (dot < -0.9999f)
				{
					const float upAxis[3] = {0.0f, 0.0f, 1.0f};
					float ez[3];
					RA3Render::qrot(base, upAxis, ez);
					arc[0] = ez[0];
					arc[1] = ez[1];
					arc[2] = ez[2];
					arc[3] = 0.0f;
				}
				else
				{
					arc[0] = ex[1] * d[2] - ex[2] * d[1];
					arc[1] = ex[2] * d[0] - ex[0] * d[2];
					arc[2] = ex[0] * d[1] - ex[1] * d[0];
					arc[3] = 1.0f + dot;
					const float n = 1.0f / sqrtf(arc[0] * arc[0] + arc[1] * arc[1] + arc[2] * arc[2] + arc[3] * arc[3]);
					for (int k = 0; k < 4; ++k)
						arc[k] *= n;
				}
				float turned[4];
				RA3Render::qmul(arc, base, turned);
				memcpy(base, turned, sizeof(base));
			}
			RA3Render::qmul(base, turn, w.q);
		}
		else
		{
			memcpy(w.q, sys.where.q, sizeof(w.q));
		}

		o.opacity = alpha;
		RA3Render::pose(*m, w, nullptr, 0.0f, nullptr, 0, pivots);
		RA3Render::draw(*m, pivots, view, 0u, false, RA3Render::ALL_PARTS, &o);
		++drawn;
	}
	return drawn;
}
