namespace coordinates
class Point:
    x = 0
def tag(p:Point): return p.x

namespace
def tag(x): return "other"
let point = coordinates.Point {}
print point.tag()
print tag(1)
