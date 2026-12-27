

// Built-in operators on scalars: arithmetic, bitwise, comparison, logical,
// precedence, increment/decrement, assignment forms.

def operators_tests():
    suite("operators")

    // Integer arithmetic.
    test_eq(2 + 3, 5)
    test_eq(2 - 3, -1)
    test_eq(2 * 3, 6)
    test_eq(7 / 2, 3)
    test_eq(7 % 2, 1)
    // Division / modulo truncate towards zero (C semantics).
    test_eq(-7 / 2, -3)
    test_eq(7 / -2, -3)
    test_eq(-7 % 3, -1)
    test_eq(7 % -3, 1)
    test_eq(-(-5), 5)

    // Float arithmetic, and int->float coercion in mixed expressions
    // (via variables: literals in float context give a warning instead).
    let i1, i7 = 1, 7
    test_eq(2.5 + 0.5, 3.0)
    test_eq(7.0 / 2.0, 3.5)
    test_eq(i1 + 0.5, 1.5)
    test_eq(i7 / 2.0, 3.5)
    test_true(1.5 is float)
    test_true((i1 + 1.5) is float)
    test_approx(4.0 % 1.5, 1.0)
    test_approx(-4.0 % 1.5, -1.0)  // fmod semantics: sign of the dividend.

    // Precedence: * / % over + -, over << >>, over &, over ^, over |, over < > <= >=,
    // over == !=, over and, over or.
    test_eq(2 + 3 * 4, 14)
    test_eq(10 - 4 - 3, 3)          // Left associative.
    test_eq(24 / 4 / 2, 3)
    test_eq(1 + 2 << 1, 6)          // Shifts bind looser than +.
    test_eq(1 << 2 & 3, 0)          // Shifts bind tighter than &.
    test_eq(1 | 2 == 3, true)       // Bitwise binds tighter than ==.
    test_eq(2 < 3 == 1 > 0, true)   // Comparisons bind tighter than ==.
    test_true(1 == 1 and 2 == 2)    // and/or loosest.
    test_eq(-2 * 3, -6)
    test_eq(2 * -3, -6)
    // `is` binds looser than the prefix operators and tighter than every binary
    // operator: `-x is int` is `(-x) is int`, `a + b is int` is `a + (b is int)`,
    // and `not x is int` is `not (x is int)`.
    test_true(-i1 is int)
    test_true(-i1 is int == true)
    test_eq(i7 + i1 is int, 8)
    test_eq(i7 * i1 is float, 0)
    test_true(not i1 is float)
    test_true(not (i1 is float) and i1 is int)
    let isv = [ 1 ]
    test_true(-isv[0] is int)
    test_true(isv.length is int)
    // & binds tighter than ^, which binds tighter than |.
    let i2 = 2
    test_eq(i2 | 1 & 1, 3)          // 2|(1&1), not (2|1)&1.
    test_eq((i2 | 1) & 1, 1)
    test_eq(i2 ^ 3 & 1, 3)          // 2^(3&1), not (2^3)&1.
    test_eq((i2 ^ 3) & 1, 1)
    test_eq(i2 | 3 ^ 2, 3)          // 2|(3^2), not (2|3)^2.
    test_eq((i2 | 3) ^ 2, 1)
    test_eq(i2 ^ 2 | 2, 2)          // (2^2)|2, not 2^(2|2).
    test_eq(i2 & 1 | 4, 4)          // (2&1)|4, not 2&(1|4).
    test_eq(8 | i2 ^ 6 & 3, 8)      // 8|(2^(6&3)).
    test_eq(6 & 3 ^ i2 | 8, 8)      // ((6&3)^2)|8.
    test_eq(1 | i2 & 6 | 8, 11)     // (1|(2&6))|8.
    test_eq(1 << 1 | 1 + 3 & 4, 6)  // (1<<1)|((1+3)&4).
    test_eq(6 & 3 == 2, true)       // (6&3)==2, unlike in C.
    // and binds tighter than or.
    let i0 = 0
    test_eq(i2 or i0 and i0, 2)     // 2 or (0 and 0), not (2 or 0) and 0.
    test_eq((i2 or i0) and i0, 0)
    test_eq(i0 and i0 or i2, 2)     // (0 and 0) or 2.
    test_eq(i0 and (i0 or i2), 0)
    test_eq(i2 or i0 and i7 or i1, 2)       // (2 or (0 and 7)) or 1.
    test_eq(i1 and i2 or i7 and i0, 2)      // (1 and 2) or (7 and 0).
    test_eq(true or false and false, true)
    test_eq(not i0 or i7 and i0, true)      // (not 0) or (7 and 0).
    test_eq(not (i2 or i0 and i0), false)
    // Neither depends on the operands being known at compile time, nor on the result being
    // used as a value or as a condition, and only what decides the result is evaluated.
    var evaluated = ""
    def operand(name:string, val:int):
        evaluated += name
        return val
    for(2) a: for(2) b: for(2) c:
        evaluated = ""
        test_eq(operand("a", a) or operand("b", b) and operand("c", c), a | b & c)
        test_eq(evaluated, if a: "a" elif b: "abc" else: "ab")
        evaluated = ""
        test_eq(operand("a", a) and operand("b", b) or operand("c", c), a & b | c)
        test_eq(evaluated, if not a: "ac" elif b: "ab" else: "abc")
        test_eq(if a or b and c: 1 else: 0, a | b & c)
        test_eq(if a and b or c: 1 else: 0, a & b | c)
        test_eq(if not (a or b and c): 1 else: 0, 1 - (a | b & c))
        test_eq(if (a or b) and c: 1 else: 0, (a | b) & c)
        test_eq(a | b ^ c & 1, a | (b ^ c))
        test_eq((a | b) ^ c, if a or b: 1 - c else: c)

    // Integer arithmetic wraps around (two's complement).
    var big = 0x7FFFFFFFFFFFFFFF
    test_eq(big + 1, 0x8000000000000000)
    test_true(big + 1 < 0)
    big = 0x8000000000000000
    test_eq(big - 1, 0x7FFFFFFFFFFFFFFF)
    test_eq(big * 2, 0)
    test_eq(-big, big)       // Negating int min wraps back to itself.
    test_eq(abs(big), big)
    // Also when folded at compile time, and in every form the operators come in.
    test_eq(0x7FFFFFFFFFFFFFFF + 1, 0x8000000000000000)
    test_eq(0x8000000000000000 - 1, 0x7FFFFFFFFFFFFFFF)
    test_eq(0x7FFFFFFFFFFFFFFF * 3, 0x7FFFFFFFFFFFFFFD)
    test_eq(-(-9223372036854775807 - 1), 0x8000000000000000)
    test_eq(big * big, 0)
    var maxi = 0x7FFFFFFFFFFFFFFF
    test_eq(maxi * maxi, 1)
    maxi++
    test_eq(maxi, big)
    maxi--
    test_eq(maxi, 0x7FFFFFFFFFFFFFFF)
    maxi += 2
    test_eq(maxi, 0x8000000000000001)
    maxi -= 2
    test_eq(maxi, 0x7FFFFFFFFFFFFFFF)
    maxi *= 2
    test_eq(maxi, -2)
    test_eq(int2 { 0x7FFFFFFFFFFFFFFF, 1 } + int2 { 1, 1 }, int2 { 0x8000000000000000, 2 })
    test_eq(-int2 { 0x8000000000000000, 1 }, int2 { 0x8000000000000000, -1 })
    test_eq(pow(2, 63), 0x8000000000000000)
    test_eq(pow(3, 41), -420491770248316829)

    // Bitwise.
    test_eq(1 & 3, 1)
    test_eq(1 | 4, 5)
    test_eq(5 ^ 3, 6)
    test_eq(2 ^ 3, 1)      // What a C++ compiler would take for a power, if written out as is.
    test_eq(10 ^ 5, 15)
    test_eq(~0, -1)
    test_eq(~1, -2)
    test_eq(1 << 4, 16)
    test_eq(256 >> 4, 16)
    test_eq(-8 >> 1, -4)   // Right shift is arithmetic.
    test_eq(-1 << 1, -2)
    // Shift counts are masked to 6 bits (like Java/C#/JS/Wasm); the var
    // forces the runtime path so it and the constant-folded path must agree.
    var sh = 64
    test_eq(1 << 64, 1)
    test_eq(1 << sh, 1)
    sh = -1
    test_eq(1 << -1, 1 << 63)
    test_eq(1 << sh, 1 << 63)
    sh = 100
    test_eq(256 >> 100, 256 >> 36)
    test_eq(256 >> sh, 256 >> 36)

    // Comparisons on ints, floats and mixed.
    test_true(1 < 2 and 2 > 1 and 1 <= 1 and 1 >= 1 and 1 == 1 and 1 != 2)
    test_true(1.5 < 2.5 and 2.5 >= 2.5 and 1.5 != 2.5)
    test_true(i1 < 1.5 and i1 * 2 > 1.5 and i1 == 1.0)

    // Logical operators return one of their operands.
    test_eq(2 and 3, 3)
    test_eq(0 and 3, 0)
    test_eq(2 or 3, 2)
    test_eq(0 or 3, 3)
    test_eq("" or "a", "")    // "" is a true value, unlike e.g. Python!
    test_eq(nil or "a", "a")
    test_eq(0.0 or 2.5, 2.5)
    // int and float do NOT unify in and/or (no coercion): as with any
    // operands of unrelated types, the result is a bool.
    test_eq(i0 or 2.5, true)
    test_eq(i2 and 2.5, true)
    test_eq(0.0 and i2, false)
    // With operands of unrelated types the result is a bool instead.
    let stra = "a"
    test_eq(i2 and stra, true)
    test_eq(i0 and stra, false)
    test_eq(stra or i2, true)
    // An untyped nil takes the type of the other operand of an `or` (which must be one
    // that can be nilable, see typecheck_recovery.lobster), also thru a variable, while a
    // typed nilable against an unrelated type gives a bool like any unrelated types.
    let untyped_nil = nil
    test_eq(untyped_nil or "b", "b")
    let nilstr = nil::string
    test_eq(nilstr or 1, true)
    test_eq(nilstr or 2.5, true)
    // An int operand becomes a bool as well, so the result is `true` rather than the int,
    // whichever side it is on, also against a bool (see enums.lobster for other enums). The
    // reassignment keeps it from folding at compile time, the let is folded.
    var five = 5
    five = 5
    test_eq(five or 2.5, true)
    test_eq(2.5 and five, true)
    test_eq(stra and five, true)
    test_eq(five or stra, true)
    test_eq(nilstr or five, true)
    test_eq(true and five, true)
    test_eq(five or false, true)
    test_eq(false or five, true)
    test_eq(string(true and five), "true")
    test_eq((true and five) or stra, true)
    let lfive = 5
    test_eq(lfive or 2.5, true)
    test_eq(true and lfive, true)
    test_eq(lfive or false, true)
    test_eq(nilstr or lfive, true)
    def and_five(b:bool) -> int: return b and five
    test_eq(and_five(true), 1)
    test_eq(and_five(false), 0)
    // Jumped on as a condition, the int is tested as is.
    var yes = true
    yes = true
    var nought = 0
    nought = 0
    var taken = 0
    while yes and five and taken < 5: taken++
    if yes and five: taken += 10
    if yes and nought: taken += 100
    if nought or yes: taken += 1000
    if not (five and stra): taken += 10000
    if not (nought and stra): taken += 100000
    test_eq(taken, 101015)
    // Comparisons produce bool.
    test_eq(1 < 2, true)
    test_eq(1 > 2, false)
    // not turns false values into 1, everything else into 0.
    test_eq(not 0, 1)
    test_eq(not 42, 0)
    test_eq(not nil, 1)
    test_eq(not 0.0, 1)
    // Truth tests inspect the value's bits, like Value::True/False: negative zero
    // is true, positive zero is false. Reassignments force runtime evaluation.
    var zero = -0.0
    zero = -0.0
    var positive_zero = 0.0
    positive_zero = 0.0
    test_eq(not -0.0, false)
    test_eq(not zero, false)
    test_eq(not positive_zero, true)
    test_eq(not (zero * 1.0), false)
    test_eq(-0.0 and 42.0, 42.0)
    test_eq(zero and 42.0, 42.0)
    test_eq(positive_zero and 42.0, 0.0)
    test_eq(positive_zero or 42.0, 42.0)
    // A retained operand keeps its original bits, not the boolean test result.
    test_true(1.0 / (-0.0 or 42.0) < 0.0)
    test_true(1.0 / (zero or 42.0) < 0.0)
    test_true(1.0 / (positive_zero and 42.0) > 0.0)
    // Mixed reference/scalar expressions exercise ToBool and conditional casts.
    test_eq(-0.0 and "selected", true)
    test_eq(zero and "selected", true)
    test_eq(zero or "unused", true)
    test_eq(positive_zero and "unused", false)
    test_eq((zero and "selected") or "fallback", "selected")
    test_eq((positive_zero and "unused") or "fallback", "fallback")
    test_eq(if -0.0: 1 else: 2, 1)
    test_eq(if zero: 1 else: 2, 1)
    test_eq(if positive_zero: 1 else: 2, 2)
    var zero_branches = 0
    if -0.0: zero_branches++
    if zero and not positive_zero: zero_branches++
    if positive_zero or zero: zero_branches++
    if not zero: zero_branches += 100
    test_eq(zero_branches, 3)
    var zero_loops = 0
    while zero and zero_loops < 3: zero_loops++
    while positive_zero and zero_loops < 10: zero_loops++
    test_eq(zero_loops, 3)
    // Statement-form short circuiting must run only the selected side effects.
    var zero_effects = 0
    def touch_zero():
        zero_effects++
        return 1.0
    zero and touch_zero()
    zero or touch_zero()
    positive_zero and touch_zero()
    positive_zero or touch_zero()
    test_eq(zero_effects, 2)
    // any/all use the runtime Value truth predicates, independently of codegen.
    test_eq(any([zero]), true)
    test_eq(all([zero]), true)
    test_eq(any([positive_zero]), false)
    test_eq(all([positive_zero]), false)
    test_eq(any([zero]), not not zero)
    test_eq(all([positive_zero]), not not positive_zero)
    test_eq(all([zero, positive_zero]), false)
    test_eq(not [zero][0], false)
    assert zero
    test_eq(assert zero, zero)
    // Nonzero finite values, infinities and NaNs all have nonzero bits.
    test_eq(not (1.0 / 0.0), false)
    test_eq(not (0.0 / 0.0), false)
    test_eq(not -1.0, false)
    let nonfinites = [1.0 / 0.0, -1.0 / 0.0, 0.0 / 0.0]
    for(nonfinites) value:
        test_eq(not value, false)
        test_eq(any([value]), not not value)
    test_eq(not "", 0)
    test_eq(not not 42, 1)
    // not binds looser than ==, so this is not(1 == 2).
    test_eq(not 1 == 2, 1)
    // is binds tighter than and/or; this is (1 is int) and (1.5 is float).
    test_true(1 is int and 1.5 is float)
    // not applied to an is-test.
    test_eq(not 1 is float, 1)
    // Short circuiting: the rhs must not be evaluated.
    var sideeffect = 0
    def bump():
        sideeffect++
        return true
    test_true(0 and bump() or 1 or bump())
    test_eq(sideeffect, 0)

    // Increment / decrement, pre (new value) and post (old value).
    var incr = 0
    test_eq(incr++, 0)
    test_eq(incr, 1)
    test_eq(++incr, 2)
    test_eq(incr--, 2)
    test_eq(--incr, 0)
    test_eq(incr++ + ++incr + incr-- + --incr, 4)
    var fincr = 1.0
    test_eq(++fincr, 2.0)
    // Also on vector elements and fields.
    let iv = [ 10 ]
    test_eq(iv[0]++, 10)
    test_eq(++iv[0], 12)

    // Assignment operators, equivalent to their expanded forms.
    var acc = 10
    acc += 5
    test_eq(acc, 15)
    acc -= 3
    test_eq(acc, 12)
    acc *= 2
    test_eq(acc, 24)
    acc /= 5
    test_eq(acc, 4)
    acc %= 3
    test_eq(acc, 1)
    // Bitwise assignment forms; assignments are expressions yielding the lvalue.
    var bits = 1
    test_eq(bits |= 2, 3)
    test_eq(bits &= ~2, 1)
    test_eq(bits ^= 3, 2)
    test_eq(bits <<= 2, 8)
    test_eq(bits >>= 1, 4)
    var fdiv = 7.0
    fdiv /= 2.0
    test_eq(fdiv, 3.5)
    // Plain assignment is also an expression yielding the lvalue,
    // on variables as well as vector elements.
    var pa = 1
    test_eq(pa = 5, 5)
    let pav = [ 1 ]
    test_eq(pav[0] = 3, 3)
    test_eq(pav[0] += 3, 6)
    // Assignment operators on an indexed lvalue evaluate the index once.
    var idxcount = 0
    def idx0():
        idxcount++
        return 0
    pav[idx0()] += 10
    test_eq(idxcount, 1)
    test_eq(pav[0], 16)

    // Multiple assignment / definition, and swap via multiple assignment.
    var ma, mb = 1, 2
    test_eq(ma, 1)
    test_eq(mb, 2)
    ma, mb = mb, ma
    test_eq(ma, 2)
    test_eq(mb, 1)
    let mc, md = 3, 4
    test_eq(mc + md, 7)
    // Multiple assignment with class fields as targets (e.g. from builtins
    // with multiple return values, like the write_ family).
    class WPos:
        buf = ""
        pos = 0
        def write_next():
            buf, pos = buf.write_int8_le(pos, 7)
    let wpos = WPos {}
    wpos.write_next()
    test_eq(wpos.pos, 1)
    test_eq(wpos.buf.read_int8_le(0), 7)
    // Chained plain assignment: = is right associative via the grammar.
    var ch1 = 1
    var ch2 = 2
    ch1 = ch2 = 5
    test_eq(ch1, 5)
    test_eq(ch2, 5)

    // String concatenation with +, converting either side.
    test_eq("ab" + "cd", "abcd")
    test_eq("a" + 1, "a1")
    test_eq(1 + "a", "1a")
    test_eq("a" + 1.5, "a1.5")
    test_eq("a" + [ 1, 2 ], "a[1, 2]")
    test_eq("a" + true, "atrue")  // Enums convert by name.
    test_eq("" + 0, "0")
    var scat = "x"
    scat += "y"
    test_eq(scat, "xy")

    // Equality on references: same object only. equal() for structure.
    let ra = [ 1 ]
    let rb = [ 1 ]
    test_true(ra == ra)
    test_true(ra != rb)
    test_true(equal(ra, rb))
    // Strings compare by value.
    test_true("abc" == "abc")
    test_true("abc" != "abd")
    test_true("abc" < "abd")
    test_true("ab" < "abc")
    test_true("" < "a")
    test_true("b" > "a" and "b" >= "b" and "a" <= "a")

operators_tests()
