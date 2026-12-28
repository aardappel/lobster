import std

import .relimport.nstypes

// Calls with a receiver, `x.f()`, find `f` in the namespace the type of `x` is declared in
// when there is no `f` where the call is written that can take it, or only one that does not
// declare a type for `x`. (Other uses of namespaces are tested in misc.lobster and
// modules.lobster.)

namespace shapes

abstract class Shape:
    name = "shape"
    def in_body(): return "in_body {name}"

class Square : Shape
    side = 2

class Pair<T>:
    a:T
    b:T

struct Point:
    x:int
    y:int

enum Kind:
    round
    pointy

def area(s::Shape) -> int: return 0
def area(s::Square) -> int: return side * side
def label(s::Shape): return "label {name}"
def label(s::Shape, extra:string): return "label {name} {extra}"
def grown(s:Square, by = 1): return Square { side: s.side + by }
def make<T>(s:Shape): return T {}
def with_side(s:Square, f): return f(s.side)
def offset(s:Square, p:Point): return s.side + p.x + p.y
def or_none(s:Square?): return if s: s.side else: -1

def sum<T>(p:Pair<T>): return p.a + p.b
def sum_int(p:Pair<int>): return p.a + p.b
def pair_kind(p:Pair<float>): return "float"

def norm(p::Point): return abs(x) + abs(y)
def moved(p:Point, d:Point): return Point { p.x + d.x, p.y + d.y }

def describe(k:Kind): return if k == round: "round" else: "pointy"
def describe(s:Shape): return "a shape"

// Builtins that do not take a class.
def push(s:Square, n:int): s.side += n
def length(s:Square): return s.side * 4

// Names that something else that takes a shape has everywhere: an untyped function in `std`,
// and builtins that take any reference or any int.
def map(p:Point, f): return Point { f(p.x), f(p.y) }
def copy(s:Square): return "copy {s.side}"
def equal(a:Square?, b:Square): return "equal"
def abs(k:Kind): return "abs"
def from_inside():
    let s = Square {}
    return "{s.copy()} {s.equal(s)} {pointy.abs()}"

def kind_of(s:Shape): return "shape"
def visit(s:Square): return "square"
def id_of(s): return "shapes {s.side}"

namespace other

class Tile:
    x = 1

// A subclass of a type in another namespace, which has functions of its own.
class Cube : shapes.Square
    depth = 3

def label(t::Tile): return "tile {x}"
def volume(c::Cube): return side * side * depth
// Overloads of functions that belong to the namespace of the superclass.
def shapes.area(c::Cube) -> int: return side * side * 6

// Functions that hide what the calls below refer to in this namespace: one of a different
// arity, one that does not take the receiver, one that does (which wins), and one hiding a
// method declared in a class body.
def norm(): return -1
def sum(s:string): return s
def pair_kind(p:shapes.Pair<int>): return "int"
def grown(s:string) -> string
def moved(p:shapes.Point, d:shapes.Point): return p
def in_body(a, b): return -1
// These do not declare a type for the receiver.
def kind_of(x): return "anything"
def id_of(x): return "other {x.side}"
def twice(f): return f() + f()
def as_number(x:int): return x
def scale(x): return x * 2
def total(xs): return xs.length

def calls_from_other():
    let s = shapes.Square { side: 3 }
    test_eq(s.area(), 9)
    test_eq(s.label(), "label shape")
    test_eq((Tile {}).label(), "tile 1")
    test_eq((shapes.Point { 1, -2 }).norm(), 3)
    test_eq((shapes.Pair<int> { 1, 2 }).sum(), 3)
    test_eq((shapes.Pair<float> { 1, 2 }).pair_kind(), "float")
    test_eq((shapes.Pair<int> { 1, 2 }).pair_kind(), "int")
    test_eq(s.grown().side, 4)
    test_eq((shapes.Point { 1, 2 }).moved(shapes.Point { 1, 1 }), shapes.Point { 1, 2 })
    test_eq((shapes.Point { 1, 2 }).shapes.moved(shapes.Point { 1, 1 }), shapes.Point { 2, 3 })
    test_eq(s.in_body(), "in_body shape")
    // The function that declares a type for the receiver goes first.
    test_eq(s.kind_of(), "shape")
    test_eq(kind_of(s), "anything")
    test_eq((Tile {}).kind_of(), "anything")
    // When neither does, the one here.
    test_eq(s.id_of(), "other 3")
    // Only for a class, struct or enum: no other type has functions that belong to it.
    test_eq((fn: 3).twice(), 6)
    test_eq((fn: 3).as_number(), 3)
    test_eq(3.scale(), 6)
    test_eq([ 1, 2 ].total(), 2)

namespace

def twice(x:int): return x * -2
def as_number(f): return f()
def scale(x:float): return x * -2.0
def total(xs:[int]): return -1
def visit(x): return "anything"

// Specialized for receivers from two namespaces.
def label_of(x): return x.label()

// Never called, so the type of its receiver is never known.
def never_called(x): return x.volume()

def namespaces_tests():
    suite("namespaces")

    let s = shapes.Square {}
    test_eq(s.in_body(), "in_body shape")
    test_eq(shapes.area(s), 4)
    test_eq(s.shapes.area(), 4)
    test_eq(s.area(), 4)
    // Arity variants, overloads, defaults, and no parentheses.
    test_eq(s.label(), "label shape")
    test_eq(s.label("x"), "label shape x")
    test_eq(s.label, "label shape")
    test_eq(s.grown().side, 3)
    test_eq(s.grown(5).side, 7)
    test_eq(s.grown.grown.side, 4)
    // Explicit type arguments, a function value, and an argument typed from the parameter.
    test_eq(s.make<int>(), 0)
    test_eq(s.make<string>(), "")
    test_eq(s.with_side(): _ * 10, 20)
    test_eq(s.offset({ 3, 4 }), 9)
    // Nilable receivers.
    let ns = if s.side: s else: nil
    test_eq(ns.or_none(), 2)
    test_eq((nil::shapes.Square).or_none(), -1)
    // Generic types.
    test_eq((shapes.Pair<int> { 1, 2 }).sum(), 3)
    test_eq((shapes.Pair<string> { "a", "b" }).sum(), "ab")
    test_eq((shapes.Pair<int> { 1, 2 }).sum_int(), 3)
    // Structs and enums.
    test_eq((shapes.Point { 1, -2 }).norm(), 3)
    test_eq((shapes.Point { 1, 2 }).moved(shapes.Point { 1, 1 }), shapes.Point { 2, 3 })
    test_eq(shapes.pointy.describe(), "pointy")
    test_eq(s.describe(), "a shape")
    // A builtin of this name exists.
    s.push(3)
    test_eq(s.side, 5)
    test_eq(s.length(), 20)
    // An untyped function, or a builtin, that takes the receiver.
    test_eq((shapes.Point { 1, 2 }).map(): _ * 10, shapes.Point { 10, 20 })
    test_seq([ 1, 2 ].map(): _ * 10, [ 10, 20 ])
    test_eq(s.copy(), "copy 5")
    def with_local_map():
        def map(x, f): return "local"
        test_eq((shapes.Point { 1, 2 }).map(): _ + 1, shapes.Point { 2, 3 })
        test_eq(s.map(): _, "local")
    with_local_map()
    // A builtin only yields to a function for the class of the receiver, as it does for a
    // call in the namespace itself.
    test_eq(shapes.from_inside(), "copy 2 true 1")
    test_eq("{s.copy()} {s.equal(s)} {shapes.pointy.abs()}", "copy 5 true 1")

    // The superclass is in another namespace, and dynamic dispatch to overloads for it.
    let c = other.Cube {}
    test_eq(c.volume(), 12)
    test_eq(c.label(), "label shape")
    test_eq(c.area(), 24)
    test_eq(c.in_body(), "in_body shape")
    let all:[shapes.Shape] = [ shapes.Square {}, c ]
    test_seq(map(all): _.area(), [ 4, 24 ])
    test_seq(map(all): _.label(), [ "label shape", "label shape" ])
    // The type of the elements is abstract, so this can only be for its subclasses.
    test_seq(map(all): _.visit(), [ "square", "square" ])

    test_eq(label_of(s), "label shape")
    test_eq(label_of(other.Tile {}), "tile 1")
    other.calls_from_other()

    // From another file.
    let counter = nstypes.Counter {}
    counter.bump()
    counter.bump(5)
    test_eq(counter.n, 6)
    counter.bump_reset()
    test_eq(counter.n, 1)

    guard not vm_compiled_mode()

    // GitHub issue 284: `z.foo(c)` is the method, though `n.foo` hides it, and a plain call
    // still only looks where it is written.
    let ret284a, err284a = compile_run_code("""
        namespace m
        class a:
            def foo(c:string): return c
        namespace n
        def foo(c:string):
            let z = m.a {}
            return z.foo(c)
        return foo("0")
        """, [])
    test_eq(err284a, nil)
    test_eq(ret284a, "0")
    expect_error("""
        def foo(c:string): print(c)
        namespace n
        def foo(c:int): foo("{c}")
        foo(0)
        """, "`n.foo` (1st argument) requires type `int`, got `string`")
    let ret284b, err284b = compile_run_code("""
        def foo(c:string): return c
        namespace n
        def foo(c:int): return "{c}".foo()
        return foo(0)
        """, [])
    test_eq(err284b, nil)
    test_eq(ret284b, "0")

    let nstypes = "namespace ns\nclass T:\n    v = 1\nclass U:\n    w = 1\n" +
                  "def frob(t:T, i:int): return i\ndef onlyu(u:U): return 1\n" +
                  "def w(t:T, i:int): return i\ndef needs(t:T): return t.v\nnamespace\n" +
                  "let t = ns.T \{\}\n"
    // A plain call does not look at the type of its argument.
    expect_error(nstypes + "return frob(t, 1)", "unknown field/function reference `frob`")
    expect_error(nstypes + "return t.nothere()", "unknown field/function reference `nothere`")
    // What is found but cannot take the call explains the error.
    expect_error(nstypes + "return t.frob()", "declared: ns.frob(t:ns.T, i:int)")
    expect_error(nstypes + "return t.onlyu()",
                 "`ns.onlyu` (1st argument) requires type `ns.U`, got `ns.T`")
    expect_error(nstypes + "let n = if t.v: t else: nil\nreturn n.needs()",
                 "`ns.needs` (1st argument) requires type `ns.T`, got `ns.T?`")
    // Unless it is the name of a field, without parentheses.
    expect_error(nstypes + "return t.w", "type `ns.T` does not have field `w`")
    // Other types have no namespace, also not vectors of a type that does.
    expect_error(nstypes + "return [ t ].needs()", "unknown field/function reference `needs`")
    // Nothing more to say about a receiver that is an error.
    expect_errors(nstypes + "return t.nope.needs()",
                  [ "unknown field/function reference `nope`" ])
    expect_error(nstypes + "def outer():\n    def ns.hidden(x:ns.T): return 1\n    return 0\n" +
                 "return t.hidden()", "unknown field/function reference `hidden`")
    // Functions in different namespaces are not overloads of each other.
    let nsdispatch = "namespace a\nabstract class A:\n    v = 1\ndef f(x:A): return 1\n" +
                     "namespace b\nclass B : a.A\n    w = 1\ndef f(x:B): return 2\nnamespace\n" +
                     "let xs:[a.A] = [ b.B \{\} ]\n"
    expect_error(nsdispatch + "return xs[0].f()",
                 "call to `a.f` on `a.A` does not dispatch to `b.f` for its subclass `b.B`")
    let qualret, qualerr = compile_run_code(nsdispatch + "return a.f(xs[0])", [])
    test_eq(qualerr, nil)
    test_eq(qualret, "1")
    // Private functions stay private.
    let dir = if read_file("deep/namespaces.lobster"): "deep" else: "."
    expect_error("import from \"{dir}\"\nimport relimport.nstypes\n" +
                 "(nstypes.Counter \{\}).reset()",
                 "call to (partially) private function `nstypes.reset`")

namespaces_tests()
