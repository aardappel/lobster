// EXPECT-OK

// Assignment makes the arguments owned. Recursion keeps the call out of the inliner.
def consume(a:string, b:string, c:string, n:int) -> int:
    if n < 0: return consume(a, b, c, 0)
    a += "!"
    b += "!"
    c += "!"
    return n

let text = string(rnd(1))
let refs = reference_count(text)
var total = 0
for(6) i:
    total += consume(text, text, text, if i == 1: continue else: 3)
    total += consume(text, text, text, if i == 3: break else: 4)
assert total == 17
assert reference_count(text) == refs
var j = 0
while j < 6:
    j++
    total += consume(text, text, text, if j == 2: continue else: 3)
    total += consume(text, text, text, if j == 4: break else: 4)
assert total == 34
assert reference_count(text) == refs
