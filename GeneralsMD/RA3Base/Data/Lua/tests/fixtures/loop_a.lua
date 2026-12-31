-- tests/fixtures/loop_a.lua -- CustomSageEngine (R7.1, the self-tests): requires loop_b, which requires this one.
return { b = require("tests.fixtures.loop_b") }
