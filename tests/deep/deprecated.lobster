import std

// `attribute deprecated`: what is marked with it warns where it is used, and otherwise works
// like without it. Warnings are tested with expect_warnings from test_helpers.

def deprecated_tests():
    suite("deprecated")
    guard not vm_compiled_mode()

    // compile_warnings itself: other warnings, none, and an error.
    expect_warnings("let x = 1\nx == 2\nreturn x", [ "string(2): warning: expression statement" ])
    expect_warnings("return 1", [])
    let warnings, err = compile_warnings("let x = 1\nx == 2\nreturn x.y")
    test_true(err and err.find_string("`y`") >= 0)
    test_true(warnings and warnings.find_string("expression statement") >= 0)

    // With a message, which is a string constant like any other, and without one.
    expect_warnings("""
        def old_name(x):
            attribute deprecated = "use new_name"
            return x
        return old_name(1)
        """, [ "string(4): warning: `old_name` is deprecated: use new_name" ])
    expect_warnings("""
        def old_name(x):
            attribute deprecated = "don\'t, use \"new_name\""
            return x
        return old_name(1)
        """, [ "`old_name` is deprecated: don\'t, use \"new_name\"" ])
    for([ "", " = \"\"" ]) value:
        let text, _ = compile_warnings("def old_name(x):\n    attribute deprecated" + value +
                                       "\n    return x\nreturn old_name(1)")
        test_eq(text, "string(4): warning: `old_name` is deprecated\n")
    expect_warnings("def old():\n    attribute deprecated = \"a\\nb\\rc\\0d\"\n    return 0\nreturn old()",
                    [ "`old` is deprecated: a\\nb\\rc\\0d" ])

    // Nothing warns about a declaration that isn't used, wherever the attribute is in it.
    expect_warnings("""
        def old_name(x):
            let y = x + 1
            if y > 1:
                attribute deprecated
                return 1
            return y
        return 1
        """, [])

    // All forms of call.
    expect_warnings("""
        def old(x):
            attribute deprecated
            return x
        class V:
            x:int
            def get():
                attribute deprecated = "use x"
                return x
            def twice():
                return get() * 2
            def operator+(o:V):
                attribute deprecated
                return V { x + o.x }
            def operator[](i:int):
                attribute deprecated
                return x + i
        class P:
            x:int
        constructor P(a:int, b:int):
            attribute deprecated = "use P \{ x \}"
            return P { a + b }
        namespace ns
        def old_ns():
            attribute deprecated
            return 1
        namespace
        var r = old(1)
        r += 1.old()
        r += 1.old
        r += old 1
        let v = V { 1 }
        r += v.get()
        r += v.get
        r += get(v)
        r += v.twice()
        r += (v + v).x
        r += v[1]
        r += P(1, 2).x
        r += ns.old_ns()
        return r
        """, [ "(27): warning: `old` is deprecated",
               "(28): warning: `old` is deprecated",
               "(29): warning: `old` is deprecated",
               "(30): warning: `old` is deprecated",
               "(32): warning: `get` is deprecated: use x",
               "(33): warning: `get` is deprecated: use x",
               "(34): warning: `get` is deprecated: use x",
               "(10): warning: `get` is deprecated: use x",
               "(36): warning: `operator+` is deprecated",
               "(37): warning: `operator[]` is deprecated",
               "(38): warning: `P` is deprecated: use P \{ x \}",
               "(39): warning: `ns.old_ns` is deprecated" ])

    // A default argument is evaluated by the caller, and is on the line it is declared on.
    expect_warnings("""
        def old():
            attribute deprecated
            return 1
        def f(x = old()): return x
        return f() + f() + f(1)
        """, [ "(4): warning: `old` is deprecated" ])

    // Only the overload that has the attribute, which is named by its signature.
    expect_warnings("""
        def f(x:int): return x
        def f(x:float):
            attribute deprecated = "use g"
            return int(x)
        def f(x:int, y:int): return x + y
        def f(x:int, y:int, z):
            attribute deprecated
            return x + y
        return f(1) + f(1, 2) +
            f(1.0) +
            f(1, 2, 3)
        """, [ "(10): warning: `f(x:float)` is deprecated: use g",
               "(11): warning: `f(x:int, y:int, z)` is deprecated" ])

    // A dynamic dispatch that can reach it, once for all of them, also when an earlier call
    // made the dispatch already. Not a static call of another one.
    expect_warnings("""
        class A:
            def f(x:int): return x
        class B : A
            def f(x:int):
                attribute deprecated = "use g"
                return super f(x) + 1
        class C : A
            def f(x:int):
                attribute deprecated = "use h"
                return x + 2
        class D : A
            def f(x:int): return x + 3
        class E : C
            def g(x:int): return super f(x)
        let xs = [ A {}, B {}, C {}, D {}, E {} ]
        var r = 0
        for(xs) o:
            r += o.f(1)
            r += o.f(2)
        r += D {}.f(1)
        r += E {}.g(1)
        r += E {}.f(1)
        return r
        """, [ "(18): warning: `f(this:B, x:int)` is deprecated: use g",
               "(19): warning: `f(this:B, x:int)` is deprecated: use g",
               "(14): warning: `f(this:C, x:int)` is deprecated: use h",
               "(22): warning: `f(this:C, x:int)` is deprecated: use h" ])

    // Specializations of either side do not repeat it.
    expect_warnings("""
        def old(x):
            attribute deprecated
            return x
        def f(x):
            return old(x)
        f(1)
        f(1.0)
        f("")
        f([ 1 ])
        return 1
        """, [ "(5): warning: `old` is deprecated" ])

    // A call in an anonymous function, and in a function that nothing calls. Of the latter,
    // only those that can be typechecked by themselves.
    expect_warnings("""
        import std
        def old(x):
            attribute deprecated
            return x
        def dead(x:int): return old(x)
        def dead_generic(x): return old(x)
        let v = map([ 1, 2 ]) x:
            old(x)
        let f = fn x: old(x) + 1
        return v.length + f(1)
        """, [ "(8): warning: `old` is deprecated", "(9): warning: `old` is deprecated",
               "(5): warning: `old` is deprecated" ])

    // None from inside a deprecated function, including the functions in it, but from a
    // function it calls there is.
    expect_warnings("""
        import std
        def old1(x:int) -> int:
            attribute deprecated
            return if x > 0: old1(x - 1) else: old2(x)
        def old2(x:int) -> int:
            attribute deprecated
            def nested(y): return if y > 0: old1(y) else: y
            let v = map([ 1, 2 ]): old1(_)
            return nested(x) + v.length + current(x)
        def current(x:int) -> int:
            return if x > 9: old1(x) else: x
        return old1(1)
        """, [ "(11): warning: `old1` is deprecated", "(12): warning: `old1` is deprecated" ])

    // Types: everywhere one is named, but not inside itself (even before its attribute) or by a
    // case.
    expect_warnings("""
        class Old
        class Node:
            next:Old?
        class Old:
            other:Old?
            attribute deprecated = "use New"
            x:int
            def dup(): return Old { nil, x }
        struct S:
            attribute deprecated
            x:int
        class G<T>:
            attribute deprecated
            x:T
        class Sub : Old
            y = 0
        class Old2 : Old
            attribute deprecated
        class GF = G<float>
        def f(o:Old, s:[S]): return o.x
        def g() -> [S]: return []
        let o = Old { nil, 1 }
        let c = o.dup()
        let s = S { 1 }
        var r = f(c, [ s ]) + g().length
        let i = G { 1.0 }
        let j = G<float> { 1.0 }
        let k = GF { 1.0 }
        r += o is Old
        r += typeof Old
        let n = nil::Old
        switch o:
            case Old: r++
        let v = [ Old { nil, 1 } ]
        return r + (if n: n.x else: 0) + v.length + int(i.x + j.x + k.x)
        """, [ "(3): warning: `Old` is deprecated: use New",
               "(15): warning: `Old` is deprecated: use New",
               "(19): warning: `G` is deprecated",
               "(20): warning: `Old` is deprecated: use New",
               "(20): warning: `S` is deprecated",
               "(21): warning: `S` is deprecated",
               "(22): warning: `Old` is deprecated: use New",
               "(24): warning: `S` is deprecated",
               "(26): warning: `G` is deprecated",
               "(27): warning: `G` is deprecated",
               "(28): warning: `G` is deprecated",
               "(29): warning: `Old` is deprecated: use New",
               "(30): warning: `Old` is deprecated: use New",
               "(31): warning: `Old` is deprecated: use New",
               "(34): warning: `Old` is deprecated: use New" ])
    // A constructor function of the type goes by its name, and is part of it. So is not a
    // function outside of it, unless that is deprecated as well.
    expect_warnings("""
        class P:
            attribute deprecated
            x:int
            def twice(): return P(x, x)
        constructor P(a:int, b:int): return P { a + b }
        constructor P(a:int): return P(a, a)
        def f(p:P):
            attribute deprecated = "use g"
            let q:P = P(1)
            return p.x + q.x
        def g(p::P): return x
        let p = P(1, 2)
        let q = P 1
        return f(p) + g(q) + p.twice().x
        """, [ "(11): warning: `P` is deprecated", "(12): warning: `P` is deprecated",
               "(13): warning: `P` is deprecated", "(14): warning: `f` is deprecated: use g" ])
    // Builtins.
    expect_warnings("""
        def old():
            attribute deprecated
            rndm_seed(1)
        rndm_seed(1)
        return rndm(2) + rnd(2)
        """, [ "(4): warning: `rndm_seed` is deprecated: use rnd_seed",
               "(5): warning: `rndm` is deprecated: use rnd" ])
    // Something else with the name of a type.
    expect_warnings("""
        class old:
            attribute deprecated
            x:int
        def old(i:int): return i
        class T:
            old:int
        let t = T { 1 }
        return old(t.old)
        """, [])
    expect_warnings("""
        def make(): return Old(2)
        class Old:
            attribute deprecated
            x:int
        constructor Old(n:int): return Old { n }
        def get(x:
            Old): return x.x
        return get(make())
        """, [ "(7): warning: `Old` is deprecated", "(1): warning: `Old` is deprecated" ])
    expect_warnings("""
        class Old
        constructor Old(n:int): return Old { n }
        constructor Old(a:int, b:int): return Old { a + b }
        class Old:
            attribute deprecated
            x:int
        def dead(x): return Old(x)
        def outside(p:Old):
            return Old(p.x)
        return outside(Old(1)).x
        """, [ "(8): warning: `Old` is deprecated", "(7): warning: `Old` is deprecated",
               "(9): warning: `Old` is deprecated", "(10): warning: `Old` is deprecated" ])

    // What it computes does not change.
    let ret, runerr = compile_run_code("""
        def old(x):
            attribute deprecated = "use new"
            return x * 2
        return old(21)
        """, [])
    test_eq(runerr, nil)
    test_eq(ret, "42")
    // Other attributes, and the name itself, are unaffected.
    expect_warnings("""
        def f(deprecated):
            attribute profile
            attribute something = "deprecated"
            return deprecated
        return f(1)
        """, [])

    expect_errors("def f():\n    attribute deprecated = 1\n    return 1\nf()",
                  [ "deprecated attribute value must be a string constant" ])
    expect_errors("def f():\n    attribute deprecated = why\n    return 1\nf()",
                  [ "deprecated attribute value must be a string constant" ])
    expect_errors("def f(x):\n    attribute deprecated = \"no \{x\}\"\n    return 1\nf(1)",
                  [ "deprecated attribute value must be a string constant" ])
    expect_errors("class C:\n    attribute deprecated = 1\n    x:int\nreturn C \{ 1 \}.x",
                  [ "deprecated attribute value must be a string constant" ])
    expect_errors("attribute deprecated\nreturn 1",
                  [ "deprecated attribute only for named functions and types" ])
    expect_errors("let f = fn x:\n    attribute deprecated\n    return x\nreturn f(1)",
                  [ "deprecated attribute only for named functions and types" ])

deprecated_tests()
