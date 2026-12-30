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
// RA3Particles.h -- Red Alert 3 particle systems (FXParticleSystemTemplate), as
// Red Alert 3 draws them: "GPU particles".
//
// The CPU only emits: each particle gets its start position, start velocity,
// lifetime, creation frame and a random seed (from the template's emission
// volume and velocity, the emitter's place, its bursts). Everything after that
// (motion with damping, drift and gravity, size, spin, colour and alpha keys,
// texture animation) is worked out in the vertex shader of the template's effect
// (GpuParticle.fx and its variants) from the template's values (Particle.Draw,
// Particle.Physics, Particle.Update) and the time. Particle time runs in client
// frames (30 per second) of the client clock, so particles are client only:
// nothing here reaches the game logic.
//
// Drawn after the scene's blended parts (W3DScene), sorted by the templates'
// SortLevel: GPU_PARTICLE (and PARTICLE) templates as GPU particles; (V3 of the
// comparison with the original) DRAWABLE as their models, TRAIL and STREAK as
// ribbons (Trail.fx), WAVE_PARTICLE and GPUParticleOceanDisplacement's into the
// sea's displacement (drawDisplacement), GPUParticleDistortion's into the
// distortion of the scene. SWARM and the lightning draw nothing yet.
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>

class CameraClass;
class Object;

namespace RA3Render
{
struct Xform;
struct Mat;
struct View;
}

namespace RA3Particles
{
struct Template;

/// a template by FXParticleSystemTemplate instance id or name (nullptr when it is not there)
const Template *findTemplate(uint32_t instanceId);
const Template *findTemplate(const char *name);
/// the template's name (for logs)
const char *templateName(const Template *t);

typedef uint32_t SystemId;     ///< 0: none

/// starts a system at a place (its rotation turns the emission volume and velocities); it starts
/// `delayFrames` later than the template says, and stops after `lifeFrames` (0: as the template says)
SystemId create(const Template *t, const RA3Render::Xform &where, float delayFrames = 0, float lifeFrames = 0);
/// an attached system follows its bone
void move(SystemId id, const RA3Render::Xform &where);
/// (7248E0) a lightning's other end, in the world, instead of its template's
void aim(SystemId id, const float target[3]);
/// no more particles; the system goes when its particles have died
void stop(SystemId id);
/// (2026-10-28) a system stops emitting for now (its particles go on), or goes on (as Zero Hour's ParticleSystem::stop,
/// start: a hidden drawable's, one in the fog)
void pause(SystemId id, bool paused);
/// what the velocity (along the system's own axes) and the number of its particles made from now on are multiplied by
void scale(SystemId id, const float velocity[3], float count);
/// whether it still emits or has particles
bool alive(SystemId id);

/// (2026-10-29, test4) the player colour (0xRRGGBB) the systems made from now on take when their template says
/// UseHouseColor (the Vacuum Imploder's pink beacon smoke, Natasha's beacon, the Soviet impact glows...); -1: none (white)
void setHouseColor(int rgb);
/// the colour while it lives, then back to the one before
struct HouseColorScope
{
	explicit HouseColorScope(int rgb);
	~HouseColorScope();
	int before;
};

/// plays a Red Alert 3 FXList (asset instance id) at a place: its particle systems, sounds and view
/// shakes (the engine's SageFXList nugget, through TheRA3FXListPlayer)
void playFXList(uint32_t fxListId, const RA3Render::Xform &where, int depth = 0, const float *target = nullptr,
                const Object *primary = nullptr, const Object *secondaryObj = nullptr);

/// emits and draws every system (from the scene, after the blended parts of the models)
void render(CameraClass *camera);
/// (2026-10-29) draws the systems as they are into the water's reflection (RA3WaterRender): `view` from the mirrored
/// camera (its eye mirrored too), `viewMat` and `proj` its view and projection matrices
void renderReflection(const RA3Render::View &view, const RA3Render::Mat &viewMat, const RA3Render::Mat &proj);
/// (V3) the sea's particles into the waves' displacement (RA3WaterRender, while it draws into it): the wave particles of
/// the WAVE_PARTICLE systems (the wakes of ships and swimmers, splashes) and the GPU particles drawn with
/// GPUParticleOceanDisplacement; `toTarget` takes world positions to the target's clip space, `texel`: world units a texel
void drawDisplacement(const RA3Render::Mat &toTarget, float texel);
/// all systems go (a new map)
void reset();
}
