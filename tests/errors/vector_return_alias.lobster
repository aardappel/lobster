// EXPECT-ERROR: previous return

class Base:
    x = 1
class Sub : Base
    y = 2

def choose(v:[Sub], use_v:int):
    if use_v: return v
    return [Base {}]

let a = [Sub {}]
let b = choose(a, 1)
b.push(Base {})
