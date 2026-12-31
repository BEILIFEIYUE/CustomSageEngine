-- tests/campaign/mapdata.lua -- two campaign missions one after the other in one session (CAMPAIGN_MISSION and the next):
-- the second must have its own map's units, not the first's. With CSE_RA3_MAP_DATA_LOG=1 the log has the values
-- ("[ra3mapdata] object ...") after each load: the second's are to be those of tests/campaign/one with that mission.
local launch = game.launch()
local mission = launch.testMission or 1
require("tests.campaign.load_all27")(mission, mission + 1, nil, launch.testFrames or 60)
