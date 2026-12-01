// Part of the namespace test (see modules.lobster): variables declared at file scope in a
// namespace are reachable as nsvars.x from other files, and unqualified in this one. A
// private one is only reachable here.

namespace nsvars

let x = 1
var y = 2
private let z = 3

def sum(): return x + y + z
def bump(): y++

private enum secret_enum:
    secret_val = 77

private abstract class SecretAbs

private class SecretSub : SecretAbs
    v = secret_val

def secret_check() -> int:
    let s:SecretAbs = SecretSub {}
    return if s is SecretSub: s.v else: 0
