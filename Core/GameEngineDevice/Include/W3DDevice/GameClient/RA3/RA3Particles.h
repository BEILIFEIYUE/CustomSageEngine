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
// SortLevel. Only GPU_PARTICLE templates draw; the others (DRAWABLE, TRAIL,
// STREAK, SWARM, WAVE_PARTICLE) are emitted as nothing for now.
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>

class CameraClass;

namespace RA3Render
{
struct Xform;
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
/// no more particles; the system goes when its particles have died
void stop(SystemId id);
/// whether it still emits or has particles
bool alive(SystemId id);

/// plays a Red Alert 3 FXList (asset instance id) at a place: its particle systems, sounds and view
/// shakes (the engine's RA3FXList nugget, through TheRA3FXListPlayer)
void playFXList(uint32_t fxListId, const RA3Render::Xform &where, int depth = 0);

/// emits and draws every system (from the scene, after the blended parts of the models)
void render(CameraClass *camera);
/// all systems go (a new map)
void reset();
}
