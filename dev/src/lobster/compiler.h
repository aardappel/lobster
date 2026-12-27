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

#ifndef LOBSTER_COMPILER
#define LOBSTER_COMPILER

#include "lobster/natreg.h"

namespace lobster {

// A request from an IDE for what the identifier at a location refers to, answered by the
// typechecker with a query_ error, see TypeChecker::ProcessQuery.
struct Query {
    Line qloc{ -1, -1 };
    string kind;
    string file;
    string line;
    string iden;
    vector<string> args;
};

// How to compile, with the defaults compile_run_code() uses; main.cpp sets these from its
// command line.
struct CompileOptions {
    // The program's own value is wanted, which a main program has no use for.
    bool return_value = false;
    int runtime_checks = RUNTIME_ASSERT;
    // How many errors the parser recovers from and reports before it gives up.
    int max_errors = 10;
    // Full compile time stack traces in errors, and in warnings.
    bool full_error = false;
    // C for the JIT, rather than C++ for a build with the compiled_lobster project.
    bool jit_mode = true;
    // Also put the generated C in the pakfile, so it can run without the source, see --rpak.
    bool code_pak = false;
    // The function the generated C++ main() calls to register extra builtins, "nullptr" for
    // none.
    string_view custom_pre_init_name = "nullptr";
    JitOptions jit_options;
    Query *query = nullptr;
    // Count executed reference count operations per site that emits them, see --rcstats.
    bool rcstats = false;
    // Warn about what nothing uses, see --warn-unused.
    bool warn_unused = false;
    // Where to write the program's definitions and their uses, see --index.
    string index_file;
    // Collects the warnings, one per line, which are logged when this is null.
    string *warnings = nullptr;
};

// Compiles the source in `stringsource`, or the file `fn` when none is given (a view of
// nothing, `{}`, which an empty string is not: that is a source like any other), into the
// generated C or C++ (including metadata), plus a parse tree dump and a pakfile when asked for.
// Returns the errors (see Lex::Report) when there were any, or the answer to opts.query,
// which ends compilation the same way; empty when it succeeded. Doesn't throw.
extern string Compile(NativeRegistry &natreg, string_view fn, string_view stringsource,
                      const CompileOptions &opts, string &c_codegen,
                      string *parsedump = nullptr, string *pakfile = nullptr);

// How to run what the JIT compiled; main.cpp sets these from its command line.
struct RunOptions {
    // Save the object file under this name rather than running the code, see --tcc-out.
    const char *object_name = nullptr;
    bool compile_only = false;
    bool dump_leaks = true;
    bool stack_trace_python_ordering = false;
};

// Compiles the generated C with the JIT and runs it, under the runtime checks and JIT settings
// the code was compiled with. Returns what the program returned as a string, and its exit
// code.
extern pair<string, iint> RunJIT(NativeRegistry &nfr, string_view fn,
                                 const string &c_codegen, vector<string> &&program_args,
                                 const CompileOptions &copts, const RunOptions &ropts,
                                 string &error);

// The name of a type as the language writes it, see idents.h.
extern string TypeName(UnTypeRef type, bool tuple_brackets = true, int depth = 0);

inline string BuiltinTypeName(const Narg &arg, bool strip_nil = false) {
    if (arg.flags & NF_BOOL) return "bool";
    return TypeName(strip_nil ? arg.vttype->ElementIfNil() : arg.vttype.get());
}

// The pakfile: the generated code and every file the program asked for in one
// file, see pakfile.cpp.
extern string BuildPakFile(string &pakfile, set<string> &files,
                           uint64_t src_hash, const string &c_codegen);
extern bool LoadPakDir(const char *lpak, uint64_t &src_hash_dest);
extern bool LoadCode(string &c_codegen);
extern void RegisterBuiltin(NativeRegistry &natreg, const char *ns, const char *name,
                            const BuiltinGroup &group);
extern void RegisterCoreLanguageBuiltins(NativeRegistry &natreg);

extern FileLoader EnginePreInit(NativeRegistry &nfr);
extern "C" int RunCompiledCodeMain(int argc, const char *const *argv, const VMMetaData *vmmeta,
                                   const lobster::fun_base_t *vtables,
                                   const lobster::object_dec_t *object_decs,
                                   lobster::LString **const_strings,
                                   void *custom_pre_init, const char *aux_src_path);

// The builtin function reference, see builtindoc.cpp.
extern void DumpBuiltinNames(NativeRegistry &nfr);
extern void DumpBuiltinDoc(NativeRegistry &nfr, bool group_subsystem);
extern void DumpBuiltinDocJson(NativeRegistry &nfr);

}  // namespace lobster

#endif  // LOBSTER_COMPILER
