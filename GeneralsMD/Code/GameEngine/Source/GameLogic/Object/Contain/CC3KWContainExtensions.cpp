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
// CC3KWContainExtensions.cpp -- Kane's Wrath 1.02 field extensions and runtime
// helpers for OpenContain, SlaughterHordeContain, TransportContain,
// HordeTransportContain, StatusBitsUpgrade, and HordeContain.
//
// Retail KW 1.02 IDA E1/E2 evidence summary:
// - OpenContain::grantUpgradeContainerOnContain: 0x0063F4D9 (vt0[34] +0x88)
// - OpenContain::getContainCount: 0x006115BB (vt40[81] +0x144, max(size, +0x5C))
// - OpenContain::getObjectStatusOfContained: 0x006336E2 (vt40[51] +0xCC)
// - OpenContain::addToContain (@ModelConditionsWhenNotEmpty set): 0x00666FC6 (+0x0066702B)
// - OpenContain::removeFromContainInternal (@ModelConditionsWhenNotEmpty clear): 0x006671D0 (+0x00667202)
// - OpenContain::xfer (version >= 2 serializes +0x5C m_numUpgradesGranted): 0x0067596E (+0x00675DD1)
// - SlaughterHordeContain::onSlaughter: 0x0068CAF6, refund query: 0x0060AD15(obj, 1 -> +0x388 RefundValue)
// - TransportContain::getContainMax (<TransportContainUpgradeOverride>): 0x0063372E (vt40[35] +0x8C)
// - Object::hasUpgradeOrPlayerUpgrade: 0x0062EC74
// - StatusBitsUpgrade::upgradeImplementation (@ApplyToContained): 0x0065DF27 (vt0[20] +0x50)
// - StatusBitsUpgrade::undoUpgrade (@ApplyToContained): 0x0065DFB8 (vt20[9] +0x24)
// - HordeContain::triggerOnDeathBehaviors (<OnDeathBehavior>): 0x00673B88 (from 0x0068C2AB @ 0x0068C4C6)
// - HordeContain::onBuildComplete (@ExitBannerCarrierWithHorde): 0x0068141F
// - HordeContain::exitBannerCarrierViaFactory: 0x00625AFE
// - HordeContain::makeBannerCarrier (no 5s fade-in when ExitBannerCarrierWithHorde): 0x0069BAF2 (+0x0069BD25)
// - HordeContain::update (<WiggleBehavior> phase += WiggleFrequency): 0x0069364F (+0x006937E4)
// - HordeContain::getFormationSpot (<WiggleBehavior> moving head & idle damped sine): 0x00652891
// - HordeContain::isBannerCarrier: 0x005FD801
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3KWContainExtensions.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/RA3InGameUI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3SlaughterHordeContain.h"
#include "GameLogic/Module/RA3StatusBitsUpgrade.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace
{
const Real kDefaultMechapedeSpacing = 18.0f;
// KW 1.02 0x00652A23: ds:dword_A28F9C = 0x3EA8F5C3
const Real kKWIdleWiggleDampingSlot0 = 0.33000001f;
// KW 1.02 0x00652A36: ds:dword_A7D13C = 0x3F28F5C3
const Real kKWIdleWiggleDampingSlot1 = 0.66000003f;

void splitCommaTokens( const char *csv, std::vector<AsciiString> &out )
{
	out.clear();
	if (csv == nullptr || csv[0] == '\0' || _stricmp( csv, "NONE" ) == 0 || strcmp( csv, "-" ) == 0)
		return;
	const char *p = csv;
	while (*p != '\0')
	{
		const char *comma = strchr( p, ',' );
		const size_t len = (comma != nullptr) ? (size_t)(comma - p) : strlen( p );
		if (len > 0)
		{
			std::string item( p, len );
			if (_stricmp( item.c_str(), "NONE" ) != 0 && item != "-")
				out.push_back( AsciiString( item.c_str() ) );
		}
		if (comma == nullptr)
			break;
		p = comma + 1;
	}
}

std::string collectRemainingIniTokens( INI *ini )
{
	std::string joined;
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (!joined.empty())
			joined += ' ';
		joined += tok;
	}
	return joined;
}

Coord3D rotateLocalOffset2D( const Coord3D &origin, const Coord2D &offset, Real heading )
{
	const Real c = Cos( heading );
	const Real s = Sin( heading );
	Coord3D out = origin;
	out.x += c * offset.x - s * offset.y;
	out.y += s * offset.x + c * offset.y;
	if (TheTerrainLogic != nullptr)
		out.z = TheTerrainLogic->getGroundHeight( out.x, out.y );
	return out;
}

Real distance2DPoints( const Coord3D &a, const Coord3D &b )
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return sqrtf( dx * dx + dy * dy );
}

Real normalizeAngleRad( Real angle )
{
	while (angle > PI)
		angle -= TWO_PI;
	while (angle < -PI)
		angle += TWO_PI;
	return angle;
}

Bool objectHasNamedStatus( const Object *obj, const AsciiString &statusName )
{
	if (obj == nullptr || statusName.isEmpty())
		return FALSE;
	return RA3WeaponStatuses::has( obj, statusName.str() );
}

void addUniqueTarget( std::vector<Object *> &targets, Object *obj )
{
	if (obj == nullptr || obj->isDestroyed())
		return;
	if (std::find( targets.begin(), targets.end(), obj ) == targets.end())
		targets.push_back( obj );
}

void collectContainedTargets( ContainModuleInterface *contain, std::vector<Object *> &outTargets )
{
	outTargets.clear();
	if (contain == nullptr || contain->getContainedItemsList() == nullptr)
		return;
	const ContainedItemsList &items = *contain->getContainedItemsList();
	for (Object *rider : items)
	{
		addUniqueTarget( outTargets, rider );
		if (RA3HordeContain *horde = RA3HordeContain::of( rider ))
		{
			const Int count = horde->getMemberCount();
			for (Int i = 0; i < count; ++i)
			{
				Object *member = TheGameLogic ? TheGameLogic->findObjectByID( horde->getMember( i ) ) : nullptr;
				if (member != nullptr && !member->isEffectivelyDead())
					addUniqueTarget( outTargets, member );
			}
		}
	}
}

void refundTiberiumSlaughterValue( Object *container, Object *enteringObj, Real cashBackPercent )
{
	if (container == nullptr || enteringObj == nullptr || enteringObj->getTemplate() == nullptr)
		return;
	Player *owner = enteringObj->getControllingPlayer();
	if (owner == nullptr)
		return;
	// KW 1.02 0x0068CAF6 -> 0x0060AD15(enteringObj, /*useCustomRefund=*/ 1):
	// reads [ThingTemplate + 0x388] = RefundValue (0 on all KW infantry), NOT BuildCost (+0x3A0).
	const Int refundBase = (Int)RA3ObjectResourceInfo::of( enteringObj->getTemplate() ).getRefundValue();
	if (refundBase <= 0 || cashBackPercent <= 0.0f)
		return;

	Real back = (Real)(Int)ceilf( (Real)refundBase * cashBackPercent );
	if (owner->getMoney() != nullptr)
	{
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( container ))
		{
			Real prodMult = 1.0f;
			if (pool->fold( SageAttributeModifierPool::PRODUCTION, prodMult ))
				back *= prodMult;
		}
		const Int cash = (Int)ceilf( back );
		if (cash > 0)
		{
			RA3Player::gain( owner, (UnsignedInt)cash, TRUE, FALSE );
			if (TheInGameUI != nullptr)
				RA3InGameUI::addCashFloatingText( container, cash, owner, RA3InGameUI::CASH_ABOUT, enteringObj );
		}
	}
	const Int experience = (Int)ceilf( back );
	RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker( container );
	if (experience > 0 && tracker != nullptr && tracker->isAcceptingExperiencePoints())
		tracker->addExperiencePoints( experience, TRUE );
}

void hideAndDestroySlaughteredUnit( Object *unit )
{
	if (unit == nullptr || unit->isDestroyed())
		return;
	if (Drawable *draw = unit->getDrawable())
		draw->setDrawableHidden( TRUE );
	if (unit->getBodyModule() != nullptr && !unit->isEffectivelyDead())
		unit->kill( DAMAGE_UNRESISTABLE, DEATH_EXTRA_7 );
	if (TheGameLogic != nullptr)
		TheGameLogic->destroyObject( unit );
}
} // namespace

// ================================================================================================
// Pre-registered Logic Switch Gates
// ================================================================================================

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::kwContainUpgradeOn()
{
	if (!Sage::tiberiumGame())
		return FALSE;
	const char *old = CSE_LOGIC_ENV( "CSE_KW_CONTAIN_UPGRADE_OLD" );
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::kwStatusContainedOn()
{
	if (!Sage::tiberiumGame())
		return FALSE;
	const char *old = CSE_LOGIC_ENV( "CSE_KW_STATUS_CONTAINED_OLD" );
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::kwHordeExtOn()
{
	if (!Sage::tiberiumGame())
		return FALSE;
	const char *old = CSE_LOGIC_ENV( "CSE_KW_HORDE_EXT_OLD" );
	return !(old != nullptr && old[0] == '1');
}

// ================================================================================================
// INI FieldParse Callbacks
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/** Syntax: KWUpgradeOnContain = <ID|-> <Upgrade1,Upgrade2,...> [FilterTokens...] */
void CC3KWContainExtensions::parseUpgradeContainerOnContain( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const char *idTok = ini->getNextTokenOrNull();
	const char *upgTok = ini->getNextTokenOrNull();
	if (idTok == nullptr || upgTok == nullptr)
		return;

	KWUpgradeContainerOnContainSpec spec;
	if (strcmp( idTok, "-" ) != 0)
		spec.m_id = idTok;
	splitCommaTokens( upgTok, spec.m_upgradeNames );

	const std::string filterStr = collectRemainingIniTokens( ini );
	if (!filterStr.empty() && _stricmp( filterStr.c_str(), "NONE" ) != 0)
	{
		WeaponObjectFilter filter;
		filter.parseString( filterStr.c_str() );
		if (filter.isSet())
			spec.m_unitFilters.push_back( std::move( filter ) );
	}

	static_cast<std::vector<KWUpgradeContainerOnContainSpec> *>( store )->push_back( std::move( spec ) );
}

//-------------------------------------------------------------------------------------------------
/** Syntax: KWUpgradeOnContainFilter = <FilterTokens...> */
void CC3KWContainExtensions::parseUpgradeContainerOnContainFilter( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	auto *specs = static_cast<std::vector<KWUpgradeContainerOnContainSpec> *>( store );
	const std::string filterStr = collectRemainingIniTokens( ini );
	if (specs->empty() || filterStr.empty())
		return;
	WeaponObjectFilter filter;
	filter.parseString( filterStr.c_str() );
	if (filter.isSet())
		specs->back().m_unitFilters.push_back( std::move( filter ) );
}

//-------------------------------------------------------------------------------------------------
/** Syntax: KWOpenContainUpgradeOverride = <UpgradeName> [Status1 Status2 ... | NONE] */
void CC3KWContainExtensions::parseOpenContainUpgradeOverride( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const char *upgTok = ini->getNextTokenOrNull();
	if (upgTok == nullptr)
		return;
	auto *spec = static_cast<KWOpenContainUpgradeOverrideSpec *>( store );
	spec->m_upgradeTriggeredBy = upgTok;
	spec->m_statusOfContained.clear();
	spec->m_hasOverride = TRUE;
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (_stricmp( tok, "NONE" ) != 0)
			spec->m_statusOfContained.push_back( AsciiString( tok ) );
	}
}

//-------------------------------------------------------------------------------------------------
/** Syntax: KWTransportUpgradeOverride = <UpgradeName> <AdditionalSlots> */
void CC3KWContainExtensions::parseTransportUpgradeOverride( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const char *upgTok = ini->getNextTokenOrNull();
	const char *slotsTok = ini->getNextTokenOrNull();
	if (upgTok == nullptr || slotsTok == nullptr)
		return;
	auto *spec = static_cast<KWTransportUpgradeOverrideSpec *>( store );
	spec->m_upgradeTriggeredBy = upgTok;
	spec->m_additionalSlots = INI::scanInt( slotsTok );
}

//-------------------------------------------------------------------------------------------------
/** Syntax: OnDeathBehavior = <Status1,Status2|NONE> <OCL1,OCL2,...> */
void CC3KWContainExtensions::parseHordeOnDeathBehavior( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const char *statusTok = ini->getNextTokenOrNull();
	const char *oclTok = ini->getNextTokenOrNull();
	if (statusTok == nullptr || oclTok == nullptr)
		return;
	KWHordeOnDeathBehaviorSpec spec;
	splitCommaTokens( statusTok, spec.m_requiredStatus );
	splitCommaTokens( oclTok, spec.m_oclNames );
	if (!spec.m_oclNames.empty())
		static_cast<std::vector<KWHordeOnDeathBehaviorSpec> *>( store )->push_back( std::move( spec ) );
}

//-------------------------------------------------------------------------------------------------
/** Syntax: WiggleBehavior = <WiggleAmplitude> <WiggleFrequency> <WiggleIdleAmplitude> <WiggleIdleFrequency> */
void CC3KWContainExtensions::parseHordeWiggleBehavior( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	const char *ampTok = ini->getNextTokenOrNull();
	const char *freqTok = ini->getNextTokenOrNull();
	const char *idleAmpTok = ini->getNextTokenOrNull();
	const char *idleFreqTok = ini->getNextTokenOrNull();
	if (ampTok == nullptr || freqTok == nullptr || idleAmpTok == nullptr || idleFreqTok == nullptr)
		return;
	auto *spec = static_cast<KWHordeWiggleSpec *>( store );
	spec->m_wiggleAmplitude = INI::scanReal( ampTok );
	spec->m_wiggleFrequency = INI::scanReal( freqTok );
	spec->m_wiggleIdleAmplitude = INI::scanReal( idleAmpTok );
	spec->m_wiggleIdleFrequency = INI::scanReal( idleFreqTok );
	spec->m_enabled = TRUE;
}

// ================================================================================================
// Shared Upgrade Query (KW 1.02 0x0062EC74)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0062EC74: returns TRUE if obj's controlling player OR obj itself has upgradeName. */
Bool CC3KWContainExtensions::hasTriggerUpgrade( const Object *obj, const AsciiString &upgradeName )
{
	if (obj == nullptr || upgradeName.isEmpty())
		return FALSE;

	if (TheRA3UpgradeCenter != nullptr)
	{
		if (const RA3UpgradeTemplate *ra3Upg = TheRA3UpgradeCenter->findUpgrade( upgradeName ))
		{
			if (const RA3Player *ra3Player = RA3Player::of( obj->getControllingPlayer() ))
			{
				if (ra3Player->hasRA3UpgradeComplete( ra3Upg ))
					return TRUE;
			}
			if (RA3ObjectExtension::hasUpgrade( obj, ra3Upg ))
				return TRUE;
		}
	}

	if (TheUpgradeCenter != nullptr)
	{
		if (const UpgradeTemplate *zhUpg = TheUpgradeCenter->findUpgrade( upgradeName ))
		{
			if (const Player *player = obj->getControllingPlayer())
			{
				if (player->hasUpgradeComplete( zhUpg ))
					return TRUE;
			}
			if (obj->hasUpgrade( zhUpg ))
				return TRUE;
		}
	}

	return FALSE;
}

// ================================================================================================
// 1. OpenContain & SlaughterHordeContain KW Extensions
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0063F4D9 (OpenContain::grantUpgradeContainerOnContain, vt0[34] +0x88):
	* Guards m_numUpgradesGranted < ContainMax and non-empty UpgradeContainerOnContain list.
	* For each entry whose UnitFilter list matches enteringUnit (0x0063F53D: sub_4CDDFD(unit, 0)),
	* indexes entry.UpgradeList[m_numUpgradesGranted], increments m_numUpgradesGranted, and grants
	* the upgrade on container if not already active (0x00637FCF -> 0x0063811F).
	*/
Bool CC3KWContainExtensions::grantUpgradeContainerOnContain(
	Object *container,
	const std::vector<KWUpgradeContainerOnContainSpec> &specs,
	Int containMax,
	UnsignedInt &inOutNumUpgradesGranted,
	const Object *enteringUnit )
{
	if (!kwContainUpgradeOn() || container == nullptr || enteringUnit == nullptr || containMax <= 0)
		return FALSE;
	if (inOutNumUpgradesGranted >= (UnsignedInt)containMax || specs.empty())
		return FALSE;

	Bool grantedAny = FALSE;
	for (const KWUpgradeContainerOnContainSpec &entry : specs)
	{
		Bool matched = FALSE;
		for (const WeaponObjectFilter &filter : entry.m_unitFilters)
		{
			// KW 1.02 0x0063F538: sub_4CDDFD(enteringUnit, nullptr)
			if (filter.isSet() && filter.matches( enteringUnit, nullptr, TRUE ))
			{
				matched = TRUE;
				break;
			}
		}
		if (!matched)
			continue;

		if (inOutNumUpgradesGranted < (UnsignedInt)entry.m_upgradeNames.size())
		{
			const AsciiString &upgName = entry.m_upgradeNames[inOutNumUpgradesGranted];
			++inOutNumUpgradesGranted;
			grantedAny = TRUE;

			if (!upgName.isEmpty() && TheRA3UpgradeCenter != nullptr)
			{
				if (const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter->findUpgrade( upgName ))
				{
					if (!RA3ObjectExtension::hasUpgrade( container, upg ))
						RA3ObjectExtension::giveUpgrade( container, upg );
				}
			}
		}
	}
	return grantedAny;
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x006115BB (OpenContain::getContainCount): max(m_containListSize, m_numUpgradesGranted). */
UnsignedInt CC3KWContainExtensions::effectiveContainCount( UnsignedInt containListSize, UnsignedInt numUpgradesGranted )
{
	if (!kwContainUpgradeOn())
		return containListSize;
	return std::max( containListSize, numUpgradesGranted );
}

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::canTiberiumSlaughterAccept(
	const Object *us,
	const RA3SlaughterHordeContainModuleData *d,
	const Object *candidate,
	Bool checkCapacity,
	UnsignedInt numUpgradesGranted,
	const std::vector<KWUpgradeContainerOnContainSpec> &specs )
{
	if (!kwContainUpgradeOn() || us == nullptr || d == nullptr || candidate == nullptr)
		return FALSE;

	if (candidate == us || candidate->isDestroyed())
		return FALSE;
	if (us->isEffectivelyDead() || us->isDisabled() ||
		us->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || us->testStatus( OBJECT_STATUS_SOLD ) ||
		RA3WeaponStatuses::isOn( us, "UNPACKING" ))
		return FALSE;

	const Bool isMetaUnit = (us->getTemplate() != nullptr &&
		(RA3GameObjectTemplate::of( us->getTemplate() ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "METAUNIT" ) ) ||
		 RA3GameObjectTemplate::isNamedKindOf( us->getTemplate(), "METAUNIT" ))) || !specs.empty();
	if ((checkCapacity || isMetaUnit) && d->m_containMax > 0 && numUpgradesGranted >= (UnsignedInt)d->m_containMax)
		return FALSE;

	const Bool matchesSlaughter = d->m_slaughterFilter.isSet() && d->m_slaughterFilter.matches( candidate, us );
	const Bool matchesPassenger = d->m_passengerFilter.isSet() && d->m_passengerFilter.matches( candidate, us );
	if (!matchesSlaughter && !matchesPassenger)
		return FALSE;

	const Bool atSea = RA3WeaponStatuses::isOn( us, "OVER_WATER" );
	const UnsignedInt kGroundMask = 1u << 0;
	const UnsignedInt kSeaMask = (1u << 1) | (1u << 7);
	return (RA3ConquerMetrics::locomotorSurfaces( candidate->getTemplate() ) & (atSea ? kSeaMask : kGroundMask)) != 0;
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0068CAF6 + 0x0060AD15(obj, 1):
	* - Refunds RefundValue (0 on infantry) rather than BuildCost.
	* - Solo infantry (!HORDE_MEMBER and !CC3HordeContain): slaughtered, grants 1 Epic slot upgrade.
	* - CC3HordeContain squad: all living members + squad slaughtered, grants 1 Epic slot upgrade.
	* - Individual HORDE_MEMBER: slaughtered; if last remaining living member of its parent squad,
	*   grants 1 Epic slot upgrade using parentSquad and destroys parentSquad.
	*/
Bool CC3KWContainExtensions::slaughterTiberiumObject(
	Object *us,
	const RA3SlaughterHordeContainModuleData *d,
	Object *enteringObj,
	UnsignedInt &inOutNumUpgradesGranted,
	const std::vector<KWUpgradeContainerOnContainSpec> &specs )
{
	if (!kwContainUpgradeOn() || us == nullptr || d == nullptr || enteringObj == nullptr || enteringObj->isDestroyed())
		return FALSE;
	if (!canTiberiumSlaughterAccept( us, d, enteringObj, TRUE, inOutNumUpgradesGranted, specs ))
		return FALSE;

	const Bool isMetaUnit = (us->getTemplate() != nullptr &&
		(RA3GameObjectTemplate::of( us->getTemplate() ).hasGameKindOfBit( RA3GameObjectTemplate::kindOfBit( "METAUNIT" ) ) ||
		 RA3GameObjectTemplate::isNamedKindOf( us->getTemplate(), "METAUNIT" ))) || !specs.empty();

	// Case 1: Full RA3HordeContain squad nexus reached the container
	if (RA3HordeContain *horde = RA3HordeContain::of( enteringObj ))
	{
		horde->makeNow();
		refundTiberiumSlaughterValue( us, enteringObj, d->m_cashBackPercent );
		const std::vector<ObjectID> memberIds = horde->getMemberIDs();
		for (ObjectID mid : memberIds)
		{
			if (Object *member = TheGameLogic ? TheGameLogic->findObjectByID( mid ) : nullptr)
				hideAndDestroySlaughteredUnit( member );
		}
		SageFXList::doFXPos( d->m_slaughterFX, us->getPosition() );
		if (isMetaUnit)
			grantUpgradeContainerOnContain( us, specs, d->m_containMax, inOutNumUpgradesGranted, enteringObj );
		hideAndDestroySlaughteredUnit( enteringObj );
		return TRUE;
	}

	// Case 2: Individual HORDE_MEMBER soldier reached the container (KW 1.02 0x0068CE08 / 0x0068CED0)
	if (Object *parentSquad = RA3HordeMemberUpdate::squadOf( enteringObj ))
	{
		refundTiberiumSlaughterValue( us, enteringObj, d->m_cashBackPercent );
		Bool isLastLivingMember = TRUE;
		if (RA3HordeContain *parentHorde = RA3HordeContain::of( parentSquad ))
		{
			const Int cnt = parentHorde->getMemberCount();
			for (Int i = 0; i < cnt; ++i)
			{
				const ObjectID mid = parentHorde->getMember( i );
				if (mid == INVALID_ID || mid == enteringObj->getID())
					continue;
				const Object *other = TheGameLogic ? TheGameLogic->findObjectByID( mid ) : nullptr;
				if (other != nullptr && !other->isDestroyed() && !other->isEffectivelyDead())
				{
					isLastLivingMember = FALSE;
					break;
				}
			}
		}
		hideAndDestroySlaughteredUnit( enteringObj );
		if (isLastLivingMember)
		{
			SageFXList::doFXPos( d->m_slaughterFX, us->getPosition() );
			if (isMetaUnit)
				grantUpgradeContainerOnContain( us, specs, d->m_containMax, inOutNumUpgradesGranted, parentSquad );
			hideAndDestroySlaughteredUnit( parentSquad );
		}
		return TRUE;
	}

	// Case 3: Solo non-horde unit (e.g. GDIEngineer, NODSaboteur, AlienAssimilator, AlienMastermind)
	refundTiberiumSlaughterValue( us, enteringObj, d->m_cashBackPercent );
	SageFXList::doFXPos( d->m_slaughterFX, us->getPosition() );
	if (isMetaUnit)
		grantUpgradeContainerOnContain( us, specs, d->m_containMax, inOutNumUpgradesGranted, enteringObj );
	hideAndDestroySlaughteredUnit( enteringObj );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x006336E2 (OpenContain::getObjectStatusOfContained, vt40[51] +0xCC):
	* Complete replacement of base ObjectStatusOfContained when overrideSpec.m_upgradeTriggeredBy is active.
	*/
const std::vector<AsciiString> *CC3KWContainExtensions::resolveStatusOfContained(
	const Object *container,
	const KWOpenContainUpgradeOverrideSpec &overrideSpec,
	const std::vector<AsciiString> *baseStatuses )
{
	if (!kwContainUpgradeOn() || !overrideSpec.m_hasOverride || overrideSpec.m_upgradeTriggeredBy.isEmpty())
		return baseStatuses;
	if (hasTriggerUpgrade( container, overrideSpec.m_upgradeTriggeredBy ))
		return &overrideSpec.m_statusOfContained;
	return baseStatuses;
}

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::statusListHasCanAttack( const std::vector<AsciiString> *statuses )
{
	if (statuses == nullptr)
		return FALSE;
	for (const AsciiString &st : *statuses)
	{
		if (st.compare( "CAN_ATTACK" ) == 0)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void CC3KWContainExtensions::syncRiderContainedStatuses(
	Object *container,
	Object *rider,
	const std::vector<AsciiString> *activeStatuses,
	Bool entering )
{
	if (!kwContainUpgradeOn() || container == nullptr || rider == nullptr || activeStatuses == nullptr)
		return;

	for (const AsciiString &st : *activeStatuses)
	{
		if (!st.isEmpty() && st.compare( "NONE" ) != 0)
			RA3WeaponStatuses::setByData( rider, st.str(), entering );
	}

	if (entering && statusListHasCanAttack( activeStatuses ))
	{
		if (ContainModuleInterface *contain = container->getContain())
			contain->setPassengerAllowedToFire( TRUE );
		RA3WeaponStatuses::set( rider, "NO_ATTACK", FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x00666FC6 (+0x0066702B): sets ModelConditionsWhenNotEmpty on addToContain. */
void CC3KWContainExtensions::onContainAddedModelConditions( Object *container, const ModelConditionFlags &flags )
{
	if (!kwContainUpgradeOn() || container == nullptr || !flags.any())
		return;
	container->setModelConditionFlags( flags );
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x006671D0 (+0x00667202): clears ModelConditionsWhenNotEmpty when getContainCount() == 0. */
void CC3KWContainExtensions::onContainRemovedModelConditions(
	Object *container,
	UnsignedInt remainingContainCount,
	const ModelConditionFlags &flags )
{
	if (!kwContainUpgradeOn() || container == nullptr || remainingContainCount != 0 || !flags.any())
		return;
	container->clearModelConditionFlags( flags );
}

// ================================================================================================
// 2. TransportContain & HordeTransportContain KW Extension
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0063372E (TransportContain::getContainMax, vt40[35] +0x8C):
	* Returns baseSlots + AdditionalSlots when UpgradeTriggeredBy is active on container or player.
	*/
Int CC3KWContainExtensions::resolveTransportContainMax(
	const Object *container,
	Int baseSlots,
	const KWTransportUpgradeOverrideSpec &overrideSpec )
{
	if (!kwContainUpgradeOn() || overrideSpec.m_additionalSlots == 0 || overrideSpec.m_upgradeTriggeredBy.isEmpty())
		return baseSlots;
	if (hasTriggerUpgrade( container, overrideSpec.m_upgradeTriggeredBy ))
		return baseSlots + overrideSpec.m_additionalSlots;
	return baseSlots;
}

// ================================================================================================
// 3. StatusBitsUpgrade @ApplyToContained KW Extension
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0065DF27 (upgradeImplementation) & 0x0065DFB8 (undoUpgrade):
	* Iterates container->getContain()->getContainedItemsList() (plus squad members in CustomSageEngine
	* CC3HordeTransportContain) and applies or undoes StatusToSet / StatusToClear on each passenger.
	*/
void CC3KWContainExtensions::applyStatusBitsToContained(
	Object *container,
	const std::vector<AsciiString> &statusToSet,
	const std::vector<AsciiString> &statusToClear,
	Bool applyToContained,
	Bool isUndo )
{
	if (!kwStatusContainedOn() || !applyToContained || container == nullptr)
		return;

	ContainModuleInterface *contain = container->getContain();
	if (contain == nullptr)
		return;

	std::vector<Object *> targets;
	collectContainedTargets( contain, targets );

	Bool setHasCanAttack = FALSE;
	Bool clearHasCanAttack = FALSE;
	for (const AsciiString &n : statusToSet)
		if (n.compare( "CAN_ATTACK" ) == 0)
			setHasCanAttack = TRUE;
	for (const AsciiString &n : statusToClear)
		if (n.compare( "CAN_ATTACK" ) == 0)
			clearHasCanAttack = TRUE;

	for (Object *rider : targets)
	{
		if (!isUndo)
		{
			for (const AsciiString &n : statusToClear)
				RA3StatusBitsUpgrade::setStatus( rider, n, FALSE );
			for (const AsciiString &n : statusToSet)
				RA3StatusBitsUpgrade::setStatus( rider, n, TRUE );
		}
		else
		{
			for (const AsciiString &n : statusToSet)
				RA3StatusBitsUpgrade::setStatus( rider, n, FALSE );
			for (const AsciiString &n : statusToClear)
				RA3StatusBitsUpgrade::setStatus( rider, n, TRUE );
		}
	}

	// Refresh CustomSageEngine RA3OpenContain firing permission & garrison firepoints when CAN_ATTACK changes
	// (e.g. NODBunkerTruck deploying with Upgrade_DeployNODBunkerTruck while squads are already inside).
	const Bool grantsCanAttack = (!isUndo && setHasCanAttack) || (isUndo && clearHasCanAttack);
	const Bool revokesCanAttack = (!isUndo && clearHasCanAttack) || (isUndo && setHasCanAttack);
	if (grantsCanAttack)
	{
		contain->setPassengerAllowedToFire( TRUE );
		for (Object *rider : targets)
			RA3WeaponStatuses::set( rider, "NO_ATTACK", FALSE );
		contain->containReactToTransformChange();
	}
	else if (revokesCanAttack)
	{
		contain->setPassengerAllowedToFire( FALSE );
		contain->containReactToTransformChange();
	}
}

//-------------------------------------------------------------------------------------------------
void CC3KWContainExtensions::applyStatusMasksToContained(
	Object *container,
	ObjectStatusMaskType statusToSet,
	ObjectStatusMaskType statusToClear,
	Bool applyToContained,
	Bool isUndo )
{
	if (!kwStatusContainedOn() || !applyToContained || container == nullptr)
		return;

	ContainModuleInterface *contain = container->getContain();
	if (contain == nullptr)
		return;

	std::vector<Object *> targets;
	collectContainedTargets( contain, targets );
	for (Object *rider : targets)
	{
		if (!isUndo)
		{
			rider->clearStatus( statusToClear );
			rider->setStatus( statusToSet );
		}
		else
		{
			rider->clearStatus( statusToSet );
			rider->setStatus( statusToClear );
		}
	}
}

// ================================================================================================
// 4. HordeContain Remaining KW Extensions
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x00673B88 (called from 0x0068C2AB at 0x0068C4C6 when the entire squad dies):
	* Checks RequiredStatus on squad (plus fallback check on lastDeadMember for per-soldier area
	* weapon nuggets such as RedemptionTriggerWeapon -> AttributeModifier_Redemption -> PARACHUTING
	* in CustomSageEngine), syncs squad position to the final member's death location, and spawns each OCL
	* with primaryObj = squad so spawned units (NODCyborgInfantrySquad) belong to squad->getTeam().
	*/
void CC3KWContainExtensions::triggerHordeOnDeathBehaviors(
	Object *squad,
	const Object *lastDeadMember,
	const std::vector<KWHordeOnDeathBehaviorSpec> &specs )
{
	if (!kwHordeExtOn() || squad == nullptr || specs.empty())
		return;

	// In KW 1.02 (0x00651F31 -> 0x0072CA32), squad->m_position tracks its members' centroid;
	// sync to lastDeadMember's position before OCL::create(ocl, squad, nullptr) so the Awakened
	// cyborg spawns at the exact death site rather than a stale move goal.
	if (lastDeadMember != nullptr && lastDeadMember->getPosition() != nullptr)
	{
		const Coord3D deathPos = *lastDeadMember->getPosition();
		squad->setPosition( &deathPos );
	}

	for (const KWHordeOnDeathBehaviorSpec &spec : specs)
	{
		if (spec.m_oclNames.empty())
			continue;

		Bool statusOk = TRUE;
		for (const AsciiString &req : spec.m_requiredStatus)
		{
			if (req.isEmpty())
				continue;
			if (!objectHasNamedStatus( squad, req ) && !objectHasNamedStatus( lastDeadMember, req ))
			{
				statusOk = FALSE;
				break;
			}
		}
		if (!statusOk)
			continue;

		for (const AsciiString &oclName : spec.m_oclNames)
		{
			if (oclName.isEmpty())
				continue;
			if (TheRA3ObjectCreationListStore != nullptr)
			{
				if (const RA3ObjectCreationList *ra3Ocl = TheRA3ObjectCreationListStore->findObjectCreationList( oclName ))
				{
					RA3ObjectCreationList::create( ra3Ocl, squad, nullptr );
					continue;
				}
			}
			if (TheObjectCreationListStore != nullptr)
			{
				if (const ObjectCreationList *zhOcl = TheObjectCreationListStore->findObjectCreationList( oclName.str() ))
					ObjectCreationList::create( zhOcl, squad, nullptr );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::shouldSpawnInitialBannerCarrier(
	const Object *squad,
	Bool bannerCarrierByUpgradeOnly,
	Bool exitBannerCarrierWithHorde )
{
	if (squad == nullptr)
		return FALSE;
	if (!kwHordeExtOn())
		return TRUE;
	if (exitBannerCarrierWithHorde)
		return TRUE;
	if (bannerCarrierByUpgradeOnly)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3KWContainExtensions::onHordeBuildCompleteExitBanner(
	RA3HordeContain *horde,
	Bool exitBannerCarrierWithHorde )
{
	if (!kwHordeExtOn() || horde == nullptr || !exitBannerCarrierWithHorde)
		return;
	// KW 1.02 0x0068141F / 0x00625AFE / 0x0069BAF2 (+0x0069BD25):
	// Materialize AlienMillipedeHead immediately on build completion at full opacity.
	horde->makeNow();
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x0069364F (+0x006937E4): m_wigglePhase += WiggleFrequency each active frame. */
void CC3KWContainExtensions::advanceHordeWigglePhase( const KWHordeWiggleSpec &spec, Real &inOutPhase )
{
	if (!kwHordeExtOn() || !spec.m_enabled)
		return;
	inOutPhase += spec.m_wiggleFrequency;
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x00652AB6..0x00652B81:
	* theta = squadHeading + clamp(curSpeed / maxSpeed, 0, 1) * sin(phase) * WiggleAmplitude.
	*/
Real CC3KWContainExtensions::computeMovingHeadWiggleAngle(
	Real squadHeading,
	Real curSpeed,
	Real maxSpeed,
	Real phase,
	const KWHordeWiggleSpec &spec )
{
	if (!kwHordeExtOn() || !spec.m_enabled || maxSpeed <= 0.0f || curSpeed <= 0.0f)
		return squadHeading;
	const Real speedRatio = std::clamp( curSpeed / maxSpeed, 0.0f, 1.0f );
	const Real delta = speedRatio * sinf( phase ) * spec.m_wiggleAmplitude;
	return normalizeAngleRad( squadHeading + delta );
}

//-------------------------------------------------------------------------------------------------
/** KW 1.02 0x006529EC..0x00652A4A:
	* lateral = sin((bodySlotIndex + 1) * WiggleIdleFrequency + phase) * WiggleIdleAmplitude
	* damped by 0.33000001f for slot 0 and 0.66000003f for slot 1.
	*/
Real CC3KWContainExtensions::computeIdleSegmentWiggleOffset(
	Int bodySlotIndex,
	Real phase,
	const KWHordeWiggleSpec &spec )
{
	if (!kwHordeExtOn() || !spec.m_enabled || bodySlotIndex < 0)
		return 0.0f;
	Real lateral = sinf( (Real)(bodySlotIndex + 1) * spec.m_wiggleIdleFrequency + phase ) * spec.m_wiggleIdleAmplitude;
	if (bodySlotIndex == 0)
		lateral *= kKWIdleWiggleDampingSlot0;
	else if (bodySlotIndex == 1)
		lateral *= kKWIdleWiggleDampingSlot1;
	return lateral;
}

//-------------------------------------------------------------------------------------------------
template <typename H>
Bool CC3KWContainExtensions::placeFollowTheLeaderWithWiggleImpl(
	H *horde,
	const KWHordeWiggleSpec &spec,
	Real phase )
{
	if (!kwHordeExtOn() || !spec.m_enabled || horde == nullptr || TheGameLogic == nullptr)
		return FALSE;

	if constexpr (requires {
		horde->getObject();
		horde->getCC3HordeContainModuleData()->m_followTheLeader;
		horde->m_members;
		horde->m_bannerCarrierID;
		horde->driveMember( nullptr, Coord3D{}, 0.0f );
	})
	{
		const auto *d = horde->getCC3HordeContainModuleData();
		if (d == nullptr || !d->m_followTheLeader)
			return FALSE;

		Object *squad = horde->getObject();
		AIUpdateInterface *squadAI = squad ? squad->getAI() : nullptr;
		if (squadAI == nullptr)
			return TRUE;

		const Bool squadMoves = squadAI->isMoving();
		const Real squadHeading = squad->getOrientation();
		const Bool busyMode = H::attackOn();

		// Determine if head / banner carrier is moving (KW 1.02 0x006529A6: MODELCONDITION_MOVING)
		Bool headIsMoving = squadMoves;
		if (!headIsMoving && horde->m_bannerCarrierID != INVALID_ID)
		{
			if (const Object *banner = TheGameLogic->findObjectByID( horde->m_bannerCarrierID ))
			{
				if (const Drawable *bdraw = banner->getDrawable())
					headIsMoving = bdraw->getModelConditionFlags().test( MODELCONDITION_MOVING );
				if (!headIsMoving && banner->getAI() != nullptr)
					headIsMoving = banner->getAI()->isMoving();
			}
		}

		Object *prevLeader = nullptr;
		Coord2D prevPlace = { 0.0f, 0.0f };
		Int bodySlotIndex = 0;

		for (size_t i = 0; i < horde->m_members.size(); ++i)
		{
			const auto &slot = horde->m_members[i];
			Object *member = TheGameLogic->findObjectByID( slot.id );
			AIUpdateInterface *mai = member ? member->getAI() : nullptr;
			if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType( DISABLED_HELD ))
				continue;

			const Bool isBanner = (slot.id == horde->m_bannerCarrierID) || (prevLeader == nullptr);
			Coord3D targetPlace;
			Real targetAngle = squadHeading;

			if (isBanner)
			{
				// KW 1.02 0x00652AB6..0x00652B81: head weaves sinusoidally proportional to speed ratio
				Real curSpeed = squadMoves ? squadAI->getCurLocomotorSpeed() : mai->getCurLocomotorSpeed();
				Real maxSpeed = curSpeed;
				if (RA3AIUpdateInterface *ra3Mai = RA3AIUpdateInterface::fromAI( mai ))
				{
					if (const RA3Locomotor *loco = ra3Mai->getRA3CurLocomotor())
					{
						const BodyDamageType cond = member->getBodyModule()
							? member->getBodyModule()->getDamageState() : BODY_PRISTINE;
						maxSpeed = loco->getMaxSpeedForCondition( cond );
					}
				}
				if (headIsMoving)
				{
					targetAngle = computeMovingHeadWiggleAngle( squadHeading, curSpeed, maxSpeed, phase, spec );
					Coord2D headOffset = slot.place;
					// Apply lateral sinusoidal lead on head when slot.place is (0, 0) so trailing
					// segments trace the sinusoidal path behind AlienMillipedeHead.
					const Real speedRatio = (maxSpeed > 0.0f) ? std::clamp( curSpeed / maxSpeed, 0.0f, 1.0f ) : 0.0f;
					headOffset.y += speedRatio * sinf( phase ) * (kDefaultMechapedeSpacing * spec.m_wiggleAmplitude);
					targetPlace = rotateLocalOffset2D( *squad->getPosition(), headOffset, targetAngle );
				}
				else
				{
					targetPlace = rotateLocalOffset2D( *squad->getPosition(), slot.place, squadHeading );
					targetAngle = squadHeading;
				}
			}
			else if (headIsMoving && prevLeader != nullptr)
			{
				// KW 1.02 0x006529A6..0x006529EA: moving body segments follow preceding segment
				const Real dxp = slot.place.x - prevPlace.x;
				const Real dyp = slot.place.y - prevPlace.y;
				const Real spacing = (dxp * dxp + dyp * dyp > 1.0f)
					? sqrtf( dxp * dxp + dyp * dyp ) : kDefaultMechapedeSpacing;
				const Coord3D leaderPos = *prevLeader->getPosition();
				const Coord3D curPos = *member->getPosition();
				const Real dx = leaderPos.x - curPos.x;
				const Real dy = leaderPos.y - curPos.y;
				const Real dist = sqrtf( dx * dx + dy * dy );
				if (dist > 1.0f)
				{
					targetAngle = DETMATH_atan2f( dy, dx );
					targetPlace.x = leaderPos.x - (dx / dist) * spacing;
					targetPlace.y = leaderPos.y - (dy / dist) * spacing;
				}
				else
				{
					targetAngle = prevLeader->getOrientation();
					targetPlace.x = leaderPos.x - Cos( targetAngle ) * spacing;
					targetPlace.y = leaderPos.y - Sin( targetAngle ) * spacing;
				}
				targetPlace.z = TheTerrainLogic
					? TheTerrainLogic->getGroundHeight( targetPlace.x, targetPlace.y ) : leaderPos.z;
				++bodySlotIndex;
			}
			else
			{
				// KW 1.02 0x006529EC..0x00652AAE: idle body segments oscillate laterally in damped sine wave
				Coord2D idleOffset = slot.place;
				idleOffset.y += computeIdleSegmentWiggleOffset( bodySlotIndex, phase, spec );
				targetPlace = rotateLocalOffset2D( *squad->getPosition(), idleOffset, squadHeading );
				targetAngle = squadHeading;
				++bodySlotIndex;
			}

			prevLeader = member;
			prevPlace = slot.place;

			const Coord3D pos = *member->getPosition();
			if (squadMoves && (busyMode ? !mai->isBusy() : !mai->isIdle()))
			{
				const Real apart = std::max( 0.0f, distance2DPoints( pos, *squad->getPosition() ) -
					member->getGeometryInfo().getBoundingCircleRadius() -
					squad->getGeometryInfo().getBoundingCircleRadius() );
				if (std::min( apart, distance2DPoints( pos, targetPlace ) ) > d->m_leashDistance)
				{
					if (busyMode)
						RA3Orders::aiBusy( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );
					else
						RA3Orders::aiIdle( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );
				}
			}
			if (mai->isAttacking())
			{
				if (Sage::cc3HordeMoveAnimOn() && !mai->isMoving())
					member->clearModelConditionState( MODELCONDITION_MOVING );
				continue;
			}
			if (busyMode && !mai->isBusy() && (squadMoves || mai->isIdle()))
				RA3Orders::aiBusy( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );

			horde->driveMember( member, targetPlace, targetAngle );
		}
		return TRUE;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3KWContainExtensions::placeFollowTheLeaderWithWiggle(
	RA3HordeContain *horde,
	const KWHordeWiggleSpec &spec,
	Real phase )
{
	return placeFollowTheLeaderWithWiggleImpl( horde, spec, phase );
}
