// EXPECT-OK

let text = string(rnd(1))
def owned() -> string?: return text

def choose(depth:int) -> int:
    if depth: return choose(depth - 1)
    let selected = owned() and owned()
    assert selected == text
    return (owned() and 2) or 7

let count = reference_count(text)
assert choose(1) == 2
assert reference_count(text) == count
