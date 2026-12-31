#!/bin/bash
# shots.sh <map> [<map> ...]: on the device, starts a windowed skirmish on each Red Alert 3 map in Red Alert 3
# mode (Windows, through ~/runwin.sh), holds the camera on the local player's start position
# (RA3_HOLD_CAMERA=1) and saves render frame SHOT_FRAME (default 360) as build/ra3shots/<map>.bmp; then
# puts them on contact sheets of 8 (build/ra3shots/sheet_<n>.jpg, needs Python with Pillow).
# The job runs in the background (about 30 s a map): the script waits for it at most SHOT_WAIT seconds
# (default 170); run it again with SHOT_SHEETS_ONLY=1 to make the sheets once build/ra3shots/log.txt says
# "done". The pictures come from EA's data: they stay in build/ and are not committed.
# Example: tools/ra3/shots.sh map_mp_2_feasel1 map_mp_4_feasel1
B=$HOME/mnt/GeneralsGameCode/build
OUT=$B/ra3shots
if [ -z "$SHOT_SHEETS_ONLY" ]; then
  JOB=$HOME/tools/ra3shots_job.sh
  QUOTED=$(for m in "$@"; do printf "'%s' " "$m"; done)
  cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
EXE="\$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="\$REPO/build/ra3shots"; mkdir -p "\$OUT"
export MILES_EMU_MUTE=1
for m in $QUOTED; do
  D="\$OUT/dump_\$m"; rm -rf "\$D"; mkdir -p "\$D"
  VK8_DUMP_DIR="\$(cygpath -w "\$D")" VK8_DUMP_FRAMES=${SHOT_FRAME:-360} RA3_HOLD_CAMERA=1 \\
    timeout -k 5 28 "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' -ra3game C:/personal/56134 \\
    -ra3lang english -quickstart -nologo -noshellmap -win -xres 1280 -yres 720 -ra3skirmish "\$m" > /dev/null 2> "\$OUT/\$m.err.txt"
  f=\$(ls "\$D"/*.bmp 2>/dev/null | head -1)
  if [ -n "\$f" ]; then mv "\$f" "\$OUT/\$m.bmp"; echo "\$m ok" >> "\$OUT/log.txt"; else echo "\$m NO SHOT" >> "\$OUT/log.txt"; fi
  rm -rf "\$D"
done
echo done >> "\$OUT/log.txt"
EOS
  rm -rf $OUT; mkdir -p $OUT
  $HOME/runwin.sh $JOB 5 > /dev/null
  for i in $(seq 1 ${SHOT_WAIT:-170}); do grep -q "^done" $OUT/log.txt 2>/dev/null && break; sleep 1; done
  if ! grep -q "^done" $OUT/log.txt 2>/dev/null; then echo "still running: $(wc -l < $OUT/log.txt 2>/dev/null || echo 0) of $# maps"; exit 0; fi
  # (the job is done: the watcher goes back to its usual command)
  [ -f $B/claude-cmd.sh.orig ] && cp $B/claude-cmd.sh.orig $B/claude-cmd.sh && echo rungame > $B/claude-mode.txt
fi
grep -v "^done" $OUT/log.txt
cd $OUT && python3 - <<'EOF'
import glob
from PIL import Image, ImageDraw
thumbs = []
for f in sorted(glob.glob("*.bmp")):
    im = Image.open(f).convert("RGB")
    w, h = im.size
    im = im.crop((0, 0, w, int(h * 0.8))).resize((640, int(640 * h * 0.8 / w)))   # (the control bar's place is empty)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 260, 20), fill=(0, 0, 0))
    d.text((4, 4), f[:-4], fill=(255, 255, 0))
    thumbs.append(im)
if thumbs:
    th = thumbs[0].size[1]
    for k in range(0, len(thumbs), 8):
        sheet = Image.new("RGB", (1280, th * 4))
        for i, t in enumerate(thumbs[k:k + 8]):
            sheet.paste(t, ((i % 2) * 640, (i // 2) * th))
        sheet.save("sheet_%d.jpg" % (k // 8 + 1), quality=85)
    print("%d pictures, %d sheets" % (len(thumbs), (len(thumbs) + 7) // 8))
EOF
