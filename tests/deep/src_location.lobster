import std

import .relimport.src_location_other

// src_file() and src_line(), on their own and as default values, where they give the location
// of the call or constructor that left the value out. Lines are relative to a src_line() on a
// line nearby, such that this file can be edited.

def where(file = src_file(), line = src_line()): return "{file}:{line}"

def where_line(line = src_line()): return line

def generic_line<T>(line = src_line()): return line
def method_line<T>(x:int, line = src_line()): return line

struct GenericSite<T>:
    x:T
    line = src_line()

// The location a default is evaluated for carries over to the defaults that leaves out.
def chained(line = where_line()): return line
def chained_twice(line = chained() + 0): return line
def chained_explicit(line = where_line(src_line())): return line

// Location of the call in the body of this function, not of the call to it.
def not_chained(): return where_line()

def tagged(x, line = src_line()): return "{x}:{line}"

struct SrcLoc:
    file = src_file()
    line = src_line()

class Placed:
    x = 0
    loc = SrcLoc {}

    def at(): return where_line()
    def called(line = src_line()): return line

class PlacedSub : Placed
    def called(line = src_line()): return -line

def where_loc(loc = SrcLoc {}): return loc

def make_placed(p = Placed {}): return p

def make<T>() -> T:
    return T {}

def in_block(f): return f()

// A function value written in a default has a location of its own.
let block_default_line = src_line() + 1
def block_default(line = in_block(): src_line()): return line

def folded_default(line = if src_line() > 0: src_line() * 2 else: "never"): return line

let top_level_line = src_line()
let top_level_where = where_line()

def src_location_tests():
    suite("src_location")
    let here = "src_location.lobster"
    let there = "src_location_other.lobster"

    // On their own.
    test_eq(src_file(), here)
    let a = src_line()
    test_eq(src_line(), a + 1)
    test_eq("{src_line()} {src_file()}", "{a + 2} {here}")
    test_eq(top_level_where, top_level_line + 1)

    // As a default value.
    let b = src_line()
    test_eq(where_line(), b + 1)
    test_eq(where_line(), b + 2)
    test_eq(where_line(1), 1)
    test_eq(where(), "{here}:{b + 4}")
    test_eq("{where_line()}", "{b + 5}")
    test_eq(where("f"), "f:{b + 6}")
    test_eq(not_chained(), not_chained())
    test_neq(not_chained(), src_line())

    // The line of a call that spans several is that of the name of what is called.
    let c = src_line()
    let c1 = tagged(
        "a"
    )
    test_eq(c1, "a:{c + 1}")
    let c2 = "b".tagged
    test_eq(c2, "b:{c + 5}")
    let c3 = "c".tagged()
    test_eq(c3, "c:{c + 7}")
    let generic_at = src_line()
    test_eq(generic_line<
        int>(), generic_at + 1)
    test_eq(0.method_line<
        int>(), generic_at + 3)
    let site = GenericSite<
        int> { 1 }
    test_eq(site.line, generic_at + 5)

    // Chained defaults.
    let d = src_line()
    test_eq(chained(), d + 1)
    test_eq(chained_twice(), d + 2)
    test_eq(chained_explicit(), d + 3)
    test_eq(chained(where_line()), d + 4)

    // From another file, and in it.
    let e = src_line()
    test_eq(other_where(), "{here}:{e + 1}")
    test_eq(other_own(), "{there}:5")
    test_eq(other_calls_back(), "{there}:8")
    test_eq(other_calls_block(): where(), "{here}:{e + 4}")
    // A default in that file may use what is private to it.
    test_eq(other_private_default(), "{here}:{e + 6}")

    // Methods, dynamic dispatch, generics, and function values.
    let f = src_line()
    let placed = Placed {}
    test_eq(placed.called(), f + 2)
    test_eq(placed.at(), placed.at())
    let placeds = [ placed, (PlacedSub {}) ]
    test_seq(map(placeds): _.called(), [ f + 5, -f - 5 ])
    test_eq(tagged(1), "1:{f + 6}")
    test_eq(tagged("s"), "s:{f + 7}")
    let fv = fn(): where_line()
    test_eq(fv(), f + 8)
    test_eq(in_block(): where_line(), f + 10)
    test_eq(in_block(fn(): where_line()), f + 11)
    test_eq(block_default(), block_default_line)
    test_eq(block_default(), block_default_line)

    // Field defaults: the constructor that left out the field.
    let g = src_line()
    test_eq(SrcLoc {}, SrcLoc { file: here, line: g + 1 })
    test_eq(SrcLoc { file: "f" }, SrcLoc { file: "f", line: g + 2 })
    let g1:SrcLoc = {}
    test_eq(g1.line, g + 3)
    test_eq(Placed {}.loc.line, g + 5)
    test_eq(PlacedSub { x: 1 }.loc.line, g + 6)
    test_eq(make_placed().loc.line, g + 7)
    test_eq(where_loc(), SrcLoc { file: here, line: g + 8 })
    test_eq(make<SrcLoc>(), make<SrcLoc>())
    test_neq(make<SrcLoc>().line, src_line())

    // They are constants.
    let h = src_line()
    test_eq(folded_default(), (h + 1) * 2)
    var shadowed = 0
    for(3): shadowed += where_line()
    test_eq(shadowed, (h + 3) * 3)

    guard not vm_compiled_mode()

    // Exact lines, in a program that is not in a file.
    let ret, err = compile_run_code("""
        def where(file = src_file(), line = src_line()): return "{file}:{line}"
        return [
            where(),
            "{src_file()}:{src_line()}"
        ]
        """, [])
    test_eq(err, nil)
    test_eq(ret, "[\"string:3\", \"string:4\"]")

    expect_errors("return src_line(1)", [ "too many arguments for src_line" ])
    expect_errors("return \"a\".src_file()", [ "too many arguments for src_file" ])
    expect_errors("def src_line(): return 1\nreturn src_line()",
                  [ "cannot define function `src_line` with 0 arguments" ])

src_location_tests()
