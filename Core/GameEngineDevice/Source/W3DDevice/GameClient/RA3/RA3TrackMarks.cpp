// RA3TrackMarks.cpp -- the marks that wheels and tracks leave on the ground (RA3TrackMarks.h)

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3TrackMarks.h"

#include "Common/SageGame.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

#include "gfxprogram.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <map>
#include <vector>

namespace RA3TrackMarks
{

namespace
{

const float SPACING = 10.0f;			// (5DF240's caller, E2)
const float OVER_GROUND = 0.3f;		// ours: the original lays them 2 higher and has its own depth bias
const size_t MOST_EDGES = 100;		// GameLOD.xml's highest level: MaxTankTrackEdges, ..OpaqueEdges, ..FadeDelay
const size_t FULL_EDGES = 25;
const float LASTS = 30.0f;

struct Edge
{
	float left[3];
	float right[3];
	float v;				///< the texture goes to and fro along the strip
	float laid;
	bool seen;
};

struct Strip
{
	unsigned long long texture = 0;
	std::deque<Edge> edges;
	float from[3] = {0, 0, 0};		///< where the last edge was laid
	unsigned laid = 0;
	bool placed = false;
	bool broken = true;
	bool owned = true;
};

struct Vertex
{
	float position[3];
	float uv[2];
	float color[4];
};

std::map<Id, Strip> s_strips;
Id s_lastId = 0;

float seconds()
{
	const float rate = RA3Render::effectTimeRate();
	return rate > 0 ? RA3Render::effectTime() / rate : RA3Render::effectTime();
}

/// an edge across the way (dx, dy, dz) at a place, along the ground there
void lay(Edge &e, const float at[3], const Coord3D &up, float dx, float dy, float dz, float width)
{
	const float length = sqrtf(dx * dx + dy * dy + dz * dz);
	if (length < 0.01f)
		return;
	const float half = width * 0.5f / length;
	const float side[3] = {(dy * up.z - dz * up.y) * half, (dz * up.x - dx * up.z) * half, (dx * up.y - dy * up.x) * half};
	for (int k = 0; k < 3; ++k)
	{
		e.left[k] = at[k] - side[k];
		e.right[k] = at[k] + side[k];
	}
}

/// how much of an edge is seen, i of n: by its time and by its place
float strength(const Edge &e, size_t i, size_t n, float now)
{
	const size_t newer = n - 1 - i;
	if (!e.seen || newer == 0)
		return 0.0f;
	const float byAge = 1.0f - (now - e.laid) / LASTS;
	const float byPlace = newer <= FULL_EDGES ? 1.0f : 1.0f - (float)(newer - FULL_EDGES) / (float)(MOST_EDGES - FULL_EDGES);
	return std::max(0.0f, byAge) * std::max(0.0f, byPlace);
}

bool inView(const RA3Render::View &view, const Strip &s)
{
	for (size_t i = 0; i < s.edges.size(); i += 2)
	{
		const float p[4] = {s.edges[i].left[0], s.edges[i].left[1], s.edges[i].left[2], 1};
		float clip[4] = {0, 0, 0, 0};
		for (int j = 0; j < 4; ++j)
			for (int k = 0; k < 4; ++k)
				clip[j] += p[k] * view.viewProj.m[k][j];
		if (clip[3] > 0 && fabsf(clip[0]) < clip[3] * 1.3f && fabsf(clip[1]) < clip[3] * 1.3f)
			return true;
	}
	return false;
}

} // namespace

bool on()
{
	static const char *const old = getenv("GGC_RA3_TRACK_MARKS_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

Id create(unsigned long long texture)
{
	if (texture == 0 || s_strips.size() >= (size_t)std::max(0, RA3VisualSettings6::w3dDeviceSettings().maxTerrainTracks))
		return 0;
	Strip s;
	s.texture = texture;
	s_strips[++s_lastId] = s;
	return s_lastId;
}

void move(Id id, float x, float y, float width, bool leavesMark)
{
	const auto found = s_strips.find(id);
	if (found == s_strips.end() || TheTerrainLogic == nullptr)
		return;
	Strip &s = found->second;
	Coord3D up;
	up.set(0, 0, 1);
	const float at[3] = {x, y, TheTerrainLogic->getGroundHeight(x, y, &up) + OVER_GROUND};
	if (!leavesMark)
		s.broken = true;
	if (!s.placed)
	{
		std::copy(at, at + 3, s.from);
		s.placed = s.broken = true;
		return;
	}
	const float dx = at[0] - s.from[0], dy = at[1] - s.from[1], dz = at[2] - s.from[2];
	if (dx * dx + dy * dy + dz * dz < SPACING * SPACING)
	{
		if (!s.edges.empty())
			lay(s.edges.back(), at, up, dx, dy, dz, width);
		return;
	}
	if (s.edges.size() >= MOST_EDGES)
		s.edges.pop_front();
	Edge e;
	lay(e, at, up, dx, dy, dz, width);
	e.v = (s.laid++ & 1) ? 0.0f : 1.0f;
	e.laid = seconds();
	e.seen = !s.broken && s.edges.size() > 1;
	s.edges.push_back(e);
	s.broken = !leavesMark;
	std::copy(at, at + 3, s.from);
}

void release(Id id)
{
	const auto found = s_strips.find(id);
	if (found != s_strips.end())
		found->second.owned = false;
}

void draw(const RA3Render::View &view)
{
	if (s_strips.empty() || !on())
		return;
	const float now = seconds();
	const RA3Render::Lights &light = W3DWorldExtension::get().usesObjectLightsForTrackMarks()
		? RA3Render::environment().objects
		: RA3Render::environment().terrain;
	float color[3];
	for (int k = 0; k < 3; ++k)
		color[k] = std::min(1.0f, light.count ? light.ambient[k] + light.color[0][k] * 0.5f : 1.0f);
	static std::vector<Vertex> vertices;
	static std::vector<uint16_t> indices;
	for (auto it = s_strips.begin(); it != s_strips.end(); )
	{
		Strip &s = it->second;
		while (!s.edges.empty() && now - s.edges.front().laid >= LASTS)
			s.edges.pop_front();
		if (s.edges.empty() && !s.owned)
		{
			it = s_strips.erase(it);
			continue;
		}
		++it;
		if (s.edges.size() < 2 || !inView(view, s))
			continue;
		vertices.clear();
		indices.clear();
		for (size_t i = 0; i < s.edges.size(); ++i)
		{
			const Edge &e = s.edges[i];
			const float a = strength(e, i, s.edges.size(), now);
			vertices.push_back(Vertex{{e.left[0], e.left[1], e.left[2]}, {0.0f, e.v}, {color[0], color[1], color[2], a}});
			vertices.push_back(Vertex{{e.right[0], e.right[1], e.right[2]}, {1.0f, e.v}, {color[0], color[1], color[2], a}});
			if (i == 0 || (a <= 0.0f && vertices[vertices.size() - 4].color[3] <= 0.0f))
				continue;
			const uint16_t b = (uint16_t)(2 * i);
			const uint16_t quad[6] = {(uint16_t)(b - 2), (uint16_t)(b - 1), (uint16_t)(b + 1), (uint16_t)(b - 2), (uint16_t)(b + 1), b};
			indices.insert(indices.end(), quad, quad + 6);
		}
		if (indices.empty())
			continue;
		RA3Render::EffectDraw fx;
		if (!fx.begin("Decal", "Alpha", view))
			return;
		fx.setMatrix("World", RA3Render::Mat::identity(), 3);
		fx.setMatrix("WorldViewProjection", view.viewProj, 4);
		fx.texture("BaseSampler", s.texture);
		static const RA3Render::Attribute ATTRIBUTES[] = {
			{"POSITION0", VK8_ATTR_FLOAT3, offsetof(Vertex, position)},
			{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(Vertex, uv)},
			{"COLOR0", VK8_ATTR_FLOAT4, offsetof(Vertex, color)},
		};
		fx.drawClient(ATTRIBUTES, 3, sizeof(Vertex), vertices.data(), (unsigned)vertices.size(), indices.data(), (unsigned)indices.size(), 2);
	}
}

void reset()
{
	s_strips.clear();
}

}
