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

// Branches, loops, switches, and assertions.
// Shared state and emission helpers come from CodeGenBase in codegen_base.h.

namespace lobster {

struct CodeGenFlow : virtual CodeGenBase {
    CodeGenFlow() {}

    struct BlockStack {
        size_t &tstack_size;
        size_t start;
        size_t max;
        BlockStack(size_t &s) : tstack_size(s), start(s), max(s) {}
        void Start() { tstack_size = start; }
        void End() { max = std::max(max, tstack_size); }
        void Exit(CodeGenBase &cg) {
            assert(max >= tstack_size);
            // Values from something that does not return.
            while (tstack_size < max) cg.PushTemp();
        }
    };

    // Jump on the value on top of the stack testing false, or on it testing true for the
    // "no fail" version. Small enough to be worth not calling for. defslots is 1 when the value
    // stays on the stack for whoever follows. The jump goes to `lab`, or to a new label.
    // The value the jump keeps as the result can be of another kind than the result, when the
    // typechecker decided only its truth matters, see TypeCheckAndOr.
    int EmitJumpCond(bool onfail, int defslots, VKind k, VKind resk, int lab = -1) {
        TrackUseDef(1, defslots);
        if (lab < 0) lab = Label();
        auto v = Slot(1, k);
        // Read as the operand of the ! it may get, and otherwise as the whole condition, which
        // needs no parentheses of its own. When the value stays on the stack it is written to
        // its slot first, since that write is what its expression may read, and the test then
        // reads the slot; when it is consumed here the expression is used as is, since the
        // flush only drops it.
        if (defslots) Flush();
        auto test = TruthOperand(v, onfail ? 2 : 15).text;
        if (!defslots) Flush();
        if (k == resk || !defslots) {
            append(cb, "    if (", onfail ? "!" : "", test, ") goto block", lab, ";\n");
            return lab;
        }
        // In (x and y) or z, a false x only needs to be false in y's slot.
        // Their types can be unrelated, e.g. a nil pointer and a float.
        auto conv = onfail ? (resk == VK_FLOAT ? "0.0" : "0") : ReadAs(v, resk);
        append(cb, "    if (", onfail ? "!" : "", test, ") { ", WriteText(Slot(1, resk), conv),
               " goto block", lab, "; }\n");
        return lab;
    }
    int EmitJumpFail(int defslots, VKind k, VKind resk) {
        return EmitJumpCond(true, defslots, k, resk);
    }
    int EmitJumpNoFail(int defslots, VKind k, VKind resk) {
        return EmitJumpCond(false, defslots, k, resk);
    }
    int EmitJumpFail(int defslots, VKind k) { return EmitJumpCond(true, defslots, k, k); }
    int EmitJumpNoFail(int defslots, VKind k) { return EmitJumpCond(false, defslots, k, k); }

    // A condition that is only jumped on, as that of an if or a while: the logical operators on
    // numeric operands become the jumps directly, rather than a boolean that goes thru a slot
    // to be tested again. Any other condition, including a logical operator whose value is a
    // reference, is generated as a value and tested as a whole.
    void GenCondJump(const Node *n, bool onfail, int lab) {
        auto numeric = [](const Node *c) { return c->exptype->Numeric(); };
        if (auto a = Is<And>(n); a && numeric(a) && numeric(a->left) && numeric(a->right)) {
            if (onfail) {
                GenCondJump(a->left, true, lab);
                GenCondJump(a->right, true, lab);
            } else {
                auto skip = Label();
                GenCondJump(a->left, true, skip);
                GenCondJump(a->right, false, lab);
                EmitLabelDef(skip);
            }
            return;
        }
        if (auto o = Is<Or>(n); o && numeric(o) && numeric(o->left) && numeric(o->right)) {
            if (onfail) {
                auto skip = Label();
                GenCondJump(o->left, false, skip);
                GenCondJump(o->right, true, lab);
                EmitLabelDef(skip);
            } else {
                GenCondJump(o->left, false, lab);
                GenCondJump(o->right, false, lab);
            }
            return;
        }
        if (auto nt = Is<Not>(n); nt && numeric(nt->child)) {
            GenCondJump(nt->child, !onfail, lab);
            return;
        }
        // Making a bool of a number does not change its truth.
        if (auto tb = Is<ToBool>(n); tb && numeric(tb->child)) {
            GenCondJump(tb->child, onfail, lab);
            return;
        }
        Gen(n, 1);
        TakeTemp(1, false);
        auto k = KindOf(n->exptype);
        EmitJumpCond(onfail, 0, k, k, lab);
    }

    void Generate(const And &node, size_t retval) {
        Gen(node.left, 1);
        TakeTemp(1, false);
        auto lab = EmitJumpFail(!!retval, KindOf(node.left->exptype),
                                KindOf(node.exptype));
        if (retval) GenPopSlot();
        Gen(node.right, retval);
        if (retval) TakeTemp(1, false);
        EmitLabelDef(lab);
    }

    void Generate(const Or &node, size_t retval) {
        Gen(node.left, 1);
        TakeTemp(1, false);
        auto lab = EmitJumpNoFail(!!retval, KindOf(node.left->exptype),
                                  KindOf(node.exptype));
        if (retval) GenPopSlot();
        Gen(node.right, retval);
        if (retval) TakeTemp(1, false);
        EmitLabelDef(lab);
    }

    void Generate(const IfThen &node, size_t retval) {
        auto lab = Label();
        GenCondJump(node.condition, true, lab);
        assert(!retval); (void)retval;
        Gen(node.truepart, 0);
        EmitLabelDef(lab);
    }

    void Generate(const IfElse &node, size_t retval) {
        auto lab = Label();
        GenCondJump(node.condition, true, lab);
        BlockStack bs(tstack_size);
        bs.Start();
        Gen(node.truepart, retval);
        bs.End();
        if (retval) TakeTemp(retval, true);
        auto lab2 = EmitJump();
        EmitLabelDef(lab);
        bs.Start();
        Gen(node.falsepart, retval);
        bs.End();
        if (retval) TakeTemp(retval, true);
        EmitLabelDef(lab2);
        bs.Exit(*this);
    }

    void ApplyBreaks(size_t level) {
        while (breaks.size() > level) {
            EmitLabelDef(breaks.back());
            breaks.pop_back();
        }
    }

    void Generate(const While &node, size_t retval) {
        auto loopback = EmitLabelDefBackwards();
        LoopState loop { &node, temptypestack.size(), loopback, defers.size() };
        // The condition repeats, so EmitKeep needs a loop here. A break or continue
        // in it still targets the enclosing loop, as in TypeCheckFlow::Check.
        loops.push_back(loops.empty() ? loop : loops.back());
        auto jumpout = Label();
        GenCondJump(node.condition, true, jumpout);
        loops.back() = loop;
        auto break_level = breaks.size();
        Gen(node.wbody, 0);
        loops.pop_back();
        EmitJumpBack(loopback);
        EmitLabelDef(jumpout);
        ApplyBreaks(break_level);
        assert(!retval);
        (void)retval;
    }

    // The C expression for how many times a loop over this value runs, which for a vector or a
    // string comes out of the object itself, see the mirrors of those in Prologue.
    string LenOf(ValueType itertype, const Place &v) {
        switch (itertype) {
            case V_INT:
                return Read(v);
            case V_VECTOR:
            case V_STRING:
                return cat(Read(v), "->len");
            default:
                assert(false);
                return {};
        }
    }

    // The loop condition is an increment and a compare, small enough to be worth not calling for
    // the same reasons as GenScalarBinOp.
    int GenForCond(ValueType itertype) {
        // Reads the counter and the object being iterated, and leaves both for the body.
        TrackUseDef(2, 2);
        auto len = LenOf(itertype, Slot(1, itertype == V_INT ? VK_INT
                                         : itertype == V_STRING ? VK_STRING : VK_VECTOR));
        return GenForNext(Slot(2, VK_INT), len);
    }

    int GenForNext(const Place &i, string_view len) {
        auto lab = Label();
        Write(cb, i, cat(Read(i), " + 1"));
        append(cb, "    if (!(", Read(i), " < ", len, ")) goto block", lab, ";\n");
        return lab;
    }

    // Both of these copy the loop counter to the top of the stack, from below the object being
    // iterated, which is `width` slots.
    void GenForCounter(int useslots, int defslots, int width = 1) {
        TrackUseDef(useslots, defslots);
        CopyValue(cb, Slot(0, VK_INT), Slot(width + 1, VK_INT));
    }

    // A loop over a fixed-size array reads its elements from an array that has a copy of what
    // is on the stack. Gives the index of it, see LoopArray.
    int GenLoopArray(TypeRef type) {
        auto width = ValWidth(type);
        auto array = (int)f_loop_arrays.size();
        f_loop_arrays.push_back(type);
        TrackUseDef(width, width);
        for (int i = 0; i < width; i++) {
            auto s = Slot(width - i, type, i);
            CopyValue(cb, StorageSlot(LoopArray(array), type, i), s);
            // Only the references are used again, to give them up at the end.
            if (type->t != V_STRUCT_R && HasPending(s.slot)) pending[s.slot].expr.clear();
        }
        return array;
    }

    // The element the loop is on, which the loop variable gets references of its own to.
    void GenForArrayElem(TypeRef type) {
        auto elemtype = ArrayElement(type);
        auto width = ValWidth(elemtype);
        auto array_width = ValWidth(type);
        TrackUseDef(array_width + 1, array_width + 1 + width);
        auto idx = Read(Slot(array_width + 1, VK_INT));
        auto elem = cat(LoopArray(loops.back().array), "[", idx, "]");
        for (int i = 0; i < width; i++) {
            auto d = Slot(-i, elemtype, i);
            CopyValue(cb, d, StorageSlot(elem, elemtype, i));
            rc_tag = "forelem";
            if (IsRefNil(SlotType(elemtype, i)->t)) GenIncRef(cb, d);
            rc_tag.clear();
        }
    }

    // The element the loop is on, at the counter below the object being iterated. The loop
    // condition already established the counter is in range, so this needs no check.
    void GenForElem(bool isstring, TypeRef elemtype, bool owns_refs) {
        auto width = ValWidth(elemtype);
        TrackUseDef(2, width + 2);
        auto idx = Read(Slot(2, VK_INT));
        if (isstring) {
            auto str = Read(Slot(1, VK_STRING));
            auto data = cpp ? cat("((unsigned char *)", str, "->data())")
                            : cat("STRING_DATA(", str, ")");
            Write(cb, Slot(0, VK_INT), cat("(long long)", data, "[", idx, "]"));
            return;
        }
        auto elems = cat(Read(Slot(1, VK_VECTOR)), cpp ? "->ElemSlots()" : "->elems");
        // A struct element is the same load per slot it occupies.
        for (int i = 0; i < width; i++) {
            CopyValue(cb, Slot(-i, elemtype, i), Elem(elems, elemtype, cat(idx), i));
        }
        rc_tag = "forelem";
        for (int i = 0; i < width; i++) {
            if (owns_refs && IsRefNil(SlotType(elemtype, i)->t))
                GenIncRef(cb, Slot(-i, elemtype, i));
        }
        rc_tag.clear();
    }

    void Generate(const For &node, size_t retval) {
        EmitPushInt(-1);  // i
        temptypestack.push_back({ type_int, LT_ANY });
        Gen(node.iter, 1);
        auto itertype = node.iter->exptype;
        auto array_len = ArrayLen(itertype);
        auto array = array_len ? GenLoopArray(itertype) : -1;
        auto startloop = EmitLabelDefBackwards();
        loops.push_back({ &node, temptypestack.size(), startloop, defers.size(), array });
        auto break_level = breaks.size();
        auto tstack_level = tstack_size;
        int exitloop = -1;
        switch (node.iter->exptype->t) {
            case V_INT:      exitloop = GenForCond(V_INT); break;
            case V_STRING:   exitloop = GenForCond(V_STRING); break;
            case V_VECTOR:   exitloop = GenForCond(V_VECTOR); break;
            case V_STRUCT_R:
            case V_STRUCT_S: {
                auto width = ValWidth(itertype);
                TrackUseDef(width + 1, width + 1);
                exitloop = GenForNext(Slot(width + 1, VK_INT), cat(array_len));
                break;
            }
            default:         assert(false);
        }
        Gen(node.fbody, 0);
        EmitJumpBack(startloop);
        EmitLabelDef(exitloop);
        loops.pop_back();
        assert(tstack_level == tstack_size); (void)tstack_level;
        if (array_len) {
            GenPop(temptypestack.back());
            TakeTemp(2, true);
        } else {
            TakeTemp(2, false);
            PopTemp();
        }
        PopTemp();
        ApplyBreaks(break_level);
        assert(!retval);
        (void)retval;
    }

    void Generate(const ForLoopElem &node, size_t /*retval*/) {
        auto typelt = temptypestack.back();
        switch (typelt.type->t) {
            case V_INT:
                GenForCounter(2, 3);
                break;
            case V_STRING:
                GenForElem(true, type_int, false);
                break;
            case V_VECTOR: {
                auto sub = typelt.type->sub;
                // A single reference can be borrowed, see SpecIdent::speculative.
                auto borrowed = !IsStruct(sub->t) && node.sid && IsBorrow(node.sid->lt);
                GenForElem(false, sub, !borrowed);
                break;
            }
            case V_STRUCT_R:
            case V_STRUCT_S:
                GenForArrayElem(typelt.type);
                break;
            default:
                assert(false);
        }
    }

    void Generate(const ForLoopCounter & /*node*/, size_t /*retval*/) {
        GenForCounter(1, 2, ValWidth(temptypestack.back().type));
    }

    void GenLoopExit(bool is_break, size_t retval) {
        assert(rettypes.empty());
        assert(!loops.empty());
        auto loop = loops.back();
        GenDefers(loop.defer_level);
        // A jump inside an expression abandons its earlier operands, including owned
        // arguments. Breaking out of a for also drops its counter and iterable.
        auto level = loop.temp_level;
        assert(temptypestack.size() >= level);
        if (is_break && Is<For>(loop.node)) level -= 2;
        auto tstackbackup = tstack_size;
        auto pendingbackup = pending;
        for (auto i = temptypestack.size(); i > level; i--) GenPop(temptypestack[i - 1]);
        if (is_break) breaks.push_back(EmitJump());
        else EmitJumpBack(loop.continue_label);

        // As for a return, the enclosing expression still expects its stack and results
        // while generating the code after the jump.
        tstack_size = tstackbackup;
        pending = std::move(pendingbackup);
        for (size_t i = 0; i < retval; i++) {
            rettypes.push_back({ type_undefined, LT_ANY });
            PushTemp();
        }
    }

    void Generate(const Break & /*node*/, size_t retval) {
        GenLoopExit(true, retval);
    }

    void Generate(const Continue & /*node*/, size_t retval) {
        GenLoopExit(false, retval);
    }

    void Generate(const Switch &node, size_t retval) {
        Gen(node.value, 1);
        TakeTemp(1, true);
        // See if we do a type dispatch (always a jump table).
        if (IsDynamicType(node.value->exptype)) {
            GenerateTypeDispatch(node, retval);
            return;
        }
        assert(ValWidth(node.value->exptype) == 1);
        // See if we should do an integer jump table version.
        if (GenerateJumpTable(node, retval))
            return;
        // Do slow default implementation for sparse integers, expressions and strings.
        auto valtlt = TypeLT{ *node.value, 0 };
        vector<int> nextcase, thiscase, exitswitch;
        bool have_default = false;
        PopTemp();
        BlockStack bs(tstack_size);
        for (auto n : node.cases->children) {
            bs.Start();
            PushTemp();
            EmitLabelDefs(nextcase);
            temptypestack.push_back(valtlt);
            auto cas = AssertIs<Case>(n);
            if (cas->pattern->children.empty()) have_default = true;
            for (auto c : cas->pattern->children) {
                auto is_last = c == cas->pattern->children.back();
                GenDup(valtlt);
                int loc = -1;
                auto switchtype = node.value->exptype;
                if (auto r = Is<Range>(c)) {
                    Gen(r->start, 1);
                    GenMathOp(switchtype, c->exptype, switchtype, MOP_GE);
                    loc = EmitJumpFail(0, VK_INT);
                    if (is_last) nextcase.push_back(loc);
                    GenDup(valtlt);
                    Gen(r->end, 1);
                    GenMathOp(switchtype, c->exptype, switchtype, MOP_LE);
                } else {
                    // FIXME: if this is a string, will alloc a temp string object just for the
                    // sake of comparison. Better to create special purpose opcode to compare with
                    // const string.
                    Gen(c, 1);
                    GenMathOp(switchtype, c->exptype, switchtype, MOP_EQ);
                }
                if (is_last) {
                    auto lab = EmitJumpFail(0, VK_INT);
                    nextcase.push_back(lab);
                } else {
                    auto lab = EmitJumpNoFail(0, VK_INT);
                    thiscase.push_back(lab);
                }
                if (Is<Range>(c)) {
                    if (!is_last) EmitLabelDef(loc);
                }
            }
            EmitLabelDefs(thiscase);
            GenPop(valtlt);
            TakeTemp(1, false);
            Generate(*cas, retval);
            bs.End();
            if (n != node.cases->children.back() || !have_default) {
                auto lab = EmitJump();
                exitswitch.push_back(lab);
            }
        }
        EmitLabelDefs(nextcase);
        if (!have_default) {
            bs.Start();
            PushTemp();
            GenPop(valtlt);
            bs.End();
        }
        EmitLabelDefs(exitswitch);
        bs.Exit(*this);
    }

    static pair<IntConstant *, IntConstant *> get_range(Node *c) {
        auto start = c;
        auto end = c;
        if (auto r = Is<Range>(c)) {
            start = r->start;
            end = r->end;
        }
        return { Is<IntConstant>(start), Is<IntConstant>(end) };
    }

    bool GenerateJumpTable(const Switch &node, size_t retval) {
        if (node.value->exptype->t != V_INT)
            return false;
        int64_t mini = INT64_MAX / 2, maxi = INT64_MIN / 2;
        int64_t num = 0;
        // We clamp ranges to this, to cause too big ranges to make load factor sparse.
        const int64_t max_range_weight = 10;
        for (auto n : node.cases->children) {
            auto cas = AssertIs<Case>(n);
            for (auto c : cas->pattern->children) {
                auto [istart, iend] = get_range(c);
                if (!istart || !iend || istart->integer > iend->integer)
                    return false;
                // The table is indexed with an int, and nothing below can overflow within
                // what fits one.
                if (istart->integer < INT32_MIN || iend->integer >= INT32_MAX)
                    return false;
                num += std::min(max_range_weight, iend->integer - istart->integer + 1);
                mini = std::min(mini, istart->integer);
                maxi = std::max(maxi, iend->integer);
            }
        }
        // Decide if jump table is economic.
        const int64_t min_vals = 3;     // Minimum to do jump table.
        // TODO: This should be slightly non-linear? More values means you really want the
        // jump table, typically.
        const int64_t min_load_factor = 5;
        int64_t range = maxi - mini + 1;
        if (num < min_vals || range / num > min_load_factor)
            return false;
        // Inlining can turn different expressions into overlapping constant patterns
        // after type checking. As in the sequential switch, the first match wins.
        vector<vector<int>> case_values(node.cases->children.size());
        vector<bool> claimed((size_t)range);
        for (auto [i, n] : enumerate(node.cases->children)) {
            for (auto c : AssertIs<Case>(n)->pattern->children) {
                auto [istart, iend] = get_range(c);
                for (auto v = istart->integer; v <= iend->integer; v++) {
                    if (claimed[v - mini]) continue;
                    claimed[v - mini] = true;
                    case_values[i].push_back((int)v);
                }
            }
        }
        TrackUseDef(1, 0);
        GenerateJumpTableMain(node, retval, case_values);
        return true;
    }

    void GenerateJumpTableMain(const Switch &node, size_t retval,
                               const vector<vector<int>> &case_values) {
        // The cases are jump targets, so what is on the stack has to be in its slots.
        string on;
        auto on_types = IsDynamicType(node.value->exptype);
        if (on_types) {
            // The case labels are the type indices themselves, so the value to switch on is the one
            // the object carries, or the type slot of a struct in an abstract struct family, which
            // is the first of its slots, see GenerateTypeDispatch.
            on = IsStruct(node.value->exptype->t)
                ? FamilyIndexText(Slot(ValWidth(node.value->exptype), VK_INT),
                                  *node.value->exptype->udt->family_root)
                : TypeIdOf(Read(Slot(1, VK_OBJECT)));
        } else {
            on = Read(Slot(1, VK_INT));
        }
        Flush();
        if (cpp) {
            append(cb, "    switch (", on, ") {\n");
        } else {
            append(cb, "    { ", on_types ? "int" : "long long", " top = ", on,
                   "; switch (top) {\n");
        }
        // Nothing reaches a case that others take all values of, or whose types the value is known
        // not to have. It gets no code, since that would have no label in front of it.
        auto reachable = [&](size_t i) {
            return !case_values[i].empty() ||
                   AssertIs<Case>(node.cases->children[i])->pattern->children.empty();
        };
        auto last = node.cases->children.size() - 1;
        while (last && !reachable(last)) last--;
        vector<int> exitswitch;
        BlockStack bs(tstack_size);
        // The case that produces the value may be one without code.
        bs.max += ValWidthMulti(node.exptype, retval);
        for (auto [i, n] : enumerate(node.cases->children)) {
            auto is_last = i == last;
            if (!is_last && !reachable(i)) continue;
            bs.Start();
            auto cas = AssertIs<Case>(n);
            TrackUseDef(0, 0);
            Flush();
            append(cb, "    ");
            for (auto v : case_values[i]) append(cb, "case ", v, ":");
            // A type switch is exhaustive. Mark the last case as the default so the C
            // compiler knows that the slots holding the result are always initialized.
            if (cas->pattern->children.empty() || (on_types && is_last)) append(cb, "default:");
            // A case body may stay pending until after the switch, so labels need a statement.
            cb += ";\n";
            Generate(*cas, retval);
            bs.End();
            if (!is_last) {
                auto lab = EmitJump();
                exitswitch.push_back(lab);
            }
        }
        TrackUseDef(0, 0);
        if (cpp) cb += "    } // switch\n";
        else cb += "    }} // switch\n";
        EmitLabelDefs(exitswitch);
        bs.Exit(*this);
    }

    void GenerateTypeDispatch(const Switch &node, size_t retval) {
        // The value is borrowed, so its slots are just given up.
        TrackUseDef(ValWidth(node.value->exptype), 0);
        // Use the cases selected during typechecking, even if inlining narrowed the receiver.
        vector<vector<int>> case_values(node.cases->children.size());
        for (auto [sub, index] : node.type_cases) {
            case_values[index].push_back(sub->family_root ? sub->FamilyIndex()
                                                         : (int)GetTypeTableOffset(&sub->thistype));
        }
        GenerateJumpTableMain(node, retval, case_values);
    }

    void Generate(const Case &node, size_t retval) {
        if (!node.IsEnumRangeError()) {
            Gen(node.cbody, retval);
            TakeTemp(retval, true);
        } else {
            // An empty default case signals runtime error for enums. An `out_of_range` case takes
            // the exact same slot, but has a user block to run instead, so it is never empty.
            assert(node.pattern->children.empty() && !node.out_of_range);
            // FIXME: would be great to ensure the offending value is still on the stack for
            // this instruction to have access to.
            TrackUseDef(0, 0);
            append(cb, "    RtEnumRangeErr(vm);\n");
        }
    }

    // All that is left of an assert in the common case is the test; the reporting is a call,
    // given the text of the condition as one of the string constants, see EmitConstantStrings.
    void EmitAssert(int defslots, int line, int fileidx, int text, VKind k) {
        TrackUseDef(1, defslots);
        auto test = TruthOperand(Slot(1, k), 2).text;
        append(cb, "    if (!", test, ") ",
               cpp ? "vm.AssertFailed(" : "AssertFailed(vm, ",
               line, ", ", fileidx, ", (LString *)&str", text, ");\n");
    }

    void Generate(const Assert &node, size_t retval) {
        if (retval || runtime_checks >= RUNTIME_ASSERT) {
            Gen(node.child, 1);
            TakeTemp(1, false);
            if (runtime_checks >= RUNTIME_ASSERT) {
                EmitAssert(!!retval, node.child->line.line, node.child->line.fileidx,
                           ConstantString(node.text), KindOf(node.child->exptype));
            }
        } else {
            Gen(node.child, 0);
        }
    }
};

}  // namespace lobster
