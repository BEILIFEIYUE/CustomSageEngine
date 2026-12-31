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

#include "W3DDevice/GameClient/RA3/ParticleSystem/CC3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawGpu.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityWavefront.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/PerfStats.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "W3DDevice/GameClient/RA3/RA3WaterRender.h"

#include "gfxprogram.h"

#include <cstddef>
#include <cstdio>

namespace
{

constexpr size_t kWavePointsMost = 1000000;
constexpr float kWaveSpacing = 13.0f;
constexpr float kWaveShoreStep = 20.0f;
constexpr float kWaveTwoPi = 6.28318548f;

bool isPointInWater(float x, float y)
{
	Real waterZ = 0.0f, groundZ = 0.0f;
	return TheTerrainLogic && TheTerrainLogic->isUnderwater(x, y, &waterZ, &groundZ) && waterZ > groundZ;
}

struct DebugWaveRingVertex
{
	float position[3];
	float color[4];
	float uv[2];
};

struct OceanWaveVertex
{
	float position[2];
	float amplitude;
};

struct HouseColorRestoreScope
{
	RA3FXParticleSystemManager &mgr;
	int before;
	HouseColorRestoreScope(RA3FXParticleSystemManager &m, int rgb) : mgr(m), before(m.getHouseColor())
	{
		mgr.setHouseColor(rgb);
	}
	~HouseColorRestoreScope()
	{
		mgr.setHouseColor(before);
	}
};

} // namespace

RA3Render::Xform RA3FXParticleSystem::placeAt(float frame) const
{
	if (history.empty() || frame >= history.back().first)
		return where;
	if (frame <= history.front().first)
		return history.front().second;

	size_t k = history.size() - 1;
	while (k > 1 && history[k - 1].first > frame)
		--k;
	const RA3Render::Xform &a = history[k - 1].second;
	const RA3Render::Xform &b = history[k].second;
	const float fa = history[k - 1].first;
	const float fb = history[k].first;
	const float u = fb > fa ? std::min(1.0f, std::max(0.0f, (frame - fa) / (fb - fa))) : 1.0f;

	RA3Render::Xform x = b;
	for (int i = 0; i < 3; ++i)
		x.t[i] = a.t[i] + (b.t[i] - a.t[i]) * u;

	float dot = 0.0f, len = 0.0f;
	for (int i = 0; i < 4; ++i)
		dot += a.q[i] * b.q[i];
	const float sign = dot < 0.0f ? -1.0f : 1.0f;
	for (int i = 0; i < 4; ++i)
	{
		x.q[i] = a.q[i] * (1.0f - u) + sign * b.q[i] * u;
		len += x.q[i] * x.q[i];
	}
	len = len > 1e-12f ? 1.0f / sqrtf(len) : 1.0f;
	for (int i = 0; i < 4; ++i)
		x.q[i] *= len;
	return x;
}

RA3FXParticleSystemManager &RA3FXParticleSystemManager::instance()
{
	static RA3FXParticleSystemManager s_mgr;
	return s_mgr;
}

float RA3FXParticleSystemManager::waveTime()
{
	static float rate = -1.0f;
	if (rate < 0.0f)
	{
		const char *e = getenv("CSE_RA3_WAVE_TIME_RATE");
		rate = (e && atof(e) > 0.0) ? (float)atof(e) : 2.0f;
	}
	return RA3Render::waterTime() * rate;
}

float RA3FXParticleSystemManager::gpuParticleRate()
{
	static float rate = -1.0f;
	if (rate < 0.0f)
	{
		const char *e = getenv("CSE_RA3_GPU_PARTICLE_RATE");
		rate = (e && atof(e) > 0.0) ? (float)atof(e) : 1.0f;
	}
	return rate;
}

bool RA3FXParticleSystemManager::onGpuClock(const RA3FXParticleSystemTemplate &t)
{
	return t.type == RA3_FXPARTICLE_GPU_PARTICLE;
}

double RA3FXParticleSystemManager::clockOf(const RA3FXParticleSystemTemplate &t) const
{
	return onGpuClock(t) ? m_gpuClock : m_clock;
}

float RA3FXParticleSystemManager::frameOf(const RA3FXParticleSystemTemplate &t) const
{
	return (float)clockOf(t) * RA3FXBinary::kParticleFramesPerSecond;
}

const RA3FXParticleSystemTemplate *RA3FXParticleSystemManager::findTemplate(uint32_t instanceId)
{
	if (!instanceId)
		return nullptr;
	auto it = m_templates.find(instanceId);
	if (it != m_templates.end())
		return it->second.get();

	const Sage::Asset *a = SageAssetManager::findAny(Sage::hash("FXParticleSystemTemplate"), instanceId);
	std::unique_ptr<RA3FXParticleSystemTemplate> t;
	if (a)
	{
		t.reset(CC3FXParticleSystemTemplate::isCC3Asset(*a) ? new CC3FXParticleSystemTemplate() : new RA3Particles::Template());
		t->initFromAsset(*a);
		if (t->renderObject)
		{
			const int velKind = t->velocityModule ? (int)t->velocityModule->getVelocityKind() : 0;
			fprintf(stderr, "[ra3particles] %s: render object, rotation %d, start size %.1f..%.1f %.1f..%.1f %.1f..%.1f, rate x %.1f..%.1f, "
			        "gravity %.3f, drift %.2f %.2f %.2f, velocity %d, damping %.3f..%.3f\n",
			        t->name.c_str(), t->rotationType, t->startSize3[0].low, t->startSize3[0].high,
			        t->startSize3[1].low, t->startSize3[1].high, t->startSize3[2].low, t->startSize3[2].high,
			        t->sizeRate3[0].low, t->sizeRate3[0].high, t->gravity, t->drift[0], t->drift[1], t->drift[2],
			        velKind, t->damping.low, t->damping.high);
		}
		fprintf(stderr, "[ra3particles] %s: %s, effect %s, %s, lifetime %.0f..%.0f, size %.1f..%.1f, burst %.0f every %.0f%s\n",
		        t->name.c_str(), t->drawn ? "drawn" : "not drawn",
		        t->effect.empty() ? t->unknownEffect.c_str() : t->effect.c_str(),
		        t->texture ? t->texture->instanceName() : "no texture",
		        t->lifetime.low, t->lifetime.high, t->size.low, t->size.high,
		        t->burstCount.mean(), t->burstDelay.mean(), t->oneShot ? ", once" : "");
		fflush(stderr);
	}
	const RA3FXParticleSystemTemplate *r = t.get();
	m_templates[instanceId] = std::move(t);
	return r;
}

const RA3FXParticleSystemTemplate *RA3FXParticleSystemManager::findTemplate(const char *name)
{
	return (name && *name) ? findTemplate(Sage::instanceHash(name)) : nullptr;
}

RA3FXParticleSystem *RA3FXParticleSystemManager::findSystem(uint32_t id)
{
	if (!id)
		return nullptr;
	for (auto &s : m_systems)
		if (s && s->id == id)
			return s.get();
	return nullptr;
}

uint32_t RA3FXParticleSystemManager::createSystem(const RA3FXParticleSystemTemplate *t, const RA3Render::Xform &where,
                                                  float delayFrames, float lifeFrames)
{
	if (!t || !t->drawn || m_systems.size() >= kMaxSystems)
		return 0;

	std::unique_ptr<RA3FXParticleSystem> s(new RA3FXParticleSystem());
	static const bool houseOld = getenv("CSE_RA3_HOUSE_PARTICLES_OLD") && getenv("CSE_RA3_HOUSE_PARTICLES_OLD")[0] == '1';
	static const bool houseHsv = getenv("CSE_RA3_HOUSE_HSV") && getenv("CSE_RA3_HOUSE_HSV")[0] == '1';
	if (t->useHouseColor && m_houseColor >= 0 && !houseOld)
	{
		const float rgb[3] = {
			((m_houseColor >> 16) & 0xFF) / 255.0f,
			((m_houseColor >> 8) & 0xFF) / 255.0f,
			(m_houseColor & 0xFF) / 255.0f
		};
		const float v = std::max(rgb[0], std::max(rgb[1], rgb[2]));
		const float sat = houseHsv ? std::max(0.0f, std::min(1.0f, t->houseSaturation)) : t->houseSaturation;
		for (int c = 0; c < 3; ++c)
			s->house[c] = houseHsv ? v - (v - rgb[c]) * sat : (1.0f - sat) + sat * rgb[c];
		s->houseScale = !houseHsv;
	}

	s->id = m_nextId++;
	if (!m_nextId)
		m_nextId = 1;
	s->t = t;
	s->where = where;
	for (int k = 0; k < 3; ++k)
		s->lastAt[k] = where.t[k];
	s->random = 2654435761u * s->id + 977u;
	s->start = s->nextBurst = std::max(0.0f, s->sample(t->initialDelay)) + std::max(0.0f, delayFrames);
	s->lifeLimit = lifeFrames;
	s->cylinderRadius = t->volumeModule ? t->volumeModule->getInitialCylinderRadius() : 0.0f;

	t->wind.initSystemState(*s);
	if (t->drawModule)
		t->drawModule->onSystemCreated(*s);

	const uint32_t id = s->id;
	static const bool logMade = getenv("CSE_RA3_PARTICLES") && getenv("CSE_RA3_PARTICLES")[0] == '2';
	if (logMade)
	{
		fprintf(stderr, "[ra3particles] t=%.1f made %s #%u at %.0f %.0f %.0f\n",
		        m_clock, t->name.c_str(), (unsigned)id, where.t[0], where.t[1], where.t[2]);
		fflush(stderr);
	}

	m_systems.push_back(std::move(s));
	++m_totalSystemsCreated;

	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *hitLifeOldEnv = getenv("CSE_RA3_HIT_PARTICLE_LIFE_OLD");
	if (!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1') && t->slaveId)
	{
		if (!t->slaveLooked)
		{
			t->slaveLooked = true;
			t->slave = findTemplate(t->slaveId);
			if (t->slave == t)
				t->slave = nullptr;
		}
		if (t->slave && m_systems.size() < kMaxSystems)
		{
			RA3Render::Xform slaveAt = where;
			float worldOff[3];
			RA3Render::qrot(where.q, t->slaveOffset, worldOff);
			for (int k = 0; k < 3; ++k)
				slaveAt.t[k] += worldOff[k];
			const uint32_t slaveSysId = createSystem(t->slave, slaveAt, delayFrames, lifeFrames);
			if (RA3FXParticleSystem *master = findSystem(id))
				master->slave = slaveSysId;
		}
	}
	return id;
}

void RA3FXParticleSystemManager::moveSystem(uint32_t id, const RA3Render::Xform &where)
{
	if (RA3FXParticleSystem *s = findSystem(id))
		s->where = where;
}

void RA3FXParticleSystemManager::stopSystem(uint32_t id)
{
	if (RA3FXParticleSystem *s = findSystem(id))
	{
		s->stopped = true;
		// (perf) getenv is slow on Windows: read once; env vars are start-up settings
		static const char *hitLifeOldEnv = getenv("CSE_RA3_HIT_PARTICLE_LIFE_OLD");
		if (!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1') && s->slave)
		{
			if (RA3FXParticleSystem *sl = findSystem(s->slave))
				sl->stopped = true;
		}
	}
}

void RA3FXParticleSystemManager::pauseSystem(uint32_t id, bool paused)
{
	if (RA3FXParticleSystem *s = findSystem(id))
		s->paused = paused;
}

void RA3FXParticleSystemManager::scaleSystem(uint32_t id, const float velocity[3], float count)
{
	if (RA3FXParticleSystem *s = findSystem(id))
	{
		for (int k = 0; k < 3; ++k)
			s->velocityScale[k] = velocity[k];
		s->countScale = count;
	}
}

bool RA3FXParticleSystemManager::isAlive(uint32_t id)
{
	return findSystem(id) != nullptr;
}

void RA3FXParticleSystemManager::setSystemTarget(uint32_t id, const float targetPos[3])
{
	if (RA3FXParticleSystem *s = findSystem(id))
	{
		s->aimed = true;
		for (int k = 0; k < 3; ++k)
			s->target[k] = targetPos[k];
	}
}

void RA3FXParticleSystemManager::emitParticle(RA3FXParticleSystem &s, float createdFrame)
{
	const RA3FXParticleSystemTemplate &t = *s.t;
	if (s.particles.size() >= RA3FXParticleSystem::kMaxParticlesPerSystem)
		return;

	float pos[3] = {0.0f, 0.0f, 0.0f};
	float vel[3] = {0.0f, 0.0f, 0.0f};

	if (t.volumeModule)
	{
		if (!t.volumeModule->samplePosition(s, pos))
			return;
	}
	if (t.velocityModule)
		t.velocityModule->sampleVelocity(s, t.volumeModule.get(), pos, vel);
	for (int k = 0; k < 3; ++k)
		vel[k] *= s.velocityScale[k];		// (6BB0A0, E1)

	RA3FXParticle p;
	float wp[3], wv[3];
	RA3Render::qrot(s.where.q, pos, wp);
	RA3Render::qrot(s.where.q, vel, wv);
	for (int k = 0; k < 3; ++k)
	{
		p.position[k] = wp[k] + s.where.t[k];
		p.velocity[k] = wv[k];
	}

	if (t.trail && t.attachToBone)
	{
		for (int k = 0; k < 3; ++k)
		{
			p.position[k] = pos[k];
			p.velocity[k] = vel[k];
		}
	}

	p.life = std::max(1.0f, s.sample(t.lifetime));
	static const float lifeFactor = getenv("CSE_RA3_PARTICLE_LIFE") ? (float)atof(getenv("CSE_RA3_PARTICLE_LIFE")) : 1.0f;
	if (lifeFactor > 0.0f)
		p.life *= lifeFactor;
	p.created = createdFrame;
	p.seed = s.rand01() * 16.0f;

	static const bool particleParityOld = getenv("CSE_RA3_PARTICLE_PARITY_OLD") && getenv("CSE_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	if (!particleParityOld && (t.startSizeRate.low != 0.0f || t.startSizeRate.high != 0.0f))
	{
		p.sizeBonus = s.startSizeBonus;
		s.startSizeBonus = std::min(500.0f, std::max(0.0f, s.startSizeBonus + s.sample(t.startSizeRate)));
	}

	if (t.wave && t.velocityModule && t.velocityModule->isWavefront())
	{
		static_cast<const RA3FXParticleVelocityWavefront *>(t.velocityModule.get())->emitWavefront(s, p.position);
		return;
	}

	s.particles.push_back(p);
}

bool RA3FXParticleSystemManager::updateSystem(RA3FXParticleSystem &s, float dtFrames, float clockFrame)
{
	const RA3FXParticleSystemTemplate &t = *s.t;
	static const bool freshOld = getenv("CSE_RA3_FRESH_OLD") && getenv("CSE_RA3_FRESH_OLD")[0] == '1';
	if (s.fresh)
	{
		s.fresh = false;
		if (!freshOld)
			dtFrames = 0.0f;
	}
	s.age += dtFrames;
	if (s.paused && s.nextBurst < s.age)
		s.nextBurst = s.age;

	static const bool spreadOld = getenv("CSE_RA3_EMIT_SPREAD_OLD") && getenv("CSE_RA3_EMIT_SPREAD_OLD")[0] == '1';
	const float now[3] = {s.where.t[0], s.where.t[1], s.where.t[2]};
	const float moved[3] = {now[0] - s.lastAt[0], now[1] - s.lastAt[1], now[2] - s.lastAt[2]};
	const bool spread = !spreadOld && dtFrames > 0.0f && !(t.trail && t.attachToBone) &&
	                    (moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2] < 300.0f * 300.0f);
	const float before = s.age - dtFrames;

	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *hitLifeOldEnv = getenv("CSE_RA3_HIT_PARTICLE_LIFE_OLD");
	const bool hitLifeNew = !(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
	const bool allowInitialBurstOnStop = hitLifeNew && s.stopped && s.bursts == 0 && s.nextBurst <= s.age;

	if ((!s.stopped || allowInitialBurstOnStop) && !s.paused && t.drawn)
	{
		if (t.volumeModule && dtFrames > 0.0f)
		{
			static const bool delayRadiusOld = getenv("CSE_RA3_PARTICLE_DELAY_RADIUS_OLD") && getenv("CSE_RA3_PARTICLE_DELAY_RADIUS_OLD")[0] == '1';
			float activeDt = dtFrames;
			if (!delayRadiusOld)
			{
				const float activeStart = std::max(before, s.start);
				const float activeEnd = t.systemLifetime > 0.0f ? std::min(s.age, s.start + t.systemLifetime) : s.age;
				activeDt = std::max(0.0f, activeEnd - activeStart);
			}
			if (activeDt > 0.0f)
				t.volumeModule->updateVolume(s, activeDt);
		}

		while (s.nextBurst <= s.age && !(t.oneShot && s.bursts > 0) &&
		       (t.systemLifetime <= 0.0f || s.nextBurst < s.start + t.systemLifetime))
		{
			const int whole = (int)floorf(s.sample(t.burstCount) + 0.5f);
			const int count = s.countScale == 1.0f ? whole : (int)(whole * s.countScale);		// (6BF1F0, E1 + E2: cut, not rounded)
			const float created = clockFrame - (s.age - s.nextBurst);
			if (spread)
			{
				const float f = std::max(0.0f, std::min(1.0f, (s.nextBurst - before) / dtFrames));
				for (int k = 0; k < 3; ++k)
					s.where.t[k] = s.lastAt[k] + moved[k] * f;
			}

			static const bool aboveGround = !getenv("CSE_RA3_ABOVE_GROUND_ONLY") || getenv("CSE_RA3_ABOVE_GROUND_ONLY")[0] != '0';
			const bool skip = aboveGround && t.aboveGroundOnly && isPointInWater(s.where.t[0], s.where.t[1]);
			if (s.bursts == 0 && !skip && t.emitterSound && TheAudio)
			{
				AudioEventRTS sound(AsciiString(t.emitterSound->instanceName()));
				const Coord3D pos = {s.where.t[0], s.where.t[1], s.where.t[2]};
				sound.setPosition(&pos);
				TheAudio->addAudioEvent(&sound);
			}
			for (int i = 0; i < count && i < 512 && !skip; ++i)
			{
				emitParticle(s, created);
				++m_totalParticlesEmitted;
			}
			++s.bursts;
			s.nextBurst += std::max(1.0f, s.sample(t.burstDelay));
			if (allowInitialBurstOnStop)
				break;
		}
	}

	for (int k = 0; k < 3; ++k)
		s.where.t[k] = s.lastAt[k] = now[k];

	// SwarmDraw step (when FXParticleDrawSwarm is active)
	if (t.swarm)
	{
		s.swarmSteps += dtFrames;
		for (; s.swarmSteps >= 1.0f; s.swarmSteps -= 1.0f)
		{
			for (RA3FXParticle &p : s.particles)
			{
				for (int k = 0; k < 3; ++k)
				{
					p.velocity[k] += t.swarmAttract * (s.where.t[k] - p.position[k]);
					p.position[k] += p.velocity[k];
				}
			}
		}
	}

	// Polymorphic Physics step (FXParticleSwarmPhysics non-swarm / FXParticleDefaultPhysics @Swirly)
	if (t.physicsModule)
		t.physicsModule->stepSystem(s, dtFrames, clockFrame);

	// FXParticleWind step
	t.wind.stepSystem(s, dtFrames, clockFrame);

	// Polymorphic Event modules (FXParticleEventLife / FXParticleEventCollision)
	if (!t.eventModules.empty())
	{
		const int houseRGB = s.houseScale
			? (((int)std::min(255.0f, std::max(0.0f, s.house[0] * 255.0f)) << 16) |
			   ((int)std::min(255.0f, std::max(0.0f, s.house[1] * 255.0f)) << 8) |
			   (int)std::min(255.0f, std::max(0.0f, s.house[2] * 255.0f)))
			: -1;
		for (size_t ei = 0; ei < t.eventModules.size() && ei < 8; ++ei)
			t.eventModules[ei]->evaluateSystem(s, ei, clockFrame, houseRGB, m_pendingEventFX);
	}

	// Retire dead particles (and stop their PerParticleAttachedSystem)
	size_t keep = 0;
	for (size_t i = 0; i < s.particles.size(); ++i)
	{
		if (clockFrame - s.particles[i].created < s.particles[i].life)
			s.particles[keep++] = s.particles[i];
		else if (s.particles[i].attached)
			stopSystem(s.particles[i].attached);
	}
	s.particles.resize(keep);

	if (s.lifeLimit > 0.0f && s.age >= s.start + s.lifeLimit)
		s.stopped = true;
	const bool emitting = !s.stopped && t.drawn && !(t.oneShot && s.bursts > 0) &&
	                      (t.systemLifetime <= 0.0f || s.age < s.start + t.systemLifetime);
	return emitting || !s.particles.empty();
}

void RA3FXParticleSystemManager::attachSystems()
{
	const size_t n = m_systems.size();
	for (size_t i = 0; i < n; ++i)
	{
		RA3FXParticleSystem *sp = m_systems[i].get();
		const RA3FXParticleSystemTemplate &t = *sp->t;
		if (t.slaveId)
		{
			if (!t.slaveLooked)
			{
				t.slaveLooked = true;
				t.slave = findTemplate(t.slaveId);
				if (t.slave == &t)
					t.slave = nullptr;
			}
			if (t.slave)
			{
				RA3Render::Xform slaveAt = sp->where;
				float worldOff[3];
				RA3Render::qrot(sp->where.q, t.slaveOffset, worldOff);
				for (int k = 0; k < 3; ++k)
					slaveAt.t[k] += worldOff[k];
				if (sp->stopped)
				{
					if (sp->slave)
						stopSystem(sp->slave);
				}
				else
				{
					if (!sp->slave)
					{
						const int rgb = sp->houseScale
							? (((int)std::min(255.0f, std::max(0.0f, sp->house[0] * 255.0f)) << 16) |
							   ((int)std::min(255.0f, std::max(0.0f, sp->house[1] * 255.0f)) << 8) |
							   (int)std::min(255.0f, std::max(0.0f, sp->house[2] * 255.0f)))
							: -1;
						HouseColorRestoreScope hc(*this, rgb);
						sp->slave = createSystem(t.slave, slaveAt, 0.0f, sp->lifeLimit);
					}
					else
					{
						moveSystem(sp->slave, slaveAt);
					}
					if (sp->slave)
						pauseSystem(sp->slave, sp->paused);
				}
			}
		}

		if (!t.attachedId)
			continue;
		if (!t.attachedLooked)
		{
			t.attachedLooked = true;
			t.attached = findTemplate(t.attachedId);
			if (t.attached == &t)
				t.attached = nullptr;
		}
		if (!t.attached)
			continue;
		for (size_t pi = 0; pi < sp->particles.size(); ++pi)
		{
			RA3Render::Xform at;
			memcpy(at.t, sp->particles[pi].position, sizeof(at.t));
			if (!sp->particles[pi].attached)
				sp->particles[pi].attached = createSystem(t.attached, at);
			else
				moveSystem(sp->particles[pi].attached, at);
		}
	}
}

void RA3FXParticleSystemManager::addLegacyWavefrontRing(const float center[2], float radius0, float speed,
                                                        float amplitude, float created, float phase)
{
	if (m_wavefronts.size() >= 8000)
		return;
	Wavefront w;
	w.center[0] = center[0];
	w.center[1] = center[1];
	w.radius0 = radius0;
	w.speed = speed;
	w.amplitude = amplitude;
	w.created = created;
	w.phase = phase;
	m_wavefronts.push_back(w);
}

uint32_t RA3FXParticleSystemManager::addWavePoint(const WavePoint &w)
{
	if (!m_waveFree.empty())
	{
		const uint32_t i = m_waveFree.back();
		m_waveFree.pop_back();
		m_wavePoints[i] = w;
		return i;
	}
	m_wavePoints.push_back(w);
	return (uint32_t)(m_wavePoints.size() - 1);
}

void RA3FXParticleSystemManager::freeWavePoint(uint32_t i)
{
	m_wavePoints[i].amplitude = 0.0f;
	m_waveFree.push_back(i);
}

void RA3FXParticleSystemManager::scheduleWavePoint(uint32_t i, bool shore, float now)
{
	const WavePoint &w = m_wavePoints[i];
	const float speed = sqrtf(w.velocity[0] * w.velocity[0] + w.velocity[1] * w.velocity[1]);
	const float arcRate = w.angle * speed;
	if (!(arcRate > 0.0f))
		return;
	const float splitAge = kWaveSpacing / arcRate;
	if (shore)
	{
		const float stepAge = kWaveShoreStep / speed;
		const float step[2] = {w.velocity[0] / speed * kWaveShoreStep, w.velocity[1] / speed * kWaveShoreStep};
		const float age = now - w.created;
		float x = w.start[0] + w.velocity[0] * age;
		float y = w.start[1] + w.velocity[1] * age;
		float at = age + stepAge;
		if (isPointInWater(x, y) && splitAge > at)
		{
			x += step[0];
			y += step[1];
			bool splits = false;
			while (isPointInWater(x, y))
			{
				x += step[0];
				y += step[1];
				splits = splitAge <= at + stepAge;
				at += stepAge;
				if (splits)
					break;
			}
			if (!splits)
			{
				m_waveShores.push(WaveEvent(w.created + at - stepAge, i));
				return;
			}
		}
	}
	m_waveSplits.push(WaveEvent(w.created + splitAge, i));
}

void RA3FXParticleSystemManager::emitWaveCircle(const float center[3], float radius, float amplitude, float speed, float now)
{
	if (!(amplitude > 0.0f) || !(speed > 0.0f))
		return;
	int n = std::max(1, (int)(kWaveTwoPi * radius * 0.07692308f));
	n = (int)std::min((size_t)n, kWavePointsMost - std::min(kWavePointsMost, liveWavePoints()));
	const float angle = 1.0f / (float)std::max(1, n) * kWaveTwoPi;
	const float created = now - radius / speed;
	for (int j = 0; j < n; ++j)
	{
		WavePoint w;
		w.start[0] = center[0];
		w.start[1] = center[1];
		w.velocity[0] = cosf(j * angle) * speed;
		w.velocity[1] = sinf(j * angle) * speed;
		w.amplitude = amplitude;
		w.created = created;
		w.angle = angle;
		scheduleWavePoint(addWavePoint(w), false, now);
	}
}

void RA3FXParticleSystemManager::emitWaveLine(const float center[3], const float q[4], float width,
                                              float lineAngle, float amplitude, float speed, float now)
{
	if (!(amplitude > 0.0f) || !(speed > 0.0f))
		return;
	const float localDir[3] = {cosf(lineAngle), sinf(lineAngle), 0.0f};
	float worldDir[3];
	RA3Render::qrot(q, localDir, worldDir);
	float dirLen = sqrtf(worldDir[0] * worldDir[0] + worldDir[1] * worldDir[1]);
	if (dirLen < 1e-4f)
	{
		worldDir[0] = localDir[0];
		worldDir[1] = localDir[1];
		dirLen = 1.0f;
	}
	const float dx = worldDir[0] / dirLen;
	const float dy = worldDir[1] / dirLen;
	const float px = -dy, py = dx;
	int n = std::max(1, (int)ceilf(width / kWaveSpacing) + 1);
	n = (int)std::min((size_t)n, kWavePointsMost - std::min(kWavePointsMost, liveWavePoints()));
	for (int j = 0; j < n; ++j)
	{
		const float u = n > 1 ? ((float)j / (float)(n - 1) - 0.5f) * width : 0.0f;
		WavePoint w;
		w.start[0] = center[0] + px * u;
		w.start[1] = center[1] + py * u;
		w.velocity[0] = dx * speed;
		w.velocity[1] = dy * speed;
		w.amplitude = -amplitude;
		w.created = now;
		w.angle = 0.0f;
		m_waveEnds.push(WaveEvent(now + 18.0f, addWavePoint(w)));
	}
}

void RA3FXParticleSystemManager::updateWavePoints(float now)
{
	while (!m_waveSplits.empty() && m_waveSplits.top().first <= now)
	{
		const uint32_t i = m_waveSplits.top().second;
		m_waveSplits.pop();
		if (i >= m_wavePoints.size() || m_wavePoints[i].amplitude == 0.0f)
			continue;
		const float third = m_wavePoints[i].amplitude * 0.33333334f;
		if (third < 0.1f || liveWavePoints() >= kWavePointsMost)
		{
			freeWavePoint(i);
			continue;
		}
		m_wavePoints[i].amplitude = third;
		m_wavePoints[i].angle *= 0.33333334f;
		scheduleWavePoint(i, true, now);
		for (int side = 0; side < 2; ++side)
		{
			WavePoint c = m_wavePoints[i];
			const float a = side ? -c.angle : c.angle;
			const float ca = cosf(a), sa = sinf(a);
			const float vx = c.velocity[0], vy = c.velocity[1];
			c.velocity[0] = vx * ca - vy * sa;
			c.velocity[1] = vy * ca + vx * sa;
			scheduleWavePoint(addWavePoint(c), true, now);
		}
	}
	while (!m_waveEnds.empty() && m_waveEnds.top().first <= now)
	{
		const uint32_t i = m_waveEnds.top().second;
		m_waveEnds.pop();
		if (i < m_wavePoints.size() && m_wavePoints[i].amplitude != 0.0f)
			freeWavePoint(i);
	}
	while (!m_waveShores.empty() && m_waveShores.top().first <= now)
	{
		const float when = m_waveShores.top().first;
		const uint32_t i = m_waveShores.top().second;
		m_waveShores.pop();
		if (i >= m_wavePoints.size() || m_wavePoints[i].amplitude == 0.0f)
			continue;
		WavePoint &w = m_wavePoints[i];
		const float age = when - w.created;
		const float d[2] = {w.velocity[0] * age, w.velocity[1] * age};
		Coord3D normal = {0.0f, 0.0f, 1.0f};
		if (TheTerrainLogic)
			TheTerrainLogic->getGroundHeight(w.start[0] + d[0], w.start[1] + d[1], &normal);
		if (normal.z < 0.999f)
		{
			const float len = sqrtf(normal.x * normal.x + normal.y * normal.y);
			const float nx = len > 0.0f ? normal.x / len : 0.0f;
			const float ny = len > 0.0f ? normal.y / len : 0.0f;
			const float k = 2.0f * (nx * d[0] + ny * d[1]);
			w.start[0] += nx * k;
			w.start[1] += ny * k;
			const float kv = 2.0f * (nx * w.velocity[0] + ny * w.velocity[1]);
			w.velocity[0] = (w.velocity[0] - nx * kv) * 0.75f;
			w.velocity[1] = (w.velocity[1] - ny * kv) * 0.75f;
			w.amplitude *= 1.25f;
		}
		scheduleWavePoint(i, false, now);
	}
}

void RA3FXParticleSystemManager::stepAndRender(CameraClass *camera, EventFXCallback onEventFX,
                                               PostSceneFXCallback onPostSceneFX, bool hasExtraVisuals)
{
	if (!camera || !RA3Render::ready())
		return;

	const uint32_t nowMs = (uint32_t)RA3Render::clientMilliseconds();
	double dt = m_hasTick ? std::min(0.25, (nowMs - m_lastTick) / 1000.0) : 0.0;
	m_lastTick = nowMs;
	m_hasTick = true;

	static const bool logicClock = getenv("CSE_RA3_LOGIC_CLOCK") && getenv("CSE_RA3_LOGIC_CLOCK")[0] == '1';
	if (logicClock && TheGameLogic)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		dt = (m_logicFrameKnown && frame >= m_lastLogicFrame)
			? (frame - m_lastLogicFrame) / (double)LOGICFRAMES_PER_SECOND
			: 0.0;
		m_lastLogicFrame = frame;
		m_logicFrameKnown = true;
	}

	m_clock += dt;
	m_gpuClock += dt * gpuParticleRate();
	const float dtFrames = (float)(dt * RA3FXBinary::kParticleFramesPerSecond);
	updateWavePoints(waveTime());

	for (const auto &s : m_systems)
	{
		if (s->t->trail && s->t->attachToBone)
		{
			const float frame = frameOf(*s->t);
			if (s->history.empty() || s->history.back().first < frame)
				s->history.push_back(std::make_pair(frame, s->where));
			size_t old = 0;
			while (old + 2 < s->history.size() && s->history[old + 1].first < frame - s->t->trailLife - 2.0f)
				++old;
			if (old)
				s->history.erase(s->history.begin(), s->history.begin() + old);
		}
	}

	{
		PerfStats::PartScope perf(PerfStats::PART_PARTICLE_UPDATE);
		size_t keep = 0;
		for (size_t i = 0; i < m_systems.size(); ++i)
		{
			const float sysDt = onGpuClock(*m_systems[i]->t) ? dtFrames * gpuParticleRate() : dtFrames;
			if (updateSystem(*m_systems[i], sysDt, frameOf(*m_systems[i]->t)))
				m_systems[keep++] = std::move(m_systems[i]);
			else if (m_systems[i]->slave)
				stopSystem(m_systems[i]->slave);
		}
		m_systems.resize(keep);
	}

	if (!m_pendingEventFX.empty())
	{
		std::vector<RA3FXPendingEventFX> fired;
		fired.swap(m_pendingEventFX);
		if (onEventFX)
		{
			for (const RA3FXPendingEventFX &pfx : fired)
				onEventFX(pfx.fxListId, pfx.where, pfx.houseRGB);
		}
	}

	attachSystems();

	if (m_systems.empty() && !hasExtraVisuals)
	{
		RA3Render::setPointLights(std::vector<RA3Render::PointLight>());
		return;
	}

	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	view.time = (float)m_clock;
	RA3Render::Mat viewMat, proj;
	RA3TerrainRender::cameraMatrices(camera, viewMat, proj);
	const RA3Render::Mat projInverse = proj.inverse();

	static std::vector<const RA3FXParticleSystem *> order;
	order.clear();
	for (const auto &s : m_systems)
		if (!s->t->invisible)
			order.push_back(s.get());

	std::stable_sort(order.begin(), order.end(),
	                 [](const RA3FXParticleSystem *a, const RA3FXParticleSystem *b) {
		                 return a->t->sortLevel < b->t->sortLevel;
	                 });
	{
		std::map<const RA3FXParticleSystemTemplate *, size_t> first;
		for (size_t i = 0; i < order.size();)
		{
			size_t end = i;
			while (end < order.size() && order[end]->t->sortLevel == order[i]->t->sortLevel)
				++end;
			if (end - i > 1)
			{
				first.clear();
				for (size_t k = i; k < end; ++k)
					first.insert(std::make_pair(order[k]->t, k));
				std::stable_sort(order.begin() + i, order.begin() + end,
				                 [&first](const RA3FXParticleSystem *a, const RA3FXParticleSystem *b) {
					                 return first[a->t] < first[b->t];
				                 });
			}
			i = end;
		}
	}

	unsigned particles = 0, draws = 0;
	const unsigned long long softDepth = RA3WaterRender::sceneDepth(camera);
	view.depthTexture = softDepth;

	static const char *lightMode = getenv("CSE_RA3_LIGHTSOURCE") ? getenv("CSE_RA3_LIGHTSOURCE") : "";
	static const bool lightSprites = _stricmp(lightMode, "sprite") == 0;
	static const bool lightsOff = _stricmp(lightMode, "off") == 0;
	static std::vector<RA3Render::PointLight> lights;
	lights.clear();

	for (size_t i = 0; i < order.size();)
	{
		size_t end = i + 1;
		while (end < order.size() && order[end]->t == order[i]->t &&
		       !memcmp(order[end]->house, order[i]->house, sizeof(order[i]->house)) &&
		       order[end]->houseScale == order[i]->houseScale)
		{
			++end;
		}

		const RA3FXParticleSystemTemplate &t = *order[i]->t;
		if (t.bin != RA3_FXBIN_SCENE)
		{
			i = end;
			continue;
		}
		if (t.lightSource && !lightSprites)
		{
			if (!lightsOff && t.drawModule)
			{
				for (size_t k = i; k < end; ++k)
					t.drawModule->collectLights(*order[k], frameOf(t), lights);
			}
			i = end;
			continue;
		}
		if (t.drawable)
		{
			unsigned budget = 400;
			if (t.drawModule)
			{
				for (size_t k = i; k < end && budget > 0; ++k)
				{
					const unsigned n = t.drawModule->drawSingleBudgeted(*order[k], frameOf(t), view, budget);
					budget -= n;
					particles += n;
				}
			}
			++draws;
			i = end;
			continue;
		}
		if (t.lightSource && lightSprites)
		{
			view.time = (float)clockOf(t);
			RA3FXParticleDrawGpu::renderGpuQuadBatch(&order[i], end - i, view, viewMat, proj, projInverse, softDepth);
			view.time = (float)m_clock;
		}
		else if (t.drawModule)
		{
			const RA3FXParticleDrawKind dk = t.drawModule->getDrawKind();
			if (dk == RA3_FXDRAW_GPU || dk == RA3_FXDRAW_DEFAULT)
				view.time = (float)clockOf(t);
			t.drawModule->drawBatch(&order[i], end - i, view, viewMat, proj, projInverse, frameOf(t), softDepth);
			view.time = (float)m_clock;
		}
		++draws;
		for (size_t k = i; k < end; ++k)
			particles += (unsigned)order[k]->particles.size();
		i = end;
	}

	view.depthTexture = 0;
	RA3Render::setPointLights(lights);

	if (onPostSceneFX)
		onPostSceneFX(view, m_clock);

	// PostFX_Distortion pass
	static const bool distortion = !getenv("CSE_RA3_DISTORTION") || getenv("CSE_RA3_DISTORTION")[0] != '0';
	static std::vector<const RA3FXParticleSystem *> distorters;
	distorters.clear();
	for (const RA3FXParticleSystem *s : order)
		if (s->t->bin == RA3_FXBIN_DISTORTION && !s->particles.empty())
			distorters.push_back(s);

	unsigned width = 0, height = 0;
	if (distortion && !distorters.empty() && RA3Render::sceneSize(view, width, height) && width && height)
	{
		if (width != m_distortWidth || height != m_distortHeight)
		{
			RA3Render::destroyTexture(m_distortScene);
			RA3Render::destroyTexture(m_distortOffsets);
			m_distortScene = RA3Render::createLinearTarget(width, height);
			m_distortOffsets = RA3Render::createFloatTarget(width, height);
			m_distortWidth = width;
			m_distortHeight = height;
		}
		RA3Render::View target = view;
		target.x = target.y = target.width = target.height = 0;
		if (m_distortScene && m_distortOffsets && RA3Render::copyScene(view, m_distortScene) &&
		    RA3Render::beginTarget(m_distortOffsets, 0xFF8080FFu))
		{
			for (size_t i = 0; i < distorters.size();)
			{
				size_t end = i + 1;
				while (end < distorters.size() && distorters[end]->t == distorters[i]->t)
					++end;
				const RA3FXParticleSystemTemplate &dtpl = *distorters[i]->t;
				if (dtpl.drawable)
				{
					unsigned budget = 400;
					if (dtpl.drawModule)
					{
						for (size_t k = i; k < end && budget > 0; ++k)
							budget -= dtpl.drawModule->drawSingleBudgeted(*distorters[k], frameOf(dtpl), target, budget);
					}
				}
				else
				{
					target.time = (float)clockOf(dtpl);
					RA3FXParticleDrawGpu::renderGpuQuadBatch(&distorters[i], end - i, target, viewMat, proj, projInverse, 0);
				}
				i = end;
			}
			RA3Render::endTarget();

			static const RA3Render::Attribute QUAD[] = {
				{"POSITION0", VK8_ATTR_FLOAT3, 0},
				{"TEXCOORD0", VK8_ATTR_FLOAT2, 3 * sizeof(float)}
			};
			static const float quad[4][5] = {{-1, 1, 0, 0, 0}, {1, 1, 0, 1, 0}, {-1, -1, 0, 0, 1}, {1, -1, 0, 1, 1}};
			static const uint16_t corners[6] = {0, 1, 2, 2, 1, 3};
			RA3Render::EffectDraw fx;
			if (fx.begin("PostFX_Distortion", "Default_M", view))
			{
				fx.texture("PostEffect.FrameBufferTexture", m_distortScene);
				fx.texture("PostEffect.Distortion.DistortionOffsetTexture", m_distortOffsets);
				fx.drawClient(QUAD, 2, 5 * sizeof(float), quad, 4, corners, 6, 2);
			}
		}
	}

	// Debug wave ring visualization (CSE_RA3_WAVE_SHOW=<height>)
	static const float showWaves = getenv("CSE_RA3_WAVE_SHOW") ? (float)atof(getenv("CSE_RA3_WAVE_SHOW")) : -1e9f;
	if (showWaves > -1e8f && !m_wavefronts.empty())
	{
		static std::vector<DebugWaveRingVertex> vertices;
		static std::vector<uint32_t> indices;
		vertices.clear();
		indices.clear();
		const float now = waveTime();
		for (size_t i = 0; i < m_wavefronts.size() && vertices.size() < 60000; i += 4)
		{
			const Wavefront &w = m_wavefronts[i];
			const float radius = w.radius0 + w.speed * std::max(0.0f, now - w.created);
			const uint32_t first = (uint32_t)vertices.size();
			for (int k = 0; k <= 32; ++k)
			{
				const float a = 6.2831853f * k / 32;
				for (int e = 0; e < 2; ++e)
				{
					DebugWaveRingVertex v = {
						{w.center[0] + (radius + e * 2) * cosf(a), w.center[1] + (radius + e * 2) * sinf(a), showWaves},
						{1.0f, 0.2f, 0.2f, 1.0f},
						{0.5f, 0.5f}
					};
					vertices.push_back(v);
				}
			}
			for (int k = 0; k < 32; ++k)
			{
				const uint32_t q = first + 2 * k;
				const uint32_t quad[6] = {q, q + 1, q + 2, q + 1, q + 3, q + 2};
				indices.insert(indices.end(), quad, quad + 6);
			}
		}
		RA3Render::EffectDraw fx;
		if (!indices.empty() && fx.begin("Trail", "Default", view))
		{
			fx.define("Draw.ShaderType", (float)RA3_FXSHADER_ADDITIVE);
			fx.texture("Particle.Draw.Texture", RA3Render::solidTexture(0xFFFFFFFFu));
			static const RA3Render::Attribute ATTRIBUTES[] = {
				{"POSITION0", VK8_ATTR_FLOAT3, offsetof(DebugWaveRingVertex, position)},
				{"COLOR0", VK8_ATTR_FLOAT4, offsetof(DebugWaveRingVertex, color)},
				{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(DebugWaveRingVertex, uv)},
			};
			fx.drawClient(ATTRIBUTES, 3, sizeof(DebugWaveRingVertex), vertices.data(), (unsigned)vertices.size(),
			              indices.data(), (unsigned)indices.size(), 4);
		}
	}

	static const bool logSystems = getenv("CSE_RA3_PARTICLES") && getenv("CSE_RA3_PARTICLES")[0] == '1';
	static double lastLog = 0.0;
	if (logSystems && m_clock - lastLog >= 2.0)
	{
		lastLog = m_clock;
		for (const RA3FXParticleSystem *s : order)
		{
			const RA3FXParticle *p = s->particles.empty() ? nullptr : &s->particles.back();
			fprintf(stderr, "[ra3particles] t=%.1f %s #%u: %u particles, age %.0f, bursts %u%s, at %.0f %.0f %.0f; newest at %.0f %.0f %.0f v %.2f %.2f %.2f\n",
			        m_clock, s->t->name.c_str(), (unsigned)s->id, (unsigned)s->particles.size(), s->age, s->bursts,
			        s->stopped ? " (stopped)" : "", s->where.t[0], s->where.t[1], s->where.t[2],
			        p ? p->position[0] : 0.0f, p ? p->position[1] : 0.0f, p ? p->position[2] : 0.0f,
			        p ? p->velocity[0] : 0.0f, p ? p->velocity[1] : 0.0f, p ? p->velocity[2] : 0.0f);
		}
		fflush(stderr);
	}
	if (m_drawnLogged < 3 && particles)
	{
		++m_drawnLogged;
		fprintf(stderr, "[ra3particles] %u systems, %u particles drawn (%u draws)\n",
		        (unsigned)order.size(), particles, draws);
		fflush(stderr);
	}
}

void RA3FXParticleSystemManager::renderReflection(const RA3Render::View &mirrored,
                                                  const RA3Render::Mat &viewMat,
                                                  const RA3Render::Mat &proj)
{
	static const bool off = getenv("CSE_RA3_REFLECT_PARTICLES") && getenv("CSE_RA3_REFLECT_PARTICLES")[0] == '0';
	if (off || m_systems.empty() || !RA3Render::ready())
		return;

	static std::vector<const RA3FXParticleSystem *> order;
	order.clear();
	for (const auto &s : m_systems)
	{
		if (s && !s->t->invisible && s->t->bin == RA3_FXBIN_SCENE && !s->t->lightSource && !s->particles.empty())
			order.push_back(s.get());
	}
	if (order.empty())
		return;

	std::stable_sort(order.begin(), order.end(),
	                 [](const RA3FXParticleSystem *a, const RA3FXParticleSystem *b) {
		                 if (a->t->sortLevel != b->t->sortLevel)
			                 return a->t->sortLevel < b->t->sortLevel;
		                 return a->t < b->t;
	                 });

	RA3Render::View view = mirrored;
	view.time = (float)m_clock;
	view.depthTexture = 0;
	const RA3Render::Mat projInverse = proj.inverse();
	unsigned budget = 200;

	for (size_t i = 0; i < order.size();)
	{
		size_t end = i + 1;
		while (end < order.size() && order[end]->t == order[i]->t &&
		       !memcmp(order[end]->house, order[i]->house, sizeof(order[i]->house)) &&
		       order[end]->houseScale == order[i]->houseScale)
		{
			++end;
		}
		const RA3FXParticleSystemTemplate &t = *order[i]->t;
		if (t.drawable)
		{
			if (t.drawModule)
			{
				for (size_t k = i; k < end && budget > 0; ++k)
					budget -= t.drawModule->drawSingleBudgeted(*order[k], frameOf(t), view, budget);
			}
		}
		else if (t.drawModule)
		{
			const RA3FXParticleDrawKind dk = t.drawModule->getDrawKind();
			if (dk == RA3_FXDRAW_GPU || dk == RA3_FXDRAW_DEFAULT)
				view.time = (float)clockOf(t);
			t.drawModule->drawBatch(&order[i], end - i, view, viewMat, proj, projInverse, frameOf(t), 0);
			view.time = (float)m_clock;
		}
		i = end;
	}
}

void RA3FXParticleSystemManager::drawDisplacement(const RA3Render::Mat &toTarget, float texel)
{
	if (!RA3Render::ready() || texel <= 0.0f)
		return;

	static const float spacing = (getenv("CSE_RA3_WAVE_SPACING") && atof(getenv("CSE_RA3_WAVE_SPACING")) > 0.0)
		? (float)atof(getenv("CSE_RA3_WAVE_SPACING")) : 3.0f;
	static const float scale = getenv("CSE_RA3_WAVE_SCALE") ? (float)atof(getenv("CSE_RA3_WAVE_SCALE")) : 1.0f;
	static const float least = getenv("CSE_RA3_WAVE_LEAST") ? (float)atof(getenv("CSE_RA3_WAVE_LEAST")) : 0.04f;
	static const int fade = getenv("CSE_RA3_WAVE_FADE") ? atoi(getenv("CSE_RA3_WAVE_FADE")) : 2;
	const float now = waveTime();

	static float test[2] = {0.0f, 0.0f}, lastTest = -10.0f;
	static const bool testing = getenv("CSE_RA3_WAVE_TEST") && sscanf(getenv("CSE_RA3_WAVE_TEST"), "%f,%f", &test[0], &test[1]) == 2;
	static const bool rings = getenv("CSE_RA3_WAVE_RINGS") && getenv("CSE_RA3_WAVE_RINGS")[0] == '1';
	if (testing && now - lastTest >= 1.0f)
	{
		lastTest = now;
		if (rings)
			addLegacyWavefrontRing(test, 20.0f, 40.0f, 8.0f, now, 0.0f);
		else
		{
			const float at[3] = {test[0], test[1], 0.0f};
			emitWaveCircle(at, 20.0f, 8.0f, 40.0f, now);
		}
	}

	static std::vector<OceanWaveVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();

	if (!rings)
	{
		const float px = 0.5f * texel * fabsf(toTarget.m[0][0]);
		const float py = 0.5f * texel * fabsf(toTarget.m[1][1]);
		for (const WavePoint &w : m_wavePoints)
		{
			if (w.amplitude == 0.0f || vertices.size() > 400000)
				continue;
			const float age = now - w.created;
			float amplitude = fabsf(w.amplitude);
			if (w.angle == 0.0f)
				amplitude *= expf(-age / 4.0f) * std::min(1.0f, std::max(0.0f, age / 2.0f));
			amplitude = scale * std::min(amplitude, 1.0f);
			if (amplitude <= 0.0f)
				continue;
			const float x = w.start[0] + w.velocity[0] * age;
			const float y = w.start[1] + w.velocity[1] * age;
			const float cx = x * toTarget.m[0][0] + y * toTarget.m[1][0] + toTarget.m[3][0];
			const float cy = x * toTarget.m[0][1] + y * toTarget.m[1][1] + toTarget.m[3][1];
			if (cx < -1.01f || cx > 1.01f || cy < -1.01f || cy > 1.01f)
				continue;
			const uint32_t first = (uint32_t)vertices.size();
			const OceanWaveVertex corners[4] = {
				{{cx - px, cy - py}, amplitude},
				{{cx + px, cy - py}, amplitude},
				{{cx + px, cy + py}, amplitude},
				{{cx - px, cy + py}, amplitude}
			};
			vertices.insert(vertices.end(), corners, corners + 4);
			const uint32_t quad[6] = {first, first + 1, first + 2, first, first + 2, first + 3};
			indices.insert(indices.end(), quad, quad + 6);
		}
	}

	const float hx = 0.75f * texel * fabsf(toTarget.m[0][0]);
	const float hy = 0.75f * texel * fabsf(toTarget.m[1][1]);
	const float perTexel = std::min(1.0f, 1.5f / texel);

	size_t keep = 0;
	for (size_t i = 0; i < m_wavefronts.size(); ++i)
	{
		if (std::max(0.0f, now - m_wavefronts[i].created) * m_wavefronts[i].speed + m_wavefronts[i].radius0 <= 4000.0f)
			m_wavefronts[keep++] = m_wavefronts[i];
	}
	m_wavefronts.resize(keep);

	for (size_t i = m_wavefronts.size(); i-- > 0;)
	{
		Wavefront &w = m_wavefronts[i];
		const float age = std::max(0.0f, now - w.created);
		const float radius = w.radius0 + w.speed * age;
		const float spread = (radius > 1e-3f && w.radius0 > 0.0f) ? std::min(1.0f, w.radius0 / radius) : 1.0f;
		const float left = fabsf(w.amplitude) * (fade ? expf(-age / 4.0f) : 1.0f) * spread;
		const float fadeIn = (fade == 1) ? std::min(1.0f, age / 2.0f) : 1.0f;
		if (left < least)
		{
			w.amplitude = 0.0f;
			continue;
		}
		const float amplitude = scale * perTexel * std::min(1.0f, left * fadeIn);
		if (amplitude <= 0.0f || vertices.size() > 400000)
			continue;
		const int n = (int)std::min(4096.0f, std::max(3.0f, ceilf(6.2831853f * radius / (spacing * texel))));
		for (int k = 0; k < n; ++k)
		{
			const float angle = 6.2831853f * (k + w.phase) / n;
			const float x = w.center[0] + radius * cosf(angle);
			const float y = w.center[1] + radius * sinf(angle);
			const float cx = x * toTarget.m[0][0] + y * toTarget.m[1][0] + toTarget.m[3][0];
			const float cy = x * toTarget.m[0][1] + y * toTarget.m[1][1] + toTarget.m[3][1];
			if (cx < -1.01f || cx > 1.01f || cy < -1.01f || cy > 1.01f)
				continue;
			const uint32_t first = (uint32_t)vertices.size();
			const OceanWaveVertex corners[4] = {
				{{cx - hx, cy - hy}, amplitude},
				{{cx + hx, cy - hy}, amplitude},
				{{cx + hx, cy + hy}, amplitude},
				{{cx - hx, cy + hy}, amplitude}
			};
			vertices.insert(vertices.end(), corners, corners + 4);
			const uint32_t quad[6] = {first, first + 1, first + 2, first, first + 2, first + 3};
			indices.insert(indices.end(), quad, quad + 6);
		}
	}

	keep = 0;
	for (size_t i = 0; i < m_wavefronts.size(); ++i)
		if (m_wavefronts[i].amplitude != 0.0f)
			m_wavefronts[keep++] = m_wavefronts[i];
	m_wavefronts.resize(keep);

	RA3Render::View view;
	view.viewProj = toTarget;
	view.time = now;
	if (!indices.empty())
	{
		RA3Render::EffectDraw fx;
		if (fx.begin("CustomSageEngineWaveParticles", "Default", view))
		{
			static const RA3Render::Attribute ATTRIBUTES[] = {
				{"POSITION0", VK8_ATTR_FLOAT2, offsetof(OceanWaveVertex, position)},
				{"TEXCOORD0", VK8_ATTR_FLOAT1, offsetof(OceanWaveVertex, amplitude)},
			};
			fx.drawClient(ATTRIBUTES, 2, sizeof(OceanWaveVertex), vertices.data(), (unsigned)vertices.size(),
			              indices.data(), (unsigned)indices.size(), 4);
		}
	}

	// GPUParticleOceanDisplacement systems
	view.time = (float)m_clock;
	static std::vector<const RA3FXParticleSystem *> order;
	order.clear();
	for (const auto &s : m_systems)
		if (s->t->bin == RA3_FXBIN_DISPLACEMENT && !s->t->wave && !s->particles.empty())
			order.push_back(s.get());
	std::stable_sort(order.begin(), order.end(),
	                 [](const RA3FXParticleSystem *a, const RA3FXParticleSystem *b) { return a->t < b->t; });

	const RA3Render::Mat identity = RA3Render::Mat::identity();
	for (size_t i = 0; i < order.size();)
	{
		size_t end = i + 1;
		while (end < order.size() && order[end]->t == order[i]->t)
			++end;
		view.time = (float)clockOf(*order[i]->t);
		RA3FXParticleDrawGpu::renderGpuQuadBatch(&order[i], end - i, view, identity, identity, identity, 0);
		i = end;
	}

	static double lastLogged = -10.0;
	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *logOn = getenv("CSE_RA3_PARTICLES");
	if (logOn && m_clock - lastLogged >= 2.0 &&
	    (!m_wavefronts.empty() || !order.empty() || liveWavePoints()))
	{
		lastLogged = m_clock;
		float amax = 0.0f, asum = 0.0f;
		for (const OceanWaveVertex &v : vertices)
		{
			amax = std::max(amax, v.amplitude);
			asum += v.amplitude;
		}
		const Wavefront *w = m_wavefronts.empty() ? nullptr : &m_wavefronts.back();
		fprintf(stderr, "[ra3particles] displacement: %u wave points (%u splits, %u shores due), %u wavefronts (%u quads, amplitude "
		        "up to %.3f, mean %.3f), %u systems of GPU particles; texel %.2f; the newest at %.0f %.0f, radius %.0f + %.0f a second, "
		        "amplitude %.1f, made %.1f (now %.1f)\n",
		        (unsigned)liveWavePoints(), (unsigned)m_waveSplits.size(), (unsigned)m_waveShores.size(),
		        (unsigned)m_wavefronts.size(), (unsigned)(indices.size() / 6), amax,
		        vertices.empty() ? 0.0f : asum / vertices.size(), (unsigned)order.size(), texel,
		        w ? w->center[0] : 0.0f, w ? w->center[1] : 0.0f, w ? w->radius0 : 0.0f,
		        w ? w->speed : 0.0f, w ? w->amplitude : 0.0f, w ? w->created : 0.0f, now);
		fflush(stderr);
	}
}

void RA3FXParticleSystemManager::reset()
{
	m_systems.clear();
	m_pendingEventFX.clear();
	m_wavefronts.clear();
	m_wavePoints.clear();
	m_waveFree.clear();
	m_waveSplits = WaveEvents();
	m_waveEnds = WaveEvents();
	m_waveShores = WaveEvents();
	RA3Render::destroyTexture(m_distortScene);
	RA3Render::destroyTexture(m_distortOffsets);
	m_distortScene = m_distortOffsets = 0;
	m_distortWidth = m_distortHeight = 0;
	m_drawnLogged = 0;
}

void RA3FXParticleSystemManager::forgetTemplates()
{
	m_systems.clear();
	m_pendingEventFX.clear();
	m_templates.clear();
}

void RA3FXParticleSystemManager::fillDebugStats(RA3ParticleDebugStats &out, bool resetCounters)
{
	if (resetCounters)
	{
		m_totalFxListsPlayed = 0;
		m_totalSystemsCreated = 0;
		m_totalParticlesEmitted = 0;
	}
	out.fxListsPlayed = m_totalFxListsPlayed;
	out.systemsCreated = m_totalSystemsCreated;
	out.particlesEmitted = m_totalParticlesEmitted;
	out.liveSystems = (UnsignedInt)m_systems.size();
	UnsignedInt liveP = 0;
	for (const auto &sp : m_systems)
		if (sp)
			liveP += (UnsignedInt)sp->particles.size();
	out.liveParticles = liveP;
}
