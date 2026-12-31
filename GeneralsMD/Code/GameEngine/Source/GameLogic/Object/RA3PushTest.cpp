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

// RA3PushTest.cpp -- CustomSageEngine (rules 4, M3): the unit test of GameLogic/RA3Push.h against IDA round 17's samples S1, S2,
// S3a, S3b (tools/ra3/ref/r17_push/*.tsv, copied from the delivery's b1/samples). Their queue columns are the original
// 76D230 (writes) and 7559A0 (consume) run in its CPU on given inputs: positions and pairs as the samples prescribe,
// every receiver's radius 18, a source's 18 (S2's five Conscripts: 6), a source's facing its matrix's X column
// (cos h, sin h, 0) stored as floats (S3: h = atan2(-y, -x) of its position; S1 / S2: the heading column). Per row:
// the pairs' writes into the row's unit's queue (the pair's second the source), the queue against
// queue_before_consume, then (moving units) the consume against native_7559A0_output and the queue against
// queue_after_consume. Every X, Y and output component bit for bit, the IDs and lives exactly.
//
//   ra3push_test [directory]   (default tools/ra3/ref/r17_push; exit 0: all pass)

#include "GameLogic/RA3Push.h"

#include <map>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace
{

std::vector<double> numbers(const std::string &s)
{
	std::vector<double> out;
	const char *p = s.c_str();
	while (*p)
	{
		if ((*p >= '0' && *p <= '9') || (*p == '-' && ((p[1] >= '0' && p[1] <= '9') || p[1] == '.')))
		{
			char *end = nullptr;
			out.push_back(strtod(p, &end));
			p = end;
		}
		else
			++p;
	}
	return out;
}

unsigned int bitsOf(float f)
{
	unsigned int u;
	memcpy(&u, &f, sizeof(u));
	return u;
}

struct Row
{
	std::map<std::string, std::string> col;
	const std::string &operator[](const char *k) const
	{
		static const std::string none;
		std::map<std::string, std::string>::const_iterator it = col.find(k);
		return it == col.end() ? none : it->second;
	}
};

std::vector<std::string> split(const std::string &line)
{
	std::vector<std::string> out;
	size_t a = 0;
	for (;;)
	{
		const size_t b = line.find('\t', a);
		out.push_back(line.substr(a, b == std::string::npos ? std::string::npos : b - a));
		if (b == std::string::npos)
			break;
		a = b + 1;
	}
	return out;
}

int g_values = 0, g_bad = 0;

void same(float got, double want, const char *what, int tick, int id)
{
	++g_values;
	if (bitsOf(got) != bitsOf((float)want))
	{
		++g_bad;
		if (g_bad <= 20)
			printf("  tick %d unit %d %s: %.9g (%08X) want %.9g (%08X)\n", tick, id, what, got, bitsOf(got), want,
				bitsOf((float)want));
	}
}

void sameQueue(const RA3DisturbanceQueue &q, const std::string &col, const char *what, int tick, int id)
{
	const std::vector<double> v = numbers(col);
	if (v.size() != q.count() * 4)
	{
		++g_bad;
		printf("  tick %d unit %d %s: %u entries, want %u\n", tick, id, what, (unsigned)q.count(), (unsigned)(v.size() / 4));
		return;
	}
	for (size_t i = 0; i < q.count(); ++i)
	{
		const RA3DisturbanceEntry &e = q.entry(i);
		same(e.x, v[i * 4], what, tick, id);
		same(e.y, v[i * 4 + 1], what, tick, id);
		g_values += 2;
		if (e.sourceID != (unsigned int)v[i * 4 + 2] || e.life != (unsigned int)v[i * 4 + 3])
		{
			++g_bad;
			printf("  tick %d unit %d %s: entry %u source %u life %u, want %u %u\n", tick, id, what, (unsigned)i, e.sourceID,
				e.life, (unsigned)v[i * 4 + 2], (unsigned)v[i * 4 + 3]);
		}
	}
}

double headingOf(const std::string &scenario, const std::vector<double> &pos, double deg)
{
	if (scenario.compare(0, 2, "S3") == 0)
	{
		const double y = pos[1] == 0.0 ? 0.0 : -pos[1];	// (the sample's integers: -0 is 0)
		const double x = pos[0] == 0.0 ? 0.0 : -pos[0];
		return atan2(y, x);
	}
	return deg * (3.141592653589793 / 180.0);
}

bool runFile(const std::string &path)
{
	FILE *f = fopen(path.c_str(), "rb");
	if (f == nullptr)
	{
		printf("%s: cannot open\n", path.c_str());
		++g_bad;
		return false;
	}
	std::vector<std::string> lines;
	std::string cur;
	int ch;
	while ((ch = fgetc(f)) != EOF)
	{
		if (ch == '\n')
		{
			if (!cur.empty() && cur[cur.size() - 1] == '\r')
				cur.erase(cur.size() - 1);
			lines.push_back(cur);
			cur.clear();
		}
		else
			cur.push_back((char)ch);
	}
	if (!cur.empty())
		lines.push_back(cur);
	fclose(f);
	if (lines.empty())
		return false;
	const std::vector<std::string> hdr = split(lines[0]);
	std::map<int, std::vector<Row> > ticks;
	for (size_t i = 1; i < lines.size(); ++i)
	{
		if (lines[i].empty())
			continue;
		const std::vector<std::string> c = split(lines[i]);
		Row r;
		for (size_t k = 0; k < hdr.size() && k < c.size(); ++k)
			r.col[hdr[k]] = c[k];
		ticks[atoi(r["tick"].c_str())].push_back(r);
	}
	const int valuesBefore = g_values, badBefore = g_bad;
	std::map<int, RA3DisturbanceQueue> queues;
	for (std::map<int, std::vector<Row> >::const_iterator t = ticks.begin(); t != ticks.end(); ++t)
	{
		std::map<int, const Row *> units;
		for (size_t i = 0; i < t->second.size(); ++i)
			units[atoi(t->second[i]["id"].c_str())] = &t->second[i];
		for (size_t i = 0; i < t->second.size(); ++i)
		{
			const Row &r = t->second[i];
			const int id = atoi(r["id"].c_str());
			RA3DisturbanceQueue &q = queues[id];
			const std::vector<double> pairs = numbers(r["fixture_pair_call_order"]);
			const std::vector<double> rp = numbers(r["position_input"]);
			const RA3PushVec rcvPos = { (float)rp[0], (float)rp[1], (float)rp[2] };
			for (size_t k = 0; k + 1 < pairs.size(); k += 2)
			{
				const int src = (int)pairs[k + 1];
				const Row &s = *units[src];
				const std::vector<double> sp = numbers(s["position_input"]);
				const RA3PushVec srcPos = { (float)sp[0], (float)sp[1], (float)sp[2] };
				const double h = headingOf(r["scenario"], sp, atof(s["heading_input_deg"].c_str()));
				const RA3PushVec axis = { (float)cos(h), (float)sin(h), 0.0f };
				const float srcRadius = (r["scenario"] == "S2" && src != 100) ? 6.0f : 18.0f;
				const RA3PushVec w = RA3PushMath::disturbanceOf(rcvPos, 18.0f, srcPos, axis, srcRadius);
				q.add(w.x, w.y, (unsigned int)src);
			}
			sameQueue(q, r["queue_before_consume"], "queue before", t->first, id);
			const std::vector<double> want = numbers(r["native_7559A0_output"]);
			if (want.size() == 3)
			{
				const RA3PushVec out = q.consume();
				same(out.x, want[0], "output x", t->first, id);
				same(out.y, want[1], "output y", t->first, id);
				same(out.z, want[2], "output z", t->first, id);
			}
			sameQueue(q, r["queue_after_consume"], "queue after", t->first, id);
		}
	}
	printf("%s: %d values, %d off\n", path.c_str(), g_values - valuesBefore, g_bad - badBefore);
	return g_bad == badBefore;
}

}

int main(int argc, char **argv)
{
	const std::string dir = argc > 1 ? argv[1] : "tools/ra3/ref/r17_push";
	const char *files[] = { "S1.tsv", "S2.tsv", "S3a.tsv", "S3b.tsv" };
	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
		runFile(dir + "/" + files[i]);
	// the formula's corners: one point (u = 0: zero, no random), at R (zero), straight ahead (n . u = 0: zero)
	{
		const RA3PushVec p = { 10.0f, 20.0f, 0.0f }, ax = { 1.0f, 0.0f, 0.0f };
		const RA3PushVec a = RA3PushMath::disturbanceOf(p, 18.0f, p, ax, 18.0f);
		const RA3PushVec far = { 10.0f, 56.0f, 0.0f }, ahead = { 0.0f, 20.0f, 0.0f };
		const RA3PushVec b = RA3PushMath::disturbanceOf(p, 18.0f, far, ax, 18.0f);
		const RA3PushVec c = RA3PushMath::disturbanceOf(p, 18.0f, ahead, ax, 18.0f);
		g_values += 3;
		if (a.x != 0.0f || a.y != 0.0f || b.x != 0.0f || b.y != 0.0f || c.x != 0.0f || c.y != 0.0f)
		{
			++g_bad;
			printf("  corners: %g %g / %g %g / %g %g (want zeros)\n", a.x, a.y, b.x, b.y, c.x, c.y);
		}
	}
	printf("%s: %d values, %d off\n", g_bad ? "FAIL" : "PASS", g_values, g_bad);
	return g_bad ? 1 : 0;
}
