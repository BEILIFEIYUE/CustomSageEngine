-- tests/sandbox.lua -- CustomSageEngine (R7.1): what the user interface's scripts cannot do: files, programs, the
-- environment, bytecode.

local test = require("test")

test.case("no io, debug or package", function()
  test.eq(io, nil, "io")
  test.eq(debug, nil, "debug")
  test.eq(package, nil, "package")
  test.eq(dofile, nil, "dofile")
  test.eq(loadfile, nil, "loadfile")
end)

test.case("os has the clock only", function()
  for _, name in ipairs({ "clock", "time", "date", "difftime" }) do
    test.eq(type(os[name]), "function", "os." .. name)
  end
  for _, name in ipairs({ "execute", "exit", "getenv", "remove", "rename", "tmpname", "setlocale" }) do
    test.eq(os[name], nil, "os." .. name)
  end
end)

test.case("load takes text, not bytecode", function()
  local f = load("return 1 + 2")
  test.eq(f(), 3)
  local bytes = string.dump(function() return 4 end)
  local g, err = load(bytes)
  test.eq(g, nil)
  test.ok(string.find(err, "binary", 1, true), err)
  local h, err2 = load(bytes, "=b", "b")
  test.eq(h, nil, "mode b is not allowed either")
  test.ok(err2)
end)

test.case("load's chunk name and environment", function()
  local env = { x = 5 }
  test.eq(load("return x", "=env", "t", env)(), 5)
  probe_global = 7
  test.eq(load("return probe_global")(), 7)
  probe_global = nil
  local f, err = load("return = 1", "=named")
  test.eq(f, nil)
  test.ok(string.find(err, "named:1:", 1, true), err)
  local chunks = { "return ", "8" }
  local i = 0
  test.eq(load(function() i = i + 1 return chunks[i] end)(), 8)
end)

test.case("require stays in Data/Lua", function()
  test.fails(function() require("../secret") end, "bad module name")
  test.fails(function() require("tests..fixtures") end, "bad module name")
  test.fails(function() require("tests/fixtures/counter") end, "bad module name")
  test.fails(function() require("C:.x") end, "bad module name")
  test.fails(function() require("tests.fixtures.missing") end, "no script Data/Lua/tests/fixtures/missing.lua")
end)
