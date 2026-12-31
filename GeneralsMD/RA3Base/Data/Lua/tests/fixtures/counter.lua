-- tests/fixtures/counter.lua -- CustomSageEngine (R7.1, the self-tests): a module that counts how often it was loaded.

counter_loads = (counter_loads or 0) + 1

local counter = { n = 0 }

function counter.bump()
  counter.n = counter.n + 1
  return counter.n
end

return counter
