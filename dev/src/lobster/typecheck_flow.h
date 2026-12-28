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

// Branches, loops, switches, assertions, and how flow promotions pass thru them.
// This topic depends only on TypeCheckLocations and TypeCheckBase.

namespace lobster {

struct TypeCheckFlow : virtual TypeCheckLocations {
    Switch *switch_case_context = nullptr;
    // Switch cases are typechecked thru the generic TT(), so Case::TypeCheck
    // leaves theirs here for Switch::TypeCheck to pick up.
    FlowBranch case_flow;

    TypeCheckFlow() {}

    TypeRef TypeCheckBranch(bool iftrue, const Node *condition, Block *block, size_t reqret,
                            FlowBranch *fb = nullptr) {
        auto flowstart = CheckFlowTypeChanges(iftrue, condition);
        // Loops don't pass an fb: their body may run any number of times, so
        // its demotions have to hold for the code around it as well.
        vector<TypeRef> outer;
        if (fb) BackupFlow(flowstart, outer);
        block->TypeCheck(ASTChecker(), reqret, {});
        if (fb) {
            CollectFlowPromotions(flowstart, fb->promoted);
            CollectFlowDemotions(outer, fb->demoted);
        }
        CleanUpFlow(flowstart);
        return block->exptype;
    }

    void TypeCheckAndOr(BinOp &ao, bool only_true_type, bool reqret, TypeRef &promoted_type) {
        // only_true_type supports patterns like ((a & b) | c) where the type of a doesn't matter,
        // and the overal type should be the union of b and c.
        // Or a? | b, which should also be the union of a and b.
        TypeRef tleft, tright;
        TypeCheckAndOrSub(ao.left, Is<Or>(ao), true, tleft);
        auto flowstart = CheckFlowTypeChanges(Is<And>(ao), ao.left);
        auto left_end = flowstack.size();
        TypeCheckAndOrSub(ao.right, only_true_type, reqret, tright);
        // Replaying the left condition alone would undo a write by the right,
        // e.g. `x != nil and clear_x()`. Save only the exceptional cases.
        changed_left_flow.erase(&ao);
        for (auto i = flowstart; i < left_end; i++) {
            if (!flowstack[i].demoted_by) continue;
            changed_left_flow[&ao].assign(flowstack.begin() + flowstart, flowstack.begin() + left_end);
            break;
        }
        CleanUpFlow(flowstart);
        if (only_true_type && Is<And>(ao)) {
            ao.exptype = tright;
            ao.lt = LifetimeUnion(ao.left, ao.right, true);
        } else {
            // A nil (or a variable initialized from an untyped nil) whose element type is
            // still unbound arrives here as that element type (see TypeCheckAndOrSub), which
            // the union binds to the other operand's type.
            auto lparent = ao.left->exptype->t == V_NIL && tleft->t != V_NIL ? V_NIL : V_UNDEFINED;
            auto rparent = ao.right->exptype->t == V_NIL && tright->t != V_NIL ? V_NIL : V_UNDEFINED;
            ao.exptype = Union(tleft, tright, "lhs", "rhs", CF_NONE, nullptr, lparent, rparent);
            // An enum (e.g. bool) mixed with a plain int would result in the int value,
            // which is surprising, so treat it like unrelated types below and force to
            // bool, rather than letting the enum decay to int.
            if (tleft->t == V_INT && tright->t == V_INT && tleft->e != tright->e)
                ao.exptype = type_undefined;
            if (ao.exptype->t == V_UNDEFINED) {
                // Unless that type cannot be nilable (see UnifyVar), which leaves the nil
                // without a type.
                if (lparent == V_NIL && tleft->t == V_VAR) {
                    Error(ao, "nil cannot take type ", Q(TypeName(tright)),
                              ", which cannot be nilable");
                } else if (rparent == V_NIL && tright->t == V_VAR) {
                    Error(ao, "nil cannot take type ", Q(TypeName(tleft)),
                              ", which cannot be nilable");
                }
                // Special case: unlike elsewhere, we allow merging scalar and reference types,
                // since they are just tested and thrown away. To make this work, we force all
                // values to bools.
                MakeBool(ao.left);
                MakeBool(ao.right);
                ao.exptype = &st.default_bool_type->thistype;
                ao.lt = LT_ANY;
            } else {
                // A vector result aliases the selected operand. Only a fresh vector
                // can take a wider element type. The left side of `and` can only
                // contribute nil, never a vector.
                if (ao.exptype->ElementIfNil()->t == V_VECTOR) {
                    auto check_vector = [&](Node *n, TypeRef type) {
                        while (auto a = Is<And>(n)) n = a->right;
                        auto cf = Is<VectorConstructor>(n) ? CF_COVARIANT : CF_NONE;
                        if (!ConvertsTo(type, ao.exptype, cf))
                            RequiresError(TypeName(ao.exptype), type, *n, "", ao.Name());
                    };
                    if (Is<Or>(ao)) check_vector(ao.left, tleft);
                    check_vector(ao.right, tright);
                }
                ao.lt = LifetimeUnion(ao.left, ao.right, Is<And>(ao));
            }
        }
        promoted_type = ao.exptype;
    }

    void TypeCheckAndOrSub(Node *&n, bool only_true_type, bool reqret, TypeRef &promoted_type) {
        // only_true_type supports patterns like ((a & b) | c) where the type of a doesn't matter,
        // and the overal type should be the union of b and c.
        // Or a? | b, which should also be the union of a and b.
        if (!Is<And>(n) && !Is<Or>(n)) {
            TT(n, reqret, LT_ANY);
            NoStruct(*n, "and / or");
            promoted_type = n->exptype;
            if (promoted_type->t == V_NIL && only_true_type)
                promoted_type = promoted_type->Element();
        } else {
            auto ao = dynamic_cast<BinOp *>(n);
            assert(ao);
            TypeCheckAndOr(*ao, only_true_type, reqret, promoted_type);
        }
    }

    optional<VTValue> TypeCheckCondition(Node *&condition, Node *context, const char *name) {
        TT(condition, 1, LT_BORROW);
        NoStruct(*condition, name);
        DecBorrowers(condition->lt, *context);
        if (IsRef(condition->exptype->t)) {
            Warn(*condition, "condition will always succeed with non-nil reference type ",
                Q(TypeName(condition->exptype)));
        }
        VTValue cval;
        if (condition->ConstVal(this, cval) != V_VOID) return cval;
        return {};
    }

    Lifetime LifetimeUnion(Node *&a, Node *&b, bool is_and) {
        // The left side of and contributes at most nil. Even when both operands
        // are owned, only the right one can pass ownership to the result.
        if (is_and) {
            AdjustLifetime(a, LT_BORROW);
            DecBorrowers(a->lt, *a);
            return b->lt;
        }
        if (a->lt == b->lt) {
            DecBorrowers(b->lt, *b);
            return a->lt;
        } else if (a->lt == LT_ANY && b->lt >= LT_BORROW) {
            // This case may apply in an if-then between a var and nil, or an and/or between
            // a var and a scalar.
            return b->lt;
        } else if (b->lt == LT_ANY && a->lt >= LT_BORROW) {
            // Same.
            return a->lt;
        } else {
            // FIXME: for cases where both sides are >= LT_BORROW (in an if-then) we'd like to
            // combine both lifetimes into one, but we currently can't represent that.
            AdjustLifetime(a, LT_KEEP);
            AdjustLifetime(b, LT_KEEP);
            return LT_KEEP;
        }
    }

    Node *Check(Block &node, size_t reqret, TypeRef /*parent_bound*/) {
        // Function scoping has been resolved by the declchecker, so no functions
        // need to be brought into scope here.
        auto defers_start = scopes.back().defers.size();
        for (auto &c : node.children) {
            TT(c, c != node.children.back() ? 0 : reqret, LT_ANY);
        }
        if (scopes.back().defers.size() > defers_start) {
            // The bodies run after the value of the block has been computed, so may write to
            // what it would borrow.
            AdjustLifetime(node.children.back(), LT_KEEP);
            if (!node.Terminal(*this)) ReplayDefers(defers_start);
            scopes.back().defers.resize(defers_start);
        }
        node.lt = node.children.back()->lt;
        node.exptype = node.children.back()->exptype;
        return &node;
    }

    Node *Check(Seq &node, size_t reqret, TypeRef /*parent_bound*/) {
        TT(node.head, 0, LT_ANY);
        TT(node.tail, reqret, LT_ANY);
        node.exptype = node.tail->exptype;
        node.lt = node.tail->lt;
        return &node;
    }

    Node *Check(Or &node, size_t reqret, TypeRef /*parent_bound*/) {
        TypeRef dummy;
        TypeCheckAndOr(node, false, reqret, dummy);
        return &node;
    }

    Node *Check(And &node, size_t reqret, TypeRef /*parent_bound*/) {
        TypeRef dummy;
        TypeCheckAndOr(node, false, reqret, dummy);
        return &node;
    }

    Node *Check(IfThen &node, size_t, TypeRef /*parent_bound*/) {
        auto constant = TypeCheckCondition(node.condition, &node, "if");
        if (!constant || constant->i) {
            FlowBranch thenb;
            TypeCheckBranch(true, node.condition, node.truepart, 0, &thenb);
            if (constant) {
                // Always taken, so nothing merges into it.
                ApplyFlow(thenb);
            } else if (node.truepart->Terminal(*this)) {
                // This is an if ..: return, we should leave promotions for code after the if.
                // Nothing the branch did to the flow types reaches that code.
                CheckFlowTypeChanges(false, node.condition);
            } else {
                // Code after the if is reached both by falling out of the branch and
                // by skipping it, so keep only what holds either way. Skipping it
                // means the condition was false, which may promote by itself.
                auto flowstart = CheckFlowTypeChanges(false, node.condition);
                FlowBranch elseb;
                CollectFlowPromotions(flowstart, elseb.promoted);
                CleanUpFlow(flowstart);
                MergeFlowPromotions(thenb.promoted, elseb.promoted);
                ApplyFlow(thenb);
            }
            if (constant && constant->i) {
                // Replace if-then by just the branch.
                auto r = node.truepart;
                node.truepart = nullptr;
                delete &node;
                return r;
            }
        } else {
            // constant == false: this if-then is entirely redundant, replace.
            auto r = VoidNode(*new DefaultVal(node.line));
            delete &node;
            return r;
        }
        // No else: this always returns void.
        node.truepart->exptype = type_void;
        return VoidNode(node);
    }

    Node *Check(IfElse &node, size_t reqret, TypeRef /*parent_bound*/) {
        auto constant = TypeCheckCondition(node.condition, &node, "if");
        if (!constant) {
            FlowBranch thenb, elseb;
            auto tleft = TypeCheckBranch(true, node.condition, node.truepart, reqret, &thenb);
            auto tright = TypeCheckBranch(false, node.condition, node.falsepart, reqret, &elseb);
            auto tterm = node.truepart->Terminal(*this);
            auto fterm = node.falsepart->Terminal(*this);
            // Code after this is reached over whichever branches can fall out of.
            if (tterm) {
                if (!fterm) ApplyFlow(elseb);
            } else if (fterm) {
                ApplyFlow(thenb);
            } else {
                MergeFlowPromotions(thenb.promoted, elseb.promoted);
                for (auto i : elseb.demoted) thenb.demoted.push_back(i);
                ApplyFlow(thenb);
            }
            // FIXME: this is a bit of a hack. Much better if we had an actual type
            // to signify NORETURN, to be taken into account in more places.
            if (tterm) {
                node.exptype = tright;
                node.lt = node.falsepart->lt;
            } else if (fterm) {
                node.exptype = tleft;
                node.lt = node.truepart->lt;
            } else {
                node.exptype = Union(tleft, tright, "then branch", "else branch",
                                   CF_COERCIONS, &node);
                SubType(node.truepart->children.back(), node.exptype, "then branch", node);
                SubType(node.falsepart->children.back(), node.exptype, "else branch", node);
                node.lt = LifetimeUnion(node.truepart->children.back(), node.falsepart->children.back(), false);
            }
            return &node;
        } else if (constant->i) {
            // Ignore the else part, and delete it, since we don't want to TT it.
            FlowBranch thenb;
            TypeCheckBranch(true, node.condition, node.truepart, reqret, &thenb);
            ApplyFlow(thenb);
            auto r = node.truepart;
            node.truepart = nullptr;
            delete &node;
            return r;
        } else {
            // Ignore the then part, and delete it, since we don't want to TT it.
            FlowBranch elseb;
            TypeCheckBranch(false, node.condition, node.falsepart, reqret, &elseb);
            ApplyFlow(elseb);
            auto r = node.falsepart;
            node.falsepart = nullptr;
            delete &node;
            return r;
        }
    }

    Node *Check(While &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        TypeCheckCondition(node.condition, &node, "while");
        EnterLoop();
        TypeCheckBranch(true, node.condition, node.wbody, 0);
        node.has_break = scopes.back().loop_flow.back().has_break;
        LeaveLoop();
        return VoidNode(node);
    }

    Node *Check(For &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        TT(node.iter, 1, LT_BORROW);
        auto itertype = node.iter->exptype;
        if (itertype->t == V_INT || itertype->t == V_STRING)
            itertype = type_int;
        else if (itertype->t == V_VECTOR)
            itertype = itertype->Element();
        else if (ArrayLen(itertype)) {
            TypeRef holder_type;
            auto held_by_const = ReadOnlyHolder(*node.iter, holder_type) != nullptr;
            // The loop is over the array as it was at the start, so it keeps what that holds.
            if (itertype->t == V_STRUCT_R) AdjustLifetime(node.iter, LT_KEEP);
            itertype = ArrayElement(itertype);
            // As when indexing it, see Indexing.
            if (held_by_const && itertype->ConstWithHolder()) itertype = st.AddConst(itertype);
        } else {
            Error(node, Q("for"), " can only iterate over int / string / vector / array, not ",
                            Q(TypeName(itertype)), DemotionNote(*node.iter));
            itertype = type_error;
        }
        st.BlockScopeStart();
        auto def = Is<Define>(node.fbody->children[0]);
        ForLoopElem *fle = nullptr;
        if (def) {
            fle = Is<ForLoopElem>(def->child);
            if (fle) {
                fle->exptype = itertype;
                fle->iter = node.iter;
                fle->elem_borrow = LT_UNDEF;
                fle->sid = nullptr;
                if (def->tsids[0].sid->withtype)
                    st.AddWithStructTT(itertype, def->tsids[0].sid->id, scopes.back().sf);
                // The loop variable may borrow the element rather than own it (see
                // SpecIdent::speculative): the elements of the vector are borrowed for the
                // duration of the loop, and a write to them in the body turns the variable into
                // an owner. Whether the variable takes the borrow is up to its Define.
                if (node.iter->exptype->t == V_VECTOR && SpecBorrowable(itertype)) {
                    LValContext lv(*node.iter);
                    if (lv.IsValid()) {
                        lv.derefs.push_back(&elem_field);
                        fle->elem_borrow = PushBorrowPath(lv, node.iter->line);
                    }
                }
            }
        }
        EnterLoop();
        node.fbody->TypeCheck(ASTChecker(), 0, {});
        LeaveLoop();
        st.BlockScopeCleanup();
        if (fle && fle->sid && fle->sid->speculative) ReleaseSpeculative(fle->sid);
        DecBorrowers(node.iter->lt, node);
        return VoidNode(node);
    }

    Node *Check(ForLoopElem &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        // Already been assigned a type in For, and possibly a borrow of the elements.
        node.lt = node.elem_borrow >= 0 ? node.elem_borrow : LT_KEEP;
        return &node;
    }

    Node *Check(ForLoopCounter &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        node.exptype = type_int;
        node.lt = LT_ANY;
        return &node;
    }

    // A break or continue, which leaves the innermost loop of the function it is in.
    Node *TypeCheckLoopExit(Node &node, size_t /*reqret*/) {
        auto &sc = scopes.back();
        if (sc.in_defer && sc.loop_flow.size() == sc.defer_loops) {
            Error(node, Q(node.Name()), " cannot leave the body of a ", Q("defer"));
        } else if (sc.loop_flow.empty()) {
            Error(node, Q(node.Name()), " must occur inside a ", Q("while"), " or ", Q("for"));
        } else {
            ReplayDefers(sc.loop_flow.back().defers_start);
            RecordLoopFlowExit(Is<Break>(node) != nullptr);
        }
        return VoidNode(node);
    }

    // The body is typechecked once, here, though it runs at every exit of the block, each of
    // which has its own flow types: it assumes only what holds at all of them, and what it
    // writes takes effect at the exits rather than for the code that follows, see
    // ReplayDefers. Ownership needs nothing special: every variable it can name lives (and
    // holds on to what it borrows) until the end of the function, so any write between here
    // and an exit is checked against them, and what an exit passes on (the value of a return
    // or a block) is owned.
    Node *Check(Defer &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        // By index, since the calls in the body add to scopes.
        auto si = scopes.size() - 1;
        auto &sf = *scopes[si].sf;
        auto flow = flowstack;
        ForgetPromotions(node);
        auto in_defer = scopes[si].in_defer;
        auto defer_loops = scopes[si].defer_loops;
        scopes[si].in_defer = true;
        scopes[si].defer_loops = scopes[si].loop_flow.size();
        auto writes_start = sf.reuse_assign_events.size();
        TT(node.child, 0, LT_ANY);
        auto &sc = scopes[si];
        sc.in_defer = in_defer;
        sc.defer_loops = defer_loops;
        sc.defers.push_back({ writes_start, sf.reuse_assign_events.size() });
        sf.has_defers = true;
        flowstack = flow;
        if (!sc.loop_flow.empty()) {
            // The code that follows also runs after the body, in the next iteration, where it
            // can rely on promotions made in the loop, but not on those from outside of it.
            ReplayDefers(sc.defers.size() - 1);
            auto in_loop = sc.loop_flow.back().entry.size();
            std::copy(flow.begin() + in_loop, flow.end(), flowstack.begin() + in_loop);
        }
        return VoidNode(node);
    }

    // Hides every promotion that a write between here and an exit of the block could undo from
    // the body of a `defer`: all but those of variables that are never assigned.
    void ForgetPromotions(const Defer &node) {
        auto num = flowstack.size();
        for (size_t i = 0; i < num; i++) {
            auto fi = flowstack[i];
            if (fi.now->Equal(*fi.old)) continue;
            if (fi.derefs.empty() && fi.sid->id->single_assignment) continue;
            // One item on top of all others hides them, and has the type from before the first.
            auto hidden = false;
            for (auto j = num; j < flowstack.size(); j++) hidden |= flowstack[j].SamePath(fi);
            if (hidden) continue;
            size_t first = 0;
            while (!flowstack[first].SamePath(fi)) first++;
            demotions.push_back(make_unique<Demotion>(Demotion {
                node.line, fi, fi, fi, fi.now, nullptr, node.line, true }));
            FlowItem unpromoted(fi, flowstack[first].old);
            unpromoted.demoted_by = demotions.back().get();
            flowstack.push_back(unpromoted);
        }
    }

    Node *Check(Switch &node, size_t reqret, TypeRef /*parent_bound*/) {
        // TODO: much like If, should only typecheck one case if the value is constant, and do
        // the corresponding work in the optimizer.
        TT(node.value, 1, LT_BORROW);
        DecBorrowers(node.value->lt, node);
        auto ptype = node.value->exptype;
        auto on_types = IsDynamicType(ptype);
        if (!ptype->Numeric() && ptype->t != V_STRING && !on_types) {
            Error(node, "switch value must be int / float / string / class / abstract struct");
            ptype = type_error;
        }
        node.exptype = nullptr;
        ssize_t default_loc = -1;
        ssize_t out_of_range_loc = -1;
        vector<bool> enum_cases;
        // The values the int cases so far test, a range per pattern.
        vector<pair<iint, iint>> ints_seen;
        set<UDT *> types_seen;
        if (ptype->IsEnum()) enum_cases.resize(ptype->e->vals.size());
        VoidNode(*node.cases);
        FlowBranch merged;
        bool any_fallthrough = false;
        for (auto [i, n] : enumerate(node.cases->children)) {
            switch_case_context = &node;
            TT(n, reqret, LT_KEEP);
            auto cflow = std::move(case_flow);
            auto cas = AssertIs<Case>(n);
            if (!cas->pattern->Arity()) (cas->out_of_range ? out_of_range_loc : default_loc) = i;
            VoidNode(*cas->pattern);
            for (auto c : cas->pattern->children) {
                if (on_types) {
                    auto udtref = Is<UDTRef>(c);
                    if (!udtref)
                        Error(*c, "non-type value in switch on type");
                    else if (!types_seen.insert(udtref->udt).second)
                        Error(*c, "type ", Q(udtref->udt->name), " used twice in switch");
                } else {
                    SubTypeT(c->exptype, ptype, *c, "", "case");
                    DecBorrowers(c->lt, *cas);
                    // The pattern tests the values `lo` to `hi`, however many those are: a
                    // range is never gone thru a value at a time.
                    auto RegRange = [&](iint lo, iint hi) {
                        if (lo > hi) return;  // Tests nothing.
                        if (ptype->IsEnum()) {
                            for (auto [i, ev] : enumerate(ptype->e->vals)) {
                                if (ev->val >= lo && ev->val <= hi) enum_cases[i] = true;
                            }
                        }
                        for (auto [slo, shi] : ints_seen) {
                            if (lo <= shi && slo <= hi) {
                                Error(*c, "integer value used twice in switch: ",
                                      std::max(lo, slo));
                                break;
                            }
                        }
                        ints_seen.push_back({ lo, hi });
                    };
                    if (auto r = Is<Range>(c)) {
                        VTValue vs, ve;
                        if (r->start->ConstVal(this, vs) == V_INT &&
                            r->end->ConstVal(this, ve) == V_INT) {
                            RegRange(vs.i, ve.i);
                        }
                    } else {
                        VTValue v;
                        if (c->ConstVal(this, v) == V_INT) RegRange(v.i, v.i);
                    }
                }
            }
            if (!cas->cbody->Terminal(*this)) {
                node.exptype = node.exptype.Null() ? cas->cbody->exptype
                                         : Union(node.exptype, cas->cbody->exptype, "switch type", "case type",
                                                    CF_COERCIONS, cas);
                // Only cases that can fall out of the switch decide what holds
                // after it.
                for (auto d : cflow.demoted) merged.demoted.push_back(d);
                if (!any_fallthrough) merged.promoted = std::move(cflow.promoted);
                else MergeFlowPromotions(merged.promoted, cflow.promoted);
                any_fallthrough = true;
            }
        }
        if (out_of_range_loc >= 0 && !ptype->IsEnum())
            Error(node, Q(TName(T_OUT_OF_RANGE)), " can only be used in a switch on an enum value");
        // The parser guarantees at most one of the two, and both take the same slot in codegen.
        auto empty_pattern_loc = default_loc >= 0 ? default_loc : out_of_range_loc;
        if (empty_pattern_loc >= 0) {
            // Stick the default at the end, simplifies codegen.
            auto d = node.cases->children[empty_pattern_loc];
            node.cases->children.erase(empty_pattern_loc);
            node.cases->children.push_back(d);
        }
        for (auto n : node.cases->children) {
            auto cas = AssertIs<Case>(n);
            if (!cas->cbody->Terminal(*this)) {
                assert(!node.exptype.Null());
                SubType(cas->cbody, node.exptype, "", "case block");
            }
        }
        if (node.exptype.Null()) node.exptype = type_void;  // Empty switch or all return statements.
        if (on_types) {
            auto &dispatch_udt = *ptype->udt;
            dispatch_udt.subudts_dispatched_where = "switch";
            for (auto udt : dispatch_udt.subudts) {
                int pick = -1;
                if (!udt->g.is_abstract) {
                    int best_dist = -1;
                    int default_case = -1;
                    for (auto [i, n] : enumerate(node.cases->children)) {
                        auto cas = AssertIs<Case>(n);
                        if (!cas->pattern->Arity()) default_case = (int)i;
                        for (auto c : cas->pattern->children) {
                            auto udtref = Is<UDTRef>(c);
                            if (!udtref) continue;  // Reported above.
                            // Superclasses form a chain, so no two types are equally close.
                            auto sdist = SuperDistance(udtref->udt, udt);
                            if (sdist >= 0 && (pick < 0 || sdist < best_dist)) {
                                pick = (int)i;
                                best_dist = sdist;
                            }
                        }
                    }
                    if (pick < 0) pick = default_case;
                    if (pick < 0) Error(node, "no case applies to ", Q(udt->name));
                    else node.type_cases.push_back({ udt, pick });
                }
            }
        } else if (default_loc < 0) {
            if (ptype->IsEnum()) {
                for (auto [i, ev] : enumerate(ptype->e->vals)) {
                    if (!enum_cases[i])
                        Error(*node.value, "enum value ", Q(ev->name), " not tested in switch");
                }
                if (out_of_range_loc < 0) {
                    // Add a runtime error for when the value is out of range. An `out_of_range` case
                    // already occupies this slot with code of its own.
                    auto pat = new List(node.cases->line);
                    VoidNode(*pat);
                    // Blocks always have minimum of 1 statement in them, so an empty one signals runtime error here.
                    auto blk = new Block(node.cases->line);
                    VoidNode(*blk);
                    auto cas = new Case(node.cases->line, pat, blk);
                    VoidNode(*cas);
                    node.cases->Add(cas);
                }
            } else {
                if (reqret && !ptype->IsError()) {
                    Error(node,
                             "non-exhaustive switch that returns a value must have a default case");
                }
            }
        }
        // A promotion made by every case only holds after the switch if some case
        // always runs; the errors above guarantee that for a class or enum value.
        // Demotions hold regardless, since any case may have run.
        if (default_loc < 0 && !on_types && !ptype->IsEnum()) merged.promoted.clear();
        ApplyFlow(merged);
        node.lt = LT_KEEP;
        return &node;
    }

    // What a value of type `valtype` is known to be in a case with these types: the type itself
    // if there is one, otherwise the nearest supertype they have in common. Null if that adds
    // nothing to `valtype`.
    TypeRef TypeInCase(const List &types, TypeRef valtype) {
        const UDT *common = AssertIs<UDTRef>(types.children[0])->udt;
        if (types.Arity() == 1) return &common->thistype;
        for (auto c : types.children) {
            common = CommonSuperType(common, AssertIs<UDTRef>(c)->udt);
            if (!common) return nullptr;
        }
        // In a specialization for a type this case can't match, the body still has to typecheck,
        // so `valtype` being unrelated to `common` is no reason to not promote.
        if (!IsDynamicType(valtype) || SuperDistance(common, valtype->udt) >= 0) return nullptr;
        return &common->thistype;
    }

    Node *Check(Case &node, size_t reqret, TypeRef /*parent_bound*/) {
        // FIXME: Since string constants are the real use case, LT_KEEP would be more
        // natural here, as this will introduce a lot of keeprefs. Alternatively make sure
        // string consts don't introduce keeprefs.
        auto sw = switch_case_context;
        switch_case_context = nullptr;
        auto flowstart = flowstack.size();
        vector<TypeRef> outer;
        BackupFlow(flowstart, outer);
        st.BlockScopeStart();
        if (node.pattern->Arity()) {
            if (auto udtref = Is<UDTRef>(node.pattern->children[0])) {
                auto type = TypeInCase(*node.pattern, sw->value->exptype);
                if (!type.Null()) CheckFlowTypeIdOrDot(*sw->value, type);
                for (auto c : node.pattern->children) c->TypeCheck(ASTChecker(), 0, {});
                if (node.withtype) {
                    // The parser resolved the fields the body names, and only allows :: on a
                    // switch value that is a variable or field path. Methods of the value the body
                    // calls unqualified get it as receiver, like in a function with a :: argument.
                    LValContext lv(*sw->value);
                    if (lv.IsValid()) {
                        st.AddWithStructTT(&udtref->udt->thistype, lv.sid->id,
                                              scopes.back().sf, lv.derefs);
                    }
                }
            } else {
                TypeCheckList(node.pattern, LT_BORROW);
            }
        } else if (node.out_of_range) {
            // This block only runs for a value that is not one of the enum's values, so reading it
            // here gives a plain int. Like the type narrowing a `case` on a class does, this only
            // applies if the value is something flow typing can name, i.e. a variable or a field.
            CheckFlowTypeIdOrDot(*sw->value, type_int);
        }
        TT(node.cbody, reqret, LT_KEEP);
        st.BlockScopeCleanup();
        // Cases are alternatives like the branches of an if, so the same applies:
        // Switch::TypeCheck combines these for the code after it.
        case_flow = FlowBranch();
        CollectFlowPromotions(flowstart, case_flow.promoted);
        CollectFlowDemotions(outer, case_flow.demoted);
        CleanUpFlow(flowstart);
        node.exptype = node.cbody->exptype;
        node.lt = LT_KEEP;
        return &node;
    }

    Node *Check(Range &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        TT(node.start, 1, LT_KEEP);
        TT(node.end, 1, LT_KEEP);
        node.exptype = node.start->exptype;
        if (node.exptype->t != node.end->exptype->t || !node.exptype->Numeric())
            Error(node, "range can only be two equal numeric types");
        node.lt = LT_ANY;
        return &node;
    }

    Node *Check(Assert &node, size_t reqret, TypeRef /*parent_bound*/) {
        // If the assert value is passed on, we want any lifetime, so we can minimize inc/dec.
        // If it is not used we just want to borrow it, so it is not up to us to dec it.
        // A length is a constant only for a fixed-size array, which code that works on anything
        // that has one can't know.
        auto length = node.child->Any([](Node *n) {
            auto call = Is<GenericCall>(n);
            return call && call->name == "length";
        });
        TT(node.child, 1, reqret ? LT_ANY : LT_BORROW);
        node.exptype = node.child->exptype;
        node.lt = node.child->lt;
        NoStruct(*node.child, "assert");
        // Special case, add to flow:
        CheckFlowTypeChanges(true, node.child);
        if (IsRef(node.exptype->t)) {
            Warn(node, "assert will always succeed with non-nil reference type ",
                    Q(TypeName(node.exptype)));
        }
        VTValue val;
        auto t = node.child->ConstVal(this, val);
        if (t != V_VOID && val.i && !length) {
            string sd;
            val.ToString(sd, t);
            Warn(node, "assert will always succeed with constant value: ", sd);
        }
        // Also make result non-nil, if it was.
        if (node.exptype->t == V_NIL) node.exptype = node.exptype->Element();

        return &node;
    }

    Node *Check(IsType &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        TT(node.child, 1, LT_BORROW);
        DecBorrowers(node.child->lt, node);
        node.resolvedtype = st.ResolveTypeVars(node.giventype, node.line);
        node.exptype = &st.default_bool_type->thistype;
        node.lt = LT_ANY;
        // Check for constness early, to be able to lift out side effects, which
        // makes downstream if-then optimisations easier.
        VTValue cval;
        bool unknown;
        auto t = node.ConstVal(this, cval, unknown);
        if (unknown) {
            // Whatever the test decided now, later code could bind that type to something
            // that contradicts it.
            auto ctype = node.child->exptype;
            if (ctype->HasValueType(V_VAR)) {
                Error(node, Q("is"), " cannot test a value whose type is not known yet: ",
                      Q(TypeName(ctype)));
            } else {
                Error(node, Q("is"), " cannot test against a type that is not known yet: ",
                      Q(TypeName(node.resolvedtype)));
            }
        } else if (t == V_INT) {
            // Made the way the parser makes `true` and `false`, which gives it the test's `bool`
            // type.
            auto ic = new IntConstant(node.line, cval.i);
            ic->from = st.default_bool_type->Lookup(cval.i);
            auto intc = ic->TypeCheck(ASTChecker(), 1, {});
            if (node.child->MustEvaluate()) {
                // must retain side effects and runtime traps.
                auto seq = new Seq(node.child->line, node.child, intc);
                seq->exptype = node.exptype;
                seq->lt = LT_ANY;
                node.child = nullptr;
                delete &node;
                return seq;
            } else {
                delete &node;
                return intc;
            }
        } else {
            // ConstVal is always const for a struct that is not in an abstract struct family,
            // since only those carry a dynamic type, unless the test is a nil check of a
            // reference (see the nil_check there), or nothing is known about the value since an
            // error was reported for it.
            assert(!IsStruct(node.resolvedtype->t) || node.resolvedtype->udt->family_root ||
                   (node.accepts_nil && node.child->exptype->t == V_NIL) || node.child->exptype->IsError());
        }
        return &node;
    }
};

bool Block::Terminal(TypeCheckBase &tc) const {
    return children.empty() || children.back()->Terminal(tc);
}

bool IfElse::Terminal(TypeCheckBase &tc) const {
    return truepart->Terminal(tc) && falsepart->Terminal(tc);
}

bool While::Terminal(TypeCheckBase &tc) const {
    // Only a break targeting this loop can leave it when the condition is always true.
    VTValue val;
    return !has_break && condition->ConstVal(&tc, val) != V_VOID && val.i;
}

bool Break::Terminal(TypeCheckBase &) const {
    return true;
}

bool Continue::Terminal(TypeCheckBase &) const {
    return true;
}

bool Switch::Terminal(TypeCheckBase &tc) const {
    auto have_default = false;
    for (auto c : cases->children) {
        auto cas = AssertIs<Case>(c);
        if (cas->pattern->children.empty()) have_default = true;
        if (!cas->cbody->Terminal(tc)) return false;
    }
    if (!value->exptype.Null() &&  // Should already been typechecked but just in case.
        (IsDynamicType(value->exptype) || value->exptype->IsEnum()))  // Guaranteed exhaustive or runtime error.
        return true;
    // Other types, cannot guarantee it is terminal without a default.
    return have_default;
}

bool Assert::Terminal(TypeCheckBase &) const {
    // A function may end in "assert false" and have only its previous return statements
    // taken into account.
    auto i = Is<IntConstant>(child);
    return i && !i->integer;
}

}  // namespace lobster
