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
#include "Common/RandomValue.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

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

/** 0x7BD6A0: the weapon of the hit fired by the shield's owner at whoever fired it, FORCE_ATTACKING meanwhile, and the effect where the
	shield was hit: MinorShieldHitFX for a damage type of MinorShieldDamageTypes, else (and for a projectile) MajorShieldHitFX. The
	original's shot starts from that place, ours from the owner. One shot fired back is not fired back again at once (another such
	shield's): ours deals its damage inside this call */
void RA3YurikoShieldSphereUpdate::fireBack(Object *at, const Coord3D &hit, const WeaponTemplate *weapon, const DamageInfo *damage) const
{
	static Bool s_firingBack = FALSE;
	const RA3YurikoShieldSphereUpdateModuleData *d = getRA3YurikoShieldSphereUpdateModuleData();
	Object *owner = const_cast<Object *>(getObject());
	RA3WeaponTemplateStore *store = dynamic_cast<RA3WeaponTemplateStore *>(TheWeaponStore);
	if (weapon && at && store && !s_firingBack)
	{
		s_firingBack = TRUE;
		const Bool forced = RA3WeaponStatuses::isOn(owner, "FORCE_ATTACKING");
		if (!forced)
			RA3WeaponStatuses::set(owner, "FORCE_ATTACKING", TRUE);
		store->createAndForceFireTempWeapon(weapon, owner, at);
		if (!forced)
			RA3WeaponStatuses::set(owner, "FORCE_ATTACKING", FALSE);
		s_firingBack = FALSE;
	}
	Bool minor = FALSE;
	if (damage && damage->in.m_damageType >= 0 && damage->in.m_damageType < DAMAGE_NUM_TYPES)
		if (const char *name = DamageTypeFlags::getBitNames()[damage->in.m_damageType])
			for (const AsciiString &m : d->m_minorShieldDamageTypes)
				minor = minor || m.compareNoCase(name) == 0;
	if (const SageFXList *fx = minor ? d->m_minorShieldHitFX : d->m_majorShieldHitFX)
		SageFXList::doFXPos(fx, &hit);
}

/// 0x7CAC80: a hit it took whole, not one of its owner's team. Not ours: nor one of the death type BITTEN (24; the engine has none)
void RA3YurikoShieldSphereUpdate::onShieldAbsorbedDamage(Object *source, const DamageInfo &damage) const
{
	const Object *owner = getObject();
	if (!source || source->getTeam() == owner->getTeam())
		return;
	const RA3WeaponTemplate *weapon = RA3WeaponTemplate::cast(RA3DamageWeaponScope::current());
	// from about its middle to the owner's: where that meets the sphere
	auto between = [](Real lo, Real hi) { return hi - lo > 0.0f ? GameLogicRandomValueReal(lo, hi) : hi; };
	const Real up = source->getGeometryInfo().getZDeltaToCenterPosition();
	Coord3D from = *source->getPosition();
	from.z += between(up * 0.5f, up * 1.5f);
	Coord3D hit = *owner->getPosition();
	hit.z += owner->getGeometryInfo().getBoundingSphereRadius();
	Coord3D met;
	if (rauSurfaceHit(from, hit, met))
		hit = met;
	fireBack(source, hit, weapon, &damage);
}

/// 0x7BD930: a projectile that runs into it does not go off: its weapon is fired back at what launched it (or at itself), and it is gone
Bool RA3YurikoShieldSphereUpdate::onShieldCaughtShot(Object *shot, const Coord3D &hitPos) const
{
	const ProjectileUpdateInterface *flight = nullptr;
	for (BehaviorModule **m = shot->getBehaviorModules(); m && *m && !flight; ++m)
		flight = (*m)->getProjectileUpdateInterface();
	const WeaponTemplate *weapon = nullptr;
	if (const RA3BezierProjectileUpdate *bezier = dynamic_cast<const RA3BezierProjectileUpdate *>(flight))
		weapon = bezier->rauDetonationWeapon();
	else if (const RA3ProjectileUpdate *straight = dynamic_cast<const RA3ProjectileUpdate *>(flight))
		weapon = straight->rauDetonationWeapon();
	if (!weapon)
		return FALSE;
	Object *launcher = TheGameLogic->findObjectByID(flight->projectileGetLauncherID());
	fireBack(launcher, hitPos, weapon, nullptr);
	TheGameLogic->destroyObject(shot);
	return TRUE;
}

void RA3YurikoShieldSphereUpdate::crc( Xfer *xfer ) { RA3ShieldSphereUpdate::crc( xfer ); }
void RA3YurikoShieldSphereUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3ShieldSphereUpdate::xfer( xfer );
}
void RA3YurikoShieldSphereUpdate::loadPostProcess() { RA3ShieldSphereUpdate::loadPostProcess(); }
