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

// RA3ModelPreview.cpp -- see RA3ModelPreview.h.
//
// How a W3DMesh is drawn:
//   1. its FXShader names an effect ("ObjectsAllied.fx"); the converted effect is
//      looked up in RA3EffectData (technique "Default", else TechniqueIndex);
//   2. the effect's registers start from their default values; engine-bound
//      parameters (camera, world/bone transforms, team colour, time) are filled by
//      their SasBindAddress or semantic, material parameters by the mesh's
//      FXShader constants (by name; textures by the sampler's texture name);
//   3. the vertex and pixel shader of pass 0 are picked with the effect's index
//      tables from the current parameter values (NumJointsPerVertex, ...);
//   4. the mesh's vertex declaration ("p0:00:3f32 ...") is matched to the vertex
//      shader's inputs by semantic; inputs the mesh lacks get constants;
//   5. the pass's render states (cull, depth, blend, alpha test) are applied.
// Everything goes to the Vulkan backend inside d3d8.dll (VK8_ProgramApi).

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3ModelPreview.h"
#include "W3DDevice/GameClient/RA3/RA3EffectData.h"

#include "Common/Debug.h"
#include "Common/GlobalData.h"
#include "Common/SageAssetManager.h"
#include "Common/SageW3D.h"

#include "vk8_core.h"

#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace
{

const VK8_ProgramApi *g_api = nullptr;
bool g_failed = false;          // something is missing: stop trying
bool g_loaded = false;
bool g_gammaOut = true;

void say(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("%s", buf));
	fprintf(stderr, "[ra3view] %s\n", buf);
	fflush(stderr);
}

// --- small math (row vectors, v' = v * M, like D3D) ---------------------------------------
struct Mat
{
	float m[4][4];
	static Mat identity()
	{
		Mat r = {};
		for (int i = 0; i < 4; ++i)
			r.m[i][i] = 1;
		return r;
	}
	Mat operator*(const Mat &o) const
	{
		Mat r = {};
		for (int i = 0; i < 4; ++i)
			for (int j = 0; j < 4; ++j)
				for (int k = 0; k < 4; ++k)
					r.m[i][j] += m[i][k] * o.m[k][j];
		return r;
	}
};

Mat fromQuaternion(const float q[4], const float t[3])
{
	const float x = q[0], y = q[1], z = q[2], w = q[3];
	// rotation matrix for column vectors, transposed for row vectors
	const float c[3][3] = {
		{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
		{2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
		{2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)},
	};
	Mat r = Mat::identity();
	for (int i = 0; i < 3; ++i)
		for (int j = 0; j < 3; ++j)
			r.m[i][j] = c[j][i];
	for (int j = 0; j < 3; ++j)
		r.m[3][j] = t[j];
	return r;
}

void normalize(float v[3])
{
	const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	if (l > 0)
		for (int i = 0; i < 3; ++i)
			v[i] /= l;
}

void cross(const float a[3], const float b[3], float out[3])
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

float dot(const float a[3], const float b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Mat lookAtRH(const float eye[3], const float at[3], const float up[3])
{
	float z[3] = {eye[0] - at[0], eye[1] - at[1], eye[2] - at[2]};
	normalize(z);
	float x[3];
	cross(up, z, x);
	normalize(x);
	float y[3];
	cross(z, x, y);
	Mat r = Mat::identity();
	for (int i = 0; i < 3; ++i)
	{
		r.m[i][0] = x[i];
		r.m[i][1] = y[i];
		r.m[i][2] = z[i];
	}
	r.m[3][0] = -dot(x, eye);
	r.m[3][1] = -dot(y, eye);
	r.m[3][2] = -dot(z, eye);
	return r;
}

Mat perspectiveRH(float fovY, float aspect, float zn, float zf)
{
	const float ys = 1.0f / tanf(fovY / 2), xs = ys / aspect;
	Mat r = {};
	r.m[0][0] = xs;
	r.m[1][1] = ys;
	r.m[2][2] = zf / (zn - zf);
	r.m[2][3] = -1;
	r.m[3][2] = zn * zf / (zn - zf);
	return r;
}

// --- effects ---------------------------------------------------------------------------
const RA3FX::Effect *findEffect(const std::string &shaderName)
{
	std::string n = shaderName;
	if (n.size() > 3 && _stricmp(n.c_str() + n.size() - 3, ".fx") == 0)
		n.resize(n.size() - 3);
	for (unsigned i = 0; i < RA3FX::effectCount; ++i)
		if (_stricmp(RA3FX::effects[i]->name, n.c_str()) == 0)
			return RA3FX::effects[i];
	return nullptr;
}

const RA3FX::Param *findParam(const RA3FX::Effect &e, const char *name, const char *bind, const char *semantic)
{
	for (unsigned i = 0; i < e.paramCount; ++i)
	{
		const RA3FX::Param &p = e.params[i];
		if ((name && _stricmp(p.name, name) == 0) || (bind && p.bind && strcmp(p.bind, bind) == 0) ||
		    (semantic && p.semantic && _stricmp(p.semantic, semantic) == 0))
			return &p;
	}
	return nullptr;
}

const char *stateValue(const RA3FX::Pass &p, const char *key)
{
	for (unsigned i = 0; i < p.stateCount; ++i)
		if (p.states[i].key && _stricmp(p.states[i].key, key) == 0)
			return p.states[i].value;
	return nullptr;
}

// effect state values: names from the D3D9 effect framework, or numbers
int stateNumber(const char *v, int fallback)
{
	if (!v)
		return fallback;
	while (*v == ' ' || *v == '(')
		++v;
	static const struct { const char *name; int value; } NAMES[] = {
		{"true", 1}, {"false", 0},
		{"None", 1}, {"CW", 2}, {"CCW", 3},                                     // D3DCULL
		{"Never", 1}, {"Less", 2}, {"Equal", 3}, {"LessEqual", 4}, {"Greater", 5},
		{"NotEqual", 6}, {"GreaterEqual", 7}, {"Always", 8},                   // D3DCMP
		{"Zero", 1}, {"One", 2}, {"SrcColor", 3}, {"InvSrcColor", 4}, {"SrcAlpha", 5},
		{"InvSrcAlpha", 6}, {"DestAlpha", 7}, {"InvDestAlpha", 8}, {"DestColor", 9},
		{"InvDestColor", 10}, {"SrcAlphaSat", 11},                             // D3DBLEND
	};
	for (const auto &n : NAMES)
	{
		const size_t len = strlen(n.name);
		if (_strnicmp(v, n.name, len) == 0 && !isalnum((unsigned char)v[len]))
			return n.value;
	}
	if ((*v >= '0' && *v <= '9') || *v == '-')
		return (int)strtol(v, nullptr, 0);
	return fallback;
}

struct Registers
{
	const RA3FX::Effect *effect = nullptr;
	std::vector<float> r;
	void reset(const RA3FX::Effect &e)
	{
		effect = &e;
		r.assign(e.defaults, e.defaults + e.registers * 4);
	}
	float *at(unsigned reg)
	{
		return reg < effect->registers ? &r[reg * 4] : nullptr;
	}
	void set(const RA3FX::Param *p, const float *v, unsigned n)
	{
		if (!p)
			return;
		for (unsigned k = 0; k < n && k < p->regs * 4; ++k)
			if (float *d = at(p->reg + k / 4))
				d[k % 4] = v[k];
	}
	void setScalar(const RA3FX::Param *p, float v)
	{
		if (p)
			if (float *d = at(p->reg))
				d[0] = v;
	}
	/// a row-vector matrix with `rows` rows, stored the D3D9 (column_major) way: one register per column
	void setMatrix(const RA3FX::Param *p, const Mat &m, int cols)
	{
		if (!p)
			return;
		for (int c = 0; c < cols && c < (int)p->regs; ++c)
			if (float *d = at(p->reg + c))
				for (int row = 0; row < 4; ++row)
					d[row] = m.m[row][c];
	}
	float value(const char *name)
	{
		const RA3FX::Param *p = findParam(*effect, name, nullptr, nullptr);
		float *d = p ? at(p->reg) : nullptr;
		return d ? d[0] : 0;
	}
};

unsigned pick(const RA3FX::ShaderChoice &c, Registers &regs)
{
	if (!c.count)
		return ~0u;
	if (!c.index.varCount)
		return c.shaders[0];
	unsigned row = 0;
	for (unsigned i = 0; i < c.index.varCount; ++i)
	{
		int v = (int)regs.value(c.index.vars[i]);
		if (v < 0)
			v = 0;
		if (v >= (int)c.index.domains[i])
			v = (int)c.index.domains[i] - 1;
		row = row * c.index.domains[i] + (unsigned)v;
	}
	const unsigned k = row < c.index.tableSize ? c.index.table[row] : 0;
	return c.shaders[k < c.count ? k : 0];
}

// --- GPU objects -------------------------------------------------------------------------
std::map<const Sage::Asset *, VK8_Texture> g_textures;
std::map<std::string, VK8_Program> g_programs;

VK8_Texture texture(const Sage::Asset *a)
{
	if (!a)
		return 0;
	auto it = g_textures.find(a);
	if (it != g_textures.end())
		return it->second;
	VK8_Texture tex = 0;
	const uint8_t *dds;
	uint32_t size;
	if (Sage::textureDDS(*a, dds, size))
	{
		auto u32 = [&](uint32_t off) { uint32_t v; memcpy(&v, dds + off, 4); return v; };
		const unsigned height = u32(12), width = u32(16);
		unsigned levels = u32(28);
		if (levels == 0)
			levels = 1;
		const uint32_t pfFlags = u32(80), fourcc = u32(84), bits = u32(88), caps2 = u32(112);
		unsigned format = 0, block = 0;
		if (pfFlags & 4)
		{
			if (fourcc == 0x31545844) { format = VK8_TEXFMT_BC1; block = 8; }        // DXT1
			else if (fourcc == 0x33545844 || fourcc == 0x32545844) { format = VK8_TEXFMT_BC2; block = 16; }
			else if (fourcc == 0x35545844 || fourcc == 0x34545844) { format = VK8_TEXFMT_BC3; block = 16; }
		}
		else if (bits == 32)
			format = VK8_TEXFMT_BGRA8;
		if (block && !g_api->SupportsBC())
			format = 0;
		if (caps2 & 0x200)
			format = 0;     // cube maps: not supported yet
		if (format)
			tex = g_api->CreateTexture(width, height, levels, format);
		size_t off = 128;
		const bool noAlpha = format == VK8_TEXFMT_BGRA8 && !(pfFlags & 1);
		for (unsigned l = 0; tex && l < levels; ++l)
		{
			const unsigned w = width >> l ? width >> l : 1, h = height >> l ? height >> l : 1;
			const size_t bytes = block ? (size_t)((w + 3) / 4) * ((h + 3) / 4) * block : (size_t)w * h * 4;
			if (off + bytes > size)
				break;
			if (noAlpha)
			{
				std::vector<uint8_t> px(dds + off, dds + off + bytes);
				for (size_t k = 3; k < px.size(); k += 4)
					px[k] = 255;
				g_api->UploadTexture(tex, l, px.data(), bytes);
			}
			else
				g_api->UploadTexture(tex, l, dds + off, bytes);
			off += bytes;
		}
	}
	if (!tex)
		say("texture %s: not loaded (format not supported)", a->name);
	g_textures[a] = tex;
	return tex;
}

VK8_Program program(const RA3FX::Effect &e, unsigned vs, unsigned ps)
{
	char key[256];
	snprintf(key, sizeof(key), "%s/%u/%u", e.name, vs, ps);
	auto it = g_programs.find(key);
	if (it != g_programs.end())
		return it->second;
	unsigned kinds[VK8_MAX_PROGRAM_SAMPLERS] = {};
	for (unsigned i = 0; i < e.samplerCount && i < VK8_MAX_PROGRAM_SAMPLERS; ++i)
		kinds[e.samplers[i].binding - 1] = e.samplers[i].kind;
	const RA3FX::Shader &v = e.shaders[vs], &p = e.shaders[ps];
	VK8_Program prog = g_api->CreateProgram(v.code, v.words * 4, p.code, p.words * 4, e.samplerCount, kinds);
	if (!prog)
		say("could not create the program %s (%s + %s): %s", key, v.id, p.id, g_api->LastError());
	g_programs[key] = prog;
	return prog;
}

// --- the model ---------------------------------------------------------------------------
struct Part
{
	Sage::W3DMeshData mesh;
	unsigned bone = 0;
	const RA3FX::Effect *effect = nullptr;
	const RA3FX::Technique *technique = nullptr;
	std::vector<uint16_t> indices;
};

std::vector<Part> g_parts;
std::vector<Mat> g_pivots;          // world transform of every pivot (rest pose)
float g_center[3] = {}, g_radius = 50;

bool load()
{
	const AsciiString &name = TheGlobalData->m_ra3View;
	const Sage::Asset *c = TheSageAssetManager ? TheSageAssetManager->find("W3DContainer", name.str()) : nullptr;
	if (!c)
	{
		say("W3DContainer:%s not found (is RA3 data loaded with -ra3game?)", name.str());
		return false;
	}
	Sage::W3DContainerData cont;
	std::string err;
	if (!Sage::readContainer(*c, cont, err))
	{
		say("%s", err.c_str());
		return false;
	}
	std::vector<Sage::W3DPivot> pivots;
	if (cont.hierarchy)
		Sage::readHierarchy(*cont.hierarchy, pivots, err);
	g_pivots.assign(pivots.size(), Mat::identity());
	for (size_t i = 0; i < pivots.size(); ++i)
	{
		const Mat local = fromQuaternion(pivots[i].rotation, pivots[i].translation);
		const int parent = pivots[i].parent;
		g_pivots[i] = (parent >= 0 && parent < (int)i) ? local * g_pivots[parent] : local;
	}

	float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
	for (const Sage::W3DSubObject &s : cont.subObjects)
	{
		if (!s.object || strncmp(s.object->name, "W3DMesh:", 8) != 0)
			continue;
		Part part;
		if (!Sage::readMesh(*s.object, part.mesh, err))
		{
			say("%s", err.c_str());
			continue;
		}
		if (part.mesh.hidden)
			continue;
		part.bone = s.bone;
		part.effect = findEffect(part.mesh.shaderName);
		if (!part.effect)
		{
			say("%s: effect %s is not converted, skipped", s.object->name, part.mesh.shaderName.c_str());
			continue;
		}
		for (unsigned t = 0; t < part.effect->techniqueCount && !part.technique; ++t)
			if (_stricmp(part.effect->techniques[t].name, "Default") == 0)
				part.technique = &part.effect->techniques[t];
		if (!part.technique && part.mesh.techniqueIndex < part.effect->techniqueCount)
			part.technique = &part.effect->techniques[part.mesh.techniqueIndex];
		if (!part.technique || !part.technique->passCount)
			continue;
		if (part.mesh.vertexCount > 65535)
			continue;   // 16-bit indices are enough for every RA3 mesh seen so far
		for (uint32_t v : part.mesh.indices)
			part.indices.push_back((uint16_t)v);
		// bounds in model space (skinned meshes are already in model space)
		const Mat &w = part.mesh.element('i') || part.bone >= g_pivots.size() ? Mat::identity() : g_pivots[part.bone];
		for (int k = 0; k < 8; ++k)
		{
			const float p[3] = {k & 1 ? part.mesh.boundsMax[0] : part.mesh.boundsMin[0],
			                    k & 2 ? part.mesh.boundsMax[1] : part.mesh.boundsMin[1],
			                    k & 4 ? part.mesh.boundsMax[2] : part.mesh.boundsMin[2]};
			for (int j = 0; j < 3; ++j)
			{
				const float q = p[0] * w.m[0][j] + p[1] * w.m[1][j] + p[2] * w.m[2][j] + w.m[3][j];
				lo[j] = q < lo[j] ? q : lo[j];
				hi[j] = q > hi[j] ? q : hi[j];
			}
		}
		say("part %s: %s/%s, %u vertices, %u triangles, bone %u%s", s.object->name, part.effect->name,
		    part.technique->name, part.mesh.vertexCount, (unsigned)part.indices.size() / 3, part.bone,
		    part.mesh.element('i') ? ", skinned" : "");
		g_parts.push_back(part);
	}
	if (g_parts.empty())
	{
		say("%s: nothing to draw", c->name);
		return false;
	}
	for (int j = 0; j < 3; ++j)
		g_center[j] = (lo[j] + hi[j]) / 2;
	g_radius = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2]));
	if (g_radius < 1)
		g_radius = 1;
	say("%s: %u parts, centre %.1f %.1f %.1f, radius %.1f", c->name, (unsigned)g_parts.size(), g_center[0], g_center[1],
	    g_center[2], g_radius);
	return true;
}

const char *semanticUsage(const char *sem, unsigned &index)
{
	static const struct { const char *name; const char *usage; } MAP[] = {
		{"POSITION", "p"}, {"NORMAL", "n"}, {"TANGENT", "g"}, {"BINORMAL", "b"}, {"COLOR", "c"},
		{"TEXCOORD", "t"}, {"BLENDINDICES", "i"}, {"BLENDWEIGHT", "w"},
	};
	for (const auto &m : MAP)
	{
		const size_t len = strlen(m.name);
		if (strncmp(sem, m.name, len) == 0 && isdigit((unsigned char)sem[len]))
		{
			index = (unsigned)atoi(sem + len);
			return m.usage;
		}
	}
	return nullptr;
}

void drawPart(const Part &part, const Mat &world, const Mat &viewProj, const float eye[3], const VK8_Viewport &vp, float time)
{
	const RA3FX::Effect &e = *part.effect;
	const RA3FX::Pass &pass = part.technique->passes[0];
	const bool skinned = part.mesh.element('i') != nullptr;

	Registers regs;
	regs.reset(e);
	regs.setMatrix(findParam(e, nullptr, "Sas.Camera.WorldToProjection", nullptr), viewProj, 4);
	regs.set(findParam(e, nullptr, "Sas.Camera.Position", nullptr), eye, 3);
	regs.setScalar(findParam(e, nullptr, "Sas.Skeleton.NumJointsPerVertex", nullptr), skinned ? 1.0f : 0.0f);
	regs.setScalar(findParam(e, nullptr, nullptr, "Time"), time);
	regs.setScalar(findParam(e, nullptr, "Sas.HasShadow", nullptr), 0);
	regs.setScalar(findParam(e, nullptr, "Sas.NumPointLights", nullptr), 0);

	// team colour
	unsigned rgb = 0x2060FF;
	if (TheGlobalData->m_ra3Color.isNotEmpty())
		rgb = (unsigned)strtoul(TheGlobalData->m_ra3Color.str(), nullptr, 16);
	const float team[3] = {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f};
	regs.set(findParam(e, nullptr, "WW3D.RecolorColor[0]", nullptr), team, 3);
	regs.setScalar(findParam(e, nullptr, "WW3D.HasRecolorColors", nullptr), 1);

	// transforms: non-skinned meshes hang off their pivot; skinned ones are in model
	// space and every bone of the rest pose is the model's own transform
	const Mat meshWorld = skinned || part.bone >= g_pivots.size() ? world : g_pivots[part.bone] * world;
	regs.setMatrix(findParam(e, nullptr, nullptr, "World"), meshWorld, 3);
	if (const RA3FX::Param *bones = findParam(e, nullptr, "Sas.Skeleton.MeshToJointToWorld[*]", nullptr))
	{
		// quaternion (x, y, z, w) + translation (x, y, z, visibility); the preview turns about Z
		const float yaw = atan2f(world.m[0][1], world.m[0][0]);
		const float q[4] = {0, 0, sinf(yaw / 2), cosf(yaw / 2)};
		const float t[4] = {world.m[3][0], world.m[3][1], world.m[3][2], 1};
		for (unsigned b = 0; b + 1 < bones->regs; b += 2)
		{
			if (float *d = regs.at(bones->reg + b))
				memcpy(d, q, 16);
			if (float *d = regs.at(bones->reg + b + 1))
				memcpy(d, t, 16);
		}
	}

	// material constants
	VK8_ProgramDraw d = {};
	for (const Sage::ShaderConstant &k : part.mesh.constants)
	{
		if (k.kind == Sage::ShaderConstant::TEXTURE)
		{
			for (unsigned s = 0; s < e.samplerCount; ++s)
				if (e.samplers[s].texture && _stricmp(e.samplers[s].texture, k.name.c_str()) == 0)
					d.samplers[e.samplers[s].binding - 1].texture = texture(k.texture);
			continue;
		}
		const RA3FX::Param *p = findParam(e, k.name.c_str(), nullptr, nullptr);
		if (k.kind == Sage::ShaderConstant::FLOAT)
			regs.set(p, k.values, k.count);
		else if (k.kind == Sage::ShaderConstant::INT)
			regs.setScalar(p, (float)k.intValue);
		else
			regs.setScalar(p, k.boolValue ? 1.0f : 0.0f);
	}
	for (unsigned s = 0; s < e.samplerCount; ++s)
	{
		VK8_ProgramSampler &ps = d.samplers[e.samplers[s].binding - 1];
		ps.addressU = e.samplers[s].addressU;
		ps.addressV = e.samplers[s].addressV;
		ps.addressW = e.samplers[s].addressW;
		ps.minFilter = e.samplers[s].minFilter;
		ps.magFilter = e.samplers[s].magFilter;
		ps.mipFilter = e.samplers[s].mipFilter;
		ps.maxAnisotropy = e.samplers[s].maxAnisotropy;
	}

	// render state
	VK8_RenderState &rs = d.state;
	const int cull = stateNumber(stateValue(pass, "CullMode"), 2);
	rs.cullMode = cull == 1 ? VK8_CULL_NONE : cull == 3 ? VK8_CULL_CCW : VK8_CULL_CW;
	rs.zEnable = stateNumber(stateValue(pass, "ZEnable"), 1);
	rs.zWriteEnable = stateNumber(stateValue(pass, "ZWriteEnable"), 1);
	rs.zFunc = stateNumber(stateValue(pass, "ZFunc"), 4);
	rs.srcBlend = stateNumber(stateValue(pass, "SrcBlend"), 2);
	rs.destBlend = stateNumber(stateValue(pass, "DestBlend"), 1);
	rs.blendOp = 1;
	rs.colorWriteMask = 15;
	const char *blend = stateValue(pass, "AlphaBlendEnable");
	if (blend && strstr(blend, "OpacityOverride"))
		rs.alphaBlendEnable = regs.value("OpacityOverride") < 0.99f;     // "( OpacityOverride < 0.99)"
	else
		rs.alphaBlendEnable = stateNumber(blend, 0);
	const char *alphaTest = stateValue(pass, "AlphaTestEnable");
	bool alphaTestOn = alphaTest && strstr(alphaTest, "AlphaTestEnable") ? regs.value("AlphaTestEnable") != 0
	                                                                      : stateNumber(alphaTest, 0) != 0;
	if (!alphaTest)
		alphaTestOn = regs.value("AlphaTestEnable") != 0;
	if (float *at = regs.at(e.alphaTestRegister))
	{
		at[0] = alphaTestOn ? 1.0f : 0.0f;
		at[1] = stateNumber(stateValue(pass, "AlphaRef"), 0x60) / 255.0f;
		at[2] = (float)stateNumber(stateValue(pass, "AlphaFunc"), 7);
		at[3] = g_gammaOut ? 1.0f : 0.0f;
	}

	// shaders
	const unsigned vs = pick(pass.vs, regs), ps = pick(pass.ps, regs);
	if (vs >= e.shaderCount || ps >= e.shaderCount)
		return;
	d.program = program(e, vs, ps);
	if (!d.program)
		return;

	// vertex layout
	const RA3FX::Shader &v = e.shaders[vs];
	for (unsigned i = 0; i < v.inputCount; ++i)
	{
		unsigned index = 0;
		const char *usage = semanticUsage(v.inputs[i].semantic, index);
		const Sage::VertexElement *el = usage ? part.mesh.element(usage[0], index) : nullptr;
		if (el && d.attributeCount < VK8_MAX_PROGRAM_ATTRIBUTES)
		{
			VK8_ProgramAttribute &a = d.attributes[d.attributeCount++];
			a.location = v.inputs[i].location;
			a.offset = el->offset;
			a.format = el->kind == Sage::VertexElement::F32 ? el->count
			         : el->kind == Sage::VertexElement::U8N ? VK8_ATTR_UBYTE4N : VK8_ATTR_UBYTE4;
		}
		else if (d.constantCount < VK8_MAX_PROGRAM_CONSTANTS)
		{
			VK8_ProgramConstant &c = d.constants[d.constantCount++];
			c.location = v.inputs[i].location;
			const float one = usage && usage[0] == 'c' ? 1.0f : 0.0f;
			c.value[0] = c.value[1] = c.value[2] = c.value[3] = one;
			if (usage && usage[0] == 'w')
				c.value[0] = 1;     // single bone weight
		}
	}
	d.topology = VK8_TOPOLOGY_TRIANGLE_LIST;
	d.stride = part.mesh.stride;
	d.vertices = part.mesh.vertices;
	d.vertexCount = part.mesh.vertexCount;
	d.indices = part.indices.data();
	d.indexCount = (unsigned)part.indices.size();
	d.indexSize = 2;
	d.registers = regs.r.data();
	d.registerCount = e.registers;
	d.viewport = vp;
	if (!g_api->DrawProgram(&d))
	{
		static int reported = 0;
		if (reported++ < 5)
			say("draw of %s failed: %s", part.mesh.asset->name, g_api->LastError());
	}
}

} // namespace

void RA3ModelPreview::render(unsigned screenWidth, unsigned screenHeight)
{
	if (g_failed || !TheGlobalData || TheGlobalData->m_ra3View.isEmpty())
		return;
	if (!g_api)
	{
		HMODULE dll = GetModuleHandleA("d3d8.dll");
		typedef const VK8_ProgramApi *(*GetApi)(void);
		GetApi get = dll ? (GetApi)GetProcAddress(dll, "D3D8Shim_ProgramApi") : nullptr;
		g_api = get ? get() : nullptr;
		if (!g_api || g_api->size != sizeof(VK8_ProgramApi))
		{
			say("the Vulkan backend in d3d8.dll offers no shader programs");
			g_api = nullptr;
			g_failed = true;
			return;
		}
		VK8_DisplayInfo di = {};
		if (g_api->GetDisplayInfo(&di))
			g_gammaOut = di.surfaceFormat != 50 && di.surfaceFormat != 43;   // VK_FORMAT_B8G8R8A8_SRGB / R8G8B8A8_SRGB
	}
	if (!g_api->IsReady())
		return;
	if (!g_loaded)
	{
		g_loaded = true;
		if (!load())
		{
			g_failed = true;
			return;
		}
	}

	// preview window: the lower right part of the screen
	VK8_Viewport vp = {};
	vp.width = screenWidth * 3 / 5;
	vp.height = screenHeight * 3 / 5;
	vp.x = screenWidth - vp.width - 8;
	vp.y = screenHeight - vp.height - 8;
	vp.minZ = 0;
	vp.maxZ = 1;
	VK8_Rect rect = {(int)vp.x, (int)vp.y, vp.width, vp.height};
	g_api->Clear(VK8_CLEAR_COLOR | VK8_CLEAR_DEPTH, 0xFF283038, 1.0f, 0, &rect, 1);

	const float time = GetTickCount() / 1000.0f;
	const float yaw = time * 0.5f;
	Mat world = Mat::identity();
	world.m[0][0] = cosf(yaw);
	world.m[0][1] = sinf(yaw);
	world.m[1][0] = -sinf(yaw);
	world.m[1][1] = cosf(yaw);
	// turn about the model's centre
	const float cx = g_center[0], cy = g_center[1];
	world.m[3][0] = cx - (cx * world.m[0][0] + cy * world.m[1][0]);
	world.m[3][1] = cy - (cx * world.m[0][1] + cy * world.m[1][1]);

	const float dist = g_radius * 2.0f;
	const float eye[3] = {g_center[0] + dist * 0.75f, g_center[1] - dist * 0.55f, g_center[2] + dist * 0.45f};
	const float up[3] = {0, 0, 1};
	const Mat view = lookAtRH(eye, g_center, up);
	const Mat proj = perspectiveRH(0.8f, (float)vp.width / (float)vp.height, g_radius * 0.05f, dist * 4);
	const Mat viewProj = view * proj;

	for (const Part &p : g_parts)
		drawPart(p, world, viewProj, eye, vp, time);
}

void RA3ModelPreview::shutdown()
{
	if (g_api)
	{
		for (auto &kv : g_textures)
			if (kv.second)
				g_api->DestroyTexture(kv.second);
		for (auto &kv : g_programs)
			if (kv.second)
				g_api->DestroyProgram(kv.second);
	}
	g_textures.clear();
	g_programs.clear();
	g_parts.clear();
	g_loaded = false;
}
