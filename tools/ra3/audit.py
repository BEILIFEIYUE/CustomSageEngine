#!/usr/bin/env python3
r"""audit.py -- CustomSageEngine R11.1: what Red Alert 3's data asks for, against what CustomSageEngine reads.

    python audit.py fields   --xml <SageXml> --src <repository> [--out <folder>]
        Every element and attribute of the units', buildings' and effects' data (the SDK's SageXml: the three
        factions, Neutral, BaseObjects, Includes, Civilian, FXParticleSystems and the GlobalData files the objects
        use), and whether CustomSageEngine's code that reads Red Alert 3's data names it (as a quoted string). An element or
        attribute the code never names is never read: what the data asks for there does not happen in the game.
        Writes fields.tsv (all of them) and unread.tsv (the ones not named, the most used first).

    python audit.py statuses --xml <SageXml> --src <repository> --names <ObjectStatus names> [--xsd <Schemas/xsd>]
                             [--out <folder>]
        Every ObjectStatus the data uses, where it uses it (as a condition or setting it), and whether CustomSageEngine sets
        it (a RA3WeaponStatuses::set with the name in the code, or data that sets it through a field CustomSageEngine reads).
        --names: a file with the 223 names, one per line or "bit,name" lines. --xsd <Schemas/xsd>: also what a
        module sets by its schema's default (a field it leaves out: every EngineerContain's NO_REFUND). A setter
        counts as read where the code names the field near where it names the element.

    python audit.py names    --xml <SageXml> --game <RA3 folder> [--lang english|chinese_t] [--out <folder>]
        Every GameObject of the three factions, Neutral and Civilian: the label the importer gives it (NAME:<object>),
        the DisplayName its data names, and whether each is in the game's string file (data\gamestrings.csf of the
        newest patch that has one, the .skudef chain).

    python audit.py commands --xml <SageXml> [--out <folder>]
        The LogicCommand types of the command sets the three factions' objects use: how many objects have each, and
        whether CustomSageEngine's interface (GeneralsMD/RA3Base/Data/Lua/hud) has a button for it.

The SDK's XML is the source of the game's data (1.12; a few assets differ in patches, see R8.1). The report has
Electronic Arts' names in it: it goes in build/ (not committed).
"""
import argparse
import collections
import os
import re
import sys

# The data that the units, buildings and their effects are made of (paths under SageXml)
FACTION_DIRS = ["Allied", "Soviet", "Japan", "Neutral", "BaseObjects", "Includes"]
OTHER_DIRS = ["Civilian", "FXParticleSystems"]
GLOBAL_FILES = ["Armor.xml", "AttributeModifier.xml", "DamageFX.xml", "ExperienceLevels.xml", "FXList.xml",
                "FXListAllied.xml", "FXListCivilian.xml", "FXListJapan.xml", "FXListSoviet.xml", "FXListAudio.xml",
                "InvisibilityTemplates.xml", "Locomotor.xml", "LogicCommand.xml", "LogicCommandSet.xml",
                "ObjectCreationLists.xml", "ProjectilePaths.xml", "ScorchMarks.xml", "SpecialPowerTemplates.xml",
                "Stances.xml", "Weapon.xml", "upgrade.xml", "UnitAITargetChooser.xml", "ExperienceLevels.xml"]
SKIP_PARTS = {"EP1", "MapSpecific", "Units_Campaign"}

# XML bookkeeping, not data
IGNORED_ATTRS = {"id", "inheritFrom", "xmlns", "xmlns:xai", "xai:joinAction", "xmlns:xsi", "xsi:type",
                 "xi:include", "href", "xmlns:xi", "xai:joinKey"}
IGNORED_TAGS = {"AssetDeclaration", "Includes", "Include", "Tags", "Defines", "Define", "xi:include"}

TOKEN = re.compile(r'<!--.*?-->|<\?.*?\?>|<(/?)([\w:.]+)((?:[^<>"]|"[^"]*")*?)(/?)>', re.S)
ATTR = re.compile(r'([\w:.]+)\s*=\s*"([^"]*)"')
QUOTED = re.compile(r'"([A-Za-z_][A-Za-z0-9_]*)"')


def xml_files(xml, scope):
    dirs = FACTION_DIRS if scope == "faction" else OTHER_DIRS
    for d in dirs:
        for root, subdirs, files in os.walk(os.path.join(xml, d)):
            subdirs[:] = [s for s in subdirs if s not in SKIP_PARTS]
            for f in files:
                if f.lower().endswith(".xml"):
                    yield os.path.join(root, f)
    if scope == "faction":
        for f in GLOBAL_FILES:
            p = os.path.join(xml, "GlobalData", f)
            if os.path.exists(p):
                yield p


def walk(path):
    """(top-level asset id, parent tag, tag, attributes) for every element of a file"""
    try:
        text = open(path, encoding="utf-8", errors="replace").read()
    except OSError:
        return
    stack = []
    for m in TOKEN.finditer(text):
        if m.group(2) is None:
            continue
        closing, tag, rest, empty = m.group(1), m.group(2), m.group(3), m.group(4)
        if closing:
            while stack:
                if stack.pop()[0] == tag:
                    break
            continue
        attrs = dict(ATTR.findall(rest))
        asset = attrs.get("id") if len(stack) == 1 else (stack[1][1] if len(stack) > 1 else "")
        parent = stack[-1][0] if stack else ""
        yield asset or "", parent, tag, attrs
        if not empty:
            stack.append((tag, attrs.get("id", "")))


def source_names(src):
    """Every quoted identifier in CustomSageEngine's code (the engine's and the SAGE games' readers; not the generated tables
    of every field's name). A name built from pieces ("FirstHeight" + "Min") is not found: such a field shows as
    unread, check it by hand."""
    names = set()
    roots = [os.path.join(src, "Core"), os.path.join(src, "GeneralsMD")]
    for r in roots:
        for root, subdirs, files in os.walk(r):
            for f in files:
                if not f.endswith((".cpp", ".h", ".inl", ".hpp")):
                    continue
                low = f.lower()
                path = os.path.join(root, f)
                if "layout" in low or low == "sageenums.h":
                    continue                    # every field's name is in the generated tables
                try:
                    text = open(path, encoding="utf-8", errors="replace").read()
                except OSError:
                    continue
                names.update(QUOTED.findall(text))
    return names


def cmd_fields(args):
    named = source_names(args.src)
    os.makedirs(args.out, exist_ok=True)
    count = collections.defaultdict(lambda: [0, 0])          # (parent, tag, attr) -> [faction, other]
    examples = collections.defaultdict(set)
    tags = collections.defaultdict(lambda: [0, 0])
    for scope, idx in (("faction", 0), ("other", 1)):
        for path in xml_files(args.xml, scope):
            for asset, parent, tag, attrs in walk(path):
                if tag in IGNORED_TAGS:
                    continue
                tags[(parent, tag)][idx] += 1
                for a in attrs:
                    if a in IGNORED_ATTRS or a.startswith("xmlns"):
                        continue
                    key = (parent, tag, a)
                    count[key][idx] += 1
                    if len(examples[key]) < 3 and asset:
                        examples[key].add(asset)
    rows = []
    for (parent, tag, a), (nf, no) in count.items():
        rows.append((nf, no, parent, tag, a, tag in named, a in named, " ".join(sorted(examples[(parent, tag, a)]))))
    rows.sort(key=lambda r: (-r[0], -r[1], r[2], r[3], r[4]))
    with open(os.path.join(args.out, "fields.tsv"), "w", encoding="utf-8") as fp:
        fp.write("faction\tother\tparent\telement\tattribute\telement named\tattribute named\texamples\n")
        for r in rows:
            fp.write("\t".join(str(x) for x in r) + "\n")
    unread = [r for r in rows if not r[6]]
    with open(os.path.join(args.out, "unread.tsv"), "w", encoding="utf-8") as fp:
        fp.write("faction\tother\tparent\telement\tattribute\telement named\texamples\n")
        for r in unread:
            fp.write("\t".join(str(x) for x in (r[0], r[1], r[2], r[3], r[4], r[5], r[7])) + "\n")
    untags = sorted(((n[0], n[1], p, t) for (p, t), n in tags.items() if t not in named), reverse=True)
    with open(os.path.join(args.out, "unread_elements.tsv"), "w", encoding="utf-8") as fp:
        fp.write("faction\tother\tparent\telement\n")
        for r in untags:
            fp.write("\t".join(str(x) for x in r) + "\n")
    print("fields: %d element/attribute pairs (%d with faction data); not named by the code: %d (%d with faction data)"
          % (len(rows), sum(1 for r in rows if r[0]), len(unread), sum(1 for r in unread if r[0])))
    print("elements not named by the code: %d (%d with faction data)" % (len(untags), sum(1 for r in untags if r[0])))
    print("written: %s" % args.out)


# Attributes that set statuses (the object, or the one it acts on, gets them), the rest that name statuses are
# conditions on them. From the ObjectStatusBitFlags attributes of the SDK's schemas (Schemas/xsd): "attr" in any
# element, "attr@Element" in that element only.
SETTERS = {"StatusToSet", "ObjectStatusToSet", "ActiveObjectStatus", "ObjectStatusOfContained",
           "ObjectStatusWhileContaining", "AttachedObjectStatus", "ParentStatusAttached", "ObjectStatus@ToggleState",
           "ObjectStatus@MovementSpecialPower", "ObjectStatus@ShieldSphereUpdate", "StatusToClear",
           # (R11.1 (2)) the ones the first pass missed: the attach modules' mark on the parent, the wall builder's
           # segments, the assist responses (a Tesla trooper charging a Tesla coil), the abilities' and the
           # nuggets' statuses
           "ParentStatus@AttachUpdate", "ParentStatus@MoneyGainAttachUpdate", "ParentStatusToCopy",
           "SecondaryObjectStatus", "ObjectStatus@AttackAssistResponseBehavior",
           "ObjectStatus@SpecialPowerAssistResponseBehavior", "SetObjectStatusOnTrigger", "ClearObjectStatusOnExit",
           "Status1", "Status2", "ObjectStatusWhileActive", "SlaveStatus", "DeathObjectStatusBits",
           "TargetObjectStatusAdd", "PreventEnteringSetStatusOnParent", "ObjectStatusWhenNotEmpty",
           "ObjectStatus@ToggleStatusNugget", "ObjectStatus@DamageState", "VictimStatusToSet"}


def is_setter(tag, attr):
    return attr in SETTERS or ("%s@%s" % (attr, tag)) in SETTERS


def xsd_status_defaults(xsd):
    """(R11.1 (2)) type -> {attribute: default} of the schemas' ObjectStatus attributes with a default (with
    the ones the type inherits): a module that leaves such a setter out still sets its default (every EngineerContain
    sets NO_REFUND on what it captures, every WallBuilderBehavior WALL_SEGMENT on its segments)"""
    own, base = {}, {}
    ctype = re.compile(r'<xs:complexType\s+name="(\w+)"')
    ext = re.compile(r'<xs:extension\s+base="(\w+)"')
    attr = re.compile(r'<xs:attribute\s+name="(\w+)"\s+type="ObjectStatus(?:BitFlags|Type)"[^>]*?default="([^"]*)"')
    for root, subdirs, files in os.walk(xsd):
        for f in files:
            if not f.lower().endswith(".xsd"):
                continue
            cur = None
            for line in open(os.path.join(root, f), encoding="utf-8", errors="replace"):
                m = ctype.search(line)
                if m:
                    cur = m.group(1)
                    own.setdefault(cur, {})
                m = ext.search(line)
                if m and cur and cur not in base:
                    base[cur] = m.group(1)
                m = attr.search(line)
                if m and cur and m.group(2).split():
                    own[cur][m.group(1)] = m.group(2)
    def resolved(t, depth=0):
        out = dict(resolved(base[t], depth + 1)) if t in base and depth < 20 else {}
        out.update(own.get(t, {}))
        return out
    return {t: resolved(t) for t in own}


def source_index(src):
    """quoted identifier -> [(file, line)] in CustomSageEngine's code (as source_names): whether a field is read for an
    element is whether the code names the field near where it names the element"""
    index = collections.defaultdict(list)
    for r in (os.path.join(src, "Core"), os.path.join(src, "GeneralsMD")):
        for root, subdirs, files in os.walk(r):
            for f in files:
                low = f.lower()
                if not f.endswith((".cpp", ".h", ".inl", ".hpp")) or "layout" in low or low == "sageenums.h":
                    continue
                path = os.path.join(root, f)
                try:
                    lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
                except OSError:
                    continue
                for i, line in enumerate(lines):
                    qs = QUOTED.findall(line)
                    for q in qs:
                        index[q].append((path, i, len(qs)))
    return index


def read_for(index, tag, attr, before=80, after=10):
    """whether the code names attr within a few lines after (or just before) naming tag (not in a list of names: a
    line naming more than two)"""
    tags = collections.defaultdict(list)
    for path, line, n in index.get(tag, ()):
        if n <= 2:
            tags[path].append(line)
    for path, line, n in index.get(attr, ()):
        if any(line - before <= t <= line + after for t in tags.get(path, ())):
            return True
    return False


def read_names(path):
    out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.strip()
        if not line or line.startswith("bit"):
            continue
        out.append(line.split(",")[-1].strip())
    return out


def engine_statuses(src):
    """The names of the engine's own statuses (ObjectStatusTypes.cpp): a Red Alert 3 status of the same name is the
    engine's where the check falls back to it (DieModule's ra3StatusOn) -- not where it asks RA3WeaponStatuses alone"""
    path = os.path.join(src, "Core", "GameEngine", "Source", "Common", "System", "ObjectStatusTypes.cpp")
    text = open(path, encoding="utf-8", errors="replace").read()
    m = re.search(r's_bitNameList\[\]\s*=\s*\{(.*?)\};', text, re.S)
    return set(re.findall(r'"([A-Z0-9_]+)"', m.group(1))) if m else set()


def is_status_attr(attr):
    """an attribute that holds ObjectStatus names (not model conditions, death types, KindOf...)"""
    return "Status" in attr or attr in ("PreventConditions", "RequiredConditions")


def cmd_statuses(args):
    names = set(read_names(args.names))
    named = source_names(args.src)
    engine = engine_statuses(args.src)
    code_sets = collections.Counter()
    for r in (os.path.join(args.src, "Core"), os.path.join(args.src, "GeneralsMD")):
        for root, subdirs, files in os.walk(r):
            for f in files:
                if f.endswith(".cpp"):
                    text = open(os.path.join(root, f), encoding="utf-8", errors="replace").read()
                    # (R11.1 (2)) setByEngine too, and the statuses RA3WeaponStatuses works out from the engine's
                    # state (its DERIVED table)
                    for m in re.finditer(r'RA3WeaponStatuses::set(?:ByEngine)?\([^,]+,\s*"([A-Z0-9_]+)"', text):
                        code_sets[m.group(1)] += 1
                    for m in re.finditer(r'\{\s*"([A-Z0-9_]+)",\s*DERIVED_', text):
                        code_sets[m.group(1)] += 1
    index = source_index(args.src)
    defaults = xsd_status_defaults(args.xsd) if args.xsd else {}
    raw = collections.defaultdict(collections.Counter)     # status -> {(tag, attr, setter?, top level?, default?): n}
    for scope in ("faction", "other"):
        for path in xml_files(args.xml, scope):
            for asset, parent, tag, attrs in walk(path):
                top = parent == "AssetDeclaration"
                for a, v in attrs.items():
                    toks = v.split()
                    if not is_status_attr(a) or not toks or not all(t in names for t in toks):
                        continue
                    for t in toks:
                        raw[t][(tag, a, is_setter(tag, a), top, False)] += 1
                # (R11.1 (2)) a setter left out sets its default
                for a, v in defaults.get(tag + "ModuleData", defaults.get(tag, {})).items():
                    if a in attrs or not is_setter(tag, a):
                        continue
                    for t in v.split():
                        if t in names:
                            raw[t][(tag, a, True, top, True)] += 1
    # Whether a setter is read: a field only one kind of element sets (or a top-level asset's: the code reads those in
    # helpers away from the asset's name) is read when the code names it; one several kinds of module set
    # (ObjectStatusToSet: an attribute modifier's, an EngineerContain's) where the code names it near the module's name
    tags_of = collections.defaultdict(set)
    for u in raw.values():
        for (tag, a, setter, top, dflt) in u:
            if setter and not top:
                tags_of[a].add(tag)
    read_cache = {}
    def setter_read(tag, a, top):
        """1 read, 0 not, 2 named but not near the element (a shared reader: check by hand)"""
        if top or len(tags_of[a]) <= 1:
            return 1 if a in named else 0
        if (tag, a) not in read_cache:
            read_cache[(tag, a)] = 1 if read_for(index, tag, a) else (2 if a in named else 0)
        return read_cache[(tag, a)]
    uses = collections.defaultdict(collections.Counter)    # status -> {(element.attribute, setter?, read?): n}
    for t, u in raw.items():
        for (tag, a, setter, top, dflt), n in u.items():
            read = setter_read(tag, a, top) if setter else (1 if a in named else 0)
            uses[t][("%s.%s%s" % (tag, a, " (default)" if dflt else ""), setter, read)] += n
    os.makedirs(args.out, exist_ok=True)
    rows = []
    for st, u in uses.items():
        conds = sorted(((k[0], n) for k, n in u.items() if not k[1]), key=lambda x: -x[1])
        sets_data = sorted(((k[0], n, k[2]) for k, n in u.items() if k[1]), key=lambda x: -x[1])
        read_set = [s for s in sets_data if s[2] == 1]
        set_by = []
        if code_sets.get(st):
            set_by.append("code")
        if read_set:
            set_by.append("data (read)")
        unread_set = [s for s in sets_data if s[2] != 1]
        if st in engine:
            set_by.append("engine's own status of that name")
        check_set = [s for s in sets_data if s[2] == 2]
        verdict = "set" if set_by else ("set by data a shared reader may read: check by hand" if check_set else
                                        "set only by data CustomSageEngine does not read" if unread_set else
                                        "never set by data: the original engine sets it")
        if set_by == ["engine's own status of that name"]:
            verdict = "the engine's own (only where the check falls back to it)"
        rows.append((st, sum(n for _, n in conds), verdict, ", ".join(set_by),
                     "; ".join("%s %d" % c for c in conds[:6]),
                     "; ".join("%s %d%s" % (s[0], s[1], {1: "", 0: " (not read)", 2: " (named, not near it: check)"}[s[2]])
                               for s in sets_data[:6])))
    rows.sort(key=lambda r: (r[2] == "set", r[2].startswith("the engine"), -r[1]))
    with open(os.path.join(args.out, "statuses.tsv"), "w", encoding="utf-8") as fp:
        fp.write("status\tconditions\tverdict\tset by\tused as a condition in\tset in the data by\n")
        for r in rows:
            fp.write("\t".join(str(x) for x in r) + "\n")
    print("statuses used by the data: %d; set: %d; the engine's own: %d; set by data to check by hand: %d; set only "
          "by unread data: %d; set by the original engine alone: %d"
          % (len(rows), sum(1 for r in rows if r[2] == "set"), sum(1 for r in rows if r[2].startswith("the engine")),
             sum(1 for r in rows if r[2].startswith("set by data")), sum(1 for r in rows if r[2].startswith("set only")),
             sum(1 for r in rows if r[2].startswith("never"))))
    print("written: %s" % os.path.join(args.out, "statuses.tsv"))


# --------------------------------------------------------------------------------------------------------------------
# names

def gameobjects(xml, dirs):
    """id -> (DisplayName or None, inheritFrom or None, CommandSet or None, source dir) of every GameObject"""
    out = {}
    disp = re.compile(r'<DisplayName\b[^>]*>([^<]*)</DisplayName>')
    for d in dirs:
        for root, subdirs, files in os.walk(os.path.join(xml, d)):
            subdirs[:] = [s for s in subdirs if s not in SKIP_PARTS]
            for f in files:
                if not f.lower().endswith(".xml"):
                    continue
                text = open(os.path.join(root, f), encoding="utf-8", errors="replace").read()
                for m in re.finditer(r'<GameObject\b((?:[^<>"]|"[^"]*")*)>(.*?)</GameObject>', text, re.S):
                    a = dict(ATTR.findall(m.group(1)))
                    if "id" not in a:
                        continue
                    dn = a.get("DisplayName")
                    if dn is None:
                        dm = disp.search(m.group(2))
                        dn = dm.group(1).strip() if dm else None
                    out[a["id"]] = (dn, a.get("inheritFrom"), a.get("CommandSet"), d)
    return out


def resolve(objs, oid, field, depth=0):
    o = objs.get(oid)
    if not o or depth > 20:
        return None
    v = o[field]
    if v:
        return v
    return resolve(objs, o[1], field, depth + 1) if o[1] else None


def skudef_bigs(game, lang):
    """the archives of the newest <lang> .skudef, in the order the game mounts them (first wins)"""
    names = [f for f in os.listdir(game) if f.lower().startswith("ra3_%s_" % lang.lower()) and f.lower().endswith(".skudef")]
    def ver(f):
        m = re.search(r"_(\d+)\.(\d+)\.skudef$", f, re.I)
        return (int(m.group(1)), int(m.group(2))) if m else (0, 0)
    if not names:
        return []
    out, seen = [], set()
    def follow(f):
        if f.lower() in seen:
            return
        seen.add(f.lower())
        path = os.path.join(game, f)
        if not os.path.exists(path):
            return
        for line in open(path, encoding="latin1"):
            w = line.split()
            if len(w) >= 2 and w[0] == "add-big":
                out.append(os.path.join(game, w[1].replace("\\", "/")))
            elif len(w) >= 2 and w[0] == "add-config":
                follow(w[1])
    follow(max(names, key=ver))
    return out


def big_entry(path, wanted):
    import struct
    try:
        with open(path, "rb") as fp:
            head = fp.read(16)
            if head[:4] not in (b"BIG4", b"BIGF"):
                return None
            n = struct.unpack(">I", head[8:12])[0]
            first = struct.unpack(">I", head[12:16])[0]
            table = fp.read(first - 16)
            p = 0
            for _ in range(n):
                off, size = struct.unpack(">II", table[p:p + 8])
                e = table.index(b"\0", p + 8)
                name = table[p + 8:e].decode("latin1")
                p = e + 1
                if name.lower() == wanted:
                    fp.seek(off)
                    return fp.read(size)
    except (OSError, ValueError):
        return None
    return None


def read_csf(data):
    import struct
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sage"))
    import refpack
    if refpack.is_refpack(data):
        data = bytes(refpack.decompress(data))
    if data[:4] != b" FSC":
        return set()
    nl = struct.unpack("<I", data[8:12])[0]
    p, labels = 24, set()
    for _ in range(nl):
        if data[p:p + 4] != b" LBL":
            break
        cnt, ln = struct.unpack("<II", data[p + 4:p + 12])
        p += 12
        labels.add(data[p:p + ln].decode("latin1").upper())
        p += ln
        for _ in range(cnt):
            tag = data[p:p + 4]
            length = struct.unpack("<I", data[p + 4:p + 8])[0]
            p += 8 + 2 * length
            if tag == b"WRTS":
                extra = struct.unpack("<I", data[p:p + 4])[0]
                p += 4 + extra
    return labels


def cmd_names(args):
    labels, source = set(), None
    for big in skudef_bigs(args.game, args.lang):
        d = big_entry(big, "data\\gamestrings.csf")
        if d:
            labels, source = read_csf(d), big
            break
    print("strings: %d labels from %s" % (len(labels), source))
    objs = gameobjects(args.xml, FACTION_DIRS[:4] + ["Civilian"])
    rows = collections.Counter()
    out = []
    for oid, (dn, inh, cs, d) in sorted(objs.items()):
        dn = resolve(objs, oid, 0)
        if d == "Civilian" and not dn:
            continue
        ours = ("NAME:" + oid).upper()
        theirs = dn.upper() if dn else None
        if ours in labels:
            verdict = "ok"
        elif theirs and theirs in labels:
            verdict = "use DisplayName"
        else:
            verdict = "no text"
        rows[(d if d in ("Allied", "Soviet", "Japan") else d, verdict)] += 1
        out.append((d, oid, dn or "", ours in labels, bool(theirs and theirs in labels), verdict))
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "names.tsv"), "w", encoding="utf-8") as fp:
        fp.write("group\tobject\tDisplayName\tNAME:<object> has text\tDisplayName has text\tverdict\n")
        for r in out:
            fp.write("\t".join(str(x) for x in r) + "\n")
    for (g, v), n in sorted(rows.items()):
        print("  %-10s %-16s %d" % (g, v, n))
    print("written: %s" % os.path.join(args.out, "names.tsv"))


# --------------------------------------------------------------------------------------------------------------------
# commands

# The LogicCommand types the interface has a button for (keep in step with GeneralsMD/RA3Base/Data/Lua/hud:
# commandbar.lua builds, trains, researches; selection.lua's ability button, its orders and stances)
HUD_TYPES = {"UNIT_BUILD", "CONSTRUCTION_YARD_CONSTRUCT", "OBJECT_UPGRADE", "PLAYER_UPGRADE", "SPECIAL_POWER",
             "ATTACK_MOVE", "STOP", "SET_STANCE", "CANCEL_UNIT_BUILD", "CANCEL_UPGRADE", "EVACUATE"}
# (R11.3) the ones the original gives a right click, not a button: COLLECT (move to a place, picking up the crates on
# the way: the crates are not built yet, a move), GARRISON_BUILDING (the engineer's capture: a right click on the building)
RIGHT_CLICK_TYPES = {"COLLECT", "GARRISON_BUILDING"}


def cmd_commands(args):
    cmds, sets = {}, {}
    for f in ("LogicCommand.xml", "LogicCommandSet.xml"):
        text = open(os.path.join(args.xml, "GlobalData", f), encoding="utf-8", errors="replace").read()
        for m in re.finditer(r'<LogicCommand\b((?:[^<>"]|"[^"]*")*)>', text):
            a = dict(ATTR.findall(m.group(1)))
            if "id" in a:
                cmds[a["id"]] = a.get("Type", "?")
        for m in re.finditer(r'<LogicCommandSet\b((?:[^<>"]|"[^"]*")*)>(.*?)</LogicCommandSet>', text, re.S):
            a = dict(ATTR.findall(m.group(1)))
            if "id" in a:
                sets[a["id"]] = re.findall(r'<Cmd>\s*([^<\s]+)\s*</Cmd>', m.group(2))
    objs = gameobjects(args.xml, ["Allied", "Soviet", "Japan", "Neutral"])
    by_type = collections.defaultdict(list)
    for oid in sorted(objs):
        cs = resolve(objs, oid, 2)
        for c in sets.get(cs, []):
            by_type[cmds.get(c, "?")].append("%s:%s" % (oid, c))
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "commands.tsv"), "w", encoding="utf-8") as fp:
        fp.write("type\tinterface\tobjects\tuses\n")
        for ty, uses in sorted(by_type.items(), key=lambda kv: -len(kv[1])):
            where = "yes" if ty in HUD_TYPES else "right-click" if ty in RIGHT_CLICK_TYPES else "NO"
            fp.write("%s\t%s\t%d\t%s\n" % (ty, where, len(uses), " ".join(uses)))
            print("  %-30s %-11s %4d" % (ty, where, len(uses)))
    print("written: %s" % os.path.join(args.out, "commands.tsv"))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("fields")
    f.add_argument("--xml", required=True)
    f.add_argument("--src", required=True)
    f.add_argument("--out", default="build/ra3audit")
    f.set_defaults(func=cmd_fields)
    s = sub.add_parser("statuses")
    s.add_argument("--xml", required=True)
    s.add_argument("--src", required=True)
    s.add_argument("--names", required=True)
    s.add_argument("--xsd", default=None, help="the SDK's Schemas/xsd: the setters' defaults")
    s.add_argument("--out", default="build/ra3audit")
    s.set_defaults(func=cmd_statuses)
    n = sub.add_parser("names")
    n.add_argument("--xml", required=True)
    n.add_argument("--game", required=True)
    n.add_argument("--lang", default="english")
    n.add_argument("--out", default="build/ra3audit")
    n.set_defaults(func=cmd_names)
    c = sub.add_parser("commands")
    c.add_argument("--xml", required=True)
    c.add_argument("--out", default="build/ra3audit")
    c.set_defaults(func=cmd_commands)
    args = ap.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
