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

#include "GameClient/RA3FXList/CC3FXList.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include "GameClient/RA3FXList/RA3AttachedModelFXNugget.h"
#include "GameClient/RA3FXList/RA3CameraShakerVolumeFXNugget.h"
#include "GameClient/RA3FXList/RA3DynamicDecalFXNugget.h"
#include "GameClient/RA3FXList/RA3EvaEventFXNugget.h"
#include "GameClient/RA3FXList/RA3FXListAtBonePosFXNugget.h"
#include "GameClient/RA3FXList/RA3FXParticleSysBoneNugget.h"
#include "GameClient/RA3FXList/RA3ForceFeedbackFXNugget.h"
#include "GameClient/RA3FXList/RA3LaserFXNugget.h"
#include "GameClient/RA3FXList/RA3LightPulseFXNugget.h"
#include "GameClient/RA3FXList/RA3ParticleSystemFXNugget.h"
#include "GameClient/RA3FXList/RA3RayEffectFXNugget.h"
#include "GameClient/RA3FXList/RA3SoundFXNugget.h"
#include "GameClient/RA3FXList/RA3TerrainScorchFXNugget.h"
#include "GameClient/RA3FXList/RA3TintDrawableFXNugget.h"
#include "GameClient/RA3FXList/RA3ViewShakeFXNugget.h"

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

#include "gfxprogram.h"

#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

SageFXListStore *TheSageFXListStore = nullptr;

namespace
{

std::map<uint32_t, unsigned> s_unknownNuggets;

struct ClientBeamRibbonVertex
{
	float position[3];
	float color[4];
	float uv[2];
};

std::unique_ptr<RA3FXNugget> createPolymorphicFXNugget(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	const uint32_t type = RA3FXBinary::u32(a, offset);
	if (type == Sage::hash("ParticleSystemFXNugget"))
	{
		std::unique_ptr<RA3ParticleSystemFXNugget> n(new RA3ParticleSystemFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("SoundFXNugget"))
	{
		std::unique_ptr<RA3SoundFXNugget> n(new RA3SoundFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("TerrainScorchFXNugget"))
	{
		std::unique_ptr<RA3TerrainScorchFXNugget> n(new RA3TerrainScorchFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("DynamicDecalFXNugget"))
	{
		std::unique_ptr<RA3DynamicDecalFXNugget> n(new RA3DynamicDecalFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("ForceFeedbackFXNugget"))
	{
		std::unique_ptr<RA3ForceFeedbackFXNugget> n(new RA3ForceFeedbackFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("CameraShakerVolumeFXNugget"))
	{
		std::unique_ptr<RA3CameraShakerVolumeFXNugget> n(new RA3CameraShakerVolumeFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("ViewShakeFXNugget"))
	{
		std::unique_ptr<RA3ViewShakeFXNugget> n(new RA3ViewShakeFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("AttachedModelFXNugget"))
	{
		std::unique_ptr<RA3AttachedModelFXNugget> n(new RA3AttachedModelFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("EvaEventFXNugget"))
	{
		std::unique_ptr<RA3EvaEventFXNugget> n(new RA3EvaEventFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("RayEffectFXNugget"))
	{
		std::unique_ptr<RA3RayEffectFXNugget> n(new RA3RayEffectFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("LightPulseFXNugget"))
	{
		std::unique_ptr<RA3LightPulseFXNugget> n(new RA3LightPulseFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("LaserFXNugget"))
	{
		std::unique_ptr<RA3LaserFXNugget> n(new RA3LaserFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("TintDrawableFXNugget"))
	{
		std::unique_ptr<RA3TintDrawableFXNugget> n(new RA3TintDrawableFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("FXListAtBonePosFXNugget"))
	{
		std::unique_ptr<RA3FXListAtBonePosFXNugget> n(new RA3FXListAtBonePosFXNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}
	if (type == Sage::hash("FXParticleSysBoneNugget"))
	{
		std::unique_ptr<RA3FXParticleSysBoneNugget> n(new RA3FXParticleSysBoneNugget());
		n->initFromAsset(a, offset, tok);
		return std::move(n);
	}

	if (s_unknownNuggets[type]++ == 0)
	{
		fprintf(stderr, "[ra3fx] %s: nugget %08X not registered\n", a.instanceName(), type);
		fflush(stderr);
	}
	return nullptr;
}

void onMapAssetsUnloading(const std::unordered_set<const Sage::Asset *> &going)
{
	if (TheSageFXListStore)
		TheSageFXListStore->forgetUnloadedAssets(going);
}
const bool s_registeredUnloadHook = (RA3Render::whenMapAssetsGo(&onMapAssetsUnloading), true);

} // namespace

void SageFXList::initFromAsset(const Sage::Asset &a)
{
	m_asset = &a;
	m_instanceId = a.instanceId;
	m_name = a.instanceName();
	m_nuggets.clear();
	if (!a.data || a.size < 26)
		return;

	SageAssetManager *ownerMgr = SageAssetManager::ownerOf(&a);
	Sage::ScopedGame sg(ownerMgr ? ownerMgr->game() : Sage::currentGame());

	m_cullTrackingSec = RA3FXBinary::f32(a, 4);
	m_cullTrackingMin = (int)RA3FXBinary::u32(a, 8);
	m_cullTrackingMax = (int)RA3FXBinary::u32(a, 12);
	m_playEvenIfShrouded = a.data[24] != 0;
	m_tailorable = a.data[25] != 0;

	const uint32_t count = RA3FXBinary::u32(a, 16);
	const uint32_t list = RA3FXBinary::follow(a, 20);
	if (!list || !count)
		return;

	const std::vector<Sage::TokenObject> items = Sage::TokenObject::root(a).list("NuggetList");
	m_nuggets.reserve(std::min<uint32_t>(count, 64u));
	for (uint32_t i = 0; i < count && i < 64u; ++i)
	{
		const uint32_t nOff = RA3FXBinary::follow(a, list + 4 * i);
		if (!nOff)
			continue;
		const Sage::TokenObject *tok = i < items.size() ? &items[i] : nullptr;
		if (std::unique_ptr<RA3FXNugget> nug = createPolymorphicFXNugget(a, nOff, tok))
			m_nuggets.push_back(std::move(nug));
	}
}

void SageFXList::playAtXform(const RA3Render::Xform &where, int depth, const float *target,
                            const Object *primary, const Object *secondaryObj) const
{
	if (!m_asset || depth > 4)
		return;

	// FXList.@PlayEvenIfShrouded (+24, default false), with retail 0x0052A660 / 0x006FBA90 dying/projectile cell fallback
	static const bool shroudOff = getenv("CSE_RA3_FX_SHROUD") && getenv("CSE_RA3_FX_SHROUD")[0] == '0';
	if (!shroudOff && !m_playEvenIfShrouded && ThePartitionManager)
	{
		if (const Player *obs = rts::getObservedOrLocalPlayer())
		{
			const Int pIdx = obs->getPlayerIndex();
			// (perf) getenv is slow on Windows: read once; env vars are start-up settings
			static const char *hitLifeOldEnv = getenv("CSE_RA3_HIT_PARTICLE_LIFE_OLD");
			const bool hitLifeNew = !(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
			if (primary && !(hitLifeNew && (primary->isEffectivelyDead() || primary->isDestroyed() ||
			    primary->isKindOf(KINDOF_PROJECTILE) || primary->friend_getPartitionData() == nullptr ||
			    primary->friend_getPartitionData()->friend_getCoiInUseCount() == 0)))
			{
				if (primary->getShroudedStatus(pIdx) > OBJECTSHROUD_PARTIAL_CLEAR)
					return;
			}
			else
			{
				const Coord3D c = {where.t[0], where.t[1], where.t[2]};
				if (ThePartitionManager->getShroudStatusForPlayer(pIdx, &c) != CELLSHROUD_CLEAR)
					return;
			}
		}
	}

	const double nowClock = RA3FXParticleSystemManager::instance().getClock();
	if (m_cullTrackingSec > 0.0f && TheSageFXListStore)
	{
		if (!TheSageFXListStore->checkAndRecordCullTracking(m_instanceId, m_cullTrackingSec, m_cullTrackingMin, m_cullTrackingMax, nowClock))
			return;
	}

	RA3FXParticleSystemManager::instance().recordFxListPlayed();

	SageAssetManager *ownerMgr = SageAssetManager::ownerOf(m_asset);
	Sage::ScopedGame sg(ownerMgr ? ownerMgr->game() : Sage::currentGame());

	RA3FXPlayContext ctx;
	ctx.where = &where;
	ctx.target = target;
	ctx.primary = primary;
	ctx.secondaryObj = secondaryObj;
	ctx.depth = depth;
	ctx.clockSec = nowClock;

	for (const std::unique_ptr<RA3FXNugget> &nugget : m_nuggets)
	{
		if (!nugget || !nugget->passesFilter(ctx))
			continue;
		nugget->doFX(ctx);
		if (nugget->isStopIfPlayed())
			break;
	}
}

void SageFXList::doFXPosInstance(const Coord3D *primary, const Matrix3D *primaryMtx,
                                Real /*primarySpeed*/, const Coord3D *secondary,
                                Real /*overrideRadius*/) const
{
	if (!primary)
		return;
	RA3Render::Xform where;
	where.t[0] = primary->x;
	where.t[1] = primary->y;
	where.t[2] = primary->z;
	if (primaryMtx)
		RA3FXUtil::matrixToQuat(*primaryMtx, where.q);
	const float at[3] = {secondary ? secondary->x : 0.0f, secondary ? secondary->y : 0.0f, secondary ? secondary->z : 0.0f};
	RA3Particles::HouseColorScope house(-1);
	playAtXform(where, 0, secondary ? at : nullptr, nullptr, nullptr);
}

void SageFXList::doFXObjInstance(const Object *primary, const Object *secondary) const
{
	if (!primary)
		return;
	RA3Render::Xform where;
	where.t[0] = primary->getPosition()->x;
	where.t[1] = primary->getPosition()->y;
	where.t[2] = primary->getPosition()->z;
	if (primary->getTransformMatrix())
		RA3FXUtil::matrixToQuat(*primary->getTransformMatrix(), where.q);
	const float at[3] = {
		secondary ? secondary->getPosition()->x : 0.0f,
		secondary ? secondary->getPosition()->y : 0.0f,
		secondary ? secondary->getPosition()->z : 0.0f
	};
	RA3Particles::HouseColorScope house((int)((unsigned)primary->getIndicatorColor() & 0xFFFFFFu));
	playAtXform(where, 0, secondary ? at : nullptr, primary, secondary);
}

// ---------------------------------------------------------------------------
// SageFXListStore
// ---------------------------------------------------------------------------

SageFXListStore::SageFXListStore() = default;

SageFXListStore::~SageFXListStore()
{
	clear();
}

void SageFXListStore::reset()
{
	resetClientVisuals();
}

void SageFXListStore::clear()
{
	resetClientVisuals();
	m_byLowerName.clear();
	m_byAsset.clear();
}

std::string SageFXListStore::normalizeKey(const char *s)
{
	if (!s || !*s)
		return std::string();
	std::string out(s);
	for (char &c : out)
		c = (char)tolower((unsigned char)c);
	return out;
}

const SageFXList *SageFXListStore::getOrBuildFromAsset(const Sage::Asset &a)
{
	auto it = m_byAsset.find(&a);
	if (it != m_byAsset.end())
		return it->second.get();

	std::unique_ptr<SageFXList> fx(CC3FXList::isCC3Asset(a) ? new CC3FXList() : new SageFXList());
	fx->initFromAsset(a);
	const SageFXList *ptr = fx.get();
	m_byAsset[&a] = std::move(fx);
	if (!ptr->getName().empty())
	{
		const std::string rawKey = normalizeKey(ptr->getName().c_str());
		if (m_byLowerName.find(rawKey) == m_byLowerName.end() || SageAssetManager::ownerOf(&a) != TheRauAssetManager)
			m_byLowerName[rawKey] = ptr;
	}
	return ptr;
}

void SageFXListStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	const std::string pfx = Sage::nameTag(mgr->game());
	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("FXList")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;
		const SageFXList *fx = getOrBuildFromAsset(*a);
		if (fx && !fx->getName().empty() && !pfx.empty())
		{
			const std::string tagged = pfx + "FX_" + fx->getName();
			m_byLowerName[normalizeKey(tagged.c_str())] = fx;
		}
	}
}

void SageFXListStore::bindAlias(const char *aliasName, uint32_t fxListId)
{
	if (!aliasName || !*aliasName || !fxListId)
		return;
	Sage::ScopedGame sg(Sage::isDualEngineName(aliasName) ? Sage::dualGame() : Sage::currentGame());
	if (const SageFXList *fx = findFXListById(fxListId))
		m_byLowerName[normalizeKey(aliasName)] = fx;
}

const SageFXList *SageFXListStore::findFXListById(uint32_t instanceId)
{
	if (!instanceId)
		return nullptr;
	if (const Sage::Asset *a = SageAssetManager::findAny(Sage::hash("FXList"), instanceId))
		return getOrBuildFromAsset(*a);
	return nullptr;
}

const SageFXList *SageFXListStore::findFXList(const char *name)
{
	if (!name || !*name || _stricmp(name, "None") == 0)
		return nullptr;

	if (name[0] == '#')
	{
		const uint32_t id = (uint32_t)strtoul(name + 1, nullptr, 16);
		return findFXListById(id);
	}

	const std::string key = normalizeKey(name);
	auto it = m_byLowerName.find(key);
	if (it != m_byLowerName.end())
		return it->second;

	Sage::ScopedGame sg(Sage::isDualEngineName(name) ? Sage::dualGame() : Sage::currentGame());

	// Strip optional game/FX_ prefix (e.g. "RA3FX_Foo", "RAUFX_Foo", "CC3FX_Foo", "KWFX_Foo", "RA3_Foo")
	const char *bare = name;
	if (_strnicmp(bare, "RA3FX_", 6) == 0 || _strnicmp(bare, "RAUFX_", 6) == 0 ||
	    _strnicmp(bare, "CC3FX_", 6) == 0 || _strnicmp(bare, "CC4FX_", 6) == 0)
	{
		bare += 6;
	}
	else if (_strnicmp(bare, "KWFX_", 5) == 0)
	{
		bare += 5;
	}
	else if (_strnicmp(bare, "RA3_", 4) == 0 || _strnicmp(bare, "RAU_", 4) == 0 || _strnicmp(bare, "RAU:", 4) == 0 ||
	         _strnicmp(bare, "CC3_", 4) == 0 || _strnicmp(bare, "CC3:", 4) == 0 || _strnicmp(bare, "CC4:", 4) == 0)
	{
		bare += 4;
		if (_strnicmp(bare, "FX_", 3) == 0)
		{
			if (const SageFXList *found = findFXListById(Sage::instanceHash(bare)))
			{
				m_byLowerName[key] = found;
				return found;
			}
			bare += 3;
		}
	}
	else if (_strnicmp(bare, "KW_", 3) == 0 || _strnicmp(bare, "KW:", 3) == 0)
	{
		bare += 3;
		if (_strnicmp(bare, "FX_", 3) == 0)
		{
			if (const SageFXList *found = findFXListById(Sage::instanceHash(bare)))
			{
				m_byLowerName[key] = found;
				return found;
			}
			bare += 3;
		}
	}
	if (const SageFXList *found = findFXListById(Sage::instanceHash(bare)))
	{
		m_byLowerName[key] = found;
		return found;
	}
	return nullptr;
}

void SageFXListStore::parseRA3FXList(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *token = ini->getNextToken();
	if (!TheSageFXListStore)
		TheSageFXListStore = new SageFXListStore();
	*(const SageFXList **)store = TheSageFXListStore->findFXList(token);
}

void SageFXListStore::playFXListById(uint32_t fxListId, const Coord3D *pos, const Matrix3D *mtx,
                                    const Object *primary, const Coord3D *target, const Object *secondaryObj)
{
	if (!pos || !fxListId)
		return;
	if (!TheSageFXListStore)
		TheSageFXListStore = new SageFXListStore();
	const SageFXList *fx = TheSageFXListStore->findFXListById(fxListId);
	if (!fx)
		return;

	RA3Render::Xform where;
	where.t[0] = pos->x;
	where.t[1] = pos->y;
	where.t[2] = pos->z;
	if (mtx)
		RA3FXUtil::matrixToQuat(*mtx, where.q);
	const float at[3] = {target ? target->x : 0.0f, target ? target->y : 0.0f, target ? target->z : 0.0f};
	RA3Particles::HouseColorScope house(primary ? (int)((unsigned)primary->getIndicatorColor() & 0xFFFFFFu) : -1);
	fx->playAtXform(where, 0, target ? at : nullptr, primary, secondaryObj);
}

void SageFXListStore::playFXListAtXform(uint32_t fxListId, const RA3Render::Xform &where, int depth,
                                       const float *target, const Object *primary, const Object *secondaryObj)
{
	if (!fxListId)
		return;
	if (!TheSageFXListStore)
		TheSageFXListStore = new SageFXListStore();
	if (const SageFXList *fx = TheSageFXListStore->findFXListById(fxListId))
		fx->playAtXform(where, depth, target, primary, secondaryObj);
}

void SageFXListStore::getParticleDebugStats(RA3ParticleDebugStats &out, Bool resetCounters)
{
	RA3FXParticleSystemManager::instance().fillDebugStats(out, resetCounters != FALSE);
}

bool SageFXListStore::checkAndRecordCullTracking(uint32_t instanceId, float windowSec, int cullMin, int cullMax, double nowSec)
{
	std::deque<double> &hist = m_cullTimes[instanceId];
	while (!hist.empty() && nowSec - hist.front() > (double)windowSec)
		hist.pop_front();
	const int cur = (int)hist.size();
	if (cur > cullMax)
		return false;
	if (cur > cullMin && cullMax > cullMin)
	{
		const float cullProb = (float)(cur - cullMin) / (float)(cullMax - cullMin);
		if (RA3FXUtil::rand01() < cullProb)
			return false;
	}
	hist.push_back(nowSec);
	return true;
}

void SageFXListStore::addAttachedModel(DrawableID drawableId, const RA3Render::Model *model,
                                      const float localPos[3], const float localQuat[4],
                                      const RA3Render::Xform &worldWhere, double expireClock, unsigned teamRGB)
{
	if (!model || m_attachedModels.size() >= 256)
		return;
	AttachedModelEntry am;
	am.drawableId = drawableId;
	am.model = model;
	for (int k = 0; k < 3; ++k)
	{
		am.localPos[k] = localPos[k];
		am.worldT[k] = worldWhere.t[k];
	}
	for (int k = 0; k < 4; ++k)
	{
		am.localQuat[k] = localQuat[k];
		am.worldQ[k] = worldWhere.q[k];
	}
	am.expireClock = expireClock;
	am.teamRGB = teamRGB;
	m_attachedModels.push_back(am);
}

void SageFXListStore::addClientBeam(const float start[3], const float end[3], double startClock, double expireClock,
                                   float width, const float color[4], const Sage::Asset *texture)
{
	if (m_fxBeams.size() >= 128)
		return;
	ClientBeamEntry bm;
	memcpy(bm.start, start, sizeof(bm.start));
	memcpy(bm.end, end, sizeof(bm.end));
	bm.startClock = startClock;
	bm.expireClock = expireClock;
	bm.width = width;
	memcpy(bm.color, color, sizeof(bm.color));
	bm.texture = texture;
	m_fxBeams.push_back(bm);
}

void SageFXListStore::renderClientVisuals(const RA3Render::View &view, double clockSec)
{
	{
		size_t keepM = 0;
		for (size_t i = 0; i < m_attachedModels.size(); ++i)
		{
			AttachedModelEntry &am = m_attachedModels[i];
			if (!am.model || clockSec >= am.expireClock)
				continue;
			if (am.drawableId != INVALID_DRAWABLE_ID)
			{
				Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(am.drawableId) : nullptr;
				if (!d)
				{
					// (perf) getenv is slow on Windows: read once; env vars are start-up settings
					static const char *hitLifeOldEnv = getenv("CSE_RA3_HIT_PARTICLE_LIFE_OLD");
					if (hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1')
						continue;
					am.drawableId = INVALID_DRAWABLE_ID;
				}
				else
				{
					RA3Render::Xform objXf;
					objXf.t[0] = d->getPosition()->x;
					objXf.t[1] = d->getPosition()->y;
					objXf.t[2] = d->getPosition()->z;
					if (d->getTransformMatrix())
						RA3FXUtil::matrixToQuat(*d->getTransformMatrix(), objXf.q);
					float worldOff[3];
					RA3Render::qrot(objXf.q, am.localPos, worldOff);
					for (int k = 0; k < 3; ++k)
						am.worldT[k] = objXf.t[k] + worldOff[k];
					RA3Render::qmul(objXf.q, am.localQuat, am.worldQ);
				}
			}
			m_attachedModels[keepM++] = am;
		}
		m_attachedModels.resize(keepM);

		size_t keepB = 0;
		for (size_t i = 0; i < m_fxBeams.size(); ++i)
			if (clockSec < m_fxBeams[i].expireClock)
				m_fxBeams[keepB++] = m_fxBeams[i];
		m_fxBeams.resize(keepB);
	}

	if (!m_attachedModels.empty())
	{
		static RA3Render::Pose pivots;
		for (const AttachedModelEntry &am : m_attachedModels)
		{
			if (!am.model)
				continue;
			RA3Render::Xform xf;
			memcpy(xf.t, am.worldT, sizeof(xf.t));
			memcpy(xf.q, am.worldQ, sizeof(xf.q));
			RA3Render::DrawOptions opt;
			const double rem = am.expireClock - clockSec;
			if (rem < 0.5)
				opt.opacity = (float)std::max(0.0, rem * 2.0);
			RA3Render::pose(*am.model, xf, nullptr, 0.0f, nullptr, 0, pivots);
			RA3Render::draw(*am.model, pivots, view, am.teamRGB, false, RA3Render::ALL_PARTS, &opt);
		}
	}

	if (!m_fxBeams.empty())
	{
		static std::vector<ClientBeamRibbonVertex> bVerts;
		static std::vector<uint32_t> bIdx;
		for (size_t bi = 0; bi < m_fxBeams.size();)
		{
			const Sage::Asset *batchTex = m_fxBeams[bi].texture;
			bVerts.clear();
			bIdx.clear();
			size_t bend = bi;
			while (bend < m_fxBeams.size() && m_fxBeams[bend].texture == batchTex)
			{
				const ClientBeamEntry &bm = m_fxBeams[bend];
				const float along[3] = {bm.end[0] - bm.start[0], bm.end[1] - bm.start[1], bm.end[2] - bm.start[2]};
				const float toEye[3] = {view.eye[0] - bm.start[0], view.eye[1] - bm.start[1], view.eye[2] - bm.start[2]};
				float side[3] = {
					along[1] * toEye[2] - along[2] * toEye[1],
					along[2] * toEye[0] - along[0] * toEye[2],
					along[0] * toEye[1] - along[1] * toEye[0]
				};
				const float len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
				if (len >= 1e-5f)
				{
					for (int c = 0; c < 3; ++c)
						side[c] = side[c] / len * (0.5f * bm.width);
					const float dur = std::max(0.01f, (float)(bm.expireClock - bm.startClock));
					const float fade = std::max(0.0f, std::min(1.0f, (float)(bm.expireClock - clockSec) / dur));
					const uint32_t base = (uint32_t)bVerts.size();
					const float *pts[2] = {bm.start, bm.end};
					for (int p = 0; p < 2; ++p)
					{
						for (int e = 0; e < 2; ++e)
						{
							ClientBeamRibbonVertex v;
							for (int c = 0; c < 3; ++c)
								v.position[c] = pts[p][c] + (e ? -side[c] : side[c]);
							v.color[0] = bm.color[0] * fade;
							v.color[1] = bm.color[1] * fade;
							v.color[2] = bm.color[2] * fade;
							v.color[3] = bm.color[3] * fade;
							v.uv[0] = (float)e;
							v.uv[1] = (float)p;
							bVerts.push_back(v);
						}
					}
					const uint32_t q[6] = {base, base + 1, base + 2, base + 1, base + 3, base + 2};
					bIdx.insert(bIdx.end(), q, q + 6);
				}
				++bend;
			}
			RA3Render::EffectDraw fx;
			if (!bIdx.empty() && fx.begin("Trail", "Default", view))
			{
				fx.define("Draw.ShaderType", (float)RA3_FXSHADER_ADDITIVE);
				const unsigned long long texHandle = batchTex ? RA3Render::assetTexture(batchTex) : 0;
				fx.texture("Particle.Draw.Texture", texHandle ? texHandle : RA3Render::solidTexture(0xFFFFFFFFu));
				static const RA3Render::Attribute ATTRIBUTES[] = {
					{"POSITION0", VK8_ATTR_FLOAT3, offsetof(ClientBeamRibbonVertex, position)},
					{"COLOR0", VK8_ATTR_FLOAT4, offsetof(ClientBeamRibbonVertex, color)},
					{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(ClientBeamRibbonVertex, uv)},
				};
				fx.drawClient(ATTRIBUTES, 3, sizeof(ClientBeamRibbonVertex), bVerts.data(), (unsigned)bVerts.size(),
				              bIdx.data(), (unsigned)bIdx.size(), 4);
			}
			bi = bend;
		}
	}
}

void SageFXListStore::resetClientVisuals()
{
	m_cullTimes.clear();
	m_attachedModels.clear();
	m_fxBeams.clear();
}

void SageFXListStore::forgetUnloadedAssets(const std::unordered_set<const Sage::Asset *> &going)
{
	resetClientVisuals();
	if (going.empty())
		return;
	bool removedAny = false;
	for (auto it = m_byAsset.begin(); it != m_byAsset.end();)
	{
		if (going.count(it->first) > 0)
		{
			it = m_byAsset.erase(it);
			removedAny = true;
		}
		else
		{
			++it;
		}
	}
	if (removedAny)
	{
		for (auto it = m_byLowerName.begin(); it != m_byLowerName.end();)
		{
			bool alive = false;
			for (const auto &kv : m_byAsset)
			{
				if (kv.second.get() == it->second)
				{
					alive = true;
					break;
				}
			}
			if (!alive)
				it = m_byLowerName.erase(it);
			else
				++it;
		}
	}
}
