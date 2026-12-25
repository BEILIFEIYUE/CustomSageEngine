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

#pragma once

#include <cstddef>
#include <deque>
#include <vector>

#include "WWMath/vector3.h"
#include "Common/GameType.h"

struct VertexFormatXYZDUV1;
typedef unsigned int GfxIndex;	// WW3D2/gfxindexbuffer.h
class TextureClass;
class CameraClass;
class GfxIndexBufferClass;
class GfxVertexBufferClass;
class WorldHeightMap;

class W3DScorchInterface
{
public:
	virtual ~W3DScorchInterface() {}

	virtual void allocateBuffers() = 0;
	virtual void freeBuffers() = 0;
	virtual void clearAllScorches() = 0;
	virtual void invalidateBuffers() = 0;
	virtual void invalidateTexture() = 0;
	virtual void addScorch(Vector3 location, Real radius, Scorches type) = 0;
	/// camera: the view, for the SAGE games' scorches (OpenCNC 1.1); nullptr: the engine's way only
	virtual void drawScorches(WorldHeightMap& map, CameraClass* camera = nullptr) = 0;
};

class W3DScorch : public W3DScorchInterface
{
public:
	W3DScorch(bool deduplicateScorches);
	virtual ~W3DScorch() override;

	virtual void allocateBuffers() override;    ///< allocate static buffers for drawing scorch marks.
	virtual void freeBuffers() override;    ///< frees up scorch buffers.
	virtual void clearAllScorches() override;
	virtual void invalidateBuffers() override;
	virtual void invalidateTexture() override;
	virtual void addScorch(Vector3 location, Real radius, Scorches type) override;
	virtual void drawScorches(WorldHeightMap& map, CameraClass* camera = nullptr) override;    ///< Draws the scorch mark polygons in m_vertexScorch.

private:
	typedef struct
	{
		Vector3 location;
		Real radius;
		Int scorchType;
	} TScorch;

	enum
	{
		MAX_SCORCH_VERTEX = 32768,
		MAX_SCORCH_INDEX = 65535,
		MAX_SCORCH_MARKS = 500,
		SCORCH_MARKS_IN_TEXTURE = 9,
		SCORCH_PER_ROW = 3,
	};

	enum WriteScorchResult
	{
		SCORCH_WRITTEN,
		SCORCH_SKIPPED,
		SCORCH_BUFFER_FULL,
	};

	Bool isDuplicate(const TScorch& scorch) const;
	static Real getMapHeight(WorldHeightMap& map, Int x, Int y);	///< a point of the grid's
	void drawSageScorches(WorldHeightMap& map, CameraClass* camera);
	void updateScorches(WorldHeightMap& map);    ///< Update m_vertexScorch and m_indexScorch so all scorches will be drawn.
	WriteScorchResult writeScorchToBuffer(const TScorch& scorch, WorldHeightMap& map, UnsignedInt diffuse,
	                                      VertexFormatXYZDUV1* curVb, GfxIndex* curIb);

	GfxVertexBufferClass* m_vertexScorch;    ///< Scorch vertex buffer.
	GfxIndexBufferClass* m_indexScorch;    ///< indices defining a triangles for the scorch drawing.
	TextureClass* m_scorchTexture;    ///< Scorch mark texture
	Int m_curNumScorchVertices;    ///< number of vertices used in m_vertexScorch.
	Int m_curNumScorchIndices;    ///< number of indices used in m_indexScorch.
	std::deque<TScorch> m_scorches;
	Bool m_needBufferRecompute;
	Bool m_deduplicateScorches;
	// OpenCNC (1.1): the SAGE games' scorches (drawSageScorches), rebuilt when the scorches change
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

class W3DScorchDummy : public W3DScorchInterface
{
public:
	virtual void allocateBuffers() override {}
	virtual void freeBuffers() override {}
	virtual void clearAllScorches() override {}
	virtual void invalidateBuffers() override {}
	virtual void invalidateTexture() override {}
	virtual void addScorch(Vector3, Real, Scorches) override {}
	virtual void drawScorches(WorldHeightMap&, CameraClass*) override {}
};
