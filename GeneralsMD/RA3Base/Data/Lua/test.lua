-- test.lua -- CustomSageEngine (R7.1): the small framework of the Lua self-tests.
--
-- A test script (Data/Lua/tests/<name>.lua) registers its cases:
--
--   local test = require("test")
--   test.case("adds", function()
--     test.eq(1 + 1, 2)
--   end)
--
-- -ra3luatest runs each test script in a Lua state of its own, then test.run(), which runs the cases and logs each
-- failure with the file and line of the check that failed.

local test = {}
local cases = {}

-- a case: name, and the function that checks
function test.case(name, fn)
  cases[#cases + 1] = { name = name, fn = fn }
end

-- (the error is reported at the case's line: level 3 is the caller of the check)
local function fail(message)
  error(message, 3)
end

-- value is true (not nil or false)
function test.ok(value, message)
  if not value then
    fail(message or "expected a true value")
  end
  return value
end

-- actual == expected
function test.eq(actual, expected, message)
  if actual ~= expected then
    fail(string.format("%sexpected %s, got %s", message and (message .. ": ") or "", tostring(expected), tostring(actual)))
  end
end

-- |actual - expected| <= tolerance
function test.near(actual, expected, tolerance, message)
  if type(actual) ~= "number" or math.abs(actual - expected) > tolerance then
    fail(string.format("%sexpected %s (within %s), got %s", message and (message .. ": ") or "", tostring(expected),
      tostring(tolerance), tostring(actual)))
  end
end

-- fn() raises an error whose message contains text (when given); gives the message
function test.fails(fn, text, message)
  local ok, err = pcall(fn)
  if ok then
    fail(message or "expected an error")
  end
  err = tostring(err)
  if text and not string.find(err, text, 1, true) then
    fail(string.format("the error %q does not contain %q", err, text))
  end
  return err
end

-- runs the cases; gives how many passed and failed
function test.run()
  local passed, failed = 0, 0
  for _, c in ipairs(cases) do
    local ok, err = pcall(c.fn)
    if ok then
      passed = passed + 1
    else
      failed = failed + 1
      print("FAIL " .. c.name .. ": " .. tostring(err))
    end
  end
  return passed, failed
end

return test
