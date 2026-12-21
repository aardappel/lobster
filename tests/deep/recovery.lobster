import std

// Parser error recovery (see Parser::Error in parser.h): with max_errors > 1,
// compile_run_code collects every parse error rather than stopping at the
// first, one per line of the error string (each followed by its "in:"/"at:"
// context lines). These check (with expect_errors from test_helpers) that the
// errors reported for a program are exactly the ones it has, in source order,
// with no consequential ones, and that the parser survives whatever an error
// leaves behind. Typechecker recovery is in typecheck_recovery.lobster.

def recovery_tests():
    suite("recovery")
    guard not vm_compiled_mode()

    // A program without errors still runs with recovery on.
    let ok, okerr = compile_run_code("return 1 + 2", [], 100)
    test_eq(okerr, nil)
    test_eq(ok, "3")
    expect_errors("def f(): return", []::string)
    expect_errors("def f() -> int, void: return 1, 2\nprint(f())",
                  [ "`void` must be the only return type" ])
    expect_errors("def f() -> void, int", [ "`void` must be the only return type" ])

    // The default is to stop at the first error, and max_errors caps the count.
    expect_errors("print(a)\nprint(b)\nprint(c)\n", [ "unknown identifier `a`" ], 1)
    expect_errors("print(a)\nprint(b)\nprint(c)\n",
                  [ "unknown identifier `a`", "unknown identifier `b`" ], 2)

    // Independent statements each get their error.
    expect_errors("print(a)\nprint(b)\n",
                  [ "unknown identifier `a`", "unknown identifier `b`" ])

    // Also inside nested blocks, which stay intact.
    expect_errors("""
        def f(x):
            if x:
                print(a)
            else:
                print(b)
            return 1
        print(c)
        """, [ "unknown identifier `a`", "unknown identifier `b`", "unknown identifier `c`" ])

    // What is left of a statement after an error is skipped without further errors.
    expect_errors("let x = 1 2\nlet y = z\n",
                  [ "end of line expected, found `2`", "unknown identifier `z`" ])
    // Each unknown identifier is an error of its own.
    expect_errors("let x = a + b + c\nprint(d)\n",
                  [ "unknown identifier `a`", "unknown identifier `b`",
                    "unknown identifier `c`", "unknown identifier `d`" ])

    // An unexpected indented block is skipped whole.
    expect_errors("""
        let x = 1
            let y = 2
        let z = q
        """, [ "end of line expected, found `indentation`", "unknown identifier `q`" ])

    // A trailing operator makes the lexer continue the line, so the next line is
    // consumed as part of the broken statement, but recovery resumes after it.
    expect_errors("let x = 1 +\nlet y = 2\nprint(z)\n",
                  [ "illegal start of expression: `let`", "unknown identifier `z`" ])

    // A missing `:` before a function body: the body is still parsed as such.
    expect_errors("""
        def f(x)
            return x
        print(f(1))
        """, [ "`:` expected, found `indentation`" ])
    expect_errors("def f(x) return x\nprint(f(1))\n", [ "`:` expected, found `return`" ])
    expect_errors("""
        def f(x:int) -> int
        def f(x:int): return x
        print(z)
        """, [ "declared both as function type and regular function", "unknown identifier `z`" ])
    expect_errors("def f(x:int) -> int\ndef f(x:int):",
                  [ "declared both as function type and regular function" ])
    expect_errors("let f = fn(x) x + 1\nprint(f(1))\n", [ "`:` expected, found `x`" ])
    let params = concat_string(map(1025) i: "p{i}:int", ",")
    expect_errors("let f = fn({params}): 1", [ "too many arguments for anonymous function" ])
    expect_errors("""
        let x = 1
        if x
            print(x)
        print(y)
        """, [ "`:` expected, found `indentation`", "unknown identifier `y`" ])

    // A broken argument list skips to its closing bracket, and the body is parsed.
    expect_errors("def f(a b): return a\nprint(f(1))\n", [ "`)` expected, found `b`" ])
    expect_errors("print(1 2)\nprint(c)\n",
                  [ "`,` expected, found `2`", "unknown identifier `c`" ])
    expect_errors("let v = [ 1 2 ]\nprint(v)\nprint(c)\n",
                  [ "`,` expected, found `2`", "unknown identifier `c`" ])
    expect_errors("let x = (1 2) + 3\nprint(x)\nprint(c)\n",
                  [ "`)` expected, found `2`", "unknown identifier `c`" ])

    // A bracket that is never closed suppresses linefeeds up to the end of the file, so
    // nothing after it can be parsed.
    expect_errors("let x = (1 + 2\nlet y = 3\n",
                  [ "`)` expected, found `let`", "unmatched \'(\' at end of file" ])

    expect_errors("""
        class C<T>:
            x:T
        let c = C<int>
            42
        print(z)
        """, [ "`\{` expected, found `indentation`", "unknown identifier `z`" ])

    // Declarations with errors in them still get declared.
    expect_errors("let x\nlet x:int = 1\nprint(z)\n",
                  [ "a variable pre-declaration must have a type specified", "unknown identifier `z`" ])
    expect_errors("let y:int\nlet y = 1\n", [ "must specify same type as pre-declaration" ])
    expect_errors("""
        class A:
            x:int
            y:Foo
            z:Bar
        def f(a:A): return a.x
        print(f(A { 1, 2, 3 }))
        """, [ "unknown type: Foo", "unknown type: Bar" ])
    expect_errors("""
        class A:
            x:int
            def f() return x
            def g(): return x
        print(A { 1 }.g())
        """, [ "`:` expected, found `return`" ])
    expect_errors("""
        class A<T, >:
            x:T
        print(A<int> { 1 }.x)
        """, [ "`identifier` expected, found `>`" ])
    expect_errors("""
        class A<T>:
            x:T
        def f(a:A): return 1
        print(f(A<int> { 1 }))
        """, [ "use of type `A` requires specializers" ])
    expect_errors("""
        class A<T>:
            x:T
        let a:A<int, float> = A<int> { 1 }
        print(a.x)
        """, [ "too many type specializers" ])
    expect_errors("""
        class A<T, U>:
            x:T
            y:U
        let a:A<int> = A<int, int> { 1, 2 }
        print(a.x)
        """, [ "too few type specializers" ])
    expect_errors("""
        class A
        class Bad = A<int>
        class A:
            x = 1
        class AlsoBad = A<int>
        print(A {}.x)
        """, [ "must specialize fully defined type", "does not take generic parameters" ])
    expect_errors("""
        enum E:
            a
            b = "x"
            c
        print(c)
        """, [ "enum value expression must evaluate to an integer constant" ])
    expect_errors("enum E:\nlet x = 1\nprint(x)\n",
                  [ "`indentation` expected, found `linefeed`" ])
    // A value equal to an earlier value of the same enum, explicitly or implicitly.
    expect_errors("""
        enum E:
            a = 1
            b = 1
        enum_flags F:
            c = 3
            d = 4
            e = 3
        enum G:
            f = 2
            g = 1
            h
        print(c)
        """, [ "enum value `b` has the same value as `a`",
               "enum value `e` has the same value as `c`",
               "enum value `h` has the same value as `f`" ])
    // A clashing declaration is kept apart from what it clashes with.
    expect_errors("""
        enum bool:
            false
            true
        print(true)
        """, [ "double declaration of enum: bool", "double declaration of enum value: false",
               "double declaration of enum value: true" ])
    expect_errors("""
        class A:
            x:int
        class A:
            y:int
        print(A { 1 }.x)
        """, [ "type previously declared as specialization: A" ])
    expect_errors("""
        def f(x):
            switch x:
                case 1 2: return 1
                default: return 2
        print(f(1))
        """, [ "`,` expected, found `2`" ])

    // Errors found by the symbol table.
    expect_errors("let x = 1\nlet x = 2\nprint(x)\n", [ "identifier redefinition: x" ])
    expect_errors("""
        def f(g): return g(1)
        def h(g): return g(2)
        print(f(): _ + h(): _ + 1)
        """, [ "identifier shadowing: _" ])
    expect_errors("""
        class C<T>:
            x:T
            def f(c:int
        print(1)
        """, [ "`)` expected", "unmatched \'(\' at end of file" ])
    expect_errors("member x = 1\nprint(1)\n", [ "member declaration outside of class scope" ])
    expect_errors("""
        def f(n):
            static t = typeof n
            return t
        class C:
            def m(_x):
                member y = _x
                return y
        """, [ "local variable `n` cannot be used in a `static` initializer",
               "local variable `_x` cannot be used in a `member` initializer" ])
    // An inheritance cycle is broken where it would be completed.
    expect_errors("class A\nclass B : A\nclass A : B\nlet x = 1 2\nprint(A \{\}.x)\n",
                  [ "inheritance cycle in type `A`", "end of line expected, found `2`" ])
    expect_errors("def f(): return 1 from g\nprint(f())\n",
                  [ "`g` is not a known function" ])
    // An operator overload anywhere but at file scope, which would never be selected by
    // operator syntax. A method of a class declared at file scope is at file scope.
    expect_errors("""
        struct V:
            x:int
            def operator-(o:V): return V { x - o.x }
        def f():
            def operator+(a:V, b:V): return V { a.x + b.x }
            class W:
                y:int
                def operator*(o:W): return W { y * o.y }
            return (V { 1 } - V { 2 }).x
        print(f())
        """, [ "operator overload must be declared at file scope",
               "operator overload must be declared at file scope" ])
    // A default argument is evaluated at the call site, where the function's parameters
    // (and the fields a `::` one brings into scope) do not exist, so it cannot see them.
    expect_errors("""
        def f(a, b = a): return a + b
        def g(a, b = 1, c = a + b): return a + b + c
        def h(v::int2, w = y): return x + w
        print(f(1) + g(1) + h(int2 { 1, 1 }))
        """, [ "unknown identifier `a`", "unknown identifier `a`", "unknown identifier `b`",
               "unknown identifier `y`" ])
    // The overloads of a function have the same default arguments, which goes by what is
    // written: a nil or a vector given a type is not one without, a constructor of one type
    // not that of another, however many initializers either has.
    expect_errors("""
        def f(a:int, b:string? = nil): return a
        def f(a:string, b:string? = nil::string): return a
        """, [ "default argument 1 must be same as previous overload" ])
    expect_errors("""
        def f(a:int, b:[int] = []::int): return a
        def f(a:string, b:[int] = []): return a
        """, [ "default argument 1 must be same as previous overload" ])
    expect_errors("""
        def f(a:int, b:int2 = { 1, 2 }): return a
        def f(a:string, b:int2 = { 1 }): return a
        """, [ "default argument 1 must be same as previous overload" ])
    expect_errors("""
        def f(a:int, b = int2 { 1, 2 }): return a
        def f(a:string, b = float2 { 1, 2 }): return a
        """, [ "default argument 1 must be same as previous overload" ])
    expect_errors("""
        def f(a:int, b = 0.0): return a
        def f(a:string, b = -0.0): return a
        """, [ "default argument 1 must be same as previous overload" ])
    expect_errors("""
        class Number:
            pick:int
        def pick(n:Number): return n.pick + 100
        let num = Number { 1 }
        def f(a:int, b = num.pick): return b
        def f(a:string, b = num.pick()): return b
        """, [ "default argument 1 must be same as previous overload" ])
    expect_errors("""
        let p = int2 { 1, 2 }
        def x(v:int2): return v.x + 1
        def f(a:int, b = p.x): return b
        def f(a:string, b = x(p)): return b
        """, [ "default argument 1 must be same as previous overload" ])
    // A nan is the same default as another one.
    let nanret, nanerr = compile_run_code("""
        def f(a:int, b = nan, c:string? = nil, d = []::int): return a
        def f(a:string, b = nan, c:string? = nil, d = []::int): return a
        return f(1)
        """, [], 100)
    test_eq(nanerr, nil)
    test_eq(nanret, "1")

    // Errors found by the lexer.
    expect_errors("let x = 1)\nprint(z)\n", [ "unmatched \')\'", "unknown identifier `z`" ])
    expect_errors("let x = [ 1, 2)\nprint(z)\n",
                  [ "mismatched \')\', expected \']\'", "unknown identifier `z`" ])
    expect_errors("let x = 1;\nprint(z)\n",
                  [ "\';\' isn\'t used as a statement terminator", "unknown identifier `z`" ])
    expect_errors("let x = \"abc\nprint(z)\n",
                  [ "end of line found in string constant", "unknown identifier `z`" ])
    // A backslash with nothing after it to escape: the end of the line, or of the source.
    expect_errors("let x = \"abc\\\nprint(z)\n",
                  [ "end of line found in string constant", "unknown identifier `z`" ])
    expect_errors("let x = \"abc\\", [ "end of line found in string constant" ])
    expect_errors("let x = \'a\\", [ "end of line found in string constant" ])
    expect_errors("let x = 1 # 2\nprint(z)\n", [ "illegal token: \'#\'", "unknown identifier `z`" ])
    expect_errors("let x = !1\nprint(z)\n", [ "use \"not\" instead of !", "unknown identifier `z`" ])
    expect_errors("let x = 1 && 2\nprint(z)\n",
                  [ "use \"and\" instead of &&", "unknown identifier `z`" ])
    expect_errors("let x = 1 /* oops\n", [ "end of file in multi-line comment" ])
    expect_errors("def f(x:", [ "unmatched \'(\' at end of file" ])
    expect_errors("import nonexistent_module\nprint(z)\n",
                  [ "can\'t open file: nonexistent_module.lobster", "unknown identifier `z`" ])
    // An import anywhere but at file scope is an error, and the file is not imported
    // (so nothing from it is defined, and the block goes on without it).
    expect_errors("""
        def f():
            import color
            return color_red
        print(f())
        """, [ "import must be used at file scope", "unknown identifier `color_red`" ])
    expect_errors("""
        if 1:
            import from "data"
        print(z)
        """, [ "import must be used at file scope", "unknown identifier `z`" ])
    expect_errors("""
        if 1:
            print(1)
          print(2)
        print(z)
        """, [ "inconsistent dedent", "unknown identifier `z`" ])

recovery_tests()
