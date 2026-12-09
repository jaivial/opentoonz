// tiny assertion helpers shared by the tests
var OUT = scriptPath.replace(/\/[^\/]*$/, "") + "/out";
function assert(cond, msg) { if (!cond) throw new Error("assertion failed: " + msg); }
function assertEq(a, b, msg) { if (a !== b) throw new Error("assertion failed: " + msg + " (got " + a + ", expected " + b + ")"); }
function assertNear(a, b, eps, msg) { if (Math.abs(a - b) > eps) throw new Error("assertion failed: " + msg + " (got " + a + ", expected " + b + ")"); }
