private extern "ucrtbase", "libc.so.6", "libSystem.B.dylib":
    resource locale_info
    def private_locale() -> resource<locale_info> = "localeconv"

def imported_locale(): return private_locale()
