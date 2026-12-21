// EXPECT-OK

class Item:
    index:int

var x:Item? = Item { 1 }
def clear():
    x = nil
    return 3

// A direct store does not read the value that the call clears.
x = Item { clear() }
assert x.index == 3

// A check in the index itself runs after the call.
let v = [0, 1]
x = nil
if rnd(2): x = Item { 1 }
v[if x: x.index else: 0] = clear()
assert v[0] == 3
