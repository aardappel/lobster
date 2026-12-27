// Minimal test helpers for the deep test suite (tests/deep/).
// Unlike assert, failures are counted rather than aborting, so a single run
// reports all failures. The non-failure path is kept as cheap as possible.

var num_checks = 0
var num_failures = 0
var current_suite = ""

// Called at the top of each test file / section, so failures can name it.
def suite(name:string):
    current_suite = name

// This and all checks below take the line they were called from, such that a failure can name
// it. Helpers that call these for their callers should do the same, and pass it on.
def fail(msg:string, line = src_line()):
    num_failures++
    print "FAIL [{current_suite}({line})]: {msg}"
    // Non-empty only when running with --runtime-stack-traces.
    let st = get_stack_trace()
    if st.length: print st

// Generic truthiness check (anything false-y fails: 0, 0.0, nil, false).
def test_true(c, msg = "condition is false", line = src_line()):
    num_checks++
    if not c: fail(msg, line)

// Equality via ==: value equality for scalars/strings/structs,
// reference equality for vectors/classes (use test_seq for those).
def test_eq(a, b, line = src_line()):
    num_checks++
    if a != b: fail("{a} != {b}", line)

def test_neq(a, b, line = src_line()):
    num_checks++
    if a == b: fail("{a} == {b}", line)

// Structural equality, for vectors/classes.
def test_seq(a, b, line = src_line()):
    num_checks++
    if not equal(a, b): fail("{a} !equal {b}", line)

// Approximate equality, for floats produced by math that may not be exact.
def test_approx(a:float, b:float, line = src_line()):
    num_checks++
    if abs(a - b) > 1.0e-6: fail("{a} !~ {b}", line)

def test_approx(a:float2, b:float2, line = src_line()):
    num_checks++
    if max(abs(a - b)) > 1.0e-6: fail("{a} !~ {b}", line)

def test_approx(a:float3, b:float3, line = src_line()):
    num_checks++
    if max(abs(a - b)) > 1.0e-6: fail("{a} !~ {b}", line)

def test_approx(a:float4, b:float4, line = src_line()):
    num_checks++
    if max(abs(a - b)) > 1.0e-6: fail("{a} !~ {b}", line)

// Compile error recovery checks (see recovery.lobster and
// typecheck_recovery.lobster): compiles `code` sandboxed, collecting up to
// max_errors errors (one per line of the error string, each followed by
// context lines), and checks that those are exactly `expect`, in order, each
// as a substring of its error line.

def error_lines(err:string?) -> [string]:
    let lines = []::string
    guard err: return lines
    for(tokenize(err, "\n", "")) l:
        if l.find_string(": error: ") >= 0: lines.push(l)
    return lines

def expect_errors(code:string, expect:[string], max_errors = 100, line = src_line()):
    let _, err = compile_run_code(code, [], max_errors)
    let lines = error_lines(err)
    num_checks++
    if lines.length != expect.length:
        fail("expected {expect.length} errors, got {lines.length}:\n{err}\n  for:\n{code}", line)
        return
    for(expect) e, i:
        if lines[i].find_string(e) < 0:
            fail("error {i + 1} did not contain \"{e}\": {lines[i]}\n  for:\n{code}", line)

// As expect_errors, but each of `expect` may match anywhere in the whole error string,
// including the context lines an error is followed by.
def expect_error_context(code:string, expect:[string], line = src_line()):
    let _, err = compile_run_code(code, [], 100)
    num_checks++
    let text = err or ""
    for(expect) e:
        if text.find_string(e) < 0:
            fail("error did not contain \"{e}\":\n{text}\n  for:\n{code}", line)

// Checks that the warnings `code` gets are exactly `expect`, in order, each as a substring of
// its warning. They start with where they are, `string(<line>): warning: `.
def expect_warnings(code:string, expect:[string], line = src_line()):
    let text, err = compile_warnings(code)
    let warnings = if text: tokenize(text, "\n", "") else: []
    num_checks++
    if err or warnings.length != expect.length:
        fail("expected {expect.length} warnings, got {warnings.length}:\n{text}\n" +
             "  error: {err}\n  for:\n{code}", line)
        return
    for(expect) e, i:
        if warnings[i].find_string(e) < 0:
            fail("warning {i + 1} did not contain \"{e}\": {warnings[i]}\n  for:\n{code}", line)
