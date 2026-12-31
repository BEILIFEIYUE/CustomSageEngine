-- tests/game/protocol_store.lua -- CustomSageEngine (12-27): secret protocols bought as the player buys them, for whichever side he is (tools/ra3/scenarios/
-- store_allies, store_soviet, store_japan, rau_store_soviet, windowed; the scenario gives him the points). With the interface's mouse: the
-- experience panel's button opens the store; one of its first row is clicked and is marked; one of the second that needs it can then be
-- clicked too; the confirm button closes the store and both are his, their cost taken from his points.

local ui = require("ui")
local experience = require("hud.experience")
local techstore = require("hud.techstore")

local memo = {}

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return false
  end
  ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
  ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
  return true
end

local function protocols()
  local all = {}
  for _, pr in ipairs(game.protocols()) do
    all[pr.name] = pr
  end
  return all
end

-- one of the first row that can be bought and one of the second that needs it
local function pair()
  local all, first, second = protocols(), {}, {}
  for name, pr in pairs(all) do
    if techstore.button(name) and techstore.state(name) == "available" then
      first[name] = true
    end
  end
  for name, pr in pairs(all) do
    if techstore.button(name) and techstore.state(name) == "locked" then
      for _, need in ipairs(pr.needs) do
        if first[need] then
          second[#second + 1] = { need, name }
        end
      end
    end
  end
  table.sort(second, function(a, b) return a[2] < b[2] end)
  return second[1]
end

local function chosen(name)
  for _, n in ipairs(techstore.staged()) do
    if n == name then
      return true
    end
  end
  return false
end

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil and experience.storeButton() ~= nil
    end, 60 },
  { "the panel's button opens the store", function()
      if not techstore.isOpen() then
        click(experience.storeButton())
      end
      memo.log = "open " .. tostring(techstore.isOpen())
      return techstore.isOpen()
    end, 60 },
  { "one of the first row is clicked: it is chosen", function()
      if not memo.pair then
        memo.pair = pair()
        memo.points = game.player().protocolPoints
      end
      -- (the store is still opening, by the clock: a click that met nothing is given again, as a player would)
      memo.tries = (memo.tries or 0) + 1
      if memo.pair and #techstore.staged() == 0 and memo.tries % 5 == 0 then
        click(techstore.button(memo.pair[1]))
      end
      memo.log = (memo.pair and memo.pair[1] or "none that another needs") .. ", chosen " .. #techstore.staged() .. ", points " .. tostring(memo.points)
      return memo.pair ~= nil and chosen(memo.pair[1])
    end, 120 },
  { "one of the second row that needs it can be bought now, and is clicked: both are chosen", function()
      local name = memo.pair and memo.pair[2]
      if not name then
        return false
      end
      if not memo.clicked then
        local state, can = techstore.state(name)
        memo.log = name .. " " .. tostring(state) .. " " .. tostring(can)
        if state ~= "available" or not can then
          return false
        end
        memo.clicked = click(techstore.button(name))
      end
      return #techstore.staged() == 2 and chosen(memo.pair[1]) and chosen(name)
    end, 30 },
  { "nothing is bought yet; the confirm button closes the store", function()
      if techstore.isOpen() and not memo.confirmed then
        local all = protocols()
        for _, name in ipairs(memo.pair or {}) do
          if all[name].bought then
            memo.log = name .. " is bought already"
            return false
          end
        end
        memo.confirmed = click(techstore.confirmButton())
      end
      return memo.confirmed and not techstore.isOpen()
    end, 30 },
  { "both are the player's, and paid for", function()
      local all, cost, his = protocols(), 0, 0
      for _, name in ipairs(memo.pair or {}) do
        cost = cost + all[name].cost
        his = his + (all[name].bought and 1 or 0)
      end
      memo.log = string.format("%d of 2, points %s, before %s", his, tostring(game.player().protocolPoints), tostring(memo.points))
      if his == 2 and game.player().protocolPoints == memo.points - cost then
        scenario.log("bought " .. memo.pair[1] .. " and " .. memo.pair[2] .. " for " .. cost .. " of " .. memo.points)
        return true
      end
      return false
    end, 60 },
}

local current, since = 1, 0
local EVERY = 3

local function tick()
  local step = steps[current]
  if not step then
    return
  end
  since = since + EVERY
  local ok, done = pcall(step[2])
  if not ok or done or since > step[3] then
    scenario.expect(ok and done == true, step[1] .. (ok and done and "" or ": " .. tostring(ok and memo.log or done)))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 30, 480, EVERY do
  frames[t] = tick
end
return frames
