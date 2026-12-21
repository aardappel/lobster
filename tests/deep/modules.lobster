import std

import color
import match
import date_time

// A relative import of a nested directory that has its own local (relative)
// import, which resolves regardless of where the importing project lives.
import .relimport.inner
// A file whose only statement is a (here duplicate) import: it compiling at
// all is the test.
import .relimport.only_import
// A file with namespaced variables at file scope.
import .relimport.nsvars

// Pure-Lobster stdlib modules not covered elsewhere: color, match and the
// date_time enum. (quaternion and mat2x2 are covered in overloads.lobster.)

def modules_tests():
    suite("modules")

    // Relative imports, see import above.
    test_eq(relimport_inner(), 42)
    test_eq(relimport_inner2(), 41)

    // The file scope variables of another file's namespace, readable and writable by
    // their qualified names (the private one only thru the file's own functions).
    test_eq(nsvars.x, 1)
    test_eq(nsvars.y, 2)
    nsvars.bump()
    test_eq(nsvars.y, 3)
    nsvars.y = 10
    test_eq(nsvars.sum(), 14)
    test_eq(nsvars.secret_check(), 77)
    // A local variable with the same unqualified name as a private enum value in
    // an imported module is not shadowed by that enum value.
    let secret_val = 5
    test_eq(secret_val, 5)
    if not vm_compiled_mode():
        // The dir this file is in relative to the main dir differs between an
        // unittest.lobster run and running deep/test.lobster directly.
        let dir = if read_file("deep/modules.lobster"): "deep" else: "."
        // In a fresh compilation the last import of only_import is itself a new import.
        let nested, nestederr = compile_run_code(
            "import from \"{dir}\"\nimport relimport.only_import\nreturn relimport_inner2()", [])
        test_eq(nestederr, nil)
        test_eq(nested, "41")
        expect_errors("import from \"{dir}\"\nimport relimport.nsvars\nreturn nsvars.z",
                      [ "unknown identifier `nsvars.z`" ])
        expect_errors("import from \"{dir}\"\nimport relimport.nsvars\nreturn nsvars.secret_val",
                      [ "unknown identifier `nsvars.secret_val`" ])
        expect_errors("import from \"{dir}\"\nimport relimport.nsvars\nlet x:nsvars.SecretAbs? = nil\nreturn 1",
                      [ "unknown type: nsvars.SecretAbs" ])
        expect_errors("private class P\nclass P:\n    x = 1\nreturn 1",
                      [ "private doesn\'t match pre-declaration" ])
        // Each file can use its own private names on both sides of a nested import.
        let privret, priverr = compile_run_code("import from \"{dir}\"\n" + """
            namespace nsvars
            private let z = 4
            private enum secret_enum:
                secret_val = 5
            private class SecretSub:
                v = 6
            import relimport.nsvars
            return z + secret_val + SecretSub {}.v + secret_check()
            """, [])
        test_eq(priverr, nil)
        test_eq(privret, "92")
        expect_errors("class P\nprivate abstract class P\nreturn 1",
                      [ "private doesn\'t match pre-declaration" ])
        let nsret, nsrerr = compile_run_code(
            "import from \"{dir}\"\nimport relimport.nsvars\nreturn nsvars.sum()", [], 1)
        test_eq(nsrerr, nil)
        test_eq(nsret, "6")
        // The first token after an import or namespace declaration can use its prefix.
        let bump, bumperr = compile_run_code(
            "import from \"{dir}\"\nimport relimport.nsvars\nnsvars.bump()\nreturn nsvars.y", [])
        test_eq(bumperr, nil)
        test_eq(bump, "3")
        let _, prefixerr = compile_run_code("""
            namespace foo
            foo.check()
            def check(): assert true
            """, [])
        test_eq(prefixerr, nil)
        let pathret, patherr = compile_run_code("""
            namespace foo
            namespace another.foo.bar
            let x = 42
            namespace
            return another.foo.bar.x
            namespace
            """, [])
        test_eq(patherr, nil)
        test_eq(pathret, "42")
        let impret, imperr = compile_run_code(
            "import from \"{dir}\"\nnamespace relimport\nimport relimport.inner\n" +
            "return relimport_inner()", [])
        test_eq(imperr, nil)
        test_eq(impret, "42")

    // color: a 4-float struct, so all float struct math applies.
    test_eq(color_red + color_blue, color { 1.0, 0.0, 1.0, 2.0 })
    test_eq(color_white * 0.5, color { 0.5, 0.5, 0.5, 0.5 })
    test_eq(color_black.alpha, 1.0)
    test_eq(color_clear, color { 0.0, 0.0, 0.0, 0.0 })
    // The luminance weights sum to 1, so white has luminance 1, black 0.
    test_approx(luminance(color_white), 1.0)
    test_approx(luminance(color_black), 0.0)
    test_true(luminance(color_red) < luminance(color_green))
    // srgb conversions are inverses (on positive colors).
    test_approx(to_srgb(from_srgb(color_grey)).red, color_grey.red)
    test_approx(from_srgb(color_white).green, 1.0)
    test_eq(from_srgb(color_black).blue, 0.0)
    // lerp between colors.
    test_approx(lerp(color_black, color_white, 0.5).red, 0.5)

    // match: pattern matching over vectors (here: unicode values of a string).
    let mr = match_with(string_to_unicode("AABCDE")):
        match_any(): match('A')
        let sub = matched():
            match_any(): match('B') or match_sequence(string_to_unicode("CD"))
        test_eq(unicode_to_string(sub), "BCD")
        match('E') and match_end()
    test_true(mr)
    // A failing match, and match_not.
    let mf = match_with(string_to_unicode("AB")):
        match('B')
    test_true(not mf)
    let mn = match_with(string_to_unicode("AB")):
        match_not('B') and match_not('A') and match_end()
    test_true(mn)
    // match_sequence backtracks on failure, so a later alternative can run.
    let mseq = match_with([ 1, 2, 3 ]):
        match_sequence([ 1, 9 ]) or match_sequence([ 1, 2 ])
        match(3) and match_end()
    test_true(mseq)
    // Over a plain int vector.
    let mv = match_with([ 10, 20 ]):
        match(10) and match(20) and match_end()
    test_true(mv)

    // date_time module: enum of indices into the date_time() builtin vector.
    test_eq(dt_epoch, 0)
    test_eq(dt_sec, 8)
    let dtv = date_time()
    test_eq(dtv.length, 9)
    test_true(dtv[dt_hour] >= 0 and dtv[dt_hour] < 24)
    test_true(dtv[dt_weekday] >= 0 and dtv[dt_weekday] < 7)
    test_true(dtv[dt_month] >= 0 and dtv[dt_month] < 12)

modules_tests()
