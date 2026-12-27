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

#include "GameClient/RA3FXList/RA3FXNugget.h"

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

namespace
{

Int mapRa3ModelConditionToEngineBit(const char *ra3Name)
{
	if (!ra3Name || !*ra3Name)
		return -1;
	if (!strcmp(ra3Name, "STRUCTURE_UNPACKING"))
		return MODELCONDITION_PARTIALLY_CONSTRUCTED;
	return ModelConditionFlags::getSingleBitFromName(ra3Name);
}

bool parseModelConditionMask(const Sage::TokenObject &tok, const char *field, ModelConditionFlags &outMask)
{
	outMask.clear();
	if (!tok.valid())
		return false;
	bool any = false;
	const std::vector<uint32_t> bits = tok.getFlags(field, Sage::ModelConditionWords);
	for (size_t w = 0; w < bits.size(); ++w)
	{
		if (!bits[w])
			continue;
		for (int b = 0; b < 32; ++b)
		{
			if (!((bits[w] >> b) & 1u))
				continue;
			const char *name = Sage::enumName(Sage::ModelConditionNames, (int)(w * 32 + b));
			const Int engBit = mapRa3ModelConditionToEngineBit(name);
			if (engBit >= 0)
			{
				outMask.set((ModelConditionFlagType)engBit);
				any = true;
			}
		}
	}
	return any;
}

const Sage::Asset *refFromToken(const Sage::TokenObject &o, const char *field, const char *type)
{
	if (const Sage::Asset *a = o.getRef(field))
		return a;
	const uint32_t h = o.getU32(field);
	return h ? SageAssetManager::findAny(Sage::hash(type), h) : nullptr;
}

} // namespace

bool RA3FXPlayContext::isOnWater() const
{
	if (onWater < 0)
	{
		onWater = (where && TheTerrainLogic && TheTerrainLogic->isUnderwater(where->t[0], where->t[1])) ? 1 : 0;
	}
	return onWater == 1;
}

bool RA3FXPlayContext::isOnObject() const
{
	return primary != nullptr && where != nullptr && where->t[0] == primary->getPosition()->x && where->t[1] == primary->getPosition()->y &&
		where->t[2] == primary->getPosition()->z;
}

namespace RA3FXUtil
{

uint32_t randNext()
{
	static uint32_t s_rand = 12345u;
	s_rand = s_rand * 1664525u + 1013904223u;
	return s_rand;
}

float rand01()
{
	return (randNext() >> 8) / 16777216.0f;
}

void matrixToQuat(const Matrix3D &mtx, float outQ[4])
{
	float rows[3][3];
	for (int i = 0; i < 3; ++i)
	{
		float len = 0.0f;
		for (int k = 0; k < 3; ++k)
		{
			rows[i][k] = mtx[k][i];
			len += rows[i][k] * rows[i][k];
		}
		len = len > 0.0f ? 1.0f / sqrtf(len) : 1.0f;
		for (int k = 0; k < 3; ++k)
			rows[i][k] *= len;
	}
	RA3Render::quatFromRows(rows, outQ);
}

bool lookupObjectBoneWorld(const Object *obj, const std::string &boneName, RA3Render::Xform &outWhere)
{
	if (!obj || boneName.empty())
		return false;
	Drawable *draw = obj->getDrawable();
	if (!draw)
		return false;
	Coord3D bonePos;
	Matrix3D boneMtx;
	Int found = draw->getCurrentClientBonePositions(boneName.c_str(), 0, &bonePos, &boneMtx, 1);
	if (found <= 0)
		found = draw->getCurrentClientBonePositions(boneName.c_str(), 1, &bonePos, &boneMtx, 1);
	if (found <= 0)
		return false;
	Coord3D worldPos;
	Matrix3D worldMtx;
	obj->convertBonePosToWorldPos(&bonePos, &boneMtx, &worldPos, &worldMtx);
	outWhere.t[0] = worldPos.x;
	outWhere.t[1] = worldPos.y;
	outWhere.t[2] = worldPos.z;
	matrixToQuat(worldMtx, outWhere.q);
	return true;
}

void resolveLaserOrRayAppearance(const Sage::Asset *gameObjAsset, float outColor[4], float &outWidth,
                                 double &outDurationSec, const Sage::Asset *&outTexture)
{
	outColor[0] = 1.0f;
	outColor[1] = 0.6f;
	outColor[2] = 0.3f;
	outColor[3] = 1.0f;
	outWidth = 4.0f;
	outDurationSec = 0.35;
	outTexture = nullptr;

	if (!gameObjAsset || !gameObjAsset->data)
		return;

	SageAssetManager *ownerMgr = SageAssetManager::ownerOf(gameObjAsset);
	Sage::ScopedGame sg(ownerMgr ? ownerMgr->game() : Sage::currentGame());
	const Sage::TokenObject root = Sage::TokenObject::root(*gameObjAsset);
	if (!root.valid())
		return;

	for (const Sage::TokenObject &m : root.list("Draws"))
	{
		if (m.has("LaserWidth"))
			outWidth = std::max(0.5f, m.getFloat("LaserWidth", outWidth));
		else if (m.has("OuterBeamWidth"))
			outWidth = std::max(0.5f, m.getFloat("OuterBeamWidth", outWidth));
		else if (m.has("InnerBeamWidth"))
			outWidth = std::max(0.5f, m.getFloat("InnerBeamWidth", outWidth));

		const Sage::TokenObject innerCol = m.object("InnerColor");
		const Sage::TokenObject outerCol = m.object("OuterColor");
		const Sage::TokenObject colObj = innerCol.valid() ? innerCol : outerCol;
		if (colObj.valid())
		{
			float r = colObj.getFloat("R", 1.0f);
			float g = colObj.getFloat("G", 0.6f);
			float b = colObj.getFloat("B", 0.3f);
			if (r > 1.0f || g > 1.0f || b > 1.0f)
			{
				r /= 255.0f;
				g /= 255.0f;
				b /= 255.0f;
			}
			outColor[0] = r;
			outColor[1] = g;
			outColor[2] = b;
		}

		const Sage::TokenObject fx = m.object("FXShader");
		if (fx.valid())
		{
			std::vector<Sage::TokenObject> constants = fx.list("Constants");
			if (constants.empty())
			{
				const Sage::TokenObject cs = fx.object("Constants");
				for (const char *kind : {"Texture", "Float"})
					for (const Sage::TokenObject &c : cs.list(kind))
						constants.push_back(c);
			}
			for (const Sage::TokenObject &c : constants)
			{
				const std::string cname = c.getString("Name");
				if (c.isType("FXShaderConstantTexture") && cname == "Texture1" && !outTexture)
				{
					outTexture = refFromToken(c, "Value", "Texture");
					if (!outTexture)
					{
						for (uint32_t off : c.valueList("Value"))
							if ((outTexture = c.asset()->reference(off)) != nullptr)
								break;
					}
				}
				else if (c.isType("FXShaderConstantFloat") &&
				         (cname == "ColorEmissive" || cname == "Color" || cname == "DiffuseColor"))
				{
					float vals[4] = {1.0f, 1.0f, 1.0f, 1.0f};
					unsigned vc = 0;
					for (uint32_t off : c.valueList("Value"))
						if (vc < 4)
							vals[vc++] = c.floatAt(off);
					if (vc >= 3)
					{
						const float peak = std::max(1.0f, std::max(vals[0], std::max(vals[1], vals[2])));
						outColor[0] = std::max(0.0f, vals[0] / peak);
						outColor[1] = std::max(0.0f, vals[1] / peak);
						outColor[2] = std::max(0.0f, vals[2] / peak);
					}
				}
			}
		}
	}

	for (const Sage::TokenObject &b : root.list("Behaviors"))
	{
		if (b.isType("LifetimeUpdate"))
		{
			const float maxLife = b.getFloat("MaxLifetime", b.getFloat("MinLifetime", 0.0f));
			if (maxLife > 0.01f && maxLife < 10.0f)
				outDurationSec = (double)maxLife;
		}
	}
}

} // namespace RA3FXUtil

void RA3FXNugget::initBaseFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	if (offset + 43 > a.size)
		return;

	m_weather = (int)RA3FXBinary::u32(a, offset + 20);
	m_stopIfPlayed = a.data[offset + 40] != 0;
	m_onlyIfOnLand = a.data[offset + 41] != 0;
	m_playIfSourceIsStealthed = a.data[offset + 42] != 0;

	if (tok && tok->valid())
	{
		if (RA3FXBinary::follow(a, offset + 4))
			m_hasReqSecondaryMC = parseModelConditionMask(*tok, "RequiredSecondaryModelConditions", m_reqSecondaryMC);
		if (RA3FXBinary::follow(a, offset + 8))
			m_hasExclSecondaryMC = parseModelConditionMask(*tok, "ExcludedSecondaryModelConditions", m_exclSecondaryMC);
		if (RA3FXBinary::follow(a, offset + 12))
			m_hasReqSourceMC = parseModelConditionMask(*tok, "RequiredSourceModelConditions", m_reqSourceMC);
		if (RA3FXBinary::follow(a, offset + 16))
			m_hasExclSourceMC = parseModelConditionMask(*tok, "ExcludedSourceModelConditions", m_exclSourceMC);

		if (RA3FXBinary::follow(a, offset + 24))
		{
			const Sage::TokenObject sf = tok->object("SecondaryObjectFilter");
			if (sf.valid())
			{
				m_secondaryFilter.initFromTokenObject(sf);
				m_hasSecondaryFilter = true;
			}
		}
		if (RA3FXBinary::follow(a, offset + 28))
		{
			const Sage::TokenObject pf = tok->object("SourceObjectFilter");
			if (pf.valid())
			{
				m_sourceFilter.initFromTokenObject(pf);
				m_hasSourceFilter = true;
			}
		}
	}

	m_forbiddenDisabledMask.clear();
	m_hasForbiddenDisabled = false;
	const uint32_t disCount = RA3FXBinary::u32(a, offset + 32);
	const uint32_t disArr = RA3FXBinary::follow(a, offset + 36);
	for (uint32_t k = 0; disArr && k < disCount && k < 16; ++k)
	{
		const int dv = (int)RA3FXBinary::u32(a, disArr + 4 * k);
		if (const char *dn = Sage::enumName(Sage::DisabledTypeNames, dv))
		{
			const Int db = DisabledMaskType::getSingleBitFromName(dn);
			if (db >= 0 && db < DISABLED_COUNT)
			{
				m_forbiddenDisabledMask.set((DisabledType)db);
				m_hasForbiddenDisabled = true;
			}
		}
	}
}

/// GGC_RA3_FX_NUGGET_TEST_OLD=1 (and Command & Conquer 3, Kane's Wrath): who sees the source by its status and his side, the two filters from each other's side
static bool fxNuggetTestOn()
{
	static const bool old = getenv("GGC_RA3_FX_NUGGET_TEST_OLD") && getenv("GGC_RA3_FX_NUGGET_TEST_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

bool RA3FXNugget::passesFilter(const RA3FXPlayContext &ctx) const
{
	static const bool waterLandOff = getenv("GGC_RA3_FX_WATERLAND") && getenv("GGC_RA3_FX_WATERLAND")[0] == '0';
	if (!waterLandOff && m_onlyIfOnLand && !asksLandItself() && ctx.isOnWater())
		return false;

	if (m_weather != 6 && m_weather >= 0 && TheGlobalData && (int)TheGlobalData->m_weather != m_weather)
		return false;

	static const ModelConditionFlags s_emptyMC;
	if (const Object *primary = ctx.primary)
	{
		// (520BA0, E2) not of one he who looks does not see (its drawable's stealth look, 5); nobody's filters
		if (fxNuggetTestOn())
		{
			if (!m_playIfSourceIsStealthed && primary->getDrawable() && primary->getDrawable()->getStealthLook() == STEALTHLOOK_INVISIBLE)
				return false;
		}
		else if (!m_playIfSourceIsStealthed)
		{
			const ObjectStatusMaskType &st = primary->getStatusBits();
			if (st.test(OBJECT_STATUS_STEALTHED) && !st.test(OBJECT_STATUS_DETECTED) && !st.test(OBJECT_STATUS_DISGUISED))
			{
				const Player *obs = rts::getObservedOrLocalPlayer();
				if (obs && primary->getTeam() && obs->getRelationship(primary->getTeam()) != ALLIES)
					return false;
			}
		}
		if (m_hasReqSourceMC || m_hasExclSourceMC)
		{
			const Drawable *draw = primary->getDrawable();
			const ModelConditionFlags &cur = draw ? draw->getModelConditionFlags() : s_emptyMC;
			if (m_hasReqSourceMC && !cur.testForAll(m_reqSourceMC))
				return false;
			if (m_hasExclSourceMC && cur.anyIntersectionWith(m_exclSourceMC))
				return false;
		}
		if (m_hasSourceFilter && !m_sourceFilter.matches(primary, fxNuggetTestOn() ? nullptr : ctx.secondaryObj))
			return false;
		if (m_hasForbiddenDisabled && primary->getDisabledFlags().anyIntersectionWith(m_forbiddenDisabledMask))
			return false;
	}

	if (const Object *secondaryObj = ctx.secondaryObj)
	{
		// (520CC9 - 520D18, E2) the other object is asked for the source's two lists again, never for its own: the original's bug, kept.
		// GGC_RA3_FX_FILTER_OLD=1 (drawing and sound only): for its own
		static const bool filterOld = getenv("GGC_RA3_FX_FILTER_OLD") && getenv("GGC_RA3_FX_FILTER_OLD")[0] == '1';
		if (!filterOld && Sage::isRedAlert3Family())
		{
			const Drawable *draw = secondaryObj->getDrawable();
			const ModelConditionFlags &cur = draw ? draw->getModelConditionFlags() : s_emptyMC;
			if ((m_hasReqSourceMC && !cur.testForAll(m_reqSourceMC)) || (m_hasExclSourceMC && cur.anyIntersectionWith(m_exclSourceMC)))
				return false;
		}
		else if (m_hasReqSecondaryMC || m_hasExclSecondaryMC)
		{
			const Drawable *draw = secondaryObj->getDrawable();
			const ModelConditionFlags &cur = draw ? draw->getModelConditionFlags() : s_emptyMC;
			if (m_hasReqSecondaryMC && !cur.testForAll(m_reqSecondaryMC))
				return false;
			if (m_hasExclSecondaryMC && cur.anyIntersectionWith(m_exclSecondaryMC))
				return false;
		}
		if (m_hasSecondaryFilter && !m_secondaryFilter.matches(secondaryObj, fxNuggetTestOn() ? nullptr : ctx.primary))
			return false;
	}
	return true;
}
