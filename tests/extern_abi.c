#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif

EXPORT int8_t abi_i8(int8_t x) { return x; }
EXPORT uint8_t abi_u8(uint8_t x) { return x; }
EXPORT int16_t abi_i16(int16_t x) { return x; }
EXPORT uint16_t abi_u16(uint16_t x) { return x; }
EXPORT int32_t abi_i32(int32_t x) { return x; }
EXPORT uint32_t abi_u32(uint32_t x) { return x; }
// A 64-bit shift can leave bits above the 32-bit return value in the result register.
EXPORT uint32_t abi_shift_u32(unsigned long long x, uint32_t n) { return (uint32_t)(x >> (n & 63)); }
EXPORT unsigned long long abi_mask(long long x, unsigned long long mask) {
    return (unsigned long long)x & mask;
}
EXPORT bool abi_not(bool x) { return !x; }
EXPORT int32_t abi_not32(int32_t x) { return x ? 0 : -256; }
EXPORT float abi_add_f32(float x, float y) { return x + y; }
EXPORT double abi_add_f64(double x, double y) { return x + y; }

static int token;
EXPORT void *abi_token(bool present) { return present ? &token : NULL; }
EXPORT const char *abi_text(void *p, const char *s) { return p == &token ? s : NULL; }
