-- tests/game/uihelp2old.lua -- CustomSageEngine (E225 12-11, UI-1): tests/game/uihelp2.lua with CSE_RA3_APT_HOVER_DISABLED_OLD=1 (the o runs;
-- tools/ra3/scenarios/ui_help2.txt picks it by ifr4old): a disabled thing gets no mouse, as before (its box handed over by the test).
UIHELP2_OLD = true
return require("tests.game.uihelp2")
