def Unary(i:int) -> int
let callback:Unary = fn(x): x + 2
let increment = fn(y): y + 1
print callback(2)
print increment(3)
def unused(f):
    return f(10)
