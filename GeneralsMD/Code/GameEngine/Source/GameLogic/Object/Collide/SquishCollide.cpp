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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: SquishCollide.cpp //////////////////////////////////////////////////////////////////////////
// Author:
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/LogicPhysics.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/SquishCollide.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/HijackerUpdate.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/PartitionManager.h"


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SquishCollide::SquishCollide( Thing *thing, const ModuleData* moduleData ) : CollideModule( thing, moduleData )
{

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SquishCollide::~SquishCollide()
{

}

//-------------------------------------------------------------------------------------------------
/** Do the collision */
//-------------------------------------------------------------------------------------------------
void SquishCollide::onCollide( Object *other, const Coord3D *loc, const Coord3D *normal )
{
	// Note that other == null means "collide with ground"
	if (other == nullptr)
		return;

	Object *self = getObject();
	AIUpdateInterface *ai = self->getAI();
	if( ai && ai->getGoalObject() == other )
	{
		//We are actually targeting the other object to do something to! Don't allow them to crush us in the following
		//special circumstances:

		//Hijacking!
		static NameKeyType key_HijackerUpdate = NAMEKEY( "HijackerUpdate" );
		HijackerUpdate *hijackUpdate = (HijackerUpdate*)self->findUpdateModule( key_HijackerUpdate );
		if( hijackUpdate )
		{
			return;
		}

		//TNT hunter placing a charge!
		SpecialAbilityUpdate *saUpdate = self->findSpecialAbilityUpdate( SPECIAL_TANKHUNTER_TNT_ATTACK );
		if( saUpdate && saUpdate->isActive() )
		{
			return;
		}
	}

	// order matters: we want to know if IT considers ME to be an ally (a reversal of the usual situation)
	// OpenCNC (rules 4, round 24 C 24.6.2, E1: 7A34E0's ally rule, LogicPhysics::ra3CrushRelation): a neutral or a friend
	// only by its exceptions; Generals' (not a friend) otherwise
	const Int ra3Rel = LogicPhysics::ra3CrushRelation(other, getObject());
	static const Bool s_crushLog = getenv("GGC_RA3_CRUSH_LOG") != nullptr && getenv("GGC_RA3_CRUSH_LOG")[0] == '1';
	if (s_crushLog && ra3Rel >= 0 && other->getCrusherLevel() > 0 && (ra3Rel == 1) != (other->getRelationship(getObject()) != ALLIES))
		fprintf(stderr, "[crushrule] f%u squish %u %s -> %u %s: rel %d\n", TheGameLogic->getFrame(), (unsigned)other->getID(),
			other->getTemplate()->getName().str(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), ra3Rel);
	if( other->getCrusherLevel() > 0 && (ra3Rel >= 0 ? ra3Rel == 1 : other->getRelationship(getObject()) != ALLIES))
	{
		PhysicsBehavior *otherPhysics = other->getPhysics();
		if (otherPhysics == nullptr)
			return;

		// OpenCNC (rules 4; IDA round 23 reader C, 23.6.5: SquishCollide's onCollide 7A34E0, E1 + E2): Red Alert 3's squish
		// is this contact itself, the victim not behind the crusher (LogicPhysics::crushDirectionPasses), the crusher on the
		// move (as PhysicsBehavior's crush). GGC_RA3_CRUSH_CONTACT_OLD=1: Generals' 1.0 radius and "moving toward", as before
		const Bool onContact = LogicPhysics::crushesOnContact(other, self);
		// use a 1.0 crush radius so the tank has to actually hit the infantry.
 		GeometryInfo myGeom = self->getGeometryInfo();
		myGeom.setMajorRadius(1.0f);
		myGeom.setMinorRadius(1.0f);
		if (!onContact && !ThePartitionManager->geomCollidesWithGeom(other->getPosition(), other->getGeometryInfo(), other->getOrientation(),
			self->getPosition(), myGeom, self->getOrientation())) {
			return;
		}

		// only squish if tank is moving toward victim
		const Coord3D *vel = otherPhysics->getVelocity();
		const Coord3D *pos = other->getPosition();
		const Coord3D *myPos = getObject()->getPosition();
		Coord3D to;

		to.x = myPos->x - pos->x;
		to.y = myPos->y - pos->y;
		to.z = myPos->z - pos->z;

		const Bool squish = onContact ?
			((fabs(vel->x) >= 0.01f || fabs(vel->y) >= 0.01f || fabs(vel->z) >= 0.01f) &&
			 LogicPhysics::crushDirectionPasses(other, self, *vel, otherPhysics->getForwardSpeed2D() < 0.0f)) :
			(to.x * vel->x + to.y * vel->y > 0.0f);
		if (squish && LogicPhysics::ra3CrushFastEnough(other))	// (24.6.3: 78E220's MinCrushVelocityPercent)
		{
			// OpenCNC (Red Alert 3, R5.12): the crusher's crushing sound (its SoundCrushing), as it crushes
			if (LogicPhysics::crusherPlaysCrushingSound(other) && !getObject()->isEffectivelyDead())
			{
				AudioEventRTS crushing = *other->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(other->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_CRUSH;
			damageInfo.in.m_deathType = DEATH_CRUSHED;
			damageInfo.in.m_sourceID = other->getID();
			damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;			// make sure they die
			getObject()->attemptDamage( &damageInfo );
			getObject()->friend_setUndetectedDefector( FALSE );// My secret is out
		}


  }
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SquishCollide::crc( Xfer *xfer )
{

	// extend base class
	CollideModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SquishCollide::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	CollideModule::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SquishCollide::loadPostProcess()
{

	// extend base class
	CollideModule::loadPostProcess();

}
