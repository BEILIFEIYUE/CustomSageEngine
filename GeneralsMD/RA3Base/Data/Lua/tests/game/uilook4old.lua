-- tests/game/uilook4old.lua -- CustomSageEngine (E231 12-12, UI-4): tests/game/uilook4.lua with CSE_RA3_OUTLINE_NEUTRAL_OLD=1 CSE_RA3_HOVER_ENEMY_OLD=1
-- CSE_RA3_SELECT_FLASH_OLD=1 CSE_RA3_HEALTHBAR_TEMPLATE_OLD=1 CSE_RA3_ORE_LEFT_STEP_OLD=1 (the o runs; tools/ra3/scenarios/ui_look4.txt
-- picks it by ifr4old): only one's own white, every health bar length 0 (the old widths), no flash, the ore left down by 250 at once.
UILOOK4_OLD = true
return require("tests.game.uilook4")
