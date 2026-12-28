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

// Builtin calls and their argument and return types.
// This topic depends only on TypeCheckLocations and TypeCheckBase.

namespace lobster {

struct TypeCheckBuiltin : virtual TypeCheckLocations {
    TypeCheckBuiltin() {}

    // The message for a call that doesn't fit a builtin: the argument types it got, and the
    // overloads there are.
    string NatCallMsg(string_view errstr, const NativeFun *nf, const NativeCall &callnode) {
        auto err = errstr + nf->name;
        err += "\n  got:";
        for (auto c : callnode.children) {
            err += " " + TypeName(c->exptype);
        }
        for (auto cnf = nf->first; cnf; cnf = cnf->overloads) {
            err += "\n  overload: " + Signature(*cnf);
        }
        return err;
    }

    // The numeric structs the overloads of a builtin accept for argument `i`: which element
    // types, and which widths (in slots).
    struct NumStructArg {
        bool ints = false;
        bool floats = false;
        bool any_width = false;
        int min_slots = 0;  // 0 when there are no numeric struct overloads at all.
        int max_slots = 0;

        string Describe() const {
            auto desc = string("numeric struct (all ");
            desc += ints && floats ? "int or all float" : ints ? "int" : "float";
            desc += ") of ";
            if (any_width) desc += "any number of";
            else if (min_slots == max_slots) desc += cat(min_slots);
            else desc += cat(min_slots, " to ", max_slots);
            return desc + " slots";
        }
    };

    NumStructArg NumStructArgOf(const NativeFun *nf, size_t i) {
        NumStructArg nsa;
        for (auto cnf = nf->first; cnf; cnf = cnf->overloads) {
            if (i >= cnf->args.size()) continue;
            auto vt = cnf->args[i].vttype;
            if (vt->t != V_STRUCT_NUM) continue;
            (vt->ns->t == V_INT ? nsa.ints : nsa.floats) = true;
            if (vt->ns->flen < 0) {
                nsa.any_width = true;
            } else {
                if (!nsa.min_slots || vt->ns->flen < nsa.min_slots) nsa.min_slots = vt->ns->flen;
                if (vt->ns->flen > nsa.max_slots) nsa.max_slots = vt->ns->flen;
            }
        }
        if (nsa.any_width && !nsa.min_slots) nsa.min_slots = 1;
        return nsa;
    }

    // A struct argument that fits no overload is reported in terms of the numeric structs the
    // builtin does take, since a list of overloads for the individual widths does not make the
    // restriction obvious, and the other overloads in it can never apply to a struct.
    void NumStructArgError(const NativeCall &node, size_t i) {
        auto nf = node.nf->first;
        auto &c = *node.children[i];
        auto udt = c.exptype->udt;
        auto nsa = NumStructArgOf(nf, i);
        if (!nsa.min_slots) {
            Error(c, "struct value cannot be used in ", Q(nf->name));
            return;
        }
        string why;
        if (!udt->sametype->Numeric()) {
            why = cat(Q(udt->name), " does not have all int or all float fields");
        } else if (!(udt->sametype->t == V_INT ? nsa.ints : nsa.floats)) {
            why = cat(Q(udt->name), " has ", TypeName(udt->sametype), " fields");
        } else {
            why = cat(Q(udt->name), " has ", udt->numslots, " slots");
            // A field that is a struct itself takes as many slots as it has, so a slot count
            // that doesn't match the fields as written needs spelling out.
            if (udt->numslots != ssize(udt->sfields))
                why += cat(", not ", ssize(udt->sfields),
                           ": a struct field counts for as many slots as it has");
        }
        RequiresError(nsa.Describe(), c.exptype, c, i < nf->args.size() ? nf->args[i].name : "",
                      nf->name, nullptr, why);
    }

    // Whether argument `i` is one the builtin gets to store in a vector that is another argument,
    // whose element type then decides what it can be.
    static bool IsElementArg(const NativeFun *nf, size_t i) {
        auto &arg = nf->args[i];
        auto subarg = arg.flags & NF_SUBARG1 ? 0 : arg.flags & NF_SUBARG2 ? 1
                    : arg.flags & NF_SUBARG3 ? 2 : -1;
        return subarg >= 0 && arg.vttype->t != V_VECTOR &&
               nf->args[subarg].vttype->t == V_VECTOR;
    }

    // The length of a fixed-size array is part of its type, so all that is left of asking for
    // it is whatever else evaluating the array does.
    Node *ArrayLength(NativeCall &node) {
        auto array = node.children[0];
        node.children.clear();
        DecBorrowers(array->lt, node);
        Node *r = new IntConstant(node.line, ArrayLen(array->exptype));
        r->exptype = type_int;
        r->lt = LT_ANY;
        if (array->MustEvaluate()) {
            r = new Seq(node.line, array, r);
            r->exptype = type_int;
            r->lt = LT_ANY;
        } else {
            delete array;
        }
        delete &node;
        return r;
    }

    Node *Check(NativeCall &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        // The arguments were typechecked by the GenericCall this came from.
        assert(node.children.empty() || node.children[0]->exptype->t != V_UNDEFINED);
        if (node.nf->def.codegen == BCG_LENGTH && node.Arity() == 1 &&
            ArrayLen(node.children[0]->exptype)) return ArrayLength(node);
        if (node.nf->first->overloads) {
            // Multiple overloads available, figure out which we want to call.
            auto cnf = node.nf->first;
            for (; cnf; cnf = cnf->overloads) {
                if (cnf->args.size() < node.Arity()) continue;
                for (auto [i, arg] : enumerate(cnf->args))
                    if (!BuiltinArgFits(node, cnf, arg, i)) goto nomatch;
                node.nf = cnf;
                break;
                nomatch:;
            }
            if (!cnf) {
                // A struct argument no overload can take at all gets told what kinds of struct
                // the builtin does take, rather than a list of overloads it can never fit.
                for (auto [i, c] : enumerate(node.children)) {
                    if (!IsStruct(c->exptype->t)) continue;
                    bool fits = false;
                    for (auto onf = node.nf->first; onf && !fits; onf = onf->overloads)
                        fits = i < onf->args.size() && BuiltinArgFits(node, onf, onf->args[i], i);
                    if (fits) continue;
                    NumStructArgError(node, i);
                    return GiveUp(node);
                }
                auto err = NatCallMsg("arguments match no overloads of ", node.nf, node);
                for (auto c : node.children) err += DemotionNote(*c);
                Error(node, err);
                return GiveUp(node);
            }
        }
        if (auto msg = node.nf->Deprecated(); msg && !InDeprecatedFunction())
            Warn(node, DeprecatedWarning(node.nf->name, msg));
        for (auto [i, arg] : enumerate(node.nf->args)) {
            if (i >= node.Arity()) {
                if (arg.optional) {
                    auto type = ActualBuiltinType(arg.vttype, arg.flags,
                                                     type_undefined,
                                                     node.nf, true, i + 1, node);
                    switch (type->t) {
                        case V_INT: {
                            auto ic = new IntConstant(node.line, arg.default_val);
                            node.Add(ic);
                            if ((arg.flags & NF_BOOL) && st.default_bool_type) {
                                auto ev = st.default_bool_type->Lookup(arg.default_val);
                                if (ev) ic->from = ev;
                            }
                            break;
                        }
                        case V_FLOAT:
                            node.Add(new FloatConstant(node.line, arg.default_val));
                            break;
                        case V_STRUCT_S: {
                            auto cons = new ObjectConstructor(node.line, { type });
                            for (auto &f : type->udt->sfields) {
                                if (f.type->t == V_FLOAT) {
                                    cons->Add(new FloatConstant(node.line, 0.0));
                                } else {
                                    // FIXME: This may be unresolved/ununified, for now assume int,
                                    // since that will convert to float if needed.
                                    cons->Add(new IntConstant(node.line, 0));
                                }
                            }
                            node.Add(cons);
                            break;
                        }
                        default:
                            node.Add(new Nil(node.line, { st.Wrap(type, V_NIL, &node.line) }));
                            break;
                    }
                    TT(node.children.back(), 1, LT_ANY);
                } else {
                    ErrorAlways(node,
                                   NatCallMsg("wrong number of arguments for ", node.nf, node));
                    return GiveUp(node);
                }
            }
        }
        if (node.children.size() != node.nf->args.size()) {
            ErrorAlways(node, NatCallMsg("too many arguments for ", node.nf, node));
            return GiveUp(node);
        }
        if (auto cg = node.nf->def.codegen; cg == BCG_SRC_FILE || cg == BCG_SRC_LINE) {
            auto &at = EvaluatedAt(node);
            Node *c;
            if (cg == BCG_SRC_LINE) {
                c = new IntConstant(node.line, at.line);
            } else {
                // Imports use / on every platform, the main file may have been given with a \ too.
                auto &path = parser.lex.filenames[at.fileidx].first;
                c = new StringConstant(node.line, path.substr(path.find_last_of("/\\") + 1));
            }
            delete &node;
            return c->TypeCheck(ASTChecker(), 1, {});
        }
        if (node.nf->def.codegen == BCG_COMPILE_ERROR) {
            auto msg = Is<StringConstant>(node.children[0]);
            ErrorAlways(node, msg ? string_view(msg->str)
                                  : "the message of `compile_error` must be a string constant");
            return GiveUp(node);
        }
        vector<TypeRef> argtypes(node.children.size());
        for (auto [i, c] : enumerate(node.children)) {
            auto &arg = node.nf->args[i];
            auto argtype = ActualBuiltinType(arg.vttype, arg.flags, node.children[i]->exptype, node.nf, false, i + 1, node);
            // Filter out functions that are not struct aware.
            bool typed = false;
            if (arg.flags & NF_CONVERTANYTOSTRING && c->exptype->t != V_STRING) {
                AdjustLifetime(c, LT_BORROW);  // MakeString wants to borrow.
                MakeString(c, arg.lt);
                argtype = type_string;
                typed = true;
            }
            auto variance = [](const Narg &a) { return a.reads_only ? CF_COVARIANT : CF_NONE; };
            // An argument the builtin only reads may be const whatever its type.
            auto bound_of = [&](TypeRef type) {
                return arg.reads_only && c->exptype->ReadOnly() ? st.AddConst(type) : type;
            };
            if (c->exptype->ReadOnly() && !arg.reads_only && !IsElementArg(node.nf, i)) {
                Error(*c, Q(node.nf->name), " may modify its ", ArgName(i), " argument, but got ",
                          Q(TypeName(c->exptype)));
                typed = true;
            }
            int flag = NF_SUBARG1;
            for (int sa = 0; sa < 3; sa++) {
                if (arg.flags & flag) {
                    if (arg.flags & NF_UNION) {
                        argtypes[sa] = Union(argtypes[sa], c->exptype, "left", "right",
                                                CF_NONE, &node);
                        // append copies the outer vector but shares its elements. The
                        // widened type must also accept the first argument's elements.
                        SubType(node.children[sa], argtypes[sa], ArgName(sa), node.nf->name,
                                variance(node.nf->args[sa]));
                    }
                    auto target = argtypes[sa];
                    if (node.nf->args[sa].vttype->t == V_VECTOR && target->t == V_VECTOR &&
                        argtype->t != V_VECTOR) target = target->Element();
                    if (arg.reads_only && !node.nf->args[sa].reads_only &&
                        argtype->t == V_VECTOR && c->exptype->t == V_VECTOR &&
                        target->t == V_VECTOR) {
                        // append_into copies the elements to the writable destination. Each
                        // element must fit that destination with its own const qualifiers.
                        SubTypeT(c->exptype->Element(), target->Element(), *c, ArgName(i), node.nf->name);
                    } else {
                        SubType(c, bound_of(target), ArgName(i), node.nf->name, variance(arg));
                    }
                    // Stop these generic params being turned into any by SubType below.
                    typed = true;
                }
                flag *= 2;
            }
            if (arg.flags & NF_ANYVAR) {
                if (argtype->t == V_VECTOR)
                    argtype = st.Wrap(st.NewTypeVar(), V_VECTOR, &node.line);
                else if (argtype->t == V_ANY)
                    argtype = st.NewTypeVar();
                else assert(0);
            }
            if (argtype->t == V_ANY) {
                if (!arg.flags) {
                    // Special purpose type checking to allow any reference type for functions like
                    // copy/equal/hash etc. Note that this is the only place in the language where
                    // we allow this!
                    if (!BuiltinRefFits(arg, c->exptype))
                        RequiresError(arg.non_nil ? "non-nil reference type" : "reference type",
                                      c->exptype, *c, arg.name, node.nf->name);
                    typed = true;
                } else if (IsStruct(c->exptype->t) &&
                           !(arg.flags & NF_ANYWIDTH) &&
                           c->exptype->udt->numslots > 1) {
                    // Avoid unsuspecting generic functions taking values as args.
                    // TODO: ideally this does not trigger for any functions.
                    Error(node, "function does not support this struct type");
                }
            }
            if (arg.vttype->t != V_STRUCT_NUM && !(arg.flags & NF_ANYWIDTH))
                NoStruct(*c, node.nf->name);
            if (!typed) {
                SubType(c, bound_of(argtype), ArgName(i), node.nf->name, variance(arg));
            }
            argtypes[i] = c->exptype;
            StorageType(c->exptype, node);
            AdjustLifetime(c, arg.lt);
            DecBorrowers(c->lt, node);
            if (arg.flags & NF_MUTATES) CheckElementWrite(c, &node);
        }

        VoidNode(node);  // no retvals
        if (node.nf->retvals.size() > 1) node.exptype = st.NewTuple(node.nf->retvals.size());
        for (auto [i, ret] : enumerate(node.nf->retvals)) {
            int sa = 0;
            auto type = ret.vttype;
            auto rlt = ret.lt;
            switch (ret.flags) {
                case NF_SUBARG3: sa++; [[fallthrough]];
                case NF_SUBARG2: sa++; [[fallthrough]];
                case NF_SUBARG1: {
                    type = argtypes[sa];
                    auto nftype = node.nf->args[sa].vttype;

                    if (nftype->t == V_TYPEID) {
                        assert(!sa);  // assumes always first.
                        auto tin = node.children[0];  // Usually a TypeOf, but could be IdentRef or any exp?
                        // Anything but a typeid got an error from the SubType above.
                        type = tin->exptype->t == V_TYPEID ? tin->exptype->sub : type_error;
                        if (type->t == V_ANY) {
                            Error(*tin, Q(node.nf->name), " returns a value of the type its typeid"
                                        " is of, which a ", Q("typeid"), " does not say (use ",
                                        Q("typeof"), " of that type)");
                            type = type_error;
                        }
                    }

                    if (ret.optional) {
                        if (!st.IsNillable(type)) {
                            Error(node, "argument ", sa + 1, " to ", Q(node.nf->name),
                                            " has to be a reference type");
                            type = type_error;
                        }
                        type = st.Wrap(type, V_NIL, &node.line);
                    } else if (nftype->t == V_VECTOR && ret.vttype->t != V_VECTOR) {
                        if (type->t == V_VECTOR) type = type->sub;
                    } else if (nftype->t == V_FUNCTION) {
                        auto csf = type->sf;
                        assert(csf);
                        // In theory it is possible this hasn't been generated yet..
                        type = csf->returntype;
                    }
                    if (rlt == LT_BORROW) {
                        auto alt = node.nf->args[sa].lt;
                        assert(alt >= LT_BORROW);
                        rlt = alt;
                    } else if (node.nf->args[sa].reads_only &&
                               (nftype->t != V_VECTOR || ret.vttype->t == V_VECTOR)) {
                        // Not the argument itself but something new made from it (a copy, a
                        // slice), which nobody else has yet.
                        type = st.StripConst(type);
                    }
                    break;
                }
                case NF_ANYVAR:
                    type = ret.vttype->t == V_VECTOR ? st.Wrap(st.NewTypeVar(), V_VECTOR, &node.line)
                                                     : st.NewTypeVar();
                    assert(rlt == LT_KEEP);
                    break;
                default:
                    break;
            }
            // This allows the 0th retval to inherit the type of the 0th arg, and is
            // a bit special purpose..
            type = ActualBuiltinType(type, ret.flags,
                                        !i && node.Arity() ? st.StripConst(node.children[0]->exptype)
                                                           : TypeRef(nullptr), node.nf, false,
                                        0, node);
            if (!IsRefNilVar(type->t)) rlt = LT_ANY;
            if (node.nf->retvals.size() > 1) {
                node.exptype->Set(i, type.get(), rlt);
                node.lt = LT_MULTIPLE;
            } else {
                node.exptype = type;
                node.lt = rlt;
            }
        }

        node.nattype = node.exptype;
        node.natlt = node.lt;
        return &node;
    }

    // The arguments are the parameters of the function this is the body of, so they have the
    // types the declaration gives already.
    Node *Check(ExternCall &node, size_t /*reqret*/, TypeRef /*parent_bound*/) {
        TypeCheckList(&node, LT_BORROW);
        for (auto c : node.children) DecBorrowers(c->lt, node);
        node.exptype = node.ef->ret.type;
        node.lt = IsRefNilVar(node.exptype->t) ? LT_KEEP : LT_ANY;
        return &node;
    }
};

TypeRef NativeCall::SimpleType(SymbolTable &) {
    // Only builtins with a single fixed scalar/string return type, and no
    // overloads whose selection could change that.
    if (nf->first->overloads) return nullptr;
    if (nf->retvals.size() != 1) return nullptr;
    auto &ret = nf->retvals[0];
    if (ret.flags != NF_NONE || ret.optional) return nullptr;
    switch (ret.vttype->t) {
        case V_INT:
        case V_FLOAT:
        case V_STRING:
            return ret.vttype;
        default:
            return nullptr;
    }
}

}  // namespace lobster
