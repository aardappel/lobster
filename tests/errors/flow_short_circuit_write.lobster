// EXPECT-ERROR: dereferencing nillable type

class Item:
    value = 1

var x:Item? = nil
def clear_x():
    x = nil
    return true

if x != nil and clear_x():
    print x.value
