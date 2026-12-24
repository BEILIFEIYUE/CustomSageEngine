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

#include "PreRTS.h"

#include "GameLogic/Module/RA3YurikoShieldSphereUpdate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Object.h"

void RA3YurikoShieldSphereUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ShieldSphereUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MajorShieldHitFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3YurikoShieldSphereUpdateModuleData, m_majorShieldHitFX) },
		{ "MinorShieldHitFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3YurikoShieldSphereUpdateModuleData, m_minorShieldHitFX) },
		{ "MinorShieldDamageTypes", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3YurikoShieldSphereUpdateModuleData, m_minorShieldDamageTypes) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3YurikoShieldSphereUpdate::RA3YurikoShieldSphereUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3ShieldSphereUpdate( thing, moduleData )
{
}

RA3YurikoShieldSphereUpdate::~RA3YurikoShieldSphereUpdate() {}

void RA3YurikoShieldSphereUpdate::onShieldAbsorbedDamage(Object *source, Real amount, DamageType incomingType, const Coord3D *hitPos) const
{
	static Bool s_reflecting = FALSE;
	if (s_reflecting || !source || source->isEffectivelyDead())
		return;
	const Object *owner = getObject();
	if (!owner || source == owner || source->getTeam() == owner->getTeam())
		return;
	if (incomingType == DAMAGE_UNRESISTABLE)
		return;
	const RA3YurikoShieldSphereUpdateModuleData *d = getRA3YurikoShieldSphereUpdateModuleData();
	Bool isMinor = FALSE;
	if (incomingType >= 0 && incomingType < DAMAGE_NUM_TYPES)
	{
		const char *nm = DamageTypeFlags::getBitNames()[incomingType];
		for (const AsciiString &m : d->m_minorShieldDamageTypes)
			if (nm && m.compareNoCase(nm) == 0)
			{
				isMinor = TRUE;
				break;
			}
	}
	const SageFXList *fx = isMinor && d->m_minorShieldHitFX ? d->m_minorShieldHitFX : d->m_majorShieldHitFX;
	if (fx)
		SageFXList::doFXPos(fx, hitPos ? hitPos : owner->getPosition());
	if (amount > 0.0f)
	{
		s_reflecting = TRUE;
		DamageInfo refl;
		refl.in.m_damageType = DAMAGE_UNRESISTABLE;
		refl.in.m_deathType = DEATH_NORMAL;
		refl.in.m_sourceID = owner->getID();
		refl.in.m_amount = amount;
		source->attemptDamage(&refl);
		s_reflecting = FALSE;
	}
}

void RA3YurikoShieldSphereUpdate::onShieldCaughtShot(const Coord3D &hitPos) const
{
	const RA3YurikoShieldSphereUpdateModuleData *d = getRA3YurikoShieldSphereUpdateModuleData();
	const SageFXList *fx = d->m_minorShieldHitFX ? d->m_minorShieldHitFX : d->m_majorShieldHitFX;
	if (fx)
		SageFXList::doFXPos(fx, &hitPos);
}

void RA3YurikoShieldSphereUpdate::crc( Xfer *xfer ) { RA3ShieldSphereUpdate::crc( xfer ); }
void RA3YurikoShieldSphereUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3ShieldSphereUpdate::xfer( xfer );
}
void RA3YurikoShieldSphereUpdate::loadPostProcess() { RA3ShieldSphereUpdate::loadPostProcess(); }
