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

// CC3ActiveBody.cpp -- Command & Conquer 3: ActiveBody & DamageFX (CC3 1.9 IDA 0x005492DE, 0x00549379)

#include "PreRTS.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "WWMath/DetMath.h"

#include "GameLogic/Module/CC3ActiveBody.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageXmlView.h"
#include "Common/ThingTemplate.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"

//-------------------------------------------------------------------------------------------------
CC3ActiveBody::CC3ActiveBody( Thing *thing, const ModuleData *moduleData )
	: RA3ActiveBody( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3ActiveBody::~CC3ActiveBody()
{
}

//-------------------------------------------------------------------------------------------------
Bool CC3ActiveBody::cc3DamageFXOn( const SageAssetManager *mgr )
{
	const char *cc3FxOld = GGC_LOGIC_ENV("GGC_CC3_FX_PARTICLES_OLD");
	return mgr != nullptr && Sage::structuredGame(mgr->game()) && !(cc3FxOld != nullptr && cc3FxOld[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 IDA 0x005492DE & 0x00549379 (E1 + E2):
// - DEFAULT DamageFXType = -1;
// - VeterancyFXGroup entries with Veterancy == 0 override FXGroup slot 0;
// - Heroic veterancy (LEVEL_HEROIC / rank >= 4) selects MajorVeteranFX / MinorVeteranFX.
void CC3ActiveBody::playCC3ObjectDamageFX( UnsignedInt damageFX, Int fxType, Real amount, const Object *source,
	const Object *victim, UnsignedInt &nextFrame, Int &lastType, const Coord3D *fallbackHitPos )
{
	if (!TheSageAssetManager || !victim || amount == 0.0f)
		return;
	SageAssetManager *mgr = SageAssetManager::forEngineName(victim->getTemplate()->getName().str());
	if (!mgr)
		return;
	if (!cc3DamageFXOn(mgr))
	{
		RA3ActiveBody::playObjectDamageFX(damageFX, fxType, amount, source, victim, nextFrame, lastType, fallbackHitPos);
		return;
	}
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const Sage::XmlView fx = Sage::XmlView::of(mgr->find(Sage::hash("DamageFX"), damageFX), *layout);
	if (!fx.valid())
		return;

	Sage::XmlView group, fallback;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int type = g.integer("Type");
		if (type == fxType)
			group = g;
		if (type == -1)
			fallback = g;
	}
	if (!group.valid())
		group = fallback;

	Sage::XmlView vetExact, vetDefault;
	for (const Sage::XmlView &vg : fx.list("VeterancyFXGroup"))
	{
		if (vg.integer("Veterancy") != 0)
			continue;
		const Int type = vg.integer("Type");
		if (type == fxType)
			vetExact = vg;
		else if (type == -1)
			vetDefault = vg;
	}
	if (vetExact.valid())
		group = vetExact;
	else if (!group.valid() && vetDefault.valid())
		group = vetDefault;
	if (!group.valid())
		return;

	const UnsignedInt now = TheGameLogic->getFrame();
	if (fxType == lastType && now < nextFrame)
		return;
	lastType = fxType;
	nextFrame = now + (UnsignedInt)ceilf(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);

	const Coord3D *at = victim->getPosition();
	Real dx = 0.0f, dy = 0.0f;
	if (source && source != victim)
	{
		dx = source->getPosition()->x - at->x;
		dy = source->getPosition()->y - at->y;
	}
	else if (fallbackHitPos)
	{
		dx = fallbackHitPos->x - at->x;
		dy = fallbackHitPos->y - at->y;
	}
	const Real flat = sqrtf(dx * dx + dy * dy);

	const Bool heroic = source && (source->getVeterancyLevel() >= LEVEL_HEROIC ||
		(RA3ObjectExtension::experienceTracker(source) && RA3ObjectExtension::experienceTracker(source)->getCurrentRank() >= 4));
	const bool isMajor = amount >= group.real("Amount");
	const char *which = isMajor ? "MajorFX" : "MinorFX";
	UnsignedInt id = 0;
	if (heroic)
		id = group.id(isMajor ? "MajorVeteranFX" : "MinorVeteranFX");
	if (!id)
		id = group.id(which);

	static const Bool log = getenv("GGC_RA3_DAMAGEFX") != nullptr;
	if (log)
	{
		const Sage::Asset *list = TheSageAssetManager->find(Sage::hash("FXList"), id);
		fprintf(stderr, "[cc3damagefx] frame %u %s hit (type %d, %.0f) from %s: %s %s\n", now, victim->getTemplate()->getName().str(),
			(int)fxType, amount, source ? source->getTemplate()->getName().str() : "-", which, list ? list->instanceName() : "-");
		fflush(stderr);
	}
	if (!id)
		return;

	const GeometryInfo &geom = victim->getGeometryInfo();
	Coord3D pos = *at;
	Real angle = victim->getOrientation();
	const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
	const Bool exactSurface = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hammerMgOld != nullptr && hammerMgOld[0] == '1');
	if (exactSurface)
		geom.getCenterPosition(*at, pos);
	else
		pos.z += geom.getMaxHeightAbovePosition() * 0.5f;
	if (flat > 0.01f)
	{
		const Real ux = dx / flat, uy = dy / flat;
		Real r = geom.getBoundingCircleRadius() * 0.6f;
		if (exactSurface)
		{
			if (geom.getGeomType() == GEOMETRY_BOX)
			{
				const Real c = Cos(victim->getOrientation()), sn = Sin(victim->getOrientation());
				const Real lx = fabsf(ux * c + uy * sn);
				const Real ly = fabsf(-ux * sn + uy * c);
				const Real tx = lx > 1e-4f ? geom.getMajorRadius() / lx : 1e9f;
				const Real ty = ly > 1e-4f ? geom.getMinorRadius() / ly : 1e9f;
				r = (tx < ty ? tx : ty) + 1.0f;
			}
			else
			{
				r = geom.getMajorRadius() + 1.0f;
			}
		}
		pos.x += ux * r;
		pos.y += uy * r;
		angle = DETMATH_atan2f(dy, dx);
	}
	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
	Coord3D fallbackTarget;
	const Coord3D *targetPtr = nullptr;
	if (!source && flat > 0.01f)
	{
		fallbackTarget.set(pos.x + (dx / flat) * 10.0f, pos.y + (dy / flat) * 10.0f, pos.z);
		targetPtr = &fallbackTarget;
	}
	SageFXListStore::playFXListById(id, &pos, &mtx, victim, targetPtr, source);
}

//-------------------------------------------------------------------------------------------------
void CC3ActiveBody::doCC3DamageFX( const Object *victim, const DamageInfo *damageInfo,
	UnsignedInt damageFXId, UnsignedInt &nextFrame, Int &lastType )
{
	if (!victim || !damageInfo)
		return;
	const Int type = RA3DamageHitScope::currentDamageFXType();
	if (type < 0 || !damageFXId || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	const Object *source = TheGameLogic ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	Coord3D where;
	const Bool placed = !source && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1') &&
		RA3BuildingDestruction::HitScope::hitPointFor(damageInfo, where);
	playCC3ObjectDamageFX(damageFXId, type, damageInfo->out.m_actualDamageDealt, source, victim,
		nextFrame, lastType, placed ? &where : nullptr);
}

//-------------------------------------------------------------------------------------------------
void CC3ActiveBody::doDamageFX( const DamageInfo *damageInfo )
{
	SageAssetManager *mgr = (TheSageAssetManager && getObject())
		? SageAssetManager::forEngineName(getObject()->getTemplate()->getName().str()) : TheSageAssetManager;
	if (!cc3DamageFXOn(mgr))
	{
		RA3ActiveBody::doDamageFX(damageInfo);
		return;
	}
	doCC3DamageFX(getObject(), damageInfo, getCurDamageFXId(), nextDamageFXFrame(), lastDamageFXType());
}

//-------------------------------------------------------------------------------------------------
Bool CC3ActiveBody::tryPlayGroundDamageFX( Int fxType, Real amount, const Object *source, const Coord3D &pos )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GROUND_DAMAGE_FX_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	if (!TheSageAssetManager || fxType < 0)
		return FALSE;
	SageAssetManager *mgr = source ? SageAssetManager::forEngineName(source->getTemplate()->getName().str()) : nullptr;
	if (!mgr)
		mgr = TheSageAssetManager;
	if (!cc3DamageFXOn(mgr))
		return FALSE;

	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return TRUE;
	const Sage::Asset *dfxAsset = mgr->find(Sage::hash("DamageFX"), Sage::hash("GroundDamageFX"));
	const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
	if (!dfxAsset && !(hammerMgOld != nullptr && hammerMgOld[0] == '1'))
		dfxAsset = mgr->find(Sage::hash("DamageFX"), Sage::hash("VehicleDamageFX"));
	const Sage::XmlView fx = Sage::XmlView::of(dfxAsset, *layout);
	if (!fx.valid())
		return TRUE;

	Sage::XmlView group, fallback;
	for (const Sage::XmlView &g : fx.list("FXGroup"))
	{
		const Int type = g.integer("Type");
		if (type == fxType)
			group = g;
		if (type == -1)
			fallback = g;
	}
	if (!group.valid())
		group = fallback;
	if (!group.valid())
		return TRUE;

	static UnsignedInt s_nextGroundFXFrame = 0;
	static Int s_lastGroundFXType = -1;
	static ObjectID s_lastGroundFXSource = INVALID_ID;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const ObjectID srcId = source ? source->getID() : INVALID_ID;
	if (fxType == s_lastGroundFXType && srcId == s_lastGroundFXSource && now < s_nextGroundFXFrame)
		return TRUE;
	s_lastGroundFXType = fxType;
	s_lastGroundFXSource = srcId;
	s_nextGroundFXFrame = now + (UnsignedInt)ceilf(group.real("ThrottleTime") * LOGICFRAMES_PER_SECOND);

	const Bool heroic = source && (source->getVeterancyLevel() >= LEVEL_HEROIC ||
		(RA3ObjectExtension::experienceTracker(source) && RA3ObjectExtension::experienceTracker(source)->getCurrentRank() >= 4));
	const bool isMajor = amount >= group.real("Amount");
	UnsignedInt id = 0;
	if (heroic)
		id = group.id(isMajor ? "MajorVeteranFX" : "MinorVeteranFX");
	if (!id)
		id = group.id(isMajor ? "MajorFX" : "MinorFX");
	if (!id)
		return TRUE;

	Real angle = 0.0f;
	if (source)
		angle = DETMATH_atan2f(source->getPosition()->y - pos.y, source->getPosition()->x - pos.x);
	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
	SageFXListStore::playFXListById(id, &pos, &mtx, nullptr, nullptr, source);
	return TRUE;
}
