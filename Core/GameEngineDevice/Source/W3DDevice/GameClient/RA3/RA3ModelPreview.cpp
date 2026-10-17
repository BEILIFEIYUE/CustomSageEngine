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

// a rigid transform: rotation quaternion (x, y, z, w) then translation, plus visibility
struct Xform
{
	float q[4] = {0, 0, 0, 1};
	float t[3] = {0, 0, 0};
	float visibility = 1;
};

void qmul(const float a[4], const float b[4], float out[4])   // a * b: b first, then a
{
	const float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
	                    a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
	                    a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
	                    a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
	memcpy(out, r, sizeof(r));
}

void qrot(const float q[4], const float v[3], float out[3])     // q v q*
{
	const float x = q[0], y = q[1], z = q[2], w = q[3];
	const float ix = w * v[0] + y * v[2] - z * v[1], iy = w * v[1] + z * v[0] - x * v[2];
	const float iz = w * v[2] + x * v[1] - y * v[0], iw = -x * v[0] - y * v[1] - z * v[2];
	out[0] = ix * w - iw * x - iy * z + iz * y;
	out[1] = iy * w - iw * y - iz * x + ix * z;
	out[2] = iz * w - iw * z - ix * y + iy * x;
}

/// child expressed in parent's frame -> world
Xform compose(const Xform &parent, const Xform &child)
{
	Xform r;
	qmul(parent.q, child.q, r.q);
	qrot(parent.q, child.t, r.t);
	for (int i = 0; i < 3; ++i)
		r.t[i] += parent.t[i];
	r.visibility = child.visibility;
	return r;
}

Mat toMat(const Xform &x)
{
	return fromQuaternion(x.q, x.t);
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

// Render state expressions as the converter left them, e.g. "( BlendMode == 2 ? 2 : 6 )":
// numbers, effect parameter names, D3D state names, ?:, || && == != < > <= >= + - * /.
class StateExpr
{
public:
	StateExpr(const char *text, Registers &regs) : p(text), regs(regs) {}
	bool eval(float &out)
	{
		out = ternary();
		skip();
		return ok && *p == 0;
	}

private:
	const char *p;
	Registers &regs;
	bool ok = true;

	void skip()
	{
		while (*p == ' ' || *p == '\t')
			++p;
	}
	bool take(const char *op)
	{
		skip();
		const size_t n = strlen(op);
		if (strncmp(p, op, n) != 0)
			return false;
		// "<" must not swallow "<=", "=" never stands alone
		if (n == 1 && (op[0] == '<' || op[0] == '>' || op[0] == '!') && p[1] == '=')
			return false;
		p += n;
		return true;
	}
	float ternary()
	{
		float c = logicOr();
		if (take("?"))
		{
			float a = ternary();
			if (!take(":"))
				ok = false;
			float b = ternary();
			return c != 0 ? a : b;
		}
		return c;
	}
	float logicOr()
	{
		float v = logicAnd();
		while (take("||"))
		{
			float w = logicAnd();
			v = (v != 0 || w != 0) ? 1.0f : 0.0f;
		}
		return v;
	}
	float logicAnd()
	{
		float v = compare();
		while (take("&&"))
		{
			float w = compare();
			v = (v != 0 && w != 0) ? 1.0f : 0.0f;
		}
		return v;
	}
	float compare()
	{
		float v = sum();
		for (;;)
		{
			if (take("==")) v = v == sum() ? 1.0f : 0.0f;
			else if (take("!=")) v = v != sum() ? 1.0f : 0.0f;
			else if (take("<=")) v = v <= sum() ? 1.0f : 0.0f;
			else if (take(">=")) v = v >= sum() ? 1.0f : 0.0f;
			else if (take("<")) v = v < sum() ? 1.0f : 0.0f;
			else if (take(">")) v = v > sum() ? 1.0f : 0.0f;
			else return v;
		}
	}
	float sum()
	{
		float v = product();
		for (;;)
		{
			if (take("+")) v += product();
			else if (take("-")) v -= product();
			else return v;
		}
	}
	float product()
	{
		float v = unary();
		for (;;)
		{
			if (take("*")) v *= unary();
			else if (take("/")) { float d = unary(); v = d != 0 ? v / d : 0; }
			else return v;
		}
	}
	float unary()
	{
		if (take("-"))
			return -unary();
		if (take("!"))
			return unary() == 0 ? 1.0f : 0.0f;
		if (take("("))
		{
			float v = ternary();
			if (!take(")"))
				ok = false;
			return v;
		}
		skip();
		if (isdigit((unsigned char)*p) || *p == '.')
		{
			char *end;
			float v = (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) ? (float)strtol(p, &end, 16) : strtof(p, &end);
			p = end;
			while (*p == 'f' || *p == 'F')
				++p;
			return v;
		}
		if (isalpha((unsigned char)*p) || *p == '_')
		{
			char name[64];
			size_t n = 0;
			while ((isalnum((unsigned char)*p) || *p == '_') && n + 1 < sizeof(name))
				name[n++] = *p++;
			name[n] = 0;
			if (findParam(*regs.effect, name, nullptr, nullptr))
				return regs.value(name);
			const int v = stateNumber(name, -12345);
			if (v == -12345)
				ok = false;
			return (float)v;
		}
		ok = false;
		return 0;
	}
};

int evalState(const RA3FX::Pass &pass, const char *key, Registers &regs, int fallback)
{
	const char *text = stateValue(pass, key);
	if (!text)
		return fallback;
	float v;
	StateExpr e(text, regs);
	if (e.eval(v))
		return (int)v;
	return stateNumber(text, fallback);
}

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
	bool blended = false;           // drawn after the opaque parts, not part of the framing
};

std::vector<Part> g_parts;
std::vector<Sage::W3DPivot> g_hierarchy;           // base pose of every pivot
std::vector<Sage::W3DAnimationData> g_anims;       // animations made for this hierarchy
float g_center[3] = {}, g_radius = 50;

/// Pivot transforms in world space, as WW3D's HTreeClass::Anim_Update computes them:
/// pivot = parent * base translation * base rotation * animated translation * animated rotation.
/// Pivot 0 is the model's own transform. anim may be null (rest pose).
void pose(const Xform &model, const Sage::W3DAnimationData *anim, float frame, std::vector<Xform> &out)
{
	const size_t n = g_hierarchy.size();
	out.assign(n ? n : 1, Xform());
	out[0] = model;
	std::vector<float> at(n * 3, 0.0f), aq(n * 4, 0.0f), vis(n, 1.0f);
	for (size_t i = 0; i < n; ++i)
		aq[i * 4 + 3] = 1;
	if (anim && anim->frameCount)
	{
		const unsigned f0 = (unsigned)frame % anim->frameCount, f1 = (f0 + 1) % anim->frameCount;
		const float u = frame - floorf(frame);
		for (const Sage::W3DAnimChannel &c : anim->channels)
		{
			if (c.pivot >= n)
				continue;
			const float *a = &c.values[(size_t)f0 * c.vectorLen], *b = &c.values[(size_t)f1 * c.vectorLen];
			switch (c.type)
			{
			case Sage::W3DAnimChannel::X_TRANSLATION:
			case Sage::W3DAnimChannel::Y_TRANSLATION:
			case Sage::W3DAnimChannel::Z_TRANSLATION:
				at[c.pivot * 3 + c.type] = a[0] + (b[0] - a[0]) * u;
				break;
			case Sage::W3DAnimChannel::ORIENTATION:
			{
				const float sign = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -1.0f : 1.0f;
				float q[4], len = 0;
				for (int k = 0; k < 4; ++k)
				{
					q[k] = a[k] + (sign * b[k] - a[k]) * u;
					len += q[k] * q[k];
				}
				len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
				for (int k = 0; k < 4; ++k)
					aq[c.pivot * 4 + k] = q[k] * len;
				break;
			}
			case Sage::W3DAnimChannel::VISIBILITY:
				vis[c.pivot] = u < 0.5f ? a[0] : b[0];
				break;
			}
		}
	}
	for (size_t i = 1; i < n; ++i)
	{
		const Sage::W3DPivot &p = g_hierarchy[i];
		Xform local;
		qmul(p.rotation, &aq[i * 4], local.q);
		qrot(p.rotation, &at[i * 3], local.t);
		for (int k = 0; k < 3; ++k)
			local.t[k] += p.translation[k];
		local.visibility = vis[i];
		const int parent = p.parent >= 0 && p.parent < (int)i ? p.parent : 0;
		out[i] = compose(out[parent], local);   // visibility is per pivot, not inherited (as in WW3D)
	}
}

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
	g_hierarchy.clear();
	if (cont.hierarchy)
		Sage::readHierarchy(*cont.hierarchy, g_hierarchy, err);
	std::vector<Xform> rest;
	pose(Xform(), nullptr, 0, rest);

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
		// muzzle flashes are shown by the game only while firing
		std::string id = s.id;
		for (char &ch : id)
			ch = (char)toupper((unsigned char)ch);
		if (id.find("MUZZLE") != std::string::npos || (id.find("WEAPON") != std::string::npos && id.find("FX") != std::string::npos))
			continue;
		const Sage::ShaderConstant *blendMode = part.mesh.constant("BlendMode");
		part.blended = blendMode && blendMode->kind == Sage::ShaderConstant::INT && blendMode->intValue != 0;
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
		// bounds in model space (a mesh's bounds are in model space when it is skinned,
		// in its pivot's space otherwise)
		const Mat w = part.mesh.element('i') || part.bone >= rest.size() ? Mat::identity() : toMat(rest[part.bone]);
		for (int k = 0; k < 8 && !part.blended; ++k)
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

	// animations for this skeleton (-ra3anim picks one; otherwise all of them, in turn)
	g_anims.clear();
	if (cont.hierarchy)
	{
		const AsciiString &only = TheGlobalData->m_ra3Anim;
		for (const Sage::AssetStream *st : TheSageAssetManager->database().streams())
			for (size_t i = 0; i < st->getAssetCount(); ++i)
			{
				const Sage::Asset &a = st->getAsset(i);
				if (strncmp(a.name, "W3DAnimation:", 13) != 0 || a.size == 0 ||
				    TheSageAssetManager->find(a.typeId, a.instanceId) != &a)
					continue;
				if (only.isNotEmpty() && _stricmp(a.name + 13, only.str()) != 0)
					continue;
				Sage::W3DAnimationData an;
				if (!Sage::readAnimation(a, an, err))
				{
					say("%s", err.c_str());
					continue;
				}
				if (an.hierarchy != cont.hierarchy && only.isEmpty())
					continue;
				g_anims.push_back(an);
				say("animation %s: %u frames at %u/s, %u channels", a.name, an.frameCount, an.frameRate,
				    (unsigned)an.channels.size());
			}
	}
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

void drawPart(const Part &part, const std::vector<Xform> &pivots, const Mat &viewProj, const float eye[3], const VK8_Viewport &vp, float time)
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

	// transforms. Vertices are in the space of their pivot: a non-skinned mesh uses the
	// pivot it hangs off (World); a skinned mesh picks a pivot per vertex through its bone
	// palette, each one uploaded as quaternion + translation (w = visibility).
	const Xform &own = part.bone < pivots.size() ? pivots[part.bone] : pivots[0];
	if (!skinned && own.visibility < 0.5f)
		return;
	regs.setMatrix(findParam(e, nullptr, nullptr, "World"), toMat(own), 3);
	if (const RA3FX::Param *bones = findParam(e, nullptr, "Sas.Skeleton.MeshToJointToWorld[*]", nullptr))
	{
		for (unsigned b = 0; b + 1 < bones->regs && b / 2 < part.mesh.palette.size(); b += 2)
		{
			const unsigned pivot = part.mesh.palette[b / 2];
			const Xform &x = pivot < pivots.size() ? pivots[pivot] : pivots[0];
			const float t[4] = {x.t[0], x.t[1], x.t[2], x.visibility};
			if (float *d = regs.at(bones->reg + b))
				memcpy(d, x.q, 16);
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
	const int cull = evalState(pass, "CullMode", regs, 2);
	rs.cullMode = cull == 1 ? VK8_CULL_NONE : cull == 3 ? VK8_CULL_CCW : VK8_CULL_CW;
	rs.zEnable = evalState(pass, "ZEnable", regs, 1) != 0;
	rs.zWriteEnable = evalState(pass, "ZWriteEnable", regs, 1) != 0;
	rs.zFunc = evalState(pass, "ZFunc", regs, 4);
	rs.alphaBlendEnable = evalState(pass, "AlphaBlendEnable", regs, 0) != 0;
	rs.srcBlend = evalState(pass, "SrcBlend", regs, 2);
	rs.destBlend = evalState(pass, "DestBlend", regs, 1);
	rs.blendOp = 1;
	rs.colorWriteMask = (unsigned)evalState(pass, "ColorWriteEnable", regs, 15) & 15u;
	const bool alphaTestOn = evalState(pass, "AlphaTestEnable", regs, (int)regs.value("AlphaTestEnable")) != 0;
	if (float *at = regs.at(e.alphaTestRegister))
	{
		at[0] = alphaTestOn ? 1.0f : 0.0f;
		at[1] = evalState(pass, "AlphaRef", regs, 0x60) / 255.0f;
		at[2] = (float)evalState(pass, "AlphaFunc", regs, 7);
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

	static DWORD start = GetTickCount();
	const float time = (GetTickCount() - start) / 1000.0f;
	// the model turns slowly about its centre
	const float yaw = time * 0.3f;
	Xform model;
	model.q[2] = sinf(yaw / 2);
	model.q[3] = cosf(yaw / 2);
	const float centre[3] = {g_center[0], g_center[1], 0};
	float turned[3];
	qrot(model.q, centre, turned);
	for (int k = 0; k < 3; ++k)
		model.t[k] = centre[k] - turned[k];

	// animation: each one plays for at least 6 seconds (whole loops), then the next
	const Sage::W3DAnimationData *anim = nullptr;
	float frame = 0;
	if (!g_anims.empty())
	{
		static size_t current = 0;
		static float begin = 0;
		const Sage::W3DAnimationData *a = &g_anims[current];
		float length = a->frameCount / (float)(a->frameRate ? a->frameRate : 30);
		float loops = ceilf(6.0f / (length > 0.01f ? length : 0.01f));
		if (time - begin > length * loops && g_anims.size() > 1)
		{
			current = (current + 1) % g_anims.size();
			begin = time;
			a = &g_anims[current];
			say("playing %s", a->asset->name);
		}
		anim = a;
		frame = fmodf((time - begin) * (a->frameRate ? a->frameRate : 30), (float)a->frameCount);
	}
	std::vector<Xform> pivots;
	pose(model, anim, frame, pivots);

	const float dist = g_radius * 2.0f;
	const float eye[3] = {g_center[0] + dist * 0.75f, g_center[1] - dist * 0.55f, g_center[2] + dist * 0.45f};
	const float up[3] = {0, 0, 1};
	const Mat view = lookAtRH(eye, g_center, up);
	const Mat proj = perspectiveRH(0.8f, (float)vp.width / (float)vp.height, g_radius * 0.05f, dist * 4);
	const Mat viewProj = view * proj;

	for (int blended = 0; blended < 2; ++blended)   // opaque parts first
		for (const Part &p : g_parts)
			if (p.blended == (blended != 0))
				drawPart(p, pivots, viewProj, eye, vp, time);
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
	g_anims.clear();
	g_loaded = false;
}
