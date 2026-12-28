import std
import dictionary

// `const`: a vector or object whose contents can't be written thru the value that has the type.

class CBase:
    x = 0
    xs = []::int
    next:CBase? = nil
    def get(): return x
    def set(n:int): x = n
    def twice(): return get() * 2

class CSub : CBase
    y = 1
    def get(): return x + y

class CHolder:
    ro:const [int]
    rw:[int]
    opt:[int]? = [ 1 ]

struct CPair:
    a = 1
    b = 2

const cglobal = [ 1, 2, 3 ]
const cpredecl:[int]

def cpredecl_first(): return cpredecl[0]

const cpredecl:[int] = [ 4 ]

// Declared const, whatever it is passed.
def csum(xs:const [int]) -> int:
    var total = 0
    for(xs) x: total += x
    return total

// Not declared const, so as const as what it is passed.
def cfirst(xs:[int]): return xs[0]
def cid(xs): return xs
def cid_typed(xs:[int]) -> [int]: return xs
def cpush(xs, x): xs.push(x)
def crec(xs:const [int], i:int) -> int:
    return if i < xs.length: xs[i] + crec(xs, i + 1) else: 0
def crec_generic<T>(xs:const [T], i:int) -> int:
    return if i < xs.length: 1 + crec_generic(xs, i + 1) else: 0
def crec_nil(b:const CBase?) -> int:
    return if b: crec_nil(b.next) + b.x else: 1

def cbases(bs:const [CBase]): return sum(map(bs): _.get())
def cbases_len(bs:[CBase]): return bs.length
def cget(b:const CBase): return b.get()
def cderived(b:const CBase): return if b is CSub: b.y else: 0
def cswitch(b:const CBase):
    return switch b:
        case CSub: b.y + 10
        case CBase: b.x

def coverload(b:const CBase): return "base"
def coverload(xs:[int]): return "ints"
def coverload(s:string): return "string"

def cfuntype(xs:const [int]) -> int
def ccall(f:cfuntype): return f([ 5, 6 ])

def cfreevar() [cfv:const [int]]: return cfv.length
def cfreevar_caller(cfv:[int]):
    cfv.push(1)
    return cfreevar()

def cgrid(g:const [[int]]): return sum(map(g): sum(_))
def cgrid_rows(g): return map(g): _.length
def cgrid_first<T>(g:[T]):
    let row:T = g[0]
    return row
def cgrid_bases(g:const [[CBase]]): return g[0][0].x
def coverload_grid(g:[[int]]): return "grid"
def coverload_grid(g:[int]): return "row"
def copt(h:const CHolder): return if h.opt: h.opt[0] else: 0
def cdict_get(d:const dictionary<string, int>): return d.get("a", -1)

def constness_tests():
    suite("constness")

    // Reading, thru operators, loops, functions and builtins that don't modify.
    let ints = [ 1, 2, 3 ]
    test_eq(csum(ints), 6)
    test_eq(csum(cglobal), 6)
    test_eq(csum([ 4, 5 ]), 9)
    test_eq(cfirst(ints) + cfirst(cglobal), 2)
    test_eq(crec(ints, 0) + crec(cglobal, 1), 11)
    test_eq(crec_generic([ "a", "b" ], 0) + crec_generic(cglobal, 0), 5)
    test_eq(crec_nil(CBase { x: 3 }) + crec_nil(nil), 5)
    test_eq(cpredecl_first(), 4)
    test_eq(cglobal.length, 3)
    test_eq(cglobal.top, 3)
    test_eq("{cglobal}", "[1, 2, 3]")
    test_true(equal(cglobal, ints) and equal(ints, cglobal))
    test_true(cglobal == cglobal and cglobal != ints and ints != cglobal)
    test_seq((map(cglobal): _ * 2), [ 2, 4, 6 ])
    test_seq((filter(cglobal): _ > 1), [ 2, 3 ])
    test_eq((fold(cglobal, 0): _a + _b), 6)
    test_eq((ccall() xs: xs[1]), 6)
    test_eq((ccall() (xs:[int]): xs[0]), 5)
    test_eq(cfreevar_caller([ 1 ]), 2)
    def nested_free() [items:[const CBase]]: return items[0].get()
    def nested_caller(items:[const CBase]): return nested_free()
    test_eq(nested_caller([ CBase { x: 8 } ]), 8)

    // What gets made from a const value is new, so isn't const.
    let copied = cglobal.copy()
    copied.push(4)
    let sliced = cglobal.slice(0, 1)
    sliced.push(5)
    let appended = cglobal.append(cglobal)
    appended.push(6)
    let mixed = [ 0 ].append(cglobal)
    mixed.push(7)
    test_eq(copied.length + sliced.length + appended.length + mixed.length, 4 + 2 + 7 + 5)
    test_eq(cglobal.length, 3)

    // A function returns a parameter as const as it is passed.
    cid(ints).push(4)
    cid_typed(ints).push(5)
    cpush(ints, 6)
    test_eq(ints.length, 6)
    test_eq(cid(cglobal).length + cid_typed(cglobal).length, 6)

    // `const` declares a variable that can't be reassigned either, `var x:const T` one that can.
    const five = 5
    const pair = CPair {}
    test_eq(five + pair.b, 7)
    var cursor:const [int] = cglobal
    cursor = [ 7 ]
    test_eq(cursor[0], 7)
    const c1, n1 = [ 8 ], 9
    test_eq(c1[0] + n1, 17)
    if const some = CBase { next: CBase { x: 2 } }.next: test_eq(some.x, 2)
    else: fail("no next")

    // Fields and elements.
    let holder = CHolder { cglobal, [ 1 ] }
    holder.ro = [ 9 ]
    holder.rw[0] = 2
    test_eq(holder.ro[0] + holder.rw[0], 11)
    const base = CBase { x: 7 }
    let cbs = []::const CBase
    cbs.push(base)
    cbs.push(CSub {})
    test_eq(cbs[0].get() + cbs[1].get(), 8)
    cbs.remove_obj(base)
    test_eq(cbs.length, 1)
    let dict = dictionary<string, const CBase>(8)
    dict.set("a", base)
    dict.set("b", CBase {})
    test_eq(dict.get("a", base).x, 7)

    // Objects referred to by the contents of a const value are not const.
    const outer = [ CBase {} ]
    outer[0].x = 3
    test_eq(outer[0].x, 3)
    const linked = CBase { next: CBase {} }
    let linked_next = linked.next
    if linked_next: linked_next.x = 4
    test_eq(crec_nil(linked), 5)

    // Vectors in it are.
    let crows = [ [ 1 ], [ 2, 3 ] ]
    const crows_const = crows
    test_eq(cgrid(crows) + cgrid(crows_const) + cgrid([ [ 4 ] ]), 16)
    test_seq(cgrid_rows(crows_const), cgrid_rows(crows))
    test_eq(cgrid_first(crows_const)[0] + cgrid_first(crows)[0], 2)
    test_eq(coverload_grid(crows_const) + coverload_grid(crows_const[1]), "gridrow")
    test_true(crows_const.top() == crows[1])
    let crows_copy = crows_const.copy()
    crows_copy.push([])
    test_eq(crows_copy.length + crows.length, 5)
    test_eq(cgrid([ cglobal ]), 6)
    let saved = []::const [int]
    saved.append_into(crows_const)
    test_seq(saved[0], [ 1 ])
    test_eq(copt(holder), 1)
    let counts = dictionary<string, int>(8)
    counts.set("a", 5)
    test_eq(cdict_get(counts), 5)

    // Vectors that can't be written may have elements of a subtype.
    let subs = [ CSub {}, CSub { x: 1 } ]
    test_eq(cbases(subs), 3)
    const csubs = subs
    test_eq(cbases_len(csubs), 2)
    let as_bases:const [CBase] = subs
    test_eq(as_bases[1].x, 1)
    test_eq(cgrid_bases([ subs ]), 0)

    // Methods, dispatch, promotions, overloads and type tests.
    test_eq(base.twice(), 14)
    test_eq(cget(CSub { x: 1 }) + cget(CBase { x: 1 }), 3)
    test_eq(cderived(CSub {}) + cderived(CBase {}), 1)
    test_eq(cswitch(CSub {}) + cswitch(CBase { x: 1 }), 12)
    const csub = CSub {}
    test_eq(coverload(base) + coverload(csub) + coverload(cglobal) + coverload(ints) + coverload(""),
            "basebaseintsintsstring")
    test_true(typeof cglobal == typeof [int] and typeof base == typeof CBase)
    test_true(base == base and base != csub and csub != base)

    guard not vm_compiled_mode()

    let decls = """
        import std
        class A:
            x = 0
            xs = []::int
            next:A? = nil
            def get(): return x
            def inc(): x++
        class B : A
            y = 0
        class C:
            a = 0
            def get():
                member z = 1
                return z
            def frame():
                member_frame z2 = 1
                return z2
        struct S:
            n = 0
        class H:
            s = S {}
            v:[int]
        const g = [ 1 ]
        const a = A {}
        """
    def errs(code:string, expect:[string]):
        expect_errors(decls + "\n" + code + "\nreturn 0", expect)
    def err(code:string, expect:string): errs(code, [ expect ])

    // Writes to the contents of a const value.
    err("g[0] = 1", "cannot modify contents of `g`: its type is `const [int]`")
    err("g[0] += 1", "cannot modify contents of `g`")
    err("g[0]++", "cannot modify contents of `g`")
    err("a.x = 1", "cannot modify contents of `a`: its type is `const A`")
    err("var n = 0\nn, a.x = 1, 2\nprint n", "cannot modify contents of `a`")
    err("[ a ][0].x = 1", "cannot modify contents of a value: its type is `const A`")
    err("g = [ 2 ]", "variable g is constant")
    err("let c:const A? = a\nif c: c.x = 1", "cannot modify contents of `c`")
    err("var c:const A? = nil\nc = A \{\}\nc.x = 1", "cannot modify contents of `c`")
    err("def f(c:const A): if c is B: c.y = 1\nf(B \{\})", "cannot modify contents of `c`")
    err("def f(c:const A):\n    switch c:\n        case B: c.y = 1\n        case A: print 1\nf(B \{\})",
        "cannot modify contents of `c`")
    // Structs are part of what holds them, a copy of one is not.
    err("const v = [ S \{\} ]\nvar s = v[0]\ns.n = 1\nv[0].n = 1", "cannot modify contents of `v`")
    err("const h = H \{ v: [] \}\nh.s.n = 1", "cannot modify contents of `h`")
    err("def f(m:[const [int]]): m[int2 \{ 0, 0 \}] = 1\nf([ g ])", "cannot modify contents of a vector in `m`")
    // So are vectors, however deep.
    err("const h = H \{ v: [ 1 ] \}\nh.v.push(2)", "`push` may modify its 1st argument, but got `const [int]`")
    err("const h = H \{ v: [ 1 ] \}\nh.v[0] = 2", "cannot modify contents of `h.v`: its type is `const [int]`")
    err("def f(m:const [[int]]): m[0][0] = 1\nf([ [ 1 ] ])", "cannot modify contents of `m[0]`: its type is `const [int]`")
    err("def f(m:const [[int]]): m[int2 \{ 0, 0 \}] = 1\nf([ [ 1 ] ])", "contents of a vector in `m`: its type is `const [int]`")
    err("def f(m:const [[int]]): for(m) r: r.push(1)\nf([ [ 1 ] ])", "`push` may modify")
    err("const m = [ [ 1 ] ]\nm.copy()[0].push(1)", "`push` may modify")
    err("const m = [ [ 1 ] ]\nm.top().push(1)", "`push` may modify")
    // Builtins say which arguments they only read.
    err("g.push(1)", "`push` may modify its 1st argument, but got `const [int]`")
    err("g.append_into([ 2 ])", "`append_into` may modify its 1st argument")

    // Reported in the function that writes, called with something const.
    expect_error_context(decls + "\ndef f(xs, n): xs.push(n)\nf([ 1 ], 1)\nf(g, 1)\nreturn 0",
                         [ "`push` may modify its 1st argument", "f(xs:const [int], n:int)" ])
    err("def f(xs:[int]): xs[0] = 1\nf([ 1 ])\nf(g)", "cannot modify contents of `xs`")
    err("a.inc()", "cannot modify contents of `this`")
    err("const c = C \{\}\nprint c.get()\nprint c.frame()", "cannot modify contents of `this`")
    err("def f(): g.push(1)\nf()", "`push` may modify")
    err("def f(xs):\n    let h = fn: xs.push(1)\n    h()\nf([ 1 ])\nf(g)", "`push` may modify")
    err("def f() [xs:const [int]]: xs.push(1)\ndef k(xs:[int]): f()\nk([ 1 ])", "`push` may modify")
    err("def ft(xs:const [int]) -> void\ndef k(f:ft): f([ 1 ])\nk() xs: xs.push(1)",
        "`push` may modify")
    err("def get(b:B):\n    b.y = 1\n    return 1\na.get()\nlet m:const A = B \{\}\nm.get()",
        "cannot modify contents of `b`")

    // What is const stays const.
    err("const rows = [ [ 1 ] ]\nlet dst = []::[int]\ndst.append_into(rows)",
        "requires type `[int]`, got `const [int]`")
    err("def store() [xs:const [int]]: xs = g\ndef k():\n    var xs = [ 1 ]\n    store()\nk()",
        "requires type `[int]`, got `const [int]`")
    err("def store() [xs]: xs = [ 2 ]\ndef k():\n    const xs = [ 1 ]\n    store()\nk()",
        "variable xs is constant")
    err("""
        def ft(xs:const [int]) -> int
        def k(f:ft): return f(g)
        let add = fn(xs:[int]):
            xs.push(1)
            xs.length
        print add([ 1 ])
        print k(add)
        """, "requires type `ft(xs:const [int]) -> int`")
    err("let v:[int] = g", "`definition` (initializer argument) requires type `[int]`, got `const [int]`")
    err("H \{ v: g \}", "requires type `[int]`, got `const [int]`")
    err("let v = [ A \{\} ]\nv.push(a)", "requires type `A`, got `const A`")
    err("let v = [ a, A \{\} ]\nv[1].x = 1", "cannot modify contents of `v[1]`")
    err("let v = if g.length: g else: [ 2 ]\nv.push(1)", "`push` may modify")
    err("def f(xs:[int]) -> [int]: return xs\nf([ 1 ]).push(1)\nf(g).push(1)", "`push` may modify")
    err("def f(xs:[int], n:int) -> [int]:\n    if n: f(xs, n - 1).push(1)\n    return xs\nf(g, 1)",
        "requires type `[int]`, got `const [int]`")
    err("def ft(xs:[int]) -> int\ndef k(f:ft): return f(g)\nk(): _[0]",
        "requires type `[int]`, got `const [int]`")
    // A vector that can be written has elements of exactly its type.
    err("let v = [ A \{\} ]\nlet w:[const A] = v", "requires type `[const A]`, got `[A]`")
    err("def f(bs:[A]): return bs.length\nf([ B \{\} ])\nlet bs = [ B \{\} ]\nf(bs)",
        "requires type `[A]`, got `[B]`")

    // Where it can be written.
    err("def f(n:const int): return n", "`const` only applies to class and vector types, not `int`")
    err("def f(s:const string): return s", "`const` only applies to class and vector types")
    err("def f(s:const S): return s", "`const` only applies to class and vector types, not `S`")
    err("def f(s:const const A): return s", "illegal type syntax: `const`")
    errs("let const = 1", [ "`identifier` expected, found `const`", "missing declaration" ])
    err("let q:[int]\nconst q:[int] = [ 1 ]\nprint q", "let/var/const doesn\'t match pre-declaration")

constness_tests()
