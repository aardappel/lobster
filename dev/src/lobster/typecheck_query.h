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

// Definition queries.
// This topic depends only on TypeCheckBase.

namespace lobster {

// The last line in file `fileidx` of a function's body, with the functions declared in it, whose
// bodies aren't children of the FunRef. `last` is the line to start from.
inline int LastLine(Node *body, int fileidx, int last) {
    body->Iterate([&](Node *n) {
        if (n->line.fileidx == fileidx) last = std::max(last, n->line.line);
        if (auto fr = Is<FunRef>(n)) last = LastLine(fr->sf->overload->gbody, fileidx, last);
    });
    return last;
}

// The first and last line of an overload, from its declaration to the end of its body.
inline pair<int, int> Lines(const Overload &ov) {
    auto &at = ov.declared_at;
    return { at.line, LastLine(ov.gbody, at.fileidx, at.line) };
}

struct TypeCheckQuery : virtual TypeCheckBase {
    TypeCheckQuery() {}

    // The first definition found answers the query.
    void LocationQuery(Line &line, string_view type) {
        if (!query_result.empty()) return;
        query_result = cat("query_location: ", parser.lex.filenames[line.fileidx].second, " ",
                           line.line, " ", type);
    }

    // Whether a declared name is the queried identifier, either as is or in a namespace (a
    // variable declared at file scope in a namespace, which its own file refers to
    // unqualified).
    static bool QueryNameMatches(string_view name, string_view iden) {
        if (name == iden) return true;
        return name.size() > iden.size() && name[name.size() - iden.size() - 1] == '.' &&
               name.substr(name.size() - iden.size()) == iden;
    }
    void FindVar(vector<Arg> &vars) {
        for (auto &var : vars) {
            if (QueryNameMatches(var.sid->id->name, query->iden)) {
                // A function nothing calls has no types.
                auto &type = var.sid->type;
                LocationQuery(var.sid->id->line,
                              type.Null() || type->t == V_UNDEFINED ? "" : TypeName(type));
            }
        }
    }
    UnTypeRef ReceiverType(string_view name, SubFunction *sf) {
        for (auto vars : { &sf->args, &sf->locals, &sf->freevars }) {
            for (auto &var : *vars) {
                if (!QueryNameMatches(var.sid->id->name, name)) continue;
                if (!var.sid->type.Null()) return var.sid->type;
                if (!var.sid->id->giventype.Null()) return var.sid->id->giventype;
            }
        }
        return {};
    }

    // The innermost function whose lines span the queried one, or null at file scope. A function
    // value can span the same lines as the function it is in, and wins that tie.
    Overload *QueryOverload() {
        auto &q = query->qloc;
        Overload *best = nullptr;
        auto span = INT_MAX;
        for (auto f : st.functiontable) {
            if (f == st.toplevel->parent) continue;
            for (auto ov : f->overloads) {
                if (!ov->gbody || ov->declared_at.fileidx != q.fileidx) continue;
                auto [first, last] = Lines(*ov);
                if (first <= q.line && q.line <= last &&
                    (last - first < span || (last - first == span && f->anonymous))) {
                    span = last - first;
                    best = ov;
                }
            }
        }
        return best;
    }

    bool ProcessDefinition(string_view name, SubFunction *sf) {
        auto last_dot = name.rfind('.');
        if (sf->sbody && last_dot != name.npos) {
            auto receiver_name = name.substr(0, last_dot);
            auto method = name.substr(last_dot + 1);
            sf->sbody->Iterate([&](Node *n) {
                if (!query_result.empty() || !(n->line == query->qloc) || !n->Arity()) return;
                auto call = Is<Call>(n);
                auto native = Is<NativeCall>(n);
                if ((!call || call->failed) && !native) return;
                auto target = native ? native->nf->name : call->sf->parent->name;
                if (!QueryNameMatches(target, method)) return;
                LValContext path(*SkipCoercions(n->Children()[0]));
                if (!receiver_name.empty() &&
                    (!path.IsValid() || !QueryNameMatches(path.Name(), receiver_name))) return;
                if (native) query_result = "query_signature: " + Signature(*native->nf);
                else LocationQuery(call->sf->overload->declared_at, Signature(*call->sf));
            });
            if (!query_result.empty()) return true;
        }
        GUDT *parent = nullptr;
        UnTypeRef receiver;
        for (;;) {
            auto dot = name.find('.');
            auto first = name.substr(0, dot);
            auto fld = st.FieldUse(first);
            auto fi = parent && fld ? parent->Has(fld) : -1;
            if (fi >= 0) {
                // An inferred or generic field can have a more specific type on this receiver.
                auto &field = parent->fields[fi];
                auto type = field.giventype;
                if (IsUDT(receiver->t) && size_t(fi) < receiver->udt->sfields.size()) {
                    auto resolved = receiver->udt->sfields[fi].type;
                    if (!resolved.Null()) type = resolved;
                }
                if (dot == name.npos) {
                    LocationQuery(field.defined_in, TypeName(type));
                    return true;
                }
                receiver = type->ElementIfNil();
                parent = GetGUDTAny(receiver);
            } else {
                // A qualified name can itself be a type, function or builtin.
                if (auto g = st.LookupStructQuery(name)) {
                    LocationQuery(g->line, Signature(*g));
                    return true;
                }
                auto f = st.FindFunctionAnywhere(name);
                // See LookupByReceiver.
                for (auto g = parent; g && !f; g = GetGUDTAny(g->gsuperclass))
                    f = st.FunctionInNS(name, SymbolTable::NameSpaceOf(g->name));
                if (f) {
                    auto ov = f->overloads[0];
                    if (parent) for (auto candidate : f->overloads) {
                        if (!candidate->givenargs.empty() &&
                            GetGUDTAny(candidate->givenargs[0]) == parent) {
                            ov = candidate;
                            break;
                        }
                    }
                    if (ov->gbody) {
                        auto tsf = ov->Typechecked();
                        LocationQuery(ov->declared_at, tsf ? Signature(*tsf) : DeclSignature(*ov));
                        return true;
                    }
                }
                if (auto nf = parser.natreg.FindNative(name)) {
                    query_result = "query_signature: " + Signature(*nf);
                    return true;
                }
                if (dot == name.npos) {
                    if (fld) for (auto g : st.gudttable) {
                        auto i = g->Has(fld);
                        if (i < 0) continue;
                        auto &field = g->fields[i];
                        LocationQuery(field.defined_in, TypeName(field.giventype));
                        return true;
                    }
                    return false;
                }
                receiver = ReceiverType(first, sf)->ElementIfNil();
                parent = GetGUDTAny(receiver);
                if (!parent) parent = st.LookupStructQuery(first);
            }
            name.remove_prefix(dot + 1);
        }
    }

    // Whether the query has its answer (in query_result) after this.
    bool ProcessQuery() override {
        if (!query_result.empty()) return true;
        if (query->kind == "definition") {
            // In the function the queried line is in, whose variables have types if a call of
            // it was typechecked.
            auto ov = QueryOverload();
            auto sf = ov ? ov->Typechecked() : st.toplevel;
            if (!sf) sf = ov->sf;
            FindVar(sf->args);
            FindVar(sf->locals);
            FindVar(sf->freevars);
            // An untypechecked function has no freevars: look in its lexical parents.
            for (auto lp = sf->lexical_parent; lp && lp->sf; lp = lp->sf->lexical_parent) {
                FindVar(lp->sf->args);
                FindVar(lp->sf->locals);
            }
            return !query_result.empty() || ProcessDefinition(query->iden, sf);
        } else {
            query_result = "query_unknown_kind: " + query->kind;
            return true;
        }
    }
};

}  // namespace lobster
