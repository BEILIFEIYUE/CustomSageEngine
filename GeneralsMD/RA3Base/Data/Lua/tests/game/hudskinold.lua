-- tests/game/hudskinold.lua -- CustomSageEngine (E262 12-14): tests/game/hudskin.lua with CSE_RA3_HUD_FRAME_SKIN_OLD=1 (the o runs; the
-- scenarios hudskin_soviet / hudskin_japan pick it by ifr4old): the sidebar's frame and the cover's new pictures left at their
-- first frame (the Allies'), as before.
HUDSKIN_OLD = true
return require("tests.game.hudskin")
