// EXPECT-OK

def consume(a:string, b:string) -> int:
    if not b.length: return consume(a, "x")
    a += "!"
    return b.length

let text = string(rnd(1))
let refs = reference_count(text)
var total = 0
for(3) i:
    total += consume(text, "pre" + (if i == 1: continue else: "ok"))
assert total == 10
assert reference_count(text) == refs
