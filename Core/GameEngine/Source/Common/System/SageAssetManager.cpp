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

// SageAssetManager.cpp -- loading layer for Red Alert 3 data, see SageAssetManager.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageAssetManager.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"

#include <cstdarg>
#include <cstdio>
#include <string>

SageAssetManager *TheSageAssetManager = nullptr;

namespace
{
// Messages go to the debug log and to stderr, so they are visible in release builds too
// (build/claude-rungame.sh captures stderr).
void say(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("%s", buf));
	fprintf(stderr, "[ra3] %s\n", buf);
	fflush(stderr);
}

Bool readWholeFile(const AsciiString &path, std::vector<uint8_t> &out)
{
	File *f = TheFileSystem->openFile(path.str(), File::READ | File::BINARY);
	if (f == nullptr)
		return FALSE;
	Int size = f->size();
	out.resize(size > 0 ? size : 0);
	Int got = size > 0 ? f->read(out.data(), size) : 0;
	f->close();
	return got == size;
}

AsciiString directoryOf(const AsciiString &path)
{
	const char *s = path.str();
	const char *slash = strrchr(s, '\\');
	const char *fwd = strrchr(s, '/');
	if (fwd > slash)
		slash = fwd;
	AsciiString dir;
	if (slash)
	{
		dir = s;
		dir.truncateTo(static_cast<Int>(slash - s + 1));
	}
	return dir;
}

unsigned long long key(UnsignedInt typeId, UnsignedInt instanceId)
{
	return (static_cast<unsigned long long>(typeId) << 32) | instanceId;
}
} // namespace

SageAssetManager::SageAssetManager()
{
}

SageAssetManager::~SageAssetManager()
{
	for (Sage::AssetStream *s : m_streams)
		delete s;
}

Bool SageAssetManager::loadSkuDef(const AsciiString &skuDefPath)
{
	FILE *fp = fopen(skuDefPath.str(), "rb");
	if (fp == nullptr)
	{
		say("cannot open %s", skuDefPath.str());
		return FALSE;
	}
	say("loading %s", skuDefPath.str());
	const AsciiString dir = directoryOf(skuDefPath);
	char line[1024];
	while (fgets(line, sizeof(line), fp))
	{
		// "command argument", e.g. "mod-game 1.12" or "add-big test3_1.0.big"
		char *end = line + strlen(line);
		while (end > line && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
			*--end = 0;
		char *arg = strchr(line, ' ');
		if (line[0] == 0 || line[0] == ';')
			continue;
		if (arg)
			*arg++ = 0;
		if (strcmp(line, "add-big") == 0 && arg)
		{
			AsciiString big = arg;
			if (!strchr(arg, ':'))
				big.format("%s%s", dir.str(), arg);
			if (TheArchiveFileSystem->loadArchive(big.str(), TRUE))
			{
				m_mounted.push_back(big);
				say("mounted %s", big.str());
			}
			else
				say("could not mount %s", big.str());
		}
		else
			say("skudef: ignoring \"%s %s\"", line, arg ? arg : "");
	}
	fclose(fp);

	if (m_mounted.empty())
		return FALSE;
	Sage::AssetStream *mod = loadStream("data\\mod.manifest");
	report();
	return mod != nullptr;
}

Sage::AssetStream *SageAssetManager::loadStream(const AsciiString &manifestPath)
{
	AsciiString lower = manifestPath;
	lower.toLower();
	for (Sage::AssetStream *s : m_streams)
		if (stricmp(s->getName().c_str(), lower.str()) == 0)
			return s;

	AsciiString base = manifestPath;
	base.truncateBy(static_cast<Int>(strlen(".manifest")));
	std::vector<uint8_t> manifest, bin, relo, imp;
	if (!readWholeFile(manifestPath, manifest))
		return nullptr;
	AsciiString p;
	p.format("%s.bin", base.str());
	Bool ok = readWholeFile(p, bin);
	p.format("%s.relo", base.str());
	ok = ok && readWholeFile(p, relo);
	p.format("%s.imp", base.str());
	ok = ok && readWholeFile(p, imp);
	if (!ok)
	{
		say("%s: .bin/.relo/.imp missing", manifestPath.str());
		return nullptr;
	}

	Sage::AssetStream *stream = new Sage::AssetStream;
	std::string error;
	if (!stream->load(lower.str(), manifest, bin, relo, imp, error))
	{
		say("%s: %s", manifestPath.str(), error.c_str());
		delete stream;
		return nullptr;
	}

	// streams this one builds on are loaded first, so the later stream wins on duplicate ids
	const AsciiString dir = directoryOf(manifestPath);
	for (const std::string &dep : stream->getReferencedManifests())
	{
		AsciiString depPath;
		depPath.format("%s%s", dir.str(), dep.c_str());
		if (loadStream(depPath) == nullptr)
		{
			Bool known = FALSE;
			for (const AsciiString &m : m_missing)
				known = known || m.compareNoCase(depPath) == 0;
			if (!known)
				m_missing.push_back(depPath);
		}
	}

	m_streams.push_back(stream);
	for (size_t i = 0; i < stream->getAssetCount(); ++i)
	{
		const Sage::Asset &a = stream->getAsset(i);
		m_assets[key(a.typeId, a.instanceId)] = &a;
	}
	resolveReferences();
	say("%s: %u assets, %u KB", manifestPath.str(), static_cast<unsigned>(stream->getAssetCount()),
	    static_cast<unsigned>(stream->getDataSize() / 1024));
	return stream;
}

void SageAssetManager::resolveReferences()
{
	for (Sage::AssetStream *s : m_streams)
	{
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			Sage::Asset &a = s->getAsset(i);
			for (UnsignedInt r = 0; r < a.refCount; ++r)
				a.resolved[r] = find(a.refs[r].typeId, a.refs[r].instanceId);
		}
	}
}

const Sage::Asset *SageAssetManager::find(UnsignedInt typeId, UnsignedInt instanceId) const
{
	std::map<unsigned long long, const Sage::Asset *>::const_iterator it = m_assets.find(key(typeId, instanceId));
	return it == m_assets.end() ? nullptr : it->second;
}

const Sage::Asset *SageAssetManager::find(const char *typeName, const char *instanceName) const
{
	return find(Sage::hash(typeName), Sage::instanceHash(instanceName));
}

void SageAssetManager::report() const
{
	std::map<std::string, int> types;
	size_t refs = 0, unresolved = 0, pointers = 0;
	for (const Sage::AssetStream *s : m_streams)
	{
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			std::string n(a.name);
			types[n.substr(0, n.find(':'))]++;
			pointers += a.relocationCount;
			for (UnsignedInt r = 0; r < a.refCount; ++r)
			{
				refs++;
				unresolved += a.resolved[r] == nullptr;
			}
		}
	}
	say("%u streams, %u assets, %u pointer slots, %u references (%u unresolved)", static_cast<unsigned>(m_streams.size()),
	    static_cast<unsigned>(m_assets.size()), static_cast<unsigned>(pointers), static_cast<unsigned>(refs),
	    static_cast<unsigned>(unresolved));
	for (std::map<std::string, int>::const_iterator it = types.begin(); it != types.end(); ++it)
		say("  %5d %s", it->second, it->first.c_str());
	for (const AsciiString &m : m_missing)
		say("not found: %s (references into it stay unresolved)", m.str());
	// show one object and where its first reference slot leads, as a spot check
	for (const Sage::AssetStream *s : m_streams)
	{
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			if (a.importCount)
			{
				const Sage::Asset *t = a.reference(a.imports[0]);
				say("example: %s (%s, %u bytes) -> %s", a.name, a.source, a.size, t ? t->name : "(not loaded)");
				return;
			}
		}
	}
}
