import std


// nil and nilable types: flow-based promotion, typed nil, and/or with nil.

class DNBox:
    val = 7

def nil_tests():
    suite("nil")

    // Typed nil values and comparisons.
    let ns = nil::string
    let no = nil::DNBox
    test_true(ns == ns)
    test_true(ns == nil)
    test_true(ns != "foo")
    test_true(no != DNBox {})

    // `e is T?` is accepted for every T, also one that cannot otherwise be made nilable,
    // and is true when e is nil or e is T.
    test_true(1.5 is float?)
    test_true(not (1 is float?))
    test_true(1 is int?)
    test_true(int2 { 1, 2 } is int2?)
    test_true(not (int2 { 1, 2 } is int3?))
    test_true(ns is string?)
    test_true(no is DNBox?)
    test_true(ns is DNBox?)  // ns is nil, which the `?` matches whatever the T.
    test_true(not (ns is DNBox))
    // For a possibly nil value and a T it can never be, that is a nil check at run time.
    def opt_str(x) -> string?: return if x: "v" else: nil
    def opt_box(x) -> DNBox?: return if x: DNBox {} else: nil
    test_true(opt_str(0) is int?)
    test_true(not (opt_str(1) is int?))
    test_true(opt_str(0) is int2?)
    test_true(not (opt_str(1) is int2?))
    test_true(opt_box(0) is float?)
    test_true(not (opt_box(1) is float?))
    test_true(opt_str(0) is string?)
    test_true(opt_str(1) is string?)
    test_true(not (opt_str(1) is DNBox?))
    // Which promotes nothing.
    let os = opt_str(1)
    if os is int?:
        test_true(false, "\"v\" is int?")
    else:
        test_eq(os, "v")

    // if-promotion: inside the then-branch the value is non-nil.
    def maybe(x) -> string?: return if x: "v" else: nil
    let m1 = maybe(1)
    if m1:
        test_eq(m1.length, 1)  // Dereference fine after promotion.
    else:
        test_true(false, "maybe(1) was nil")
    // not: promotion applies to the else branch.
    let m0 = maybe(0)
    if not m0:
        test_true(true)
    else:
        test_eq(m0, "v")
    // and-chains promote for subsequent operands and the block.
    def slen(s:string): return s.length  // Requires non-nil argument.
    if m1 and slen(m1) == 1:
        test_eq(m1 + "!", "v!")
    // == nil works like a falsiness test.
    if m0 == nil:
        test_true(true)
    else:
        test_true(false, "m0 == nil was false")
    if nil != m1:
        test_eq(slen(m1), 1)
    if nil == m1:
        test_true(false)
    else:
        test_eq(slen(m1), 1)

    // or with nil as default, and chains of nilables.
    test_eq(maybe(0) or "dflt", "dflt")
    test_eq(maybe(1) or "dflt", "v")
    test_eq(maybe(0) or maybe(0) or "dflt", "dflt")
    test_eq(maybe(0) or maybe(1) or "dflt", "v")
    // a or nil / nil and a: give nil the type of a.
    let orn = m1 or nil
    test_true(orn == m1)
    let andn = nil and m1
    test_true(andn == nil)

    // An `and` that ends an `or` chain can yield its false operand, so nil here. One that is
    // followed by another `or` cannot.
    test_eq(maybe(0) or maybe(1) and "w", "w")
    test_true((maybe(0) or maybe(0) and "w") == nil)
    test_eq(slen(maybe(0) or maybe(0) and "w" or "dflt"), 4)
    test_eq(slen(maybe(0) or maybe(1) and maybe(1) or "dflt"), 1)
    // What an operand of `or` establishes by being false holds in all of an `and` chain that
    // follows it, and past the condition, whatever the chain does.
    class Link:
        val = 1
        next:Link? = nil
    def nil_or_next(l:Link?, v:int): return l == nil or l.next and l.next.val == v
    test_true(nil_or_next(Link { next: Link { val: 2 } }, 2))
    test_true(not nil_or_next(Link { next: Link {} }, 2))
    test_true(not nil_or_next(Link {}, 2))
    test_true(nil_or_next(nil, 2))
    def val_unless(l:Link?, a:int, b:int) -> int:
        if l == nil or a and b: return 0
        return l.val
    test_eq(val_unless(Link {}, 1, 0), 1)
    test_eq(val_unless(Link {}, 1, 1), 0)
    test_eq(val_unless(nil, 0, 0), 0)
    def val_when(l:Link?, a:int, b:int): return if l and (a or b): l.val else: 0
    test_eq(val_when(Link {}, 0, 1), 1)
    test_eq(val_when(Link {}, 0, 0), 0)

    // Unconditional assignment un-nils a variable for the rest of the block.
    var progressive = nil::string
    test_true(progressive == nil)
    progressive = "now set"
    test_eq(progressive.length, 7)  // No check needed anymore.

    // Multiple assignment stores from right to left.
    var first:DNBox? = nil
    var second:DNBox? = nil
    def pair(): return DNBox {}, DNBox {}
    first, second = pair()
    test_eq(first.val + second.val, 14)
    first.val, first = 2, DNBox {}
    test_eq(first.val, 2)

    // assert promotes to non-nil.
    let asrt = assert maybe(1)
    test_eq(asrt + "", "v")

    // Nilable fields.
    class NilField:
        s:string? = nil
        next:NilField? = nil
    let nf = NilField {}
    test_true(nf.s == nil and nf.next == nil)
    nf.s = "x"
    nf.next = nf
    test_eq(nf.s + "", "x")  // Field assignment promoted the field type too.
    test_true(nf.next == nf)
    // and-chains promote nilable fields for the rhs.
    test_true(nf.next and nf.next.s == "x")
    nf.next = nil  // Break the cycle again (avoids a leak report).
    // A nilable ref field inside a (value) struct.
    struct NilInStruct:
        tag:int
        s:string?
    var nis = NilInStruct { 1, nil }
    test_true(nis.s == nil)
    nis = NilInStruct { 2, "y" }
    test_eq(assert nis.s, "y")

    // Nilables in vectors, of strings and of classes.
    let nv = [ nil, "b" ]
    test_true(nv[0] == nil)
    test_eq(assert nv[1], "b")
    let nov = [ nil, DNBox {} ]
    test_true(nov[0] == nil)
    test_eq((assert nov[1]).val, 7)
    var nilcount = 0
    for(nov) e:
        if not e: nilcount++
    test_eq(nilcount, 1)

    // nil as a default argument value for a nilable parameter.
    def with_nil_default(a, b:string? = nil):
        return if b: a + b else: a
    test_eq(with_nil_default("x"), "x")
    test_eq(with_nil_default("x", "y"), "xy")

    // Functions returning union of nil and value infer a nilable type.
    def union_ret(n):
        for(3) i:
            if i == n: return "found"
        return nil
    test_true(union_ret(1))
    test_true(union_ret(5) == nil)

    // Builtins with nilable int args accept plain ints (in_range bias).
    test_true(in_range(0, 1, 0))

    // Strings compare by value but still accept nil.
    def nilstr_is_w(a:string?): return a == "w"
    test_true(nilstr_is_w(substring("xw", 1, 1)))
    let fresh = substring("xw", 1, 1)
    test_true(fresh == "w")  // Same comparison, by value, when non-nil.

    // What holds after a branching statement is what holds on every path that
    // can reach it, so assigning non-nil on all of them promotes.
    class NVal:
        nv = 3
    var fm1:NVal? = nil
    if not fm1:
        fm1 = NVal {}
    test_eq(fm1.nv, 3)  // No assert needed.
    var fm2:NVal? = nil
    if rnd(2): fm2 = NVal { nv: 1 } else: fm2 = NVal { nv: 2 }
    test_true(fm2.nv > 0)
    var fm3:NVal? = nil
    switch rnd(3):
        case 0: fm3 = NVal { nv: 4 }
        case 1: fm3 = NVal { nv: 5 }
        default: fm3 = NVal { nv: 6 }
    test_true(fm3.nv > 3)
    // A branch that returns can't reach the code after it, so what it did to
    // the flow types does not count there.
    var fm4:NVal? = NVal { nv: 7 }
    def early_out() -> int:
        if fm4:
            if rnd(2):
                fm4 = nil
                return 0
            return fm4.nv  // Only reached when the branch above wasn't taken.
        return -1
    test_true(early_out() >= 0)
    // An assignment in one branch does not demote for a sibling branch, which
    // it cannot have run before.
    var fm5:NVal? = NVal { nv: 8 }
    if fm5:
        if rnd(2):
            fm5 = nil
        elif fm5.nv > 0:
            test_true(true)

    class RecTest:
        r:RecTest? = nil
        a = 1
    let rec = RecTest {}
    rec.r = rec
    assert rec.r.r
    assert rec.r.r.r
    assert rec.r.r.r.r
    assert rec.r.r.r.r.a == 1
    rec.r = nil

nil_tests()
