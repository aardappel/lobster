// EXPECT-ERROR: non-nil reference type

def reflect(x:string?): return type_id(x)
reflect(nil)
