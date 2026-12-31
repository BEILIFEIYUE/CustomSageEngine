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
// RA3FireWeaponOCNugget.cpp -- Standalone 1:1 FireWeaponNugget for Red Alert 3
// & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0xC75049DA).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3OCL/RA3FireWeaponOCNugget.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
Object *RA3FireWeaponOCNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real /*angle*/, UnsignedInt /*lifetimeFrames*/) const
{
	if (!primaryObj || !primary || !secondary)
	{
		DEBUG_CRASH(("RA3FireWeaponOCNugget requires primary and secondary sources"));
		return nullptr;
	}

	if (m_weapon && TheWeaponStore)
		TheWeaponStore->createAndFireTempWeapon(m_weapon, primaryObj, secondary);

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponOCNugget::parse(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	static const FieldParse kFieldParse[] =
	{
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3FireWeaponOCNugget, m_weapon) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	RA3FireWeaponOCNugget *nugget = new RA3FireWeaponOCNugget();
	ini->initFromINI(nugget, kFieldParse);
	static_cast<RA3ObjectCreationList *>(instance)->addNugget(nugget);
}
