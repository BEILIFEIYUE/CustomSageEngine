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

// ---------------------------------------------------------------------------
// RA3LocomotorSet.cpp -- Standalone 1:1 RA3 / Uprising LocomotorSet.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3LocomotorSet.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "Common/Xfer.h"

//-------------------------------------------------------------------------------------------------
RA3LocomotorSet::RA3LocomotorSet()
{
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorSet::RA3LocomotorSet( const RA3LocomotorSet & )
{
	DEBUG_CRASH(( "RA3LocomotorSet copy unimplemented" ));
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorSet &RA3LocomotorSet::operator=( const RA3LocomotorSet &that )
{
	if (this != &that)
		DEBUG_CRASH(( "RA3LocomotorSet assign unimplemented" ));
	return *this;
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorSet::~RA3LocomotorSet()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSet::crc( Xfer * /*xfer*/ )
{
	// Empty, matching retail LocomotorSet::crc so Object::crc remains unchanged.
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSet::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UnsignedShort count = (UnsignedShort)m_locomotors.size();
	xfer->xferUnsignedShort( &count );

	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (size_t i = 0; i < m_locomotors.size(); ++i)
		{
			RA3Locomotor *loco = m_locomotors[i];
			AsciiString name = loco->getTemplateName();
			Real setSpeed = loco->getSetSpeed();
			Real gravityMult = loco->getGravityMult();
			xfer->xferAsciiString( &name );
			xfer->xferReal( &setSpeed );
			xfer->xferReal( &gravityMult );
			xfer->xferSnapshot( loco );
		}
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		if (!m_locomotors.empty())
		{
			DEBUG_CRASH(( "RA3LocomotorSet::xfer - vector is not empty, but should be" ));
			throw XFER_LIST_NOT_EMPTY;
		}
		for (UnsignedShort i = 0; i < count; ++i)
		{
			AsciiString name;
			Real setSpeed = 30.0f;
			Real gravityMult = 1.0f;
			xfer->xferAsciiString( &name );
			xfer->xferReal( &setSpeed );
			xfer->xferReal( &gravityMult );

			const RA3LocomotorTemplate *lt = TheRA3LocomotorTemplateStore
				? TheRA3LocomotorTemplateStore->findLocomotorTemplate( NAMEKEY( name ) )
				: nullptr;
			if (lt == nullptr)
			{
				DEBUG_CRASH(( "RA3LocomotorSet::xfer - template %s not found", name.str() ));
				throw XFER_UNKNOWN_STRING;
			}
			RA3Locomotor *loco = TheRA3LocomotorTemplateStore->newLocomotor( lt, setSpeed, gravityMult );
			xfer->xferSnapshot( loco );
			m_locomotors.push_back( loco );
		}
	}

	xfer->xferInt( &m_validLocomotorSurfaces );
	xfer->xferUnsignedInt( &m_validRA3Surfaces );
	xfer->xferBool( &m_downhillOnly );
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSet::loadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSet::xferSelfAndCurLocoPtr( Xfer *xfer, RA3Locomotor **loco )
{
	xfer->xferSnapshot( this );

	if (xfer->getXferMode() == XFER_SAVE)
	{
		Short idx = -1;
		if (*loco != nullptr)
		{
			for (size_t i = 0; i < m_locomotors.size(); ++i)
			{
				if (m_locomotors[i] == *loco)
				{
					idx = (Short)i;
					break;
				}
			}
		}
		xfer->xferShort( &idx );
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		Short idx = -1;
		xfer->xferShort( &idx );
		if (idx < 0)
		{
			*loco = nullptr;
		}
		else if ((size_t)idx < m_locomotors.size())
		{
			*loco = m_locomotors[(size_t)idx];
		}
		else
		{
			DEBUG_CRASH(( "RA3LocomotorSet::xferSelfAndCurLocoPtr - index %d out of range", (int)idx ));
			throw XFER_UNKNOWN_STRING;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// 778BC0 (E1): the locomotors deleted, their list emptied, the surfaces (+20) none, +24 (downhill alone) off; +25 (it scales walls) is asked
/// of the locomotors here (scalesWalls)
void RA3LocomotorSet::clear()
{
	for (RA3Locomotor *loco : m_locomotors)
		deleteInstance( loco );
	m_locomotors.clear();
	m_validLocomotorSurfaces = NO_SURFACES;
	m_validRA3Surfaces = 0;
	m_downhillOnly = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 78DB10 (E1): a new one of that template and speed (715100) at the end; its surfaces (template +8) with the set's; one that only goes downhill
/// (+374) makes the set so
void RA3LocomotorSet::addLocomotor( const RA3LocomotorTemplate *lt, Real setSpeed, Real gravityMult )
{
	RA3Locomotor *made = lt != nullptr && TheRA3LocomotorTemplateStore != nullptr
		? TheRA3LocomotorTemplateStore->newLocomotor( lt, setSpeed, gravityMult ) : nullptr;
	if (made == nullptr)
		return;
	m_locomotors.push_back( made );
	m_validLocomotorSurfaces |= made->getLegalSurfaces();
	m_validRA3Surfaces |= made->getRA3Surfaces();
	m_downhillOnly = m_downhillOnly || made->getIsDownhillOnly();
}

//-------------------------------------------------------------------------------------------------
/// (set +25, 78DB10: a locomotor with template +387) one of them scales walls
Bool RA3LocomotorSet::scalesWalls() const
{
	for (const RA3Locomotor *loco : m_locomotors)
		if (loco->getLocomotorTemplate()->getRA3ScalesWalls())
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (6FB240, E1, for 73ABC0) the first that goes on one of these surfaces
const RA3Locomotor *RA3LocomotorSet::findLocomotor( LocomotorSurfaceTypeMask t ) const
{
	for (const RA3Locomotor *loco : m_locomotors)
		if ((loco->getLegalSurfaces() & t) != 0)
			return loco;
	return nullptr;
}

RA3Locomotor *RA3LocomotorSet::findLocomotor( LocomotorSurfaceTypeMask t )
{
	return const_cast<RA3Locomotor *>( static_cast<const RA3LocomotorSet *>( this )->findLocomotor( t ) );
}
