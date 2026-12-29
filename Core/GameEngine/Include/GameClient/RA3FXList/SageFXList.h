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
// SageFXList.h -- Standalone 1:1 Red Alert 3 / Uprising FXList & SageFXListStore
// (AssetTypeFXList.xsd, TypeId = 0x86682E78, retail factory = 0x0053C5E0,
// ctor = 0x00533C30, vtable = 0x00BED06C, sizeof = 32B).
// Completely decoupled from Zero Hour FXList / FXListStore.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/RA3FXList/RA3FXNugget.h"

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class INI;
class Matrix3D;
class Object;
class SageAssetManager;

struct RA3ParticleDebugStats
{
	UnsignedInt fxListsPlayed = 0;
	UnsignedInt systemsCreated = 0;
	UnsignedInt particlesEmitted = 0;
	UnsignedInt liveSystems = 0;
	UnsignedInt liveParticles = 0;
};

class SageFXList
{
public:
	static constexpr uint32_t kTypeId = 0x86682E78u;

	SageFXList() = default;
	virtual ~SageFXList() = default;

	virtual void initFromAsset(const Sage::Asset &a);

	const Sage::Asset *getAsset() const { return m_asset; }
	uint32_t getInstanceId() const { return m_instanceId; }
	const std::string &getName() const { return m_name; }
	bool isPlayEvenIfShrouded() const { return m_playEvenIfShrouded; }
	bool isTailorable() const { return m_tailorable; }
	float getCullTrackingSeconds() const { return m_cullTrackingSec; }
	int getCullTrackingMin() const { return m_cullTrackingMin; }
	int getCullTrackingMax() const { return m_cullTrackingMax; }

	/// Execute polymorphic nugget list at world Xform
	void playAtXform(const RA3Render::Xform &where, int depth = 0, const float *target = nullptr,
	                 const Object *primary = nullptr, const Object *secondaryObj = nullptr) const;

	void doFXPosInstance(const Coord3D *primary, const Matrix3D *primaryMtx = nullptr,
	                     Real primarySpeed = 0.0f, const Coord3D *secondary = nullptr,
	                     Real overrideRadius = 0.0f) const;

	void doFXObjInstance(const Object *primary, const Object *secondary = nullptr) const;

	static inline void doFXPos(const SageFXList *fx, const Coord3D *primary, const Matrix3D *primaryMtx = nullptr,
	                           Real primarySpeed = 0.0f, const Coord3D *secondary = nullptr, Real overrideRadius = 0.0f)
	{
		if (fx)
			fx->doFXPosInstance(primary, primaryMtx, primarySpeed, secondary, overrideRadius);
	}

	static inline void doFXObj(const SageFXList *fx, const Object *primary, const Object *secondary = nullptr)
	{
		if (fx)
			fx->doFXObjInstance(primary, secondary);
	}

protected:
	const Sage::Asset *m_asset = nullptr;
	uint32_t m_instanceId = 0;
	std::string m_name;
	bool m_playEvenIfShrouded = false;
	bool m_tailorable = false;
	float m_cullTrackingSec = 0.0f;
	int m_cullTrackingMin = 0;
	int m_cullTrackingMax = 0;
	std::vector<std::unique_ptr<RA3FXNugget>> m_nuggets;
};

class SageFXListStore : public SubsystemInterface
{
public:
	SageFXListStore();
	virtual ~SageFXListStore() override;

	virtual void init() override {}
	virtual void reset() override;
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void bindAlias(const char *aliasName, uint32_t fxListId);

	const SageFXList *findFXList(const char *name);
	const SageFXList *findFXListById(uint32_t instanceId);

	/// INI FieldParse helper for RA3 module data tables
	static void parseRA3FXList(INI *ini, void *instance, void *store, const void *userData);

	/// Direct execution helpers by FXList asset instanceId
	static void playFXListById(uint32_t fxListId, const Coord3D *pos, const Matrix3D *mtx = nullptr,
	                           const Object *primary = nullptr, const Coord3D *target = nullptr,
	                           const Object *secondaryObj = nullptr);

	static void playFXListAtXform(uint32_t fxListId, const RA3Render::Xform &where, int depth = 0,
	                              const float *target = nullptr, const Object *primary = nullptr,
	                              const Object *secondaryObj = nullptr);

	static void getParticleDebugStats(RA3ParticleDebugStats &out, Bool resetCounters);

	// Client-only runtime tracking for CullTracking, AttachedModelFXNugget, and RayEffect/LaserFXNugget beams
	bool checkAndRecordCullTracking(uint32_t instanceId, float windowSec, int cullMin, int cullMax, double nowSec);

	void addAttachedModel(DrawableID drawableId, const RA3Render::Model *model,
	                      const float localPos[3], const float localQuat[4],
	                      const RA3Render::Xform &worldWhere, double expireClock, unsigned teamRGB);

	void addClientBeam(const float start[3], const float end[3], double startClock, double expireClock,
	                   float width, const float color[4], const Sage::Asset *texture = nullptr);

	bool hasClientVisuals() const { return !m_attachedModels.empty() || !m_fxBeams.empty(); }
	void renderClientVisuals(const RA3Render::View &view, double clockSec);
	void resetClientVisuals();
	void forgetUnloadedAssets(const std::unordered_set<const Sage::Asset *> &going);

private:
	struct AttachedModelEntry
	{
		DrawableID drawableId = INVALID_DRAWABLE_ID;
		const RA3Render::Model *model = nullptr;
		float localPos[3] = {0.0f, 0.0f, 0.0f};
		float localQuat[4] = {0.0f, 0.0f, 0.0f, 1.0f};
		float worldT[3] = {0.0f, 0.0f, 0.0f};
		float worldQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
		double expireClock = 0.0;
		unsigned teamRGB = 0;
	};

	struct ClientBeamEntry
	{
		float start[3] = {0.0f, 0.0f, 0.0f};
		float end[3] = {0.0f, 0.0f, 0.0f};
		double startClock = 0.0;
		double expireClock = 0.0;
		float width = 4.0f;
		float color[4] = {1.0f, 0.6f, 0.3f, 1.0f};
		const Sage::Asset *texture = nullptr;
	};

	const SageFXList *getOrBuildFromAsset(const Sage::Asset &a);
	static std::string normalizeKey(const char *s);

	std::unordered_map<const Sage::Asset *, std::unique_ptr<SageFXList>> m_byAsset;
	std::unordered_map<std::string, const SageFXList *> m_byLowerName;
	std::map<uint32_t, std::deque<double>> m_cullTimes;
	std::vector<AttachedModelEntry> m_attachedModels;
	std::vector<ClientBeamEntry> m_fxBeams;
};

extern SageFXListStore *TheSageFXListStore;
