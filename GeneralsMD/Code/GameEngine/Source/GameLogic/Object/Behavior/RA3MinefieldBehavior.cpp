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

// RA3MinefieldBehavior.cpp -- mines (RA3MinefieldBehavior.h)

#include "PreRTS.h"

#include <algorithm>
#include <cmath>

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3MinefieldBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

namespace
{
// (the data's ObjectFilterRelationshipBitMask; SAME_PLAYER is read by neither game: 7A19B0, 65B482)
enum { BY_ALLIES, BY_ENEMIES, BY_NEUTRAL, BY_SAME_PLAYER };
const char *const DetonatedByNames[] = { "ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER", nullptr };

const Real LEAST_HEALTH = 0.1f;	// (7A1730; A34424)
}

//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "DetonationWeapon", INI::parseWeaponTemplate, nullptr, offsetof( RA3MinefieldBehaviorModuleData, m_detonationWeapon ) },
		{ "DetonatedBy", INI::parseBitString32, DetonatedByNames, offsetof( RA3MinefieldBehaviorModuleData, m_detonatedBy ) },
		{ "DetonationFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3MinefieldBehaviorModuleData, m_detonationFX ) },
		{ "NumVirtualMines", INI::parseUnsignedInt, nullptr, offsetof( RA3MinefieldBehaviorModuleData, m_numVirtualMines ) },
		{ "RepeatDetonateMoveThresh", INI::parseReal, nullptr, offsetof( RA3MinefieldBehaviorModuleData, m_repeatDetonateMoveThresh ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
/** (761E60) */
//-------------------------------------------------------------------------------------------------
RA3MinefieldBehavior::RA3MinefieldBehavior( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_minesLeft( getRA3MinefieldBehaviorModuleData()->m_numVirtualMines ), m_ignoreDamage( FALSE )
{
	for (Immune &i : m_immunes)
	{
		i.id = INVALID_ID;
		i.collideTime = 0;
	}
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_ATTACK_FROM_AI ) );
}

//-------------------------------------------------------------------------------------------------
RA3MinefieldBehavior::~RA3MinefieldBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/** (6D4820; 5C0558) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MinefieldBehavior::calcSleepTime() const
{
	for (const Immune &i : m_immunes)
		if (i.id != INVALID_ID)
			return UPDATE_SLEEP_NONE;
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/** (72CC90; 5F77AA) those that are gone, or have not touched it for two frames, are immune no more */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MinefieldBehavior::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Immune &i : m_immunes)
		if (i.id != INVALID_ID && ( TheGameLogic->findObjectByID( i.id ) == nullptr || now > i.collideTime + 2 ))
		{
			i.id = INVALID_ID;
			i.collideTime = 0;
		}
	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
/** (7A19B0; 65B482) */
//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::onCollide( Object *other, const Coord3D *, const Coord3D * )
{
	if (other == nullptr || other->isEffectivelyDead() || m_minesLeft == 0)
		return;
	const RA3MinefieldBehaviorModuleData *d = getRA3MinefieldBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const ObjectID id = other->getID();
	for (Immune &i : m_immunes)
		if (i.id == id)
		{
			i.collideTime = now;
			return;
		}
	const Relationship r = getObject()->getRelationship( other );
	const UnsignedInt by = r == ALLIES ? BY_ALLIES : r == NEUTRAL ? BY_NEUTRAL : BY_ENEMIES;
	if (( d->m_detonatedBy & ( 1u << by ) ) == 0)
		return;
	AIUpdateInterface *ai = other->getAI();
	if (ai != nullptr && ai->isClearingMines() && ai->getGoalObject() != nullptr)
	{
		for (Immune &i : m_immunes)
			if (i.id == INVALID_ID)
			{
				i.id = id;
				i.collideTime = now;
				setWakeFrame( getObject(), calcSleepTime() );
				return;
			}
		return;
	}
	const Coord3D &pos = *other->getPosition();
	Detonator *known = nullptr;
	for (Detonator &one : m_detonators)
		if (one.id == id)
		{
			known = &one;
			break;
		}
	if (known != nullptr)
	{
		const Real dx = pos.x - known->where.x, dy = pos.y - known->where.y, dz = pos.z - known->where.z;
		if (d->m_repeatDetonateMoveThresh * d->m_repeatDetonateMoveThresh >= dx * dx + dy * dy + dz * dz)
			return;
		known->where = pos;
	}
	else
	{
		Detonator one;
		one.id = id;
		one.where = pos;
		m_detonators.push_back( one );
	}
	const Coord3D where = pos;
	detonateOnce( where );
}

//-------------------------------------------------------------------------------------------------
/** (7A1730; 65B302) */
//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::detonateOnce( const Coord3D &where )
{
	const RA3MinefieldBehaviorModuleData *d = getRA3MinefieldBehaviorModuleData();
	Object *me = getObject();
	if (d->m_detonationWeapon != nullptr)
	{
		TheWeaponStore->createAndFireTempWeapon( d->m_detonationWeapon, me, &where );
		if (d->m_detonationFX != nullptr)
			SageFXList::doFXPos( d->m_detonationFX, &where );
	}
	if (m_minesLeft > 0)
		--m_minesLeft;
	if (m_minesLeft == 0)
		TheGameLogic->destroyObject( me );
	else
	{
		const BodyModuleInterface *body = me->getBodyModule();
		const Real part = (Real)m_minesLeft / (Real)d->m_numVirtualMines;
		const Real amount = body->getHealth() - std::max( body->getMaxHealth() * part, LEAST_HEALTH );
		if (amount > 0.0f)
		{
			m_ignoreDamage = TRUE;
			DamageInfo info;
			info.in.m_damageType = DAMAGE_UNRESISTABLE;
			info.in.m_deathType = DEATH_NONE;
			info.in.m_sourceID = me->getID();
			info.in.m_amount = amount;
			me->attemptDamage( &info );
			m_ignoreDamage = FALSE;
		}
	}
	showMinesLeft();
}

//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::showMinesLeft()
{
	if (m_minesLeft == 0)
		getObject()->setModelConditionState( MODELCONDITION_RUBBLE );
	else
		getObject()->clearModelConditionState( MODELCONDITION_RUBBLE );
}

//-------------------------------------------------------------------------------------------------
/** (7A1C20; 65B669) as many go off, where it is, as its health is short of */
//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::onDamage( DamageInfo *damageInfo )
{
	if (m_ignoreDamage)
		return;
	const UnsignedInt all = getRA3MinefieldBehaviorModuleData()->m_numVirtualMines;
	const BodyModuleInterface *body = getObject()->getBodyModule();
	for (;;)
	{
		const Real left = body->getHealth() * (Real)all / body->getMaxHealth();
		const Int whole = damageInfo->in.m_damageType == DAMAGE_HEALING ? (Int)left : (Int)ceil( left );
		const UnsignedInt expected = std::min<UnsignedInt>( whole > 0 ? (UnsignedInt)whole : 0u, all );
		if (m_minesLeft < expected)
			m_minesLeft = expected;
		if (m_minesLeft <= expected)
			break;
		const Coord3D where = *getObject()->getPosition();
		detonateOnce( where );
	}
	showMinesLeft();
}

//-------------------------------------------------------------------------------------------------
/** (6D4860; 5C057A) */
//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::onDie( const DamageInfo * )
{
	TheGameLogic->destroyObject( getObject() );
}

//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (761FE0; 62B2FE: who set it off is not saved) */
//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_minesLeft );
	xfer->xferBool( &m_ignoreDamage );
	for (Immune &i : m_immunes)
	{
		xfer->xferObjectID( &i.id );
		xfer->xferUnsignedInt( &i.collideTime );
	}
	if (xfer->getXferMode() == XFER_LOAD)
		m_detonators.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3MinefieldBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
