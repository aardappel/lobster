// EXPECT-ERROR: cannot be inferred here

class Item:
    value = read_value(nil)

def read_value(item:Item?):
    if item: return item.value
    return 2

Item {}
