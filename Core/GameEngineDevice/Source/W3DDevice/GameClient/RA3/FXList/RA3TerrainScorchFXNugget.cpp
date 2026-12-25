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

#include "GameClient/RA3FXList/RA3TerrainScorchFXNugget.h"

#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include <cstdio>
#include <map>
#include <vector>

void RA3TerrainScorchFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	m_scorchType = (int)RA3FXBinary::u32(a, offset + 44);
	m_radius = RA3FXBinary::f32(a, offset + 48);
	m_randomLow = 1;
	m_randomHigh = 4;
	if (const uint32_t r = RA3FXBinary::follow(a, offset + 52))
	{
		m_randomLow = (int)RA3FXBinary::u32(a, r) + 1;
		m_randomHigh = (int)RA3FXBinary::u32(a, r + 4) + 1;
	}
}

void RA3TerrainScorchFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where)
		return;
	const float x = ctx.where->t[0];
	const float y = ctx.where->t[1];

	static uint32_t s_random = 12345u;
	auto pick = [](int lo, int hi) {
		s_random = s_random * 1664525u + 1013904223u;
		return hi > lo ? lo + (int)((s_random >> 8) % (uint32_t)(hi - lo + 1)) : lo;
	};

	int type = m_scorchType;
	if (type == 16)
	{
		static std::map<int, std::vector<int>> byClass;
		static std::vector<int> firstClass;		// (521160, E1) a class without marks takes the first setting's
		static bool read = false;
		if (!read)
		{
			read = true;
			const Sage::Asset *s = TheSageAssetManager ? TheSageAssetManager->find("ScorchMarkSettings", "Settings_ScorchMarks") : nullptr;
			if (s)
			{
				for (const Sage::TokenObject &m : Sage::TokenObject::root(*s).list("ScorchMarkSetting"))
				{
					std::vector<int> &marks = byClass[m.getInt("TerrainClass", 0)];
					for (uint32_t off : m.valueList("Scorch"))
						marks.push_back((int)m.u32At(off) + 1);
					if (firstClass.empty())
						firstClass = marks;
				}
			}
			fprintf(stderr, "[ra3fx] scorch marks for %d terrain classes%s\n", (int)byClass.size(), s ? "" : " (no ScorchMarkSettings)");
			fflush(stderr);
		}
		const auto it = byClass.find(RA3TerrainRender::terrainClassAt(x, y));
		type = (it != byClass.end() && !it->second.empty()) ? it->second[pick(0, (int)it->second.size() - 1)]
			: !firstClass.empty() && !Sage::tiberiumGame() && !(getenv("GGC_RA3_SCORCH_MARKS_OLD") && getenv("GGC_RA3_SCORCH_MARKS_OLD")[0] == '1') ? firstClass[pick(0, (int)firstClass.size() - 1)] : pick(1, 4);
	}
	else if (type < 0)
	{
		type = pick(m_randomLow, m_randomHigh);
	}
	else
	{
		type += 1;
	}
	// (52A4B0, E1) turned at random. GGC_RA3_FX_PLACE_OLD=1: not
	static const bool old = getenv("GGC_RA3_FX_PLACE_OLD") != nullptr && getenv("GGC_RA3_FX_PLACE_OLD")[0] == '1';
	const float turn = !old && Sage::isRedAlert3Family() ? 6.2831853f * RA3FXUtil::rand01() - 3.1415927f : 0.0f;
	RA3TerrainRender::addScorch(ctx.where->t, m_radius, type, turn);
}
