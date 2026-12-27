// The other file of the src_file/src_line tests, see ../src_location.lobster.

def other_where(file = src_file(), line = src_line()): return "{file}:{line}"

def other_own(): return "{src_file()}:{src_line()}"

// A call from this file of a function in the file that imports it.
def other_calls_back(): return where()

def other_calls_block(f): return f()

private def other_private(where = other_where()): return where
def other_private_default(where = other_private()): return where
