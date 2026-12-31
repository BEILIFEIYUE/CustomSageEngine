# Map tools (CustomSageEngine)

- `mapfile.py` — reads and writes Generals / Zero Hour (and Red Alert 3) `.map` files (data chunk files,
  compressed with RefPack "EAR" or zlib "ZLn" in the .big archives; Red Alert 3's once more with RefPack).  Parses the objects (and so the
  waypoints); every other chunk is kept as raw bytes and written back unchanged.
- `add_start_positions.py` — makes a copy of a multiplayer map with more start positions
  (`Player_N_Start` waypoints, up to 16) for testing big games:

      python add_start_positions.py "Maps\Death Valley\Death Valley.map" out --big MapsZH.big --count 12

  The positions are placed automatically next to the existing ones (on flat ground inside the
  playable area, in symmetric pairs on symmetric maps), or given with `--pos X,Y`.  The map's
  localised name tag is removed so it shows up under its file name.  Copy `out/<name>` into
  `Documents\Command and Conquer Generals Zero Hour Data\Maps`.

  Red Alert 3 (R7.7): `--ra3 <the game's .SkuDef>` reads one of its maps by name from the archives
  the .SkuDef lists (newest version of each file first) and copies the map's own assets (`map.manifest`
  and the patches' `map.<n>.*`, `map.version`) and pictures (renamed) along:

      python add_start_positions.py map_mp_6_feasel1 out --count 12 --name map_mp_12_feasel1 --ra3 "<RA3>/RA3_english_1.12.SkuDef"

  New positions also keep off impassable ground (`BlendTileData`'s first bit plane) and off the sea
  (no lower than the lowest start position).  In Red Alert 3 mode the user maps are in the user data's
  `data\maps` folder: copy `out/map_mp_12_feasel1` into
  `Documents\Command and Conquer Generals Zero Hour Data\data\maps` (the front end's acceptance test,
  `Data/Lua/tests/shell/twelve.lua`, plays on it).

  The maps made from the game's maps are EA data: use them for testing, don't publish them.
