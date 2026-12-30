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
// RA3FXParticleSystem.h -- Standalone 1:1 Red Alert 3 / Uprising runtime
// particle system instance & manager (retail ParticleSystem::ctor 0x00A10F30,
// ParticleSystem::update 0x006CF0C0).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include <map>
#include <memory>
#include <queue>
#include <unordered_set>
#include <utility>
#include <vector>

class CameraClass;
struct RA3ParticleDebugStats;

class RA3FXParticleSystem
{
public:
	static constexpr size_t kMaxParticlesPerSystem = 4096;

	uint32_t id = 0;
	const RA3FXParticleSystemTemplate *t = nullptr;
	RA3Render::Xform where;
	float age = 0.0f;
	float start = 0.0f;
	float lifeLimit = 0.0f;
	float nextBurst = 0.0f;
	unsigned bursts = 0;
	bool stopped = false;
	bool paused = false;
	uint32_t random = 1;
	std::vector<RA3FXParticle> particles;
	std::vector<std::pair<float, RA3Render::Xform>> history;
	bool aimed = false;
	float house[3] = {1.0f, 1.0f, 1.0f};
	bool houseScale = false;
	float target[3] = {0.0f, 0.0f, 0.0f};
	float bolt[2][6] = {};
	float swarmSteps = 0.0f;
	uint32_t slave = 0;
	uint8_t sysEventFiredMask = 0;
	float cylinderRadius = 0.0f;
	int windMotion = RA3_FXWIND_NOT_USED;
	float windAngle = 0.0f;
	float windStart = 0.0f;
	float windEnd = 0.0f;
	float windRate = 0.0f;
	float windSteps = 0.0f;
	bool windForward = true;
	float startSizeBonus = 0.0f;
	float lastAt[3] = {0.0f, 0.0f, 0.0f};
	bool fresh = true;
	/// (its +68 .. +76 and +80) what its new particles' velocity, in its own axes, and how many a burst has are multiplied by
	float velocityScale[3] = {1.0f, 1.0f, 1.0f};
	float countScale = 1.0f;

	float rand01()
	{
		random = random * 1664525u + 1013904223u;
		return (random >> 8) / 16777216.0f;
	}

	float sample(const RA3FXParticleRandomValue &v)
	{
		return v.sampleWithSeed(random);
	}

	RA3Render::Xform placeAt(float frame) const;
};

class RA3FXParticleSystemManager
{
public:
	static constexpr size_t kMaxSystems = 2048;

	static RA3FXParticleSystemManager &instance();

	/// Template lookup & caching (overridden by subclass if needed, e.g. RA3Particles::Template)
	const RA3FXParticleSystemTemplate *findTemplate(uint32_t instanceId);
	const RA3FXParticleSystemTemplate *findTemplate(const char *name);

	uint32_t createSystem(const RA3FXParticleSystemTemplate *t, const RA3Render::Xform &where,
	                      float delayFrames = 0.0f, float lifeFrames = 0.0f);
	RA3FXParticleSystem *findSystem(uint32_t id);
	void moveSystem(uint32_t id, const RA3Render::Xform &where);
	void stopSystem(uint32_t id);
	void pauseSystem(uint32_t id, bool paused);
	void scaleSystem(uint32_t id, const float velocity[3], float count);
	bool isAlive(uint32_t id);
	void setSystemTarget(uint32_t id, const float targetPos[3]);

	void setHouseColor(int rgb) { m_houseColor = rgb; }
	int getHouseColor() const { return m_houseColor; }

	double getClock() const { return m_clock; }
	double getGpuClock() const { return m_gpuClock; }
	double clockOf(const RA3FXParticleSystemTemplate &t) const;
	float frameOf(const RA3FXParticleSystemTemplate &t) const;
	static float waveTime();
	static float gpuParticleRate();
	static bool onGpuClock(const RA3FXParticleSystemTemplate &t);

	// Wave particle pool (WAVE_PARTICLE / FXParticleEmissionVelocityWavefront, retail 7.2)
	void addLegacyWavefrontRing(const float center[2], float radius0, float speed, float amplitude, float created, float phase);
	void emitWaveCircle(const float center[3], float radius, float amplitude, float speed, float now);
	void emitWaveLine(const float center[3], const float q[4], float width, float lineAngle, float amplitude, float speed, float now);
	void updateWavePoints(float now);

	/// Step clocks, update all active particle systems, dispatch PendingEventFX via callback, and render
	using EventFXCallback = void (*)(uint32_t fxListId, const RA3Render::Xform &where, int houseRGB);
	using PostSceneFXCallback = void (*)(const RA3Render::View &view, double clockSec);

	void stepAndRender(CameraClass *camera, EventFXCallback onEventFX,
	                   PostSceneFXCallback onPostSceneFX = nullptr, bool hasExtraVisuals = false);
	void renderReflection(const RA3Render::View &mirrored, const RA3Render::Mat &viewMat, const RA3Render::Mat &proj);
	void drawDisplacement(const RA3Render::Mat &toTarget, float texel);

	void reset();
	void forgetTemplates();

	void recordFxListPlayed() { ++m_totalFxListsPlayed; }
	void fillDebugStats(RA3ParticleDebugStats &out, bool resetCounters);
	bool hasLiveSystems() const { return !m_systems.empty(); }

private:
	RA3FXParticleSystemManager() = default;

	bool updateSystem(RA3FXParticleSystem &s, float dtFrames, float clockFrame);
	void emitParticle(RA3FXParticleSystem &s, float createdFrame);
	void attachSystems();

	struct Wavefront
	{
		float center[2] = {0.0f, 0.0f};
		float radius0 = 0.0f;
		float speed = 0.0f;
		float amplitude = 0.0f;
		float created = 0.0f;
		float phase = 0.0f;
	};

	struct WavePoint
	{
		float start[2] = {0.0f, 0.0f};
		float velocity[2] = {0.0f, 0.0f};
		float amplitude = 0.0f;
		float created = 0.0f;
		float angle = 0.0f;
	};

	using WaveEvent = std::pair<float, uint32_t>;
	using WaveEvents = std::priority_queue<WaveEvent, std::vector<WaveEvent>, std::greater<WaveEvent>>;

	size_t liveWavePoints() const { return m_wavePoints.size() - m_waveFree.size(); }
	uint32_t addWavePoint(const WavePoint &w);
	void freeWavePoint(uint32_t i);
	void scheduleWavePoint(uint32_t i, bool shore, float now);

	std::map<uint32_t, std::unique_ptr<RA3FXParticleSystemTemplate>> m_templates;
	std::vector<std::unique_ptr<RA3FXParticleSystem>> m_systems;
	uint32_t m_nextId = 1;
	int m_houseColor = -1;

	double m_clock = 0.0;
	double m_gpuClock = 0.0;
	uint32_t m_lastTick = 0;
	bool m_hasTick = false;
	uint32_t m_lastLogicFrame = 0;
	bool m_logicFrameKnown = false;
	unsigned m_drawnLogged = 0;

	std::vector<Wavefront> m_wavefronts;
	std::vector<WavePoint> m_wavePoints;
	std::vector<uint32_t> m_waveFree;
	WaveEvents m_waveSplits;
	WaveEvents m_waveEnds;
	WaveEvents m_waveShores;

	unsigned long long m_distortScene = 0;
	unsigned long long m_distortOffsets = 0;
	unsigned m_distortWidth = 0;
	unsigned m_distortHeight = 0;

	std::vector<RA3FXPendingEventFX> m_pendingEventFX;

	uint32_t m_totalFxListsPlayed = 0;
	uint32_t m_totalSystemsCreated = 0;
	uint32_t m_totalParticlesEmitted = 0;
};
