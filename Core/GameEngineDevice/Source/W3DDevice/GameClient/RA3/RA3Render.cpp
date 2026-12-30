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

// RA3Render.cpp -- see RA3Render.h. Everything is drawn through the render
// device's shader program interface (gfx/gfxprogram.h).

#include <windows.h>

#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3EffectData.h"

#include "Common/SageTextCase.h"
#include "Common/Debug.h"
#include "Common/GameCommon.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageW3D.h"
#include "GameLogic/GameLogic.h"

#include "gfxprogram.h"
#include "gfx_support.h"
#include "WW3D2/texture.h"
#include "WW3D2/gltf/gltfrender.h"
#include <filesystem>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace RA3Render
{

// --- math ----------------------------------------------------------------------------------
Mat Mat::identity()
{
	Mat r = {};
	for (int i = 0; i < 4; ++i)
		r.m[i][i] = 1;
	return r;
}

Mat Mat::operator*(const Mat &o) const
{
	Mat r = {};
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			for (int k = 0; k < 4; ++k)
				r.m[i][j] += m[i][k] * o.m[k][j];
	return r;
}

/// (Gauss-Jordan)
Mat Mat::inverse() const
{
	float a[4][8];
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
		{
			a[i][j] = m[i][j];
			a[i][4 + j] = i == j ? 1.0f : 0.0f;
		}
	for (int c = 0; c < 4; ++c)
	{
		int pivot = c;
		for (int r = c + 1; r < 4; ++r)
			if (fabsf(a[r][c]) > fabsf(a[pivot][c]))
				pivot = r;
		if (fabsf(a[pivot][c]) < 1e-12f)
			return identity();
		if (pivot != c)
			for (int j = 0; j < 8; ++j)
				std::swap(a[c][j], a[pivot][j]);
		const float inv = 1.0f / a[c][c];
		for (int j = 0; j < 8; ++j)
			a[c][j] *= inv;
		for (int r = 0; r < 4; ++r)
			if (r != c)
			{
				const float f = a[r][c];
				for (int j = 0; j < 8; ++j)
					a[r][j] -= f * a[c][j];
			}
	}
	Mat out;
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			out.m[i][j] = a[i][4 + j];
	return out;
}

namespace
{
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
} // namespace

void qmul(const float a[4], const float b[4], float out[4])
{
	const float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
	                    a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
	                    a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
	                    a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
	memcpy(out, r, sizeof(r));
}

void qrot(const float q[4], const float v[3], float out[3])
{
	const float x = q[0], y = q[1], z = q[2], w = q[3];
	const float ix = w * v[0] + y * v[2] - z * v[1], iy = w * v[1] + z * v[0] - x * v[2];
	const float iz = w * v[2] + x * v[1] - y * v[0], iw = -x * v[0] - y * v[1] - z * v[2];
	out[0] = ix * w - iw * x - iy * z + iz * y;
	out[1] = iy * w - iw * y - iz * x + ix * z;
	out[2] = iz * w - iw * z - ix * y + iy * x;
}

void qaxis(float ax, float ay, float az, float angle, float out[4])
{
	const float s = sinf(angle / 2);
	out[0] = ax * s;
	out[1] = ay * s;
	out[2] = az * s;
	out[3] = cosf(angle / 2);
}

void quatFromRows(const float r[3][3], float out[4])
{
	// r[i] is the image of axis i (row vectors); the column-vector matrix is its transpose
	float m[3][3];
	for (int i = 0; i < 3; ++i)
		for (int j = 0; j < 3; ++j)
			m[i][j] = r[j][i];
	const float tr = m[0][0] + m[1][1] + m[2][2];
	float x, y, z, w;
	if (tr > 0)
	{
		const float s = sqrtf(tr + 1.0f) * 2;
		w = 0.25f * s;
		x = (m[2][1] - m[1][2]) / s;
		y = (m[0][2] - m[2][0]) / s;
		z = (m[1][0] - m[0][1]) / s;
	}
	else if (m[0][0] > m[1][1] && m[0][0] > m[2][2])
	{
		const float s = sqrtf(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2;
		w = (m[2][1] - m[1][2]) / s;
		x = 0.25f * s;
		y = (m[0][1] + m[1][0]) / s;
		z = (m[0][2] + m[2][0]) / s;
	}
	else if (m[1][1] > m[2][2])
	{
		const float s = sqrtf(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2;
		w = (m[0][2] - m[2][0]) / s;
		x = (m[0][1] + m[1][0]) / s;
		y = 0.25f * s;
		z = (m[1][2] + m[2][1]) / s;
	}
	else
	{
		const float s = sqrtf(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2;
		w = (m[1][0] - m[0][1]) / s;
		x = (m[0][2] + m[2][0]) / s;
		y = (m[1][2] + m[2][1]) / s;
		z = 0.25f * s;
	}
	const float len = sqrtf(x * x + y * y + z * z + w * w);
	out[0] = x / len;
	out[1] = y / len;
	out[2] = z / len;
	out[3] = w / len;
}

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

Mat orthoRH(float width, float height, float zn, float zf)
{
	Mat r = Mat::identity();
	r.m[0][0] = 2 / width;
	r.m[1][1] = 2 / height;
	r.m[2][2] = 1 / (zn - zf);
	r.m[3][2] = zn / (zn - zf);
	return r;
}

bool invert(const Mat &in, Mat &out)
{
	// Gauss-Jordan with partial pivoting
	double a[4][8];
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 8; ++j)
			a[i][j] = j < 4 ? in.m[i][j] : (j - 4 == i ? 1.0 : 0.0);
	for (int c = 0; c < 4; ++c)
	{
		int pivot = c;
		for (int r = c + 1; r < 4; ++r)
			if (fabs(a[r][c]) > fabs(a[pivot][c]))
				pivot = r;
		if (fabs(a[pivot][c]) < 1e-12)
			return false;
		for (int j = 0; j < 8; ++j)
		{
			const double t = a[c][j];
			a[c][j] = a[pivot][j];
			a[pivot][j] = t;
		}
		const double d = a[c][c];
		for (int j = 0; j < 8; ++j)
			a[c][j] /= d;
		for (int r = 0; r < 4; ++r)
			if (r != c && a[r][c] != 0)
			{
				const double f = a[r][c];
				for (int j = 0; j < 8; ++j)
					a[r][j] -= f * a[c][j];
			}
	}
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			out.m[i][j] = (float)a[i][j + 4];
	return true;
}

namespace
{

const GfxProgramApi *g_api = nullptr;
bool g_failed = false;          // the backend offers no programs: stop trying
bool g_gammaOut = true;
Environment g_environment;      // setEnvironment
VK8_Texture g_shroudTexture = 0; // setShroud
float g_shroud[4] = {1, 1, 0, 0};
Shadow g_shadow;                // setShadow
bool g_shadowOn = false;
std::set<VK8_Texture> g_depthTargets;   // render targets of floats (createRenderTarget, createFloatTarget)
unsigned g_outlineMark = 0;              // (R10.4) OUTLINE_MARKS: the stencil mark written (setOutlineMark)
bool g_intoDepthTarget = false;         // beginTarget with one of them: values stay as they are
std::set<VK8_Texture> g_linearTargets;  // render targets that keep linear colours (createLinearTarget)
bool g_intoLinearTarget = false;        // beginTarget with one of them: the effects' colours stay linear
bool g_intoTarget = false;              // beginTarget: drawing into a render target, not the scene
bool g_sceneFloat = false;              // (R11) the scene's image is of 16-bit floats (GfxSetHdrScene)
bool g_sceneLinear = false;             // (R11) setSceneLinear: the scene's draws give linear colours (this frame's world)

void say(const char *fmt, ...)
{
	char buf[4096];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("%s", buf));
	fprintf(stderr, "[ra3render] %s\n", buf);
	fflush(stderr);
}

// --- effects ---------------------------------------------------------------------------
/// (0.6) whether the data is another game's than Red Alert 3 (and Uprising): its own effects, its meshes' techniques,
/// the parameters its effects name differently
bool otherGame()
{
	return Sage::currentGame() != Sage::Game::RedAlert3 && Sage::currentGame() != Sage::Game::Uprising;
}

bool cc3TiberiumRenderOn()
{
	const char *v = getenv("GGC_CC3_TIBERIUM_RENDER_OLD");
	return Sage::tiberiumGame() && !(v != nullptr && v[0] == '1');
}

// CC3 1.9 IDA 0x00795067 + 0x00787516 + Decal.fx technique TiberiumRoot (TiberiumVS + TiberiumPS):
// Ground cracks (MaskSampler, Clamp, binding 2, alpha * 2) + polar-scrolling energy glow (GlowSampler, Wrap, binding 1).
static const uint32_t s_cc3TiberiumRootVS[366] = {
	0x07230203, 0x00010000, 0x000e0000, 0x00000038, 0x00000000, 0x00020011, 0x00000001, 0x0003000e,
	0x00000000, 0x00000001, 0x000b000f, 0x00000000, 0x00000001, 0x69616d5f, 0x0000006e, 0x00000002,
	0x00000003, 0x00000004, 0x00000005, 0x00000006, 0x00000007, 0x00030003, 0x00000005, 0x00000258,
	0x00060005, 0x00000008, 0x65707974, 0x65525f2e, 0x74736967, 0x00737265, 0x00040006, 0x00000008,
	0x00000000, 0x0000635f, 0x00050005, 0x00000009, 0x6765525f, 0x65747369, 0x00007372, 0x00070005,
	0x00000002, 0x762e6e69, 0x502e7261, 0x5449534f, 0x304e4f49, 0x00000000, 0x00070005, 0x00000003,
	0x762e6e69, 0x542e7261, 0x4f435845, 0x3044524f, 0x00000000, 0x00060005, 0x00000004, 0x762e6e69,
	0x432e7261, 0x524f4c4f, 0x00000030, 0x00060005, 0x00000006, 0x2e74756f, 0x2e726176, 0x4f4c4f43,
	0x00003052, 0x00070005, 0x00000007, 0x2e74756f, 0x2e726176, 0x43584554, 0x44524f4f, 0x00000030,
	0x00040005, 0x00000001, 0x69616d5f, 0x0000006e, 0x00040047, 0x00000005, 0x0000000b, 0x00000000,
	0x00040047, 0x00000002, 0x0000001e, 0x00000000, 0x00040047, 0x00000003, 0x0000001e, 0x0000000a,
	0x00040047, 0x00000004, 0x0000001e, 0x00000006, 0x00040047, 0x00000006, 0x0000001e, 0x00000010,
	0x00040047, 0x00000007, 0x0000001e, 0x00000000, 0x00040047, 0x00000009, 0x00000022, 0x00000000,
	0x00040047, 0x00000009, 0x00000021, 0x00000000, 0x00040047, 0x0000000a, 0x00000006, 0x00000010,
	0x00050048, 0x00000008, 0x00000000, 0x00000023, 0x00000000, 0x00030047, 0x00000008, 0x00000002,
	0x00040015, 0x0000000b, 0x00000020, 0x00000001, 0x0004002b, 0x0000000b, 0x0000000c, 0x00000000,
	0x00030016, 0x0000000d, 0x00000020, 0x00040017, 0x0000000e, 0x0000000d, 0x00000003, 0x00040015,
	0x0000000f, 0x00000020, 0x00000000, 0x00040017, 0x00000010, 0x0000000d, 0x00000002, 0x00040017,
	0x00000011, 0x0000000d, 0x00000004, 0x00040018, 0x00000012, 0x00000011, 0x00000004, 0x0004002b,
	0x0000000b, 0x00000013, 0x00000100, 0x0004002b, 0x0000000b, 0x00000014, 0x00000101, 0x0004002b,
	0x0000000b, 0x00000015, 0x00000102, 0x0004002b, 0x0000000b, 0x00000016, 0x00000103, 0x0004002b,
	0x0000000d, 0x00000017, 0x3f800000, 0x0004002b, 0x0000000f, 0x00000018, 0x00000109, 0x0004001c,
	0x0000000a, 0x00000011, 0x00000018, 0x0003001e, 0x00000008, 0x0000000a, 0x00040020, 0x00000019,
	0x00000002, 0x00000008, 0x00040020, 0x0000001a, 0x00000001, 0x0000000e, 0x00040020, 0x0000001b,
	0x00000001, 0x00000010, 0x00040020, 0x0000001c, 0x00000001, 0x00000011, 0x00040020, 0x0000001d,
	0x00000003, 0x00000011, 0x00040020, 0x0000001e, 0x00000003, 0x00000010, 0x00020013, 0x0000001f,
	0x00030021, 0x00000020, 0x0000001f, 0x00040020, 0x00000021, 0x00000002, 0x00000011, 0x0004003b,
	0x00000019, 0x00000009, 0x00000002, 0x0004003b, 0x0000001a, 0x00000002, 0x00000001, 0x0004003b,
	0x0000001b, 0x00000003, 0x00000001, 0x0004003b, 0x0000001c, 0x00000004, 0x00000001, 0x0004003b,
	0x0000001d, 0x00000005, 0x00000003, 0x0004003b, 0x0000001d, 0x00000006, 0x00000003, 0x0004003b,
	0x0000001e, 0x00000007, 0x00000003, 0x00050036, 0x0000001f, 0x00000001, 0x00000000, 0x00000020,
	0x000200f8, 0x00000022, 0x0004003d, 0x0000000e, 0x00000023, 0x00000002, 0x0004003d, 0x00000010,
	0x00000024, 0x00000003, 0x0004003d, 0x00000011, 0x00000025, 0x00000004, 0x00060041, 0x00000021,
	0x00000026, 0x00000009, 0x0000000c, 0x00000013, 0x0004003d, 0x00000011, 0x00000027, 0x00000026,
	0x00060041, 0x00000021, 0x00000028, 0x00000009, 0x0000000c, 0x00000014, 0x0004003d, 0x00000011,
	0x00000029, 0x00000028, 0x00060041, 0x00000021, 0x0000002a, 0x00000009, 0x0000000c, 0x00000015,
	0x0004003d, 0x00000011, 0x0000002b, 0x0000002a, 0x00060041, 0x00000021, 0x0000002c, 0x00000009,
	0x0000000c, 0x00000016, 0x0004003d, 0x00000011, 0x0000002d, 0x0000002c, 0x00070050, 0x00000012,
	0x0000002e, 0x00000027, 0x00000029, 0x0000002b, 0x0000002d, 0x00040054, 0x00000012, 0x0000002f,
	0x0000002e, 0x00050051, 0x0000000d, 0x00000030, 0x00000023, 0x00000000, 0x00050051, 0x0000000d,
	0x00000031, 0x00000023, 0x00000001, 0x00050051, 0x0000000d, 0x00000032, 0x00000023, 0x00000002,
	0x00070050, 0x00000011, 0x00000033, 0x00000030, 0x00000031, 0x00000032, 0x00000017, 0x00050091,
	0x00000011, 0x00000034, 0x0000002f, 0x00000033, 0x00050051, 0x0000000d, 0x00000035, 0x00000034,
	0x00000001, 0x0004007f, 0x0000000d, 0x00000036, 0x00000035, 0x00060052, 0x00000011, 0x00000037,
	0x00000036, 0x00000034, 0x00000001, 0x0003003e, 0x00000005, 0x00000037, 0x0003003e, 0x00000006,
	0x00000025, 0x0003003e, 0x00000007, 0x00000024, 0x000100fd, 0x00010038,
};
static const RA3FX::VertexInput s_cc3TiberiumRootIn[] = {{"POSITION0", 0}, {"TEXCOORD0", 10}, {"COLOR0", 6}};
static const uint32_t s_cc3TiberiumRootPS[349] = {
	0x07230203, 0x00010000, 0x000e0000, 0x0000003d, 0x00000000, 0x00020011, 0x00000001, 0x0006000b,
	0x00000001, 0x4c534c47, 0x6474732e, 0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001,
	0x0008000f, 0x00000004, 0x00000002, 0x69616d5f, 0x0000006e, 0x00000003, 0x00000004, 0x00000005,
	0x00030010, 0x00000002, 0x00000007, 0x00040047, 0x00000003, 0x0000001e, 0x00000010, 0x00040047,
	0x00000004, 0x0000001e, 0x00000000, 0x00040047, 0x00000005, 0x0000001e, 0x00000000, 0x00040047,
	0x00000007, 0x00000022, 0x00000000, 0x00040047, 0x00000007, 0x00000021, 0x00000000, 0x00040047,
	0x00000009, 0x00000022, 0x00000000, 0x00040047, 0x00000009, 0x00000021, 0x00000001, 0x00040047,
	0x0000000a, 0x00000022, 0x00000000, 0x00040047, 0x0000000a, 0x00000021, 0x00000002, 0x00040047,
	0x0000000c, 0x00000006, 0x00000010, 0x00050048, 0x00000006, 0x00000000, 0x00000023, 0x00000000,
	0x00030047, 0x00000006, 0x00000002, 0x00040015, 0x0000000d, 0x00000020, 0x00000001, 0x00040015,
	0x0000000e, 0x00000020, 0x00000000, 0x00030016, 0x0000000f, 0x00000020, 0x00040017, 0x00000010,
	0x0000000f, 0x00000002, 0x00040017, 0x00000011, 0x0000000f, 0x00000004, 0x00020013, 0x00000012,
	0x00030021, 0x00000013, 0x00000012, 0x0004002b, 0x0000000d, 0x00000014, 0x00000000, 0x0004002b,
	0x0000000d, 0x00000015, 0x00000107, 0x0004002b, 0x0000000e, 0x00000016, 0x00000109, 0x0004002b,
	0x0000000f, 0x00000017, 0x00000000, 0x0004002b, 0x0000000f, 0x00000018, 0x3f000000, 0x0004002b,
	0x0000000f, 0x00000019, 0x3f800000, 0x0004002b, 0x0000000f, 0x0000001a, 0x40000000, 0x0004002b,
	0x0000000f, 0x0000001b, 0x3e22f98c, 0x0004002b, 0x0000000f, 0x0000001c, 0x3cf5c28f, 0x0005002c,
	0x00000010, 0x0000001d, 0x00000018, 0x00000018, 0x0007002c, 0x00000011, 0x0000001e, 0x00000017,
	0x00000017, 0x00000017, 0x00000017, 0x0007002c, 0x00000011, 0x0000001f, 0x00000019, 0x00000019,
	0x00000019, 0x0000001a, 0x0004001c, 0x0000000c, 0x00000011, 0x00000016, 0x0003001e, 0x00000006,
	0x0000000c, 0x00090019, 0x00000008, 0x0000000f, 0x00000001, 0x00000002, 0x00000000, 0x00000000,
	0x00000001, 0x00000000, 0x0003001b, 0x0000000b, 0x00000008, 0x00040020, 0x00000020, 0x00000002,
	0x00000006, 0x00040020, 0x00000021, 0x00000002, 0x0000000f, 0x00040020, 0x00000022, 0x00000001,
	0x00000011, 0x00040020, 0x00000023, 0x00000001, 0x00000010, 0x00040020, 0x00000024, 0x00000003,
	0x00000011, 0x00040020, 0x00000025, 0x00000000, 0x0000000b, 0x0004003b, 0x00000020, 0x00000007,
	0x00000002, 0x0004003b, 0x00000022, 0x00000003, 0x00000001, 0x0004003b, 0x00000023, 0x00000004,
	0x00000001, 0x0004003b, 0x00000024, 0x00000005, 0x00000003, 0x0004003b, 0x00000025, 0x00000009,
	0x00000000, 0x0004003b, 0x00000025, 0x0000000a, 0x00000000, 0x00050036, 0x00000012, 0x00000002,
	0x00000000, 0x00000013, 0x000200f8, 0x00000026, 0x0004003d, 0x00000011, 0x00000027, 0x00000003,
	0x0004003d, 0x00000010, 0x00000028, 0x00000004, 0x00050083, 0x00000010, 0x00000029, 0x00000028,
	0x0000001d, 0x00050051, 0x0000000f, 0x0000002a, 0x00000029, 0x00000000, 0x00050051, 0x0000000f,
	0x0000002b, 0x00000029, 0x00000001, 0x0007000c, 0x0000000f, 0x0000002c, 0x00000001, 0x00000019,
	0x0000002a, 0x0000002b, 0x00050085, 0x0000000f, 0x0000002d, 0x0000002c, 0x0000001b, 0x00050094,
	0x0000000f, 0x0000002e, 0x00000029, 0x00000029, 0x0006000c, 0x0000000f, 0x0000002f, 0x00000001,
	0x0000001f, 0x0000002e, 0x00070041, 0x00000021, 0x00000030, 0x00000007, 0x00000014, 0x00000015,
	0x00000014, 0x0004003d, 0x0000000f, 0x00000031, 0x00000030, 0x00050085, 0x0000000f, 0x00000032,
	0x00000031, 0x0000001c, 0x00050083, 0x0000000f, 0x00000033, 0x0000002f, 0x00000032, 0x00050050,
	0x00000010, 0x00000034, 0x0000002d, 0x00000033, 0x0004003d, 0x0000000b, 0x00000035, 0x0000000a,
	0x00060057, 0x00000011, 0x00000036, 0x00000035, 0x00000028, 0x00000000, 0x00050085, 0x00000011,
	0x00000037, 0x00000027, 0x00000036, 0x00050085, 0x00000011, 0x00000038, 0x00000037, 0x0000001f,
	0x0004003d, 0x0000000b, 0x00000039, 0x00000009, 0x00060057, 0x00000011, 0x0000003a, 0x00000039,
	0x00000034, 0x00000000, 0x0009004f, 0x00000011, 0x0000003b, 0x0000003a, 0x0000001e, 0x00000000,
	0x00000001, 0x00000002, 0x00000004, 0x00050081, 0x00000011, 0x0000003c, 0x00000038, 0x0000003b,
	0x0003003e, 0x00000005, 0x0000003c, 0x000100fd, 0x00010038,
};
static const RA3FX::Shader s_cc3TiberiumRootShaders[] = {
	{0, s_cc3TiberiumRootVS, 366, 3, s_cc3TiberiumRootIn, "vs_TiberiumRoot_0"},
	{1, s_cc3TiberiumRootPS, 349, 0, nullptr, "ps_TiberiumRoot_1"},
};
static const float s_cc3TiberiumRootDefaults[1060] = {};
static const RA3FX::Param s_cc3TiberiumRootParams[] = {
	{"WorldViewProjection", nullptr, "WorldViewProjection", "float4x4", 256, 4, 0},
	{"World", nullptr, "World", "float4x3", 260, 3, 0},
	{"Time", nullptr, "Time", "float", 263, 1, 0},
};
static const RA3FX::Sampler s_cc3TiberiumRootSamplers[] = {
	{"GlowSampler", "GlowSampler", "Decal.BaseTexture", 0, 1, 2, 2, 2, 1, 1, 1, 1},
	{"MaskSampler", "MaskSampler", "Decal.MaskTexture", 0, 2, 2, 2, 2, 1, 3, 3, 1},
};
static const unsigned s_cc3TiberiumRootVSIdx[] = {0};
static const unsigned s_cc3TiberiumRootPSIdx[] = {1};
static const RA3FX::State s_cc3TiberiumRootStates[] = {
	{"ZEnable", "true"}, {"ZFunc", "LessEqual"}, {"ZWriteEnable", "false"}, {"CullMode", "None"},
	{"AlphaBlendEnable", "true"}, {"SrcBlend", "SrcAlpha"}, {"DestBlend", "InvSrcAlpha"},
	{"AlphaTestEnable", "false"}, {"DepthBias", "-0.0001"},
};
static const RA3FX::Pass s_cc3TiberiumRootPasses[] = {
	{"P0", {1, s_cc3TiberiumRootVSIdx, {0, nullptr, nullptr, 0, nullptr}}, {1, s_cc3TiberiumRootPSIdx, {0, nullptr, nullptr, 0, nullptr}}, 9, s_cc3TiberiumRootStates},
};
static const RA3FX::Technique s_cc3TiberiumRootTechniques[] = {
	{"TiberiumRoot", 1, s_cc3TiberiumRootPasses},
};
static const RA3FX::Effect s_cc3TiberiumRootEffect = {
	"CC3TiberiumRoot", 265, 264, s_cc3TiberiumRootDefaults, 3, s_cc3TiberiumRootParams,
	2, s_cc3TiberiumRootSamplers, 1, s_cc3TiberiumRootTechniques, 2, s_cc3TiberiumRootShaders,
};

/// an effect by name; a mesh's (`mesh`): the current game's (0.6, RA3EffectData.h), the engine's own drawing (terrain,
/// water, particles, beams: EffectDraw): Red Alert 3's, whose parameters it sets, in every game
const RA3FX::Effect *findEffect(const std::string &shaderName, bool mesh = false)
{
	std::string n = shaderName;
	if (n.size() > 3 && _stricmp(n.c_str() + n.size() - 3, ".fx") == 0)
		n.resize(n.size() - 3);
	const RA3FX::Effect *const *table = RA3FX::effects;
	unsigned count = RA3FX::effectCount;
	bool redAlert3 = true;
	if (mesh)
		switch (Sage::currentGame())
		{
		case Sage::Game::TiberiumWars: table = RA3FX::effectsCC3; count = RA3FX::effectCountCC3; redAlert3 = false; break;
		case Sage::Game::KanesWrath: table = RA3FX::effectsKW; count = RA3FX::effectCountKW; redAlert3 = false; break;
		case Sage::Game::TiberianTwilight: table = RA3FX::effectsCC4; count = RA3FX::effectCountCC4; redAlert3 = false; break;
		default: break;
		}
	// (Uprising) its new and modified effects first when Uprising is the active game
	if (redAlert3 && Sage::currentGame() == Sage::Game::Uprising)
		for (unsigned i = 0; i < RA3FX::effectCountUprising; ++i)
			if (_stricmp(RA3FX::effectsUprising[i]->name, n.c_str()) == 0)
				return RA3FX::effectsUprising[i];
	// (V3) Red Alert 3's later ones first (RA3EffectDataMore.cpp)
	if (redAlert3)
		for (unsigned i = 0; i < RA3FX::effectCountMore; ++i)
			if (_stricmp(RA3FX::effectsMore[i]->name, n.c_str()) == 0)
				return RA3FX::effectsMore[i];
	for (unsigned i = 0; i < count; ++i)
		if (_stricmp(table[i]->name, n.c_str()) == 0)
			return table[i];
	// (Dual RA3 + RAU) fallback to Uprising's effects for shaders Red Alert 3 does not have (FXShield, Stream, FXBeamHit...)
	if (redAlert3 && Sage::currentGame() != Sage::Game::Uprising)
		for (unsigned i = 0; i < RA3FX::effectCountUprising; ++i)
			if (_stricmp(RA3FX::effectsUprising[i]->name, n.c_str()) == 0)
				return RA3FX::effectsUprising[i];
	if (!mesh && cc3TiberiumRenderOn() && _stricmp(n.c_str(), "CC3TiberiumRoot") == 0)
		return &s_cc3TiberiumRootEffect;
	// (GGC_CC3_WATER_RENDER_OLD) fallback to the active game's effect table for game-specific EffectDraw shaders (e.g. WaterShader)
	static const bool cc3WaterOld = getenv("GGC_CC3_WATER_RENDER_OLD") && getenv("GGC_CC3_WATER_RENDER_OLD")[0] == '1';
	if (!cc3WaterOld && !mesh && otherGame())
	{
		const RA3FX::Effect *const *gameTable = nullptr;
		unsigned gameCount = 0;
		switch (Sage::currentGame())
		{
		case Sage::Game::TiberiumWars: gameTable = RA3FX::effectsCC3; gameCount = RA3FX::effectCountCC3; break;
		case Sage::Game::KanesWrath: gameTable = RA3FX::effectsKW; gameCount = RA3FX::effectCountKW; break;
		case Sage::Game::TiberianTwilight: gameTable = RA3FX::effectsCC4; gameCount = RA3FX::effectCountCC4; break;
		default: break;
		}
		for (unsigned i = 0; i < gameCount; ++i)
			if (_stricmp(gameTable[i]->name, n.c_str()) == 0)
				return gameTable[i];
	}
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
	std::vector<std::pair<std::string, float>> named;    // values by name (struct members: "Draw.ShaderType")
	float value(const char *name)
	{
		for (const auto &n : named)
			if (n.first == name)
				return n.second;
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
			// (a struct member: "Draw.ShaderType", from EffectDraw::define)
			char name[64];
			size_t n = 0;
			while ((isalnum((unsigned char)*p) || *p == '_' || *p == '.') && n + 1 < sizeof(name))
				name[n++] = *p++;
			name[n] = 0;
			for (const auto &nv : regs.named)
				if (nv.first == name)
					return nv.second;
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

/// a mesh's material constant (not a texture) into the effect's registers
void setConstant(Registers &regs, const RA3FX::Effect &e, const Sage::ShaderConstant &k)
{
	const RA3FX::Param *p = findParam(e, k.name.c_str(), nullptr, nullptr);
	if (k.kind == Sage::ShaderConstant::FLOAT)
		regs.set(p, k.values, k.count);
	else if (k.kind == Sage::ShaderConstant::INT)
		regs.setScalar(p, (float)k.intValue);
	else if (k.kind == Sage::ShaderConstant::BOOL)
		regs.setScalar(p, k.boolValue ? 1.0f : 0.0f);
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
std::map<std::string, const Sage::Asset *> g_fxTextures;	///< (R10.15) the textures of the WW3D.FX... bindings, found

/// a texture from a DDS file in memory: DXT1/3/5, 32-bit, 16-bit (R5G6B5, X1R5G5B5, A1R5G5B5,
/// A4R4G4B4: converted to 32-bit), half / full float RGBA; 2D or a cube map; 0 when it cannot be read
VK8_Texture ddsTexture(const uint8_t *dds, uint32_t size, const char *what)
{
	if (!dds || size < 128 || memcmp(dds, "DDS ", 4) != 0)
		return 0;
	VK8_Texture tex = 0;
	auto u32 = [&](uint32_t off) { uint32_t v; memcpy(&v, dds + off, 4); return v; };
	const unsigned height = u32(12), width = u32(16);
	unsigned levels = u32(28);
	if (levels == 0)
		levels = 1;
	const uint32_t pfFlags = u32(80), fourcc = u32(84), bits = u32(88), caps2 = u32(112);
	const uint32_t rMask = u32(92), gMask = u32(96), bMask = u32(100), aMask = u32(104);
	unsigned format = 0, block = 0, pixelBytes = 4, sourceBytes = 4;
	if (pfFlags & 4)
	{
		if (fourcc == 0x31545844) { format = VK8_TEXFMT_BC1; block = 8; }        // DXT1
		else if (fourcc == 0x33545844 || fourcc == 0x32545844) { format = VK8_TEXFMT_BC2; block = 16; }
		else if (fourcc == 0x35545844 || fourcc == 0x34545844) { format = VK8_TEXFMT_BC3; block = 16; }
		// D3DFMT_A16B16G16R16F / A32B32G32R32F as a FourCC (HDR environment maps)
		else if (fourcc == 113) { format = VK8_TEXFMT_RGBA16F; pixelBytes = sourceBytes = 8; }
		else if (fourcc == 116) { format = VK8_TEXFMT_RGBA32F; pixelBytes = sourceBytes = 16; }
	}
	else if (bits == 32)
		format = VK8_TEXFMT_BGRA8;
	else if (bits == 16 && (pfFlags & 0x40))
	{
		format = VK8_TEXFMT_BGRA8;     // expanded below (the terrain's normal atlas is X1R5G5B5)
		sourceBytes = 2;
	}
	if (block && !g_api->SupportsBC())
		format = 0;
	// a cube map (DDSCAPS2_CUBEMAP with all six faces): the faces one after the other
	// (+X, -X, +Y, -Y, +Z, -Z), each with its mip levels
	const bool cube = (caps2 & 0x200) != 0;
	if (cube && ((caps2 & 0xFC00) != 0xFC00 || width != height))
		format = 0;
	if (format)
		tex = cube ? g_api->CreateCubeTexture(width, levels, format) : g_api->CreateTexture(width, height, levels, format);
	if (tex && format == VK8_TEXFMT_RGBA16F && size >= 128 + (size_t)width * height * 8)
	{
		// (HDR: the range of the top level of the first face, for the log)
		auto half = [](uint16_t h) -> float
		{
			const int e = (h >> 10) & 31, m = h & 1023;
			const float v = e == 0 ? m / 1024.0f / 16384.0f : e == 31 ? 65504.0f : (1 + m / 1024.0f) * ldexpf(1, e - 15);
			return (h & 0x8000) ? -v : v;
		};
		float lo = 1e9f, hi = -1e9f, sum = 0;
		for (size_t i = 0; i < (size_t)width * height; ++i)
			for (int c = 0; c < 3; ++c)
			{
				uint16_t h;
				memcpy(&h, dds + 128 + i * 8 + c * 2, 2);
				const float v = half(h);
				lo = v < lo ? v : lo;
				hi = v > hi ? v : hi;
				sum += v;
			}
		say("texture %s: half float%s %ux%u, values %.3f .. %.3f, mean %.3f", what, cube ? " cube" : "", width, height,
		    lo, hi, sum / (3.0f * width * height));
	}
	// a 16-bit channel by its mask, to 0..255
	auto channel = [](uint32_t v, uint32_t mask) -> unsigned
	{
		if (!mask)
			return 255;
		unsigned shift = 0;
		while (!((mask >> shift) & 1))
			++shift;
		const uint32_t max = mask >> shift;
		return (unsigned)(((v & mask) >> shift) * 255 / max);
	};
	size_t off = 128;
	const bool noAlpha = format == VK8_TEXFMT_BGRA8 && !(pfFlags & 1);
	for (unsigned face = 0; tex && face < (cube ? 6u : 1u); ++face)
		for (unsigned l = 0; l < levels; ++l)
		{
			const unsigned w = width >> l ? width >> l : 1, h = height >> l ? height >> l : 1;
			const size_t bytes = block ? (size_t)((w + 3) / 4) * ((h + 3) / 4) * block : (size_t)w * h * pixelBytes;
			const size_t source = block ? bytes : (size_t)w * h * sourceBytes;
			if (off + source > size)
				break;
			std::vector<uint8_t> px;
			const uint8_t *data = dds + off;
			if (sourceBytes == 2)
			{
				px.resize(bytes);
				for (size_t i = 0; i < (size_t)w * h; ++i)
				{
					const uint32_t v = dds[off + i * 2] | (dds[off + i * 2 + 1] << 8);
					px[i * 4 + 0] = (uint8_t)channel(v, bMask);
					px[i * 4 + 1] = (uint8_t)channel(v, gMask);
					px[i * 4 + 2] = (uint8_t)channel(v, rMask);
					px[i * 4 + 3] = (uint8_t)((pfFlags & 1) ? channel(v, aMask) : 255);
				}
				data = px.data();
			}
			else if (noAlpha)
			{
				px.assign(dds + off, dds + off + bytes);
				for (size_t k = 3; k < px.size(); k += 4)
					px[k] = 255;
				data = px.data();
			}
			if (cube)
				g_api->UploadTextureFace(tex, face, l, data, bytes);
			else
				g_api->UploadTexture(tex, l, data, bytes);
			off += source;
		}
	if (!tex)
		say("texture %s: not loaded (format not supported: flags %x fourCC %08x bits %u caps2 %x, %u wide, %u levels)",
		    what, pfFlags, fourcc, bits, caps2, width, levels);
	return tex;
}

std::map<const Sage::Asset *, std::pair<unsigned, unsigned>> g_textureSizes;	///< (R7.7) their sizes (the DDS files')

VK8_Texture texture(const Sage::Asset *a)
{
	if (!a)
		return 0;
	if (!a->data && a->size)
	{
		if (SageAssetManager *owner = SageAssetManager::ownerOf(a))
			owner->database().ensureData(a);
	}
	auto it = g_textures.find(a);
	if (it != g_textures.end())
		return it->second;
	const uint8_t *dds = nullptr;
	uint32_t size = 0;
	VK8_Texture tex = 0;
	std::vector<uint8_t> file;
	if (Sage::textureDDS(*a, dds, size))
	{
		tex = ddsTexture(dds, size, a->name);
		// GGC_RA3_TEXDUMP=<parts of textures' names, comma separated>: those textures' DDS files written to VK8_DUMP_DIR
		// as they load
		static const char *dumpOf = getenv("GGC_RA3_TEXDUMP");
		const char *dir = getenv("VK8_DUMP_DIR");
		auto caps = [](std::string t) { for (char &ch : t) ch = (char)toupper((unsigned char)ch); return t; };
		bool dump = false;
		if (dumpOf && *dumpOf && dir && *dir)
		{
			const std::string name = caps(a->name), list = caps(dumpOf);
			for (size_t at = 0; at <= list.size() && !dump;)
			{
				const size_t end = std::min(list.find(',', at), list.size());
				dump = end > at && name.find(list.substr(at, end - at)) != std::string::npos;
				at = end + 1;
			}
		}
		if (dump)
		{
			const char *colon = strchr(a->name, ':');   // ("Texture:<name>")
			const std::string path = std::string(dir) + "\\" + (colon ? colon + 1 : a->name) + ".dds";
			if (FILE *f = fopen(path.c_str(), "wb"))
			{
				fwrite(dds, 1, size, f);
				fclose(f);
				say("texture %s written to %s", a->name, path.c_str());
			}
		}
	}
	else if (a->typeId == Sage::hash("OnDemandTexture") && (TheSageAssetManager || TheRauAssetManager))
	{
		// (R7.7) an interface picture loaded when wanted (OnDemandTexture: its DDS file is in a cdata file)
		SageAssetManager *owner = SageAssetManager::ownerOf(a);
		if (!owner)
			owner = SageAssetManager::active();
		std::string error;
		bool ok = owner && Sage::onDemandTextureDDS(*a, owner->files(), file, error);
		if (!ok && TheRauAssetManager && owner != TheRauAssetManager)
			ok = Sage::onDemandTextureDDS(*a, TheRauAssetManager->files(), file, error);
		if (!ok && TheSageAssetManager && owner != TheSageAssetManager)
			ok = Sage::onDemandTextureDDS(*a, TheSageAssetManager->files(), file, error);
		if (ok)
		{
			dds = file.data();
			size = static_cast<uint32_t>(file.size());
			tex = ddsTexture(dds, size, a->name);
		}
		else
			say("texture %s: %s", a->name, error.c_str());
	}
	else
		say("texture %s: no DDS", a->name);
	if (tex && dds && size >= 20)
	{
		uint32_t w, h;
		memcpy(&h, dds + 12, 4);
		memcpy(&w, dds + 16, 4);
		g_textureSizes[a] = std::make_pair(static_cast<unsigned>(w), static_cast<unsigned>(h));
	}
	g_textures[a] = tex;
	return tex;
}

/// (R7.7) a texture from a TGA file in memory: true colour (types 2 and 10, RLE), 16 (A1R5G5B5), 24 or 32 bits; 0 when
/// it cannot be read
VK8_Texture tgaTexture(const uint8_t *tga, size_t size, const char *what)
{
	if (size < 18)
		return 0;
	const unsigned idLength = tga[0], type = tga[2], bits = tga[16], descriptor = tga[17];
	const unsigned width = tga[12] | (tga[13] << 8), height = tga[14] | (tga[15] << 8);
	const unsigned bytes = bits / 8;
	if ((type != 2 && type != 10) || (bytes != 2 && bytes != 3 && bytes != 4) || !width || !height || tga[1] != 0)
	{
		say("picture %s: not a true colour TGA (type %u, %u bits)", what, type, bits);
		return 0;
	}
	const size_t pixels = (size_t)width * height;
	std::vector<uint8_t> raw(pixels * bytes);
	size_t at = 18 + idLength, out = 0;
	if (type == 2)
	{
		if (at + raw.size() > size)
			return 0;
		memcpy(raw.data(), tga + at, raw.size());
	}
	else
		while (out < raw.size() && at < size)
		{
			const unsigned c = tga[at++];
			const size_t n = (c & 0x7f) + 1;
			if (c & 0x80)
			{
				if (at + bytes > size)
					break;
				for (size_t k = 0; k < n && out + bytes <= raw.size(); ++k, out += bytes)
					memcpy(raw.data() + out, tga + at, bytes);
				at += bytes;
			}
			else
			{
				const size_t run = n * bytes;
				if (at + run > size || out + run > raw.size())
					break;
				memcpy(raw.data() + out, tga + at, run);
				at += run;
				out += run;
			}
		}
	// B, G, R, A rows from the top (a TGA's rows go up unless its descriptor says otherwise)
	std::vector<uint8_t> px(pixels * 4);
	const bool topDown = (descriptor & 0x20) != 0;
	for (unsigned y = 0; y < height; ++y)
	{
		const uint8_t *row = raw.data() + (size_t)(topDown ? y : height - 1 - y) * width * bytes;
		uint8_t *dst = px.data() + (size_t)y * width * 4;
		for (unsigned x = 0; x < width; ++x)
		{
			if (bytes == 2)
			{
				const unsigned v = row[x * 2] | (row[x * 2 + 1] << 8);
				dst[x * 4 + 0] = static_cast<uint8_t>((v & 31) * 255 / 31);
				dst[x * 4 + 1] = static_cast<uint8_t>(((v >> 5) & 31) * 255 / 31);
				dst[x * 4 + 2] = static_cast<uint8_t>(((v >> 10) & 31) * 255 / 31);
				dst[x * 4 + 3] = (descriptor & 15) ? ((v & 0x8000) ? 255 : 0) : 255;
				continue;
			}
			dst[x * 4 + 0] = row[x * bytes + 0];
			dst[x * 4 + 1] = row[x * bytes + 1];
			dst[x * 4 + 2] = row[x * bytes + 2];
			dst[x * 4 + 3] = bytes == 4 ? row[x * bytes + 3] : 255;
		}
	}
	const VK8_Texture tex = g_api->CreateTexture(width, height, 1, VK8_TEXFMT_BGRA8);
	if (tex)
		g_api->UploadTexture(tex, 0, px.data(), px.size());
	return tex;
}

// --- environment cube maps in light space ------------------------------------------------
// Red Alert 3 turns its environment cube maps every frame so that their +Z points towards the
// main light (RotateEnvironmentMap.fx, doRotateEnvironmentMaps): the shaders look up "light space"
// cube maps (Objects.LightSpaceEnvironmentMap, Water.LightSpaceEnvironmentMap). The lights of a map
// do not move, so the turned cube map is made once per light direction, here on the CPU:
// a texel of the result in direction d shows the source in direction (lc.d, lc2.d, l.d) with
// l the light direction, lc = normalize(l x (1,0,0)), lc2 = l x lc.

float halfToFloat(uint16_t h)
{
	const int e = (h >> 10) & 31, m = h & 1023;
	const float v = e == 0 ? m / 1024.0f / 16384.0f : e == 31 ? 65504.0f : (1 + m / 1024.0f) * ldexpf(1, e - 15);
	return (h & 0x8000) ? -v : v;
}

uint16_t floatToHalf(float f)
{
	uint32_t x;
	memcpy(&x, &f, 4);
	const uint32_t sign = (x >> 16) & 0x8000;
	const int e = (int)((x >> 23) & 255) - 127 + 15;
	const uint32_t m = x & 0x7fffff;
	if (e <= 0)
		return (uint16_t)sign;                      // (tiny values: zero)
	if (e >= 31)
		return (uint16_t)(sign | 0x7bff);           // (large values: the largest half)
	return (uint16_t)(sign | ((uint32_t)e << 10) | ((m + 0x1000) >> 13 > 1023 ? 1023 : (m + 0x1000) >> 13));
}

/// the direction of a cube map texel (D3D face order and orientation), from s, t in -1..1
void cubeDirection(unsigned face, float s, float t, float d[3])
{
	switch (face)
	{
	case 0: d[0] = 1; d[1] = -t; d[2] = -s; break;
	case 1: d[0] = -1; d[1] = -t; d[2] = s; break;
	case 2: d[0] = s; d[1] = 1; d[2] = t; break;
	case 3: d[0] = s; d[1] = -1; d[2] = -t; break;
	case 4: d[0] = s; d[1] = -t; d[2] = 1; break;
	default: d[0] = -s; d[1] = -t; d[2] = -1; break;
	}
}

/// the face and the texel position (0..1) a direction looks up
void cubeLookup(const float v[3], unsigned &face, float &u, float &w)
{
	const float ax = fabsf(v[0]), ay = fabsf(v[1]), az = fabsf(v[2]);
	float sc, tc, ma;
	if (ax >= ay && ax >= az)
	{
		ma = ax;
		face = v[0] >= 0 ? 0 : 1;
		sc = v[0] >= 0 ? -v[2] : v[2];
		tc = -v[1];
	}
	else if (ay >= az)
	{
		ma = ay;
		face = v[1] >= 0 ? 2 : 3;
		sc = v[0];
		tc = v[1] >= 0 ? v[2] : -v[2];
	}
	else
	{
		ma = az;
		face = v[2] >= 0 ? 4 : 5;
		sc = v[2] >= 0 ? v[0] : -v[0];
		tc = -v[1];
	}
	ma = ma > 0 ? ma : 1;
	u = (sc / ma + 1) * 0.5f;
	w = (tc / ma + 1) * 0.5f;
}

std::map<std::pair<const Sage::Asset *, std::string>, VK8_Texture> g_lightSpaceCubes;
VK8_Texture g_blackCube = 0;

/// a 1 x 1 cube map, black on every face
VK8_Texture blackCubeTexture()
{
	if (!g_blackCube && g_api)
	{
		g_blackCube = g_api->CreateCubeTexture(1, 1, VK8_TEXFMT_RGBA16F);
		const uint16_t black[4] = {0, 0, 0, 0x3C00};   // (half floats: 0, 0, 0, 1)
		for (unsigned f = 0; g_blackCube && f < 6; ++f)
			g_api->UploadTextureFace(g_blackCube, f, 0, black, sizeof(black));
	}
	return g_blackCube;
}

VK8_Texture lightSpaceCube(const Sage::Asset *a, const float lightDirection[3])
{
	if (!a)
		return 0;
	char key[64];
	snprintf(key, sizeof(key), "%.3f %.3f %.3f", lightDirection[0], lightDirection[1], lightDirection[2]);
	auto it = g_lightSpaceCubes.find(std::make_pair(a, std::string(key)));
	if (it != g_lightSpaceCubes.end())
		return it->second;
	VK8_Texture result = 0;
	const uint8_t *dds = nullptr;
	uint32_t size = 0;
	if (Sage::textureDDS(*a, dds, size) && size >= 128 && memcmp(dds, "DDS ", 4) == 0)
	{
		auto u32 = [&](uint32_t off) { uint32_t v; memcpy(&v, dds + off, 4); return v; };
		const unsigned n = u32(16), levels = u32(28) ? u32(28) : 1;
		const uint32_t pfFlags = u32(80), fourcc = u32(84), bits = u32(88), caps2 = u32(112);
		const bool half = (pfFlags & 4) && fourcc == 113;
		const bool bgra = !(pfFlags & 4) && bits == 32;
		if ((caps2 & 0xFC00) == 0xFC00 && n == u32(12) && n && (half || bgra))
		{
			// the source: per face, per level, RGBA floats
			std::vector<std::vector<float>> src(6 * (size_t)levels);
			size_t off = 128;
			bool complete = true;
			for (unsigned f = 0; f < 6 && complete; ++f)
				for (unsigned l = 0; l < levels; ++l)
				{
					const unsigned w = n >> l ? n >> l : 1;
					const size_t bytes = (size_t)w * w * (half ? 8 : 4);
					if (off + bytes > size)
					{
						complete = false;
						break;
					}
					std::vector<float> &px = src[f * levels + l];
					px.resize((size_t)w * w * 4);
					for (size_t i = 0; i < (size_t)w * w; ++i)
						for (int c = 0; c < 4; ++c)
						{
							if (half)
							{
								uint16_t h;
								memcpy(&h, dds + off + i * 8 + c * 2, 2);
								px[i * 4 + c] = halfToFloat(h);
							}
							else    // B, G, R, A bytes
								px[i * 4 + c] = dds[off + i * 4 + (c == 3 ? 3 : 2 - c)] / 255.0f;
						}
					off += bytes;
				}
			const float *l = lightDirection;
			float lc[3] = {0, l[2], -l[1]};     // l x (1, 0, 0)
			float len = sqrtf(lc[0] * lc[0] + lc[1] * lc[1] + lc[2] * lc[2]);
			if (len < 1e-4f)
			{
				lc[0] = 0;      // (light along x)
				lc[1] = 1;
				lc[2] = 0;
				len = 1;
			}
			for (float &c : lc)
				c /= len;
			const float lc2[3] = {l[1] * lc[2] - l[2] * lc[1], l[2] * lc[0] - l[0] * lc[2], l[0] * lc[1] - l[1] * lc[0]};
			if (complete)
				result = g_api->CreateCubeTexture(n, levels, VK8_TEXFMT_RGBA16F);
			for (unsigned f = 0; result && f < 6; ++f)
				for (unsigned lv = 0; lv < levels; ++lv)
				{
					const unsigned w = n >> lv ? n >> lv : 1;
					std::vector<uint16_t> out((size_t)w * w * 4);
					for (unsigned y = 0; y < w; ++y)
						for (unsigned x = 0; x < w; ++x)
						{
							float d[3], v[3];
							cubeDirection(f, (x + 0.5f) / w * 2 - 1, (y + 0.5f) / w * 2 - 1, d);
							v[0] = lc[0] * d[0] + lc[1] * d[1] + lc[2] * d[2];
							v[1] = lc2[0] * d[0] + lc2[1] * d[1] + lc2[2] * d[2];
							v[2] = l[0] * d[0] + l[1] * d[1] + l[2] * d[2];
							unsigned sf;
							float su, sv;
							cubeLookup(v, sf, su, sv);
							// bilinear inside the source face (edges clamped)
							const std::vector<float> &s = src[sf * levels + lv];
							const float fx = su * w - 0.5f, fy = sv * w - 0.5f;
							const int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
							const float ax = fx - x0, ay = fy - y0;
							auto at = [&](int xx, int yy, int c)
							{
								xx = xx < 0 ? 0 : (xx >= (int)w ? (int)w - 1 : xx);
								yy = yy < 0 ? 0 : (yy >= (int)w ? (int)w - 1 : yy);
								return s[((size_t)yy * w + xx) * 4 + c];
							};
							for (int c = 0; c < 4; ++c)
							{
								const float top = at(x0, y0, c) * (1 - ax) + at(x0 + 1, y0, c) * ax;
								const float bottom = at(x0, y0 + 1, c) * (1 - ax) + at(x0 + 1, y0 + 1, c) * ax;
								out[((size_t)y * w + x) * 4 + c] = floatToHalf(top * (1 - ay) + bottom * ay);
							}
						}
					g_api->UploadTextureFace(result, f, lv, out.data(), out.size() * sizeof(uint16_t));
				}
		}
	}
	if (!result)
		result = texture(a);    // (not a cube this can turn: as it is)
	else
		say("texture %s: turned into light space (light %s)", a->name, key);
	g_lightSpaceCubes[std::make_pair(a, std::string(key))] = result;
	return result;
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
		if (e.samplers[i].binding >= 1 && e.samplers[i].binding <= VK8_MAX_PROGRAM_SAMPLERS)
			kinds[e.samplers[i].binding - 1] = e.samplers[i].kind;
	const RA3FX::Shader &v = e.shaders[vs], &p = e.shaders[ps];
	VK8_Program prog = g_api->CreateProgram(v.code, v.words * 4, p.code, p.words * 4, e.samplerCount, kinds);
	if (!prog)
		say("could not create the program %s (%s + %s): %s", key, v.id, p.id, g_api->LastError());
	g_programs[key] = prog;
	return prog;
}

// --- models --------------------------------------------------------------------------------
struct Part
{
	Sage::W3DMeshData mesh;
	unsigned bone = 0;
	const RA3FX::Effect *effect = nullptr;
	const RA3FX::Technique *technique = nullptr;
	const RA3FX::Technique *shadowTechnique = nullptr;    // _CreateShadowMap (null: casts no shadow)
	std::vector<uint16_t> indices;
	bool blended = false;           // drawn after the opaque parts, not part of the bounds
	bool flash = false;             // muzzle flash: only while firing
	bool hidden = false;            // hidden until a state shows it (the mesh's Hidden flag)
	bool outlined = true;           // (R11, issue 31) marked for the selection outline: in Red Alert 3's solid bins
	std::string subObject;          // the container's sub-object id, upper case ("ABCONYARD_LIGHTS.FX_LIGHTS")
	bool logged = false;            // GGC_RA3_PARTS logged it: also the team colours it is drawn with
	mutable std::set<unsigned> loggedTeams;
	mutable unsigned drawsLogged = 0;
	mutable float scaleLogged = 0;
	mutable unsigned hiddenLogged = 0;
	// GPU copies of the vertices and indices, made on the first draw
	mutable VK8_Buffer vertexBuffer = 0;
	mutable VK8_Buffer indexBuffer = 0;
	mutable bool uploadFailed = false;
};

} // namespace

struct Model::Impl
{
	struct GltfClip
	{
		std::string name;
		Sage::Asset asset = {};
		Sage::W3DAnimationData animation;
	};
	std::shared_ptr<Gltf::Scene> gltf;
	std::unique_ptr<Gltf::Renderer> gltfRenderer;
	std::string gltfName;
	Sage::Asset gltfAsset = {};
	std::vector<std::unique_ptr<GltfClip>> gltfClips;
	std::vector<Part> parts;
	std::vector<size_t> partDrawOrder;          // indices into parts, stably ordered by ascending mesh.sortLevel
	std::vector<Model::CollisionBox> collisionBoxes;
	std::vector<Sage::W3DPivot> hierarchy;      // base pose of every pivot
	const Sage::Asset *hierarchyAsset = nullptr;
	/// (1.1.6) for animations made for another skeleton: its pivot i is the model's pivot remaps[skeleton][i] (by name;
	/// -1: the model has none of that name)
	std::map<const Sage::Asset *, std::vector<int>> remaps;
};

struct GltfPoseData
{
	Gltf::Pose pose;
};

namespace
{

std::map<uint32_t, std::unique_ptr<Model>> g_models[2];       // by manager slot and container id; null = failed
std::map<std::string, std::unique_ptr<Model>> g_gltfModels;
std::map<uint32_t, std::unique_ptr<Sage::W3DAnimationData>> g_animations[2];

/// Selects an FXShader technique matching MaterialFactory (0x009C1830):
/// 1. Non-empty TechniqueName (unless it names an internal '_*' low-LOD fallback): find by name.
/// 2. Empty TechniqueName: pick the TechniqueIndex-th public technique (skipping internal techniques starting with '_'),
///    retrying with index 0 if TechniqueIndex is out of range, then falling back to "Default".
const RA3FX::Technique *pickEffectTechnique(const RA3FX::Effect &effect, const std::string &techName, unsigned techIndex)
{
	if (!techName.empty() && techName[0] != '_')
	{
		for (unsigned t = 0; t < effect.techniqueCount; ++t)
			if (_stricmp(effect.techniques[t].name, techName.c_str()) == 0 && effect.techniques[t].passCount)
				return &effect.techniques[t];
	}
	if (techName.empty())
	{
		for (int attempt = 0; attempt < 2; ++attempt)
		{
			unsigned want = attempt == 0 ? techIndex : 0u;
			for (unsigned t = 0; t < effect.techniqueCount; ++t)
			{
				const RA3FX::Technique &tech = effect.techniques[t];
				if (!tech.name || tech.name[0] == '_')
					continue;
				if (want == 0)
				{
					if (tech.passCount)
						return &tech;
					break;
				}
				--want;
			}
			if (techIndex == 0)
				break;
		}
	}
	for (unsigned t = 0; t < effect.techniqueCount; ++t)
		if (_stricmp(effect.techniques[t].name, "Default") == 0 && effect.techniques[t].passCount)
			return &effect.techniques[t];
	if (techIndex < effect.techniqueCount && effect.techniques[techIndex].passCount)
		return &effect.techniques[techIndex];
	for (unsigned t = 0; t < effect.techniqueCount; ++t)
		if (effect.techniques[t].passCount)
			return &effect.techniques[t];
	return nullptr;
}

Model *loadModel(const Sage::Asset &c)
{
	Sage::W3DContainerData cont;
	std::string err;
	if (strncmp(c.name, "W3DMesh:", 8) == 0 || strncmp(c.name, "W3DCollisionBox:", 16) == 0)
	{
		// a model that is a single mesh or collision box (cliff walls, rocks): no hierarchy, one part on the root
		Sage::W3DSubObject s;
		s.bone = 0;
		s.id = c.instanceName();
		s.object = &c;
		cont.subObjects.push_back(s);
	}
	else if (!Sage::readContainer(c, cont, err))
	{
		say("%s", err.c_str());
		return nullptr;
	}
	std::unique_ptr<Model> m(new Model);
	m->container = &c;
	m->impl = new Model::Impl;
	Model::Impl &im = *m->impl;
	im.hierarchyAsset = cont.hierarchy;
	if (cont.hierarchy)
		Sage::readHierarchy(*cont.hierarchy, im.hierarchy, err);
	Pose rest;
	pose(*m, Xform(), nullptr, 0, nullptr, 0, rest);

	float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
	for (const Sage::W3DSubObject &s : cont.subObjects)
	{
		if (!s.object)
			continue;
		if (strncmp(s.object->name, "W3DCollisionBox:", 16) == 0)
		{
			Sage::W3DCollisionBoxData cbData;
			if (Sage::readCollisionBox(*s.object, cbData, err))
			{
				Model::CollisionBox cb;
				cb.bone = s.bone;
				cb.subObject = Sage::upperCase(s.id);
				for (int j = 0; j < 3; ++j)
				{
					cb.center[j] = cbData.center[j];
					cb.extent[j] = cbData.extent[j];
				}
				cb.joypadPickingOnly = cbData.joypadPickingOnly;
				im.collisionBoxes.push_back(cb);
			}
			else
				say("%s", err.c_str());
			continue;
		}
		if (strncmp(s.object->name, "W3DMesh:", 8) != 0)
			continue;
		Part part;
		if (!Sage::readMesh(*s.object, part.mesh, err))
		{
			say("%s", err.c_str());
			continue;
		}
		part.hidden = part.mesh.hidden;
		part.bone = s.bone;
		// muzzle flashes are shown by the game only while firing
		const std::string id = Sage::upperCase(s.id);
		part.subObject = id;
		part.flash = id.find("MUZZLE") != std::string::npos ||
		             (id.find("WEAPON") != std::string::npos && id.find("FX") != std::string::npos);
		const Sage::ShaderConstant *blendMode = part.mesh.constant("BlendMode");
		part.blended = blendMode && blendMode->kind == Sage::ShaderConstant::INT && blendMode->intValue != 0;
		// GGC_RA3_PARTS=<part of a model's name>: each part of those models as it loads (its effect, technique and
		// constants, whether it is outlined), to see how a part is drawn
		std::string partsLog;
		{
			static const char *partsOf = getenv("GGC_RA3_PARTS");
			if (partsOf && *partsOf && Sage::upperCase(c.name).find(Sage::upperCase(partsOf)) != std::string::npos)
			{
				std::string constants;
				for (const Sage::ShaderConstant &k : part.mesh.constants)
				{
					char buf[160];
					if (k.kind == Sage::ShaderConstant::INT)
						snprintf(buf, sizeof(buf), " %s=%d", k.name.c_str(), k.intValue);
					else if (k.kind == Sage::ShaderConstant::BOOL)
						snprintf(buf, sizeof(buf), " %s=%d", k.name.c_str(), k.boolValue ? 1 : 0);
					else if (k.kind == Sage::ShaderConstant::FLOAT)
					{
						int n = snprintf(buf, sizeof(buf), " %s=%g", k.name.c_str(), k.count ? k.values[0] : 0.0f);
						for (unsigned j = 1; j < k.count && j < 4 && n > 0 && n < (int)sizeof(buf); ++j)
							n += snprintf(buf + n, sizeof(buf) - n, ",%g", k.values[j]);
					}
					else
						snprintf(buf, sizeof(buf), " %s=<%s>", k.name.c_str(), k.texture ? k.texture->instanceName() : "?");
					constants += buf;
				}
				// the vertex streams, and the range of the vertex colours (when there are any)
				std::string streams;
				for (unsigned u = 0; u < 8; ++u)
					for (unsigned j = 0; j < 4; ++j)
						if (const Sage::VertexElement *el = part.mesh.element("pngbctiw"[u], j))
						{
							char buf[96];
							snprintf(buf, sizeof(buf), " %c%u", el->usage, el->index);
							streams += buf;
							if (el->usage == 'c' && part.mesh.vertices && el->kind != Sage::VertexElement::F32)
							{
								unsigned lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0};
								const uint8_t *v = part.mesh.vertices + el->offset;
								for (unsigned q = 0; q < part.mesh.vertexCount; ++q, v += part.mesh.stride)
									for (unsigned ch = 0; ch < 4; ++ch)
									{
										lo[ch] = v[ch] < lo[ch] ? v[ch] : lo[ch];
										hi[ch] = v[ch] > hi[ch] ? v[ch] : hi[ch];
									}
								snprintf(buf, sizeof(buf), "(bytes %u-%u %u-%u %u-%u %u-%u)", lo[0], hi[0], lo[1], hi[1],
								         lo[2], hi[2], lo[3], hi[3]);
								streams += buf;
								// GGC_RA3_PARTS_VERTICES=1: also each vertex's position and colour
								static const bool vertices = getenv("GGC_RA3_PARTS_VERTICES") && getenv("GGC_RA3_PARTS_VERTICES")[0] == '1';
								const Sage::VertexElement *pos = part.mesh.element('p');
								if (vertices && pos && pos->kind == Sage::VertexElement::F32 && pos->count >= 3)
									for (unsigned q = 0; q < part.mesh.vertexCount; ++q)
									{
										const uint8_t *vx = part.mesh.vertices + (size_t)q * part.mesh.stride;
										float xyz[3];
										memcpy(xyz, vx + pos->offset, sizeof(xyz));
										const uint8_t *col = vx + el->offset;
										// the first two texture coordinate sets (as floats; else their kind)
										std::string uv;
										for (unsigned set = 0; set < 2; ++set)
											if (const Sage::VertexElement *t = part.mesh.element('t', set))
											{
												char tb[64];
												if (t->kind == Sage::VertexElement::F32 && t->count >= 2)
												{
													float st[2];
													memcpy(st, vx + t->offset, sizeof(st));
													snprintf(tb, sizeof(tb), " t%u %.3f %.3f", set, st[0], st[1]);
												}
												else
													snprintf(tb, sizeof(tb), " t%u kind %d", set, (int)t->kind);
												uv += tb;
											}
										say("parts %s vertex %u: %.2f %.2f %.2f colour %u %u %u %u%s", id.c_str(), q, xyz[0], xyz[1],
										    xyz[2], col[0], col[1], col[2], col[3], uv.c_str());
									}
							}
						}
				// where the mesh's data came from (the stream; a patch's mesh listed without data: an older stream's)
				const std::string from = std::string(" from ") + (s.object && s.object->stream ? s.object->stream->getName() : "?") +
				                         (s.object && s.object->linked ? " (linked)" : "") + " source " +
				                         (s.object && s.object->source ? s.object->source : "?");
				partsLog = std::string(c.name) + ": " + id + from + " shader " + part.mesh.shaderName + " technique '" +
				           part.mesh.techniqueName + "' sort " + std::to_string(part.mesh.sortLevel) + " geometry " +
				           std::to_string(part.mesh.geometryType) + " hidden " + std::to_string(part.mesh.hidden ? 1 : 0) +
				           " shadow " + std::to_string(part.mesh.castShadow ? 1 : 0) + " blended " +
				           std::to_string(part.blended ? 1 : 0) + " streams" + streams + ":" + constants;
			}
		}
		part.effect = findEffect(part.mesh.shaderName, true);
		if (!part.effect)
		{
			say("%s: effect %s is not converted, skipped", s.object->name, part.mesh.shaderName.c_str());
			continue;
		}
		part.technique = pickEffectTechnique(*part.effect, part.mesh.techniqueName, part.mesh.techniqueIndex);
		if (!part.technique || !part.technique->passCount)
			continue;
		for (unsigned t = 0; t < part.effect->techniqueCount && !part.shadowTechnique; ++t)
			if (strcmp(part.effect->techniques[t].name, "_CreateShadowMap") == 0 && part.effect->techniques[t].passCount)
				part.shadowTechnique = &part.effect->techniques[t];
		// (R11, the user's issue 31) Red Alert 3 marks the selection outline while it draws the solid bins (InGame.scrape:
		// UnitOutline* / StructureOutline*); a part whose pass blends goes into the Transparent bin (its outlined objects'
		// transparent parts drawn on their own, renderTransparentOutlineObjects) and a mesh with a sort level into the
		// StaticSort bins, drawn after the outline: neither is outlined (the rotors' blur, the Mirage tank's lightning).
		// The pass's blending with the mesh's constants and the effect's defaults (OpacityOverride 1)
		{
			Registers regs;
			regs.reset(*part.effect);
			for (const Sage::ShaderConstant &k : part.mesh.constants)
				if (k.kind != Sage::ShaderConstant::TEXTURE)
					setConstant(regs, *part.effect, k);
			part.outlined = part.mesh.sortLevel == 0 && !part.blended &&
			                evalState(part.technique->passes[0], "AlphaBlendEnable", regs, 0) == 0;
		}
		if (!partsLog.empty())
		{
			say("parts %s outlined %d", partsLog.c_str(), part.outlined ? 1 : 0);
			part.logged = true;
		}
		if (part.mesh.vertexCount > 65535)
			continue;   // 16-bit indices are enough for every RA3 mesh seen so far
		for (uint32_t v : part.mesh.indices)
			part.indices.push_back((uint16_t)v);
		// bounds in model space (a skinned mesh's bounds are in model space, others in their pivot's)
		const Mat w = part.mesh.element('i') || part.bone >= rest.size() ? Mat::identity() : toMat(rest[part.bone]);
		for (int k = 0; k < 8 && !part.blended && !part.flash && !part.hidden; ++k)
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
		// (1.1) the effect's textures the mesh does not give (none, or one not in the data) and the engine does not bind
		std::string untextured;
		for (unsigned t = 0; t < part.effect->samplerCount; ++t)
		{
			const RA3FX::Sampler &sm = part.effect->samplers[t];
			if (sm.bind || !sm.texture)
				continue;
			const Sage::ShaderConstant *k = nullptr;
			for (const Sage::ShaderConstant &c : part.mesh.constants)
				if (_stricmp(c.name.c_str(), sm.texture) == 0)
					k = &c;
			if (!k || k->kind != Sage::ShaderConstant::TEXTURE)
				untextured += std::string(" ") + sm.texture + " (none)";
			else if (!k->texture)
				untextured += std::string(" ") + sm.texture + " (not in the data)";
		}
		say("part %s: %s/%s, %u vertices, %u triangles, bone %u%s%s%s%s", s.object->name, part.effect->name,
		    part.technique->name, part.mesh.vertexCount, (unsigned)part.indices.size() / 3, part.bone,
		    part.mesh.element('i') ? ", skinned" : "", part.flash ? ", muzzle flash" : "",
		    untextured.empty() ? "" : "; no texture:", untextured.c_str());
		im.parts.push_back(part);
	}
	// Precompute stable sortLevel draw order (0..32) so StaticSort parts draw in ascending SortLevel order (0x009CB080)
	im.partDrawOrder.resize(im.parts.size());
	for (size_t i = 0; i < im.parts.size(); ++i)
		im.partDrawOrder[i] = i;
	std::stable_sort(im.partDrawOrder.begin(), im.partDrawOrder.end(), [&](size_t a, size_t b) {
		return im.parts[a].mesh.sortLevel < im.parts[b].mesh.sortLevel;
	});
	// If the model has no opaque unhidden parts (e.g. an all-blended FX model like JUEGG / SCMOVEHINT), take bounds from blended parts
	if (lo[0] > hi[0] && !im.parts.empty())
	{
		for (const Part &part : im.parts)
		{
			if (part.flash || part.hidden)
				continue;
			const Mat w = part.mesh.element('i') || part.bone >= rest.size() ? Mat::identity() : toMat(rest[part.bone]);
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
		}
	}
	// Fallback bounds from W3DCollisionBox sub-objects (e.g. *_COL collision-only containers)
	if (lo[0] > hi[0] && !im.collisionBoxes.empty())
	{
		for (int passJoypad = 0; passJoypad < 2 && lo[0] > hi[0]; ++passJoypad)
		{
			for (const Model::CollisionBox &cb : im.collisionBoxes)
			{
				if (passJoypad == 0 && cb.joypadPickingOnly)
					continue;
				const Mat w = cb.bone >= rest.size() ? Mat::identity() : toMat(rest[cb.bone]);
				for (int k = 0; k < 8; ++k)
				{
					const float p[3] = {cb.center[0] + (k & 1 ? cb.extent[0] : -cb.extent[0]),
					                    cb.center[1] + (k & 2 ? cb.extent[1] : -cb.extent[1]),
					                    cb.center[2] + (k & 4 ? cb.extent[2] : -cb.extent[2])};
					for (int j = 0; j < 3; ++j)
					{
						const float q = p[0] * w.m[0][j] + p[1] * w.m[1][j] + p[2] * w.m[2][j] + w.m[3][j];
						lo[j] = q < lo[j] ? q : lo[j];
						hi[j] = q > hi[j] ? q : hi[j];
					}
				}
			}
		}
	}
	// (2026-10-28) a model of bones only (the buildings' and vehicles' *_FX models: where their damage's smoke and fire
	// go, ParticleSysBone): kept, nothing drawn; its bounds are its bones'. GGC_RA3_PSB_OLD=1: left out as before (what
	// goes on its bones at the object's origin)
	static const bool bonesOnlyOld = getenv("GGC_RA3_PSB_OLD") && getenv("GGC_RA3_PSB_OLD")[0] == '1';
	if (im.parts.empty() && im.hierarchy.size() > 1 && !bonesOnlyOld)
	{
		for (const Xform &x : rest)
			for (int j = 0; j < 3; ++j)
			{
				lo[j] = std::min(lo[j], x.t[j]);
				hi[j] = std::max(hi[j], x.t[j]);
			}
		say("%s: bones only, %u pivots", c.name, (unsigned)im.hierarchy.size());
	}
	else if (im.parts.empty() && im.collisionBoxes.empty())
	{
		say("%s: nothing to draw", c.name);
		delete m->impl;
		m->impl = nullptr;
		return nullptr;
	}
	if (lo[0] > hi[0])
		for (int j = 0; j < 3; ++j)
			lo[j] = hi[j] = 0;
	for (int j = 0; j < 3; ++j)
	{
		m->center[j] = (lo[j] + hi[j]) / 2;
		m->extent[j] = (hi[j] - lo[j]) / 2 > 0.5f ? (hi[j] - lo[j]) / 2 : 0.5f;
	}
	m->radius = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2]));
	if (m->radius < 1)
		m->radius = 1;
	// Compute W3D ObjSpaceRadius (+112, read by 0x00527650 ScaleBoneByRadius): union of sub-mesh bounding spheres
	float maxSphereR = 0.0f;
	for (int passBlend = 0; passBlend < 2 && maxSphereR <= 0.0f; ++passBlend)
	{
		for (const Part &part : im.parts)
		{
			if (part.flash || part.hidden || (passBlend == 0 && part.blended))
				continue;
			if (part.mesh.sphereRadius <= 0.0f)
				continue;
			const Mat w = part.mesh.element('i') || part.bone >= rest.size() ? Mat::identity() : toMat(rest[part.bone]);
			const float *sc = part.mesh.sphereCenter;
			float wc[3];
			for (int j = 0; j < 3; ++j)
				wc[j] = sc[0] * w.m[0][j] + sc[1] * w.m[1][j] + sc[2] * w.m[2][j] + w.m[3][j];
			const float dx = wc[0] - m->center[0], dy = wc[1] - m->center[1], dz = wc[2] - m->center[2];
			const float r = sqrtf(dx * dx + dy * dy + dz * dz) + part.mesh.sphereRadius;
			if (r > maxSphereR)
				maxSphereR = r;
		}
	}
	m->sphereRadius = maxSphereR >= 1.0f ? maxSphereR : m->radius;
	say("%s: %u parts, %u pivots, centre %.1f %.1f %.1f, radius %.1f", c.name, (unsigned)im.parts.size(),
	    (unsigned)im.hierarchy.size(), m->center[0], m->center[1], m->center[2], m->radius);
	return m.release();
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

// (R10.19) the point lights of this frame (setPointLights); the model being drawn: its sphere (draw)
std::vector<PointLight> g_pointLights;
float g_lightFocus[3] = {0, 0, 0};
float g_lightFocusRadius = 0;
unsigned g_litDraws = 0, g_litMost = 0, g_lightableDraws = 0;    // (GGC_RA3_POINTLIGHTS=log)

/// the point lights that reach the sphere, the strongest there first, into Sas.PointLight[*] (SasPointLight: Color,
/// Position, Range_Inner_Outer, a register each) and Sas.NumPointLights
void applyPointLights(Registers &regs, const RA3FX::Effect &e, const float center[3], float radius)
{
	static const bool off = getenv("GGC_RA3_POINTLIGHTS") && getenv("GGC_RA3_POINTLIGHTS")[0] == '0';
	const RA3FX::Param *array = findParam(e, nullptr, "Sas.PointLight[*]", nullptr);
	const RA3FX::Param *count = findParam(e, nullptr, "Sas.NumPointLights", nullptr);
	const bool allowFixedPointLights = cc3TiberiumRenderOn();
	if (!array || (!count && !allowFixedPointLights))
		return;
	++g_lightableDraws;
	unsigned most = array->array ? array->array : 1;
	most = std::min(most, array->regs / 3);
	if (allowFixedPointLights && !count)
	{
		const float zero4[4] = {0, 0, 0, 0};
		for (unsigned k = 0; k < most; ++k)
		{
			if (float *c = regs.at(array->reg + 3 * k))
				memcpy(c, zero4, 12);
			if (float *r = regs.at(array->reg + 3 * k + 2))
				memcpy(r, zero4, 8);
		}
	}
	unsigned n = 0;
	if (!off && most && !g_pointLights.empty())
	{
		struct Pick
		{
			float score;
			const PointLight *light;
		};
		Pick picks[16];
		unsigned picked = 0;
		most = std::min(most, 16u);
		for (const PointLight &l : g_pointLights)
		{
			const float dx = l.position[0] - center[0], dy = l.position[1] - center[1], dz = l.position[2] - center[2];
			const float d = sqrtf(dx * dx + dy * dy + dz * dz), reach = l.outer + radius;
			if (d >= reach)
				continue;
			const float score = (l.color[0] + l.color[1] + l.color[2]) * (1.0f - d / reach);
			if (picked < most)
				picks[picked++] = {score, &l};
			else
			{
				unsigned weakest = 0;
				for (unsigned k = 1; k < picked; ++k)
					if (picks[k].score < picks[weakest].score)
						weakest = k;
				if (score > picks[weakest].score)
					picks[weakest] = {score, &l};
			}
		}
		for (unsigned k = 0; k < picked; ++k)
		{
			const PointLight &l = *picks[k].light;
			const float range[4] = {l.inner, std::max(l.outer, l.inner + 0.01f), 0, 0};
			if (float *c = regs.at(array->reg + 3 * k))
				memcpy(c, l.color, 12);
			if (float *p = regs.at(array->reg + 3 * k + 1))
				memcpy(p, l.position, 12);
			if (float *r = regs.at(array->reg + 3 * k + 2))
				memcpy(r, range, 8);
		}
		n = picked;
	}
	if (n)
	{
		++g_litDraws;
		g_litMost = std::max(g_litMost, n);
	}
	regs.setScalar(count, (float)n);
}

// The camera, the time, and the map's lights and cloud layer (Environment): the parameters every
// effect gets from the engine. Returns whether the cloud layer is on (its texture is then bound).
bool applyEnvironment(Registers &regs, const RA3FX::Effect &e, const View &view, bool terrainLights)
{
	regs.setMatrix(findParam(e, nullptr, "Sas.Camera.WorldToProjection", nullptr), view.viewProj, 4);
	regs.set(findParam(e, nullptr, "Sas.Camera.Position", nullptr), view.eye, 3);
	regs.setScalar(findParam(e, nullptr, nullptr, "Time"), view.time);
	regs.setScalar(findParam(e, nullptr, "Sas.HasShadow", nullptr), g_shadowOn ? 1.0f : 0.0f);
	if (g_shadowOn)
	{
		// ShadowMap.fxh: CalculateShadowMapTexCoord, shadow() (four texels from Zero_Zero_OneOverMapSize...)
		regs.setMatrix(findParam(e, nullptr, "Sas.Shadow[0].WorldToShadow", nullptr), g_shadow.worldToShadow, 4);
		const float texel = 1.0f / (float)g_shadow.size;
		const float step[4] = {0, 0, texel, texel};
		regs.set(findParam(e, nullptr, "Sas.Shadow[0].Zero_Zero_OneOverMapSize_OneOverMapSize", nullptr), step, 4);
		// (0.6) Command & Conquer 3 / Kane's Wrath: the ShadowSetup struct as a whole (WorldToShadow, then the texel
		// step), NumShadows
		if (const RA3FX::Param *setup = findParam(e, nullptr, "Sas.Shadow[0]", nullptr))
		{
			regs.setMatrix(setup, g_shadow.worldToShadow, 4);
			if (setup->regs > 4)
				if (float *r = regs.at(setup->reg + 4))
					memcpy(r, step, 16);
		}
	}
	regs.setScalar(findParam(e, nullptr, "Sas.NumShadows", nullptr), g_shadowOn ? 1.0f : 0.0f);
	regs.setScalar(findParam(e, nullptr, "Sas.NumPointLights", nullptr), 0);
	const Environment &env = g_environment;
	const W3DWorldExtension &world = W3DWorldExtension::get();
	const bool useTerrainGamma = terrainLights && env.terrainGamma.count > 0 && world.usesTerrainGammaLightsForEffect(&e);
	const Lights &lights = !terrainLights ? env.objects : (useTerrainGamma ? env.terrainGamma : env.terrain);
	if (lights.count)
	{
		regs.set(findParam(e, nullptr, "Sas.AmbientLight[0].Color", nullptr), lights.ambient, 3);
		// (0.6) Command & Conquer 3 / Kane's Wrath: AmbientLightColor : Ambient (by its semantic); Tiberian Twilight: the
		// lights one by one (Sas.AmbientLight, Sas.DirectionalLight_<n>_Color / _Direction)
		regs.set(findParam(e, nullptr, nullptr, "Ambient"), lights.ambient, 3);
		regs.set(findParam(e, nullptr, "Sas.AmbientLight", nullptr), lights.ambient, 3);
		for (unsigned i = 0; i < 3; ++i)
		{
			const bool on = i < lights.count;
			char name[48];
			snprintf(name, sizeof(name), "Sas.DirectionalLight_%u_Color", i);
			const float color[4] = {on ? lights.color[i][0] : 0.0f, on ? lights.color[i][1] : 0.0f, on ? lights.color[i][2] : 0.0f, 1.0f};
			regs.set(findParam(e, nullptr, name, nullptr), color, 4);
			snprintf(name, sizeof(name), "Sas.DirectionalLight_%u_Direction", i);
			const float direction[4] = {on ? lights.direction[i][0] : 0.0f, on ? lights.direction[i][1] : 0.0f,
			                            on ? lights.direction[i][2] : 1.0f, 0.0f};
			regs.set(findParam(e, nullptr, name, nullptr), direction, 4);
		}
		if (const RA3FX::Param *dl = findParam(e, nullptr, "Sas.DirectionalLight[*]", nullptr))
		{
			// SasDirectionalLight { float3 Color; float3 Direction; }: a register each
			const unsigned count = dl->array ? dl->array : 1;
			for (unsigned i = 0; i < count && 2 * i + 1 < dl->regs; ++i)
			{
				const float off[3] = {0, 0, 1};
				const float black[3] = {0, 0, 0};
				const bool on = i < lights.count && i < 3;
				if (float *c = regs.at(dl->reg + 2 * i))
					memcpy(c, on ? lights.color[i] : black, 12);
				if (float *d = regs.at(dl->reg + 2 * i + 1))
					memcpy(d, on ? lights.direction[i] : off, 12);
			}
		}
	}
	if (g_shroudTexture)
		regs.set(findParam(e, nullptr, "Terrain.Shroud", nullptr), g_shroud, 4);
	// (0.6) Command & Conquer 3 / Kane's Wrath: whether an object is under the shroud is the shader's to look up per
	// pixel (OBJECTSHROUD_PARTIAL_CLEAR 2: the shroud texture; OBJECTSHROUD_CLEAR 1 without one); the Scrin's pulse
	// (their effects' own preview formula: 4 (sin(2 Time) + 1.5))
	regs.setScalar(findParam(e, nullptr, "Terrain.Shroud.ObjectShroudStatus", nullptr), g_shroudTexture ? 2.0f : 1.0f);
	if (const float *noCloud = world.getTerrainNoCloudMultiplier())
		regs.set(findParam(e, nullptr, "Terrain.Cloud.NoCloudMultiplier", nullptr), noCloud, 3);
	regs.setScalar(findParam(e, nullptr, "WW3D.AlienPulseFactor", nullptr), 4.0f * (sinf(view.time * 2.0f) + 1.5f));
	const bool cloudOn = env.cloudTexture && lights.count && lights.direction[0][2] > 0.05f;
	if (cloudOn)
		if (const RA3FX::Param *cloud = findParam(e, nullptr, "Terrain.Cloud", nullptr))
		{
			// CloudSetup: the cloud shadow at a point is the cloud texture where the ray towards
			// light 0 meets the cloud layer (Common.fxh, CalculateCloudTexCoord)
			const float s = env.cloudScale, *l = lights.direction[0];
			const float multiplier[4] = {s, s, s * l[0] / l[2], s * l[1] / l[2]};
			float offset[4] = {env.cloudSpeed[0] * view.time, env.cloudSpeed[1] * view.time, 0, 0};
			offset[0] -= floorf(offset[0]);
			offset[1] -= floorf(offset[1]);
			if (float *r = regs.at(cloud->reg))
				memcpy(r, multiplier, 16);
			if (cloud->regs > 1)
				if (float *r = regs.at(cloud->reg + 1))
					memcpy(r, offset, 8);
		}

	return cloudOn;
}

/// a texture the engine binds (by the sampler's SasBindAddress), or 0; the environment cube map
/// turned into light space (see lightSpaceCube) by light 0 of the lights in use
VK8_Texture environmentTexture(const char *bind, bool cloudOn, bool terrainLights)
{
	const Environment &env = g_environment;
	if (!bind)
		return 0;
	if (strcmp(bind, "Objects.LightSpaceEnvironmentMap") == 0)
	{
		const Lights &l = terrainLights ? env.terrain : env.objects;
		return l.count ? lightSpaceCube(env.environmentMap, l.direction[0]) : texture(env.environmentMap);
	}
	static const bool cc3WaterOld = getenv("GGC_CC3_WATER_RENDER_OLD") && getenv("GGC_CC3_WATER_RENDER_OLD")[0] == '1';
	if (!cc3WaterOld && strcmp(bind, "Terrain.EnvironmentTexture") == 0)
	{
		const VK8_Texture cube = texture(env.environmentMap);
		return cube ? cube : blackCubeTexture();
	}
	if (strcmp(bind, "Terrain.Shroud.Texture") == 0)
		return g_shroudTexture;
	if (strcmp(bind, "Sas.Shadow[0].ShadowMap") == 0)
		return g_shadowOn ? g_shadow.map : 0;
	// (R10.15) the effects' own textures the engine binds (WW3D.FX...: the frozen look's ice normals FXDistortionFractal,
	// the Iron Curtain's FXIronCurtain, the Chronal Rift's FXChronoRift, the Tesla look's FXLightningTeslaHit, the
	// Japanese build-up's FXJapanBuildMask): the game's Texture of that name, or of that name and 01
	if (strncmp(bind, "WW3D.FX", 7) == 0)
	{
		auto it = g_fxTextures.find(bind);
		if (it == g_fxTextures.end())
		{
			const std::string name = bind + 5;
			const Sage::Asset *a = SageAssetManager::findAny("Texture", name.c_str());
			if (!a)
				a = SageAssetManager::findAny("Texture", (name + "01").c_str());
			say("%s: %s", bind, a ? a->name : "no such texture");
			it = g_fxTextures.emplace(bind, a).first;
		}
		return it->second ? texture(it->second) : 0;
	}
	if (strcmp(bind, "Terrain.DepthLutTexture") == 0 || strcmp(bind, "Water.DepthLutTexture") == 0 ||
	    strcmp(bind, "Water.CausticsTexture") == 0)
	{
		auto it = g_fxTextures.find(bind);
		if (it == g_fxTextures.end())
		{
			const char *name = strcmp(bind, "Water.CausticsTexture") == 0 ? "FXCaustics" : "FXDepthLut";
			const Sage::Asset *a = SageAssetManager::findAny("Texture", name);
			say("%s: %s", bind, a ? a->name : "no such texture");
			it = g_fxTextures.emplace(bind, a).first;
		}
		return it->second ? texture(it->second) : 0;
	}
	return strcmp(bind, "Terrain.Cloud.Texture") == 0 ? (cloudOn ? texture(env.cloudTexture) : 0)
	     : strcmp(bind, "Terrain.MacroTexture") == 0 ? texture(env.macroTexture) : 0;
}

// the render states of a pass, evaluated with the current parameter values
void passStates(const RA3FX::Effect &e, const RA3FX::Pass &pass, Registers &regs, VK8_RenderState &rs)
{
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
		Bool customGammaOut = FALSE;
		if (!g_intoDepthTarget && !g_intoLinearTarget &&
		    W3DWorldExtension::get().overridesPassGammaOutput(&e, g_gammaOut ? TRUE : FALSE, customGammaOut))
		{
			at[3] = customGammaOut ? 1.0f : 0.0f;
		}
		else
		{
			// (R3.12) what is added onto the scene (DestBlend One: glows, caustics, additive particles) stays linear: Red
			// Alert 3 adds linear colours; added after the conversion to gamma space they came out far too bright
			const bool additive = rs.alphaBlendEnable && rs.destBlend == 2;
			// (R11) into a scene of floats in linear colours (Red Alert 3's HDR frame target): everything linear, blended in
			// linear space, the grade turns it into the screen's colours
			const bool linearScene = g_sceneLinear && !g_intoTarget;
			at[3] = g_gammaOut && !g_intoDepthTarget && !g_intoLinearTarget && !linearScene && !additive ? 1.0f : 0.0f;
		}
	}
}

void drawPart(const Part &part, const RA3FX::Technique &technique, const std::vector<Xform> &pivots, const View &view,
              unsigned teamRGB, const DrawOptions *options, const RA3FX::Effect *effect = nullptr, unsigned passIndex = 0,
              float scale = 1.0f, const std::vector<Sage::ShaderConstant> *constants = nullptr)
{
	const std::vector<TextureSwap> *swaps = options ? options->textures : nullptr;
	const RA3FX::Effect &e = effect ? *effect : *part.effect;
	if (passIndex >= technique.passCount)
		return;
	const RA3FX::Pass &pass = technique.passes[passIndex];
	const bool skinned = part.mesh.element('i') != nullptr;

	Registers regs;
	regs.reset(e);
	// RAU 1.0 E2: W3DMesh::render (0x009B9820) -> uploadSkinningPalette (0x009B2030) sets Skeleton.NumJointsPerVertex
	// (dword_D1B0B8, 0x009B6F60) to 2 whenever the W3DMesh carries 2-bone vertex weights (w0 + p1/n1 in RA3/Uprising).
	const bool twoBones = part.mesh.element('w') != nullptr && (otherGame() || part.mesh.element('p', 1) != nullptr);
	regs.setScalar(findParam(e, nullptr, "Sas.Skeleton.NumJointsPerVertex", nullptr),
	               !skinned ? 0.0f : twoBones ? 2.0f : 1.0f);
	const bool cloudOn = applyEnvironment(regs, e, view, false);
	// (R10.19) the point lights that reach the model
	if (!g_pointLights.empty())
		applyPointLights(regs, e, g_lightFocus, g_lightFocusRadius);

	if (part.logged && part.loggedTeams.insert(teamRGB).second)
		say("parts %s drawn with team colour %06X", part.subObject.c_str(), teamRGB & 0xFFFFFFu);
	// team colour
	const float team[3] = {((teamRGB >> 16) & 255) / 255.0f, ((teamRGB >> 8) & 255) / 255.0f, (teamRGB & 255) / 255.0f};
	regs.set(findParam(e, nullptr, "WW3D.RecolorColor[0]", nullptr), team, 3);
	regs.setScalar(findParam(e, nullptr, "WW3D.HasRecolorColors", nullptr), teamRGB & NO_TEAM_COLOR ? 0 : 1);
	regs.setScalar(findParam(e, nullptr, "WW3D.NumRecolorColors", nullptr), teamRGB & NO_TEAM_COLOR ? 0 : 1);   // (0.6: Command & Conquer 3's)
	regs.set(findParam(e, nullptr, "WW3D.RecolorSecondaryColor[0]", nullptr), team, 3);   // (Tiberian Twilight's: the same)
	// (R7.8) tinted (the effects' own TintColor; their OpacityOverride is left alone: some of their shaders mix the
	// damaged texture in by it)
	const bool seeThrough = options && options->opacity < 0.999f;
	if (options)
		regs.set(findParam(e, "TintColor", nullptr, nullptr), options->tint, 3);
	// (V4, step 4) a see-through model's effects that fade by WW3D.OpacityOverride (FXLightning: its colour times it, the
	// Chronosphere's sphere fading out, SlowDeath Fade): its opacity. Only while it is see-through (else as before)
	if (seeThrough)
		regs.setScalar(findParam(e, nullptr, "WW3D.OpacityOverride", nullptr), options->opacity);

	// transforms: a non-skinned mesh uses the pivot it hangs off (World); a skinned mesh
	// picks a pivot per vertex through its bone palette, each one uploaded as
	// quaternion + translation (w = visibility)
	const Xform &own = part.bone < pivots.size() ? pivots[part.bone] : pivots[0];
	// (2026-10-29, test4) a DefaultW3D part (the effects' meshes) whose pivot is partly visible (its animation's Visibility
	// channel: the Iron Curtain's sphere fading out over its 2.5 s) is drawn that see-through (WW3D.OpacityOverride: its
	// pass then blends by it); hidden only when it is gone. The other effects' parts: hidden below half, as before.
	// GGC_RA3_VISIBILITY_OLD=1: all as before
	static const bool visibilityOld = getenv("GGC_RA3_VISIBILITY_OLD") && getenv("GGC_RA3_VISIBILITY_OLD")[0] == '1';
	static const bool japanPlatOld = getenv("GGC_RA3_JAPAN_WATER_PLATFORM_OLD") && getenv("GGC_RA3_JAPAN_WATER_PLATFORM_OLD")[0] == '1';
	const bool japanBuildupFade = !japanPlatOld && e.name &&
		(strcmp(e.name, "BuildingsJapanBuildup") == 0 || strcmp(e.name, "BasicW3DHolographic") == 0);
	const RA3FX::Param *opacityParam = findParam(e, nullptr, "WW3D.OpacityOverride", nullptr);
	const bool fades = !visibilityOld && !skinned &&
		(opacityParam != nullptr || (e.name && (strcmp(e.name, "DefaultW3D") == 0 || japanBuildupFade)));
	const bool treadEffect = e.name && strstr(e.name, "Tread") != nullptr;
	if (fades && opacityParam != nullptr && own.visibility > 0.001f && own.visibility < 0.999f)
		regs.setScalar(opacityParam, own.visibility * (seeThrough ? options->opacity : 1.0f));
	const float visCutoff = (fades || (!japanPlatOld && e.name && strncmp(e.name, "BuildingsJapan", 14) == 0)) ? 0.001f : 0.5f;
	if (!skinned && !treadEffect && own.visibility < visCutoff)
	{
		if (part.logged && part.hiddenLogged++ % 300 == 0)
			say("parts %s not drawn: its pivot %u is hidden (%u times)", part.subObject.c_str(), part.bone, part.hiddenLogged);
		return;
	}
	Mat world = toMat(own);
	// OpenCNC (AssetTypeW3D.xsd, MeshInstance::Render 0x009B9820 + Matrix3D::Obj_Look_At 0x009AD870):
	// GeometryType == 2 (CameraAligned) & GeometryType == 3 (CameraOriented, e.g. JUEGG Empire Nanocore holograms, flares)
	if (!skinned && (part.mesh.geometryType == 2 || part.mesh.geometryType == 3))
	{
		const float pos[3] = {world.m[3][0], world.m[3][1], world.m[3][2]};
		float dir[3];
		if (part.mesh.geometryType == 2 && view.hasCameraMatrices)
		{
			// ViewInverse.row[2] (camera +Z axis in world space, pointing toward camera plane)
			dir[0] = view.viewMat.m[0][2];
			dir[1] = view.viewMat.m[1][2];
			dir[2] = view.viewMat.m[2][2];
		}
		else
		{
			// CameraOriented: target = ViewInverse.row[3] = view.eye
			dir[0] = view.eye[0] - pos[0];
			dir[1] = view.eye[1] - pos[1];
			dir[2] = view.eye[2] - pos[2];
		}
		const float dx = dir[0], dy = dir[1], dz = dir[2];
		const float d3 = sqrtf(dx * dx + dy * dy + dz * dz);
		const float d2 = sqrtf(dx * dx + dy * dy);
		const float cosPitch = d3 > 0.0f ? (d2 / d3) : 1.0f;
		const float sinPitch = d3 > 0.0f ? (dz / d3) : 0.0f;
		const float cosYaw = d2 > 0.0f ? (dx / d2) : 1.0f;
		const float sinYaw = d2 > 0.0f ? (dy / d2) : 0.0f;
		world = Mat::identity();
		world.m[0][0] = cosYaw * cosPitch;
		world.m[0][1] = sinYaw * cosPitch;
		world.m[0][2] = sinPitch;
		world.m[1][0] = -sinYaw;
		world.m[1][1] = cosYaw;
		world.m[1][2] = 0.0f;
		world.m[2][0] = -cosYaw * sinPitch;
		world.m[2][1] = -sinYaw * sinPitch;
		world.m[2][2] = cosPitch;
		world.m[3][0] = pos[0];
		world.m[3][1] = pos[1];
		world.m[3][2] = pos[2];
	}
	// (R10.18) a part drawn bigger or smaller about its pivot (the Athena's shield dome, its size the shield's)
	if (scale != 1.0f && !skinned)
		for (int r = 0; r < 3; ++r)
			for (int c = 0; c < 3; ++c)
				world.m[r][c] *= scale;
	// (V3) along each axis (a model particle's size)
	if (options && !skinned && (options->axisScale[0] != 1.0f || options->axisScale[1] != 1.0f || options->axisScale[2] != 1.0f))
		for (int r = 0; r < 3; ++r)
			for (int c = 0; c < 3; ++c)
				world.m[r][c] *= options->axisScale[r];
	regs.setMatrix(findParam(e, nullptr, nullptr, "World"), world, 3);
	// (GGC_RA3_PARTS) where a logged part is drawn: when its size changes, and every 300th time
	if (part.logged && (part.drawsLogged++ % 300 == 0 || fabsf(scale - part.scaleLogged) > 0.05f))
	{
		say("parts %s world %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f | %.1f %.1f %.1f (scale %.3f, pivot %u q %.3f %.3f %.3f %.3f, draw %u)",
		    part.subObject.c_str(), world.m[0][0], world.m[0][1], world.m[0][2], world.m[1][0], world.m[1][1], world.m[1][2],
		    world.m[2][0], world.m[2][1], world.m[2][2], world.m[3][0], world.m[3][1], world.m[3][2], scale, part.bone,
		    own.q[0], own.q[1], own.q[2], own.q[3], part.drawsLogged);
		part.scaleLogged = scale;
	}
	// (multi-game 1.3.15) Command & Conquer 3's, Kane's Wrath's and Tiberian Twilight's effects that take the whole
	// transform (WorldViewProjection: the Scrin's force field, AlienShield.fx) and the camera's place (ViewInverse: its
	// last row); Red Alert 3's and Uprising's meshes as they were
	const Sage::Game game = Sage::currentGame();
	const bool tiberium = game != Sage::Game::RedAlert3 && game != Sage::Game::Uprising;
	const bool uprising = game == Sage::Game::Uprising;
	const bool cc3TibRender = cc3TiberiumRenderOn();
	if (const RA3FX::Param *wvp = (tiberium || uprising) ? findParam(e, nullptr, nullptr, "WorldViewProjection") : nullptr)
		regs.setMatrix(wvp, world * view.viewProj, 4);
	if (cc3TibRender)
	{
		if (const RA3FX::Param *wit = findParam(e, nullptr, nullptr, "WorldInverseTranspose"))
		{
			Mat worldInv, worldIT = Mat::identity();
			if (invert(world, worldInv))
			{
				for (int r = 0; r < 4; ++r)
					for (int c = 0; c < 4; ++c)
						worldIT.m[r][c] = worldInv.m[c][r];
			}
			regs.setMatrix(wit, worldIT, (int)wit->regs);
		}
	}
	if (view.hasCameraMatrices)
	{
		if (const RA3FX::Param *vm = findParam(e, nullptr, nullptr, "View"))
			regs.setMatrix(vm, view.viewMat, (int)vm->regs);
		if (const RA3FX::Param *pm = findParam(e, nullptr, nullptr, "Projection"))
			regs.setMatrix(pm, view.proj, 4);
		if (const RA3FX::Param *pi = findParam(e, nullptr, nullptr, "ProjectionInverse"))
		{
			Mat projInv;
			if (invert(view.proj, projInv))
				regs.setMatrix(pi, projInv, 4);
		}
	}
	if (const RA3FX::Param *vi = (tiberium || uprising) ? findParam(e, nullptr, nullptr, "ViewInverse") : nullptr)
	{
		Mat camera = Mat::identity();
		if (!((uprising || cc3TibRender) && view.hasCameraMatrices && invert(view.viewMat, camera)))
			for (int k = 0; k < 3; ++k)
				camera.m[3][k] = view.eye[k];
		regs.setMatrix(vi, camera, 3);
	}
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

	// material constants (2026-10-30: a model condition state's material's, instead of the mesh's)
	VK8_ProgramDraw d = {};
	for (const Sage::ShaderConstant &k : constants ? *constants : part.mesh.constants)
	{
		if (k.kind == Sage::ShaderConstant::TEXTURE)
		{
			const Sage::Asset *tex = k.texture;
			if (swaps && tex)
				for (const TextureSwap &sw : *swaps)
					if (sw.original == tex->instanceId && sw.replacement)
						tex = sw.replacement;
			for (unsigned s = 0; s < e.samplerCount; ++s)
				if (e.samplers[s].texture && _stricmp(e.samplers[s].texture, k.name.c_str()) == 0)
					d.samplers[e.samplers[s].binding - 1].texture = texture(tex);
			continue;
		}
		setConstant(regs, e, k);
	}
	for (unsigned s = 0; s < e.samplerCount; ++s)
	{
		VK8_ProgramSampler &ps = d.samplers[e.samplers[s].binding - 1];
		// textures the engine binds
		if (const VK8_Texture t = environmentTexture(e.samplers[s].bind, cloudOn, false))
			ps.texture = t;
		else if (!ps.texture && view.depthTexture && e.samplers[s].bind && strcmp(e.samplers[s].bind, "WW3D.DepthTexture") == 0)
			ps.texture = view.depthTexture;
		// (1.1) one the mesh does not give, or one not in the data (Kane's Wrath has some): no house colour, a flat
		// normal, no specular; any other white (the default)
		if (!ps.texture && !e.samplers[s].bind && e.samplers[s].texture)
		{
			const char *name = e.samplers[s].texture;
			auto has = [name](const char *what)
			{
				for (const char *p = name; *p; ++p)
					if (_strnicmp(p, what, strlen(what)) == 0)
						return true;
				return false;
			};
			if (has("Recolor") || _strnicmp(name, "HC", 2) == 0)
				ps.texture = solidTexture(0xFF000000u);
			else if (has("Normal") || has("Bump"))
				ps.texture = solidTexture(0xFF8080FFu);
			else if (has("Spec"))
				ps.texture = solidTexture(0xFF000000u);
		}
		ps.addressU = e.samplers[s].addressU;
		ps.addressV = e.samplers[s].addressV;
		ps.addressW = e.samplers[s].addressW;
		ps.minFilter = e.samplers[s].minFilter;
		ps.magFilter = e.samplers[s].magFilter;
		ps.mipFilter = e.samplers[s].mipFilter;
		ps.maxAnisotropy = e.samplers[s].maxAnisotropy;
	}

	// render state
	passStates(e, pass, regs, d.state);
	if (seeThrough && !d.state.alphaBlendEnable)
	{
		// (R7.8) an opaque part of a see-through model: over what is behind it by a constant (the parts that blend
		// already stay as they are)
		const unsigned a = (unsigned)(options->opacity * 255.0f + 0.5f);
		d.state.alphaBlendEnable = true;
		d.state.srcBlend = 14;    // D3DBLEND_BLENDFACTOR
		d.state.destBlend = 15;   // D3DBLEND_INVBLENDFACTOR
		d.state.textureFactor = (a > 255 ? 255u : a) << 24 | 0xFFFFFFu;
	}

	// (R10.4) the outlines' marks: over the part's own pixels (as it was drawn: the same shaders, the same depth), the
	// stencil only
	if (g_outlineMark)
	{
		d.state.colorWriteMask = 0;
		d.state.alphaBlendEnable = 0;
		d.state.zEnable = 1;
		d.state.zWriteEnable = 0;
		d.state.zFunc = 4;            // D3DCMP_LESSEQUAL
		d.state.stencilEnable = 1;
		d.state.stencilFunc = 8;      // D3DCMP_ALWAYS
		d.state.stencilFail = d.state.stencilZFail = 1;   // D3DSTENCILOP_KEEP
		d.state.stencilPass = 3;      // D3DSTENCILOP_REPLACE
		d.state.stencilRef = g_outlineMark;
		d.state.stencilMask = 0xFF;
		d.state.stencilWriteMask = VK8_OUTLINE_MASK;
	}

	// shaders
	const unsigned vs = pick(pass.vs, regs), ps = pick(pass.ps, regs);
	// (R10.15) GGC_RA3_OVERRIDE_LOG=1: what an override draws a part with, once each
	static const bool overrideLog = getenv("GGC_RA3_OVERRIDE_LOG") && getenv("GGC_RA3_OVERRIDE_LOG")[0] == '1';
	if (overrideLog && effect)
	{
		static std::set<std::string> logged;
		const std::string key = part.subObject + "/" + e.name + "/" + std::to_string(passIndex);
		if (logged.insert(key).second)
			say("override: %s drawn with %s %s pass %u: shaders %u %u of %u%s", part.subObject.c_str(), e.name, technique.name,
			    passIndex, vs, ps, e.shaderCount, vs < e.shaderCount && ps < e.shaderCount && !program(e, vs, ps) ? ", no program" : "");
	}
	if (vs >= e.shaderCount || ps >= e.shaderCount)
		return;
	d.program = program(e, vs, ps);
	if (!d.program)
		return;

	// vertex layout
	const RA3FX::Shader &v = e.shaders[vs];
	bool hasPos0At0 = false, hasNorm0At2 = false, hasLoc1 = false, hasLoc3 = false;
	for (unsigned i = 0; i < v.inputCount; ++i)
	{
		if (v.inputs[i].location == 1) hasLoc1 = true;
		if (v.inputs[i].location == 3) hasLoc3 = true;
		if (v.inputs[i].location == 0 && strcmp(v.inputs[i].semantic, "POSITION0") == 0) hasPos0At0 = true;
		if (v.inputs[i].location == 2 && strcmp(v.inputs[i].semantic, "NORMAL0") == 0) hasNorm0At2 = true;
		unsigned index = 0;
		const char *usage = semanticUsage(v.inputs[i].semantic, index);
		const Sage::VertexElement *el = usage ? part.mesh.element(usage[0], index) : nullptr;
		if (el && d.attributeCount < VK8_MAX_PROGRAM_ATTRIBUTES)
		{
			VK8_ProgramAttribute &a = d.attributes[d.attributeCount++];
			a.location = v.inputs[i].location;
			a.offset = el->offset;
			a.format = el->kind == Sage::VertexElement::F32 ? el->count
			         : el->kind == Sage::VertexElement::U8N ? VK8_ATTR_UBYTE4N
			         : el->kind == Sage::VertexElement::D3DCOLOR ? VK8_ATTR_D3DCOLOR : VK8_ATTR_UBYTE4;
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
	// SPIR-V 2-bone skinning shaders (e.g. Infantry_spv2, Objects*_spv*) declare in.var.POSITION0 as float3[2] (locations 0, 1)
	// and in.var.NORMAL0 as float3[2] (locations 2, 3), while VertexInput metadata only lists element [0]. Bind p1/n1 (falling
	// back to p0/n0) to locations 1 and 3 so 2-bone weighted sub-parts (e.g. Soviet Flak Trooper's Flak Cannon) do not collapse.
	static const bool skin2Old = getenv("GGC_RA3_SKIN2_PARITY_OLD") && getenv("GGC_RA3_SKIN2_PARITY_OLD")[0] == '1';
	if (!skin2Old && skinned && hasPos0At0 && hasNorm0At2)
	{
		auto bindSecondSlot = [&](char usageChar, unsigned loc)
		{
			const Sage::VertexElement *el = part.mesh.element(usageChar, 1);
			if (!el)
				el = part.mesh.element(usageChar, 0);
			if (el && d.attributeCount < VK8_MAX_PROGRAM_ATTRIBUTES)
			{
				VK8_ProgramAttribute &a = d.attributes[d.attributeCount++];
				a.location = loc;
				a.offset = el->offset;
				a.format = el->kind == Sage::VertexElement::F32 ? el->count
				         : el->kind == Sage::VertexElement::U8N ? VK8_ATTR_UBYTE4N
				         : el->kind == Sage::VertexElement::D3DCOLOR ? VK8_ATTR_D3DCOLOR : VK8_ATTR_UBYTE4;
			}
		};
		if (!hasLoc1)
			bindSecondSlot('p', 1);
		if (!hasLoc3)
			bindSecondSlot('n', 3);
	}
	d.topology = VK8_TOPOLOGY_TRIANGLE_LIST;
	d.stride = part.mesh.stride;
	d.vertices = part.mesh.vertices;
	d.vertexCount = part.mesh.vertexCount;
	d.indices = part.indices.data();
	d.indexCount = (unsigned)part.indices.size();
	d.indexSize = 2;
	if (!part.vertexBuffer && !part.uploadFailed)
	{
		const size_t vbytes = (size_t)part.mesh.vertexCount * part.mesh.stride;
		const size_t ibytes = part.indices.size() * sizeof(uint16_t);
		part.vertexBuffer = g_api->CreateBuffer(vbytes);
		part.indexBuffer = g_api->CreateBuffer(ibytes);
		if (!part.vertexBuffer || !part.indexBuffer ||
		    !g_api->UploadBuffer(part.vertexBuffer, 0, part.mesh.vertices, vbytes) ||
		    !g_api->UploadBuffer(part.indexBuffer, 0, part.indices.data(), ibytes))
		{
			g_api->DestroyBuffer(part.vertexBuffer);
			g_api->DestroyBuffer(part.indexBuffer);
			part.vertexBuffer = part.indexBuffer = 0;
			part.uploadFailed = true;
		}
	}
	d.vertexBuffer = part.vertexBuffer;
	d.indexBuffer = part.indexBuffer;
	d.registers = regs.r.data();
	d.registerCount = e.registers;
	d.viewport.x = view.x;
	d.viewport.y = view.y;
	d.viewport.width = view.width;
	d.viewport.height = view.height;
	d.viewport.minZ = view.minZ;
	d.viewport.maxZ = view.maxZ;
	if (!g_api->DrawProgram(&d))
	{
		static int reported = 0;
		if (reported++ < 5)
			say("draw of %s failed: %s", part.mesh.asset->name, g_api->LastError());
	}
}

} // namespace

// --- geometry the callers build ------------------------------------------------------------
struct EffectDraw::Impl
{
	const RA3FX::Effect *effect = nullptr;
	const RA3FX::Technique *technique = nullptr;
	Registers regs;
	View view;
	bool cloudOn = false;
	bool terrainLights = false;
	int depthBias = 0;
	bool hasColorWriteOverride = false;
	unsigned colorWriteMask = 15;
	bool hasAlphaTestOverride = false;
	bool alphaTestEnable = false;
	unsigned alphaTestFunc = 7;
	unsigned alphaTestRef = 0x60;
	bool hasStencilOverride = false;
	bool stencilEnable = false;
	unsigned stencilFunc = 8;
	unsigned stencilPassOp = 1;
	unsigned stencilRef = 0;
	unsigned stencilMask = 0xFF;
	unsigned stencilWriteMask = 0xFF;
	VK8_Texture textures[VK8_MAX_PROGRAM_SAMPLERS] = {};
	std::vector<std::pair<std::string, std::array<float, 4>>> inputs;   // values for inputs the vertices lack
};

void setPointLights(const std::vector<PointLight> &lights)
{
	// GGC_RA3_POINTLIGHTS=log: every 60 frames, how many lights there were and how many draws they lit
	static const bool log = getenv("GGC_RA3_POINTLIGHTS") && _stricmp(getenv("GGC_RA3_POINTLIGHTS"), "log") == 0;
	static unsigned frames = 0;
	if (log && ++frames % 60 == 0)
	{
		const PointLight *l = lights.empty() ? nullptr : &lights[0];
		say("point lights: %u now; the last 60 frames %u of %u draws that take them lit (at most %u)%s", (unsigned)lights.size(),
		    g_litDraws, g_lightableDraws, g_litMost, "");
		if (l)
			say("  the first: at %.0f %.0f %.0f, colour %.2f %.2f %.2f, range %.0f..%.0f", l->position[0], l->position[1], l->position[2],
			    l->color[0], l->color[1], l->color[2], l->inner, l->outer);
		g_litDraws = g_litMost = g_lightableDraws = 0;
	}
	g_pointLights = lights;
}

EffectDraw::EffectDraw() : m_impl(new Impl)
{
}

void EffectDraw::pointLightsAt(const float center[3], float radius)
{
	if (m_impl->effect)
		applyPointLights(m_impl->regs, *m_impl->effect, center, radius);
}

EffectDraw::~EffectDraw()
{
	delete m_impl;
}

bool EffectDraw::begin(const char *effectName, const char *techniqueName, const View &view, bool terrainLights)
{
	Impl &m = *m_impl;
	m = Impl();
	if (!ready() || !GfxDrawingToBackBuffer() || !effectName || !techniqueName)
		return false;
	m.effect = findEffect(effectName);
	if (!m.effect)
		return false;
	for (unsigned i = 0; i < m.effect->techniqueCount; ++i)
		if (_stricmp(m.effect->techniques[i].name, techniqueName) == 0 && m.effect->techniques[i].passCount)
			m.technique = &m.effect->techniques[i];
	if (!m.technique)
		return false;
	m.view = view;
	m.regs.reset(*m.effect);
	m.cloudOn = applyEnvironment(m.regs, *m.effect, view, terrainLights);
	m.terrainLights = terrainLights;
	return true;
}

void EffectDraw::set(const char *nameOrBind, const float *values, unsigned count)
{
	if (m_impl->effect)
	{
		const RA3FX::Param *p = findParam(*m_impl->effect, nameOrBind, nullptr, nullptr);
		m_impl->regs.set(p ? p : findParam(*m_impl->effect, nullptr, nameOrBind, nullptr), values, count);
	}
}

void EffectDraw::set(const char *nameOrBind, float value)
{
	set(nameOrBind, &value, 1);
}

void EffectDraw::texture(const char *nameOrBind, unsigned long long vk8Texture)
{
	const RA3FX::Effect *e = m_impl->effect;
	if (!e || !nameOrBind)
		return;
	for (unsigned s = 0; s < e->samplerCount; ++s)
	{
		const RA3FX::Sampler &sm = e->samplers[s];
		if (_stricmp(sm.name, nameOrBind) == 0 || (sm.texture && _stricmp(sm.texture, nameOrBind) == 0) ||
		    (sm.bind && strcmp(sm.bind, nameOrBind) == 0))
			if (sm.binding >= 1 && sm.binding <= VK8_MAX_PROGRAM_SAMPLERS)
				m_impl->textures[sm.binding - 1] = vk8Texture;
	}
}

void EffectDraw::setMatrix(const char *nameBindOrSemantic, const Mat &m, int columns)
{
	if (const RA3FX::Effect *e = m_impl->effect)
	{
		const RA3FX::Param *p = findParam(*e, nameBindOrSemantic, nullptr, nullptr);
		if (!p)
			p = findParam(*e, nullptr, nameBindOrSemantic, nullptr);
		if (!p)
			p = findParam(*e, nullptr, nullptr, nameBindOrSemantic);
		m_impl->regs.setMatrix(p, m, columns);
	}
}

void EffectDraw::input(const char *semantic, float x, float y, float z, float w)
{
	if (semantic)
		m_impl->inputs.push_back(std::make_pair(std::string(semantic), std::array<float, 4>{{x, y, z, w}}));
}

void EffectDraw::depthBias(int steps)
{
	m_impl->depthBias = steps;
}

void EffectDraw::setColorWrite(unsigned mask)
{
	m_impl->hasColorWriteOverride = true;
	m_impl->colorWriteMask = mask & 15u;
}

void EffectDraw::setAlphaTest(bool enable, unsigned func, unsigned refByte)
{
	m_impl->hasAlphaTestOverride = true;
	m_impl->alphaTestEnable = enable;
	m_impl->alphaTestFunc = func;
	m_impl->alphaTestRef = refByte & 0xFFu;
}

void EffectDraw::setStencil(bool enable, unsigned func, unsigned passOp, unsigned ref, unsigned mask, unsigned writeMask)
{
	m_impl->hasStencilOverride = true;
	m_impl->stencilEnable = enable;
	m_impl->stencilFunc = func;
	m_impl->stencilPassOp = passOp;
	m_impl->stencilRef = ref;
	m_impl->stencilMask = mask;
	m_impl->stencilWriteMask = writeMask;
}

void EffectDraw::constants(const Sage::ShaderConstant *constants, size_t count)
{
	const RA3FX::Effect *e = m_impl->effect;
	if (!e || !constants)
		return;
	for (size_t i = 0; i < count; ++i)
	{
		const Sage::ShaderConstant &k = constants[i];
		if (k.kind == Sage::ShaderConstant::TEXTURE)
		{
			if (k.texture)
				texture(k.name.c_str(), RA3Render::texture(k.texture));
			continue;
		}
		const RA3FX::Param *p = findParam(*e, k.name.c_str(), nullptr, nullptr);
		if (k.kind == Sage::ShaderConstant::FLOAT)
			m_impl->regs.set(p, k.values, k.count);
		else if (k.kind == Sage::ShaderConstant::INT)
			m_impl->regs.setScalar(p, (float)k.intValue);
		else
			m_impl->regs.setScalar(p, k.boolValue ? 1.0f : 0.0f);
	}
}

bool EffectDraw::draw(const Attribute *attributes, unsigned attributeCount, unsigned stride,
                      unsigned long long vertexBuffer, unsigned vertexCount,
                      unsigned long long indexBuffer, unsigned indexCount, unsigned indexSize)
{
	if (!vertexBuffer || !indexBuffer)
		return false;
	return drawFrom(attributes, attributeCount, stride, nullptr, vertexBuffer, vertexCount, nullptr, indexBuffer, indexCount,
	                indexSize);
}

bool EffectDraw::drawClient(const Attribute *attributes, unsigned attributeCount, unsigned stride, const void *vertices,
                            unsigned vertexCount, const void *indices, unsigned indexCount, unsigned indexSize)
{
	if (!vertices || !indices)
		return false;
	return drawFrom(attributes, attributeCount, stride, vertices, 0, vertexCount, indices, 0, indexCount, indexSize);
}

void EffectDraw::define(const char *name, float value)
{
	if (!name)
		return;
	for (auto &n : m_impl->regs.named)
		if (n.first == name)
		{
			n.second = value;
			return;
		}
	m_impl->regs.named.push_back(std::make_pair(std::string(name), value));
}

bool EffectDraw::drawFrom(const Attribute *attributes, unsigned attributeCount, unsigned stride, const void *vertices,
                          unsigned long long vertexBuffer, unsigned vertexCount, const void *indices,
                          unsigned long long indexBuffer, unsigned indexCount, unsigned indexSize)
{
	Impl &m = *m_impl;
	if (!m.effect || !m.technique || !vertexCount || !indexCount)
		return false;
	const RA3FX::Effect &e = *m.effect;
	const RA3FX::Pass &pass = m.technique->passes[0];
	VK8_ProgramDraw d = {};
	for (unsigned s = 0; s < e.samplerCount; ++s)
	{
		const RA3FX::Sampler &sm = e.samplers[s];
		if (sm.binding < 1 || sm.binding > VK8_MAX_PROGRAM_SAMPLERS)
			continue;
		VK8_ProgramSampler &ps = d.samplers[sm.binding - 1];
		ps.texture = m.textures[sm.binding - 1];
		if (!ps.texture)
			ps.texture = environmentTexture(sm.bind, m.cloudOn, m.terrainLights);
		ps.addressU = sm.addressU;
		ps.addressV = sm.addressV;
		ps.addressW = sm.addressW;
		ps.minFilter = sm.minFilter;
		ps.magFilter = sm.magFilter;
		ps.mipFilter = sm.mipFilter;
		ps.maxAnisotropy = sm.maxAnisotropy;
	}
	passStates(e, pass, m.regs, d.state);
	d.state.zBias = m.depthBias;
	if (m.hasColorWriteOverride)
		d.state.colorWriteMask = m.colorWriteMask;
	if (m.hasAlphaTestOverride)
	{
		if (float *at = m.regs.at(e.alphaTestRegister))
		{
			at[0] = m.alphaTestEnable ? 1.0f : 0.0f;
			at[1] = static_cast<float>(m.alphaTestRef) / 255.0f;
			at[2] = static_cast<float>(m.alphaTestFunc);
		}
	}
	if (m.hasStencilOverride)
	{
		d.state.stencilEnable = m.stencilEnable ? 1u : 0u;
		d.state.stencilFunc = m.stencilFunc;
		d.state.stencilFail = 1u;
		d.state.stencilZFail = 1u;
		d.state.stencilPass = m.stencilPassOp;
		d.state.stencilRef = m.stencilRef;
		d.state.stencilMask = m.stencilMask;
		d.state.stencilWriteMask = m.stencilWriteMask;
	}
	const unsigned vs = pick(pass.vs, m.regs), ps = pick(pass.ps, m.regs);
	if (vs >= e.shaderCount || ps >= e.shaderCount)
		return false;
	d.program = program(e, vs, ps);
	if (!d.program)
		return false;
	const RA3FX::Shader &v = e.shaders[vs];
	for (unsigned i = 0; i < v.inputCount; ++i)
	{
		const Attribute *a = nullptr;
		for (unsigned k = 0; k < attributeCount && !a; ++k)
			if (_stricmp(attributes[k].semantic, v.inputs[i].semantic) == 0)
				a = &attributes[k];
		if (a && d.attributeCount < VK8_MAX_PROGRAM_ATTRIBUTES)
		{
			VK8_ProgramAttribute &pa = d.attributes[d.attributeCount++];
			pa.location = v.inputs[i].location;
			pa.format = a->format;
			pa.offset = a->offset;
		}
		else if (d.constantCount < VK8_MAX_PROGRAM_CONSTANTS)
		{
			VK8_ProgramConstant &c = d.constants[d.constantCount++];
			c.location = v.inputs[i].location;
			const float one = _strnicmp(v.inputs[i].semantic, "COLOR", 5) == 0 ? 1.0f : 0.0f;
			c.value[0] = c.value[1] = c.value[2] = c.value[3] = one;
			for (const auto &in : m.inputs)
				if (_stricmp(in.first.c_str(), v.inputs[i].semantic) == 0)
					memcpy(c.value, in.second.data(), sizeof(c.value));
		}
	}
	d.topology = VK8_TOPOLOGY_TRIANGLE_LIST;
	d.stride = stride;
	d.vertices = vertices;
	d.vertexBuffer = vertexBuffer;
	d.vertexCount = vertexCount;
	d.indices = indices;
	d.indexBuffer = indexBuffer;
	d.indexCount = indexCount;
	d.indexSize = indexSize;
	d.registers = m.regs.r.data();
	d.registerCount = e.registers;
	d.viewport.x = m.view.x;
	d.viewport.y = m.view.y;
	d.viewport.width = m.view.width;
	d.viewport.height = m.view.height;
	d.viewport.minZ = m.view.minZ;
	d.viewport.maxZ = m.view.maxZ;
	if (!g_api->DrawProgram(&d))
	{
		static int reported = 0;
		if (reported++ < 5)
			say("draw with %s/%s failed: %s", e.name, m.technique->name, g_api->LastError());
		return false;
	}
	return true;
}

unsigned long long createBuffer(const void *data, size_t bytes)
{
	if (!ready() || !data || !bytes)
		return 0;
	VK8_Buffer b = g_api->CreateBuffer(bytes);
	if (b && !g_api->UploadBuffer(b, 0, data, bytes))
	{
		g_api->DestroyBuffer(b);
		b = 0;
	}
	return b;
}

void destroyBuffer(unsigned long long buffer)
{
	if (g_api && buffer)
		g_api->DestroyBuffer(buffer);
}

double clientSeconds()
{
	// GGC_RA3_TICKCLOCK=1: the old clock (the machine's uptime, GetTickCount() / 1000), to compare
	static const bool tickClock = getenv("GGC_RA3_TICKCLOCK") && getenv("GGC_RA3_TICKCLOCK")[0] == '1';
	if (tickClock)
		return (double)(float)(GetTickCount() / 1000.0f);
	static LARGE_INTEGER frequency = {}, start = {};
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	if (frequency.QuadPart == 0)
	{
		QueryPerformanceFrequency(&frequency);
		start = now;
	}
	return 1.0 + (double)(now.QuadPart - start.QuadPart) / (double)(frequency.QuadPart ? frequency.QuadPart : 1);
}

unsigned clientMilliseconds()
{
	return (unsigned)(clientSeconds() * 1000.0);
}

/// (IDA round 8, 8.1.2-8.1.5) Red Alert 3 has one clock: its shaders' Time is the client's seconds, the cloud shadows'
/// offsets too (no doubling: the cloud shadows moved twice as fast as ours because their space was half as large,
/// Environment::cloudScale). GGC_RA3_EFFECT_TIME_RATE=<n>: that many times (2: as before)
float effectTimeRate()
{
	static float rate = -1;
	if (rate < 0)
	{
		const char *e = getenv("GGC_RA3_EFFECT_TIME_RATE");
		rate = e && atof(e) > 0 ? (float)atof(e) : 1.0f;
	}
	return rate;
}

float effectTime()
{
	static const bool logicClock = getenv("GGC_RA3_LOGIC_CLOCK") && getenv("GGC_RA3_LOGIC_CLOCK")[0] == '1';
	const double seconds = logicClock && TheGameLogic ? 1.0 + TheGameLogic->getFrame() / (double)LOGICFRAMES_PER_SECOND : clientSeconds();
	return (float)(seconds * effectTimeRate());
}

float waterTimeRate()
{
	static float rate = -1;
	if (rate < 0)
	{
		const char *e = getenv("GGC_RA3_WATER_TIME_RATE");
		rate = e && atof(e) > 0 ? (float)atof(e) : 1.0f;
	}
	return rate;
}

float waterTime()
{
	return effectTime() / effectTimeRate() * waterTimeRate();
}

unsigned long long fileTexture(const char *path)
{
	if (!ready() || !path || !*path)
		return 0;
	static std::map<std::string, VK8_Texture> made;
	const std::map<std::string, VK8_Texture>::const_iterator it = made.find(path);
	if (it != made.end())
		return it->second;
	VK8_Texture tex = 0;
	std::vector<uint8_t> file;
	SageAssetManager *act = SageAssetManager::active();
	bool found = act && act->files().read(path, file) && !file.empty();
	if (!found && TheSageAssetManager && TheSageAssetManager != act)
		found = TheSageAssetManager->files().read(path, file) && !file.empty();
	if (!found && TheRauAssetManager && TheRauAssetManager != act)
		found = TheRauAssetManager->files().read(path, file) && !file.empty();
	if (found)
	{
		std::string error;
		if (Sage::isRefPack(file.data(), file.size()))
		{
			std::vector<uint8_t> plain;
			if (Sage::refPackDecompress(file.data(), file.size(), plain, error))
				file.swap(plain);
			else
				file.clear();
		}
		if (file.size() >= 4 && memcmp(file.data(), "DDS ", 4) == 0)
			tex = ddsTexture(file.data(), static_cast<uint32_t>(file.size()), path);
		else if (!file.empty())
			tex = tgaTexture(file.data(), file.size(), path);
	}
	if (!tex)
		say("picture %s: %s", path, found ? "not loaded (its format)" : "not found");
	made[path] = tex;
	return tex;
}

unsigned long long createTexture(const uint8_t *dds, size_t size, const char *name)
{
	if (!ready())
		return 0;
	return ddsTexture(dds, (uint32_t)size, name ? name : "?");
}

void destroyTexture(unsigned long long texture)
{
	if (g_api && texture)
		g_api->DestroyTexture(texture);
	g_depthTargets.erase(texture);
	g_linearTargets.erase(texture);
}

unsigned long long solidTexture(uint32_t argb)
{
	static std::map<uint32_t, VK8_Texture> made;
	auto it = made.find(argb);
	if (it != made.end())
		return it->second;
	// a 1 x 1 A8R8G8B8 DDS
	uint8_t dds[128 + 4] = {};
	auto put = [&](size_t off, uint32_t v) { memcpy(dds + off, &v, 4); };
	memcpy(dds, "DDS ", 4);
	put(4, 124);
	put(8, 0x1 | 0x2 | 0x4 | 0x1000);
	put(12, 1);
	put(16, 1);
	put(28, 1);
	put(76, 32);
	put(80, 0x41);
	put(88, 32);
	put(92, 0x00ff0000);
	put(96, 0x0000ff00);
	put(100, 0x000000ff);
	put(104, 0xff000000);
	put(108, 0x1000);
	put(128, argb);     // (B, G, R, A in memory)
	const VK8_Texture t = ready() ? ddsTexture(dds, sizeof(dds), "solid colour") : 0;
	if (t)
		made[argb] = t;
	return t;
}

unsigned long long assetTexture(const Sage::Asset *a)
{
	return ready() && a ? texture(a) : 0;
}

unsigned long long assetTexture(const Sage::Asset *a, unsigned &width, unsigned &height)
{
	width = height = 0;
	const unsigned long long tex = assetTexture(a);
	const auto it = g_textureSizes.find(a);
	if (it != g_textureSizes.end())
	{
		width = it->second.first;
		height = it->second.second;
	}
	return tex;
}

unsigned long long blackCube()
{
	return ready() ? blackCubeTexture() : 0;
}

unsigned long long environmentCube(const Sage::Asset *cubeMap, const float lightDirection[3])
{
	return ready() && cubeMap ? lightSpaceCube(cubeMap, lightDirection) : 0;
}

unsigned long long createRenderTarget(unsigned width, unsigned height, bool depth32)
{
	if (!ready())
		return 0;
	if (!depth32)
		return g_api->CreateRenderTarget(width, height);
	const VK8_Texture t = g_api->CreateRenderTargetFormat(width, height, VK8_RTFMT_R32F);
	if (t)
		g_depthTargets.insert(t);
	return t;
}

unsigned long long createFloatTarget(unsigned width, unsigned height)
{
	if (!ready())
		return 0;
	const VK8_Texture t = g_api->CreateRenderTargetFormat(width, height, VK8_RTFMT_RGBA16F);
	if (t)
		g_depthTargets.insert(t);
	return t;
}

unsigned long long createLinearTarget(unsigned width, unsigned height)
{
	if (!ready())
		return 0;
	const VK8_Texture t = g_api->CreateRenderTargetFormat(width, height, VK8_RTFMT_SCENE_SRGB);
	if (t)
		g_linearTargets.insert(t);
	return t;
}

bool sceneSize(const View &view, unsigned &width, unsigned &height)
{
	return ready() && g_api->GetSceneSize(view.width, view.height, &width, &height) != 0;
}

bool beginTarget(unsigned long long renderTarget, uint32_t clearArgb)
{
	if (!ready() || !renderTarget || !GfxDrawingToBackBuffer() || !g_api->SetRenderTarget(renderTarget, 0))
		return false;
	g_api->Clear(VK8_CLEAR_COLOR | VK8_CLEAR_DEPTH, clearArgb, 1.0f, 0, nullptr, 0);
	g_intoDepthTarget = g_depthTargets.count(renderTarget) != 0;
	g_intoLinearTarget = g_linearTargets.count(renderTarget) != 0;
	g_intoTarget = true;
	return true;
}

void endTarget()
{
	g_intoDepthTarget = false;
	g_intoLinearTarget = false;
	g_intoTarget = false;
	if (ready())
		g_api->SetRenderTarget(0, 0);
}

bool copyScene(const View &view, unsigned long long renderTarget)
{
	const VK8_Rect rect = {(int)view.x, (int)view.y, view.width, view.height};
	return ready() && renderTarget && GfxDrawingToBackBuffer() && g_api->CopySceneColor(renderTarget, &rect) != 0;
}

bool copySceneDepth(const View &view, unsigned long long renderTarget)
{
	const VK8_Rect rect = {(int)view.x, (int)view.y, view.width, view.height};
	return ready() && renderTarget && GfxDrawingToBackBuffer() && g_api->size >= sizeof(VK8_ProgramApi) && g_api->CopySceneDepth &&
	       g_api->CopySceneDepth(renderTarget, &rect) != 0;
}

// --- API -----------------------------------------------------------------------------------
void setEnvironment(const Environment &env)
{
	g_environment = env;
}

const Environment &environment()
{
	return g_environment;
}

void setShroud(unsigned long long vk8Texture, const float scaleUV_offsetUV[4])
{
	static bool logged = false;
	if (vk8Texture && !logged)
	{
		logged = true;
		say("shroud: texture %llx, uv = (xy + %.0f %.0f) * %g %g", (unsigned long long)vk8Texture, scaleUV_offsetUV[2],
		    scaleUV_offsetUV[3], scaleUV_offsetUV[0], scaleUV_offsetUV[1]);
	}
	g_shroudTexture = vk8Texture;
	if (vk8Texture && scaleUV_offsetUV)
		memcpy(g_shroud, scaleUV_offsetUV, sizeof(g_shroud));
}

void setShadow(const Shadow *shadow)
{
	g_shadowOn = shadow && shadow->map && shadow->size;
	if (g_shadowOn)
		g_shadow = *shadow;
}

unsigned long long engineTexture(TextureClass *texture)
{
	return texture ? vk8s::VulkanHandle(texture->Peek_Gfx_Base_Texture()) : 0;
}

int Model::pivotIndex(const std::string &nameOrHash) const
{
	if (!impl || nameOrHash.empty())
		return -1;
	std::vector<uint32_t> hashes;
	if (nameOrHash[0] == '#')
		hashes.push_back((uint32_t)strtoul(nameOrHash.c_str() + 1, nullptr, 16));
	else
	{
		std::string lower = nameOrHash, up = Sage::upperCase(nameOrHash);
		for (char &c : lower)
			c = (char)tolower((unsigned char)c);
		hashes.push_back(Sage::hash(nameOrHash.c_str()));
		hashes.push_back(Sage::hash(lower.c_str()));
		hashes.push_back(Sage::hash(up.c_str()));
	}
	for (size_t i = 0; i < impl->hierarchy.size(); ++i)
		for (uint32_t h : hashes)
			if (impl->hierarchy[i].name == h)
				return (int)i;
	return -1;
}

size_t Model::pivotCount() const
{
	return impl ? impl->hierarchy.size() : 0;
}

size_t Model::partCount() const
{
	return impl ? impl->parts.size() : 0;
}

bool Model::partIs(size_t i, const char *subObject) const
{
	if (!impl || i >= impl->parts.size() || !subObject || !*subObject)
		return false;
	// the whole id ("ABCONYARD_LIGHTS.FX_LIGHTS") or the part after the container's name, or "#XXXXXXXX" Poid hash
	const std::string &id = impl->parts[i].subObject;
	if (subObject[0] == '#')
	{
		const uint32_t wantH = (uint32_t)strtoul(subObject + 1, nullptr, 16);
		if (Sage::instanceHash(id.c_str()) == wantH)
			return true;
		const size_t dot = id.find('.');
		return dot != std::string::npos && Sage::instanceHash(id.c_str() + dot + 1) == wantH;
	}
	const std::string want = Sage::upperCase(subObject);
	if (id == want)
		return true;
	const size_t dot = id.find('.');
	return dot != std::string::npos && id.compare(dot + 1, std::string::npos, want) == 0;
}

int Model::pivotParent(size_t i) const
{
	return impl && i < impl->hierarchy.size() ? impl->hierarchy[i].parent : -1;
}

bool Model::partUnder(size_t i, int pivot) const
{
	if (!impl || i >= impl->parts.size() || pivot < 0)
		return false;
	int at = (int)impl->parts[i].bone;
	for (int guard = 0; at >= 0 && guard < 256; ++guard)
	{
		if (at == pivot)
			return true;
		at = (size_t)at < impl->hierarchy.size() ? impl->hierarchy[at].parent : -1;
	}
	return false;
}

bool Model::partHidden(size_t i) const
{
	return impl && i < impl->parts.size() && impl->parts[i].hidden;
}

const Sage::Asset *Model::hierarchy() const
{
	return impl ? impl->hierarchyAsset : nullptr;
}

size_t Model::collisionBoxCount() const
{
	return impl ? impl->collisionBoxes.size() : 0;
}

const Model::CollisionBox *Model::collisionBox(size_t i) const
{
	return impl && i < impl->collisionBoxes.size() ? &impl->collisionBoxes[i] : nullptr;
}

bool Model::hasFlashes() const
{
	if (impl)
		for (const Part &p : impl->parts)
			if (p.flash)
				return true;
	return false;
}

static void hookMapAssets();

bool ready()
{
	if (g_failed)
		return false;
	hookMapAssets();
	if (!g_api)
	{
		g_api = GfxGetProgramApi();
		if (!g_api || g_api->size != sizeof(GfxProgramApi))
		{
			say("the Vulkan backend offers no shader programs");
			g_api = nullptr;
			g_failed = true;
			return false;
		}
		VK8_DisplayInfo di = {};
		if (g_api->GetDisplayInfo(&di))
		{
			g_gammaOut = di.surfaceFormat != 50 && di.surfaceFormat != 43;   // VK_FORMAT_B8G8R8A8_SRGB / R8G8B8A8_SRGB
			g_sceneFloat = di.sceneFormat == 97;                             // VK_FORMAT_R16G16B16A16_SFLOAT
			say("the scene: %s", g_sceneFloat ? "16-bit floats, linear colours (HDR)" : "the window's format, the screen's colours");
		}
	}
	return g_api->IsReady() != 0;
}

bool modelIsDistorter(const Model &m)
{
	if (!m.impl)
		return false;
	for (const Part &p : m.impl->parts)
	{
		if (p.effect && p.effect->name &&
		    (_stricmp(p.effect->name, "DistortingObject") == 0 || _stricmp(p.effect->name, "LaserDistortion") == 0))
			return true;
	}
	return false;
}

const Model *model(uint32_t containerId)
{
	const int slot = SageAssetManager::activeIsRau() ? 1 : 0;
	auto it = g_models[slot].find(containerId);
	if (it != g_models[slot].end())
		return it->second.get();
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *c = mgr ? mgr->find(Sage::hash("W3DContainer"), containerId) : nullptr;
	// some objects draw a single mesh as their model (cliff walls, rocks)
	if (!c && mgr)
		c = mgr->find(Sage::hash("W3DMesh"), containerId);
	if (!c && mgr)
		c = mgr->find(Sage::hash("W3DCollisionBox"), containerId);
	if (!c)
		c = SageAssetManager::findAny(Sage::hash("W3DContainer"), containerId);
	if (!c)
		c = SageAssetManager::findAny(Sage::hash("W3DMesh"), containerId);
	if (!c)
		c = SageAssetManager::findAny(Sage::hash("W3DCollisionBox"), containerId);
	SageAssetManager *owner = c ? SageAssetManager::ownerOf(c) : mgr;
	Sage::ScopedGame sg(owner ? owner->game() : Sage::currentGame());
	Model *m = c ? loadModel(*c) : nullptr;
	if (!c)
		say("W3DContainer %08X not found", containerId);
	g_models[slot][containerId].reset(m);
	return m;
}

const Model *model(const char *name)
{
	if (Gltf::isModelPath(name))
	{
		// Explicit file extensions are the only new route; native asset hashes
		// and their caches retain their original behaviour.
		const std::string key = std::filesystem::absolute(std::filesystem::u8path(name)).lexically_normal().string();
		auto found = g_gltfModels.find(key);
		if (found != g_gltfModels.end()) return found->second.get();
		auto scene = std::make_shared<Gltf::Scene>();
		std::string error;
		if (!Gltf::load(key, *scene, error))
		{
			say("glTF %s: %s", name, error.c_str());
			g_gltfModels[key].reset();
			return nullptr;
		}
		std::unique_ptr<Model> result(new Model);
		result->impl = new Model::Impl;
		auto &im = *result->impl;
		im.gltf = scene;
		im.gltfRenderer.reset(new Gltf::Renderer(scene));
		im.gltfName = "glTF:" + key;
		im.gltfAsset.name = im.gltfName.c_str();
		result->container = &im.gltfAsset;
		// Pivot zero is the engine's world/root; glTF node i is pivot i + 1.
		im.hierarchy.resize(scene->nodes.size() + 1);
		im.hierarchy[0].parent = -1;
		for (size_t i = 0; i < scene->nodes.size(); ++i)
		{
			im.hierarchy[i+1].parent = scene->nodes[i].parent + 1;
			im.hierarchy[i+1].name = Sage::hash(scene->nodes[i].name.c_str());
		}
		for (unsigned node : scene->drawNodes)
			for (const auto &primitive : scene->meshes[scene->nodes[node].mesh].primitives)
			{
				Part part;
				part.bone = node + 1;
				part.subObject = Sage::upperCase(scene->nodes[node].name);
				part.blended = primitive.material >= 0 && scene->materials[primitive.material].alpha == Gltf::Material::ALPHA_BLEND;
				im.parts.push_back(std::move(part));
			}
		for (const auto &clip : scene->animations)
		{
			std::unique_ptr<Model::Impl::GltfClip> wrapper(new Model::Impl::GltfClip);
			wrapper->name = "glTFAnimation:" + clip.name;
			wrapper->asset.name = wrapper->name.c_str();
			wrapper->animation.asset = &wrapper->asset;
			wrapper->animation.frameRate = 30;
			wrapper->animation.frameCount = std::max(1u, unsigned(std::ceil(clip.duration * 30)));
			im.gltfClips.push_back(std::move(wrapper));
		}
		const auto bounds = Gltf::bounds(*scene, Gltf::sample(*scene,-1,0));
		float radius = 0;
		for (unsigned k = 0; k < 3; ++k)
		{
			result->center[k] = (bounds.min[k]+bounds.max[k])*0.5f;
			result->extent[k] = (bounds.max[k]-bounds.min[k])*0.5f;
			radius += result->extent[k]*result->extent[k];
		}
		result->radius = std::max(std::sqrt(radius),0.01f);
		say("glTF %s: %u parts, %u nodes, %u animations",name,unsigned(im.parts.size()),unsigned(scene->nodes.size()),unsigned(scene->animations.size()));
		const Model *loaded = result.get();
		g_gltfModels[key] = std::move(result);
		return loaded;
	}
	return model(Sage::instanceHash(name));
}

bool Model::isGltf() const { return impl && bool(impl->gltf); }

const Sage::W3DAnimationData *animation(const Model &m, const char *name)
{
	if (!m.isGltf()) return animation(Sage::instanceHash(name));
	const int index = Gltf::animationIndex(*m.impl->gltf,name ? name : "");
	return index >= 0 ? &m.impl->gltfClips[index]->animation : nullptr;
}

const Sage::W3DAnimationData *animation(uint32_t animationId)
{
	const int slot = SageAssetManager::activeIsRau() ? 1 : 0;
	auto it = g_animations[slot].find(animationId);
	if (it != g_animations[slot].end())
		return it->second.get();
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *a = mgr ? mgr->find(Sage::hash("W3DAnimation"), animationId) : nullptr;
	if (!a)
		a = SageAssetManager::findAny(Sage::hash("W3DAnimation"), animationId);
	std::unique_ptr<Sage::W3DAnimationData> an;
	if (a)
	{
		an.reset(new Sage::W3DAnimationData);
		std::string err;
		if (!Sage::readAnimation(*a, *an, err))
		{
			say("%s", err.c_str());
			an.reset();
		}
		// (2026-10-31) GGC_RA3_ANIM_DUMP=<part of its name, any case>: its channels at the first and the middle frame
		// (the Striker-VX's ATKA; only a log)
		static const char *dump = getenv("GGC_RA3_ANIM_DUMP");
		if (dump && an && a->name)
		{
			std::string n = a->name, d = dump;
			for (char &c : n) c = (char)toupper((unsigned char)c);
			for (char &c : d) c = (char)toupper((unsigned char)c);
			if (n.find(d) != std::string::npos)
			{
				say("anim %s: %u frames at %u/s, %u channels", a->name, an->frameCount, an->frameRate, (unsigned)an->channels.size());
				const unsigned mid = an->frameCount / 2;
				for (const Sage::W3DAnimChannel &ch : an->channels)
				{
					auto at = [&](unsigned f, unsigned i) { const size_t k = (size_t)f * ch.vectorLen + i; return k < ch.values.size() ? ch.values[k] : 0.0f; };
					if (ch.vectorLen == 4)
						say("  pivot %u type %d: f0 %.3f %.3f %.3f %.3f, f%u %.3f %.3f %.3f %.3f", ch.pivot, (int)ch.type, at(0, 0), at(0, 1), at(0, 2),
						    at(0, 3), mid, at(mid, 0), at(mid, 1), at(mid, 2), at(mid, 3));
					else
						say("  pivot %u type %d: f0 %.3f, f%u %.3f", ch.pivot, (int)ch.type, at(0, 0), mid, at(mid, 0));
				}
			}
		}
	}
	else
		say("W3DAnimation %08X not found", animationId);
	const Sage::W3DAnimationData *r = an.get();
	g_animations[slot][animationId] = std::move(an);
	return r;
}

std::vector<const Sage::W3DAnimationData *> animationsFor(const Model &m)
{
	std::vector<const Sage::W3DAnimationData *> out;
	if (m.isGltf())
	{
		for (const auto &clip : m.impl->gltfClips) out.push_back(&clip->animation);
		return out;
	}
	SageAssetManager *mgr = (m.impl && m.impl->hierarchyAsset) ? SageAssetManager::ownerOf(m.impl->hierarchyAsset) : nullptr;
	if (!mgr)
		mgr = SageAssetManager::active();
	if (!m.impl || !m.impl->hierarchyAsset || !mgr)
		return out;
	Sage::ScopedGame sg(mgr->game());
	const uint32_t animType = Sage::hash("W3DAnimation");
	for (const Sage::AssetStream *st : mgr->database().streams())
		for (size_t i = 0; i < st->getAssetCount(); ++i)
		{
			const Sage::Asset &a = st->getAsset(i);
			if (a.typeId != animType || a.size == 0 || mgr->find(a.typeId, a.instanceId) != &a)
				continue;
			const Sage::W3DAnimationData *an = animation(a.instanceId);
			if (an && an->hierarchy == m.impl->hierarchyAsset)
				out.push_back(an);
		}
	return out;
}

/// (1.1.6) an animation made for another skeleton: which of the model's pivots each of its pivots is (by name); nullptr
/// when it is made for the model's (or either has no skeleton)
const std::vector<int> *remapFor(const Model &m, const Sage::W3DAnimationData *anim)
{
	if (!m.impl || !anim || !anim->hierarchy || !m.impl->hierarchyAsset || anim->hierarchy == m.impl->hierarchyAsset ||
	    anim->hierarchy->instanceId == m.impl->hierarchyAsset->instanceId)
		return nullptr;
	std::map<const Sage::Asset *, std::vector<int>>::const_iterator it = m.impl->remaps.find(anim->hierarchy);
	if (it == m.impl->remaps.end())
	{
		std::vector<Sage::W3DPivot> other;
		std::string err;
		std::vector<int> byName;
		if (Sage::readHierarchy(*anim->hierarchy, other, err))
			for (const Sage::W3DPivot &p : other)
			{
				int found = -1;
				for (size_t j = 0; j < m.impl->hierarchy.size() && found < 0; ++j)
					if (p.name && m.impl->hierarchy[j].name == p.name)
						found = (int)j;
				byName.push_back(found);
			}
		it = m.impl->remaps.insert(std::make_pair(anim->hierarchy, byName)).first;
	}
	return &it->second;
}

bool canPlay(const Model &m, const Sage::W3DAnimationData *anim)
{
	if (m.isGltf())
	{
		if (!anim) return true;
		for (const auto &clip : m.impl->gltfClips) if (&clip->animation == anim) return true;
		return false;
	}
	const std::vector<int> *remap = remapFor(m, anim);
	if (!remap)
		return true;
	for (const Sage::W3DAnimChannel &c : anim->channels)
		if (c.pivot > 0 && (c.pivot >= remap->size() || (*remap)[c.pivot] <= 0))
			return false;
	return true;
}

void pose(const Model &m, const Xform &world, const Sage::W3DAnimationData *anim, float frame,
          const BoneControl *controls, unsigned controlCount, Pose &out)
{
	out.gltf.reset();
	if (m.isGltf())
	{
		const auto &scene = *m.impl->gltf;
		int clip = -1;
		for (size_t i = 0; i < m.impl->gltfClips.size(); ++i)
			if (&m.impl->gltfClips[i]->animation == anim) clip = int(i);
		std::vector<Gltf::Matrix> post(scene.nodes.size());
		Gltf::Matrix basis, inverseBasis;
		basis.v = {1,0,0,0, 0,0,1,0, 0,-1,0,0, 0,0,0,1};
		inverseBasis.v = {1,0,0,0, 0,0,-1,0, 0,1,0,0, 0,0,0,1};
		for (unsigned c = 0; c < controlCount; ++c)
			if (controls[c].pivot > 0 && size_t(controls[c].pivot) <= scene.nodes.size())
			{
				Gltf::Vec4 q; std::copy_n(controls[c].q,4,q.begin());
				Gltf::Vec3 tr = {controls[c].t[0], controls[c].t[1], controls[c].t[2]};
				post[controls[c].pivot-1] = inverseBasis * Gltf::Matrix::trs(tr,q,{1,1,1}) * basis;
			}
		auto data = std::make_shared<GltfPoseData>();
		data->pose = Gltf::sample(scene,clip,frame/30.0f,true,&post);
		out.assign(scene.nodes.size()+1,Xform()); out[0] = world;
		Gltf::Matrix worldMatrix; const Mat wm = toMat(world);
		std::memcpy(worldMatrix.v.data(),wm.m,64);
		for (size_t i = 0; i < scene.nodes.size(); ++i)
		{
			const auto matrix = worldMatrix * Gltf::engineMatrix(data->pose.world[i]);
			std::copy_n(matrix.v.data()+12,3,out[i+1].t);
			float rows[3][3];
			for (unsigned r = 0; r < 3; ++r)
			{
				float length = 0;
				for (unsigned c = 0; c < 3; ++c) { rows[r][c] = matrix.v[r*4+c]; length += rows[r][c]*rows[r][c]; }
				if (length > 1e-12f) for (float &value : rows[r]) value /= std::sqrt(length);
			}
			quatFromRows(rows,out[i+1].q);
		}
		out.gltf = data;
		return;
	}
	const std::vector<Sage::W3DPivot> &h = m.impl->hierarchy;
	const size_t n = h.size();
	out.assign(n ? n : 1, Xform());
	out[0] = world;
	std::vector<float> at(n * 3, 0.0f), aq(n * 4, 0.0f), vis(n, 1.0f);
	for (size_t i = 0; i < n; ++i)
		aq[i * 4 + 3] = 1;
	if (anim && anim->frameCount)
	{
		const unsigned f0 = (unsigned)frame % anim->frameCount, f1 = (f0 + 1) % anim->frameCount;
		const float u = frame - floorf(frame);
		const std::vector<int> *remap = remapFor(m, anim);
		for (const Sage::W3DAnimChannel &c : anim->channels)
		{
			// (1.1.6: an animation of another skeleton moves the model's pivot of the same name)
			const int target = !remap ? (int)c.pivot : c.pivot < remap->size() ? (*remap)[c.pivot] : -1;
			if (target < 0 || (size_t)target >= n)
				continue;
			const size_t p = (size_t)target;
			const float *a = &c.values[(size_t)f0 * c.vectorLen], *b = &c.values[(size_t)f1 * c.vectorLen];
			switch (c.type)
			{
			case Sage::W3DAnimChannel::X_TRANSLATION:
			case Sage::W3DAnimChannel::Y_TRANSLATION:
			case Sage::W3DAnimChannel::Z_TRANSLATION:
				at[p * 3 + c.type] = a[0] + (b[0] - a[0]) * u;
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
					aq[p * 4 + k] = q[k] * len;
				break;
			}
			case Sage::W3DAnimChannel::VISIBILITY:
				vis[p] = u < 0.5f ? a[0] : b[0];
				break;
			}
		}
	}
	for (size_t i = 1; i < n; ++i)
	{
		const Sage::W3DPivot &p = h[i];
		Xform local;
		qmul(p.rotation, &aq[i * 4], local.q);
		qrot(p.rotation, &at[i * 3], local.t);
		for (int k = 0; k < 3; ++k)
			local.t[k] += p.translation[k];
		for (unsigned c = 0; c < controlCount; ++c)
			if (controls[c].pivot == (int)i)
			{
				Xform ctrl;
				memcpy(ctrl.q, controls[c].q, sizeof(ctrl.q));
				memcpy(ctrl.t, controls[c].t, sizeof(ctrl.t));
				local = compose(local, ctrl);
			}
		local.visibility = vis[i];
		const int parent = p.parent >= 0 && p.parent < (int)i ? p.parent : 0;
		out[i] = compose(out[parent], local);   // visibility is per pivot, not inherited (as in WW3D)
	}
}

struct ShaderOverride
{
	struct Rule
	{
		uint32_t ifOriginal = 0;                    ///< the hash of an effect's file name ("ObjectsAllied.fx"); 0: any
		const RA3FX::Effect *effect = nullptr;      ///< null: not drawn (Null.fx, or one not converted)
		const RA3FX::Technique *technique = nullptr;
	};
	std::vector<Rule> rules;
	int priority = 0;
	std::string name;
	/// per part: the rule's effect and technique (first: not drawn)
	mutable std::map<const Part *, std::pair<const RA3FX::Effect *, const RA3FX::Technique *>> chosen;
};

namespace
{
std::map<const Sage::Asset *, std::unique_ptr<ShaderOverride>> g_overrides;

/// whether an effect's file name ("<name>.fx") has this hash (a string hash of it as the XML spells it, or lower case)
bool effectNameHas(const char *name, uint32_t h)
{
	std::string n = std::string(name) + ".fx";
	if (Sage::hash(n.c_str()) == h)
		return true;
	for (char &c : n)
		c = (char)tolower((unsigned char)c);
	return Sage::hash(n.c_str()) == h;
}

/// the packed effect whose file name has this hash
const RA3FX::Effect *effectByHash(uint32_t h)
{
	if (Sage::currentGame() == Sage::Game::Uprising)
		for (unsigned i = 0; i < RA3FX::effectCountUprising; ++i)
			if (effectNameHas(RA3FX::effectsUprising[i]->name, h))
				return RA3FX::effectsUprising[i];
	for (unsigned i = 0; i < RA3FX::effectCountMore; ++i)
		if (effectNameHas(RA3FX::effectsMore[i]->name, h))
			return RA3FX::effectsMore[i];
	for (unsigned i = 0; i < RA3FX::effectCount; ++i)
		if (effectNameHas(RA3FX::effects[i]->name, h))
			return RA3FX::effects[i];
	if (Sage::currentGame() != Sage::Game::Uprising)
		for (unsigned i = 0; i < RA3FX::effectCountUprising; ++i)
			if (effectNameHas(RA3FX::effectsUprising[i]->name, h))
				return RA3FX::effectsUprising[i];
	return nullptr;
}

/// the effect of a part as the override draws it; false: not drawn
bool overridden(const ShaderOverride &o, const Part &p, const RA3FX::Effect *&effect, const RA3FX::Technique *&technique)
{
	auto it = o.chosen.find(&p);
	if (it == o.chosen.end())
	{
		std::pair<const RA3FX::Effect *, const RA3FX::Technique *> c(nullptr, nullptr);
		for (const ShaderOverride::Rule &r : o.rules)
			if (!r.ifOriginal || (p.effect && effectNameHas(p.effect->name, r.ifOriginal)))
			{
				c = std::make_pair(r.effect, r.technique);
				break;
			}
		it = o.chosen.emplace(&p, c).first;
	}
	effect = it->second.first;
	technique = it->second.second;
	return effect && technique && technique->passCount;
}
} // namespace

const ShaderOverride *shaderOverride(const Sage::Asset *asset)
{
	if (!asset)
		return nullptr;
	if (!asset->data)
	{
		if (SageAssetManager *mgr = SageAssetManager::ownerOf(asset))
			mgr->database().ensureData(asset);
		if (!asset->data)
			return nullptr;
	}
	auto it = g_overrides.find(asset);
	if (it != g_overrides.end())
		return it->second.get();
	std::unique_ptr<ShaderOverride> o(new ShaderOverride);
	o->name = asset->instanceName();
	const Sage::TokenObject t = Sage::TokenObject::root(*asset);
	o->priority = t.getInt("Priority");
	std::string notes, unknown;
	for (const Sage::TokenObject &r : t.list("Rule"))
	{
		ShaderOverride::Rule rule;
		rule.ifOriginal = r.getU32("IfOriginalShaderIs");
		rule.effect = effectByHash(r.getU32("ReplaceShaderName"));
		if (!rule.effect)
			unknown += std::string(unknown.empty() ? "" : " ") + std::to_string(r.getU32("ReplaceShaderName"));
		if (rule.effect)
		{
			const std::string tech = r.getString("ReplaceTechniqueName");
			for (unsigned k = 0; k < rule.effect->techniqueCount && !rule.technique; ++k)
				if (_stricmp(rule.effect->techniques[k].name, tech.empty() ? "Default" : tech.c_str()) == 0)
					rule.technique = &rule.effect->techniques[k];
			if (!rule.technique && rule.effect->techniqueCount)
				rule.technique = &rule.effect->techniques[0];
		}
		notes += std::string(notes.empty() ? "" : ", ") + (rule.effect ? rule.effect->name : "none");
		o->rules.push_back(rule);
	}
	say("shader override %s: priority %d, %u rules (%s)%s%s", o->name.c_str(), o->priority, (unsigned)o->rules.size(),
	    notes.c_str(), unknown.empty() ? "" : "; not converted (Null.fx: not drawn): ", unknown.c_str());
	const ShaderOverride *made = o.get();
	g_overrides[asset] = std::move(o);
	return made;
}

int shaderOverridePriority(const ShaderOverride *o)
{
	return o ? o->priority : -1;
}

struct Material
{
	std::string name;
	const RA3FX::Effect *effect = nullptr;
	const RA3FX::Technique *technique = nullptr;
	const RA3FX::Technique *shadowTechnique = nullptr;  ///< its _CreateShadowMap; null: it casts no shadow
	std::vector<Sage::ShaderConstant> constants;
	bool blended = false;                               ///< drawn with the blended parts (its first pass blends)
};

namespace
{
std::map<std::pair<const Sage::Asset *, uint32_t>, std::unique_ptr<Material>> g_materials;
}

const Material *material(const Sage::TokenObject &fx)
{
	if (!fx.valid() || !fx.asset())
		return nullptr;
	const std::pair<const Sage::Asset *, uint32_t> key(fx.asset(), fx.offset("ShaderName"));
	auto it = g_materials.find(key);
	if (it != g_materials.end())
		return it->second->effect && it->second->technique ? it->second.get() : nullptr;
	SageAssetManager *matOwner = SageAssetManager::ownerOf(fx.asset());
	Sage::ScopedGame sg(matOwner ? matOwner->game() : Sage::currentGame());
	std::unique_ptr<Material> m(new Material);
	m->name = fx.getString("ShaderName");
	m->effect = effectByHash(Sage::hash(m->name.c_str()));
	if (m->effect)
	{
		const std::string tech = fx.getString("TechniqueName");
		const unsigned techIdx = static_cast<unsigned>(fx.getInt("TechniqueIndex", 0));
		m->technique = pickEffectTechnique(*m->effect, tech, techIdx);
		for (unsigned k = 0; k < m->effect->techniqueCount; ++k)
			if (_stricmp(m->effect->techniques[k].name, "_CreateShadowMap") == 0 && m->effect->techniques[k].passCount)
				m->shadowTechnique = &m->effect->techniques[k];
	}
	// the constants (a list of them, or by kind as the XML writes them)
	std::vector<Sage::TokenObject> list = fx.list("Constants");
	if (list.empty())
	{
		const Sage::TokenObject cs = fx.object("Constants");
		for (const char *kind : {"Texture", "Float", "Int", "Bool"})
			for (const Sage::TokenObject &c : cs.list(kind))
				list.push_back(c);
	}
	for (const Sage::TokenObject &c : list)
	{
		Sage::ShaderConstant k = {};
		k.name = c.getString("Name");
		if (c.isType("FXShaderConstantTexture"))
		{
			k.kind = Sage::ShaderConstant::TEXTURE;
			k.texture = c.getRef("Value");
			if (!k.texture)
				for (uint32_t off : c.valueList("Value"))
					if ((k.texture = c.asset()->reference(off)) != nullptr)
						break;
			if (!k.texture)
			{
				const uint32_t h = c.getU32("Value");
				k.texture = h ? (matOwner ? matOwner->find(Sage::hash("Texture"), h) : nullptr) : nullptr;
				if (!k.texture && h)
					k.texture = SageAssetManager::findAny(Sage::hash("Texture"), h);
			}
		}
		else if (c.isType("FXShaderConstantFloat"))
		{
			k.kind = Sage::ShaderConstant::FLOAT;
			for (uint32_t off : c.valueList("Value"))
				if (k.count < 4)
					k.values[k.count++] = c.floatAt(off);
			if (!k.count && c.has("Value"))
				k.values[k.count++] = c.getFloat("Value");
		}
		else if (c.isType("FXShaderConstantInt"))
		{
			k.kind = Sage::ShaderConstant::INT;
			k.intValue = c.getInt("Value");
		}
		else if (c.isType("FXShaderConstantBool"))
		{
			k.kind = Sage::ShaderConstant::BOOL;
			k.boolValue = c.getBool("Value");
		}
		else
			continue;
		m->constants.push_back(k);
	}
	if (m->effect && m->technique && m->technique->passCount)
	{
		Registers regs;
		regs.reset(*m->effect);
		for (const Sage::ShaderConstant &k : m->constants)
			if (k.kind != Sage::ShaderConstant::TEXTURE)
				setConstant(regs, *m->effect, k);
		VK8_RenderState rs = {};
		passStates(*m->effect, m->technique->passes[0], regs, rs);
		m->blended = rs.alphaBlendEnable != 0;
	}
	std::string textures;
	for (const Sage::ShaderConstant &k : m->constants)
		if (k.kind == Sage::ShaderConstant::TEXTURE)
			textures += " " + k.name + "=" + (k.texture ? k.texture->name : "(not loaded)");
	say("material %s/%s: %s, %u constants,%s%s%s", m->name.c_str(), m->technique ? m->technique->name : "-",
	    m->effect ? (m->blended ? "blended" : "opaque") : "not converted (drawn as the parts are)", (unsigned)m->constants.size(),
	    textures.c_str(), m->shadowTechnique ? ", casts a shadow" : "", "");
	const Material *made = m->effect && m->technique ? m.get() : nullptr;
	g_materials[key] = std::move(m);
	return made;
}

void draw(const Model &m, const Pose &pivots, const View &view, unsigned teamRGB, bool showFlashes, Pass pass,
          const DrawOptions *options)
{
	if (m.isGltf())
	{
		if (!pivots.gltf || pivots.empty() || !ready() || !GfxDrawingToBackBuffer()) return;
		Gltf::DrawContext context;
		const Mat world = toMat(pivots[0]);
		std::memcpy(context.world.v.data(),world.m,64);
		std::memcpy(context.viewProjection.v.data(),view.viewProj.m,64);
		std::copy_n(view.eye,3,context.eye.begin());
		context.viewport = {view.x,view.y,view.width,view.height,view.minZ,view.maxZ};
		context.pass = pass; context.outline = g_outlineMark;
		context.gammaOutput = g_gammaOut && !g_sceneLinear;
		if (options) { context.opacity = options->opacity; context.hiddenParts = options->hiddenParts; }
		const auto &lights = g_environment.objects;
		if (lights.count)
		{
			std::copy_n(lights.ambient,3,context.ambient.begin());
			std::copy_n(lights.direction[0],3,context.lightDirection.begin());
			std::copy_n(lights.color[0],3,context.lightColor.begin());
		}
		std::string error;
		if (!m.impl->gltfRenderer->draw(g_api,pivots.gltf->pose,context,error)) say("%s",error.c_str());
		return;
	}
	const ShaderOverride *over = options ? options->shaderOverride : nullptr;
	// (2026-10-30) the model condition state's material (a shader override wins)
	const Material *mat = !over && options ? options->material : nullptr;
	// (R10.18) a part's size
	const std::vector<float> *scales = options ? options->partScales : nullptr;
	auto scaleOf = [&](const Part &p) -> float
	{
		const size_t i = (size_t)(&p - m.impl->parts.data());
		return scales && i < scales->size() && (*scales)[i] >= 0.0f ? (*scales)[i] : 1.0f;
	};
	// (R10.15) a part as the override draws it (or as it is)
	auto drawShown = [&](const Part &p)
	{
		if (mat)
		{
			for (unsigned k = 0; k < mat->technique->passCount; ++k)
				drawPart(p, *mat->technique, pivots, view, teamRGB, options, mat->effect, k, scaleOf(p), &mat->constants);
			return;
		}
		if (!over)
		{
			drawPart(p, *p.technique, pivots, view, teamRGB, options, nullptr, 0, scaleOf(p));
			return;
		}
		const RA3FX::Effect *e = nullptr;
		const RA3FX::Technique *t = nullptr;
		// (its every pass: the frozen look is the object, then the ice added over it)
		if (overridden(*over, p, e, t))
			for (unsigned k = 0; k < t->passCount; ++k)
				drawPart(p, *t, pivots, view, teamRGB, options, e, k, scaleOf(p));
	};
	if (!m.impl || !ready() || !GfxDrawingToBackBuffer())
		return;
	// (R10.19) what lights reach it: about its root, its size
	if (!pivots.empty())
	{
		memcpy(g_lightFocus, pivots[0].t, sizeof(g_lightFocus));
		g_lightFocusRadius = m.radius + 10.0f;
	}
	const std::vector<uint8_t> *hidden = options ? options->hiddenParts : nullptr;
	const bool seeThrough = options && options->opacity < 0.999f;
	if (pass & OUTLINE_MARKS)
	{
		// (R10.4) the opaque parts shown (as OPAQUE_PARTS draws them), not a see-through model; (R11) only those in the
		// solid bins (Part::outlined). GGC_RA3_OUTLINES=all: every opaque part, as before (to compare)
		if (seeThrough || !g_outlineMark)
			return;
		static const bool allParts = getenv("GGC_RA3_OUTLINES") && _stricmp(getenv("GGC_RA3_OUTLINES"), "all") == 0;
		for (size_t i = 0; i < m.impl->parts.size(); ++i)
		{
			const Part &p = m.impl->parts[i];
			const bool isHidden = hidden && i < hidden->size() ? (*hidden)[i] != 0 : p.hidden;
			if (!isHidden && !(mat ? mat->blended : p.blended) && !p.flash && (p.outlined || allParts))
				drawShown(p);
		}
		return;
	}
	if (pass & SHADOW_CASTERS)
	{
		if (seeThrough)
			return;
		for (size_t i = 0; i < m.impl->parts.size(); ++i)
		{
			const Part &p = m.impl->parts[i];
			const bool isHidden = hidden && i < hidden->size() ? (*hidden)[i] != 0 : p.hidden;
			// (a material: its own shadow technique, none: no shadow; the hologram casts none)
			if (mat)
			{
				if (!isHidden && !p.flash && mat->shadowTechnique)
					drawPart(p, *mat->shadowTechnique, pivots, view, teamRGB, options, mat->effect, 0, scaleOf(p), &mat->constants);
				continue;
			}
			if (!isHidden && !p.flash && p.shadowTechnique)
				drawPart(p, *p.shadowTechnique, pivots, view, teamRGB, options, nullptr, 0, scaleOf(p));
		}
		return;
	}
	for (int blended = 0; blended < 2; ++blended)   // opaque parts first, then blended & StaticSort (SortLevel 0..32)
	{
		// (a see-through model: all of it with the blended parts, its opaque parts first)
		if (!(pass & (seeThrough ? BLENDED_PARTS : blended ? BLENDED_PARTS : OPAQUE_PARTS)))
			continue;
		const size_t nParts = m.impl->parts.size();
		const bool useOrder = blended != 0 && m.impl->partDrawOrder.size() == nParts;
		for (size_t idx = 0; idx < nParts; ++idx)
		{
			const size_t i = useOrder ? m.impl->partDrawOrder[idx] : idx;
			const Part &p = m.impl->parts[i];
			const bool isHidden = hidden && i < hidden->size() ? (*hidden)[i] != 0 : p.hidden;
			const bool inBlendedPass = (mat ? mat->blended : (p.blended || p.mesh.sortLevel > 0)) || p.flash;
			if (!isHidden && inBlendedPass == (blended != 0) && (!p.flash || showFlashes))
				drawShown(p);
		}
	}
}

namespace
{
/// (R10.5) colour lookup tables: a volume Texture asset as a 2D texture of its slices one under the other, and its size
std::map<const Sage::Asset *, std::pair<VK8_Texture, unsigned>> g_lookupTables;

std::pair<VK8_Texture, unsigned> lookupTable(const Sage::Asset *a)
{
	auto it = g_lookupTables.find(a);
	if (it != g_lookupTables.end())
		return it->second;
	std::pair<VK8_Texture, unsigned> made(0, 0);
	const uint8_t *dds = nullptr;
	uint32_t size = 0;
	if (Sage::textureDDS(*a, dds, size))
	{
		auto u32 = [&](uint32_t off) { uint32_t v; memcpy(&v, dds + off, 4); return v; };
		const unsigned height = u32(12), width = u32(16), depth = u32(24);
		const uint32_t pfFlags = u32(80), bits = u32(88), caps2 = u32(112);
		const size_t bytes = (size_t)width * height * depth * 4;
		// DDSCAPS2_VOLUME, uncompressed 32-bit (A8R8G8B8 / X8R8G8B8: B, G, R, A in memory), a cube of 2..64
		if ((caps2 & 0x200000) && !(pfFlags & 4) && bits == 32 && width == height && width == depth && width >= 2 &&
		    width <= 64 && size >= 128 + bytes)
		{
			std::vector<uint8_t> px(dds + 128, dds + 128 + bytes);
			if (!(pfFlags & 1))
				for (size_t k = 3; k < px.size(); k += 4)
					px[k] = 255;
			const VK8_Texture tex = g_api->CreateTexture(width, height * depth, 1, VK8_TEXFMT_BGRA8);
			if (tex && g_api->UploadTexture(tex, 0, px.data(), px.size()))
				made = std::make_pair(tex, width);
			else if (tex)
				g_api->DestroyTexture(tex);
		}
		say("lookup table %s: %s (%ux%ux%u, %u bits, flags %x, caps2 %x)", a->name, made.first ? "loaded" : "not usable",
		    width, height, depth, bits, pfFlags, caps2);
	}
	else
		say("lookup table %s: no DDS", a->name);
	g_lookupTables[a] = made;
	return made;
}
} // namespace

void setSceneGrade(const Sage::Asset *lookup, float lutBlend, float bloomIntensity, unsigned curve, float exposure)
{
	if (!ready() || g_api->size < sizeof(VK8_ProgramApi) || !g_api->SetSceneGrade)
		return;
	VK8_SceneGrade grade = {};
	grade.sceneLinear = g_sceneLinear ? 1u : 0u;
	grade.exposure = exposure > 0 ? exposure : 1.0f;
	grade.curve = curve;
	grade.bloomIntensity = bloomIntensity > 0 ? bloomIntensity : 0.0f;
	if (lookup && lutBlend > 0)
	{
		const std::pair<VK8_Texture, unsigned> t = lookupTable(lookup);
		grade.lut = t.first;
		grade.lutSize = t.second;
		grade.lutBlend = lutBlend;
	}
	g_api->SetSceneGrade(&grade);
}

bool sceneCanBeLinear()
{
	return ready() && g_sceneFloat;
}

void setSceneLinear(bool linear)
{
	g_sceneLinear = linear && g_sceneFloat;
}

bool sceneLinear()
{
	return g_sceneLinear;
}

void beginOutlines(const View &view)
{
	g_outlineMark = 0;
	if (!ready())
		return;
	VK8_Rect rect = {(int)view.x, (int)view.y, view.width, view.height};
	g_api->Clear(VK8_CLEAR_STENCIL, 0, 1.0f, 0, &rect, 1);
}

void setOutlineMark(unsigned mark)
{
	g_outlineMark = mark & VK8_OUTLINE_MASK;
}

void endOutlines(unsigned marked)
{
	g_outlineMark = 0;
	if (ready() && marked && g_api->size >= sizeof(VK8_ProgramApi) && g_api->SetOutlines)
		g_api->SetOutlines(marked & VK8_OUTLINE_MASK);
}

void clear(unsigned x, unsigned y, unsigned width, unsigned height, uint32_t argb)
{
	if (!ready())
		return;
	VK8_Rect rect = {(int)x, (int)y, width, height};
	g_api->Clear(VK8_CLEAR_COLOR | VK8_CLEAR_DEPTH, argb, 1.0f, 0, &rect, 1);
}

void shutdown()
{
	for (auto &entry : g_gltfModels) if (entry.second) delete entry.second->impl;
	g_gltfModels.clear();
	if (g_api)
	{
		for (auto &kv : g_lightSpaceCubes)
			if (kv.second && kv.second != g_textures[kv.first.first])     // (made here, not a fallback)
				g_api->DestroyTexture(kv.second);
		for (auto &kv : g_textures)
			if (kv.second)
				g_api->DestroyTexture(kv.second);
		for (auto &kv : g_lookupTables)
			if (kv.second.first)
				g_api->DestroyTexture(kv.second.first);
		if (g_blackCube)
			g_api->DestroyTexture(g_blackCube);
		for (auto &kv : g_programs)
			if (kv.second)
				g_api->DestroyProgram(kv.second);
		for (int slot = 0; slot < 2; ++slot)
			for (auto &kv : g_models[slot])
				if (kv.second && kv.second->impl)
					for (const Part &p : kv.second->impl->parts)
					{
						g_api->DestroyBuffer(p.vertexBuffer);
						g_api->DestroyBuffer(p.indexBuffer);
					}
	}
	g_lightSpaceCubes.clear();
	g_blackCube = 0;
	g_textures.clear();
	g_lookupTables.clear();
	g_programs.clear();
	for (int slot = 0; slot < 2; ++slot)
	{
		for (auto &kv : g_models[slot])
			if (kv.second)
				delete kv.second->impl;
		g_models[slot].clear();
		g_animations[slot].clear();
	}
}

namespace
{
typedef void (*MapAssetsListener)(const std::unordered_set<const Sage::Asset *> &going);

std::vector<MapAssetsListener> &mapAssetsListeners()
{
	static std::vector<MapAssetsListener> v;
	return v;
}

const SageAssetManager *g_hookedTo = nullptr;
const SageAssetManager *g_hookedToRau = nullptr;

/// (2026-10-28) the map's streams are about to go: what was made from their assets, and everything kept by id (made from
/// the newest asset of that id, mostly one of the map's), let go. A second game on the same map crashed in Sage::textureDDS
/// (a shadow caster's texture asset of the first game's map stream, freed)
void forgetMapAssets(const std::unordered_set<const Sage::Asset *> &going)
{
	unsigned textures = 0;
	// (the light-space cubes first: one made of a texture that is not a cube is the asset's own texture, destroyed below)
	for (auto it = g_lightSpaceCubes.begin(); it != g_lightSpaceCubes.end();)
	{
		if (!going.count(it->first.first))
		{
			++it;
			continue;
		}
		const auto own = g_textures.find(it->first.first);
		if (g_api && it->second && (own == g_textures.end() || own->second != it->second))
			g_api->DestroyTexture(it->second);
		it = g_lightSpaceCubes.erase(it);
	}
	for (auto it = g_textures.begin(); it != g_textures.end();)
	{
		if (!going.count(it->first))
		{
			++it;
			continue;
		}
		if (g_api && it->second)
			g_api->DestroyTexture(it->second);
		++textures;
		it = g_textures.erase(it);
	}
	for (auto it = g_textureSizes.begin(); it != g_textureSizes.end();)
		it = going.count(it->first) ? g_textureSizes.erase(it) : std::next(it);
	for (auto it = g_lookupTables.begin(); it != g_lookupTables.end();)
	{
		if (!going.count(it->first))
		{
			++it;
			continue;
		}
		if (g_api && it->second.first)
			g_api->DestroyTexture(it->second.first);
		it = g_lookupTables.erase(it);
	}
	const size_t models = g_models[0].size() + g_models[1].size();
	const size_t animations = g_animations[0].size() + g_animations[1].size();
	for (int slot = 0; slot < 2; ++slot)
	{
		for (auto &kv : g_models[slot])
			if (kv.second && kv.second->impl)
			{
				if (g_api)
					for (const Part &p : kv.second->impl->parts)
					{
						g_api->DestroyBuffer(p.vertexBuffer);
						g_api->DestroyBuffer(p.indexBuffer);
					}
				delete kv.second->impl;
				kv.second->impl = nullptr;
			}
		g_models[slot].clear();
		g_animations[slot].clear();
	}
	g_overrides.clear();     // (its choices are by part)
	g_fxTextures.clear();
	g_environment.environmentMap = g_environment.cloudTexture = g_environment.macroTexture = nullptr;
	say("the map's %u assets go: %u textures, %u models, %u animations let go", (unsigned)going.size(), textures,
	    (unsigned)models, (unsigned)animations);
	for (MapAssetsListener f : mapAssetsListeners())
		f(going);
}
} // namespace

static void hookMapAssets()
{
	if (TheSageAssetManager && TheSageAssetManager != g_hookedTo)
	{
		g_hookedTo = TheSageAssetManager;
		TheSageAssetManager->onMapAssetsGoing(&forgetMapAssets);
	}
	if (TheRauAssetManager && TheRauAssetManager != g_hookedToRau)
	{
		g_hookedToRau = TheRauAssetManager;
		TheRauAssetManager->onMapAssetsGoing(&forgetMapAssets);
	}
}

void whenMapAssetsGo(void (*f)(const std::unordered_set<const Sage::Asset *> &going))
{
	std::vector<MapAssetsListener> &v = mapAssetsListeners();
	if (f && std::find(v.begin(), v.end(), f) == v.end())
		v.push_back(f);
	hookMapAssets();
}

} // namespace RA3Render
