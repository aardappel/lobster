// A class with a private field, for the for_fields tests in fields.lobster.

class DFPriv:
    open = 1
    private closed = 2
    def priv_names():
        var names = ""
        for_fields(this) _v, name: names += name + ","
        return names

def priv_names_of(x):
    var names = ""
    for_fields(x) _v, name: names += name + ","
    return names
