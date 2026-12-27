// Part of the tests of calls that find functions in the namespace of their receiver's type
// (see namespaces.lobster), here from another file.

namespace nstypes

class Counter:
    n = 0

def bump(c::Counter): n++
def bump(c::Counter, by:int): n += by
private def reset(c::Counter): n = 0
def bump_reset(c::Counter):
    c.reset()
    c.bump()
