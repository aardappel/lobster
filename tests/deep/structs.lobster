
import vec

// Numeric structs (int2/float3/...): operators, indexing, and the
// vector-math builtins that operate on them.

// Structs used across the tests below.
struct DSA:
    x:int
    y:int

struct DSB:
    a:DSA  // Inline nested struct.
    b:int

struct DS5:
    a:float
    b:float
    c:float
    d:float
    e:float

struct DS4:
    a:float
    b:float
    c:float
    d:float

struct DS1:
    x:int

// Structs with reference-counted members, incl. nested.
struct DSR:
    s:string
    v:[int]

struct DSRN:
    s:string
    r:DSR

// Struct with mixed scalar/reference fields.
struct DSMix:
    s:string
    n:int

// Shapes used to index numeric substructs inside homogeneous and mixed storage.
struct DSIndexOne<T>:
    x:T

struct DSIndexPair<A, B>:
    a:A
    b:B

struct DSIndexOuter<T>:
    q:T

class DSIndexHolder<T>:
    q:T

def check_struct_index_pair<T>(pair:T, values):
    let h = DSIndexHolder<T> { pair }
    let v = [ DSIndexOuter<T> { pair }, DSIndexOuter<T> { pair } ]
    let vi = rnd(1) + 1
    // The loop index stays dynamic, including in the width-one specialization.
    for(values) value, i:
        test_eq(h.q.b[i], value)
        test_eq(v[vi].q.b[i], value)
        h.q.b[i] = value + value
        v[vi].q.b[i] = value + value
        test_eq(h.q.b[i], value + value)
        test_eq(v[vi].q.b[i], value + value)
        h.q.b[i] += value
        v[vi].q.b[i] += value
        test_eq(h.q.b[i], value + value + value)
        test_eq(v[vi].q.b[i], value + value + value)
    test_eq(h.q.b[0], values[0] + values[0] + values[0])
    test_eq(v[vi].q.b[0], values[0] + values[0] + values[0])
    test_eq(h.q.a, pair.a)
    test_eq(v[vi].q.a, pair.a)
    test_eq(v[0].q, pair)

def check_struct_index_storage<T>(value:T, values):
    check_struct_index_pair(DSIndexPair<T, T> { value, value }, values)
    check_struct_index_pair(DSIndexPair<string, T> { "untouched", value }, values)

// Method defined with :: on a struct type.
def area(s::DSA): return x * y

def structs_tests():
    suite("structs")

    // Value semantics: assignment copies.
    var sa = int2 { 3, 4 }
    let sb = sa
    sa.y = 5
    test_eq(sa, int2 { 3, 5 })
    test_eq(sb, int2 { 3, 4 })

    // Field and index access; indexing struct fields.
    test_eq(sa.x, 3)
    test_eq(sa[1], 5)
    sa[1] = 4
    test_eq(sa.y, 4)
    test_eq(int3 { 5, 6, 7 }[2], 7)
    test_eq(int2 { 1, 2 }[1], 2)

    // Operators with structs and scalars, both ways.
    test_eq(int2 { 1, 2 } + int2 { 4, 5 }, int2 { 5, 7 })
    test_eq(int2 { 1, 2 } * int2 { 4, 5 }, int2 { 4, 10 })
    test_eq(int2 { 10, 20 } - int2 { 1, 2 }, int2 { 9, 18 })
    test_eq(int2 { 10, 20 } / int2 { 2, 5 }, int2 { 5, 4 })
    test_eq(int2 { 10, 20 } % int2 { 3, 6 }, int2 { 1, 2 })
    test_eq(int2 { 10, 20 } % 3, int2 { 1, 2 })
    test_eq(int2 { 2, 3 } * 5, int2 { 10, 15 })
    test_eq(5 * int2 { 2, 3 }, int2 { 10, 15 })
    test_eq(5 - int2 { 2, 3 }, int2 { 3, 2 })
    test_eq(int2 { 2, 3 } - 5, int2 { -3, -2 })
    test_eq(10 / int3 { 5, 10, 1 }, int3 { 2, 1, 10 })
    test_eq(-int2 { 1, -2 }, int2 { -1, 2 })
    test_eq(float2 { 1.5, 2.5 } * 2.0, float2 { 3.0, 5.0 })
    test_approx(float2 { 10.1, 20.1 } % 3.0, float2 { 1.1, 2.1 })
    // Assignment operators on struct vars and elements in vectors/fields.
    var sacc = int2 { 1, 2 }
    sacc += int2 { 10, 10 }
    test_eq(sacc, int2 { 11, 12 })
    sacc -= 1
    test_eq(sacc, int2 { 10, 11 })
    sacc *= 2
    test_eq(sacc, int2 { 20, 22 })
    let vsv = [ int2 { 1, 2 } ]
    vsv[0] += 1
    test_eq(vsv[0], int2 { 2, 3 })
    vsv[0][0] = 9
    test_eq(vsv[0], int2 { 9, 3 })

    // The index can assign to a different local, field or element.
    var si = 0
    var target = int2_0
    target[si++] = 11
    test_eq(si, 1)
    test_eq(target, int2 { 11, 0 })
    let counters = [ 1 ]
    vsv[0][counters[0]++] += 5
    test_eq(counters[0], 2)
    test_eq(vsv[0], int2 { 9, 8 })

    // Comparison operators on structs return int structs; any/all reduce them.
    test_eq(int2 { 2, 5 } < 5, int2 { 1, 0 })
    test_eq(int2 { 2, 5 } <= 5, int2 { 1, 1 })
    test_eq(int2 { 2, 5 } > int2 { 1, 9 }, int2 { 1, 0 })
    test_eq(any(int2 { 2, 5 } < 5), true)
    test_eq(all(int2 { 2, 5 } < 5), false)
    test_eq(all(float2 { 0.5, 0.6 } < 1.0), true)
    // The scalar may also be on the left.
    test_eq(5 < int2 { 2, 6 }, int2 { 0, 1 })
    test_eq(5 <= int2 { 2, 5 }, int2 { 0, 1 })
    test_eq(5 > int2 { 2, 5 }, int2 { 1, 0 })
    test_eq(5 >= int2 { 2, 6 }, int2 { 1, 0 })
    test_eq(int3 { 2, 5, 6 } >= 5, int3 { 0, 1, 1 })
    test_eq(0.55 < float2 { 0.5, 0.6 }, int2 { 0, 1 })
    // == on structs is full value equality (a single bool).
    test_true(int3 { 1, 2, 3 } == int3 { 1, 2, 3 })
    test_true(int3 { 1, 2, 3 } != int3 { 1, 2, 4 })
    // For any struct, comparing every field the way == of its type does: strings (also
    // nilable ones) by contents, other references by identity, nested structs recursively.
    // != is the negation.
    let sx = "x"
    let sx2 = substring("xyz", 0, 1)  // Same contents as sx, another string.
    struct SEq:
        s:string
        n:int
    test_true(SEq { sx, 1 } == SEq { sx2, 1 })
    test_true(SEq { sx, 1 } != SEq { sx2, 2 })
    test_true(SEq { sx, 1 } != SEq { "y", 1 })
    struct SNil:
        s:string?
        f:float
    test_true(SNil { nil, 1.0 } == SNil { nil, 1.0 })
    test_true(SNil { sx, 1.0 } == SNil { sx2, 1.0 })
    test_true(SNil { nil, 1.0 } != SNil { sx, 1.0 })
    test_true(SNil { sx, 1.0 } != SNil { nil, 1.0 })
    struct SRef:
        v:[int]
        b:bool
    let rv = [ 1 ]
    test_true(SRef { rv, true } == SRef { rv, true })
    test_true(SRef { rv, true } != SRef { [ 1 ], true })  // Identity, not contents.
    test_true(SRef { rv, true } != SRef { rv, false })
    struct SNestEq:
        inner:SEq
        pos:int2
    test_true(SNestEq { SEq { sx, 1 }, int2_1 } == SNestEq { SEq { sx2, 1 }, int2 { 1, 1 } })
    test_true(SNestEq { SEq { sx, 1 }, int2_1 } != SNestEq { SEq { sx2, 2 }, int2_1 })
    test_true(SNestEq { SEq { sx, 1 }, int2_1 } != SNestEq { SEq { sx2, 1 }, int2_0 })
    // Also for structs of scalars that are not all numeric.
    struct SMix:
        b:bool
        f:float
    test_true(SMix { true, 1.5 } == SMix { true, 1.5 })
    test_true(SMix { true, 1.5 } != SMix { false, 1.5 })

    // Generic vec2<T> works for non-numeric types too.
    let strvec = vec2<string> { "a", "b" }
    test_eq(strvec.x + strvec.y, "ab")
    let boolvec = vec2<bool> { true, false }
    test_eq(boolvec.x, true)
    test_eq(boolvec.y, false)

    // Struct constructors also accept field name tags, in any order.
    test_eq(int2 { y: 2, x: 1 }, int2 { 1, 2 })
    test_eq(DSA { y: 5, x: 4 }.area(), 20)

    // Nested structs, in classes and vectors.
    let dsb = DSB { DSA { 5, 6 }, 7 }
    test_eq(dsb.a.x + dsb.a.y + dsb.b, 18)
    let dsbv = [ DSB { DSA { 1, 2 }, 3 } ]
    test_eq(dsbv[0].a.y, 2)

    // Writing to struct fields nested in classes, structs and vectors.
    class SHolder:
        f = int2_0
    let sh = SHolder {}
    sh.f.y = 1               // Write a scalar inside a class-held struct.
    test_eq(sh.f, int2_y)
    sh.f = int2_x            // Overwrite the whole struct.
    test_eq(sh.f, int2_x)
    sh.f[1] = 2              // Index a struct field of a class.
    test_eq(sh.f, int2 { 1, 2 })
    sh.f += int2_1
    test_eq(sh.f, int2 { 2, 3 })
    // Increment/decrement scalars inside class-held structs.
    sh.f.y++
    test_eq(sh.f.y, 4)
    test_eq(sh.f.y--, 4)
    test_eq(++sh.f.x, 3)
    let other = SHolder {}
    sh.f[other.f.x++] = 13
    test_eq(other.f.x, 1)
    test_eq(sh.f, int2 { 13, 3 })
    var dsbm = DSB { DSA { 1, 2 }, 3 }
    dsbm.a.y = 9             // Struct nested in a struct var.
    test_eq(dsbm.a, DSA { 1, 9 })
    dsbm.a = DSA { 4, 5 }
    test_eq(dsbm.a.x, 4)
    // Structs inside (nested) vectors, incl. writes via int vector indexing.
    let triv = [ [ [ int2 { 10, 11 } ] ] ]
    test_eq(triv[int3 { 0, 0, 0 }], int2 { 10, 11 })
    triv[int3 { 0, 0, 0 }] += 4
    test_eq(triv[int3 { 0, 0, 0 }], int2 { 14, 15 })
    let trivv = [ [ DSB { DSA { 5, 6 }, 7 } ] ]
    test_eq(trivv[int2 { 0, 0 }].a.y, 6)
    test_eq(trivv[0][0].a, DSA { 5, 6 })

    // Runtime indexing must start at the nested field's slot, take the address of
    // scalar storage, and avoid pointer arithmetic across separate C members.
    check_struct_index_storage(DS1 { 1 }, [ 1 ])
    check_struct_index_storage(int2 { 1, 2 }, [ 1, 2 ])
    check_struct_index_storage(int3 { 1, 2, 3 }, [ 1, 2, 3 ])
    check_struct_index_storage(int4 { 1, 2, 3, 4 }, [ 1, 2, 3, 4 ])
    check_struct_index_storage(DSIndexOne<float> { 1.0 }, [ 1.0 ])
    check_struct_index_storage(float2 { 1.0, 2.0 }, [ 1.0, 2.0 ])
    check_struct_index_storage(float3 { 1.0, 2.0, 3.0 }, [ 1.0, 2.0, 3.0 ])
    check_struct_index_storage(float4 { 1.0, 2.0, 3.0, 4.0 }, [ 1.0, 2.0, 3.0, 4.0 ])
    let oneh = DSIndexHolder<DS1> { DS1 { 123 } }
    let onei = rnd(1)
    oneh.q[onei] = 99
    test_eq(oneh.q, DS1 { 99 })
    test_eq(oneh.q[onei]++, 99)
    test_eq(++oneh.q[onei], 101)

    // Method with :: arg on a struct type, and dot calls on struct values.
    test_eq(DSA { 3, 4 }.area(), 12)
    test_eq(area(DSA { 2, 5 }), 10)

    // Structs of size 1 support math too, ones of more than 4 only the operators, since the
    // math builtins come in widths of 1 to 4.
    test_eq(DS5 { 1.0, 2.0, 3.0, 4.0, 5.0 } * 2.0, DS5 { 2.0, 4.0, 6.0, 8.0, 10.0 })
    test_eq(DS1 { 1 } + DS1 { 2 }, DS1 { 3 })
    test_eq(min(DS1 { 2 }, max(DS1 { 1 }, DS1 { -1 })), DS1 { 1 })
    test_eq(manhattan(DS1 { -2 }), 2)
    let ds4 = DS4 { 1.0, 2.0, 3.0, 4.0 }
    test_eq(dot(ds4, DS4 { 1.0, 1.0, 1.0, 1.0 }), 10.0)
    test_approx(magnitude(normalize(ds4)), 1.0)
    test_eq(min(ds4, ds4 * 2.0), ds4)
    // 4-element types.
    test_eq(int4 { 1, 2, 3, 4 } + int4 { 4, 3, 2, 1 }, int4 { 5, 5, 5, 5 })
    test_eq(int4_1 * 3, int4 { 3, 3, 3, 3 })
    test_eq(magnitude_squared(int4 { 1, 2, 3, 4 }), 30)
    test_eq(magnitude(float4 { 2.0, 0.0, 0.0, 0.0 }), 2.0)
    test_eq(manhattan(int4 { 1, -1, 2, -2 }), 6)
    // A struct that mixes a nested struct field with a scalar field is also a
    // numeric struct:
    struct SNest:
        a:int2
        b:int
    let sn = SNest { int2 { 1, 2 }, 3 }
    test_eq((sn + sn).b, 6)
    test_eq(sn < SNest { int2 { 2, 1 }, 4 }, int3 { 1, 0, 1 })
    struct SNest4:
        a:float2
        b:float2
    test_eq(SNest4 { float2 { 1.0, 4.0 }, float2 { 2.0, 3.0 } } <
            SNest4 { float2 { 2.0, 3.0 }, float2 { 3.0, 1.0 } }, int4 { 1, 0, 1, 0 })
    // Numeric struct builtins work even before any value of the struct has been
    // constructed yet.
    struct SBeforeConstruct:
        x:float
        y:float
    def round_before_construct(v:SBeforeConstruct): return round(v)
    test_eq(round_before_construct(SBeforeConstruct { 1.6, -2.4 }), int2 { 2, -2 })

    // Vector math builtins.
    test_eq(dot(float2 { 1.0, 2.0 }, float2 { 3.0, 4.0 }), 11.0)
    test_eq(magnitude(float2 { 3.0, 4.0 }), 5.0)
    test_eq(magnitude_squared(float2 { 3.0, 4.0 }), 25.0)
    test_eq(magnitude_squared(int2 { 3, 4 }), 25)
    test_eq(manhattan(int3 { 1, -2, 3 }), 6)
    test_eq(cross(float3 { 1.0, 0.0, 0.0 }, float3 { 0.0, 1.0, 0.0 }), float3 { 0.0, 0.0, 1.0 })
    test_eq(volume(int3 { 2, 3, 4 }), 24)
    test_eq(volume(int2 { 65536, 65536 }), 4294967296)
    test_eq(volume(int3 { -50000, 50000, 2 }), -5000000000)
    test_eq(volume(int2 { 0x4000000000000000, 2 }), 0x8000000000000000)
    test_eq(manhattan(int2 { 0x7fffffffffffffff, -1 }), 0x8000000000000000)
    test_eq(volume(float2 { 2.5, 4.0 }), 10.0)
    test_approx(normalize(float2 { 3.0, 4.0 }), float2 { 0.6, 0.8 })
    test_eq(normalize(float2_0), float2_0)  // Zero vector passes through.
    test_approx(magnitude(normalize(float3 { 1.0, 2.0, 3.0 })), 1.0)

    // Component-wise builtins.
    test_eq(abs(int2 { -1, 2 }), int2 { 1, 2 })
    test_eq(abs(float2 { -1.5, 2.5 }), float2 { 1.5, 2.5 })
    test_eq(sign(float3 { -6.0, 0.0, 6.0 }), int3 { -1, 0, 1 })
    test_eq(sign(int2 { -9, 9 }), int2 { -1, 1 })
    test_eq(int(float2 { 1.9, -1.9 }), int2 { 1, -1 })
    test_eq(float(int2 { 1, 2 }), float2 { 1.0, 2.0 })
    test_eq(floor(float2 { 1.9, -1.1 }), int2 { 1, -2 })
    test_eq(ceiling(float2 { 1.1, -1.9 }), int2 { 2, -1 })
    test_eq(round(float2 { 1.5, -1.5 }), int2 { 2, -2 })
    test_eq(fraction(float2 { 1.25, 3.5 }), float2 { 0.25, 0.5 })
    test_eq(fraction(float2 { -1.25, 0.0 }).x, fraction(-1.25))
    test_approx(pow(float2 { 2.0, 3.0 }, 2.0), float2 { 4.0, 9.0 })

    // min/max: pairwise on two structs, or reducing one struct.
    test_eq(min(int2 { 1, 5 }, int2 { 2, 4 }), int2 { 1, 4 })
    test_eq(max(int2 { 1, 5 }, int2 { 2, 4 }), int2 { 2, 5 })
    test_eq(min(float2 { 1.5, 0.5 }, float2 { 0.7, 0.8 }), float2 { 0.7, 0.5 })
    test_eq(max(float2 { 1.5, 0.5 }, float2 { 0.7, 0.8 }), float2 { 1.5, 0.8 })
    test_eq(min(int3 { 3, 1, 2 }), 1)
    test_eq(max(int3 { 3, 1, 2 }), 3)
    test_eq(min(float2 { 1.5, 0.5 }), 0.5)
    test_eq(max(float2 { 1.5, 0.5 }), 1.5)
    test_eq(max(float2 { -5.0, -6.0 }), -5.0)
    test_eq(min(int2 { 3000000000000000000, 4000000000000000000 }), 3000000000000000000)

    // clamp / in_range on structs.
    test_eq(clamp(int2 { -5, 9 }, int2_0, int2 { 3, 3 }), int2 { 0, 3 })
    test_eq(clamp(float2 { -0.5, 0.5 }, float2_0, float2_1), float2 { 0.0, 0.5 })
    test_true(in_range(int2 { 1, 2 }, int2 { 5, 5 }))
    test_true(not in_range(int2 { 5, 2 }, int2 { 5, 5 }))
    test_true(in_range(int3 { 1, 2, 3 }, int3 { 5, 5, 5 }))
    test_true(in_range(float2 { 0.5, 0.5 }, float2_1))
    test_true(in_range(float3 { 0.5, 0.5, 0.5 }, float3_1))

    // lerp on float structs.
    test_approx(lerp(float2_0, float2 { 10.0, 20.0 }, 0.5), float2 { 5.0, 10.0 })

    // Predefined constants from the vec module.
    test_eq(int2_0, int2 { 0, 0 })
    test_eq(int2_1, int2 { 1, 1 })
    test_eq(float3_0, float3 { 0.0, 0.0, 0.0 })
    test_eq(int2_x, int2 { 1, 0 })
    test_eq(int2_y, int2 { 0, 1 })

    // Struct values in control flow.
    test_eq((if sa.x > 0: int2 { 1, 2 } else: int2 { 3, 4 }).y, 2)
    let sw = switch manhattan(int2 { 1, 1 }):
        case 2: int2 { 1, 2 }
        default: int2 { 3, 4 }
    test_eq(sw, int2 { 1, 2 })
    for([ int2 { 1, 2 }, int2 { 0, 3 } ]) st:
        test_eq(st.x + st.y, 3)

    // Structs with reference-counted members.
    // The reference mask covers 32 slots. A scalar and a reference lie beyond it.
    struct Wide:
        head = "head"
        a = int4_1
        b = int4_1
        c = int4_1
        d = int4_1
        e = int4_1
        f = int4_1
        g = int4_1
        h = int4_1
        tail = [ 1 ]
    let wide = [ Wide {} ]
    for(wide) item:
        test_eq(item.h.w, 1)
        test_eq(item.tail[0], 1)
    let copied = deepcopy(wide, 2)
    copied[0].tail[0] = 2
    test_eq(wide[0].tail[0], 1)
    wide[0] = copied[0]
    copied.truncate(0)
    test_eq(wide[0].tail[0], 2)

    let rs = vec2<string> { "a", "b" }
    let rsv = [ rs, vec2<string> { "c", "d" } ]
    test_eq(rsv[1].y, "d")
    test_true(rsv[0] == rs)  // == on structs is value equality, also for string fields.
    // Building new ref-holding structs out of old ones, incl. nested,
    // from vars and from vector elements.
    let dsr = DSR { "hello", [ 123 ] }
    def dsr_double(x): return DSR { x.s + x.s, append(x.v, x.v) }
    var dsrd = dsr_double(dsr)
    test_eq(dsrd.s, "hellohello")
    test_seq(dsrd.v, [ 123, 123 ])
    let dsrs = [ DSR { "one", [ 1 ] }, DSR { "two", [ 2 ] } ]
    dsrs.top()  // Discard a borrowed struct. Its fields still belong to the vector.
    test_eq(dsrs[1].s, "two")
    test_seq(dsrs[1].v, [ 2 ])
    dsrd = dsr_double(dsrs[1])
    test_eq(dsrd.s, "twotwo")
    let dsrn = DSRN { "A", DSR { "B", [ 64 ] } }
    def dsrn_double(x): return DSRN { x.s + x.s, DSR { x.r.s + x.r.s, append(x.r.v, x.r.v) } }
    let dsrnd = dsrn_double(dsrn)
    test_eq(dsrnd.s, "AA")
    test_eq(dsrnd.r.s, "BB")
    test_eq(dsrnd.r.v[1], 64)
    // Mixed scalar/ref fields, and their string conversion.
    var mix = DSMix { "hi", 1 }
    mix = DSMix { mix.s + mix.s, mix.n + mix.n }
    test_eq(mix.s, "hihi")
    test_eq(mix.n, 2)
    test_eq("{mix}", "DSMix\{\"hihi\", 2\}")
    // A ref-holding struct inside a class, updated wholesale and per field.
    class DSRHolder:
        r:DSR
    let hold = DSRHolder { DSR { "a", [ 1 ] } }
    hold.r = DSR { hold.r.s + "b", append(hold.r.v, [ 2 ]) }
    hold.r.s += "c"
    test_eq(hold.r.s, "abc")
    test_seq(hold.r.v, [ 1, 2 ])

    // Structs as part of multiple return values.
    def one_pair_one<T>(a:T): return 1, vec2<T> { a, a }, 1
    let ma, mb, mc = one_pair_one(7)
    test_eq(ma, 1)
    test_eq(mb, int2 { 7, 7 })
    test_eq(mc, 1)

    // Struct args are orthogonal to dynamic dispatch on the first arg.
    class DDBase:
        m:int
    class DDSub : DDBase
    def dd(a:DDBase, b:int2): return a.m + b.x + b.y
    def dd(a:DDSub, b:int2): return a.m + b.x * b.y
    test_eq(dd(DDBase { 1 }, int2 { 4, 5 }), 10)
    test_eq(dd(DDSub { 1 }, int2 { 4, 5 }), 21)
    def as_ddbase(x:DDBase): return x
    test_eq(dd(as_ddbase(DDSub { 2 }), int2 { 4, 5 }), 22)

    // A subtype struct is only accepted where the supertype is wanted if it adds
    // no fields, since a struct is exactly its fields: shortening is explicit.
    def take_int2(v:int2): return v.x + v.y
    test_eq(take_int2(int3 { 1, 2, 4 }.xy), 3)
    let i3var = int3 { 5, 6, 7 }
    test_eq(take_int2(i3var.xy), 11)
    def take_vec2i(v:vec2<int>): return v.x + v.y
    test_eq(take_vec2i(int2 { 1, 2 }), 3)

    // The fields of a `let` struct can't be written to, the objects and vectors they refer to can.
    class LetRef:
        x = 1
    struct LetHolder:
        o:LetRef
        v:[int]
    let holder = LetHolder { LetRef {}, [ 1, 2 ] }
    holder.o.x = 5
    holder.v[1] += 5
    test_eq("{holder}", "LetHolder\{LetRef\{5\}, [1, 7]\}")
    if not vm_compiled_mode():
        let _, holder_err = compile_run_code("class A:\n    x = 1\nstruct S:\n    a:A\nlet s = S \{ A \{\} \}\ns.a = A \{\}\nreturn 1", [])
        test_true(holder_err and holder_err.find_string("constant struct") >= 0)

// The element variable of a `for` over structs is a copy, whose fields can't be assigned.
class LoopCopyRef:
    n:int

struct LoopCopyMixed:
    pos:int2
    ref:LoopCopyRef
    nums:[int]

abstract struct LoopCopyShape

struct LoopCopyCircle : LoopCopyShape
    radius:int

struct LoopCopyBox : LoopCopyShape
    size:int2

def loop_copy_bump(p:int2):
    p.x += 100
    return p.x

def loop_copy_reset(xs):
    for(xs) x: x.n = 0

def loop_copy_tests():
    suite("loop copy")

    // The whole variable can be assigned, which leaves the element as it is.
    let v = [ int2 { 1, 2 }, int2 { 3, 4 } ]
    var sum = int2_0
    for(v) p:
        p += 10
        p = p * 2
        sum += p
    test_eq(sum, int2 { 48, 52 })
    test_seq(v, [ int2 { 1, 2 }, int2 { 3, 4 } ])
    // The two ways to modify a field: of a copy, and of the element.
    let copies = []
    for(v) p:
        var q = p
        q.x = 0
        copies.push(q)
    test_seq(copies, [ int2 { 0, 2 }, int2 { 0, 4 } ])
    for(v) p, i:
        v[i].x += p.y
        v[i][1] = i
    test_seq(v, [ int2 { 3, 0 }, int2 { 7, 1 } ])
    // A function that modifies its own parameter can be passed the variable.
    sum = int2_0
    for(v) p: sum += int2 { loop_copy_bump(p), p.x }
    test_eq(sum, int2 { 210, 10 })

    // What a field refers to is shared with the element.
    let mixed = [ LoopCopyMixed { int2_0, LoopCopyRef { 0 }, [ 1 ] } ]
    for(mixed) m:
        m.ref.n = 5
        m.nums[0]++
        m.nums.push(3)
    for(mixed): _.ref.n += 1
    test_eq(mixed[0].ref.n, 6)
    test_seq(mixed[0].nums, [ 2, 3 ])

    // Elements that are references.
    let refs = [ LoopCopyRef { 1 }, LoopCopyRef { 2 } ]
    for(refs) r, i: r.n += i
    for(refs): _.n *= 10
    test_eq(refs[0].n, 10)
    test_eq(refs[1].n, 30)
    loop_copy_reset(refs)
    test_eq(refs[1].n, 0)
    let vecs = [ [ 1, 2 ], [ 3 ] ]
    for(vecs) xs: xs[0] = 9
    test_seq(vecs, [ [ 9, 2 ], [ 9 ] ])

    // Replacing a member of a struct family by a modified copy.
    let shapes:[LoopCopyShape] = [ LoopCopyCircle { 1 }, LoopCopyBox { int2_1 } ]
    for(shapes) shape, i:
        switch shape:
            case LoopCopyCircle:
                var c = shape
                c.radius = 7
                shapes[i] = c
            case LoopCopyBox:
                var b = shape
                b.size.y = 8
                shapes[i] = b
    test_eq("{shapes}", "[LoopCopyCircle\{7\}, LoopCopyBox\{int2\{1, 8\}\}]")

    guard not vm_compiled_mode()
    let copy_error = " is a copy of a vector element: "
    // Fields, nested fields, elements, and every kind of assignment.
    expect_errors("""
        struct outer:
            a:int2
            k:int
        let v = [ outer { int2 { 0, 0 }, 1 } ]
        for(v) p: p.k = 1
        for(v) p, j: p.k += j
        for(v) p: p.k++
        for(v) p: --p.k
        for(v) p: p.a.x = 1
        for(v) p: p.a[1] = 1
        for(v) p: p.a = int2 { 1, 1 }
        for(v) p: p.a += 1
        for(v) p: p.a.x, p.k = 1, 2
        for(v) (p::outer): k = 1
        for(v) p:
            let f = fn: p.k = 1
            f()
        let n = [ int2 { 0, 0 } ]
        for(n) p: p[0] = 1
        for(n) p: p[rnd(2)] |= 1
        let z:float = "s"
        return 1
        """, [ "cannot modify `p.k`, loop variable `p`" + copy_error +
                   "use `v[i].k` to modify the element (`i` being a second loop variable), " +
                   "or a `var` initialized with `p` to modify a copy",
               "cannot modify `p.k`, loop variable `p`" + copy_error +
                   "use `v[j].k` to modify the element, " +
                   "or a `var` initialized with `p` to modify a copy",
               "cannot modify `p.k`",
               "cannot modify `p.k`",
               "use `v[i].a.x` to modify the element",
               "use `v[i].a[1]` to modify the element",
               "use `v[i].a` to modify the element",
               "use `v[i].a` to modify the element",
               "cannot modify `p.k`",
               "cannot modify `p.a.x`",
               "cannot modify `p.k`",
               "cannot modify `p.k`",
               "cannot modify `p[0]`",
               "cannot modify `p[..]`",
               "requires type `float`, got `string`" ])
    // Implicit loop variables, vectors reached in other ways, and ones that can't be.
    expect_errors("""
        class holder:
            items = [ int2 { 0, 0 } ]
        def make(): return [ int2 { 0, 0 } ]
        let h = holder {}
        let nested = [ [ int2 { 0, 0 } ] ]
        for(h.items): _.x = 1
        for h.items: _a.x = _b
        for(nested) n: for(n) p: p.x = 1
        for(nested[0]) p: p.x = 1
        for(make()) p: p.x = 1
        let z:float = "s"
        return 1
        """, [ "loop variable `_`" + copy_error + "use `h.items[i].x`",
               "loop variable `_a`" + copy_error + "use `h.items[_b].x`",
               "use `n[i].x`",
               "use `nested[0][i].x`",
               "loop variable `p`" + copy_error + "use a `var` initialized with `p`",
               "requires type `float`, got `string`" ])
    // Only the specialization of a generic function for structs is an error.
    expect_errors("""
        class ref:
            x = 0
        def f(xs):
            for(xs) x: x.x = 1
        f([ ref {} ])
        f([ int2 { 0, 0 } ])
        return 1
        """, [ "cannot modify `x.x`" ])
    // An element can't be known to be a particular member of a struct family.
    expect_errors("""
        abstract struct shape
        struct circle : shape
            radius:int
        struct box : shape
            size:int
        let shapes:[shape] = [ circle { 1 } ]
        for(shapes) s:
            switch s:
                case circle: s.radius = 2
                case box(size): size = 2
        return 1
        """, [ "cannot modify `s.radius`, loop variable `s`" + copy_error + "use a `var`",
               "cannot modify `s.size`, loop variable `s`" + copy_error + "use a `var`" ])

structs_tests()
loop_copy_tests()
