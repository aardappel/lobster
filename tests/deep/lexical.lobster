import std


// Lexical structure: number/character/string literals, escapes, comments.

def lexical_tests():
    suite("lexical")

    // Integer literals.
    test_eq(123, 100 + 23)
    test_eq(0, 0x0)
    test_eq(0x10, 16)
    test_eq(0xabadcafe, 2880293630)  // Hex digits may be lower case.
    test_eq(0xABADCAFE, 2880293630)
    test_eq(0X10, 16)  // The prefix may be upper case as well.
    test_eq(0x7FFFFFFFFFFFFFFF, 9223372036854775807)
    test_eq(0xFFFFFFFFFFFFFFFF, -1)
    // A `_` between two digits is not part of the value.
    test_eq(1_000_000, 1000000)
    test_eq(1_2_3, 123)
    test_eq(-1_000, -1000)
    test_eq(9_223_372_036_854_775_807, 9223372036854775807)
    test_eq(0xFF_AA, 65450)
    test_eq(0Xffff_ffff_ffff_ffff, -1)
    test_eq(1_000.abs, 1000)
    test_eq(1_234.5, 1234.5)
    test_eq(1_000., 1000.0)
    test_eq(3.141_592, 3.141592)
    test_eq(.000_5, 0.0005)
    test_eq(1_000.000_5e1_0, 10000005000000.0)
    test_eq("{1_000}", "1000")
    let separated_in_range = switch 15:
        case 1_0..2_0: "in"
        default: "out"
    test_eq(separated_in_range, "in")
    test_eq('A', 65)
    test_eq('0', 48)
    test_eq(' ', 32)
    test_eq('\n', 10)
    test_eq('\t', 9)
    test_eq('\r', 13)
    test_eq('\\', 92)
    test_eq('\'', 39)
    test_eq('\x41', 65)
    test_eq('\x4a', 74)  // Lower case hex in escapes too.
    // Multi-character constants: big endian packing, up to 8 chars.
    test_eq('AB', ('A' << 8) + 'B')
    test_eq('ABC', ('A' << 16) + ('B' << 8) + 'C')
    test_eq('ABCDEFGH', 0x4142434445464748)
    // A verbatim multi-byte unicode char is its UTF-8 bytes, packed big endian.
    test_eq('⺆', 0xE2BA86)
    // Booleans are just predefined enum values 1 and 0.
    test_eq(true, 1)
    test_eq(false, 0)
    // Identifiers may start with keyword prefixes, contain digits and _.
    let iffy_2 = 1
    let format = 2
    let classy = 3
    let _lead = 4
    test_eq(iffy_2 + format + classy + _lead, 10)

    // Float literals: leading/trailing digit forms and exponents.
    test_eq(.5, 0.5)
    test_eq(1., 1.0)
    test_eq(1.5, 3.0 / 2.0)
    test_eq(1.5e3, 1500.0)
    test_eq(2.5e-2, 0.025)
    test_eq(1.5E2, 150.0)
    test_eq(2.5E-1, 0.25)
    test_eq(2.5e+2, 250.0)
    // An exponent makes a float of a literal without a "." too.
    test_eq(1e5, 100000.0)
    test_eq(1e5, 1.0e5)
    test_eq(2e-3, 0.002)
    test_eq(1E+6, 1000000.0)
    test_eq(0e0, 0.0)
    test_eq(-1e2, -100.0)
    test_eq(1_0e0_2, 1000.0)
    test_eq(1e2.sqrt, 10.0)
    test_true(1e5 is float)
    // In a hex literal, "e" is a digit.
    test_eq(0x1e5, 485)
    // An "e" with a letter after it is not an exponent.
    test_eq(if true: 1else: 2, 1)
    test_eq(if true: 1.5else: 2.5, 1.5)
    // inf, infinity and nan are float literals. They are unsigned like all number
    // literals, so `-inf` is unary minus applied to `inf`, and `a -inf` is `a - inf`.
    test_eq(inf, 1.0 / 0.0)
    test_eq(infinity, inf)
    test_eq(-inf, -1.0 / 0.0)
    test_true(nan != nan)
    let one = 1.0
    test_eq(one -inf, -inf)
    test_eq(one +inf, inf)
    test_eq(one -infinity, -inf)
    // Type arguments and field widths can end immediately before an initializer.
    class LexBox<T>:
        x:T
        bits:int<8>=42
    let box:LexBox<LexBox<int>>=LexBox<LexBox<int>> { LexBox<int> { 5 } }
    test_eq(box.x.x, 5)
    test_eq(box.bits, 42)
    test_true(box.bits>=box.x.x)
    // A field width is an integer literal like any other, as is an attribute's value.
    class LexSerializable:
        attribute serializable = 4_321
        x:int<1_6>
    test_eq(LexSerializable { 5 }.x, 5)
    test_eq(box.bits>>1, 21)
    // "1.e2" is NOT a float literal: a "." followed by an identifier start is
    // parsed as a field/method dereference on the int 1 instead.
    def _inc_int(x:int): return x + 1
    test_eq(1._inc_int(), 2)
    test_eq(1_0._inc_int(), 11)
    def e5(x:int): return x + 5
    test_eq(1.e5, 6)
    // UTF-8 identifiers.
    let ⺆ = 19
    test_eq(⺆ + 1, 20)
    // "1..2" is also not a float: the ".." token makes it a range (in switch).
    let one_in_range = switch 1:
        case 1..2: "in"
        default: "out"
    test_eq(one_in_range, "in")

    // String literal escapes.
    test_eq("\x41\x42", "AB")
    // \u takes exactly 4 hex digits and encodes as UTF-8.
    test_eq("\u2E86", "⺆")
    test_eq("\u0041\u0042", "AB")
    test_eq("\u00E9".length, 2)  // é encodes as 2 UTF-8 bytes.
    // Strings may hold any bytes, including zeros.
    test_eq("a\x00b".length, 3)
    test_eq("a\x00b"[1], 0)
    test_eq("a\u0000b", "a\x00b")
    test_eq('a\u0000b', 0x610062)
    test_eq("a\0b", "a\x00b")
    test_eq("a\0", "a\x00")
    test_eq("\0\0".length, 2)
    test_eq("\0a\n\0\n", "\x00a\n\x00\n")
    test_eq("{1}\0{2}\0", "1\x002\x00")
    test_eq('\0', 0)
    test_eq('a\0b\0', 0x61006200)
    test_eq("""\0""".length, 2)
    test_eq("\n".length, 1)
    test_eq("\n"[0], 10)
    test_eq("\"", "\x22")
    test_eq("\'"[0], 39)  // ' must always be written escaped in strings.
    test_eq("\\"[0], 92)
    // Unicode, as escape or verbatim.
    test_eq("⺆㋇䬈", "⺆㋇䬈")
    // Braces must be escaped in normal strings (2 ways).
    let ib = 42
    test_eq("\{ {ib} \}", "{{ 42 }}")
    // Triple-quoted strings: verbatim, no escapes, no interpolation.
    test_eq("""a"b""", "a\"b")
    test_eq("""a{ib}b""", "a\{ib\}b")
    test_eq("""line1
line2""", "line1\nline2")
    // When starting with a linefeed, the indentation of the first line is
    // stripped from every line.
    test_eq("""
        indented
        lines""", "indented\nlines")

    // A comment separates the function name from its argument like a space.
    test_eq(1, /* mid-expression comment */ 1)  // line comment after.
    def add_one(n): return n + 1
    test_eq(add_one/* gap */2, 3)
    test_eq(add_one/**/(2) * 3, 7)
    test_eq(add_one// gap
(2) * 3, 7)

    // A linefeed after a token that indicates an incomplete expression
    // continues the expression.
    let cont = 1 +
        2 +
        3
    test_eq(cont, 6)
    let contl = 1 == 1 and
        2 == 2
    test_eq(contl, true)
    let contv = [
        1,
        2,
    ]
    test_eq(contv.length, 2)
    // Also inside call argument lists.
    test_eq(max(1,
                2), 2)
    // Arguments and parameters in parentheses may end in a comma, like the elements of a
    // vector or constructor.
    def trailing(
        a:int,
        b = 10,
    ):
        return a + b
    test_eq(trailing(1, 2,), 3)
    test_eq(trailing(1,), 11)
    test_eq(1.trailing(2,), 3)
    test_eq(trailing(
        1,
        trailing(2, 3,),
    ), 6)
    def one_param(x,): return x * 2
    test_eq(one_param(4,), 8)
    test_eq(one_param<int>(4,), 8)
    test_eq(int(4.5,), 4)
    test_eq(bool(1,), true)
    test_eq(max(1, 2,), 2)
    // Function values can follow it, or come before it.
    def apply2(a, b, f): return f(a, b)
    test_eq(apply2(1, 2,): _a + _b, 3)
    test_eq(apply2(1, 2,) x, y: x - y, -1)
    test_eq(apply2(1, 2,) (x:int, y:int,): x * y, 2)
    test_eq(apply2(1, 2, fn(x, y,): x + y,), 3)
    let dyn = fn(x:int,): x + 1
    test_eq(dyn(1,), 2)
    var trailing_sum = 0
    for([ 1, 2 ]) (e:int, i,): trailing_sum += e * i
    for(3) i: trailing_sum += i
    if one_param(1,) == 2: trailing_sum++
    test_eq(trailing_sum, 6)
    class TrailingMethod:
        v = 5
        def add(x, y,): return v + x + y
    test_eq(TrailingMethod {}.add(1, 2,), 8)
    // A leading . on the next line continues the expression (builder style).
    let built = [ 1, 2 ]
        .map(): _ + 1
    test_eq(built.length, 2)
    test_eq(built[0], 2)

lexical_tests()
