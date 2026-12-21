// EXPECT-ERROR: dereferencing nillable type

class Item:
    n:int

var x:Item? = Item { 1 }
x.n, x = 2, nil
