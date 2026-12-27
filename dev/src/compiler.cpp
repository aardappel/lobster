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

// lobster.cpp : Defines the entry point for the console application.
//
#include "lobster/stdafx.h"

#include "lobster/natreg.h"
#include "lobster/compiler.h"

#include "lobster/lex.h"
#include "lobster/idents.h"
#include "lobster/node.h"

#include "lobster/parser.h"
#include "lobster/declcheck.h"
#include "lobster/typecheck.h"
#include "lobster/constval.h"
#include "lobster/optimizer.h"
#include "lobster/tonative.h"
#include "lobster/codegen.h"
#include "lobster/index.h"

namespace lobster {

thread_local SlabAlloc *g_current_slaballoc = nullptr;

const Type g_type_int(V_INT);
const Type g_type_float(V_FLOAT);
const Type g_type_string(V_STRING);
const Type g_type_any(V_ANY);
const Type g_type_vector_any(V_VECTOR, &g_type_any);
const Type g_type_vector_int(V_VECTOR, &g_type_int);
const Type g_type_vector_float(V_VECTOR, &g_type_float);
const Type g_type_function_null_void(V_FUNCTION);  // no args, void return.
const Type g_type_resource(V_RESOURCE);
const Type g_type_vector_resource(V_VECTOR, &g_type_resource);
const Type g_type_typeid(V_TYPEID, &g_type_any);
const Type g_type_void(V_VOID);
const Type g_type_undefined(V_UNDEFINED);
const Type g_type_error(V_ERROR);

TypeRef type_int = &g_type_int;
TypeRef type_float = &g_type_float;
TypeRef type_string = &g_type_string;
TypeRef type_any = &g_type_any;
TypeRef type_vector_int = &g_type_vector_int;
TypeRef type_vector_float = &g_type_vector_float;
TypeRef type_function_null_void = &g_type_function_null_void;
TypeRef type_resource = &g_type_resource;
TypeRef type_vector_resource = &g_type_vector_resource;
TypeRef type_typeid = &g_type_typeid;
TypeRef type_void = &g_type_void;
TypeRef type_undefined = &g_type_undefined;
TypeRef type_error = &g_type_error;

const Type g_type_vector_string(V_VECTOR, &g_type_string);
const Type g_type_vector_vector_int(V_VECTOR, &g_type_vector_int);
const Type g_type_vector_vector_float(V_VECTOR, &g_type_vector_float);
const Type g_type_vector_vector_vector_float(V_VECTOR, &g_type_vector_vector_float);

NumStruct g_ns_int_unknown{ V_INT, -1 };
NumStruct g_ns_float_unknown{ V_FLOAT, -1 };

NumStruct g_ns_int[] = { { V_INT, 1 }, { V_INT, 2 }, { V_INT, 3 }, { V_INT, 4 } };
NumStruct g_ns_float[] = { { V_FLOAT, 1 }, { V_FLOAT, 2 }, { V_FLOAT, 3 }, { V_FLOAT, 4 } };

const Type g_type_ns_int_unknown(&g_ns_int_unknown);
const Type g_type_ns_float_unknown(&g_ns_float_unknown);

const Type g_type_ns_int[] = { &g_ns_int[0], &g_ns_int[1], &g_ns_int[2], &g_ns_int[3] };
const Type g_type_ns_float[] = { &g_ns_float[0], &g_ns_float[1], &g_ns_float[2], &g_ns_float[3] };

const Type g_type_vector_ns_int[] = {
    { V_VECTOR, &g_type_ns_int_unknown },
    { V_VECTOR, &g_type_ns_int_unknown },
    { V_VECTOR, &g_type_ns_int[0] },
    { V_VECTOR, &g_type_ns_int[1] },
    { V_VECTOR, &g_type_ns_int[2] },
    { V_VECTOR, &g_type_ns_int[3] }
};
const Type g_type_vector_ns_float[] = {
    { V_VECTOR, &g_type_ns_float_unknown },
    { V_VECTOR, &g_type_ns_float_unknown },
    { V_VECTOR, &g_type_ns_float[0] },
    { V_VECTOR, &g_type_ns_float[1] },
    { V_VECTOR, &g_type_ns_float[2] },
    { V_VECTOR, &g_type_ns_float[3] }
};
const Type g_type_vector_vector_ns_int[] = {
    { V_VECTOR, &g_type_vector_ns_int[0] },
    { V_VECTOR, &g_type_vector_ns_int[1] },
    { V_VECTOR, &g_type_vector_ns_int[2] },
    { V_VECTOR, &g_type_vector_ns_int[3] },
    { V_VECTOR, &g_type_vector_ns_int[4] },
    { V_VECTOR, &g_type_vector_ns_int[5] }
};
const Type g_type_vector_vector_ns_float[] = {
    { V_VECTOR, &g_type_vector_ns_float[0] },
    { V_VECTOR, &g_type_vector_ns_float[1] },
    { V_VECTOR, &g_type_vector_ns_float[2] },
    { V_VECTOR, &g_type_vector_ns_float[3] },
    { V_VECTOR, &g_type_vector_ns_float[4] },
    { V_VECTOR, &g_type_vector_ns_float[5] }
};

ResourceType *g_resource_type_list = nullptr;

TypeRef WrapKnown(UnTypeRef elem, ValueType with) {
    for (auto e = elem.get(); e->Wrapped(); e = (const UnType *)e->sub) {
        if (e->is_const) return nullptr;
    }
    if (with == V_VECTOR) {
        switch (elem->t) {
            case V_ANY:      return &g_type_vector_any;
            case V_INT:      return elem->e ? nullptr : type_vector_int;
            case V_FLOAT:    return type_vector_float;
            case V_STRING:   return &g_type_vector_string;
            case V_RESOURCE: return elem->rt ? &elem->rt->thistypevec : nullptr;
            case V_VECTOR:   switch (elem->sub->t) {
                case V_INT:    return elem->sub->e ? nullptr : &g_type_vector_vector_int;
                case V_FLOAT:  return &g_type_vector_vector_float;
                case V_VECTOR: switch (elem->sub->sub->t) {
                    case V_FLOAT: return &g_type_vector_vector_vector_float;
                    default:      return nullptr;
                }
                case V_STRUCT_NUM: {
                    auto ns = elem->sub->ns;
                    assert((ns->flen >= 1 && ns->flen <= 4) || ns->flen == -1);
                    return &(ns->t == V_INT ? g_type_vector_vector_ns_int
                                            : g_type_vector_vector_ns_float)[ns->flen + 1];
                }
                default:
                    return nullptr;
            }
            case V_STRUCT_NUM: {
                auto ns = elem->ns;
                assert((ns->flen >= 1 && ns->flen <= 4) || ns->flen == -1);
                return &(ns->t == V_INT ? g_type_vector_ns_int
                                        : g_type_vector_ns_float)[ns->flen + 1];
            }
            default:
                return nullptr;
        }
    } else if (with == V_NIL) {
        switch (elem->t) {
            case V_ANY:       { static const Type t(V_NIL, &g_type_any); return &t; }
            case V_INT:       { static const Type t(V_NIL, &g_type_int); return elem->e ? nullptr : &t; }
            case V_FLOAT:     { static const Type t(V_NIL, &g_type_float); return &t; }
            case V_STRING:    { static const Type t(V_NIL, &g_type_string); return &t; }
            case V_RESOURCE:  return elem->rt ? &elem->rt->thistypenil : nullptr;
            case V_VECTOR: switch (elem->sub->t) {
                case V_INT:    { static const Type t(V_NIL, &g_type_vector_int); return elem->sub->e ? nullptr : &t; }
                case V_FLOAT:  { static const Type t(V_NIL, &g_type_vector_float); return &t; }
                case V_STRING: { static const Type t(V_NIL, &g_type_vector_string); return &t; }
                default: return nullptr;
            }
            default: return nullptr;
        }
    } else if (with == V_STRUCT_NUM) {
        switch (elem->t) {
            case V_INT:      return &g_type_ns_int_unknown;
            case V_FLOAT:    return &g_type_ns_float_unknown;
            default: return nullptr;
        }
    } else {
        return nullptr;
    }
}

TypeRef FixedNumStruct(ValueType num, int flen) {
    assert(flen >= 1 && flen <= 4);
    return &(num == V_INT ? g_type_ns_int : g_type_ns_float)[flen - 1];
}

void RegisterBuiltin(NativeRegistry &nfr, const char *ns, const char *name,
                     const BuiltinGroup &group) {
    LOG_DEBUG("subsystem: ", name);
    nfr.NativeSubSystemStart(ns, name);
    nfr.RegisterGroup(group);
}

// Returns an error, or empty when the query is ready to be answered by the typechecker.
string PrepQuery(Query &query, const vector<pair<string, string>> &filenames) {
    for (auto [i, fn] : enumerate(filenames)) {
        if (fn.first == query.file) {
            query.qloc = Line(parse_int<int>(query.line), (int)i);
            return {};
        }
    }
    return "query file not part of compilation: " + query.file;
}

// Logs how many functions and nodes specialization cloned, and the most cloned functions.
void SpecializationStats(SymbolTable &st, vector<pair<string, string>> &filenames) {
    if (min_output_level > OUTPUT_INFO) return;
    int origsf = 0, clonesf = 0;
    size_t orignodes = 0, clonenodes = 0;
    map<Overload *, size_t> funstats;
    // TODO: now that this function runs post-optimizer, would be good to include stats
    // of how much the optimizer has increased node count too.
    for (auto sf : st.subfunctiontable) {
        if (!sf->sbody) continue;
        auto count = sf->sbody->Count();
        if (!sf->next)        {
            origsf++;
            orignodes += count;
        } else {
            clonesf++;
            clonenodes += count;
            funstats[sf->overload] += count;
        }
    }
    vector<pair<Overload *, size_t>> funstatsv;
    for (auto &p : funstats)
        if (p.second > orignodes / 200)
            funstatsv.push_back(p);
    sort(funstatsv.begin(), funstatsv.end(),
         [](const pair<Overload *, size_t> &a, const pair<Overload *, size_t> &b) {
             return a.second > b.second;
         });
    LOG_INFO("SF count: orig: ", origsf, ", cloned: ", clonesf);
    LOG_INFO("Node count: orig: ", orignodes, ", cloned: ", clonenodes);
    for (auto [ov, fsize] : funstatsv) {
        auto f = ov->sf->parent;
        auto s = cat("Most clones: ", f->name, "/", f->nargs());
        if (auto body = ov->sf->sbody) {
            s += cat(" (", filenames[body->line.fileidx].first, ":", body->line.line, ")");
        }
        LOG_INFO(s, " -> ", fsize, " nodes accross ", ov->NumSubf() - 1, " extra clones");
    }
}

// With --warn-unused: what the program's own files (not those in a modules/ directory) declare
// that nothing uses.
static void WarnUnused(Parser &parser, SymbolTable &st) {
    auto &lex = parser.lex;
    auto &filenames = lex.filenames;
    auto own = [&](int fileidx) {
        auto [name, path] = filenames[fileidx];
        for (auto &c : path) if (c == '\\') c = '/';
        auto suffix = "modules/" + name;
        return path.size() < suffix.size() ||
               path.compare(path.size() - suffix.size(), suffix.size(), suffix) != 0;
    };
    // Per file: whether something it declares is used, whether it has what isn't tracked
    // (types, code of its own to run), and whether it has a function nothing calls, whose
    // uses aren't known.
    auto n = filenames.size();
    vector<bool> used(n), untracked(n), uncalled(n);
    vector<pair<Line, string>> warnings;
    for (auto f : st.functiontable) {
        if (f->istype) continue;
        for (auto ov : f->overloads) {
            if (!ov->gbody) continue;
            auto &line = ov->declared_at;
            auto called = ov->Typechecked() != nullptr;
            if (!called) uncalled[line.fileidx] = true;
            if (f->anonymous) continue;
            if (called) used[line.fileidx] = true;
            else if (own(line.fileidx))
                warnings.push_back({ line, cat("unused function ", Q(f->name)) });
        }
    }
    for (auto id : st.identtable) {
        if (id->scopelevel != 1) continue;
        if (id->read) used[id->line.fileidx] = true;
        else if (own(id->line.fileidx) && id->name[0] != '_')
            warnings.push_back({ id->line, cat("unused global ", Q(id->name)) });
    }
    for (auto c : st.toplevel->sbody->children)
        if (!Is<FunRef>(c) && !Is<Define>(c)) untracked[c->line.fileidx] = true;
    // A file is needed for what the files it imports declare too. These come after it, in the
    // order the parser went thru them.
    for (auto i = parser.imports.size(); i--;) {
        auto &[at, fileidx] = parser.imports[i];
        used[at.fileidx] = used[at.fileidx] || used[fileidx];
        untracked[at.fileidx] = untracked[at.fileidx] || untracked[fileidx];
    }
    for (auto &[at, fileidx] : parser.imports) {
        if (!own(at.fileidx) || !own(fileidx) || used[fileidx] || untracked[fileidx] ||
            uncalled[at.fileidx])
            continue;
        warnings.push_back({ at, cat("unused import of ", Q(filenames[fileidx].first),
                                     ": nothing it declares is used") });
    }
    std::stable_sort(warnings.begin(), warnings.end(),
                     [](auto &a, auto &b) { return a.first < b.first; });
    for (auto &[line, warning] : warnings) lex.Warn(warning, &line);
}

string Compile(NativeRegistry &nfr, string_view fn, string_view stringsource,
               const CompileOptions &opts, string &c_codegen,
               string *parsedump, string *pakfile) {
    #ifdef NDEBUG
        SlabAlloc slaballoc;
        if (g_current_slaballoc) return "nested slab allocator use";
        g_current_slaballoc = &slaballoc;
        struct SlabReset {
            ~SlabReset() {
                g_current_slaballoc = nullptr;
            }
        } slabreset;
    #endif
    string mainsource;
    // Not empty(): a program handed over as a string may be the empty one.
    if (!stringsource.data()) {
        if (LoadFile(cat("modules/", fn), &mainsource) < 0 && LoadFile(fn, &mainsource) < 0)
            return cat("can't open file: ", fn);
        stringsource = mainsource;
    }
    vector<pair<string, string>> filenames;
    Lex lex(fn, filenames, nfr.namespaces, stringsource, opts.max_errors);
    lex.collected_warnings = opts.warnings;
    SymbolTable st(lex);
    Parser parser(nfr, lex, st);
    parser.Parse();
    // Each pass recovers from its errors and collects them (see Lex::Report), and assumes
    // the ones before it had none.
    if (lex.num_errors) return lex.errors;
    DeclChecker dc(st, nfr);
    dc.Check();
    if (opts.query) {
        auto err = PrepQuery(*opts.query, filenames);
        if (!err.empty()) return err;
    }
    TypeChecker tc(parser, st, opts);
    if (opts.query) {
        // Answered once the whole program is typechecked.
        if (!tc.ProcessQuery()) return "query_unknown_ident: " + opts.query->iden;
        return tc.query_result;
    }
    // Written despite errors, which the typechecker recovers from.
    if (!opts.index_file.empty() &&
        !WriteFile(opts.index_file, false, Indexer(st, filenames).Index(), true))
        return cat("cannot write index: ", opts.index_file);
    // The typechecker leaves placeholders in the tree that the passes after it can't work
    // with (see TypeChecker::Error), so those never run with errors.
    if (lex.num_errors) return lex.errors;
    if (opts.warn_unused) WarnUnused(parser, st);
    // Optimizer is not optional, must always run, since TypeChecker and CodeGen
    // rely on it culling const if-thens and other things.
    Optimizer opt(st, tc, opts.runtime_checks);
    SpecializationStats(st, filenames);
    if (parsedump) *parsedump = parser.DumpAll(true);
    auto src_hash = lex.HashAll();
    CodeGen cg(parser, st, opts, src_hash, c_codegen);
    if (lex.num_errors) return lex.errors;
    if (pakfile) {
        auto err = BuildPakFile(*pakfile, parser.pakfiles, src_hash,
                                opts.code_pak ? c_codegen : string());
        if (!err.empty()) return err;
    }
    return {};
}

pair<string, iint> RunJIT(NativeRegistry &nfr, string_view fn,
                          const string &c_codegen, vector<string> &&program_args,
                          const CompileOptions &copts, const RunOptions &ropts, string &error) {
    #if VM_JIT_MODE
        const char *export_names[] = { "compiled_entry_point", "vtables", "object_decs",
                                       "const_strings", "vmmeta", nullptr };
        assert(!nfr.jit_imports.empty());
        auto &jit_options = copts.jit_options;
        auto start_time = SecondsSinceStart();
        pair<string, iint> ret;
        auto ok = RunC(
            c_codegen.c_str(), ropts.object_name, error, nfr.jit_imports.data(), export_names,
            jit_options,
            [&](void **exports) -> bool {
                LOG_INFO("time to ", jit_options.mir ? "mir" : "tcc",
                         " (seconds): ", SecondsSinceStart() - start_time);
                if (ropts.compile_only) return true;
                auto vmmeta = (const VMMetaData *)exports[4];
                if (vmmeta->code_version != LOBSTER_CODE_FORMAT_VERSION)
                    THROW_OR_ABORT("code is from a different version of Lobster");
                auto vmargs = VMArgs {
                    nfr, string(fn), vmmeta,
                    std::move(program_args),
                    (fun_base_t *)exports[1], (object_dec_t *)exports[2],
                    (LString **)exports[3], (fun_base_t)exports[0], ropts.dump_leaks,
                    copts.runtime_checks, ropts.stack_trace_python_ordering, jit_options
                };
                lobster::VMAllocator vma(std::move(vmargs));
                vma.vm->EvalProgram();
                ret = vma.vm->evalret;
                return true;
            });
        if (!ok || !error.empty()) {
            // So we can see what the problem is..
            FILE *f = fopen((MainDir() + "compiled_lobster_jit_debug.c").c_str(), "w");
            if (f) {
                fputs(c_codegen.c_str(), f);
                fclose(f);
            }
            error = (jit_options.mir ? "MIR JIT error: " : "libtcc JIT error: ") + string(fn) +
                    ":\n" + error;
        }
        return ret;
    #else
        (void)nfr;
        (void)fn;
        (void)c_codegen;
        (void)program_args;
        (void)copts;
        (void)ropts;
        error = "cannot JIT code: JIT backend not enabled";
        return { "", 0 };
    #endif
}

LString *CompileRun(VM &parent_vm, LString **result, Value source, bool stringiscode,
                 vector<string> &&args, int max_errors) {
    string_view fn = stringiscode ? "string" : source.sval()->strv();  // fixme: datadir + sanitize?
    auto fail = [&](const string &s) {
        *result = parent_vm.NewString("nil");
        return parent_vm.NewString(s);
    };
    CompileOptions opts;
    opts.return_value = true;
    opts.max_errors = std::max(1, max_errors);
    // FIXME: let the caller decide on the runtime checks?
    opts.jit_options = parent_vm.vma.jit_options;
    string c_codegen;
    auto err = Compile(parent_vm.vma.nfr, fn,
                       stringiscode ? source.sval()->strv() : string_view(), opts,
                       c_codegen);
    if (!err.empty()) return fail(err);
    // Running it may still throw: a runtime error in the sandboxed program.
    #ifdef USE_EXCEPTION_HANDLING
    try
    #endif
    {
        string error;
        auto ret = RunJIT(parent_vm.vma.nfr, fn, c_codegen, std::move(args), opts,
                          RunOptions(), error);
        if (!error.empty()) return fail(error);
        *result = parent_vm.NewString(ret.first);
        return nullptr;
    }
    #ifdef USE_EXCEPTION_HANDLING
    catch (string &s) {
        return fail(s);
    }
    #endif
}

#if VM_JIT_MODE

// Context for compile_run_c_code(), accessible from the C code thru the functions below.
// Thread-local such that multiple VMs on different threads can each use this builtin.
struct CCodeContext {
    const void *input = nullptr;
    size_t input_len = 0;
    void *output = nullptr;
    size_t output_len = 0;
    bool output_set = false;
};

static thread_local CCodeContext *g_c_code_ctx = nullptr;

static void *CCodeInputBuf() {
    return (void *)g_c_code_ctx->input;
}

static size_t CCodeInputLen() {
    return g_c_code_ctx->input_len;
}

static void CCodeOutputBuf(void *p, size_t len) {
    auto ctx = g_c_code_ctx;
    // If called multiple times, only the last buffer is kept.
    if (ctx->output_set && ctx->output && ctx->output != ctx->input) free(ctx->output);
    ctx->output = p;
    ctx->output_len = len;
    ctx->output_set = true;
}

#endif  // VM_JIT_MODE

LString *CompileRunCCode(VM &vm, LString **result, Value code, Value input) {
    #if VM_JIT_MODE
        auto err = [&](string msg) {
            *result = nullptr;
            return vm.NewString(msg);
        };
        CCodeContext ctx;
        ctx.input = input.sval()->data();
        ctx.input_len = (size_t)input.sval()->len;
        // These are available to the C code without needing to declare them.
        auto prelude =
            "void *input_buf(void);\n"
            "unsigned long long input_len(void);\n"
            "void output_buf(void *p, unsigned long long len);\n"
            "void *malloc(unsigned long long size);\n"
            "void *realloc(void *p, unsigned long long size);\n"
            "void free(void *p);\n"
            "void *memcpy(void *dest, const void *src, unsigned long long n);\n"
            "void *memmove(void *dest, const void *src, unsigned long long n);\n"
            "void *memset(void *s, int c, unsigned long long n);\n"
            "unsigned long long strlen(const char *s);\n"
            "#line 1 \"c_code\"\n";
        auto source = prelude + string(code.sval()->strv());
        // MIR diagnoses a missing final newline even for a one-line snippet.
        if (source.back() != '\n') source += '\n';
        // memmove is already added by RunC() itself.
        static const void *imports[] = {
            "input_buf", (const void *)CCodeInputBuf,
            "input_len", (const void *)CCodeInputLen,
            "output_buf", (const void *)CCodeOutputBuf,
            "malloc", (const void *)malloc,
            "realloc", (const void *)realloc,
            "free", (const void *)free,
            "memcpy", (const void *)memcpy,
            "memset", (const void *)memset,
            "strlen", (const void *)strlen,
            nullptr
        };
        const char *export_names[] = { "main", nullptr };
        string error;
        auto prev_ctx = g_c_code_ctx;
        g_c_code_ctx = &ctx;
        auto ok = RunC(source.c_str(), nullptr, error, imports, export_names, vm.vma.jit_options,
            [&](void **exports) -> bool {
                auto cmain = (int (*)())exports[0];
                cmain();
                return true;
            });
        g_c_code_ctx = prev_ctx;
        auto free_output = [&]() {
            if (ctx.output_set && ctx.output && ctx.output != ctx.input) free(ctx.output);
        };
        if (!ok || !error.empty()) {
            free_output();
            return err("compile_run_c_code: " + error);
        }
        if (ctx.output_set) {
            auto sv = ctx.output ? string_view((const char *)ctx.output, ctx.output_len)
                                 : string_view();
            *result = vm.NewString(sv);
            free_output();
        } else {
            *result = nullptr;
        }
        return nullptr;
    #else
        (void)code;
        (void)input;
        *result = nullptr;
        return vm.NewString("cannot JIT code: libtcc not enabled");
    #endif
}

// The compiler knows how to call itself!
BuiltinGroup compiler_builtins;
#define BUILTIN_GROUP compiler_builtins
#define BUILTIN_SYM(name) builtin_##name

BUILTIN(compile_run_code, "code,args,max_errors", "SS]cI?:1", "SS?",
    "compiles and runs lobster source, sandboxed from the current program (in its own VM)."
    " the argument is a string of code. returns the return value of the program as a string,"
    " with an error string as second return value, or nil if none. using parse_data(),"
    " two program can communicate more complex data structures even if they don't have the same"
    " version of struct definitions. max_errors is how many errors are collected (in the"
    " error string, one per line) before giving up, default 1.")
(VM &vm, LString **result, LString *filename, LVector *args, iint max_errors) {
    return CompileRun(vm, result, filename, true, ValueToVectorOfStrings(args),
                      (int)max_errors);
}

BUILTIN(compile_run_file, "filename,args", "SS]c", "SS?",
    "same as compile_run_code(), only now you pass a filename.")
(VM &vm, LString **result, LString *filename, LVector *args) {
    return CompileRun(vm, result, filename, false, ValueToVectorOfStrings(args), 1);
}

BUILTIN(compile_warnings, "code", "S", "S?S?",
    "compiles lobster source like compile_run_code(), but without running it. returns the"
    " warnings it gives (which are not output), one per line, or nil if none, with an error"
    " string as second return value, or nil if none.")
(VM &vm, LString **result, LString *code) {
    string warnings;
    CompileOptions opts;
    opts.return_value = true;
    opts.warnings = &warnings;
    string c_codegen;
    auto err = Compile(vm.vma.nfr, "string", code->strv(), opts, c_codegen);
    *result = warnings.empty() ? nullptr : vm.NewString(warnings);
    return err.empty() ? nullptr : vm.NewString(err);
}

BUILTIN(compile_run_c_code, "code,input", "SS", "S?S?",
    "compiles and runs C source code using the built-in C compiler (available in JIT mode only)."
    " the code must contain a main() function, which will be called."
    " input must be a string, whose (mutable) contents are available"
    " to the C code thru input_buf() and input_len() (in bytes)."
    " additionally available: output_buf(ptr, len) to return a buffer allocated thru"
    " malloc/realloc as a string (ownership is transferred, do not free), and further"
    " malloc/realloc/free/memcpy/memmove/memset/strlen. all these are pre-declared."
    " returns the output as a string (or nil if output_buf() was never called), plus an error"
    " string as second return value (nil if none). note the C code can also modify the input"
    " buffer in-place as a way to return data.")
(VM &vm, LString **result, LString *code, LString *input) {
    return CompileRunCCode(vm, result, code, input);
}

void RegisterCoreLanguageBuiltins(NativeRegistry &nfr) {
    extern BuiltinGroup core_builtins;
    extern BuiltinGroup file_builtins;
    extern BuiltinGroup tcp_builtins;
    extern BuiltinGroup flatbuffers_builtins;
    extern BuiltinGroup parsedata_builtins;
    extern BuiltinGroup matrix_builtins;
    extern BuiltinGroup noise_builtins;

    RegisterBuiltin(nfr, "", "builtin", core_builtins);
    RegisterBuiltin(nfr, "", "compiler", compiler_builtins);
    RegisterBuiltin(nfr, "", "file", file_builtins);
    RegisterBuiltin(nfr, "tcp", "tcp", tcp_builtins);
    RegisterBuiltin(nfr, "flatbuffers", "flatbuffers", flatbuffers_builtins);
    RegisterBuiltin(nfr, "", "parsedata", parsedata_builtins);
    RegisterBuiltin(nfr, "matrix", "matrix", matrix_builtins);
    RegisterBuiltin(nfr, "", "noise", noise_builtins);
}

#if !LOBSTER_ENGINE
FileLoader EnginePreInit(NativeRegistry &nfr) {
    nfr.DoneRegistering();
    return DefaultLoadFile;
}
#endif

extern "C" int RunCompiledCodeMain(int argc, const char *const *argv, const VMMetaData *vmmeta,
                                   const lobster::fun_base_t *vtables,
                                   const lobster::object_dec_t *object_decs,
                                   lobster::LString **const_strings,
                                   void *custom_pre_init, const char *aux_src_path) {
    #ifdef _MSC_VER
        _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
        InitUnhandledExceptionFilter(argc, (char **)argv);
    #endif
    #ifdef USE_EXCEPTION_HANDLING
    try
    #endif
    {
        NativeRegistry nfr;
        RegisterCoreLanguageBuiltins(nfr);
        if (custom_pre_init) ((void (*)(NativeRegistry &))(custom_pre_init))(nfr);
        auto loader = EnginePreInit(nfr);
        min_output_level = OUTPUT_WARN;
        InitPlatform(GetMainDirFromExePath(argv[0]), aux_src_path, false, loader);
        auto from_lpak = true;
        uint64_t src_hash = 0;
        if (!LoadPakDir("default.lpak", src_hash)) {
            // FIXME: this is optional, we don't know if the compiled code wants to load this
            // file, so we don't error or even warn if this file can't be found.
            from_lpak = false;
        }
        auto vmargs = VMArgs {
            nfr,
            from_lpak ? string{} : StripDirPart(string_view_nt(argv[0])),
            vmmeta,
            {},
            vtables,
            object_decs,
            const_strings,
            nullptr,
            false,
            RUNTIME_ASSERT
        };
        for (int arg = 1; arg < argc; arg++) { vmargs.program_args.push_back(argv[arg]); }
        lobster::VMAllocator vma(std::move(vmargs));
        if (from_lpak && src_hash != vma.vm->vma.meta->src_hash) {
            THROW_OR_ABORT("lpak file from different version of the source code than the compiled code");
        }
        vma.vm->EvalProgram();
        // Reflects any set_exit_code() calls, just like the JIT mode main().
        return (int)vma.vm->evalret.second;
    }
    #ifdef USE_EXCEPTION_HANDLING
    catch (string &s) {
        LOG_ERROR(s);
        return 1;
    }
    #endif
    return 0;
}

}  // namespace lobster

stack_vector_storage g_svs1;
stack_vector_storage g_svs2;
stack_vector_storage g_svs4;
stack_vector_storage g_svs8;

#if STACK_PROFILING_ON
    vector<StackProfile> stack_profiles;
#endif
