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
// RA3AttackOCNugget.cpp -- Standalone 1:1 AttackNugget for Red Alert 3 &
// Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0x186BD9AC).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#define DEFINE_WEAPONSLOTTYPE_NAMES

#include "Common/NameKeyGenerator.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageObjectImport.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3OCL/RA3AttackOCNugget.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
RA3AttackOCNugget::RA3AttackOCNugget() = default;

//-------------------------------------------------------------------------------------------------
Object *RA3AttackOCNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real /*angle*/, UnsignedInt /*lifetimeFrames*/) const
{
	if (!primaryObj || !primary || !secondary)
	{
		DEBUG_CRASH(("RA3AttackOCNugget requires primary and secondary sources"));
		return nullptr;
	}

	Object *primaryObject = const_cast<Object *>(primaryObj);
	if (AIUpdateInterface *ai = primaryObject->getAIUpdateInterface())
	{
		if (RA3WeaponSet::ra3HasLocks())		// (727D50, E1: the order alone, to the place with its number of shots; WeaponSlot is not read)
			primaryObject->setWeaponLock(m_weaponSlot, LOCKED_TEMPORARILY);
		{
			const RA3Orders::AsCommand asCommand;	// (727D50 -> 787500)
			ai->aiAttackPosition(secondary, m_numberOfShots, CMD_FROM_AI);
		}
	}

	static const NameKeyType key_RadiusDecalUpdate = NAMEKEY("RadiusDecalUpdate");
	if (!RA3WeaponSet::ra3HasLocks())	// (727D50: nothing but the order)
		return nullptr;
	if (RadiusDecalUpdate *rd = static_cast<RadiusDecalUpdate *>(primaryObject->findUpdateModule(key_RadiusDecalUpdate)))
	{
		rd->createRadiusDecal(m_deliveryDecalTemplate, m_deliveryDecalRadius, *secondary);
		rd->killWhenNoLongerAttacking(true);
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3AttackOCNugget::parse(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	static const FieldParse kFieldParse[] =
	{
		{ "NumberOfShots",       INI::parseInt,                                 nullptr, offsetof(RA3AttackOCNugget, m_numberOfShots) },
		{ "WeaponSlot",          INI::parseLookupList,                          TheRA3WeaponSlotTypeNamesLookupList, offsetof(RA3AttackOCNugget, m_weaponSlot) },
		{ "DeliveryDecal",       RadiusDecalTemplate::parseRadiusDecalTemplate, nullptr, offsetof(RA3AttackOCNugget, m_deliveryDecalTemplate) },
		{ "DeliveryDecalRadius", INI::parseReal,                                nullptr, offsetof(RA3AttackOCNugget, m_deliveryDecalRadius) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	RA3AttackOCNugget *nugget = new RA3AttackOCNugget();
	ini->initFromINI(nugget, kFieldParse);
	static_cast<RA3ObjectCreationList *>(instance)->addNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
void RA3AttackOCNugget::bindFromSageBinary(const Sage::BinaryOCLAttackNugget &an)
{
	m_numberOfShots = an.numberOfShots;
	if (an.weaponSlot >= 0 && an.weaponSlot < 9)
		m_weaponSlot = (WeaponSlotType)an.weaponSlot;
	if (an.deliveryDecalRadius > 0.0f)
		m_deliveryDecalRadius = SageBinaryBinder::iniQuantizeNum(an.deliveryDecalRadius);
}
