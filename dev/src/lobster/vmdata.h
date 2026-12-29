// Copyright 2014 Wouter van Oortmerssen. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef LOBSTER_VMDATA
#define LOBSTER_VMDATA

namespace lobster {

// For debugging hairier issues.
#define VM_EXTRA_CHECKING 0

#ifdef NDEBUG
    // Inlining the base VM ops allows for a great deal of optimisation,
    // collapsing a lot of code.
    #ifdef _WIN32
        #define VM_INLINE __forceinline
    #else
        #define VM_INLINE inline __attribute__((always_inline))
    #endif
    #define VM_INLINEM VM_INLINE
#else
    // Inlining things causes a code explosion in debug, so use static instead.
    #define VM_INLINE static inline
    #define VM_INLINEM inline
#endif

// This is the runtime equivalent of the compile-time ValueType enum.
enum RTType : int {
    // refc types are negative
    RTT_MINVMTYPES = -8,
    RTT_INVALID = -7,     // Aka ANY.
    RTT_VALUEBUF = -6,    // only used as memory type for vector/coro buffers, not used by Value.
    RTT_STRUCT_R = -5,
    RTT_RESOURCE = -4,
    RTT_STRING = -3,
    RTT_CLASS = -2,
    RTT_VECTOR = -1,
    RTT_NIL = 0,          // Only used as the type of a nullptr value in debug mode, not a nillable type, see is_nil.
    RTT_INT,
    RTT_FLOAT,
    RTT_FUNCTION,
    RTT_STRUCT_S,
    // Here the compile time variant has enums that are not present at runtime.
    RTT_MAXVMTYPES
};

inline bool RTIsRef(RTType t) { return t <  RTT_NIL; }
inline bool RTIsRefNil(RTType t) { return t <= RTT_NIL; }
inline bool RTIsStruct(RTType t) { return t == RTT_STRUCT_R || t == RTT_STRUCT_S; }
inline bool RTIsUDT(RTType t) { return t == RTT_CLASS || RTIsStruct(t); }

inline string_view BaseTypeName(RTType t) {
    static const char *typenames[] = {
        "invalid",
        "<value_buffer>",
        "struct_ref",
        "resource", "string", "class", "vector",
        "nil",
        "int",
        "float",
        "function",
        "struct_scalar",
        "numeric_struct",
    };
    if (t <= RTT_MINVMTYPES || t >= RTT_MAXVMTYPES) {
        assert(false);
        return "<internal-error-type>";
    }
    return typenames[t - RTT_MINVMTYPES - 1];
}

enum type_elem_t : int {  // Strongly typed element of typetable.
    // These must correspond to typetable init in Codegen constructor.
    TYPE_ELEM_UNDEFINED = -1,
    TYPE_ELEM_INT = 0,  // This has -1 for its enumidx.
    TYPE_ELEM_FLOAT = 3,
    TYPE_ELEM_STRING = 5,
    TYPE_ELEM_RESOURCE = 7,
    TYPE_ELEM_ANY = 9,
    TYPE_ELEM_VALUEBUF = 11,
    TYPE_ELEM_VECTOR_OF_INT = 13,   // 2 each.
    TYPE_ELEM_VECTOR_OF_FLOAT = 16,
    TYPE_ELEM_VECTOR_OF_STRING = 19,
    TYPE_ELEM_VECTOR_OF_VECTOR_OF_INT = 22,
    TYPE_ELEM_VECTOR_OF_VECTOR_OF_FLOAT = 25,
    TYPE_ELEM_VECTOR_OF_RESOURCE = 28,
    TYPE_ELEM_VECTOR_OF_FLOAT4 = 103,
    TYPE_ELEM_VECTOR_OF_VECTOR_OF_FLOAT4 = 106,
    // A second entry for string, identical to TYPE_ELEM_STRING, that only the string constants
    // the generated code carries are of, so that a builtin about to write into a string can tell
    // one from a dynamically allocated string by its type index alone, see VM::Writable. Code
    // that compares type indices rather than kinds must treat the two as the same type, see
    // RefEqual and CodeGen::EmitIsType.
    TYPE_ELEM_STRING_CONST = 109,
};

struct VM;

// The family index of a struct in an abstract struct family (see TypeInfo::IsFamilyStruct) is
// the low 8 bits of its first slot, which is all of it unless fields share the slot (see
// SField::bits), so it is always read the same way, and a family has at most 256 members.
const int FAMILY_INDEX_BITS = 8;
inline iint FamilyIndexOf(iint type_slot) { return type_slot & ((1 << FAMILY_INDEX_BITS) - 1); }

// One slot of a struct or class type, see TypeInfo::elemtypes.
struct TIField {
    type_elem_t type;
    type_elem_t parent;
    // The default value of the slot, 0 for none. For a slot holding several fields (see
    // packed), the whole slot with the defaults of all of them in it, none if any lacks one.
    type_elem_t defval;
    // For a slot that holds fields stored in part of it (see FieldInfo): the offset in the
    // type table of their count, followed by a PackedField each. -1 otherwise.
    type_elem_t packed;
};

// One of the fields a slot holds in part of itself, see TIField::packed.
struct PackedField {
    type_elem_t type;
    int bitoff;
    int bits;
};

// The enumidx of an int that is a typeid, i.e. an offset into the type table, which means
// nothing to any other build of the program, so the readers refuse to read one from data.
const int TYPEID_ENUMIDX = -2;

struct TypeInfo {
    RTType t;
    type_elem_t is_nil;    // If not 0, offset to non-nil version.
    union {
        type_elem_t subt;  // RTT_VECTOR
        struct {           // RTT_CLASS, RT_STRUCT_*
            int structidx;
            int len;
            // RTT_CLASS, and a struct in an abstract struct family, whose values carry
            // their dynamic type in their first slot, see IsFamilyStruct. Negative for
            // other structs, which have no dynamic type to dispatch on.
            int vtable_start;
            int refbitmask;    // RTT_STRUCT_R: references in the first ref_mask_bits slots.
            type_elem_t superclass;
            int serializable_id;
            // Pre-order index over the inheritance forest, such that the
            // indices of any UDT's subtree form a contiguous range, allowing
            // ISSUBTYPE to test subtype membership with a single range check.
            int subtype_dfs;
            // For a struct in an abstract struct family (see IsFamilyStruct): the root of
            // the family, this member's pre-order index within it (what a value's type slot
            // holds), and on the root only, how many members it has, which follow the
            // elemtypes, see FamilyMembers. Negative otherwise.
            type_elem_t family_root;
            int family_index;
            int family_size;
            TIField elemtypes[1];  // len elems.
        };
        int enumidx;       // RTT_INT, -1 if not an enum, or TYPEID_ENUMIDX.
        int sfidx;         // RTT_FUNCTION;
    };

    TypeInfo() = delete;
    TypeInfo(const TypeInfo &) = delete;
    TypeInfo &operator=(const TypeInfo &) = delete;

    string Debug(VM &vm, bool rec = true) const;
    void Print(VM &vm, string &sd, void *ref) const;

    type_elem_t GetElemOrParent(iint i) const {
        auto pti = elemtypes[i].parent;
        return pti >= 0 ? pti : elemtypes[i].type;
    }

    type_elem_t SingleType() const {
        if (!len) return TYPE_ELEM_ANY;
        for (int i = 1; i < len; i++)
            if (elemtypes[i].type != elemtypes[0].type)
                return TYPE_ELEM_ANY;
        return elemtypes[0].type;
    }

    bool IsTypeId() const { return t == RTT_INT && enumidx == TYPEID_ENUMIDX; }

    static constexpr int ref_mask_bits = 32;
    bool IsRefSlot(const VM &vm, int slot) const;
    bool AllRefSlots() const {
        assert(t == RTT_STRUCT_R);
        return len <= ref_mask_bits && (uint32_t)refbitmask == (1ULL << len) - 1;
    }

    // A struct in an abstract struct family: all members of one have the same slots, of
    // which only some are its fields (which the metadata says, by their offsets, in
    // whatever order the layout gave them), the first holds the family index of the
    // value's dynamic type, and the rest are padding.
    bool IsFamilyStruct() const { return RTIsStruct(t) && family_root >= 0; }
    // On the root of a family: the type of each of its members, by family index.
    const type_elem_t *FamilyMembers() const {
        return (const type_elem_t *)(elemtypes + len);
    }
    // Whether such a struct is one no value is of (the abstract ones), which is what
    // having no type id to default construct a value with says.
    bool IsAbstractFamilyStruct() const { return IsFamilyStruct() && !elemtypes[0].defval; }
};

inline int64_t UDTTypeTableEntries(int64_t slots) {
    return (int64_t)(offsetof(TypeInfo, elemtypes) / sizeof(type_elem_t)) +
           slots * (int64_t)(sizeof(TIField) / sizeof(type_elem_t));
}

struct Value;
struct LString;
struct LVector;
struct LObject;

struct PrintPrefs {
    iint depth;
    iint budget;
    bool quoted;
    iint decimals;
    int cycles = -1;
    int indent = 0;
    int cur_indent = 0;

    PrintPrefs(iint _depth, iint _budget, bool _quoted, iint _decimals)
        : depth(_depth), budget(_budget), quoted(_quoted), decimals(_decimals) {}
};

// ANY memory allocated by the VM must inherit from this, so we can identify leaked memory
struct DynAlloc {
    type_elem_t tti;  // offset into the VM's typetable
    const TypeInfo &ti(VM &vm) const;

    DynAlloc(type_elem_t _tti) : tti(_tti) {}
};

// Reference count operation statistics, see --rcstats: the generated code counts every inc
// and dec it executes per site the code generator handed out (see CodeGen::RcStatCall), and
// the VM counts the ones its own C++ does (builtins, deleting the contents of objects and
// vectors, globals given up at scope exit).
struct RcStatSite { string desc; string tag; bool inc; };
extern bool g_rcstats_enabled;
extern vector<RcStatSite> g_rcstat_sites;
extern vector<int64_t> g_rcstat_counts;
extern int64_t g_rcstat_vm_inc, g_rcstat_vm_dec;
extern string RcStatsReport(size_t top_n);

struct RefObj : DynAlloc {
    int refc = 1;

    RefObj(type_elem_t _tti) : DynAlloc(_tti) {}

    void Inc() {
        assert(refc > 0);  // Should never be "re-vived".
        refc++;
        if (g_rcstats_enabled) g_rcstat_vm_inc++;
    }

    void Dec(VM &vm) {
        refc--;
        if (g_rcstats_enabled) g_rcstat_vm_dec++;
        if (refc <= 0) {
            DECDELETE(vm);
        }
    }

    void CycleStr(string &sd) const { append(sd, "_", -refc, "_"); }

    bool CycleCheck(string &sd, PrintPrefs &pp) {
        if (pp.cycles >= 0) {
            if (refc < 0) { CycleStr(sd); return true; }
            refc = -(++pp.cycles);
        }
        return false;
    }

    void DECDELETE(VM &vm);

    uint64_t Hash(VM &vm);

    string TypeName(VM &vm) {
        auto &t = ti(vm);
        string sd;
        t.Print(vm, sd, this);
        return sd;
    }
};

extern bool RefEqual(VM &vm, const RefObj *a, const RefObj *b, bool structural);
extern void RefToString(VM &vm, string &sd, const RefObj *ro, PrintPrefs &pp);

struct LString : RefObj {
    iint len;    // has to match the Value integer type, since we allow the length to be obtained
    LString(iint _l);

    const char *data() const { return (char *)(this + 1); }
    string_view strv() const { return string_view(data(), (size_t)len); }
    string_view_nt strvnt() const { return string_view_nt(strv()); }

    void ToString(string &sd, PrintPrefs &pp);

    void DeleteSelf(VM &vm);

    bool operator==(LString &o) { return strv() == o.strv(); }
    bool operator!=(LString &o) { return strv() != o.strv(); }
    bool operator< (LString &o) { return strv() <  o.strv(); }
    bool operator<=(LString &o) { return strv() <= o.strv(); }
    bool operator> (LString &o) { return strv() >  o.strv(); }
    bool operator>=(LString &o) { return strv() >= o.strv(); }

    uint64_t Hash();

    size_t MemoryUsage() const {
        return sizeof(LString) + len + 1;
    }
};

struct ResourceType;
extern ResourceType *g_resource_type_list;

struct Resource : NonCopyable {
    virtual ~Resource() {}
    virtual size_t2 MemoryUsage() const {
        return size_t2(sizeof(Resource), 0);
    }
    virtual void Dump(string &) {};
};

struct LResource : RefObj {
    const ResourceType *type;
    Resource *res;

    LResource(const ResourceType *t, Resource *res);

    void ToString(string &sd);
    void DeleteSelf(VM &vm);

    size_t2 MemoryUsage() const {
        return res->MemoryUsage() + size_t2(sizeof(LResource), 0);
    }
};

template <typename T> requires std::is_base_of_v<Resource, T> struct LResourceRefCPointer {
private:
    LResource *value = nullptr;
    VM *vm = nullptr;

public:
    LResourceRefCPointer() = default;

    explicit LResourceRefCPointer(LResource *value, VM &_vm) : value(value), vm(&_vm) {
        // Since we get a value here from NewResource with a refc==1, we don't inc here.
    }

    LResourceRefCPointer(const LResourceRefCPointer &other) : value(other.value), vm(other.vm) {
        if (value) value->Inc();
    }

    LResourceRefCPointer(LResourceRefCPointer &&other) : value(other.value), vm(other.vm) {
        other.value = nullptr;
    }

    LResourceRefCPointer &operator=(const LResourceRefCPointer &rhs) {
        reset();
        value = rhs.value;
        vm = rhs.vm;
        if (value) value->Inc();
        return *this;
    }

    LResourceRefCPointer &operator=(LResource *new_value) {
        assert(vm);  // If assigning a default init, use a LResourceRefCPointer rhs.
        reset();
        value = new_value;
        value->Inc();
        return *this;
    }

    LResourceRefCPointer &operator=(LResourceRefCPointer &&rhs) {
        reset();
        value = rhs.value;
        vm = rhs.vm;
        rhs.value = nullptr;
        return *this;
    }

    ~LResourceRefCPointer() {
        reset();
    }

    void reset() {
        if (!value) return;
        LResource *old_value = value;
        value = nullptr;
        assert(vm);
        old_value->Dec(*vm);
    }

    T *operator->() {
        assert(value);
        return (T *)value->res;
    }

    const T *operator->() const {
        assert(value);
        return (const T *)value->res;
    }

    T &operator*() {
        assert(value);
        return *(T *)value->res;
    }

    T *get() {
        assert(value);
        return (T *)value->res;
    }

    const T *get() const {
        assert(value);
        return (const T *)value->res;
    }

    T *get_or_nil() {
        return value ? (T *)value->res : nullptr;
    }

    const T *get_or_nil() const {
        return value ? (const T *)value->res : nullptr;
    }

    LResource *get_lresource() {
        return value;
    }

    LResource *inc_lresource() {
        value->Inc();
        return value;
    }

    LResource *move_lresource() {
        LResource *old_value = value;
        value = nullptr;
        return old_value;
    }
};

// All that is left of the stack the VM used to work on: the array a stack trace dumps the
// locals of a frame from, see PushFunId.
typedef Value *StackPtr;

// A generated function takes its arguments and returns its result the way its signature says,
// see CodeGen::FunSignature. This is the type they are all stored as, and the actual type of
// the ones that take nothing and return nothing, which is what a function value called from
// native code is.
typedef void (*fun_base_t)(VM &);
#if VM_JIT_MODE
    extern "C" const void *vm_ops_jit_table[];
#else
    extern "C" void compiled_entry_point(VM &vm);
#endif

// The most values a non-local return can pass to the function it returns from, see VMBase.
const int MAX_RETURN_SLOTS = 64;

// Exceptions cannot always be thrown past jitted code, see VM::JitNeedsLongJmp for which cases.
// This only compiles in the setjmp/longjmp machinery for those; whether it gets used is a runtime
// decision, since one binary can run either JIT backend.
// (Note this used to test defined(VM_JIT_MODE), which is always true, so a non-JIT build on Linux
// took the longjmp path even though there was never any jitted code on its stack.)
#if VM_JIT_MODE && defined(USE_EXCEPTION_HANDLING)
    #define VM_USE_LONGJMP 1
#else
    #define VM_USE_LONGJMP 0
#endif

// These pointer types are for use inside Value below. In most other parts of the code we
// use naked pointers.
#if _WIN64 || __amd64__ || __x86_64__ || __ppc64__ || __LP64__
    // We use regular pointers.
    typedef LString *LStringPtr;
    typedef LVector *LVectorPtr;
    typedef LObject *LObjectPtr;
    typedef LResource *LResourcePtr;
    typedef RefObj *RefObjPtr;
    typedef TypeInfo *TypeInfoPtr;
    typedef fun_base_t FunPtr;
#else
    // We use this special pointer type to represent a 32-bit pointer inside a
    // 64-bit value.
    // This is necessary because we want all values to be exactly the same size,
    // to be able to test for 0, etc, so we can't have unused bits in the union.
    template<typename T> class ExpandedPtr {
        uint64_t c;
      public:
        ExpandedPtr() = default;
        ExpandedPtr(const T p) : c((uint64_t)p) {}
        T get() const { return (T)c; }
        operator T () const { return (T)c; }
        T operator->() const { return (T)c; }
    };
    typedef ExpandedPtr<LString *> LStringPtr;
    typedef ExpandedPtr<LVector *> LVectorPtr;
    typedef ExpandedPtr<LObject *> LObjectPtr;
    typedef ExpandedPtr<LResource *> LResourcePtr;
    typedef ExpandedPtr<RefObj *> RefObjPtr;
    typedef ExpandedPtr<TypeInfo *> TypeInfoPtr;
    typedef ExpandedPtr<fun_base_t> FunPtr;
#endif

static_assert(sizeof(iint) == sizeof(double) && sizeof(iint) == sizeof(RefObjPtr),
              "typedefs need fixing");

struct ToFlexBufferContext {
    VM &vm;
    flexbuffers::Builder builder;

    bool ignore_unsupported_types = false;
    bool cycle_detect = false;
    map<LObject *, flexbuffers::Builder::Value> seen_objects;

    iint max_depth = 100;
    iint cur_depth = 0;

    string max_depth_hit;
    flexbuffers::Builder::Value max_depth_hit_value;
    string cycle_hit;

    PrintPrefs pp = PrintPrefs(2, 50, true, -1);

    bool save_default_value_fields = false;

    ToFlexBufferContext(VM &vm, size_t initial_size, flexbuffers::BuilderFlag flags)
        : vm(vm), builder(initial_size, flags) {}
};

struct Value {
    private:
    union {
        // All these types must all be exactly 64-bits, even in 32-bit builds.

        // Non-reference values.
        iint ival_;      // scalars stored as pointer-sized versions.
        double fval_;
        FunPtr ip_;

        // Reference values (includes NULL if nillable version).
        LStringPtr sval_;
        LVectorPtr vval_;
        LObjectPtr oval_;
        LResourcePtr xval_;

        // Generic reference access.
        RefObjPtr ref_;

        // Temp: for inline structs.
        TypeInfoPtr ti_;
    };
    public:
    VM_INLINEM iint        ival   () const { return ival_;        }
    VM_INLINEM double      fval   () const { return fval_;        }
    VM_INLINEM int         intval () const { return (int)ival_;   }
    VM_INLINEM float       fltval () const { return (float)fval_; }
    VM_INLINEM LString    *sval   () const { return sval_;        }
    VM_INLINEM LString    *svalnil() const { return sval_;        }
    VM_INLINEM LVector    *vval   () const { return vval_;        }
    VM_INLINEM LVector    *vvalnil() const { return vval_;        }
    VM_INLINEM LObject    *oval   () const { return oval_;        }
    VM_INLINEM LObject    *ovalnil() const { return oval_;        }
    VM_INLINEM LResource  *xval   () const { return xval_;        }
    VM_INLINEM LResource  *xvalnil() const { return xval_;        }
    VM_INLINEM RefObj     *ref    () const { return ref_;         }
    VM_INLINEM RefObj     *refnil () const { return ref_;         }
    VM_INLINEM FunPtr      ip     () const { return ip_;          }
    VM_INLINEM void       *any    () const {                                                       return ref_;         }
    // A global still holds a nil before its initializer has run, which the code that only
    // saves and restores one has to read past, see CodeGen::DefineFunction.
    VM_INLINEM iint        ivalnil() const { return ival_;        }
    VM_INLINEM double      fvalnil() const { return fval_;        }
    VM_INLINEM FunPtr      ipnil  () const { return ip_;          }
    // The whole payload without regard for what it holds, for comparing two structs slot by
    // slot: a struct can mix field types, so there is nothing to assert per slot.
    VM_INLINEM iint        bits   () const {                                                       return ival_;        }
    // The reference whatever the tag says, for generated code, which knows the static type.
    VM_INLINEM RefObj     *refany () const {                                                       return ref_;         }
    VM_INLINEM TypeInfo   *tival  () const { return ti_;          }

    template<typename T> T ifval() const {
        if constexpr (std::is_floating_point<T>()) { return (T)fval_; }
        else                                  { return (T)ival_; }
    }

    VM_INLINEM void setival(iint i)   { ival_ = i; }
    VM_INLINEM void setfval(double f) { fval_ = f; }

    // We have NO default constructor! This is because a) doing so is typically an error,
    // you should always construct these values with an actual contained value, and b)
    // supplying a default constructor that initializes to 0/RT_UNDEFINED would lead to
    // cases where silently these are used, causing inefficiency (and errors).
    // Instead, in the few places you actually need a default value, use NilVal().
    #if VM_JIT_MODE==0
    // FIXME: Sadly, we rely on uninitialized Value's for a certain level of optimization in
    // the C++ AOT builds.
    Value() {}
    #endif

    // We underlying types here, because types like int64_t etc can be defined as different types
    // on different platforms, causing ambiguities between multiple types that are long or long long
    VM_INLINEM Value(int i)                : ival_((iint)i)      {}
    VM_INLINEM Value(unsigned int i)       : ival_((iint)i)      {}
    VM_INLINEM Value(long i)               : ival_((iint)i)      {}
    VM_INLINEM Value(unsigned long i)      : ival_((iint)i)      {}
    VM_INLINEM Value(long long i)          : ival_((iint)i)      {}
    VM_INLINEM Value(unsigned long long i) : ival_((iint)i)      {}
    VM_INLINEM Value(bool b)               : ival_(b)      {}
    VM_INLINEM Value(float f)              : fval_(f)    {}
    VM_INLINEM Value(double f)             : fval_((double)f)    {}
    VM_INLINEM Value(FunPtr i)             : ip_(i) {}

    VM_INLINEM Value(LString *s)         : sval_(s)     {}
    VM_INLINEM Value(LVector *v)         : vval_(v)     {}
    VM_INLINEM Value(LObject *s)         : oval_(s)      {}
    VM_INLINEM Value(LResource *r)       : xval_(r)   {}
    VM_INLINEM Value(RefObj *r)          : ref_(r)        {}

    VM_INLINEM Value(TypeInfo *ti) : ti_(ti) {}

    VM_INLINEM bool True() const { return ival_ != 0; }
    VM_INLINEM bool False() const { return ival_ == 0; }

    inline void LTINCRT() {
        ref_->Inc();
    }
    inline void LTINCRTNIL() {
        // Can't assert RTIsRefNil here, since scalar 0 are valid NIL values due to e.g. and/or.
        if (ref_) LTINCRT();
    }
    inline void LTINCTYPE(RTType t) {
        if(RTIsRefNil(t)) LTINCRTNIL();
    }

    inline void LTDECRT(VM &vm) const {  // we already know its a ref type
        ref_->Dec(vm);
    }
    inline void LTDECRTNIL(VM &vm) const {
        // Can't assert RTIsRefNil here, since scalar 0 are valid NIL values due to e.g. and/or.
        if (ref_) LTDECRT(vm);
    }
    inline void LTDECTYPE(VM &vm, RTType t) const {
        if (RTIsRefNil(t)) LTDECRTNIL(vm);
    }

    void ToString(VM &vm, string &sd, const TypeInfo &ti, PrintPrefs &pp) const;
    void ToStringBase(VM &vm, string &sd, RTType t, PrintPrefs &pp) const;

    // `defval` is the default of the field this is the value of (0 / 0.0 for none), which a
    // scalar equal to it is not written for, unless the context says to.
    void ToFlexBuffer(ToFlexBufferContext &fbc, RTType t, string_view key, Value defval) const;
    void ToLobsterBinary(VM &vm, vector<uint8_t> &buf, RTType t) const;

    bool Equal(VM &vm, RTType vtype, Value o, RTType otype, bool structural) const;
    uint64_t Hash(VM &vm, RTType vtype);
    Value CopyRef(VM &vm, iint depth);
};


// A run of slots that hold one numeric type, read and written in place as the array of that
// type it is, which is what the elements of a vector of one are, see LVector::ElemSlots.
template<typename T, int N> struct InlineVec {
    T *vals;

    InlineVec(void *v) : vals((T *)v) {}
};

template<typename T> inline T *AllocSubBuf(VM &vm, iint size, type_elem_t tti);
template<typename T> inline void DeallocSubBuf(VM &vm, T *v, iint size);

// Slot `i` of a run of them, where the run may be storage the generated code holds as the types
// its values are rather than as Values, which is what the fields of an object are, see
// CodeGen::UDTName. Copying the bytes is what makes that defined whatever it was stored as, and
// costs nothing: a slot is the size of a register, so this is the load it looks like.
static_assert(std::is_trivially_copyable<Value>::value, "a slot is copied as bytes");

VM_INLINE Value LoadSlot(const void *slots, iint i) {
    Value v(0);
    memcpy(&v, (const char *)slots + i * ssizeof<Value>(), sizeof(Value));
    return v;
}

VM_INLINE void StoreSlot(void *slots, iint i, Value v) {
    memcpy((char *)slots + i * ssizeof<Value>(), &v, sizeof(Value));
}

// The run that starts at slot `i` of this one, for the walkers that step into a struct.
VM_INLINE const void *SubSlots(const void *slots, iint i) {
    return (const char *)slots + i * ssizeof<Value>();
}

// A field of a struct or class as the runtime sees it: its (declared) type, the slot it is
// in, and when it is stored in only part of that slot, sharing it with other such fields
// (declared as `x:int<8>`, see SField::bits), which bits. That is all the runtime has to
// know about how a field is stored: whatever that is, it is read and written as the whole
// int or float it is, see LoadField / StoreField, and the fields of a type come from
// VM::ForEachField.
struct FieldInfo {
    type_elem_t type;
    iint slot;
    // 0 bits is a field that is its whole slot (or slots, for a nested struct).
    int bitoff;
    int bits;
    // With bits: the bits are those of a 32-bit float, rather than an int.
    bool isfloat;
    // The default of the field, 0 for none: of a value of its type for a whole field, and for
    // one stored in part of its slot that of the whole slot, see TIField::defval.
    type_elem_t defval;
};

// The bits of a 32-bit float as an int and back, which is how a float field stored in part of
// its slot sits in it, see FieldInfo. The generated code does the same, see CodeGen::Prologue.
inline iint PackFloat32(double d) {
    auto f = (float)d;
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return (iint)u;
}
inline double UnpackFloat32(iint bits) {
    auto u = (uint32_t)bits;
    float f;
    memcpy(&f, &u, sizeof(f));
    return (double)f;
}

// The value of a field out of the slots of the struct or object it is in, whole as the type
// it is: an int stored in part of its slot is sign extended, a float stored as 32 bits is
// widened. Not for a nested struct field, which is its slots.
VM_INLINE Value LoadField(const void *slots, const FieldInfo &f) {
    if (!f.bits) return LoadSlot(slots, f.slot);
    auto w = LoadSlot(slots, f.slot).ival();
    if (f.isfloat) return Value(UnpackFloat32(w >> f.bitoff));
    return Value((iint)((uint64_t)w << (64 - f.bitoff - f.bits)) >> (64 - f.bits));
}

// The reverse, which leaves the other bits of the slot as they are: those of the other fields
// in it, and 0 for the ones no field has, which every way of making such a slot ensures.
VM_INLINE void StoreField(void *slots, const FieldInfo &f, Value v) {
    if (!f.bits) {
        StoreSlot(slots, f.slot, v);
        return;
    }
    auto mask = (((uint64_t)1 << f.bits) - 1) << f.bitoff;
    auto bits = f.isfloat ? (uint64_t)PackFloat32(v.fval()) : (uint64_t)v.ival();
    auto w = (uint64_t)LoadSlot(slots, f.slot).ival();
    w = (w & ~mask) | ((bits << f.bitoff) & mask);
    StoreSlot(slots, f.slot, Value((iint)w));
}

// Slots read out into Values that go back where they came from, for whoever has to work on a
// run of them as Values, which the storage they live in may not be, see LoadSlot.
struct SlotCopy {
    void *slots = nullptr;
    vector<Value> vals;

    Value *Of(void *s, iint n) {
        slots = s;
        for (iint i = 0; i < n; i++) vals.push_back(LoadSlot(s, i));
        return vals.data();
    }

    ~SlotCopy() {
        for (auto [i, v] : enumerate(vals)) StoreSlot(slots, (iint)i, v);
    }
};

struct LObject : RefObj {
    LObject(type_elem_t _tti) : RefObj(_tti) {}

    // FIXME: reduce the use of these.
    iint Len(VM &vm) const { return ti(vm).len; }

    // The slots its fields live in, which the generated code holds as the types those fields
    // are rather than as Values, see CodeGen::UDTName. That is why everything below reads and
    // writes them a byte at a time, see LoadSlot: reading an object as another type than it
    // was stored as is only defined that way.
    void *FieldSlots() const { return (void *)(this + 1); }

    // These may only be called from a context where i < len has already been ensured/asserted.
    Value At(iint i) const { return LoadSlot(FieldSlots(), i); }
    void SetAt(iint i, Value v) { StoreSlot(FieldSlots(), i, v); }

    void DeleteSelf(VM &vm);

    // This may only be called from a context where i < len has already been ensured/asserted.
    const TypeInfo &ElemTypeS(VM &vm, iint i) const;
    const TypeInfo &ElemTypeSP(VM &vm, iint i) const;
    // Same, for loops that already have our own TypeInfo in hand and shouldn't fetch it per elem.
    static const TypeInfo &ElemTypeSOf(VM &vm, const TypeInfo &oti, iint i);

    void ToString(VM &vm, string &sd, PrintPrefs &pp);
    void ToFlexBuffer(ToFlexBufferContext &fbc);
    void ToLobsterBinary(VM &vm, vector<uint8_t> &buf);

    bool Equal(VM &vm, const LObject &o) const {
        // RefObj::Equal has already guaranteed the typeoff's are the same.
        auto &oti = ti(vm);
        assert(oti.len == o.Len(vm));
        for (iint i = 0; i < oti.len; i++) {
            auto et = ElemTypeSOf(vm, oti, i).t;
            if (!At(i).Equal(vm, et, o.At(i), et, true))
                return false;
        }
        return true;
    }

    void CopyElemsShallow(const void *from, iint len) {
        memcpy(FieldSlots(), from, (size_t)len * sizeof(Value));
    }

    void IncRefElems(VM &vm, iint len) {
        auto &oti = ti(vm);
        for (iint i = 0; i < len; i++) {
            At(i).LTINCTYPE(ElemTypeSOf(vm, oti, i).t);
        }
    }

    void CopyRefElemsDeep(VM &vm, iint len, iint depth) {
        auto &oti = ti(vm);
        for (iint i = 0; i < len; i++) {
            if (RTIsRefNil(ElemTypeSOf(vm, oti, i).t)) SetAt(i, At(i).CopyRef(vm, depth));
        }
    }

    size_t MemoryUsage(VM &vm) const {
        return sizeof(LObject) + Len(vm) * sizeof(iint);
    }
};

struct LVector : RefObj {
    iint len;    // has to match the Value integer type, since we allow the length to be obtained
    iint maxl;
    iint width;  // TODO: would be great to not have to store this.

    private:
    Value *v;   // use At()

    public:
    LVector(VM &vm, iint _initial, iint _max, type_elem_t _tti);

    ~LVector() { assert(0); }   // destructed by DECREF

    ssize_t SLen() const {
        return (ssize_t)len;
    }

    void DeallocBuf(VM &vm) {
        if (v) DeallocSubBuf(vm, v, maxl * width);
    }

    void DestructElementRange(VM &vm, iint from, iint to);
    void IncElementRange(VM &vm, iint from, iint to);

    void DeleteSelf(VM &vm);

    const TypeInfo &ElemType(VM &vm) const;

    void Resize(VM &vm, iint newmax);

    void MinCapacity(VM& vm, iint newmax) {
        if (newmax > maxl) Resize(vm, newmax);
    }

    void Push(VM &vm, Value val) {
        assert(width == 1);
        if (len == maxl) Resize(vm, maxl ? maxl * 2 : 4);
        StoreSlot(v, len++, val);
    }

    Value Pop() {
        assert(width == 1);
        return LoadSlot(v, --len);
    }

    // Closes the gap the element at `i` leaves behind, which whoever took it out owns now, so
    // unlike Remove() below nothing here is destructed.
    void Erase(iint i) {
        assert(i >= 0 && i < len);
        t_memmove(v + i * width, v + (i + 1) * width, (len - i - 1) * width);
        len--;
    }

    // Room for one more element at i, which the caller then writes, see
    // CodeGen::EmitVectorInsert. Making it right at the end is legal, hence the <=.
    void MakeRoom(VM &vm, iint i) {
        assert(i >= 0 && i <= len);
        if (len + 1 > maxl) Resize(vm, std::max(len + 1, maxl ? maxl * 2 : 4));
        t_memmove(v + (i + 1) * width, v + i * width, (len - i) * width);
        len++;
    }

    void Remove(VM &vm, iint i, iint n);
    void Truncate(VM &vm, iint n);

    // The slots its elements live in, which the generated code holds as the types those
    // elements are rather than as Values, see CodeGen::ElemName. That is why everything below
    // reads and writes them a byte at a time, see LoadSlot.
    void *ElemSlots() const { return (void *)v; }

    // The slots of one element, for whoever reads several of them at once.
    void *AtSt(iint i) const {
        assert(i < len);
        return (void *)SubSlots(v, i * width);
    }

    Value AtS(iint i) const {
        assert(i < len && width == 1);
        return LoadSlot(v, i);
    }
    void SetAtS(iint i, Value val) {
        assert(i < len && width == 1);
        StoreSlot(v, i, val);
    }

    Value AtSub(iint i, int off) const {
        assert(i < len);
        return LoadSlot(v, i * width + off);
    }

    Value AtSlot(iint i) const {
        assert(i < len * width);
        return LoadSlot(v, i);
    }
    void SetAtSlot(iint i, Value val) {
        assert(i < len * width);
        StoreSlot(v, i, val);
    }


    void Append(VM &vm, LVector *from, iint start, iint amount);

    void ToString(VM &vm, string &sd, PrintPrefs &pp);
    void ToFlexBuffer(ToFlexBufferContext &fbc);
    void ToLobsterBinary(VM &vm, vector<uint8_t> &buf);

    bool Equal(VM &vm, const LVector &o) const;

    void CopyElemsShallow(const void *from) {
        memcpy(v, from, (size_t)(len * width) * sizeof(Value));
    }

    void IncRefElems(VM &vm) {
        IncElementRange(vm, 0, len);
    }

    void CopyRefElemsDeep(VM &vm, iint depth) {
        auto &eti = ElemType(vm);
        if (!RTIsRefNil(eti.t)) return;
        for (int j = 0; j < width; j++) {
            if (eti.t != RTT_STRUCT_R || eti.IsRefSlot(vm, j)) {
                for (iint i = 0; i < len; i++) {
                    auto l = i * width + j;
                    SetAtSlot(l, AtSlot(l).CopyRef(vm, depth));
                }
            }
        }
    }

    type_elem_t SingleType(VM &vm);

    size_t MemoryUsage() const {
        return sizeof(LVector) + len * width * sizeof(iint);
    }
};

// The code we generate mirrors LVector and LString so it can read a length or an element without
// going thru a call, see CodeGen::Prologue. This is the layout that mirror assumes: moving or
// resizing a field without updating it there fails the build right here. The generated code also
// hands its own idea of these back to Entry(), which catches the C compiler laying them out
// differently from the C++ one.
#if defined(__GNUC__) || defined(__clang__)
    // offsetof is only conditionally supported on a type with data members in both a base and
    // itself, which all the compilers we build with do, they just want to be asked.
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif
static_assert(offsetof(LVector, len) == sizeof(RefObj));
static_assert(offsetof(LVector, maxl) == sizeof(RefObj) + sizeof(iint));
static_assert(offsetof(LVector, width) == sizeof(RefObj) + sizeof(iint) * 2);
static_assert(offsetof(LString, len) == sizeof(RefObj));
#if defined(__GNUC__) || defined(__clang__)
    #pragma GCC diagnostic pop
#endif
// The element pointer is the only member left, so pinning the three above and the total size
// leaves it nowhere else to be. That size includes the tail padding a 32-bit target adds to keep
// the 64-bit fields aligned, hence the round up.
constexpr int lvector_elems_offset = (int)(sizeof(RefObj) + sizeof(iint) * 3);
static_assert(sizeof(LVector) == (lvector_elems_offset + sizeof(Value *) + alignof(LVector) - 1)
                                     / alignof(LVector) * alignof(LVector));
// The characters of a string sit directly behind its header, which is all the mirror needs.
static_assert(sizeof(LString) == sizeof(RefObj) + sizeof(iint));

struct NativeFun;
struct NativeRegistry;

// This contains all data shared between threads.
struct TupleSpace {
    struct TupleType {
        // We have an independent list of tuples and synchronization per type, for minimum
        // contention.
        list<vector<uint8_t>> tuples;
        mutex mtx;
        std::condition_variable condition;
    };
    vector<TupleType> tupletypes;

    std::atomic<bool> alive;

    TupleSpace(size_t numstructs) : tupletypes(numstructs), alive(true) {}
};

enum {
    RUNTIME_NO_ASSERT,     // --runtime-no-asserts: Asserts generate no code, this may produce crashes if the code would instead have run into an assert
    RUNTIME_ASSERT,        // --runtime-asserts: Default.
    RUNTIME_STACK_TRACE,   // --runtime-stack-traces: Also is able to show correct line numbers and functions on runtime errors, mild slowdown.
    RUNTIME_DEBUG,         // --runtime-debug: Also reduces inlining for better stacktraces, a little more slowdown.
    RUNTIME_DEBUG_DUMP,    // --runtime-debug-dump: In Addition will dump memory dump files.
    RUNTIME_DEBUGGER,      // --runtime-debugger: Instead of a memory dump, will invoke debugger on errors.
    RUNTIME_DEBUGGER_DUMP  // --runtime-debugger-dump: saves dump, the debugger afterwards on errors.
};

// Generated C and C++ both provide these tables directly. Unlike std::span, this has an
// explicit layout that the C declarations in CodeGen::Prologue can mirror.
template<typename T> struct VMSpan {
    const T *elems;
    size_t len;

    const T *data() const { return elems; }
    size_t size() const { return len; }
    bool empty() const { return !len; }
    const T &operator[](size_t i) const { assert(i < len); return elems[i]; }
    const T *begin() const { return elems; }
    const T *end() const { return len ? elems + len : elems; }
};

// Metadata strings are names and build information, all emitted as nul-terminated literals.
using VMString = const char *;

// Bump when the generated C or the metadata layout changes incompatibly.
const int LOBSTER_CODE_FORMAT_VERSION = 30;

struct VMEnumVal {
    VMString name;
    iint val;
};

struct VMEnum {
    VMString name;
    VMSpan<VMEnumVal> vals;
    uint8_t flags;
};

struct VMSpecIdent {
    VMString name;
    int idx;
    int typeidx;
    uint8_t used_as_freevar;
    uint8_t readonly;
    uint8_t global;
};

struct VMField {
    VMString name;
    int offset;  // The slot.
    // For a field stored in part of its slot: the bits it has there, 0 for a whole slot, see
    // FieldInfo.
    int bitoff;
    int bits;
};

struct VMUDT {
    VMString name;
    int idx;
    int size;
    int super_idx;
    int typeidx;
    VMSpan<VMField> fields;
};

struct VMMetaData {
    int code_version;
    VMSpan<type_elem_t> type_table;
    VMSpan<VMString> file_names;
    VMSpan<VMString> function_names;
    VMSpan<VMUDT> udts;
    VMSpan<VMSpecIdent> specidents;
    VMSpan<VMEnum> enums;
    VMSpan<int> ser_ids;
    VMString build_info;
    uint64_t src_hash;
    VMSpan<int> subfunctions_to_function;
};

// How to turn the C we generate into machine code. Selected on the command line, and passed on
// to any program compiled from within a running one (compile_run_code and friends).
struct JitOptions {
    // Use MIR rather than libtcc.
    bool mir = false;
    // Backend optimization level, -1 for whatever the backend defaults to.
    int optimize_level = -1;
};

// What the generated code gives up the references of an object of one type with, by the
// index of that type, see CodeGen::EmitObjectDecs. Null where a type holds none.
typedef void (*object_dec_t)(VM &, LObject *);

struct VMArgs {
    NativeRegistry &nfr;
    string programname;
    const VMMetaData *meta = nullptr;
    vector<string> program_args;
    const fun_base_t *native_vtables = nullptr;
    const object_dec_t *object_decs = nullptr;
    // The string constants of the generated code, null terminated, see CodeGen::Epilogue.
    LString **constant_strings = nullptr;
    fun_base_t jit_entry = nullptr;
    bool dump_leaks = true;
    int runtime_checks = RUNTIME_ASSERT;
    bool stack_trace_python_ordering = false;
    JitOptions jit_options;
};

struct Line {
    int line;
    int fileidx;

    Line(int _line, int _fileidx) : line(_line), fileidx(_fileidx) {}

    bool operator==(const Line &o) const {
        return line == o.line && fileidx == o.fileidx;
    }
    bool operator<(const Line &o) const {
        return fileidx < o.fileidx || (fileidx == o.fileidx && line < o.line);
    }
};

// This is the part of the VM we share with the C code.
struct VMBase {
    Line last{ -1, -1 };
    // The function a non-local return in flight returns from, or -1 when there is none, and
    // the values it passes to that function's caller, see CodeGen::GenUnwind.
    int ret_unwind_to = -1;
    // The generated code reads globals thru this rather than thru a call, so it lives here where
    // its mirror of this type can see it, see CodeGen::Prologue. Set up once by the VM
    // constructor and never moves after.
    Value *fvars_ptr = nullptr;
    // A union so that it need not be constructed, Value having no default constructor.
    union RetBuf {
        RetBuf() {}
        Value v[MAX_RETURN_SLOTS];
    } ret_buf;
};

// The C we generate declares its own version of VMBase and reads globals and return values out
// of it directly, see CodeGen::Prologue. This is that declaration in C++, so that the checks
// below pin every field to where the generated code expects it, on 32 and 64-bit targets alike.
struct VMBaseMirror {
    int last_line;
    int last_fileidx;
    int ret_unwind_to;
    Value *fvars_ptr;
    Value ret_buf[MAX_RETURN_SLOTS];
};

#if defined(__GNUC__) || defined(__clang__)
    // offsetof is only conditionally supported on a type holding a Value, which keeps its payload
    // private and its type tag public and so is not standard-layout. All the compilers we build
    // with compute the offset anyway, they just want to be asked.
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif
static_assert(offsetof(VMBase, fvars_ptr) == offsetof(VMBaseMirror, fvars_ptr));
static_assert(offsetof(VMBase, ret_buf) == offsetof(VMBaseMirror, ret_buf));
#if defined(__GNUC__) || defined(__clang__)
    #pragma GCC diagnostic pop
#endif
static_assert(sizeof(VMBase) == sizeof(VMBaseMirror));

typedef void (*EngineShutdownFunctionPtr)();

struct VM : VMBase {
    VMArgs vma;
    SlabAlloc pool;

    PrintPrefs programprintprefs { 10, 100000, false, -1 };
    const type_elem_t *typetable = nullptr;
    pair<string, iint> evalret;

    PrintPrefs debugpp { 2, 50, true, -1 };

    string s_reuse;

    iint frame_count = -1;

    bool is_worker = false;
    // Whether this VM ever started workers, which share the string constants with it and count
    // on them without atomics, so their counts say nothing after that.
    bool workers_started = false;
    vector<std::thread> workers;
    TupleSpace *tuple_space = nullptr;

    // These are used by builtins, sticking them here makes them thread-safe.
    RandomNumberGenerator<MersenneTwister> rndm;
    vector<RandomNumberGenerator<Xoshiro256SS>> rndx = vector<RandomNumberGenerator<Xoshiro256SS>>(1, RandomNumberGenerator<Xoshiro256SS>());
    size_t active_rng = 0;

    // A runtime error triggers code that does extensive stack trace & variable dumping, which
    // for certain errors could trigger yet more errors. This vars ensures that we don't.
    bool error_has_occured = false;  // Don't error again.
    string errmsg;
    #if VM_USE_LONGJMP
        #ifdef _MSC_VER
            #pragma warning(push)
            #pragma warning(disable : 4324)
                jmp_buf jump_buffer;
            #pragma warning(pop)
        #else
        jmp_buf jump_buffer;
        #endif
    #endif

    struct FunStack {
        const int *funstartinfo;
        StackPtr locals;
        int line;
        int fileidx;
        #if LOBSTER_FRAME_PROFILER_FUNCTIONS
            ___tracy_c_zone_context ctx;
        #endif
    };
    vector<FunStack> fun_id_stack;
    #if LOBSTER_FRAME_PROFILER
        vector<___tracy_source_location_data> pre_allocated_function_locations;
    #endif

    vector<Value> fvar_def_backup;

    // The types of the C pointers the program has seen, by name, and the resource each pointer
    // is while the program has it, see RtFromCPointer.
    map<string, unique_ptr<ResourceType>, less<>> cpointer_types;
    map<pair<const ResourceType *, void *>, LResource *> cpointers;

private:
    // Keys and values borrow only from metadata, which outlives this VM.
    map<string_view, vector<const VMUDT *>> udt_lookup;

public:
    span<const VMUDT *const> LookupUDTs(string_view name);

    EngineShutdownFunctionPtr engine_shutdown = nullptr;

    // Keep globals inline so AOT C++ accesses use vm + constant, without a buffer-pointer
    // load. This measured about a 1.4% speedup in tests/bench/all.lobster, with potentially
    // larger gains in freevar-heavy code (MSVC /O2 + LTO, Ryzen 9950X3D, September 2026).
    // This benefit is specific to AOT C++; generated C/JIT code already uses fvars_ptr.
    Value fvars[1] = { -1 };

    // NOTE: NO MORE VAR DECLS AFTER "fvars"

    VM(VMArgs &&args);
    ~VM();

    const TypeInfo &GetTypeInfo(type_elem_t offset) const {
        return *(TypeInfo *)(typetable + offset);
    }
    // The dynamic type of a value of a struct in an abstract struct family (`sti` being any
    // type in it), from the family index in its first slot, see FamilyIndexOf.
    const TypeInfo &FamilyDynType(const TypeInfo &sti, const void *elems) const {
        auto &root = GetTypeInfo(sti.family_root);
        return GetTypeInfo(root.FamilyMembers()[FamilyIndexOf(LoadSlot(elems, 0).ival())]);
    }
    // The fields a slot holds in part of itself, see TIField::packed.
    span<const PackedField> PackedFields(type_elem_t offset) const {
        if (offset < 0) return {};
        return span<const PackedField>((const PackedField *)(typetable + offset + 1),
                                       (size_t)typetable[offset]);
    }
    // Calls `f(const FieldInfo &)` for each field of a struct or class type, in field order,
    // which is what every serialized form has them in. For a struct in an abstract struct
    // family, `sti` is the member the value dynamically is (see FamilyDynType), whose fields
    // are what the metadata says they are, since not every slot is one. `slots` describes the
    // slots: the type's own, or for a struct nested in another, those of that one, which carry
    // the defaults given for the field it is (see Deserializer::PushDefault); the fields come
    // from the type's own either way.
    template<typename F> void ForEachField(const TypeInfo &sti, const TIField *slots, F f) const {
        auto packed = [&](iint s, const PackedField &pf) {
            f(FieldInfo{ pf.type, s, pf.bitoff, pf.bits, GetTypeInfo(pf.type).t == RTT_FLOAT,
                         slots[s].defval });
        };
        if (sti.IsFamilyStruct()) {
            for (auto &field : vma.meta->udts[sti.structidx].fields) {
                auto s = (iint)field.offset;
                if (field.bits) {
                    for (auto &pf : PackedFields(sti.elemtypes[s].packed)) {
                        if (pf.bitoff == field.bitoff) {
                            packed(s, pf);
                            break;
                        }
                    }
                } else {
                    f(FieldInfo{ sti.GetElemOrParent(s), s, 0, 0, false, slots[s].defval });
                }
            }
            return;
        }
        for (iint s = 0; s < sti.len; s++) {
            auto &tf = sti.elemtypes[s];
            if (tf.parent < 0 && tf.packed >= 0) {
                for (auto &pf : PackedFields(tf.packed)) packed(s, pf);
                continue;
            }
            // A field that is a struct is all of that struct's slots, which its type is the
            // parent of.
            auto type = sti.GetElemOrParent(s);
            f(FieldInfo{ type, s, 0, 0, false, slots[s].defval });
            auto &fti = GetTypeInfo(type);
            if (RTIsStruct(fti.t)) s += fti.len - 1;
        }
    }
    template<typename F> void ForEachField(const TypeInfo &sti, F f) const {
        ForEachField(sti, sti.elemtypes, f);
    }
    // The default value of a scalar field, or 0 / 0.0 when it has none, see FieldInfo::defval.
    Value FieldDefault(const FieldInfo &f) const {
        if (f.bits) {
            auto slot = GetDefaultScalar<iint>(f.defval);
            auto in_slot = f;
            in_slot.slot = 0;
            return LoadField(&slot, in_slot);
        }
        return GetTypeInfo(f.type).t == RTT_FLOAT ? Value(GetDefaultScalar<double>(f.defval))
                                                  : Value(GetDefaultScalar<iint>(f.defval));
    }
    template<typename T> T GetDefaultScalar(type_elem_t offset) const {
        if (!offset) return T{};
        T t;
        memcpy(&t, typetable + offset, sizeof(T));
        return t;
    }
    type_elem_t TypeInfoToIdx(const TypeInfo *ti) const {
        return (type_elem_t)(ptrdiff_t)(((type_elem_t *)ti) - typetable);
    }
    const TypeInfo &GetVarTypeInfo(int varidx);
    type_elem_t GetSubClassFromSerID(type_elem_t super, uint32_t ser_id);

    string_view GetProgramName() { return vma.programname; }

    typedef function<void(VM &, string_view_nt, const TypeInfo &, Value *)> DumperFun;
    void DumpVar(Value *locals, int idx, int &j, int &jl, const DumperFun &dump);
    void DumpStackFrame(const int *fip, Value *locals, const DumperFun &dump);
    string DumpFileLine(int fileidx, int line);
    pair<string, const int *> DumpStackFrameStart(const int *fip, int fileidx, int line);
    void DumpStackTrace(string &sd, bool python_ordering);
    void DumpStackTraceMemory(const string &);

    void DumpVal(RefObj *ro, const char *prefix);
    void DumpLeaks();

    string MemoryUsage(size_t show_max);

    LVector *NewVec(iint initial, iint max, type_elem_t tti);
    LObject *NewObject(iint max, type_elem_t tti);
    LString *NewString(iint l);
    LString *NewString(string_view s);
    LString *NewString(string_view s1, string_view s2);
    LString *NewStringSlack(iint l, iint slack);
    iint StringRoom(LString *s);
    LString *Writable(LString *s);
    LString *GrowString(LString *s, iint newlen, bool back, iint slack);
    LString *AppendString(LString *s, string_view b);
    LString *AppendToString(LString *s, Value v, const TypeInfo &ti);
    LString *AppendStructToString(LString *s, const Value *elems, const TypeInfo &ti);
    string_view SubstringRange(LString *l, iint start, iint size);
    void NumberToString(string &sd, iint n, iint b, iint mc);
    LString *AppendNumberToString(LString *s, iint n, iint b, iint mc);
    void StringConstantDropped(LString *s);
    void CheckStringConstants();
    LResource *NewResource(const ResourceType *type, Resource *res);

    // These end the program by unwinding the stack. The ones that say so let the generated
    // code leave a value unwritten on a path that errors, and let a caller whose only exit is
    // such a call be [[noreturn]] itself. They still have a Value return type so a builtin can
    // be written as `return vm.BuiltinError(..)`.
    [[noreturn]] Value Error(string err);
    [[noreturn]] Value BuiltinError(string err) { Error(err); }
    Value SeriousError(string err);
    Value NormalExit(string err);
    void ErrorBase(const string &err);
    bool JitNeedsLongJmp();
    [[noreturn]] void UnwindOnError();

    void StartWorkers(iint numthreads);
    void TerminateWorkers();
    void WorkerWrite(RefObj *ref);
    Value WorkerRead(type_elem_t tti);
    Value WorkerCheck(type_elem_t tti);
    void WorkerWake(type_elem_t tti);

    void EndEval(Value ret, const TypeInfo &ti);

    void EvalProgram();

    void FrameStart(iint delta) { frame_count += delta; }

    void CallFunctionValue(fun_base_t f);

    string ProperTypeName(const TypeInfo &ti);

    [[noreturn]] void DivErr(iint divisor) { Error(divisor ? "integer overflow" : "division by zero"); }
    void DivErr(double) { assert(false); }
    void AssertFailed(int line, int fileidx, LString *text);
    // These all end in Error(), which is [[noreturn]]. Saying so lets the generated code
    // keep a vector's length and element pointer in registers across a range check instead
    // of reloading them on the assumption the check could fall through.
    [[noreturn]] void IDXErr(iint i, iint n, const RefObj *v);
    [[noreturn]] void IDXErrS(iint i, iint n);

    string_view StructName(const TypeInfo &ti);
    string_view ReverseLookupType(int v);
    string_view LookupField(int stidx, iint fieldn) const;
    string_view LookupFieldByOffset(int stidx, int offset) const;
    int LookupFieldByName(int stidx, string_view fname) const;

    double Time() { return SecondsSinceStart(); }

    LString *ToString(Value a, const TypeInfo &ti) {
        s_reuse.clear();
        a.ToString(*this, s_reuse, ti, programprintprefs);
        return NewString(s_reuse);
    }
    LString *StructToString(const void *elems, const TypeInfo &ti) {
        s_reuse.clear();
        StructToString(s_reuse, programprintprefs, ti, elems);
        return NewString(s_reuse);
    }
    void StructToString(string &sd, PrintPrefs &pp, const TypeInfo &ti, const void *elems);
    bool StructToFlexBuffer(ToFlexBufferContext &fbc, const TypeInfo &ti, const void *elems,
                            bool omit_if_empty);
    void StructToLobsterBinary(VM &vm, vector<uint8_t> &buf, const TypeInfo &ti, const void *elems);
    bool EnumLookup(string *sd, iint val, int enumidx);
    bool EnumName(string &sd, iint val, int enumidx);
    bool EnumValueValid(iint val, int enumidx);
    string_view EnumName(int enumidx);
    optional<int64_t> LookupEnum(string_view name, int enumidx);

    string_view BuildInfo();
};

// This is like a smart-pointer for VM above that dynamically allocates the size of "vars".
struct VMAllocator {
    VM *vm = nullptr;
    VMAllocator(VMArgs &&args);
    ~VMAllocator();
};

// Codegen helpers.

VM_INLINE Value NilVal() {
    return Value(0);
}

VM_INLINE void BackupVar(VM &vm, int i) {
    vm.fvar_def_backup.push_back(vm.fvars[i]);
    vm.fvars[i] = NilVal();
}

VM_INLINE void DecOwned(VM &vm, int i) {
    vm.fvars[i].LTDECRTNIL(vm);
}

VM_INLINE void RestoreBackup(VM &vm, int i) {
    vm.fvars[i] = vm.fvar_def_backup.back();
    vm.fvar_def_backup.pop_back();
}

#if LOBSTER_FRAME_PROFILER_GLOBAL
    extern thread_local vector<___tracy_source_location_data> g_function_locations;
    extern thread_local vector<___tracy_source_location_data> g_builtin_locations;
#endif

VM_INLINE void PushFunId(VM &vm, const int *funstart, StackPtr locals) {
    vm.fun_id_stack.push_back({ funstart, locals, vm.last.line, vm.last.fileidx
    #if LOBSTER_FRAME_PROFILER_FUNCTIONS
        , ___tracy_emit_zone_begin(&vm.pre_allocated_function_locations[vm.vma.meta->subfunctions_to_function[*funstart]], true)
    #endif
    });
    #if LOBSTER_FRAME_PROFILER_GLOBAL
        g_function_locations.push_back(vm.pre_allocated_function_locations[vm.vma.meta->subfunctions_to_function[*funstart]]);
    #endif
}
VM_INLINE void PopFunId(VM &vm) {
    #if LOBSTER_FRAME_PROFILER_FUNCTIONS
        ___tracy_emit_zone_end(vm.fun_id_stack.back().ctx);
    #endif
    #if LOBSTER_FRAME_PROFILER_GLOBAL
        g_function_locations.pop_back();
    #endif
    vm.fun_id_stack.pop_back();
}

#if LOBSTER_FRAME_PROFILER
VM_INLINE ___tracy_c_zone_context StartProfile(___tracy_source_location_data *tsld) {
    return ___tracy_emit_zone_begin(tsld, true);
}
VM_INLINE void EndProfile(___tracy_c_zone_context ctx) {
    ___tracy_emit_zone_end(ctx);
}
#endif

// The numeric struct a builtin was passed as a vector of another element type or width, with
// `def` for the elements it does not have.
template<typename T, typename U, int N> T ToVec(const vec<U, N> &v, typename T::CTYPE def = 0) {
    T r(def);
    for (int i = 0; i < std::min(N, (int)T::NUM_ELEMENTS); i++) {
        r[i] = (typename T::CTYPE)v[i];
    }
    return r;
}

inline int64_t Int64FromInts(int a, int b) {
    int64_t v = (uint32_t)a;
    v |= ((int64_t)b) << 32;
    return v;
}

// Lobster shift semantics: the shift count is masked to the bit width of iint (always 64),
// which gives well defined, platform independent results identical to Java/C#/JS/Wasm
// (and Rust in release mode).
// We can't leave this UB like C++ does, because a) the C backend hands the shift to a C
// compiler that is then entitled to fold it to anything at all, and b) the constant folder
// in constval.h would execute that same UB inside the compiler, on user input.
// This costs nothing on x86-64/AArch64, whose shift instructions already mask the count,
// so the "&" folds away. Elsewhere (ARM32, Wasm) it is a single extra "and", no branch.
// The cast thru uint64_t additionally avoids UB on signed left shift overflow (e.g. -1 << 1),
// which is still UB in C++17, and the gcc/clang builds select -std=c++17.
// NOTE: ShiftLeft/ShiftRight::ConstVal in constval.h must fold shifts using these exact
// same functions, or constant folded and runtime shifts would disagree.
VM_INLINE iint MaskedShiftLeft(iint a, iint b) {
    return (iint)((uint64_t)a << (b & 63));
}
VM_INLINE iint MaskedShiftRight(iint a, iint b) {
    return a >> (b & 63);
}

// Lobster integer modulo semantics: the Euclidean remainder, in [0, |b|) whatever the signs,
// where C gives the remainder the sign of the dividend. The divisor may not be 0. That -1
// goes its own way is because C leaves LLONG_MIN % -1 undefined, and x86-64 traps on it.
// NOTE: Mod::ConstVal in constval.h folds with this same function, and CodeGen::ModExpr
// writes out what it comes down to for a constant divisor.
VM_INLINE iint EuclidMod(iint a, iint b) {
    if (b == -1) return 0;
    auto r = a % b;
    return r >= 0 ? r : b < 0 ? r - b : r + b;
}

inline const TypeInfo &DynAlloc::ti(VM &vm) const { return vm.GetTypeInfo(tti); }

inline bool TypeInfo::IsRefSlot(const VM &vm, int slot) const {
    assert(t == RTT_STRUCT_R && slot >= 0 && slot < len);
    if (slot < ref_mask_bits) return ((uint32_t)refbitmask >> slot) & 1;
    return RTIsRefNil(vm.GetTypeInfo(elemtypes[slot].type).t);
}

template<typename T> inline T *AllocSubBuf(VM &vm, iint size, type_elem_t tti) {
    auto header_sz = std::max(salignof<T>(), ssizeof<DynAlloc>());
    auto mem = (uint8_t *)vm.pool.alloc(size * ssizeof<T>() + header_sz);
    ((DynAlloc *)mem)->tti = tti;
    mem += header_sz;
    return (T *)mem;
}

template<typename T> inline void DeallocSubBuf(VM &vm, T *v, iint size) {
    auto header_sz = std::max(salignof<T>(), ssizeof<DynAlloc>());
    auto mem = ((uint8_t *)v) - header_sz;
    vm.pool.dealloc(mem, size * ssizeof<T>() + header_sz);
}

template <typename T, typename... Args> requires std::is_base_of_v<Resource, T>
LResourceRefCPointer<T> NewResLRes(VM &vm, lobster::ResourceType &resource_type, Args &&...args) {
    auto *value = new T(args...);
    auto *resource = vm.NewResource(&resource_type, value);
    return LResourceRefCPointer<T>(resource, vm);
}

// Writes `size` bytes at `i` into `s`, or at `i` from the end for `back`, in place. A write that
// reaches past the end grows `s` to end right after it (see VM::GrowString), with room to grow
// as much again, 32 bytes at the least, for the writes to follow, and any bytes it skips over 0.
// A backwards writer (a FlatBuffers builder) keeps its content at the end, so its room has to be
// at the front, and part of the string: it grows to twice the length it needs, the new bytes 0,
// so what it wrote keeps its place from the end.
template<bool back> LString *WriteMem(VM &vm, LString *s, iint i, const void *data, iint size) {
    auto len = s->len;
    auto newlen = i + size;
    if (len < newlen) {
        if (back) {
            newlen *= 2;
            s = vm.GrowString(s, newlen, true, 0);
            memset((void *)s->data(), 0, (size_t)(newlen - len));
        } else {
            s = vm.GrowString(s, newlen, false,
                              std::max(ssizeof<LString>() + newlen + 1, iint(32)));
            if (i > len) memset((void *)(s->data() + len), 0, (size_t)(i - len));
        }
    } else {
        s = vm.Writable(s);
    }
    memcpy((void *)(s->data() + (back ? s->len - i - size : i)), data, (size_t)size);
    return s;
}

template<typename T, bool back> LString *WriteValLE(VM &vm, LString *s, iint i, T val) {
    T t = flatbuffers::EndianScalar(val);
    return WriteMem<back>(vm, s, i, &t, ssizeof<T>());
}

template<typename T, bool back> T ReadValLE(const LString *s, iint i) {
    T val;
    memcpy(&val, (void *)(s->data() + (back ? s->len - i - sizeof(T) : i)), sizeof(T));
    return flatbuffers::EndianScalar(val);
}


// FIXME: turn check for len into an assert and make caller guarantee lengths match.
template<int N> inline vec<double, N> ValueToF(const void *v, iint width, double def = 0) {
    vec<double, N> t(def);
    for (int i = 0; i < N; i++) if (width > i) t[i] = LoadSlot(v, i).fval();
    return t;
}
template<int N> inline vec<iint, N> ValueToI(const void *v, iint width, iint def = 0) {
    vec<iint, N> t(def);
    for (int i = 0; i < N; i++) if (width > i) t[i] = LoadSlot(v, i).ival();
    return t;
}
template<int N> inline vec<float, N> ValueToFLT(const void *v, iint width, float def = 0) {
    vec<float, N> t(def);
    for (int i = 0; i < N; i++) if (width > i) t[i] = LoadSlot(v, i).fltval();
    return t;
}
template<int N> inline vec<int, N> ValueToINT(const void *v, iint width, int def = 0) {
    vec<int, N> t(def);
    for (int i = 0; i < N; i++) if (width > i) t[i] = LoadSlot(v, i).intval();
    return t;
}

template <typename T, int N> inline void ToValue(void *dest, iint width, const vec<T, N> &v) {
    for (iint i = 0; i < width; i++) StoreSlot(dest, i, i < N ? v.c[i] : 0);
}

inline iint RangeCheck(VM &vm, Value idx, iint range, iint bias = 0) {
    auto i = idx.ival();
    if (i < bias || i >= bias + range)
        vm.BuiltinError(cat("index out of range [", bias, "..", bias + range, "): ", i));
    return i;
}


template<typename T> T &GetResourceDec(Value val, const ResourceType *type) {
    assert(val.True());
    auto x = val.xval();
    assert(x->type == type);  // If hit, the `R:type` you specified is not the same as `type`.
    (void)type;
    return *(T *)x->res;
}

template<typename T> LResourceRefCPointer<T> GetResourceRP(Value val, const ResourceType *type, VM &vm) {
    assert(val.True());
    auto x = val.xval();
    assert(x->type == type);  // If hit, the `R:type` you specified is not the same as `type`.
    (void)type;
    x->Inc();
    return LResourceRefCPointer<T>(x, vm);
}

inline vector<string> ValueToVectorOfStrings(Value v) {
    vector<string> r;
    for (int i = 0; i < v.vval()->len; i++) r.push_back(string(v.vval()->AtS(i).sval()->strv()));
    return r;
}

inline LVector *ToValueOfVectorOfStrings(VM &vm, const vector<string> &in) {
    auto v = vm.NewVec(0, ssize(in), TYPE_ELEM_VECTOR_OF_STRING);
    for (auto &a : in) v->Push(vm, vm.NewString(a));
    return v;
}

inline LVector *ToValueOfVectorOfStringsEmpty(VM &vm, const int2 &size, char init) {
    auto v = vm.NewVec(0, size.y, TYPE_ELEM_VECTOR_OF_STRING);
    for (int i = 0; i < size.y; i++) {
        auto s = vm.NewString(size.x);
        memset((char *)s->data(), init, size.x);
        v->Push(vm, s);
    }
    return v;
}

void EscapeAndQuote(string_view s, string &sd, bool cpp = false);

#define RANGECHECK(vm, I, BOUND, VEC) \
    if ((uint64_t)I >= (uint64_t)BOUND) vm.IDXErr(I, BOUND, VEC);

}  // namespace lobster

#endif  // LOBSTER_VMDATA
