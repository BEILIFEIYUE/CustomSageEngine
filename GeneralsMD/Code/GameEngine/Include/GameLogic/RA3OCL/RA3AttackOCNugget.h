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
// RA3AttackOCNugget.h -- Standalone 1:1 AttackNugget for Red Alert 3 &
// Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0x186BD9AC).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/INI.h"
#include "GameLogic/Module/RadiusDecalUpdate.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

namespace Sage { struct BinaryOCLAttackNugget; }

//-------------------------------------------------------------------------------------------------
class RA3AttackOCNugget : public RA3OCNugget
{
public:
	RA3AttackOCNugget();
	virtual ~RA3AttackOCNugget() override = default;

	virtual Int orderKind() const override { return RA3_OCNUGGET_ATTACK; }

	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const override;

	static void parse(INI *ini, void *instance, void *store, const void *userData);
	void bindFromSageBinary(const Sage::BinaryOCLAttackNugget &an);

private:
	RadiusDecalTemplate m_deliveryDecalTemplate;
	Real m_deliveryDecalRadius = 0.0f;
	Int m_numberOfShots = 1;
	WeaponSlotType m_weaponSlot = PRIMARY_WEAPON;
};
