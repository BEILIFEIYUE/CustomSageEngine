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

#include <cstdlib>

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
		if (off + len > a.size)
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

bool readHierarchy(const Asset &a, std::vector<W3DPivot> &out, std::string &error)
{
	Reader r(a);
	out.clear();
	const uint32_t n = r.u32(4), p = r.u32(8);
	if (!r.has(p, n * 100ull))
	{
		error = std::string(a.name) + ": pivots out of range";
		return false;
	}
	for (uint32_t k = 0; k < n; ++k)
	{
		const uint32_t b = p + 100 * k;
		W3DPivot v;
		v.name = r.u32(b);
		v.parent = (int)r.u32(b + 4);
		for (int i = 0; i < 3; ++i)
			v.translation[i] = r.f32(b + 8 + 4 * i);
		for (int i = 0; i < 4; ++i)
			v.rotation[i] = r.f32(b + 20 + 4 * i);
		for (int i = 0; i < 16; ++i)
			v.fixup[i] = r.f32(b + 36 + 4 * i);
		out.push_back(v);
	}
	return r.ok;
}

bool readContainer(const Asset &a, W3DContainerData &out, std::string &error)
{
	Reader r(a);
	out = W3DContainerData();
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
