// EXPECT-OK

struct Cell<V>:
    value:V

def wrap<T>(x:T): return Cell<T> { x }

abstract struct Family
struct One : Family
    i:int
struct Other : Family
    c = wrap("ok")

assert (One { 3 }).i == 3
assert (Other {}).c.value == "ok"
