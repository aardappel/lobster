import std
import exception


// `defer`: a body that runs when the block it is written in is left, whichever way.

class DefT:
    a:int
    next:DefT? = nil

struct DefS:
    a:string
    b:string

var def_log = ""

def dlog(s): def_log += s + " "

// The log since the last call.
def dtake():
    let l = def_log
    def_log = ""
    return l

// The wrapper this is all for: it undoes what it did even when `body` never comes back.
var def_depth = 0

def nested(body):
    def_depth++
    defer: def_depth--
    body()

def named(name, body):
    dlog("+" + name)
    defer: dlog("-" + name)
    body()
    dlog("=" + name)

// A callee with a non-local return that stays inside of it.
def def_index(n, xs):
    for(xs.length) i:
        named("i{i}"):
            if xs[i] == n: return i
    return -1

abstract class DefBase:
    def visit(n:int) -> int: return n
class DefQuiet : DefBase
    def visit(n:int) -> int:
        defer: dlog("quiet")
        return n
class DefLoud : DefBase
    def visit(n:int) -> int:
        defer: dlog("loud")
        if n: throw "loud threw"
        dlog("end")
        return n

var def_cur:DefT? = nil

def with_cur(t, body):
    let old = def_cur
    def_cur = t
    defer: def_cur = old
    return body()

def cur_name(): return if def_cur: "{def_cur.a}" else: "none"

def defer_order_tests():
    // Latest first, inner blocks before outer ones, and only what was reached.
    def order(c):
        defer: dlog("a")
        defer:
            dlog("b1")
            dlog("b2")
        if c:
            defer: dlog("c")
            dlog("in")
        dlog("mid")
        if c == 2: return
        defer: dlog("d")
        dlog("end")
    order(0)
    test_eq(dtake(), "mid end d b1 b2 a ")
    order(1)
    test_eq(dtake(), "in c mid end d b1 b2 a ")
    order(2)
    test_eq(dtake(), "in c mid b1 b2 a ")

    // Every branch, a guard's rest of the block, and the cases of a switch are blocks.
    def branches(x):
        if x == 0:
            defer: dlog("if")
            dlog("0")
        elif x == 1:
            defer: dlog("elif")
            dlog("1")
        else:
            defer: dlog("else")
            guard x != 2:
                dlog("exit")
            defer: dlog("guard")
            dlog("2+")
        switch x:
            case 0:
                defer: dlog("case0")
                dlog("s0")
            case 1..2:
                defer: dlog("case1")
                return
            default:
                defer: dlog("default")
                dlog("sd")
        dlog("end")
    for(4) x: branches(x)
    test_eq(dtake(), "0 if s0 case0 end 1 elif case1 exit else case1 2+ guard else sd default end ")

    // A body reads variables as they are at the exit.
    def late():
        var x = 1
        defer: dlog("{x}")
        x = 2
        defer: x *= 10
        x++
    late()
    test_eq(dtake(), "30 ")

    // A body is a block itself, with loops, locals and defers of its own.
    def nest():
        defer:
            defer: dlog("inner")
            for(5) i:
                defer: dlog("i{i}")
                if i == 0: continue
                if i == 2: break
                let sq = "sq{i * i}"
                dlog(sq)
            dlog("body")
        dlog("nest")
    nest()
    test_eq(dtake(), "nest i0 sq1 i1 i2 body inner ")

def defer_loop_tests():
    // The end of every iteration, `continue` and `break`.
    def loops(n):
        for(5) i:
            defer: dlog("d{i}")
            if i == 1: continue
            if i == n: break
            if i == n + 1: return
            dlog("e{i}")
        dlog("end")
    loops(3)
    test_eq(dtake(), "e0 d0 d1 e2 d2 d3 end ")
    loops(-1)
    test_eq(dtake(), "d0 ")
    // Leaving several blocks at once, with `while`, and defers outside of the loop.
    def inner_loop():
        defer: dlog("fun")
        var i = 0
        while true:
            defer: i++
            for(3) j:
                defer: dlog("{i}{j}")
                if j == 1: break
            if i == 1:
                defer: dlog("last")
                return i * 100
        return -1
    test_eq(inner_loop(), 100)
    test_eq(dtake(), "00 01 10 11 last fun ")
    // The iterable of the loop, and what the loop variable refers to, are there still.
    def temps(n):
        for([ DefT { 1 }, DefT { 2 }, DefT { 3 } ]) t, i:
            defer: dlog("t{t.a}")
            if i == n: return t.a * 10
            if i == n + 1: break
        return 0
    test_eq(temps(1), 20)
    test_eq(temps(-1), 0)
    test_eq(dtake(), "t1 t2 t1 ")

def defer_value_tests():
    // The value of a return, or of a block, is computed before the bodies run.
    def ret():
        var v = 1
        defer: v = 5
        return v
    test_eq(ret(), 1)
    def ret2():
        var v = 1
        var xs = [ 1 ]
        defer:
            v = 5
            xs = [ 2 ]
        return v, xs
    let r2v, r2xs = ret2()
    test_eq(r2v, 1)
    test_seq(r2xs, [ 1 ])
    // The returned object is not the variable's anymore by the time that is assigned.
    def ret_owned():
        var t = DefT { 7 }
        defer: t = DefT { 9 }
        return t
    test_eq(ret_owned().a, 7)
    def ret_struct(c):
        var s = DefS { "x{c}", "y" }
        defer: s = DefS { "p", "q" }
        if c: return s
        return DefS { s.b, s.a }
    test_eq(ret_struct(1), DefS { "x1", "y" })
    test_eq(ret_struct(0), DefS { "y", "x0" })
    def blocks(c, given:DefT?):
        var v = 1
        var t = given
        let i = if c:
            defer: v = 100
            v + 1
        else:
            v - 1
        let n = if t:
            // Frees the object the value was a field of.
            defer: t = nil
            t.next
        else:
            nil
        let s = switch i:
            case 2:
                defer: v++
                "two{v}"
            default: "other{v}"
        return "{v} {i} {if n: n.a else: -1} {t} {s}"
    test_eq(blocks(true, DefT { 1, next: DefT { 2 } }), "101 2 2 nil two100")
    test_eq(blocks(false, DefT { 1, next: DefT { 2 } }), "1 0 2 nil other1")
    // An operand that was computed before a block that assigns what it came from.
    def operands(x):
        var v = x
        return v + if x:
            defer: v = 1000
            v * 10
        else:
            v
    test_eq(operands(1), 1 + 10)

    // In an anonymous function, the end of that call of it.
    let f = fn x:
        defer: dlog("lambda{x}")
        x + 1
    test_eq(f(1) + f(2), 5)
    test_eq(dtake(), "lambda1 lambda2 ")
    let mapped = map([ 1, 2 ]) x:
        defer: dlog("map{x}")
        if x == 1: x * 2 else: x * 3
    test_seq(mapped, [ 2, 6 ])
    test_eq(dtake(), "map1 map2 ")

def defer_nonlocal_tests():
    // A return thru a wrapper, or several.
    def through(n):
        nested():
            if n == 1: return "one{def_depth}"
            nested():
                if n == 2: return "two{def_depth}"
                for(3) i:
                    nested():
                        if n == 3 and i == 1: return "three{def_depth}"
                test_eq(def_depth, 2)
            test_eq(def_depth, 1)
        return "none{def_depth}"
    for([ "none0", "one1", "two2", "three3" ]) s, i:
        test_eq(through(i), s)
        test_eq(def_depth, 0)
    def order(c):
        defer: dlog("order")
        named("a"):
            defer: dlog("block")
            named("b"):
                if c: return 1
        return 0
    test_eq(order(false), 0)
    test_eq(dtake(), "+a +b =b -b block =a -a order ")
    test_eq(order(true), 1)
    test_eq(dtake(), "+a +b -b block -a order ")

    // return from, leaving calls of functions as well.
    def target(n):
        defer: dlog("target")
        nested(): middle(n)
        return "end"
    def middle(n):
        defer: dlog("middle")
        nested():
            if n: return "from middle" from target
        dlog("no")
    test_eq(target(0), "end")
    test_eq(dtake(), "no middle target ")
    test_eq(target(1), "from middle")
    test_eq(dtake(), "middle target ")
    test_eq(def_depth, 0)

    // Several values, and the bodies on the way use returns of their own, which are as wide.
    def wide(n):
        def look(k, body):
            defer: dlog("found{def_index(k, [ 5, 6, 7 ])}")
            body()
        look(6):
            look(8):
                if n: return "w", n, 0.5
        return "none", 0, 0.0
    def_log = ""
    let w1, w2, w3 = wide(4)
    test_eq("{w1} {w2} {w3}", "w 4 0.5")
    test_eq(dtake(), "+i0 =i0 -i0 +i1 =i1 -i1 +i2 =i2 -i2 found-1 +i0 =i0 -i0 +i1 -i1 found1 ")

    // A body that goes into the very function that is being returned from.
    def again(n) -> int:
        defer:
            if n: dlog("[{again(n - 1)}]")
        for(3) i:
            nested():
                if i == 1: return n * 10 + i
        return -1
    test_eq(again(2), 21)
    test_eq(dtake(), "[1] [11] ")
    test_eq(def_depth, 0)

    // Out of the middle of an expression, whose operands so far are dropped.
    def cat3(a, b, c): return "{a.a}{b.a}{c.a}"
    def operands(n):
        let t = DefT { 1 }
        def leave(j):
            if j == n: return cur_name() + "ret" from operands
            return DefT { 9 }
        for(3) i:
            defer: dlog("i{i}")
            let s = cat3(DefT { i }, t, with_cur(DefT { 5 + i }): leave(i))
            dlog(s)
        return cur_name()
    test_eq(operands(1), "6ret")
    test_eq(operands(-1), "none")
    test_eq(cur_name(), "none")
    test_eq(dtake(), "019 i0 i1 019 i0 119 i1 219 i2 ")

    // Thru recursion.
    def deep_start():
        return deep(0)
    def deep(n) -> int:
        return with_cur(DefT { n }):
            if n == 3: return n * 100 from deep_start
            deep(n + 1)
    test_eq(deep_start(), 300)
    test_eq(cur_name(), "none")

def defer_exception_tests():
    var caught = ""
    try():
        nested():
            named("n"):
                nested(): throw "x"
    fn e:
        caught = "{e}{def_depth}"
    test_eq(caught, "x0")
    test_eq(dtake(), "+n -n ")
    // A throw thru a dynamic dispatch, whose other implementation never throws.
    def visits(n):
        try():
            for([ DefQuiet {}, DefLoud {} ]::DefBase) o:
                defer: dlog("next")
                o.visit(n)
        fn e:
            dlog("caught")
    visits(0)
    test_eq(dtake(), "quiet next end loud next ")
    visits(1)
    test_eq(dtake(), "quiet next loud next caught ")
    // A body can use exceptions, as long as it catches them.
    def careful(n, body):
        defer:
            try():
                if n: throw "er{n}"
                dlog("fine")
            fn e:
                dlog(e)
        body()
    def use(c):
        careful(0):
            careful(1):
                if c: return "ret"
        return "end"
    test_eq(use(false), "end")
    test_eq(dtake(), "er1 fine ")
    test_eq(use(true), "ret")
    test_eq(dtake(), "er1 fine ")

def defer_narrowing_tests():
    // What nothing assigns is as narrow in the body as where the defer is.
    def narrow(x:DefT?):
        guard x
        defer: dlog("{x.a}")
        let y = x.next
        if y:
            defer: dlog("{y.a}")
            dlog("in")
    narrow(DefT { 1, next: DefT { 2 } })
    test_eq(dtake(), "in 2 1 ")
    // Anything else has to be tested.
    def retest(x:DefT?):
        var y = x
        if y:
            defer:
                if y: dlog("{y.a}") else: dlog("nil")
            dlog("{y.a}!")
            y = y.next
    retest(DefT { 1 })
    retest(DefT { 1, next: DefT { 2 } })
    test_eq(dtake(), "1! nil 1! 2 ")
    // The code after the defer keeps what it knows about a variable the body assigns.
    def keeps():
        def_cur = DefT { 3 }
        defer: def_cur = nil
        return def_cur.a
    test_eq(keeps(), 3)
    test_eq(def_cur, nil)
    // A variable that borrowed what a body assigns.
    def borrows():
        let t = DefT { 1, next: DefT { 2 } }
        let n = t.next
        defer: dlog("{if n: n.a else: -1}")
        defer: t.next = nil
        dlog("{t.next == n}")
    borrows()
    test_eq(dtake(), "true 2 ")

def defer_error_tests():
    guard not vm_compiled_mode()
    let cant = "cannot leave the body of a `defer`"
    expect_error_context("def f():\n    defer:\n        return\n    print 1\nf()", [ "return from `f` " + cant ])
    expect_error_context("def f():\n    defer:\n        return 1 from program\n    print 1\nf()",
                  [ "return from `program` " + cant ])
    expect_error_context("for(3):\n    defer:\n        break\n    print 1", [ "`break` " + cant ])
    expect_error_context("for(3) i:\n    defer:\n        if i: continue\n        print 1\n    print 1",
                  [ "`continue` " + cant ])
    let each = "def each(n, f):\n    for(n) i: f(i)\n"
    // Out of a function value in the body, one passed to the wrapper, and a function it calls.
    expect_error_context(each + "def f():\n    defer:\n        each(3): return\n    print 1\nf()",
                  [ "return from `f` " + cant ])
    expect_error_context("def w(b, fin):\n    defer: fin()\n    b()\ndef f():\n    w(): print 1\n" +
                  "    fn: return\n    print 1\nf()", [ "return from `f` " + cant ])
    let throwing = "import exception\ndef g(c):\n    if c: throw \"x\"\ndef h():\n    g(1)\n    print 1\n" +
                   "def f():\n    defer: h()\n    print 1\n"
    expect_error_context(throwing + "try(): f()", [ "return from `exception_handler` " + cant ])
    // The same when what it calls was typechecked before.
    expect_error_context(throwing + "try():\n    h()\n    f()", [ "return from `exception_handler` " + cant ])
    // A return found only after the body calls the function it is in recursively.
    expect_error_context("def start():\n    r(3)\n    return 0\n" + each +
                  "def r(n) -> int:\n    defer:\n        if n: r(n - 1)\n    each(2) i:\n" +
                  "        if i: return i from start\n    return 1\nstart()",
                  [ "return from `start` " + cant ])
    // Only a statement of a block, not a one-line body.
    expect_error("def f(c):\n    if c: defer: print 1\nf(1)", "illegal start of expression: `defer`")
    expect_error("def f():\n    defer print(1)\nf()", "`:` expected, found `print`")
    expect_error("let defer = 1", "`identifier` expected, found `defer`")

    // The body does not rely on what can have been undone when it runs.
    let tdef = "class T:\n    a:int\n    t:T? = nil\n"
    let nilt = "dereferencing nillable type: `T?`"
    expect_error_context(tdef + "def f(x:T?):\n    var y = x\n    if y:\n        defer: print y.a\n" +
                         "        y = nil\nf(T \{ 1 \})",
                         [ nilt, "`y` is not known to still be non-nil when the `defer` at",
                           "runs, since it can be assigned before then" ])
    expect_error(tdef + "def f(x:T):\n    guard x.t\n    defer: print x.t.a\n    print 1\nf(T \{ 1 \})", nilt)
    // Code after the block, the loop, or the call does not rely on what a body undid.
    let undone = "`y` is no longer known to be non-nil after the assignment to `y`"
    let vary = "var y:T? = T \{ 1 \}\n"
    expect_error_context(tdef + vary + "if y:\n    defer: y = nil\n    y = T \{ 2 \}\nprint y.a",
                         [ nilt, undone ])
    expect_error_context(tdef + vary + "for(3) i:\n    defer: y = nil\n    if i: break\n    return\nprint y.a",
                         [ nilt, undone ])
    expect_error_context(tdef + "def f():\n    " + vary + "    for(2):\n        defer: y = nil\n" +
                         "        print y.a\nf()", [ nilt, undone ])
    let callf = "def g():\n    if y:\n        f(1)\n        print y.a\ng()"
    expect_error_context(tdef + vary + "def f(c):\n    guard c: return 0\n    defer: y = nil\n    return 1\n" +
                         callf, [ nilt, undone ])
    expect_error_context(tdef + vary + "def clear(): y = nil\nclear()\ny = T \{ 3 \}\n" +
                         "def f(c):\n    defer: clear()\n    return c\n" + callf, [ nilt, undone ])
    // A function the body calls that uses a variable the block has yet to declare.
    expect_error("def f():\n    defer: g()\n    let x = 1\n    def g(): print x\n    g()\nf()",
                 "access of `x` before being initialized")

    // The program's own block, which `return from program` leaves as well, but an error doesn't.
    let prog = "var s = \"\"\ndefer: s += \"end\"\ndef f(c):\n    defer: s += \"f\"\n" +
               "    if c: return s from program\n    s += \"r\"\nf(0)\nf(s.length)\nreturn \"no\""
    let pret, perr = compile_run_code(prog, [])
    test_eq(perr, nil)
    test_eq(pret, "rf")
    expect_error("def f(xs):\n    defer: assert false\n    return xs[1]\nreturn f([ 1 ])", "out of range")

def defer_tests():
    suite("defer")
    def_log = ""
    defer_order_tests()
    defer_loop_tests()
    defer_value_tests()
    defer_nonlocal_tests()
    defer_exception_tests()
    defer_narrowing_tests()
    defer_error_tests()

defer_tests()
