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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Money.h ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  Money.h
//
// Created:    Steven Johnson, October 2001
//
// Desc:			 @todo
//
//-----------------------------------------------------------------------------

#pragma once

#include "Common/Debug.h"
#include "Common/Snapshot.h"

class AudioEventRTS;

// ----------------------------------------------------------------------------------------------
/**
	How much "money" (Tiberium, Gems, Magic Resource Boxes, whatever) the Player has.
	This is currently a Very Simple Class but is encapsulated
	in anticipation of future expansion.
*/
class Money : public Snapshot
{

public:

	Money() : m_playerIndex(0)
	{
		init();
	}

	void init()
	{
		setStartingCash(0);
	}

	UnsignedInt countMoney() const
	{
		return m_money;
	}

	/// returns the actual amount withdrawn, which may be less than you want. (sorry, can't go into debt...)
	UnsignedInt withdraw(UnsignedInt amountToWithdraw, Bool playSound = TRUE);
	void deposit(UnsignedInt amountToDeposit, Bool playSound = TRUE, Bool trackIncome = TRUE);
	/// OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings SharedMoneyTransactionCategories, 0x8493A0 / 0x841590, E1 + E2)
	void depositRA3Category(UnsignedInt amountToDeposit, Int category, Bool playSound = TRUE, Bool trackIncome = TRUE);

	void setStartingCash(UnsignedInt amount);
	void updateIncomeBucket();
	UnsignedInt getCashPerMinute() const;
	/// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: R50C-4, 8493A0 E1) an amount with a fraction (a miner's step x its rate): the whole
	/// of it with the fraction kept from before; the new fraction kept for the next (floor). Only the refinery's step payment uses it
	UnsignedInt ra3Whole( Real amount );
	/// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 AI_CHEAT_ALLINCOME: R51-57 = R51E-45 / -47, E2) while one lives, deposits are
	/// not multiplied by the player's AI cheat (the original's 841250 leaves out the transaction types 1 STARTING_CASH, 7 CASH_CHEAT, 20
	/// SCRIPTED_MONEY_ACTION; ours: the scenarios' and the scripts' money; and the harvesters' pay, whose rate has the cheat already:
	/// SupplyCenterDockUpdate). The starting cash is put in before the AI's start sets its cheat (still 1 then)
	class RA3NoCheatScope
	{
	public:
		RA3NoCheatScope() { ++s_ra3NoCheat; }
		~RA3NoCheatScope() { --s_ra3NoCheat; }
	};

	void setPlayerIndex(Int ndx) { m_playerIndex = ndx; }

  static void parseMoneyAmount( INI *ini, void *instance, void *store, const void* userData );

  // Does the amount of this == the amount of that (compare everything except m_playerIndex)
  Bool amountEqual( const Money & that ) const
  {
    return m_money == that.m_money;
  }

protected:

	void triggerAudioEvent(const AudioEventRTS& audioEvent);

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	UnsignedInt m_money;	///< amount of money
	Int m_playerIndex;	///< what is my player index?
	UnsignedInt m_incomeBuckets[60];	///< circular buffer of 60 seconds for income tracking
	UnsignedInt m_currentBucket;
	UnsignedInt m_cashPerMinute;
	Real m_ra3Fraction;	///< OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: 8493A0's +16) what ra3Whole kept back (saved, version 3)
	static Int s_ra3NoCheat;	///< (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) RA3NoCheatScope's count
	/// (E259, AI_CHEAT_ALLINCOME) a deposit as the original's 841250 / 8493A0 make it (Money.cpp)
	UnsignedInt ra3CheatScaled( UnsignedInt amount );
};
