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

// CC3FXParticleSystem.cpp -- Command & Conquer 3 1.9 FXParticleSystem derived classes

#include "W3DDevice/GameClient/RA3/ParticleSystem/CC3FXParticleSystem.h"

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDefaultPhysics.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawDefault.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawLightSource.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawLightning.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawRenderObject.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawStreak.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawSwarm.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawTrail.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleEventCollision.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleEventLife.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSwarmPhysics.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityCylinder.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityHemisphere.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityOrtho.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityOutward.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocitySphere.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityWavefront.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeBox.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeCylinder.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeLightning.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeLine.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumePoint.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeSphere.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeSpline.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeTerrainFire.h"

#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{

const char *const kCC3GpuEffects[] = {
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

// CC3 1.9 AssetTypeFXParticleSystem.xsd FXParticleSystem_RotationType:
// 1 = ROTATION_OFF, 2 = ROTATE_X, 3 = ROTATE_Y, 4 = ROTATE_Z, 5 = ROTATE_AROUND_VELOCITY, 6 = ROTATE_VORTEX.
int mapCC3ParticleRotation(int rot)
{
	if (rot == 5)
		return RA3_FXROT_AROUND_VELOCITY;
	if (rot >= 2 && rot <= 4)
		return RA3_FXROT_IN_WORLD_SPACE;
	return RA3_FXROT_OFF;
}

} // namespace

// ---------------------------------------------------------------------------
// CC3FXParticleColor (CC3 1.9 IDA 0x005B1DEB & 0x005B3918 + CommonParticle.fxh)
// ---------------------------------------------------------------------------
void CC3FXParticleColor::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_keyframes.clear();
	m_colorScale.type = RA3_FXDIST_CONSTANT;
	m_colorScale.low = 1.0f;
	m_colorScale.high = 1.0f;
	m_cc3Offset = RA3FXParticleRandomValue();
	m_hasCc3Offset = false;
	m_useHouseColor = false;
	m_houseSaturation = 1.0f;

	if (!offset || offset + 25 > a.size)
		return;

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

	// CC3 1.9 IDA 0x005B1DEB & 0x005B3918: ColorScale is scaled by 1/255 (0.0039215689f) and applied as
	// an additive RGB offset saturate(color.rgb + offset * (1 - relativeAge)), leaving color.a and
	// multiplicative scale at 1.0.
	const RA3FXParticleRandomValue scale = RA3FXBinary::randomAt(a, offset + 12);
	if (scale.low != 0.0f || scale.high != 0.0f)
	{
		m_cc3Offset = scale;
		m_cc3Offset.low *= (1.0f / 255.0f);
		m_cc3Offset.high *= (1.0f / 255.0f);
		m_hasCc3Offset = true;
	}
}

void CC3FXParticleColor::evaluateRgbAt(float relativeAge, float outRgb[3], float fallback) const
{
	RA3FXParticleColor::evaluateRgbAt(relativeAge, outRgb, fallback);
	if (m_hasCc3Offset)
	{
		const float fade = std::max(0.0f, 1.0f - std::max(0.0f, relativeAge));
		const float add = m_cc3Offset.mean() * fade;
		for (int c = 0; c < 3; ++c)
			outRgb[c] = std::min(1.0f, std::max(0.0f, outRgb[c] + add));
	}
}

// ---------------------------------------------------------------------------
// CC3FXParticleDrawGpu (CC3 1.9 IDA 0x00754980: 36-byte layout)
// ---------------------------------------------------------------------------
void CC3FXParticleDrawGpu::initFromAsset(const Sage::Asset &a, uint32_t offset)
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
		if (_stricmp(fx.c_str(), "GPUParticleLitAccumLight") == 0)
			fx = "GPUParticleLit";
		for (const char *e : kCC3GpuEffects)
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
	m_videoTexture[2] = 0.0f;
	m_videoTexture[3] = 0.0f;
	m_detailTexture = a.reference(offset + 20);
	m_speedMultiplier = RA3FXBinary::f32(a, offset + 24);
	const int geom = (int)RA3FXBinary::u32(a, offset + 28);
	m_geometryType = (geom >= RA3_FXGEOM_SIMPLE_QUAD && geom <= RA3_FXGEOM_TWO_QUADS) ? geom : RA3_FXGEOM_SIMPLE_QUAD;
	for (int k = 0; k < 4; ++k)
		m_misc[k] = 0.0f;
	m_sortParticles = offset + 33 <= a.size && a.data[offset + 32] != 0;
	m_softParticles = false;
}

// ---------------------------------------------------------------------------
// CC3FXParticleUpdateRenderObject (CC3 1.9 UpdateModules.xsd: 152-byte layout)
// ---------------------------------------------------------------------------
void CC3FXParticleUpdateRenderObject::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_rotationType = mapCC3ParticleRotation((int)RA3FXBinary::u32(a, offset + 4));
	for (int k = 0; k < 2; ++k)
	{
		m_angle3[k] = RA3FXParticleRandomValue();
		m_angularRate3[k] = RA3FXParticleRandomValue();
	}
	m_angle3[2] = RA3FXBinary::randomAt(a, offset + 8);
	m_angularRate3[2] = RA3FXBinary::randomAt(a, offset + 20);
	m_angularDamping = RA3FXBinary::randomAt(a, offset + 32);
	RA3FXParticleRandomValue *const sizes[3] = {m_startSize3, m_sizeRate3, m_sizeDamping3};
	for (int v = 0; v < 3; ++v)
		for (int k = 0; k < 3; ++k)
			sizes[v][k] = RA3FXBinary::randomAt(a, offset + 44 + 36 * v + 12 * k);
}

// ---------------------------------------------------------------------------
// CC3FXParticleUpdateDefault (CC3 rotation enum mapping)
// ---------------------------------------------------------------------------
void CC3FXParticleUpdateDefault::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	RA3FXParticleUpdateDefault::initFromAsset(a, offset);
	m_rotationType = mapCC3ParticleRotation((int)RA3FXBinary::u32(a, offset + 4));
}

// ---------------------------------------------------------------------------
// CC3FXParticleSystemTemplate
// ---------------------------------------------------------------------------
bool CC3FXParticleSystemTemplate::isCC3Asset(const Sage::Asset &a)
{
	static const bool old = getenv("CSE_CC3_FX_PARTICLES_OLD") && getenv("CSE_CC3_FX_PARTICLES_OLD")[0] == '1';
	if (old)
		return false;
	if (a.stream && a.stream->getVersion() == 5)
		return true;
	if (SageAssetManager *owner = SageAssetManager::ownerOf(&a))
		return Sage::structuredGame(owner->game());
	return Sage::tiberiumGame();
}

void CC3FXParticleSystemTemplate::initFromAsset(const Sage::Asset &a)
{
	asset = &a;
	name = a.instanceName();
	if (!a.data || a.size < T_SIZE_BYTES)
		return;

	priority = (int)RA3FXBinary::u32(a, T_PRIORITY);
	const int shader = (int)RA3FXBinary::u32(a, T_SHADER);
	rawShader = shader;
	// CC3 1.9 AssetTypeFXParticleSystem.xsd FXParticleSystem_ShaderType:
	// 1..5 match RA3; 6 = ADDITIVE_NO_DEPTH_TEST, 7 = ALPHA_NO_DEPTH_TEST, 8 = W3D_DIFFUSE, 9 = W3D_ALPHA, 10 = W3D_EMISSIVE.
	shaderType = (shader == RA3_FXSHADER_ADDITIVE_NO_DEPTH_TEST || shader == 10) ? RA3_FXSHADER_ADDITIVE
	           : (shader == RA3_FXSHADER_ALPHA_NO_DEPTH_TEST || shader == 9) ? RA3_FXSHADER_ALPHA
	           : (shader == 8) ? RA3_FXSHADER_ALPHA_TEST
	           : (shader >= RA3_FXSHADER_ADDITIVE && shader <= RA3_FXSHADER_MULTIPLY) ? shader
	           : RA3_FXSHADER_ADDITIVE;
	noDepthTest = (shader == RA3_FXSHADER_ADDITIVE_NO_DEPTH_TEST || shader == RA3_FXSHADER_ALPHA_NO_DEPTH_TEST);

	type = (int)RA3FXBinary::u32(a, T_TYPE);
	texture = a.reference(T_TEXTURE);
	slaveId = RA3FXBinary::u32(a, T_SLAVE_SYSTEM);
	for (int k = 0; k < 3; ++k)
		slaveOffset[k] = RA3FXBinary::f32(a, T_SLAVE_POS_OFFSET + 4 * k);
	if (const uint32_t ep = RA3FXBinary::follow(a, T_EMITTER_SOUND))
		emitterSound = RA3FXBinary::referencedAudio(a, ep);

	systemLifetime = (float)RA3FXBinary::u32(a, T_SYSTEM_LIFETIME);
	sortLevel = (int)RA3FXBinary::u32(a, T_SORT_LEVEL);
	lifetime = RA3FXBinary::randomAt(a, T_LIFETIME);
	size = RA3FXBinary::randomAt(a, T_SIZE);
	startSizeRate = RA3FXBinary::randomAt(a, T_START_SIZE_RATE);
	burstDelay = RA3FXBinary::randomAt(a, T_BURST_DELAY);
	burstCount = RA3FXBinary::randomAt(a, T_BURST_COUNT);
	initialDelay = RA3FXBinary::randomAt(a, T_INITIAL_DELAY);

	oneShot = a.data[T_IS_ONE_SHOT] != 0;
	groundAligned = a.data[T_IS_GROUND_ALIGNED] != 0;
	aboveGroundOnly = a.data[T_IS_EMIT_ABOVE_GROUND_ONLY] != 0;
	upTowardsEmitter = a.data[T_IS_UP_TOWARDS_EMITTER] != 0;
	useMaxHeight = a.data[T_USE_MAX_HEIGHT] != 0;
	attachedId = RA3FXBinary::u32(a, T_PER_PARTICLE_ATTACHED);

	// 1. Alpha, CC3FXParticleColor, Wind
	alphas.initFromAsset(a, RA3FXBinary::follow(a, T_ALPHAS));
	CC3FXParticleColor cc3Colors;
	cc3Colors.initFromAsset(a, RA3FXBinary::follow(a, T_COLORS));
	cc3Colors.compileGpuSegments(alphas, colorFunctions, timeKeys);
	colors = static_cast<const RA3FXParticleColor &>(cc3Colors);
	colorScale = cc3Colors.getColorScale();
	useHouseColor = cc3Colors.isUseHouseColor();
	houseSaturation = cc3Colors.getHouseColorSaturation();

	wind.initFromAsset(a, RA3FXBinary::follow(a, T_WIND));

	// 2. Polymorphic Physics module
	if (const uint32_t p = RA3FXBinary::follow(a, T_PHYSICS))
	{
		const uint32_t ph = RA3FXBinary::u32(a, p);
		if (ph == Sage::hash("FXParticleDefaultPhysics"))
		{
			std::unique_ptr<RA3FXParticleDefaultPhysics> mod(new RA3FXParticleDefaultPhysics());
			mod->initFromAsset(a, p);
			hasPhysics = true;
			gravity = mod->getGravity();
			damping = mod->getDamping();
			for (int k = 0; k < 3; ++k)
				drift[k] = mod->getDrift()[k];
			swirly = mod->isSwirly();
			attachToBone = mod->isAttachToBone();
			physicsModule = std::move(mod);
		}
		else if (ph == Sage::hash("FXParticleSwarmPhysics"))
		{
			std::unique_ptr<RA3FXParticleSwarmPhysics> mod(new RA3FXParticleSwarmPhysics());
			mod->initFromAsset(a, p);
			hasPhysics = true;
			swarmPhysics = true;
			swarmAttract = mod->getSwarmAttract();
			physicsModule = std::move(mod);
		}
	}

	// 3. Polymorphic Update module (CC3FXParticleUpdateRenderObject / CC3FXParticleUpdateDefault)
	if (const uint32_t u = RA3FXBinary::follow(a, T_UPDATE))
	{
		const uint32_t uh = RA3FXBinary::u32(a, u);
		if (uh == Sage::hash("FXParticleUpdateRenderObject"))
		{
			std::unique_ptr<CC3FXParticleUpdateRenderObject> mod(new CC3FXParticleUpdateRenderObject());
			mod->initFromAsset(a, u);
			renderObject = true;
			rotationType = mod->getRotationType();
			for (int k = 0; k < 3; ++k)
			{
				angle3[k] = mod->getAngle3()[k];
				angularRate3[k] = mod->getAngularRate3()[k];
				startSize3[k] = mod->getStartSize3()[k];
				sizeRate3[k] = mod->getSizeRate3()[k];
				sizeDamping3[k] = mod->getSizeDamping3()[k];
			}
			angularDamping = mod->getAngularDamping();
			updateModule = std::move(mod);
		}
		else if (uh == Sage::hash("FXParticleUpdateDefault"))
		{
			std::unique_ptr<CC3FXParticleUpdateDefault> mod(new CC3FXParticleUpdateDefault());
			mod->initFromAsset(a, u);
			rotationType = mod->getRotationType();
			sizeRate = mod->getSizeRate();
			sizeDamping = mod->getSizeDamping();
			angleZ = mod->getAngleZ();
			rateZ = mod->getAngularRateZ();
			dampingZ = mod->getAngularDamping();
			angleXY = mod->getAngleXY();
			rateXY = mod->getAngularRateXY();
			dampingXY = mod->getAngularDampingXY();
			updateModule = std::move(mod);
		}
	}

	// 4. Polymorphic Draw module (CC3FXParticleDrawGpu + shared draw modules)
	bool gpuDraw = false;
	uint32_t objectSetPrimaryDrawable = 0;
	const uint32_t drawOff = RA3FXBinary::follow(a, T_DRAW);
	if (drawOff)
	{
		const uint32_t dh = RA3FXBinary::u32(a, drawOff);
		if (dh == Sage::hash("FXParticleDrawBase"))
		{
			std::unique_ptr<RA3FXParticleDrawDefault> mod(new RA3FXParticleDrawDefault());
			mod->initFromAsset(a, drawOff);
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawGpu"))
		{
			gpuDraw = true;
			std::unique_ptr<CC3FXParticleDrawGpu> mod(new CC3FXParticleDrawGpu());
			mod->initFromAsset(a, drawOff);
			effect = mod->getEffect();
			unknownEffect = mod->getUnknownEffect();
			for (int k = 0; k < 4; ++k)
			{
				videoTexture[k] = mod->getVideoTexture()[k];
				misc[k] = mod->getMiscValues()[k];
			}
			detailTexture = mod->getDetailTexture();
			speedMultiplier = mod->getSpeedMultiplier();
			geometry = mod->getGeometryType();
			sortParticles = mod->isSortParticles();
			softParticles = mod->isEnableSoftParticles();
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawRenderObject"))
		{
			std::unique_ptr<RA3FXParticleDrawRenderObject> mod(new RA3FXParticleDrawRenderObject());
			mod->initFromAsset(a, drawOff);
			objectSetPrimaryDrawable = mod->getPrimaryDrawableId();
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawLightSource"))
		{
			std::unique_ptr<RA3FXParticleDrawLightSource> mod(new RA3FXParticleDrawLightSource());
			mod->initFromAsset(a, drawOff);
			lightSource = true;
			lightRatio = mod->getMaximumIntensityRadiusRatio();
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawTrail"))
		{
			std::unique_ptr<RA3FXParticleDrawTrail> mod(new RA3FXParticleDrawTrail());
			mod->initFromAsset(a, drawOff);
			trail = true;
			trailLife = mod->getTrailLife();
			for (int k = 0; k < 2; ++k)
			{
				trailTile[k] = mod->getTile()[k];
				trailScroll[k] = mod->getScroll()[k];
			}
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawStreak"))
		{
			std::unique_ptr<RA3FXParticleDrawStreak> mod(new RA3FXParticleDrawStreak());
			mod->initFromAsset(a, drawOff);
			trail = true;
			trailLife = 30.0f;
			trailTile[0] = trailTile[1] = 1.0f;
			trailScroll[0] = trailScroll[1] = 0.0f;
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawLightning"))
		{
			std::unique_ptr<RA3FXParticleDrawLightning> mod(new RA3FXParticleDrawLightning());
			mod->initFromAsset(a, drawOff);
			lightning = true;
			for (int k = 0; k < 3; ++k)
			{
				lightningStart[k] = mod->getStartPoint()[k];
				lightningEnd[k] = mod->getEndPoint()[k];
			}
			drawModule = std::move(mod);
		}
		else if (dh == Sage::hash("FXParticleDrawSwarm"))
		{
			std::unique_ptr<RA3FXParticleDrawSwarm> mod(new RA3FXParticleDrawSwarm());
			mod->initFromAsset(a, drawOff);
			swarm = true;
			swarmAttract = mod->getAttractStrength();
			drawModule = std::move(mod);
		}
	}

	// 5. Polymorphic Volume module
	if (const uint32_t v = RA3FXBinary::follow(a, T_VOLUME))
	{
		const uint32_t vh = RA3FXBinary::u32(a, v);
		if (vh == Sage::hash("FXParticleEmissionVolumePoint"))
		{
			std::unique_ptr<RA3FXParticleVolumePoint> mod(new RA3FXParticleVolumePoint());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeSphere"))
		{
			std::unique_ptr<RA3FXParticleVolumeSphere> mod(new RA3FXParticleVolumeSphere());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeBox"))
		{
			std::unique_ptr<RA3FXParticleVolumeBox> mod(new RA3FXParticleVolumeBox());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeCylinder"))
		{
			std::unique_ptr<RA3FXParticleVolumeCylinder> mod(new RA3FXParticleVolumeCylinder());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeLine"))
		{
			std::unique_ptr<RA3FXParticleVolumeLine> mod(new RA3FXParticleVolumeLine());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeSpline"))
		{
			std::unique_ptr<RA3FXParticleVolumeSpline> mod(new RA3FXParticleVolumeSpline());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeLightning"))
		{
			std::unique_ptr<RA3FXParticleVolumeLightning> mod(new RA3FXParticleVolumeLightning());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVolumeTerrainFire"))
		{
			std::unique_ptr<RA3FXParticleVolumeTerrainFire> mod(new RA3FXParticleVolumeTerrainFire());
			mod->initFromAsset(a, v);
			volumeModule = std::move(mod);
		}
	}

	// 6. Polymorphic Velocity module
	if (const uint32_t v = RA3FXBinary::follow(a, T_VELOCITY))
	{
		const uint32_t vh = RA3FXBinary::u32(a, v);
		if (vh == Sage::hash("FXParticleEmissionVelocityOrtho"))
		{
			std::unique_ptr<RA3FXParticleVelocityOrtho> mod(new RA3FXParticleVelocityOrtho());
			mod->initFromAsset(a, v);
			velocityModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVelocitySphere"))
		{
			std::unique_ptr<RA3FXParticleVelocitySphere> mod(new RA3FXParticleVelocitySphere());
			mod->initFromAsset(a, v);
			velocityModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVelocityHemisphere"))
		{
			std::unique_ptr<RA3FXParticleVelocityHemisphere> mod(new RA3FXParticleVelocityHemisphere());
			mod->initFromAsset(a, v);
			velocityModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVelocityCylinder"))
		{
			std::unique_ptr<RA3FXParticleVelocityCylinder> mod(new RA3FXParticleVelocityCylinder());
			mod->initFromAsset(a, v);
			velocityModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVelocityOutward"))
		{
			std::unique_ptr<RA3FXParticleVelocityOutward> mod(new RA3FXParticleVelocityOutward());
			mod->initFromAsset(a, v);
			velocityModule = std::move(mod);
		}
		else if (vh == Sage::hash("FXParticleEmissionVelocityWavefront"))
		{
			std::unique_ptr<RA3FXParticleVelocityWavefront> mod(new RA3FXParticleVelocityWavefront());
			mod->initFromAsset(a, v);
			wave = true;
			velocityModule = std::move(mod);
		}
	}

	// 7. Polymorphic Event modules
	{
		const uint32_t evCount = RA3FXBinary::u32(a, T_EVENT);
		const uint32_t evList = RA3FXBinary::follow(a, T_EVENT + 4);
		for (uint32_t i = 0; evList && i < evCount && i < 8; ++i)
		{
			const uint32_t e = RA3FXBinary::follow(a, evList + 4 * i);
			if (!e)
				continue;
			const uint32_t eh = RA3FXBinary::u32(a, e);
			if (eh == Sage::hash("FXParticleEventLife"))
			{
				std::unique_ptr<RA3FXParticleEventLife> mod(new RA3FXParticleEventLife());
				mod->initFromAsset(a, e);
				if (mod->getEventFXListId() != 0 || mod->isKillAfterEvent())
					eventModules.push_back(std::move(mod));
			}
			else if (eh == Sage::hash("FXParticleEventCollision"))
			{
				std::unique_ptr<RA3FXParticleEventCollision> mod(new RA3FXParticleEventCollision());
				mod->initFromAsset(a, e);
				if (mod->getEventFXListId() != 0 || mod->isKillAfterEvent())
					eventModules.push_back(std::move(mod));
			}
		}
	}

	// 8. Finalize effective shader, render bin, and default draw handlers
	if (type == RA3_FXPARTICLE_PARTICLE && effect.empty())
		effect = "GpuParticle";
	drawn = (type == RA3_FXPARTICLE_GPU_PARTICLE && gpuDraw && !effect.empty()) || type == RA3_FXPARTICLE_PARTICLE;

	static const bool groundAlignedOld = getenv("CSE_RA3_GROUND_ALIGNED_OLD") && getenv("CSE_RA3_GROUND_ALIGNED_OLD")[0] == '1';
	if (type == RA3_FXPARTICLE_PARTICLE && groundAligned && !groundAlignedOld && _stricmp(effect.c_str(), "GpuParticle") == 0)
		effect = "GpuParticleXY";

	static const bool seedsDrawn = getenv("CSE_RA3_SEEDS_DRAWN") && getenv("CSE_RA3_SEEDS_DRAWN")[0] == '1';
	invisible = (type == RA3_FXPARTICLE_PARTICLE && !drawOff && !seedsDrawn);
	if (type == RA3_FXPARTICLE_PARTICLE && !drawModule)
		drawModule.reset(new RA3FXParticleDrawDefault());

	static const bool trails = !getenv("CSE_RA3_TRAILS") || getenv("CSE_RA3_TRAILS")[0] != '0';
	if ((type == RA3_FXPARTICLE_TRAIL || type == RA3_FXPARTICLE_STREAK) && trail && trails)
		drawn = true;

	static const bool lightningOn = !getenv("CSE_RA3_LIGHTNING") || getenv("CSE_RA3_LIGHTNING")[0] != '0';
	if (lightning && lightningOn)
		drawn = true;

	static const bool swarms = !getenv("CSE_RA3_SWARM") || getenv("CSE_RA3_SWARM")[0] != '0';
	if (type == RA3_FXPARTICLE_SWARM && swarm && swarms)
		drawn = true;

	if (_stricmp(effect.c_str(), "GPUParticleOceanDisplacement") == 0)
		bin = RA3_FXBIN_DISPLACEMENT;
	else if (_stricmp(effect.c_str(), "GPUParticleDistortion") == 0)
		bin = RA3_FXBIN_DISTORTION;

	static const bool waves = !getenv("CSE_RA3_WAVES") || getenv("CSE_RA3_WAVES")[0] != '0';
	if (type == RA3_FXPARTICLE_WAVE_PARTICLE)
	{
		drawn = wave && waves;
		bin = RA3_FXBIN_DISPLACEMENT;
	}

	static const bool drawables = !getenv("CSE_RA3_DRAWABLE_PARTICLES") || getenv("CSE_RA3_DRAWABLE_PARTICLES")[0] != '0';
	if (type == RA3_FXPARTICLE_DRAWABLE && drawables)
	{
		const uint32_t v = RA3FXBinary::u32(a, T_DRAWABLE);
		if (v >= 1 && v <= a.refCount && a.refs)
			drawable = a.refs[v - 1].instanceId;
		if (drawable == 0 && objectSetPrimaryDrawable != 0)
			drawable = objectSetPrimaryDrawable;
		if (!drawModule || drawModule->getDrawKind() == RA3_FXDRAW_DEFAULT)
			drawModule.reset(new RA3FXParticleDrawRenderObject());
		const RA3Render::Model *dmdl = drawable != 0 ? RA3Render::model(drawable) : nullptr;
		drawn = (dmdl != nullptr);
		static const bool magSatDistortOld = getenv("CSE_RA3_MAGSAT_DISTORT_OLD") && getenv("CSE_RA3_MAGSAT_DISTORT_OLD")[0] == '1';
		if (!magSatDistortOld && dmdl && RA3Render::modelIsDistorter(*dmdl))
			bin = RA3_FXBIN_DISTORTION;
	}
	if (type == RA3_FXPARTICLE_DRAWABLE)
	{
		const uint32_t refSlot = RA3FXBinary::u32(a, T_DRAWABLE);
		fprintf(stderr, "[ra3particles] %s: type %d, drawable %08x (type %08x), model %s\n",
		        name.c_str(), type, drawable,
		        (refSlot >= 1 && refSlot <= a.refCount && a.refs) ? a.refs[refSlot - 1].typeId : 0u,
		        drawn ? "found" : "not found");
	}
}
