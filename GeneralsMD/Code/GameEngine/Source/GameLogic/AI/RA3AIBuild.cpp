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

// RA3AIBuild.cpp -- Red Alert 3's skirmish AI: its accounts, its producers, what it has ordered, the opening, the emergencies
// (RA3AIBuild.h). What is worth making: RA3AIBuildChoice.cpp; its bases, where a building goes: RA3AIBuildPlace.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIBuild.h"
#include "GameLogic/RA3AIPlayer.h"

#include "Common/BuildAssistant.h"
#include "Common/Energy.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"

#include <algorithm>
#include <cmath>
#include <cfloat>

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::unpacksOf;
using namespace RA3GlobalSettings1C;

namespace
{
const Real OPENING_PRIORITY = 1000.0f;		///< and one more for each order still to come

const char *const QUEUE_NAMES[RA3AIBuild::Q_COUNT] = {"MAIN_STRUCTURE", "OTHER_STRUCTURE", "INFANTRY", "VEHICLE", "AIRCRAFT", "UPGRADE", "WATERCRAFT"};

UnsignedInt frameNow() { return TheGameLogic->getFrame(); }

UnsignedInt framesOf( Real seconds ) { return (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND); }

/// GGC_RA3_AI_LIST_POWER_OLD=1: one that waits is begun if there is power for it too, a power plant as well
Bool listPowerOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_LIST_POWER_OLD");
	return !( old != nullptr && old[0] == '1' );
}

/// GGC_RA3_AI_LIST_UPGRADE_OLD=1: the opening's upgrade waits for its price, and is ordered of a yard that is busy building
Bool listUpgradeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_LIST_UPGRADE_OLD");
	return !( old != nullptr && old[0] == '1' );
}

/// (78E430: the main queue's +272, 7CE7A0) something has put its production out of work
Bool isStopped( const Object *o, const RA3ProductionUpdate *pu )
{
	DisabledMaskType stopping = o->getDisabledFlags();
	stopping.clear( pu->getDisabledTypesToProcess() );
	return stopping.any();
}

/// GGC_RA3_AI_QUEUE_HEAD_OLD=1: what is on hold is passed over when asked what is being made, and not passed over in a yard
Bool queueHeadOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_QUEUE_HEAD_OLD");
	return !( old != nullptr && old[0] == '1' );
}

Bool hasKind( const ThingTemplate *t, const char *kind ) { return RA3AIBuild::isKind( t, kind ); }

Real healthPart( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
}
}

//-------------------------------------------------------------------------------------------------
RA3AIBuild::RA3AIBuild( RA3AIPlayer &ai ) : m_ai( ai )
{
}

Player *RA3AIBuild::player() const { return m_ai.m_player; }
const RA3AI::Personality &RA3AIBuild::personality() const { return *m_ai.m_personality; }

/// GGC_RA3_AI_BUILD_OLD=1, and the other games: not
Bool RA3AIBuild::on()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_BUILD_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && registeredObjSetOn();
}

Bool RA3AIBuild::isKind( const ThingTemplate *t, const char *kind )
{
	static std::map<const char *, Int> bits;
	const auto known = bits.find( kind );
	const Int bit = known != bits.end() ? known->second : bits[kind] = RA3GameObjectTemplate::kindOfBit( kind );
	return RA3GameObjectTemplate::of( t ).hasKindOfBit( bit );
}

Int RA3AIBuild::queueByName( const char *name )
{
	for (Int q = 0; q < Q_COUNT; ++q)
		if (_stricmp( name, QUEUE_NAMES[q] ) == 0)
			return q;
	return Q_NONE;
}

/// (7DF7A0) the queue it is made in
Int RA3AIBuild::queueOf( const ThingTemplate *t )
{
	return t != nullptr ? queueByName( RA3GameObjectTemplate::of( t ).getQueueType().str() ) : Q_NONE;
}

//-------------------------------------------------------------------------------------------------
/// (8C4690, 8CC130) the accounts with the first budget of all and what there is; every part looks for the first time a few frames later, by
/// the player's number, so that not all computers do it in the same frame
void RA3AIBuild::start()
{
	const UnsignedInt now = frameNow(), after = (UnsignedInt)player()->getPlayerIndex();
	m_cash = player()->getMoney()->countMoney();
	if (!personality().budgetStates.empty())
	{
		m_budgetApplied = 0;
		applyBudget( *personality().budgetStates.front() );
	}
	payIn( (Real)m_cash );
	showAccounts();
	m_openingNext = m_basesNext = now + after;
	restartOpening();
}

void RA3AIBuild::restartOpening()
{
	m_ai.m_opening = -1;
	m_ai.m_openingStep = 0;
	m_ai.m_openingDone = !m_ai.m_mgrEnabled[RA3AIPlayer::MGR_OPENING_MOVER];
}

/** (8D7920) every frame, in this order. What is chosen for a producer: the best building, unit and base defense of all the free ones; a
	* building alone, or else the unit and the defense */
void RA3AIBuild::update( Bool building )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_UNSTARTED_OLD");
	const Bool unstartedOld = old != nullptr && old[0] == '1';
	updateMoney();
	const UnsignedInt now = frameNow();
	if (!building && unstartedOld)
	{
		// (8CC130, 8D7920: not started, it keeps its bases all the same)
		keepBases();
		return;
	}
	updateRefineries();
	if (building)			// (8D17F0: +2236)
		updateEmergencies();
	// (8D7974, 8D79FD, E2) counted down here, below 0 it is time; half the delay in whole seconds
	if (m_delayLeft-- < 0)
	{
		updateDelay();
		m_delayLeft = (Int)std::max( m_delay * 0.5f, 1.0f ) * LOGICFRAMES_PER_SECOND;
	}
	updateItems();
	updateRepairs();
	if (building && now >= m_openingNext)		// (8D8A10: +2236)
	{
		m_openingNext = now + std::max( framesOf( 0.2f ), 1u );
		updateOpening();
	}
	keepBases();
	updateEfficiency();
	findProducers();
	if (lookAtProducers() || now >= m_worthTill)
	{
		for (auto &worth : m_worth)
			worth.clear();
		m_worthTill = now + LOGICFRAMES_PER_SECOND;
	}

	struct Best
	{
		Want want;
		Producer by;
	};
	enum { STRUCTURES, UNITS, DEFENSES, KINDS };
	Best best[KINDS];
	static const Int LARGE[] = {RA3GameObjectTemplate::kindOfBit( "FS_FACTORY" ), RA3GameObjectTemplate::kindOfBit( "FS_TECHNOLOGY" ),
		RA3GameObjectTemplate::kindOfBit( "REFINERY" )};
	while (Producer *p = nextProducer())
	{
		// (one factory, tech building or refinery at a time)
		if (p->queue == Q_MAIN_STRUCTURE && isMaking( LARGE, 3 ))
			continue;
		const Producer by = *p;
		const Want w = chooseFor( by );
		if (w.what == nullptr && w.upgrade == nullptr)
			continue;
		const Int kind = w.what != nullptr && hasKind( w.what, "FS_BASE_DEFENSE" ) ? DEFENSES
			: w.upgrade != nullptr || personality().countAsStructure.matchesTemplate( w.what ) ? STRUCTURES : UNITS;
		if (w.score > best[kind].want.score)
			best[kind] = {w, by};
	}
	if (best[STRUCTURES].want.score > 0.0f)
		order( best[STRUCTURES].by, best[STRUCTURES].want );
	else
		for (Int kind = UNITS; kind <= DEFENSES; ++kind)
			if (best[kind].want.score > 0.0f)
				order( best[kind].by, best[kind].want );
	runOpeningList();
	showAccounts();
}

//-------------------------------------------------------------------------------------------------
// The accounts
//-------------------------------------------------------------------------------------------------
Real RA3AIBuild::income() const { return RA3Player::of( player() )->getIncomeOfLate() * 0.011111111f; }

/// what came in since the last look goes to the accounts, what went out for nothing it knows is the slush fund's; (8A2C70) how long each claim
/// still takes
void RA3AIBuild::updateMoney()
{
	const UnsignedInt money = player()->getMoney()->countMoney();
	const Int change = (Int)money - (Int)m_cash + (Int)m_paidSince;
	m_cash = money;
	m_paidSince = 0;
	if (change > 0)
		payIn( (Real)change );
	else if (change < 0)
		takeOut( RA3AI::ACCOUNT_SLUSH_FUND, (UnsignedInt)-change );

	for (Account &a : m_accounts)
	{
		for (size_t i = 0; i < a.claims.size();)
		{
			Claim &c = a.claims[i];
			const Object *o = TheGameLogic->findObjectByID( c.producer );
			Real progress = 0.0f;
			const RA3UpgradeTemplate *upgrade = nullptr;
			const ThingTemplate *head = o ? headOf( o, c.queue, &upgrade, &progress ) : nullptr;
			if (o == nullptr || (head == nullptr && upgrade == nullptr && isIdle( o, c.queue )))
			{
				a.claims.erase( a.claims.begin() + i );		// (88DB10: nothing in that queue)
				continue;
			}
			c.left = head || upgrade ? (1.0f - progress) * c.time : 0.0f;
			++i;
		}
		std::stable_sort( a.claims.begin(), a.claims.end(), []( const Claim &x, const Claim &y ) { return x.left < y.left; } );
	}
	budgetChosen();
	showAccounts();
}

/// (87F4E0) the slush fund's debts first; then each account by its share, in their order; the rest is the slush fund's
void RA3AIBuild::payIn( Real amount )
{
	Account &slush = m_accounts[RA3AI::ACCOUNT_SLUSH_FUND];
	Real left = amount;
	const Real owed = slush.spent - slush.given;
	if (owed > 0.0f)
	{
		if (owed > left)
		{
			slush.given += left;
			return;
		}
		slush.given += owed;
		left -= owed;
	}
	const Real whole = left;
	for (Int a = 0; a < RA3AI::ACCOUNT_SLUSH_FUND && left > 0.0f; ++a)
	{
		const Real part = std::min( m_accounts[a].share * whole, left );
		m_accounts[a].given += part;
		left -= part;
	}
	slush.given += left;
}

/// (8878E0) what an account has not got the slush fund owes
void RA3AIBuild::takeOut( Int account, UnsignedInt amount )
{
	Account &a = m_accounts[account];
	const Real has = a.given - a.spent, asked = (Real)amount;
	if (has >= asked)
	{
		a.spent += asked;
		return;
	}
	a.spent += has;
	m_accounts[RA3AI::ACCOUNT_SLUSH_FUND].spent += asked - has;
}

/// (8878E0) whose it is, by what is being paid for
void RA3AIBuild::notePaid( const ThingTemplate *what, Bool upgrade, UnsignedInt amount )
{
	Int account = RA3AI::ACCOUNT_SLUSH_FUND;
	if (upgrade)
		account = RA3AI::ACCOUNT_TECHNOLOGY;
	else if (what != nullptr)
	{
		if (hasKind( what, "SUPPLY_GATHERING_CENTER" ) || hasKind( what, "HARVESTER" ))
			account = RA3AI::ACCOUNT_INVESTMENT;
		else if (RA3AI::skaiOf( what ).combatUnit || hasKind( what, "FS_FACTORY" ))
			account = RA3AI::ACCOUNT_PRODUCTION;
		else if (hasKind( what, "FS_BASE_DEFENSE" ))
			account = RA3AI::ACCOUNT_DEFENSE;
		else if (hasKind( what, "FS_TECH_CENTER" ) || hasKind( what, "FS_TECHNOLOGY" ))
			account = RA3AI::ACCOUNT_TECHNOLOGY;
	}
	takeOut( account, amount );
	m_paidSince += amount;
}

/// (8878E0: 21, which 7B5A80 alone gives) what one of his special powers costs is the special operations'
void RA3AIBuild::notePowerPaid( UnsignedInt amount )
{
	takeOut( RA3AI::ACCOUNT_SPECIAL_OPERATIONS, amount );
	m_paidSince += amount;
}

void RA3AIBuild::budgetChosen()
{
	if (m_ai.m_budget < 0 || m_ai.m_budget == m_budgetApplied || m_ai.m_budget >= (Int)personality().budgetStates.size())
		return;
	m_budgetApplied = m_ai.m_budget;
	applyBudget( *personality().budgetStates[m_budgetApplied] );
}

/** (892C20) the shares; more than the whole is cut down to it, what is left of it is the slush fund's. (88D9B0) Then each account keeps what its
	* claims need beyond what it will earn till the last of them is done; the rest of all of them is dealt out anew */
void RA3AIBuild::applyBudget( const RA3AI::StateDef &budget )
{
	Real whole = 0.0f;
	for (Int a = 0; a < RA3AI::ACCOUNT_SLUSH_FUND; ++a)
		whole += std::max( budget.share[a], 0.0f );
	const Real cut = whole > 1.0f ? 1.0f / whole : 1.0f;
	for (Int a = 0; a < RA3AI::ACCOUNT_SLUSH_FUND; ++a)
		m_accounts[a].share = budget.share[a] * cut;
	if (whole < 1.0f)
		m_accounts[RA3AI::ACCOUNT_SLUSH_FUND].share = 1.0f - whole;

	Real back = 0.0f;
	for (Account &a : m_accounts)
	{
		const Real has = a.given - a.spent;
		if (has <= 0.0f)
			continue;
		Real last = 0.0f;
		const Real wanted = claimed( a, 0.0f, last );
		const Real spare = has - std::max( wanted - a.share * last * income(), 0.0f );
		if (spare > 0.0f)
		{
			a.given -= spare;
			back += spare;
		}
	}
	payIn( (Real)(Int)back );
}

/// (88D920) what the claims cost between two times; to: 0 or less, or before from: till the last one is done
Real RA3AIBuild::claimed( const Account &a, Real from, Real &to )
{
	if (a.claims.empty())
		return 0.0f;
	if (to <= 0.0f || from > to)
		to = a.claims.back().left;
	Real sum = 0.0f;
	for (const Claim &c : a.claims)
		if (c.left >= from)
			sum += (std::min( c.left, to ) - from) * c.rate;
	return sum;
}

/// (892B00) the account can pay for it and its claims while it is made, with what it earns meanwhile, and for the claims that take longer
Bool RA3AIBuild::canBear( Int account, Real cost, Real seconds ) const
{
	const Account &a = m_accounts[account];
	Real till = seconds;
	const Real earned = seconds * income() * a.share;
	const Real first = claimed( a, 0.0f, till );		// (88D920 writes it back: no time at all is till the last claim is done)
	if (a.spent + first + cost > earned + a.given)
		return FALSE;
	Real last = 0.0f;
	const Real rest = claimed( a, till, last );
	return till >= last || a.spent + rest + first + cost <= (last - till) * income() * a.share + earned + a.given;
}

void RA3AIBuild::claim( Int account, const Object *producer, Int queue, Real cost, Real seconds )
{
	if (seconds <= 0.0f)
		return;
	std::vector<Claim> &claims = m_accounts[account].claims;
	claims.push_back( {producer->getID(), queue, seconds, cost / seconds, seconds} );
	std::stable_sort( claims.begin(), claims.end(), []( const Claim &x, const Claim &y ) { return x.left < y.left; } );
}

/// for the reports and the CRC: what each account has
void RA3AIBuild::showAccounts()
{
	for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
		m_ai.m_account[a] = m_accounts[a].given - m_accounts[a].spent;
}

void RA3AIBuild::queueLeft( const Object *factory, Int queue )
{
	for (Account &a : m_accounts)
		for (size_t i = 0; i < a.claims.size(); ++i)
			if (a.claims[i].producer == factory->getID() && a.claims[i].queue == queue)
			{
				a.claims.erase( a.claims.begin() + i );
				break;
			}
}

//-------------------------------------------------------------------------------------------------
// The producers
//-------------------------------------------------------------------------------------------------
/// a construction yard has its two lists for buildings; what a building makes by its ProductionUpdate goes by that one's queue (a yard's by what
/// is made)
Bool RA3AIBuild::makes( const Object *o, Int queue )
{
	if (const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( o ))
	{
		for (Int i = 0; i < yard->queueCount(); ++i)
			if (queueByName( yard->queueName( i ).str() ) == queue)
				return TRUE;
		return FALSE;
	}
	const std::vector<RA3ProductionUpdate *> all = RA3ProductionUpdate::queuesOf( o );
	return std::any_of( all.begin(), all.end(), [queue]( const RA3ProductionUpdate *pu ) { return queueByName( pu->getQueueType().str() ) == queue; } );
}

static Int queueOfEntry( const Object *o, const ProductionEntry *e, const RA3ProductionUpdate *pu )
{
	const Bool yard = RA3ConstructionQueue::of( o ) != nullptr;
	if (!yard)
		return RA3AIBuild::queueByName( pu->getQueueType().str() );
	return e->getProductionType() == PRODUCTION_UNIT ? RA3AIBuild::queueOf( e->getProductionObject() ) : (Int)RA3AIBuild::Q_MAIN_STRUCTURE;
}

/// (vt+116) what is at the head of that queue, and how much of it is done
const ThingTemplate *RA3AIBuild::headOf( const Object *o, Int queue, const RA3UpgradeTemplate **upgrade, Real *progress )
{
	if (upgrade != nullptr)
		*upgrade = nullptr;
	if (const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( o ))
		for (Int i = 0; i < yard->queueCount(); ++i)
			if (queueByName( yard->queueName( i ).str() ) == queue)
			{
				Bool held = FALSE;
				const ThingTemplate *what = yard->queueWhat( i, progress, &held, TRUE );
				if (what != nullptr && !( held && queueHeadOn() ))
					return what;
			}
	for (const RA3ProductionUpdate *pu : RA3ProductionUpdate::queuesOf( o ))
		for (const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ))
		{
			if (queueOfEntry( o, e, pu ) != queue || RA3ProductionUpdate::isEntryOnHold( e ))
				continue;
			if (progress != nullptr)
				*progress = e->getPercentComplete() * 0.01f;
			if (upgrade != nullptr)
				*upgrade = RA3ProductionUpdate::getEntryRA3Upgrade( e );
			return e->getProductionType() == PRODUCTION_UNIT ? e->getProductionObject() : nullptr;
		}
	return nullptr;
}

/// (vt+104, B65B60) the first of that queue, on hold or not; an upgrade there: none
const ThingTemplate *RA3AIBuild::firstOf( const Object *o, Int queue )
{
	if (!queueHeadOn())
		return headOf( o, queue );
	if (const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( o ))
		for (Int i = 0; i < yard->queueCount(); ++i)
			if (queueByName( yard->queueName( i ).str() ) == queue)
				if (const ThingTemplate *what = yard->queueWhat( i, nullptr, nullptr, TRUE ))
					return what;
	for (const RA3ProductionUpdate *pu : RA3ProductionUpdate::queuesOf( o ))
		for (const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ))
			if (queueOfEntry( o, e, pu ) == queue)
				return e->getProductionType() == PRODUCTION_UNIT ? e->getProductionObject() : nullptr;
	return nullptr;
}

/// (vt+140, 6DA710) nothing in that queue, nor on its way to it
Bool RA3AIBuild::isIdle( const Object *o, Int queue )
{
	if (const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( o ))
		for (Int i = 0; i < yard->queueCount(); ++i)
			if (queueByName( yard->queueName( i ).str() ) == queue && yard->queueWhat( i, nullptr, nullptr, TRUE ) != nullptr)
				return FALSE;
	for (const RA3ProductionUpdate *pu : RA3ProductionUpdate::queuesOf( o ))
		for (const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ))
			if (queueOfEntry( o, e, pu ) == queue)
				return FALSE;
	Int things = 0;
	for (Int k = 0; const ThingTemplate *t = RA3Orders::aiPendingThingAt( o, k ); ++k)
	{
		if (queueOf( t ) == queue)
			return FALSE;
		things += RA3ProjectedBuildabilityInfo::of( t ) == nullptr ? 1 : 0;
	}
	const Bool first = RA3ConstructionQueue::of( o ) == nullptr || queue == Q_MAIN_STRUCTURE;		// (an upgrade: the first queue's)
	return !(first && RA3Orders::aiPendingQueued( o ) > things);
}

/// (8D8880, 8AC950) its factories and refineries that make something, each of their queues; those that are gone go
void RA3AIBuild::findProducers()
{
	// (844DD0: set 15 is his own things; set 0, PLAYER_EVERYTHING, is everybody's: the data gives it no Relationship)
	static const Int s_factory = RA3GameObjectTemplate::kindOfBit( "FS_FACTORY" ), s_refinery = RA3GameObjectTemplate::kindOfBit( "REFINERY" );
	const std::set<ObjectID> &all = playerObjectSet( player()->getPlayerIndex(), SET_UNITS_AND_STRUCTURES );
	m_producers.erase( std::remove_if( m_producers.begin(), m_producers.end(), [&all]( const Producer &p ) {
		const Object *o = TheGameLogic->findObjectByID( p.id );
		return o == nullptr || o->isEffectivelyDead() || all.count( p.id ) == 0; } ), m_producers.end() );
	for (const ObjectID id : all)
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		if (o == nullptr || o->isEffectivelyDead())
			continue;
		const RA3GameObjectTemplate &data = RA3GameObjectTemplate::of( o->getTemplate() );
		if (!data.hasKindOfBit( s_factory ) && !data.hasKindOfBit( s_refinery ))
			continue;
		if (std::any_of( m_producers.begin(), m_producers.end(), [id]( const Producer &p ) { return p.id == id; } ))
			continue;
		for (Int q = 0; q < Q_COUNT; ++q)
			if (makes( o, q ))
			{
				Producer p;
				p.id = id;
				p.queue = q;
				m_producers.push_back( p );
			}
	}
}

/// (882290)
Bool RA3AIBuild::lookAtProducers()
{
	Bool changed = m_producersChanged;
	m_producersChanged = FALSE;
	for (Producer &p : m_producers)
	{
		const Bool idle = isIdle( TheGameLogic->findObjectByID( p.id ), p.queue );
		p.asked = FALSE;
		if (p.busy)
		{
			if (idle)
			{
				p.busy = FALSE;
				p.timer = 0;
				changed = TRUE;
			}
		}
		else if (p.timer > 0)
			--p.timer;
		else if (!idle)
			p.busy = TRUE;
	}
	return changed;
}

/// (895020, E1) the next one that is free and was not asked yet. One that a mission's script has put in another team makes nothing for the computer
RA3AIBuild::Producer *RA3AIBuild::nextProducer()
{
	const Bool byTeam = m_ai.m_campaignMode && RA3AI::skirmishTeamOn();
	const auto isOurs = [this, byTeam]( const Producer &p ) {
		const Object *o = byTeam ? TheGameLogic->findObjectByID( p.id ) : nullptr;
		return !byTeam || ( o != nullptr && o->getTeam() == player()->getDefaultTeam() );
	};
	for (Producer &p : m_producers)
		if (!p.busy && !p.asked && isOurs( p ))
		{
			p.asked = TRUE;
			return &p;
		}
	return nullptr;
}

/// (882370)
Bool RA3AIBuild::isMaking( const Int *kinds, size_t count ) const
{
	for (const Producer &p : m_producers)
	{
		const Object *o = TheGameLogic->findObjectByID( p.id );
		const ThingTemplate *t = o ? firstOf( o, p.queue ) : nullptr;
		for (size_t k = 0; t != nullptr && k < count; ++k)
			if (RA3GameObjectTemplate::of( t ).hasKindOfBit( kinds[k] ))
				return TRUE;
	}
	return FALSE;
}

Bool RA3AIBuild::isMaking( const RA3AI::RA3Kinds &kinds ) const
{
	return !kinds.bits.empty() && isMaking( kinds.bits.data(), kinds.bits.size() );
}

/// (8881C0)
Bool RA3AIBuild::inProduction( const ThingTemplate *t ) const
{
	for (const Producer &p : m_producers)
		if (const Object *o = TheGameLogic->findObjectByID( p.id ))
			if (RA3AI::same( headOf( o, p.queue ), t ))
				return TRUE;
	return FALSE;
}

/** (8D5BB0) ordered at once if the production account, a base defense's its own, can bear it (always while there is no income), and there are not
	* as many units as there may be. An upgrade is the production account's too. (8D2BE0) A building waits to be put down */
Bool RA3AIBuild::order( const Producer &p, const Want &w )
{
	Object *at = TheGameLogic->findObjectByID( p.id );
	if (at == nullptr)
		return FALSE;
	Int account = RA3AI::ACCOUNT_PRODUCTION;
	Real cost = 0.0f, seconds = 0.0f;
	if (w.what != nullptr)
	{
		const RA3ObjectResourceInfo &price = RA3ObjectResourceInfo::of( w.what );
		cost = (Real)price.calcCost( player(), RA3ObjectResourceInfo::NO_PRODUCER );
		seconds = (Real)price.calcSeconds( player(), RA3ObjectResourceInfo::NO_PRODUCER );
		if (price.getBuildTime() <= 0.0f)		// (made where it stands: the time it unpacks)
			if (const RA3StructureUnpackUpdateModuleData *unpack = RA3StructureUnpackUpdate::dataOf( w.what ))
				seconds += (Real)unpack->m_unpackTime / LOGICFRAMES_PER_SECOND;
		if (hasKind( w.what, "FS_BASE_DEFENSE" ))
			account = RA3AI::ACCOUNT_DEFENSE;
		if (!canBear( account, cost, seconds ) && !m_noIncome)
			return FALSE;
		if (unitsCapped() && !w.what->isKindOf( KINDOF_STRUCTURE ))
			return FALSE;
		if (RA3ProjectedBuildabilityInfo::of( w.what ) != nullptr)
		{
			if (RA3Orders::aiYardStart( at, w.what, TRUE ) != nullptr)
				return FALSE;
			Item item;
			item.number = m_nextItem++;
			item.what = w.what;
			item.producer = p.id;
			item.queue = p.queue;
			m_items.push_back( item );
			m_begun.push_back( item.number );
		}
		else if (!RA3Orders::aiQueueUnit( at, w.what ))
			return FALSE;
		// (8A3100) that one is there now
		for (size_t i = 0; i < m_needed.size(); ++i)
			if (RA3AI::same( m_needed[i], w.what ))
			{
				m_needed.erase( m_needed.begin() + i );
				break;
			}
	}
	else
	{
		cost = (Real)w.upgrade->calcCostToBuild( player() );
		seconds = (Real)w.upgrade->calcTimeToBuild( player() ) / LOGICFRAMES_PER_SECOND;
		if (!canBear( account, cost, seconds ) || !RA3Orders::aiQueueUpgrade( at, w.upgrade ))
			return FALSE;
	}
	claim( account, at, p.queue, cost, seconds );
	for (Producer &q : m_producers)
		if (q.id == p.id && q.queue == p.queue)
		{
			q.busy = TRUE;
			q.timer = 0;
		}
	if (reportFrames())
		say( "%s: makes %s at %s (%.3g)", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(),
			w.what ? w.what->getName().str() : w.upgrade->getUpgradeName().str(), at->getTemplate()->getName().str(), w.score );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// What has been ordered
//-------------------------------------------------------------------------------------------------
RA3AIBuild::Item *RA3AIBuild::itemOf( UnsignedInt number )
{
	for (Item &i : m_items)
		if (i.number == number)
			return &i;
	return nullptr;
}

void RA3AIBuild::dropItem( UnsignedInt number )
{
	m_waiting.erase( std::remove( m_waiting.begin(), m_waiting.end(), number ), m_waiting.end() );
	m_begun.erase( std::remove( m_begun.begin(), m_begun.end(), number ), m_begun.end() );
	for (size_t i = 0; i < m_items.size(); ++i)
		if (m_items[i].number == number)
		{
			m_items.erase( m_items.begin() + i );
			break;
		}
}

/// (885820) taken off its building's list again
void RA3AIBuild::cancel( Item &item )
{
	const Bool begun = item.state != ITEM_NEW || std::find( m_begun.begin(), m_begun.end(), item.number ) != m_begun.end();
	item.state = ITEM_CANCELLED;
	Object *at = TheGameLogic->findObjectByID( item.producer );
	if (at == nullptr || !begun || item.what == nullptr)
		return;
	if (RA3ProjectedBuildabilityInfo::of( item.what ) != nullptr)
		RA3Orders::aiYardCancel( at, item.what );
	else if (RA3ProductionUpdate *pu = RA3ProductionUpdate::queueFor( at, item.what ))
		for (Int twice = 0; twice < 2; ++twice)		// (89F260: 518 twice, as in cancelUnneeded)
			pu->hold( item.what, nullptr, TRUE );
}

/// (88E7F0, 88E7B0)
void RA3AIBuild::queueCancelled( const Object *factory, const ThingTemplate *what )
{
	for (const UnsignedInt number : m_begun)
	{
		Item *item = itemOf( number );
		if (item != nullptr && item->producer == factory->getID() && item->what == what)
		{
			if (item->state < ITEM_CANCELLED)
				item->state = ITEM_CANCELLED;
			break;
		}
	}
	for (Producer &p : m_producers)
		if (p.id == factory->getID() && p.queue == queueOf( what ))
		{
			p.busy = FALSE;
			p.timer = 0;
		}
}

/// (88E6E0, 88E7B0)
void RA3AIBuild::queueFinished( const Object *factory, const ThingTemplate *what )
{
	const Int queue = what != nullptr ? queueOf( what ) : (Int)Q_NONE;
	for (const UnsignedInt number : m_begun)
	{
		Item *item = itemOf( number );
		if (what != nullptr && item != nullptr && item->producer == factory->getID() && item->queue == queue &&
			( RA3ProductionUpdate::leavesLate() ? item->state != ITEM_BUILT : item->state < ITEM_BUILT ))
		{
			item->state = ITEM_BUILT;
			item->since = frameNow();
			break;
		}
	}
	for (Producer &p : m_producers)
		if (p.id == factory->getID() && p.queue == queue)
		{
			p.busy = FALSE;
			p.timer = 0;
		}
}

/** (8A3480) a building that is built is put down; one that can go nowhere is given up. Once it stands, and the BuildDelay is over, its yard is free
	* for the next. (8AC800) What is made at a place that is gone waits for another; a building of the opening's is given up */
void RA3AIBuild::updateItems()
{
	const UnsignedInt now = frameNow();
	const std::vector<UnsignedInt> begun = m_begun;
	for (const UnsignedInt number : begun)
	{
		Item *item = itemOf( number );
		if (item == nullptr)
			continue;
		const Object *at = TheGameLogic->findObjectByID( item->producer );
		// (8CD630, 8AC800, E1) the yard is gone: whatever became of the order since, also put down or called off, it waits for another yard; one of the
		// opening's is given up. What another building makes is not asked for again: the order is given up
		const Bool ofYard = item->what != nullptr && ( RA3ProjectedBuildabilityInfo::of( item->what ) != nullptr || item->queue == Q_OTHER_STRUCTURE );
		// (put down or called off already: only when it died, not when it packed up)
		const Bool gone = item->state <= ITEM_BUILT ? at == nullptr || at->isEffectivelyDead() || at->getControllingPlayer() != player()
			: ofYard && at != nullptr && at->isEffectivelyDead();
		if (gone)
		{
			m_begun.erase( std::remove( m_begun.begin(), m_begun.end(), number ), m_begun.end() );
			m_yardTaken.erase( {item->producer, item->queue} );
			item->producer = INVALID_ID;
			item->placed = FALSE;
			if (!ofYard || ( item->fromOpening && item->what->isKindOf( KINDOF_STRUCTURE ) ))		// (8D3460: its +40)
			{
				item->state = ITEM_FAILED;
				if (!item->fromOpening)
					dropItem( number );
			}
			else
			{
				item->state = ITEM_NEW;
				m_waiting.push_back( number );
			}
			continue;
		}
		// (ours: a start that waited for its frame and was refused then leaves no trace in the yard, and nobody says so)
		if (item->state < ITEM_BUILT && item->what != nullptr && RA3ProductionUpdate::leavesLate())
		{
			const RA3ConstructionQueue *yard = RA3ProjectedBuildabilityInfo::of( item->what ) != nullptr ? RA3ConstructionQueue::of( at ) : nullptr;
			if (yard != nullptr && yard->stateOf( item->what ) == RA3ConstructionQueue::NONE && RA3Orders::aiPendingAt( at, item->what ) == 0)
				item->state = ITEM_CANCELLED;
		}
		else if (item->state < ITEM_BUILT && item->what != nullptr)		// (GGC_RA3_QUEUE_LEAVE_OLD=1: nobody tells it)
		{
			if (RA3ProjectedBuildabilityInfo::of( item->what ) != nullptr)
			{
				const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( at );
				const RA3ConstructionQueue::State built = yard ? yard->stateOf( item->what ) : RA3ConstructionQueue::NONE;
				if (built == RA3ConstructionQueue::READY)
				{
					item->state = ITEM_BUILT;
					item->since = now;
				}
				else if (built == RA3ConstructionQueue::NONE && RA3Orders::aiPendingAt( at, item->what ) == 0)
					item->state = ITEM_CANCELLED;
			}
			else
			{
				// (as many as are still in the queue are not made yet: the first of them)
				Int waiting = 0, left = 0;
				for (const UnsignedInt other : begun)
					if (const Item *i = itemOf( other ))
						waiting += i->producer == item->producer && i->queue == item->queue && i->state < ITEM_BUILT ? 1 : 0;
				for (const RA3ProductionUpdate *pu : RA3ProductionUpdate::queuesOf( at ))
					for (const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ))
						left += queueOfEntry( at, e, pu ) == item->queue ? 1 : 0;
				for (Int k = 0; const ThingTemplate *t = RA3Orders::aiPendingThingAt( at, k ); ++k)
					left += queueOf( t ) == item->queue ? 1 : 0;
				if (waiting > left)
				{
					item->state = ITEM_BUILT;
					item->since = now;
				}
			}
		}
		if (item->state == ITEM_BUILT)
		{
			const Int code = item->what != nullptr && RA3ProjectedBuildabilityInfo::of( item->what ) != nullptr ? place( *item ) : 0;
			if (code == 0)
				item->state = ITEM_PLACED;
			else if (code == 9)
				cancel( *item );
		}
		if ((item->state == ITEM_PLACED || item->state == ITEM_CANCELLED) && now - item->since > framesOf( m_delay ))
		{
			item->state = item->state == ITEM_PLACED ? ITEM_DONE : ITEM_FAILED;
			item->since = 0;
			m_yardTaken.erase( {item->producer, item->queue} );
			m_begun.erase( std::remove( m_begun.begin(), m_begun.end(), number ), m_begun.end() );
			if (!item->fromOpening)
				dropItem( number );
		}
	}
}

/// (887F70) between two buildings: BuildDelay; with a BuildDelayRange, by how the fight stands, and as it was while there is no enemy
void RA3AIBuild::updateDelay()
{
	const RA3AI::Personality &p = personality();
	for (const Sage::XmlView &e : p.view.list( "BuildDelayRange" ))
		if (e.flag( "Difficulty", p.difficulty ))
		{
			const Real least = e.real( "MinDelay" ), most = e.real( "MaxDelay" ), from = e.real( "MinTTKRatio", 1.0f ), to = e.real( "MaxTTKRatio", 1.0f );
			if (enemiesInMind().empty())
				return;
			const Real ratio = powerAdvantage();
			m_delay = ratio <= from ? least : ratio >= to ? most : (most - least) * ((ratio - from) / (to - from)) + least;
			return;
		}
	for (const Sage::XmlView &e : p.view.list( "BuildDelay" ))
		if (e.flag( "Difficulty", p.difficulty ))
		{
			m_delay = e.real( "Delay" );
			return;
		}
	m_delay = 0.0f;
}

/** (8950E0, E2) what makes power is always begun; else he must not be short of it now, nor once all that was begun stands. What it takes itself is
	* not counted: one is begun that leaves him short, the next is not */
Bool RA3AIBuild::powerToBegin( const ThingTemplate *t ) const
{
	if (!listPowerOn())
		return powerFor( t );
	if (RA3GameObjectTemplate::of( t ).getEnergyProduction() >= 0)
		return TRUE;
	const Energy *energy = player()->getEnergy();
	Int left = energy->getProduction() - energy->getConsumption();
	if (left < 0)
		return FALSE;
	for (const Item &i : m_items)		// (88E5B0)
		if (i.what != nullptr && std::find( m_begun.begin(), m_begun.end(), i.number ) != m_begun.end())
			left += RA3GameObjectTemplate::of( i.what ).getEnergyProduction();
	return left >= 0;
}

/// (89FAE0) the construction yard for it that no other order has and that is not busy; (881FF0) of several the nearest to where it goes, which is
/// not known yet: to 0, 0. A crane gets nothing of OTHER_STRUCTURE, and one on its way to its rally point nothing at all (8D8230 asks for none such).
/// GGC_RA3_AI_YARD_CHOICE_OLD=1: they do
Object *RA3AIBuild::yardFor( const ThingTemplate *t, Int queue ) const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_YARD_CHOICE_OLD");
	const Bool choosy = !(old != nullptr && old[0] == '1') && !Sage::tiberiumGame();
	Object *best = nullptr;
	Real nearest = 0.0f;
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_UNITS_AND_STRUCTURES ))
	{
		Object *o = TheGameLogic->findObjectByID( id );
		if (o == nullptr || o->isEffectivelyDead() || RA3ConstructionQueue::of( o ) == nullptr || !makes( o, queue ) ||
			m_yardTaken.count( {id, queue} ) != 0 || !isIdle( o, queue ))
			continue;
		if (choosy && ((queue == Q_OTHER_STRUCTURE && hasKind( o->getTemplate(), "CRANE" )) || RA3WeaponStatuses::isOn( o, "IS_MOVING_TO_RALLY_POINT" )))
			continue;
		const Real d = sqr( o->getPosition()->x ) + sqr( o->getPosition()->y );
		if (best == nullptr || d < nearest)
		{
			best = o;
			nearest = d;
		}
	}
	return best;
}

/// (8A8C00) the first building that makes it, busy or not; an aircraft's must have a place for it
Object *RA3AIBuild::producerFor( const ThingTemplate *t ) const
{
	for (const Producer &p : m_producers)
	{
		Object *o = TheGameLogic->findObjectByID( p.id );
		if (o == nullptr || p.queue != queueOf( t ) || !RA3AI::hasButtonFor( o, t ))
			continue;
		if (t->isKindOf( KINDOF_AIRCRAFT ))
		{
			Bool room = TRUE;
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (ParkingPlaceBehaviorInterface *park = (*m)->getParkingPlaceBehaviorInterface())
					room = park->hasAvailableSpaceFor( t );
			if (!room)
				continue;
		}
		return o;
	}
	return nullptr;
}

/// (844DD0 with 8855D0) the first of its buildings with nothing to make that may research it
Object *RA3AIBuild::researcherOf( const RA3UpgradeTemplate *u ) const
{
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_UNITS_AND_STRUCTURES ))
	{
		Object *o = TheGameLogic->findObjectByID( id );
		RA3ProductionUpdate *pu = o && !o->isEffectivelyDead() ? RA3ProductionUpdate::upgradeQueueOf( o ) : nullptr;
		if (pu != nullptr && pu->getProductionCount() == 0 && RA3Orders::aiPendingQueued( o ) == 0 && RA3ObjectExtension::canProduceUpgrade( o, u ) && u->allows( o ) &&
			( !listUpgradeOn() || ( !isStopped( o, pu ) && ( RA3ConstructionQueue::of( o ) == nullptr || isIdle( o, Q_MAIN_STRUCTURE ) ) ) ))		// (its main queue, -1: a yard's buildings are in it)
			return o;
	}
	return nullptr;
}

/// 0: now; 8: no yard; else what keeps it
Int RA3AIBuild::canBegin( Item &item )
{
	Object *at = TheGameLogic->findObjectByID( item.producer );
	if (item.upgrade != nullptr && listUpgradeOn())
	{
		// (89ED20, E1) by the building found for it before (updateOpening). What it compares the money with, +64, nobody sets for one of the opening's: it is
		// ordered without the price at hand, and paid for as it is made
		const RA3ProductionUpdate *pu = at ? RA3ProductionUpdate::of( at ) : nullptr;
		if (pu == nullptr || at->isEffectivelyDead() || at->getControllingPlayer() != player())
			return 9;
		if (!RA3ProductionUpdate::upgradePaysAsBuilt( at ) && (UnsignedInt)item.upgrade->calcCostToBuild( player() ) > player()->getMoney()->countMoney())
			return 2;
		if (pu->getProductionCount() != 0 || RA3Orders::aiPendingQueued( at ) != 0 || ( RA3ConstructionQueue::of( at ) != nullptr && !isIdle( at, Q_MAIN_STRUCTURE ) ))
			return 4;
		return !isStopped( at, pu ) && RA3ObjectExtension::canProduceUpgrade( at, item.upgrade ) && item.upgrade->allows( at ) ? 0 : 9;
	}
	if (item.upgrade != nullptr)
	{
		at = researcherOf( item.upgrade );
		item.producer = at ? at->getID() : INVALID_ID;
		if ((UnsignedInt)item.upgrade->calcCostToBuild( player() ) > player()->getMoney()->countMoney())
			return 2;
		return at ? 0 : 9;
	}
	if (RA3ProjectedBuildabilityInfo::of( item.what ) != nullptr)
	{
		if (at == nullptr)
			return 8;
		const RA3ConstructionQueue *yard = RA3ConstructionQueue::of( at );
		if (yard == nullptr)
			return 9;
		// (54C760, asked last) not one the scripts have put out of work, nor one more than he may have
		return yard->whyNot( item.what ) != nullptr || at->isEffectivelyDead() || at->testScriptStatusBit( OBJECT_STATUS_SCRIPT_DISABLED ) ||
			at->testScriptStatusBit( OBJECT_STATUS_SCRIPT_UNPOWERED ) || !player()->canBuildMoreOfType( item.what ) ? 1 : 0;
	}
	if (at == nullptr)
		return 3;
	return TheBuildAssistant->canMakeUnit( at, item.what ) == CANMAKE_OK ? 0 : 4;
}

Bool RA3AIBuild::begin( Item &item )
{
	Object *at = TheGameLogic->findObjectByID( item.producer );
	if (item.upgrade != nullptr && listUpgradeOn())		// (89F1E0) looked for once more
		if (Object *other = researcherOf( item.upgrade ))
		{
			at = other;
			item.producer = at->getID();
		}
	if (at == nullptr)
		return FALSE;
	if (item.upgrade != nullptr)
		return RA3Orders::aiQueueUpgrade( at, item.upgrade );
	if (RA3ProjectedBuildabilityInfo::of( item.what ) != nullptr)
		return RA3Orders::aiYardStart( at, item.what, TRUE ) == nullptr;
	return RA3Orders::aiQueueUnit( at, item.what );
}

/** (8D7920) the waiting orders, the highest priority first. One that cannot be begun lets the next one try; one that can is begun, and the others wait
	* for the next frame. When a building finds every yard taken, or (once the opening is over) the power short, those after it wait too. (What
	* asks for its own prerequisites there no order of the game sets) */
void RA3AIBuild::runOpeningList()
{
	std::stable_sort( m_waiting.begin(), m_waiting.end(), [this]( UnsignedInt a, UnsignedInt b ) { return itemOf( a )->priority > itemOf( b )->priority; } );
	Int yards = 0;
	for (const Producer &p : m_producers)
		yards += RA3ConstructionQueue::of( TheGameLogic->findObjectByID( p.id ) ) != nullptr && m_yardTaken.count( {p.id, p.queue} ) == 0 ? 1 : 0;
	const Bool opening = !m_ai.m_openingDone && m_ai.m_mgrEnabled[RA3AIPlayer::MGR_OPENING_MOVER];
	for (const UnsignedInt number : m_waiting)
	{
		Item &item = *itemOf( number );
		const Bool building = item.what != nullptr && RA3ProjectedBuildabilityInfo::of( item.what ) != nullptr;
		const Bool atYard = item.what != nullptr && (building || item.queue == Q_OTHER_STRUCTURE);
		if (item.what != nullptr)
		{
			const Object *at = atYard ? yardFor( item.what, item.queue ) : producerFor( item.what );
			item.producer = at ? at->getID() : INVALID_ID;
			if (at == nullptr && !building)
				continue;
			if (!player()->canBuild( item.what ))
			{
				item.producer = INVALID_ID;
				continue;
			}
		}
		const Int code = canBegin( item );
		if (code != 0 && !(code == 8 && yards > 0))
		{
			if (item.what != nullptr || !listUpgradeOn())		// (only who was found just now is forgotten)
				item.producer = INVALID_ID;
			continue;
		}
		if (code == 0 && (opening || item.what == nullptr || powerToBegin( item.what )))
		{
			if (begin( item ))
			{
				item.tabled = TRUE;
				item.state = ITEM_BEGUN;
				item.since = frameNow();
				if (atYard)
					m_yardTaken.insert( {item.producer, item.queue} );
				m_begun.push_back( number );
				if (reportFrames())
					say( "%s: opening: %s", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(),
						item.what ? item.what->getName().str() : item.upgrade->getUpgradeName().str() );
			}
			else
				item.state = ITEM_FAILED;
			m_waiting.erase( std::find( m_waiting.begin(), m_waiting.end(), number ) );
		}
		else
			item.producer = INVALID_ID;
		break;
	}
}

//-------------------------------------------------------------------------------------------------
// The opening
//-------------------------------------------------------------------------------------------------
/// (8ACF90) one of those for its difficulty, by their weights times their conditions; none: there is no opening
void RA3AIBuild::chooseOpening()
{
	const std::vector<RA3AI::Opening> &all = personality().openings;
	std::vector<std::pair<Int, Real> > those;
	Real sum = 0.0f;
	for (size_t i = 0; i < all.size(); ++i)
	{
		Real weight = all[i].weight;
		for (const RA3AI::Heuristic &h : all[i].heuristics)
			weight *= m_ai.value( h );
		if (weight <= 0.0f)
			continue;
		those.push_back( {(Int)i, weight} );
		sum += weight;
	}
	if (those.empty())
	{
		m_ai.m_openingDone = TRUE;
		return;
	}
	const Real dice = GameLogicRandomValueReal( 0.0f, 1.0f );
	Real till = 0.0f;
	size_t k = 0;
	for (; k + 1 < those.size(); ++k)
	{
		till += those[k].second / sum;
		if (till > dice)
			break;
	}
	m_ai.m_opening = those[k].first;
}

Bool RA3AIBuild::openingRunning() const
{
	return !m_ai.m_openingDone && m_ai.m_mgrEnabled[RA3AIPlayer::MGR_OPENING_MOVER];
}

/// (8D8A10) one of its harvesters, or of its buildings that are no one's else by kind, was hurt below three quarters by an enemy
Bool RA3AIBuild::openingAttacked() const
{
	auto hurt = [this]( const Object *o ) {
		if (healthPart( o ) >= 0.75f)
			return FALSE;
		const DamageInfo *last = o->getBodyModule()->getLastDamageInfo();
		const Object *source = last ? TheGameLogic->findObjectByID( last->in.m_sourceID ) : nullptr;
		const Player *by = source ? source->getControllingPlayer() : nullptr;
		return by != nullptr && by->getRelationship( o->getTeam() ) == ENEMIES ? TRUE : FALSE;
	};
	const Int me = player()->getPlayerIndex();
	for (const ObjectID id : playerObjectSet( me, SET_HARVESTERS ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			if (hurt( o ))
				return TRUE;
	for (const ObjectID id : playerObjectSet( me, SET_STRUCTURES ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			if (!hasKind( o->getTemplate(), "CIVILIAN_BUILDING" ) && !hasKind( o->getTemplate(), "NEUTRAL_TECH" ) && !o->isEffectivelyDead() && hurt( o ))
				return TRUE;
	return FALSE;
}

void RA3AIBuild::abortOpening()
{
	m_ai.m_openingDone = TRUE;
	std::vector<UnsignedInt> idle;
	for (const Item &i : m_items)
		if (i.fromOpening && i.state == ITEM_NEW)
			idle.push_back( i.number );
	for (const UnsignedInt number : idle)
		dropItem( number );
}

/** (8D8A10) five times a second: every order whose time has come is sent off, however many; it is over once the last one is. An attack ends it
	* too (not in the campaign): what has not begun is dropped, and after the orders due just then no more are sent */
void RA3AIBuild::updateOpening()
{
	RA3AIPlayer &ai = m_ai;
	if (!ai.m_mgrEnabled[RA3AIPlayer::MGR_OPENING_MOVER])
		return;
	if (ai.m_opening < 0 && !ai.m_openingDone)
		chooseOpening();
	std::vector<UnsignedInt> over;
	for (Item &i : m_items)
	{
		if (!i.fromOpening)
			continue;
		if (i.upgrade != nullptr && i.state == ITEM_NEW && listUpgradeOn())		// (8A9440 -> 88B2E0) who can make it now; none: who could before
			if (const Object *who = researcherOf( i.upgrade ))
				i.producer = who->getID();
		if (i.upgrade != nullptr && i.state == ITEM_BEGUN)		// (8A9440)
		{
			const Object *at = TheGameLogic->findObjectByID( i.producer );
			const RA3ProductionUpdate *pu = at ? RA3ProductionUpdate::upgradeQueueOf( at ) : nullptr;
			if (pu == nullptr || (!pu->isRA3UpgradeInQueue( i.upgrade ) && RA3Orders::aiPendingQueued( at ) == 0))
				i.state = ITEM_DONE;
		}
		if (i.state >= ITEM_DONE)
			over.push_back( i.number );
	}
	for (const UnsignedInt number : over)
		dropItem( number );
	if (ai.m_openingDone)		// (8D8B35, E2) no more orders; those due when an attack ends it still go, below
		return;

	if (openingRunning() && !ai.m_campaignMode && openingAttacked())
		abortOpening();
	if (ai.m_opening < 0)
	{
		ai.m_openingDone = TRUE;
		return;
	}
	const std::vector<RA3AI::OpeningOrder> &orders = personality().openings[ai.m_opening].orders;
	const Real begin = (Real)ai.m_startFrame / LOGICFRAMES_PER_SECOND, now = (Real)frameNow() / LOGICFRAMES_PER_SECOND;
	for (; ai.m_openingStep < (Int)orders.size() && orders[ai.m_openingStep].time + begin <= now; ++ai.m_openingStep)
		sendOpeningOrder( orders[ai.m_openingStep] );
	if (ai.m_openingStep >= (Int)orders.size())
		ai.m_openingDone = TRUE;
}

/// (8D6510) what it builds waits, the earlier order before the later; its deposit goes out of the slush fund, whatever is in it
void RA3AIBuild::sendOpeningOrder( const RA3AI::OpeningOrder &o )
{
	if (o.build != nullptr || o.upgrade != nullptr)
	{
		Item item;
		item.number = m_nextItem++;
		item.what = o.build;
		item.upgrade = o.build != nullptr ? nullptr : o.upgrade;
		item.queue = queueOf( o.build );
		item.fromOpening = TRUE;
		if (item.upgrade != nullptr && listUpgradeOn())		// (8D1620)
			if (const Object *who = researcherOf( item.upgrade ))
				item.producer = who->getID();
		item.priority = OPENING_PRIORITY + (Real)((Int)personality().openings[m_ai.m_opening].orders.size() - m_ai.m_openingStep);
		m_items.push_back( item );
		m_waiting.push_back( item.number );
	}
	if (o.account != RA3AI::ACCOUNT_SLUSH_FUND && o.account >= 0 && o.account < RA3AI::ACCOUNT_COUNT)
	{
		m_accounts[RA3AI::ACCOUNT_SLUSH_FUND].given -= (Real)o.deposit;
		m_accounts[o.account].given += (Real)o.deposit;
	}
}

//-------------------------------------------------------------------------------------------------
// Emergencies
//-------------------------------------------------------------------------------------------------
/// (8D17F0) not while the opening goes on. (Its construction yard in danger: RA3AIEmergency.cpp, which ends the opening)
void RA3AIBuild::updateEmergencies()
{
	if (openingRunning())
		return;
	const RA3AI::Personality &p = personality();
	const Int me = player()->getPlayerIndex();
	m_noYard = FALSE;
	if (p.view.flag( "EmergencyManagerHandleNoConyardAtDifficulty", p.difficulty ) && playerObjectSet( me, SET_CONYARDS ).empty())
	{
		// (8B1150) no yard, no MCV: one is needed
		const ThingTemplate *mcv = m_ai.m_army ? m_ai.m_army->mcv : nullptr;
		m_noYard = TRUE;
		if (mcv != nullptr && playerObjectSet( me, SET_MCVS ).empty() && !inProduction( mcv ) && !isNeeded( mcv ))
			need( mcv );
	}
	if (p.view.flag( "EmergencyManagerHandleNoIncomeAtDifficulty", p.difficulty ))
		updateNoIncome();
}

/** (8CBAF0) no refinery or no harvester, and less than 5000 (or, one of what it needs being on its way, less than that costs and 28): everything
	* that is not for such a time is called off, what the army needs to earn again is needed, and there is less than 100: something is sold */
void RA3AIBuild::updateNoIncome()
{
	const ThingTemplate *first = m_ai.m_army ? m_ai.m_army->primaryThingToBuild : nullptr;
	if (first == nullptr)
		return;
	const Int me = player()->getPlayerIndex();
	Int refineries = 0;
	for (const ObjectID id : playerObjectSet( me, SET_REFINERIES_AND_EGGS ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			refineries += RA3ObjectResourceInfo::of( o->getTemplate() ).getBuildTime() > 0.0f || !RA3WeaponStatuses::isOn( o, "UNPACKING" ) ? 1 : 0;
	const Bool earns = refineries > 0 && !playerObjectSet( me, SET_HARVESTERS ).empty();
	const Bool coming = inProduction( first ) || isNeeded( first );
	const UnsignedInt money = player()->getMoney()->countMoney();
	if (m_noIncome)
	{
		if (earns)
		{
			m_noIncome = FALSE;
			return;
		}
		if (money < 100)
			raiseMoney( 100 );
	}
	else
	{
		if (earns || money >= 5000 || (coming && money >= (UnsignedInt)RA3ObjectResourceInfo::of( first ).calcCost( player(), RA3ObjectResourceInfo::NO_PRODUCER ) + 28))
			return;
		m_noIncome = TRUE;
		cancelUnneeded();
		m_worthTill = 0;
	}
	if (!coming)
		need( first );
}

/// (8946C0) all of its orders, whatever is in a queue and not SKIRMISH_AI_CAN_BUILD_DURING_EMERGENCY_NO_INCOME, and every repair
void RA3AIBuild::cancelUnneeded()
{
	for (Item &i : m_items)
	{
		if (i.state < ITEM_CANCELLED)
			cancel( i );
		i.since = 0;
	}
	for (const Producer &p : m_producers)
	{
		Object *o = TheGameLogic->findObjectByID( p.id );
		RA3ProductionUpdate *pu = o ? RA3ProductionUpdate::upgradeQueueOf( o ) : nullptr;
		const RA3UpgradeTemplate *upgrade = nullptr;
		const ThingTemplate *what = o ? headOf( o, p.queue, &upgrade ) : nullptr;
		if (upgrade != nullptr && pu != nullptr)
			pu->cancelRA3Upgrade( upgrade );
		else if (what != nullptr && !hasKind( what, "SKIRMISH_AI_CAN_BUILD_DURING_EMERGENCY_NO_INCOME" ))
		{
			if (RA3ProjectedBuildabilityInfo::of( what ) != nullptr)
				RA3Orders::aiYardCancel( o, what );
			else if ((pu = RA3ProductionUpdate::queueFor( o, what )) != nullptr)
				for (Int twice = 0; twice < 2; ++twice)		// (518, 6DA800) all of the kind are held; the second takes the last of them off
					pu->hold( what, nullptr, TRUE );
		}
	}
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			if (healthPart( o ) < 1.0f)
				if (RA3RepairUpdate *repair = RA3RepairUpdate::of( o ))
					if (repair->isRepairing())
						repair->toggle();
}

/** (8C0FB0) sold till there is that much, whole groups in this order: its refineries that stand; the power plants (not tech buildings) it can do
	* without, all but one; of the barracks, the war factories and the airfields without aircraft all but the cheapest of each; the tech
	* buildings; last the ones left, an airfield, a barracks, a war factory */
void RA3AIBuild::raiseMoney( Int amount )
{
	const Energy *energy = player()->getEnergy();
	Int made = energy->getProduction(), plants = 0;
	std::vector<Object *> refineries, power, barracks, factories, airfields, tech, spare;
	const std::set<ObjectID> &all = playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES );
	auto sellable = []( const Object *o ) {
		return o != nullptr && !o->isEffectivelyDead() && !o->testStatus( OBJECT_STATUS_SOLD ) && RA3StructureSellUpdate::refundOf( o ) != 0;
	};
	auto unpacks = []( const Object *o ) {
		const RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of( o );
		return u != nullptr && u->isActive();
	};
	for (const ObjectID id : all)
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			plants += hasKind( o->getTemplate(), "FS_POWER" ) && !hasKind( o->getTemplate(), "FS_TECHNOLOGY" ) && !o->isEffectivelyDead() && !o->testStatus( OBJECT_STATUS_SOLD ) ? 1 : 0;
	for (const ObjectID id : all)
	{
		Object *o = TheGameLogic->findObjectByID( id );
		if (!sellable( o ))
			continue;
		const ThingTemplate *t = o->getTemplate();
		if (hasKind( t, "REFINERY" ) && !unpacks( o ))
			refineries.push_back( o );
		else if (hasKind( t, "FS_POWER" ) && !hasKind( t, "FS_TECHNOLOGY" ) && plants > 1 && !unpacks( o ))
		{
			const Int gives = RA3GameObjectTemplate::of( t ).getEnergyProduction();
			if (made - gives >= energy->getConsumption())
			{
				power.push_back( o );
				made -= gives;
				--plants;
			}
		}
		else if (hasKind( t, "FS_AIR_FIELD" ) && (o->getContain() == nullptr || o->getContain()->getContainCount() == 0))
			airfields.push_back( o );
		else if (hasKind( t, "FS_BARRACKS" ))
			barracks.push_back( o );
		else if (hasKind( t, "FS_WAR_FACTORY" ))
			factories.push_back( o );
		else if (hasKind( t, "FS_TECH_CENTER" ) || hasKind( t, "FS_TECHNOLOGY" ))
			tech.push_back( o );
	}
	// (8AA930, 8815C0) what brings most first: the cheapest of each kind is the last, and stays till the end
	const auto dearer = []( const Object *a, const Object *b ) { return RA3StructureSellUpdate::refundOf( a ) > RA3StructureSellUpdate::refundOf( b ); };
	std::vector<Object *> *const kinds[] = {&barracks, &factories, &airfields};
	for (std::vector<Object *> *kind : kinds)
	{
		std::stable_sort( kind->begin(), kind->end(), dearer );
		if (kind->size() > 1)
		{
			spare.insert( spare.end(), kind->begin(), kind->end() - 1 );
			kind->erase( kind->begin(), kind->end() - 1 );
		}
	}
	std::stable_sort( spare.begin(), spare.end(), dearer );
	const std::vector<Object *> *const order[] = {&refineries, &power, &spare, &tech, &airfields, &barracks, &factories};
	for (const std::vector<Object *> *group : order)
		for (Object *o : *group)
		{
			amount -= (Int)RA3StructureSellUpdate::refundOf( o );		// (544D10; 83AFE0: counted, be it sold or not)
			// (8C0FB0, E1) the first three groups at once, by 54E400's own rule alone; only the later ones are asked whether they can be sold (83AFE0).
			// GGC_RA3_AI_RAISE_DIRECT_OLD=1: all of them are
			const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_RAISE_DIRECT_OLD");
			const Bool atOnce = !(old != nullptr && old[0] == '1') && !Sage::tiberiumGame() && (group == &refineries || group == &power || group == &spare);
			if (atOnce || TheBuildAssistant->isSellable( o ))
				TheBuildAssistant->sellObject( o );
			if (amount <= 0)
				return;
		}
}

/// (894D10) whatever is hurt is repaired, all the time, but not without an income
void RA3AIBuild::updateRepairs()
{
	if (!m_ai.m_useRepairs || m_noIncome || !personality().repairBuildings)
		return;
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ))
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		if (o == nullptr || healthPart( o ) >= 1.0f || hasKind( o->getTemplate(), "CANT_TOGGLE_POWER" ))
			continue;
		RA3RepairUpdate *repair = RA3RepairUpdate::of( o );
		if (repair != nullptr && !repair->isRepairing())
			repair->toggle();
	}
}

//-------------------------------------------------------------------------------------------------
/// a script gives it another personality: its states, its budget and its opening are new
void RA3AIBuild::personalityChanged()
{
	m_stateScores.clear();
	for (auto &worth : m_worth)
		worth.clear();
	m_budgetApplied = -1;
	abortOpening();
	restartOpening();
}

//-------------------------------------------------------------------------------------------------
// The save
//-------------------------------------------------------------------------------------------------
namespace
{
void xferThing( Xfer *xfer, const ThingTemplate *&t )
{
	AsciiString name = t ? t->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &name );
	if (xfer->getXferMode() == XFER_LOAD)
		t = name.isEmpty() ? nullptr : TheThingFactory->findTemplate( name, FALSE );
}

void xferUpgrade( Xfer *xfer, const RA3UpgradeTemplate *&u )
{
	AsciiString name = u ? u->getUpgradeName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &name );
	if (xfer->getXferMode() == XFER_LOAD)
		u = name.isEmpty() ? nullptr : TheRA3UpgradeCenter->findUpgrade( name );
}

/// how many there are, and one more for each when they are read
template <class List>
Int xferCount( Xfer *xfer, List &list )
{
	Int n = (Int)list.size();
	xfer->xferInt( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		list.clear();
	return n;
}

template <class T, class One>
void xferVector( Xfer *xfer, std::vector<T> &list, One one )
{
	const Int n = xferCount( xfer, list );
	list.resize( n );
	for (T &item : list)
		one( item );
}

/// a map's or a set's entries, as pairs
template <class K, class V, class One>
void xferMap( Xfer *xfer, std::map<K, V> &map, One one )
{
	std::vector<std::pair<K, V> > list( map.begin(), map.end() );
	xferVector( xfer, list, one );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		map.clear();
		map.insert( list.begin(), list.end() );
	}
}

template <class K, class One>
void xferSet( Xfer *xfer, std::set<K> &set, One one )
{
	std::vector<K> list( set.begin(), set.end() );
	xferVector( xfer, list, one );
	if (xfer->getXferMode() == XFER_LOAD)
		set = std::set<K>( list.begin(), list.end() );
}
}

/// (the AI's version 13) all but what was worked out this second
void RA3AIBuild::xfer( Xfer *xfer )
{
	const auto id = [xfer]( ObjectID &i ) { xfer->xferObjectID( &i ); };
	const auto number = [xfer]( UnsignedInt &n ) { xfer->xferUnsignedInt( &n ); };
	const auto thing = [xfer]( const ThingTemplate *&t ) { xferThing( xfer, t ); };
	const auto counted = [xfer]( std::pair<const ThingTemplate *, Int> &c ) {
		xferThing( xfer, c.first );
		xfer->xferInt( &c.second );
	};
	const auto pairOfIds = [xfer]( std::pair<ObjectID, ObjectID> &p ) {
		xfer->xferObjectID( &p.first );
		xfer->xferObjectID( &p.second );
	};

	for (Account &a : m_accounts)
	{
		xfer->xferReal( &a.share );
		xfer->xferReal( &a.spent );
		xfer->xferReal( &a.given );
		xferVector( xfer, a.claims, [xfer]( Claim &c ) {
			xfer->xferObjectID( &c.producer );
			xfer->xferInt( &c.queue );
			xfer->xferReal( &c.left );
			xfer->xferReal( &c.rate );
			xfer->xferReal( &c.time ); } );
	}
	xfer->xferInt( &m_budgetApplied );
	xfer->xferUnsignedInt( &m_cash );
	xfer->xferUnsignedInt( &m_paidSince );

	xferVector( xfer, m_producers, [xfer]( Producer &p ) {
		xfer->xferObjectID( &p.id );
		xfer->xferInt( &p.queue );
		xfer->xferInt( &p.timer );
		xfer->xferBool( &p.busy );
		xfer->xferBool( &p.asked ); } );
	xfer->xferBool( &m_producersChanged );
	xferVector( xfer, m_stateScores, [xfer]( Real &s ) { xfer->xferReal( &s ); } );
	xfer->xferReal( &m_dice );
	xferVector( xfer, m_needed, thing );

	xferMap( xfer, m_efficiency, [xfer]( std::pair<UnsignedInt, std::pair<const ThingTemplate *, Real> > &e ) {
		xfer->xferUnsignedInt( &e.first );
		xferThing( xfer, e.second.first );
		xfer->xferReal( &e.second.second ); } );
	xferVector( xfer, m_toRate, thing );
	xfer->xferUnsignedInt( &m_lastRated );
	xferMap( xfer, m_kills, counted );
	xferMap( xfer, m_losses, counted );
	xferSet( xfer, m_built, thing );
	xfer->xferReal( &m_destroyedWorth );
	xfer->xferReal( &m_lostWorth );

	xferVector( xfer, m_items, [xfer, number]( Item &i ) {
		xfer->xferUnsignedInt( &i.number );
		xferThing( xfer, i.what );
		xferUpgrade( xfer, i.upgrade );
		xfer->xferReal( &i.priority );
		xfer->xferObjectID( &i.producer );
		xfer->xferInt( &i.queue );
		xfer->xferInt( &i.state );
		xfer->xferUnsignedInt( &i.since );
		xfer->xferBool( &i.fromOpening );
		if (xfer->getXferMode() == XFER_LOAD)
			i.tabled = i.fromOpening;
		xferVector( xfer, i.bases, number );
		xfer->xferInt( &i.tries );
		xfer->xferInt( &i.base );
		xfer->xferBool( &i.placed );
		xfer->xferCoord3D( &i.at );
		xfer->xferReal( &i.angle ); } );
	xferVector( xfer, m_waiting, number );
	xferVector( xfer, m_begun, number );
	xferSet( xfer, m_yardTaken, [xfer]( std::pair<ObjectID, Int> &y ) {
		xfer->xferObjectID( &y.first );
		xfer->xferInt( &y.second ); } );
	xfer->xferUnsignedInt( &m_nextItem );
	xfer->xferUnsignedInt( &m_openingNext );
	xfer->xferBool( &m_noIncome );
	xfer->xferBool( &m_noYard );

	xferVector( xfer, m_bases, [xfer, id]( Base &b ) {
		xfer->xferUnsignedInt( &b.number );
		xfer->xferObjectID( &b.seat );
		xfer->xferCoord3D( &b.at );
		xfer->xferCoord3D( &b.ahead );
		xfer->xferUnsignedInt( &b.flags );
		xferVector( xfer, b.buildings, id );
		xfer->xferUnsignedInt( &b.underAttackTill );
		xfer->xferUnsignedInt( &b.enemiesNext );
		xfer->xferUnsignedInt( &b.attackNext ); } );
	xferVector( xfer, m_known, id );
	xferVector( xfer, m_loneDefenses, id );
	xfer->xferUnsignedInt( &m_nextBase );
	xfer->xferUnsignedInt( &m_basesNext );
	Int scripted = (Int)m_scriptedDone;
	xfer->xferInt( &scripted );
	m_scriptedDone = (size_t)scripted;
	xfer->xferInt( &m_cleanUp );

	xferVector( xfer, m_nodes, id );
	xfer->xferBool( &m_nodesFound );
	xferMap( xfer, m_refineries, pairOfIds );
	std::map<ObjectID, ObjectID> none;		// (the harvesters' mines, until part 4)
	xferMap( xfer, none, pairOfIds );
	xferSet( xfer, m_harvesters, id );
	xferMap( xfer, m_refineryDone, [xfer]( std::pair<ObjectID, UnsignedInt> &r ) {
		xfer->xferObjectID( &r.first );
		xfer->xferUnsignedInt( &r.second ); } );
	xfer->xferUnsignedInt( &m_refineryFrame );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_worthTill = 0;
		for (auto &worth : m_worth)
			worth.clear();
	}
}

/// (the accounts are in the AI's own)
void RA3AIBuild::crc( Xfer *xfer )
{
	xfer->xferUnsignedInt( &m_nextItem );
	for (Item &i : m_items)
		xfer->xferInt( &i.state );
	for (Base &b : m_bases)
		xfer->xferUnsignedInt( &b.flags );
	Int needed = (Int)m_needed.size();
	xfer->xferInt( &needed );
	xfer->xferBool( &m_noIncome );
}
