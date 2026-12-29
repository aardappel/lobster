// Desktop CI builds tests/extern_abi.c as a shared library beside bin/lobster.
import .unittest

private extern "bin/lobster_abi_fixture":
    resource abi_token_type
    def abi_i8(x:int<8>) -> int<8>
    def abi_u8(x:uint<8>) -> uint<8>
    def abi_i16(x:int<16>) -> int<16>
    def abi_u16(x:uint<16>) -> uint<16>
    def abi_i32(x:int<32>) -> int<32>
    def abi_u32(x:uint<32>) -> uint<32>
    def abi_shift_u32(x:uint<64>, n:uint<32>) -> uint<32>
    def abi_mask(x:int<64>, mask:uint<64>) -> uint<64>
    def abi_not(x:bool) -> bool
    def abi_not32(x:bool<32>) -> bool<32>
    def abi_add_f32(x:float<32>, y:float<32>) -> float<32>
    def abi_add_f64(x:float<64>, y:float<64>) -> float<64>
    def abi_token(present:bool) -> resource<abi_token_type>?
    def abi_text(p:resource<abi_token_type>?, s:string) -> string?

let x = 0x1234_5678_98FC_F8F0
assert abi_i8(x) == -16
assert abi_u8(x) == 240
assert abi_i16(x) == -1808
assert abi_u16(x) == 63728
assert abi_i32(x) == -1728251664
assert abi_u32(x) == 2566715632
assert abi_shift_u32(x << 1, 1) == 2566715632
assert abi_mask(-1, x) == x
assert int(abi_not(false)) == 1 and not abi_not(true)
assert int(abi_not32(false)) == 1 and not abi_not32(true)
assert abi_add_f32(16777216.0, 1.0) == 16777216.0
assert abi_add_f64(16777216.0, 1.0) == 16777217.0
let p = assert abi_token(true)
assert p == abi_token(true) and abi_token(false) == nil
assert abi_text(p, "fixture") == "fixture" and abi_text(nil, "fixture") == nil
