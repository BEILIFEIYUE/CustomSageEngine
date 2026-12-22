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

// FILE: ObjectCreationList.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, December 2001
// Desc:   ObjectCreationList descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_SHADOW_NAMES								// for TheShadowNames[]
#define DEFINE_WEAPONSLOTTYPE_NAMES

#define NO_DEBUG_CRC

#include "Common/AudioEventRTS.h"
#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/GameLOD.h"

#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Shadow.h"

#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DeliverPayloadAIUpdate.h"
#include "GameLogic/Module/FloatUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SpecialPowerCompletionDie.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RadiusDecalUpdate.h"
#include "GameLogic/Module/RA3FlungUpdate.h"
#include "GameLogic/Module/RA3ParabolicCurveUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

#include "GameLogic/AIPathfind.h"
#include "Common/LogicSwitch.h"	// OpenCNC (E128 12-01, the OCL package 1)
#include "Common/SageBinaryBinder.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3ShipSlowDeathBehavior.h"	// OpenCNC (rules 4, E270 12-16, WRECK_FALL) a wreck's sideways speed from its maker
#include "GameLogic/Module/SpecialPowerModule.h"


#include "Common/CRCDebug.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions


///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

ObjectCreationListStore *TheObjectCreationListStore = nullptr;					///< the ObjectCreationList store definition

// OpenCNC (rules 4, E128 12-01, the OCL package 1; claude_docs/oclpkg1_1201.md): its switches (not set: the new ways)
static Bool ra3OclMoveOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_MOVE_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclBusyOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_BUSY_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclInheritOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_INHERIT_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclAngleOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_ANGLE_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclNuggetOrderOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_NUGGET_ORDER_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
// OpenCNC (rules 4, E150 12-05, the OCL package 2 6A; claude_docs/oclpkg2_1205.md): its switches (not set: the new ways)
static Bool ra3FlingPrimaryOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_FLING_PRIMARY_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclForceOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_FORCE_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclDrawsOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_DRAWS_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclLayerOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_LAYER_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
static Bool ra3OclProducerOn() { const char *v = GGC_LOGIC_ENV("GGC_RA3_OCL_PRODUCER_OLD"); return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1'); }
/// (OC-4) RA3AngleMode: none given (the engine's disposition decides), ABSOLUTE_ANGLE, RELATIVE_ANGLE, none of Red Alert 3's
/// facings (not set)
enum { RA3_ANGLE_UNSET = 0, RA3_ANGLE_ABSOLUTE, RA3_ANGLE_RELATIVE, RA3_ANGLE_NONE };
static const char *const RA3OclAngleModeNames[] = { "UNSET", "ABSOLUTE", "RELATIVE", "NONE", nullptr };

//-------------------------------------------------------------------------------------------------
static void adjustVector(Coord3D *vec, const Matrix3D* mtx)
{
	if (mtx)
	{
		Vector3 vectmp;
		vectmp.X = vec->x;
		vectmp.Y = vec->y;
		vectmp.Z = vec->z;
		vectmp = mtx->Rotate_Vector(vectmp);
		vec->x = vectmp.X;
		vec->y = vectmp.Y;
		vec->z = vectmp.Z;
	}
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE CLASSES ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
Object* ObjectCreationNugget::create( const Object* primary, const Object* secondary, UnsignedInt lifetimeFrames ) const
{
	return create( primary, primary ? primary->getPosition() : nullptr, secondary ? secondary->getPosition() : nullptr, INVALID_ANGLE, lifetimeFrames );
}

//-------------------------------------------------------------------------------------------------
//void ObjectCreationNugget::create( const Object* primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames ) const
//{
//	create( primaryObj, primary ? primary->getPosition() : nullptr, secondary ? secondary->getPosition() : nullptr, angle, lifetimeFrames );
//}

//-------------------------------------------------------------------------------------------------
//This one is called only when we have a nugget that doesn't care about createOwner.
Object* ObjectCreationNugget::create( const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Bool createOwner, UnsignedInt lifetimeFrames ) const
{
	return create( primaryObj, primary, secondary, INVALID_ANGLE, lifetimeFrames );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class FireWeaponNugget : public ObjectCreationNugget
{
	friend class ObjectCreationListStore;
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(FireWeaponNugget, "FireWeaponNugget")
public:
	virtual Int ra3OrderKind() const override { return 1; }	///< OpenCNC (rules 4, E128 12-01, OC-8)

public:

	FireWeaponNugget() :
    m_weapon(nullptr)
	{
	}

	virtual Object* create( const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (!primaryObj || !primary || !secondary)
		{
			DEBUG_CRASH(("You must have a primary and secondary source for this effect"));
      return nullptr;
    }

	  if (m_weapon)
	  {
		  TheWeaponStore->createAndFireTempWeapon( m_weapon, primaryObj, secondary );
	  }
		return nullptr;
  }

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "Weapon", INI::parseWeaponTemplate,	nullptr, offsetof( FireWeaponNugget, m_weapon ) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		FireWeaponNugget* nugget = newInstance(FireWeaponNugget);
		ini->initFromINI(nugget, myFieldParse);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

private:
	const WeaponTemplate* m_weapon;
};
EMPTY_DTOR(FireWeaponNugget)

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class AttackNugget : public ObjectCreationNugget
{
	friend class ObjectCreationListStore;
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(AttackNugget, "AttackNugget")
public:
	virtual Int ra3OrderKind() const override { return 2; }	///< OpenCNC (rules 4, E128 12-01, OC-8)
public:

	AttackNugget() :
    m_numberOfShots(1),
		m_weaponSlot(PRIMARY_WEAPON),
		m_deliveryDecalRadius(0)
	{
	}

	virtual Object* create( const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (!primaryObj || !primary || !secondary)
		{
			DEBUG_CRASH(("You must have a primary and secondary source for this effect"));
      return nullptr;
    }

		// Star trekkin, across the universe.
		// Boldly going forward now, cause we can't find reverse!

		// 1:30 left on the clock, Demo looming, should I de-const all of OCL since this one effect needs the
		// Primary to help make the objects?  Should I rewrite superweapons to completely subsume them
		// into normal special powers, so I can have a spell attack with a global timer and a spinny clock?
		// Should I const cast?  Should I eat them?  No!  I'd rather hurt them stomp them crush them hurt them
		// stomp them while I dance!  Down.  Those insects make me dance!  Down.  I'll hurt them while I dance.

		Object *primaryObject = const_cast<Object *>(primaryObj);
		AIUpdateInterface *ai = primaryObject->getAIUpdateInterface();
		if( ai )
		{
			// lock merely fires till the weapon is empty or the attack is "done"
			primaryObject->setWeaponLock( m_weaponSlot, LOCKED_TEMPORARILY );
			ai->aiAttackPosition( secondary, m_numberOfShots, CMD_FROM_AI );
		}

		static NameKeyType key_RadiusDecalUpdate = NAMEKEY("RadiusDecalUpdate");
		RadiusDecalUpdate *rd = (RadiusDecalUpdate*)primaryObject->findUpdateModule(key_RadiusDecalUpdate);
		if (rd)
		{
			rd->createRadiusDecal(m_deliveryDecalTemplate, m_deliveryDecalRadius, *secondary);
			rd->killWhenNoLongerAttacking(true);
		}
		return nullptr;
  }

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "NumberOfShots",	INI::parseInt,				nullptr, offsetof( AttackNugget, m_numberOfShots ) },
			{ "WeaponSlot",			INI::parseLookupList,	TheWeaponSlotTypeNamesLookupList, offsetof( AttackNugget, m_weaponSlot ) },
			{ "DeliveryDecal",				RadiusDecalTemplate::parseRadiusDecalTemplate,	nullptr, offsetof( AttackNugget, m_deliveryDecalTemplate ) },
			{ "DeliveryDecalRadius",	INI::parseReal, nullptr, offsetof(AttackNugget, m_deliveryDecalRadius) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		AttackNugget* nugget = newInstance(AttackNugget);
		ini->initFromINI(nugget, myFieldParse);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

private:
	RadiusDecalTemplate	m_deliveryDecalTemplate;
	Real								m_deliveryDecalRadius;
	Int									m_numberOfShots;
	WeaponSlotType			m_weaponSlot;
};
EMPTY_DTOR(AttackNugget)

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class DeliverPayloadNugget : public ObjectCreationNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(DeliverPayloadNugget, "DeliverPayloadNugget")
public:

	DeliverPayloadNugget() :
		m_startAtPreferredHeight(true),
		m_startAtMaxSpeed(false),
		m_formationSize(1),
		m_formationSpacing(25.0f),
		m_errorRadius(0.0f),
		m_delayDeliveryFramesMax(0),
		m_convergenceFactor( 0.0f )
	{
		//Note: m_data is constructed with default values.
		m_payload.clear();
		m_putInContainerName.clear();
		m_transportName.clear();
	}

	virtual Object* create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		return create( primaryObj, primary, secondary, true, lifetimeFrames );
	}

	virtual Object* create(const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Bool createOwner, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (!primaryObj || !primary || !secondary)
		{
			DEBUG_CRASH(("You must have a primary and secondary source for this effect"));
      return nullptr;
    }

		Team* owner = primaryObj ? primaryObj->getControllingPlayer()->getDefaultTeam() : nullptr;


		//What I'm doing for the purposes of the formations is to calculate the relative positions of
		//each member of the formation. To do so, we take the vector from the target location to the
		//lead plane location, normalize it, then rotate it 90 degrees (CW and CCW). When we add the
		//resultant vectors to the initial vectors, we can calculate the delta positions for each plane.
		Real CCWx = 0.0f, CCWy = 0.0f, CWx = 0.0f, CWy = 0.0f;

		if( m_formationSize > 1 )
		{
			//Get the delta x and y values from the target to the origin.
			Real dx = primary->x - secondary->x;
			Real dy = primary->y - secondary->y;

			//Calc length
			Real length = sqrt( dx*dx + dy*dy );

			//Normalize length
			dx /= length;
			dy /= length;

			//Rotate 90 degrees CCW.
			Real radians = 90.0f * PI / 180.0f;
			Real s = Sin( radians );
			Real c = Cos( radians );
			CCWx = dx * c + dy * -s + dx;
			CCWy = dx * s + dy * c + dy;

			//Rotate 90 degrees CW
			s = Sin( -radians );
			c = Cos( -radians );
			CWx = dx * c + dy * -s + dx;
			CWy = dx * s + dy * c + dy;
		}

		Object *firstTransport = nullptr;
		for( UnsignedInt formationIndex = 0; formationIndex < m_formationSize; formationIndex++ )
		{
			Coord3D offset;
			offset.zero();

			Int offsetMultiplier = ( formationIndex + 1 ) / 2 * m_formationSpacing;

			if( formationIndex % 2 )
			{
				//Formation index is odd -- use the CCW deltas
				offset.x = CCWx * offsetMultiplier;
				offset.y = CCWy * offsetMultiplier;
			}
			else
			{
				//Formation index is even -- use the CW deltas
				offset.x = CWx * offsetMultiplier;
				offset.y = CWy * offsetMultiplier;
			}

			Coord3D startPos = *primary;
			Coord3D moveToPos = *secondary;
			startPos.add( offset );
			//Also give our moveToPos the same offset to maintain perfect formation.
			moveToPos.add( offset );

			Coord3D targetPos = *secondary;


			//Our target position only applies when using fireweapon and when we have multiple planes,
			//as is the case with the napalm strike. The target position either be somewhere between the
			//moveToPos of the lead plane and that of the relative offset -- determined by the convergenceFactor.
			targetPos.x += offset.x * (1.0f - m_convergenceFactor);
			targetPos.y += offset.y * (1.0f - m_convergenceFactor);


			// first guy in each formation is always spot-on (to keep targeting cursor well-matched)
			if ( m_errorRadius > 1.0f && formationIndex > 0 )
			{
				Real randomRadius = GameLogicRandomValueReal(0, m_errorRadius );
				Real randomAngle = GameLogicRandomValueReal(0, PI*2 );
				targetPos.x += randomRadius * Cos( randomAngle );
				targetPos.y += randomRadius * Sin( randomAngle );
			}


			Real orient = DETMATH_atan2( moveToPos.y - startPos.y, moveToPos.x - startPos.x);
			if( m_data.m_distToTarget > 0 )
			{
				const Real SLOP = 1.5f;
				startPos.x -= Cos(orient) * m_data.m_distToTarget * SLOP;
				startPos.y -= Sin(orient) * m_data.m_distToTarget * SLOP;
			}

			Object *transport;

			if( createOwner )
			{
				const ThingTemplate* ttn = TheThingFactory->findTemplate(m_transportName);
				transport = TheThingFactory->newObject( ttn, owner );
				if( !transport )
				{
					return nullptr;
				}
				if( !firstTransport )
				{
					firstTransport = transport;
				}
				transport->setPosition(&startPos);
				transport->setOrientation(orient);
				transport->setProducer(primaryObj);
				//Adding this nifty flag allows enemy players to target it manually with weapons :)
				transport->setScriptStatus( OBJECT_STATUS_SCRIPT_TARGETABLE );

				if ( m_delayDeliveryFramesMax > 0 )
				{
					transport->setDisabledUntil( DISABLED_DEFAULT, TheGameLogic->getFrame() + GameLogicRandomValue(0, m_delayDeliveryFramesMax) );
				}
			}
			else
			{
				transport = (Object*)primaryObj;
			}

			// Notify special power tracking
			SpecialPowerCompletionDie *die = transport->findSpecialPowerCompletionDie();
			if (die)
			{
				if (formationIndex == 0)
					die->setCreator(primaryObj->getID());
				else
					die->setCreator(INVALID_ID);
			}

			static NameKeyType key_DeliverPayloadAIUpdate = NAMEKEY("DeliverPayloadAIUpdate");
			DeliverPayloadAIUpdate *ai = (DeliverPayloadAIUpdate*)transport->findUpdateModule(key_DeliverPayloadAIUpdate);
			if( ai )
			{
				if( m_startAtMaxSpeed && createOwner )
				{
					PhysicsBehavior* physics = transport->getPhysics();
					if (physics)
					{
						Coord3D startingForce = *transport->getUnitDirectionVector2D();
						Real maxSpeed = ai->getCurLocomotor()->getMaxSpeedForCondition(transport->getBodyModule()->getDamageState());
						Real factor = maxSpeed * physics->getMass();
						startingForce.x *= factor;
						startingForce.y *= factor;
						startingForce.z *= factor;
						physics->applyMotiveForce( &startingForce );
					}
				}

				// only the first guy in each formation gets a delivery decal
				DeliverPayloadData data = m_data;
				if (formationIndex != 0)
					data.m_deliveryDecalRadius = 0;
				ai->deliverPayload( &moveToPos, &targetPos, &data );
				if( m_startAtPreferredHeight && createOwner )
				{
					startPos.z = TheTerrainLogic->getGroundHeight(startPos.x, startPos.y) + ai->getCurLocomotor()->getPreferredHeight();
					transport->setPosition(&startPos);
				}

				const ThingTemplate* putInContainerTmpl = m_putInContainerName.isEmpty() ? nullptr : TheThingFactory->findTemplate(m_putInContainerName);
				for (std::vector<Payload>::const_iterator it = m_payload.begin(); it != m_payload.end(); ++it)
  			{
					const ThingTemplate* payloadTmpl = TheThingFactory->findTemplate(it->m_payloadName);
					if( !payloadTmpl )
					{
						DEBUG_CRASH( ("DeliverPayloadNugget::create() -- %s couldn't create %s (template not found).",
							transport->getTemplate()->getName().str(), it->m_payloadName.str() ) );
						return nullptr;
					}
					for (int i = 0; i < it->m_payloadCount; ++i)
					{
						Object* payload = TheThingFactory->newObject( payloadTmpl, owner );
						payload->setPosition(&startPos);
						payload->setProducer(transport);

						// Notify special power tracking
						SpecialPowerCompletionDie *die = payload->findSpecialPowerCompletionDie();
						if (die)
						{
							if (formationIndex == 0 && i == 0)
								die->setCreator(primaryObj->getID());
							else
								die->setCreator(INVALID_ID);
						}

						if (putInContainerTmpl)
						{
							Object* container = TheThingFactory->newObject( putInContainerTmpl, owner );
							container->setPosition(&startPos);
							container->setProducer(transport);

							// Notify special power tracking
							SpecialPowerCompletionDie *die = container->findSpecialPowerCompletionDie();
							if (die)
							{
								if (formationIndex == 0 && i == 0)
									die->setCreator(primaryObj->getID());
								else
									die->setCreator(INVALID_ID);
							}

							if (container->getContain() && container->getContain()->isValidContainerFor(payload, true))
							{
								container->getContain()->addToContain(payload);
								payload = container;
							}
							else
							{
								DEBUG_CRASH(("DeliverPayload: PutInContainer %s is full, or not valid for the payload %s!",m_putInContainerName.str(),it->m_payloadName.str()));
							}
						}

						if (transport->getContain() && transport->getContain()->isValidContainerFor(payload, true))
						{
							transport->getContain()->addToContain(payload);
						}
						else
						{
							DEBUG_CRASH(("DeliverPayload: transport %s is full, or not valid for the payload %s!",m_transportName.str(),it->m_payloadName.str()));
						}
					}
				}
			}
			else
			{
				DEBUG_CRASH(("You should really have a DeliverPayloadAIUpdate here"));
			}
		}
		return firstTransport;
	}

	static void parsePayload( INI* ini, void *instance, void *store, const void* /*userData*/ )
	{
		DeliverPayloadNugget* self = (DeliverPayloadNugget*)instance;
		const char* name = ini->getNextToken();
		const char* countStr = ini->getNextTokenOrNull();
		Int count = countStr ? INI::scanInt(countStr) : 1;

		Payload p;
		p.m_payloadName.set(name);
		p.m_payloadCount = count;
		self->m_payload.push_back(p);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			//***************************************************************
			//OBJECT CREATION LIST SPECIFIC DATA -- once created data no longer needed
			//The transport(s) that carry all the payload items (and initial physics information)
			{ "Transport",								INI::parseAsciiString,				nullptr, offsetof(DeliverPayloadNugget, m_transportName) },
			{ "StartAtPreferredHeight",		INI::parseBool,								nullptr, offsetof(DeliverPayloadNugget, m_startAtPreferredHeight) },
			{ "StartAtMaxSpeed",					INI::parseBool,								nullptr, offsetof(DeliverPayloadNugget, m_startAtMaxSpeed) },

			//For multiple transports, this defines the formation (and convergence if all weapons will hit same target)
			{ "FormationSize",						INI::parseUnsignedInt,					nullptr, offsetof( DeliverPayloadNugget, m_formationSize) },
			{ "FormationSpacing",					INI::parseReal,									nullptr, offsetof( DeliverPayloadNugget, m_formationSpacing) },
			{ "WeaponConvergenceFactor",	INI::parseReal,									nullptr, offsetof( DeliverPayloadNugget, m_convergenceFactor ) },
			{ "WeaponErrorRadius",				INI::parseReal,									nullptr, offsetof( DeliverPayloadNugget, m_errorRadius ) },
			{ "DelayDeliveryMax",					INI::parseDurationUnsignedInt,	nullptr, offsetof( DeliverPayloadNugget, m_delayDeliveryFramesMax ) },

			//Payload information (it's all created now and stored inside)
			{ "Payload",									parsePayload,									nullptr, 0 },
			{ "PutInContainer",						INI::parseAsciiString,				nullptr, offsetof( DeliverPayloadNugget, m_putInContainerName) },
			//END OBJECT CREATION LIST SPECIFIC DATA
			//***************************************************************

			//***************************************************************
			//DELIVERPAYLOADDATA contains the rest (and most) of the parsed data.
			//***************************************************************
			{ nullptr, nullptr, nullptr, 0 }
		};

		DeliverPayloadNugget* nugget = newInstance(DeliverPayloadNugget);

		MultiIniFieldParse p;
		p.add(myFieldParse);
		p.add(DeliverPayloadData::getFieldParse(), offsetof( DeliverPayloadNugget, m_data ));
 		ini->initFromINIMulti(nugget, p);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

private:

	struct Payload
	{
		AsciiString m_payloadName;
		Int m_payloadCount;
	};

	//Specific data needed to create the transport(s), internal payload, and initial physics.
  AsciiString           m_transportName;
	AsciiString						m_putInContainerName;
	std::vector<Payload>	m_payload;
	Real									m_formationSpacing;
	Real									m_convergenceFactor;
	Real									m_errorRadius;
	UnsignedInt						m_delayDeliveryFramesMax;
	UnsignedInt						m_formationSize;
	Bool									m_startAtPreferredHeight;
	Bool									m_startAtMaxSpeed;

	//AI specific data passed over to DeliverPayloadAIUpdate::deliver()
	DeliverPayloadData		m_data;
};
EMPTY_DTOR(DeliverPayloadNugget)

//-------------------------------------------------------------------------------------------------
static void calcRandomForce(Real minMag, Real maxMag, Real minPitch, Real maxPitch, Coord3D* force)
{
	Real angle = GameLogicRandomValueReal(0, 2*PI);
	Real pitch = GameLogicRandomValueReal(minPitch, maxPitch);
	Real mag = GameLogicRandomValueReal(minMag, maxMag);

	Matrix3D mtx(1);
	mtx.Scale(mag);
	mtx.Rotate_Z(angle);
	mtx.Rotate_Y(-pitch);

	Vector3 v = mtx.Get_X_Vector();

	force->x = v.X;
	force->y = v.Y;
	force->z = v.Z;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E150 12-05, OC-5 (e); 7BF320 -> its random force, E1: ocl_audit_1130-cont 3-5) RANDOM_FORCE as the original
// draws it: its yaw minYaw..maxYaw (MinForceYaw..MaxForceYaw, 0..359d, plus the source's facing: the caller), its pitch, its size
static void ra3CalcRandomForce(Real minMag, Real maxMag, Real minYaw, Real maxYaw, Real minPitch, Real maxPitch, Coord3D* force)
{
	Real angle = GameLogicRandomValueReal(minYaw, maxYaw);
	Real pitch = GameLogicRandomValueReal(minPitch, maxPitch);
	Real mag = GameLogicRandomValueReal(minMag, maxMag);

	Matrix3D mtx(1);
	mtx.Scale(mag);
	mtx.Rotate_Z(angle);
	mtx.Rotate_Y(-pitch);

	Vector3 v = mtx.Get_X_Vector();

	force->x = v.X;
	force->y = v.Y;
	force->z = v.Z;
}


//-------------------------------------------------------------------------------------------------
class ApplyRandomForceNugget : public ObjectCreationNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ApplyRandomForceNugget, "ApplyRandomForceNugget")
public:

	ApplyRandomForceNugget() :
		m_spinRate(0.0f),
		m_minMag(0.0f),
		m_maxMag(0.0f),
		m_minPitch(0.0f),
		m_maxPitch(0.0f)
	{
	}

	virtual Object* create( const Object* primary, const Object* secondary, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (primary)
		{
			/// @todo srj -- ack. const_cast is evil.
			PhysicsBehavior* p = const_cast<Object*>(primary)->getPhysics();
      if (p)
      {
				Coord3D force;
				calcRandomForce(m_minMag, m_maxMag, m_minPitch, m_maxPitch, &force);
				p->applyForce(&force);

			  Real yaw = GameLogicRandomValueReal( -m_spinRate, m_spinRate );
			  Real roll = GameLogicRandomValueReal( -m_spinRate, m_spinRate );
			  Real pitch = GameLogicRandomValueReal( -m_spinRate, m_spinRate );
			  p->setYawRate(yaw);
			  p->setRollRate(roll);
			  p->setPitchRate(pitch);
      }
      else
      {
  			DEBUG_CRASH(("You must have a Physics module source for this effect"));
      }
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
		return nullptr;
	}

	virtual Object* create(const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		DEBUG_CRASH(("You must call this effect with an object, not a location"));
		return nullptr;
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "SpinRate",					INI::parseAngularVelocityReal,	nullptr, offsetof(ApplyRandomForceNugget, m_spinRate) },
			{ "MinForceMagnitude",	INI::parseReal,	nullptr, offsetof(ApplyRandomForceNugget, m_minMag) },
			{ "MaxForceMagnitude",	INI::parseReal,	nullptr, offsetof(ApplyRandomForceNugget, m_maxMag) },
			{ "MinForcePitch",	INI::parseAngleReal,	nullptr, offsetof(ApplyRandomForceNugget, m_minPitch) },
			{ "MaxForcePitch",	INI::parseAngleReal,	nullptr, offsetof(ApplyRandomForceNugget, m_maxPitch) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		ApplyRandomForceNugget* nugget = newInstance(ApplyRandomForceNugget);
		ini->initFromINI(nugget, myFieldParse);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

protected:

private:
	Real											m_spinRate;
	Real											m_minMag, m_maxMag;
	Real											m_minPitch, m_maxPitch;
};
EMPTY_DTOR(ApplyRandomForceNugget)

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, R6.7 (3)): Red Alert 3's FlingObject: objects thrown from far off at the target (the Orbital
// Refuse's debris and meteors). Each is made Offset above a point DistanceMin..DistanceMax from the target, at an angle
// AngleMin..AngleMax (degrees, on the map), and flies to a point LandMin..LandMax from the target on the ground at Speed
// a logic frame (its RA3FlungUpdate), where it dies.
class RA3FlingObjectNugget : public ObjectCreationNugget
{
	friend class ObjectCreationListStore;
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3FlingObjectNugget, "RA3FlingObjectNugget")
public:
	virtual Int ra3OrderKind() const override { return 3; }	///< OpenCNC (rules 4, E128 12-01, OC-8)
public:

	RA3FlingObjectNugget() : m_count(1), m_distanceMin(0), m_distanceMax(0), m_angleMin(0), m_angleMax(0), m_landMin(0),
		m_landMax(0), m_speed(1)
	{
		m_offset.zero();
	}

	virtual Object* create(const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (!primary)
			return nullptr;
		const ThingTemplate *tt = TheThingFactory->findTemplate(m_objectName);
		if (!tt)
			return nullptr;
		Team *team = primaryObj && primaryObj->getControllingPlayer() ? primaryObj->getControllingPlayer()->getDefaultTeam()
		                                                             : ThePlayerList->getNeutralPlayer()->getDefaultTeam();
		// (R6.8) round the target (a weapon's OCL made at the shooter: its secondary place is where the shot goes)
		const Coord3D &target = secondary ? *secondary : *primary;
		// OpenCNC (rules 4, E150 12-05, OC-7 / OC-5 (d)) the original's way (ra3Create). GGC_RA3_FLING_PRIMARY_OLD=1: as before
		if (ra3FlingPrimaryOn())
			return ra3Create(tt, team, primaryObj, target);
		Object *first = nullptr;
		for (Int i = 0; i < m_count; ++i)
		{
			const Real a = GameLogicRandomValueReal(m_angleMin, m_angleMax) * PI / 180.0f;
			const Real d = GameLogicRandomValueReal(m_distanceMin, m_distanceMax);
			Coord3D from;
			from.x = target.x + DETMATH_cosf(a) * d + m_offset.x;
			from.y = target.y + DETMATH_sinf(a) * d + m_offset.y;
			from.z = TheTerrainLogic->getGroundHeight(target.x, target.y) + m_offset.z;
			const Real la = GameLogicRandomValueReal(0.0f, 2.0f * PI);
			const Real ld = GameLogicRandomValueReal(m_landMin, m_landMax);
			Coord3D to;
			to.x = target.x + DETMATH_cosf(la) * ld;
			to.y = target.y + DETMATH_sinf(la) * ld;
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
			Object *obj = TheThingFactory->newObject(tt, team);
			if (!obj)
				continue;
			obj->setProducer(primaryObj);
			obj->setPosition(&from);
			obj->setOrientation(DETMATH_atan2f(to.y - from.y, to.x - from.x));
			if (RA3FlungUpdate *flung = RA3FlungUpdate::of(obj))
				flung->launch(to, m_speed, m_initialDelay);
			else
				obj->setPosition(&to);
			if (!first)
				first = obj;
		}
		return first;
	}

	/// OpenCNC (rules 4, E150 12-05, OC-7 / OC-5 (d); 7799B0 -> 75D740, E1: R43B-6, ocl_tools/f_fling.c) each one as the original's: its
	/// distance, then its angle (the degrees taken to radians before the draw); from the centre (the place it is called at: the shot's)
	/// at them, plus Offset (not turned), z the centre's plus Offset's (not the ground's); UsePrimaryObjectForOffsets: moved a quarter of
	/// the way to the primary object (the shooter: the Proton Collider), xy only; made (its roll); the landing: with DistanceAtTarget at
	/// its own angle (UsePrimary: the five beams' pentagon) or at Rand(0, 360) taken as radians (the original's, kept: oclpkg2 bugs),
	/// DistanceAtTarget away, z the centre's; without, the centre itself and no draws
	Object *ra3Create(const ThingTemplate *tt, Team *team, const Object *primaryObj, const Coord3D &center) const
	{
		Object *first = nullptr;
		for (Int i = 0; i < m_count; ++i)
		{
			const Real d = GameLogicRandomValueReal(m_distanceMin, m_distanceMax);
			const Real a = GameLogicRandomValueReal(m_angleMin * (PI / 180.0f), m_angleMax * (PI / 180.0f));
			Coord3D from;
			from.x = center.x + DETMATH_cosf(a) * d + m_offset.x;
			from.y = center.y + DETMATH_sinf(a) * d + m_offset.y;
			from.z = center.z + m_offset.z;
			if (m_ra3UsePrimary && primaryObj != nullptr)
			{
				const Coord3D &p = *primaryObj->getPosition();
				const Real dx = p.x - center.x, dy = p.y - center.y, dz = p.z - center.z;
				const Real len2 = dx * dx + dz * dz + dy * dy;
				const Real k = sqrtf(len2) * 0.25f;
				const Real inv = len2 != 0.0f ? 1.0f / sqrtf(len2) : 0.0f;
				from.x += dx * inv * k;
				from.y += dy * inv * k;
			}
			Object *obj = TheThingFactory->newObject(tt, team);
			if (!obj)
				continue;
			Coord3D to = center;
			if (m_ra3HasLand)
			{
				const Real la = m_ra3UsePrimary ? a : GameLogicRandomValueReal(0.0f, 360.0f);
				const Real ld = GameLogicRandomValueReal(m_landMin, m_landMax);
				to.x += DETMATH_cosf(la) * ld;
				to.y += DETMATH_sinf(la) * ld;
			}
			obj->setProducer(primaryObj);
			obj->setPosition(&from);
			obj->setOrientation(DETMATH_atan2f(to.y - from.y, to.x - from.x));
			if (RA3FlungUpdate *flung = RA3FlungUpdate::of(obj))
				flung->launch(to, m_speed, m_initialDelay);
			else
				obj->setPosition(&to);
			if (!first)
				first = obj;
		}
		return first;
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "ObjectName",  INI::parseAsciiString, nullptr, offsetof(RA3FlingObjectNugget, m_objectName) },
			{ "Count",       INI::parseInt,         nullptr, offsetof(RA3FlingObjectNugget, m_count) },
			{ "Offset",      INI::parseCoord3D,     nullptr, offsetof(RA3FlingObjectNugget, m_offset) },
			{ "DistanceMin", INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_distanceMin) },
			{ "DistanceMax", INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_distanceMax) },
			{ "AngleMin",    INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_angleMin) },
			{ "AngleMax",    INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_angleMax) },
			{ "LandMin",     INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_landMin) },
			{ "LandMax",     INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_landMax) },
			{ "Speed",       INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_speed) },
			{ "Height",      INI::parseReal,        nullptr, offsetof(RA3FlingObjectNugget, m_height) },
			{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3FlingObjectNugget, m_initialDelay) },
			// OpenCNC (rules 4, E150 12-05, OC-7): the importer's keys, read under rules 4 (GGC_RA3_FLING_PRIMARY_OLD)
			{ "RA3UsePrimaryForOffsets", INI::parseBool, nullptr, offsetof(RA3FlingObjectNugget, m_ra3UsePrimary) },
			{ "RA3HasLandDistance", INI::parseBool, nullptr, offsetof(RA3FlingObjectNugget, m_ra3HasLand) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		RA3FlingObjectNugget* nugget = newInstance(RA3FlingObjectNugget);
		ini->initFromINI(nugget, myFieldParse);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

private:
	AsciiString m_objectName;
	Int m_count;
	Coord3D m_offset;
	Real m_distanceMin, m_distanceMax;
	Real m_angleMin, m_angleMax;
	Real m_landMin, m_landMax;
	Real m_speed;
	Real m_height = 0.0f;
	UnsignedInt m_initialDelay = 0;	///< (V3) frames: it waits that long, hidden, before it flies
	Bool m_ra3UsePrimary = FALSE;	///< OpenCNC (rules 4, E150 12-05, OC-7) UsePrimaryObjectForOffsets
	Bool m_ra3HasLand = FALSE;	///< (OC-7) DistanceAtTarget given (LandMin / LandMax)
};
EMPTY_DTOR(RA3FlingObjectNugget)

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, R6.7 (4)): Red Alert 3's ParabolicCurve: an airstrike's bomber (RA3ParabolicCurveUpdate). It
// strikes the target (the OCL's secondary place; Offset from it: forward and to the left of the way it flies). The way
// it flies: the power's angle when it has one, else from the object that makes it (the spell book at its player's
// start, Natasha) to the target. TrackTarget: at the object the power was used on (Natasha's bombing run).
class RA3ParabolicCurveNugget : public ObjectCreationNugget
{
	friend class ObjectCreationListStore;
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ParabolicCurveNugget, "RA3ParabolicCurveNugget")
public:
	virtual Int ra3OrderKind() const override { return 5; }	///< OpenCNC (rules 4, E128 12-01, OC-8)
public:

	RA3ParabolicCurveNugget() : m_initialDelay(0), m_approachTime(1), m_startDistance(0), m_endDistance(0), m_cruiseHeight(0),
		m_attackHeight(0), m_trackTarget(FALSE), m_ra3InitialDelay(-1.0f), m_ra3ApproachTime(1.0f), m_ra3ApproachRoll(0.0f),
		m_ra3LeaveRoll(0.0f)	// (rules 4, E146 12-04: the ra3 ones)
	{
		m_offset.zero();
	}

	virtual Object* create(const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		const Coord3D *at = secondary ? secondary : primary;
		if (!at)
			return nullptr;
		const ThingTemplate *tt = TheThingFactory->findTemplate(m_objectName);
		if (!tt)
			return nullptr;
		Team *team = primaryObj && primaryObj->getControllingPlayer() ? primaryObj->getControllingPlayer()->getDefaultTeam()
		                                                             : ThePlayerList->getNeutralPlayer()->getDefaultTeam();
		// OpenCNC (rules 4, E146 12-04, spec A: 746C60, E2) the original's curve: made at (-200, -200, 0) and left there till its first wake
		// (not hidden), its update works the curve out (73D8E0); S where it comes from: the power's way (its angle), else its maker's
		// place (STAND-IN for PPW-2's nearest construction yard: GGC_RA3_PP_SECONDARY_OLD, not made). GGC_RA3_PP_CURVE_OLD=1: as before
		if (m_ra3InitialDelay >= 0.0f && RA3ParabolicCurveUpdate::ra3CurveOn())
		{
			Object *made = TheThingFactory->newObject(tt, team);
			if (!made)
				return nullptr;
			made->setProducer(primaryObj);
			Coord3D park;
			park.x = -200.0f;
			park.y = -200.0f;
			park.z = 0.0f;
			made->setPosition(&park);
			if (RA3ParabolicCurveUpdate *curve = RA3ParabolicCurveUpdate::of(made))
			{
				RA3ParabolicCurveUpdate::RA3Curve c;
				c.target = *at;
				c.source = *at;
				if (angle != INVALID_ANGLE)
				{
					c.source.x -= DETMATH_cosf(angle) * 1000.0f;
					c.source.y -= DETMATH_sinf(angle) * 1000.0f;
				}
				else if (primaryObj)
					c.source = *primaryObj->getPosition();
				c.offset = m_offset;
				c.targetID = m_trackTarget ? RA3ParabolicCurveUpdate::powerTarget() : INVALID_ID;
				c.initialDelay = m_ra3InitialDelay;
				c.approachTime = m_ra3ApproachTime;
				c.startDistance = m_startDistance;
				c.endDistance = m_endDistance;
				c.cruiseHeight = m_cruiseHeight;
				c.attackHeight = m_attackHeight;
				c.approachRoll = m_ra3ApproachRoll;
				c.leaveRoll = m_ra3LeaveRoll;
				curve->ra3Launch(c);
			}
			return made;
		}
		RA3ParabolicCurveUpdate::Flight f;
		if (angle != INVALID_ANGLE)
		{
			f.dirX = DETMATH_cosf(angle);
			f.dirY = DETMATH_sinf(angle);
		}
		else if (primaryObj)
		{
			const Real dx = at->x - primaryObj->getPosition()->x, dy = at->y - primaryObj->getPosition()->y;
			if (dx * dx + dy * dy > 1.0f)
			{
				f.dirX = dx;
				f.dirY = dy;
			}
		}
		const Real len = sqrtf(f.dirX * f.dirX + f.dirY * f.dirY);
		f.dirX /= len;
		f.dirY /= len;
		f.offset = m_offset;
		f.target = *at;
		f.target.x += m_offset.x * f.dirX - m_offset.y * f.dirY;
		f.target.y += m_offset.x * f.dirY + m_offset.y * f.dirX;
		f.targetID = m_trackTarget ? RA3ParabolicCurveUpdate::powerTarget() : INVALID_ID;
		f.delay = m_initialDelay;
		f.approach = m_approachTime;
		f.startDistance = m_startDistance;
		f.endDistance = m_endDistance;
		f.cruiseHeight = m_cruiseHeight;
		f.attackHeight = m_attackHeight;
		Object *obj = TheThingFactory->newObject(tt, team);
		if (!obj)
			return nullptr;
		obj->setProducer(primaryObj);
		if (RA3ParabolicCurveUpdate *curve = RA3ParabolicCurveUpdate::of(obj))
			curve->launch(f);
		else
			obj->setPosition(&f.target);
		return obj;
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "ObjectName",    INI::parseAsciiString,         nullptr, offsetof(RA3ParabolicCurveNugget, m_objectName) },
			{ "InitialDelay",  INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ParabolicCurveNugget, m_initialDelay) },
			{ "ApproachTime",  INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ParabolicCurveNugget, m_approachTime) },
			{ "StartDistance", INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_startDistance) },
			{ "EndDistance",   INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_endDistance) },
			{ "CruiseHeight",  INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_cruiseHeight) },
			{ "AttackHeight",  INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_attackHeight) },
			{ "Offset",        INI::parseCoord3D,             nullptr, offsetof(RA3ParabolicCurveNugget, m_offset) },
			{ "TrackTarget",   INI::parseBool,                nullptr, offsetof(RA3ParabolicCurveNugget, m_trackTarget) },
			// OpenCNC (rules 4, E146 12-04, spec A) the importer's seconds and rolls, read only under rules 4 (GGC_RA3_PP_CURVE_OLD)
			{ "RA3InitialDelaySeconds", INI::parseReal, nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3InitialDelay) },
			{ "RA3ApproachSeconds",     INI::parseReal, nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3ApproachTime) },
			{ "RA3ApproachRoll",        INI::parseReal, nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3ApproachRoll) },
			{ "RA3LeaveRoll",           INI::parseReal, nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3LeaveRoll) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		RA3ParabolicCurveNugget* nugget = newInstance(RA3ParabolicCurveNugget);
		ini->initFromINI(nugget, myFieldParse);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

private:
	AsciiString m_objectName;
	UnsignedInt m_initialDelay;
	UnsignedInt m_approachTime;
	Real m_startDistance, m_endDistance;
	Real m_cruiseHeight, m_attackHeight;
	Coord3D m_offset;
	Bool m_trackTarget;
	Real m_ra3InitialDelay;    ///< (rules 4, E146 12-04, spec A) seconds (< 0: not written)
	Real m_ra3ApproachTime;    ///< seconds
	Real m_ra3ApproachRoll, m_ra3LeaveRoll;   ///< radians
};
EMPTY_DTOR(RA3ParabolicCurveNugget)

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, R6.7 (5)): Red Alert 3's StrafeAreaSquad: a squad of planes sent at the target (the OCL's
// secondary place), the Final Squadron's: Count of them, made DistanceFromTarget before it, Height above the ground. The
// squad's point is InterOffset from the target, each plane's IntraOffset times its place in the squad from that (both
// forward and to the left of the way they fly). The way: the power's angle when it has one, else from the object that
// makes them to the target. Each goes for its own point (MaintainOffsetToTarget) with its RA3StrafeAreaUpdate.
class RA3StrafeAreaSquadNugget : public ObjectCreationNugget
{
	friend class ObjectCreationListStore;
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3StrafeAreaSquadNugget, "RA3StrafeAreaSquadNugget")
public:
	virtual Int ra3OrderKind() const override { return 4; }	///< OpenCNC (rules 4, E128 12-01, OC-8)
public:

	RA3StrafeAreaSquadNugget() : m_count(1), m_height(0), m_distance(0)
	{
		m_interOffset.zero();
		m_intraOffset.zero();
	}

	virtual Object* create(const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		const Coord3D *at = secondary ? secondary : primary;
		if (!at)
			return nullptr;
		const ThingTemplate *tt = TheThingFactory->findTemplate(m_objectName);
		if (!tt)
			return nullptr;
		Team *team = primaryObj && primaryObj->getControllingPlayer() ? primaryObj->getControllingPlayer()->getDefaultTeam()
		                                                             : ThePlayerList->getNeutralPlayer()->getDefaultTeam();
		Real dirX = 1, dirY = 0;
		if (angle != INVALID_ANGLE)
		{
			dirX = DETMATH_cosf(angle);
			dirY = DETMATH_sinf(angle);
		}
		else if (primaryObj)
		{
			const Real dx = at->x - primaryObj->getPosition()->x, dy = at->y - primaryObj->getPosition()->y;
			const Real len = sqrtf(dx * dx + dy * dy);
			if (len > 1.0f)
			{
				dirX = dx / len;
				dirY = dy / len;
			}
		}
		// forward and to the left of the way they fly
		auto shift = [&](Coord3D &p, const Coord3D &off, Real times)
		{
			p.x += (off.x * dirX - off.y * dirY) * times;
			p.y += (off.x * dirY + off.y * dirX) * times;
		};
		Coord3D squad = *at;
		shift(squad, m_interOffset, 1.0f);
		// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 STRAFE_SQUAD: R51-74 = R51TE-1 / -2 / -4, r51_trace_e 1-2 / 1-3 / 1-5: t51e
		// fs-1 / fs-2, the ten Final Squadron planes' starts, points and facings fitted to 0.01 / 0.001 and their C frames all ten (E3);
		// the original's code E0, round 52) a game of rules 4 with GGC_RA3_STRAFE_SQUAD_OLD unset (RA3StrafeAreaUpdate::ra3SquadOn): all
		// made in one place, the way's start (the squad's point less the way x DistanceFromTarget: STAND-IN, the original's 3000 from the
		// nearest construction yard E0, R51TE-4); the k-th (its making order, k = 0 .. Count - 1; r = (k + 1) / 2, s = +1 for k odd, -1
		// even) with o = (IntraOffset.x r, IntraOffset.y s r) in the world's axes, not turned by the way (the original's, R51TE-1: so the
		// order the five come in depends on the way they fly; the original's quirk, kept): its point P2 = the squad's point + o, its facing
		// t from (the start - o) to P2, put at the start - R(t) o (behind and beside the leader). It flies at P2 snapped to the 20 grid
		// (20 round(v / 20) + 1 each axis; within 20 in x and y of an earlier plane's: x + 20, again till none: R51TE-2, the search's order
		// E0), straight from where it is made; its speed from 1 / 8 of it up by 1 / 8 a step (ra3SquadStart: R51TE-3). The leader comes
		// first, then k2, k1, k4, k3, 2 to 3 frames apart (t51e). STAND-IN: the fit (its code E0); InterOffset turned by the way as before
		// (E0: the data's L2 second squad only). =1: as before (each from its own point less the way x DistanceFromTarget: all five in one
		// frame, E246 D1 strafe_d 98)
		if (RA3StrafeAreaUpdate::ra3SquadOn())
		{
			Coord3D start = squad;
			start.x -= dirX * m_distance;
			start.y -= dirY * m_distance;
			// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6: R52-26 = R52B-2, 7AF526-7AF567 / 7AF700-7AF716, E2; R52B-1: the
			// formation above is 7AF3C0's own, t51e 10 / 10, E2 + E3: E259's "the fit, its code E0" made final, the comment only)
			// GGC_RA3_STRAFE_INTER_WORLD_OLD unset (ra3SquadWorldOn): InterOffset in the world's axes, not turned by the way, added to the
			// making point and to the entry point (the data: L2's second squad, L3's two others); the planes' z the making point's ground
			// + Height, not each start's. DistanceFromTarget (+0x10) and MaintainOffsetToTarget (+0x1C) have no reader in 7AF3C0 (E2): the
			// 1500 below is the HEAD's start, used only without PP_SECONDARY's.
			// (PP_SECONDARY: R52B-3, 7C8BB0 case 14) made by an OCLSpecialPower from its offset start (s_ra3SecondaryMade: rules 4,
			// GGC_RA3_PP_SECONDARY_OLD not 1): the making point is the OCL's primary place (+ InterOffset), the way is not asked
			const Bool ra3World = RA3StrafeAreaUpdate::ra3SquadWorldOn();
			if (ra3World)
			{
				squad = *at;
				squad.x += m_interOffset.x;
				squad.y += m_interOffset.y;
				start = squad;
				start.x -= dirX * m_distance;
				start.y -= dirY * m_distance;
			}
			if (RA3StrafeAreaUpdate::s_ra3SecondaryMade && primary != nullptr && secondary != nullptr)
			{
				start = *primary;
				if (ra3World)
				{
					start.x += m_interOffset.x;
					start.y += m_interOffset.y;
				}
				else
					shift(start, m_interOffset, 1.0f);
			}
			const Real ra3StartZ = TheTerrainLogic->getGroundHeight(start.x, start.y) + m_height;
			std::vector<Coord3D> points;
			Object *lead = nullptr;
			for (Int k = 0; k < m_count; ++k)
			{
				const Int r = (k + 1) / 2;
				const Real s = (k & 1) != 0 ? 1.0f : -1.0f;
				const Real ox = m_intraOffset.x * (Real)r, oy = m_intraOffset.y * s * (Real)r;
				Coord3D p2 = squad;
				p2.x += ox;
				p2.y += oy;
				const Real t = DETMATH_atan2f(p2.y - (start.y - oy), p2.x - (start.x - ox));
				const Real ct = DETMATH_cosf(t), st = DETMATH_sinf(t);
				Coord3D from = start;
				from.x -= ox * ct - oy * st;
				from.y -= ox * st + oy * ct;
				from.z = TheTerrainLogic->getGroundHeight(from.x, from.y) + m_height;
				if (ra3World)
					from.z = ra3StartZ;	// (E270 12-16, STRAFE_INTER_WORLD: R52B-2) the making point's ground + Height
				Coord3D aim = p2;
				aim.x = 20.0f * floorf(p2.x / 20.0f + 0.5f) + 1.0f;
				aim.y = 20.0f * floorf(p2.y / 20.0f + 0.5f) + 1.0f;
				for (Bool moved = TRUE; moved;)
				{
					moved = FALSE;
					for (const Coord3D &q : points)
						if (fabsf(aim.x - q.x) <= 20.0f && fabsf(aim.y - q.y) <= 20.0f)
						{
							aim.x += 20.0f;
							moved = TRUE;
							break;
						}
				}
				points.push_back(aim);
				Object *obj = TheThingFactory->newObject(tt, team);
				if (!obj)
					continue;
				obj->setProducer(primaryObj);
				obj->setPosition(&from);
				// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6: R52-26 = R52B-4, 740DF0 gives the AI a plain move (6114D0 -> 693A00
				// -> 68DC60) and 691690 writes the claimed cell's point back to +0x3C, E2 + E1; t51e 10 / 10 by that rule, E3)
				// GGC_RA3_STRAFE_CLAIM_OLD unset (ra3SquadClaimOn): its entry point is the units' move-end pick from P2 (E266's
				// Pathfinder::ra3AirGoalSpread: its footprint's cell of 20, the point 20 X + 1 for the plane's 2 x 2; taken by another
				// aircraft's claim: the laps from +x, the nearest of a lap) and claimed till its death: the squad's earlier planes,
				// another squad's (L2 / L3) and any aircraft stopped there push it on. STAND-IN: none in the budget: the fit's point
				// above, unclaimed (the original's answer there E0, as E266's)
				if (RA3StrafeAreaUpdate::ra3SquadClaimOn() && TheAI != nullptr && TheAI->pathfinder() != nullptr)
				{
					Coord3D ra3Pick = p2;
					if (TheAI->pathfinder()->ra3AirGoalSpread(obj, &ra3Pick))
					{
						aim.x = ra3Pick.x;
						aim.y = ra3Pick.y;
						points.back() = aim;
					}
				}
				if (RA3StrafeAreaUpdate *strafe = RA3StrafeAreaUpdate::of(obj))
				{
					strafe->strafe(*at, aim, aim.x - from.x, aim.y - from.y, m_height, k);
					strafe->ra3SquadStart();
				}
				if (!lead)
					lead = obj;
			}
			return lead;
		}
		Object *first = nullptr;
		for (Int i = 0; i < m_count; ++i)
		{
			Coord3D aim = squad;
			shift(aim, m_intraOffset, (Real)i);
			Coord3D from = aim;
			from.x -= dirX * m_distance;
			from.y -= dirY * m_distance;
			from.z = TheTerrainLogic->getGroundHeight(from.x, from.y) + m_height;
			Object *obj = TheThingFactory->newObject(tt, team);
			if (!obj)
				continue;
			obj->setProducer(primaryObj);
			obj->setPosition(&from);
			if (RA3StrafeAreaUpdate *strafe = RA3StrafeAreaUpdate::of(obj))
				strafe->strafe(*at, aim, dirX, dirY, m_height, i);
			if (!first)
				first = obj;
		}
		return first;
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "ObjectName",         INI::parseAsciiString, nullptr, offsetof(RA3StrafeAreaSquadNugget, m_objectName) },
			{ "Count",              INI::parseInt,         nullptr, offsetof(RA3StrafeAreaSquadNugget, m_count) },
			{ "Height",             INI::parseReal,        nullptr, offsetof(RA3StrafeAreaSquadNugget, m_height) },
			{ "DistanceFromTarget", INI::parseReal,        nullptr, offsetof(RA3StrafeAreaSquadNugget, m_distance) },
			{ "InterOffset",        INI::parseCoord3D,     nullptr, offsetof(RA3StrafeAreaSquadNugget, m_interOffset) },
			{ "IntraOffset",        INI::parseCoord3D,     nullptr, offsetof(RA3StrafeAreaSquadNugget, m_intraOffset) },
			{ "MaintainOffsetToTarget", INI::parseBool,    nullptr, offsetof(RA3StrafeAreaSquadNugget, m_maintainOffset) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		RA3StrafeAreaSquadNugget* nugget = newInstance(RA3StrafeAreaSquadNugget);
		ini->initFromINI(nugget, myFieldParse);
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

private:
	AsciiString m_objectName;
	Int m_count;
	Real m_height;
	Real m_distance;
	Coord3D m_interOffset;
	Coord3D m_intraOffset;
	Bool m_maintainOffset = TRUE;
};
EMPTY_DTOR(RA3StrafeAreaSquadNugget)

//-------------------------------------------------------------------------------------------------
enum DebrisDisposition CPP_11(: Int)
{
	LIKE_EXISTING						= 0x00000001,
	ON_GROUND_ALIGNED				= 0x00000002,
	SEND_IT_FLYING					= 0x00000004,
	SEND_IT_UP							= 0x00000008,
	SEND_IT_OUT							= 0x00000010,
	RANDOM_FORCE						= 0x00000020,
	FLOATING								= 0x00000040,
	INHERIT_VELOCITY				= 0x00000080,
	WHIRLING								= 0x00000100
};

static const char* const DebrisDispositionNames[] =
{
	"LIKE_EXISTING",
	"ON_GROUND_ALIGNED",
	"SEND_IT_FLYING",
	"SEND_IT_UP",
	"SEND_IT_OUT",
	"RANDOM_FORCE",
	"FLOATING",
	"INHERIT_VELOCITY",
	"WHIRLING",
	nullptr
};

std::vector<AsciiString>	debrisModelNamesGlobalHack;

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void parseFrictionPerSec( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	Real fricPerSec = INI::scanReal(ini->getNextToken());
	Real fricPerFrame = fricPerSec * SECONDS_PER_LOGICFRAME_REAL;
	*(Real *)store = fricPerFrame;
}

//-------------------------------------------------------------------------------------------------
class GenericObjectCreationNugget : public ObjectCreationNugget
{
	friend class ObjectCreationListStore;
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(GenericObjectCreationNugget, "GenericObjectCreationNugget")
public:

	GenericObjectCreationNugget() :
		m_requiresLivePlayer(FALSE),
		m_debrisToGenerate(1),
		m_mass(0),
		m_extraBounciness(0),
		m_extraFriction(0),
		m_disposition(ON_GROUND_ALIGNED),
		m_dispositionIntensity(0.0f),
		m_spinRate(-1.0f),
		m_yawRate(-1.0f),
		m_rollRate(-1.0f),
		m_pitchRate(-1.0f),
		m_nameAreObjects(true),
		m_okToChangeModelColor(false),
		m_minLODRequired(STATIC_GAME_LOD_LOW),
		m_ignorePrimaryObstacle(false),
		m_inheritsVeterancy(false),
    m_diesOnBadLand(FALSE),
		m_skipIfSignificantlyAirborne(false),
		m_invulnerableTime(0),
		m_containInsideSourceObject(FALSE),
    m_minHealth(1.0f),
		m_maxHealth(1.0f),
		m_orientInForceDirection(false),
		m_spreadFormation(false),
		m_minDistanceAFormation(0.0f),
		m_minDistanceBFormation(0.0f),
		m_maxDistanceFormation(0.0f),
		m_fadeIn(false),
		m_fadeOut(false),
		m_fadeFrames(0),
		m_fadeSoundName(AsciiString::TheEmptyString),
		m_particleSysName(AsciiString::TheEmptyString),
		m_putInContainer(AsciiString::TheEmptyString),
		m_minMag(0.0f),
		m_maxMag(0.0f),
		m_minPitch(0.0f),
		m_maxPitch(0.0f),
		m_minFrames(0),
		m_maxFrames(0),
		m_shadowType(SHADOW_NONE),
		m_fxFinal(nullptr),
		m_preserveLayer(true),
		m_objectCount(0),
		m_ra3StrafeMove(FALSE),
		m_ra3FallSpeed(0.0f),
		m_ra3UseWaterSurface(FALSE),
		m_cc3ScaleTiberiumField(FALSE)
	{
		m_offset.zero();
	}

	Bool ra3UpgradesAllow(const Object *sourceObj) const
	{
		if (m_ra3RequiredUpgrades.empty() && m_ra3ForbiddenUpgrades.empty())
			return TRUE;
		if (!sourceObj)
			return m_ra3RequiredUpgrades.empty();
		const Player *player = sourceObj->getControllingPlayer();
		auto has = [&](const AsciiString &uName) -> Bool
		{
			const UpgradeTemplate *ut = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(uName) : nullptr;
			if (!ut)
				return FALSE;
			if (ut->getUpgradeType() == UPGRADE_TYPE_PLAYER)
				return player && player->hasUpgradeComplete(ut);
			return sourceObj->hasUpgrade(ut);
		};
		for (const AsciiString &f : m_ra3ForbiddenUpgrades)
			if (has(f))
				return FALSE;
		if (!m_ra3RequiredUpgrades.empty())
		{
			Bool any = FALSE;
			for (const AsciiString &r : m_ra3RequiredUpgrades)
				if (has(r))
				{
					any = TRUE;
					break;
				}
			if (!any)
				return FALSE;
		}
		return TRUE;
	}

	virtual Object* create(const Object* primary, const Object* secondary, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (primary)
		{
			if (m_skipIfSignificantlyAirborne && primary->isSignificantlyAboveTerrain())
				return nullptr;
			if (!ra3UpgradesAllow(primary))
				return nullptr;
			// OpenCNC (rules 4, E128 12-01, OC-1; 7CFBB0 / Uprising 7E0D40, E1) one kept for rules 4 only makes nothing else; one with
			// orders goes to the place version (7CFE10 / 7E0FC0) with the primary's place and the secondary's. CREATE_AT_TARGET with a
			// secondary object creates at secondary unless CREATE_AT_SOURCE_IF_TARGET_REFLECTS and secondary has REFLECTING (7E0D40:4110)
			if (m_ra3OrdersR4Only && !ra3OclMoveOn())
				return nullptr;
			const Bool firePower = !m_ra3FireSpecialPower.isEmpty() && ra3OclMoveOn();
			const Bool reflectToSource = m_ra3ReflectToSource && secondary != nullptr && RA3WeaponStatuses::isOn(secondary, "REFLECTING");
			const Bool atSecondary = m_ra3CreateAtTarget && secondary != nullptr && !reflectToSource;
			if ((m_ra3IssueMove || firePower) && !atSecondary && ra3OclMoveOn())
				return create( primary, primary->getPosition(), secondary ? secondary->getPosition() : nullptr, INVALID_ANGLE, lifetimeFrames );
			if (atSecondary)
				return reallyCreate( secondary->getPosition(), secondary->getTransformMatrix(), secondary->getOrientation(), primary, lifetimeFrames );

			return reallyCreate( primary->getPosition(), primary->getTransformMatrix(), primary->getOrientation(), primary, lifetimeFrames );
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
		return nullptr;
	}

	virtual Object* create(const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames = 0 ) const override
	{
		if (primary)
		{
			// OpenCNC (rules 4, E128 12-01, OC-1) one kept for rules 4 only makes nothing else
			if (m_ra3OrdersR4Only && !ra3OclMoveOn())
				return nullptr;
			if (!ra3UpgradesAllow(primaryObj))
				return nullptr;
			const Matrix3D *xfrm = nullptr;
			if( angle == INVALID_ANGLE )
			{
				//Vast majority of OCL's don't care about the angle, so if it comes in invalid, default the angle to 0.
				angle = 0.0f;
			}
			// OpenCNC (rules 4, E128 12-01, OC-3; 7CFE10, E1) ORIENT_IN_PRIMARY_DIRECTION: the primary's facing + OrientationOffset;
			// OFFSET_IN_LOCAL_SPACE: the Offset turned by the primary's matrix (the place moved by the difference).
			// GGC_RA3_OCL_INHERIT_OLD=1: as before
			Coord3D at = *primary;
			if (primaryObj != nullptr && (m_ra3OrientToPrimary || m_ra3OffsetLocal) && ra3OclInheritOn())
			{
				if (m_ra3OrientToPrimary)
					angle = primaryObj->getOrientation() + m_ra3OrientOffset;
				if (m_ra3OffsetLocal)
				{
					Coord3D turned = m_offset;
					adjustVector(&turned, primaryObj->getTransformMatrix());
					at.x += turned.x - m_offset.x;
					at.y += turned.y - m_offset.y;
					at.z += turned.z - m_offset.z;
				}
			}
			// OpenCNC (rules 4, E128 12-01, OC-1 / OC-3; 7CFE10 / 7E0FC0, E1) the orders' loop over every object made (ra3GiveOrders)
			const Bool firePower = !m_ra3FireSpecialPower.isEmpty() && ra3OclMoveOn();
			const Bool moves = (m_ra3IssueMove || firePower) && ra3OclMoveOn();
			const Bool orders = moves || m_ra3OrientToSecondary ||
								(!m_ra3StatusFromParent.isEmpty() && primaryObj != nullptr && ra3OclInheritOn());
			std::vector<Object *> made;
			Object *first = reallyCreate( &at, xfrm, angle, primaryObj, lifetimeFrames, orders ? &made : nullptr );
			if (orders)
				ra3GiveOrders( made, primaryObj, *primary, secondary ? *secondary : *primary );
			// OpenCNC (Red Alert 3, R6.7 (5)): sent on its way (the first one made); (E128 12-01, OC-1) not when it has its orders
			if (!moves && first && (m_ra3StrafeMove || m_ra3FallSpeed > 0.0f))
				ra3Send(first, *primary, secondary ? *secondary : *primary);
			return first;
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
		return nullptr;
	}

	/// OpenCNC (Red Alert 3, R6.7 (5)): RA3StrafeMove: it flies to the target (`to`) with its RA3StrafeAreaUpdate, from where
	/// it was made (the Surveillance Sweep, made at the map's edge); RA3FallSpeed: it comes down straight below where it
	/// was made at that speed (Red Alert 3's FALL_TO_GROUND: the balloon bombs), with its RA3FlungUpdate, and dies there
	void ra3Send(Object *obj, const Coord3D &from, const Coord3D &to) const
	{
		if (m_ra3StrafeMove)
		{
			if (RA3StrafeAreaUpdate *strafe = RA3StrafeAreaUpdate::of(obj))
			{
				const Coord3D &at = *obj->getPosition();
				const Real height = at.z - TheTerrainLogic->getGroundHeight(at.x, at.y);
				// (rules 4, E133 12-01, BTN-2's logic half: Rec_store48 740DF0 keeps the start, 6F69C0) where it was made too: its
				// way out's end with FLEE_STRAIGHT_AHEAD (GGC_RA3_SWEEP_PATHLINE_OLD=1: not looked at)
				strafe->strafe(to, to, to.x - from.x, to.y - from.y, height > 0 ? height : 0, 0, &from);
			}
		}
		if (m_ra3FallSpeed > 0.0f)
		{
			if (RA3FlungUpdate *fall = RA3FlungUpdate::of(obj))
			{
				Coord3D down = *obj->getPosition();
				down.z = TheTerrainLogic->getGroundHeight(down.x, down.y);
				fall->launch(down, m_ra3FallSpeed);
			}
		}
	}

	/// OpenCNC (rules 4, E128 12-01, OC-1 / OC-3; 7CFE10, E1; R43B-3) the original's orders' loop, for each object made:
	/// StatusToCopyFromParent (the primary has it: put on, RA3WeaponStatuses); ISSUE_MOVE_AFTER_CREATION: one with an AI is told
	/// to move (command 0, source 0: CMD_FROM_PLAYER, E0 that it is the player's) to target (the list's second place, else its
	/// first), FALL_TO_GROUND: to its own x, y on the ground; MOVE_USES_STRAFE_UPDATE: its RA3StrafeAreaUpdate takes it
	/// (Rec_store48's stand-in, ra3Send; without one: the move); ORIENT_TOWARD_MOVE_DESTINATION: facing the target.
	/// STAND-IN: FALL_TO_GROUND with a fall speed on an object with its RA3FlungUpdate (the balloon bombs) keeps the straight fall
	/// (ra3Send): our locomotors do not take it down for a move to where it is (e128oclc1: powers5's bombs stayed 330 up with the
	/// move; the original's descent E0). GGC_RA3_OCL_MOVE_OLD=1 / GGC_RA3_OCL_INHERIT_OLD=1: not that part
	/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2) that STAND-IN replaced under GGC_RA3_HEIGHT_DIE_OLD unset: the move given
	/// (7CFE10) and its locomotor's z step (RA3FlungUpdate::ra3Descend), its HeightDieUpdate ending it
	void ra3GiveOrders( const std::vector<Object *> &made, const Object *primaryObj, const Coord3D &from, const Coord3D &target ) const
	{
		const Bool firePower = !m_ra3FireSpecialPower.isEmpty() && ra3OclMoveOn();
		const Bool moves = (m_ra3IssueMove || firePower) && ra3OclMoveOn();
		const Bool copy = !m_ra3StatusFromParent.isEmpty() && primaryObj != nullptr && ra3OclInheritOn() &&
						  RA3WeaponStatuses::isOn(primaryObj, m_ra3StatusFromParent.str());
		const SpecialPowerTemplate *fireSpTmpl = (firePower && TheSpecialPowerStore)
			? TheSpecialPowerStore->findSpecialPowerTemplate(m_ra3FireSpecialPower)
			: nullptr;
		for (Object *obj : made)
		{
			if (obj == nullptr || obj->isDestroyed())
				continue;
			if (copy)
				RA3WeaponStatuses::set(obj, m_ra3StatusFromParent.str(), TRUE);
			if (m_ra3OrientToSecondary)
				obj->setOrientation(DETMATH_atan2(target.y - obj->getPosition()->y, target.x - obj->getPosition()->x) + m_ra3OrientOffset);
			if (!moves)
				continue;
			Coord3D goal = target;
			if (m_ra3MoveTargetUsesOffset)
			{
				goal.x += m_offset.x;
				goal.y += m_offset.y;
			}
			AIUpdateInterface *ai = obj->getAI();
			if (fireSpTmpl != nullptr)
			{
				SpecialPowerModuleInterface *mod = obj->getSpecialPowerModule(fireSpTmpl);
				if (mod != nullptr)
				{
					mod->doSpecialPowerAtLocation(&goal, INVALID_ANGLE, 0);
					if (m_ra3OrientToMoveDest)
						obj->setOrientation(DETMATH_atan2(goal.y - obj->getPosition()->y, goal.x - obj->getPosition()->x));
					continue;
				}
			}
			// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2; 7CFE10, E1; 744BA0 / 6FAF10, E1) FALL_TO_GROUND on one with its
			// RA3FlungUpdate and its locomotor's z step (the balloon bombs, the rising balloon; GGC_RA3_HEIGHT_DIE_OLD unset): told to move to
			// its own x, y on the ground as any (command 0, CMD_FROM_PLAYER), and its z goes by its locomotor's step (ra3Descend: the bomb
			// comes down 2 a frame, the rising balloon goes up 1); its HeightDieUpdate ends it. Else the straight fall below, as before
			if (m_ra3MoveToGround && m_ra3FallSpeed > 0.0f)
			{
				RA3FlungUpdate *fall = RA3FlungUpdate::of(obj);
				if (fall != nullptr && fall->ra3CanDescend())
				{
					Coord3D downGoal = *obj->getPosition();
					downGoal.z = TheTerrainLogic->getGroundHeight(downGoal.x, downGoal.y);
					if (ai != nullptr)
						ai->aiMoveToPosition(&downGoal, CMD_FROM_PLAYER);
					fall->ra3Descend(downGoal);
					if (m_ra3OrientToMoveDest)
						obj->setOrientation(DETMATH_atan2(goal.y - obj->getPosition()->y, goal.x - obj->getPosition()->x));
					continue;
				}
			}
			if (m_ra3MoveToGround && m_ra3FallSpeed > 0.0f && RA3FlungUpdate::of(obj) != nullptr)
				ra3Send(obj, from, goal);
			else if (m_ra3StrafeMove && RA3StrafeAreaUpdate::of(obj) != nullptr)
				ra3Send(obj, from, goal);
			else if (ai != nullptr)
			{
				if (m_ra3MoveToGround)
				{
					goal = *obj->getPosition();
					goal.z = TheTerrainLogic->getGroundHeight(goal.x, goal.y);
				}
				ai->aiMoveToPosition(&goal, CMD_FROM_PLAYER);
			}
			if (m_ra3OrientToMoveDest)
				obj->setOrientation(DETMATH_atan2(goal.y - obj->getPosition()->y, goal.x - obj->getPosition()->x));
		}
	}

	/// OpenCNC (rules 4, E128 12-01, OC-1) see ObjectCreationNugget::ra3LaterObjects
	virtual void ra3LaterObjects( std::vector<AsciiString> &out ) const override
	{
		if (m_ra3OrdersR4Only && m_nameAreObjects)
		{
			out.insert(out.end(), m_names.begin(), m_names.end());
			if (!m_putInContainer.isEmpty())
				out.push_back(m_putInContainer);
		}
	}

	static const FieldParse* getCommonFieldParse()
	{
		static const FieldParse commonFieldParse[] =
		{
			{ "PutInContainer", INI::parseAsciiString, nullptr, offsetof( GenericObjectCreationNugget, m_putInContainer) },
			{ "ParticleSystem",		INI::parseAsciiString, nullptr, offsetof( GenericObjectCreationNugget, m_particleSysName) },
			{ "Count",						INI::parseInt,						nullptr, offsetof( GenericObjectCreationNugget, m_debrisToGenerate ) },
			{ "IgnorePrimaryObstacle", INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ignorePrimaryObstacle) },
			{ "OrientInForceDirection", INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_orientInForceDirection) },
			{ "ExtraBounciness",				INI::parseReal,						nullptr, offsetof( GenericObjectCreationNugget, m_extraBounciness ) },
			{ "ExtraFriction",				parseFrictionPerSec,						nullptr, offsetof( GenericObjectCreationNugget, m_extraFriction ) },
			{ "Offset",						INI::parseCoord3D,				nullptr, offsetof( GenericObjectCreationNugget, m_offset ) },
			{ "Disposition",			INI::parseBitString32,			DebrisDispositionNames, offsetof( GenericObjectCreationNugget, m_disposition ) },
			{ "DispositionIntensity",	INI::parseReal,						nullptr,	offsetof( GenericObjectCreationNugget, m_dispositionIntensity ) },
			{ "SpinRate",					INI::parseAngularVelocityReal,	nullptr, offsetof(GenericObjectCreationNugget, m_spinRate) },
			{ "YawRate",					INI::parseAngularVelocityReal,	nullptr, offsetof(GenericObjectCreationNugget, m_yawRate) },
			{ "RollRate",					INI::parseAngularVelocityReal,	nullptr, offsetof(GenericObjectCreationNugget, m_rollRate) },
			{ "PitchRate",				INI::parseAngularVelocityReal,	nullptr, offsetof(GenericObjectCreationNugget, m_pitchRate) },
			{ "MinForceMagnitude",	INI::parseReal,	nullptr, offsetof(GenericObjectCreationNugget, m_minMag) },
			{ "MaxForceMagnitude",	INI::parseReal,	nullptr, offsetof(GenericObjectCreationNugget, m_maxMag) },
			{ "MinForcePitch",	INI::parseAngleReal,	nullptr, offsetof(GenericObjectCreationNugget, m_minPitch) },
			{ "MaxForcePitch",	INI::parseAngleReal,	nullptr, offsetof(GenericObjectCreationNugget, m_maxPitch) },
			{ "MinLifetime",					INI::parseDurationUnsignedInt,		nullptr, offsetof( GenericObjectCreationNugget, m_minFrames ) },
			{ "MaxLifetime",					INI::parseDurationUnsignedInt,		nullptr, offsetof( GenericObjectCreationNugget, m_maxFrames ) },
			{ "SpreadFormation",			INI::parseBool,	nullptr, offsetof(GenericObjectCreationNugget, m_spreadFormation) },
			{ "MinDistanceAFormation",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_minDistanceAFormation) },
			{ "MinDistanceBFormation",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_minDistanceBFormation) },
			{ "MaxDistanceFormation",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_maxDistanceFormation) },
			{ "FadeIn",			INI::parseBool,	nullptr, offsetof(GenericObjectCreationNugget, m_fadeIn) },
			{ "FadeOut",			INI::parseBool,	nullptr, offsetof(GenericObjectCreationNugget, m_fadeOut) },
			{ "FadeTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof(GenericObjectCreationNugget, m_fadeFrames) },
			{ "FadeSound", INI::parseAsciiString, nullptr, offsetof( GenericObjectCreationNugget, m_fadeSoundName) },
			{ "PreserveLayer", INI::parseBool, nullptr, offsetof( GenericObjectCreationNugget, m_preserveLayer) },
			{ "DiesOnBadLand",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_diesOnBadLand) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return commonFieldParse;
	}

	static void parseObject(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "ContainInsideSourceObject", INI::parseBool, nullptr, offsetof( GenericObjectCreationNugget, m_containInsideSourceObject) },
			{ "ObjectNames",				parseDebrisObjectNames,		nullptr, 0 },
			{ "ObjectCount",				INI::parseInt,  nullptr, offsetof(GenericObjectCreationNugget, m_objectCount) },
			{ "InheritsVeterancy",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_inheritsVeterancy) },
			{ "SkipIfSignificantlyAirborne", INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_skipIfSignificantlyAirborne) },
			{ "InvulnerableTime",		INI::parseDurationUnsignedInt, nullptr, offsetof(GenericObjectCreationNugget, m_invulnerableTime) },
			{ "MinHealth",					INI::parsePercentToReal, nullptr, offsetof(GenericObjectCreationNugget, m_minHealth) },
			{ "MaxHealth",					INI::parsePercentToReal, nullptr, offsetof(GenericObjectCreationNugget, m_maxHealth) },
			{ "RequiresLivePlayer",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_requiresLivePlayer) },
			{ "RA3StrafeMove",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3StrafeMove) },
			{ "RA3FallSpeed",	INI::parseVelocityReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3FallSpeed) },
			{ "RA3UseWaterSurface",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3UseWaterSurface) },
			// OpenCNC (rules 4, E128 12-01, the OCL package 1): the importer's keys (Common/System/SageObjectImport.cpp, ocl)
			{ "RA3IssueMove",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3IssueMove) },
			{ "RA3OrdersR4Only",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3OrdersR4Only) },
			{ "RA3CreateAtTarget",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3CreateAtTarget) },
			{ "RA3MoveToGround",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MoveToGround) },
			{ "RA3OrientToMoveDest",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3OrientToMoveDest) },
			{ "RA3StartBusy",	INI::parseDurationUnsignedInt, nullptr, offsetof(GenericObjectCreationNugget, m_ra3StartBusyFrames) },
			{ "RA3DisabledWhileBusy",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3DisabledWhileBusy) },
			{ "RA3TempCondition",	INI::parseAsciiString, nullptr, offsetof(GenericObjectCreationNugget, m_ra3TempCondition) },
			{ "RA3TempConditionTime",	INI::parseDurationUnsignedInt, nullptr, offsetof(GenericObjectCreationNugget, m_ra3TempConditionFrames) },
			{ "RA3CopyUpgrades",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3CopyUpgrades) },
			{ "RA3StatusFromParent",	INI::parseAsciiString, nullptr, offsetof(GenericObjectCreationNugget, m_ra3StatusFromParent) },
			{ "RA3OrientToPrimary",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3OrientToPrimary) },
			{ "RA3OrientOffset",	INI::parseAngleReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3OrientOffset) },
			{ "RA3OffsetLocal",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3OffsetLocal) },
			{ "RA3AngleMode",	INI::parseIndexList, RA3OclAngleModeNames, offsetof(GenericObjectCreationNugget, m_ra3AngleMode) },
			{ "RA3DispositionAngle",	INI::parseAngleReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3DispositionAngle) },
			// OpenCNC (rules 4, E150 12-05, the OCL package 2 6A): the importer's keys (Common/System/SageObjectImport.cpp, ocl)
			{ "RA3DispositionIntensity",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3DispositionIntensity) },
			{ "RA3PreserveLayer",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3PreserveLayer) },
			{ "RA3NoProducer",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3NoProducer) },
			{ "RA3MinForceYaw",	INI::parseAngleReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MinForceYaw) },
			{ "RA3MaxForceYaw",	INI::parseAngleReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MaxForceYaw) },
			{ "OkToChangeModelColor",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_okToChangeModelColor) },
			{ "RA3CreateFX",	INI::parseFXList, nullptr, offsetof(GenericObjectCreationNugget, m_ra3CreateFX) },
			{ "RA3MoveTargetUsesOffset",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MoveTargetUsesOffset) },
			{ "RA3MoveEvacuate",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MoveEvacuate) },
			{ "RA3FireSpecialPower",	INI::parseAsciiString, nullptr, offsetof(GenericObjectCreationNugget, m_ra3FireSpecialPower) },
			{ "RA3ReflectToSource",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3ReflectToSource) },
			{ "RA3OrientToSecondary",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3OrientToSecondary) },
			{ "RA3InheritScriptingName",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3InheritScriptingName) },
			{ "RA3DoNotTreatAsStructure",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3DoNotTreatAsStructure) },
			{ "RA3CreatorsHealthAsBase",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3CreatorsHealthAsBase) },
			{ "RA3CreatorsHealthPercent",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3CreatorsHealthPercent) },
			{ "RA3DoNotCopyScale",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3DoNotCopyScale) },
			{ "RA3StartingConditions",	INI::parseAsciiStringVectorAppend, nullptr, offsetof(GenericObjectCreationNugget, m_ra3StartingConditions) },
			{ "RA3DestinationPlayer",	INI::parseAsciiString, nullptr, offsetof(GenericObjectCreationNugget, m_ra3DestinationPlayer) },
			{ "RA3WaypointSpawn",	INI::parseAsciiString, nullptr, offsetof(GenericObjectCreationNugget, m_ra3WaypointSpawn) },
			{ "RA3JustBuiltTime",	INI::parseDurationUnsignedInt, nullptr, offsetof(GenericObjectCreationNugget, m_ra3JustBuiltFrames) },
			{ "RA3VeterancyLevel",	INI::parseInt, nullptr, offsetof(GenericObjectCreationNugget, m_ra3VeterancyLevel) },
			{ "RA3UseUpgradedLocomotor",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3UseUpgradedLocomotor) },
			{ "RA3VelocityScale",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3VelocityScale) },
			{ "RA3MinHordeDensity",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MinHordeDensity) },
			{ "RA3MaxHordeDensity",	INI::parseReal, nullptr, offsetof(GenericObjectCreationNugget, m_ra3MaxHordeDensity) },
			{ "RA3ClampToGround",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_ra3ClampToGround) },
			{ "RA3RequiredUpgrades",	INI::parseAsciiStringVectorAppend, nullptr, offsetof(GenericObjectCreationNugget, m_ra3RequiredUpgrades) },
			{ "RA3ForbiddenUpgrades",	INI::parseAsciiStringVectorAppend, nullptr, offsetof(GenericObjectCreationNugget, m_ra3ForbiddenUpgrades) },
			{ "CC3ScaleTiberiumField",	INI::parseBool, nullptr, offsetof(GenericObjectCreationNugget, m_cc3ScaleTiberiumField) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		MultiIniFieldParse p;
		p.add(getCommonFieldParse());
		p.add(myFieldParse);

		GenericObjectCreationNugget* nugget = newInstance(GenericObjectCreationNugget);
		nugget->m_nameAreObjects = true;

		ini->initFromINIMulti(nugget, p);

		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

	static void parseDebris(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "ModelNames",							parseDebrisObjectNames,							nullptr,					0 },
			{ "Mass",										INI::parsePositiveNonZeroReal,			nullptr,					offsetof( GenericObjectCreationNugget, m_mass ) },
			{ "AnimationSet",						parseAnimSet,												nullptr,					offsetof( GenericObjectCreationNugget, m_animSets) },
			{ "FXFinal",								INI::parseFXList,										nullptr,					offsetof( GenericObjectCreationNugget, m_fxFinal) },
			{ "OkToChangeModelColor",		INI::parseBool,											nullptr,					offsetof(GenericObjectCreationNugget, m_okToChangeModelColor) },
			{ "MinLODRequired",					INI::parseStaticGameLODLevel,				nullptr,					offsetof(GenericObjectCreationNugget, m_minLODRequired) },
			{ "Shadow",									INI::parseBitString32,							TheShadowNames,	offsetof( GenericObjectCreationNugget, m_shadowType ) },
			{ "BounceSound",						INI::parseAudioEventRTS,						nullptr,					offsetof( GenericObjectCreationNugget, m_bounceSound) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		MultiIniFieldParse p;
		p.add(getCommonFieldParse());
		p.add(myFieldParse);

		GenericObjectCreationNugget* nugget = newInstance(GenericObjectCreationNugget);
		nugget->m_nameAreObjects = false;

		ini->initFromINIMulti(nugget, p);

		DEBUG_ASSERTCRASH(nugget->m_mass > 0.0f, ("Zero masses are not allowed for debris!"));
		((ObjectCreationList*)instance)->addObjectCreationNugget(nugget);
	}

	static void parseAnimSet(INI *ini, void * /*instance*/, void* store, const void* /*userData*/)
	{
		AnimSet anim;
		anim.m_animInitial = ini->getNextAsciiString();
		anim.m_animFlying = ini->getNextAsciiString();
		anim.m_animFinal = ini->getNextAsciiString();
		((std::vector<AnimSet>*)store)->push_back(anim);
	}

protected:

	void doStuffToObj(
		Object* obj,
		const AsciiString& modelName,
		const Coord3D *pos,
		const Matrix3D *mtx,
		Real orientation,
		const Object *sourceObj,
		UnsignedInt lifetimeFrames
	) const
	{
		// OpenCNC (rules 4, E150 12-05, OC-10; 7C0650, E1) DONT_SET_PRODUCER: no producer. GGC_RA3_OCL_PRODUCER_OLD=1: always, as before
		if (!(m_ra3NoProducer && ra3OclProducerOn()))
			obj->setProducer(sourceObj);

		static NameKeyType key_LifetimeUpdate = NAMEKEY("LifetimeUpdate");
		LifetimeUpdate* lup = (LifetimeUpdate*)obj->findUpdateModule(key_LifetimeUpdate);
		if( lup )
		{
			if( lifetimeFrames )
			{
				//Passed in override, use this value for a specific lifetime!!!
				lup->setLifetimeRange( lifetimeFrames, lifetimeFrames );
			}
			else if( m_maxFrames > 0 )
			{
				// They will both be zero if no lifetime was specified in the OCL.  It could be in the Object so don't mess with it.
				// So the OCL listing will override the Object listing for lifetime, but ONLY if there is one.
				lup->setLifetimeRange(m_minFrames, m_maxFrames);
			}
		}
		else if (RA3LifetimeUpdate *rlup = RA3LifetimeUpdate::of(obj))
		{
			if (lifetimeFrames)
				rlup->setLifetimeRange(lifetimeFrames, lifetimeFrames);
			else if (m_maxFrames > 0)
				rlup->setLifetimeRange(m_minFrames, m_maxFrames);
		}

		if (!m_nameAreObjects)
		{
			for (DrawModule** dm = obj->getDrawable()->getDrawModules(); *dm; ++dm)
			{
				DebrisDrawInterface* di = (*dm)->getDebrisDrawInterface();
				if (di)
				{
					di->setModelName(modelName, m_okToChangeModelColor ? obj->getIndicatorColor() : 0, m_shadowType);
					if (!m_animSets.empty())
					{
						Int which = GameLogicRandomValue(0, m_animSets.size()-1);
						di->setAnimNames(m_animSets[which].m_animInitial, m_animSets[which].m_animFlying, m_animSets[which].m_animFinal, m_fxFinal);
					}
				}
			}
		}

		Coord3D offset = m_offset;
		if (mtx)
			adjustVector(&offset, mtx);

		Coord3D chunkPos;
		chunkPos.x = pos->x + offset.x;
		chunkPos.y = pos->y + offset.y;
		chunkPos.z = pos->z + offset.z;

		if (!m_particleSysName.isEmpty())
		{
			const ParticleSystemTemplate *tmp = TheParticleSystemManager->findTemplate(m_particleSysName);
			ParticleSystem *sys = TheParticleSystemManager->createParticleSystem(tmp);
			if (sys)
			{
				sys->attachToObject(obj);
			}
		}

		if (m_ignorePrimaryObstacle)
		{
			PhysicsBehavior* p = obj->getPhysics();
			if (p)
				p->setIgnoreCollisionsWith(sourceObj);
		}

		// set its beginning health
		BodyModuleInterface *body = obj->getBodyModule();
		Real healthPercent = GameLogicRandomValueReal( m_minHealth, m_maxHealth );
		if (body)
		{
			const BodyModuleInterface *srcBody = sourceObj ? sourceObj->getBodyModule() : nullptr;
			if (m_ra3CreatorsHealthAsBase && srcBody && srcBody->getHealth() > 0.0f)
				body->setMaxHealth(srcBody->getHealth());
			if (m_ra3CreatorsHealthPercent && srcBody && srcBody->getMaxHealth() > 0.0f)
				healthPercent = srcBody->getHealth() / srcBody->getMaxHealth();
			body->setInitialHealth(healthPercent * 100.0f);
		}

		// If they have a SlavedUpdate, then I have to tell them who their daddy is from now on.
		for (BehaviorModule** update = obj->getBehaviorModules(); *update; ++update)
		{
			SlavedUpdateInterface* sdu = (*update)->getSlavedUpdateInterface();
			if (sdu != nullptr)
			{
				sdu->onEnslave( sourceObj );
				break;
			}
		}

		if (m_inheritsVeterancy && sourceObj && obj->getExperienceTracker()->isTrainable())
		{
			DEBUG_LOG(("Object %s inherits veterancy level %d from %s",
				obj->getTemplate()->getName().str(), sourceObj->getVeterancyLevel(), sourceObj->getTemplate()->getName().str()));
			VeterancyLevel v = sourceObj->getVeterancyLevel();

			// TheSuperHackers @bugfix Caball009 22/04/2026 Disable audiovisual cues for a veterancy level change because this object was just created.
			// Otherwise the cues would be at an incorrect position, because the object's matrix is not set yet.
			obj->getExperienceTracker()->setVeterancyLevel(v, FALSE);

			//In order to make things easier for the designers, we are going to transfer the unit name
			//to the ejected thing... so the designer can control the pilot with the scripts.
			TheScriptEngine->transferObjectName( sourceObj->getName(), obj );
		}

		if ( m_invulnerableTime > 0 )
		{
			obj->goInvulnerable( m_invulnerableTime );
		}

		// OpenCNC (rules 4, E150 12-05, OC-6; 7BF320, E1) DispositionIntensity for SEND_IT_UP / SEND_IT_FLYING (below), and no spin draws
		// there (the original has none). INHERIT_VELOCITY (7E30A0 x VelocityScale x its speed, 777400): not yet, as before (its size E0:
		// R47-OCL-1; the coordinator 12-05). GGC_RA3_OCL_FORCE_OLD=1: the engine's intensity (0), as before
		const Bool ra3Force = ra3OclForceOn();
		const Real ra3Intensity = ra3Force ? m_ra3DispositionIntensity : m_dispositionIntensity;
		if( BitIsSet( m_disposition, INHERIT_VELOCITY ) && sourceObj )
		{
			const PhysicsBehavior *sourcePhysics = sourceObj->getPhysics();
			PhysicsBehavior *objectPhysics = obj->getPhysics();
			if( sourcePhysics && objectPhysics )
			{
				objectPhysics->applyForce( sourcePhysics->getVelocity() );
			}
		}

		// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 WRECK_FALL: R52-23 = R52B-20, 777400 -> the made object's ProjectileUpdate
		// slot 22 7BB7D0, E1) INHERIT_VELOCITY on a wreck that falls (SovietBomberAircraft_Dying: a ShipSlowDeath with a MoveToGround
		// ProjectileUpdate): its sideways speed from its maker (SlowDeathBehavior::ra3WreckInherit; nothing for any other object, and
		// nothing with GGC_RA3_WRECK_FALL_OLD=1)
		if( BitIsSet( m_disposition, INHERIT_VELOCITY ) && sourceObj )
			RA3ShipSlowDeathBehavior::ra3WreckInherit( obj, sourceObj );

		// OpenCNC (rules 4, E128 12-01, OC-4; 7BF320, E1) its facing by Red Alert 3's disposition: ABSOLUTE_ANGLE (DispositionAngle),
		// RELATIVE_ANGLE (it + the primary's facing), none of them (not set: 0); the LIKE_EXISTING the importer wrote for these
		// (one of the engine's) only puts it there. ON_GROUND_ALIGNED draws nothing (below). GGC_RA3_OCL_ANGLE_OLD=1: as before
		const Bool ra3Angle = ra3OclAngleOn();
		const Bool ra3AngleMode = ra3Angle && m_ra3AngleMode != RA3_ANGLE_UNSET;
		if (ra3AngleMode)
		{
			if (m_ra3AngleMode == RA3_ANGLE_ABSOLUTE)
				obj->setOrientation(m_ra3DispositionAngle);
			else if (m_ra3AngleMode == RA3_ANGLE_RELATIVE)
				obj->setOrientation(m_ra3DispositionAngle + (sourceObj != nullptr ? sourceObj->getOrientation() : 0.0f));
			if (BitIsSet(m_disposition, LIKE_EXISTING))
				obj->setPosition(&chunkPos);
		}
		if( BitIsSet( m_disposition, LIKE_EXISTING ) && !ra3AngleMode )
		{
			if (mtx)
				obj->setTransformMatrix(mtx);
			else
				obj->setOrientation(orientation);
			obj->setPosition(&chunkPos);
			if (sourceObj && sourceObj->isAboveTerrain())
			{
				PhysicsBehavior* physics = obj->getPhysics();
				if (physics)
					physics->setAllowToFall(true);
			}

      //Lorenzen sez:
      //Since the sneak attack is a structure created with an ocl, it bypasses a lot of the
      //goodness that it would have gotten from dozerAI::build( the normal way to make structures )
      // but, since it is a building... lets stamp it down in the pathfind map, here.
      if ( obj->isKindOf( KINDOF_STRUCTURE ) && !m_ra3DoNotTreatAsStructure )
      {
	      // Flatten the terrain underneath the object, then adjust to the flattened height. jba.
	      TheTerrainLogic->flattenTerrain(obj);
	      Coord3D adjustedPos = *obj->getPosition();
	      adjustedPos.z = TheTerrainLogic->getGroundHeight(pos->x, pos->y);
	      obj->setPosition(&adjustedPos);
	      // Note - very important that we add to map AFTER we flatten terrain. jba.
	      TheAI->pathfinder()->addObjectToPathfindMap( obj );

      }







		}

		if( BitIsSet( m_disposition, ON_GROUND_ALIGNED ) || m_ra3ClampToGround )
		{
			chunkPos.z = 99999.0f;
			PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&chunkPos);
			// OpenCNC (rules 4, E128 12-01, OC-4; 7BF320, E1) the original's ON_GROUND_ALIGNED sets its height and layer only: no draw,
			// the facing as set above. GGC_RA3_OCL_ANGLE_OLD=1: a random facing, as before
			if (!ra3Angle)
				obj->setOrientation(GameLogicRandomValueReal(0.0f, 2 * PI));
			chunkPos.z = TheTerrainLogic->getLayerHeight( chunkPos.x, chunkPos.y, layer );
			// ensure we are slightly above the bridge, to account for fudge & sloppy art
			if (layer != LAYER_GROUND)
				chunkPos.z += 1.0f;
			// OpenCNC (Red Alert 3, 2026-10-29): USE_WATER_SURFACE: over the sea it is on the surface, not on the sea floor
			// (the Chronosphere's sphere, the Iron Curtain's, the vacuum bomb's: before, under the water, dark blue and
			// striped by the sea's look)
			Real seaZ;
			if (m_ra3UseWaterSurface && layer == LAYER_GROUND &&
			    TheTerrainLogic->isUnderwater(chunkPos.x, chunkPos.y, &seaZ) && seaZ > chunkPos.z)
				chunkPos.z = seaZ;
			obj->setLayer(layer);
			obj->setPosition(&chunkPos);
		}

		if( BitIsSet( m_disposition, SEND_IT_OUT ) )
		{
			obj->setOrientation(GameLogicRandomValueReal(0.0f, 2 * PI));
			chunkPos.z = TheTerrainLogic->getGroundHeight( chunkPos.x, chunkPos.y );
			obj->setPosition(&chunkPos);
			PhysicsBehavior* objUp = obj->getPhysics();
			if (objUp)
			{

				if (!m_nameAreObjects)
					objUp->setMass( m_mass );

				objUp->setExtraFriction(m_extraFriction);

				Coord3D force;
				Real horizForce = 4.0f * m_dispositionIntensity;		// 2
				force.x = GameLogicRandomValueReal( -horizForce, horizForce );
				force.y = GameLogicRandomValueReal( -horizForce, horizForce );
				force.z = 0;

				objUp->applyForce(&force);
				if (m_orientInForceDirection)
					orientation = DETMATH_atan2(force.y, force.x);

			}
		}

		if( BitIsSet( m_disposition, SEND_IT_FLYING | SEND_IT_UP | RANDOM_FORCE ) )
		{
			if (mtx)
			{
				DUMPMATRIX3D(mtx);
				obj->setTransformMatrix(mtx);
			}
			obj->setPosition(&chunkPos);
			DUMPCOORD3D(&chunkPos);
			PhysicsBehavior* objUp = obj->getPhysics();
			if (objUp)
			{

				if (!m_nameAreObjects)
				{
					DUMPREAL(m_mass);
					objUp->setMass( m_mass );
				}
				DEBUG_ASSERTCRASH(objUp->getMass() > 0.0f, ("Zero masses are not allowed for obj!"));

				objUp->setExtraBounciness(m_extraBounciness);
				objUp->setExtraFriction(m_extraFriction);
				objUp->setAllowBouncing(true);
				objUp->setBounceSound(&m_bounceSound);
				DUMPREAL(m_extraBounciness);
				DUMPREAL(m_extraFriction);

				// if omitted from INI, calc it based on intensity.
				Real spinRate		= m_spinRate >= 0.0f ? m_spinRate : (PI/32.0f) * m_dispositionIntensity;

				// Treat these as overrides.
				Real yawRate		= m_yawRate		>= 0.0f ? m_yawRate		: spinRate;
				Real rollRate		= m_rollRate	>= 0.0f ? m_rollRate	: spinRate;
				Real pitchRate	= m_pitchRate >= 0.0f ? m_pitchRate : spinRate;

				DUMPREAL(spinRate);
				DUMPREAL(yawRate);
				DUMPREAL(rollRate);
				DUMPREAL(pitchRate);

				// OpenCNC (rules 4, E150 12-05, OC-6; 7BF320, E1) the original spins it no way: no rates, no draws. GGC_RA3_OCL_FORCE_OLD=1: as before
				Real yaw = ra3Force ? 0.0f : GameLogicRandomValueReal( -yawRate, yawRate );
				Real roll = ra3Force ? 0.0f : GameLogicRandomValueReal( -rollRate, rollRate );
				Real pitch = ra3Force ? 0.0f : GameLogicRandomValueReal( -pitchRate, pitchRate );
				DUMPREAL(yaw);
				DUMPREAL(roll);
				DUMPREAL(pitch);

				Coord3D force;
				if( BitIsSet( m_disposition, SEND_IT_FLYING ) )
				{
					Real horizForce = 4.0f * ra3Intensity;		// 2 (OpenCNC, E150 12-05, OC-6: the importer's intensity under rules 4)
					Real vertForce = 3.0f * ra3Intensity;		// 3
					force.x = GameLogicRandomValueReal( -horizForce, horizForce );
					force.y = GameLogicRandomValueReal( -horizForce, horizForce );
					force.z = GameLogicRandomValueReal( vertForce * 0.33f, vertForce );
					DUMPREAL(horizForce);
					DUMPREAL(vertForce);
					DUMPCOORD3D(&force);
				}
				else if (BitIsSet(m_disposition, SEND_IT_UP) )
				{
					Real horizForce = 2.0f * ra3Intensity;
					Real vertForce = 4.0f * ra3Intensity;

					force.x = GameLogicRandomValueReal( -horizForce, horizForce );
					force.y = GameLogicRandomValueReal( -horizForce, horizForce );
					force.z = GameLogicRandomValueReal( vertForce * 0.75f, vertForce );
					DUMPREAL(horizForce);
					DUMPREAL(vertForce);
					DUMPCOORD3D(&force);
				}
				else
				{
					// OpenCNC (rules 4, E150 12-05, OC-5 (e); 7BF320, E1) its yaw MinForceYaw..MaxForceYaw (0..359d) from the source's facing.
					// GGC_RA3_OCL_DRAWS_OLD=1: 0..2 pi, as before
					if (ra3OclDrawsOn())
					{
						const Real ra3Facing = sourceObj ? sourceObj->getOrientation() : 0.0f;
						ra3CalcRandomForce(m_minMag, m_maxMag, m_ra3MinForceYaw + ra3Facing, m_ra3MaxForceYaw + ra3Facing, m_minPitch, m_maxPitch, &force);
					}
					else
						calcRandomForce(m_minMag, m_maxMag, m_minPitch, m_maxPitch, &force);
					DUMPREAL(m_minMag);
					DUMPREAL(m_maxMag);
					DUMPREAL(m_minPitch);
					DUMPREAL(m_maxPitch);
					DUMPCOORD3D(&force);
				}
				objUp->applyForce(&force);
				if (m_orientInForceDirection)
				{
					orientation = DETMATH_atan2(force.y, force.x);
				}
				DUMPREAL(orientation);
				objUp->setAngles(orientation, 0, 0);
				objUp->setYawRate(yaw);
				objUp->setRollRate(roll);
				objUp->setPitchRate(pitch);
				DUMPCOORD3D(objUp->getAcceleration());
				DUMPCOORD3D(objUp->getVelocity());
				DUMPMATRIX3D(obj->getTransformMatrix());

			}
		}
		if( BitIsSet( m_disposition, WHIRLING ) )
		{
			PhysicsBehavior* objUp = obj->getPhysics();
			if (objUp)
			{
				Real yaw = GameLogicRandomValueReal( -m_dispositionIntensity, m_dispositionIntensity );
				Real roll = GameLogicRandomValueReal( -m_dispositionIntensity, m_dispositionIntensity );
				Real pitch = GameLogicRandomValueReal( -m_dispositionIntensity, m_dispositionIntensity );

				objUp->setYawRate(yaw);
				objUp->setRollRate(roll);
				objUp->setPitchRate(pitch);
			}
		}

		if( BitIsSet( m_disposition, FLOATING ) )
		{
			static NameKeyType key = NAMEKEY( "FloatUpdate" );
			FloatUpdate *floatUpdate = (FloatUpdate *)obj->findUpdateModule( key );

			if( floatUpdate )
				floatUpdate->setEnabled( TRUE );

		}

		if( m_containInsideSourceObject )
		{
			// The Obj has been totally made, so stuff it inside ourselves if desired.
			if( sourceObj->getContain()  &&  sourceObj->getContain()->isValidContainerFor(obj, TRUE))
			{
				sourceObj->getContain()->addToContain( obj );

				// Need to hide if they are hidden.
				if( sourceObj->getDrawable() && obj->getDrawable() && sourceObj->getDrawable()->isDrawableEffectivelyHidden() )
					obj->getDrawable()->setDrawableHidden( TRUE );
			}
			else
			{
				DEBUG_CRASH(("A OCL with ContainInsideSourceObject failed the contain and is killing the new object."));
				// If we fail to contain it, we can't just leave it.  Stillborn it.
				TheGameLogic->destroyObject(obj);
			}
		}



    if ( m_diesOnBadLand && obj )
    {
	    // if we land in the water, we die. alas.
	    const Coord3D* riderPos = obj->getPosition();
	    Real waterZ, terrainZ;
	    if (TheTerrainLogic->isUnderwater(riderPos->x, riderPos->y, &waterZ, &terrainZ) &&
			    riderPos->z <= waterZ + 10.0f &&
			    obj->getLayer() == LAYER_GROUND)
	    {
		    // don't call kill(); do it manually, so we can specify DEATH_FLOODED
		    DamageInfo damageInfo;
		    damageInfo.in.m_damageType = DAMAGE_WATER;	// use this instead of UNRESISTABLE so we don't get a dusty damage effect
		    damageInfo.in.m_deathType = DEATH_FLOODED;
		    damageInfo.in.m_sourceID = INVALID_ID;
		    damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
		    obj->attemptDamage( &damageInfo );
	    }

	    // Kill if materialized on impassable ground
	    Int cellX = REAL_TO_INT( obj->getPosition()->x / PATHFIND_CELL_SIZE );
	    Int cellY = REAL_TO_INT( obj->getPosition()->y / PATHFIND_CELL_SIZE );

	    PathfindCell* cell = TheAI->pathfinder()->getCell( obj->getLayer(), cellX, cellY );
	    PathfindCell::CellType cellType = cell ? cell->getType() : PathfindCell::CELL_IMPASSABLE;

	    // If we land outside the map, we die too.
	    // Otherwise we exist outside the PartitionManger like a cheater.
	  if( obj->isOffMap() ||
      (cellType == PathfindCell::CELL_CLIFF) ||
      (cellType == PathfindCell::CELL_WATER) ||
      (cellType == PathfindCell::CELL_IMPASSABLE) )
	    {
		    // We are sorry, for reasons beyond our control, we are experiencing technical difficulties. Please die.
		    obj->kill();
	    }

  // Note: for future enhancement of this feature, we should test the object against the cell type he is on,
  // using obj->getAI()->hasLocomotorForSurface( __ ). We cshould not assume here that the object can not
  // find happiness on cliffs or water or whatever.


    }





		// OpenCNC (rules 4, E128 12-01, OC-2; 7BF320, E1) TempModelCondition for TempModelConditionTime (the original's 734FC0:
		// RA3WeaponStatuses::setTimedCondition); StartingBusyTime: one with an AI busy that long (cmd 45, source 2: AIBusyState 42
		// as a temporary state, ra3BusyFor) and, DisabledWhileBusy, TEMPORARILY_BUSY till then (7AE860, type 8: our stand-in
		// ra3StartFreeze: commands kept till then). The original's frames, truncated (the importer); here, once its place is set
		// (the original's are before its Offset: the freeze claims its goal where it stands). GGC_RA3_OCL_BUSY_OLD=1: none
		if (ra3OclBusyOn() && !obj->isDestroyed())
		{
			if (m_ra3TempConditionFrames > 0 && !m_ra3TempCondition.isEmpty())
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(m_ra3TempCondition.str());
				if (bit >= 0)
					RA3WeaponStatuses::setTimedCondition(obj, bit, TheGameLogic->getFrame() + m_ra3TempConditionFrames);
			}
			RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
			if (m_ra3StartBusyFrames > 0 && ai != nullptr)
			{
				ai->ra3BusyFor(m_ra3StartBusyFrames);
				if (m_ra3DisabledWhileBusy)
					ai->ra3StartFreeze(TheGameLogic->getFrame() + m_ra3StartBusyFrames);
			}
		}
		// OpenCNC (rules 4, E128 12-01, OC-3; 7BF320 -> 7798D0 / 743A10, E1; R43B-5) COPY_CREATORS_UPGRADES: the creator's object
		// upgrades given to it (its upgrade modules run as usual; not the player's; STAND-IN: one by one in the upgrades' order,
		// the original merges the set and runs the modules once; no Lua "upgrades_copied"), then the creator's experience scalar
		// and experience (its level from that, no feedback). GGC_RA3_OCL_INHERIT_OLD=1: none
		if (m_ra3CopyUpgrades && sourceObj != nullptr && ra3OclInheritOn() && !obj->isDestroyed())
		{
			for (UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->firstUpgradeTemplate() : nullptr; u; u = u->friend_getNext())
				if (u->getUpgradeType() == UPGRADE_TYPE_OBJECT && sourceObj->hasUpgrade(u) && !obj->hasUpgrade(u))
					obj->giveUpgrade(u);
			ExperienceTracker *mine = obj->getExperienceTracker();
			const ExperienceTracker *theirs = sourceObj->getExperienceTracker();
			if (mine != nullptr && theirs != nullptr)
			{
				mine->setExperienceScalar(theirs->getExperienceScalar());
				mine->setExperienceAndLevel(theirs->getCurrentExperience(), FALSE);
			}
		}
		if (!obj->isDestroyed())
		{
			if (!m_ra3StatusFromParent.isEmpty() && sourceObj != nullptr && ra3OclInheritOn() &&
				RA3WeaponStatuses::isOn(sourceObj, m_ra3StatusFromParent.str()))
				RA3WeaponStatuses::set(obj, m_ra3StatusFromParent.str(), TRUE);
			if (m_ra3VeterancyLevel > 0 && obj->getExperienceTracker() != nullptr)
				obj->getExperienceTracker()->setVeterancyLevel((VeterancyLevel)m_ra3VeterancyLevel, FALSE);
			for (const AsciiString &mcName : m_ra3StartingConditions)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(mcName.str());
				if (bit >= 0)
					obj->setModelConditionState((ModelConditionFlagType)bit);
			}
			if (m_ra3JustBuiltFrames > 0)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName("JUST_BUILT");
				if (bit >= 0)
					RA3WeaponStatuses::setTimedCondition(obj, bit, TheGameLogic->getFrame() + m_ra3JustBuiltFrames);
			}
			if (m_ra3UseUpgradedLocomotor && obj->getAI() != nullptr)
				obj->getAI()->chooseLocomotorSet(LOCOMOTORSET_NORMAL_UPGRADED);
			if (m_ra3InheritScriptingName && m_debrisToGenerate == 1 && sourceObj != nullptr && !sourceObj->getName().isEmpty())
				TheScriptEngine->transferObjectName(sourceObj->getName(), obj);
			if (m_ra3CreateFX != nullptr)
				FXList::doFXObj(m_ra3CreateFX, obj, sourceObj);
		}
	}

	/// (OpenCNC, rules 4, E128 12-01, OC-1: ra3Made, when given, gets every object made, for the orders)
	Object* reallyCreate(const Coord3D *pos, const Matrix3D *mtx, Real orientation, const Object *sourceObj, UnsignedInt lifetimeFrames, std::vector<Object *> *ra3Made = nullptr ) const
	{
		static const ThingTemplate* debrisTemplate = TheThingFactory->findTemplate("GenericDebris");

		if (m_names.size() <= 0)
			return nullptr;

		if (m_requiresLivePlayer && (!sourceObj || !sourceObj->getControllingPlayer() || !sourceObj->getControllingPlayer()->isPlayerActive()))
			return nullptr; // don't spawn useful objects for dead players.  Avoid the zombie units from Yuri's.

		// Object type debris might need this information to process visual UpgradeModules.
		Team *debrisOwner = ThePlayerList->getNeutralPlayer() ? ThePlayerList->getNeutralPlayer()->getDefaultTeam() : nullptr;

		if( sourceObj && sourceObj->getControllingPlayer() )
			debrisOwner = sourceObj->getControllingPlayer()->getDefaultTeam();
		if (!m_ra3DestinationPlayer.isEmpty() && ThePlayerList)
		{
			if (Player *destP = ThePlayerList->findPlayerWithNameKey(NAMEKEY(m_ra3DestinationPlayer)))
				debrisOwner = destP->getDefaultTeam();
		}
		Coord3D wpPos;
		if (!m_ra3WaypointSpawn.isEmpty() && TheTerrainLogic)
		{
			if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(m_ra3WaypointSpawn))
			{
				wpPos = *wp->getLocation();
				pos = &wpPos;
			}
		}

		Object* container = nullptr;
		Object *firstObject = nullptr;
		if (!m_putInContainer.isEmpty())
		{
			const ThingTemplate* containerTmpl = TheThingFactory->findTemplate(m_putInContainer);
			if (containerTmpl)
			{
				container = TheThingFactory->newObject( containerTmpl, debrisOwner );
				if( !container )
				{
					DEBUG_CRASH( ("OCL::reallyCreate() failed to create container %s.", m_putInContainer.str() ) );
					return firstObject;
				}
				firstObject = container;
				if (!(m_ra3NoProducer && ra3OclProducerOn()))	// OpenCNC (rules 4, E150 12-05, OC-10)
					container->setProducer(sourceObj);
			}
		}


		for (Int nn = 0; nn < m_debrisToGenerate; nn++)
		{
			Int pick = GameLogicRandomValue(0, m_names.size() - 1);

			const ThingTemplate* tmpl;
			if (m_nameAreObjects)
				tmpl = TheThingFactory->findTemplate(m_names[pick]);
			else
			{
				//this is using the generic debris type so it's probably safe to
				//remove if requested by the GameLOD manager.
				if (TheGameLODManager->isDebrisSkipped())
					continue;

				tmpl = debrisTemplate;
			}
			DEBUG_ASSERTCRASH(tmpl, ("Object %s not found",m_names[pick].str()));
			if (!tmpl)
				continue;

			Object *debris = TheThingFactory->newObject( tmpl, debrisOwner );
			if( !debris )
			{
				DEBUG_CRASH( ("OCL::reallyCreate() failed to create debris %s.", tmpl->getName().str() ) );
				return firstObject;
			}
			if( !firstObject )
			{
				firstObject = debris;
			}
			if (!(m_ra3NoProducer && ra3OclProducerOn()))	// OpenCNC (rules 4, E150 12-05, OC-10)
				debris->setProducer(sourceObj);
			if (ra3Made != nullptr)
				ra3Made->push_back(debris);
			// OpenCNC (rules 4, E150 12-05, OC-9; 7C0650, E1) only with PRESERVE_LAYER (none in the data: a bridge's dead leave theirs on
			// the ground). GGC_RA3_OCL_LAYER_OLD=1: the engine's default (always), as before
			if ((ra3OclLayerOn() ? m_ra3PreserveLayer : m_preserveLayer) && sourceObj != nullptr && container == nullptr)
			{
				PathfindLayerEnum layer = sourceObj->getLayer();
				if (layer != LAYER_GROUND)
					debris->setLayer(layer);
			}

			if (container != nullptr && container->getContain() != nullptr && container->getContain()->isValidContainerFor(debris, true))
				container->getContain()->addToContain(debris);

			// if we want the objects being created to appear in a spread formation
			// PLEASE NOTE --> if/when the object placement logic is modified so that
			// objects that are placed in the same location are no longer placed in a
			// diagonal line but rather in random locations nearby, this logic will no
			// longer be necessary and can be taken out -- amit
			if (m_spreadFormation)
			{
				FindPositionOptions fpOptions;
				fpOptions.minRadius = GameLogicRandomValueReal(m_minDistanceAFormation, m_minDistanceBFormation);
				fpOptions.maxRadius = m_maxDistanceFormation;
				fpOptions.flags = FPF_USE_HIGHEST_LAYER;

				// TheSuperHackers @bugfix Caball009 12/01/2026 Position variable needs to be initialized before use.
				// The non-deterministic behavior for retail clients cannot be fixed, so this will remain a source of potential mismatches for unpatched clients.
				// Fall back to the center position if no valid position was found, so that the behavior is deterministic for patched clients.
				Coord3D resultPos = *pos;

				if (!ThePartitionManager->findPositionAround(pos, &fpOptions, &resultPos))
				{
					DEBUG_ASSERTCRASH(resultPos == *pos, ("Position should not have been changed"));

#if RETAIL_COMPATIBLE_CRC
					DEBUG_CRASH(("A mismatch is likely to happen if this code path is used in a match with unpatched clients."));
#endif
				}
				doStuffToObj( debris, m_names[pick], &resultPos, mtx, orientation, sourceObj, lifetimeFrames );
			}
			else
			{
				// do stuff to contained objects too
				doStuffToObj( debris, m_names[pick], pos, mtx, orientation, sourceObj, lifetimeFrames );
			}

			// OpenCNC (multi-game 1.4.1): a Command & Conquer 3 Tiberium field left where a harvester or a storage building died
			// has what it had (CC3TiberiumField)
			if (m_cc3ScaleTiberiumField)
				CC3TiberiumField::takeMoneyFrom( debris, sourceObj );

			if (m_fadeIn)
			{
				AudioEventRTS fadeAudioEvent(m_fadeSoundName);
				fadeAudioEvent.setObjectID(sourceObj->getID());
				TheAudio->addAudioEvent(&fadeAudioEvent);
				debris->getDrawable()->fadeIn(m_fadeFrames);
			}

			if (m_fadeOut)
			{
				AudioEventRTS fadeAudioEvent(m_fadeSoundName);
				fadeAudioEvent.setObjectID(sourceObj->getID());
				TheAudio->addAudioEvent(&fadeAudioEvent);
				debris->getDrawable()->fadeOut(m_fadeFrames);
			}
		}

#if !(RETAIL_COMPATIBLE_CRC || PRESERVE_NO_XP_FROM_OCL_KILLS)
		ObjectID sinkID = sourceObj->getExperienceTracker()->getExperienceSink();
		firstObject->getExperienceTracker()->setExperienceSink(sinkID != INVALID_ID ? sinkID : sourceObj->getID());
#endif

		if (container)
			doStuffToObj( container, AsciiString::TheEmptyString, pos, mtx, orientation, sourceObj, lifetimeFrames );

		return firstObject;
	}

	static void parseDebrisObjectNames( INI* ini, void *instance, void *store, const void* /*userData*/ )
	{
		GenericObjectCreationNugget* debrisNugget = (GenericObjectCreationNugget*)instance;
		for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
		{
			if (TheGlobalData->m_preloadAssets)
				debrisModelNamesGlobalHack.push_back(token);
			debrisNugget->m_names.push_back(AsciiString(token));

#if RETAIL_COMPATIBLE_CRC
			token = ini->getNextTokenOrNull();
#endif
		}
	}

private:
	struct AnimSet
	{
		AsciiString								m_animInitial;
		AsciiString								m_animFlying;
		AsciiString								m_animFinal;
	};
	std::vector<AsciiString>	m_names;
	AsciiString								m_putInContainer;
	std::vector<AnimSet>			m_animSets;
	const FXList*							m_fxFinal;
	AsciiString								m_particleSysName;
	Int												m_debrisToGenerate;
	Real											m_mass;
	Real											m_extraBounciness;
	Real											m_extraFriction;
	Coord3D										m_offset;
	DebrisDisposition					m_disposition;
	Real											m_dispositionIntensity;
	Real											m_spinRate;
	Real											m_yawRate;
	Real											m_rollRate;
	Real											m_pitchRate;
	Real											m_minMag, m_maxMag;
	Real											m_minPitch, m_maxPitch;
	UnsignedInt								m_minFrames, m_maxFrames;
	ShadowType								m_shadowType;
	StaticGameLODLevel				m_minLODRequired;
	UnsignedInt								m_invulnerableTime;
	Real											m_minHealth;
	Real											m_maxHealth;
	UnsignedInt								m_fadeFrames;
	AsciiString								m_fadeSoundName;
	Real											m_minDistanceAFormation;
	Real											m_minDistanceBFormation;
	Real											m_maxDistanceFormation;
	Int												m_objectCount; // how many objects will there be?
	Bool											m_ra3StrafeMove;   ///< OpenCNC (Red Alert 3, R6.7 (5)): ra3Send
	Real											m_ra3FallSpeed;    ///< (a frame)
	Bool											m_ra3UseWaterSurface; ///< OpenCNC (Red Alert 3): on the sea's surface where the ground is under it
	// OpenCNC (rules 4, E128 12-01, the OCL package 1; claude_docs/oclpkg1_1201.md): the importer's keys, read under rules 4
	Bool m_ra3IssueMove = FALSE;            ///< (OC-1) ISSUE_MOVE_AFTER_CREATION: ra3GiveOrders
	Bool m_ra3OrdersR4Only = FALSE;         ///< (OC-1) one the importer dropped before: made under rules 4 only
	Bool m_ra3CreateAtTarget = FALSE;       ///< (OC-1) CREATE_AT_TARGET (with RA3IssueMove)
	Bool m_ra3MoveToGround = FALSE;         ///< (OC-1) FALL_TO_GROUND: the move to its own x, y on the ground
	Bool m_ra3OrientToMoveDest = FALSE;     ///< (OC-1) ORIENT_TOWARD_MOVE_DESTINATION
	UnsignedInt m_ra3StartBusyFrames = 0;   ///< (OC-2) StartingBusyTime
	Bool m_ra3DisabledWhileBusy = FALSE;    ///< (OC-2) DisabledWhileBusy
	AsciiString m_ra3TempCondition;         ///< (OC-2) TempModelCondition (a model condition's name)
	UnsignedInt m_ra3TempConditionFrames = 0; ///< (OC-2) TempModelConditionTime
	Bool m_ra3CopyUpgrades = FALSE;         ///< (OC-3) COPY_CREATORS_UPGRADES
	AsciiString m_ra3StatusFromParent;      ///< (OC-3) StatusToCopyFromParent (Red Alert 3's name)
	Bool m_ra3OrientToPrimary = FALSE;      ///< (OC-3) ORIENT_IN_PRIMARY_DIRECTION
	Real m_ra3OrientOffset = 0.0f;          ///< (OC-3) OrientationOffset (radians)
	Bool m_ra3OffsetLocal = FALSE;          ///< (OC-3) OFFSET_IN_LOCAL_SPACE
	Int m_ra3AngleMode = RA3_ANGLE_UNSET;   ///< (OC-4) RA3AngleMode
	Real m_ra3DispositionAngle = 0.0f;      ///< (OC-4) DispositionAngle (radians)
	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6A; claude_docs/oclpkg2_1205.md): the importer's keys, read under rules 4
	Real m_ra3DispositionIntensity = 0.0f;  ///< (OC-6) DispositionIntensity (GGC_RA3_OCL_FORCE_OLD)
	Bool m_ra3PreserveLayer = FALSE;        ///< (OC-9) PRESERVE_LAYER (GGC_RA3_OCL_LAYER_OLD)
	Bool m_ra3NoProducer = FALSE;           ///< (OC-10) DONT_SET_PRODUCER (GGC_RA3_OCL_PRODUCER_OLD)
	Real m_ra3MinForceYaw = 0.0f;           ///< (OC-5 (e)) MinForceYaw (radians; GGC_RA3_OCL_DRAWS_OLD)
	Real m_ra3MaxForceYaw = 359.0f * (PI / 180.0f); ///< (OC-5 (e)) MaxForceYaw (the XSD's 359d)
	const FXList *m_ra3CreateFX = nullptr;
	Bool m_ra3MoveTargetUsesOffset = FALSE;
	Bool m_ra3MoveEvacuate = FALSE;
	AsciiString m_ra3FireSpecialPower;
	Bool m_ra3ReflectToSource = FALSE;
	Bool m_ra3OrientToSecondary = FALSE;
	Bool m_ra3InheritScriptingName = FALSE;
	Bool m_ra3DoNotTreatAsStructure = FALSE;
	Bool m_ra3CreatorsHealthAsBase = FALSE;
	Bool m_ra3CreatorsHealthPercent = FALSE;
	Bool m_ra3DoNotCopyScale = FALSE;
	std::vector<AsciiString> m_ra3StartingConditions;
	AsciiString m_ra3DestinationPlayer;
	AsciiString m_ra3WaypointSpawn;
	UnsignedInt m_ra3JustBuiltFrames = 0;
	Int m_ra3VeterancyLevel = 0;
	Bool m_ra3UseUpgradedLocomotor = FALSE;
	Real m_ra3VelocityScale = 1.0f;
	Real m_ra3MinHordeDensity = 1.0f;
	Real m_ra3MaxHordeDensity = 1.0f;
	Bool m_ra3ClampToGround = FALSE;
	std::vector<AsciiString> m_ra3RequiredUpgrades;
	std::vector<AsciiString> m_ra3ForbiddenUpgrades;
	Bool											m_cc3ScaleTiberiumField;	///< OpenCNC (multi-game 1.4.1): a Tiberium field with what the source had (SCALE_TIBERIUM_FIELD)
	AudioEventRTS							m_bounceSound;
	Bool											m_requiresLivePlayer;
	Bool											m_containInsideSourceObject; ///< The created stuff will be added to the Contain module of the SourceObject
	Bool											m_preserveLayer;
	Bool											m_nameAreObjects;
	Bool											m_okToChangeModelColor;
	Bool											m_orientInForceDirection;
	Bool											m_spreadFormation;
	Bool											m_fadeIn;
	Bool											m_fadeOut;
	Bool											m_ignorePrimaryObstacle;
	Bool											m_inheritsVeterancy;
  Bool                      m_diesOnBadLand;
	Bool											m_skipIfSignificantlyAirborne;

};
EMPTY_DTOR(GenericObjectCreationNugget)

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
static const FieldParse TheObjectCreationListFieldParse[] =
{
	{ "CreateObject",			GenericObjectCreationNugget::parseObject, nullptr, 0},
	{ "CreateDebris",			GenericObjectCreationNugget::parseDebris, nullptr, 0},
	{ "ApplyRandomForce",	ApplyRandomForceNugget::parse, nullptr, 0},
	{ "DeliverPayload",		DeliverPayloadNugget::parse, nullptr, 0},
	{ "FireWeapon",				FireWeaponNugget::parse, nullptr, 0},
	{ "Attack",						AttackNugget::parse, nullptr, 0},
	{ "RA3ChooseOne",			INI::parseBool, nullptr, offsetof( ObjectCreationList, m_ra3ChooseOne ) },
	{ "RA3FlingObject",		RA3FlingObjectNugget::parse, nullptr, 0},
	{ "RA3ParabolicCurve",	RA3ParabolicCurveNugget::parse, nullptr, 0},
	{ "RA3StrafeAreaSquad",	RA3StrafeAreaSquadNugget::parse, nullptr, 0},
	{ nullptr, nullptr, nullptr, 0 }
};

//-------------------------------------------------------------------------------------------------
void ObjectCreationList::clear()
{
	// do NOT delete the nuggets -- they're owned by the Store.
	m_nuggets.clear();
	m_ra3Ordered.clear();
	m_ra3ChooseOne = FALSE;
}

//-------------------------------------------------------------------------------------------------
void ObjectCreationList::chosenNuggets(ObjectCreationNuggetVector::const_iterator &begin, ObjectCreationNuggetVector::const_iterator &end) const
{
	// OpenCNC (rules 4, E128 12-01, OC-8; 790AD0, E2: R43B-1) in the original's kind order (CreateObject, FireWeapon, Attack,
	// FlingObject, StrafeArea, ParabolicCurve; the one chosen of them counted in it too). GGC_RA3_OCL_NUGGET_ORDER_OLD=1: the
	// order the importer wrote (StrafeArea, ParabolicCurve, FlingObject, CreateObject), as before
	const ObjectCreationNuggetVector &list = ra3OclNuggetOrderOn() ? m_ra3Ordered : m_nuggets;
	begin = list.begin();
	end = list.end();
	if (m_ra3ChooseOne && list.size() > 1)
	{
		begin += GameLogicRandomValue(0, (Int)list.size() - 1);
		end = begin + 1;
	}
}

//-------------------------------------------------------------------------------------------------
void ObjectCreationList::addObjectCreationNugget(ObjectCreationNugget* nugget)
{
	m_nuggets.push_back(nugget);
	// OpenCNC (rules 4, E128 12-01, OC-8) after the last of its kind or a lower one
	ObjectCreationNuggetVector::iterator pos = m_ra3Ordered.end();
	while (pos != m_ra3Ordered.begin() && (*(pos - 1))->ra3OrderKind() > nugget->ra3OrderKind())
		--pos;
	m_ra3Ordered.insert(pos, nugget);
	TheObjectCreationListStore->addObjectCreationNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
Object* ObjectCreationList::createInternal( const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Bool createOwner, UnsignedInt lifetimeFrames ) const
{
	DEBUG_ASSERTCRASH(primaryObj != nullptr, ("You should always call OCLs with a non-null primary Obj, even for positional calls, to get team ownership right"));
	Object *theFirstObject = nullptr;
	ObjectCreationNuggetVector::const_iterator first, last;
	chosenNuggets(first, last);
	for (ObjectCreationNuggetVector::const_iterator i = first; i != last; ++i)
	{
		Object *curObj = (*i)->create( primaryObj, primary, secondary, createOwner, lifetimeFrames );
		if (theFirstObject==nullptr) {
			theFirstObject = curObj;
		}
	}
	return theFirstObject;
}

//-------------------------------------------------------------------------------------------------
Object* ObjectCreationList::createInternal( const Object* primaryObj, const Coord3D *primary, const Coord3D* secondary, Real angle, UnsignedInt lifetimeFrames ) const
{
	DEBUG_ASSERTCRASH(primaryObj != nullptr, ("You should always call OCLs with a non-null primary Obj, even for positional calls, to get team ownership right"));
	Object *theFirstObject = nullptr;
	ObjectCreationNuggetVector::const_iterator first, last;
	chosenNuggets(first, last);
	for (ObjectCreationNuggetVector::const_iterator i = first; i != last; ++i)
	{
		Object *curObj =  (*i)->create( primaryObj, primary, secondary, angle, lifetimeFrames );
		if (theFirstObject==nullptr) {
			theFirstObject = curObj;
		}
	}
	return theFirstObject;
}

//-------------------------------------------------------------------------------------------------
Object* ObjectCreationList::createInternal( const Object* primary, const Object* secondary, UnsignedInt lifetimeFrames ) const
{
	DEBUG_ASSERTCRASH(primary != nullptr, ("You should always call OCLs with a non-null primary Obj, even for positional calls, to get team ownership right"));
	Object *theFirstObject = nullptr;
	ObjectCreationNuggetVector::const_iterator first, last;
	chosenNuggets(first, last);
	for (ObjectCreationNuggetVector::const_iterator i = first; i != last; ++i)
	{
		Object *curObj =  (*i)->create( primary, secondary, lifetimeFrames );
		if (theFirstObject==nullptr) {
			theFirstObject = curObj;
		}
	}
	return theFirstObject;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
ObjectCreationListStore::ObjectCreationListStore()
{
}

//-------------------------------------------------------------------------------------------------
ObjectCreationListStore::~ObjectCreationListStore()
{
	for (ObjectCreationNuggetVector::iterator i = m_nuggets.begin(); i != m_nuggets.end(); ++i)
	{
		deleteInstance(*i);
	}
	m_nuggets.clear();
}

//-------------------------------------------------------------------------------------------------
const ObjectCreationList *ObjectCreationListStore::findObjectCreationList(const char* name) const
{
	if (stricmp(name, "None") == 0)
		return nullptr;

  ObjectCreationListMap::const_iterator it = m_ocls.find(NAMEKEY(name));
  if (it == m_ocls.end())
	{
		return nullptr;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
void ObjectCreationListStore::addObjectCreationNugget(ObjectCreationNugget* nugget)
{
	m_nuggets.push_back(nugget);
}

//-------------------------------------------------------------------------------------------------
void ObjectCreationListStore::ra3LaterObjects( std::vector<AsciiString> &out ) const
{
	for (const ObjectCreationNugget *n : m_nuggets)
		n->ra3LaterObjects(out);
}

//-------------------------------------------------------------------------------------------------
/*static */ void ObjectCreationListStore::parseObjectCreationListDefinition(INI *ini)
{
	// read the ObjectCreationList name
	const char *c = ini->getNextToken();
	NameKeyType key = TheNameKeyGenerator->nameToKey(c);
	ObjectCreationList& ocl = TheObjectCreationListStore->m_ocls[key];
	ocl.clear();
	ini->initFromINI(&ocl, TheObjectCreationListFieldParse);
}

//-------------------------------------------------------------------------------------------------
void ObjectCreationListStore::bindFromSageBinary(const Sage::BinaryOCLItem &item)
{
	NameKeyType key = TheNameKeyGenerator->nameToKey(item.name.c_str());
	ObjectCreationList &ocl = m_ocls[key];
	ocl.clear();
	ocl.m_ra3ChooseOne = item.chooseOne ? TRUE : FALSE;

	for (const std::string &wn : item.fireWeapons)
	{
		FireWeaponNugget *nugget = newInstance(FireWeaponNugget);
		nugget->m_weapon = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(wn.c_str())) : nullptr;
		ocl.addObjectCreationNugget(nugget);
	}

	for (const Sage::BinaryOCLAttackNugget &an : item.attacks)
	{
		AttackNugget *nugget = newInstance(AttackNugget);
		nugget->m_numberOfShots = an.numberOfShots;
		if (an.weaponSlot >= 0 && an.weaponSlot < 9)
			nugget->m_weaponSlot = (WeaponSlotType)an.weaponSlot;
		if (an.deliveryDecalRadius > 0.0f)
			nugget->m_deliveryDecalRadius = SageBinaryBinder::iniQuantizeNum(an.deliveryDecalRadius);
		ocl.addObjectCreationNugget(nugget);
	}

	for (const Sage::BinaryOCLStrafeNugget &sn : item.strafes)
	{
		RA3StrafeAreaSquadNugget *nugget = newInstance(RA3StrafeAreaSquadNugget);
		nugget->m_objectName.set(sn.objectName.c_str());
		nugget->m_count = sn.count;
		nugget->m_height = SageBinaryBinder::iniQuantizeNum(sn.height);
		nugget->m_distance = SageBinaryBinder::iniQuantizeNum(sn.distanceFromTarget);
		if (sn.hasInterOffset)
		{
			nugget->m_interOffset.x = SageBinaryBinder::iniQuantizeNum(sn.interX);
			nugget->m_interOffset.y = SageBinaryBinder::iniQuantizeNum(sn.interY);
			nugget->m_interOffset.z = SageBinaryBinder::iniQuantizeNum(sn.interZ);
		}
		if (sn.hasIntraOffset)
		{
			nugget->m_intraOffset.x = SageBinaryBinder::iniQuantizeNum(sn.intraX);
			nugget->m_intraOffset.y = SageBinaryBinder::iniQuantizeNum(sn.intraY);
			nugget->m_intraOffset.z = SageBinaryBinder::iniQuantizeNum(sn.intraZ);
		}
		nugget->m_maintainOffset = sn.maintainOffsetToTarget ? TRUE : FALSE;
		ocl.addObjectCreationNugget(nugget);
	}

	for (const Sage::BinaryOCLParabolicNugget &pn : item.parabolics)
	{
		RA3ParabolicCurveNugget *nugget = newInstance(RA3ParabolicCurveNugget);
		nugget->m_objectName.set(pn.objectName.c_str());
		nugget->m_initialDelay = SageBinaryBinder::msToFramesDuration(pn.initialDelayMs);
		nugget->m_approachTime = SageBinaryBinder::msToFramesDuration(pn.approachTimeMs);
		nugget->m_ra3InitialDelay = pn.ra3InitialDelaySeconds;
		nugget->m_ra3ApproachTime = pn.ra3ApproachSeconds;
		nugget->m_ra3ApproachRoll = pn.ra3ApproachRoll;
		nugget->m_ra3LeaveRoll = pn.ra3LeaveRoll;
		nugget->m_startDistance = SageBinaryBinder::iniQuantizeNum(pn.startDistance);
		nugget->m_endDistance = SageBinaryBinder::iniQuantizeNum(pn.endDistance);
		nugget->m_cruiseHeight = SageBinaryBinder::iniQuantizeNum(pn.cruiseHeight);
		nugget->m_attackHeight = SageBinaryBinder::iniQuantizeNum(pn.attackHeight);
		if (pn.hasOffset)
		{
			nugget->m_offset.x = SageBinaryBinder::iniQuantizeNum(pn.offsetX);
			nugget->m_offset.y = SageBinaryBinder::iniQuantizeNum(pn.offsetY);
			nugget->m_offset.z = SageBinaryBinder::iniQuantizeNum(pn.offsetZ);
		}
		nugget->m_trackTarget = pn.trackTarget ? TRUE : FALSE;
		ocl.addObjectCreationNugget(nugget);
	}

	for (const Sage::BinaryOCLFlingNugget &fn : item.flings)
	{
		RA3FlingObjectNugget *nugget = newInstance(RA3FlingObjectNugget);
		nugget->m_objectName.set(fn.objectName.c_str());
		nugget->m_count = fn.count;
		if (fn.hasOffset)
		{
			nugget->m_offset.x = SageBinaryBinder::iniQuantizeNum(fn.offsetX);
			nugget->m_offset.y = SageBinaryBinder::iniQuantizeNum(fn.offsetY);
			nugget->m_offset.z = SageBinaryBinder::iniQuantizeNum(fn.offsetZ);
		}
		nugget->m_distanceMin = SageBinaryBinder::iniQuantizeNum(fn.distanceMin);
		nugget->m_distanceMax = SageBinaryBinder::iniQuantizeNum(fn.distanceMax);
		nugget->m_angleMin = SageBinaryBinder::iniQuantizeNum(fn.angleMin);
		nugget->m_angleMax = SageBinaryBinder::iniQuantizeNum(fn.angleMax);
		if (fn.hasLandDistance)
		{
			nugget->m_landMin = SageBinaryBinder::iniQuantizeNum(fn.landMin);
			nugget->m_landMax = SageBinaryBinder::iniQuantizeNum(fn.landMax);
			nugget->m_ra3HasLand = TRUE;
		}
		if (fn.ra3UsePrimaryForOffsets)
			nugget->m_ra3UsePrimary = TRUE;
		nugget->m_speed = SageBinaryBinder::iniQuantizeNum(fn.speed);
		if (fn.height != 0.0f)
			nugget->m_height = SageBinaryBinder::iniQuantizeNum(fn.height);
		if (fn.hasInitialDelay)
			nugget->m_initialDelay = SageBinaryBinder::msToFramesDuration(fn.initialDelayMs);
		ocl.addObjectCreationNugget(nugget);
	}

	for (const Sage::BinaryOCLCreateObjectNugget &cn : item.creates)
	{
		GenericObjectCreationNugget *nugget = newInstance(GenericObjectCreationNugget);
		nugget->m_nameAreObjects = true;
		for (size_t i = 0; i < cn.objectNames.size(); )
		{
			if (TheGlobalData && TheGlobalData->m_preloadAssets)
				debrisModelNamesGlobalHack.push_back(AsciiString(cn.objectNames[i].c_str()));
			nugget->m_names.push_back(AsciiString(cn.objectNames[i].c_str()));
#if RETAIL_COMPATIBLE_CRC
			i += 2;
#else
			++i;
#endif
		}
		if (!cn.putInContainer.empty())
			nugget->m_putInContainer.set(cn.putInContainer.c_str());
		if (!cn.ra3CreateFX.empty())
			nugget->m_ra3CreateFX = TheFXListStore ? TheFXListStore->findFXList(cn.ra3CreateFX.c_str()) : nullptr;
		nugget->m_debrisToGenerate = cn.count;
		if (cn.hasOffset)
		{
			nugget->m_offset.x = SageBinaryBinder::iniQuantizeNum(cn.offsetX);
			nugget->m_offset.y = SageBinaryBinder::iniQuantizeNum(cn.offsetY);
			nugget->m_offset.z = SageBinaryBinder::iniQuantizeNum(cn.offsetZ);
		}
		nugget->m_disposition = (DebrisDisposition)cn.dispositionMask;
		if (cn.ra3UseWaterSurface)
			nugget->m_ra3UseWaterSurface = TRUE;
		if (cn.hasLifetime)
		{
			nugget->m_minFrames = SageBinaryBinder::msToFramesDuration(cn.minLifetimeMs);
			nugget->m_maxFrames = SageBinaryBinder::msToFramesDuration(cn.maxLifetimeMs);
		}
		if (cn.hasInvulnerableTime)
			nugget->m_invulnerableTime = SageBinaryBinder::msToFramesDuration(cn.invulnerableTimeMs);
		if (cn.hasHealth)
		{
			nugget->m_minHealth = SageBinaryBinder::percentToReal(cn.minHealthFraction);
			nugget->m_maxHealth = SageBinaryBinder::percentToReal(cn.maxHealthFraction);
		}
		if (cn.skipIfSignificantlyAirborne)
			nugget->m_skipIfSignificantlyAirborne = TRUE;
		if (cn.containInsideSourceObject)
			nugget->m_containInsideSourceObject = TRUE;
		if (cn.requiresLivePlayer)
			nugget->m_requiresLivePlayer = TRUE;
		if (cn.cc3ScaleTiberiumField)
			nugget->m_cc3ScaleTiberiumField = TRUE;
		if (cn.ra3StrafeMove)
			nugget->m_ra3StrafeMove = TRUE;
		if (cn.ra3FallSpeed > 0.0f)
			nugget->m_ra3FallSpeed = SageBinaryBinder::velocityToPerFrame(cn.ra3FallSpeed);
		if (cn.ra3IssueMove)
			nugget->m_ra3IssueMove = TRUE;
		if (cn.ra3OrdersR4Only)
			nugget->m_ra3OrdersR4Only = TRUE;
		if (cn.ra3CreateAtTarget)
			nugget->m_ra3CreateAtTarget = TRUE;
		if (cn.ra3MoveToGround)
			nugget->m_ra3MoveToGround = TRUE;
		if (cn.ra3OrientToMoveDest)
			nugget->m_ra3OrientToMoveDest = TRUE;
		if (cn.ra3MoveTargetUsesOffset)
			nugget->m_ra3MoveTargetUsesOffset = TRUE;
		if (cn.ra3MoveEvacuate)
			nugget->m_ra3MoveEvacuate = TRUE;
		if (!cn.ra3FireSpecialPower.empty())
			nugget->m_ra3FireSpecialPower.set(cn.ra3FireSpecialPower.c_str());
		if (cn.ra3ReflectToSource)
			nugget->m_ra3ReflectToSource = TRUE;
		if (cn.hasStartBusy)
			nugget->m_ra3StartBusyFrames = SageBinaryBinder::msToFramesDuration(cn.ra3StartBusyMs);
		if (cn.ra3DisabledWhileBusy)
			nugget->m_ra3DisabledWhileBusy = TRUE;
		if (!cn.ra3TempCondition.empty())
		{
			nugget->m_ra3TempCondition.set(cn.ra3TempCondition.c_str());
			nugget->m_ra3TempConditionFrames = SageBinaryBinder::msToFramesDuration(cn.ra3TempConditionMs);
		}
		if (cn.ra3CopyUpgrades)
			nugget->m_ra3CopyUpgrades = TRUE;
		if (!cn.ra3StatusFromParent.empty())
			nugget->m_ra3StatusFromParent.set(cn.ra3StatusFromParent.c_str());
		if (cn.ra3OrientToPrimary)
			nugget->m_ra3OrientToPrimary = TRUE;
		if (cn.ra3OrientToSecondary)
			nugget->m_ra3OrientToSecondary = TRUE;
		if (cn.hasOrientOffset)
			nugget->m_ra3OrientOffset = SageBinaryBinder::degToRad(cn.ra3OrientOffsetDeg);
		if (cn.ra3OffsetLocal)
			nugget->m_ra3OffsetLocal = TRUE;
		if (cn.orientInForceDirection)
			nugget->m_orientInForceDirection = TRUE;
		if (cn.okToChangeModelColor)
			nugget->m_okToChangeModelColor = TRUE;
		if (cn.ra3InheritScriptingName)
			nugget->m_ra3InheritScriptingName = TRUE;
		if (cn.ra3DoNotTreatAsStructure)
			nugget->m_ra3DoNotTreatAsStructure = TRUE;
		if (cn.ra3CreatorsHealthAsBase)
			nugget->m_ra3CreatorsHealthAsBase = TRUE;
		if (cn.ra3CreatorsHealthPercent)
			nugget->m_ra3CreatorsHealthPercent = TRUE;
		if (cn.ra3DoNotCopyScale)
			nugget->m_ra3DoNotCopyScale = TRUE;
		if (cn.spreadFormation)
		{
			nugget->m_spreadFormation = TRUE;
			nugget->m_minDistanceAFormation = SageBinaryBinder::iniQuantizeNum(cn.minDistanceAFormation);
			nugget->m_minDistanceBFormation = SageBinaryBinder::iniQuantizeNum(cn.minDistanceBFormation);
			nugget->m_maxDistanceFormation = SageBinaryBinder::iniQuantizeNum(cn.maxDistanceFormation);
		}
		if (cn.fadeIn)
			nugget->m_fadeIn = TRUE;
		if (cn.fadeOut)
			nugget->m_fadeOut = TRUE;
		if (cn.hasFadeTime)
			nugget->m_fadeFrames = SageBinaryBinder::msToFramesDuration(cn.fadeTimeMs);
		if (!cn.fadeSound.empty())
			nugget->m_fadeSoundName.set(cn.fadeSound.c_str());
		for (const std::string &mc : cn.ra3StartingConditions)
			nugget->m_ra3StartingConditions.push_back(AsciiString(mc.c_str()));
		if (!cn.ra3DestinationPlayer.empty())
			nugget->m_ra3DestinationPlayer.set(cn.ra3DestinationPlayer.c_str());
		if (!cn.ra3WaypointSpawn.empty())
			nugget->m_ra3WaypointSpawn.set(cn.ra3WaypointSpawn.c_str());
		if (cn.hasJustBuiltTime)
			nugget->m_ra3JustBuiltFrames = SageBinaryBinder::msToFramesDuration(cn.ra3JustBuiltMs);
		if (cn.ra3VeterancyLevel > 0)
			nugget->m_ra3VeterancyLevel = cn.ra3VeterancyLevel;
		if (cn.ra3UseUpgradedLocomotor)
			nugget->m_ra3UseUpgradedLocomotor = TRUE;
		if (cn.ra3VelocityScale != 1.0f)
			nugget->m_ra3VelocityScale = SageBinaryBinder::iniQuantizeNum(cn.ra3VelocityScale);
		if (cn.hasHordeDensity)
		{
			nugget->m_ra3MinHordeDensity = SageBinaryBinder::iniQuantizeNum(cn.ra3MinHordeDensity);
			nugget->m_ra3MaxHordeDensity = SageBinaryBinder::iniQuantizeNum(cn.ra3MaxHordeDensity);
		}
		if (cn.ra3ClampToGround)
			nugget->m_ra3ClampToGround = TRUE;
		for (const std::string &ru : cn.ra3RequiredUpgrades)
			nugget->m_ra3RequiredUpgrades.push_back(AsciiString(ru.c_str()));
		for (const std::string &fu : cn.ra3ForbiddenUpgrades)
			nugget->m_ra3ForbiddenUpgrades.push_back(AsciiString(fu.c_str()));
		if (cn.ra3DispositionIntensity != 0.0f)
			nugget->m_ra3DispositionIntensity = SageBinaryBinder::iniQuantizeNum(cn.ra3DispositionIntensity);
		if (cn.ra3PreserveLayer)
			nugget->m_ra3PreserveLayer = TRUE;
		if (cn.ra3NoProducer)
			nugget->m_ra3NoProducer = TRUE;
		if (cn.hasMinForceYaw)
			nugget->m_ra3MinForceYaw = SageBinaryBinder::degToRad(cn.ra3MinForceYawDeg);
		if (cn.hasMaxForceYaw)
			nugget->m_ra3MaxForceYaw = SageBinaryBinder::degToRad(cn.ra3MaxForceYawDeg);
		if (cn.ra3AngleMode != 0)
			nugget->m_ra3AngleMode = cn.ra3AngleMode;
		if (cn.hasDispositionAngle)
			nugget->m_ra3DispositionAngle = SageBinaryBinder::degToRad(cn.ra3DispositionAngleDeg);
		if (cn.hasRandomForce)
		{
			nugget->m_minMag = SageBinaryBinder::iniQuantizeNum(cn.minForceMagnitude);
			nugget->m_maxMag = SageBinaryBinder::iniQuantizeNum(cn.maxForceMagnitude);
			nugget->m_minPitch = SageBinaryBinder::degToRad(cn.minForcePitchDeg);
			nugget->m_maxPitch = SageBinaryBinder::degToRad(cn.maxForcePitchDeg);
		}
		ocl.addObjectCreationNugget(nugget);
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseObjectCreationListDefinition(INI *ini)
{
	ObjectCreationListStore::parseObjectCreationListDefinition(ini);
}
