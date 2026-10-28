/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

W3DScorch::W3DScorch(bool deduplicateScorches)
  : m_vertexScorch(nullptr)
  , m_indexScorch(nullptr)
  , m_scorchTexture(nullptr)
  , m_curNumScorchVertices(0)
  , m_curNumScorchIndices(0)
  , m_needBufferRecompute(true)
  , m_deduplicateScorches(deduplicateScorches)
{}

W3DScorch::~W3DScorch() { freeBuffers(); }

void W3DScorch::allocateBuffers()
{
	freeBuffers();
	m_vertexScorch = NEW_REF(GfxVertexBufferClass, (GFX_FVF_XYZDUV1, MAX_SCORCH_VERTEX, GfxVertexBufferClass::USAGE_DEFAULT));
	m_indexScorch = NEW_REF(GfxIndexBufferClass, (MAX_SCORCH_INDEX));
	m_scorchTexture = NEW ScorchTextureClass;
	invalidateBuffers();
}

void W3DScorch::freeBuffers()
{
	REF_PTR_RELEASE(m_vertexScorch);
	REF_PTR_RELEASE(m_indexScorch);
	REF_PTR_RELEASE(m_scorchTexture);
}

void W3DScorch::clearAllScorches()
{
	m_scorches.clear();
	invalidateBuffers();
}

void W3DScorch::invalidateBuffers()
{
	m_needBufferRecompute = true;
	m_sageDirty = true;
	m_curNumScorchVertices = 0;
	m_curNumScorchIndices = 0;
}

void W3DScorch::invalidateTexture()
{
	if (m_scorchTexture)
	{
		m_scorchTexture->Invalidate();
	}
}

void W3DScorch::addScorch(Vector3 location, Real radius, Scorches type)
{
	TScorch scorch;
	scorch.location = location;
	scorch.radius = radius;
	if (type >= 0 && (Int)type < SCORCH_MARKS_IN_TEXTURE)
		scorch.scorchType = type;
	else
		scorch.scorchType = SCORCH_1;

	if (m_deduplicateScorches && isDuplicate(scorch))
	{
		return;
	}

	if ((Int)m_scorches.size() >= MAX_SCORCH_MARKS)
	{
		m_scorches.pop_front();
	}
	m_scorches.push_back(scorch);

	invalidateBuffers();
}

Bool W3DScorch::isDuplicate(const TScorch& scorch) const
{
	const Real limit = scorch.radius / 4;
	for (std::deque<TScorch>::const_iterator it = m_scorches.begin(); it != m_scorches.end(); ++it)
	{
		if (it->scorchType == scorch.scorchType &&
		    fabsf(scorch.location.X - it->location.X) < limit &&
		    fabsf(scorch.location.Y - it->location.Y) < limit &&
		    fabsf(scorch.radius - it->radius) < limit)
		{
			return true;
		}
	}
	return false;
}

void W3DScorch::drawScorches(WorldHeightMap& map, CameraClass* camera)
{
	// OpenCNC (1.1): a SAGE game's scorches are drawn with its own texture (drawSageScorches); the engine's EXScorch01.tga
	// is not there (the missing texture's magenta squares)
	if (TheGlobalData->m_ra3Only)
	{
		if (camera)
			drawSageScorches(map, camera);
		return;
	}
	updateScorches(map);
	if (m_curNumScorchIndices == 0)
	{
		return;
	}
	GfxWrapper::Set_Index_Buffer(m_indexScorch, 0);
	GfxWrapper::Set_Vertex_Buffer(m_vertexScorch);
	GfxWrapper::Set_Shader(ShaderClass::_PresetAlphaShader);

	GfxWrapper::Set_Texture(0, m_scorchTexture);
	GfxWrapper::Draw_Triangles(0, m_curNumScorchIndices / 3, 0, m_curNumScorchVertices);
}

static Real getMapHeight(WorldHeightMap& map, Int x, Int y)
{
	x += map.getBorderSizeInline();
	y += map.getBorderSizeInline();
	return map.getDataPtr()[x + y * map.getXExtent()] * MAP_HEIGHT_SCALE;
}

/** OpenCNC (1.1): the scorches of a SAGE game: the same marks (its Texture:EXScorch01 has the engine's layout, 3 by 3
	spaced by 1.5) laid on the terrain cells as the engine lays them, drawn with Red Alert 3's terrain effect, technique
	Scorch (blended, lit with the terrain lights; its vertices: normal, tangent and binormal packed as (n + 1) * 100, the
	texture coordinates times 30000). None when the game has no such texture. */
void W3DScorch::drawSageScorches(WorldHeightMap& map, CameraClass* camera)
{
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

void W3DScorch::updateScorches(WorldHeightMap& map)
{
	if (!m_needBufferRecompute || m_scorches.empty() || !m_indexScorch || !m_vertexScorch)
	{
		return;
	}

	m_needBufferRecompute = false;
	m_curNumScorchVertices = 0;
	m_curNumScorchIndices = 0;

	GfxIndexBufferClass::WriteLockClass lockIdxBuffer(m_indexScorch);
	GfxIndex* ib = lockIdxBuffer.Get_Index_Array();

	GfxVertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexScorch);
	VertexFormatXYZDUV1* vb = (VertexFormatXYZDUV1*)lockVtxBuffer.Get_Vertex_Array();

	Real shadeR = (TheGlobalData->m_terrainAmbient[0].red + TheGlobalData->m_terrainDiffuse[0].red) / 2.0f;
	Real shadeG = (TheGlobalData->m_terrainAmbient[0].green + TheGlobalData->m_terrainDiffuse[0].green) / 2.0f;
	Real shadeB = (TheGlobalData->m_terrainAmbient[0].blue + TheGlobalData->m_terrainDiffuse[0].blue) / 2.0f;
	UnsignedInt diffuse = GfxWrapper::Convert_Color_Clamp(Vector4(shadeR, shadeG, shadeB, 1.0f));

	// TheSuperHackers @info Scorches are written in reverse order to ensure that the last added scorches fit in the buffers.
	for (std::deque<TScorch>::reverse_iterator it = m_scorches.rbegin(); it != m_scorches.rend(); ++it)
	{
		if (writeScorchToBuffer(*it, map, diffuse,
		                        vb + m_curNumScorchVertices, ib + m_curNumScorchIndices) == SCORCH_BUFFER_FULL)
		{
			return;
		}
	}
}

W3DScorch::WriteScorchResult W3DScorch::writeScorchToBuffer(const TScorch& scorch, WorldHeightMap& map,
                                                          UnsignedInt diffuse, VertexFormatXYZDUV1* curVb,
                                                          GfxIndex* curIb)
{
	Real radius = scorch.radius;
	Vector3 loc = scorch.location;
	Int type = scorch.scorchType;
	Real amtToFloat = MAP_HEIGHT_SCALE / 10;

	Int minX = REAL_TO_INT_FLOOR((loc.X - radius) / MAP_XY_FACTOR);
	Int minY = REAL_TO_INT_FLOOR((loc.Y - radius) / MAP_XY_FACTOR);
	if (minX < -map.getBorderSizeInline())
		minX = -map.getBorderSizeInline();
	if (minY < -map.getBorderSizeInline())
		minY = -map.getBorderSizeInline();
	Int maxX = REAL_TO_INT_CEIL((loc.X + radius) / MAP_XY_FACTOR);
	Int maxY = REAL_TO_INT_CEIL((loc.Y + radius) / MAP_XY_FACTOR);
	maxX++;
	maxY++;
	if (maxX > map.getXExtent() - map.getBorderSizeInline())
	{
		maxX = map.getXExtent() - map.getBorderSizeInline();
	}
	if (maxY > map.getYExtent() - map.getBorderSizeInline())
	{
		maxY = map.getYExtent() - map.getBorderSizeInline();
	}

	const Int vertexCountX = maxX - minX;
	const Int vertexCountY = maxY - minY;
	if (vertexCountX <= 0 || vertexCountY <= 0)
	{
		return SCORCH_SKIPPED;
	}

	const Int requiredVertices = vertexCountX * vertexCountY;
	const Int requiredIndices = 6 * (vertexCountX - 1) * (vertexCountY - 1);
	if (m_curNumScorchVertices + requiredVertices > MAX_SCORCH_VERTEX ||
	    m_curNumScorchIndices + requiredIndices > MAX_SCORCH_INDEX)
	{
		return SCORCH_BUFFER_FULL;
	}

	Int startVertex = m_curNumScorchVertices;
	Int i, j;
	for (j = minY; j < maxY; j++)
	{
		for (i = minX; i < maxX; i++)
		{
			curVb->diffuse = diffuse;
			Real theZ = amtToFloat + getMapHeight(map, i, j);
			// The scorchmarks are spaced out by 1.5 in the texture.
			Real uOffset = (type % SCORCH_PER_ROW) * 1.5f;
			Real vOffset = (type / SCORCH_PER_ROW) * 1.5f;
			Real X = i * MAP_XY_FACTOR;
			Real Y = j * MAP_XY_FACTOR;
			curVb->u1 = (uOffset + 0.5f + (X - loc.X) / (2 * radius)) / (SCORCH_PER_ROW + 1);
			curVb->v1 = (vOffset + 0.5f + (Y - loc.Y) / (2 * radius)) / (SCORCH_PER_ROW + 1);
			curVb->x = X;
			curVb->y = Y;
			curVb->z = theZ;
			curVb++;
			m_curNumScorchVertices++;
		}
	}
	Int yOffset = maxX - minX;
	for (j = 0; j < maxY - minY - 1; j++)
	{
		for (i = 0; i < maxX - minX - 1; i++)
		{
			Int xNdx = i + minX + map.getBorderSizeInline();
			Int yNdx = j + minY + map.getBorderSizeInline();
			Bool flipForBlend = map.getFlipState(xNdx, yNdx);
#if 0
			UnsignedByte alpha[4];
			float UA[4], VA[4];
			map.getAlphaUVData(xNdx, yNdx, UA, VA, alpha, &flipForBlend);
#endif
			if (flipForBlend)
			{
				*curIb++ = startVertex + j * yOffset + i + 1;
				*curIb++ = startVertex + j * yOffset + i + yOffset;
				*curIb++ = startVertex + j * yOffset + i;
				*curIb++ = startVertex + j * yOffset + i + 1;
				*curIb++ = startVertex + j * yOffset + i + 1 + yOffset;
				*curIb++ = startVertex + j * yOffset + i + yOffset;
			}
			else
			{
				*curIb++ = startVertex + j * yOffset + i;
				*curIb++ = startVertex + j * yOffset + i + 1 + yOffset;
				*curIb++ = startVertex + j * yOffset + i + yOffset;
				*curIb++ = startVertex + j * yOffset + i;
				*curIb++ = startVertex + j * yOffset + i + 1;
				*curIb++ = startVertex + j * yOffset + i + 1 + yOffset;
			}
			m_curNumScorchIndices += 6;
		}
	}

	return SCORCH_WRITTEN;
}
