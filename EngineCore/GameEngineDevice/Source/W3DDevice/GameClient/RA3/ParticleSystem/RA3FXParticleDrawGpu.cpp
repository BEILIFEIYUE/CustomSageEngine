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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawGpu.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include "gfxprogram.h"

#include <cstddef>
#include <cstdio>
#include <set>
#include <utility>

namespace
{

const char *const kGpuEffects[] = {
	"GpuParticle",
	"GpuParticleDistort",
	"GPUParticleLit",
	"GPUParticleLitAccumLight",
	"GpuParticleXY",
	"GpuParticlePerpendicularBottom",
	"GpuParticlePerpendicularCenter",
	"GPUParticleOceanDisplacement",
	"GPUParticleDistortion",
	"GpuParticleUnderwater",
	"GPUParticleNormalMap"
};

struct GpuParticleVertex
{
	float position[3];
	float life;
	float velocity[3];
	float created;
	float seed;
	float index;
};

} // namespace

void RA3FXParticleDrawGpu::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_effect = "GpuParticle";
	m_unknownEffect.clear();

	const uint32_t length = RA3FXBinary::u32(a, offset + 4);
	const uint32_t text = RA3FXBinary::follow(a, offset + 8);
	if (length && text && text + length <= a.size)
	{
		std::string fx((const char *)a.data + text, length);
		if (fx.size() > 3 && _stricmp(fx.c_str() + fx.size() - 3, ".fx") == 0)
			fx.resize(fx.size() - 3);
		m_effect.clear();
		static const bool manCannonOld = getenv("CSE_RA3_MANCANNON_FX_BONE_OLD") && getenv("CSE_RA3_MANCANNON_FX_BONE_OLD")[0] == '1';
		if (!manCannonOld && _stricmp(fx.c_str(), "GPUParticleLitAccumLight") == 0)
			fx = "GPUParticleLit";
		for (const char *e : kGpuEffects)
		{
			if (_stricmp(e, fx.c_str()) == 0)
				m_effect = e;
		}
		if (m_effect.empty())
			m_unknownEffect = fx;
	}

	const float perRow = (float)(int)RA3FXBinary::u32(a, offset + 12);
	const float total = (float)(int)RA3FXBinary::u32(a, offset + 16);
	m_videoTexture[0] = perRow > 0.0f ? perRow : 1.0f;
	m_videoTexture[1] = total > 0.0f ? total : 1.0f;
	m_videoTexture[2] = (float)(int)RA3FXBinary::u32(a, offset + 20);
	m_videoTexture[3] = (float)(int)RA3FXBinary::u32(a, offset + 24);
	m_detailTexture = a.reference(offset + 28);
	m_speedMultiplier = RA3FXBinary::f32(a, offset + 32);
	const int geom = (int)RA3FXBinary::u32(a, offset + 36);
	m_geometryType = (geom >= RA3_FXGEOM_SIMPLE_QUAD && geom <= RA3_FXGEOM_TWO_QUADS) ? geom : RA3_FXGEOM_SIMPLE_QUAD;
	for (int k = 0; k < 4; ++k)
		m_misc[k] = RA3FXBinary::f32(a, offset + 40 + 4 * k);
	m_sortParticles = offset + 57 <= a.size && a.data[offset + 56] != 0;
	m_softParticles = offset + 58 <= a.size && a.data[offset + 57] != 0;
}

void RA3FXParticleDrawGpu::drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                     const RA3Render::View &view, const RA3Render::Mat &viewMat,
                                     const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
                                     float /*clockFrame*/, unsigned long long softDepth) const
{
	renderGpuQuadBatch(systems, count, view, viewMat, proj, projInverse, softDepth);
}

void RA3FXParticleDrawGpu::renderGpuQuadBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                              const RA3Render::View &view, const RA3Render::Mat &viewMat,
                                              const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
                                              unsigned long long softDepth)
{
	if (count == 0)
		return;
	const RA3FXParticleSystemTemplate &t = *systems[0]->t;
	size_t total = 0;
	for (size_t i = 0; i < count; ++i)
		total += systems[i]->particles.size();
	if (total == 0)
		return;

	RA3Render::EffectDraw fx;
	if (!fx.begin(t.effect.c_str(), "Default", view) && !fx.begin(t.effect.c_str(), "Default_M", view))
		return;

	float draw[11 * 4] = {};
	memcpy(draw, t.videoTexture, 16);
	memcpy(draw + 4, t.colorFunctions, sizeof(t.colorFunctions));

	static const bool multiplyOld = getenv("CSE_RA3_MULTIPLY_OLD") && getenv("CSE_RA3_MULTIPLY_OLD")[0] == '1';
	if (t.shaderType == RA3_FXSHADER_MULTIPLY && !multiplyOld)
	{
		for (int s = 0; s < 3; ++s)
		{
			const float t0 = s == 0 ? std::min(t.timeKeys[0], -0.02f) : t.timeKeys[s];
			const float rawT1 = t.timeKeys[s + 1 < 4 ? s + 1 : 3];
			const float t1 = s == 2 ? std::max(std::min(rawT1, 1.0f), 1.02f) : (rawT1 <= 1.0f ? rawT1 : 1.0f);
			for (int c = 0; c < 3; ++c)
			{
				const float slope = -t.colorFunctions[s * 2][c];
				float offset = 1.0f - t.colorFunctions[s * 2 + 1][c];
				const float minEnd = std::min(slope * t0 + offset, slope * t1 + offset);
				if (minEnd < 5e-4f)
					offset += 5e-4f - minEnd;
				draw[4 + s * 8 + c] = slope;
				draw[4 + s * 8 + 4 + c] = offset;
			}
		}
	}

	const float *house = systems[0]->house;
	if (house[0] != 1.0f || house[1] != 1.0f || house[2] != 1.0f)
	{
		for (int s = 0; s < 3; ++s)
		{
			for (int c = 0; c < 3; ++c)
			{
				draw[4 + s * 8 + c] *= house[c];
				draw[4 + s * 8 + 4 + c] *= house[c];
			}
		}
	}

	memcpy(draw + 28, t.timeKeys, 16);
	draw[32] = (float)t.shaderType;
	draw[36] = t.speedMultiplier;
	const bool unitScale = systems[0]->houseScale;
	draw[40] = unitScale ? 1.0f : t.colorScale.low;
	draw[41] = unitScale ? 0.0f : t.colorScale.high - t.colorScale.low;
	fx.set("Particle.Draw", draw, 44);
	fx.define("Draw.ShaderType", (float)t.shaderType);

	static const bool softOn = !getenv("CSE_RA3_SOFT_PARTICLES") || getenv("CSE_RA3_SOFT_PARTICLES")[0] != '0';
	const unsigned long long depth = softOn && t.softParticles ? softDepth : 0;
	fx.define("ShouldDrawParticleSoft", depth ? 1.0f : 0.0f);
	if (depth)
		fx.texture("WW3D.DepthTexture", depth);

	const float physics[12] = {
		0.0f, 0.0f, t.gravity, 0.0f,
		t.drift[0], t.drift[1], t.drift[2], 0.0f,
		t.damping.low, t.damping.high - t.damping.low, 0.0f, 0.0f
	};
	fx.set("Particle.Physics", physics, 12);

	static const bool particleParityOld = getenv("CSE_RA3_PARTICLE_PARITY_OLD") && getenv("CSE_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	float startBonusMean = 0.0f;
	if (!particleParityOld && count > 0 && (t.startSizeRate.low != 0.0f || t.startSizeRate.high != 0.0f))
	{
		for (size_t i = 0; i < count; ++i)
			startBonusMean += 0.5f * systems[i]->startSizeBonus;
		startBonusMean /= (float)count;
	}
	const float moveScale = (particleParityOld || t.hasPhysics) ? 1.0f : 0.0f;
	if (moveScale == 0.0f)
	{
		const float zeroPhysics[12] = {};
		fx.set("Particle.Physics", zeroPhysics, 12);
	}

	const float update[24] = {
		t.size.low + startBonusMean, t.sizeRate.low, t.sizeDamping.low, 0.0f,
		t.size.high - t.size.low, t.sizeRate.high - t.sizeRate.low, t.sizeDamping.high - t.sizeDamping.low, 0.0f,
		t.angleXY.low, t.rateXY.low, t.dampingXY.low, 0.0f,
		t.angleXY.high - t.angleXY.low, t.rateXY.high - t.rateXY.low, t.dampingXY.high - t.dampingXY.low, 0.0f,
		t.angleZ.low, t.rateZ.low, t.dampingZ.low, 0.0f,
		t.angleZ.high - t.angleZ.low, t.rateZ.high - t.rateZ.low, t.dampingZ.high - t.dampingZ.low, 0.0f
	};
	fx.set("Particle.Update", update, 24);

	const bool geometryParticles = t.effect.find("Perpendicular") != std::string::npos;
	const bool twoQuads = geometryParticles && (particleParityOld || t.geometry == RA3_FXGEOM_TWO_QUADS);
	if (geometryParticles)
	{
		float g[12 * 4] = {};
		const RA3FXParticleRandomValue *const rows[5] = {t.startSize3, t.sizeRate3, t.sizeDamping3, t.angle3, t.angularRate3};
		for (int r = 0; r < 5; ++r)
		{
			for (int k = 0; k < 3; ++k)
			{
				g[(r * 2) * 4 + k] = rows[r][k].low;
				g[(r * 2 + 1) * 4 + k] = rows[r][k].high - rows[r][k].low;
			}
		}
		g[10 * 4 + 0] = t.angularDamping.low;
		g[10 * 4 + 1] = t.angularDamping.high - t.angularDamping.low;
		g[11 * 4 + 0] = (float)t.rotationType;
		fx.set("Particle.GeometryUpdate", g, 48);
		static std::set<const RA3FXParticleSystemTemplate *> shown;
		// (perf) getenv is slow on Windows: read once; env vars are start-up settings
		static const char *logOn = getenv("CSE_RA3_PARTICLES");
		if (logOn && shown.insert(&t).second)
		{
			std::string v;
			char b[32];
			for (int k = 0; k < 48; ++k)
			{
				snprintf(b, sizeof(b), "%s%.3g", k % 4 ? " " : " |", g[k]);
				v += b;
			}
			fprintf(stderr, "[ra3particles] %s: geometry update%s; colour keys %.3f %.3f %.3f %.3f, scale %.2f..%.2f\n",
			        t.name.c_str(), v.c_str(), t.timeKeys[0], t.timeKeys[1], t.timeKeys[2], t.timeKeys[3],
			        t.colorScale.low, t.colorScale.high);
			fflush(stderr);
		}
		fx.define("GeometryUpdate.RotationType", (float)t.rotationType);
	}

	fx.set("Particle.Draw.MiscValues", t.misc, 4);
	fx.setMatrix("World", RA3Render::Mat::identity(), 3);
	fx.setMatrix("WorldView", viewMat, 4);
	fx.setMatrix("View", viewMat, 3);
	fx.setMatrix("Projection", proj, 4);
	fx.setMatrix("WorldViewProjection", view.viewProj, 4);
	fx.setMatrix("ProjectionInverse", projInverse, 4);
	fx.texture("Particle.Draw.Texture", RA3Render::assetTexture(t.texture));
	if (t.detailTexture)
		fx.texture("Particle.Draw.DetailTexture", RA3Render::assetTexture(t.detailTexture));

	static std::vector<GpuParticleVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();

	const bool centred = t.geometry == RA3_FXGEOM_CENTERED_QUAD && !geometryParticles;
	const bool concentric = t.geometry == RA3_FXGEOM_TWO_CONCENTRIC_QUADS && !geometryParticles;
	const unsigned corners = twoQuads ? 8 : concentric ? 9 : centred ? 5 : 4;

	const double exactGpuFrame = (double)view.time * (double)RA3FXBinary::kParticleFramesPerSecond;
	float gpuFrameFloor = (float)exactGpuFrame;
	if ((double)gpuFrameFloor > exactGpuFrame)
		gpuFrameFloor = std::nextafter(gpuFrameFloor, -INFINITY);
	float gpuFrameCeil = (float)exactGpuFrame;
	if ((double)gpuFrameCeil < exactGpuFrame)
		gpuFrameCeil = std::nextafter(gpuFrameCeil, INFINITY);

	vertices.reserve(total * corners);
	indices.reserve(total * (concentric ? 36 : (centred || twoQuads ? 12 : 6)));

	auto emitParticleVertices = [&](const RA3FXParticle &p) {
		if (p.life <= 0.0f || gpuFrameCeil - p.created >= p.life * (1.0f - 1e-5f))
			return;
		const float created = std::min(p.created, gpuFrameFloor);
		const uint32_t first = (uint32_t)vertices.size();
		for (unsigned c = 0; c < corners; ++c)
		{
			GpuParticleVertex v;
			memcpy(v.position, p.position, 12);
			v.life = p.life;
			for (int k = 0; k < 3; ++k)
				v.velocity[k] = p.velocity[k] * moveScale;
			v.created = created;
			v.seed = p.seed;
			v.index = (float)c;
			vertices.push_back(v);
		}
		if (twoQuads)
		{
			static const uint32_t QUADS[12] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
			for (uint32_t k : QUADS)
				indices.push_back(first + k);
		}
		else if (concentric)
		{
			static const uint32_t CONCENTRIC[36] = {
				5, 6, 4, 6, 7, 4, 7, 8, 4, 8, 5, 4,
				0, 1, 6, 0, 6, 5, 1, 2, 7, 1, 7, 6,
				2, 3, 8, 2, 8, 7, 3, 0, 5, 3, 5, 8
			};
			for (uint32_t k : CONCENTRIC)
				indices.push_back(first + k);
		}
		else if (centred)
		{
			static const uint32_t FAN[12] = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4};
			for (uint32_t k : FAN)
				indices.push_back(first + k);
		}
		else
		{
			static const uint32_t QUAD[6] = {0, 1, 2, 0, 2, 3};
			for (uint32_t k : QUAD)
				indices.push_back(first + k);
		}
	};

	if (t.sortParticles && total > 1 && total <= RA3FXParticleSystem::kMaxParticlesPerSystem)
	{
		static std::vector<std::pair<float, const RA3FXParticle *>> sorted;
		sorted.clear();
		sorted.reserve(total);
		const float dampMean = 0.5f * (t.damping.low + t.damping.high);
		for (size_t i = 0; i < count; ++i)
		{
			for (const RA3FXParticle &p : systems[i]->particles)
			{
				const float age = std::max(0.0f, gpuFrameFloor - p.created);
				const float moved = RA3FXBinary::dampedIntegral(dampMean, age);
				const float dx = (p.position[0] + p.velocity[0] * moved + t.drift[0] * age) - view.eye[0];
				const float dy = (p.position[1] + p.velocity[1] * moved + t.drift[1] * age) - view.eye[1];
				const float dz = (p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age) - view.eye[2];
				sorted.push_back(std::make_pair(dx * dx + dy * dy + dz * dz, &p));
			}
		}
		std::sort(sorted.begin(), sorted.end(),
		          [](const std::pair<float, const RA3FXParticle *> &a, const std::pair<float, const RA3FXParticle *> &b) {
			          return a.first > b.first;
		          });
		for (const auto &sp : sorted)
			emitParticleVertices(*sp.second);
	}
	else
	{
		for (size_t i = 0; i < count; ++i)
			for (const RA3FXParticle &p : systems[i]->particles)
				emitParticleVertices(p);
	}

	if (indices.empty())
		return;

	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT4, offsetof(GpuParticleVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT4, offsetof(GpuParticleVertex, velocity)},
		{"TEXCOORD1", VK8_ATTR_FLOAT2, offsetof(GpuParticleVertex, seed)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(GpuParticleVertex), vertices.data(), (unsigned)vertices.size(),
	              indices.data(), (unsigned)indices.size(), 4);
}
