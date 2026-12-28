import std
import .test_helpers
import .errors
import .relimport.fields_private

// for_fields, map_fields, update_fields and compile_error: calling a block per field of a class
// or struct, specialized for the type of the field, and refusing types at compile time.

enum DFKind:
    df_plain
    df_fancy

struct DFPos:
    x = 1.0
    y = 2.0

class DFBase:
    id = 7

class DFAll : DFBase
    count = 1
    scale = 2.5
    name = "nm"
    on = true
    kind = df_fancy
    pos = DFPos {}
    list = [ 1, 2 ]
    note:string? = nil
    base:DFBase? = nil

class DFSub : DFBase
    extra = "x"

struct DFGen<T>:
    val:T
    num = 1

struct DFNarrow:
    a:int<8> = 1
    b:float<32> = 0.5
    c = 2

class DFTree:
    val = 1
    left:DFTree? = nil
    right:DFTree? = nil

class DFEmpty:
    def nothing(): return 0

class DFMember:
    a = 1
    b = 2
    def hit():
        member hits = 0
        hits++
        return hits
    def frame():
        member_frame fr = 0
        fr++
        return fr
    def own_sum():
        var sum = 0
        for_fields(this): sum += _
        return sum

// The type of each field picks the branch, the others are not typechecked for it.
def df_describe(x):
    let parts = []::string
    for_fields(x) v, name, i:
        if v is bool: parts.push("{i} bool {name} {not v}")
        elif v is DFKind: parts.push("{i} kind {name} {v}")
        elif v is int: parts.push("{i} int {name} {v + 1}")
        elif v is float: parts.push("{i} float {name} {v * 2.0}")
        elif v is string: parts.push("{i} string {name} {v.length}")
        elif v is DFPos: parts.push("{i} pos {name} {v.x + v.y}")
        elif v is [int]: parts.push("{i} ints {name} {sum(v)}")
        else: parts.push("{i} ref {name} {if v: "some" else: "none"}")
    return parts.concat_string(", ")

def df_find(x, what:int) -> string:
    for_fields(x) v, name:
        if v is int:
            if v == what: return name
    return "none"

def df_any_string(xs, s:string):
    for(xs) x:
        for_fields(x) v:
            if v is string:
                if v == s: return true
    return false

def df_json(x) -> string:
    if x is int or x is float or x is bool: return "{x}"
    elif x is string or x is DFKind: return "\"{x}\""
    elif x is [int] or x is [DFPos]: return "[" + concat_string(map(x): df_json(_), ",") + "]"
    elif x is DFTree: return df_json_fields(x)
    elif x is DFTree?: return if x: df_json_fields(x) else: "null"
    else: return df_json_fields(x)

def df_json_fields(x) -> string:
    var s = ""
    for_fields(x) v, name, i:
        if i: s += ","
        s += "\"{name}\":" + df_json(v)
    return "\{" + s + "\}"

class DFDoc:
    title = "t"
    kind = df_plain
    at = DFPos {}
    path = [ DFPos {}, DFPos { x: 3.0 } ]
    nums = [ 1, 2 ]
    ok = false
    tree:DFTree? = DFTree { val: 3, left: DFTree {} }

def df_count(n) -> int:
    var total = 0
    for_fields(n) v:
        if v is int: total += v
        elif v: total += df_count(v)
    return total

def df_only_numbers(x) -> float:
    var total = 0.0
    for_fields(x) v:
        if v is int or v is float: total += v
        else: compile_error("df_only_numbers needs fields that are numbers")
    return total

def df_int_fun(x:int) -> void

def df_scaled<T>(x:T, by:float) -> T:
    return map_fields(x) v: if v is float: v * by else: v

def df_bumped(x):
    return map_fields(x) v, name, i:
        if v is int: v + i
        elif v is string: v + name
        elif v is DFPos: df_scaled(v, 10.0)
        else: v

class DFMapDefault:
    pos = map_fields(DFPos {}) v: v + 0.5

def df_blend(a, b, f:float):
    return map_fields(a, b) x, y: x + (y - x) * f

def df_equal(a, b) -> bool:
    for_fields(a, b) x, y:
        let same = if x is DFPos: df_equal(x, y) elif x is [int]: equal(x, y) else: x == y
        if not same: return false
    return true

def df_redact(x) -> string:
    update_fields(x) v, name:
        if v is string:
            if v == "stop": return name
            "*"
        else: v
    return "done"

def df_checked(x) -> string:
    let r = map_fields(x) v, name:
        if v < 0.0: return "negative {name}"
        v
    return "{r}"

def fields_tests():
    suite("fields")

    // Inherited fields first, each at its own type.
    test_eq(df_describe(DFAll {}),
            "0 int id 8, 1 int count 2, 2 float scale 5.0, 3 string name 2, 4 bool on false, " +
            "5 kind kind df_fancy, 6 pos pos 3.0, 7 ints list 3, 8 ref note none, 9 ref base none")
    // The same function over another type.
    test_eq(df_describe(DFPos {}), "0 float x 2.0, 1 float y 4.0")
    test_eq(df_describe(DFNarrow { a: 200 }), "0 int a -55, 1 float b 1.0, 2 int c 3")
    test_eq(df_describe(DFGen<string> { "abc" }), "0 string val 3, 1 int num 2")

    // Only the parameters a block needs, or implicit ones, in all call forms.
    var sum = 0.0
    for_fields(DFPos {}): sum += _
    for_fields(DFPos {}) v: sum += v
    DFPos {}.for_fields() v, _n: sum += v
    test_eq(sum, 9.0)

    // The value to iterate is evaluated once.
    var evals = 0
    def df_make():
        evals++
        return DFPos {}
    for_fields(df_make()): sum += _
    test_eq(evals, 1)

    // A return leaves the function the block is in.
    test_eq(df_find(DFAll {}, 7), "id")
    test_eq(df_find(DFAll {}, 1), "count")
    test_eq(df_find(DFAll {}, 9), "none")
    test_true(df_any_string([ DFSub {}, DFSub { extra: "y" } ], "y"))
    test_true(not df_any_string([ DFSub {}, DFSub { extra: "y" } ], "z"))

    // Recursion written by the user, over nested and over recursive types.
    test_eq(df_json(DFDoc {}),
            "\{\"title\":\"t\",\"kind\":\"df_plain\",\"at\":\{\"x\":1.0,\"y\":2.0\}," +
            "\"path\":[\{\"x\":1.0,\"y\":2.0\},\{\"x\":3.0,\"y\":2.0\}],\"nums\":[1,2]," +
            "\"ok\":false,\"tree\":\{\"val\":3,\"left\":\{\"val\":1," +
            "\"left\":null,\"right\":null\},\"right\":null\}\}")
    test_eq(df_count(DFTree { left: DFTree {}, right: DFTree { val: 5, left: DFTree {} } }), 8)

    // The fields are those of the static type.
    let base:DFBase = DFSub {}
    test_eq(df_describe(base), "0 int id 8")
    if base is DFSub: test_eq(df_describe(base), "0 int id 8, 1 string extra 1")

    // No fields, no calls.
    for_fields(DFEmpty {}) v: fail("field {v}")

    // What a `member` declares is not a field to anything but its method.
    let mem = DFMember {}
    mem.hit()
    mem.hit()
    mem.frame()
    test_eq(df_describe(mem), "0 int a 2, 1 int b 3")
    test_eq(mem.own_sum(), 3)

    // Private fields can be iterated in the file that declares them.
    test_eq(DFPriv {}.priv_names(), "open,closed,")
    test_eq(priv_names_of(DFPriv {}), "open,closed,")

    // Function values that arrive in a variable, including of a declared function type.
    var isum = 0
    def df_each(x, fun): for_fields(x, fun)
    df_each(int3 { 1, 2, 3 }) v, name:
        if name != "y": isum += v
    test_eq(isum, 4)
    def df_each_int(x, fun:df_int_fun): for_fields(x, fun)
    df_each_int(int2 { 10, 20 }, fn x: isum += x)
    test_eq(isum, 34)

    // Writes to the object, or to the variable it came from, while iterating: a field has the
    // value it has when its turn comes, and a value being visited stays alive.
    var o = DFAll {}
    let seen = []::string
    for_fields(o) v, name:
        if name == "count":
            o.scale = 9.5
            o.name = "changed"
        if name == "name":
            o.name = "again"
            seen.push("{v}")
        if name == "scale": seen.push("{v}")
        if name == "list": o = DFAll { count: 100 }
        if name == "pos": o.list = []
        if name == "note": seen.push("{o.count}")
    test_seq(seen, [ "9.5", "changed", "100" ])
    // A struct is a copy.
    var pos = DFPos {}
    for_fields(pos) v:
        pos.y = 5.0
        sum = v
    test_eq(sum, 2.0)

    // In a loop, and with a loop in the block.
    var n = 0
    for(3) i:
        for_fields(int2 { i, i * 2 }) v:
            for(v):
                if _ == 1: break
                n++
    test_eq(n, 4)

    // map_fields makes a new value out of what its block returns.
    test_eq(df_scaled(DFPos {}, 3.0), DFPos { x: 3.0, y: 6.0 })
    test_eq(df_scaled(float3 { 1.0, 2.0, 3.0 }, 2.0), float3 { 2.0, 4.0, 6.0 })
    let all = DFAll { note: "n" }
    let bumped = df_bumped(all)
    test_eq("{bumped}", "DFAll\{7, 2, 2.5, \"nmname\", true, df_fancy, DFPos\{10.0, 20.0\}, " +
                        "[1, 2], \"nnote\", nil\}")
    test_eq(all.count, 1)
    test_true(bumped.list == all.list)
    // Ints convert like for any constructor, and narrow fields are stored narrow.
    test_eq(map_fields(DFPos {}, fn _v, _n, i: i), DFPos { x: 0.0, y: 1.0 })
    test_eq(map_fields(DFNarrow {}, fn v: if v is int: v + 200 else: v).a, -55)
    // The static type is what gets constructed.
    test_eq(type_string(map_fields(base): _), "DFBase")
    // As an operand, an argument, a field default, and with its value unused.
    test_eq((map_fields(DFPos {}): _ + 1.0).y + (map_fields(DFPos {}): _ + 2.0).x, 6.0)
    test_eq(DFMapDefault {}.pos.y, 2.5)
    evals = 0
    map_fields(df_make()): evals++
    test_eq(evals, 3)
    // A return leaves the enclosing function, not the block.
    test_eq(df_checked(DFPos {}), "DFPos\{1.0, 2.0\}")
    test_eq(df_checked(DFPos { x: 1.0, y: -1.0 }), "negative y")
    // What belongs to a method starts anew, as for any new object.
    let mem2 = map_fields(mem): _ * 10
    test_eq(mem2.a + mem2.b, 30)
    test_eq(mem2.hit(), 1)
    test_eq(mem.hit(), 3)

    // update_fields assigns what its block returns, to the object itself.
    let up = DFAll { base: DFBase {} }
    let uplist, upbase = up.list, up.base
    update_fields(up) v, name, i:
        if v is int: v + i
        elif v is string: v + name
        elif v is DFPos: map_fields(v): _ * 10.0
        elif v is [int]: map(v): _ + 1
        else: v
    test_eq("{up}", "DFAll\{7, 2, 2.5, \"nmname\", true, df_fancy, DFPos\{10.0, 20.0\}, " +
                    "[2, 3], nil, DFBase\{7\}\}")
    test_seq(uplist, [ 1, 2 ])
    test_true(up.base == upbase)
    // A field is assigned before the next one is read, and after what its block does to it.
    let order = DFAll {}
    update_fields(order) v, name:
        if name == "count": order.name = "early"
        if v is string:
            order.name = "gone"
            v + "!"
        else: v
    test_eq(order.name, "early!")
    // Narrow fields, and what a method keeps for itself.
    let hits = mem.hit()
    mem.update_fields(): _ * 2
    test_eq(mem.a + mem.b, 6)
    test_eq(mem.hit(), hits + 1)
    test_eq(df_redact(DFSub { extra: "s" }), "done")
    test_eq(df_redact(DFSub { extra: "stop" }), "extra")

    // Several objects at once.
    test_eq(df_blend(DFPos {}, DFPos { x: 3.0, y: 0.0 }, 0.5), DFPos { x: 2.0, y: 1.0 })
    test_true(df_equal(DFAll {}, DFAll {}))
    test_true(not df_equal(DFAll {}, DFAll { on: false }))
    test_true(not df_equal(DFAll {}, DFAll { pos: DFPos { y: 0.0 } }))
    test_true(not df_equal(DFAll {}, DFAll { list: [ 1 ] }))
    let parent = DFAll { name: "parent", scale: 0.25, note: "kept" }
    let child = DFAll { scale: 8.0 }
    update_fields(child, parent, DFAll {}) v, inherited, initial:
        if v == initial: inherited else: v
    test_eq(child.name, "parent")
    test_eq(child.scale, 8.0)
    test_eq(child.note, "kept")
    test_eq(parent.scale, 0.25)
    var names = ""
    for_fields(DFBase {}, DFSub { id: 3 }) x, y, name, i: names += "{x} {y} {name} {i}"
    test_eq(names, "7 3 id 0")

    // An untaken compile_error does nothing.
    test_eq(df_only_numbers(DFNarrow {}), 3.5)
    test_eq(df_only_numbers(DFPos {}), 3.0)
    if 1 is string: compile_error("never")

    guard not vm_compiled_mode()

    let decl = "class A:\n    x = 1\n    s = \"\"\n"
    // A taken one is an error, inside and outside of generic functions.
    expect_error("compile_error(\"top level\")\nreturn 0", "error: top level")
    let need_float = "def half(a):\n    if not (a is float): compile_error(\"needs a float\")\n" +
                     "    return a / 2.0\n"
    let half, halferr = compile_run_code(need_float + "return half(3.0)", [])
    test_eq(halferr, nil)
    test_eq(half, "1.5")
    expect_error(need_float + "return half(\"\")", "error: needs a float")
    expect_error(need_float + "return half(\"\")", "half(a:string)")
    // The error says which field it is about, and how the type got there.
    let only_int = decl + "def f(o):\n    for_fields(o) v:\n" +
                   "        if not (v is int): compile_error(\"only ints\")\n"
    expect_error(only_int + "f(A \{\})\nreturn 0", "error: only ints")
    expect_error(only_int + "f(A \{\})\nreturn 0", "in field `s` of `A`")
    expect_error(only_int + "f(A \{\})\nreturn 0", "f(o:A)")
    // An unreached function is checked when its types are known, this is no different.
    expect_error("def f(x:int): compile_error(\"unused\")\nreturn 0", "error: unused")
    let unused, unusederr = compile_run_code("def f(x): compile_error(\"unused\")\nreturn 0", [])
    test_eq(unusederr, nil)
    test_eq(unused, "0")
    // One that needs an active caller is not an error for having none.
    let env, enverr = compile_run_code(decl + "def g(i:int) -> A: return A \{ x: i \}\n" +
        "def inner():\n    for_fields(g(env_value())) v: print v\n    return 2\n" +
        "def outer():\n    def env_value(): return 1\n    return inner()\n" +
        "return 3", [])
    test_eq(enverr, nil)
    test_eq(env, "3")
    expect_error("let m = \"a\"\ncompile_error(m)\nreturn 0", "must be a string constant")
    expect_error("let m = 1\ncompile_error(\"a\{m\}\")\nreturn 0", "must be a string constant")
    // Misuse of for_fields.
    expect_error("for_fields(1): print _\nreturn 0",
                 "`for_fields` (1st argument) requires type `class/struct`, got `int`")
    expect_error(decl + "var a:A? = nil\na = nil\nfor_fields(a): print _\nreturn 0",
                 "`for_fields` (1st argument) requires type `class/struct`, got `A?`")
    expect_error(decl + "for_fields(A \{\}, 1)\nreturn 0",
                 "`for_fields` (2nd argument) requires type `function`, got `int`")
    expect_error(decl + "for_fields(A \{\}) a, b, c, d: print a\nreturn 0",
                 "but this one has 4 parameters")
    expect_error(decl + "return for_fields(A \{\}): _", "`for_fields` returns 0 values, 1 needed")
    expect_error(decl + "for_fields(A \{\})\nreturn 0", "wrong number of arguments for for_fields")
    expect_error(decl + "return map_fields(1): _", "`map_fields` (1st argument) requires type")
    expect_error(decl + "let a, b = map_fields(A \{\}): _\nreturn 0",
                 "`map_fields` returns 1 values, 2 needed")
    expect_error("abstract class B:\n    x = 1\nclass C : B\n    y = 1\n" +
                 "def f(b:B): return map_fields(b): _\nreturn 0", "cannot instantiate abstract")
    expect_error(decl + "constructor A(i:int): return A \{ x: i \}\n" +
                 "return map_fields(A(1)): _", "only be constructed thru its constructor function")
    let mapped = decl + "return map_fields(A \{\}): 1.5"
    expect_error(mapped, "(1st argument) requires type `int`, got `float`")
    expect_error(mapped, "in field `x` of `A`")
    expect_error("struct S:\n    x = 1\nvar s = S \{\}\nupdate_fields(s): _\nreturn 0",
                 "`update_fields` cannot modify struct `S`")
    expect_error(decl + "update_fields(A \{\}): 1\nreturn 0", "in field `s` of `A`")
    expect_error(decl + "return update_fields(A \{\}): _", "`update_fields` returns 0 values")
    expect_error(decl + "class B:\n    x = 1\nfor_fields(A \{\}, B \{\}) a, b: print a\nreturn 0",
                 "`for_fields` (2nd argument) requires type `A`, got `B`")
    // Another function of this name has to have more parameters, and is then what they call.
    expect_error("def for_fields(a, b): return a + b\nreturn 0", "cannot define function")
    let own, ownerr = compile_run_code("def for_fields(a, b, c): return a + b + c\n" +
                                       "return for_fields(1, 2, 3)", [])
    test_eq(ownerr, nil)
    test_eq(own, "6")
    let many, manyerr = compile_run_code(decl + "def for_fields(a, b, c, d): return a\n" +
        "var total = 0\nfor_fields(A \{\}, A \{\}) x, y: total++\nreturn total", [])
    test_eq(manyerr, nil)
    test_eq(many, "2")
    let custom, customerr = compile_run_code("namespace n\n" + decl +
        "def map_fields(a:A, f): return 7\nnamespace\nreturn (n.A \{\}).map_fields(fn: 0)", [])
    test_eq(customerr, nil)
    test_eq(custom, "7")
    expect_error(decl + "super for_fields(A \{\}): print _", "super must be used on a method")
    // A block that doesn't fit every field.
    expect_error(decl + "for_fields(A \{\}) v: print v * 2\nreturn 0", "in field `s` of `A`")
    expect_error(decl + "def ft(x:int) -> void\nlet f:ft = fn x: print x\n" +
                 "for_fields(A \{\}, f)\nreturn 0", "in field `s` of `A`")
    // Privacy is that of the place that iterates.
    let dir = if read_file("deep/fields.lobster"): "deep" else: "."
    expect_error("import from \"{dir}\"\nimport relimport.fields_private\n" +
                 "for_fields(DFPriv \{\}): print _\nreturn 0", "field `closed` is private")
    expect_error("import from \"{dir}\"\nimport relimport.fields_private\n" +
                 "return map_fields(DFPriv \{\}, fn: 7)", "field `closed` is private")

fields_tests()
