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

// CC3SupplyCenterDockUpdate.cpp -- Command & Conquer 3: a refinery's dock

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3SupplyCenterDockUpdate.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Object.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void CC3SupplyCenterDockUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SupplyCenterDockUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MinDockTime", INI::parseReal, nullptr, offsetof(CC3SupplyCenterDockUpdateModuleData, m_minDockTime) },
		{ "ObjectsInLineWeight", INI::parseReal, nullptr, offsetof(CC3SupplyCenterDockUpdateModuleData, m_objectsInLineWeight) },
		{ "ValueMultiplier", INI::parseReal, nullptr, offsetof(CC3SupplyCenterDockUpdateModuleData, m_valueMultiplier) },
		{ "DistributedDeposit", INI::parseBool, nullptr, offsetof(CC3SupplyCenterDockUpdateModuleData, m_distributedDeposit) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
ModuleData *CC3SupplyCenterDockUpdate::friend_newModuleData( INI *ini )
{
	CC3SupplyCenterDockUpdateModuleData *data = MSGNEW( "CC3SupplyCenterDockUpdateModuleData" ) CC3SupplyCenterDockUpdateModuleData;
	if (ini)
		ini->initFromINIMultiProc( data, CC3SupplyCenterDockUpdateModuleData::buildFieldParse );
	return data;
}

//-------------------------------------------------------------------------------------------------
CC3SupplyCenterDockUpdate::CC3SupplyCenterDockUpdate( Thing *thing, const ModuleData *moduleData )
	: SupplyCenterDockUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3SupplyCenterDockUpdate::~CC3SupplyCenterDockUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3SupplyCenterDockUpdate *CC3SupplyCenterDockUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("SupplyCenterDockUpdate");
	return obj ? dynamic_cast<CC3SupplyCenterDockUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Real CC3SupplyCenterDockUpdate::getLineCost() const
{
	Int count = m_activeDocker != INVALID_ID ? 1 : 0;
	for (const ObjectID id : m_approachPositionOwners)
		if (id != INVALID_ID)
			++count;
	return (Real)LOGICFRAMES_PER_SECOND * data()->m_objectsInLineWeight * (Real)count;
}

//-------------------------------------------------------------------------------------------------
Bool CC3SupplyCenterDockUpdate::hasRoomFor( UnsignedInt money ) const
{
	UnsignedInt stored = 0, capacity = 0;
	CC3DistributedMoney::totals(getObject()->getControllingPlayer(), &stored, &capacity);
	return ( capacity > stored ? capacity - stored : 0 ) >= money;
}

//-------------------------------------------------------------------------------------------------
/** Each time: a full load's boxes over the frames of MinDockTime. Whole boxes come off; what they are worth beyond this
	* time's part stays pending on the harvester. FALSE: all is unloaded */
//-------------------------------------------------------------------------------------------------
Bool CC3SupplyCenterDockUpdate::action( Object *docker, Object * )
{
	CC3SupplyTruckAIUpdate *truck = CC3SupplyTruckAIUpdate::of(docker);
	Player *player = getObject()->getControllingPlayer();
	if (truck == nullptr || player == nullptr)
		return FALSE;
	const UnsignedInt frames = (UnsignedInt)( data()->m_minDockTime * LOGICFRAMES_PER_SECOND );
	const double part = frames > 0 ? (double)truck->getMaxBoxes() / (double)frames : (double)truck->getMaxBoxes();
	UnsignedInt pending = truck->getUnloadMoney(), perBox = truck->getUnloadPerBox();
	double boxes = pending > 0 && perBox > 0 ? (double)pending / (double)perBox : 0.0;
	if (part > boxes)
	{
		if (truck->getNumberBoxes() > 0)
		{
			UnsignedInt worth = 0;
			while (part > boxes && truck->getNumberBoxes() > 0)
			{
				worth += truck->takeBox();
				boxes += 1.0;
			}
			pending += (UnsignedInt)( (Real)worth * data()->m_valueMultiplier );
			perBox = (UnsignedInt)( (double)pending / boxes );
		}
		else if (pending == 0)
		{
			truck->setUnload(0, 0);
			return FALSE;
		}
	}
	truck->setUnload(pending, perBox);
	if (boxes <= 0.0)
		return TRUE;
	UnsignedInt money = std::min(pending, (UnsignedInt)( (double)perBox * part ));
	money = std::max<UnsignedInt>(money, 1);
	if (data()->m_distributedDeposit)
	{
		if (!hasRoomFor(money))
			return TRUE;
		CC3DistributedMoney::store(getObject(), money);
	}
	player->getMoney()->deposit(money);
	player->getScoreKeeper()->addMoneyEarned((Int)money);
	truck->setUnload(pending > money ? pending - money : 0, perBox);
	return TRUE;
}
