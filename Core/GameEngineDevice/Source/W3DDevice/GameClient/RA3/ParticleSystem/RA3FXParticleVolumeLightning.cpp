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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeLightning.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

namespace
{

void computeLocalBoltSegment(const RA3FXParticleSystem &sys, float outStart[3], float outEnd[3])
{
	if (sys.aimed)
	{
		outStart[0] = outStart[1] = outStart[2] = 0.0f;
		const float worldDelta[3] = {
			sys.target[0] - sys.where.t[0],
			sys.target[1] - sys.where.t[1],
			sys.target[2] - sys.where.t[2]
		};
		const float invQ[4] = {-sys.where.q[0], -sys.where.q[1], -sys.where.q[2], sys.where.q[3]};
		RA3Render::qrot(invQ, worldDelta, outEnd);
	}
	else if (sys.t && sys.t->lightning)
	{
		for (int k = 0; k < 3; ++k)
		{
			outStart[k] = sys.t->lightningStart[k];
			outEnd[k] = sys.t->lightningEnd[k];
		}
	}
	else
	{
		outStart[0] = outStart[1] = outStart[2] = 0.0f;
		outEnd[0] = outEnd[1] = outEnd[2] = 0.0f;
	}
}

} // namespace

void RA3FXParticleVolumeLightning::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_hollow = offset + 5 <= a.size && a.data[offset + 4] != 0;
}

bool RA3FXParticleVolumeLightning::samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const
{
	float start[3], end[3];
	computeLocalBoltSegment(sys, start, end);
	const float u = m_hollow ? (sys.rand01() < 0.5f ? 0.0f : 1.0f) : sys.rand01();
	for (int k = 0; k < 3; ++k)
		outLocalPos[k] = start[k] + (end[k] - start[k]) * u;
	return true;
}

void RA3FXParticleVolumeLightning::getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
                                                       float speed, float otherSpeed, float outVel[3]) const
{
	float start[3], end[3];
	computeLocalBoltSegment(sys, start, end);
	const float dx = end[0] - start[0];
	const float dy = end[1] - start[1];
	const float len = sqrtf(dx * dx + dy * dy);
	if (len > 1e-4f)
	{
		outVel[0] = (dy / len) * speed;
		outVel[1] = (-dx / len) * speed;
		outVel[2] = otherSpeed;
	}
	else
	{
		RA3FXParticleVolumeModule::getOutwardDirection(sys, localPos, speed, otherSpeed, outVel);
	}
}
