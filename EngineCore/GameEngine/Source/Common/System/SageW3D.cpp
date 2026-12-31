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

// SageW3D.cpp -- see SageW3D.h. Standard library only.

#include "Common/SageW3D.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions

namespace Sage
{

namespace
{
// bounds-checked access to an instance
struct Reader
{
	const Asset &a;
	bool ok = true;
	explicit Reader(const Asset &asset) : a(asset) {}

	bool has(uint64_t off, uint64_t len)
	{
		if (!a.data || off + len > a.size)
			ok = false;
		return ok;
	}
	uint32_t u32(uint32_t off)
	{
		return has(off, 4) ? a.u32(off) : 0;
	}
	uint8_t u8(uint32_t off)
	{
		return has(off, 1) ? a.data[off] : 0;
	}
	float f32(uint32_t off)
	{
		uint32_t v = u32(off);
		float f;
		memcpy(&f, &v, 4);
		return f;
	}
	std::string str(uint32_t off) // {length, pointer}
	{
		uint32_t len = u32(off), p = u32(off + 4);
		if (!len || !has(p, len))
			return std::string();
		const char *s = reinterpret_cast<const char *>(a.data + p);
		return std::string(s, strnlen(s, len));
	}
};
} // namespace

const VertexElement *W3DMeshData::element(char usage, unsigned index) const
{
	for (const VertexElement &e : elements)
		if (e.usage == usage && e.index == index)
			return &e;
	return nullptr;
}

const ShaderConstant *W3DMeshData::constant(const char *name) const
{
	for (const ShaderConstant &c : constants)
		if (c.name == name)
			return &c;
	return nullptr;
}

bool readMesh(const Asset &a, W3DMeshData &m, std::string &error)
{
	Reader r(a);
	m = W3DMeshData();
	m.asset = &a;
	m.geometryType = r.u32(8);
	for (int k = 0; k < 3; ++k)
	{
		m.boundsMin[k] = r.f32(12 + 4 * k);
		m.boundsMax[k] = r.f32(24 + 4 * k);
		m.sphereCenter[k] = r.f32(40 + 4 * k);
	}
	m.sphereRadius = r.f32(36);
	m.hasAABTree = r.u32(88) != 0;
	m.hidden = r.u8(92) != 0;
	m.castShadow = r.u8(93) != 0;
	m.sortLevel = r.u8(94);

	// vertex data
	const uint32_t vd = r.u32(4);
	if (!vd || !r.has(vd, 28))
	{
		error = std::string(a.name) + ": no vertex data";
		return false;
	}
	m.vertexCount = r.u32(vd);
	m.stride = r.u32(vd + 4);
	const uint32_t vb = r.u32(vd + 8);
	const uint32_t declLen = r.u32(vd + 12), declPtr = r.u32(vd + 16);
	const uint32_t palCount = r.u32(vd + 20), palPtr = r.u32(vd + 24);
	if (!r.has(vb, (uint64_t)m.vertexCount * m.stride) || !r.has(declPtr, declLen) || !r.has(palPtr, palCount * 2ull))
	{
		error = std::string(a.name) + ": vertex data out of range";
		return false;
	}
	m.vertices = a.data + vb;
	m.declaration.assign(reinterpret_cast<const char *>(a.data + declPtr), strnlen(reinterpret_cast<const char *>(a.data + declPtr), declLen));
	// (0.6) Command & Conquer 3 and Kane's Wrath store it as a binary Direct3D 9 D3DVERTEXELEMENT9 array (u16 stream,
	// u16 offset, u8 type, u8 method, u8 usage, u8 usage index; it ends with stream 0xFF): written here as the text
	// declaration Red Alert 3 has, read below the same way
	const bool binary = declLen >= 8 && a.data[declPtr] == 0 && a.data[declPtr + 1] == 0;
	if (binary)
	{
		static const char USAGES[16] = {'p', 'w', 'i', 'n', 0, 't', 'g', 'b', 0, 0, 'c', 0, 0, 0, 0, 0};
		m.declaration.clear();
		for (uint32_t o = 0; o + 8 <= declLen; o += 8)
		{
			const uint8_t *el = a.data + declPtr + o;
			const unsigned stream = el[0] | el[1] << 8, offset = el[2] | el[3] << 8, type = el[4], usage = el[6], index = el[7];
			if (stream == 0xFF)
				break;
			// D3DDECLTYPE: FLOAT1..4 0..3, D3DCOLOR 4, UBYTE4 5, UBYTE4N 8
			const char *format = type <= 3 ? nullptr : type == 4 ? "4bgra" : type == 5 ? "4u8" : type == 8 ? "4u8n" : "";
			char floats[8];
			if (type <= 3)
			{
				snprintf(floats, sizeof(floats), "%uf32", type + 1);
				format = floats;
			}
			if (stream != 0 || usage >= 16 || !USAGES[usage] || !*format)
			{
				error = std::string(a.name) + ": vertex element stream " + std::to_string(stream) + " type " + std::to_string(type) +
				        " usage " + std::to_string(usage) + " is not read";
				return false;
			}
			char item[32];
			snprintf(item, sizeof(item), "%s%c%u:%02X:%s", m.declaration.empty() ? "" : " ", USAGES[usage], index, offset, format);
			m.declaration += item;
		}
	}
	for (uint32_t k = 0; k < palCount; ++k)
	{
		uint16_t v;
		memcpy(&v, a.data + palPtr + 2 * k, 2);
		m.palette.push_back(v);
	}
	// "p0:00:3f32 n0:0C:3f32 c0:18:4u8n ..."
	size_t pos = 0;
	while (pos < m.declaration.size())
	{
		size_t end = m.declaration.find(' ', pos);
		if (end == std::string::npos)
			end = m.declaration.size();
		std::string item = m.declaration.substr(pos, end - pos);
		pos = end + 1;
		if (item.empty())
			continue;
		size_t c1 = item.find(':'), c2 = item.find(':', c1 + 1);
		if (c1 == std::string::npos || c2 == std::string::npos || c1 < 1 || c2 + 2 > item.size())
		{
			error = std::string(a.name) + ": bad vertex declaration \"" + m.declaration + "\"";
			return false;
		}
		VertexElement e;
		e.usage = item[0];
		e.index = (unsigned)atoi(item.substr(1, c1 - 1).c_str());
		e.offset = (unsigned)strtoul(item.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 16);
		e.count = (unsigned)(item[c2 + 1] - '0');
		const std::string kind = item.substr(c2 + 2);
		if (kind == "f32")
			e.kind = VertexElement::F32;
		else if (kind == "u8n")
			e.kind = VertexElement::U8N;
		else if (kind == "u8")
			e.kind = VertexElement::U8;
		else if (kind == "bgra")
			e.kind = VertexElement::D3DCOLOR;
		else
		{
			error = std::string(a.name) + ": unknown vertex format " + kind;
			return false;
		}
		const unsigned bytes = e.count * (e.kind == VertexElement::F32 ? 4 : 1);
		if (e.count < 1 || e.count > 4 || e.offset + bytes > m.stride)
		{
			error = std::string(a.name) + ": vertex element outside the vertex: " + item;
			return false;
		}
		m.elements.push_back(e);
	}

	// triangles
	const uint32_t triCount = r.u32(52), triPtr = r.u32(56);
	if (!r.has(triPtr, triCount * 24ull))
	{
		error = std::string(a.name) + ": triangles out of range";
		return false;
	}
	m.indices.reserve(triCount * 3);
	for (uint32_t t = 0; t < triCount; ++t)
	{
		const uint32_t base = triPtr + 24 * t;
		const uint32_t n = r.u32(base), p = r.u32(base + 4);
		if (n != 3 || !r.has(p, 12))
		{
			error = std::string(a.name) + ": triangle without three vertices";
			return false;
		}
		for (int k = 0; k < 3; ++k)
		{
			const uint32_t v = r.u32(p + 4 * k);
			if (v >= m.vertexCount)
			{
				error = std::string(a.name) + ": vertex index out of range";
				return false;
			}
			m.indices.push_back(v);
		}
	}

	// shader material
	m.shaderName = r.str(60);
	m.techniqueName = r.str(68);
	m.techniqueIndex = r.u8(84);
	const uint32_t constCount = r.u32(76), constArray = r.u32(80);
	if (!r.has(constArray, constCount * 4ull))
	{
		error = std::string(a.name) + ": shader constants out of range";
		return false;
	}
	static const uint32_t kTexture = hash("FXShaderConstantTexture");
	static const uint32_t kFloat = hash("FXShaderConstantFloat");
	static const uint32_t kInt = hash("FXShaderConstantInt");
	static const uint32_t kBool = hash("FXShaderConstantBool");
	for (uint32_t k = 0; k < constCount; ++k)
	{
		const uint32_t c = r.u32(constArray + 4 * k);
		if (!r.has(c, 16))
			break;
		ShaderConstant sc = {};
		sc.name = r.str(c + 4);
		const uint32_t type = r.u32(c);
		if (type == kFloat)
		{
			sc.kind = ShaderConstant::FLOAT;
			const uint32_t n = r.u32(c + 12), p = r.u32(c + 16);
			sc.count = n > 4 ? 4 : n;
			if (r.has(p, sc.count * 4ull))
				for (uint32_t i = 0; i < sc.count; ++i)
					sc.values[i] = r.f32(p + 4 * i);
		}
		else if (type == kInt)
		{
			sc.kind = ShaderConstant::INT;
			sc.intValue = (int)r.u32(c + 12);
		}
		else if (type == kBool)
		{
			sc.kind = ShaderConstant::BOOL;
			sc.boolValue = r.u8(c + 12) != 0;
		}
		else if (type == kTexture)
		{
			sc.kind = ShaderConstant::TEXTURE;
			sc.texture = a.reference(c + 12);
		}
		else
			continue;
		m.constants.push_back(sc);
	}
	if (!r.ok)
	{
		error = std::string(a.name) + ": data out of range";
		return false;
	}
	return true;
}

bool readCollisionBox(const Asset &a, W3DCollisionBoxData &out, std::string &error)
{
	Reader r(a);
	out = W3DCollisionBoxData();
	out.asset = &a;
	if (!a.data || a.size < 29)
	{
		error = std::string(a.name ? a.name : "W3DCollisionBox") + ": truncated collision box";
		return false;
	}
	for (int k = 0; k < 3; ++k)
	{
		out.center[k] = r.f32(4 + 4 * k);
		out.extent[k] = r.f32(16 + 4 * k);
	}
	out.joypadPickingOnly = r.u8(28) != 0;
	return r.ok;
}

bool readHierarchy(const Asset &a, std::vector<W3DPivot> &out, std::string &error)
{
	Reader r(a);
	out.clear();
	const uint32_t n = r.u32(4), p = r.u32(8);
	// a pivot: {name, parent, translation, rotation, fixup}; Command & Conquer 3 and Kane's Wrath name it by a string
	// {length, pointer} (104 bytes; its pointer is relocated), the others by the name's hash (100 bytes)
	const bool named = n && a.isPointerSlot(p + 4);
	const uint32_t stride = named ? 104 : 100, at = named ? 8 : 4;
	if (!r.has(p, (uint64_t)n * stride))
	{
		error = std::string(a.name) + ": pivots out of range";
		return false;
	}
	for (uint32_t k = 0; k < n; ++k)
	{
		const uint32_t b = p + stride * k;
		W3DPivot v;
		v.name = named ? hash(r.str(b).c_str()) : r.u32(b);
		v.parent = (int)r.u32(b + at);
		for (int i = 0; i < 3; ++i)
			v.translation[i] = r.f32(b + at + 4 + 4 * i);
		for (int i = 0; i < 4; ++i)
			v.rotation[i] = r.f32(b + at + 16 + 4 * i);
		for (int i = 0; i < 16; ++i)
			v.fixup[i] = r.f32(b + at + 32 + 4 * i);
		out.push_back(v);
	}
	return r.ok;
}

bool readContainer(const Asset &a, W3DContainerData &out, std::string &error)
{
	Reader r(a);
	out = W3DContainerData();
	if (!a.data || a.size < 16)
	{
		error = std::string(a.name) + (a.data ? ": too short" : ": no data loaded");
		return false;
	}
	out.hierarchy = a.reference(4);
	const uint32_t n = r.u32(8), p = r.u32(12);
	if (!r.has(p, n * 16ull))
	{
		error = std::string(a.name) + ": sub-objects out of range";
		return false;
	}
	for (uint32_t k = 0; k < n; ++k)
	{
		const uint32_t b = p + 16 * k;
		W3DSubObject s;
		s.bone = r.u32(b);
		s.id = r.str(b + 4);
		s.object = a.reference(b + 12);
		out.subObjects.push_back(s);
	}
	return r.ok;
}

namespace
{
void normalize4(float *q)
{
	const float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
	if (n > 0)
		for (int i = 0; i < 4; ++i)
			q[i] /= n;
}

void slerp(const float *a, const float *b0, float t, float *out)
{
	float b[4] = {b0[0], b0[1], b0[2], b0[3]};
	float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
	if (d < 0)  // the short way round
	{
		for (float &x : b)
			x = -x;
		d = -d;
	}
	if (d > 0.9995f)
	{
		for (int i = 0; i < 4; ++i)
			out[i] = a[i] + (b[i] - a[i]) * t;
	}
	else
	{
		const float th = DETMATH_acosf(d > 1 ? 1 : d);
		const float sa = DETMATH_sinf((1 - t) * th), sb = DETMATH_sinf(t * th);
		for (int i = 0; i < 4; ++i)
			out[i] = a[i] * sa + b[i] * sb;
	}
	normalize4(out);
}

// adaptive delta filter table, as in WW3D2/motchan.cpp
float deltaFilter(unsigned i)
{
	static float table[256];
	static bool ready = false;
	if (!ready)
	{
		for (int k = 0; k < 16; ++k)
			table[k] = cr_powf(10.0f, (float)(k - 8));	// CustomSageEngine (M2): CORE-MATH always (built on first use,
		for (int k = 0; k < 240; ++k)						// whatever game that is in)
			table[16 + k] = 1.0f - cr_sinf(90.0f * (float)k / 240.0f * 3.14159265f / 180.0f);
		ready = true;
	}
	return table[i & 255];
}
} // namespace

bool readAnimation(const Asset &a, W3DAnimationData &out, std::string &error)
{
	Reader r(a);
	out = W3DAnimationData();
	out.asset = &a;
	out.hierarchy = a.reference(4);
	out.frameCount = r.u32(8);
	out.frameRate = r.u32(12);
	const uint32_t n = r.u32(16), arr = r.u32(20);
	if (!out.frameCount || out.frameCount > 100000 || !r.has(arr, n * 4ull))
	{
		error = std::string(a.name) + ": bad animation header";
		return false;
	}
	static const uint32_t kTimecoded = hash("AnimationChannelTimecoded");
	static const uint32_t kDelta = hash("AnimationChannelDelta");
	const unsigned frames = out.frameCount;
	for (uint32_t k = 0; k < n; ++k)
	{
		const uint32_t c = r.u32(arr + 4 * k);
		if (!r.has(c, 36))
			break;
		W3DAnimChannel ch;
		const uint32_t type = r.u32(c);
		ch.type = (W3DAnimChannel::Type)r.u32(c + 4);
		ch.vectorLen = r.u32(c + 12);
		ch.pivot = r.u32(c + 16) & 0xFFFF;
		if (ch.type > W3DAnimChannel::VISIBILITY || ch.vectorLen < 1 || ch.vectorLen > 4)
			continue;
		const unsigned vl = ch.vectorLen;
		ch.values.assign((size_t)frames * vl, 0.0f);
		if (type == kTimecoded)
		{
			const uint32_t nk = r.u32(c + 20), pk = r.u32(c + 24);
			const uint32_t nv = r.u32(c + 28), pv = r.u32(c + 32);
			if (!nk || nv < nk * vl || !r.has(pk, nk * 2ull) || !r.has(pv, nv * 4ull))
				continue;
			std::vector<unsigned> keyFrame(nk);
			std::vector<bool> step(nk);
			for (uint32_t i = 0; i < nk; ++i)
			{
				uint16_t v;
				memcpy(&v, a.data + pk + 2 * i, 2);
				keyFrame[i] = v & 0x7FFF;
				step[i] = (v & 0x8000) != 0;
			}
			auto key = [&](uint32_t i, unsigned j) { return r.f32(pv + 4 * (i * vl + j)); };
			uint32_t prev = 0;
			for (unsigned f = 0; f < frames; ++f)
			{
				while (prev + 1 < nk && keyFrame[prev + 1] <= f)
					++prev;
				float *dst = &ch.values[(size_t)f * vl];
				const bool before = keyFrame[prev] > f;
				const uint32_t next = prev + 1;
				if (before || next >= nk || keyFrame[prev] == f || step[next])
				{
					for (unsigned j = 0; j < vl; ++j)
						dst[j] = key(prev, j);   // before the first key, on a key, after the last, or a step move
				}
				else
				{
					const float t = (float)(f - keyFrame[prev]) / (float)(keyFrame[next] - keyFrame[prev]);
					float pa[4], pb[4];
					for (unsigned j = 0; j < vl; ++j)
					{
						pa[j] = key(prev, j);
						pb[j] = key(next, j);
					}
					if (vl == 4)
						slerp(pa, pb, t, dst);
					else
						for (unsigned j = 0; j < vl; ++j)
							dst[j] = pa[j] + (pb[j] - pa[j]) * t;
				}
				if (vl == 4)
					normalize4(dst);
			}
		}
		else if (type == kDelta)
		{
			if (!r.has(c, 44))
				continue;
			const float scale = r.f32(c + 20);
			const uint32_t ni = r.u32(c + 24), pi = r.u32(c + 28);
			const uint32_t bits = r.u32(c + 32);
			const uint32_t nd = r.u32(c + 36), pd = r.u32(c + 40);
			if (ni < vl || !r.has(pi, ni * 4ull) || !r.has(pd, nd) || (bits != 4 && bits != 8))
				continue;
			const uint32_t packet = 1 + 16 * bits / 8;
			float cur[4];
			for (unsigned j = 0; j < vl; ++j)
				cur[j] = ch.values[j] = r.f32(pi + 4 * j);
			bool ok = true;
			for (unsigned f = 1, block = 0; f < frames && ok; f += 16, ++block)
			{
				for (unsigned j = 0; j < vl && ok; ++j)
				{
					const uint32_t base = (block * vl + j) * packet;
					if (base + packet > nd)
					{
						ok = false;
						break;
					}
					const uint8_t *p = a.data + pd + base;
					const float filt = deltaFilter(p[0]) * scale;
					for (unsigned k2 = 0; k2 < 16 && f + k2 < frames; ++k2)
					{
						int q;
						if (bits == 4)
						{
							q = (k2 & 1) ? (p[1 + k2 / 2] >> 4) : (p[1 + k2 / 2] & 15);
							if (q & 8)
								q -= 16;
							cur[j] += (float)q * filt;
						}
						else
						{
							q = p[1 + k2];
							if (q & 0x80)
								q -= 256;
							cur[j] += (float)q / 16.0f * filt;
						}
						ch.values[(size_t)(f + k2) * vl + j] = cur[j];
					}
				}
			}
			if (vl == 4)
				for (unsigned f = 0; f < frames; ++f)
					normalize4(&ch.values[(size_t)f * vl]);
		}
		else
			continue;
		out.channels.push_back(ch);
	}
	return r.ok;
}

bool textureDDS(const Asset &a, const uint8_t *&dds, uint32_t &size)
{
	Reader r(a);
	const uint32_t p = r.u32(4);
	size = r.u32(8);
	if (!r.ok || !r.has(p, size) || size < 128 || memcmp(a.data + p, "DDS ", 4) != 0)
		return false;
	dds = a.data + p;
	return true;
}

} // namespace Sage
