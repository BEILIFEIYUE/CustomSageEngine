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

// FILE: RA3RoadBuffer.h
// Desc: Red Alert 3's roads (Road assets), drawn with Terrain.fx's Road technique

#pragma once

#include <vector>
#include "W3DDevice/GameClient/W3DRoadBuffer.h"

namespace Sage { struct Asset; }

//-------------------------------------------------------------------------------------------------
class RA3RoadBuffer : public W3DRoadBuffer
{
public:
	virtual ~RA3RoadBuffer() override;

protected:
	virtual void setupMapRoads() override;
	virtual Bool findMapRoad(const AsciiString &name, Real *width, Real *widthInTexture, Int *id) const override;
	virtual Bool drawMapRoads(CameraClass *camera, Bool loadBuffers) override;

private:
	/// CustomSageEngine: the road types of a Red Alert 3 map (Road assets, by the road objects' names)
	struct RA3Road
	{
		AsciiString name;
		Real width;
		Real widthInTexture;
		Int id;
		Int slot;           ///< in m_roadTypes (after the INI road types)
		const Sage::Asset *texture;
		const Sage::Asset *normalTexture;
		unsigned long long vertexBuffer;	///< its vertices on the GPU, after each (re)fill
		unsigned long long indexBuffer;
	};
	std::vector<RA3Road> m_ra3Roads;
	const RA3Road *findRA3Road(const AsciiString &name) const;
	void loadRA3RoadsInBuffers(RA3Road &road);
	void uploadRA3(RA3Road &road, const VertexFormatXYZDUV1 *vb, Int numVertices, const GfxIndex *ib, Int numIndices);
	static void freeBuffers(RA3Road &road);
};
