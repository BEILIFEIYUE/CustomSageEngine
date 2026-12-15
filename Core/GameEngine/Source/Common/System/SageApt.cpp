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

// SageApt.cpp -- OpenCNC (Red Alert 3, R7.2): see SageApt.h. Standard library only.

#include "Common/SageApt.h"
#include "Common/SageW3D.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace Sage
{
namespace Apt
{

namespace
{

const uint32_t SIGNATURE = 0x09876543;

// sizes of the fixed records
const uint32_t PLACE_SIZE = 64;
const uint32_t BUTTON_RECORD_SIZE = 68;

/// bounds-checked reading of a file whose pointers are offsets in it
class Reader
{
public:
	Reader(const uint8_t *data, size_t size) : m_data(data), m_size(size) {}

	bool ok = true;

	bool has(uint64_t offset, uint64_t length) const { return offset + length <= m_size; }
	uint32_t u32(uint64_t offset)
	{
		if (!has(offset, 4))
		{
			ok = false;
			return 0;
		}
		uint32_t v;
		memcpy(&v, m_data + offset, 4);
		return v;
	}
	int32_t i32(uint64_t offset) { return static_cast<int32_t>(u32(offset)); }
	float f32(uint64_t offset)
	{
		const uint32_t v = u32(offset);
		float f;
		memcpy(&f, &v, 4);
		return f;
	}
	uint16_t u16(uint64_t offset)
	{
		if (!has(offset, 2))
		{
			ok = false;
			return 0;
		}
		uint16_t v;
		memcpy(&v, m_data + offset, 2);
		return v;
	}
	/// the NUL-terminated string at an offset ("" for 0)
	std::string str(uint32_t offset)
	{
		if (offset == 0)
			return std::string();
		if (offset >= m_size)
		{
			ok = false;
			return std::string();
		}
		const void *end = memchr(m_data + offset, 0, m_size - offset);
		if (!end)
		{
			ok = false;
			return std::string();
		}
		return std::string(reinterpret_cast<const char *>(m_data + offset),
		                   static_cast<const uint8_t *>(end) - (m_data + offset));
	}
	/// count records of `size` bytes at offset fit in the file
	bool fits(uint32_t offset, uint32_t count, uint32_t size)
	{
		if (count && !has(offset, static_cast<uint64_t>(count) * size))
			ok = false;
		return ok;
	}
	Rect rect(uint64_t o)
	{
		Rect r;
		r.x0 = f32(o);
		r.y0 = f32(o + 4);
		r.x1 = f32(o + 8);
		r.y1 = f32(o + 12);
		return r;
	}
	Matrix matrix(uint64_t o)
	{
		Matrix m;
		m.m00 = f32(o);
		m.m01 = f32(o + 4);
		m.m10 = f32(o + 8);
		m.m11 = f32(o + 12);
		m.tx = f32(o + 16);
		m.ty = f32(o + 20);
		return m;
	}

private:
	const uint8_t *m_data;
	size_t m_size;
};

bool sameNoCase(const std::string &a, const char *b)
{
	const size_t n = strlen(b);
	if (a.size() != n)
		return false;
	for (size_t i = 0; i < n; ++i)
		if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i])))
			return false;
	return true;
}

std::string lower(std::string s)
{
	for (char &c : s)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return s;
}

/// a float as the dumps write it (%g, no "-0"; tools/sage/apt.py writes the same)
std::string num(float f)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%g", static_cast<double>(f));
	return strcmp(buf, "-0") == 0 ? std::string("0") : std::string(buf);
}

std::string nums(const float *f, int n)
{
	std::string s;
	for (int i = 0; i < n; ++i)
	{
		if (i)
			s += ',';
		s += num(f[i]);
	}
	return s;
}

std::string rectText(const Rect &r)
{
	const float f[4] = {r.x0, r.y0, r.x1, r.y1};
	return nums(f, 4);
}

std::string matrixText(const Matrix &m)
{
	const float f[6] = {m.m00, m.m01, m.m10, m.m11, m.tx, m.ty};
	return nums(f, 6);
}

std::string textf(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	return buf;
}

void readFrames(Reader &r, uint32_t count, uint32_t offset, std::vector<Frame> &frames)
{
	if (!r.fits(offset, count, 8))
		return;
	frames.resize(count);
	for (uint32_t f = 0; f < count && r.ok; ++f)
	{
		const uint32_t n = r.u32(offset + 8 * f);
		const uint32_t items = r.u32(offset + 8 * f + 4);
		if (!r.fits(items, n, 4))
			return;
		frames[f].items.resize(n);
		for (uint32_t k = 0; k < n && r.ok; ++k)
		{
			const uint32_t o = r.u32(items + 4 * k);
			FrameItem &it = frames[f].items[k];
			it.type = static_cast<ItemType>(r.u32(o));
			switch (it.type)
			{
				case ITEM_ACTION:
					it.code = r.u32(o + 4);
					break;
				case ITEM_LABEL:
					it.name = r.str(r.u32(o + 4));
					it.flags = r.u32(o + 8);
					it.frame = r.u32(o + 12);
					break;
				case ITEM_PLACE:
				{
					if (!r.fits(o, 1, PLACE_SIZE))
						return;
					it.flags = r.u32(o + 4);
					it.depth = r.i32(o + 8);
					it.character = r.i32(o + 12);
					it.matrix = r.matrix(o + 16);
					it.color = r.u32(o + 40);
					it.unknown = r.u32(o + 44);
					it.ratio = r.f32(o + 48);
					it.name = r.str(r.u32(o + 52));
					it.clipDepth = r.i32(o + 56);
					const uint32_t ca = r.u32(o + 60);
					if (ca)
					{
						const uint32_t events = r.u32(ca);
						const uint32_t arr = r.u32(ca + 4);
						if (!r.fits(arr, events, 12))
							return;
						it.clipEvents.resize(events);
						for (uint32_t e = 0; e < events; ++e)
						{
							it.clipEvents[e].flags = r.u32(arr + 12 * e);
							it.clipEvents[e].key = r.u32(arr + 12 * e + 4);
							it.clipEvents[e].code = r.u32(arr + 12 * e + 8);
						}
					}
					break;
				}
				case ITEM_REMOVE:
					it.depth = r.i32(o + 4);
					break;
				case ITEM_BACKGROUND:
					it.color = r.u32(o + 4);
					break;
				case ITEM_INITACTION:
					it.sprite = r.u32(o + 4);
					it.code = r.u32(o + 8);
					break;
				default:	// (sounds: their fields, as they are)
					it.flags = r.u32(o + 4);
					it.depth = r.i32(o + 8);
					it.code = r.u32(o + 12);
					break;
			}
		}
	}
}

void readCharacter(Reader &r, uint32_t o, Character &ch)
{
	ch.type = static_cast<CharacterType>(r.u32(o));
	if (r.u32(o + 4) != SIGNATURE)
	{
		r.ok = false;
		return;
	}
	switch (ch.type)
	{
		case CHARACTER_SPRITE:
			readFrames(r, r.u32(o + 8), r.u32(o + 12), ch.frames);
			break;
		case CHARACTER_SHAPE:
			ch.bounds = r.rect(o + 8);
			ch.geometry = r.u32(o + 24);
			break;
		case CHARACTER_IMAGE:
			ch.image = r.u32(o + 8);
			break;
		case CHARACTER_EDITTEXT:
			ch.bounds = r.rect(o + 8);
			ch.font = r.u32(o + 24);
			ch.align = r.u32(o + 28);
			ch.color = r.u32(o + 32);
			ch.height = r.f32(o + 36);
			ch.readOnly = r.u32(o + 40) != 0;
			ch.multiline = r.u32(o + 44) != 0;
			ch.wordWrap = r.u32(o + 48) != 0;
			ch.text = r.str(r.u32(o + 52));
			ch.variable = r.str(r.u32(o + 56));
			break;
		case CHARACTER_FONT:
		{
			ch.text = r.str(r.u32(o + 8));
			const uint32_t n = r.u32(o + 12);
			const uint32_t arr = r.u32(o + 16);
			if (!r.fits(arr, n, 4))
				return;
			ch.glyphs.resize(n);
			for (uint32_t k = 0; k < n; ++k)
				ch.glyphs[k] = r.u32(arr + 4 * k);
			break;
		}
		case CHARACTER_BUTTON:
		{
			ch.menu = r.u32(o + 8) != 0;
			ch.bounds = r.rect(o + 12);
			const uint32_t triangles = r.u32(o + 28);
			const uint32_t vertices = r.u32(o + 32);
			const uint32_t vp = r.u32(o + 36);
			const uint32_t tp = r.u32(o + 40);
			const uint32_t records = r.u32(o + 44);
			const uint32_t rp = r.u32(o + 48);
			const uint32_t actions = r.u32(o + 52);
			const uint32_t ap = r.u32(o + 56);
			if (!r.fits(vp, vertices, 8) || !r.fits(tp, triangles, 6) || !r.fits(rp, records, BUTTON_RECORD_SIZE)
			    || !r.fits(ap, actions, 8))
				return;
			ch.vertices.resize(vertices);
			for (uint32_t k = 0; k < vertices; ++k)
			{
				ch.vertices[k].x = r.f32(vp + 8 * k);
				ch.vertices[k].y = r.f32(vp + 8 * k + 4);
			}
			ch.triangles.resize(3 * triangles);
			for (uint32_t k = 0; k < 3 * triangles; ++k)
				ch.triangles[k] = r.u16(tp + 2 * k);
			ch.records.resize(records);
			for (uint32_t k = 0; k < records; ++k)
			{
				const uint32_t b = rp + BUTTON_RECORD_SIZE * k;
				ButtonRecord &rec = ch.records[k];
				rec.states = r.u32(b);
				rec.character = r.u32(b + 4);
				rec.depth = r.i32(b + 8);
				rec.matrix = r.matrix(b + 12);
				for (int q = 0; q < 4; ++q)
				{
					rec.multiply[q] = r.f32(b + 36 + 4 * q);
					rec.add[q] = r.f32(b + 52 + 4 * q);
				}
			}
			ch.actions.resize(actions);
			for (uint32_t k = 0; k < actions; ++k)
			{
				ch.actions[k].conditions = r.u32(ap + 8 * k);
				ch.actions[k].code = r.u32(ap + 8 * k + 4);
			}
			break;
		}
		case CHARACTER_MORPH:
			ch.morphStart = r.u32(o + 8);
			ch.morphEnd = r.u32(o + 12);
			break;
		default:
			for (int k = 0; k < 4; ++k)
				ch.raw[k] = r.u32(o + 8 + 4 * k);
			break;
	}
}

void dumpFrames(const std::vector<Frame> &frames, std::vector<std::string> &out)
{
	for (size_t f = 0; f < frames.size(); ++f)
	{
		out.push_back(textf("  frame %u", static_cast<unsigned>(f)));
		for (const FrameItem &it : frames[f].items)
		{
			switch (it.type)
			{
				case ITEM_ACTION:
				{
					std::string s = "    action";
					for (const Control &c : it.controls)
					{
						switch (c.kind)
						{
							case Control::STOP: s += " stop"; break;
							case Control::PLAY: s += " play"; break;
							case Control::GOTO_FRAME: s += textf(" goto %u", c.frame); break;
							case Control::GOTO_LABEL: s += " goto \"" + c.label + "\""; break;
							case Control::SET_VISIBLE: s += (c.frame ? " show \"" : " hide \"") + c.label + "\""; break;
						}
					}
					out.push_back(s);
					break;
				}
				case ITEM_LABEL:
					out.push_back(textf("    label \"%s\" frame=%u flags=%x", it.name.c_str(), it.frame, it.flags));
					break;
				case ITEM_PLACE:
				{
					std::string s = textf("    place flags=%u depth=%d", it.flags, it.depth);
					if (it.flags & PLACE_CHARACTER)
						s += textf(" character=%d", it.character);
					if (it.flags & PLACE_MATRIX)
						s += " matrix=" + matrixText(it.matrix);
					if (it.flags & PLACE_COLOR)
						s += textf(" color=%08x", it.color);
					if (it.flags & PLACE_RATIO)
						s += " ratio=" + num(it.ratio);
					if (it.flags & PLACE_NAME)
						s += " name=\"" + it.name + "\"";
					if (it.flags & PLACE_CLIPDEPTH)
						s += textf(" clipdepth=%d", it.clipDepth);
					out.push_back(s);
					for (const ClipEvent &e : it.clipEvents)
						out.push_back(textf("      clipaction flags=%x key=%u", e.flags, e.key));
					break;
				}
				case ITEM_REMOVE:
					out.push_back(textf("    remove depth=%d", it.depth));
					break;
				case ITEM_BACKGROUND:
					out.push_back(textf("    background %08x", it.color));
					break;
				case ITEM_INITACTION:
					out.push_back(textf("    initaction sprite=%u", it.sprite));
					break;
				default:
				{
					static const char *const names[] = {"", "", "", "", "", "", "sound", "stopsound"};
					const char *n = it.type < 8 ? names[it.type] : "";
					std::string k = *n ? std::string(n) : textf("item%u", static_cast<unsigned>(it.type));
					out.push_back(textf("    %s %x %x %x", k.c_str(), it.flags, static_cast<uint32_t>(it.depth), it.code));
					break;
				}
			}
		}
	}
}

/// an .ru colour "R:G:B:A" from fields[i..i+3] as ARGB
uint32_t ruColor(const std::vector<std::string> &f, size_t i)
{
	const uint32_t r = static_cast<uint32_t>(atoi(f[i].c_str())) & 255;
	const uint32_t g = static_cast<uint32_t>(atoi(f[i + 1].c_str())) & 255;
	const uint32_t b = static_cast<uint32_t>(atoi(f[i + 2].c_str())) & 255;
	const uint32_t a = static_cast<uint32_t>(atoi(f[i + 3].c_str())) & 255;
	return (a << 24) | (r << 16) | (g << 8) | b;
}

std::vector<std::string> splitColons(const std::string &s)
{
	std::vector<std::string> out;
	size_t start = 0;
	for (;;)
	{
		const size_t c = s.find(':', start);
		out.push_back(s.substr(start, c == std::string::npos ? std::string::npos : c - start));
		if (c == std::string::npos)
			break;
		start = c + 1;
	}
	return out;
}

float ruFloat(const std::string &s)
{
	return static_cast<float>(strtod(s.c_str(), nullptr));
}

// --- action code ---------------------------------------------------------------------------------
// The arguments of the instructions (EA's action code): 'a' aligns to 4 bytes, 'b' a byte, 'h' 2 bytes, 'i' 4
// bytes; 0: an instruction without arguments; nullptr: unknown. The table was checked against EA's listings (.tac)
// of 171 screens: the instructions of 2888 frames' code are the same (tools/sage/README.md). 0x96 (push) and 0xA7
// (pushssm) only appear in Command & Conquer 3's screens: its 71 screens' 1963 frames are the same as their .tac.
// 0x58 (no arguments, meaning unknown) appears once, in Kane's Wrath's PhaseBar; the code after it reads to its end.
const char *const g_arguments[256] =
{
	// 0x00
	"", nullptr, nullptr, nullptr, "", "", "", "", "", "", "", "", "", "", "", "",
	// 0x10
	"", "", "", "", "", "", nullptr, "", "", nullptr, nullptr, nullptr, "", "", nullptr, nullptr,
	// 0x20
	"", "", "", "", "", "", "", "", "", "", "", "", "", nullptr, nullptr, nullptr,
	// 0x30
	"", "", "", "", "", "", "", "", nullptr, nullptr, "", "", "", "", "", "",
	// 0x40
	"", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "",
	// 0x50
	"", "", "", "", "", "", nullptr, nullptr, "", "", "", "", nullptr, "", "", nullptr,
	// 0x60
	"", "", "", "", "", "", "", "", "", "", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	// 0x70
	"", "", "", "", "", "", "", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	// 0x80
	nullptr, "ai", nullptr, "aii", nullptr, nullptr, nullptr, "ai", "aii", nullptr, nullptr, "ai", "ai", nullptr, nullptr, nullptr,
	// 0x90
	nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "aii", nullptr, nullptr, "ai", "", nullptr, nullptr, "ai", nullptr, "ai",
	// 0xA0
	nullptr, "ai", "b", "h", "ai", "ai", "ai", "ai", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "b", "b",
	// 0xB0
	"b", "b", "b", "b", "i", "b", "h", "i", nullptr, "b", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	// 0xC0..0xFF
	nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

enum Opcodes : uint8_t
{
	OP_END = 0x00, OP_PLAY = 0x06, OP_STOP = 0x07, OP_SET_PROPERTY = 0x23, OP_SET_MEMBER = 0x4F, OP_PUSH_TRUE = 0x73,
	OP_PUSH_FALSE = 0x74, OP_PUSH_STRING_GET_VARIABLE = 0xA4, OP_PUSH_CONSTANT_GET_VARIABLE = 0xAE, OP_GOTO_FRAME = 0x81, OP_CONSTANTS = 0x88, OP_GOTO_LABEL = 0x8C,
	OP_FUNCTION2 = 0x8E, OP_JUMP = 0x99, OP_FUNCTION = 0x9B, OP_IF = 0x9D, OP_GOTO_FRAME2 = 0x9F, OP_PUSH_STRING = 0xA1,
	OP_PUSH_CONSTANT = 0xA2, OP_PUSH_CONSTANT16 = 0xA3, OP_PUSH_BYTE = 0xB5, OP_PUSH_SHORT = 0xB6, OP_PUSH_LONG = 0xB7,
};

struct Instruction
{
	uint32_t offset = 0;
	uint8_t op = 0;
	uint32_t args[2] = {0, 0};
	bool conditional = false;	///< a forward jump before it can skip it
};

/// the instructions of the code at its top level (functions skipped), in order; stops at its end, an unknown
/// instruction or the end of the file
std::vector<Instruction> topLevel(const std::vector<uint8_t> &apt, uint32_t code)
{
	std::vector<Instruction> out;
	Reader r(apt.data(), apt.size());
	uint64_t o = code;
	while (o < apt.size() && out.size() < 100000)
	{
		const uint8_t op = apt[o];
		if (op == OP_FUNCTION2 || op == OP_FUNCTION)
		{
			// name, parameters, (FUNCTION2: registers and flags), their table, the body's size, 8 bytes: the body follows
			const uint64_t p = (o + 1 + 3) & ~3ull;
			const uint32_t size = op == OP_FUNCTION2 ? r.u32(p + 16) : r.u32(p + 12);
			o = p + (op == OP_FUNCTION2 ? 28 : 24) + size;
			if (!r.ok)
				break;
			continue;
		}
		const char *spec = g_arguments[op];
		if (!spec)
			break;
		Instruction in;
		in.offset = static_cast<uint32_t>(o);
		in.op = op;
		uint64_t a = o + 1;
		int n = 0;
		for (const char *f = spec; *f; ++f)
		{
			uint32_t v = 0;
			switch (*f)
			{
				case 'a': a = (a + 3) & ~3ull; continue;
				case 'b': v = a < apt.size() ? apt[a] : 0; a += 1; break;
				case 'h': v = r.u16(a); a += 2; break;
				default: v = r.u32(a); a += 4; break;
			}
			if (n < 2)
				in.args[n++] = v;
		}
		if (!r.ok)
			break;
		out.push_back(in);
		if (op == OP_END)
			break;
		o = a;
	}
	// what forward jumps can skip (the offset is from the next instruction)
	for (size_t i = 0; i < out.size(); ++i)
	{
		if (out[i].op != OP_JUMP && out[i].op != OP_IF)
			continue;
		const int64_t next = ((out[i].offset + 1 + 3) & ~3ll) + 4;
		const int64_t target = next + static_cast<int32_t>(out[i].args[0]);
		for (size_t k = i + 1; k < out.size() && out[k].offset < target; ++k)
			out[k].conditional = true;
	}
	return out;
}

} // namespace

//-------------------------------------------------------------------------------------------------
std::vector<Control> frameControls(const std::vector<uint8_t> &apt, const std::vector<Constant> &constants, uint32_t code)
{
	std::vector<Control> controls;
	const std::vector<Instruction> code1 = topLevel(apt, code);
	Reader r(apt.data(), apt.size());
	std::vector<uint32_t> pool;		// the constants the code pushes by index: indices into the movie's
	auto constant = [&](uint32_t index, std::string &out) {
		if (index >= pool.size() || pool[index] >= constants.size() || constants[pool[index]].type != 1)
			return false;
		out = constants[pool[index]].string;
		return true;
	};
	for (size_t i = 0; i < code1.size(); ++i)
	{
		const Instruction &in = code1[i];
		if (in.op == OP_CONSTANTS)
		{
			pool.clear();
			const uint32_t n = in.args[0];
			if (r.fits(in.args[1], n, 4))
				for (uint32_t k = 0; k < n; ++k)
					pool.push_back(r.u32(in.args[1] + 4 * k));
			continue;
		}
		if (in.conditional)
			continue;
		Control c;
		// a string the instruction pushes (a literal, or a constant by its index)
		auto pushed = [&](const Instruction &p, std::string &out) {
			if (p.op == OP_PUSH_STRING || p.op == OP_PUSH_STRING_GET_VARIABLE)
			{
				out = r.str(p.args[0]);
				return true;
			}
			if (p.op == OP_PUSH_CONSTANT || p.op == OP_PUSH_CONSTANT16 || p.op == OP_PUSH_CONSTANT_GET_VARIABLE)
				return constant(p.args[0], out);
			return false;
		};
		switch (in.op)
		{
			case OP_SET_MEMBER:
			case OP_SET_PROPERTY:
			{
				// (R7.6) child._visible = true / false; setProperty("child", 7, true / false)
				if (i < 3)
					continue;
				const Instruction &t = code1[i - 3], &p = code1[i - 2], &v = code1[i - 1];
				if (v.op != OP_PUSH_TRUE && v.op != OP_PUSH_FALSE)
					continue;
				std::string name, property;
				if (in.op == OP_SET_MEMBER)
				{
					if ((t.op != OP_PUSH_STRING_GET_VARIABLE && t.op != OP_PUSH_CONSTANT_GET_VARIABLE) || !pushed(t, name)
					    || !pushed(p, property) || property != "_visible")
						continue;
				}
				else if (t.op == OP_PUSH_STRING_GET_VARIABLE || t.op == OP_PUSH_CONSTANT_GET_VARIABLE || !pushed(t, name)
				         || p.op != OP_PUSH_BYTE || p.args[0] != 7)
					continue;
				if (name.empty() || name.find_first_of("./:") != std::string::npos)
					continue;	// (itself, or further away: the scripts' business)
				c.kind = Control::SET_VISIBLE;
				c.label = name;
				c.frame = v.op == OP_PUSH_TRUE ? 1 : 0;
				break;
			}
			case OP_STOP:
				c.kind = Control::STOP;
				break;
			case OP_PLAY:
				c.kind = Control::PLAY;
				break;
			case OP_GOTO_FRAME:
				c.kind = Control::GOTO_FRAME;
				c.frame = in.args[0];
				break;
			case OP_GOTO_LABEL:
				c.kind = Control::GOTO_LABEL;
				c.label = r.str(in.args[0]);
				break;
			case OP_GOTO_FRAME2:
			{
				// the frame or label: what the instruction before pushed, if it is a constant
				if (i == 0)
					continue;
				const Instruction &p = code1[i - 1];
				std::string label;
				bool number = false;
				uint32_t frame = 0;
				if (p.op == OP_PUSH_STRING)
					label = r.str(p.args[0]);
				else if ((p.op == OP_PUSH_CONSTANT || p.op == OP_PUSH_CONSTANT16) && constant(p.args[0], label))
					;
				else if (p.op == OP_PUSH_BYTE || p.op == OP_PUSH_SHORT || p.op == OP_PUSH_LONG)
				{
					number = true;
					const int32_t v = p.op == OP_PUSH_BYTE ? static_cast<int8_t>(p.args[0])
						: p.op == OP_PUSH_SHORT ? static_cast<int16_t>(p.args[0]) : static_cast<int32_t>(p.args[0]);
					if (v < 1)
						continue;
					frame = static_cast<uint32_t>(v - 1);	// (frame numbers count from 1)
				}
				else
					continue;	// (computed: the scripts' business)
				if (!number && !label.empty() && label.find_first_not_of("0123456789") == std::string::npos)
				{
					number = true;
					frame = static_cast<uint32_t>(atoi(label.c_str()) - 1);
				}
				if (number)
				{
					c.kind = Control::GOTO_FRAME;
					c.frame = frame;
				}
				else
				{
					c.kind = Control::GOTO_LABEL;
					c.label = label;
				}
				controls.push_back(c);
				Control after;
				after.kind = (in.args[0] & 1) ? Control::PLAY : Control::STOP;
				controls.push_back(after);
				continue;
			}
			default:
				continue;
		}
		controls.push_back(c);
	}
	return controls;
}

//-------------------------------------------------------------------------------------------------
bool hidesItself(const std::vector<uint8_t> &apt, const std::vector<Constant> &constants, uint32_t code)
{
	const std::vector<Instruction> code1 = topLevel(apt, code);
	Reader r(apt.data(), apt.size());
	std::vector<uint32_t> pool;
	for (size_t i = 0; i < code1.size(); ++i)
	{
		const Instruction &in = code1[i];
		if (in.op == OP_CONSTANTS)
		{
			pool.clear();
			if (r.fits(in.args[1], in.args[0], 4))
				for (uint32_t k = 0; k < in.args[0]; ++k)
					pool.push_back(r.u32(in.args[1] + 4 * k));
			continue;
		}
		if (in.op != OP_SET_PROPERTY || in.conditional || i < 3)
			continue;
		// the target (""), the property (7: _visible), the value (false)
		const Instruction &t = code1[i - 3], &p = code1[i - 2], &v = code1[i - 1];
		bool self = false;
		if (t.op == OP_PUSH_STRING)
			self = r.str(t.args[0]).empty();
		else if ((t.op == OP_PUSH_CONSTANT || t.op == OP_PUSH_CONSTANT16) && t.args[0] < pool.size()
		         && pool[t.args[0]] < constants.size() && constants[pool[t.args[0]]].type == 1)
			self = constants[pool[t.args[0]]].string.empty();
		if (self && p.op == OP_PUSH_BYTE && p.args[0] == 7 && v.op == OP_PUSH_FALSE)
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::pair<std::string, std::string>> constructParams(const std::vector<uint8_t> &apt,
                                                                 const std::vector<Constant> &constants, uint32_t code)
{
	// name = value, as the construct events write it: push the name, push the value, setVariable (0x1D); EA's
	// pushssv (0xA6: a string, then setVariable) and pushzerosv (0x72: zero, then setVariable)
	std::vector<std::pair<std::string, std::string>> out;
	const std::vector<Instruction> code1 = topLevel(apt, code);
	Reader r(apt.data(), apt.size());
	std::vector<uint32_t> pool;
	std::vector<std::string> stack;
	auto set = [&](const std::string &name, const std::string &value) {
		for (auto &kv : out)
			if (kv.first == name)
			{
				kv.second = value;
				return;
			}
		out.emplace_back(name, value);
	};
	auto constant = [&](uint32_t index, std::string &s) {
		if (index >= pool.size() || pool[index] >= constants.size() || constants[pool[index]].type != 1)
			return false;
		s = constants[pool[index]].string;
		return true;
	};
	for (const Instruction &in : code1)
	{
		std::string s;
		switch (in.op)
		{
			case OP_CONSTANTS:
				pool.clear();
				if (r.fits(in.args[1], in.args[0], 4))
					for (uint32_t k = 0; k < in.args[0]; ++k)
						pool.push_back(r.u32(in.args[1] + 4 * k));
				stack.clear();
				break;
			case OP_PUSH_STRING:
				stack.push_back(r.str(in.args[0]));
				break;
			case OP_PUSH_CONSTANT:
			case OP_PUSH_CONSTANT16:
				if (constant(in.args[0], s))
					stack.push_back(s);
				else
					stack.clear();
				break;
			case OP_PUSH_TRUE: stack.push_back("true"); break;
			case OP_PUSH_FALSE: stack.push_back("false"); break;
			case 0x59: stack.push_back("0"); break;		// pushzero
			case 0x5A: stack.push_back("1"); break;		// pushone
			case OP_PUSH_BYTE: stack.push_back(textf("%d", static_cast<int>(static_cast<int8_t>(in.args[0])))); break;
			case OP_PUSH_SHORT: stack.push_back(textf("%d", static_cast<int>(static_cast<int16_t>(in.args[0])))); break;
			case OP_PUSH_LONG: stack.push_back(textf("%d", static_cast<int32_t>(in.args[0]))); break;
			case 0xB4:	// pushfloat
			{
				float f;
				const uint32_t bits = in.args[0];
				memcpy(&f, &bits, 4);
				stack.push_back(textf("%g", static_cast<double>(f)));
				break;
			}
			case 0x1D:	// setVariable
				if (stack.size() >= 2)
					set(stack[stack.size() - 2], stack.back());
				stack.clear();
				break;
			case 0xA6:	// pushssv: the name below
				if (!stack.empty())
					set(stack.back(), r.str(in.args[0]));
				stack.clear();
				break;
			case 0x72:	// pushzerosv
				if (!stack.empty())
					set(stack.back(), "0");
				stack.clear();
				break;
			default:
				stack.clear();
				break;
		}
	}
	return out;
}

//-------------------------------------------------------------------------------------------------
std::vector<FrameCue> frameCues(const Movie &movie)
{
	std::vector<FrameCue> out;
	if (movie.characters.empty() || movie.apt.empty())
		return out;

	struct HelperCue
	{
		std::string sound;
		std::string subtitle;
		bool showSubtitle = false;
	};
	std::map<std::string, HelperCue> helpers;
	// Fallback for EA's s01..s05_objective_briefing typo calling playSound_CircleTargetFlash instead of playSound_CircularTargetFlash
	helpers["playsound_circletargetflash"] = HelperCue{"UBriefObjective_Circle1TargetFlash", std::string(), false};

	Reader r(movie.apt.data(), movie.apt.size());
	const Character &root = movie.characters[0];

	for (uint32_t fi = 0; fi < static_cast<uint32_t>(root.frames.size()); ++fi)
	{
		FrameCue cue;
		cue.frame = fi;

		for (const FrameItem &it : root.frames[fi].items)
		{
			if (it.type != ITEM_ACTION)
				continue;

			std::vector<uint32_t> pool;
			auto constant = [&](uint32_t index, std::string &s) -> bool
			{
				if (index >= pool.size() || pool[index] >= movie.constants.size() || movie.constants[pool[index]].type != 1)
					return false;
				s = movie.constants[pool[index]].string;
				return true;
			};

			struct FnScope
			{
				std::string name;
				uint64_t endOffset = 0;
				std::vector<std::string> tokens;
			};
			std::vector<FnScope> scopes;
			std::string prevTopStr;

			uint64_t o = it.code;
			size_t guard = 0;
			while (o < movie.apt.size() && guard++ < 100000)
			{
				while (!scopes.empty() && o >= scopes.back().endOffset)
				{
					FnScope finished = std::move(scopes.back());
					scopes.pop_back();
					if (!finished.name.empty())
					{
						HelperCue hc;
						for (size_t ti = 0; ti < finished.tokens.size(); ++ti)
						{
							const std::string &tok = finished.tokens[ti];
							if (tok == "CALL:playSound")
							{
								for (size_t b = ti; b > 0; --b)
								{
									const std::string &cand = finished.tokens[b - 1];
									if (cand.compare(0, 5, "CALL:") != 0 && cand != "SOUND" && cand != "LAST_VO_PLAYED"
									    && cand != "objBriefing" && cand.compare(0, 5, "ASDF:") != 0)
									{
										hc.sound = cand;
										break;
									}
								}
							}
							else if (tok == "CALL:requestShowSubtitle")
							{
								hc.showSubtitle = true;
							}
							else if (tok == "CALL:setSubtitle")
							{
								for (size_t b = ti; b > 0; --b)
								{
									const std::string &cand = finished.tokens[b - 1];
									if (!cand.empty() && cand[0] == '$')
									{
										hc.subtitle = cand;
										hc.showSubtitle = true;
										break;
									}
								}
							}
						}
						if (!hc.sound.empty() || !hc.subtitle.empty() || hc.showSubtitle)
							helpers[lower(finished.name)] = std::move(hc);
					}
				}
				if (o >= movie.apt.size())
					break;

				const uint8_t op = movie.apt[o];
				if (op == OP_FUNCTION2 || op == OP_FUNCTION)
				{
					const uint64_t p = (o + 1 + 3) & ~3ull;
					const std::string fnName = r.str(r.u32(p));
					const uint32_t bodySize = (op == OP_FUNCTION2) ? r.u32(p + 16) : r.u32(p + 12);
					const uint64_t bodyStart = p + ((op == OP_FUNCTION2) ? 28 : 24);
					if (!r.ok)
						break;
					FnScope sc;
					sc.name = fnName;
					sc.endOffset = bodyStart + bodySize;
					scopes.push_back(std::move(sc));
					o = bodyStart;
					continue;
				}

				const char *spec = g_arguments[op];
				if (!spec)
					break;
				uint32_t args[2] = {0, 0};
				uint64_t a = o + 1;
				int n = 0;
				for (const char *f = spec; *f; ++f)
				{
					uint32_t v = 0;
					switch (*f)
					{
						case 'a': a = (a + 3) & ~3ull; continue;
						case 'b': v = a < movie.apt.size() ? movie.apt[a] : 0; a += 1; break;
						case 'h': v = r.u16(a); a += 2; break;
						default: v = r.u32(a); a += 4; break;
					}
					if (n < 2)
						args[n++] = v;
				}
				if (!r.ok)
					break;

				auto emitCall = [&](const std::string &called)
				{
					if (called.empty())
						return;
					if (sameNoCase(called, "requestHideSubtitle"))
					{
						cue.hideSubtitle = true;
						return;
					}
					if (sameNoCase(called, "requestShowSubtitle"))
					{
						cue.showSubtitle = true;
						return;
					}
					const auto hit = helpers.find(lower(called));
					if (hit != helpers.end())
					{
						if (!hit->second.sound.empty())
							cue.sounds.push_back(hit->second.sound);
						if (!hit->second.subtitle.empty())
							cue.subtitle = hit->second.subtitle;
						if (hit->second.showSubtitle)
							cue.showSubtitle = true;
					}
				};

				if (op == OP_CONSTANTS)
				{
					pool.clear();
					if (r.fits(args[1], args[0], 4))
						for (uint32_t k = 0; k < args[0]; ++k)
							pool.push_back(r.u32(args[1] + 4 * k));
				}
				else
				{
					std::string sval;
					bool hasStr = false;
					if (op == OP_PUSH_STRING || op == OP_PUSH_STRING_GET_VARIABLE || op == 0xA5 || op == 0xA6 || op == 0xA7)
					{
						sval = r.str(args[0]);
						hasStr = true;
					}
					else if (op == OP_PUSH_CONSTANT || op == OP_PUSH_CONSTANT16 || op == OP_PUSH_CONSTANT_GET_VARIABLE || op == 0xAF)
					{
						hasStr = constant(args[0], sval);
					}
					else if (op == 0xB0 || op == 0xB1 || op == 0xB2 || op == 0xB3) // dcallfp / dcallfsv / dcallmp / dcallmsv
					{
						std::string mname;
						if (constant(args[0], mname))
						{
							if (!scopes.empty())
								scopes.back().tokens.push_back("CALL:" + mname);
							else
								emitCall(mname);
						}
					}
					else if ((op == 0x3D || op == 0x5B || op == 0x52 || op == 0x5D || op == 0x5E) && scopes.empty()) // callFunction/callfp/callMethod/callmp/callmsv
					{
						emitCall(prevTopStr);
						prevTopStr.clear();
					}

					if (hasStr)
					{
						if (!scopes.empty())
							scopes.back().tokens.push_back(sval);
						else
							prevTopStr = sval;
					}
				}

				if (op == OP_END && scopes.empty())
					break;
				o = a;
			}
		}

		if (!cue.sounds.empty() || !cue.subtitle.empty() || cue.showSubtitle || cue.hideSubtitle)
			out.push_back(std::move(cue));
	}
	return out;
}

//-------------------------------------------------------------------------------------------------
int32_t Character::labelFrame(const char *label) const
{
	for (const Frame &f : frames)
		for (const FrameItem &it : f.items)
			if (it.type == ITEM_LABEL && sameNoCase(it.name, label))
				return static_cast<int32_t>(it.frame);
	return -1;
}

//-------------------------------------------------------------------------------------------------
bool Movie::read(const uint8_t *aptData, size_t aptSize, const uint8_t *constData, size_t constSize, std::string &error)
{
	static const char aptMagic[] = "Apt Data:";
	static const char constMagic[] = "Apt constant file\x1a";
	if (aptSize < 16 || memcmp(aptData, aptMagic, sizeof(aptMagic) - 1) != 0)
	{
		error = "not an .apt";
		return false;
	}
	if (constSize < 32 || memcmp(constData, constMagic, sizeof(constMagic) - 1) != 0)
	{
		error = "not an .apt's .const";
		return false;
	}
	apt.assign(aptData, aptData + aptSize);

	// the .const: where the movie is, the constants
	Reader c(constData, constSize);
	const uint32_t movieOffset = c.u32(0x14);
	const uint32_t constants = c.u32(0x18);
	const uint32_t table = c.u32(0x1c);
	if (!c.fits(table, constants, 8))
	{
		error = "damaged .const";
		return false;
	}
	this->constants.resize(constants);
	for (uint32_t i = 0; i < constants; ++i)
	{
		Constant &k = this->constants[i];
		k.type = c.u32(table + 8 * i);
		k.value = c.u32(table + 8 * i + 4);
		if (k.type == 1)
			k.string = c.str(k.value);
	}
	if (!c.ok)
	{
		error = "damaged .const";
		return false;
	}

	// the movie
	Reader r(apt.data(), apt.size());
	if (r.u32(movieOffset) != CHARACTER_MOVIE || r.u32(movieOffset + 4) != SIGNATURE)
	{
		error = textf("no movie at 0x%x", movieOffset);
		return false;
	}
	const uint32_t m = movieOffset;
	const uint32_t count = r.u32(m + 20);
	const uint32_t offsets = r.u32(m + 24);
	width = r.u32(m + 28);
	height = r.u32(m + 32);
	msPerFrame = r.u32(m + 36);
	const uint32_t importCount = r.u32(m + 40);
	const uint32_t importOffset = r.u32(m + 44);
	const uint32_t exportCount = r.u32(m + 48);
	const uint32_t exportOffset = r.u32(m + 52);
	if (!r.fits(offsets, count, 4) || !r.fits(importOffset, importCount, 16) || !r.fits(exportOffset, exportCount, 8)
	    || count == 0)
	{
		error = "damaged movie record";
		return false;
	}
	imports.resize(importCount);
	for (uint32_t i = 0; i < importCount; ++i)
	{
		imports[i].movie = r.str(r.u32(importOffset + 16 * i));
		imports[i].name = r.str(r.u32(importOffset + 16 * i + 4));
		imports[i].character = r.u32(importOffset + 16 * i + 8);
	}
	exports.resize(exportCount);
	for (uint32_t i = 0; i < exportCount; ++i)
	{
		exports[i].name = r.str(r.u32(exportOffset + 8 * i));
		exports[i].character = r.u32(exportOffset + 8 * i + 4);
	}
	characters.assign(count, Character());
	characters[0].type = CHARACTER_SPRITE;	// (the movie's own timeline)
	readFrames(r, r.u32(m + 8), r.u32(m + 12), characters[0].frames);
	for (uint32_t i = 1; i < count && r.ok; ++i)
	{
		const uint32_t o = r.u32(offsets + 4 * i);
		if (o)
			readCharacter(r, o, characters[i]);
		if (!r.ok)
		{
			error = textf("damaged character %u", i);
			return false;
		}
	}
	if (!r.ok)
	{
		error = "damaged movie";
		return false;
	}
	for (Character &ch : characters)
		for (Frame &f : ch.frames)
			for (FrameItem &it : f.items)
			{
				if (it.type == ITEM_ACTION)
					it.controls = frameControls(apt, this->constants, it.code);
				else if (it.type == ITEM_PLACE)
					for (const ClipEvent &e : it.clipEvents)
					{
						if ((e.flags & 1) && hidesItself(apt, this->constants, e.code))
							it.hidden = true;	// (its load event)
						if (e.flags & 0x40000)
							it.params = constructParams(apt, this->constants, e.code);	// (its construct event)
					}
			}
	return true;
}

//-------------------------------------------------------------------------------------------------
int32_t Movie::exported(const std::string &name) const
{
	for (const Export &e : exports)
		if (sameNoCase(e.name, name.c_str()))
			return static_cast<int32_t>(e.character);
	return -1;
}

//-------------------------------------------------------------------------------------------------
const Import *Movie::importOf(uint32_t character) const
{
	for (const Import &i : imports)
		if (i.character == character)
			return &i;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::string> Movie::dump() const
{
	std::vector<std::string> out;
	const size_t frameCount = characters.empty() ? 0 : characters[0].frames.size();
	out.push_back(textf("movie frames=%u size=%ux%u ms=%u characters=%u constants=%u", static_cast<unsigned>(frameCount),
	                     width, height, msPerFrame, static_cast<unsigned>(characters.size()),
	                     static_cast<unsigned>(constants.size())));
	for (const Import &i : imports)
		out.push_back(textf("import %u \"%s\" \"%s\"", i.character, i.movie.c_str(), i.name.c_str()));
	for (const Export &e : exports)
		out.push_back(textf("export %u \"%s\"", e.character, e.name.c_str()));
	out.push_back("character 0 movie");
	if (!characters.empty())
		dumpFrames(characters[0].frames, out);
	for (size_t id = 1; id < characters.size(); ++id)
	{
		const Character &ch = characters[id];
		const unsigned cid = static_cast<unsigned>(id);
		switch (ch.type)
		{
			case CHARACTER_SPRITE:
				out.push_back(textf("character %u sprite frames=%u", cid, static_cast<unsigned>(ch.frames.size())));
				dumpFrames(ch.frames, out);
				break;
			case CHARACTER_SHAPE:
				out.push_back(textf("character %u shape bounds=%s geometry=%u", cid, rectText(ch.bounds).c_str(), ch.geometry));
				break;
			case CHARACTER_IMAGE:
				out.push_back(textf("character %u image %u", cid, ch.image));
				break;
			case CHARACTER_EDITTEXT:
				out.push_back(textf("character %u edittext bounds=%s font=%u align=%u color=%08x height=%s readonly=%d "
				                     "multiline=%d wordwrap=%d text=\"%s\" variable=\"%s\"", cid, rectText(ch.bounds).c_str(),
				                     ch.font, ch.align, ch.color, num(ch.height).c_str(), ch.readOnly ? 1 : 0,
				                     ch.multiline ? 1 : 0, ch.wordWrap ? 1 : 0, ch.text.c_str(), ch.variable.c_str()));
				break;
			case CHARACTER_FONT:
				out.push_back(textf("character %u font \"%s\" glyphs=%u", cid, ch.text.c_str(),
				                     static_cast<unsigned>(ch.glyphs.size())));
				break;
			case CHARACTER_BUTTON:
				out.push_back(textf("character %u button bounds=%s vertices=%u triangles=%u records=%u actions=%u menu=%d",
				                     cid, rectText(ch.bounds).c_str(), static_cast<unsigned>(ch.vertices.size()),
				                     static_cast<unsigned>(ch.triangles.size() / 3), static_cast<unsigned>(ch.records.size()),
				                     static_cast<unsigned>(ch.actions.size()), ch.menu ? 1 : 0));
				for (const ButtonRecord &rec : ch.records)
					out.push_back(textf("  record flags=%u character=%u depth=%d matrix=%s mul=%s add=%s", rec.states,
					                     rec.character, rec.depth, matrixText(rec.matrix).c_str(), nums(rec.multiply, 4).c_str(),
					                     nums(rec.add, 4).c_str()));
				for (const ButtonAction &a : ch.actions)
					out.push_back(textf("  action flags=%x", a.conditions));
				break;
			case CHARACTER_MORPH:
				out.push_back(textf("character %u morph %u %u", cid, ch.morphStart, ch.morphEnd));
				break;
			case CHARACTER_EMPTY:
				out.push_back(textf("character %u empty", cid));
				break;
			default:
			{
				static const char *const names[] = {"", "", "", "", "", "", "sound", "", "", "", "statictext", "none", "video"};
				const char *n = ch.type < 13 ? names[ch.type] : "";
				std::string k = *n ? std::string(n) : textf("type%u", static_cast<unsigned>(ch.type));
				out.push_back(textf("character %u %s %x %x %x %x", cid, k.c_str(), ch.raw[0], ch.raw[1], ch.raw[2], ch.raw[3]));
				break;
			}
		}
	}
	return out;
}

//-------------------------------------------------------------------------------------------------
bool Geometry::parse(const char *text, size_t size, std::string &error)
{
	parts.clear();
	size_t pos = 0;
	unsigned lineNumber = 0;
	while (pos < size)
	{
		size_t end = pos;
		while (end < size && text[end] != '\n')
			++end;
		std::string line(text + pos, end - pos);
		pos = end + 1;
		++lineNumber;
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t' || line.back() == '\0'))
			line.pop_back();
		size_t first = 0;
		while (first < line.size() && (line[first] == ' ' || line[first] == '\t'))
			++first;
		line.erase(0, first);
		if (line.empty() || line == "c")
			continue;
		if (line.compare(0, 2, "s ") == 0)
		{
			const std::vector<std::string> f = splitColons(line.substr(2));
			GeometryPart part;
			if (f[0] == "s" && f.size() >= 5)
			{
				part.kind = GeometryPart::SOLID;
				part.color = ruColor(f, 1);
			}
			else if ((f[0] == "tc" || f[0] == "tw") && f.size() >= 12)
			{
				part.kind = GeometryPart::TEXTURE;
				part.wrap = f[0] == "tw";
				part.color = ruColor(f, 1);
				part.image = static_cast<uint32_t>(atoi(f[5].c_str()));
				part.texture.m00 = ruFloat(f[6]);
				part.texture.m01 = ruFloat(f[7]);
				part.texture.m10 = ruFloat(f[8]);
				part.texture.m11 = ruFloat(f[9]);
				part.texture.tx = ruFloat(f[10]);
				part.texture.ty = ruFloat(f[11]);
			}
			else if (f[0] == "l" && f.size() >= 6)
			{
				part.kind = GeometryPart::LINE;
				part.width = ruFloat(f[1]);
				part.color = ruColor(f, 2);
			}
			else
			{
				error = textf("line %u: unknown style \"%s\"", lineNumber, line.c_str());
				return false;
			}
			parts.push_back(part);
			continue;
		}
		const bool triangle = line.compare(0, 2, "t ") == 0;
		const bool segment = line.compare(0, 2, "l ") == 0;
		if (!triangle && !segment)
		{
			error = textf("line %u: unknown \"%s\"", lineNumber, line.c_str());
			return false;
		}
		const std::vector<std::string> f = splitColons(line.substr(2));
		const size_t points = triangle ? 3 : 2;
		if (f.size() < 2 * points)
		{
			error = textf("line %u: too few coordinates", lineNumber);
			return false;
		}
		if (parts.empty())
			parts.push_back(GeometryPart());
		std::vector<Point> &to = triangle ? parts.back().triangles : parts.back().lines;
		for (size_t p = 0; p < points; ++p)
		{
			Point pt;
			pt.x = ruFloat(f[2 * p]);
			pt.y = ruFloat(f[2 * p + 1]);
			to.push_back(pt);
		}
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::string> Geometry::dump() const
{
	std::vector<std::string> out;
	for (const GeometryPart &p : parts)
	{
		std::string s;
		switch (p.kind)
		{
			case GeometryPart::SOLID:
				s = textf("  solid color=%08x", p.color);
				break;
			case GeometryPart::TEXTURE:
				s = textf("  texture color=%08x image=%u matrix=%s%s", p.color, p.image, matrixText(p.texture).c_str(),
				          p.wrap ? " wrap" : "");
				break;
			case GeometryPart::LINE:
				s = textf("  line width=%s color=%08x", num(p.width).c_str(), p.color);
				break;
		}
		s += textf(" triangles=%u lines=%u", static_cast<unsigned>(p.triangles.size() / 3),
		            static_cast<unsigned>(p.lines.size() / 2));
		const std::vector<Point> &pts = p.triangles.empty() ? p.lines : p.triangles;
		if (!pts.empty())
			s += " first=" + num(pts.front().x) + "," + num(pts.front().y) + " last=" + num(pts.back().x) + "," +
			     num(pts.back().y);
		out.push_back(s);
	}
	return out;
}

//-------------------------------------------------------------------------------------------------
bool Screen::keepSources = false;

//-------------------------------------------------------------------------------------------------
bool Screen::load(AssetDatabase &db, const std::string &file, std::string &error)
{
	const std::string manifest = "data\\aptui\\" + file + ".manifest";
	AssetStream *stream = db.loadStream(manifest);
	if (!stream)
	{
		error = "no stream " + manifest;
		return false;
	}
	const uint32_t aptType = hash("AptAptData");
	const uint32_t constType = hash("AptConstData");
	const uint32_t datType = hash("AptDatData");
	const uint32_t geometryType = hash("AptGeometryData");
	const uint32_t textureType = hash("Texture");
	const Asset *aptAsset = nullptr;
	const Asset *constAsset = nullptr;
	for (size_t i = 0; i < stream->getAssetCount(); ++i)
	{
		const Asset &entry = stream->getAsset(i);
		const Asset *a = db.find(entry.typeId, entry.instanceId);	// (the newest version, with its data)
		if (!a || !a->data)
			continue;
		if (a->typeId == aptType)
			aptAsset = a;
		else if (a->typeId == constType)
			constAsset = a;
		else if (a->typeId == datType)
		{
			const uint8_t *p = static_cast<const uint8_t *>(a->pointer(4));
			const uint32_t n = a->u32(8);
			if (p && p + n <= a->data + a->size)
				datText.assign(reinterpret_cast<const char *>(p), n);
		}
		else if (a->typeId == geometryType)
		{
			const uint8_t *p = static_cast<const uint8_t *>(a->pointer(4));
			const uint32_t n = a->size >= 16 ? a->u32(8) : 0;
			if (!p || p + n > a->data + a->size)
				continue;
			Geometry g;
			std::string why;
			if (!g.parse(reinterpret_cast<const char *>(p), n, why))
			{
				error = std::string(a->name) + ": " + why;
				return false;
			}
			geometry[a->u32(12)] = g;
			if (keepSources)
				geometryText[a->u32(12)].assign(reinterpret_cast<const char *>(p), n);
		}
		else if (a->typeId == textureType)
		{
			// apt_<Screen>_<n>
			const char *n = a->instanceName();
			const char *u = strrchr(n, '_');
			if (u && isdigit(static_cast<unsigned char>(u[1])))
				atlases[static_cast<uint32_t>(atoi(u + 1))] = a;
		}
	}
	if (!aptAsset || !constAsset)
	{
		error = manifest + ": no AptAptData or AptConstData";
		return false;
	}
	const uint8_t *ap = static_cast<const uint8_t *>(aptAsset->pointer(4));
	const uint32_t an = aptAsset->u32(8);
	const uint8_t *cp = static_cast<const uint8_t *>(constAsset->pointer(4));
	const uint32_t cn = constAsset->u32(8);
	if (!ap || !cp || ap + an > aptAsset->data + aptAsset->size || cp + cn > constAsset->data + constAsset->size)
	{
		error = manifest + ": damaged AptAptData or AptConstData";
		return false;
	}
	name = aptAsset->instanceName();
	if (name.size() > 4 && sameNoCase(name.substr(name.size() - 4), "_apt"))
		name.resize(name.size() - 4);
	constFile.assign(cp, cp + cn);
	if (!movie.read(ap, an, cp, cn, error))
	{
		error = manifest + ": " + error;
		return false;
	}
	readDat();
	return true;
}

//-------------------------------------------------------------------------------------------------
void Screen::readDat()
{
	// .dat: "<image>-><atlas>" lines (and comments)
	size_t pos = 0;
	while (pos < datText.size())
	{
		size_t end = datText.find('\n', pos);
		if (end == std::string::npos)
			end = datText.size();
		const std::string line = datText.substr(pos, end - pos);
		pos = end + 1;
		if (line.empty() || !isdigit(static_cast<unsigned char>(line[0])))
			continue;	// (comments)
		const uint32_t image = static_cast<uint32_t>(atoi(line.c_str()));
		const size_t arrow = line.find("->");
		const size_t equals = line.find('=');
		if (arrow != std::string::npos)
			atlasOf[image] = static_cast<uint32_t>(atoi(line.c_str() + arrow + 2));
		else if (equals != std::string::npos)
		{
			Rect r;
			if (sscanf(line.c_str() + equals + 1, "%f %f %f %f", &r.x0, &r.y0, &r.x1, &r.y1) == 4)
			{
				atlasOf[image] = image;
				ownRect[image] = r;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
namespace
{

bool readWhole(const std::filesystem::path &path, std::vector<uint8_t> &out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f)
		return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return true;
}

} // namespace

bool Screen::loadFolder(const std::string &aptPath, std::string &error)
{
	namespace fs = std::filesystem;
	const fs::path apt = fs::path(aptPath);
	const fs::path dir = apt.parent_path();
	name = apt.stem().string();
	std::vector<uint8_t> aptFile;
	if (!readWhole(apt, aptFile) || !readWhole(dir / (name + ".const"), constFile))
	{
		error = aptPath + ": cannot read it or its .const";
		return false;
	}
	if (!movie.read(aptFile.data(), aptFile.size(), constFile.data(), constFile.size(), error))
	{
		error = aptPath + ": " + error;
		return false;
	}
	std::vector<uint8_t> dat;
	if (readWhole(dir / (name + ".dat"), dat))
		datText.assign(dat.begin(), dat.end());
	readDat();
	// the geometry: <Screen>_geometry\<n>.ru (n: the shapes' geometry numbers)
	std::error_code ec;
	const fs::path geometryDir = dir / (name + "_geometry");
	if (fs::is_directory(geometryDir, ec))
		for (const fs::directory_entry &e : fs::directory_iterator(geometryDir, ec))
		{
			const std::string file = e.path().filename().string();
			if (file.size() < 4 || !sameNoCase(file.substr(file.size() - 3), ".ru")
				|| !isdigit(static_cast<unsigned char>(file[0])))
				continue;	// (the .ru.o files EA's tools left beside them)
			std::vector<uint8_t> text;
			if (!readWhole(e.path(), text))
				continue;
			Geometry g;
			std::string why;
			if (!g.parse(reinterpret_cast<const char *>(text.data()), text.size(), why))
			{
				error = e.path().string() + ": " + why;
				return false;
			}
			const uint32_t n = static_cast<uint32_t>(atoi(file.c_str()));
			geometry[n] = g;
			if (keepSources)
				geometryText[n].assign(text.begin(), text.end());
		}
	// the atlases the .dat names: art\Textures\apt_<Screen>_<n>.tga, as DDS in assets of the screen's own
	std::vector<uint32_t> numbers;
	for (std::map<uint32_t, uint32_t>::const_iterator it = atlasOf.begin(); it != atlasOf.end(); ++it)
		numbers.push_back(it->second);
	std::sort(numbers.begin(), numbers.end());
	numbers.erase(std::unique(numbers.begin(), numbers.end()), numbers.end());
	const uint32_t textureType = hash("Texture");
	for (uint32_t n : numbers)
	{
		const std::string base = "apt_" + name + "_" + std::to_string(n);
		std::vector<uint8_t> tga;
		if (!readWhole(dir / "art" / "Textures" / (base + ".tga"), tga))
			continue;	// (left without: its images are not drawn, as with a stream's missing texture)
		std::unique_ptr<OwnTexture> t(new OwnTexture);
		std::vector<uint8_t> dds;
		std::string why;
		if (!tgaToDDS(tga, dds, why))
		{
			error = base + ".tga: " + why;
			return false;
		}
		t->name = "Texture:" + base;
		// (textureDDS: 0, the offset of the DDS, its size; then the DDS)
		t->data.assign(12, 0);
		const uint32_t offset = 12, size = static_cast<uint32_t>(dds.size());
		memcpy(&t->data[4], &offset, 4);
		memcpy(&t->data[8], &size, 4);
		t->data.insert(t->data.end(), dds.begin(), dds.end());
		t->asset.typeId = textureType;
		t->asset.instanceId = hash(lower(base).c_str());
		t->asset.name = t->name.c_str();
		t->asset.data = t->data.data();
		t->asset.size = static_cast<uint32_t>(t->data.size());
		atlases[n] = &t->asset;
		m_ownTextures.push_back(std::move(t));
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
bool tgaToDDS(const std::vector<uint8_t> &tga, std::vector<uint8_t> &dds, std::string &error)
{
	if (tga.size() < 18)
	{
		error = "too short for a TGA";
		return false;
	}
	const size_t idLength = tga[0];
	const uint8_t colorMapType = tga[1], imageType = tga[2];
	const uint32_t width = tga[12] | (tga[13] << 8), height = tga[14] | (tga[15] << 8);
	const uint8_t bits = tga[16];
	const bool topFirst = (tga[17] & 0x20) != 0;
	if (colorMapType != 0 || (imageType != 2 && imageType != 10) || (bits != 24 && bits != 32) || !width || !height)
	{
		error = "not a true colour TGA of 24 or 32 bits";
		return false;
	}
	const size_t pixelBytes = bits / 8, total = static_cast<size_t>(width) * height;
	std::vector<uint8_t> pixels(total * 4);	// B, G, R, A in the file's row order
	size_t pos = 18 + idLength, n = 0;
	auto take = [&](size_t at) {
		uint8_t *o = &pixels[n++ * 4];
		o[0] = tga[at];
		o[1] = tga[at + 1];
		o[2] = tga[at + 2];
		o[3] = pixelBytes == 4 ? tga[at + 3] : 255;
	};
	while (n < total)
	{
		size_t count = 1;
		bool repeat = false;
		if (imageType == 10)
		{
			if (pos >= tga.size())
				break;
			const uint8_t packet = tga[pos++];
			count = (packet & 0x7f) + 1;
			repeat = (packet & 0x80) != 0;
		}
		if (repeat)
		{
			if (pos + pixelBytes > tga.size())
				break;
			for (size_t k = 0; k < count && n < total; ++k)
				take(pos);
			pos += pixelBytes;
		}
		else
			for (size_t k = 0; k < count && n < total; ++k)
			{
				if (pos + pixelBytes > tga.size())
				{
					error = "the TGA's pixels end early";
					return false;
				}
				take(pos);
				pos += pixelBytes;
			}
	}
	if (n < total)
	{
		error = "the TGA's pixels end early";
		return false;
	}
	dds.assign(128, 0);
	auto put = [&](size_t at, uint32_t v) { memcpy(&dds[at], &v, 4); };
	memcpy(&dds[0], "DDS ", 4);
	put(4, 124);
	put(8, 0x100F);				// caps, height, width, pitch, pixel format
	put(12, height);
	put(16, width);
	put(20, width * 4);
	put(28, 1);					// one level
	put(76, 32);				// the pixel format: RGB with alpha, 32 bits
	put(80, 0x41);
	put(88, 32);
	put(92, 0x00ff0000);
	put(96, 0x0000ff00);
	put(100, 0x000000ff);
	put(104, 0xff000000);
	put(108, 0x1000);			// a texture
	const size_t row = static_cast<size_t>(width) * 4;
	dds.reserve(128 + pixels.size());
	for (uint32_t y = 0; y < height; ++y)
	{
		const size_t from = (topFirst ? y : height - 1 - y) * row;
		dds.insert(dds.end(), pixels.begin() + from, pixels.begin() + from + row);
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::string> Screen::dump() const
{
	std::vector<std::string> out = movie.dump();
	for (std::map<uint32_t, Geometry>::const_iterator it = geometry.begin(); it != geometry.end(); ++it)
	{
		out.push_back(textf("geometry %u parts=%u", it->first, static_cast<unsigned>(it->second.parts.size())));
		const std::vector<std::string> g = it->second.dump();
		out.insert(out.end(), g.begin(), g.end());
	}
	for (std::map<uint32_t, uint32_t>::const_iterator it = atlasOf.begin(); it != atlasOf.end(); ++it)
	{
		std::map<uint32_t, Rect>::const_iterator own = ownRect.find(it->first);
		if (own != ownRect.end())
			out.push_back(textf("image %u own %s", it->first, rectText(own->second).c_str()));
		else
			out.push_back(textf("image %u atlas %u", it->first, it->second));
	}
	for (std::map<uint32_t, const Asset *>::const_iterator it = atlases.begin(); it != atlases.end(); ++it)
	{
		const uint8_t *dds = nullptr;
		uint32_t size = 0;
		uint32_t w = 0, h = 0;
		if (textureDDS(*it->second, dds, size))
		{
			memcpy(&h, dds + 12, 4);
			memcpy(&w, dds + 16, 4);
		}
		out.push_back(textf("atlas %u %s %ux%u", it->first, it->second->instanceName(), w, h));
	}
	out.push_back("name " + name);
	return out;
}

//-------------------------------------------------------------------------------------------------
std::string screenFileOf(const std::string &moviePath)
{
	const size_t slash = moviePath.find_last_of("/\\");
	return lower(slash == std::string::npos ? moviePath : moviePath.substr(slash + 1));
}

//-------------------------------------------------------------------------------------------------
const Screen *Library::screen(const std::string &file)
{
	const std::string key = lower(file);
	std::map<std::string, std::unique_ptr<Screen>>::iterator it = m_screens.find(key);
	if (it != m_screens.end())
		return it->second.get();
	std::unique_ptr<Screen> s(new Screen);
	std::string error;
	std::map<std::string, std::string>::const_iterator loose = m_folderScreens.find(key);
	if (loose != m_folderScreens.end() ? !s->loadFolder(loose->second, error) : !s->load(m_db, key, error))
	{
		m_lastError = error;
		s.reset();
	}
	const Screen *result = s.get();
	m_screens[key] = std::move(s);
	return result;
}

//-------------------------------------------------------------------------------------------------
size_t Library::addFolder(const std::string &folder)
{
	namespace fs = std::filesystem;
	std::vector<fs::path> apts;
	std::error_code ec;
	for (fs::recursive_directory_iterator it(fs::path(folder), fs::directory_options::skip_permission_denied, ec), end;
		 !ec && it != end; it.increment(ec))
		if (it->is_regular_file(ec) && sameNoCase(it->path().extension().string(), ".apt"))
			apts.push_back(it->path());
	std::sort(apts.begin(), apts.end());
	size_t found = 0;
	for (const fs::path &p : apts)
	{
		std::error_code e2;
		if (!fs::exists(p.parent_path() / (p.stem().string() + ".const"), e2))
			continue;
		const std::string key = lower(p.stem().string());
		if (m_folderScreens.count(key))
			continue;
		m_folderScreens[key] = p.string();
		m_screens.erase(key);	// (one loaded from a stream before)
		++found;
	}
	return found;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::string> Library::folderScreens() const
{
	std::vector<std::string> out;
	for (std::map<std::string, std::string>::const_iterator it = m_folderScreens.begin(); it != m_folderScreens.end(); ++it)
		out.push_back(std::filesystem::path(it->second).stem().string());
	return out;
}

//-------------------------------------------------------------------------------------------------
bool Library::resolve(const Screen &from, uint32_t character, const Screen *&screenOut, uint32_t &resolved)
{
	const Screen *s = &from;
	uint32_t c = character;
	for (int hops = 0; hops < 8; ++hops)	// (an import of an import...)
	{
		const Import *imp = s->movie.importOf(c);
		if (!imp)
			return false;
		const Screen *other = screen(screenFileOf(imp->movie));
		if (!other)
			return false;
		const int32_t e = other->movie.exported(imp->name);
		if (e <= 0 || static_cast<size_t>(e) >= other->movie.characters.size())
		{
			m_lastError = imp->movie + " exports no " + imp->name;
			return false;
		}
		s = other;
		c = static_cast<uint32_t>(e);
		if (other->movie.characters[c].type != CHARACTER_EMPTY)
		{
			screenOut = s;
			resolved = c;
			return true;
		}
	}
	m_lastError = "imports in a loop";
	return false;
}

} // namespace Apt
} // namespace Sage
