-- tests/game/v1lookold.lua -- CustomSageEngine (E243 12-13, V1): tests/game/v1look.lua with CSE_RA3_CREATE_FX_OLD=1 CSE_RA3_SKIRMISH_REMEMBER_OLD=1
-- (the o runs; tools/ra3/scenarios/v1_look.txt picks it by ifr4old): every createFx 1 (none played), the skirmish's setup not kept.
V1LOOK_OLD = true
return require("tests.game.v1look")
