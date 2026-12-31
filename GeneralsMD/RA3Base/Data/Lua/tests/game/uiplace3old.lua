-- tests/game/uiplace3old.lua -- CustomSageEngine (E229 12-11, UI-3): tests/game/uiplace3.lua with CSE_RA3_GHOST_WATER_OLD=1
-- CSE_RA3_GRID_UNPACK_RANGE_OLD=1 CSE_RA3_STATE_DECAL_OLD=1 CSE_RA3_AIM_CURSOR_WATER_OLD=1 CSE_RA3_AIM_HIDE_POINTER_OLD=1
-- CSE_RA3_WALL_DRAG_OLD=1 (the o runs; tools/ra3/scenarios/ui_place3.txt picks it by ifr4old): the ghost never floats, the far grid
-- all refused, the cursor the button's, the wall piece put down alone.
UIPLACE3_OLD = true
return require("tests.game.uiplace3")
