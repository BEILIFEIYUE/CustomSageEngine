-- tests/game/placeptrold.lua -- OpenCNC (E262 12-14): tests/game/placeptr.lua with GGC_RA3_PLACE_HIDE_POINTER_OLD=1 (the o runs;
-- tools/ra3/scenarios/ui_placeptr.txt picks it by ifr4old): the mouse cursor drawn while a building is being placed, as before.
PLACEPTR_OLD = true
return require("tests.game.placeptr")
