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

// SageScorch.cpp -- W3DScorch's marks of the later SAGE games.

#include "W3DDevice/GameClient/W3DScorch.h"
#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "Common/SageAssetManager.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/gfxwrapper.h"

class SageScorch : public W3DScorch
{
public:
	using W3DScorch::W3DScorch;

	virtual void invalidateBuffers() override
	{
		W3DScorch::invalidateBuffers();
		m_sageDirty = true;
	}

	virtual void drawScorches(WorldHeightMap& map, CameraClass* camera = nullptr) override;

private:
	struct SageVertex
	{
		float x, y, z;
		unsigned normal, color;
		float u, v;
		unsigned tangent, binormal;
	};
	std::vector<SageVertex> m_sageVertices;
	std::vector<unsigned short> m_sageIndices;
	Bool m_sageDirty = true;
};

W3DScorchInterface *W3DScorch::create(bool deduplicateScorches)
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW SageScorch(deduplicateScorches);
	return NEW W3DScorch(deduplicateScorches);
}

/** CustomSageEngine (1.1): the scorches of a SAGE game: the same marks (its Texture:EXScorch01 has the engine's layout, 3 by 3
	spaced by 1.5) laid on the terrain cells as the engine lays them, drawn with Red Alert 3's terrain effect, technique
	Scorch (blended, lit with the terrain lights; its vertices: normal, tangent and binormal packed as (n + 1) * 100, the
	texture coordinates times 30000). None when the game has no such texture. */
void SageScorch::drawScorches(WorldHeightMap& map, CameraClass* camera)
{
	if (!camera)
		return;
	// (found again once the map's streams have changed: 2026-10-28, the asset of the game before is gone)
	static const Sage::Asset* texture = nullptr;
	static UnsignedInt looked = ~0u;
	const UnsignedInt generation = TheSageAssetManager ? TheSageAssetManager->mapStreamsGeneration() : 0;
	if (looked != generation)
	{
		looked = generation;
		texture = TheSageAssetManager ? TheSageAssetManager->find("Texture", "EXScorch01") : nullptr;
	}
	if (!texture || m_scorches.empty())
		return;
	if (m_sageDirty)
	{
		m_sageDirty = false;
		m_sageVertices.clear();
		m_sageIndices.clear();
		const unsigned up = 100u | 100u << 8 | 200u << 16, east = 200u | 100u << 8 | 100u << 16, north = 100u | 200u << 8 | 100u << 16;
		for (std::deque<TScorch>::reverse_iterator it = m_scorches.rbegin(); it != m_scorches.rend(); ++it)
		{
			const TScorch& scorch = *it;
			const Real radius = scorch.radius;
			const Vector3 loc = scorch.location;
			Int minX = REAL_TO_INT_FLOOR((loc.X - radius) / MAP_XY_FACTOR);
			Int minY = REAL_TO_INT_FLOOR((loc.Y - radius) / MAP_XY_FACTOR);
			Int maxX = REAL_TO_INT_CEIL((loc.X + radius) / MAP_XY_FACTOR) + 1;
			Int maxY = REAL_TO_INT_CEIL((loc.Y + radius) / MAP_XY_FACTOR) + 1;
			minX = minX < -map.getBorderSizeInline() ? -map.getBorderSizeInline() : minX;
			minY = minY < -map.getBorderSizeInline() ? -map.getBorderSizeInline() : minY;
			maxX = maxX > map.getXExtent() - map.getBorderSizeInline() ? map.getXExtent() - map.getBorderSizeInline() : maxX;
			maxY = maxY > map.getYExtent() - map.getBorderSizeInline() ? map.getYExtent() - map.getBorderSizeInline() : maxY;
			const Int countX = maxX - minX, countY = maxY - minY;
			if (countX < 2 || countY < 2 || m_sageVertices.size() + (size_t)(countX * countY) > 65535)
				continue;
			const size_t start = m_sageVertices.size();
			const Real uOffset = (scorch.scorchType % SCORCH_PER_ROW) * 1.5f, vOffset = (scorch.scorchType / SCORCH_PER_ROW) * 1.5f;
			for (Int j = minY; j < maxY; j++)
				for (Int i = minX; i < maxX; i++)
				{
					SageVertex v;
					v.x = i * MAP_XY_FACTOR;
					v.y = j * MAP_XY_FACTOR;
					v.z = getMapHeight(map, i, j);
					v.normal = up;
					v.tangent = east;
					v.binormal = north;
					v.color = 0xFFFFFFFFu;
					v.u = (uOffset + 0.5f + (v.x - loc.X) / (2 * radius)) / (SCORCH_PER_ROW + 1) * 30000.0f;
					v.v = (vOffset + 0.5f + (v.y - loc.Y) / (2 * radius)) / (SCORCH_PER_ROW + 1) * 30000.0f;
					m_sageVertices.push_back(v);
				}
			for (Int j = 0; j < countY - 1; j++)
				for (Int i = 0; i < countX - 1; i++)
				{
					const unsigned short a = (unsigned short)(start + j * countX + i), b = (unsigned short)(a + 1);
					const unsigned short c = (unsigned short)(a + countX), d = (unsigned short)(c + 1);
					const unsigned short tri[6] = {a, d, c, a, b, d};
					m_sageIndices.insert(m_sageIndices.end(), tri, tri + 6);
				}
		}
	}
	if (m_sageIndices.empty())
		return;
	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	RA3Render::EffectDraw fx;
	if (!fx.begin("Terrain", "Scorch", view, true))
		return;
	fx.texture("Terrain.BaseTexture", RA3Render::assetTexture(texture));
	fx.texture("Terrain.NormalTexture", RA3Render::solidTexture(0x008080FFu));
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(SageVertex, x)},
		{"NORMAL0", VK8_ATTR_UBYTE4N, offsetof(SageVertex, normal)},
		{"COLOR0", VK8_ATTR_UBYTE4N, offsetof(SageVertex, color)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(SageVertex, u)},
		{"TANGENT0", VK8_ATTR_UBYTE4N, offsetof(SageVertex, tangent)},
		{"BINORMAL0", VK8_ATTR_UBYTE4N, offsetof(SageVertex, binormal)},
	};
	fx.drawClient(ATTRIBUTES, 6, sizeof(SageVertex), m_sageVertices.data(), (unsigned)m_sageVertices.size(),
	              m_sageIndices.data(), (unsigned)m_sageIndices.size(), sizeof(unsigned short));
}
