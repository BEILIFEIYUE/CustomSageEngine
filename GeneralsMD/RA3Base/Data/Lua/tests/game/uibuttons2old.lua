-- tests/game/uibuttons2old.lua -- CustomSageEngine (E227 12-11, UI-2): tests/game/uibuttons2.lua with CSE_RA3_APT_CLICK_DISABLED_OLD=1
-- CSE_RA3_UPGRADE_BUTTON_BUSY_OLD=1 (the o runs; tools/ra3/scenarios/ui_buttons2.txt picks it by ifr4old): the building's button as
-- before (enabled; clickDisabled read false), the yard's upgrade not grey for its busy queue.
UIBUTTONS2_OLD = true
return require("tests.game.uibuttons2")
