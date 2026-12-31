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

#include "PreRTS.h"

#include "GameLogic/Module/RA3AudioDynamicsCollide.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include <cstdlib>

void RA3AudioDynamicsCollideModuleData::parseSoundBand(INI *ini, void *, void *store, const void *)
{
	const char *lo = ini->getNextToken();
	const char *hi = ini->getNextToken();
	const char *snd = ini->getNextToken();
	if (!lo || !hi || !snd)
		return;
	SoundBand b;
	b.minMagSqr = (Real)atof(lo);
	b.maxMagSqr = (Real)atof(hi);
	b.soundName = snd;
	static_cast<std::vector<SoundBand> *>(store)->push_back(b);
}

void RA3AudioDynamicsCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MinimumImpactVelocity", INI::parseReal, nullptr, offsetof(RA3AudioDynamicsCollideModuleData, m_minImpactVelocity) },
		{ "SoundBand", RA3AudioDynamicsCollideModuleData::parseSoundBand, nullptr, offsetof(RA3AudioDynamicsCollideModuleData, m_soundBands) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AudioDynamicsCollide::RA3AudioDynamicsCollide(Thing *thing, const ModuleData *moduleData)
	: CollideModule(thing, moduleData)
{
}

RA3AudioDynamicsCollide::~RA3AudioDynamicsCollide() {}

void RA3AudioDynamicsCollide::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	Object *obj = getObject();
	if (!obj || obj->isEffectivelyDead())
		return;
	const RA3AudioDynamicsCollideModuleData *d = getRA3AudioDynamicsCollideModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastImpactFrame == now)
		return;

	PhysicsBehavior *phys = obj->getPhysics();
	RA3PhysicsBehavior *ra3Phys = RA3PhysicsBehavior::of(obj);
	const Bool isFlung = RA3WeaponStatuses::isOn(obj, "FLUNG_INTO_AIR") || (ra3Phys && ra3Phys->ra3InFlight());
	if (!isFlung)
		return;

	m_lastImpactFrame = now;
	Real speed = phys ? phys->getVelocityMagnitude() * (Real)LOGICFRAMES_PER_SECOND : 200.0f;
	if (speed <= 0.0f)
		speed = 200.0f;

	if (speed >= d->m_minImpactVelocity && TheAudio)
	{
		const Real magSqr = speed * speed;
		for (const RA3AudioDynamicsCollideModuleData::SoundBand &b : d->m_soundBands)
		{
			if (magSqr >= b.minMagSqr && magSqr <= b.maxMagSqr && !b.soundName.isEmpty())
			{
				AudioEventRTS ev(b.soundName, obj->getID());
				ev.setPosition(obj->getPosition());
				TheAudio->addAudioEvent(&ev);
				break;
			}
		}
	}

	if (other == nullptr && !(ra3Phys && ra3Phys->ra3InFlight()))
		RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", FALSE);
}

void RA3AudioDynamicsCollide::crc(Xfer *xfer) { CollideModule::crc(xfer); }
void RA3AudioDynamicsCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CollideModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_lastImpactFrame);
}
void RA3AudioDynamicsCollide::loadPostProcess() { CollideModule::loadPostProcess(); }
