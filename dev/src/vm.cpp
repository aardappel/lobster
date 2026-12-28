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

#include "lobster/vmops.h"

#include "lobster/lobsterreader.h"

namespace lobster {

bool g_rcstats_enabled = false;
vector<RcStatSite> g_rcstat_sites;
vector<int64_t> g_rcstat_counts;
int64_t g_rcstat_vm_inc = 0, g_rcstat_vm_dec = 0;

// The --rcstats report: totals, then per kind of site (its tag) the executed ops and the
// number of sites of that kind, then the sites that executed the most ops.
string RcStatsReport(size_t top_n) {
    string sd;
    int64_t inc = 0, dec = 0;
    map<string, pair<int64_t, int>> tags;
    for (auto [i, s] : enumerate(g_rcstat_sites)) {
        auto c = g_rcstat_counts[i];
        (s.inc ? inc : dec) += c;
        auto &t = tags[cat(s.inc ? "inc " : "dec ", s.tag)];
        t.first += c;
        t.second++;
    }
    append(sd, "RCSTATS generated code: inc ", inc, ", dec ", dec, ", sites ",
           g_rcstat_sites.size(), "\n");
    append(sd, "RCSTATS inside the VM: inc ", g_rcstat_vm_inc, ", dec ", g_rcstat_vm_dec,
           " (includes the DecOwned ones counted under scope-exit)\n");
    vector<pair<string, pair<int64_t, int>>> tv(tags.begin(), tags.end());
    sort(tv.begin(), tv.end(), [](auto &a, auto &b) { return a.second.first > b.second.first; });
    sd += "RCSTATS by kind (executed, sites):\n";
    for (auto &[tag, cs] : tv) {
        append(sd, "  ", cs.first, "\t", cs.second, "\t", tag, "\n");
    }
    vector<size_t> order;
    for (size_t i = 0; i < g_rcstat_sites.size(); i++) order.push_back(i);
    sort(order.begin(), order.end(),
         [](size_t a, size_t b) { return g_rcstat_counts[a] > g_rcstat_counts[b]; });
    append(sd, "RCSTATS top ", top_n, " sites:\n");
    for (size_t i = 0; i < order.size() && i < top_n; i++) {
        auto c = g_rcstat_counts[order[i]];
        if (!c) break;
        append(sd, "  ", c, "\t", g_rcstat_sites[order[i]].desc, "\n");
    }
    return sd;
}

#if LOBSTER_FRAME_PROFILER_GLOBAL
// This is only here to debug difficult crashes on platforms without a stack trace.
thread_local vector<___tracy_source_location_data> g_function_locations;
thread_local vector<___tracy_source_location_data> g_builtin_locations;
#endif

VM::VM(VMArgs &&vmargs)
    : vma(std::move(vmargs)) {

    typetable = vma.meta->type_table.data();
    fvars_ptr = fvars;
    assert(vma.native_vtables);

    #if LOBSTER_FRAME_PROFILER
        auto &funs = vma.meta->function_names;
        for (auto f : funs) {
            pre_allocated_function_locations.push_back(
                ___tracy_source_location_data{ f, f, "", 0, 0x008888 });
        }
    #endif
}

VM::~VM() {
    TerminateWorkers();
    // A runtime error can leave live C pointer wrappers. Their Resource objects are
    // allocated outside the VM pool, and each destructor removes its own map entry.
    while (!cpointers.empty()) cpointers.begin()->second->DeleteSelf(*this);

    #if LOBSTER_FRAME_PROFILER == 2
        // FIXME: this is not ideal, because there may be multiple VMs.
        // But the profiler runs its own thread, and may be accessing pre_allocated_function_locations
        // stored in this VM.
        if (tracy::GetProfiler().IsConnected()) {
            tracy::GetProfiler().RequestShutdown();
            //while (!tracy::GetProfiler().HasShutdownFinished()) {
            //    std::this_thread::sleep_for(std::chrono::milliseconds(10));
            //}
            tracy::GetProfiler().~Profiler();
            // FIXME: have to do this to avoid it crashing when destructed twice.
            abort();
        }
    #endif
}

VMAllocator::VMAllocator(VMArgs &&args) {
    // Allocate enough memory to fit the "fvars" array inline.
    auto size = sizeof(VM) + sizeof(Value) * args.meta->specidents.size();
    auto mem = malloc(size);
    assert(mem);
    memset(mem, 0, size);  // FIXME: this shouldn't be necessary.

    #undef new

    vm = new (mem) VM(std::move(args));

    #if defined(_MSC_VER) && !defined(NDEBUG)
        #define new DEBUG_NEW
    #endif
}

VMAllocator::~VMAllocator() {
    if (!vm) return;
    vm->~VM();
    free(vm);
}

const TypeInfo &VM::GetVarTypeInfo(int varidx) {
    return GetTypeInfo((type_elem_t)vma.meta->specidents[varidx].typeidx);
}

type_elem_t VM::GetSubClassFromSerID(type_elem_t super, uint32_t ser_id) {
    auto ser_ids = vma.meta->ser_ids;
    auto size = ser_ids.size();
    if (ser_id >= size) return (type_elem_t)-1;
    auto typeoff = (type_elem_t)ser_ids[ser_id];
    if (typeoff == super) return typeoff;
    auto sup = &GetTypeInfo(typeoff);
    for (;;) {
        auto supoff = sup->superclass;
        if (supoff < 0) return (type_elem_t)-1;
        if (supoff == super) return typeoff;
        sup = &GetTypeInfo(supoff);
    }
}

static bool _LeakSorter(void *va, void *vb) {
    auto a = (RefObj *)va;
    auto b = (RefObj *)vb;
    return a->refc != b->refc
    ? a->refc > b->refc
    : (a->tti != b->tti
        ? a->tti > b->tti
        : false);
}

void VM::DumpVal(RefObj *ro, const char *prefix) {
    string sd;
    append(sd, prefix, ": ");
    RefToString(*this, sd, ro, debugpp);
    append(sd, " (", ro->refc, "): ", (size_t)ro);
    LOG_DEBUG(sd);
}

void VM::DumpLeaks() {
    if (!vma.dump_leaks) return;
    vector<void *> leaks = pool.findleaks();
    auto filename = "memory_leaks.txt";
    if (leaks.empty()) {
        if (FileExists(filename, false)) FileDelete(filename);
    } else {
        LOG_ERROR("LEAKS FOUND (this indicates cycles in your object graph, or a bug in"
                             " Lobster)");
        sort(leaks.begin(), leaks.end(), _LeakSorter);
        PrintPrefs leakpp = debugpp;
        leakpp.cycles = 0;
        string sd;
        for (auto p : leaks) {
            auto ro = (RefObj *)p;
            switch(ro->ti(*this).t) {
                case RTT_VALUEBUF:
                    break;
                case RTT_STRING:
                case RTT_RESOURCE:
                case RTT_VECTOR:
                case RTT_CLASS: {
                    ro->CycleStr(sd);
                    sd += " = ";
                    RefToString(*this, sd, ro, leakpp);
                    sd += "\n";
                    break;
                }
                default: assert(false);
            }
        }
        #ifndef NDEBUG
            LOG_ERROR(sd);
        #else
            if (leaks.size() < 50) {
                LOG_ERROR(sd);
            } else {
                LOG_ERROR(leaks.size(), " leaks, details in ", filename);
                WriteFile(filename, false, sd, false);
            }
        #endif
    }
    if (!is_worker) pool.printstats(false);
}


struct Stat {
    size_t num = 0;
    size_t bytes = 0;
    size_t max = 0;
    size_t gpu = 0;
    const ResourceType *rt = nullptr;

    void Add(size_t2 size, const ResourceType *_rt = nullptr) {
        num++;
        bytes += size.x + size.y;
        max = std::max(max, size.x + size.y);
        gpu += size.y;
        rt = _rt;
    }

    void Add(size_t size) {
        Add(size_t2(size, 0));
    }
};

static bool _UsageSorter(const pair<const void *, Stat> &a, const pair<const void *, Stat> &b) {
    return a.second.bytes != b.second.bytes ? a.second.bytes > b.second.bytes : false;
}

string VM::MemoryUsage(size_t show_max) {
    vector<void *> leaks = pool.findleaks();
    string sd;
    map<const void *, Stat> stats;
    for (auto p : leaks) {
        auto ro = (RefObj *)p;
        auto &ti = ro->ti(*this);
        switch(ti.t) {
            case RTT_VALUEBUF:
                break;
            case RTT_STRING:
                stats[&ti].Add(((LString *)ro)->MemoryUsage());
                break;
            case RTT_RESOURCE:
                stats[((LResource *)ro)->type].Add(((LResource *)ro)->MemoryUsage(),
                                                   ((LResource *)ro)->type);
                break;
            case RTT_VECTOR:
                stats[&ti].Add(((LVector *)ro)->MemoryUsage());
                break;
            case RTT_CLASS:
                stats[&ti].Add(((LObject *)ro)->MemoryUsage(*this));
                break;
            default:
                assert(false);
        }
    }
    vector<pair<const void *, Stat>> sorted;
    size_t total = 0;
    size_t totalgpu = 0;
    for (auto &p : stats) {
        sorted.push_back(p);
        total += p.second.bytes;
        totalgpu += p.second.gpu;
    }
    sort(sorted.begin(), sorted.end(), _UsageSorter);
    if (!total) return sd;
    const char *suffixes[] = {
        " B", " KB", " MB", " GB", " TB", " PB", " EB", " ZB", "YB"
    };
    auto show_amount = [&](size_t a) -> string {
        for (size_t i = 0; ; i++) {
            if (a < 10 * 1024)
                return cat(a, suffixes[i]);
            a /= 1024;
        }
    };
    append(sd, "TOTAL: ", show_amount(total), " (", totalgpu * 100 / total, "% on GPU)\n");
    for (auto [i, p] : enumerate(sorted)) {
        if (i >= show_max || p.second.bytes < 1024) break;
        if (p.second.rt) append(sd, "resource<", p.second.rt->name, ">");
        else append(sd, ((const TypeInfo *)p.first)->Debug(*this, false));
        append(sd, ": ", show_amount(p.second.bytes), " in ", p.second.num, " objects");
        if (p.second.max >= 1024 && p.second.max != p.second.bytes / p.second.num) {
            append(sd, " (biggest: ", show_amount(p.second.max), ")");
        }
        if (p.second.gpu) {
            append(sd, " (", p.second.gpu * 100 / p.second.bytes, "% on GPU)");
        }
        append(sd, "\n");
    }
    return sd;
}

#undef new

LVector *VM::NewVec(iint initial, iint max, type_elem_t tti) {
    assert(GetTypeInfo(tti).t == RTT_VECTOR);
    auto v = new (pool.alloc_small(sizeof(LVector))) LVector(*this, initial, max, tti);
    return v;
}

LObject *VM::NewObject(iint max, type_elem_t tti) {
    assert(RTIsUDT(GetTypeInfo(tti).t));
    auto s = new (pool.alloc(ssizeof<LObject>() + ssizeof<Value>() * max)) LObject(tti);
    return s;
}

LString *VM::NewString(iint l) {
    auto s = new (pool.alloc(ssizeof<LString>() + l + 1)) LString(l);
    return s;
}

// A string that is expected to be appended to, with `slack` bytes of room to do so in, see
// AppendString.
LString *VM::NewStringSlack(iint l, iint slack) {
    auto s = new (pool.alloc_with_slack(ssizeof<LString>() + l + 1, slack)) LString(l);
    return s;
}

#if defined(_MSC_VER) && !defined(NDEBUG)
    #define new DEBUG_NEW
#endif

LString *VM::NewString(string_view s) {
    auto r = NewString(s.size());
    auto dest = (char *)r->data();
    memcpy(dest, s.data(), s.size());
    return r;
}

LString *VM::NewString(string_view s1, string_view s2) {
    auto s = NewString(s1.size() + s2.size());
    auto dest = (char *)s->data();
    memcpy(dest, s1.data(), s1.size());
    memcpy(dest + s1.size(), s2.data(), s2.size());
    return s;
}

// The bytes of content the allocation of `s` has room for, at least its length. The room of a
// small allocation stops at the largest small size, so what fits in it is still a small
// allocation, which is what its size then says at deallocation.
iint VM::StringRoom(LString *s) {
    return pool.size_of_allocation(s, ssizeof<LString>() + s->len + 1) - ssizeof<LString>() - 1;
}

// The string a builtin may write into in place. A constant is shared by every evaluation of its
// literal, so a writer takes a private copy of one first. Takes and returns an owned reference.
LString *VM::Writable(LString *s) {
    if (s->tti == TYPE_ELEM_STRING) return s;
    auto ns = NewString(s->strv());
    s->Dec(*this);
    return ns;
}

// `s` at length `newlen`, its bytes kept at the start, or at the end for `back`, and the new
// bytes left for the caller to fill. In place when `s` is a dynamic string with the room, so a
// string used as a byte buffer stays the one string every reference to it sees change. Else a
// new string of that length with `slack` bytes of room to grow further, and `s` loses this
// reference: a constant is never written, and other references to a string that had to move
// keep it as it was. Takes and returns an owned reference.
LString *VM::GrowString(LString *s, iint newlen, bool back, iint slack) {
    auto len = s->len;
    auto grow = newlen - len;
    assert(grow > 0);
    auto dest = (char *)s->data();
    if (s->tti == TYPE_ELEM_STRING && newlen <= StringRoom(s)) {
        if (back) memmove(dest + grow, dest, (size_t)len);
    } else {
        auto ns = NewStringSlack(newlen, slack);
        auto ndest = (char *)ns->data();
        memcpy(ndest + (back ? grow : 0), dest, (size_t)len);
        s->Dec(*this);
        s = ns;
        dest = ndest;
    }
    s->len = newlen;
    dest[newlen] = 0;
    return s;
}

// `s + b` where `s` is given up: when nothing else holds `s`, it is a dynamic string, and its
// allocation has the room, the bytes go in place and `s` is the result, which makes
// `s += x` in a loop cost what it appends rather than what it has: a string that had to grow
// got as much room again as it took, see SlabAlloc::alloc_with_slack. Otherwise a new string,
// and `s` loses its reference. A constant and a shared string are never grown, since they are
// what other evaluations or references see.
LString *VM::AppendString(LString *s, string_view b) {
    auto newlen = s->len + (iint)b.size();
    if (s->tti == TYPE_ELEM_STRING && s->refc == 1 && newlen <= StringRoom(s)) {
        auto dest = (char *)s->data();
        memcpy(dest + s->len, b.data(), b.size());
        s->len = newlen;
        dest[newlen] = 0;
        return s;
    }
    auto ns = NewStringSlack(newlen, ssizeof<LString>() + newlen + 1);
    auto dest = (char *)ns->data();
    memcpy(dest, s->data(), (size_t)s->len);
    memcpy(dest + s->len, b.data(), b.size());
    s->Dec(*this);
    return ns;
}

// `s += v` for a value that is not a string: what it converts to goes onto `s` without a
// string of its own, see AppendString.
LString *VM::AppendToString(LString *s, Value v, const TypeInfo &ti) {
    s_reuse.clear();
    v.ToString(*this, s_reuse, ti, programprintprefs);
    return AppendString(s, s_reuse);
}

// The same for a struct of scalars, whose slots the generated code staged.
LString *VM::AppendStructToString(LString *s, const Value *elems, const TypeInfo &ti) {
    s_reuse.clear();
    StructToString(s_reuse, programprintprefs, ti, elems);
    return AppendString(s, s_reuse);
}

// The bytes `substring` takes: a negative size means the rest of the string, and the range has
// to lie within it.
string_view VM::SubstringRange(LString *l, iint start, iint size) {
    if (start < 0) Error(cat("substring: start cannot be negative: ", start));
    if (size < 0) size = std::max((iint)0, l->len - start);
    if (start + size > l->len)
        Error(cat("substring: range extends beyond the end: ", start + size, " > ", l->len));
    return string_view(l->data() + start, (size_t)size);
}

// The digits of `n` as an unsigned number in base `b`, at least `mc` of them (padded with 0),
// see number_to_string.
void VM::NumberToString(string &sd, iint n, iint b, iint mc) {
    if (b < 2 || b > 36 || mc > 32) Error("number_to_string: values out of range");
    // Base 2 takes 64 digits, and the padding is at most 32.
    char buf[64];
    auto end = buf + sizeof(buf);
    auto p = end;
    auto i = (uint64_t)n;
    while (i || end - p < mc) {
        *--p = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[i % b];
        i /= b;
    }
    sd.append(p, (size_t)(end - p));
}

// `s += number_to_string(..)`: the digits go onto `s` without a string of their own.
LString *VM::AppendNumberToString(LString *s, iint n, iint b, iint mc) {
    s_reuse.clear();
    NumberToString(s_reuse, n, b, mc);
    return AppendString(s, s_reuse);
}

// A string constant never dies: the count it is emitted with is the generated code's own, which
// is never given up, see CodeGen::EmitConstantStrings. So a decrement that brings the count to
// zero is one too many, and where the count is exact that is a compiler bug, which a Debug
// build reports. It is not exact once worker threads have run: they share the objects with the
// VM that started them and count on them without atomics, so incs and decs get lost, and the
// count can then read anything. Nothing reads the count of a constant but the decrement that
// tests whether it reached zero or below, on the value that decrement itself produced, so every
// decrement to zero or below lands here and puts the count back; the worst a stale store can do
// is leave a zero behind, until the next decrement does the same. So with workers the count is
// meaningless but harmless, and the report is off for good (workers_started never resets), on
// the worker VMs as well as the one that started them. That leaves the report to single
// threaded programs, which is nearly every test, and where any imbalance is a real bug.
void VM::StringConstantDropped(LString *s) {
    s->refc = 1;
    #ifndef NDEBUG
        if (!is_worker && !workers_started) {
            string sd;
            EscapeAndQuote(s->strv().substr(0, 50), sd, false);
            SeriousError(cat("reference count of string constant ", sd, " dropped to zero"));
        }
    #endif
}

// Every reference the program took on a string constant has been given up by the time the
// program ends, so anything but the count each is emitted with is a reference that leaked or
// was dropped twice, and a bug in the compiler. Not with worker threads, see
// StringConstantDropped.
void VM::CheckStringConstants() {
    if (!vma.dump_leaks || is_worker || workers_started || !vma.constant_strings) return;
    string sd;
    for (auto sp = vma.constant_strings; *sp; sp++) {
        auto s = *sp;
        if (s->refc == 1) continue;
        append(sd, "  ", s->refc - 1, " extra references: ");
        EscapeAndQuote(s->strv().substr(0, 50), sd, false);
        sd += "\n";
    }
    if (!sd.empty()) {
        LOG_ERROR("STRING CONSTANT REFERENCE COUNTS OFF AT EXIT (this indicates a bug in"
                  " Lobster):\n", sd);
    }
}

void VM::ErrorBase(const string &err) {
    if (error_has_occured) {
        // We're calling this function recursively, not good. Try to get back to a reasonable
        // state by throwing an exception to be caught by the original error.
        errmsg = err;
        UnwindOnError();
    }
    error_has_occured = true;
    append(errmsg, "VM error (");
    if (last.line >= 0 && last.fileidx >= 0) {
        append(errmsg, vma.meta->file_names[last.fileidx], ":", last.line);
    } else {
        append(errmsg, vma.programname);
    }
    append(errmsg, "): ", err);
}

void VM::DumpVar(Value *locals, int idx, int &j, int &jl, const DumperFun &dump) {
    auto &sid = vma.meta->specidents[(uint32_t)idx];
    auto is_freevar = sid.used_as_freevar;
    auto name = string_view_nt(sid.name);
    auto &ti = GetVarTypeInfo(idx);
    auto width = RTIsStruct(ti.t) ? ti.len : 1;
    auto x = is_freevar ? &fvars[idx] : locals + jl;
    // FIXME: this is not ideal, it filters global "let" declared vars.
    // It should probably instead filter global let vars whose values are entirely
    // constructors, and which are never written to.
    if (!sid.readonly || !sid.global) {
        dump(*this, name, ti, x);
    }
    j += width;
    if (!is_freevar) jl += width;
}

void VM::DumpStackFrame(const int *fip, Value *locals, const DumperFun &dump) {
    auto nargs = *fip++;
    auto args = fip;
    fip += nargs;
    auto ndef = *fip++;
    auto defvars = fip;
    fip += ndef;
    int jla = 0;
    for (int j = 0; j < nargs;) {
        auto i = *(args + j);
        DumpVar(locals, i, j, jla, dump);
    }
    for (int j = 0, jld = 0; j < ndef;) {
        auto i = *(defvars + j);
        DumpVar(locals + jla, i, j, jld, dump);
    }
}

string VM::DumpFileLine(int fileidx, int line) {
    string loc;
    if (line >= 0 && fileidx >= 0) {
        append(loc, "[", vma.meta->file_names[fileidx], ":", line, "]");
    }
    return loc;
}

pair<string, const int *> VM::DumpStackFrameStart(const int *fip, int fileidx, int line) {
    auto sf_idx = *fip++;
    string fname;
    auto nargs = fip[0];
    if (nargs) {
        auto &ti = GetVarTypeInfo(fip[1]);
        ti.Print(*this, fname, nullptr);
        append(fname, ".");
    }
    append(fname, vma.meta->function_names[vma.meta->subfunctions_to_function[sf_idx]],
           DumpFileLine(fileidx, line));
    return { fname, fip };
}

// See also imbind.cpp:DumpStackTrace and VM::DumpStackTraceMemory()
void VM::DumpStackTrace(string &sd, bool python_ordering) {
    if (fun_id_stack.empty()) {
        // We don't have a stack trace, but maybe this minimum information will be better
        // than nothing:
        sd += DumpFileLine(last.fileidx, last.line);
        return;
    }

    #ifdef USE_EXCEPTION_HANDLING
    try {
    #endif

    DumperFun dumper = [&sd](VM &vm, string_view_nt name, const TypeInfo &ti, Value *x) {
        append(sd, "        ", name);
        append(sd, " = ");
        PrintPrefs minipp { 1, 20, true, -1 };
        if (RTIsStruct(ti.t)) {
            vm.StructToString(sd, minipp, ti, x);
        } else {
            x->ToString(vm, sd, ti, minipp);
        }
        append(sd, "\n");
    };

    if (!sd.empty()) append(sd, "\n");
    if (!python_ordering) {
        auto cur_fileidx = last.fileidx;
        auto cur_line = last.line;
        for (auto &funstackelem : reverse(fun_id_stack)) {
            auto [name, fip] =
                DumpStackFrameStart(funstackelem.funstartinfo, cur_fileidx, cur_line);
            append(sd, "in function ", name, "\n");
            DumpStackFrame(fip, funstackelem.locals, dumper);
            cur_fileidx = funstackelem.fileidx;
            cur_line = funstackelem.line;
        }
    } else {
        append(sd, "Traceback (most recent call last):\n");  // Python in-joke?
        for (auto [i, funstackelem] : enumerate(fun_id_stack)) {
            auto fileidx = i < fun_id_stack.size() - 1 ? fun_id_stack[i + 1].fileidx : last.fileidx;
            auto line = i < fun_id_stack.size() - 1 ? fun_id_stack[i + 1].line : last.line;
            auto [name, fip] = DumpStackFrameStart(funstackelem.funstartinfo, fileidx, line);
            append(sd, "in function ", name, "\n");
            DumpStackFrame(fip, funstackelem.locals, dumper);
        }
    }

    #ifdef USE_EXCEPTION_HANDLING
    } catch (string &s) {
        // Error happened while we were building this stack trace.
        // That may happen if the reason we're dumping the stack trace is because something got in an
        // inconsistent state in the first place.
        append(sd, "\nRECURSIVE ERROR:\n", s);
    }
    #endif
}

// See also imbind.cpp:DumpStackTrace and VM::DumpStackTrace()
void VM::DumpStackTraceMemory(const string &err) {
    if (fun_id_stack.empty()) {
        // We don't have a stack trace.
        return;
    }
    // We're going to be dumping as much as possible of the memory of the program along with
    // the stack trace. To this end we're using the FlexBuffers dumper which already can deal with
    // cycles etc, so it will output max 1 copy of each data structure.
    ToFlexBufferContext fbc(*this, 1024 * 1024, flexbuffers::BUILDER_FLAG_SHARE_KEYS_AND_STRINGS);
    fbc.cycle_detect = true;
    fbc.max_depth = 64;
    fbc.ignore_unsupported_types = true;
    fbc.save_default_value_fields = true;  // Confusing to have fields missing when debugging.

    #ifdef USE_EXCEPTION_HANDLING
    try {
    #endif

    DumperFun dumper = [&fbc](VM &vm, string_view_nt name, const TypeInfo &ti, Value *x) {
        {
            fbc.builder.Key(name.data(), name.size());
            if (RTIsStruct(ti.t)) {
                vm.StructToFlexBuffer(fbc, ti, x, false);
            } else {
                x->ToFlexBuffer(fbc, ti.t, {}, Value(0));
            }
        }
    };

    auto vstart = fbc.builder.StartVector();
    fbc.builder.String(err);
    auto cur_fileidx = last.fileidx;
    auto cur_line = last.line;
    for (auto &funstackelem : reverse(fun_id_stack)) {
        auto vstart2 = fbc.builder.StartVector();
        auto [name, fip] = DumpStackFrameStart(funstackelem.funstartinfo, cur_fileidx, cur_line);
        fbc.builder.String(name);
        auto mstart = fbc.builder.StartMap();
        DumpStackFrame(fip, funstackelem.locals, dumper);
        fbc.builder.EndMap(mstart);
        fbc.builder.EndVector(vstart2, false, false);
        cur_fileidx = funstackelem.fileidx;
        cur_line = funstackelem.line;
    }
    fbc.builder.EndVector(vstart, false, false);
    fbc.builder.Finish();
    auto fn = cat("crash_stack_trace_memory_dump_", GetDateTime(), ".flex");
    auto contents =
        string_view((char *)fbc.builder.GetBuffer().data(), fbc.builder.GetBuffer().size());
    if (WriteFile(fn, true, contents, false)) {
        LOG_PROGRAM(fn + " written succesfully");
    } else {
        LOG_ERROR(fn + " failed to write!")
    }

    #ifdef USE_EXCEPTION_HANDLING
    } catch (string &) {
        // Error happened while we were building this stack trace.
        // That may happen if the reason we're dumping the stack trace is because something got in an
        // inconsistent state in the first place.

        // It would be cool to make a heroic effort to still output the information already in the
        // FlexBuffer for debugging, but we can't really tell how to repair the information there-in.
        return;
    }
    #endif
}

#ifdef _MSC_VER
    // Error returns a Value only so it can be used as the result of a builtin, see vmdata.h.
    #pragma warning(disable: 4646)  // function declared with 'noreturn' has non-void return type
#endif

Value VM::Error(string err) {
    if (vma.stack_trace_python_ordering && vma.runtime_checks <= RUNTIME_DEBUG) {
        DumpStackTrace(errmsg, true);
        ErrorBase(err);
    } else {
        ErrorBase(err);
        #if LOBSTER_ENGINE
            if (vma.runtime_checks >= RUNTIME_DEBUGGER) {
                BreakPoint(*this, errmsg, vma.runtime_checks >= RUNTIME_DEBUGGER_DUMP);
            } else if (vma.runtime_checks >= RUNTIME_DEBUG_DUMP) {
                DumpStackTraceMemory(err);
            }
        #endif
        DumpStackTrace(errmsg, false);
    }
    UnwindOnError();
}

// Unlike Error above, this one does not attempt any variable dumping since the VM may already be
// in an inconsistent state.
Value VM::SeriousError(string err) {
    ErrorBase(err);
    assert(false);
    UnwindOnError();
}

Value VM::NormalExit(string err) {
    errmsg = err;
    UnwindOnError();
}

void VM::EndEval(Value ret, const TypeInfo &ti) {
    TerminateWorkers();
    ret.ToString(*this, evalret.first, ti, programprintprefs);
    ret.LTDECTYPE(*this, ti.t);
    if (engine_shutdown) engine_shutdown();
    CheckStringConstants();
    DumpLeaks();
}

#if VM_USE_LONGJMP && defined(_MSC_VER)
    // Skipping destructors is the whole point here, see UnwindOnError.
    #pragma warning(disable: 4611)  // interaction between setjmp and C++ object destruction
#endif

// An error inside the VM has to get back out to EvalProgram, and there is jitted code in between
// (this is only ever called in JIT mode). Whether an exception can unwind thru that code depends
// on it having unwind info: libtcc registers some on Windows (RtlAddFunctionTable), MIR registers
// none on any platform, and on Linux etc. neither of them does. Where it can't, we longjmp.
bool VM::JitNeedsLongJmp() {
    #if !VM_USE_LONGJMP
        return false;
    #elif defined(_MSC_VER)
        return vma.jit_options.mir;
    #else
        return true;
    #endif
}

#if VM_USE_LONGJMP
static void PrepareLongJmpBuffer(jmp_buf buf) {
    #ifdef _MSC_VER
        // On Windows longjmp normally unwinds the stack, which needs unwind info for every frame
        // in between, and jitted code has none. A null frame pointer makes it restore the saved
        // context directly instead, which is all we want anyway (see UnwindOnError on why we
        // must not run destructors here).
        ((_JUMP_BUFFER *)buf)->Frame = 0;
    #else
        (void)buf;
    #endif
}
#endif

[[noreturn]] void VM::UnwindOnError() {
    // This is the single location from which we unwind the execution stack from within the VM.
    // This requires special care, because there may be jitted code on the stack, and depending
    // on the platform we can use exception handling, or not.
    // This code is only needed upon error, the regular execution path uses normal returns.
    #if VM_USE_LONGJMP
    if (JitNeedsLongJmp()) {
        // We are in JIT mode, and the code on the stack cannot be unwound thru by an exception.
        // To retain modularity (allow the VM to be used in an environment where a VM error
        // shouldn't terminate the whole app) we try to work around this with setjmp/longjmp.
        // This does NOT call destructors on the way, so code calling into here should make sure
        // to not require these.
        // Though even if there are some, a small memory leak upon a VM error is probably
        // preferable to aborting when modularity is needed.
        // FIXME: audit calling code for destructors. Can we automatically enforce this?
        longjmp(jump_buffer, 1);
        // The corresponding setjmp is right below here.
    }
    #endif
    // Use the standard error mechanism, which uses exceptions (on Windows, or other platforms
    // when not JIT-ing) or aborts (Wasm).
    THROW_OR_ABORT(errmsg);
}

void VM::EvalProgram() {
    #if VM_USE_LONGJMP
    if (JitNeedsLongJmp()) {
        // See longjmp above for why this is needed.
        if (setjmp(jump_buffer)) {
            // Resume normal error now that we've jumped past the C/JIT-ted code.
            THROW_OR_ABORT(errmsg);
        }
        PrepareLongJmpBuffer(jump_buffer);
    }
    #endif
    #if VM_JIT_MODE
        vma.jit_entry(*this);
    #else
        compiled_entry_point(*this);
    #endif
}

// Only for a function value that takes nothing and returns nothing, see fun_base_t.
void VM::CallFunctionValue(fun_base_t f) {
    f(*this);
}

string VM::ProperTypeName(const TypeInfo &ti) {
    string r;
    switch (ti.t) {
        case RTT_STRUCT_R:
        case RTT_STRUCT_S:
        case RTT_CLASS:
            r = string(ReverseLookupType(ti.structidx));
            break;
        case RTT_VECTOR:
            r = "[" + ProperTypeName(GetTypeInfo(ti.subt)) + "]";
            break;
        case RTT_INT:
            r = ti.enumidx >= 0 ? string(EnumName(ti.enumidx)) : ti.IsTypeId() ? "typeid" : "int";
            break;
        default:
            r = string(BaseTypeName(ti.t));
            break;
    }
    return ti.is_nil ? r + "?" : r;
}

void VM::AssertFailed(int line, int fileidx, LString *text) {
    last.line = line;
    last.fileidx = fileidx;
    Error(cat("assertion failed: ", text->strv()));
}

void VM::IDXErr(iint i, iint n, const RefObj *v) {
    string sd;
    append(sd, "index ", i, " out of range ", n, " of: ");
    RefToString(*this, sd, v, debugpp);
    Error(sd);
}

void VM::IDXErrS(iint i, iint n) {
    string sd;
    append(sd, "index ", i, " out of range ", n, " of struct");
    Error(sd);
}

string_view VM::StructName(const TypeInfo &ti) {
    return vma.meta->udts[ti.structidx].name;
}

string_view VM::ReverseLookupType(int v) {
    return vma.meta->udts[v].name;
}

string_view VM::LookupField(int stidx, iint fieldn) const {
    auto &st = vma.meta->udts[stidx];
    return st.fields[fieldn].name;
}

string_view VM::LookupFieldByOffset(int stidx, int offset) const {
    auto &st = vma.meta->udts[stidx];
    auto fieldn = st.fields.size() - 1;
    for (size_t i = 1; i < st.fields.size(); i++) {
        auto foffset = st.fields[i].offset;
        if (foffset < 0) {
            // Generic type that does not have field offsets.
            return "";
        }
        if (offset < foffset) {
            fieldn = i - 1;
            break;
        }
    }
    return st.fields[fieldn].name;
}

int VM::LookupFieldByName(int stidx, string_view fname) const {
    auto &st = vma.meta->udts[stidx];
    for (size_t i = 0; i < st.fields.size(); i++) {
        auto &f = st.fields[i];
        if (f.name == fname) {
            return f.offset;
        }
    }
    return -1;
}

// Appends the name(s) the value is made up of to sd, or with sd null merely reports whether it
// has any, which is what a caller that only wants to range check a value needs (and it then
// allocates nothing).
bool VM::EnumLookup(string *sd, iint enum_val, int enumidx) {
    auto &enum_def = vma.meta->enums[enumidx];
    auto &vals = enum_def.vals;
    auto lookup = [&](iint val) -> bool {
        // FIXME: can store a bool that says whether this enum is contiguous, so we just index instead.
        for (auto &ev : vals)
            if (ev.val == val) {
                if (sd) *sd += ev.name;
                return true;
            }
        return false;
    };
    if (!enum_def.flags || !enum_val) return lookup(enum_val);
    auto start = sd ? sd->size() : 0;
    auto upto = 64 - HighZeroBits(enum_val);
    for (int i = 0; i < upto; i++) {
        auto bit = enum_val & (1LL << i);
        if (bit) {
            if (sd && sd->size() != start) *sd += "|";
            if (!lookup(bit)) {
                // enum contains unknown bits, so can't display this properly.
                if (sd) sd->resize(start);
                return false;
            }
        }
    }
    return true;
}

bool VM::EnumName(string &sd, iint enum_val, int enumidx) {
    return EnumLookup(&sd, enum_val, enumidx);
}

bool VM::EnumValueValid(iint enum_val, int enumidx) {
    return EnumLookup(nullptr, enum_val, enumidx);
}

string_view VM::EnumName(int enumidx) {
    return vma.meta->enums[enumidx].name;
}

optional<int64_t> VM::LookupEnum(string_view name, int enumidx) {
    auto &vals = vma.meta->enums[enumidx].vals;
    for (auto &ev : vals)
        if (ev.name == name)
            return ev.val;
    return {};
}

span<const VMUDT *const> VM::LookupUDTs(string_view name) {
    if (udt_lookup.empty()) {
        for (auto &udt : vma.meta->udts) udt_lookup[udt.name].push_back(&udt);
    }
    // A missing name may belong to a temporary parser string: never retain it in the cache.
    auto it = udt_lookup.find(name);
    if (it == udt_lookup.end()) return {};
    return it->second;
}

string_view VM::BuildInfo() {
    return vma.meta->build_info;
}

void VM::StartWorkers(iint numthreads) {
    if (is_worker) Error("workers can\'t start more worker threads");
    if (tuple_space) Error("workers already running");
    // Stop bad values from locking up the machine :)
    // FIXME: if the caller assumes more threads were started, some patterns won't work.
    numthreads = std::min(numthreads, 1024_L64);
    workers_started = true;
    tuple_space = new TupleSpace(vma.meta->udts.size());
    for (iint i = 0; i < numthreads; i++) {
        // Create a new VM that should own all its own memory and be completely independent
        // from this one.
        // We share nfr, metadata and programname for now since they're fully read-only.
        auto vmargs = vma;
        vmargs.program_args.resize(0);
        auto vmalloc = new VMAllocator(std::move(vmargs));
        vmalloc->vm->is_worker = true;
        vmalloc->vm->tuple_space = tuple_space;
        workers.emplace_back([vmalloc] {
            string err;
            #ifdef USE_EXCEPTION_HANDLING
            try
            #endif
            {
                vmalloc->vm->EvalProgram();
            }
            #ifdef USE_EXCEPTION_HANDLING
            catch (string &s) {
                err = s;
            }
            #endif
            delete vmalloc;
            // FIXME: instead return err to main thread?
            if (!err.empty()) LOG_ERROR("worker error: ", err);
        });
    }
}

void VM::TerminateWorkers() {
    if (is_worker || !tuple_space) return;
    tuple_space->alive = false;
    for (auto &tt : tuple_space->tupletypes) tt.condition.notify_all();
    for (auto &worker : workers) worker.join();
    workers.clear();
    delete tuple_space;
    tuple_space = nullptr;
}

void VM::WorkerWrite(RefObj *ref) {
    if (!tuple_space) return;
    if (!ref) Error("thread write: nil reference");
    auto &ti = ref->ti(*this);
    if (ti.t != RTT_CLASS) Error("thread write: must be a class");
    auto st = (LObject *)ref;
    vector<uint8_t> buf;
    st->ToLobsterBinary(*this, buf);
    auto &tt = tuple_space->tupletypes[ti.structidx];
    {
        std::unique_lock<mutex> lock(tt.mtx);
        tt.tuples.emplace_back(std::move(buf));
    }
    tt.condition.notify_one();
}

Value VM::WorkerRead(type_elem_t tti) {
    if (!tuple_space) return NilVal();
    auto &ti = GetTypeInfo(tti);
    if (ti.t != RTT_CLASS) Error("thread read: must be a class type");
    vector<uint8_t> buf;
    auto &tt = tuple_space->tupletypes[ti.structidx];
    {
        std::unique_lock<mutex> lock(tt.mtx);
        tt.condition.wait(lock, [&] { return !tuple_space->alive || !tt.tuples.empty(); });
        if (!tt.tuples.empty()) {
            buf = std::move(tt.tuples.front());
            tt.tuples.pop_front();
        }
    }
    if (buf.empty()) return NilVal();
    LobsterBinaryParser parser(*this);
    return parser.Parse(tti, buf.data(), buf.data() + buf.size());
}

Value VM::WorkerCheck(type_elem_t tti) {
    if (!tuple_space) return NilVal();
    if (!tuple_space->alive) return NilVal();
    auto &ti = GetTypeInfo(tti);
    if (ti.t != RTT_CLASS) Error("thread check: must be a class type");
    vector<uint8_t> buf;
    auto &tt = tuple_space->tupletypes[ti.structidx];
    {
        std::unique_lock<mutex> lock(tt.mtx);
        if (tt.tuples.empty()) return NilVal();
        buf = std::move(tt.tuples.front());
        tt.tuples.pop_front();
    }
    if (buf.empty()) return NilVal();
    LobsterBinaryParser parser(*this);
    return parser.Parse(tti, buf.data(), buf.data() + buf.size());
}

void VM::WorkerWake(type_elem_t tti) {
    if (!tuple_space) return;
    auto &ti = GetTypeInfo(tti);
    if (ti.t != RTT_CLASS) Error("thread check: must be a class type");
    auto &tt = tuple_space->tupletypes[ti.structidx];
    {
        std::unique_lock<mutex> lock(tt.mtx);
        tt.tuples.emplace_back(vector<uint8_t>{});
    }
    tt.condition.notify_one();
}

void *RtBindExtern(VM &vm, const char *libraries, const char *symbol, int line, int fileidx) {
    auto fail = [&](string err) {
        vm.last = { line, fileidx };
        vm.Error(err);
    };
    string error;
    for (string_view names = libraries;;) {
        auto name = names.substr(0, names.find('\n'));
        if (auto lib = LoadSharedLibrary(name, error)) {
            auto address = SharedLibrarySymbol(lib, symbol);
            if (!address) fail(cat("library ", name, " has no function ", symbol));
            return address;
        }
        if (name.size() == names.size()) break;
        names.remove_prefix(name.size() + 1);
    }
    fail(cat("cannot load library ", error));
    return nullptr;
}

// Resource equality is by identity. Each declaration interns its live C pointers in the VM.
struct CPointer : Resource {
    VM &vm;
    const pair<const ResourceType *, void *> key;

    CPointer(VM &vm, const ResourceType *type, void *p) : vm(vm), key(type, p) {}
    ~CPointer() { vm.cpointers.erase(key); }
};

void *RtToCPointer(RefObj *p) {
    return p ? ((CPointer *)((LResource *)p)->res)->key.second : nullptr;
}

static void CheckNonNull(VM &vm, const void *p, const char *fun) {
    if (!p && fun)
        vm.Error(cat(fun, " returned a null pointer, which only a result type with a ? allows"));
}

LString *RtFromCString(VM &vm, const char *s, const char *fun) {
    CheckNonNull(vm, s, fun);
    return s ? vm.NewString(string_view(s)) : nullptr;
}

RefObj *RtFromCPointer(VM &vm, void *p, const char *type, const char *fun) {
    CheckNonNull(vm, p, fun);
    if (!p) return nullptr;
    auto &rt = vm.cpointer_types[type];
    if (!rt) {
        // Private declarations have their file index after an @ in the key. Display the
        // name the program declared, which cannot itself contain an @.
        string_view key = type;
        rt = make_unique<ResourceType>(key.substr(0, key.find('@')), true);
    }
    pair<const ResourceType *, void *> key(rt.get(), p);
    auto it = vm.cpointers.find(key);
    if (it != vm.cpointers.end()) {
        it->second->Inc();
        return it->second;
    }
    auto r = vm.NewResource(rt.get(), new CPointer(vm, rt.get(), p));
    vm.cpointers.emplace(key, r);
    return r;
}

}  // namespace lobster

#if LOBSTER_FRAME_PROFILER == 1

thread_local ProfDB prof_db_thread_local;

___tracy_c_zone_context ___tracy_emit_zone_begin(const struct ___tracy_source_location_data *srcloc, int) {
    prof_db_thread_local.stack.push_back({ srcloc, 0.0 });
    return { SecondsSinceStart() };
}

void ___tracy_emit_zone_end(___tracy_c_zone_context ctx) {
    auto &prof_db = prof_db_thread_local;  // Accessing TLS slow, do it just once.
    auto [srcloc, child_time] = prof_db.stack.back();
    prof_db.stack.pop_back();
    if (prof_db.paused) return;
    auto time = SecondsSinceStart() - ctx.start_time;
    auto it = prof_db.stats.find(srcloc);
    ProfStat *el = nullptr;
    if (it == prof_db.stats.end()) {
        el = &prof_db.stats[srcloc];
    } else {
        el = &it->second;
    }
    auto curtime = time - child_time;
    el->n++;
    el->time += curtime;
    el->highest = std::max(curtime, el->highest);
    el->window[prof_db.window_pos] += (float)curtime;
    if (!prof_db.stack.empty()) {
        prof_db.stack.back().second += time;
    }
}

void ProfDB::Advance() {
    if (paused) return;
    window_pos = (window_pos + 1) % PROF_WINDOW_SIZE;
    for (auto &it : stats) {
        it.second.window[window_pos] = 0.0f;
    }
}

#endif

// The generated code knows what kind of reference it drops where the static type says, so it
// goes to that kind's deleter directly rather than thru the type lookup and switch of DECDELETE,
// see the three DecDelete wrappers below.
template<typename T> void CRtDecDeleteKind(lobster::VM *vm, T *r) {
    if (r->refc) vm->SeriousError("double delete");
    r->DeleteSelf(*vm);
}

// Make VM ops available as C functions for linking purposes:

extern "C" {

using namespace lobster;

// The generated code calls this before anything else with what its mirrors of our types came out
// as, see CodeGen::Prologue, which catches the C compiler laying one out differently than the C++
// one did. That the C++ types are still what those mirrors were written against is a static_assert
// next to each of them instead.
void CRtEntry(int value_size, int vmbase_size, int refobj_size, int lvector_size,
               int lvector_elems_off, int lstring_size) {
    auto check = [](bool ok, const char *what) {
        if (ok) return;
        auto err = cat("INTERNAL ERROR: C <-> C++ ", what, " mismatch!");
        // Also printed, since an exception cannot unwind out of jitted code, which is where this
        // is called from, so the message would otherwise not make it out.
        fprintf(stderr, "%s\n", err.c_str());
        THROW_OR_ABORT(err);
    };
    check(value_size == ssizeof<Value>(), "Value size (Debug vs Release?)");
    check(vmbase_size == ssizeof<VMBase>(), "VMBase size");
    check(refobj_size == ssizeof<RefObj>(), "RefObj size");
    check(lvector_size == ssizeof<LVector>() && lvector_elems_off == lvector_elems_offset,
          "LVector layout");
    check(lstring_size == ssizeof<LString>(), "LString size");
}

void CRtIDXErr(VM *vm, iint i, iint n, RefObj *v) { vm->IDXErr(i, n, v); }

void CRtBackupVar(VM *vm, int i) { BackupVar(*vm, i); }
void CRtDecOwned(VM *vm, int i) { DecOwned(*vm, i); }
void CRtRcStat(VM *, int site) { g_rcstat_counts[site]++; }
void CRtDecDelete(VM *vm, RefObj *ro) { ro->DECDELETE(*vm); }
void CRtDecDeleteVec(VM *vm, LVector *v) { CRtDecDeleteKind(vm, v); }
void CRtDecDeleteObj(VM *vm, LObject *o) { CRtDecDeleteKind(vm, o); }
void CRtDecDeleteStr(VM *vm, LString *s) {
    if (s->tti == TYPE_ELEM_STRING_CONST) {
        vm->StringConstantDropped(s);
        return;
    }
    CRtDecDeleteKind(vm, s);
}
void CRtAssertFailed(VM *vm, int line, int fileidx, LString *text) {
    vm->AssertFailed(line, fileidx, text);
}
void CRtRestoreBackup(VM *vm, int i) { RestoreBackup(*vm, i); }
void CRtPushFunId(VM *vm, const int *id, StackPtr locals) { PushFunId(*vm, id, locals); }
void CRtPopFunId(VM *vm) { PopFunId(*vm); }
#if LOBSTER_FRAME_PROFILER
___tracy_c_zone_context CRtStartProfile(___tracy_source_location_data *tsld) {
    return StartProfile(tsld);
}
void CRtEndProfile(___tracy_c_zone_context ctx) {
    EndProfile(ctx);
}
#endif

#if LOBSTER_NATIVE_PROFILE
___tracy_c_zone_context CRtNativeProfileStart(VM *vm, int nfi) { return RtNativeProfileStart(*vm, nfi); }
void CRtNativeProfileEnd(___tracy_c_zone_context ctx) { RtNativeProfileEnd(ctx); }
#endif
LVector *CRtNewVec(VM *vm, type_elem_t ti, int len) { return RtNewVec(*vm, ti, len); }
LObject *CRtNewObject(VM *vm, type_elem_t ti, int len) { return RtNewObject(*vm, ti, len); }
void CRtVectorGrow(VM *vm, LVector *v) { RtVectorGrow(*vm, v); }
void CRtVectorResize(VM *vm, LVector *v, iint len) { RtVectorResize(*vm, v, len); }
void CRtVectorEmptyErr(VM *vm, int nfi) { RtVectorEmptyErr(*vm, nfi); }
void CRtVectorIdxErr(VM *vm, int nfi, iint i, iint len) { RtVectorIdxErr(*vm, nfi, i, len); }
void CRtVectorErase(LVector *v, iint i) { RtVectorErase(v, i); }
void CRtVectorInsert(VM *vm, LVector *v, int nfi, iint i) { RtVectorInsert(*vm, v, nfi, i); }
void CRtExitInt(VM *vm, iint ret, type_elem_t ti) { RtExitInt(*vm, ret, ti); }
void CRtExitFloat(VM *vm, double ret, type_elem_t ti) { RtExitFloat(*vm, ret, ti); }
void CRtExitFun(VM *vm, fun_base_t ret, type_elem_t ti) { RtExitFun(*vm, ret, ti); }
void CRtExitRef(VM *vm, RefObj *ret, type_elem_t ti) { RtExitRef(*vm, ret, ti); }
void CRtExitVoid(VM *vm) { RtExitVoid(*vm); }
void CRtAbort(VM *vm) { RtAbort(*vm); }
iint CRtIDiv(VM *vm, iint a, iint b) { return RtIDiv(*vm, a, b); }
iint CRtIMod(VM *vm, iint a, iint b) { return RtIMod(*vm, a, b); }
double CRtFMod(double a, double b) { return RtFMod(a, b); }
double CRtFDiv(double a, double b) { return RtFDiv(a, b); }
double CRtSqrt(double a) { return RtSqrt(a); }
LString *CRtSAdd(VM *vm, LString *a, LString *b) { return RtSAdd(*vm, a, b); }
iint CRtSLt(LString *a, LString *b) { return RtSLt(a, b); }
iint CRtSGt(LString *a, LString *b) { return RtSGt(a, b); }
iint CRtSLe(LString *a, LString *b) { return RtSLe(a, b); }
iint CRtSGe(LString *a, LString *b) { return RtSGe(a, b); }
iint CRtSEq(LString *a, LString *b) { return RtSEq(a, b); }
iint CRtSNe(LString *a, LString *b) { return RtSNe(a, b); }
iint CRtSnEq(LString *a, LString *b) { return RtSnEq(a, b); }
iint CRtSnNe(LString *a, LString *b) { return RtSnNe(a, b); }
LString *CRtStrConcatN(VM *vm, LString **strs, int len) { return RtStrConcatN(*vm, strs, len); }
LString *CRtIntToString(VM *vm, iint a, type_elem_t ti) { return RtIntToString(*vm, a, ti); }
LString *CRtFloatToString(VM *vm, double a, type_elem_t ti) { return RtFloatToString(*vm, a, ti); }
LString *CRtFunToString(VM *vm, fun_base_t a, type_elem_t ti) { return RtFunToString(*vm, a, ti); }
LString *CRtRefToString(VM *vm, RefObj *a, type_elem_t ti) { return RtRefToString(*vm, a, ti); }
LString *CRtStructToString(VM *vm, Value *vals, type_elem_t ti) { return RtStructToString(*vm, vals, ti); }
iint CRtIsSubType(VM *vm, LObject *v, int start, int end, int nilres) { return RtIsSubType(*vm, v, start, end, nilres); }
fun_base_t CRtDynDispatch(VM *vm, LObject *self, int vtable_idx) { return RtDynDispatch(*vm, self, vtable_idx); }
fun_base_t CRtDynDispatchStruct(VM *vm, iint entry) { return RtDynDispatchStruct(*vm, entry); }
void CRtEnumRangeErr(VM *vm) { RtEnumRangeErr(*vm); }
Value *CRtLvalIndexClass(VM *vm, LObject *obj, iint i, int offset) { return RtLvalIndexClass(*vm, obj, i, offset); }
void CRtLvSAdd(VM *vm, Value *lv, LString *b) { RtLvSAdd(*vm, lv, b); }
LString *CRtSAppend(VM *vm, LString *a, LString *b) { return RtSAppend(*vm, a, b); }
LString *CRtSAppendInt(VM *vm, LString *a, iint x, type_elem_t ti) { return RtSAppendInt(*vm, a, x, ti); }
LString *CRtSAppendFloat(VM *vm, LString *a, double x, type_elem_t ti) { return RtSAppendFloat(*vm, a, x, ti); }
LString *CRtSAppendFun(VM *vm, LString *a, fun_base_t x, type_elem_t ti) { return RtSAppendFun(*vm, a, x, ti); }
LString *CRtSAppendRef(VM *vm, LString *a, RefObj *x, type_elem_t ti) { return RtSAppendRef(*vm, a, x, ti); }
void CRtLvSAddInt(VM *vm, Value *lv, iint x, type_elem_t ti) { RtLvSAddInt(*vm, lv, x, ti); }
void CRtLvSAddFloat(VM *vm, Value *lv, double x, type_elem_t ti) { RtLvSAddFloat(*vm, lv, x, ti); }
void CRtLvSAddFun(VM *vm, Value *lv, fun_base_t x, type_elem_t ti) { RtLvSAddFun(*vm, lv, x, ti); }
void CRtLvSAddRef(VM *vm, Value *lv, RefObj *x, type_elem_t ti) { RtLvSAddRef(*vm, lv, x, ti); }
LString *CRtSAppendStruct(VM *vm, LString *a, Value *vals, type_elem_t ti) { return RtSAppendStruct(*vm, a, vals, ti); }
LString *CRtSAppendSubstring(VM *vm, LString *a, LString *b, iint start, iint size) { return RtSAppendSubstring(*vm, a, b, start, size); }
LString *CRtSAppendNumber(VM *vm, LString *a, iint n, iint b, iint mc) { return RtSAppendNumber(*vm, a, n, b, mc); }
void CRtLvSAddStruct(VM *vm, Value *lv, Value *vals, type_elem_t ti) { RtLvSAddStruct(*vm, lv, vals, ti); }
void CRtLvSAddSubstring(VM *vm, Value *lv, LString *b, iint start, iint size) { RtLvSAddSubstring(*vm, lv, b, start, size); }
void CRtLvSAddNumber(VM *vm, Value *lv, iint n, iint b, iint mc) { RtLvSAddNumber(*vm, lv, n, b, mc); }
void *CRtBindExtern(VM *vm, const char *libraries, const char *symbol, int line, int fileidx) {
    return RtBindExtern(*vm, libraries, symbol, line, fileidx);
}
const char *CRtToCString(LString *s) { return RtToCString(s); }
void *CRtToCPointer(RefObj *p) { return RtToCPointer(p); }
LString *CRtFromCString(VM *vm, const char *s, const char *fun) { return RtFromCString(*vm, s, fun); }
RefObj *CRtFromCPointer(VM *vm, void *p, const char *type, const char *fun) { return RtFromCPointer(*vm, p, type, fun); }
int CRtStaticSetThisFrame(VM *vm, int vidx) { return RtStaticSetThisFrame(*vm, vidx); }
int CRtMemberSetThisFrame(VM *vm, LObject *self, int slot) { return RtMemberSetThisFrame(*vm, self, slot); }
void CRtIDXErrS(VM *vm, iint i, iint n) { vm->IDXErrS(i, n); }

#if VM_JIT_MODE

#if LOBSTER_ENGINE
extern "C" iint GLFrame(VM &vm);
#endif

const void *vm_ops_jit_table[] = {
    #if LOBSTER_NATIVE_PROFILE
    "RtNativeProfileStart", (void *)&CRtNativeProfileStart,
    "RtNativeProfileEnd", (void *)&CRtNativeProfileEnd,
    #endif
    "RtNewVec", (void *)&CRtNewVec,
    "RtNewObject", (void *)&CRtNewObject,
    "RtVectorGrow", (void *)&CRtVectorGrow,
    "RtVectorResize", (void *)&CRtVectorResize,
    "RtVectorEmptyErr", (void *)&CRtVectorEmptyErr,
    "RtVectorIdxErr", (void *)&CRtVectorIdxErr,
    "RtVectorErase", (void *)&CRtVectorErase,
    "RtVectorInsert", (void *)&CRtVectorInsert,
    "RtExitInt", (void *)&CRtExitInt,
    "RtExitFloat", (void *)&CRtExitFloat,
    "RtExitFun", (void *)&CRtExitFun,
    "RtExitRef", (void *)&CRtExitRef,
    "RtExitVoid", (void *)&CRtExitVoid,
    "RtAbort", (void *)&CRtAbort,
    "RtIDiv", (void *)&CRtIDiv,
    "RtIMod", (void *)&CRtIMod,
    "RtFMod", (void *)&CRtFMod,
    "RtFDiv", (void *)&CRtFDiv,
    "RtSqrt", (void *)&CRtSqrt,
    "RtSAdd", (void *)&CRtSAdd,
    "RtSLt", (void *)&CRtSLt,
    "RtSGt", (void *)&CRtSGt,
    "RtSLe", (void *)&CRtSLe,
    "RtSGe", (void *)&CRtSGe,
    "RtSEq", (void *)&CRtSEq,
    "RtSNe", (void *)&CRtSNe,
    "RtSnEq", (void *)&CRtSnEq,
    "RtSnNe", (void *)&CRtSnNe,
    "RtStrConcatN", (void *)&CRtStrConcatN,
    "RtIntToString", (void *)&CRtIntToString,
    "RtFloatToString", (void *)&CRtFloatToString,
    "RtFunToString", (void *)&CRtFunToString,
    "RtRefToString", (void *)&CRtRefToString,
    "RtStructToString", (void *)&CRtStructToString,
    "RtIsSubType", (void *)&CRtIsSubType,
    "RtDynDispatch", (void *)&CRtDynDispatch,
    "RtDynDispatchStruct", (void *)&CRtDynDispatchStruct,
    "RtEnumRangeErr", (void *)&CRtEnumRangeErr,
    "RtLvalIndexClass", (void *)&CRtLvalIndexClass,
    "RtLvSAdd", (void *)&CRtLvSAdd,
    "RtSAppend", (void *)&CRtSAppend,
    "RtSAppendInt", (void *)&CRtSAppendInt,
    "RtSAppendFloat", (void *)&CRtSAppendFloat,
    "RtSAppendFun", (void *)&CRtSAppendFun,
    "RtSAppendRef", (void *)&CRtSAppendRef,
    "RtLvSAddInt", (void *)&CRtLvSAddInt,
    "RtLvSAddFloat", (void *)&CRtLvSAddFloat,
    "RtLvSAddFun", (void *)&CRtLvSAddFun,
    "RtLvSAddRef", (void *)&CRtLvSAddRef,
    "RtSAppendStruct", (void *)&CRtSAppendStruct,
    "RtSAppendSubstring", (void *)&CRtSAppendSubstring,
    "RtSAppendNumber", (void *)&CRtSAppendNumber,
    "RtLvSAddStruct", (void *)&CRtLvSAddStruct,
    "RtLvSAddSubstring", (void *)&CRtLvSAddSubstring,
    "RtLvSAddNumber", (void *)&CRtLvSAddNumber,
    "RtBindExtern", (void *)&CRtBindExtern,
    "RtToCString", (void *)&CRtToCString,
    "RtToCPointer", (void *)&CRtToCPointer,
    "RtFromCString", (void *)&CRtFromCString,
    "RtFromCPointer", (void *)&CRtFromCPointer,
    "RtStaticSetThisFrame", (void *)&CRtStaticSetThisFrame,
    "RtMemberSetThisFrame", (void *)&CRtMemberSetThisFrame,
    "Entry", (void *)CRtEntry,
    "IDXErr", (void *)CRtIDXErr,
    "IDXErrS", (void *)CRtIDXErrS,
    "BackupVar", (void *)CRtBackupVar,
    "DecOwned", (void *)CRtDecOwned,
    "RcStat", (void *)CRtRcStat,
    "DecDelete", (void *)CRtDecDelete,
    "DecDeleteVec", (void *)CRtDecDeleteVec,
    "DecDeleteObj", (void *)CRtDecDeleteObj,
    "DecDeleteStr", (void *)CRtDecDeleteStr,
    "AssertFailed", (void *)CRtAssertFailed,
    "RestoreBackup", (void *)CRtRestoreBackup,
    "PushFunId", (void *)CRtPushFunId,
    "PopFunId", (void *)CRtPopFunId,
    #if LOBSTER_ENGINE
    "GLFrame", (void *)GLFrame,
    #endif
    #if LOBSTER_FRAME_PROFILER
    "StartProfile", (void *)CRtStartProfile,
    "EndProfile", (void *)CRtEndProfile,
    #endif
    0, 0
};
#endif
}  // extern "C"

