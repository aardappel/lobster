// EXPECT-ERROR: requires type

class Base:
    x = 1
class Sub : Base
    y = 2

def choose(v:[Sub]?):
    return v or [Base {}]

let a = [Sub {}]
let b = choose(a)
b.push(Base {})
