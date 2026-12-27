#include "lobster/geom.h"
#include "lobster/vmdata.h"
#include "lobster/natreg.h"

extern string BreakPoint(lobster::VM &vm, string_view reason, bool also_flex_dump);

namespace lobster {

// The helpers the generated code calls. The C++ backend calls them directly, the C one thru the
// wrappers in vm.cpp, see vm_ops_jit_table there and CodeGen::Prologue for how the C side
// declares them. They take their operands by value and return their result, except for the
// ones that work on a run of values, like a constructor, which take a pointer to those, and
// the calls to functions and natives that leave more than one value, which work on a stack.

// The function a dynamic dispatch on the class of `self` lands in, which the generated code
// then calls with the signature it knows the dispatch has.
VM_INLINE fun_base_t RtDynDispatch(VM &vm, LObject *self, int vtable_idx) {
    auto start = self->ti(vm).vtable_start;
    auto target = vm.vma.native_vtables[start + vtable_idx];
    assert(target);
    return target;
}

// The same for a value of a struct in an abstract struct family, for which the generated
// code computes the entry from the family index in the value's type slot, the vtables of a
// family's members sitting at one stride, see CodeGen::EmitDynDispatch.
VM_INLINE fun_base_t RtDynDispatchStruct(VM &vm, iint entry) {
    auto target = vm.vma.native_vtables[entry];
    assert(target);
    return target;
}

// The program ends on the value it returned, which comes in as the type the generated code
// holds it as rather than as a Value, so there is one of these per kind of value.
VM_INLINE void RtExitInt(VM &vm, iint ret, type_elem_t ti) {
    vm.EndEval(Value(ret), vm.GetTypeInfo(ti));
}

VM_INLINE void RtExitFloat(VM &vm, double ret, type_elem_t ti) {
    vm.EndEval(Value(ret), vm.GetTypeInfo(ti));
}

VM_INLINE void RtExitFun(VM &vm, fun_base_t ret, type_elem_t ti) {
    vm.EndEval(Value(ret), vm.GetTypeInfo(ti));
}

VM_INLINE void RtExitRef(VM &vm, RefObj *ret, type_elem_t ti) {
    vm.EndEval(Value(ret), vm.GetTypeInfo(ti));
}

VM_INLINE void RtExitVoid(VM &vm) {
    vm.EndEval(NilVal(), vm.GetTypeInfo(TYPE_ELEM_ANY));
}

// The generated code calls builtins directly by their symbol, see CodeGen::EmitNativeCall,
// which puts these around the call when they are compiled in, see LOBSTER_NATIVE_PROFILE.
#if LOBSTER_NATIVE_PROFILE
VM_INLINE ___tracy_c_zone_context RtNativeProfileStart(VM &vm, int nfi) {
    #if LOBSTER_FRAME_PROFILER_GLOBAL
        g_builtin_locations.push_back(vm.vma.nfr.pre_allocated_function_locations[nfi]);
    #endif
    #if LOBSTER_FRAME_PROFILER_BUILTINS
        return ___tracy_emit_zone_begin(&vm.vma.nfr.pre_allocated_function_locations[nfi], true);
    #else
        return ___tracy_c_zone_context();
    #endif
}

VM_INLINE void RtNativeProfileEnd(___tracy_c_zone_context ctx) {
    #if LOBSTER_FRAME_PROFILER_BUILTINS
        ___tracy_emit_zone_end(ctx);
    #else
        (void)ctx;
    #endif
    #if LOBSTER_FRAME_PROFILER_GLOBAL
        g_builtin_locations.pop_back();
    #endif
}
#endif

// A vector or object with room for its elements, which the generated code writes itself.
VM_INLINE LVector *RtNewVec(VM &vm, type_elem_t ti, int len) {
    return vm.NewVec(len, len, ti);
}

// The number of slots is what the type says, and the generated code knows the type, so it
// passes it rather than have the allocation walk the type table to find it again.
VM_INLINE LObject *RtNewObject(VM &vm, type_elem_t ti, int len) {
    assert(len == vm.GetTypeInfo(ti).len);
    return vm.NewObject(len, ti);
}

// Room for one more element in a vector that has none left, which is all a push the generated
// code writes out itself cannot do on its own, see CodeGen::EmitVectorPush.
VM_INLINE void RtVectorGrow(VM &vm, LVector *v) {
    v->Resize(vm, v->maxl ? v->maxl * 2 : 4);
}

// Room for a given number of elements, which is all vector_capacity() written out cannot do
// on its own either, see CodeGen::EmitVectorCapacity.
VM_INLINE void RtVectorResize(VM &vm, LVector *v, iint len) {
    v->Resize(vm, len);
}

// The same for the ones that take an element out, see CodeGen::EmitCodegenBuiltin: the errors,
// named after the builtin that ran into them, and closing the gap the element leaves behind.
[[noreturn]] VM_INLINE void RtVectorEmptyErr(VM &vm, int nfi) {
    vm.BuiltinError(cat(vm.vma.nfr.nfuns[nfi]->name, ": empty vector"));
}

[[noreturn]] VM_INLINE void RtVectorIdxErr(VM &vm, int nfi, iint i, iint len) {
    vm.BuiltinError(cat(vm.vma.nfr.nfuns[nfi]->name, ": index (", i, ") out of range (", len,
                        ")"));
}

VM_INLINE void RtVectorErase(LVector *v, iint i) {
    v->Erase(i);
}

// Room for the element insert() then writes, at an index that may be the end of the vector.
VM_INLINE void RtVectorInsert(VM &vm, LVector *v, int nfi, iint i) {
    if ((uint64_t)i > (uint64_t)v->len) RtVectorIdxErr(vm, nfi, i, v->len);
    v->MakeRoom(vm, i);
}

VM_INLINE LString *RtStrConcatN(VM &vm, LString **strs, int len) {
    iint blen = 0;
    // Find total len.
    for (int i = 0; i < len; i++) blen += strs[i]->len;
    // Just one alloc.
    auto ds = vm.NewString(blen);
    auto dest = (char *)ds->data();
    for (int i = 0; i < len; i++) {
        auto s = strs[i];
        memcpy(dest, s->data(), s->len);
        dest += s->len;
    }
    return ds;
}

// While float div by zero is generally undefined in C++, if it promises to adhere to IEEE754
// we get the desirable result of Inf values instead, and we don't have to check for 0.
// This behavior is similar to what Java/C#/JS already do.
// https://en.cppreference.com/w/cpp/language/operator_arithmetic#Multiplicative_operators
// We do the same for https://en.cppreference.com/w/c/numeric/math/fmod
// Integer div by zero is still a language level runtime error, as is INT_MIN / -1.
// Integer modulo by zero is too, but INT_MIN % -1 is simply 0, see EuclidMod.
static_assert(std::numeric_limits<double>::is_iec559, "IEEE754 floats required");

// Division and modulo are the only arithmetic that stays a call, for the check on the divisor.
// Everything else the code generator emits as the operator it is, see BinExpr.
VM_INLINE void DivCheck(VM &vm, iint a, iint b) {
    if (b <= 0 && b >= -1 && (!b || a == LLONG_MIN)) vm.DivErr(b);
}

VM_INLINE iint RtIDiv(VM &vm, iint a, iint b) {
    DivCheck(vm, a, b);
    return a / b;
}

VM_INLINE iint RtIMod(VM &vm, iint a, iint b) {
    if (!b) vm.DivErr(b);
    return EuclidMod(a, b);
}

VM_INLINE double RtFMod(double a, double b) {
    return fmod(a, b);
}

// A float division the generated code cannot write out, because its divisor is a literal zero,
// see CodeGen::BinExpr.
VM_INLINE double RtFDiv(double a, double b) {
    return a / b;
}

// The square root, which sqrt(), magnitude() and normalize() are written out in terms of:
// the JIT links no libc, so the generated C cannot name the one there. The C++ backend
// inlines this back into the instruction it is.
VM_INLINE double RtSqrt(double a) {
    return sqrt(a);
}

VM_INLINE LString *RtSAdd(VM &vm, LString *a, LString *b) {
    return vm.NewString(a->strv(), b->strv());
}

VM_INLINE iint RtSLt(LString *a, LString *b) { return *a <  *b; }
VM_INLINE iint RtSGt(LString *a, LString *b) { return *a >  *b; }
VM_INLINE iint RtSLe(LString *a, LString *b) { return *a <= *b; }
VM_INLINE iint RtSGe(LString *a, LString *b) { return *a >= *b; }
VM_INLINE iint RtSEq(LString *a, LString *b) { return *a == *b; }
VM_INLINE iint RtSNe(LString *a, LString *b) { return *a != *b; }

// The nillable string comparisons, where nil is equal to nil and to nothing else.
VM_INLINE iint RtSnEq(LString *a, LString *b) {
    if (!a || !b) return a == b;
    return *a == *b;
}

VM_INLINE iint RtSnNe(LString *a, LString *b) {
    if (!a || !b) return a != b;
    return *a != *b;
}

// The same split for a value as a string: the type info still says what it is, since a nilable
// or enum type prints as more than the bits the slot holds.
VM_INLINE LString *RtIntToString(VM &vm, iint a, type_elem_t ti) {
    return vm.ToString(Value(a), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtFloatToString(VM &vm, double a, type_elem_t ti) {
    return vm.ToString(Value(a), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtFunToString(VM &vm, fun_base_t a, type_elem_t ti) {
    return vm.ToString(Value(a), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtRefToString(VM &vm, RefObj *a, type_elem_t ti) {
    return vm.ToString(Value(a), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtStructToString(VM &vm, Value *vals, type_elem_t ti) {
    return vm.StructToString(vals, vm.GetTypeInfo(ti));
}

VM_INLINE bool RtStaticSetThisFrame(VM &vm, int vidx) {
    auto &v = vm.fvars[vidx];
    auto jump = v.ival() < vm.frame_count;
    v = vm.frame_count + 1;
    return jump;
}

VM_INLINE bool RtMemberSetThisFrame(VM &vm, LObject *self, int slot) {
    auto jump = self->At(slot).ival() < vm.frame_count;
    self->SetAt(slot, vm.frame_count + 1);
    return jump;
}

// Only emitted when the tested type is a class with subclasses, otherwise the test is against
// a single type id, which the code generator emits inline, see EmitIsType.
VM_INLINE iint RtIsSubType(VM &vm, LObject *v, int start, int end, int nilres) {
    // The typechecker guarantees the value is statically a class (or nil), so
    // its type info always has a subtype_dfs.
    if (!v) return nilres;
    auto dfs = v->ti(vm).subtype_dfs;
    return start <= dfs && dfs <= end;
}


VM_INLINE void RtAbort(VM &vm) {
    vm.SeriousError("VM internal error: abort");
}

[[noreturn]] VM_INLINE void RtEnumRangeErr(VM &vm) {
    vm.Error("Enum out of range of possible values in switch");
}

// A class indexed at runtime as an lvalue, whose range check needs the type info.
VM_INLINE Value *RtLvalIndexClass(VM &vm, LObject *o, iint i, int offset) {
    RANGECHECK(vm, i, o->Len(vm), o);
    return (Value *)o->FieldSlots() + i + offset;
}

// `a += b` on a string: the result, which is `a` itself grown in place when nothing else holds
// it and there is room, see VM::AppendString. Takes over the reference to `a`.
VM_INLINE LString *RtSAppend(VM &vm, LString *a, LString *b) {
    return vm.AppendString(a, b->strv());
}

// The same for a string in memory.
VM_INLINE void RtLvSAdd(VM &vm, Value *lv, LString *b) {
    *lv = Value(vm.AppendString(lv->sval(), b->strv()));
}

// `a += x` for a value that is not a string, whose text goes onto `a` without a string of its
// own, see VM::AppendToString. Split by kind like the Rt..ToString helpers are.
VM_INLINE LString *RtSAppendInt(VM &vm, LString *a, iint x, type_elem_t ti) {
    return vm.AppendToString(a, Value(x), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtSAppendFloat(VM &vm, LString *a, double x, type_elem_t ti) {
    return vm.AppendToString(a, Value(x), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtSAppendFun(VM &vm, LString *a, fun_base_t x, type_elem_t ti) {
    return vm.AppendToString(a, Value(x), vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtSAppendRef(VM &vm, LString *a, RefObj *x, type_elem_t ti) {
    return vm.AppendToString(a, Value(x), vm.GetTypeInfo(ti));
}

VM_INLINE void RtLvSAddInt(VM &vm, Value *lv, iint x, type_elem_t ti) {
    *lv = Value(vm.AppendToString(lv->sval(), Value(x), vm.GetTypeInfo(ti)));
}

VM_INLINE void RtLvSAddFloat(VM &vm, Value *lv, double x, type_elem_t ti) {
    *lv = Value(vm.AppendToString(lv->sval(), Value(x), vm.GetTypeInfo(ti)));
}

VM_INLINE void RtLvSAddFun(VM &vm, Value *lv, fun_base_t x, type_elem_t ti) {
    *lv = Value(vm.AppendToString(lv->sval(), Value(x), vm.GetTypeInfo(ti)));
}

VM_INLINE void RtLvSAddRef(VM &vm, Value *lv, RefObj *x, type_elem_t ti) {
    *lv = Value(vm.AppendToString(lv->sval(), Value(x), vm.GetTypeInfo(ti)));
}

// `a += v` for a struct of scalars (its slots staged in `vals`), `a += substring(b, start,
// size)` and `a += number_to_string(n, b, mc)`: the text of each goes onto `a` without a string
// of its own.
VM_INLINE LString *RtSAppendStruct(VM &vm, LString *a, Value *vals, type_elem_t ti) {
    return vm.AppendStructToString(a, vals, vm.GetTypeInfo(ti));
}

VM_INLINE LString *RtSAppendSubstring(VM &vm, LString *a, LString *b, iint start, iint size) {
    return vm.AppendString(a, vm.SubstringRange(b, start, size));
}

VM_INLINE LString *RtSAppendNumber(VM &vm, LString *a, iint n, iint b, iint mc) {
    return vm.AppendNumberToString(a, n, b, mc);
}

VM_INLINE void RtLvSAddStruct(VM &vm, Value *lv, Value *vals, type_elem_t ti) {
    *lv = Value(vm.AppendStructToString(lv->sval(), vals, vm.GetTypeInfo(ti)));
}

VM_INLINE void RtLvSAddSubstring(VM &vm, Value *lv, LString *b, iint start, iint size) {
    *lv = Value(vm.AppendString(lv->sval(), vm.SubstringRange(b, start, size)));
}

VM_INLINE void RtLvSAddNumber(VM &vm, Value *lv, iint n, iint b, iint mc) {
    *lv = Value(vm.AppendNumberToString(lv->sval(), n, b, mc));
}

// The functions of an `extern` block, see CodeGen::BindExterns: the address of one, out of the
// first of `libraries` (one per line) that there is.
extern void *RtBindExtern(VM &vm, const char *libraries, const char *symbol, int line,
                          int fileidx);

// The values that are not a number, going to C and coming back. A null pointer is nil, which is
// an error if `fun`, the C function it came from, is given.
VM_INLINE const char *RtToCString(LString *s) { return s ? s->data() : nullptr; }
extern void *RtToCPointer(RefObj *p);
extern LString *RtFromCString(VM &vm, const char *s, const char *fun);
extern RefObj *RtFromCPointer(VM &vm, void *p, const char *type, const char *fun);

}  // namespace lobster
