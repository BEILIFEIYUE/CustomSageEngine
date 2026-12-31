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
// RA3LocomotorSet.h -- Standalone 1:1 RA3 / Uprising LocomotorSet
// (AssetTypeGameObject.xsd -> LocomotorSet, TypeId=0x6E6BF482, sizeof=164B).
//
// Pairs uncloned RA3LocomotorTemplate references with per-unit Speed and
// GravityMultiplier, completely decoupled from Zero Hour's LocomotorSet.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameCommon.h"
#include "Common/Snapshot.h"
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/Pathfinder/Path.h"

#include <map>
#include <vector>

class RA3Locomotor;
class RA3LocomotorTemplate;
enum LocomotorSetType CPP_11(: Int);

//-------------------------------------------------------------------------------------------------
struct RA3LocomotorSetTemplateEntry
{
	const RA3LocomotorTemplate *m_template = nullptr;
	Real m_speed = 30.0f;       ///< Authored GameObject.LocomotorSet.Speed (units/sec)
	Real m_gravityMult = 1.0f;  ///< Authored GameObject.Behaviors.Physics.GravityMultiplier
};

typedef std::vector<RA3LocomotorSetTemplateEntry> RA3LocomotorSetTemplateVector;
typedef std::map<LocomotorSetType, RA3LocomotorSetTemplateVector, std::less<LocomotorSetType> > RA3LocomotorSetTemplateMap;
typedef std::vector<RA3Locomotor *> RA3LocomotorVector;

//-------------------------------------------------------------------------------------------------
class RA3LocomotorSet : public Snapshot
{
private:
	RA3LocomotorVector m_locomotors;
	LocomotorSurfaceTypeMask m_validLocomotorSurfaces = NO_SURFACES;
	UnsignedInt m_validRA3Surfaces = 0;
	Bool m_downhillOnly = FALSE;

	RA3LocomotorSet( const RA3LocomotorSet &that );
	RA3LocomotorSet &operator=( const RA3LocomotorSet &that );

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:
	RA3LocomotorSet();
	virtual ~RA3LocomotorSet();

	void clear();

	void addLocomotor( const RA3LocomotorTemplate *lt, Real setSpeed, Real gravityMult = 1.0f );

	RA3Locomotor *findLocomotor( LocomotorSurfaceTypeMask t );
	const RA3Locomotor *findLocomotor( LocomotorSurfaceTypeMask t ) const;

	void xferSelfAndCurLocoPtr( Xfer *xfer, RA3Locomotor **loco );

	LocomotorSurfaceTypeMask getValidSurfaces() const { return m_validLocomotorSurfaces; }
	UnsignedInt getValidRA3Surfaces() const { return m_validRA3Surfaces; }
	Bool scalesWalls() const;	///< (78DB10: +25) one of them has ScalesWalls
	Int getLocomotorCount() const { return (Int)m_locomotors.size(); }
	RA3Locomotor *getLocomotorAt( Int i ) const { return (i >= 0 && i < (Int)m_locomotors.size()) ? m_locomotors[i] : nullptr; }
	Bool isDownhillOnly() const { return m_downhillOnly; }
	operator PathfindLocoProps() const { return PathfindLocoProps( m_validLocomotorSurfaces, m_downhillOnly ); }
};
