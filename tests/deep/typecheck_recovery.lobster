import std

// Declchecker and typechecker error recovery (see TypeChecker::Error in
// typecheck.h): with max_errors > 1, compile_run_code collects every error
// these passes find rather than stopping at the first. These check that the
// errors reported for a program are exactly the ones it has, with no
// consequential ones (the error type an erroneous expression gets is accepted
// by every check), and that typechecking survives whatever an error leaves
// behind. The declchecker runs before the typechecker, so its errors come
// first regardless of source position.

def typecheck_recovery_tests():
    suite("typecheck_recovery")
    guard not vm_compiled_mode()

    // A program without errors still runs with recovery on.
    let ok, okerr = compile_run_code("def f(x): return x + 1\nreturn f(2)", [], 100)
    test_eq(okerr, nil)
    test_eq(ok, "3")

    // The default is to stop at the first error, and max_errors caps the count.
    let three = "let a:string = 1\nlet b:int = \"s\"\nlet c:float = \"f\"\nreturn 1"
    expect_errors(three, [ "requires type `string`, got `int`" ], 1)
    expect_errors(three, [ "requires type `string`, got `int`",
                           "requires type `int`, got `string`" ], 2)
    // Independent statements each get their error.
    expect_errors(three, [ "requires type `string`, got `int`", "requires type `int`, got `string`",
                           "requires type `float`, got `string`" ])

    // Also inside function bodies, nested blocks, and after them.
    expect_errors("""
        def f(x:int) -> int:
            if x:
                let a:string = x
                print(a)
            else:
                let b:[int] = x
                print(b)
            return x
        let c:float = f(1) - "s"
        return 1
        """, [ "requires type `string`, got `int`", "requires type `[int]`, got `int`",
               "`-` (right argument) requires type `numeric/struct`, got `string`" ])
    expect_errors("""
        def f(x:int) -> int:
            if x:
                let a:string = x
                print(a)
            else:
                let b:[int] = x
                print(b)
            return x
        let c:float = "s"
        return f(1)
        """, [ "requires type `float`, got `string`", "requires type `string`, got `int`",
               "requires type `[int]`, got `int`" ])

    // An error in a function typechecked for several specializations is reported once.
    expect_errors("""
        def f(x): return x - "a"
        print(f(1))
        print(f(2.0))
        let y:string = 3
        return 1
        """, [ "`-` (right argument) requires type `numeric/struct`, got `string`",
               "requires type `string`, got `int`" ])

    // Nothing that uses a value an error was reported for reports errors of its own.
    expect_errors("""
        class A:
            x = 1
        class B:
            y = 2
        let a = A {}
        let v = a.y
        print(v.x)
        print(v + 1)
        print(v[0])
        print(v())
        for(v) i: print(i)
        if v: print(1)
        let w = [ v, 1 ]
        let u = v.y.x + 1
        print(u.x)
        def f(s:string): return s.length
        print(f(v))
        let z:float = "s"
        return 1
        """, [ "type `A` does not have field `y`", "requires type `float`, got `string`" ])
    expect_errors("""
        def f(a:int, b:string): return a
        let r = f("s", 1)
        let z:float = "s"
        return r + 1
        """, [ "`f` (1st argument) requires type `int`, got `string`",
               "`f` (2nd argument) requires type `string`, got `int`",
               "requires type `float`, got `string`" ])
    // A type variable bound to an erroneous type stays silent, also where it flows to.
    expect_errors("""
        let v = []
        v.push(nonexistent(1))
        let w = v.pop()
        print(w.x + 1)
        let z:float = "s"
        return 1
        """, [ "unknown field/function reference `nonexistent`",
               "requires type `float`, got `string`" ])
    // A function called with an erroneous argument is still typechecked, and reports the
    // errors that are its own, but not those about the argument.
    expect_errors("""
        class A:
            x = 1
        def g(v):
            let a:string = 1
            return v.x + v
        print(g(nonexistent(1)))
        return 1
        """, [ "unknown field/function reference `nonexistent`",
               "requires type `string`, got `int`" ])

    // Calls nothing applies to.
    expect_errors("""
        def f(x:int): return x
        def f(x:string): return x
        print(f([ 1 ]) + 1)
        print(f(2, 3))
        let z:float = "s"
        return 1
        """, [ "no overloads apply for `f` with 1st argument type `[int]`",
               "no version of function `f` takes 2 arguments",
               "requires type `float`, got `string`" ])
    expect_errors("""
        def f(x, y:int): return x
        def f(x, y:string): return x
        print(f(1, [ 1 ]) + 1)
        let z:float = "s"
        return 1
        """, [ "no overloads apply for `f` with 2nd argument type `[int]`",
               "requires type `float`, got `string`" ])
    expect_errors("""
        def f(x:int, y): return x
        def f(x:int, z): return x
        print(f(1, 2) + 1)
        let z:float = "s"
        return 1
        """, [ "multiple overloads for `f` match", "requires type `float`, got `string`" ])
    expect_errors("""
        print(substring("a", 1, 2, 3) + 1)
        print(substring("a") + 1)
        print(length(1.5) + 1)
        let z:float = "s"
        return 1
        """, [ "too many arguments for substring", "wrong number of arguments for substring",
               "arguments match no overloads of length", "requires type `float`, got `string`" ])
    expect_errors("""
        let a = 1
        print(a(1) + 1)
        let f = fn(x, y): x + y
        print(f(1) + 1)
        let z:float = "s"
        return 1
        """, [ "dynamic function call value doesn\'t have a function type `int`",
               "function value called with too few arguments",
               "requires type `float`, got `string`" ])
    // The arguments of such a call still get typechecked, and an error about the call that
    // doesn't depend on their types is still reported when one of them is erroneous.
    expect_errors("""
        def f(x:int): return x
        def f(x:string): return x
        print(f([ 1 ], f(nil)))
        return 1
        """, [ "no overloads apply for `f` with 1st argument type `nil`",
               "no version of function `f` takes 2 arguments" ])
    expect_errors("""
        let a = 1
        let z:float = "s"
        print(a(z, 1.0 - "s"))
        return 1
        """, [ "requires type `float`, got `string`",
               "dynamic function call value doesn\'t have a function type `int`",
               "`-` (right argument) requires type `numeric/struct`, got `string`" ])
    expect_errors("""
        def f(x:int) -> void
        print(f(1))
        let z:float = "s"
        return 1
        """, [ "can\'t call function type `f`", "requires type `float`, got `string`" ])

    // Field access.
    expect_errors("""
        class A:
            x = 1
        let a:A? = nil
        print(a.x + 1)
        let n = 1
        print(n.x + 1)
        let z:float = "s"
        return 1
        """, [ "dereferencing nillable type: `A?`", "type `int` does not have field `x`",
               "requires type `float`, got `string`" ])
    expect_errors("""
        class A:
            x = 1
            def m():
                member y = 2
                return y
            def n(): return y
        print(A {}.y + 1)
        let z:float = "s"
        return A {}.n()
        """, [ "declared by a `member` in `m`", "requires type `float`, got `string`",
               "declared by a `member` in `m`" ])

    // Constructors.
    expect_errors("""
        class A:
            x:int
            y:string
        print(A { 1 }.x)
        print(A { 1, "a", 3 }.x)
        print(A { y: "a", z: 1 }.x)
        print(A { x: 1, x: 2 }.x)
        print(A { "s", 1 }.x)
        let b = { 1, 2 }
        print(b.x)
        let z:float = "s"
        return 1
        """, [ "field `y` not initialized", "too many initializers for `A`",
               "type `A` does not have field `z`", "field `x` initialized twice",
               "`object_constructor` (1st argument) requires type `int`, got `string`",
               "`object_constructor` (2nd argument) requires type `string`, got `int`",
               "class/struct type for auto constructor unknown in this context",
               "requires type `float`, got `string`" ])
    expect_errors("""
        class A<T>:
            x:T
        class Ai = A<int>
        print(A { "s" }.x)
        print(A { 1, 2 }.x)
        let z:float = "s"
        return 1
        """, [ "generic constructor matches no named explicit specialization of `A`",
               "too many initializers for `A`", "requires type `float`, got `string`" ])
    // With no named specialization to match at all, that is the error, rather than one per
    // type variable in the initializers taken from the declaration.
    expect_errors("""
        class A<T>:
            x:T
            y = []::T
        print(A { 1 }.x)
        let z:float = "s"
        return 1
        """, [ "cannot construct `A` without specializers",
               "requires type `float`, got `string`" ])
    // A type that can't be resolved is reported where it is written, which for one in a
    // generic declaration is nowhere near what asked for it, so the error names both.
    expect_error_context("""
        class A<T>:
            x:T
            y = []::T
        class Ai = A<int>
        print(A { 1 }.x)
        return 1
        """, [ "could not resolve type variable `T`",
               "constructor of `A` given no specializers" ])
    expect_error_context("""
        class C:
            a = 1
            def m<T>():
                member q:T = 0
                return q
        print(C {}.m<int>())
        return 1
        """, [ "could not resolve type variable `T`", "in type of field `q` of `C`" ])
    // A default argument is typechecked at each call that leaves it out, where the type
    // variables of the function are not bound.
    expect_error_context("""
        def f<T>(x = T {}):
            return x
        print(f<int>())
        return 1
        """, [ "could not resolve type variable `T`",
               "(3): default value of argument `x` of `f`" ])
    // Any other error in a default value, or about it not fitting what it is the default of,
    // names what it was for the same way.
    expect_error_context("""
        def f<T>(x:T, y:T = 0):
            return x
        print(f("a"))
        return 1
        """, [ "`f` (2nd argument) requires type `string`, got `int`",
               "(3): default value of argument `y` of `f`" ])
    expect_error_context("""
        class A<T>:
            x:T
            y:T = 0
        print(A<string> { "a" }.x)
        return 1
        """, [ "(2nd argument) requires type `string`, got `int`",
               "(4): default value of field `y` of `A<string>`" ])
    expect_error_context("""
        class A<T>:
            x:T
            y = T {}
        print(A<float2> { float2 { 1.0, 2.0 } }.x)
        return 1
        """, [ "field `x` not initialized", "in default value of field `y` of `A<float2>`" ])
    // In between the calls that led there, and even when the error is not the first, which
    // leaves out the calls.
    expect_error_context("""
        def make():
            return sqrt("a")
        def f(x, y = make()):
            return x
        def g():
            return f(1)
        print(g())
        return 1
        """, [ "string(3): make()\n  in string(6): default value of argument `y` of `f`\n" +
               "  in string(7): g()" ])
    expect_error_context("""
        let q:int = "x"
        def f(x, y = sqrt("a")):
            return x
        def g():
            return f(1)
        print(g())
        return 1
        """, [ "`sqrt` (1st argument) requires type `float`, got `string`\n" +
               "  in string(5): default value of argument `y` of `f`" ])
    // The initializers of a constructor that can't be resolved still get typechecked.
    expect_errors("""
        class A:
            x:int
        print(A { x: 1, y: 1.0 - "s" }.x)
        return 1
        """, [ "type `A` does not have field `y`",
               "`-` (right argument) requires type `numeric/struct`, got `string`" ])
    expect_errors("""
        class C:
            s = "s"
            c = C {}
        print(C {}.s)
        let z:float = "s"
        return 1
        """, [ "recursively constructs", "requires type `float`, got `string`" ])

    // Recovering from a recursive default on a superclass replaces only its copy of the
    // default pointer. Inherited fields must retain a valid declaration expression.
    expect_errors("""
        class Base:
            s = "s"
            next = Base {}
        class Child : Base
            c = 1
        class Grandchild : Child
            g = 2
        print(Child {}.s)
        print(Grandchild {}.s)
        let z:float = "s"
        return 1
        """, [ "recursively constructs", "requires type `float`, got `string`" ])

    // Vectors and indexing.
    expect_errors("""
        let v = [ 1, "a" ]
        print(v[0])
        let w:[int] = [ "a" ]
        let n = 1
        print(n[0])
        let u = [ 1 ]
        print(u["a"])
        print(u[int2 { 0, 0 }])
        let z:float = "s"
        return 1
        """, [ "have no common supertype", "requires type `int`, got `string`",
               "requires type `vector/string/numeric struct`, got `int`",
               "requires type `int/struct of int`, got `string`",
               "requires type `nested vector`, got `int`",
               "requires type `float`, got `string`" ])

    // Control flow.
    expect_errors("""
        class A:
            x = 1
        for(A {}) i: print(i + 1)
        switch [ 1 ]:
            case 1: print(1)
        enum e:
            e_a
            e_b
            e_c
        let r = switch e_a:
            case e_a: 1
        let s = switch 1:
            case 1: 1
        while 1:
            let q:float = "s"
            print(q)
        break
        continue
        let z:float = "s"
        return r + s
        """, [ "`for` can only iterate over int / string / vector / array, not `A`",
               "switch value must be int / float / string / class",
               "enum value `e_b` not tested in switch", "enum value `e_c` not tested in switch",
               "non-exhaustive switch that returns a value must have a default case",
               "requires type `float`, got `string`",
               "`break` must occur inside", "`continue` must occur inside",
               "requires type `float`, got `string`" ])
    expect_errors("""
        abstract class a:
            x = 0
        class b : a
        class c : a
        def f(v:a): return switch v:
            case b: 1
            case 1: 2
        print(f(b {}))
        let z:float = "s"
        return 1
        """, [ "non-type value in switch on type", "no case applies to `c`",
               "requires type `float`, got `string`" ])

    // Return values.
    expect_errors("""
        def f(): return 1
        let a, b = f()
        print(a + b)
        let x = print(1)
        print(x + 1)
        def g() -> int: return 1
        let c, d = g()
        print(c + d)
        def h(n) -> int:
            if n: return 1
        def k() -> int:
            return
        def m() -> int:
            print(1)
        return h(1) + k() + m()
        """, [ "`integer literal` returns 1 values, 2 needed",
               "`native call` returns 0 values, 1 needed",
               "returning 1 values, caller requires 2",
               "control reaches end of non-void function",
               "`default value` returns 0 values, 1 needed",
               "`return` requires type `int`, got `void`" ])
    expect_errors("""
        def f(n): return if n: f(n - 1) else: 0
        print(f(3))
        let z:float = "s"
        return 1
        """, [ "recursive function `f` must have explicit return type",
               "requires type `float`, got `string`" ])
    // A call that wants more values than the function declares gets the specialization for
    // just those, which a recursive call like it can reuse, also in a function that is never
    // called, and through a dynamic dispatch.
    expect_errors("""
        def f(n:int) -> void:
            f(f(1))
        def g(n:int) -> int:
            let a, b = g(n - 1)
            return a + b
        f(1)
        let z:float = "s"
        return 1
        """, [ "returning 0 values, caller requires 1", "requires type `float`, got `string`",
               "returning 1 values, caller requires 2" ])
    expect_errors("""
        class A:
            x = 0
            def m(n:int) -> void:
                m(m(n - 1))
        class B : A
            def m(n:int) -> void:
                return
        let o:A = B {}
        o.m(1)
        let z:float = "s"
        return 1
        """, [ "returning 0 values, caller requires 1", "requires type `float`, got `string`" ])
    // A function whose only returns are non-local never returns normally; its callers see
    // the type it declared regardless.
    expect_errors("""
        def outer() -> int:
            def inner() -> int:
                return 1 from outer
            return inner() + 1
        let z:float = "s"
        return outer()
        """, [ "requires type `float`, got `string`", "missing return statement" ])
    // A return from a function none of whose calls is active is an error, which doesn't keep a
    // recursive call of the function it is in from reusing the specialization being checked.
    expect_errors("""
        def handler(body):
            body()
            return 0
        def f(n:int) -> int:
            if n > 1000:
                return 1 from handler
            return if n <= 0: 0 else: f(n - 1)
        let r = f(3)
        let z:float = "s"
        return r
        """, [ "return from `handler` called out of context",
               "requires type `float`, got `string`" ])
    // A return from the program keeps one value, so extra ones are not an error.
    let mret, merr = compile_run_code("def f():\n    return 1, 2 from program\nf()\nreturn 3",
                                      [], 100)
    test_eq(merr, nil)
    test_eq(mret, "1")

    // Generics.
    expect_errors("""
        def f<T>(x:int) -> T: return T {}
        print(f(1))
        print(f<int, int>(1))
        let z:float = "s"
        return 1
        """, [ "cannot implicitly bind type variable `T` in call to `f`",
               "too many specializers given", "requires type `float`, got `string`" ])

    // Free variables and struct constants.
    expect_errors("""
        def apply(f): return f()
        def maker():
            let x = 1
            return fn: x + 1
        print(apply(maker()) + 1)
        let s = int2 { 1, 2 }
        s.x = 3
        let z:float = "s"
        return 1
        """, [ "free variable `x` not in scope", "is a constant struct",
               "requires type `float`, got `string`" ])
    // A function value that a `static` initializer calls runs at top level, before the
    // function the `static` is in has even been typechecked.
    expect_errors("""
        def apply(g): return g()
        def f():
            var n = 1
            static s = apply(): n
            static t = apply(): n = 2
            return s
        print(f())
        let z:float = "s"
        return 1
        """, [ "free variable `n` not in scope", "free variable `n` not in scope",
               "requires type `float`, got `string`" ])
    // An explicit free variable bound to a variable that is not initialized yet.
    expect_errors("""
        def fa(c) [dfv]:
            dfv = c
        def t():
            fa(1)
            var dfv = 0
            return dfv
        print(t())
        let z:float = "s"
        return 1
        """, [ "access of `dfv` before being initialized", "requires type `float`, got `string`" ])

    // Operators.
    expect_errors("""
        print("a" - 1)
        print(1 < "a")
        print(typeof int < typeof float)
        print(-"a")
        print([ 1 ] * 2)
        let z:float = "s"
        return 1
        """, [ "`-` (left argument) requires type `numeric/struct`, got `string`",
               "`<` doesn\'t work on `int` and `string`",
               "`<` doesn\'t work on `typeid<int>` and `typeid<float>`",
               "requires type `numeric / numeric struct`, got `string`",
               "`*` (left argument) requires type `numeric/struct`, got `[int]`",
               "requires type `float`, got `string`" ])

    // Errors the declchecker finds: all of them, and the typechecker still runs after.
    expect_errors("""
        def f() -> int: return unknown_a(1)
        def g() -> int:
            if false: unknown_b()
            return 1
        let z:float = "s"
        return f() + g()
        """, [ "unknown field/function reference `unknown_a`",
               "unknown field/function reference `unknown_b`",
               "requires type `float`, got `string`" ])
    expect_errors("""
        class B
        class A : B
            y = 1
            x = 2
        class B:
            x = 3
        let z:float = "s"
        return A {}.x
        """, [ "field `x` of `A` is also a field of superclass `B`",
               "requires type `float`, got `string`" ])
    expect_errors("""
        abstract class Act:
            def go() -> int: return 0
        def runner(a:Act) -> int: return a.go()
        def test() -> int:
            class MyAct : Act
                def go() -> int: return 9
            return runner(MyAct {})
        let z:float = "s"
        return test()
        """, [ "same scope", "requires type `float`, got `string`" ])
    // A specialization created after a dispatch on its superclass, which that dispatch
    // can't include, can still be switched on itself.
    expect_errors("""
        abstract class A:
            x = 0
        class B<T> : A
            y:T
        def mk<T>(v:T): return B<T> { v }
        def f(a:A):
            switch a:
                case A: print "a"
        f(mk(1))
        let s = mk("x")
        switch s:
            case A: print "s"
        let z:float = "s"
        return 1
        """, [ "class `B` already used in dynamic dispatch of `switch` on `A` before it has been declared",
               "requires type `float`, got `string`" ])

    // Unreached functions are still checked for their errors after errors elsewhere.
    expect_errors("""
        class H:
            hf = 1
        def dead(x:int) -> int:
            return x.hf
        let z:float = "s"
        return 1
        """, [ "requires type `float`, got `string`", "type `int` does not have field `hf`" ])
    // The context of the first error in an unreached function is that function, at its
    // declaration, also when typechecking has replaced the statement it starts with.
    expect_error_context("""
        def helper(x:int) -> int: return x + 1
        def dead(x:int) -> int:
            helper(x)
            let z:string = x
            return x
        return 1
        """, [ "requires type `string`, got `int`", "(2): dead(x:int) -> int" ])
    // In an unreached function, code that needs an active caller (a call to a local function
    // of another function here) is not an error, and ends the check of that function, so
    // what comes before it is checked, and what comes after is not.
    expect_errors("""
        def outer() -> int:
            def inner() -> int: return 3
            return inner()
        def dead(x:int) -> int:
            let z:string = x
            let y = inner()
            let w:string = x
            return y + x
        return outer()
        """, [ "requires type `string`, got `int`" ])
    // The top level scope is active for any caller an unreached function could have, so a
    // global is not one of those uses: it resolves, and a method called on one of a generic
    // class gets the type variables of that class.
    expect_errors("""
        class Box<T>:
            v:T
            def get(d:T) -> T: return v
        let b = Box<int> { 1 }
        def dead(x:int) -> int:
            let z:string = b.get(x)
            return x
        let q:float = "s"
        return 1
        """, [ "requires type `float`, got `string`", "requires type `string`, got `int`" ])
    // A receiver that could not be typed leaves those type variables with nothing to be
    // bound to, which is not an error of its own.
    expect_errors("""
        class Box<T>:
            v:T
            def get(d:T) -> T: return v
        def f() -> int:
            let b = unknown_thing()
            return b.get(1)
        let q:float = "s"
        return f()
        """, [ "unknown field/function reference `unknown_thing`",
               "requires type `float`, got `string`" ])
    // Creating a specialization after a dispatch on its superclass was typechecked is not an
    // error in an unreached function (see declcheck.lobster), and doesn't end its check.
    expect_errors("""
        abstract class A:
            def name() -> string: return "a"
        class B<T> : A
            v:T
            def name() -> string: return "b"
        def mk<T>(v:T) -> A: return B<T> { v }
        def show(a:A) -> string: return a.name()
        def dead(x:int) -> string:
            let s = show(mk(x))
            let z:float = s
            return s
        return 1
        """, [ "requires type `float`, got `string`" ])

    // Errors that were fatal: the borrow checker's, the string assignment codegen used to
    // catch, and a duplicate serializable id.
    expect_errors("""
        let s = "abc"
        s[0] = 65
        let z:float = "s"
        return s
        """, [ "cannot use string element as lvalue", "requires type `float`, got `string`" ])
    expect_errors("""
        class A:
            attribute serializable = 1
            x = 1
        class B:
            attribute serializable = 1
            y = 2
        let z:float = "s"
        return A {}.x + B {}.y
        """, [ "index that is already in use: 1", "requires type `float`, got `string`" ])

    // A `super` call in a method whose superclass has no implementation of it, which
    // would otherwise resolve to the method itself. The same for structs. (The methods
    // are typechecked where they are first called, after the initializer.)
    expect_errors("""
        class A:
            x:int
        class B : A
            def f(): return super f()
        struct S:
            y:int
        struct T : S
            def g(): return super g()
        let z:float = "s"
        return B { 1 }.f() + T { 2 }.g()
        """, [ "requires type `float`, got `string`",
               "super must be used on a method that has a superclass implementation",
               "super must be used on a method that has a superclass implementation" ])
    // The element type of an untyped nil is never bound to a type that cannot be nilable
    // (no type such as `int?` exists), so an `or` that would do so is an error, whether the
    // nil is written there or came thru a variable. A typed nilable is simply tested.
    expect_errors("""
        let x = nil
        let a = x or 1
        let b = nil or 2.5
        let n = nil::string
        let d = n or 1
        let z:float = "s"
        return a + b + d
        """, [ "nil cannot take type `int`, which cannot be nilable",
               "nil cannot take type `float`, which cannot be nilable",
               "requires type `float`, got `string`" ])
    // Neither is there a nil of a type variable bound to such a type.
    expect_errors("""
        def f<T>(x:T):
            let n = nil::T
            return n
        f("a")
        f(1)
        let z:float = "s"
        """, [ "cannot construct nillable type from `int`",
               "requires type `float`, got `string`" ])
    // A value where a builtin wants a type, which its result would have been of.
    expect_errors("""
        let v, err = parse_data(1 - 1, "2")
        let z:float = "s"
        return v or err
        """, [ "`parse_data` (1st argument) requires type `typeid`, got `int`",
               "requires type `float`, got `string`" ])
    // A `typeid` where a builtin has to know the type it is of to type its result.
    expect_errors("""
        def p(t:typeid): return parse_data(t, "2")
        let v, err = p(typeof int)
        let z:float = "s"
        return v or err
        """, [ "`parse_data` returns a value of the type its typeid is of, which a `typeid`",
               "requires type `float`, got `string`" ])
    // Packed structs and abstract struct family members are not structs of int
    // for multi-dimensional vector indexing.
    expect_errors("""
        struct PackedIdx:
            x:int<8>
            y:int<8>
        abstract struct FamIdx
        struct FamSub : FamIdx
            x:int
            y:int
        let g = [ [ 1, 2 ], [ 3, 4 ] ]
        let a = g[PackedIdx { 0, 1 }]
        let b = g[FamSub { 0, 1 }]
        return a + b
        """, [ "requires type `int/struct of int`, got `PackedIdx`",
               "requires type `int/struct of int`, got `FamSub`" ])
    // Compound assignments and ++/-- do not coerce/flip the target lvalue or
    // forge non-enum values into enum or typeid variables.
    expect_errors("""
        enum col:
            red = 1
            green
        enum_flags bits:
            f1
            f2
        var t = typeof int
        t |= 1
        var c = red
        c |= 999
        c += green
        c++
        var f = f1
        f |= 999
        f <<= 1
        var x = 5
        x += int2 { 1, 2 }
        x += float2 { 1.0, 2.0 }
        return x
        """, [ "`|=` (left argument) requires type `int/enum_flags`, got `typeid<int>`",
               "`|=` (left argument) requires type `int/enum_flags`, got `col`",
               "`+=` (left argument) requires type `int/float/string/struct`, got `col`",
               "`++` requires type `int/float`, got `col`",
               "`|=` (right argument) requires type `bits`, got `int`",
               "`<<=` (left argument) requires type `int`, got `bits`",
               "`+=` (right argument) requires type `int`, got `int2`",
               "`+=` (right argument) requires type `int`, got `float2`" ])

typecheck_recovery_tests()
