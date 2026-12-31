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

#include "GameClient/RA3FXList/RA3FXParticleSysBoneNugget.h"

#include "Common/SageTokenized.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

void RA3FXParticleSysBoneNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	if (tok && tok->valid())
	{
		m_boneName = tok->getString("Bone");
		m_triggerType = (int)tok->getInt("TriggerType", 0);
		m_holdBetweenStateId = (int)tok->getInt("HoldBetweenStateID", 0);
		m_actionType = (int)tok->getInt("ActionType", 0);
		m_requireFrequentUpdate = tok->getBool("RequireFrequentUpdate", false);
		if (const Sage::Asset *pa = tok->getRef("Particle"))
			m_particleTemplateId = pa->instanceId;
		else
			m_particleTemplateId = tok->getU32("Particle");
		const Sage::TokenObject off = tok->object("Offset");
		if (off.valid())
		{
			m_offset[0] = off.getFloat("x", 0.0f);
			m_offset[1] = off.getFloat("y", 0.0f);
			m_offset[2] = off.getFloat("z", 0.0f);
		}
	}
}

void RA3FXParticleSysBoneNugget::doFX(const RA3FXPlayContext & /*ctx*/) const
{
	// Animation-state bone particle binding nugget; retail FXParticleSysBoneNugget::doFX is nullsub 0x00637400.
}
