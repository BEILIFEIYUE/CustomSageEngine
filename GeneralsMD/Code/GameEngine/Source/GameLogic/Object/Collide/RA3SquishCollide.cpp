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

// RA3SquishCollide.cpp -- Red Alert 3's SquishCollide (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3SquishCollide.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
void RA3SquishCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CrushAnimTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SquishCollideModuleData, m_crushAnimTime) },
		{ "CrushKillDelay", INI::parseInt, nullptr, offsetof(RA3SquishCollideModuleData, m_crushKillDelayMs) },
		{ "UseDirectionCheck", INI::parseBool, nullptr, offsetof(RA3SquishCollideModuleData, m_useDirectionCheck) },
		{ "UseVehicleStyleCrush", INI::parseBool, nullptr, offsetof(RA3SquishCollideModuleData, m_useVehicleStyleCrush) },
		{ "AllowAllyCrush", INI::parseBool, nullptr, offsetof(RA3SquishCollideModuleData, m_allowAllyCrush) },
		{ "LevelZeroSquish", INI::parseBool, nullptr, offsetof(RA3SquishCollideModuleData, m_levelZeroSquish) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SquishCollide::RA3SquishCollide( Thing *thing, const ModuleData *moduleData )
	: CollideModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SquishCollide::~RA3SquishCollide()
{
}

//-------------------------------------------------------------------------------------------------
const RA3SquishCollide *RA3SquishCollide::of( const Object *obj )
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3SquishCollide");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<const RA3SquishCollide *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SquishCollide::onCollide( Object *other, const Coord3D *, const Coord3D * )
{
	if (other == nullptr)
		return;
	const RA3SquishCollideModuleData *d = getRA3SquishCollideModuleData();
	if (!d->m_levelZeroSquish)
		return;

	Object *self = getObject();
	const Int ra3Rel = RA3Crush::relation(other, self);
	static const Bool s_crushLog = getenv("GGC_RA3_CRUSH_LOG") != nullptr && getenv("GGC_RA3_CRUSH_LOG")[0] == '1';
	// (7A34E0) with its rules the crush is one, RA3PhysicsBehavior's (the level, the statuses, the direction, the crush weapon): this one
	// is for the games without them. GGC_RA3_SQUISH_TWICE_OLD=1: a level 0 victim killed here too, whatever they say, as before
	const char *twiceOld = GGC_LOGIC_ENV("GGC_RA3_SQUISH_TWICE_OLD");
	if (ra3Rel >= 0 && !(twiceOld != nullptr && twiceOld[0] == '1'))
		return;
	if (s_crushLog && ra3Rel >= 0 && other->getCrusherLevel() > 0 && (ra3Rel == 1) != (other->getRelationship(self) != ALLIES))
		fprintf(stderr, "[crushrule] f%u squish %u %s -> %u %s: rel %d\n", TheGameLogic->getFrame(), (unsigned)other->getID(),
			other->getTemplate()->getName().str(), (unsigned)self->getID(), self->getTemplate()->getName().str(), ra3Rel);
	if (other->getCrusherLevel() > 0 && (ra3Rel >= 0 ? ra3Rel == 1 : other->getRelationship(self) != ALLIES))
	{
		PhysicsBehavior *otherPhysics = other->getPhysics();
		if (otherPhysics == nullptr)
			return;
		const Bool onContact = RA3Crush::crushesOnContact(other, self);
		GeometryInfo myGeom = self->getGeometryInfo();
		myGeom.setMajorRadius(1.0f);
		myGeom.setMinorRadius(1.0f);
		if (!onContact && !ThePartitionManager->geomCollidesWithGeom(other->getPosition(), other->getGeometryInfo(), other->getOrientation(),
			self->getPosition(), myGeom, self->getOrientation()))
			return;

		const Coord3D *vel = otherPhysics->getVelocity();
		const Coord3D *pos = other->getPosition();
		const Coord3D *myPos = self->getPosition();
		Coord3D to;
		to.x = myPos->x - pos->x;
		to.y = myPos->y - pos->y;
		to.z = myPos->z - pos->z;

		const Bool squish = onContact ?
			((fabs(vel->x) >= 0.01f || fabs(vel->y) >= 0.01f || fabs(vel->z) >= 0.01f) &&
			 RA3Crush::directionPasses(other, self, *vel, otherPhysics->getForwardSpeed2D() < 0.0f)) :
			(to.x * vel->x + to.y * vel->y > 0.0f);
		if (squish && RA3Crush::fastEnough(other))
		{
			if (!self->isEffectivelyDead())
			{
				AudioEventRTS crushing = *other->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(other->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_CRUSH;
			damageInfo.in.m_deathType = DEATH_CRUSHED;
			damageInfo.in.m_sourceID = other->getID();
			damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
			self->attemptDamage(&damageInfo);
			self->friend_setUndetectedDefector(FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SquishCollide::crc( Xfer *xfer )
{
	CollideModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SquishCollide::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// 2: (7661F0) being crushed: when it dies and who does it
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CollideModule::xfer( xfer );
	if (version < 2)
		return;
	const ObjectID me = getObject()->getID();
	UnsignedInt frame = 0;
	ObjectID crusher = INVALID_ID;
	Bool crushed = xfer->getXferMode() != XFER_LOAD && RA3Crush::pendingOf( me, frame, crusher );
	xfer->xferBool( &crushed );
	if (!crushed)
		return;
	xfer->xferUnsignedInt( &frame );
	xfer->xferObjectID( &crusher );
	if (xfer->getXferMode() == XFER_LOAD)
		RA3Crush::putPending( me, frame, crusher );
}

//-------------------------------------------------------------------------------------------------
void RA3SquishCollide::loadPostProcess()
{
	CollideModule::loadPostProcess();
}
