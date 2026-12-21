// EXPECT-OK

struct Pair:
    x:int<8>
    y:int<8>

def check_trace(i:int):
    var pair = Pair { i, 4 }
    pair.x++
    pair.y = 9
    let trace = get_stack_trace()
    if trace.length:
        assert trace.find_string("pair = {pair}") >= 0

check_trace(3)
