// RAUScriptTables.inl -- what the script tables of Red Alert 3 Uprising 1.0 (ra3ep1_1.0.game: conditions 0x571760, actions
// 0x5619F0) have more than Red Alert 3 1.12's: 4 conditions and 32 actions. Everything else is the same, name, number and
// parameters. The original gives the names 598 .. 602 one name. Included by RA3ScriptData.cpp only.

const unsigned char P3_95_8[] = { 3, 95, 8 };
const unsigned char P11_2[] = { 11, 2 };
const unsigned char P11_6_0_61_9_58[] = { 11, 6, 0, 61, 9, 58 };
const unsigned char P11_31_7_7[] = { 11, 31, 7, 7 };
const unsigned char P11_95_8[] = { 11, 95, 8 };
const unsigned char P14_1_1_1[] = { 14, 1, 1, 1 };
const unsigned char P14_7_17_8[] = { 14, 7, 17, 8 };
const unsigned char P14_10_69[] = { 14, 10, 69 };
const unsigned char P14_14_8[] = { 14, 14, 8 };
const unsigned char P15_3_14[] = { 15, 3, 14 };
const unsigned char P54[] = { 54 };
const unsigned char P54_3[] = { 54, 3 };
const unsigned char P54_3_9[] = { 54, 3, 9 };
const unsigned char P69[] = { 69 };
const unsigned char P104_9[] = { 104, 9 };

const RA3ScriptTemplate s_rauConditions[] = {
	{ 156, "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_WITH_MODELCONDITION", 6, P11_6_0_61_9_58 },
	{ 157, "GAME_TYPE_IS_COMMANDERS_CHALLENGE", 0, Pnone },
	{ 158, "IS_OBJECT_OF_TYPE", 2, P14_61 },
	{ 159, "OBJECT_IS_DISGUISED_AS_TYPE", 2, P14_61 },
};

const RA3ScriptTemplate s_rauActions[] = {
	{ 573, "NAMED_USE_LOGIC_COMMAND_ABILITY_ON_NAMED_POSITION", 3, P14_34_14 },
	{ 574, "TELEPORT_STRUCTURE", 4, P14_7_17_8 },
	{ 575, "TOGGLE_RADAR_UI", 1, P69 },
	{ 576, "TOGGLE_LOCK_CURRENT_SELECTION", 1, P69 },
	{ 577, "SET_LAST_CREATED_UNIT_TO_REFERENCE", 1, P54 },
	{ 578, "MOVE_NAMED_UNIT_TO_UNIT", 3, P14_14_8 },
	{ 579, "SET_REFERENCE_TO_RANDOM_TEAM_MEMBER", 2, P54_3 },
	{ 580, "SET_REFERENCE_TO_FIRST_TEAM_MEMBER_IN_AREA", 3, P54_3_9 },
	{ 581, "SET_AREA_REFERENCE", 2, P104_9 },
	{ 582, "CREATE_UNNAMED_ON_TEAM_AT_NAMED_OBJECT_LOCATION", 3, P15_3_14 },
	{ 583, "TEAM_SET_DISABLED", 3, P3_95_8 },
	{ 584, "EVALUATE_SCRIPT", 1, P2 },
	{ 585, "SOUND_3D_ONLY_SET_VOLUME", 1, P1 },
	{ 586, "PLAYER_SET_DISABLED", 3, P11_95_8 },
	{ 587, "UNIT_EXECUTE_SEQUENTIAL_SCRIPT_COPY", 2, P14_2 },
	{ 588, "FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT", 2, P3_2 },
	{ 589, "MOVE_TEAM_TO_UNIT", 2, P3_14 },
	{ 590, "FOR_EACH_PLAYER_OBJECT_EXECUTE_SCRIPT", 2, P11_2 },
	{ 591, "FIRE_SPECIAL_POWER_ON_UNIT", 3, P11_31_14 },
	{ 592, "BORDER_SHROUD_SET_OPACITY", 1, P1 },
	{ 593, "PLAYER_FIRE_MULTI_TARGET_SPECIAL_POWER_AT_WAYPOINTS", 4, P11_31_7_7 },
	{ 594, "SET_TEXTURE_LOOKUP_TABLE", 1, P10 },
	{ 595, "SET_BLOOM_INTENSITY", 1, P1 },
	{ 596, "OVERRIDE_GLOBAL_TERRAIN_HEIGHT", 1, P1 },
	{ 597, "TOGGLE_SHADER_OVERRIDE", 3, P14_10_69 },
	{ 598, "AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE", 1, P8 },
	{ 599, "AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE", 1, P8 },
	{ 600, "AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE", 1, P8 },
	{ 601, "AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE", 1, P8 },
	{ 602, "AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE", 1, P8 },
	{ 603, "ORE_NODE_SET_MAX_GATHER_VALUE", 2, P14_0 },
	{ 604, "RESET_CAMERA_AT_OBJECT", 4, P14_1_1_1 },
};
