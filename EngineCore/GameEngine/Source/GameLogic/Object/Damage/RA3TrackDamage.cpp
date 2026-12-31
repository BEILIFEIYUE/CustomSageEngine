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
// RA3TrackDamage.cpp -- 1:1 module for TrackDamage.xsd
// (retail TrackDamage ctor 0x007092E0, hash 0xD554889D).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/SageAssetManager.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3TrackDamage.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3TrackDamageModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	DamageModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "TimeToTrack",       INI::parseDurationUnsignedInt, nullptr, offsetof(RA3TrackDamageModuleData, m_timeToTrackFrames) },
		{ "TimeToTrackFrames", INI::parseUnsignedInt,         nullptr, offsetof(RA3TrackDamageModuleData, m_timeToTrackFrames) },
		{ "InstantWeaponsOnly", INI::parseBool,               nullptr, offsetof(RA3TrackDamageModuleData, m_instantWeaponsOnly) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TrackDamage::RA3TrackDamage( Thing *thing, const ModuleData *moduleData )
	: DamageModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3TrackDamage::~RA3TrackDamage()
{
}

//-------------------------------------------------------------------------------------------------
RA3TrackDamage *RA3TrackDamage::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3TrackDamage");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3TrackDamage *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3TrackDamage::dropOld()
{
	const UnsignedInt now = TheGameLogic->getFrame(), kept = getRA3TrackDamageModuleData()->m_timeToTrackFrames;
	const UnsignedInt first = kept <= now ? now - kept : 0;
	std::erase_if(m_records, [first](const DamageRecord &hit) { return hit.frame < first; });
}

//-------------------------------------------------------------------------------------------------
Real RA3TrackDamage::damageOf( UnsignedInt frames, Bool all )
{
	dropOld();
	const UnsignedInt now = TheGameLogic->getFrame(), first = frames <= now ? now - frames : 0;
	Real sum = 0.0f;
	for (const DamageRecord &hit : m_records)
		if (hit.frame >= first && (all || hit.instant))
			sum += hit.amount;
	return sum;
}

//-------------------------------------------------------------------------------------------------
Bool RA3TrackDamage::knowsShots()
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_TRACK_INSTANT_OLD"));
}

//-------------------------------------------------------------------------------------------------
void RA3TrackDamage::onDamage( DamageInfo *damageInfo )
{
	if (damageInfo == nullptr || TheGameLogic == nullptr)
		return;
	// 768FF0 (E1): the old ones out; what another weapon than the fired one does (a warhead) is no instant hit, and not kept with InstantWeaponsOnly;
	// the damage as it was dealt out, before its armor. CSE_RA3_TRACK_INSTANT_OLD=1: every hit that hurt, by what it lost
	if (knowsShots())
	{
		dropOld();
		DamageRecord hit;
		hit.instant = RA3DamageWeaponScope::isInstant(damageInfo);
		if (!hit.instant && getRA3TrackDamageModuleData()->m_instantWeaponsOnly)
			return;
		hit.attackerID = damageInfo->in.m_sourceID;
		hit.amount = damageInfo->in.m_amount;
		hit.frame = TheGameLogic->getFrame();
		m_records.push_back(hit);
		return;
	}
	if (damageInfo->out.m_actualDamageDealt <= 0.0f)
		return;
	const RA3TrackDamageModuleData *md = getRA3TrackDamageModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (md->m_timeToTrackFrames > 0)
	{
		size_t writeIdx = 0;
		for (size_t i = 0; i < m_records.size(); ++i)
			if (now - m_records[i].frame <= md->m_timeToTrackFrames)
				m_records[writeIdx++] = m_records[i];
		m_records.resize(writeIdx);
	}
	DamageRecord rec;
	rec.attackerID = damageInfo->in.m_sourceID;
	rec.amount = damageInfo->out.m_actualDamageDealt;
	rec.frame = now;
	m_records.push_back(rec);
}

//-------------------------------------------------------------------------------------------------
void RA3TrackDamage::crc( Xfer *xfer )
{
	DamageModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3TrackDamage::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;		// 2: whether each was instant
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DamageModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_records.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_records.resize( count );
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferObjectID( &m_records[i].attackerID );
		xfer->xferReal( &m_records[i].amount );
		xfer->xferUnsignedInt( &m_records[i].frame );
		if (version >= 2)
			xfer->xferBool( &m_records[i].instant );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TrackDamage::loadPostProcess()
{
	DamageModule::loadPostProcess();
}
