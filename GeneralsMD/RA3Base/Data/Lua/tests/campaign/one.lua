-- tests/campaign/one.lua -- one campaign mission for a minute of the game: the environment's CAMPAIGN_MISSION=1..27
-- (Soviet 1..9, Allies 1..9, Japan 1..9) and CAMPAIGN_FRAMES, so that several can run at once.
local launch = game.launch()
local mission = launch.testMission or 1
require("tests.campaign.load_all27")(mission, mission, nil, launch.testFrames or 900)
