"""aptplay.py -- CustomSageEngine (R7.3): plays Red Alert 3's interface screens as the engine does (GameClient/RA3Apt.cpp) and
lists what it draws, to check the engine's drawing (RA3_APT_DUMP with RA3_APT_STEP) line by line.

    python apt.py layout <folder> <screen>[@<frame or label>][,<screen>...] <frames> <width> <height>

<folder> holds the screens as stream_test wrote them (APT=all APTOUT=<folder>). The screens are played <frames> frames
(the engine's dump at its n-th drawing has played n - 1), then drawn into a window of that size. The arithmetic is done
in 32-bit floats as the engine does it, so the numbers come out the same.
"""
import math
import os
import re
import struct

import apt as aptmod

MAX_NESTING = 32
BUTTON_UP = 1
PLACE_MOVE, PLACE_CHARACTER, PLACE_MATRIX, PLACE_COLOR, PLACE_RATIO, PLACE_NAME, PLACE_CLIPDEPTH = 1, 2, 4, 8, 16, 32, 64


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def compose(p, c):
    """p after c (matrices m00 m01 m10 m11 tx ty: x' = m00 x + m10 y + tx), as the engine rounds it"""
    return [f32(f32(p[0] * c[0]) + f32(p[2] * c[1])),
            f32(f32(p[1] * c[0]) + f32(p[3] * c[1])),
            f32(f32(p[0] * c[2]) + f32(p[2] * c[3])),
            f32(f32(p[1] * c[2]) + f32(p[3] * c[3])),
            f32(f32(f32(p[0] * c[4]) + f32(p[2] * c[5])) + p[4]),
            f32(f32(f32(p[1] * c[4]) + f32(p[3] * c[5])) + p[5])]


def transform(m, x, y):
    return (f32(f32(f32(m[0] * x) + f32(m[2] * y)) + m[4]),
            f32(f32(f32(m[1] * x) + f32(m[3] * y)) + m[5]))


def scale_of(m):
    return f32(math.sqrt(abs(f32(f32(m[0] * m[3]) - f32(m[1] * m[2])))))


def multiply(a, b):
    out = 0
    for shift in range(0, 32, 8):
        x, y = (a >> shift) & 255, (b >> shift) & 255
        out |= ((x * y + 127) // 255) << shift
    return out


IDENTITY = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]


class Screen:
    def __init__(self, folder, file):
        base = os.path.join(folder, file)
        self.file = file
        self.apt = aptmod.AptFile(open(base + '.apt', 'rb').read(), open(base + '.const', 'rb').read())
        self.chars = {0: self.apt.movie}
        self.chars.update(self.apt.chars)
        self.count = self.apt.movie['count']
        self.geometry = {}
        current = None
        for line in open(base + '.ru', 'rb').read().decode('latin-1').split('\n'):
            if line.startswith('== '):
                current = int(line[3:])
                self.geometry[current] = ''
            elif current is not None:
                self.geometry[current] += line + '\n'
        self.geometry = {k: aptmod.geometry_parts(v) for k, v in self.geometry.items()}
        self.atlas_of = {}
        for line in open(base + '.dat', 'rb').read().decode('latin-1').replace('\r', '').split('\n'):
            m = re.match(r'(\d+)->(\d+)', line)
            if m:
                self.atlas_of[int(m.group(1))] = int(m.group(2))
            m = re.match(r'(\d+)=\S+ \S+ \S+ \S+', line)
            if m:
                self.atlas_of[int(m.group(1))] = int(m.group(1))
        self.atlases = {}
        self.name = file
        for line in open(base + '.dump.txt', 'rb').read().decode('latin-1').split('\n'):
            m = re.match(r'atlas (\d+) (\S+) ', line)
            if m:
                self.atlases[int(m.group(1))] = m.group(2)
            if line.startswith('name '):
                self.name = line[5:]

    def kind(self, c):
        ch = self.chars.get(c)
        if c == 0:
            return 'sprite'
        return ch['kind'] if ch else None

    def exported(self, name):
        for e in self.apt.movie['exports']:
            if (e['name'] or '').lower() == name.lower():
                return e['character']
        return -1

    def import_of(self, c):
        for i in self.apt.movie['imports']:
            if i['character'] == c:
                return i
        return None


class Library:
    def __init__(self, folder):
        self.folder = folder
        self.screens = {}

    def screen(self, file):
        key = file.lower()
        if key not in self.screens:
            try:
                self.screens[key] = Screen(self.folder, key)
            except (OSError, ValueError):
                self.screens[key] = None
        return self.screens[key]

    def resolve(self, screen, c):
        """(screen, character) where a placement's character really is; None if it is not anywhere"""
        if screen is None or c < 0 or c >= screen.count:
            return None
        if screen.kind(c) != 'empty':
            return (screen, c)
        s = screen
        for _ in range(8):
            imp = s.import_of(c)
            if imp is None:
                return None
            other = self.screen(re.split(r'[/\\]', imp['movie'] or '')[-1])
            if other is None:
                return None
            e = other.exported(imp['name'] or '')
            if e <= 0 or e >= other.count:
                return None
            s, c = other, e
            if other.kind(c) != 'empty':
                return (s, c)
        return None


class Obj:
    def __init__(self):
        self.screen = None
        self.character = 0
        self.matrix = list(IDENTITY)
        self.color = 0xffffffff
        self.ratio = 0.0
        self.name = ''
        self.clipdepth = -1
        self.placed_at = -1     # the frame whose placement made it (a jump keeps it only for that same placement)
        self.clip = None
        self.record_clips = []
        self.states = BUTTON_UP
        self.visible = True


class Player:
    def __init__(self, library):
        self.lib = library
        self.creating = 0
        self.out = []
        self.path = ''
        self.hidden = set()

    def new_clip(self, screen, c):
        if self.creating >= MAX_NESTING or screen is None or c >= screen.count:
            return None
        self.creating += 1
        clip = Clip(self, screen, c)
        self.creating -= 1
        return clip

    def texture(self, screen, image):
        r = self.lib.resolve(screen, image)
        if r is None:
            return None
        s, i = r
        a = s.atlas_of.get(i)
        return None if a is None else s.atlases.get(a)

    # --- drawing (the engine's dump lines)
    def draw_clip(self, clip, m, color):
        masks = []
        for depth in sorted(clip.objects):
            o = clip.objects[depth]
            while masks and depth > masks[-1]:
                masks.pop()
            if not o.visible or o.name.lower() in self.hidden:
                continue
            mo = compose(m, o.matrix)
            if o.clipdepth > 0:
                tris = []
                self.collect(o.screen, o.character, o.clip, mo, tris, 0)
                self.out.append('mask %s:%d depth %d..%d triangles %d' % (o.screen.name if o.screen else '?', o.character,
                                                                       depth, o.clipdepth, len(tris) // 3))
                masks.append(o.clipdepth)
                continue
            keep = self.path
            self.path += '/%s#%d' % (o.name, depth)
            self.draw_character(o.screen, o.character, o.clip, o, mo, multiply(color, o.color))
            self.path = keep

    def draw_character(self, screen, c, clip, obj, m, color):
        if screen is None or c >= screen.count:
            return
        kind = screen.kind(c)
        ch = screen.chars.get(c)
        if kind == 'shape':
            self.draw_shape(screen, ch, m, color, None)
        elif kind == 'sprite':
            if clip is not None:
                self.draw_clip(clip, m, color)
        elif kind == 'button':
            states = obj.states if obj else BUTTON_UP
            for k, rec in enumerate(ch['records']):
                if not rec['flags'] & states:
                    continue
                r = self.lib.resolve(screen, rec['character'])
                if r is None:
                    continue
                mul = 0
                for q in range(4):
                    f = min(max(rec['mul'][q], 0.0), 1.0)
                    v = int(f32(f32(f * 255.0) + 0.5))
                    mul |= v << (24 if q == 3 else 16 - 8 * q)
                rc = obj.record_clips[k] if obj and k < len(obj.record_clips) else None
                self.draw_character(r[0], r[1], rc, None, compose(m, rec['matrix']), multiply(color, mul))
        elif kind == 'edittext':
            text = ch['text'] or ''
            amp = text.rfind('&')
            if amp >= 0 and text[amp:].lower() in ('&outline', '&dropshadow'):
                text = text[:amp]       # (drawn outlined)
            if not text:
                return
            b = ch['bounds']
            pts = [transform(m, b[0], b[1]), transform(m, b[2], b[1]), transform(m, b[0], b[3]), transform(m, b[2], b[3])]
            x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts)
            y0, y1 = min(p[1] for p in pts), max(p[1] for p in pts)
            font = 'Arial'
            r = self.lib.resolve(screen, ch['font'])
            if r and r[0].kind(r[1]) == 'font' and r[0].chars[r[1]]['name']:
                font = r[0].chars[r[1]]['name']
            height = f32(ch['height'] * scale_of(m))
            self.out.append('text %s %s:%d "%s" font "%s" %s color %08x box %s,%s,%s,%s align %d' % (
                self.path, screen.name, c, text, font, aptmod.fmt(height), multiply(ch['color'], color), aptmod.fmt(x0),
                aptmod.fmt(y0), aptmod.fmt(x1), aptmod.fmt(y1), ch['align']))

    def draw_shape(self, screen, shape, m, color, mask_out):
        parts = screen.geometry.get(shape['geometry'])
        if parts is None:
            return
        for kind, pcolor, image, tmatrix, width, tris, lines, wrap in parts:
            points = lines if kind == 'line' else tris
            if not points:
                continue
            if mask_out is not None and kind == 'line':
                continue
            texture = None
            if kind == 'texture' and mask_out is None:
                texture = self.texture(screen, image)
                if texture is None:
                    continue
            c = multiply(pcolor, color)
            v = [transform(m, x, y) for x, y in points]
            if mask_out is not None:
                mask_out.extend(v)
                continue
            x0, y0 = min(p[0] for p in v), min(p[1] for p in v)
            x1, y1 = max(p[0] for p in v), max(p[1] for p in v)
            self.out.append('%s %s %s:%d n=%d box %s,%s,%s,%s color %08x%s' % (
                'line' if kind == 'line' else 'texture' if texture else 'solid', self.path, screen.name,
                shape['geometry'], len(points) // (2 if kind == 'line' else 3), aptmod.fmt(x0), aptmod.fmt(y0),
                aptmod.fmt(x1), aptmod.fmt(y1), c, (' ' + texture) if texture else ''))

    def collect(self, screen, c, clip, m, out, depth):
        if screen is None or c >= screen.count or depth > MAX_NESTING:
            return
        kind = screen.kind(c)
        if kind == 'shape':
            self.draw_shape(screen, screen.chars[c], m, 0xffffffff, out)
        elif kind == 'sprite':
            if clip is not None:
                for d in sorted(clip.objects):
                    o = clip.objects[d]
                    if o.visible:
                        self.collect(o.screen, o.character, o.clip, compose(m, o.matrix), out, depth + 1)
        elif kind == 'button':
            for rec in screen.chars[c]['records']:
                r = self.lib.resolve(screen, rec['character'])
                if rec['flags'] & BUTTON_UP and r:
                    self.collect(r[0], r[1], None, compose(m, rec['matrix']), out, depth + 1)


class Clip:
    def __init__(self, player, screen, c):
        self.player = player
        self.screen = screen
        self.sprite = screen.chars[c]
        self.objects = {}
        self.frame = 0
        self.playing = True
        self.apply(0, self.objects, None)
        self.run_controls(0)

    def count(self):
        return len(self.sprite.get('frames', []))

    def label_frame(self, label):
        for items in self.sprite.get('frames', []):
            for it in items:
                if it['kind'] == 'label' and (it['label'] or '').lower() == label.lower():
                    return it['frame']
        return -1

    def apply(self, frame, lst, reuse):
        frames = self.sprite.get('frames', [])
        if frame >= len(frames):
            return
        for it in frames[frame]:
            if it['kind'] == 'remove':
                lst.pop(it['depth'], None)
                continue
            if it['kind'] != 'place':
                continue
            flags = it['flags']
            there = lst.get(it['depth'])
            if not flags & PLACE_CHARACTER:
                if there is None:
                    continue
                if flags & PLACE_MATRIX:
                    there.matrix = list(it['matrix'])
                if flags & PLACE_COLOR:
                    there.color = it['color']
                if flags & PLACE_RATIO:
                    there.ratio = it['ratio']
                if flags & PLACE_NAME:
                    there.name = it['name'] or ''
                if flags & PLACE_CLIPDEPTH:
                    there.clipdepth = it['clipdepth']
                continue
            o = Obj()
            o.placed_at = frame
            replaces = (flags & PLACE_MOVE) and there is not None
            if replaces:
                o.matrix, o.color, o.ratio, o.name, o.clipdepth = list(there.matrix), there.color, there.ratio, there.name, there.clipdepth
                o.placed_at = there.placed_at   # (the same instance, another character)
            if flags & PLACE_MATRIX:
                o.matrix = list(it['matrix'])
            if flags & PLACE_COLOR:
                o.color = it['color']
            if flags & PLACE_RATIO:
                o.ratio = it['ratio']
            if flags & PLACE_NAME:
                o.name = it['name'] or ''
            if flags & PLACE_CLIPDEPTH:
                o.clipdepth = it['clipdepth']
            r = self.player.lib.resolve(self.screen, it['character']) if it['character'] >= 0 else None
            if r is None:
                lst.pop(it['depth'], None)
                continue
            o.screen, o.character = r
            keep = None
            if reuse is not None and it['depth'] in reuse and reuse[it['depth']].screen is o.screen \
                    and reuse[it['depth']].character == o.character \
                    and reuse[it['depth']].placed_at in (-1, o.placed_at):
                keep = reuse[it['depth']]   # (R7.6: placed again after the depth was emptied: a new instance, as in Flash)
            elif replaces and there.screen is o.screen and there.character == o.character:
                keep = there
            if keep is not None:
                o.clip, o.record_clips, o.states, o.visible = keep.clip, keep.record_clips, keep.states, keep.visible
                keep.clip, keep.record_clips = None, []
            elif it.get('hidden'):
                o.visible = False   # (R7.6: its load event hides it)
            kind = o.screen.kind(o.character)
            if kind == 'sprite' and o.clip is None:
                o.clip = self.player.new_clip(o.screen, o.character)
            if kind == 'button' and not o.record_clips:
                recs = o.screen.chars[o.character]['records']
                o.record_clips = [None] * len(recs)
                for k, rec in enumerate(recs):
                    rr = self.player.lib.resolve(o.screen, rec['character'])
                    if rr and rr[0].kind(rr[1]) == 'sprite':
                        o.record_clips[k] = self.player.new_clip(rr[0], rr[1])
            lst[it['depth']] = o

    def jump(self, frame):
        if frame == self.frame + 1:
            self.apply(frame, self.objects, None)
            self.frame = frame
            return
        before = self.objects
        self.objects = {}
        for f in range(0, min(frame + 1, self.count())):
            self.apply(f, self.objects, before)
        self.frame = frame

    def run_controls(self, frame):
        queue = [frame]
        q = 0
        while q < len(queue) and q < 16:
            frames = self.sprite.get('frames', [])
            if queue[q] < len(frames):
                for it in frames[queue[q]]:
                    if it['kind'] != 'action':
                        continue
                    for c in it['controls']:
                        if c[0] == 'stop':
                            self.playing = False
                        elif c[0] == 'play':
                            self.playing = True
                        elif c[0] == 'visible':
                            for o in self.objects.values():
                                if (o.name or '').lower() == c[1].lower():
                                    o.visible = c[2]
                                    break
                        else:
                            target = c[1] if isinstance(c[1], int) else self.label_frame(c[1])
                            self.playing = False
                            if 0 <= target < self.count() and target != self.frame:
                                self.jump(target)
                                queue.append(target)
            q += 1

    def goto(self, frame, play=False):
        if frame >= self.count():
            return False
        self.playing = play
        if frame != self.frame:
            self.jump(frame)
            self.run_controls(frame)
        return True

    def advance(self):
        if self.playing and self.count() > 1:
            nxt = self.frame + 1 if self.frame + 1 < self.count() else 0
            self.jump(nxt)
            self.run_controls(nxt)
        for d in sorted(self.objects):
            o = self.objects[d]
            if o.clip is not None:
                o.clip.advance()
            for rc in o.record_clips:
                if rc is not None:
                    rc.advance()


def layout(folder, screens, frames, width, height, hidden=()):
    """the engine's dump lines (without "[ra3apt] ") after playing the screens `frames` frames (hidden: the instance
    names RA3_APT_HIDE gave)"""
    lib = Library(folder)
    player = Player(lib)
    player.hidden = set(h.lower() for h in hidden)
    shown = []
    for one in screens.split(','):
        file, _, where = one.partition('@')
        s = lib.screen(file)
        if s is None:
            raise ValueError('no screen ' + file)
        root = Clip(player, s, 0)
        if where:
            if where.isdigit():
                root.goto(int(where))
            else:
                f = root.label_frame(where)
                if f >= 0:
                    root.goto(f)
        shown.append((s, root))
    for _ in range(frames):
        for s, root in shown:
            root.advance()
    for s, root in shown:
        sw = f32(float(s.apt.movie['width'] or 1024))
        sh = f32(float(s.apt.movie['height'] or 768))
        a, b = f32(width / sw), f32(height / sh)
        scale = a if a < b else b
        m = [scale, 0.0, 0.0, scale, f32(f32(width - f32(sw * scale)) * 0.5), f32(f32(height - f32(sh * scale)) * 0.5)]
        player.out.append('screen %s frame %d (%s) scale %s' % (s.name, root.frame, 'playing' if root.playing else 'stopped',
                                                              aptmod.fmt(scale)))
        player.draw_clip(root, m, 0xffffffff)
    return player.out
