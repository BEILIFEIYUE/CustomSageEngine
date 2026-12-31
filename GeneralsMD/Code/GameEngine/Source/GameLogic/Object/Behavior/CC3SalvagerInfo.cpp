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
// CC3SalvagerInfo.cpp -- Kane's Wrath 1.02 kill/unit-cost bounty recycling aura
// (Eradicator Hexapod: AlienEradicatorHexapod, Reaper17EradicatorHexapod,
// Traveler59EradicatorHexapod).
//
// Retail KW 1.02 IDA evidence:
// - ModuleHandler: 0x006A3987 (asset 0xB47C1AC1, sizeof 0x14 = 20)
// - Constructor / Destructor: 0x005EB4C7, 0x005EB4D7 / 0x005FB64F
// - BehaviorModule+16 slot [49] (+0xC4): 0x0062B80D (asSalvagerInfo)
// - Object::findSalvagerInfo: 0x005F6969
// - Object::scoreTheKill: 0x00661DAD..0x00661FD7:
//   * Resolves whoScores (0x00661DCA, PASS_EXPERIENCE_TO_PRODUCER bit 220).
//   * Rejects CLONED victim (bit 73, 0x00661E07) and raw IGNORED_IN_GUI (bit 49, 0x00661E19).
//   * Requires killer & victim ENEMIES (0x00661EC2), killerPlayer != victimPlayer, killerPlayer != nullptr.
//   * Requires victim ObjectStatus bit 107 SUICIDE_BOMBER_HAS_TARGET (0x00661F66, [victim+0x88] & 0x800),
//     applied by AttributeModifierAuraUpdate (AttributeModifier_Recyclotron, TargetEnemy="true").
//   * Scans PartitionManager within 450.0f (flt_A81A4C) FROM_CENTER_2D for KINDOF_SALVAGER (bit 21);
//     iterates ALL non-CLONED salvagers in range (multiple Hexapods each receive payout).
// - Player::doSalvage: 0x004ACC63:
//   * Rejects UNDER_CONSTRUCTION victim (bit 2, [victim+0x7C] & 4).
//   * 2D center-to-center distance check: dx*dx + dy*dy <= SalvageRadius * SalvageRadius.
//   * Base value via 0x0060AD15: BountyValue (+0x388) if UseBountyNotUnitCost else
//     (KINDOF_HORDE ? 0 : BuildCost (+0x3A0)), scaled by (1 + curXP / reqXP) for KINDOF_HERO.
//   * Exact ceiling rounding: amount = (uint32_t)ceil((double)pct * (double)baseValue) (0x004ACD08).
//   * Deposits cash with deposit sound & scorekeeper income (0x004AC5E6, type 6, playSound=1)
//     and notifies GlobalBonusObserver (0x0074D932 -> InGameUI::Tactical::UIImpl 0x007F1DB6)
//     to display floating "+$%d" over the salvager object.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3SalvagerInfo.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ExperienceLevelTemplate.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace
{
/// KW 1.02 flt_A81A4C = 450.0f (matches GlobalDefines.xml Hexapod_Recycler_Radius = 450)
const Real kMaxSalvagePartitionScanRadius = 450.0f;

Int lookupTemplateBountyValue( const ThingTemplate *tt )
{
	if (tt == nullptr)
		return 0;
	static std::map<const ThingTemplate *, Int> s_bountyCache;
	const auto it = s_bountyCache.find( tt );
	if (it != s_bountyCache.end())
		return it->second;
	Int bounty = 0;
	SageAssetManager *mgr = SageAssetManager::forEngineName( tt->getName().str() );
	if (mgr != nullptr)
	{
		Sage::ScopedGame sg( mgr->game() );
		const Sage::Asset *go = mgr->find( "GameObject", Sage::dataObjectName( tt->getName().str() ).c_str() );
		if (go != nullptr && go->data != nullptr)
			bounty = (Int)Sage::TokenObject::root( *go ).getInt( "BountyValue", 0 );
	}
	s_bountyCache[tt] = bounty;
	return bounty;
}
} // namespace

// ================================================================================================
// CC3SalvagerInfoModuleData
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3SalvagerInfoModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	BehaviorModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "SalvageRadius", INI::parseReal, nullptr, offsetof( CC3SalvagerInfoModuleData, m_salvageRadius ) },
		{ "PercentageOfBountyRecycled", CC3SalvagerInfoModuleData::parsePercentage, nullptr, offsetof( CC3SalvagerInfoModuleData, m_percentageOfBountyRecycled ) },
		{ "UseBountyNotUnitCost", INI::parseBool, nullptr, offsetof( CC3SalvagerInfoModuleData, m_useBountyNotUnitCost ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
/** Accepts either a percentage token with '%' (e.g. "20%" -> 0.20f) or a fraction (e.g. "0.2" -> 0.20f). */
void CC3SalvagerInfoModuleData::parsePercentage( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const char *tok = ini->getNextToken();
	Real val = 1.0f;
	if (tok != nullptr && strchr( tok, '%' ) != nullptr)
		val = INI::scanPercentToReal( tok );
	else if (tok != nullptr)
		val = INI::scanReal( tok );
	*static_cast<Real *>( store ) = val;
}

// ================================================================================================
// CC3SalvagerInfo
// ================================================================================================

//-------------------------------------------------------------------------------------------------
CC3SalvagerInfo::CC3SalvagerInfo( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3SalvagerInfo::~CC3SalvagerInfo()
{
}

//-------------------------------------------------------------------------------------------------
Bool CC3SalvagerInfo::kwSalvagerInfoOn()
{
	if (!Sage::tiberiumGame())
		return FALSE;
	const char *old = CSE_LOGIC_ENV( "CSE_KW_SALVAGER_INFO_OLD" );
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x005F6969 -> BehaviorModule+16 slot [49] (+0xC4 = 0x0062B80D) */
CC3SalvagerInfo *CC3SalvagerInfo::of( const Object *obj )
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY( "CC3SalvagerInfo" );
	for (BehaviorModule *const *m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<CC3SalvagerInfo *>( *m );
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0060AD15 (Object::getSalvageOrRefundValue) */
UnsignedInt CC3SalvagerInfo::calcSalvageBaseValue( const Object *victim, Bool useBountyNotUnitCost )
{
	if (victim == nullptr || victim->getTemplate() == nullptr)
		return 0u;

	const ThingTemplate *vt = victim->getTemplate();
	const RA3ObjectExtension *victimExt = RA3ObjectExtension::get( victim );
	UnsignedInt baseValue = 0u;

	if (useBountyNotUnitCost)
	{
		const Int bounty = lookupTemplateBountyValue( vt );
		baseValue = bounty > 0 ? (UnsignedInt)bounty : 0u;
	}
	else
	{
		// KW 1.02 0x0060AD2A: KINDOF_HORDE (bit 111) returns 0 (individual squad members pay their own BuildCost)
		const Bool isHorde = RA3GameObjectTemplate::of( vt ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "HORDE" ) ) ||
			RA3GameObjectTemplate::isNamedKindOf( vt, "HORDE" ) || (victimExt != nullptr && victimExt->isSquad());
		if (!isHorde)
		{
			Int cost = RA3ObjectResourceInfo::of( vt ).getBuildCost();
			if (cost <= 0)
				cost = vt->friend_getBuildCost();
			baseValue = cost > 0 ? (UnsignedInt)cost : 0u;
		}
	}

	// KW 1.02 0x0060AD48..0x0060AD9A: KINDOF_HERO (bit 92) scales value by (1.0 + curXP / reqXP)
	if (baseValue > 0u && (RA3GameObjectTemplate::of( vt ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "HERO" ) ) ||
	    RA3GameObjectTemplate::isNamedKindOf( vt, "HERO" )))
	{
		const RA3ExperienceTracker *xp = RA3ObjectExtension::experienceTracker( victim );
		if (xp != nullptr && xp->getCurrentExperience() > 0 && TheRA3ExperienceLevelStore != nullptr)
		{
			const RA3ExperienceLevelTemplate *lvl = TheRA3ExperienceLevelStore->findNextLevel(
				vt, xp->getCurrentRank(), RA3ExperienceLevelStore::isCurrentGameSinglePlayer() );
			if (lvl != nullptr && lvl->getRequiredExperience() > 0)
			{
				const double scale = 1.0 + (double)xp->getCurrentExperience() / (double)lvl->getRequiredExperience();
				baseValue = (UnsignedInt)(scale * (double)baseValue);
			}
		}
	}

	return baseValue;
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x004ACC63 (Player::doSalvage) */
void CC3SalvagerInfo::doSalvageForObject( Player *salvagerOwner, Object *salvager, const Object *victim )
{
	if (!kwSalvagerInfoOn() || salvagerOwner == nullptr || salvager == nullptr || victim == nullptr)
		return;

	// KW 1.02 0x004ACC82: [victim+0x7C] & 4 (OBJECT_STATUS_UNDER_CONSTRUCTION, bit 2)
	if (victim->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		return;

	const CC3SalvagerInfo *info = CC3SalvagerInfo::of( salvager );
	if (info == nullptr)
		return;

	// KW 1.02 0x004ACCA2..0x004ACCDA: exact 2D center-to-center distance <= SalvageRadius
	const Coord3D *sPos = salvager->getPosition();
	const Coord3D *vPos = victim->getPosition();
	const Real dx = sPos->x - vPos->x;
	const Real dy = sPos->y - vPos->y;
	const Real radius = info->getSalvageRadius();
	if (dx * dx + dy * dy > radius * radius)
		return;

	const UnsignedInt baseValue = calcSalvageBaseValue( victim, info->useBountyNotUnitCost() );
	const double rawAmount = (double)info->getPercentageOfBountyRecycled() * (double)baseValue;
	if (rawAmount <= 0.0)
		return;

	// KW 1.02 0x004ACD08: exact ceiling rounding via _ceil
	const UnsignedInt amount = (UnsignedInt)ceil( rawAmount );
	if (amount == 0u)
		return;

	// KW 1.02 0x004ACD87 -> 0x004AC5E6 (type 6, playSound=1) & 0x0074D932 -> 0x007F1DB6 (floating "+$%d" over salvager)
	if (RA3Player::of( salvagerOwner ) != nullptr)
		RA3Player::gain( salvagerOwner, amount, TRUE, TRUE );
	else if (Money *purse = salvagerOwner->getMoney())
		purse->deposit( amount, TRUE );

	RA3InGameUI::addCashFloatingText( salvager, (Int)amount, salvagerOwner );
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x00661DAD..0x00661FD7 (Object::scoreTheKill -> salvage scan) */
void CC3SalvagerInfo::onObjectScoredKill( const Object *killer, const Object *victim )
{
	if (!kwSalvagerInfoOn() || killer == nullptr || victim == nullptr || ThePartitionManager == nullptr)
		return;

	// KW 1.02 0x00661DCA: resolve producer chain for PASS_EXPERIENCE_TO_PRODUCER (bit 220)
	const RA3ObjectExtension *killerExt = RA3ObjectExtension::get( killer );
	const Object *who = killerExt != nullptr ? killerExt->whoScores() : killer;
	if (who == nullptr)
		return;

	// KW 1.02 0x00661E07: CLONED victims (status bit 73) never award salvage
	if (RA3WeaponStatuses::isOn( victim, "CLONED" ))
		return;

	// KW 1.02 0x00661E19: raw XML IGNORED_IN_GUI victims do not score (note CustomSageEngine synthetically sets
	// engine KINDOF_IGNORED_IN_GUI on squad members, which do NOT have IGNORED_IN_GUI in retail KW XML)
	const RA3ObjectExtension *victimExt = RA3ObjectExtension::get( victim );
	const Bool isSquadMember = victimExt != nullptr && victimExt->isSquadMember();
	const ThingTemplate *vTmpl = victim->getTemplate();
	if ((vTmpl != nullptr && RA3GameObjectTemplate::of( vTmpl ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "IGNORED_IN_GUI" ) )) ||
	    RA3GameObjectTemplate::isNamedKindOf( vTmpl, "IGNORED_IN_GUI" ) ||
	    (victim->isKindOf( KINDOF_IGNORED_IN_GUI ) && !isSquadMember))
		return;

	// KW 1.02 0x00661EC2..0x00661EEF: killer and victim must be ENEMIES owned by distinct non-null players
	const Player *killerPlayer = who->getControllingPlayer();
	const Player *victimPlayer = victim->getControllingPlayer();
	if (killerPlayer == nullptr || victimPlayer == nullptr || killerPlayer == victimPlayer)
		return;
	if (who->getRelationship( victim ) != ENEMIES)
		return;

	// KW 1.02 0x00661F66: [victim+0x88] & 0x800 (ObjectStatus bit 107 SUICIDE_BOMBER_HAS_TARGET,
	// applied by Eradicator Hexapod's AttributeModifier_Recyclotron enemy aura)
	if (!RA3WeaponStatuses::isOn( victim, "SUICIDE_BOMBER_HAS_TARGET" ))
		return;

	// KW 1.02 0x00661F73..0x00661FD7: scan all objects within 450.0f FROM_CENTER_2D for non-CLONED SALVAGERs
	PartitionFilterAlive aliveFilter;
	PartitionFilter *filters[] = { &aliveFilter, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
		victim->getPosition(), kMaxSalvagePartitionScanRadius, FROM_CENTER_2D, filters );
	MemoryPoolObjectHolder hold( iter );

	for (Object *salvager = iter->first(); salvager != nullptr; salvager = iter->next())
	{
		if (salvager->isDestroyed() || RA3WeaponStatuses::isOn( salvager, "CLONED" ))
			continue;
		const ThingTemplate *sTmpl = salvager->getTemplate();
		if (!(sTmpl != nullptr && RA3GameObjectTemplate::of( sTmpl ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "SALVAGER" ) )) &&
		    !RA3GameObjectTemplate::isNamedKindOf( sTmpl, "SALVAGER" ) &&
		    CC3SalvagerInfo::of( salvager ) == nullptr)
			continue;
		Player *salvagerOwner = salvager->getControllingPlayer();
		if (salvagerOwner != nullptr)
			doSalvageForObject( salvagerOwner, salvager, victim );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SalvagerInfo::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (passive data/interface module, sizeof 0x14 in KW 1.02) */
//-------------------------------------------------------------------------------------------------
void CC3SalvagerInfo::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3SalvagerInfo::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
