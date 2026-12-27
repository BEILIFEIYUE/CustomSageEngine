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

// RA3ReplaceSelfUpgrade.cpp -- packing up and unpacking by an upgrade (RA3ReplaceSelfUpgrade.h)
// Not here: Red Alert 3's turn to the grid's angle before the swap (7BDA90; how long it takes, [CE97FC]+8, is not known) and
// its COPY_TARGET_OBJECT.

#include "PreRTS.h"

#include "Common/BuildAssistant.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3ReplaceSelfUpgrade.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
void RA3ReplaceSelfUpgradeModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3UpgradeModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "ReplacementTemplate", INI::parseAsciiStringVector, nullptr, offsetof( RA3ReplaceSelfUpgradeModuleData, m_replaceWith ) },
		{ "NewObjectUnpackTime", INI::parseReal, nullptr, offsetof( RA3ReplaceSelfUpgradeModuleData, m_unpackTime ) },
		{ "IgnoreTerrainRestrictions", INI::parseBool, nullptr, offsetof( RA3ReplaceSelfUpgradeModuleData, m_ignoreTerrain ) },
		{ "CopyUpgrades", INI::parseBool, nullptr, offsetof( RA3ReplaceSelfUpgradeModuleData, m_copyUpgrades ) },
		{ "DisabledDuringUnpack", INI::parseBool, nullptr, offsetof( RA3ReplaceSelfUpgradeModuleData, m_busyDuringUnpack ) },
		{ "CheckBuildAssistant", INI::parseBool, nullptr, offsetof( RA3ReplaceSelfUpgradeModuleData, m_checkRoom ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3ReplaceSelfUpgrade::RA3ReplaceSelfUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData ) { }
RA3ReplaceSelfUpgrade::~RA3ReplaceSelfUpgrade() { }
void RA3ReplaceSelfUpgrade::crc( Xfer *xfer ) { RA3UpgradeModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3ReplaceSelfUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}
void RA3ReplaceSelfUpgrade::loadPostProcess() { RA3UpgradeModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (its box there, no object in the way but itself; the ground fit for it unless the data says not)
Bool RA3ReplaceSelfUpgrade::hasRoom( const ThingTemplate *what, const Coord3D &at ) const
{
	const Object *obj = getObject();
	UnsignedInt options = BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::IGNORE_BUILDER;
	if (!getRA3ReplaceSelfUpgradeModuleData()->m_ignoreTerrain)
		options |= BuildAssistant::TERRAIN_RESTRICTIONS;
	Coord3D place = at;
	return TheBuildAssistant->isLocationLegalToBuild( &place, what, obj->getOrientation(), options, obj, obj->getControllingPlayer() ) == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ReplaceSelfUpgrade::mayReplaceAt( const Coord3D &at ) const
{
	const RA3ReplaceSelfUpgradeModuleData *d = getRA3ReplaceSelfUpgradeModuleData();
	const Object *obj = getObject();
	if (d->m_replaceWith.empty() || (obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !RA3WeaponStatuses::isOn( obj, "UNDERGOING_REPAIR" )))
		return FALSE;
	if (!d->m_checkRoom)
		return TRUE;
	Coord3D place = at;
	place.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
	for (const AsciiString &name : d->m_replaceWith)
	{
		const ThingTemplate *what = TheThingFactory->findTemplate( name );
		if (what == nullptr || !hasRoom( what, place ))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ReplaceSelfUpgrade::wouldUpgrade( const RA3UpgradeMaskType &keyMask ) const
{
	return RA3UpgradeModule::wouldUpgrade( keyMask ) && mayReplaceAt( *getObject()->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/// (7CF420) no room for a building: nothing at all
void RA3ReplaceSelfUpgrade::upgradeImplementation()
{
	for (const AsciiString &name : getRA3ReplaceSelfUpgradeModuleData()->m_replaceWith)
	{
		const ThingTemplate *what = TheThingFactory->findTemplate( name );
		if (what != nullptr && what->isKindOf( KINDOF_STRUCTURE ) && !hasRoom( what, *getObject()->getPosition() ))
			return;
	}
	replace( FALSE );
}

//-------------------------------------------------------------------------------------------------
void RA3ReplaceSelfUpgrade::replace( Bool skipIllegal )
{
	const RA3ReplaceSelfUpgradeModuleData *d = getRA3ReplaceSelfUpgradeModuleData();
	Object *obj = getObject();
	Player *player = obj->getControllingPlayer();
	if (d->m_replaceWith.empty() || player == nullptr || obj->isEffectivelyDead() || obj->isDestroyed())
		return;
	TheAI->pathfinder()->removeObjectFromPathfindMap( obj );
	// what it was making is given back
	if (RA3ConstructionQueue *queue = RA3ConstructionQueue::of( obj ))
		queue->cancelAll();
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (ProductionUpdateInterface *production = (*m)->getProductionUpdateInterface())
			production->cancelAndRefundAllProduction();
	const Coord3D at = *obj->getPosition();
	const Real angle = obj->getOrientation();
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real health = body != nullptr && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
	const UnsignedInt frames = (UnsignedInt)( d->m_unpackTime * (Real)LOGICFRAMES_PER_SECOND );
	const UnsignedInt until = TheGameLogic->getFrame() + frames;
	for (const AsciiString &name : d->m_replaceWith)
	{
		const ThingTemplate *what = TheThingFactory->findTemplate( name );
		if (what == nullptr)
			continue;
		const Bool structure = what->isKindOf( KINDOF_STRUCTURE );
		if (skipIllegal && structure && !hasRoom( what, at ))
			continue;
		Object *n = TheThingFactory->newObject( what, obj->getTeam(),
			structure ? MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNDER_CONSTRUCTION ) : ObjectStatusMaskType() );
		if (n == nullptr)
			continue;
		RA3ObjectExtension::setPurchasePrice( n, RA3ObjectExtension::purchasePrice( obj ) );
		n->setProducer( obj );
		n->setOrientation( angle );
		n->setPosition( &at );
		if (structure)
		{
			TheTerrainLogic->flattenTerrain( n );
			Coord3D ground = at;
			ground.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
			n->setPosition( &ground );
			TheAI->pathfinder()->addObjectToPathfindMap( n );
			player->onStructureCreated( obj, n );
			// (7BD650, E1: 839AF0 off while it works, then as it was) not one he has built: taken off now, for what its completion adds.
			// GGC_RA3_REPLACE_SCORED_OLD=1: it counts
			if (Sage::isRedAlert3Family() && RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_REPLACE_SCORED_OLD") ))
				player->getScoreKeeper()->removeObjectBuilt( n );
		}
		if (d->m_copyUpgrades && TheRA3UpgradeCenter)
			for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
				if (u != nullptr && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && RA3ObjectExtension::hasUpgrade( obj, u ) &&
				    !isTriggeredBy( u->getUpgradeName().str() ))
					RA3ObjectExtension::giveUpgrade( n, u );
		if (obj->getName().isNotEmpty())
			RA3Scripts::transferObjectName( obj->getName(), n );
		if (RA3Scripts::hasRA3Scripts())
			RA3Scripts::notifyObjectReplaced( obj, n );
		// (7BD650, E2: nothing in it reads a tracker) in Red Alert 3 the new one begins with no experience; Uprising's (0x7F8A10) has the
		// old one's. GGC_RA3_REPLACE_XP_OLD=1: in both
		const Bool keepsExperience = Sage::isUprisingData() || !RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_REPLACE_XP_OLD") );
		if (keepsExperience && RA3ObjectExtension::experienceTracker( n ) && RA3ObjectExtension::experienceTracker( obj ))
			RA3ObjectExtension::experienceTracker( n )->transferExperienceFrom( RA3ObjectExtension::experienceTracker( obj ), FALSE );
		if (structure)
		{
			// (it unpacks for its own UnpackTime; with a NewObjectUnpackTime it does not count as being built)
			if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of( n ))
			{
				unpack->begin( nullptr, 0, RA3StructureUnpackUpdate::RA3_FULLHP_OTHER );
				if (frames > 0)
					unpack->ra3NoteStatusCleared();
			}
			else
				RA3StructureUnpackUpdate::complete( n, nullptr );
		}
		else
			for (BehaviorModule **m = n->getBehaviorModules(); *m; ++m)
				if (CreateModuleInterface *create = (*m)->getCreate())
					create->onBuildComplete();
		if (health != 1.0f)
			if (BodyModuleInterface *b = n->getBodyModule())
				b->internalChangeHealth( b->getMaxHealth() * health - b->getHealth() );
		if (frames > 0)
		{
			// (TEMPORARILY_BUSY is its AI's here: one without an AI has nothing to keep still)
			if (d->m_busyDuringUnpack)
				if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( n ))
					ai->ra3StartFreeze( until );
			RA3WeaponStatuses::setTimedCondition( n, MODELCONDITION_UNPACKING, until );
		}
	}
	TheGameLogic->destroyObject( obj );
}

//-------------------------------------------------------------------------------------------------
void RA3GiveOrRestoreUpgradeSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeToGive", INI::parseAsciiString, nullptr, offsetof( RA3GiveOrRestoreUpgradeSpecialPowerModuleData, m_upgrade ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3GiveOrRestoreUpgradeSpecialPower::RA3GiveOrRestoreUpgradeSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialAbilityUpdate( thing, moduleData ) { }
RA3GiveOrRestoreUpgradeSpecialPower::~RA3GiveOrRestoreUpgradeSpecialPower() { }
void RA3GiveOrRestoreUpgradeSpecialPower::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3GiveOrRestoreUpgradeSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3GiveOrRestoreUpgradeSpecialPower::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
const RA3UpgradeTemplate *RA3GiveOrRestoreUpgradeSpecialPower::upgrade() const
{
	return TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( getRA3GiveOrRestoreUpgradeSpecialPowerModuleData()->m_upgrade ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GiveOrRestoreUpgradeSpecialPower::noRoom( const RA3UpgradeTemplate *what, const Coord3D &at ) const
{
	for (BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m)
		if (const RA3ReplaceSelfUpgrade *replace = dynamic_cast<const RA3ReplaceSelfUpgrade *>( *m ))
			if (replace->isTriggeredBy( what->getUpgradeName().str() ) && !replace->mayReplaceAt( at ))
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (5F139D, 76A8A0) not where what it becomes has no room
Bool RA3GiveOrRestoreUpgradeSpecialPower::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	const RA3UpgradeTemplate *what = upgrade();
	if (specialPowerTemplate == getRA3GiveOrRestoreUpgradeSpecialPowerModuleData()->m_specialPowerTemplate && what != nullptr &&
	    noRoom( what, targetPos != nullptr ? *targetPos : *getObject()->getPosition() ))
		return FALSE;
	return RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( specialPowerTemplate, targetObj, targetPos, way, commandOptions );
}

//-------------------------------------------------------------------------------------------------
/// (6306C8)
void RA3GiveOrRestoreUpgradeSpecialPower::onTriggered( Object *, const Coord3D & )
{
	const RA3UpgradeTemplate *what = upgrade();
	if (what != nullptr && !RA3ObjectExtension::hasUpgrade( getObject(), what ) && !noRoom( what, *getObject()->getPosition() ))
		RA3ObjectExtension::giveUpgrade( getObject(), what );
}
