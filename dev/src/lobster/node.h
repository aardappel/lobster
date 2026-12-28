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

#ifndef LOBSTER_NODE
#define LOBSTER_NODE

namespace lobster {

struct TypeChecker;
struct TypeCheckBase;
struct Optimizer;
struct CodeGen;

struct Node {
    Line line { 0, 0 };
    TypeRef exptype;
    Lifetime lt = LT_UNDEF;
    virtual ~Node() {};
    virtual size_t Arity() const { return 0; }
    virtual Node **Children() { return nullptr; }
    virtual void ClearChildren() {}
    virtual Node *Clone(bool notype) = 0;
    virtual bool IsConstInit() const {
        return false;
    }
    virtual bool IsConstProp(TypeRef) const {
        return false;
    }
    // Does control flow continue beyond this node? Like ConstVal, this only needs
    // the shared checking utilities, not a particular typechecking topic.
    virtual bool Terminal(TypeCheckBase &) const { return false; }
    // Node will have this type regardless of type-checking context.
    virtual TypeRef CFType() { return nullptr; }
    // Derive type without type checking any expressions recursively: the type an expression
    // will get from full typechecking, for expressions where that can be decided locally, i.e.
    // without resolving names or type variables, calling functions, or any other action that
    // could have side effects on typechecking order. Must either return exactly what
    // TypeCheck() would make the exptype, or null.
    virtual TypeRef SimpleType(SymbolTable &) { return CFType(); }
    virtual string_view Name() const = 0;
    virtual void Dump(string &sd) const { sd += Name(); }
    template<typename F> void Iterate(F f) {
        f(this);
        auto ch = Children();
        if (ch) for (size_t i = 0; i < Arity(); i++) ch[i]->Iterate(f);
    }
    // Whether this node can mutate state; also used to distinguish assigning overloads.
    virtual bool SideEffect() const = 0;  // Just this node.
    // A runtime check can fail without mutating state. Such expressions must still be
    // evaluated when an optimizer removes an unused argument binding.
    virtual bool MayTrap() const { return false; }
    // Whether this node is valid as a statement by itself regardless of side effects,
    // i.e. definitions, control flow etc, used by the "no effect" warning.
    virtual bool ValidStatement() const { return false; }
    // Whether `f` holds for this node or any node below it.
    template<typename F> bool Any(F f) {
        if (f(this)) return true;
        auto ch = Children();
        if (!ch) return false;
        for (size_t i = 0; i < Arity(); i++) {
            if (ch[i]->Any(f)) return true;
        }
        return false;
    }
    bool SideEffectRec() { return Any([](Node *n) { return n->SideEffect(); }); }
    bool MustEvaluate() {
        return Any([](Node *n) { return n->SideEffect() || n->MayTrap(); });
    }
    size_t Count() {
        size_t count = 0;
        Iterate([&](Node *) { count++; });
        return count;
    }
    // Whether what this node holds besides its children is the same as that of `o`, which is
    // a node of the same type with as many children.
    virtual bool EqAttr(const Node *) const { return true; }
    bool Equal(Node *o) {
        if (typeid(*this) != typeid(*o) || Arity() != o->Arity() || !EqAttr(o)) return false;
        auto ch = Children();
        auto och = o->Children();
        if (ch) {
            for (size_t i = 0; i < Arity(); i++) {
                if (!ch[i]->Equal(och[i])) return false;
            }
        }
        return true;
    }
    // Used by the type-checker and optimizer: the type of the constant this node folds to,
    // with `val` set to it, or V_VOID for a node that is not constant, which is the default.
    virtual ValueType ConstVal(TypeCheckBase *, VTValue &) const { return V_VOID; }
    virtual Node *TypeCheck(TypeChecker &tc, size_t reqret, TypeRef parent_bound = {}) = 0;
    virtual Node *Optimize(Optimizer &opt);
    virtual void Generate(CodeGen &cg, size_t retval) const = 0;
    // Node allocation and cloning is the bulk of allocation, so use custom fast allocator:
    USE_CURRENT_SLABALLOCATOR
  protected:
    Node(const Line &ln) : line(ln) {}
    Node() = default;
};

struct TypeLT {
    TypeRef type;
    Lifetime lt;

    TypeLT() {
        lt = LT_UNDEF;
    }

    TypeLT(TypeRef type, Lifetime lt)
        : type(type), lt(lt) {}

    TypeLT(const SpecIdent &sid)
        : type(sid.type), lt(sid.lt) {}

    TypeLT(const Node &n, size_t i)
        : type(n.exptype->Get(i)), lt(n.exptype->GetLifetime(i, n.lt)) {}

    // What a function returns is always owned, see Return::TypeCheck.
    TypeLT(const SubFunction &sf, size_t i)
        : type(sf.returntype->Get(i)), lt(LT_KEEP) {}
};


template<typename T> T *DoClone(T *dest, T *src, bool notype) {
    *dest = *src;  // Copy contructor copies all values & non-owned.
    if (notype) {
        dest->exptype = TypeRef{};
        dest->lt = LT_UNDEF;
    }
    for (size_t i = 0; i < src->Arity(); i++) dest->Children()[i] = src->Children()[i]->Clone(notype);
    return dest;
}

#define SHARED_SIGNATURE_NO_TT(NAME, STR, SE) \
  protected: \
    NAME() {}; \
  public: \
    string_view Name() const { return STR; } \
    bool SideEffect() const { return SE; } \
    void Generate(CodeGen &cg, size_t retval) const; \
    Node *Clone(bool notype) { return DoClone<NAME>(new NAME(), this, notype); }
#define SHARED_SIGNATURE(NAME, STR, SE) \
    Node *TypeCheck(TypeChecker &tc, size_t reqret, TypeRef parent_bound); \
    SHARED_SIGNATURE_NO_TT(NAME, STR, SE)

#define ZERO_NODE(NAME, STR, SE, METHODS) \
struct NAME : Node { \
    NAME(const Line &ln) : Node(ln) {} \
    SHARED_SIGNATURE(NAME, STR, SE) \
    METHODS \
};

struct Unary : Node {
    Node *child = nullptr;
    Unary(const Line &ln, Node *_a) : Node(ln), child(_a) {}
    ~Unary() { delete child; }
    size_t Arity() const { return 1; }
    Node **Children() { return &child; }
    void ClearChildren() { child = nullptr; }
    SHARED_SIGNATURE(Unary, "unary", true)
};

#define UNARY_NODE(NAME, STR, SE, METHODS) \
struct NAME : Unary { \
    NAME(const Line &ln, Node *_a) : Unary(ln, _a) {} \
    SHARED_SIGNATURE(NAME, STR, SE) \
    METHODS \
};

#define COER_NODE(NAME, STR, METHODS) \
struct NAME : Coercion { \
    NAME(const Line &ln, Node *_a) : Coercion(ln, _a) {} \
    SHARED_SIGNATURE_NO_TT(NAME, STR, false) \
    METHODS \
};

#define BINARY_NODE_T(NAME, STR, SE, AT, A, BT, B, METHODS) \
struct NAME : Node { \
    AT *A; BT *B; \
    NAME(const Line &ln, AT *_a, BT *_b) : Node(ln), A(_a), B(_b) {}; \
    ~NAME() { delete A; delete B; } \
    size_t Arity() const { return 2; } \
    Node **Children() { return (Node **)&A; } \
    void ClearChildren() { A = nullptr; B = nullptr; } \
    SHARED_SIGNATURE(NAME, STR, SE) \
    METHODS \
};
#define BINARY_NODE(NAME, STR, SE, A, B, METHODS) \
    BINARY_NODE_T(NAME, STR, SE, Node, A, Node, B, METHODS)

#define BINOP_NODE(NAME, STR, SE, METHODS) \
struct NAME : BinOp { \
    NAME(const Line &ln, Node *_a, Node *_b) : BinOp(ln, _a, _b) {}; \
    SHARED_SIGNATURE(NAME, STR, SE) \
    METHODS \
};

#define TERNARY_NODE_T(NAME, STR, SE, AT, A, BT, B, CT, C, METHODS) \
struct NAME : Node { \
    AT *A = nullptr; \
    BT *B = nullptr; \
    CT *C = nullptr; \
    NAME(const Line &ln, AT *_a, BT *_b, CT *_c) : Node(ln), A(_a), B(_b), C(_c) {} \
    ~NAME() { delete A; delete B; delete C; } \
    size_t Arity() const { return 3; } \
    Node **Children() { return &A; } \
    void ClearChildren() { A = nullptr; B = nullptr; C = nullptr; } \
    SHARED_SIGNATURE(NAME, STR, SE) \
    METHODS \
};

#define TERNARY_NODE(NAME, STR, SE, A, B, C, METHODS) \
    TERNARY_NODE_T(NAME, STR, SE, Node, A, Node, B, Node, C, METHODS)

typedef small_vector<Node *, 4> node_small_vector;

#define NARY_NODE(NAME, STR, SE, METHODS) \
struct NAME : Node { \
    node_small_vector children; \
    NAME(const Line &ln) : Node(ln) {}; \
    ~NAME() { for (auto n : children) delete n; } \
    size_t Arity() const { return children.size(); } \
    Node **Children() { return children.data(); } \
    void ClearChildren() { children.clear(); } \
    NAME *Add(Node *a) { children.push_back(a); return this; }; \
    SHARED_SIGNATURE(NAME, STR, SE) \
    METHODS \
};

// Whether two types a node was given are the same, where being left out (null) is the same
// only as being left out.
inline bool EqualGiven(UnTypeRef a, UnTypeRef b) {
    if (a.Null() || b.Null()) return a.Null() == b.Null();
    return a->Equal(*b);
}

struct TypeAnnotation : Node {
    UnTypeRef giventype;
    TypeAnnotation(const Line &ln, UnTypeRef tr) : Node(ln), giventype(tr) {}
    void Dump(string &sd) const { sd += TypeName(giventype); }
    bool EqAttr(const Node *o) const {
        return EqualGiven(giventype, ((TypeAnnotation *)o)->giventype);
    }
    SHARED_SIGNATURE(TypeAnnotation, "type", false)
};

#define RETURNSMETHOD bool Terminal(TypeCheckBase &tc) const;
#define OPTMETHOD Node *Optimize(Optimizer &opt);
#define INITMETHOD bool IsConstInit() const;
#define SIMPLEMETHOD TypeRef SimpleType(SymbolTable &);
#define CONSTMETHOD ValueType ConstVal(TypeCheckBase *tc, VTValue &val) const;
#define STATEMENTMETHOD bool ValidStatement() const { return true; }
#define TRAPMETHOD bool MayTrap() const { return true; }

// generic node types
NARY_NODE(List, "list", false, \
    /* What the constructors are, see IsConstInit. */ \
    bool ChildrenConstInit() const { \
        for (auto n : children) if (!n->IsConstInit()) return false; \
        return true; \
    })
BINARY_NODE(BinOp, "binop", false, left, right, SIMPLEMETHOD)
UNARY_NODE(Coercion, "coercion", false, )

BINOP_NODE(Plus, TName(T_PLUS), false, CONSTMETHOD)
BINOP_NODE(Minus, TName(T_MINUS), false, CONSTMETHOD)
BINOP_NODE(Multiply, TName(T_MULT), false, CONSTMETHOD)
// These can fail at runtime, so evaluating them matters even when their value is unused.
BINOP_NODE(Divide, TName(T_DIV), false, CONSTMETHOD TRAPMETHOD)
BINOP_NODE(Mod, TName(T_MOD), false, CONSTMETHOD TRAPMETHOD)
BINOP_NODE(And, TName(T_AND), false, CONSTMETHOD)
BINOP_NODE(Or, TName(T_OR), false, CONSTMETHOD)
UNARY_NODE(Not, TName(T_NOT), false, CONSTMETHOD)
UNARY_NODE(PreIncr, TName(T_INCR), true, )
UNARY_NODE(PreDecr, TName(T_DECR), true, )
BINOP_NODE(Equal, TName(T_EQ), false, CONSTMETHOD)
BINOP_NODE(NotEqual, TName(T_NEQ), false, CONSTMETHOD)
BINOP_NODE(LessThan, TName(T_LT), false, CONSTMETHOD)
BINOP_NODE(GreaterThan, TName(T_GT), false, CONSTMETHOD)
BINOP_NODE(LessThanEq, TName(T_LTEQ), false, CONSTMETHOD)
BINOP_NODE(GreaterThanEq, TName(T_GTEQ), false, CONSTMETHOD)
BINOP_NODE(BitAnd, TName(T_BITAND), false, CONSTMETHOD)
BINOP_NODE(BitOr, TName(T_BITOR), false, CONSTMETHOD)
BINOP_NODE(Xor, TName(T_XOR), false, CONSTMETHOD)
UNARY_NODE(Negate, TName(T_NEG), false, CONSTMETHOD)
BINOP_NODE(ShiftLeft, TName(T_ASL), false, CONSTMETHOD)
BINOP_NODE(ShiftRight, TName(T_ASR), false, CONSTMETHOD)
BINOP_NODE(Assign, TName(T_ASSIGN), true, )
BINOP_NODE(PlusEq, TName(T_PLUSEQ), true, )
BINOP_NODE(MinusEq, TName(T_MINUSEQ), true, )
BINOP_NODE(MultiplyEq, TName(T_MULTEQ), true, )
BINOP_NODE(DivideEq, TName(T_DIVEQ), true, )
BINOP_NODE(ModEq, TName(T_MODEQ), true, )
BINOP_NODE(AndEq, TName(T_ANDEQ), true, )
BINOP_NODE(OrEq, TName(T_OREQ), true, )
BINOP_NODE(XorEq, TName(T_XOREQ), true, )
BINOP_NODE(ShiftLeftEq, TName(T_ASLEQ), true, )
BINOP_NODE(ShiftRightEq, TName(T_ASREQ), true, )
ZERO_NODE(DefaultVal, "default value", false, STATEMENTMETHOD)
// Stands in for an expression an error was reported for, where the typechecker has to replace
// one to stop it from being used further, see TypeChecker::Error. Its type is the error type.
ZERO_NODE(ErrorValue, "error", false, )
UNARY_NODE(TypeOf, TName(T_TYPEOF), false, )

BINARY_NODE(Seq, "statements", false, head, tail, )
BINARY_NODE(Indexing, "indexing operation", false, object, index, TRAPMETHOD
    SharedField *elem = &elem_field;)
UNARY_NODE(PostIncr, TName(T_INCR), true, )
UNARY_NODE(PostDecr, TName(T_DECR), true, )
UNARY_NODE(UnaryMinus, TName(T_MINUS), false, INITMETHOD SIMPLEMETHOD CONSTMETHOD)
COER_NODE(ToFloat, "tofloat", CONSTMETHOD)
COER_NODE(ToString, "tostring", )
COER_NODE(ToBool, "tobool", CONSTMETHOD)
// A typeid already occupies an integer slot. Its value is assigned during code generation.
COER_NODE(ToInt, "toint", )
NARY_NODE(Block, "block", false, RETURNSMETHOD CONSTMETHOD OPTMETHOD)
BINARY_NODE_T(IfThen, "if", false, Node, condition, Block, truepart, STATEMENTMETHOD)
TERNARY_NODE_T(IfElse, "if", false, Node, condition, Block, truepart, Block, falsepart, RETURNSMETHOD STATEMENTMETHOD)
BINARY_NODE_T(While, "while", false, Node, condition, Block, wbody, \
    bool has_break = false; \
    RETURNSMETHOD STATEMENTMETHOD)
BINARY_NODE_T(For, "for", false, Node, iter, Block, fbody, STATEMENTMETHOD)
// The borrow of the elements of the vector being iterated, when that is a variable or field
// path and the elements are references, which the loop variable may borrow rather than own,
// see SpecIdent::speculative; whether it does is what its lt says. Set by For::TypeCheck.
ZERO_NODE(ForLoopElem, "for loop element", false, \
    Lifetime elem_borrow = LT_UNDEF; \
    const Node *iter = nullptr; \
    SpecIdent *sid = nullptr;)
ZERO_NODE(ForLoopCounter, "for loop counter", false, )
BINARY_NODE_T(Switch, "switch", false, Node, value, List, cases, \
    STATEMENTMETHOD \
    struct TypeCase { UDT *type; int index; }; \
    vector<TypeCase> type_cases; \
    RETURNSMETHOD)
// An `out_of_range` case has an empty pattern like `default` does (so it lands in the same
// jump table slot), but unlike `default` it doesn't switch off enum exhaustiveness checking.
// A `case T::` (withtype) brings the fields and methods of the switch value into scope in
// its body unqualified, see Parser::ParseCaseBlock.
BINARY_NODE_T(Case, "case", false, List, pattern, Node, cbody, \
    // An empty default block reports an out-of-range enum value, see Case::Generate. A body
    // whose value is converted is no block but that conversion, or the constant it folds to.
    bool IsEnumRangeError() const { auto b = Is<Block>(cbody); return b && !b->Arity(); } \
    bool MayTrap() const { return IsEnumRangeError(); } \
    bool out_of_range = false; \
    bool withtype = false; \
    bool EqAttr(const Node *o) const { \
        return out_of_range == ((Case *)o)->out_of_range && withtype == ((Case *)o)->withtype; \
    })
BINARY_NODE(Range, "range", false, start, end, )
ZERO_NODE(Break, "break", true, RETURNSMETHOD STATEMENTMETHOD)
ZERO_NODE(Continue, "continue", true, RETURNSMETHOD STATEMENTMETHOD)
// The child is a Block, which runs whenever the block this is a statement of is left after
// having got here, see CodeGenBase::GenDefers.
UNARY_NODE(Defer, TName(T_DEFER), true, STATEMENTMETHOD)
// A failed assertion terminates execution, even when its value is unused.
struct Assert : Unary {
    // The condition as written, which is what a failed assert reports (see Assert::Generate):
    // taken from the tree as parsed, before the typechecker and optimizer rewrite it.
    string text;
    Assert(const Line &ln, Node *_a);
    SHARED_SIGNATURE(Assert, TName(T_ASSERT), false)
    RETURNSMETHOD STATEMENTMETHOD CONSTMETHOD TRAPMETHOD
};

struct Nil : Node {
    UnTypeRef giventype;
    Nil(const Line &ln, TypeRef tr) : Node(ln), giventype(tr) {}
    bool EqAttr(const Node *o) const {
        return EqualGiven(giventype, ((Nil *)o)->giventype);
    }
    SHARED_SIGNATURE(Nil, TName(T_NIL), false)
    OPTMETHOD
    SIMPLEMETHOD
    CONSTMETHOD
};

struct IdentRef : Node {
    SpecIdent *sid;
    IdentRef(const Line &ln, SpecIdent *_sid)
        : Node(ln), sid(_sid) {}
    bool IsConstInit() const { return sid->id->static_constant; }
    void Dump(string &sd) const { sd += sid->id->name; }
    bool EqAttr(const Node *o) const {
        return sid == ((IdentRef *)o)->sid;
    }
    SHARED_SIGNATURE(IdentRef, TName(T_IDENT), false)
    SIMPLEMETHOD
    OPTMETHOD
};

struct FreeVarRef : Node {
    ExplicitFreeVar *fvd;
    bool written = false;
    FreeVarRef(const Line &ln, ExplicitFreeVar *_fvd)
        : Node(ln), fvd(_fvd) {}
    void Dump(string &sd) const { sd += fvd->name; }
    bool EqAttr(const Node *o) const {
        auto fv = (FreeVarRef *)o;
        return fvd == fv->fvd && written == fv->written;
    }
    SHARED_SIGNATURE(FreeVarRef, "free variable", false)
};

struct IntConstant : Node {
    int64_t integer;
    EnumVal *from;
    IntConstant(const Line &ln, int64_t i) : Node(ln), integer(i), from(nullptr) {}
    bool IsConstInit() const { return true; }
    // An enum stored as a plain int loses its name when printed.
    bool IsConstProp(TypeRef resolved) const { return resolved->Equal(*exptype); }
    TypeRef CFType() { return from ? &from->e->thistype : type_int; }
    void Dump(string &sd) const { if (from) sd += from->name; else append(sd, integer); }
    bool EqAttr(const Node *o) const {
        return integer == ((IntConstant *)o)->integer && from == ((IntConstant *)o)->from;
    }
    SHARED_SIGNATURE(IntConstant, TName(T_INT), false)
    OPTMETHOD
    CONSTMETHOD
};

struct FloatConstant : Node {
    double flt;
    FloatConstant(const Line &ln, double f) : Node(ln), flt(f) {}
    bool IsConstInit() const { return true; }
    bool IsConstProp(TypeRef) const { return true; }
    TypeRef CFType() { return type_float; }
    void Dump(string &sd) const { sd += to_string_float(flt); }
    bool EqAttr(const Node *o) const {
        // The same constant rather than an equal value: a nan is the same as itself, and
        // -0.0 is not 0.0.
        return memcmp(&flt, &((FloatConstant *)o)->flt, sizeof(flt)) == 0;
    }
    SHARED_SIGNATURE(FloatConstant, TName(T_FLOAT), false)
    OPTMETHOD
    CONSTMETHOD
};

struct StringConstant : Node {
    string str;
    StringConstant(const Line &ln, string &&s) : Node(ln), str(std::move(s)) {}
    bool IsConstInit() const { return true; }
    TypeRef CFType() { return type_string; }
    void Dump(string &sd) const { EscapeAndQuote(str, sd); }
    bool EqAttr(const Node *o) const {
        return str == ((StringConstant *)o)->str;
    }
    SHARED_SIGNATURE(StringConstant, TName(T_STR), false)
    STATEMENTMETHOD  // FIXME: this is here because of how T_PAKFILE is implemented, ideally should be removed.
};

struct EnumRef : Node {
    Enum *e;
    EnumRef(const Line &ln, Enum *_e) : Node(ln), e(_e) {}
    void Dump(string &sd) const { append(sd, "enum", e->name); }
    bool EqAttr(const Node *o) const {
        return e == ((EnumRef *)o)->e;
    }
    SHARED_SIGNATURE(EnumRef, TName(T_ENUM), false)
    STATEMENTMETHOD
};

struct GUDTRef : Node {
    GUDT *gudt;
    bool predeclaration;
    GUDTRef(const Line &ln, GUDT *_gudt, bool predeclaration)
        : Node(ln), gudt(_gudt), predeclaration(predeclaration) {}
    void Dump(string &sd) const { append(sd, gudt->is_struct ? "struct " : "class ", gudt->name); }
    bool EqAttr(const Node *o) const {
        return gudt == ((GUDTRef *)o)->gudt;
    }
    SHARED_SIGNATURE(GUDTRef, TName(T_CLASS), false)
    STATEMENTMETHOD
};

struct UDTRef : Node {
    UDT *udt;
    UDTRef(const Line &ln, UDT *_udt)
        : Node(ln), udt(_udt) {}
    void Dump(string &sd) const { append(sd, "specialization ", udt->name); }
    bool EqAttr(const Node *o) const {
        return udt == ((UDTRef *)o)->udt;
    }
    SHARED_SIGNATURE(UDTRef, TName(T_CLASS), false)
    STATEMENTMETHOD
};

struct FunRef : Node {
    SubFunction *sf;
    FunRef(const Line &ln, SubFunction *_sf) : Node(ln), sf(_sf) {}
    bool IsConstInit() const { return true; }
    void Dump(string &sd) const {
        append(sd, "(def ", sf->parent->name, ")");
    }
    bool EqAttr(const Node *o) const {
        return sf == ((FunRef *)o)->sf;
    }
    SHARED_SIGNATURE(FunRef, TName(T_FUN), false)
    STATEMENTMETHOD
};

// This is either a Dot, Call, or NativeCall, to be specialized by the typechecker
struct GenericCall : List {
    string_view name;
    string_view ns;
    bool fromdot;
    bool noparens;
    bool super;
    size_t type_use_scope = 0;  // For the type a constructor call names, see WarnConstructorType.
    vector<UnTypeRef> specializers;
    // What `name` can possibly refer to, resolved by the declchecker: the
    // lexically visible function with this name (its sibf chain holds the
    // arity variants), the builtin, and/or the field. Which one applies is
    // type-dependent and decided in TypeCheck. Survives cloning, so
    // specialized copies of a body keep the resolution of their declaration
    // site.
    Function *cand_function = nullptr;
    NativeFun *cand_native = nullptr;
    SharedField *cand_field = nullptr;
    // No lexically visible function, but function(s) of this name exist in
    // other scopes: which one (if any) applies depends on what is active on
    // the call path, so TypeCheck resolves it.
    bool cand_nonlexical = false;
    // For a call with a receiver: whether there is anything of this name in the other places
    // it is looked for once the type of the receiver is known, and the one of those that does
    // not depend on that type, a function without namespace hidden by `cand_function`. See
    // TypeCheckCalls::LookupByReceiver.
    bool cand_receiver = false;
    Function *cand_hidden = nullptr;
    // The variable of this name in scope at the call, set by the parser, which
    // has the variable scopes: what is called when no function or builtin
    // takes precedence over it, see TypeCheck.
    SpecIdent *cand_var = nullptr;
    // A function opens a scope of its own, so one declared in the same block as the
    // variable counts as deeper and wins. A builtin wins over both.
    bool CallsVariable() const {
        return cand_var && !cand_native &&
               (!cand_function || cand_var->id->scopelevel >= cand_function->scopelevel);
    }
    GenericCall(const Line &ln, string_view name, string_view ns, bool fromdot, bool noparens,
                bool super, vector<UnTypeRef> *spec)
        : List(ln), name(name), ns(ns), fromdot(fromdot), noparens(noparens), super(super) {
        if (spec) specializers = *spec;
    };
    bool EqAttr(const Node *o) const {
        auto gc = (GenericCall *)o;
        if (name != gc->name || ns != gc->ns || fromdot != gc->fromdot ||
            (fromdot && noparens != gc->noparens) || super != gc->super ||
            cand_var != gc->cand_var || specializers.size() != gc->specializers.size())
            return false;
        for (auto [i, s] : enumerate(specializers)) {
            if (!EqualGiven(s, gc->specializers[i])) return false;
        }
        return true;
    }
    SHARED_SIGNATURE(GenericCall, "generic call", true)
};

struct VectorConstructor : List {
    UnTypeRef giventype;
    VectorConstructor(const Line &ln) : List(ln), giventype((UnType *)nullptr) {};
    bool IsConstInit() const { return ChildrenConstInit(); }
    bool EqAttr(const Node *o) const {
        return EqualGiven(giventype, ((VectorConstructor *)o)->giventype);
    }
    SHARED_SIGNATURE(VectorConstructor, "vector_constructor", false)
    SIMPLEMETHOD
};

struct ObjectConstructor : List {
    UnTypeRef giventype;
    // Which of the initializers are default values of fields the constructor was written
    // without, cloned in from the declaration.
    vector<bool> defaults;
    // The initializers all come from one line that doesn't say which field each is for, see
    // TypeCheckCalls::ExpandFields.
    bool per_field = false;
    // For a fixed-size array: the one initializer is the value of every element.
    bool fill = false;
    ObjectConstructor(const Line &ln, UnTypeRef _type) : List(ln), giventype(_type) {};
    void AddDefault(Node *a) {
        defaults.resize(children.size());
        defaults.push_back(true);
        Add(a);
    }
    bool IsDefault(size_t i) const { return i < defaults.size() && defaults[i]; }
    bool IsConstInit() const { return ChildrenConstInit(); }
    bool IsConstProp(TypeRef resolved) const {
        // Use resolved instead of giventype.
        if (resolved->t != V_STRUCT_S) return false;
        // An array is indexed at runtime, so it is worth having in one place in memory.
        if (ArrayLen(resolved)) return false;
        if (children.size() != resolved->udt->sfields.size()) return false;
        for (auto n : children) {
            if (!n->IsConstProp(n->exptype)) return false;
        }
        return true;
    }
    bool EqAttr(const Node *o) const {
        auto oc = (ObjectConstructor *)o;
        return fill == oc->fill && EqualGiven(giventype, oc->giventype);
    }
    SHARED_SIGNATURE(ObjectConstructor, "object_constructor", false)
    SIMPLEMETHOD
};

struct AutoConstructor : List {
    small_vector<SharedField *, 4> tags;
    // Null for the naked { .. } form (type from context), the constructed
    // type for the Name { .. } form.
    UnTypeRef giventype = (UnType *)nullptr;
    AutoConstructor(const Line &ln) : List(ln) {};
    bool IsConstInit() const { return ChildrenConstInit(); }
    bool EqAttr(const Node *o) const {
        auto ac = (AutoConstructor *)o;
        // One tag per child, of which `o` has as many.
        for (auto [i, tag] : enumerate(tags)) {
            if (tag != ac->tags[i]) return false;
        }
        return EqualGiven(giventype, ac->giventype);
    }
    SHARED_SIGNATURE(AutoConstructor, "auto_constructor", false)
    SIMPLEMETHOD
};

struct Call : List {
    int vtable_idx = -1;
    SubFunction *sf;
    Ident *called_var = nullptr;  // The name used to call a statically resolved function value.
    vector<UnTypeRef> specializers;
    bool super = false;
    // Typechecking gave up on this call (see TypeChecker::GiveUpCall), so `sf` says nothing
    // about it.
    bool failed = false;
    // How many of the last arguments are default values the call was written without, cloned
    // in from the declaration.
    size_t num_defaults = 0;
    explicit Call(GenericCall &gc, SubFunction *sf)
        : List(gc.line), sf(sf), specializers(gc.specializers), super(gc.super) {};
    Call(Line &ln, SubFunction *sf) : List(ln), sf(sf) {};
    void Dump(string &sd) const { sd += sf->parent->name; }
    bool EqAttr(const Node *o) const {
        return sf == ((Call *)o)->sf && vtable_idx == ((Call *)o)->vtable_idx;
    }
    SHARED_SIGNATURE(Call, "call", true)
    OPTMETHOD
    RETURNSMETHOD
};

struct DynCall : List {
    SubFunction *sf;
    SpecIdent *sid;
    DynCall(const Line &ln, SubFunction *_sf, SpecIdent *_sid)
        : List(ln), sf(_sf), sid(_sid) {};
    void Dump(string &sd) const { sd += sid->id->name; }
    bool EqAttr(const Node *o) const {
        return sf == ((DynCall *)o)->sf && sid == ((DynCall *)o)->sid;
    }
    SHARED_SIGNATURE(DynCall, "dynamic call", true)
};

struct NativeCall : List {
    NativeFun *nf;
    TypeRef nattype = nullptr;
    Lifetime natlt = LT_UNDEF;
    NativeCall(NativeFun *_nf, Line &line) : List(line), nf(_nf){};
    void Dump(string &sd) const { sd += nf->name; }
    bool EqAttr(const Node *o) const {
        return nf == ((NativeCall *)o)->nf &&
               EqualGiven(nattype, ((NativeCall *)o)->nattype) &&
               natlt == ((NativeCall *)o)->natlt;
    }
    SHARED_SIGNATURE(NativeCall, "native call", true)
    SIMPLEMETHOD
};

// The body of a function declared in an `extern` block: the call to C, with the parameters of
// the function as its arguments.
struct ExternCall : List {
    ExternFun *ef;
    ExternCall(const Line &ln, ExternFun *ef) : List(ln), ef(ef) {}
    void Dump(string &sd) const { append(sd, "extern ", ef->symbol); }
    bool EqAttr(const Node *o) const { return ef == ((ExternCall *)o)->ef; }
    SHARED_SIGNATURE(ExternCall, "extern call", true)
};

struct Return : Unary {
    SubFunction *sf;
    bool make_void;
    Return(const Line &ln, Node *_a, SubFunction *sf, bool make_void)
        : Unary(ln, _a), sf(sf), make_void(make_void) {}
    bool EqAttr(const Node *o) const {
        return sf == ((Return *)o)->sf && make_void == ((Return *)o)->make_void;
    }
    SHARED_SIGNATURE(Return, TName(T_RETURN), true)
    RETURNSMETHOD
    STATEMENTMETHOD
};

// A return in a function body that inlining absorbed, see Call::Optimize: it leaves what it
// returns where the InlineBlock the body became leaves its values, and jumps to the end of it.
struct InlineReturn : Unary {
    SubFunction *sf;
    bool make_void;
    InlineReturn(const Line &ln, Node *_a, SubFunction *sf, bool make_void)
        : Unary(ln, _a), sf(sf), make_void(make_void) {}
    bool EqAttr(const Node *o) const {
        return sf == ((InlineReturn *)o)->sf && make_void == ((InlineReturn *)o)->make_void;
    }
    SHARED_SIGNATURE(InlineReturn, "inline return", true)
    STATEMENTMETHOD
};

// The body of a function in place of a call to it, see Call::Optimize. Codegen puts a label at
// its end for the InlineReturns in it to jump to.
struct InlineBlock : Block {
    SubFunction *sf;
    InlineBlock(const Line &ln, SubFunction *sf) : Block(ln), sf(sf) {}
    bool EqAttr(const Node *o) const { return sf == ((InlineBlock *)o)->sf; }
    SHARED_SIGNATURE(InlineBlock, "inline block", false)
};

struct MultipleReturn : List {
    MultipleReturn(const Line &ln) : List(ln) {};
    SHARED_SIGNATURE(MultipleReturn, "multiple return", false)
};

struct AssignList : List {
    AssignList(const Line &ln, Node *a) : List(ln) {
        children.push_back(a);
    }
    SHARED_SIGNATURE(AssignList, "assign list", true)
};

struct TypedSid {
    SpecIdent *sid;
    UnTypeRef giventype;
};

struct Define : Unary {
    vector<TypedSid> tsids;
    Define(const Line &ln, Node *_a) : Unary(ln, _a) {}
    void Dump(string &sd) const {
        for (auto &p : tsids) append(sd, p.sid->id->name, " ");
        sd += Name();
    }
    bool EqAttr(const Node *) const {
        return false;  // FIXME
    }
    SHARED_SIGNATURE(Define, "var", true)
    STATEMENTMETHOD
};

struct Member : Unary {
    SpecIdent *this_sid = nullptr;
    GUDT *gudt = nullptr;
    size_t own_field_idx = 0;
    bool frame = false;
    Member(const Line &ln, Node *init) : Unary(ln, init) {}
    size_t FieldIndex() const { return gudt->inherited_fields + own_field_idx; }
    Field *field() const { return &gudt->fields[FieldIndex()]; }
    void Dump(string &sd) const {
        append(sd, field()->id->name, " ");
        sd += Name();
    }
    bool EqAttr(const Node *o) const {
        return field() == ((Member *)o)->field() && frame == ((Member *)o)->frame;
    }
    SHARED_SIGNATURE(Member, TName(T_MEMBER), false)
    STATEMENTMETHOD
};

struct Static : Unary {
    SpecIdent *sid = nullptr;
    UnTypeRef giventype;
    bool frame = false;
    Static(const Line &ln, Node *init) : Unary(ln, init) {}
    void Dump(string &sd) const {
        append(sd, sid->id->name, " ");
        sd += Name();
    }
    bool EqAttr(const Node *) const {
        return false;  // FIXME
    }
    SHARED_SIGNATURE(Static, TName(T_STATIC), false)
    STATEMENTMETHOD
};

struct Dot : Unary {
    SharedField *fld;  // FIXME
    Dot(SharedField *_fld, Line &ln, Node *child) : Unary(ln, child), fld(_fld) {}
    Dot(SharedField *_fld, GenericCall &gc) : Unary(gc.line, gc.children[0]), fld(_fld) {}
    void Dump(string &sd) const { append(sd, Name(), fld->name); }
    bool EqAttr(const Node *o) const {
        return fld == ((Dot *)o)->fld;
    }
    SHARED_SIGNATURE(Dot, TName(T_DOT), false)
};

struct IsType : Unary {
    UnTypeRef giventype;
    TypeRef resolvedtype = nullptr;
    // The `?` of `is T?` for a T that cannot be nilable, which has no type to carry it: a
    // nil value matches, as it does a nilable tested type.
    bool accepts_nil = false;
    enum RuntimeTest { TYPE, NIL_ONLY, UNBOUND };
    RuntimeTest runtime_test = TYPE;
    IsType(const Line &ln, Node *_a, UnTypeRef _type) : Unary(ln, _a), giventype(_type) {}
    bool AcceptsNil() const { return accepts_nil || resolvedtype->t == V_NIL; }
    void Dump(string &sd) const {
        append(sd, Name(), ":", TypeName(giventype), accepts_nil ? "?" : "");
    }
    bool EqAttr(const Node *o) const {
        return EqualGiven(giventype, ((IsType *)o)->giventype) &&
               accepts_nil == ((IsType *)o)->accepts_nil;
    }
    SHARED_SIGNATURE(IsType, TName(T_IS), false)
    OPTMETHOD
    CONSTMETHOD
    ValueType ConstVal(TypeCheckBase *tc, VTValue &val, RuntimeTest &test) const;
};

struct EnumCoercion : Unary {
    Enum *e;
    EnumCoercion(const Line &ln, Node *_a, Enum *e) : Unary(ln, _a), e(e) {}
    void Dump(string &sd) const { sd += e->name; }
    bool EqAttr(const Node *o) const {
        return e == ((EnumCoercion *)o)->e;
    }
    SHARED_SIGNATURE(EnumCoercion, e->name, false)
    SIMPLEMETHOD
    CONSTMETHOD
};

struct ToLifetime : Coercion {
    uint64_t incref, decref;
    // A tuple may have more values than the masks have bits, provided those values
    // need no lifetime adjustment.
    static uint64_t MaskBit(size_t i) { return i < 64 ? uint64_t(1) << i : 0; }
    ToLifetime(const Line &ln, Node *_a, uint64_t incref, uint64_t decref)
        : Coercion(ln, _a), incref(incref), decref(decref) {}
    void Dump(string &sd) const { append(sd, Name(), "<", incref, "|", decref, ">"); }
    bool EqAttr(const Node *) const {
        return false;  // FIXME
    }
    SHARED_SIGNATURE_NO_TT(ToLifetime, "lifetime change", false)
};

// Writes a tree out as the Lobster it came from, or an approximation of it. What matters is
// the expression an assert tests, which is what the text of a failed one is (see
// Assert::Generate): those print as expressions with the parentheses their precedence calls
// for, and without what the typechecker and optimizer put in the tree (coercions, lifetime
// changes; an inlined call prints as the call again). Statements and control flow, which an
// assert rarely holds, get by with a generic name(args) rendering, a statement per line unless
// single_line, which is all the debug dumps need.
struct NodePrinter {
    string sd;
    bool single_line;
    int indent;

    NodePrinter(int indent, bool single_line) : single_line(single_line), indent(indent) {}

    // What an expression prints as binds this tightly, mirroring Parser::ParseOpExp and the
    // unary, `is` and postfix parsing below it. A child prints in parentheses when it binds
    // looser than its place requires.
    enum {
        P_NONE = -100,  // A place any expression can go, like between brackets.
        P_STATEMENT = -10,
        P_OR = 0,
        P_AND = 3,
        P_NOT = 5,
        P_EQ = 10,
        P_CMP = 20,
        P_BITOR = 30,
        P_XOR = 33,
        P_BITAND = 36,
        P_SHIFT = 40,
        P_ADD = 50,
        P_MUL = 60,
        P_IS = 65,
        P_UNARY = 70,
        P_POSTFIX = 80,
        P_ATOM = 100,
    };

    // Is<> tests for the exact type, so the bases the operators and coercions share are tested
    // with a dynamic_cast.
    static bool IsCoercion(const Node &n) {
        return dynamic_cast<const Coercion *>(&n) || Is<EnumCoercion>(n);
    }

    static int Prec(const Node &n) {
        if (IsCoercion(n)) return Prec(*((const Unary &)n).child);
        if (Is<Or>(n)) return P_OR;
        if (Is<And>(n)) return P_AND;
        if (Is<Not>(n)) return P_NOT;
        if (Is<Equal>(n) || Is<NotEqual>(n)) return P_EQ;
        if (Is<LessThan>(n) || Is<GreaterThan>(n) || Is<LessThanEq>(n) || Is<GreaterThanEq>(n))
            return P_CMP;
        if (Is<BitOr>(n)) return P_BITOR;
        if (Is<Xor>(n)) return P_XOR;
        if (Is<BitAnd>(n)) return P_BITAND;
        if (Is<ShiftLeft>(n) || Is<ShiftRight>(n)) return P_SHIFT;
        if (Is<Plus>(n) || Is<Minus>(n)) return P_ADD;
        if (Is<Multiply>(n) || Is<Divide>(n) || Is<Mod>(n)) return P_MUL;
        if (Is<IsType>(n)) return P_IS;
        if (Is<UnaryMinus>(n) || Is<Negate>(n) || Is<PreIncr>(n) || Is<PreDecr>(n))
            return P_UNARY;
        if (Is<Dot>(n) || Is<Indexing>(n) || Is<PostIncr>(n) || Is<PostDecr>(n))
            return P_POSTFIX;
        if (auto gc = Is<GenericCall>(n)) return gc->fromdot ? P_POSTFIX : P_ATOM;
        if (dynamic_cast<const BinOp *>(&n) || Is<IfElse>(n) || Is<IfThen>(n) || Is<Define>(n) ||
            Is<Return>(n) ||
            Is<InlineReturn>(n) || Is<Assert>(n) || Is<AssignList>(n) || Is<MultipleReturn>(n) ||
            Is<Seq>(n) || Is<TypeOf>(n))
            return P_STATEMENT;
        return P_ATOM;
    }

    // The inlined call an InlineBlock stands for: its first children bind the arguments, see
    // Call::Optimize.
    static bool IsInlinedCall(const Node &n) {
        auto ib = Is<InlineBlock>(n);
        if (!ib || !ib->sf) return false;
        auto nargs = ib->sf->args.size();
        if (ib->children.size() < nargs) return false;
        for (size_t i = 0; i < nargs; i++) if (!Is<Define>(ib->children[i])) return false;
        return true;
    }

    void Args(Node **ch, size_t first, size_t n) {
        for (size_t i = first; i < first + n; i++) {
            if (i > first) sd += ", ";
            Expr(*ch[i], P_NONE);
        }
    }

    void Call(string_view name, Node **ch, size_t n) {
        sd += name;
        sd += "(";
        Args(ch, 0, n);
        sd += ")";
    }

    // A block's statements: in place, separated by `; `, or one per line.
    void Body(Node **ch, size_t first, size_t n) {
        if (single_line) {
            for (size_t i = first; i < first + n; i++) {
                if (i > first) sd += "; ";
                Expr(*ch[i], P_NONE);
            }
            return;
        }
        indent += 4;
        for (size_t i = first; i < first + n; i++) {
            sd += "\n";
            sd.append((size_t)indent, ' ');
            Expr(*ch[i], P_NONE);
        }
        indent -= 4;
    }

    void Block(Node &n) {
        auto ch = n.Children();
        Body(ch, 0, n.Arity());
    }

    void Expr(Node &n, int min_prec) {
        if (IsCoercion(n)) {
            Expr(*((Unary &)n).child, min_prec);
            return;
        }
        auto p = Prec(n);
        auto parens = p < min_prec;
        if (parens) sd += "(";
        auto ch = n.Children();
        if (auto bo = dynamic_cast<BinOp *>(&n)) {
            Expr(*bo->left, p);
            append(sd, " ", n.Name(), " ");
            Expr(*bo->right, p + 1);
        } else if (Is<Not>(n)) {
            sd += "not ";
            Expr(*ch[0], P_EQ);
        } else if (p == P_UNARY) {
            sd += n.Name();
            Expr(*ch[0], P_UNARY);
        } else if (Is<PostIncr>(n) || Is<PostDecr>(n)) {
            Expr(*ch[0], P_POSTFIX);
            sd += n.Name();
        } else if (auto dot = Is<Dot>(n)) {
            Expr(*ch[0], P_POSTFIX);
            append(sd, ".", dot->fld->name);
        } else if (Is<Indexing>(n)) {
            Expr(*ch[0], P_POSTFIX);
            sd += "[";
            Expr(*ch[1], P_NONE);
            sd += "]";
        } else if (auto is = Is<IsType>(n)) {
            Expr(*ch[0], P_UNARY);
            append(sd, " is ", TypeName(is->giventype), is->accepts_nil ? "?" : "");
        } else if (Is<TypeOf>(n)) {
            sd += "typeof ";
            Expr(*ch[0], P_UNARY);
        } else if (auto call = Is<lobster::Call>(n)) {
            Call(call->sf->parent->name, ch, n.Arity());
        } else if (auto nc = Is<NativeCall>(n)) {
            Call(nc->nf->name, ch, n.Arity());
        } else if (auto dc = Is<DynCall>(n)) {
            Call(dc->sid->id->name, ch, n.Arity());
        } else if (auto gc = Is<GenericCall>(n)) {
            // As parsed: a call thru a dot has what is before the dot as its first argument.
            if (gc->super) sd += "super ";
            if (gc->fromdot && n.Arity()) {
                Expr(*ch[0], P_POSTFIX);
                append(sd, ".", gc->name);
                if (!gc->noparens || n.Arity() > 1) {
                    sd += "(";
                    Args(ch, 1, n.Arity() - 1);
                    sd += ")";
                }
            } else {
                Call(gc->name, ch, n.Arity());
            }
        } else if (IsInlinedCall(n)) {
            auto ib = Is<InlineBlock>(n);
            sd += ib->sf->parent->name;
            sd += "(";
            for (size_t i = 0; i < ib->sf->args.size(); i++) {
                if (i) sd += ", ";
                Expr(*((Define *)ch[i])->child, P_NONE);
            }
            sd += ")";
        } else if (Is<VectorConstructor>(n)) {
            sd += "[";
            if (n.Arity()) {
                sd += " ";
                Args(ch, 0, n.Arity());
                sd += " ";
            }
            sd += "]";
        } else if (auto oc = Is<ObjectConstructor>(n)) {
            // The type as written, unless the typechecker has resolved it since.
            if (oc->exptype->t == V_UNDEFINED) sd += TypeName(oc->giventype);
            else sd += TypeName(oc->exptype);
            Constructor(ch, n.Arity());
        } else if (auto ac = Is<AutoConstructor>(n)) {
            if (ac->exptype->t != V_UNDEFINED) sd += TypeName(ac->exptype);
            else if (!ac->giventype.Null()) sd += TypeName(ac->giventype);
            Constructor(ch, n.Arity());
        } else if (auto ie = Is<IfElse>(n)) {
            sd += "if ";
            Expr(*ie->condition, P_NONE);
            sd += ": ";
            Block(*ie->truepart);
            if (single_line) {
                sd += " else: ";
            } else {
                sd += "\n";
                sd.append((size_t)indent, ' ');
                sd += "else:";
            }
            Block(*ie->falsepart);
        } else if (auto it = Is<IfThen>(n)) {
            sd += "if ";
            Expr(*it->condition, P_NONE);
            sd += ":";
            if (single_line) sd += " ";
            Block(*it->truepart);
        } else if (auto def = Is<Define>(n)) {
            bool single = true;
            for (auto &tsid : def->tsids) single = single && tsid.sid->id->single_assignment;
            sd += single ? "let " : "var ";
            for (auto [i, tsid] : enumerate(def->tsids)) {
                if (i) sd += ", ";
                sd += tsid.sid->id->name;
            }
            sd += " = ";
            Expr(*ch[0], P_NONE);
        } else if (Is<AssignList>(n)) {
            Args(ch, 0, n.Arity() - 1);
            sd += " = ";
            Expr(*ch[n.Arity() - 1], P_NONE);
        } else if (Is<MultipleReturn>(n)) {
            Args(ch, 0, n.Arity());
        } else if (auto ret = Is<Return>(n)) {
            sd += "return";
            if (!ret->make_void) {
                sd += " ";
                Expr(*ch[0], P_NONE);
            }
        } else if (auto ir = Is<InlineReturn>(n)) {
            sd += "return";
            if (!ir->make_void) {
                sd += " ";
                Expr(*ch[0], P_NONE);
            }
        } else if (Is<Assert>(n)) {
            sd += "assert ";
            Expr(*ch[0], P_NONE);
        } else if (Is<Seq>(n)) {
            Expr(*ch[0], P_NONE);
            sd += "; ";
            Expr(*ch[1], P_NONE);
        } else if (dynamic_cast<lobster::Block *>(&n)) {
            Block(n);
        } else if (!n.Arity()) {
            n.Dump(sd);
        } else {
            // Whatever is left prints as its name with its children as arguments.
            string name;
            n.Dump(name);
            Call(name, ch, n.Arity());
        }
        if (parens) sd += ")";
    }

    void Constructor(Node **ch, size_t n) {
        sd += " {";
        if (n) {
            sd += " ";
            Args(ch, 0, n);
            sd += " ";
        }
        sd += "}";
    }
};

inline string DumpNode(Node &n, int indent, bool single_line) {
    NodePrinter np(indent, single_line);
    np.Expr(n, NodePrinter::P_NONE);
    return np.sd;
}

inline Assert::Assert(const Line &ln, Node *_a) : Unary(ln, _a), text(DumpNode(*_a, 0, true)) {}

bool UnaryMinus::IsConstInit() const { return child->IsConstInit(); }

// The members of idents.h that need the node types complete: the owners of a body or an
// expression, and the lvalue context that reads one.

SubFunction::~SubFunction() { if (sbody) delete sbody; }

// Construct the shared default here, where Node is complete for its deleter.
Field::Field(SharedField *_id, UnTypeRef _type, Node *_gdefaultval, bool isprivate,
             bool in_scope, const Line &defined_in)
    : id(_id),
      giventype(_type),
      gdefaultval(_gdefaultval),
      isprivate(isprivate),
      in_scope(in_scope),
      defined_in(defined_in) {}

UDT::~UDT() {
    for (auto &sfield : sfields) {
        delete sfield.defaultval;
    }
}

Function::~Function() {
    for (auto ov : overloads) delete ov;
    for (auto da : default_args) delete da;
}

Overload::~Overload() {
    delete gbody;
    for (auto fvd : freevardecls) delete fvd;
}

LValContext::LValContext(const Node &n) {
    auto t = &n;
    for (;;) {
        if (auto dot = Is<Dot>(t)) {
            derefs.insert(0, dot->fld);
            t = dot->child;
        } else if (auto idx = Is<Indexing>(t)) {
            derefs.insert(0, idx->elem);
            t = idx->object;
        } else {
            break;
        }
    }
    auto idr = Is<IdentRef>(t);
    sid = idr ? idr->sid : nullptr;
}

FlowItem::FlowItem(const Node &n, TypeRef type)
    : LValContext(n), old(n.exptype), now(type) {
    // Elements are one location to the borrow check, but not to flow typing, where a
    // promotion of v[i] must not apply to v[j].
    if (HasElem()) sid = nullptr;
}

Node *SymbolTable::WithStackElem::Object(const Line &line) const {
    Line ln = line;
    Node *n = new IdentRef(ln, id->cursid);
    for (auto f : derefs) n = new Dot(f, ln, n);
    return n;
}

}  // namespace lobster

#endif  // LOBSTER_NODE
