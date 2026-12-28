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

// RA3CloneStoredObjectsSpecialPower.cpp -- copies of what is stored, for a while (RA3CloneStoredObjectsSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3CloneStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
void RA3CloneStoredObjectsSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "CloneMinRadius", INI::parseReal, nullptr, offsetof( RA3CloneStoredObjectsSpecialPowerModuleData, m_minRadius ) },
		{ "CloneMaxRadius", INI::parseReal, nullptr, offsetof( RA3CloneStoredObjectsSpecialPowerModuleData, m_maxRadius ) },
		{ "CloneLifetime", INI::parseReal, nullptr, offsetof( RA3CloneStoredObjectsSpecialPowerModuleData, m_lifetime ) },
		{ "CloneModifier", INI::parseAsciiString, nullptr, offsetof( RA3CloneStoredObjectsSpecialPowerModuleData, m_modifier ) },
		{ "CloneTriggerFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3CloneStoredObjectsSpecialPowerModuleData, m_triggerFX ) },
		{ "CloneTargetFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3CloneStoredObjectsSpecialPowerModuleData, m_targetFX ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3CloneStoredObjectsSpecialPower::RA3CloneStoredObjectsSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialAbilityUpdate( thing, moduleData ) { }
RA3CloneStoredObjectsSpecialPower::~RA3CloneStoredObjectsSpecialPower() { }

//-------------------------------------------------------------------------------------------------
Bool RA3CloneStoredObjectsSpecialPower::takeStored( std::vector<ObjectID> &out )
{
	static const NameKeyType key = NAMEKEY( "RA3StoreObjectsSpecialPower" );
	for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			RA3StoreObjectsSpecialPower *store = static_cast<RA3StoreObjectsSpecialPower *>( *m );
			out = store->ra3Stored();
			store->ra3ClearStore();
			return !out.empty();
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (640C22, 7C75F0)
void RA3CloneStoredObjectsSpecialPower::onTriggered( Object *, const Coord3D &at )
{
	const RA3CloneStoredObjectsSpecialPowerModuleData *d = getRA3CloneStoredObjectsSpecialPowerModuleData();
	std::vector<ObjectID> who;
	if (!takeStored( who ))
		return;
	m_madeAt = TheGameLogic->getFrame();
	m_endsAt = m_madeAt + (UnsignedInt)( d->m_lifetime * LOGICFRAMES_PER_SECOND );
	const Real step = TWO_PI / (Real)who.size();
	Real angle = 0.0f;
	for (ObjectID id : who)
	{
		if (Object *what = TheGameLogic->findObjectByID( id ))
			clone( what, at, angle );
		angle += step;
	}
	if (d->m_triggerFX != nullptr)
		SageFXList::doFXPos( d->m_triggerFX, &at );
}

//-------------------------------------------------------------------------------------------------
/// (640A67, 630282, 618BAE, 618B0C; 795130) one more of it
void RA3CloneStoredObjectsSpecialPower::clone( Object *what, const Coord3D &at, Real startAngle )
{
	const RA3CloneStoredObjectsSpecialPowerModuleData *d = getRA3CloneStoredObjectsSpecialPowerModuleData();
	Object *user = getObject();
	Object *made = TheThingFactory->newObject( what->getTemplate(), user->getTeam() );
	if (made == nullptr)
		return;
	RA3WeaponStatuses::set( made, "CLONED", TRUE );
	FindPositionOptions options;
	options.minRadius = d->m_minRadius;
	options.maxRadius = d->m_maxRadius;
	options.startAngle = startAngle;
	Coord3D to = at;
	Real heading = made->getOrientation();
	if (ThePartitionManager->findPositionAround( &at, &options, &to ))
		heading = DETMATH_atan2f( to.y - at.y, to.x - at.x );
	else
		to = at;
	if (AIUpdateInterface *ai = made->getAI())
		{
			const RA3Orders::AsCommand asCommand;	// (784320 -> 787500)
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
		}
	to.z = TheTerrainLogic->getGroundHeight( to.x, to.y );
	made->setOrientation( heading );
	made->setPosition( &to );
	RA3HordeContain *squad = RA3HordeContain::of( made );
	if (squad != nullptr)
	{
		squad->makeNow();
		squad->membersTeleport( to, heading );
	}
	for (BehaviorModule **m = made->getBehaviorModules(); m && *m; ++m)
		if (CreateModuleInterface *create = (*m)->getCreate())
			create->onBuildComplete();
	made->setProducer( user );
	if (Player *player = user->getControllingPlayer())
		player->onUnitCreated( user, made );
	RA3ObjectExtension::giveUpgradesOf( made, what );
	made->setCommandSetStringOverride( AsciiString( ( Sage::definitionPrefix() + "EmptyCommandSet" ).c_str() ) );
	std::vector<ObjectID> all( 1, made->getID() );
	if (squad != nullptr)
		for (ObjectID id : squad->getMemberIDs())
			all.push_back( id );
	for (ObjectID id : all)
	{
		Object *one = TheGameLogic->findObjectByID( id );
		if (one == nullptr)
			continue;
		if (d->m_modifier.isNotEmpty())
			if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of( one ))
				pool->add( d->m_modifier );
		// (a squad's: on its members, 618BAE)
		if (d->m_targetFX != nullptr && ( squad == nullptr || one != made ))
			SageFXList::doFXObj( d->m_targetFX, one );
		m_clones.push_back( id );
	}
}

//-------------------------------------------------------------------------------------------------
/// (6663F5, 6602F9)
void RA3CloneStoredObjectsSpecialPower::endClones()
{
	const std::vector<ObjectID> all = m_clones;
	m_clones.clear();
	m_madeAt = m_endsAt = 0;
	for (ObjectID id : all)
	{
		Object *one = TheGameLogic->findObjectByID( id );
		if (one != nullptr && !one->isEffectivelyDead())
			one->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
	}
}

//-------------------------------------------------------------------------------------------------
/// (66987A, 5C3890)
UpdateSleepTime RA3CloneStoredObjectsSpecialPower::update()
{
	if (m_madeAt != 0 && ( TheGameLogic->getFrame() >= m_endsAt || getObject()->isEffectivelyDead() ))
	{
		endClones();
		return UPDATE_SLEEP_FOREVER;
	}
	const UpdateSleepTime sleep = RA3SpecialAbilityUpdate::update();
	return sleep == UPDATE_SLEEP_FOREVER && !m_clones.empty() ? UPDATE_SLEEP_NONE : sleep;
}

//-------------------------------------------------------------------------------------------------
void RA3CloneStoredObjectsSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialAbilityUpdate::crc( xfer );
	xfer->xferUnsignedInt( &m_endsAt );
}

/** Xfer method: version 1, initial version */
void RA3CloneStoredObjectsSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialAbilityUpdate::xfer( xfer );
	xfer->xferUnsignedInt( &m_madeAt );
	xfer->xferUnsignedInt( &m_endsAt );
	UnsignedInt count = (UnsignedInt)m_clones.size();
	xfer->xferUnsignedInt( &count );
	m_clones.resize( count, INVALID_ID );
	for (ObjectID &id : m_clones)
		xfer->xferObjectID( &id );
}

void RA3CloneStoredObjectsSpecialPower::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
