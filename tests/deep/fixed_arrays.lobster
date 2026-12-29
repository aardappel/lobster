import std
import vec

// Fixed-size arrays `T[N]`: N values of type T stored in line, a struct with elements instead
// of fields. Of a numeric T they do everything a numeric struct does, of any other type they
// can still be indexed and iterated over.

enum FAColor:
    fa_red
    fa_green
    fa_blue

enum FASize:
    fa_size = 3

let fa_n = 2
let fa_alias = fa_n
let fa_table = int[fa_alias * 2 + 1] { 1, 10, 100, 1000, 10000 }

struct FAStruct:
    id:int
    w:float[4]
    c:FAColor[fa_size]

class FAClass:
    before = 1
    w:float[4] = { 0.5 }
    n = int[3] {}
    s:string[2] = { "a", "b" }
    after = 2

struct FAMixed:
    n:int
    s:string
    v:float[3]

struct FAPre

class FAPreHolder:
    ps:FAPre[3]
    vs:[FAPre[2]]

struct FAPre:
    x:int
    y = "s"

class FANode:
    v = 0
    children:FANode?[8] = {}

class FAGrid<T>:
    cells:T[9]

    def at(x:int, y:int):
        return cells[y * 3 + x]
    def put(x:int, y:int, v:T):
        cells[y * 3 + x] = v

class FAFloats = FAGrid<float[2]>

abstract struct FAShape:
    id = 0
struct FACircle : FAShape
    r:float
struct FAPoly : FAShape
    pts:float2[3]
    names:string[2]

def fa_rename(shape:FAShape, i:int):
    var copy = shape
    if copy is FAPoly: copy.names[i] = "renamed"
    return copy

struct FAPacked:
    a:int<8>
    b:int<8>
    c:int[2]

def fa_total(a):
    var t = a[0]
    for(a.length - 1) i:
        t += a[i + 1]
    return t

def fa_scale(a:float[4], s:float) -> float[4]:
    return a * s

def fa_first<T>(a:T[3]) -> T:
    return a[0]

def fa_default<T>():
    return T {}

// Which parts of this exist depends on the size, which is known at compile time.
def fa_fourth_or_last(a):
    if a.length > 3:
        return a[3]
    return a[a.length - 1]

def fa_strings(i:int):
    return string[3] { "s{i}", "s{i + 1}", "s{i + 2}" }

def fa_mixed(i:int):
    return FAMixed { i, "m{i}", { i * 1.0, i + 1.0, i + 2.0 } }

def fa_index_of(a, x):
    for(a) y, i:
        if y == x:
            return i
    return -1

def fa_recurse(a:int[3], n:int) -> int[3]:
    var b = a
    b[n % 3] += n
    return if n: fa_recurse(b, n - 1) else: b

var fa_global = string[2] { "g0", "g1" }

def fa_replace_global():
    fa_global[1] = "replaced"
    return 1

def fa_count(v:[FAPre[5]]):
    return v.length

class FAConst:
    vs:[int][2] = { [ 1 ] }

def fa_const_sum(c:const FAConst):
    var t = c.vs[1][0]
    for(c.vs) v: t += v.length
    return t

def fixed_arrays_tests():
    suite("fixed_arrays")

    // Construction: an initializer per element, one for all of them, or none.
    let a = float[4] { 1.0, 2.0, 3.0, 4.0 }
    test_eq("{a}", "float[4]\{1.0, 2.0, 3.0, 4.0\}")
    test_eq("{int[3] { 7 }}", "int[3]\{7, 7, 7\}")
    test_eq("{int[3] {}}", "int[3]\{0, 0, 0\}")
    test_eq("{float[1] {}}", "float[1]\{0.0\}")
    test_eq("{bool[2] {}}", "bool[2]\{false, false\}")
    test_eq("{FAColor[2] { fa_blue }}", "FAColor[2]\{fa_blue, fa_blue\}")
    test_eq("{string[2] {}}", "string[2]\{\"\", \"\"\}")
    test_eq("{float2[2] { float2_1 }}", "float2[2]\{float2\{1.0, 1.0\}, float2\{1.0, 1.0\}\}")
    let from_context:int[3] = { 4, 5, 6 }
    test_eq(from_context, int[3] { 4, 5, 6 })
    // A single initializer is evaluated once.
    var evaluated = 0
    let count = fn:
        evaluated++
        evaluated
    test_eq(int[5] { count() }, int[5] { 1, 1, 1, 1, 1 })
    test_eq(evaluated, 1)
    // So a reference is shared, while a default is a value per element. In an expression, an
    // array of vectors takes its type from what it is for.
    let shared:[int][2] = { [ 1 ] }
    let apart:[int][2] = {}
    shared[0].push(2)
    apart[0].push(2)
    test_eq("{shared} {apart}", "[int][2]\{[1, 2], [1, 2]\} [int][2]\{[2], []\}")

    // As a value: copied, compared and passed as one.
    var b = a
    b[2] = 10.0
    test_eq(a[2], 3.0)
    test_eq(b[2], 10.0)
    test_true(a != b)
    b[2] = 3.0
    test_true(a == b)
    test_eq(fa_scale(a, 2.0), float[4] { 2.0, 4.0, 6.0, 8.0 })
    test_eq(fa_recurse(int[3] {}, 10), int[3] { 18, 22, 15 })

    // Arithmetic by element.
    test_eq(a + a, float[4] { 2.0, 4.0, 6.0, 8.0 })
    test_eq(a * 2.0, a + a)
    test_eq(1.0 / a, float[4] { 1.0, 0.5, 1.0 / 3.0, 0.25 })
    test_eq(-a, a * -1.0)
    test_eq(int[2] { 7, 8 } % 4, int[2] { 3, 0 })
    test_eq(int[2] { 7, 8 } - int[2] { 1, 2 }, int[2] { 6, 6 })
    b += 1.0
    b *= a
    test_eq(b, float[4] { 2.0, 6.0, 12.0, 20.0 })
    // Comparison too, for any size.
    test_eq(a < 2.5, int[4] { 1, 1, 0, 0 })
    test_eq(int[6] { 1 } >= int[6] { 0, 1, 2, 0, 1, 2 }, int[6] { 1, 1, 0, 1, 1, 0 })

    // Elements as lvalues, with indices known at compile time and not.
    var c = int[4] {}
    for(c.length) i:
        c[i] = i * i
        c[i]++
        c[3 - i] += 10
    c[1] -= 5
    ++c[0]
    test_eq(c, int[4] { 12, 7, 5, 10 })

    // The size is part of the type, and a constant.
    test_eq(a.length, 4)
    test_eq(length(fa_strings(1)), 3)
    evaluated = 0
    let effect = fn:
        evaluated++
        a
    test_eq(effect().length, 4)
    test_eq(evaluated, 1)
    test_eq(fa_table.length, 5)
    test_eq(fa_total(a), 10.0)
    test_eq(fa_total(int[2] { 3, 4 }), 7)
    test_eq(fa_fourth_or_last(int[3] { 1, 2, 3 }), 3)
    test_eq(fa_fourth_or_last(int[5] { 1, 2, 3, 4, 5 }), 4)
    test_eq(fa_first(string[3] { "x", "y", "z" }), "x")
    test_eq(fa_default<int[2]>(), int[2] {})
    test_true(a is float[4])
    var t = 0
    for(5) i: t += fa_table[i]
    test_eq(t, 11111)

    // In a struct, an object and a vector.
    let f = FAStruct { 1, a, { fa_blue, fa_green, fa_red } }
    var g = f
    for(g.w) x, i: g.w[i] = x * i
    g.c[2] = fa_blue
    test_eq("{g}", "FAStruct\{1, float[4]\{0.0, 2.0, 6.0, 12.0\}, FAColor[3]\{fa_blue, fa_green, fa_blue\}\}")
    test_eq(f.w, a)
    let o = FAClass {}
    for(3) i: o.n[i] = i + 1
    for(2) i: o.s[i] += "{i}"
    o.w[3] = 1.5
    test_eq("{o}", "FAClass\{1, float[4]\{0.5, 0.5, 0.5, 1.5\}, int[3]\{1, 2, 3\}, string[2]\{\"a0\", \"b1\"\}, 2\}")
    test_eq(FAClass { w: a }.w[1], 2.0)
    let v = []::float[4]
    v.push(a)
    v.push(float[4] { 1.5 })
    for(v) e, i:
        v[i][i + 1] = 100.0
        v[i][0] += e[3]
    test_eq(v[0], float[4] { 5.0, 100.0, 3.0, 4.0 })
    test_eq(v[1], float[4] { 3.0, 1.5, 100.0, 1.5 })

    // Arrays of arrays: the size written last is that of the outer one.
    var m = float[4][3] {}
    for(3) i: for(4) j: m[i][j] = i * 10.0 + j
    test_eq(m.length, 3)
    test_eq(m[2], float[4] { 20.0, 21.0, 22.0, 23.0 })
    var sum = 0.0
    for(m) row: for(row) x: sum += x
    test_eq(sum, 138.0)
    for(3) i: m[i] = m[i] * 0.0 + i
    test_eq(m[1][3] + m[2][0], 3.0)
    test_eq(fa_const_sum(FAConst {}), 3)
    let points = FAGrid<int2> { { int2 { 1, 2 } } }
    let rows = [ points.cells ]
    for(2) i:
        points.cells[i][i] += 3
        rows[0][i][i] += 4
    test_eq(points.cells[0].x + points.cells[1].y, 9)
    test_eq(rows[0][0].x + rows[0][1].y, 11)

    // Elements of any other type.
    var ms = FAMixed[4] { fa_mixed(0), fa_mixed(1), fa_mixed(2), fa_mixed(3) }
    for(4) i:
        ms[i].n *= 10
        ms[i].s += "!"
        ms[i].v[i % 3] += 0.5
    test_eq(ms[3].s, "m3!")
    test_eq(ms[2].v[2], 4.5)
    for(2) i:
        let old = ms[i]
        ms[i] = ms[3 - i]
        ms[3 - i] = old
    test_eq(ms[0].n + ms[3].s, "30m0!")
    let mixed_grid = FAGrid<FAMixed[2]> { { { fa_mixed(1) } } }
    let mixed_rows = [ mixed_grid.cells ]
    def next(i:int) -> int:
        mixed_rows[0][i][0].n += i
        return 1 - i
    for(2) i:
        mixed_grid.cells[i][1 - i] = fa_mixed(i + 4)
        mixed_grid.cells[i][next(i)].s += "!"
        mixed_rows[0][i][1 - i].v[i + 1] = i + 7.5
        test_eq(mixed_grid.cells[i][1 - i].s, "m{i + 4}!")
        test_eq(mixed_rows[0][i][1 - i].v[i + 1], i + 7.5)
    let fs = float2[3] { float2 { 1.0, 2.0 } }
    test_eq((fs * 2.0)[1], float2 { 2.0, 4.0 })
    let grid = FAGrid<string> { { "." } }
    grid.put(1, 2, "x")
    grid.put(2, 2, grid.at(1, 2) + "y")
    test_eq(grid.at(2, 2) + grid.at(0, 0), "xy.")
    let floats = FAFloats { { float[2] {} } }
    floats.put(1, 1, float[2] { 3.0 })
    test_eq(floats.at(1, 1), float[2] { 3.0 })
    let tree = FANode {}
    tree.children[3] = FANode { v: 5 }
    var found = 0
    for(tree.children) n, i: if n: found = n.v * 10 + i
    test_eq(found, 53)
    // A `let` array can't be written to, what its elements refer to can.
    let nodes = FANode[2] {}
    nodes[1].v = 5
    test_eq(nodes[0].v * 10 + nodes[1].v, 5)
    let pre = FAPreHolder { { FAPre { 1 } }, [] }
    pre.ps[1].x = 5
    pre.vs.push(FAPre[2] { FAPre { 9 } })
    test_eq("{pre}", "FAPreHolder\{FAPre[3]\{FAPre\{1, \"s\"\}, FAPre\{5, \"s\"\}, FAPre\{1, \"s\"\}\}, [FAPre[2]\{FAPre\{9, \"s\"\}, FAPre\{9, \"s\"\}\}]\}")
    test_eq(fa_count([]), 0)
    // Functions that work on anything that can be indexed or iterated over.
    let doubled = map(c): _ * 2
    test_seq(doubled, [ 24, 14, 10, 20 ])

    // A loop is over the array as it was at the start.
    var ss = fa_strings(1)
    var seen = ""
    for(ss) s, i:
        ss[i] = "new{i}"
        ss[2] = "last"
        seen += s
    test_eq(seen, "s1s2s3")
    test_eq("{ss}", "string[3]\{\"new0\", \"new1\", \"last\"\}")
    test_eq(fa_index_of(ss, "new1"), 1)
    test_eq(fa_index_of(ss, "none"), -1)
    var broke = ""
    for(ss) s:
        if s == "new0": continue
        broke += s
        if s == "new1": break
    test_eq(broke, "new1")
    for(2) i: test_eq(fa_strings(i)[i + 1], "s{i * 2 + 1}")

    // What is read from one stays valid when the element is written.
    let held = ss[ss.length - 1]
    ss[2] = "other"
    test_eq(held, "last")
    test_eq(fa_global[fa_replace_global()], "g1")
    test_eq(fa_global[1], "replaced")
    fa_global[fa_replace_global()] = "assigned"
    test_eq(fa_global[1], "assigned")
    var fv = int[3] { 1, 2, 3 }
    let modify = fn i:
        fv[i] = 50
        fv[i] + fv[i + 1]
    test_eq(modify(1), 53)
    test_eq(fv, int[3] { 1, 50, 3 })

    // In structs with a layout of their own.
    let shapes = [ FACircle { r: 2.0 }, FAPoly { pts: { float2_1 }, names: { "a", "b" } } ]::FAShape
    for(2) i:
        let s = shapes[i]
        if s is FAPoly:
            var p = s
            p.pts[i].y = 9.0
            p.names[i] += "!"
            shapes[i] = p
    test_eq("{shapes[1]}", "FAPoly\{0, float2[3]\{float2\{1.0, 1.0\}, float2\{1.0, 9.0\}, float2\{1.0, 1.0\}\}, string[2]\{\"a\", \"b!\"\}\}")
    let circle = fa_rename(shapes[0], 0)
    test_eq(circle, shapes[0])
    let renamed = fa_rename(shapes[1], 1)
    assert renamed is FAPoly
    test_eq(renamed.names[1], "renamed")
    var pk = FAPacked { 1, 2, { 3, 4 } }
    for(2) i:
        pk.a += i
        pk.c[i] += pk.b
    test_eq("{pk}", "FAPacked\{2, 2, int[2]\{5, 6\}\}")

    // They read back from the string they convert to.
    let parsed, perr = parse_data(typeof o, "{o}")
    test_eq(perr, nil)
    test_eq("{parsed}", "{o}")
    let _, merr = parse_data(typeof [FAStruct], "[ FAStruct \{ 1, float[3] \{ 1.0 \} \} ]")
    test_true(merr and merr.find_string("array type float[4] required, float[3] given") >= 0)
    let fbparsed, fberr = flexbuffers_binary_to_value(typeof o, flexbuffers_value_to_binary(o))
    test_eq(fberr, nil)
    test_eq("{fbparsed}", "{o}")

    guard not vm_compiled_mode()

    // The size.
    expect_errors("struct Fits:\n    x:float[64][64]\nreturn 0", [])
    expect_errors("struct Wide:\n    small:int[241]\n    x:int[17][241]\nreturn 0",
                  [ "string(3): error: fixed-size array `int[17][241]` exceeds 4096 inline slots" ])
    expect_errors("struct Pair:\n    x:int\n    y:float\nstruct Wide:\n    x:Pair[128][17]\nreturn 0",
                  [ "exceeds 4096 inline slots" ])
    expect_errors("def make<T>(x:T): return T[256][256][256][256] \{\}\nreturn make(0)",
                  [ "exceeds 4096 inline slots" ])
    expect_errors("let n:float = 2\nreturn int[n] \{\}", [ "array size must be an integer constant" ])
    expect_errors("let a = int[0] \{\}\nreturn a.length", [ "array size must be from 1 to 256, not 0" ])
    expect_errors("let a = int[257] \{\}\nreturn a.length", [ "array size must be from 1 to 256, not 257" ])
    expect_errors("var n = 3\nn++\nlet a = int[n] \{\}\nreturn a.length", [ "array size must be an integer constant" ])
    expect_errors("let a = int[1.5] \{\}\nreturn a.length", [ "array size must be an integer constant" ])
    expect_errors("let a = int[foo] \{\}\nreturn a.length", [ "unknown identifier `foo`" ])
    expect_errors("def f(a:int[]): return a[0]\nreturn 1", [ "array size expected (a vector of `int` is written `[int]`)" ])
    expect_errors("def f() -> void[2]: return 1\nreturn 1", [ "cannot have an array of `void`" ])
    expect_errors("def f(a::int[3]): return a[0]\nreturn 1", [ ":: must be used with a class type" ])
    expect_errors("let a:int[3]? = nil\nreturn 1", [ "value types can\'t be made nilable" ])
    expect_errors("struct S:\n    a:S[2]\nreturn 1", [ "struct `S[2]` cannot be self-referential", "struct `S` cannot be self-referential" ])
    // Construction.
    expect_errors("return int[3] \{ 1, 2 \}", [ "`int[3]` needs 3 initializers (or a single one for all elements), not 2" ])
    expect_errors("return int[1] \{ 1, 2 \}", [ "`int[1]` needs 1 initializers (or a single one for all elements), not 2" ])
    expect_errors("return int[2] \{ 1, \"a\" \}", [ "requires type `int`, got `string`" ])
    expect_errors("struct S:\n    x:int\nreturn int[1] \{ x: 1 \}", [ "type `int[1]` does not have field `x`" ])
    expect_errors("struct S:\n    x:int\nreturn S[1] \{\}", [ "field `x` not initialized" ])
    expect_errors("class C:\n    a:int[3]\nreturn C \{\}", [ "field `a` not initialized" ])
    expect_errors("let a = float[2]\nreturn a", [ "`\{` expected" ])
    // Distinct types.
    expect_errors("let a:int[3] = int[4] \{\}\nreturn a", [ "requires type `int[3]`, got `int[4]`" ])
    expect_errors("let a:int[3] = [ 1, 2, 3 ]\nreturn a", [ "requires type `int[3]`, got `[int]`" ])
    expect_errors("let a:float[3] = float3 \{ 1.0, 2.0, 3.0 \}\nreturn a", [ "requires type `float[3]`, got `float3`" ])
    expect_errors("return int[3] \{\} + int[4] \{\}", [ "can\'t use `+` on `int[3]` and `int[4]`" ])
    expect_errors("return int[3] \{\} + 1.5", [ "can\'t use `+` on `int[3]` and `float`" ])
    // Only for numeric elements.
    expect_errors("let a = string[2] \{\}\nreturn a + a", [ "got `string[2]`" ])
    expect_errors("let a = string[2] \{\}\nreturn a < a", [ "`<` doesn\'t work on `string[2]` and `string[2]`" ])
    // Indexing.
    expect_errors("let a = int[3] \{\}\na[1] = 2\nreturn a", [ "variable a is a constant struct, cannot modify its fields" ])
    expect_errors("let a = int[3] \{\}\nreturn a[3]", [ "index 3 out of range of `int[3]`" ])
    expect_errors("var a = int[3] \{\}\na[-1] = 1\nreturn a", [ "index -1 out of range of `int[3]`" ])
    expect_errors("let a = int[3] \{\}\nreturn a[1.5]", [ "requires type `int/struct of int`, got `float`" ])
    expect_error("let a = int[3] \{\}\nlet i = \"abc\".length\nreturn a[i]", "index 3 out of range 3 of struct")
    expect_error("var a = string[2] \{\}\nlet i = \"abc\".length\na[i - 4] = \"\"\nreturn a", "index -1 out of range 2 of struct")
    expect_error("def f(): return int[3] \{\}\nlet i = \"abc\".length\nreturn f()[i]", "index 3 out of range 3 of struct")
    // An array is part of the object it is a field of, so the vectors in it are as const.
    expect_errors("""
        class C:
            w:float[2] = { 0.5 }
            vs:[int][2] = { [ 1 ] }
            grid:[int][2][2] = { { [ 1 ] } }
        def f(c:const C):
            c.w[0] = 1.0
            c.vs[0].push(1)
            c.vs[1][0] = 1
            c.grid[1][0].push(1)
            for(c.vs) v: v.push(1)
            return c.vs[1][0] + c.vs[0].length
        return f(C {})
        """, [ "cannot modify contents of `c`: its type is `const C`",
               "`push` may modify its 1st argument, but got `const [int]`",
               "cannot modify contents of `c.vs[1]`: its type is `const [int]`",
               "`push` may modify its 1st argument, but got `const [int]`",
               "`push` may modify its 1st argument, but got `const [int]`" ])
    // The element variable of a loop over an array of structs is a copy, as with a vector.
    expect_errors("""
        var a = int2[2] { int2 { 1, 2 } }
        for(a) p: p.x = 5
        for(a) p, i: a[i].x = p.y
        return a
        """, [ "cannot modify `p.x`, loop variable `p` is a copy of an array element: use `a[i].x`" ])

fixed_arrays_tests()
