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

// SageAudio.cpp -- Red Alert 3 audio: AudioFile decoding and AudioEvent definitions. See SageAudio.h.

#include "Common/SageAudio.h"
#include "Common/SageTokenized.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Sage
{

namespace
{

uint32_t be32(const uint8_t *p)
{
	return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

uint32_t le32(const uint8_t *p)
{
	return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

int16_t clamp16(int v)
{
	return static_cast<int16_t>(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
}

MpegDecoder g_mpegDecoder = nullptr;

// --- EAAC header -------------------------------------------------------------------------------
// header1 (big-endian): version 4 bits, codec 4, channel config 6 (channels - 1), sample rate 18
// header2: type 2 bits (0 = in memory, 1 = streamed), loop flag 1, sample count 29;
// a loop start follows when the loop flag is set (and a loop offset for streamed files)
enum
{
	CODEC_XAS1 = 4,
	CODEC_EALAYER3_V1 = 5,
	CODEC_EALAYER3_V2_PCM = 6,
	CODEC_EALAYER3_V2_SPIKE = 7,
};

struct EaacHeader
{
	unsigned codec = 0;
	unsigned channels = 0;
	unsigned sampleRate = 0;
	unsigned type = 0;
	bool loop = false;
	unsigned samples = 0;
	unsigned size = 0;   ///< bytes the header takes
};

bool parseEaac(const uint8_t *p, size_t n, EaacHeader &h)
{
	if (n < 8)
		return false;
	const uint32_t h1 = be32(p), h2 = be32(p + 4);
	if ((h1 >> 28) != 0)
		return false;
	h.codec = (h1 >> 24) & 0x0F;
	h.channels = ((h1 >> 18) & 0x3F) + 1;
	h.sampleRate = h1 & 0x3FFFF;
	h.type = h2 >> 30;
	h.loop = ((h2 >> 29) & 1) != 0;
	h.samples = h2 & 0x1FFFFFFF;
	h.size = 8 + (h.loop ? 4 : 0) + (h.loop && h.type == 1 ? 4 : 0);
	return h.sampleRate >= 4000 && h.sampleRate <= 192000 && h.channels <= 8;
}

// --- blocks: [flags 8 bits + size 24 bits][samples 32 bits][codec data], big-endian ------------
struct Block
{
	const uint8_t *data;
	size_t size;
	unsigned samples;
};

std::vector<Block> splitBlocks(const uint8_t *p, size_t n)
{
	std::vector<Block> out;
	size_t pos = 0;
	while (pos + 8 <= n)
	{
		const uint32_t w = be32(p + pos);
		const unsigned flags = w >> 24;
		size_t size = w & 0xFFFFFF;
		if (size < 8)
			break;
		if (pos + size > n)   // a few files end early; keep what is there
			size = n - pos;
		out.push_back(Block{p + pos + 8, size - 8, be32(p + pos + 4)});
		pos += size;
		if (flags & 0x80)
			break;
	}
	return out;
}

// --- EA-XAS v1: 76-byte frames of 128 samples per channel, channels interleaved frame by frame --
// Four groups of 32 samples; each group has a 32-bit little-endian header (two starting samples
// in the top 12 bits of each half, the predictor in the low nibble of the first half, the shift
// in the low nibble of the second half), then 15 rows of 4 bytes give two 4-bit residuals per
// group and row (high nibble first).
const int kXaCoefs[20] = {0, 240, 460, 392, 0, 0, -208, -220, 0, 1, 3, 4, 7, 8, 10, 11, 0, -1, -3, -4};

void decodeXasFrame(const uint8_t *f, int16_t out[128])
{
	for (int g = 0; g < 4; ++g)
	{
		const uint32_t h = le32(f + g * 4);
		const int c1 = kXaCoefs[(h & 0x0F) + 0];
		const int c2 = kXaCoefs[(h & 0x0F) + 4];
		int hist2 = static_cast<int16_t>(h & 0xFFF0);
		int hist1 = static_cast<int16_t>((h >> 16) & 0xFFF0);
		const int shift = 20 - static_cast<int>((h >> 16) & 0x0F);
		int16_t *o = out + g * 32;
		o[0] = static_cast<int16_t>(hist2);
		o[1] = static_cast<int16_t>(hist1);
		for (int row = 0; row < 15; ++row)
		{
			const uint8_t b = f[0x10 + g + 4 * row];
			for (int k = 0; k < 2; ++k)
			{
				const int nibble = k == 0 ? (b >> 4) : (b & 0x0F);
				const int residual = (nibble ^ 8) - 8;
				const int v = clamp16((residual * (1 << shift) + hist1 * c1 + hist2 * c2 + 128) >> 8);
				o[2 + row * 2 + k] = static_cast<int16_t>(v);
				hist2 = hist1;
				hist1 = v;
			}
		}
	}
}

bool decodeXas(const std::vector<Block> &blocks, unsigned channels, std::vector<int16_t> &pcm, std::string &error)
{
	int16_t frame[128];
	for (const Block &b : blocks)
	{
		const size_t frames = (b.samples + 127) / 128;
		if (frames * 76 * channels > b.size)
		{
			error = "XAS block shorter than its sample count";
			return false;
		}
		const size_t base = pcm.size();
		pcm.resize(base + size_t(b.samples) * channels);
		for (size_t f = 0; f < frames; ++f)
			for (unsigned c = 0; c < channels; ++c)
			{
				decodeXasFrame(b.data + (f * channels + c) * 76, frame);
				const size_t first = f * 128;
				const size_t count = (b.samples - first) < 128 ? (b.samples - first) : 128;
				for (size_t i = 0; i < count; ++i)
					pcm[base + (first + i) * channels + c] = frame[i];
			}
	}
	return true;
}

// --- EALayer3 -----------------------------------------------------------------------------------
// MPEG layer III with EA's own framing: each EA frame carries one granule. Its side information
// is the MPEG one without the frame header (version, rate, channel mode and mode extension come
// in 8 bits of their own); the main data follows without a bit reservoir. Version 2 frames start
// with a 16-bit size (and 32 more bits when "extended": PCM samples that replace the decoded
// output of that granule, used for the first two granules, where an MPEG decoder starts up).
// Version 1 frames (Pathfinder music) start with 8 bits: 0x00, or 0xEE when PCM samples follow
// the granule (byte-aligned): a 16-bit offset (0), a 16-bit count, 32 bits (0), then the samples
// (16-bit, big-endian), channel after channel. The second granule of a sound has them: the sound
// starts with them, and they stand for the decoder's output just before the end of that MPEG frame
// (where a decoder is still starting up); the decoded output goes on from there.
// The granules are written back into standard MPEG frames (two granules per MPEG-1 frame) at the
// highest standard bit rate, using the bit reservoir for the rare larger frames, and decoded by
// the MPEG decoder the audio device provides.
class BitReader
{
public:
	BitReader(const uint8_t *p, size_t n, size_t bytePos) : m_p(p), m_bits(n * 8), m_pos(bytePos * 8) {}
	/// up to 32 bits
	uint32_t read(unsigned n)
	{
		if (n == 0)
			return 0;
		if (m_pos + n + 64 <= m_bits)
		{
			// (8 bytes at once)
			const uint8_t *q = m_p + (m_pos >> 3);
			uint64_t w = 0;
			for (int i = 0; i < 8; ++i)
				w = (w << 8) | q[i];
			const uint32_t v = static_cast<uint32_t>((w << (m_pos & 7)) >> (64 - n));
			m_pos += n;
			return v;
		}
		uint32_t v = 0;
		for (unsigned i = 0; i < n; ++i)
		{
			unsigned bit = 0;
			if (m_pos < m_bits)
				bit = (m_p[m_pos >> 3] >> (7 - (m_pos & 7))) & 1;
			else
				m_overrun = true;
			v = (v << 1) | bit;
			++m_pos;
		}
		return v;
	}
	size_t pos() const { return m_pos; }
	void seek(size_t bitPos) { m_pos = bitPos; }
	bool overrun() const { return m_overrun; }

private:
	const uint8_t *m_p;
	size_t m_bits;
	size_t m_pos;
	bool m_overrun = false;
};

class BitWriter
{
public:
	/// up to 32 bits
	void write(unsigned n, uint32_t v)
	{
		if (n == 0)
			return;
		if (n < 32)
			v &= (1u << n) - 1;
		// the free bits of the last byte first, then whole bytes, then the rest
		unsigned used = m_bits & 7;
		if (used)
		{
			const unsigned room = 8 - used;
			const unsigned take = n < room ? n : room;
			m_bytes.back() |= static_cast<uint8_t>(((v >> (n - take)) & ((1u << take) - 1)) << (room - take));
			n -= take;
			m_bits += take;
		}
		while (n >= 8)
		{
			n -= 8;
			m_bytes.push_back(static_cast<uint8_t>(v >> n));
			m_bits += 8;
		}
		if (n)
		{
			m_bytes.push_back(static_cast<uint8_t>((v & ((1u << n) - 1)) << (8 - n)));
			m_bits += n;
		}
	}
	void copy(BitReader &r, size_t n)
	{
		while (n >= 24)
		{
			write(24, r.read(24));
			n -= 24;
		}
		if (n)
			write(static_cast<unsigned>(n), r.read(static_cast<unsigned>(n)));
	}
	std::vector<uint8_t> &bytes() { return m_bytes; }

private:
	std::vector<uint8_t> m_bytes;
	size_t m_bits = 0;
};

struct Granule
{
	unsigned versionIndex = 0, rateIndex = 0, channelMode = 0, modeExtension = 0, index = 0, channels = 0;
	bool mpeg1 = false;
	unsigned scfsi[2] = {0, 0};
	uint32_t partLength[2] = {0, 0};    // part2_3_length, in bits
	uint32_t side1[2] = {0, 0};          // the rest of the side information: 32 bits ...
	uint32_t side2[2] = {0, 0};          // ... then 15 (MPEG-1) or 19 (MPEG-2) bits
	std::vector<uint8_t> mainData;       // the main data bits, byte-padded
	std::vector<int16_t> pcm;            // replacement samples (interleaved), may be empty
	unsigned pcmOffset = 0;              // version 1: the offset given with them
};

/// the granule after the frame's own header: common header, side information, main data
bool readGranule(BitReader &r, Granule &g, std::string &error)
{
	g.versionIndex = r.read(2);
	g.rateIndex = r.read(2);
	g.channelMode = r.read(2);
	g.modeExtension = r.read(2);
	g.index = r.read(1);
	if (g.versionIndex == 1 || g.rateIndex == 3)
	{
		error = "EALayer3 frame with a bad MPEG header";
		return false;
	}
	g.mpeg1 = g.versionIndex == 3;
	g.channels = g.channelMode == 3 ? 1 : 2;
	if (g.mpeg1 && g.index == 1)
		for (unsigned c = 0; c < g.channels; ++c)
			g.scfsi[c] = r.read(4);
	for (unsigned c = 0; c < g.channels; ++c)
	{
		g.partLength[c] = r.read(12);
		g.side1[c] = r.read(32);
		g.side2[c] = r.read(g.mpeg1 ? 15 : 19);
	}
	BitWriter w;
	for (unsigned c = 0; c < g.channels; ++c)
		w.copy(r, g.partLength[c]);
	g.mainData.swap(w.bytes());
	if (r.overrun())
	{
		error = "EALayer3 frame runs past its block";
		return false;
	}
	return true;
}

/// version 1 frames of one block
bool parseEaLayer3V1(const Block &b, std::vector<Granule> &out, std::string &error)
{
	size_t pos = 0;
	while (pos + 2 <= b.size)
	{
		if (b.data[pos] == 0 && b.data[pos + 1] == 0)   // padding at the end of a block
			break;
		BitReader r(b.data, b.size, pos);
		const unsigned flag = r.read(8);
		if (flag != 0x00 && flag != 0xEE)
		{
			error = "EALayer3 version 1 frame with a bad flag";
			return false;
		}
		Granule g;
		if (!readGranule(r, g, error))
			return false;
		pos = (r.pos() + 7) / 8;
		if (flag == 0xEE)
		{
			if (pos + 8 > b.size)
			{
				error = "EALayer3 PCM samples run past the block";
				return false;
			}
			g.pcmOffset = (b.data[pos] << 8) | b.data[pos + 1];
			const size_t count = size_t((b.data[pos + 2] << 8) | b.data[pos + 3]);
			pos += 8;
			if (pos + count * g.channels * 2 > b.size)
			{
				error = "EALayer3 PCM samples run past the block";
				return false;
			}
			g.pcm.resize(count * g.channels);
			for (unsigned c = 0; c < g.channels; ++c)
				for (size_t i = 0; i < count; ++i)
				{
					const uint8_t *q = b.data + pos + (c * count + i) * 2;
					g.pcm[i * g.channels + c] = static_cast<int16_t>((q[0] << 8) | q[1]);
				}
			pos += count * g.channels * 2;
		}
		out.push_back(std::move(g));
	}
	return true;
}

bool parseEaLayer3(const std::vector<Block> &blocks, unsigned codec, std::vector<Granule> &out, std::string &error)
{
	if (codec == CODEC_EALAYER3_V1)
	{
		for (const Block &b : blocks)
			if (!parseEaLayer3V1(b, out, error))
				return false;
		return !out.empty();
	}
	for (const Block &b : blocks)
	{
		size_t pos = 0;
		while (pos + 2 <= b.size)
		{
			if (b.data[pos] == 0 && b.data[pos + 1] == 0)   // padding at the end of a block
				break;
			BitReader r(b.data, b.size, pos);
			const unsigned extended = r.read(1);
			const unsigned stereo = r.read(1);
			r.read(2);
			const unsigned frameSize = r.read(12);
			unsigned pcmSamples = 0, commonSize = 1;
			if (extended)
			{
				r.read(2);    // offset mode
				r.read(10);   // offset samples
				pcmSamples = r.read(10);
				commonSize = r.read(10);
			}
			if (frameSize == 0 || pos + frameSize > b.size)
				break;
			Granule g;
			if (commonSize)
			{
				if (!readGranule(r, g, error))
					return false;
			}
			else
				g.channels = stereo ? 2 : 1;
			if (r.overrun())
			{
				error = "EALayer3 frame runs past its block";
				return false;
			}
			const size_t pcmStart = (r.pos() + 7) / 8;
			if (pcmSamples)
			{
				const size_t count = size_t(pcmSamples) * g.channels;
				if (pcmStart + count * 2 > b.size)
				{
					error = "EALayer3 PCM samples run past the block";
					return false;
				}
				g.pcm.resize(count);
				for (size_t i = 0; i < count; ++i)
					g.pcm[i] = static_cast<int16_t>((b.data[pcmStart + i * 2] << 8) | b.data[pcmStart + i * 2 + 1]);
			}
			if (pcmStart + g.pcm.size() * 2 != pos + frameSize)
			{
				error = "EALayer3 frame size does not match its contents";
				return false;
			}
			if (commonSize)
				out.push_back(std::move(g));
			else if (!out.empty())   // PCM only: belongs to the granule before
				out.back().pcm.insert(out.back().pcm.end(), g.pcm.begin(), g.pcm.end());
			pos += frameSize;
		}
	}
	return !out.empty();
}

const unsigned kMpegRates[4][3] = {{11025, 12000, 8000}, {0, 0, 0}, {22050, 24000, 16000}, {44100, 48000, 32000}};

/// standard MPEG layer III frames at 320 kbit/s (MPEG-1) or 160 kbit/s (MPEG-2), bit reservoir
bool rebuildMpeg(const std::vector<Granule> &granules, std::vector<uint8_t> &out, std::string &error)
{
	const Granule &first = granules.front();
	const unsigned rate = kMpegRates[first.versionIndex][first.rateIndex];
	const bool mpeg1 = first.mpeg1;
	const unsigned perFrame = mpeg1 ? 2 : 1;
	const size_t frames = granules.size() / perFrame;
	const unsigned frameBytes = mpeg1 ? 144 * 320000 / rate : 72 * 160000 / rate;
	const unsigned sideBytes = mpeg1 ? (first.channels == 1 ? 17 : 32) : (first.channels == 1 ? 9 : 17);
	const unsigned slot = frameBytes - 4 - sideBytes;
	const size_t maxBegin = mpeg1 ? 511 : 255;
	out.assign(frames * frameBytes, 0);
	size_t end = 0;   // end of the main data written so far, counted in slot bytes
	for (size_t k = 0; k < frames; ++k)
	{
		const Granule *g[2] = {&granules[k * perFrame], mpeg1 ? &granules[k * perFrame + 1] : nullptr};
		if (g[0]->channels != first.channels || g[0]->mpeg1 != mpeg1 || (g[1] && (g[1]->channels != first.channels || g[1]->mpeg1 != mpeg1)))
		{
			error = "EALayer3 granules change format";
			return false;
		}
		// main data of both granules, bit-exact one after the other
		BitWriter md;
		for (unsigned gi = 0; gi < perFrame; ++gi)
		{
			BitReader r(g[gi]->mainData.data(), g[gi]->mainData.size(), 0);
			size_t bits = 0;
			for (unsigned c = 0; c < g[gi]->channels; ++c)
				bits += g[gi]->partLength[c];
			md.copy(r, bits);
		}
		const std::vector<uint8_t> &data = md.bytes();
		const size_t start = k * slot;
		size_t at = start > maxBegin ? start - maxBegin : 0;
		if (at < end)
			at = end;
		if (at + data.size() > start + slot)
		{
			error = "EALayer3 frame too large for the bit reservoir";
			return false;
		}
		BitWriter h;
		h.write(11, 0x7FF);
		h.write(2, first.versionIndex);
		h.write(2, 1);    // layer III
		h.write(1, 1);    // no CRC
		h.write(4, 14);   // 320 / 160 kbit/s
		h.write(2, first.rateIndex);
		h.write(1, 0);    // padding
		h.write(1, 0);    // private
		h.write(2, g[0]->channelMode);
		h.write(2, g[0]->modeExtension);
		h.write(1, 1);    // copyright
		h.write(1, 1);    // original
		h.write(2, 0);    // emphasis
		const uint32_t begin = static_cast<uint32_t>(start - at);
		if (mpeg1)
		{
			h.write(9, begin);
			h.write(first.channels == 1 ? 5 : 3, 0);
			for (unsigned c = 0; c < first.channels; ++c)
				h.write(4, g[1]->scfsi[c]);
			for (unsigned gi = 0; gi < 2; ++gi)
				for (unsigned c = 0; c < first.channels; ++c)
				{
					h.write(12, g[gi]->partLength[c]);
					h.write(32, g[gi]->side1[c]);
					h.write(15, g[gi]->side2[c]);
				}
		}
		else
		{
			h.write(8, begin);
			h.write(first.channels == 1 ? 1 : 2, 0);
			for (unsigned c = 0; c < first.channels; ++c)
			{
				h.write(12, g[0]->partLength[c]);
				h.write(32, g[0]->side1[c]);
				h.write(19, g[0]->side2[c]);
			}
		}
		const std::vector<uint8_t> &hb = h.bytes();
		if (hb.size() != 4 + sideBytes)
		{
			error = "EALayer3 side information has the wrong size";
			return false;
		}
		memcpy(&out[k * frameBytes], hb.data(), hb.size());
		for (size_t i = 0; i < data.size(); ++i)
		{
			const size_t logical = at + i;
			out[(logical / slot) * frameBytes + 4 + sideBytes + logical % slot] = data[i];
		}
		end = at + data.size();
	}
	return true;
}

/// version 1: where the sound starts in the decoder's output (its first samples, carried as PCM, stand
/// for the output just before the end of the MPEG frame that has them); false when they are not in
/// the first frames or do not fit
bool v1Start(const std::vector<Granule> &granules, unsigned channels, size_t &start)
{
	start = 0;
	for (size_t i = 0; i < granules.size(); ++i)
	{
		const Granule &g = granules[i];
		if (g.pcm.empty())
			continue;
		const size_t perFrame = g.mpeg1 ? 2 : 1;
		const size_t frameEnd = (i / perFrame + 1) * perFrame * 576;
		const size_t count = g.pcm.size() / (channels ? channels : 1);
		if (g.channels != channels || count > frameEnd || i >= 4)
			return false;
		start = frameEnd - count;
		return true;
	}
	return true;
}

bool decodeEaLayer3(const std::vector<Block> &blocks, const EaacHeader &h, std::vector<int16_t> &pcm, unsigned &channels,
                    std::string &error)
{
	if (!g_mpegDecoder)
	{
		error = "no MPEG decoder";
		return false;
	}
	std::vector<Granule> granules;
	if (!parseEaLayer3(blocks, h.codec, granules, error))
		return false;
	std::vector<uint8_t> mpeg;
	if (!rebuildMpeg(granules, mpeg, error))
		return false;
	unsigned rate = 0;
	channels = 0;
	if (!g_mpegDecoder(mpeg.data(), mpeg.size(), pcm, channels, rate) || channels == 0)
	{
		error = "the MPEG decoder failed";
		return false;
	}
	if (h.codec == CODEC_EALAYER3_V1)
	{
		size_t start = 0;
		if (!v1Start(granules, channels, start))
		{
			error = "EALayer3 version 1 PCM samples in the wrong place";
			return false;
		}
		for (size_t i = 0; i < granules.size(); ++i)
			if (!granules[i].pcm.empty())
			{
				const std::vector<int16_t> &p = granules[i].pcm;
				if (pcm.size() < start * channels + p.size())
					pcm.resize(start * channels + p.size(), 0);
				memcpy(&pcm[start * channels], p.data(), p.size() * sizeof(int16_t));
				break;
			}
		pcm.erase(pcm.begin(), pcm.begin() + std::min(pcm.size(), start * channels));
		return true;
	}
	// one granule = 576 samples; PCM carried by a granule replaces its decoded output
	for (size_t i = 0; i < granules.size(); ++i)
	{
		const std::vector<int16_t> &p = granules[i].pcm;
		if (p.empty() || granules[i].channels != channels)
			continue;
		const size_t at = i * 576 * channels;
		if (pcm.size() < at + p.size())
			pcm.resize(at + p.size(), 0);
		memcpy(&pcm[at], p.data(), p.size() * sizeof(int16_t));
	}
	return true;
}

} // namespace

void setMpegDecoder(MpegDecoder decoder)
{
	g_mpegDecoder = decoder;
}

namespace
{
const MusicOutput *g_musicOutput = nullptr;
}

void setMusicOutput(const MusicOutput *output)
{
	g_musicOutput = output;
}

const MusicOutput *musicOutput()
{
	return g_musicOutput;
}

// AudioFile (runtime layout): +4 subtitle {length, pointer}, +12 sample count, +16 sample rate,
// +20 codec header pointer, +24 header size, +28 channels (byte).
// AudioFileMP3Passthrough (runtime layout, 16 bytes): +4 subtitle {length, pointer}, +12 channels (byte), +13 isStreamed (byte).
bool readAudioFileInfo(const Asset &a, AudioFileInfo &out)
{
	if (a.data == nullptr)
		return false;
	if (a.typeId == hash("AudioFileMP3Passthrough"))
	{
		if (a.size < 14)
			return false;
		out = AudioFileInfo();
		out.channels = a.data[12];
		const uint32_t len = a.u32(4);
		const char *s = static_cast<const char *>(a.pointer(8));
		if (s && a.u32(8) + len <= a.size)
			out.subtitle.assign(s, strnlen(s, len));
		return true;
	}
	if (a.size < 29)
		return false;
	out.samples = a.u32(12);
	out.sampleRate = a.u32(16);
	out.headerSize = a.u32(24);
	out.header = out.headerSize ? static_cast<const uint8_t *>(a.pointer(20)) : nullptr;
	if (out.header && a.u32(20) + out.headerSize > a.size)
		out.header = nullptr;
	out.channels = a.data[28];
	const uint32_t len = a.u32(4);
	const char *s = static_cast<const char *>(a.pointer(8));
	if (s && a.u32(8) + len <= a.size)
		out.subtitle.assign(s, strnlen(s, len));
	return true;
}

std::string audioDataPath(const Asset &a)
{
	return cdataPath(a);
}

namespace
{
/// the blocks of a sound in the EAAC layout, decoded
bool decodeBlocks(const EaacHeader &h, const uint8_t *data, size_t size, DecodedAudio &out, std::string &error)
{
	const std::vector<Block> blocks = splitBlocks(data, size);
	if (blocks.empty())
	{
		error = "no audio blocks";
		return false;
	}

	std::vector<int16_t> pcm;
	unsigned channels = h.channels;
	if (h.codec == CODEC_XAS1)
	{
		out.codec = "XAS";
		if (!decodeXas(blocks, h.channels, pcm, error))
			return false;
	}
	else if (h.codec == CODEC_EALAYER3_V1 || h.codec == CODEC_EALAYER3_V2_PCM || h.codec == CODEC_EALAYER3_V2_SPIKE)
	{
		out.codec = "EALayer3";
		if (!decodeEaLayer3(blocks, h, pcm, channels, error))
			return false;
	}
	else
	{
		char buf[64];
		snprintf(buf, sizeof(buf), "codec %u is not supported", h.codec);
		error = buf;
		return false;
	}

	// exactly the sample count of the header
	pcm.resize(size_t(h.samples) * channels, 0);
	out.sampleRate = h.sampleRate;
	if (channels <= 2)
	{
		out.channels = channels;
		out.pcm.swap(pcm);
	}
	else
	{
		// more channels: the even ones to the left, the odd ones to the right
		out.channels = 2;
		out.pcm.assign(size_t(h.samples) * 2, 0);
		for (size_t s = 0; s < h.samples; ++s)
		{
			int sum[2] = {0, 0}, count[2] = {0, 0};
			for (unsigned c = 0; c < channels; ++c)
			{
				sum[c & 1] += pcm[s * channels + c];
				++count[c & 1];
			}
			out.pcm[s * 2] = clamp16(sum[0] / (count[0] ? count[0] : 1));
			out.pcm[s * 2 + 1] = clamp16(sum[1] / (count[1] ? count[1] : 1));
		}
	}
	return true;
}

} // namespace

bool decodeAudioFile(const Asset &audioFile, FileSource &files, DecodedAudio &out, std::string &error)
{
	AudioFileInfo info;
	if (!readAudioFileInfo(audioFile, info))
	{
		error = "not an AudioFile";
		return false;
	}
	const std::string path = audioDataPath(audioFile);
	std::vector<uint8_t> raw;
	if (!files.read(path, raw))
	{
		error = "missing " + path;
		return false;
	}
	if (isRefPack(raw.data(), raw.size()))
	{
		std::vector<uint8_t> plain;
		if (!refPackDecompress(raw.data(), raw.size(), plain, error))
			return false;
		raw.swap(plain);
	}

	if (audioFile.typeId == hash("AudioFileMP3Passthrough"))
	{
		if (!g_mpegDecoder)
		{
			error = "no MPEG decoder";
			return false;
		}
		out.codec = "MP3Passthrough";
		if (!g_mpegDecoder(raw.data(), raw.size(), out.pcm, out.channels, out.sampleRate))
		{
			error = "MP3 passthrough decode failed";
			return false;
		}
		return true;
	}

	// the codec header: kept in the asset for streamed files, else at the start of the data
	EaacHeader h;
	size_t dataStart = 0;
	if (info.header)
	{
		if (!parseEaac(info.header, info.headerSize, h))
		{
			error = "bad codec header in the asset";
			return false;
		}
	}
	else
	{
		if (!parseEaac(raw.data(), raw.size(), h))
		{
			error = "bad codec header";
			return false;
		}
		dataStart = h.size;
	}
	return decodeBlocks(h, raw.data() + dataStart, raw.size() - dataStart, out, error);
}

void makeWav(const DecodedAudio &a, std::vector<uint8_t> &out)
{
	const uint32_t dataBytes = static_cast<uint32_t>(a.pcm.size() * 2);
	out.resize(44 + dataBytes);
	uint8_t *p = out.data();
	auto put32 = [&](size_t at, uint32_t v) {
		p[at] = uint8_t(v);
		p[at + 1] = uint8_t(v >> 8);
		p[at + 2] = uint8_t(v >> 16);
		p[at + 3] = uint8_t(v >> 24);
	};
	auto put16 = [&](size_t at, uint32_t v) {
		p[at] = uint8_t(v);
		p[at + 1] = uint8_t(v >> 8);
	};
	memcpy(p, "RIFF", 4);
	put32(4, 36 + dataBytes);
	memcpy(p + 8, "WAVEfmt ", 8);
	put32(16, 16);
	put16(20, 1);   // PCM
	put16(22, a.channels);
	put32(24, a.sampleRate);
	put32(28, a.sampleRate * a.channels * 2);
	put16(32, a.channels * 2);
	put16(34, 16);
	memcpy(p + 36, "data", 4);
	put32(40, dataBytes);
	for (size_t i = 0; i < a.pcm.size(); ++i)
		put16(44 + i * 2, static_cast<uint16_t>(a.pcm[i]));
}

bool makePlayable(const uint8_t *header, size_t headerSize, const uint8_t *data, size_t size, PlayableSound &out,
                  std::string &error)
{
	out = PlayableSound();
	EaacHeader h;
	if (!parseEaac(header, headerSize, h))
	{
		error = "bad codec header";
		return false;
	}
	out.frames = h.samples;
	if (h.codec == CODEC_EALAYER3_V1)
	{
		// MPEG frames, decoded as they play
		const std::vector<Block> blocks = splitBlocks(data, size);
		std::vector<Granule> granules;
		size_t start = 0;
		if (!blocks.empty() && parseEaLayer3(blocks, h.codec, granules, error) && granules.front().channels <= 2
		    && v1Start(granules, granules.front().channels, start) && rebuildMpeg(granules, out.data, error))
		{
			const Granule &first = granules.front();
			out.mpeg = true;
			out.channels = first.channels;
			out.sampleRate = kMpegRates[first.versionIndex][first.rateIndex];
			for (const Granule &g : granules)
				if (!g.pcm.empty())
				{
					out.prefix = g.pcm;
					break;
				}
			out.skip = static_cast<unsigned>(start + out.prefix.size() / out.channels);
			return true;
		}
		out.data.clear();
	}
	// anything else: decoded whole
	DecodedAudio a;
	if (!decodeBlocks(h, data, size, a, error))
		return false;
	makeWav(a, out.data);
	out.mpeg = false;
	out.channels = a.channels;
	out.sampleRate = a.sampleRate;
	out.prefix.clear();
	out.skip = 0;
	return true;
}

// --- AudioEvent / Multisound -------------------------------------------------------------------
// AudioEvent (runtime layout, from the SDK schema): +4 Volume, +8 VolumeShift, +16 MinVolume,
// +32 Limit, +36 Priority, +40 Type, +44 Control, +48 MinRange, +52 MaxRange, +56 LowPassCutoff,
// +84 PitchShift*, +92 Delay*, +128 Attack[], +136 Sound[], +144 Decay[] (lists are {count,
// pointer}; items are {AudioFile reference, weight, volume}). Percentages are fractions.
// Multisound: +4 Control, +8 Subsound[] (items of 28 bytes, starting with the event reference).
// AmbientStream: as AudioEvent up to +124, +128 Filename* (one AudioFile reference).
namespace
{
const char *const kAudioPriority[] = {"LOWEST", "LOW", "NORMAL", "HIGH", "HIGHEST", "CRITICAL"};
const char *const kAudioType[] = {"UI", "WORLD", "SHROUDED", "VOICE", "PLAYER", "ALLIES", "ENEMIES", "EVERYONE"};
const char *const kAudioVolumeSlider[] = {"SOUNDFX", "VOICE", "MUSIC", "AMBIENT", "MOVIE", "NONE"};
std::string num(float v)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%g", v);
	return buf;
}

/// names, weights and volumes of a list of AudioFileRefWithWeight ({reference, weight, volume}) items
struct WeightedRefList
{
	std::string names;
	std::string weights;
	std::string volumes;
	bool hasNonDefaultWeight = false;
	bool hasNonDefaultVolume = false;
};

WeightedRefList readWeightedRefs(const TokenObject &t, const char *field)
{
	WeightedRefList out;
	for (const TokenObject &item : t.list(field))
		if (const Asset *r = item.getRef("<text>"))
		{
			if (!out.names.empty())
			{
				out.names += ' ';
				out.weights += ' ';
				out.volumes += ' ';
			}
			out.names += r->instanceName();
			const uint32_t w = item.has("Weight") ? item.getU32("Weight") : 1000u;
			const float vol = item.has("Volume") ? item.getFloat("Volume") : 1.0f;
			out.weights += std::to_string(w);
			out.volumes += num(vol * 100.0f);
			if (w != 1000u)
				out.hasNonDefaultWeight = true;
			if (vol < 0.9999f || vol > 1.0001f)
				out.hasNonDefaultVolume = true;
		}
	return out;
}
} // namespace

// AudioEvent(+Overridable), Multisound(+Overridable), AmbientStream, DialogEvent, MusicTrack (and MP3* variants) are
// "Xml" types, read by field name (the game's compiled layout: Command & Conquer 3's have no Shrunken* fields and
// shorter list items than Red Alert 3's)
std::string audioEventIni(const Asset &a)
{
	if (a.data == nullptr)
		return std::string();
	const TokenObject t = TokenObject::root(a);
	if (!t.isStructure())
		return std::string();
	std::string s = std::string("AudioEvent ") + a.instanceName() + "\n";
	const bool isMultisound = a.typeId == hash("Multisound") || a.typeId == hash("MultisoundOverridable");
	if (isMultisound)
	{
		std::string subs, entries;
		for (const TokenObject &item : t.list("Subsound"))
			if (const Asset *r = item.getRef("<text>"))
			{
				if (!subs.empty())
					subs += ' ';
				subs += r->instanceName();
				entries += std::string("  SubsoundEntry = ") + r->instanceName() +
				           " Weight=" + std::to_string(item.has("Weight") ? item.getU32("Weight") : 1000u);
				if (item.has("PitchShiftLow"))
					entries += " PitchLow=" + num(item.getFloat("PitchShiftLow"));
				if (item.has("PitchShiftHigh"))
					entries += " PitchHigh=" + num(item.getFloat("PitchShiftHigh"));
				if (item.has("Volume"))
					entries += " Volume=" + num(item.getFloat("Volume") * 100.0f);
				if (item.has("PlayPercent"))
					entries += " PlayPercent=" + num(item.getFloat("PlayPercent") * 100.0f);
				if (item.has("VolumeShift"))
					entries += " VolumeShift=" + num(item.getFloat("VolumeShift") * 100.0f);
				entries += "\n";
			}
		if (subs.empty())
			return std::string();
		const bool loop = t.flagNamed("Control", "LOOP");
		const bool playOne = t.flagNamed("Control", "PLAY_ONE");
		std::string ctl;
		if (loop)
			ctl += "LOOP ";
		if (playOne)
			ctl += "PLAY_ONE ";
		if (!ctl.empty())
			s += "  Control = " + ctl.substr(0, ctl.size() - 1) + "\n";
		if (loop)
			s += "  LoopCount = 0\n";
		s += "  Subsounds = " + subs + "\n";
		s += entries;
		s += "End\n";
		return s;
	}
	// (R5.12 / T1) AmbientStream, DialogEvent, MusicTrack (and MP3* mod variants): BaseSingleSound fields + Filename
	const bool isAmbient = a.typeId == hash("AmbientStream") || a.typeId == hash("MP3AmbientStream");
	const bool isDialog = a.typeId == hash("DialogEvent") || a.typeId == hash("MP3DialogEvent");
	const bool isMusic = a.typeId == hash("MusicTrack") || a.typeId == hash("MP3MusicTrack");
	const bool stream = isAmbient || isDialog || isMusic;
	WeightedRefList soundsList;
	if (stream)
	{
		if (const Asset *r = t.getRef("Filename"))
			soundsList.names = r->instanceName();
	}
	else
		soundsList = readWeightedRefs(t, "Sound");
	if (soundsList.names.empty())
		return std::string();
	s += "  Volume = " + num(t.getFloat("Volume") * 100) + "\n";
	s += "  VolumeShift = " + num(t.getFloat("VolumeShift") * 100) + "\n";
	if (t.has("PerFileVolumeShift") && t.getFloat("PerFileVolumeShift") != 0.0f)
		s += "  PerFileVolumeShift = " + num(t.getFloat("PerFileVolumeShift") * 100) + "\n";
	s += "  MinVolume = " + num(t.getFloat("MinVolume") * 100) + "\n";
	if (t.has("ShrunkenPitchModifier") && t.getFloat("ShrunkenPitchModifier") > 0.0f)
		s += "  ShrunkenPitchModifier = " + num(t.getFloat("ShrunkenPitchModifier")) + "\n";
	if (t.has("ShrunkenVolumeModifier") && t.getFloat("ShrunkenVolumeModifier") >= 0.0f)
		s += "  ShrunkenVolumeModifier = " + num(t.getFloat("ShrunkenVolumeModifier") * 100) + "\n";
	if (t.has("PlayPercent"))
		s += "  PlayPercent = " + num(t.getFloat("PlayPercent") * 100) + "\n";
	s += "  Limit = " + std::to_string(t.getU32("Limit")) + "\n";
	for (uint32_t off : t.valueList("LimitGroup"))
		if (const Asset *lg = a.reference(off))
		{
			int lim = 0;
			if (lg->data)
			{
				const TokenObject lgt = TokenObject::root(*lg);
				if (lgt.isStructure())
					lim = lgt.getInt("Limit");
			}
			s += std::string("  LimitGroup = ") + lg->instanceName() + " " + std::to_string(lim) + "\n";
		}
	const uint32_t priority = t.getU32("Priority");
	s += std::string("  Priority = ") + (priority < 6 ? kAudioPriority[priority] : "NORMAL") + "\n";
	std::string type;
	const uint32_t types = t.getU32("Type");
	for (unsigned b = 0; b < 8; ++b)
		if (types & (1u << b))
			type += std::string(type.empty() ? "" : " ") + kAudioType[b];
	if (!type.empty())
		s += "  Type = " + type + "\n";
	const bool loop = t.flagNamed("Control", "LOOP");
	std::string ctl;
	if (loop)
		ctl += "LOOP ";
	if (!t.flagNamed("Control", "SEQUENTIAL"))
		ctl += "RANDOM ";
	if (!stream && t.flagNamed("Control", "ALL"))
		ctl += "ALL ";
	if (t.flagNamed("Control", "POSTDELAY"))
		ctl += "POSTDELAY ";
	if (t.flagNamed("Control", "INTERRUPT"))
		ctl += "INTERRUPT ";
	if (t.flagNamed("Control", "RANDOMSTART"))
		ctl += "RANDOMSTART ";
	if (t.flagNamed("Control", "SMART_LIMITING"))
		ctl += "SMART_LIMITING ";
	if (t.flagNamed("Control", "FADE_ON_KILL"))
		ctl += "FADE_ON_KILL ";
	if (t.flagNamed("Control", "FADE_ON_START"))
		ctl += "FADE_ON_START ";
	if (t.flagNamed("Control", "ALLOW_KILL_MID_FILE"))
		ctl += "ALLOW_KILL_MID_FILE ";
	if (t.flagNamed("Control", "IMMEDIATE_DECAY_ON_KILL"))
		ctl += "IMMEDIATE_DECAY_ON_KILL ";
	if (!ctl.empty())
		s += "  Control = " + ctl.substr(0, ctl.size() - 1) + "\n";
	if (loop)
		s += "  LoopCount = 0\n";
	uint32_t submix = isMusic ? 2u : isDialog ? 1u : isAmbient ? 3u : 0u;
	if (t.has("SubmixSlider"))
		submix = t.getU32("SubmixSlider");
	if (submix < 6)
		s += std::string("  SubmixSlider = ") + kAudioVolumeSlider[submix] + "\n";
	for (const TokenObject &vm : t.list("VolumeSliderMultiplier"))
	{
		const uint32_t sl = vm.getU32("Slider");
		if (sl < 6)
			s += std::string("  VolumeSliderMultiplier = ") + kAudioVolumeSlider[sl] + " " + num(vm.getFloat("Multiplier")) + "\n";
	}
	s += "  MinRange = " + num(t.getFloat("MinRange")) + "\n";
	s += "  MaxRange = " + num(t.getFloat("MaxRange")) + "\n";
	if (t.getFloat("LowPassCutoff") > 0)
		s += "  LowPassCutoff = " + num(t.getFloat("LowPassCutoff") * 100) + "\n";
	if (t.has("ZoomedInOffscreenVolumePercent"))
		s += "  ZoomedInOffscreenVolumePercent = " + num(t.getFloat("ZoomedInOffscreenVolumePercent") * 100) + "\n";
	if (t.has("ZoomedInOffscreenMinVolumePercent"))
		s += "  ZoomedInOffscreenMinVolumePercent = " + num(t.getFloat("ZoomedInOffscreenMinVolumePercent") * 100) + "\n";
	if (t.has("ZoomedInOffscreenOcclusionPercent"))
		s += "  ZoomedInOffscreenOcclusionPercent = " + num(t.getFloat("ZoomedInOffscreenOcclusionPercent") * 100) + "\n";
	if (t.has("ReverbEffectLevel"))
		s += "  ReverbEffectLevel = " + num(t.getFloat("ReverbEffectLevel") * 100) + "\n";
	if (t.has("DryLevel"))
		s += "  DryLevel = " + num(t.getFloat("DryLevel") * 100) + "\n";
	if (const uint32_t p = t.offset("PitchShift"))
		s += "  PitchShift = " + num(t.floatAt(p)) + " " + num(t.floatAt(p + 4)) + "\n";
	if (const uint32_t p = t.offset("PerFilePitchShift"))
		s += "  PerFilePitchShift = " + num(t.floatAt(p)) + " " + num(t.floatAt(p + 4)) + "\n";
	if (const uint32_t p = t.offset("Delay"))
		s += "  Delay = " + std::to_string(t.u32At(p)) + " " + std::to_string(t.u32At(p + 4)) + "\n";
	if (const uint32_t p = t.offset("InitialDelay"))
		s += "  InitialDelay = " + std::to_string(t.u32At(p)) + " " + std::to_string(t.u32At(p + 4)) + "\n";
	if (const uint32_t p = t.offset("MinRangeShift"))
		s += "  MinRangeShift = " + num(t.floatAt(p)) + " " + num(t.floatAt(p + 4)) + "\n";
	if (const uint32_t p = t.offset("MaxRangeShift"))
		s += "  MaxRangeShift = " + num(t.floatAt(p)) + " " + num(t.floatAt(p + 4)) + "\n";
	if (const uint32_t p = t.offset("NonInterruptibleTime"))
		s += "  NonInterruptibleTimeMs = " + num(t.floatAt(p) * 1000.0f) + " " + num(t.floatAt(p + 4) * 1000.0f) + "\n";
	s += "  Sounds = " + soundsList.names + "\n";
	if (soundsList.hasNonDefaultWeight)
		s += "  SoundsWeights = " + soundsList.weights + "\n";
	if (soundsList.hasNonDefaultVolume)
		s += "  SoundsVolumes = " + soundsList.volumes + "\n";
	const WeightedRefList attack = stream ? WeightedRefList() : readWeightedRefs(t, "Attack");
	const WeightedRefList decay = stream ? WeightedRefList() : readWeightedRefs(t, "Decay");
	if (!attack.names.empty())
	{
		s += "  Attack = " + attack.names + "\n";
		if (attack.hasNonDefaultWeight)
			s += "  AttackWeights = " + attack.weights + "\n";
		if (attack.hasNonDefaultVolume)
			s += "  AttackVolumes = " + attack.volumes + "\n";
	}
	if (!decay.names.empty())
	{
		s += "  Decay = " + decay.names + "\n";
		if (decay.hasNonDefaultWeight)
			s += "  DecayWeights = " + decay.weights + "\n";
		if (decay.hasNonDefaultVolume)
			s += "  DecayVolumes = " + decay.volumes + "\n";
	}
	s += "End\n";
	return s;
}

namespace
{
unsigned audioFileDurationMs(const Asset *af)
{
	if (!af)
		return 0;
	AudioFileInfo info;
	if (!readAudioFileInfo(*af, info) || info.sampleRate == 0 || info.samples == 0)
		return 0;
	return static_cast<unsigned>((static_cast<uint64_t>(info.samples) * 1000ULL + info.sampleRate - 1) / info.sampleRate);
}
} // namespace

unsigned audioEventDurationMs(const Asset &a)
{
	if (a.data == nullptr)
		return 0;
	const TokenObject t = TokenObject::root(a);
	if (!t.isStructure())
		return 0;
	if (a.typeId == hash("Multisound") || a.typeId == hash("MultisoundOverridable"))
	{
		unsigned best = 0;
		for (const TokenObject &item : t.list("Subsound"))
			if (const Asset *r = item.getRef("<text>"))
			{
				const unsigned d = audioEventDurationMs(*r);
				if (d > best)
					best = d;
			}
		return best;
	}
	const bool stream = a.typeId == hash("AmbientStream") || a.typeId == hash("MP3AmbientStream") ||
	                    a.typeId == hash("DialogEvent") || a.typeId == hash("MP3DialogEvent") ||
	                    a.typeId == hash("MusicTrack") || a.typeId == hash("MP3MusicTrack");
	if (stream)
		return audioFileDurationMs(t.getRef("Filename"));
	unsigned best = 0;
	for (const TokenObject &item : t.list("Sound"))
		if (const Asset *r = item.getRef("<text>"))
		{
			const unsigned d = audioFileDurationMs(r);
			if (d > best)
				best = d;
		}
	return best;
}

} // namespace Sage
