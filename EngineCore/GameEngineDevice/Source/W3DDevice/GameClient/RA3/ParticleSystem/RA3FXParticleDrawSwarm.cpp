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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawSwarm.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include "gfxprogram.h"

#include <cstddef>
#include <cstdio>
#include <set>

namespace
{

struct SwarmQuadVertex
{
	float position[3];
	float uv[2];
	float velocity[3];
};

} // namespace

void RA3FXParticleDrawSwarm::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_opaqueSpeed = RA3FXBinary::f32(a, offset + 4);
	m_transparentSpeed = RA3FXBinary::f32(a, offset + 8);
	m_speedStretch = RA3FXBinary::f32(a, offset + 12);
	m_attractStrength = RA3FXBinary::f32(a, offset + 16);
	m_environmentTexture = a.reference(offset + 20);
}

void RA3FXParticleDrawSwarm::drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                       const RA3Render::View &view, const RA3Render::Mat &viewMat,
                                       const RA3Render::Mat & /*proj*/, const RA3Render::Mat & /*projInverse*/,
                                       float /*clockFrame*/, unsigned long long /*softDepth*/) const
{
	if (count == 0)
		return;
	const RA3FXParticleSystemTemplate &t = *systems[0]->t;
	static std::vector<SwarmQuadVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();

	for (size_t i = 0; i < count; ++i)
	{
		const RA3FXParticleSystem &s = *systems[i];
		const size_t n = std::min<size_t>(256, s.particles.size());
		for (size_t k = 0; k < n; ++k)
		{
			const RA3FXParticle &p = s.particles[k];
			const uint32_t first = (uint32_t)vertices.size();
			static const float CORNERS[4][2] = {{0.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}};
			for (int c = 0; c < 4; ++c)
			{
				SwarmQuadVertex v;
				memcpy(v.position, p.position, sizeof(v.position));
				v.uv[0] = CORNERS[c][0];
				v.uv[1] = CORNERS[c][1];
				memcpy(v.velocity, p.velocity, sizeof(v.velocity));
				vertices.push_back(v);
			}
			const uint32_t quad[6] = {first, first + 1, first + 2, first + 2, first + 1, first + 3};
			indices.insert(indices.end(), quad, quad + 6);
		}
	}

	if (indices.empty())
		return;

	RA3Render::EffectDraw fx;
	if (!fx.begin("SwarmParticle", "Default", view))
		return;

	static const bool raw = getenv("CSE_RA3_SWARM_FADE") && _stricmp(getenv("CSE_RA3_SWARM_FADE"), "raw") == 0;
	const float opaque = m_opaqueSpeed;
	const float transparent = (raw || m_transparentSpeed > opaque) ? m_transparentSpeed : opaque + 100.0f;

	fx.set("OpaqueSpeed", opaque);
	fx.set("TransparentSpeed", transparent);
	fx.set("SpeedStretchAmount", m_speedStretch);
	fx.setMatrix("View", viewMat, 4);
	fx.setMatrix("ViewInverse", viewMat.inverse(), 3);
	fx.setMatrix("WorldViewProjection", view.viewProj, 4);
	fx.texture("Particle.Draw.Texture", RA3Render::assetTexture(t.texture));
	if (m_environmentTexture)
		fx.texture("Particle.Draw.DetailTexture", RA3Render::assetTexture(m_environmentTexture));

	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(SwarmQuadVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(SwarmQuadVertex, uv)},
		{"TEXCOORD1", VK8_ATTR_FLOAT3, offsetof(SwarmQuadVertex, velocity)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(SwarmQuadVertex), vertices.data(), (unsigned)vertices.size(),
	              indices.data(), (unsigned)indices.size(), 4);

	static std::set<const RA3FXParticleSystemTemplate *> logged;
	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *logOn = getenv("CSE_RA3_PARTICLES");
	if (logOn && logged.insert(&t).second)
	{
		const RA3FXParticle &p = systems[0]->particles.empty() ? RA3FXParticle() : systems[0]->particles[0];
		fprintf(stderr, "[ra3particles] %s: swarm of %u particles, attract %.3f, speeds %.1f..%.1f, stretch %.1f; the first at %.0f %.0f %.0f "
		        "(the system at %.0f %.0f %.0f), speed %.2f\n",
		        t.name.c_str(), (unsigned)(vertices.size() / 4), t.swarmAttract, opaque, transparent, m_speedStretch,
		        p.position[0], p.position[1], p.position[2], systems[0]->where.t[0], systems[0]->where.t[1],
		        systems[0]->where.t[2],
		        sqrtf(p.velocity[0] * p.velocity[0] + p.velocity[1] * p.velocity[1] + p.velocity[2] * p.velocity[2]));
		fflush(stderr);
	}
}
