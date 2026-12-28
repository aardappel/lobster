import std

// Functions of shared libraries, called by declaring them in an `extern` block. The C library
// is there on every platform that has shared libraries at all, under a name of its own on each.
// The programs that need one run sandboxed (see errors.lobster), since a library that cannot
// be loaded ends the program: a test is skipped when it does not know what it is called here.

// Nothing calls these, so neither library is ever looked for.
extern "no_such_library_a", "no_such_library_b":
    resource never
    def never_called(x:int<32>) -> resource<never>?

namespace unused
extern "no_such_library_a":
    def never_called(s:string) = "never"
namespace

let extern_libc = """
    extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
        resource block
        def c_strlen(s:string) -> int<64> = "strlen"
        def c_abs(x:int<32>) -> int<32> = "abs"
        def llabs(x:int<64>) -> int<64>
        def atoi(s:string) -> int<32>
        def atoi_unsigned(s:string) -> uint<32> = "atoi"
        def toupper(c:int<32>) -> int<32>
        def getenv(name:string) -> string?
        def getenv_non_nil(name:string) -> string = "getenv"
        def strstr(s:string, find:string) -> string?
        def srand(seed:uint<32>)
        def malloc(size:int<64>) -> resource<block>?
        def free(p:resource<block>?)
        def strcpy(dest:resource<block>, s:string) -> resource<block>
        def strcat(dest:resource<block>, s:string) -> string
        def strlen(p:resource<block>) -> int<64>
    """

let extern_libm = """
    extern "ucrtbase", "libm.so.6", "libSystem.B.dylib":
        def c_cos(x:float<64>) -> float<64> = "cos"
        def c_cosf(x:float<32>) -> float<32> = "cosf"
        def c_pow(x:float<64>, y:float<64>) -> float<64> = "pow"
        def ldexp(x:float<64>, exp:int<32>) -> float<64>
        def frexp(x:float<64>, exp:string) -> float<64>
    """

let extern_kernel32 = """
    enum priority:
        priority_normal = 0x20
        priority_idle = 0x40
        priority_high = 0x80
        priority_above_normal = 0x8000
        priority_below_normal = 0x4000
    extern "kernel32":
        resource heap
        resource heap_block
        resource module
        def GetTickCount64() -> int<64>
        def wait(ms:int<32>) = "Sleep"
        def lstrlenA(s:string?) -> int<32>
        def MulDiv(a:int<32>, b:int<32>, c:int<32>) -> int<32>
        def GetProcessHeap() -> resource<heap>
        def HeapAlloc(h:resource<heap>, flags:uint<32>, size:int<64>) -> resource<heap_block>?
        def HeapFree(h:resource<heap>, flags:uint<32>, p:resource<heap_block>?) -> bool<32>
        def GetModuleHandleA(name:string?) -> resource<module>?
        def GetProcAddress(m:resource<module>, name:string) -> resource<module>?
        def GetCurrentProcess() -> int<64>
        def GetPriorityClass(process:int<64>) -> priority
        def IsValidCodePage(page:uint<32>) -> bool<32>
        def SetLastError(e:uint<32>)
        def GetLastError() -> uint<32>
        def GetLastErrorSigned() -> int<32> = "GetLastError"
    """

let extern_ws2_32 = """
    extern "ws2_32", "libc.so.6":
        def htons(x:uint<16>) -> uint<16>
        def htons_signed(x:int<16>) -> int<16> = "htons"
        def htonl(x:uint<32>) -> uint<32>
    """

def extern_test(decls:string, code:string, expect:string):
    let ret, err = compile_run_code(decls + code, [])
    if err and err.find_string("cannot load library") >= 0:
        print "skipped: {err}"
        return
    test_eq(err, nil)
    test_eq(ret, expect)

def extern_run_tests():
    // Each parameter and result type, and a function under a name of its own.
    extern_test(extern_libc, """
        return [ c_strlen(""), c_strlen("four"), c_strlen("four" + 5), c_abs(-5),
                 llabs(-0x123456789A), atoi("42"), atoi("-42"), atoi_unsigned("-42"),
                 toupper('a') ]""",
        "[0, 4, 5, 5, 78187493530, 42, -42, 4294967254, 65]")
    // Only the bits of the type C returns count, whatever else is in the register.
    extern_test("""
        extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
            def ret_s8(x:int<64>) -> int<8> = "llabs"
            def ret_u8(x:int<64>) -> uint<8> = "llabs"
            def ret_s16(x:int<64>) -> int<16> = "llabs"
            def ret_u16(x:int<64>) -> uint<16> = "llabs"
            def ret_s32(x:int<64>) -> int<32> = "llabs"
            def ret_u32(x:int<64>) -> uint<32> = "llabs"
            def ret_bool(x:int<64>) -> bool = "llabs"
            def ret_bool32(x:int<64>) -> bool<32> = "llabs"
        """, """
        let x = 0x1234567898FCF8F0
        return "{ret_s8(x)} {ret_u8(x)} {ret_s16(x)} {ret_u16(x)} {ret_s32(x)} {ret_u32(x)} " +
               "{ret_bool(0x100)} {ret_bool(0x101)} {ret_bool32(1 << 32)} {ret_bool32(256)}" """,
        "-16 240 -1808 63728 -1728251664 2566715632 false true false true")
    // Strings that come back are copies, and a null pointer is nil.
    extern_test(extern_libc, """
        let found = strstr("a needle here" + 1, "needle")
        let not_found = strstr("hay", "needle")
        assert found
        return "{found} {not_found} {getenv("NO_SUCH_VARIABLE_IS_SET")}" """,
        "needle here1 nil nil")
    // The same pointer is the same resource, however often it is returned, until nothing
    // refers to it.
    extern_test("", """
        import tests.deep.relimport.extern_private
        private extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
            resource locale_info
            resource unrelated
            def local_locale() -> resource<locale_info> = "localeconv"
        def is_unrelated(x:resource<locale_info>?): return x is resource<unrelated>?
        let here = local_locale()
        return "{here == local_locale()} {equal(here, imported_locale())} {here} " +
               "{is_unrelated(here)} {is_unrelated(nil)}" """,
        "true false (resource:locale_info) false true")
    extern_test(extern_libc, """
        let p = malloc(100)
        assert p
        let q = malloc(100)
        assert q
        let same = p.strcpy("hello") == p
        let all = [ p, q, p.strcpy("Hello") ]
        let text = p.strcat(", ") + p.strcat("World")
        let result = [ same, p == q, all[0] == all[2], all[1] == q, p.strlen == 12 ]
        p.free
        q.free
        free(nil)
        return "{result} {text} {p}" """,
        "[true, false, true, true, true] Hello, Hello, World (resource:block)")
    extern_test(extern_libm, """
        let pi_ish = 3.0 + 1.0 / 7.0
        return [ c_cos(0.0), c_cosf(0.0), c_pow(2.0, 0.5) * 2.0 - sqrt(8.0), ldexp(1.5, 4),
                 abs(c_cos(pi_ish) + 1.0) < 0.0001, c_cosf(0.1) == c_cos(0.1) ]::float""",
        "[1.0, 1.0, 0.0, 24.0, 1.0, 0.0]")
    // C can write to a string that the byte-writing builtins can write to.
    extern_test(extern_libm, """
        let exp = "".ensure_size(4, 0, 0)
        let also = exp
        let fraction = frexp(80.0, exp)
        return "{fraction} {exp.read_int32_le(0)} {also.read_int32_le(0)} {exp.length}" """,
        "0.625 7 7 4")
    // Calls whose value is dropped, and ones the optimizer inlines or not.
    extern_test(extern_libc, """
        srand(1)
        atoi("1")
        strstr("hay", "a")
        malloc(1).free
        def sum(n:int):
            var t = 0
            for(n) i: t += c_abs(-i)
            return t
        return sum(10) + sum(100) + c_abs(-(sum(1000)))""",
        "504495")
    // Members of a block are functions like any other: they overload, take defaults, and are
    // in the namespace the block is in.
    extern_test("", """
        namespace libc
        extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
            def abs(x:int<32>) -> int<32>
            def length(s:string = "four") -> int<64> = "strlen"
        extern "ucrtbase", "libm.so.6", "libSystem.B.dylib":
            def abs(x:float<64>) -> float<64> = "fabs"
        def twice(x): return abs(x) * 2
        namespace
        return "{libc.length()} {libc.abs(-2)} {libc.abs(-2.5)} {libc.twice(-4)} {libc.twice(-0.5)}" +
               " {libc.length("abc")} {abs(-1)}" """,
        "4 2 2.5 8 1.0 3 1")
    // Numbers are cut to the width of the C type going in, and widened by its sign coming out.
    extern_test(extern_ws2_32, """
        return [ htons(0x1234), htons(0x80), htons_signed(0x80), htons(0x51234),
                 htonl(0x12345678), htonl(0xFF), htonl(-2) ]""",
        "[13330, 32768, -32768, 13330, 2018915346, 4278190080, 4278190079]")
    extern_test(extern_kernel32, """
        let start = GetTickCount64()
        wait(20)
        let waited = GetTickCount64() - start
        let heap = GetProcessHeap()
        let block = heap.HeapAlloc(0, 1000)
        SetLastError(0xFFFFFFFF)
        let me = assert GetModuleHandleA(nil)
        let kernel = assert GetModuleHandleA("kernel32")
        return [ start > 0, waited >= 10 and waited < 10000, lstrlenA("abc") == 3,
                 lstrlenA(nil) == 0, MulDiv(-6, 7, 3) == -14, block != nil,
                 heap.HeapFree(0, block), heap == GetProcessHeap(), me != kernel,
                 GetModuleHandleA("no_such_module") == nil,
                 GetProcAddress(kernel, "Sleep") != nil,
                 "{GetPriorityClass(GetCurrentProcess())}".find_string("priority_") == 0,
                 IsValidCodePage(65001), not IsValidCodePage(1) ]""",
        "[true, true, true, true, true, true, true, true, true, true, true, true, true, true]")
    extern_test(extern_kernel32, """
        SetLastError(0xFFFFFFFE)
        let e = GetLastError()
        SetLastError(-2)
        return [ e, GetLastErrorSigned() ]""",
        "[4294967294, -2]")

def extern_runtime_error_tests():
    // Looked up before the program starts, but only what it can call.
    expect_error("""
        extern "no_such_library":
            def nope()
        print "not reached"
        nope()
        return 1""", "cannot load library ")
    expect_error("""
        extern "no_such_library", "./no_such_dir/no_such_library":
            def nope()
        nope()
        return 1""", "no_such_dir")
    extern_test("", """
        extern "no_such_library":
            def nope()
        def not_called(): nope()
        if false: nope()
        return 1""", "1")
    expect_extern_error(extern_libc, """
        extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
            def no_such_function()
        if atoi("0"): no_such_function()
        return 1""", " has no function no_such_function")
    expect_extern_error(extern_libc, """
        import tests.deep.relimport.extern_private
        let live = imported_locale()
        return [ string(live), getenv_non_nil("NO_SUCH_VARIABLE_IS_SET"), string(live) ]""",
        "getenv returned a null pointer")
    expect_extern_error(extern_libc, """
        extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
            def absent() = "absent\nsymbol"
        absent()
        return 1""", "has no function absent\nsymbol")

def expect_extern_error(decls:string, code:string, expect:string):
    let ret, err = compile_run_code(decls + code, [])
    test_eq(ret, "nil")
    if err and err.find_string("cannot load library") >= 0: return
    test_true(err and err.find_string(expect) >= 0, "expected \"{expect}\", got: {err}")

def extern_compile_error_tests():
    expect_errors("""
        extern "a\0b":
            def first()
        extern "a\nb":
            def second()
        extern "x":
            def third() = "a\0b"
            def fourth() = ""
        """, [
        "library name cannot contain a zero byte or a newline",
        "library name cannot contain a zero byte or a newline",
        "C symbol name must be nonempty and cannot contain a zero byte",
        "C symbol name must be nonempty and cannot contain a zero byte" ])
    expect_errors("""
        extern "x":
            def a(x)
            def b<T>(x:int<64>) -> T
            def c(x:[int])
            def d(x:float3)
            def e() -> resource<nope>
            def f(x:int<24>)
            def g(x:float<8>)
            def h(x:string<8>)
            def i(x:uint)
            def j(x:int?)
            def k(x:typeid) -> int<32>
            def l(x:int) -> float
            def m(x:float = 1.0)
        """, [
        "a function in an `extern` block cannot be generic (its parameters need a type)",
        "a function in an `extern` block cannot be generic",
        "a value of type `T` cannot be passed to or from C",
        "a value of type `[int]` cannot be passed to or from C",
        "a value of type `float3` cannot be passed to or from C",
        "unknown resource type `nope`",
        "C has no `int` of 24 bits",
        "C has no `float` of 8 bits",
        "C has no `string` of 8 bits",
        "`uint` needs a bit width, as in `uint<32>`",
        "value types can\'t be made nilable",
        "a value of type `typeid` cannot be passed to or from C",
        "`int` needs a bit width: `int<32>` is the `int` of C, and `int<64>` its `int64_t`",
        "`float` needs a bit width: `float<32>` is the `float` of C, and `float<64>` its `double`",
        "`float` needs a bit width" ])
    expect_errors("""
        extern "x":
            def a(x:int<64>): return x
            def b() -> int<64>, string
            def c() = 1
            let d = 1
            def print(s:string)
            resource e
            resource e
        extern "":
            def f()
        extern y:
            def g()
        """, [
        "a function in an `extern` block has no body",
        "end of line expected, found `,`",
        "`string literal` expected, found `1`",
        "`def` or `resource` expected in an `extern` block, found `let`",
        "cannot define function `print` with 1 argument",
        "double declaration of resource type: e",
        "library name can\'t be empty",
        "`string literal` expected, found `y`" ])
    expect_errors("""
        def f():
            extern "x":
                def g()
            return 1
        """, [ "`extern` must be used at file scope" ])
    // They are called like any function, and what they return is nilable if they say so.
    expect_errors("""
        extern "x":
            resource a
            resource b
            def make_a() -> resource<a>?
            def take_a(p:resource<a>)
            def take_b(p:resource<b>)
            def text() -> string?
        take_a(make_a())
        let p = make_a()
        if p:
            take_a(p)
            take_b(p)
        print text().length
        take_a("a")
        take_a()
        """, [
        "`take_a` (1st argument) requires type `resource<a>`, got `resource<a>?`",
        "`take_b` (1st argument) requires type `resource<b>`, got `resource<a>`",
        "arguments match no overloads of length",
        "`take_a` (1st argument) requires type `resource<a>`, got `string`",
        "no version of function `take_a` takes 0 arguments" ])
    // The C type of an enum has to be able to hold its values.
    expect_errors("""
        enum small: a = 1
        enum big: b = 0x100000000
        extern "x":
            def f(x:small, y:small<8>)
            def g(x:big)
            def h(x:big<64>)
            def i(x:small<8>, y:big<16>) -> big<32>
        """.replace_string(": a", ":\n    a").replace_string(": b", ":\n    b"), [
        "enum value `b` does not fit in the 32 bits C has for `big`",
        "enum value `b` does not fit in the 16 bits C has for `big`",
        "enum value `b` does not fit in the 32 bits C has for `big`" ])
    expect_error("let extern = 1\nreturn 1", "`identifier` expected, found `extern`")
    // `uint` is an ordinary name anywhere else.
    test_eq(compile_run_code("let uint = 3\nreturn uint < 4", []), "true")

def extern_tests():
    suite("extern")
    guard not vm_compiled_mode()
    extern_run_tests()
    extern_runtime_error_tests()
    extern_compile_error_tests()

extern_tests()
