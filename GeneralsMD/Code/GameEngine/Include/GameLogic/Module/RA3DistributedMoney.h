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
// RA3DistributedMoney.h -- Red Alert 3 1.12 DistributedMoneyBehavior
// (0xC2EE20 vtable, 0x7DFC80 create, 0x6E22B0 onBuildComplete, 0x6D4460 onCapture,
// 0x6E2240 onDie, 0x84CB90 registerStorage, 0x8496B0 unregisterStorage,
// 0x849220 withdraw, 0x8493A0 deposit, 0x844280 redistribute;
// CC3 1.9 0x66E36F, 0x5CEEC5, 0x5BFE41, 0x5CEE76, 0x5CEF0A, 0x4A4474,
// 0x4A1F98, 0x4A1D3C, 0x49DEB3).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DieModule.h"

class Player;

//-------------------------------------------------------------------------------------------------
class RA3DistributedMoneyModuleData : public BehaviorModuleData
{
public:
	UnsignedInt m_capacity = 0;
	Real m_spill = 0.0f;
	DeathType m_redistributeOn = DEATH_SUICIDED;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DistributedMoney : public BehaviorModule,
                            public CreateModuleInterface,
                            public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3DistributedMoney, "RA3DistributedMoney")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3DistributedMoney, RA3DistributedMoneyModuleData)

public:
	RA3DistributedMoney(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask()
	{
		return BehaviorModule::getInterfaceMask() | (MODULEINTERFACE_CREATE) | (MODULEINTERFACE_DIE);
	}
	virtual CreateModuleInterface *getCreate() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }

	static RA3DistributedMoney *of(const Object *obj);
	static Bool retailDistributedOn();

	static UnsignedInt store(Object *refinery, UnsignedInt value);
	static UnsignedInt stealFrom(Object *storage, UnsignedInt amount);
	static void totals(Player *player, UnsignedInt *stored, UnsignedInt *capacity);

	/// Hooks from Money::withdraw (0x849220: spend distributed money first) and Money::setStartingCash
	static void onPlayerWithdraw(Int playerIndex, UnsignedInt amount);
	static void onSetStartingCash(Int playerIndex, UnsignedInt amount);
	static void reset();
	static void xferAll(Xfer *xfer);

	UnsignedInt getStored() const;
	UnsignedInt getSpill() const;

	// CreateModuleInterface
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	// BehaviorModule
	virtual void onCapture(Player *oldOwner, Player *newOwner) override;
	virtual void onDelete() override;

	// DieModuleInterface
	virtual void onDie(const DamageInfo *damageInfo) override;

private:
	Bool keepsOld() const;
	void syncContainTiberiumStatusOld();
	static void clampToMoneyOld(Player *player);
	void ensureRegistered();

	UnsignedInt m_storedOld;
	UnsignedInt m_spill;
	Bool m_gone;
	Bool m_registered;
	Bool m_needToRunOnBuildComplete;
};
