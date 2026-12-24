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

// FILE: Money.cpp /////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: Money.cpp
//
// Created:   Steven Johnson, October 2001
//
// Desc:      @todo
//
//-----------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Money.h"

#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/AIPathfind.h"	// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: Pathfinder::ra3Rules4Game, the save's version)
#include "Common/GlobalData.h"	// (E234: m_ra3Only, the save's version read back)
#include "Common/LogicSwitch.h"	// (rules 4, E259 12-14, AI_CHEAT_ALLINCOME: GGC_LOGIC_ENV)
#include "Common/RA3GlobalSettings1C.h"	// OpenCNC (rules 4, Phase 1C: ResourceSettings SharedMoneyTransactionCategories, 0x841590)

#include <cmath>
#include <vector>

// ------------------------------------------------------------------------------------------------
UnsignedInt Money::withdraw(UnsignedInt amountToWithdraw, Bool playSound)
{
#if defined(RTS_DEBUG)
	Player* player = ThePlayerList->getNthPlayer(m_playerIndex);
	if (player != nullptr && player->buildsForFree())
		return 0;
#endif

	if (amountToWithdraw > m_money)
		amountToWithdraw = m_money;

	if (amountToWithdraw == 0)
		return amountToWithdraw;

	if (playSound)
	{
		triggerAudioEvent(TheAudio->getMiscAudio()->m_moneyWithdrawSound);
	}

	m_money -= amountToWithdraw;

	return amountToWithdraw;
}

// ------------------------------------------------------------------------------------------------
void Money::deposit(UnsignedInt amountToDeposit, Bool playSound, Bool trackIncome)
{
	amountToDeposit = ra3CheatScaled(amountToDeposit);	// OpenCNC (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) the AI's cheat on every income
	if (TheGlobalData->m_ra3Only)
		amountToDeposit = RA3Scripts::incomeUnderCap(m_playerIndex, m_money, amountToDeposit);
	if (amountToDeposit == 0)
		return;

	if (playSound)
	{
		triggerAudioEvent(TheAudio->getMiscAudio()->m_moneyDepositSound);
	}

	if (trackIncome)
	{
		m_incomeBuckets[m_currentBucket] += amountToDeposit;
		m_cashPerMinute += amountToDeposit;
	}

	m_money += amountToDeposit;

	if( amountToDeposit > 0 )
	{
		Player *player = ThePlayerList->getNthPlayer( m_playerIndex );
		if( player )
		{
			player->getAcademyStats()->recordIncome();
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ResourceSettings SharedMoneyTransactionCategories, 0x8493A0 / 0x841590, E1 + E2)
	* When ResourceSettings sharing is active on the receiving player and `category` is in SharedMoneyTransactionCategories
	* (HARVESTER = 2, AUTO_DEPOSIT = 4), collects allied players who also have ShareResources enabled. For N > 0 sharing allies:
	*   allyShare = floor(amount / (N + 1)), ownShare = fmod(amount, N + 1) + allyShare. */
// ------------------------------------------------------------------------------------------------
void Money::depositRA3Category(UnsignedInt amountToDeposit, Int category, Bool playSound, Bool trackIncome)
{
	if (!RA3GlobalSettings1C::globalSettings1COn() || !ThePlayerList)
	{
		deposit(amountToDeposit, playSound, trackIncome);
		return;
	}
	amountToDeposit = ra3CheatScaled(amountToDeposit);
	if (amountToDeposit == 0)
		return;
	const RA3NoCheatScope noCheat;
	Player *self = ThePlayerList->getNthPlayer(m_playerIndex);
	if (self && self->isRA3ShareResources() && RA3GlobalSettings1C::isSharedMoneyCategory(category))
	{
		std::vector<Player *> allies;
		const Int count = ThePlayerList->getPlayerCount();
		for (Int i = 0; i < count; ++i)
		{
			Player *other = ThePlayerList->getNthPlayer(i);
			if (!other || other == self || !other->isRA3ShareResources() || !other->getMoney())
				continue;
			if (self->getRelationship(other->getDefaultTeam()) == ALLIES)
				allies.push_back(other);
		}
		if (!allies.empty())
		{
			const double denom = (double)(allies.size() + 1u);
			const double allyShareF = std::floor((double)amountToDeposit / denom);
			const UnsignedInt ownAmount = (UnsignedInt)(std::fmod((double)amountToDeposit, denom) + allyShareF);
			const UnsignedInt allyAmount = (UnsignedInt)allyShareF;
			if (ownAmount > 0)
				deposit(ownAmount, playSound, trackIncome);
			if (allyAmount > 0)
			{
				for (Player *ally : allies)
					ally->getMoney()->deposit(allyAmount, playSound, trackIncome);
			}
			return;
		}
	}
	deposit(amountToDeposit, playSound, trackIncome);
}

// ------------------------------------------------------------------------------------------------
void Money::setStartingCash(UnsignedInt amount)
{
	m_money = amount;
	std::fill(m_incomeBuckets, m_incomeBuckets + ARRAY_SIZE(m_incomeBuckets), 0u);
	m_currentBucket = 0u;
	m_cashPerMinute = 0u;
	m_ra3Fraction = 0.0f;	// (rules 4, E234 12-12, P1 REFINE_STEP)
}

// ------------------------------------------------------------------------------------------------
void Money::updateIncomeBucket()
{
	UnsignedInt frame = TheGameLogic->getFrame();
	UnsignedInt nextBucket = (frame / LOGICFRAMES_PER_SECOND) % ARRAY_SIZE(m_incomeBuckets);
	if (nextBucket != m_currentBucket)
	{
		m_cashPerMinute -= m_incomeBuckets[nextBucket];
		m_currentBucket = nextBucket;
		m_incomeBuckets[m_currentBucket] = 0u;
	}
}

// ------------------------------------------------------------------------------------------------
UnsignedInt Money::getCashPerMinute() const
{
	return m_cashPerMinute;
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E234 12-12, the third cycle's P1 REFINE_STEP: R50C-4, 8493A0 E1: the amount x its type's rate plus the money's
	* +16, floor paid, the rest kept as +16) the whole of an amount with the fraction kept from before; the new fraction kept. Only the
	* refinery's step payment (SupplyCenterDockUpdate::ra3PayStep) calls it: with the rate 1 the fraction stays 0 */
// ------------------------------------------------------------------------------------------------
UnsignedInt Money::ra3Whole( Real amount )
{
	const Real v = amount + m_ra3Fraction;
	if( v <= 0.0f )
	{
		m_ra3Fraction = v < 0.0f ? 0.0f : v;
		return 0;
	}
	const Real whole = floorf( v );
	m_ra3Fraction = v - whole;
	return (UnsignedInt)whole;
}

Int Money::s_ra3NoCheat = 0;	// (rules 4, E259 12-14, AI_CHEAT_ALLINCOME)

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 AI_CHEAT_ALLINCOME: R51-57 = R51E-44 / -45 / -47, 841250-84131E, E2: `cmp edi,2`
	* adds the protocols for the harvesters; [player+0x90]+0x8B0 (the skirmish AI's difficulty table, 886010) and the type not 1 / 0x14 /
	* 7 -> mulss) a Red Alert 3 game of rules 4 with GGC_RA3_AI_CHEAT_ALLINCOME_OLD unset: a deposit to a player's own money (not under a
	* RA3NoCheatScope) is that x the player's AI cheat (Player::getRA3IncomeMultiplier: its personality's ResourceMultiplierCheat; 1 for a
	* human or a passive player: no change), with the fraction kept from before (ra3Whole: 8493A0's +16). The original multiplies selling
	* (5), bounties (6), cancelled builds (9), unpack refunds (15), crates and the rest; ours did the harvesters' only. STAND-IN: ours have no
	* transaction types: the types kept out are the calls RA3NoCheatScope names. =1: as before. GGC_RA3_AI_CHEAT_LOG=1: [aicheat] (prints only) */
// ------------------------------------------------------------------------------------------------
UnsignedInt Money::ra3CheatScaled( UnsignedInt amount )
{
	if( amount == 0 || s_ra3NoCheat > 0 || TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return amount;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_AI_CHEAT_ALLINCOME_OLD" );
	if( old != nullptr && old[0] == '1' )
		return amount;
	Player *player = ThePlayerList != nullptr ? ThePlayerList->getNthPlayer( m_playerIndex ) : nullptr;
	if( player == nullptr || player->getMoney() != this )
		return amount;
	const Real cheat = player->getRA3IncomeMultiplier();
	if( cheat == 1.0f )
		return amount;
	const UnsignedInt scaled = ra3Whole( (Real)amount * cheat );
	static const Bool log = getenv( "GGC_RA3_AI_CHEAT_LOG" ) != nullptr && getenv( "GGC_RA3_AI_CHEAT_LOG" )[0] == '1';
	if( log )
		fprintf( stderr, "[aicheat] f%u player %d deposit %u x %.3f -> %u\n", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u,
			(int)m_playerIndex, amount, cheat, scaled );
	return scaled;
}

void Money::triggerAudioEvent(const AudioEventRTS& audioEvent)
{
	Real volume = TheAudio->getAudioSettings()->m_preferredMoneyTransactionVolume;
	volume *= audioEvent.getVolume();
	if (volume <= 0.0f)
		return;

	//@todo: Do we do this frequently enough that it is a performance hit?
	AudioEventRTS event = audioEvent;
	event.setPlayerIndex(m_playerIndex);
	event.setVolume(volume);
	TheAudio->addAudioEvent(&event);
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Money::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Serialize income tracking
	* 3: OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP) the fraction ra3Whole kept
	*/
// ------------------------------------------------------------------------------------------------
void Money::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	const XferVersion baseVersion = 1;
#else
	const XferVersion baseVersion = 2;
#endif
	// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP; the coordinator 12-12 (1)) 3 (2's income buckets, then the fraction) written only in a Red
	// Alert 3 game of rules 4, whatever RETAIL_COMPATIBLE_XFER_SAVE says (as E222's GameLogic 12); else the base (Generals' and rules 2 / 3
	// saves byte for byte as before); a Red Alert 3 game reads 1 .. 3 back
	const XferVersion currentVersion = (XferVersion)( xfer->getXferMode() == XFER_SAVE ? ( Pathfinder::ra3Rules4Game() ? 3 : baseVersion ) :
		( xfer->getXferMode() == XFER_LOAD && TheGlobalData->m_ra3Only ? 3 : baseVersion ) );
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// money value
	xfer->xferUnsignedInt( &m_money );

	if (version <= 1)
	{
		setStartingCash(m_money);
	}
	else
	{
		xfer->xferUser(m_incomeBuckets, sizeof(m_incomeBuckets));
		xfer->xferUnsignedInt(&m_currentBucket);

		m_cashPerMinute = std::accumulate(m_incomeBuckets, m_incomeBuckets + ARRAY_SIZE(m_incomeBuckets), 0u);
		if (version >= 3)
			xfer->xferReal(&m_ra3Fraction);
		else if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Fraction = 0.0f;
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Money::loadPostProcess()
{

}


// ------------------------------------------------------------------------------------------------
/** Parse a money amount for the ini file. E.g. DefaultStartingMoney = 10000 */
// ------------------------------------------------------------------------------------------------
void Money::parseMoneyAmount( INI *ini, void *instance, void *store, const void* userData )
{
  // Someday, maybe, have multiple fields like Gold:10000 Wood:1000 Tiberian:10
  Money * money = (Money *)store;
	UnsignedInt moneyAmount;
	INI::parseUnsignedInt( ini, instance, &moneyAmount, userData );
	money->setStartingCash(moneyAmount);
}
