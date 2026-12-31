-- tests/fixtures/probe.lua -- CustomSageEngine (R7.1, the self-tests): counts its runs; RA3Lua's reload checks run it.
probe_runs = (probe_runs or 0) + 1
probe_bumps = require("tests.fixtures.counter").bump()
