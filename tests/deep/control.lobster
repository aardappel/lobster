import std


// Control structures: if/elif/else, for, while, break, continue, guard,
// switch, assert, and conditional declarations.

// A mutable global read again after a return from inside nested loops (MIR's loop invariant
// motion used to hoist that read above the loop).
var gridw = 0
gridw = 4
let grid = [ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7 ]

def first_near(cx, cy):
    for(3) r:
        var dy = -r
        while dy <= r:
            var dx = -r
            while dx <= r:
                let x = cx + dx
                let y = cy + dy
                if x >= 0 and y >= 0 and grid[y * gridw + x] != 0: return grid[y * gridw + x]
                dx++
            dy++
    return 0

def control_tests():
    suite("control")

    // if as expression, one-liner and multi-line, elif chains.
    test_eq(if 1: "y" else: "n", "y")
    test_eq(if 0: "y" else: "n", "n")
    let classify = fn a:
        if a < 0: "neg"
        elif a == 0: "zero"
        elif a < 10: "small"
        else: "big"
    test_eq(classify(-5), "neg")
    test_eq(classify(0), "zero")
    test_eq(classify(5), "small")
    test_eq(classify(50), "big")
    // if without else produces no value but is legal as statement.
    if classify(1) == "small":
        pass()
    // Any false-y value selects the else branch.
    test_eq(if nil: 1 else: 2, 2)
    test_eq(if 0.0: 1 else: 2, 2)
    def choose_float(x:string?): return (x and 3.0) or 7.0
    test_eq(choose_float(nil), 7.0)
    test_eq(choose_float("x"), 3.0)
    // Branches of different numeric types unify to float.
    let rc = 1 < 2
    let iu = 1
    test_true((if rc: iu else: 1.5) is float)
    test_eq(if rc: iu else: 1.5, 1.0)

    // for over int, string, vector; 0, 1 or 2 block args.
    var acc = 0
    for(5) i:
        acc += i
    test_eq(acc, 10)
    // Over an int, element and index are the same.
    for(3) x, i:
        test_eq(x, i)
    acc = 0
    for(3):
        acc += 10
    test_eq(acc, 30)
    acc = 0
    for(-3):
        acc++
    test_eq(acc, 0)  // Negative count: no iterations.
    acc = 0
    for([ 5, 6 ]) x, i:
        acc += x + i
    test_eq(acc, 12)
    acc = 0
    for("ab") c:
        acc += c
    test_eq(acc, 'a' + 'b')
    for([]::int):
        acc += 100  // Empty vector: not reached.
    test_eq(acc, 'a' + 'b')
    while false:
        acc += 100  // Never runs, not even once.
    test_eq(acc, 'a' + 'b')

    // while, incl. side effects in condition.
    var wc = 0
    while wc < 5: wc++
    test_eq(wc, 5)
    var wsum = 0
    var wn = 3
    while wn-- > 0:
        wsum += 10
    test_eq(wsum, 30)

    // break / continue in for and while.
    var bc = 0
    for(10) i:
        if i == 5: break
        bc++
    test_eq(bc, 5)
    bc = 0
    for(10) i:
        if i % 2: continue
        bc++
    test_eq(bc, 5)
    bc = 0
    while true:
        bc++
        if bc == 3: break
    test_eq(bc, 3)
    bc = 0
    var bi = 0
    while bi < 10:
        bi++
        if bi % 2: continue
        bc++
    test_eq(bc, 5)
    // Nested: break only exits the innermost loop.
    var nested = 0
    for(3):
        for(10) j:
            if j == 2: break
            nested++
    test_eq(nested, 6)
    // break inside a switch breaks the enclosing loop, not the switch.
    var swb = 0
    for(5) i:
        switch i:
            case 2:
                break
            default:
                swb++
    test_eq(swb, 2)
    // Same for continue.
    swb = 0
    for(5) i:
        switch i:
            case 1, 3:
                continue
            default:
                pass()
        swb++
    test_eq(swb, 3)

    // Terminal branches don't fall through to their siblings, but assignments
    // before break/continue still reach the enclosing loop's exit.
    class FlowBase:
        tag = 0
    class FlowDerived : FlowBase
        value = 1
    def while_exit_flow(c:int, shape:int):
        var a:FlowBase = FlowDerived {}
        if a is FlowDerived:
            var i = 0
            while i < 1:
                i++
                if shape == 0:
                    if c:
                        a = FlowBase {}
                        break
                elif shape == 1:
                    if c:
                        a = FlowBase {}
                        break
                    else:
                        pass()
                elif shape == 2:
                    switch c:
                        case 1:
                            a = FlowBase {}
                            break
                        default:
                            pass()
                else:
                    if c:
                        a = FlowBase {}
                        continue
            return a is FlowDerived
        return false
    def for_exit_flow(c:int, shape:int):
        var a:FlowBase = FlowDerived {}
        if a is FlowDerived:
            for(1):
                if shape == 0:
                    if c:
                        a = FlowBase {}
                        continue
                elif shape == 1:
                    if c:
                        a = FlowBase {}
                        continue
                    else:
                        pass()
                elif shape == 2:
                    switch c:
                        case 1:
                            a = FlowBase {}
                            continue
                        default:
                            pass()
                else:
                    if c:
                        a = FlowBase {}
                        break
            return a is FlowDerived
        return false
    for(4) shape:
        test_true(not while_exit_flow(1, shape))
        test_true(while_exit_flow(0, shape))
        test_true(not for_exit_flow(1, shape))
        test_true(for_exit_flow(0, shape))
    // Inner-loop exits reach the rest of the outer body, even when nested in
    // another terminal branch. A return still leaves that path entirely.
    def nested_exit_flow(c:int):
        var a:FlowBase = FlowDerived {}
        if a is FlowDerived:
            for(1):
                if c:
                    while true:
                        if c:
                            a = FlowBase {}
                            break
                        break
                    continue
            return a is FlowDerived
        return false
    test_true(not nested_exit_flow(1))
    test_true(nested_exit_flow(0))
    def return_flow(c:int):
        var a:FlowBase = FlowDerived {}
        if a is FlowDerived:
            for(1):
                if c:
                    a = FlowBase {}
                    return 2
                test_eq(a.value, 1)
            return a.value
        return 0
    test_eq(return_flow(1), 2)
    test_eq(return_flow(0), 1)

    // guard: with and without an else-body, and producing values from blocks.
    let gs = map(4) i:
        guard i >= 2:
            guard i >= 1:
                10
            20
        guard i >= 3:
            30
        40
    test_seq(gs, [ 10, 20, 30, 40 ])
    def guarded(x):
        guard x > 0
        acc += x
    acc = 0
    guarded(-1)
    test_eq(acc, 0)
    guarded(5)
    test_eq(acc, 5)
    // guard in a loop body skips the rest of that iteration (like continue).
    acc = 0
    for(5) i:
        guard i % 2 == 0
        acc += i
    test_eq(acc, 6)

    // switch on ints: multi-values, inclusive ranges, default, as expression.
    let st = map(10) i: switch i:
        case 1: "no"
        case 2, 3:
            let x = i
            "yes{x}"
        case 4..6, 8: "maybe"
        default: "what?"
    test_seq(st, [ "what?", "no", "yes2", "yes3", "maybe", "maybe", "maybe", "what?", "maybe", "what?" ])
    // Multiple results from both jump table and comparison cases.
    def pair(n): return n, string(n)
    for(4) i:
        let n, s = switch i:
            case 0..2: pair(i)
            default: pair(3)
        let m, t = switch s:
            case "3": pair(3)
            default: pair(i)
        test_eq(n, i)
        test_eq(m, i)
        test_eq(t, string(i))

    // switch on floats, with exact cases and inclusive float ranges.
    def swf(f:float): return switch f:
        case 10.0..20.0: true
        default: false
    test_true(not swf(3.14))
    test_true(swf(15.0))
    test_true(swf(10.0))
    test_true(swf(20.0))  // Inclusive at both ends.
    test_true(not swf(20.01))
    def swfe(f:float): return switch f:
        case 1.5: "a"
        case 2.5, 3.5: "b"
        default: "c"
    test_eq(swfe(1.5), "a")
    test_eq(swfe(3.5), "b")
    test_eq(swfe(1.6), "c")
    def swover(x:int): return switch x:
        case 1: "exact"
        case 2..9: "range"
        default: "none"
    test_eq(swover(1), "exact")
    test_eq(swover(5), "range")
    // A range is one test however many values it has, and one that has none tests nothing.
    def swbig(x:int): return switch x:
        case 0..1000000000000: "big"
        case -5..-9: "never"
        case -9..-5: "negative"
        default: "none"
    test_eq(swbig(1), "big")
    test_eq(swbig(999999999999), "big")
    test_eq(swbig(-7), "negative")
    test_eq(swbig(-1), "none")
    // The sequential (string) version does take the first matching case.
    def swseq(s:string): return switch s:
        case "a": "first"
        case "a", "b": "second"
        default: "none"
    test_eq(swseq("a"), "first")
    test_eq(swseq("b"), "second")
    // Non-constant case expressions on ints. Cases parse at unary precedence,
    // so operator expressions need parentheses.
    let swvar = 7
    def swv(x:int): return switch x:
        case swvar: "var"
        case (swvar + 1): "var+1"
        default: "none"
    test_eq(swv(7), "var")
    test_eq(swv(8), "var+1")
    test_eq(swv(9), "none")
    // switch on strings, cases may be arbitrary expressions.
    let animals = [ "cat", "dog" ]
    def swstr(s:string): return switch s:
        case "cat": 1
        case animals[1]: 2
        default: 3
    test_eq(swstr("cat"), 1)
    test_eq(swstr("dog"), 2)
    test_eq(swstr("emu"), 3)
    // A default that is just a value.
    let swd = switch 5:
        case 1: 10
        default: 0
    test_eq(swd, 0)
    // Cases that are int constants, in a switch that is a float because of another case.
    def swm(x:int): return switch x:
        case 1: 1
        case 2: 2.5
        default: 0
    test_eq(swm(1), 1.0)
    test_eq(swm(2), 2.5)
    test_eq(swm(3), 0.0)
    test_true(swm(1) is float)
    // Character constants and negative values in cases and ranges.
    def swc(c:int): return switch c:
        case 'a'..'z': "lower"
        case 'A'..'Z': "upper"
        case -1: "negative"
        default: "other"
    test_eq(swc('q'), "lower")
    test_eq(swc('Q'), "upper")
    test_eq(swc('a'), "lower")
    test_eq(swc('z'), "lower")
    test_eq(swc(-1), "negative")
    test_eq(swc('0'), "other")
    // switch may be a statement (result unused), only running side effects.
    var sweff = 0
    switch 2 * 2:
        case 4: sweff = 1
        default: sweff = 2
    test_eq(sweff, 1)

    // assert passes through its (truthy) value and promotes nilables.
    var forty = 40
    forty += 2
    let av = assert forty
    test_eq(av, 42)
    def maybe_s() -> string?: return "s"
    let ms = assert maybe_s()
    test_eq(ms.length, 1)  // Type is promoted to non-nil string.

    // Conditional declarations in if / guard / assert, incl. chains with and.
    def maybe(x) -> string?: return if x: "v" else: nil
    if let cv = maybe(1):
        test_eq(cv, "v")
    else:
        test_true(false, "if let took else branch")
    if let cv = maybe(0):
        test_true(false, "if let on nil took then branch: {cv}")
    guard let gv = maybe(1):
        test_true(false, "guard let failed")
    test_eq(gv, "v")
    // In the else block of a guard let, the variable holds the false-y value.
    def guard_else(x):
        guard let ge = maybe(x):
            test_true(ge == nil, "guard let else: var not nil")
            return "none"
        return ge
    test_eq(guard_else(1), "v")
    test_eq(guard_else(0), "none")
    assert let av2 = maybe(1)
    test_eq(av2, "v")
    if let c1 = maybe(1) and let c2 = maybe(1):
        test_eq(c1 + c2, "vv")
    else:
        test_true(false, "chained if let failed")
    if let c1 = maybe(1) and let c2 = maybe(0):
        test_true(false, "chained if let with nil succeeded: {c1} {c2}")

    // Multi-assign in one-liner statement bodies of if/for/while (and their
    // indented bodies, as always).
    def two(): return 10, 20
    var ma = 0
    var mb = 0
    if ma == 0: ma, mb = two()
    test_eq(ma + mb, 30)
    class MPair:
        x = 0
        y = 0
    let mp = MPair {}
    for(1): mp.x, mp.y = two()
    test_eq(mp.x + mp.y, 30)
    var mc = 0
    while mc == 0: mc, mb = two()
    test_eq(mc + mb, 30)
    // A one-liner lambda body followed by a comma still parses as an argument
    // separator, not as a multi-assign.
    def two_args(f, v): return f(1) + v
    test_eq(two_args(fn i: i + ma, 2), 13)
    test_eq(first_near(2, 0), 7)

control_tests()
