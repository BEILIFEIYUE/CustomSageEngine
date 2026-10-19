# Map tools (OpenCNC)

- `mapfile.py` — reads and writes Generals / Zero Hour `.map` files (data chunk files, compressed
  with RefPack "EAR" or zlib "ZLn" in the .big archives).  Parses the objects (and so the
  waypoints); every other chunk is kept as raw bytes and written back unchanged.
- `add_start_positions.py` — makes a copy of a multiplayer map with more start positions
  (`Player_N_Start` waypoints, up to 16) for testing big games:

      python add_start_positions.py "Maps\Death Valley\Death Valley.map" out --big MapsZH.big --count 12

  The positions are placed automatically next to the existing ones (on flat ground inside the
  playable area, in symmetric pairs on symmetric maps), or given with `--pos X,Y`.  The map's
  localised name tag is removed so it shows up under its file name.  Copy `out/<name>` into
  `Documents\Command and Conquer Generals Zero Hour Data\Maps`.

  The maps made from the game's maps are EA data: use them for testing, don't publish them.
