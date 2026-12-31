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

// FILE: RA3RoadBuffer.cpp
// Desc: Red Alert 3's roads (RA3RoadBuffer.h)

#include "W3DDevice/GameClient/W3DRoadBuffer.h"
#include "W3DDevice/GameClient/RA3RoadBuffer.h"
#include <WW3D2/assetmgr.h>
#include <WW3D2/texture.h>
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "Common/SageAssetManager.h"
#include "Common/RandomValue.h"
#include "Common/FileSystem.h" // for LOAD_TEST_ASSETS
#include "GameClient/TerrainRoads.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "gfxprogram.h"
#include <cstddef>
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "WW3D2/camera.h"
#include "WW3D2/gfxwrapper.h"
#include "WW3D2/gfxrenderer.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"

//=============================================================================
W3DRoadBuffer *W3DRoadBuffer::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3RoadBuffer;
	return NEW W3DRoadBuffer;
}

//=============================================================================
RA3RoadBuffer::~RA3RoadBuffer()
{
	for (RA3Road &road : m_ra3Roads)
		freeBuffers(road);
}

//=============================================================================
void RA3RoadBuffer::freeBuffers(RA3Road &road)
{
	RA3Render::destroyBuffer(road.vertexBuffer);
	RA3Render::destroyBuffer(road.indexBuffer);
	road.vertexBuffer = road.indexBuffer = 0;
}

/// CustomSageEngine: a vertex of a Red Alert 3 road (Terrain.fx, technique Road)
struct RA3RoadVertex
{
	float x, y, z;
	float nx, ny, nz;
	unsigned diffuse;
	float u, v;
};

//=============================================================================
/** CustomSageEngine: the filled vertices and indices to the GPU, with the terrain's normal at each vertex.
	The vertex colours (the engine's lighting) become white: Red Alert 3's road shader lights the
	road itself; their alpha stays. */
//=============================================================================
void RA3RoadBuffer::uploadRA3(RA3Road &road, const VertexFormatXYZDUV1 *vb, Int numVertices, const GfxIndex *ib, Int numIndices)
{
	freeBuffers(road);
	m_roadTypes[road.slot].setNumVertices(numVertices);
	m_roadTypes[road.slot].setNumIndices(numIndices);
	if (numVertices <= 0 || numIndices <= 0)
		return;
	std::vector<RA3RoadVertex> vertices((size_t)numVertices);
	for (Int i = 0; i < numVertices; i++)
	{
		RA3RoadVertex &v = vertices[i];
		v.x = vb[i].x;
		v.y = vb[i].y;
		v.z = vb[i].z;
		Coord3D n = {0, 0, 1};
		if (TheTerrainRenderObject)
			TheTerrainRenderObject->getHeightMapHeight(v.x, v.y, &n);
		v.nx = n.x;
		v.ny = n.y;
		v.nz = n.z;
		v.diffuse = vb[i].diffuse | 0x00ffffff;
		v.u = vb[i].u1;
		v.v = vb[i].v1;
	}
	road.vertexBuffer = RA3Render::createBuffer(vertices.data(), vertices.size() * sizeof(RA3RoadVertex));
	road.indexBuffer = RA3Render::createBuffer(ib, (size_t)numIndices * sizeof(GfxIndex));
}

//=============================================================================
Bool RA3RoadBuffer::findMapRoad(const AsciiString &name, Real *width, Real *widthInTexture, Int *id) const
{
	const RA3Road *road = findRA3Road(name);
	if (road == nullptr)
		return FALSE;
	*width = road->width;
	*widthInTexture = road->widthInTexture;
	*id = road->id;
	return TRUE;
}

//=============================================================================
// CustomSageEngine: Red Alert 3 roads
//=============================================================================
/** The road types of the map: the distinct names of its road objects, each a Road asset
	(Texture, NormalTexture, RoadWidth, RoadWidthInTexture, Priority), in the road type slots
	(the engine's own road types, from INI, are not used in Red Alert 3 mode). The geometry
	(segments, curves, joins) is the engine's; drawMapRoads draws it with Terrain.fx. */
//=============================================================================
void RA3RoadBuffer::setupMapRoads()
{
	for (RA3Road &road : m_ra3Roads)
		freeBuffers(road);
	m_ra3Roads.clear();
	if (!m_roadTypes || !TheSageAssetManager)
		return;
	Int firstSlot = 0;
	for (TerrainRoadType *road = TheTerrainRoads->firstRoad(); road; road = TheTerrainRoads->nextRoad(road))
		firstSlot++;
	// CSE_RA3_ROADS=1: each road's ends (name, flags, where) in the log
	static const bool logEnds = getenv("CSE_RA3_ROADS") && getenv("CSE_RA3_ROADS")[0] == '1';
	for (MapObject *o = MapObject::getFirstMapObject(); o; o = o->getNext())
	{
		if (logEnds && (o->getFlag(FLAG_ROAD_POINT1) || o->getFlag(FLAG_ROAD_POINT2)))
			fprintf(stderr, "[ra3roads] end %s flags %08X at %.0f %.0f\n", o->getName().str(), (unsigned)o->getFlags(),
			        o->getLocation()->x, o->getLocation()->y);
		if (!o->getFlag(FLAG_ROAD_POINT1) || TheTerrainRoads->findRoad(o->getName()) || findRA3Road(o->getName()))
			continue;
		if (firstSlot + (Int)m_ra3Roads.size() >= m_maxRoadTypes)
			break;
		// Road: BaseAssetType (4 bytes), Texture, NormalTexture (references), RoadWidth,
		// RoadWidthInTexture, Priority
		const Sage::Asset *a = SageAssetManager::findAny("Road", o->getName().str(),
			SageAssetManager::mapManager() == TheRauAssetManager && TheRauAssetManager != nullptr);
		if (!a || !a->data || a->size < 24)
		{
			DEBUG_LOG(("Red Alert 3 road %s: no Road asset", o->getName().str()));
			fprintf(stderr, "[ra3roads] road %s: no Road asset\n", o->getName().str());
			continue;
		}
		RA3Road r;
		r.name = o->getName();
		memcpy(&r.width, a->data + 12, 4);
		memcpy(&r.widthInTexture, a->data + 16, 4);
		r.slot = firstSlot + (Int)m_ra3Roads.size();
		r.id = 100000 + r.slot;     // (apart from the ids of INI road types)
		const Sage::Asset *texture = a->reference(4), *normal = a->reference(8);
		r.texture = texture;
		r.normalTexture = normal;
		r.vertexBuffer = r.indexBuffer = 0;
		m_roadTypes[r.slot].setUniqueID(r.id);
		m_roadTypes[r.slot].setNumVertices(0);
		m_roadTypes[r.slot].setNumIndices(0);
		m_ra3Roads.push_back(r);
		fprintf(stderr, "[ra3roads] road %s: width %.1f (%.2f of the texture), texture %s, normal map %s, at %.0f %.0f\n", r.name.str(),
		        r.width, r.widthInTexture, texture ? texture->instanceName() : "-", normal ? normal->instanceName() : "-",
		        o->getLocation()->x, o->getLocation()->y);
	}
	fflush(stderr);
}

const RA3RoadBuffer::RA3Road *RA3RoadBuffer::findRA3Road(const AsciiString &name) const
{
	for (const RA3Road &r : m_ra3Roads)
		if (r.name == name)
			return &r;
	return nullptr;
}

/** The visible segments of the current road type, as loadRoadsInVertexAndIndexBuffers fills them,
	into GPU buffers for the Red Alert 3 shader. */
void RA3RoadBuffer::loadRA3RoadsInBuffers(RA3Road &road)
{
	if (!m_initialized)
		return;
	m_curNumRoadVertices = 0;
	m_curNumRoadIndices = 0;
	std::vector<VertexFormatXYZDUV1> vb((size_t)m_maxRoadVertex + 4);
	std::vector<GfxIndex> ib((size_t)m_maxRoadIndex + 4);
	for (TCorner corner = SEGMENT; corner < NUM_JOINS; corner = (TCorner)(corner+1))
		for (Int curRoad = 0; curRoad < m_numRoads; curRoad++)
			if (m_roads[curRoad].m_type == corner)
				loadRoadSegment(ib.data(), vb.data(), &m_roads[curRoad]);
	uploadRA3(road, vb.data(), m_curNumRoadVertices, ib.data(), m_curNumRoadIndices);
}

/** Terrain.fx, technique Road (blended over the terrain, lit with the map's terrain lights, the
	road's normal map); in the engine's stacking order. */
Bool RA3RoadBuffer::drawMapRoads(CameraClass *camera, Bool loadBuffers)
{
	if (m_ra3Roads.empty())
		return FALSE;
	Int maxStacking = 0;
	for (Int i = 0; i < m_maxRoadTypes; i++)
		if (m_roadTypes[i].getStacking() > maxStacking)
			maxStacking = m_roadTypes[i].getStacking();
	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(RA3RoadVertex, x)},
		{"NORMAL0", VK8_ATTR_FLOAT3, offsetof(RA3RoadVertex, nx)},
		{"COLOR0", VK8_ATTR_UBYTE4N, offsetof(RA3RoadVertex, diffuse)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(RA3RoadVertex, u)},
	};
	for (Int stacking = 0; stacking <= maxStacking; stacking++)
		for (RA3Road &road : m_ra3Roads)
		{
			const Int i = road.slot;
			RoadType &type = m_roadTypes[i];
			if (type.getStacking() != stacking)
				continue;
			m_curUniqueID = type.getUniqueID();
			m_curRoadType = i;
			if (loadBuffers)
				loadRA3RoadsInBuffers(road);
			if (type.getNumIndices() == 0 || !road.vertexBuffer || !road.indexBuffer)
				continue;
			RA3Render::EffectDraw fx;
			if (!fx.begin("Terrain", "Road", view, true))
				return TRUE;
			fx.texture("Terrain.BaseTexture", RA3Render::assetTexture(road.texture));
			// (no normal map: flat, no gloss)
			fx.texture("Terrain.NormalTexture", road.normalTexture ? RA3Render::assetTexture(road.normalTexture)
			                                                                : RA3Render::solidTexture(0x008080FFu));
			fx.depthBias(1);
			fx.draw(ATTRIBUTES, 4, sizeof(RA3RoadVertex), road.vertexBuffer, type.getNumVertices(),
			        road.indexBuffer, type.getNumIndices(), sizeof(GfxIndex));
		}
	return TRUE;
}
