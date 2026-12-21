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

#include "lobster/stdafx.h"

#include "lobster/compiler.h"
#include "lobster/tonative.h"

#if LOBSTER_ENGINE
    // FIXME: This makes SDL not modular, but without it it will miss the SDLMain indirection.
    #include "lobster/sdlincludes.h"
    #include "lobster/sdlinterface.h"
#endif

#ifndef GIT_COMMIT_INFOSTR
#define GIT_COMMIT_INFOSTR __DATE__ "|unknown"
#endif

using namespace lobster;

// For command line options with an optional numeric argument.
static bool IsDigitsOnly(const char *s) {
    if (!*s) return false;
    for (; *s; s++) if (*s < '0' || *s > '9') return false;
    return true;
}

void unit_test_all() {
    // We don't really have unit tests, but let's collect some that always
    // run in debug mode:
    #ifdef NDEBUG
        return;
    #endif
    unit_test_varint();
    unit_test_unicode();
    unit_test_parse_float();
    unit_test_packed_vector();
    unit_test_small_vector();
    unit_test_stack_vector();
    unit_test_accumulator();
}

int main(int argc, char* argv[]) {
    #ifdef _MSC_VER
    	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
        // Has to happen before the crash handler is installed, so this can't wait for the
        // regular command line parsing below.
        for (int i = 1; i < argc; i++)
            if (strcmp(argv[i], "--no-crash-dialog") == 0) SuppressCrashDialogs();
        InitUnhandledExceptionFilter(argc, argv);
    #endif
    LOG_INFO("Lobster running...");
    bool wait = false;
    bool from_bundle =
    #ifdef __IOS__
        true;
    #else
        false;
    #endif
    // Ends the run with the error `s`: compile errors (or the answer to a query, see Compile)
    // are returned, everything else (the runtime, the command line) still throws.
    auto fail = [&](const string &s) {
        LOG_ERROR(s);
        #if LOBSTER_ENGINE
            if (from_bundle) SDLMessageBox(string_view_nt("Lobster"), s);
        #endif
        if (wait) {
            LOG_PROGRAM("press <ENTER> to continue:\n");
            getchar();
        }
        #ifdef _MSC_VER
            _CrtSetDbgFlag(0);  // Don't bother with memory leaks when there was an error.
        #endif
        return 1;
    };
    #ifdef USE_EXCEPTION_HANDLING
    try
    #endif
    {
        bool parsedump = false;
        bool dump_builtins_json = false;
        bool dump_builtins_ng = false;
        bool dump_builtins = false;
        bool dump_names = false;
        bool c_out = false;
        const char *default_lpak = "default.lpak";
        const char *lpak = nullptr;
        string fn;
        string mainfile;
        vector<string> program_args;
        vector<string> imports;
        CompileOptions opts;
        RunOptions ropts;
        Query query;
        string helptext = "Usage:\n"
            "lobster [ OPTIONS ] [ FILE ] [ -- ARGS ]\n"
            "Compile & run FILE, or omit FILE to load default.lpak\n"
            "--help                  This help.\n"
            "--cpp                   Compile to C++ code, don't run (see implementation.md!).\n"
            "--pak                   Generate lpak file, don't run.\n"
            "--rpak                  Generate lpak file, include runnable code, don't run.\n"
            "--import RELDIR         Additional dir (relative to FILE) to load imports from\n"
            "--main MAIN             if present, run this main program file after compiling FILE.\n"
            "--parsedump             Also dump parse tree.\n"
            "--verbose               Output additional informational text.\n"
            "--debug                 Output compiler internal logging.\n"
            "--silent                Only output errors.\n"
            "--full-error            Output full compile time stack traces, also for warnings.\n"
            "--runtime-no-asserts    Compile with asserts off.\n"
            "--runtime-asserts       Compile with asserts on (default).\n"
            "--runtime-stack-traces  Asserts on + code locations + stack traces.\n"
            "--runtime-debug         Also minimize inlining.\n"
            "--runtime-debug-dump    Also create debug dumps.\n"
            "--runtime-debugger      Also break into debugger on error.\n"
            "--runtime-debugger-dump Also create dump + break into debugger on error.\n"
            "--invert-stacktraces    Shows stacktraces most recent call last.\n"
            "--noconsole             Close console window (Windows).\n"
            "--gen-builtins-html     Write builtin commands help file.\n"
            "--gen-builtins-names    Write builtin commands - just names.\n"
            #if LOBSTER_ENGINE
            "--non-interactive-test [N] Quit after N frames (default 1).\n"
            "--background            Open the window behind all others, without taking focus.\n"
            #endif
            "--tcc-out               Output tcc .o file instead of running.\n"
            "--mir [N]               JIT with MIR instead of libtcc, optionally at\n"
            "                        optimization level N (0..3, default 2).\n"
            "--c-out                 Output the C the JIT backend would compile, don't run.\n"
            "--no-crash-dialog       Exit silently on a crash rather than popping up a dialog.\n"
            "--wait                  Wait for input before exiting.\n"
            "--query QUERY_ARGS      Queries about definitions in the program being compiled.\n"
            "--errors N              Output up to N errors (default 10).\n"
            "--warn-unused           Also warn about functions, globals and imports of the\n"
            "                        program's own files (not modules/) that nothing uses.\n"
            "--index FILE            Write the program's definitions and their uses to FILE\n"
            "                        as JSON, for editors.\n";
            int arg = 1;
        for (; arg < argc; arg++) {
            if (argv[arg][0] == '-') {
                string a = argv[arg];
                if      (a == "--wait") { wait = true; }
                else if (a == "--pak") { lpak = default_lpak; }
                else if (a == "--rpak") { lpak = default_lpak; opts.code_pak = true; }
                else if (a == "--cpp") { opts.jit_mode = false; }
                else if (a == "--parsedump") { parsedump = true; }
                else if (a == "--verbose") { min_output_level = OUTPUT_INFO; }
                else if (a == "--debug") { min_output_level = OUTPUT_DEBUG; }
                else if (a == "--silent") { min_output_level = OUTPUT_ERROR; }
                else if (a == "--runtime-no-asserts") { opts.runtime_checks = RUNTIME_NO_ASSERT; }
                else if (a == "--runtime-asserts") { opts.runtime_checks = RUNTIME_ASSERT; }
                else if (a == "--runtime-stack-traces") { opts.runtime_checks = RUNTIME_STACK_TRACE; }
                else if (a == "--runtime-debug") { opts.runtime_checks = RUNTIME_DEBUG; }
                else if (a == "--runtime-debug-dump") { opts.runtime_checks = RUNTIME_DEBUG_DUMP; }
                else if (a == "--runtime-debugger") { opts.runtime_checks = RUNTIME_DEBUGGER; }
                else if (a == "--runtime-debugger-dump") { opts.runtime_checks = RUNTIME_DEBUGGER_DUMP; }
                else if (a == "--invert-stacktraces") { ropts.stack_trace_python_ordering = true; }
                else if (a == "--noconsole") { SetConsole(false); }
                else if (a == "--gen-builtins-json") { dump_builtins_json = true; }
                else if (a == "--gen-builtins-html-ng") { dump_builtins_ng = true; }
                else if (a == "--gen-builtins-html") { dump_builtins = true; }
                else if (a == "--gen-builtins-names") { dump_names = true; }
                else if (a == "--compile-only") { ropts.compile_only = true; }
                else if (a == "--full-error") { opts.full_error = true; }
                else if (a == "--warn-unused") { opts.warn_unused = true; }
                #if LOBSTER_ENGINE
                else if (a == "--non-interactive-test") {
                    // Quits after the requested frames, with whatever that left alive.
                    ropts.dump_leaks = false;
                    int test_frames = 1;
                    if (arg + 1 < argc && IsDigitsOnly(argv[arg + 1])) {
                        auto n = parse_int<int64_t>(string_view(argv[++arg]));
                        if (n < 1 || n > 1000000)
                            THROW_OR_ABORT("test frame count must be in 1..1000000");
                        test_frames = (int)n;
                    }
                    SDLTestMode(test_frames);
                }
                else if (a == "--background") { SDLStartInBackground(); }
                #endif
                else if (a == "--tcc-out") { ropts.object_name = "tcc_out.o"; }
                else if (a == "--mir") {
                    opts.jit_options.mir = true;
                    // The optimization level is optional, so only take the next argument if it
                    // could not be anything else.
                    if (arg + 1 < argc && IsDigitsOnly(argv[arg + 1])) {
                        std::errc ec;
                        auto level = parse_int<int>(string_view(argv[++arg]), 10, &ec);
                        if (ec != std::errc() || level > 3)
                            THROW_OR_ABORT("MIR optimization level must be in 0..3");
                        opts.jit_options.optimize_level = level;
                    }
                }
                else if (a == "--c-out") { c_out = true; }
                else if (a == "--rcstats") { opts.rcstats = true; g_rcstats_enabled = true; }
                else if (a == "--no-crash-dialog") { /* Handled before main arg parsing. */ }
                else if (a == "--import") {
                    arg++;
                    if (arg >= argc) THROW_OR_ABORT("missing import dir");
                    imports.push_back(argv[arg]);
                } else if (a == "--main") {
                    arg++;
                    if (arg >= argc) THROW_OR_ABORT("missing main file");
                    if (!mainfile.empty()) THROW_OR_ABORT("--main specified twice");
                    mainfile = SanitizePath(argv[arg]);
                } else if (a == "--") {
                    arg++;
                    break;
                } else if (a == "--index") {
                    arg++;
                    if (arg >= argc) THROW_OR_ABORT("missing index file");
                    opts.index_file = argv[arg];
                } else if (a == "--errors") {
                    arg++;
                    if (arg >= argc) THROW_OR_ABORT("missing error count");
                    opts.max_errors = std::max(1, std::min(100, parse_int<int>(string_view(argv[arg]))));
                } else if (a == "--query") {
                    arg++;
                    if (argc - arg < 4)
                        THROW_OR_ABORT("insufficient --query arguments");
                    query.kind = argv[arg++];
                    query.file = argv[arg++];
                    query.line = argv[arg++];
                    query.iden = argv[arg++];
                    for (; arg < argc; arg++) {
                        query.args.push_back(argv[arg]);
                    }
                    break;
                } else if (a == "--help") {
                    LOG_PROGRAM(helptext);
                    return 0;
                } else if (a.substr(0, 5) == "-psn_") {
                    // process identifier supplied by OS X
                    from_bundle = true;
                } else {
                    THROW_OR_ABORT("unknown command line argument: " +
                                   (argv[arg] + ("\n" + helptext)));
                }
            } else {
                if (!fn.empty()) THROW_OR_ABORT("more than one file specified\n" + helptext);
                fn = SanitizePath(argv[arg]);
            }
        }
        for (; arg < argc; arg++) { program_args.push_back(argv[arg]); }
        if (opts.code_pak && !opts.jit_mode)
            THROW_OR_ABORT("--rpak cannot be combined with --cpp");

        unit_test_all();

        #ifdef __IOS__
            //fn = "totslike.lobster";  // FIXME: temp solution
        #endif

        NativeRegistry nfr;
        RegisterCoreLanguageBuiltins(nfr);
        auto loader = EnginePreInit(nfr);

        if (!mainfile.empty() && !fn.empty()) {
            // Both paths are relative to the command line's working directory.
            // InitPlatform makes the main file's directory the base for later lookups.
            for (auto path : { &fn, &mainfile }) {
                std::error_code ec;
                auto absolute = std::filesystem::absolute(*path, ec);
                if (ec) THROW_OR_ABORT(cat("cannot resolve path: ", *path));
                *path = absolute.string();
            }
        }
        if (!InitPlatform(GetMainDirFromExePath(argv[0]),
                          !mainfile.empty() ? mainfile
                                            : (!fn.empty() ? fn : string(default_lpak)),
                          from_bundle,
                          loader))
            THROW_OR_ABORT("cannot find location to read/write data on this platform!");
        if (!mainfile.empty() && !fn.empty()) AddDataDir(StripFilePart(fn));

        if (dump_builtins_json) { DumpBuiltinDocJson(nfr); return 0; }
        if (dump_builtins) { DumpBuiltinDoc(nfr, true); return 0; }
        if (dump_builtins_ng) { DumpBuiltinDoc(nfr, false); return 0; }
        if (dump_names) { DumpBuiltinNames(nfr); return 0; }

        LOG_INFO("lobster version " GIT_COMMIT_INFOSTR);

        for (auto &import : imports) AddDataDir(import);
        if (!fn.empty() && (mainfile.empty() || StripFilePart(fn) == StripFilePart(mainfile)))
            fn = StripDirPart(fn);

        string c_codegen;
        if (fn.empty()) {
            uint64_t src_hash = 0;  // Don't care, from the same file as the code.
            if (!LoadPakDir(default_lpak, src_hash))
                THROW_OR_ABORT(
                    "Lobster programming language compiler/runtime (version "
                    GIT_COMMIT_INFOSTR ")\nno arguments given - cannot load " +
                    string(default_lpak) + "\n" + helptext);
            // This will now come from the pakfile.
            if (!LoadCode(c_codegen))
                THROW_OR_ABORT("Cannot load compiled C from pakfile to run it!");
        } else {
            LOG_INFO("compiling...");
            string dump;
            string pakfile;
            auto start_time = SecondsSinceStart();
            opts.query = !query.kind.empty() ? &query : nullptr;
            for (;;) {
                c_codegen.clear();
                pakfile.clear();  // Each compilation appends its own files and directory.
                auto err = Compile(nfr, fn, {}, opts, c_codegen,
                                   parsedump ? &dump : nullptr, lpak ? &pakfile : nullptr);
                if (!err.empty()) return fail(err);
                if (mainfile.empty()) break;
                if (!FileExists(mainfile, true)) {
                    //LOG_WARN(mainfile, " does not exist, skipping");
                    break;
                }
                fn = StripDirPart(mainfile);
                mainfile.clear();
            }
            if (!query.kind.empty()) {
                // We don't actually produce anything in this mode.
                return 0;
            }
            LOG_INFO("time to compile (seconds): ", SecondsSinceStart() - start_time);
            if (parsedump && !WriteFile("parsedump.txt", false, dump, false))
                THROW_OR_ABORT("cannot write: parsedump.txt");
            if (lpak) {
                if (!WriteFile(lpak, true, pakfile, false))
                    THROW_OR_ABORT(cat("cannot write: ", lpak));
                return 0;
            }
        }
        if (c_out) {
            auto out = "compiled_lobster_jit.c";
            if (!WriteFile(out, false, c_codegen, false)) THROW_OR_ABORT(cat("cannot write: ", out));
            return 0;
        }
        if (opts.jit_mode) {
            string error;
            auto ret = RunJIT(nfr, fn, c_codegen, std::move(program_args), opts,
                              ropts, error);
            if (!error.empty())
                THROW_OR_ABORT(error);
            if (opts.rcstats) LOG_PROGRAM(RcStatsReport(80));
            return (int)ret.second;
        } else {
            // FIXME: make less hard-coded.
            auto out = "dev/compiled_lobster/src/compiled_lobster.cpp";
            if (!WriteFile(MainDir() + out, false, c_codegen, true))
                THROW_OR_ABORT(cat("cannot write: ", out));
        }
    }
    #ifdef USE_EXCEPTION_HANDLING
    catch (string &s) {
        return fail(s);
    }
    #endif
    return 0;
}

