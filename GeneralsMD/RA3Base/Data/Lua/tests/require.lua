-- tests/require.lua -- CustomSageEngine (R7.1): require loads Data/Lua/<name>.lua once.

local test = require("test")

test.case("a module is loaded once", function()
  local a = require("tests.fixtures.counter")
  local b = require("tests.fixtures.counter")
  test.eq(a, b)
  test.eq(counter_loads, 1)
  test.eq(a.bump(), 1)
  test.eq(b.bump(), 2)
end)

test.case("a module that returns nothing gives true", function()
  test.eq(require("tests.fixtures.noreturn"), true)
  test.eq(noreturn_ran, 1)
  require("tests.fixtures.noreturn")
  test.eq(noreturn_ran, 1)
end)

test.case("a module's error gives its file and line, and it can be required again", function()
  test.fails(function() require("tests.fixtures.bad") end, "Data/Lua/tests/fixtures/bad.lua:3:")
  test.fails(function() require("tests.fixtures.bad") end, "Data/Lua/tests/fixtures/bad.lua:3:")
end)

test.case("a loop of modules is an error", function()
  test.fails(function() require("tests.fixtures.loop_a") end, "loop")
end)

test.case("a module gets its name", function()
  test.eq(require("tests.fixtures.named"), "tests.fixtures.named")
end)
