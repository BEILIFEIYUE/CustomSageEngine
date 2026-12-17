-- tests/game/hudclipskinold.lua -- OpenCNC (E264 12-15): tests/game/hudclipskin.lua with GGC_RA3_HUD_CLIP_SKIN_OLD=1 (the o runs;
-- the scenarios hudclipskin_soviet / hudclipskin_japan pick it by ifr4old): new clips start in the Allies' frames, as before.
HUDCLIPSKIN_OLD = true
return require("tests.game.hudclipskin")
