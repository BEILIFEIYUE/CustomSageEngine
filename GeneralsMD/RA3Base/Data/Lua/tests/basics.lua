-- tests/basics.lua -- CustomSageEngine (R7.1): the language and the libraries the user interface's scripts have.

local test = require("test")

test.case("Lua 5.4", function()
  test.eq(_VERSION, "Lua 5.4")
  test.eq(math.type(1), "integer")
  test.eq(math.type(1.0), "float")
  test.eq(7 // 2, 3)
  test.eq(1 << 4, 16)
  test.eq(3 / 2, 1.5)
end)

test.case("tables", function()
  local t = { 3, 1, 2 }
  table.sort(t)
  test.eq(table.concat(t, ","), "1,2,3")
  t[#t + 1] = 4
  test.eq(#t, 4)
  test.eq(table.unpack({ 5, 6 }), 5)
  local u = {}
  u[1] = "a"
  test.eq(u[1.0], "a")
end)

test.case("strings", function()
  test.eq(string.format("%d/%d %.1f %s", 3, 4, 2.25, "x"), "3/4 2.2 x")
  test.eq(("abc"):upper(), "ABC")
  test.eq(("a,b,,c"):gsub(",", ";"), "a;b;;c")
  local parts = {}
  for part in ("Allies,Soviet,Japan"):gmatch("[^,]+") do
    parts[#parts + 1] = part
  end
  test.eq(#parts, 3)
  test.eq(parts[3], "Japan")
end)

test.case("UTF-8 text", function()
  local s = "红警3"
  test.eq(utf8.len(s), 3)
  test.eq(#s, 7)
  test.eq(utf8.char(0x7EA2), "红")
  local codes = {}
  for _, c in utf8.codes(s) do
    codes[#codes + 1] = c
  end
  test.eq(codes[3], 0x33)
end)

test.case("math", function()
  test.eq(math.max(3, 9, 4), 9)
  test.eq(math.floor(2.7), 2)
  test.near(math.sin(math.pi / 2), 1, 1e-12)
  test.eq(math.tointeger(4.0), 4)
end)

test.case("coroutines", function()
  local co = coroutine.wrap(function(a)
    local b = coroutine.yield(a + 1)
    return b * 2
  end)
  test.eq(co(1), 2)
  test.eq(co(5), 10)
end)

test.case("metatables", function()
  local Vec = {}
  Vec.__index = Vec
  Vec.__add = function(a, b) return setmetatable({ x = a.x + b.x }, Vec) end
  function Vec:double() return self.x * 2 end
  local v = setmetatable({ x = 2 }, Vec) + setmetatable({ x = 3 }, Vec)
  test.eq(v.x, 5)
  test.eq(v:double(), 10)
end)

test.case("errors carry the file and line", function()
  local err = test.fails(function()
    local x = nil
    return x.y
  end)
  test.ok(string.find(err, "Data/Lua/tests/basics.lua:", 1, true), err)
  local ok, value = pcall(error, { code = 7 })
  test.eq(ok, false)
  test.eq(value.code, 7)
end)

test.case("the clock", function()
  test.eq(math.type(os.time()), "integer")
  test.eq(type(os.clock()), "number")
  test.eq(os.date("!%Y-%m-%d", 0), "1970-01-01")
end)

test.case("ocn", function()
  test.eq(type(ocn), "table")
  test.eq(type(ocn.log), "function")
  ocn.log("ocn.log works", 1, true)
end)
