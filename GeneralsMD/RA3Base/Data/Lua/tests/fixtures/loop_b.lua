-- tests/fixtures/loop_b.lua -- CustomSageEngine (R7.1, the self-tests): requires loop_a, which requires this one.
return { a = require("tests.fixtures.loop_a") }
