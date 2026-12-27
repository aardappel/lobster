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

#ifndef LOBSTER_LEX
#define LOBSTER_LEX

#include "lobster/ttypes.h"

namespace lobster {

struct LoadedFile : Line {
    const char *p = nullptr;
    const char *linestart = nullptr;
    const char *tokenstart = nullptr;
    const char *prevtokenstart = nullptr;
    const char *prevtokenend = nullptr;
    std::shared_ptr<string> source { new string() };
    TType token = T_NONE;
    int tokline = 1;  // line before, if current token crossed a line
    bool islf = false;
    bool cont = false;
    string_view sattr;
    size_t whitespacebefore = 0;

    string sval;
    int64_t ival;
    double fval;

    vector<pair<TType, TType>> bracketstack;
    vector<pair<int, bool>> indentstack;
    const char *prevline = nullptr, *prevlinetok = nullptr;

    struct Tok {
        TType t = T_NONE;
        string_view a;
    };

    vector<Tok> gentokens;

    string filename;

    // `stringsource` is the contents of `fn`: whoever includes a file loads it (see
    // Lex::Include, and Compile for the main file), such that failing to is an error where
    // it is included.
    LoadedFile(string_view fn, vector<pair<string, string>> &fns, string_view stringsource)
        : Line(1, (int)fns.size()) {
        *source.get() = stringsource;
        prevtokenstart = prevtokenend = tokenstart = linestart = p = source.get()->c_str();

        indentstack.push_back({ 0, false });

        fns.push_back({ string(fn), LastAbsPathLoaded() });
        filename = fn;
    }
};

struct Lex : LoadedFile {
    vector<LoadedFile> parentfiles;
    set<string, less<>> allfiles;
    vector<std::shared_ptr<string>> allsources;

    vector<pair<string, string>> &filenames;

    set<string_view> namespaces;

    bool do_string_interpolation = true;
    bool single_gt = false;
    int max_errors = 0;
    int num_errors = 0;
    // The errors reported so far, see Report(), one per line (plus context lines).
    string errors;
    // The first line (location and message) of each, for reporting each error once.
    set<string> reported_errors;
    // How many tokens Next() has produced, which is how Report() tells whether the parser
    // consumed anything since the last error.
    size_t token_count = 0;
    size_t last_error_token = (size_t)-1;

    Lex(string_view fn, vector<pair<string, string>> &fns, const vector<string_view> &extra_namespaces,
        string_view _ss, int max_errors)
        : LoadedFile(fn, fns, _ss), filenames(fns), max_errors(max_errors) {
        for (auto s : extra_namespaces) namespaces.insert(s);
        allsources.push_back(source);
        if (!fn.empty()) allfiles.insert(string(fn));
        if (p[0] == '#' && p[1] == '!') {
            // Main source file starts with a shebang, scan past it. Leave the LF.
            while (*p != '\n' && *p != '\0') p++;
        }
        FirstToken();
    }

    uint64_t HashAll() {
        uint64_t h = 0xABADCAFEDEADBEEF;
        for (auto &src : allsources) {
            h ^= FNV1A64(*src.get());
        }
        return h;
    }

    void FirstToken() {
        Next();
        if (token == T_LINEFEED) Next();
    }

    // Returns false if this file was already included elsewhere, in which case
    // nothing was pushed and there will be no T_ENDOFINCLUDE for it either.
    // The same when it can't be included at all, which is reported.
    bool Include(string_view _fn, bool do_cycle_check = true, bool relative = false) {
        if (do_cycle_check) {
            auto cycle_check = [&](const LoadedFile &pf) {
                if (pf.filename != _fn) return false;
                string err = "cyclic import: ";
                for (auto &ef : parentfiles) append(err, ef.filename, " -> ");
                append(err, filename, " -> ", _fn);
                Report(err);
                return true;
            };
            if (cycle_check(*this)) return false;
            for (auto &pf : parentfiles)
                if (cycle_check(pf)) return false;
        }
        if (allfiles.find(_fn) != allfiles.end()) {
            return false;
        }
        // Loaded before switching to it, such that a file that can't be found is an error in
        // the file importing it, which then carries on.
        string src;
        if ((relative || LoadFile(cat("modules/", _fn), &src) < 0) && LoadFile(_fn, &src) < 0) {
            // Do specialized message for this file, since it always confuses people
            // that like to move the exe away from the standard location for some reason.
            Report(_fn == "stdtype.lobster"
                ? string("can't find the standard modules (../modules/) relative to the exe"
                         " location (bin/)")
                : cat("can't open file: ", _fn));
            return false;
        }
        allfiles.insert(string(_fn));
        parentfiles.push_back(*this);
        *((LoadedFile *)this) = LoadedFile(_fn, filenames, src);
        allsources.push_back(source);
        FirstToken();
        return true;
    }

    void PopIncludeContinue() {
        *((LoadedFile *)this) = parentfiles.back();
        parentfiles.pop_back();
        ScanNamespaceMembers();
    }

    void Push(TType t, string_view a = {}) {
        Tok tok;
        tok.t = t;
        if (a.data()) tok.a = a;
        gentokens.push_back(tok);
    }

    void PushCur() { Push(token, sattr); }

    void Undo(TType t, string_view a = {}) {
        PushCur();
        Push(t, a);
        Next();
    }

    void Next() {
        NextRaw();
        ScanNamespaceMembers();
    }

    // A namespace declaration or import can introduce the prefix of the next line's
    // first identifier, already scanned as lookahead for its indentation. Complete the
    // name when the parser gets the token. An identifier replayed by Undo may be older
    // than the one at the input cursor.
    void ScanNamespaceMembers() {
        if (token != T_IDENT || sattr.data() != tokenstart) return;
        while (*p == '.' && namespaces.find(sattr) != namespaces.end()) {
            p++;
            if (!IsIdentStart(*p)) {
                Report("missing namespace member after \".\"");
                break;
            }
            while (IsIdentCont(*p)) p++;
            sattr = string_view(tokenstart, p - tokenstart);
        }
    }

    void NextRaw() {
        token_count++;
        if (gentokens.size()) {
            token = gentokens.back().t;
            sattr = gentokens.back().a;
            gentokens.pop_back();
            return;
        }
        bool lastcont = cont;
        cont = false;
        prevtokenstart = tokenstart;
        prevtokenend = p;
        token = NextToken();
        if (islf && token != T_ENDOFFILE && token != T_ENDOFINCLUDE) {
            int indent = (int)(tokenstart - linestart);
            if (indent > 0) {
                if (prevline)
                    for (const char *indentp = linestart;
                         indentp < tokenstart && prevline < prevlinetok; indentp++, prevline++)
                        if (*indentp != *prevline) {
                            Report("adjacent lines do not start with the same sequence of spaces"
                                   " and/or tabs");
                            break;
                        }
                prevline = linestart;
                prevlinetok = tokenstart;
            } else {
                prevlinetok = prevline = nullptr;
            }
            if (lastcont) {
                if (indent < indentstack.back().first)
                    Report("line continuation can't indent less than the previous line");
                if (indent > indentstack.back().first)
                    indentstack.push_back({ indent, true });
                return;
            }
            PushCur();
            tryagain:
            if (indent != indentstack.back().first) {
                if (indent > indentstack.back().first) {
                    indentstack.push_back({ indent, false });
                    Push(T_INDENT);
                } else {
                    bool iscont = false;
                    while (indentstack.back().first > indent) {
                        iscont = indentstack.back().second;
                        indentstack.pop_back();
                        if (!iscont) {
                            Push(T_LINEFEED);
                            Push(T_DEDENT);
                        }
                    }
                    if (iscont) goto tryagain;
                    // A line indented to a level no block above it has is taken to be at the
                    // level of the closest enclosing block.
                    if (indent != indentstack.back().first) Report("inconsistent dedent");
                }
            } else {
                Push(T_LINEFEED);
            }
            NextRaw();
        }
    }

    void OverrideCont(bool c) { cont = c; }

    void PopBracket(TType c) {
        if (bracketstack.empty()) {
            Report("unmatched \'" + TokStr(c) + "\'");
            return;
        }
        // A mismatch is taken to close the innermost bracket regardless, since leaving it
        // open would suppress linefeeds up to the end of the file.
        if (bracketstack.back().second != c)
            Report("mismatched \'" + TokStr(c) + "\', expected \'" +
                   TokStr(bracketstack.back().second) + "\'");
        bracketstack.pop_back();
    }

    // The ones from ctype.h assert on negative values, even though char is signed on most
    // platforms?? And they contain a bunch of locale crap we don't care about.
    static bool IsAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');  }
    static bool IsDigit(char c) { return c >= '0' && c <= '9'; }
    static bool IsXDigit(char c) { return IsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
    static bool IsAlNum(char c) { return IsAlpha(c) || IsDigit(c); }

    static bool IsIdentStart(char c) { return IsAlpha(c) || c == '_' || (uint8_t)c >= 0x80; }
    static bool IsIdentCont(char c) { return IsAlNum(c) || c == '_' || (uint8_t)c >= 0x80; }

    TType NextToken() {
        line = tokline;
        islf = false;
        whitespacebefore = 0;
        char c = 0;
        for (;;) switch (tokenstart = p, c = *p++) {
            case '\0':
                p--;
                if (indentstack.size() > 1) {
                    bool iscont = indentstack.back().second;
                    indentstack.pop_back();
                    if (iscont) return NextToken();
                    islf = false; // avoid indents being generated because of this dedent
                    return T_DEDENT;
                } else {
                    if (!bracketstack.empty()) {
                        Report("unmatched \'" + TokStr(bracketstack.back().first) +
                               "\' at end of file");
                        bracketstack.clear();
                    }
                    return parentfiles.empty() ? T_ENDOFFILE : T_ENDOFINCLUDE;
                }

            case '\n':
                tokline++;
                islf = bracketstack.empty();
                linestart = p;
                break;
            case ' ': case '\t': case '\r': case '\f':
                whitespacebefore++;
                break;

            case '(':
                bracketstack.push_back({ T_LEFTPAREN, T_RIGHTPAREN });
                return T_LEFTPAREN;
            case '[':
                bracketstack.push_back({ T_LEFTBRACKET, T_RIGHTBRACKET });
                return T_LEFTBRACKET;
            case '{':
                bracketstack.push_back({ T_LEFTCURLY, T_RIGHTCURLY });
                return T_LEFTCURLY;
            case ')':
                PopBracket(T_RIGHTPAREN);
                return T_RIGHTPAREN;
            case ']':
                PopBracket(T_RIGHTBRACKET);
                return T_RIGHTBRACKET;
            case '}':
                if (!bracketstack.empty() && bracketstack.back().first == T_STR_INT_START &&
                    do_string_interpolation) {
                    PopBracket(T_STR_INT_END);
                    return StringConstant(false, true);
                }
                PopBracket(T_RIGHTCURLY); return T_RIGHTCURLY;

            case ';':
                Report("\';\' isn\'t used as a statement terminator");
                break;

            case ',':
                cont = true;
                return T_COMMA;

            #define secondb(s, t, b) if (*p == s) { p++; b; return t; }
            #define second(s, t) secondb(s, t, {})

            // Number literals are unsigned, so `-inf` is the operator applied to the
            // identifier `inf` (which lexes as a float below), like `-1.0` is.
            case '+':
                second('+', T_INCR);
                cont = true;
                second('=', T_PLUSEQ);
                return T_PLUS;
            case '-':
                second('-', T_DECR);
                cont = true;
                second('=', T_MINUSEQ);
                second('>', T_RETURNTYPE);
                return T_MINUS;
            case '*':
                cont = true;
                second('=', T_MULTEQ);
                return T_MULT;
            case '%':
                cont = true;
                second('=', T_MODEQ);
                return T_MOD;

            case '<':
                cont = true;
                second('=', T_LTEQ);
                secondb('<', T_ASL, second('=', T_ASLEQ));
                return T_LT;
            case '=':
                cont = true;
                second('=', T_EQ);
                return T_ASSIGN;
            case '!':
                cont = true;
                second('=', T_NEQ);
                Report("use \"not\" instead of !");
                return T_NOT;
            case '>':
                cont = true;
                if (single_gt) return T_GT;
                second('=', T_GTEQ);
                secondb('>', T_ASR, second('=', T_ASREQ));
                return T_GT;

            case '&':
                cont = true;
                second('=', T_ANDEQ);
                secondb('&', T_AND, Report("use \"and\" instead of &&"));
                return T_BITAND;
            case '|':
                cont = true;
                second('=', T_OREQ);
                secondb('|', T_OR, Report("use \"or\" instead of ||"));
                return T_BITOR;
            case '^':
                cont = true;
                second('=', T_XOREQ);
                return T_XOR;
            case '~':
                cont = true;
                return T_NEG;

            case '?': return T_QUESTIONMARK;

            case ':':
                cont = true;
                if (*p == ':') {
                    p++;
                    return T_TYPEIN;
                };
                cont = false;
                return T_COLON;

            case '/':
                cont = true;
                second('=', T_DIVEQ);
                cont = false;
                if (*p == '/') {
                    whitespacebefore++;
                    while (*p != '\n' && *p != '\0') p++;
                    break;
                } else if (*p == '*') {
                    whitespacebefore++;
                    for (;;) {
                        p++;
                        if (*p == '\0') {
                            Report("end of file in multi-line comment");
                            break;
                        }
                        if (*p == '\n') tokline++;
                        if (*p == '*' && *(p + 1) == '/') { p += 2; break; }
                    }
                    linestart = p;  // not entirely correct, but best we can do
                    break;
                } else {
                    cont = true;
                    return T_DIV;
                }

            #undef second
            #undef secondb

            case '\"':
            case '\'':
                return StringConstant(c == '\'', false);

            default: {

                if (IsIdentStart(c)) {
                    while (IsIdentCont(*p)) p++;
                    sattr = string_view(tokenstart, p - tokenstart);
                    switch (sattr[0]) {
                        case 'a':
                            if (sattr == TName(T_AND)) { cont = true; return T_AND; }
                            if (sattr == TName(T_ASSERT)) return T_ASSERT;
                            if (sattr == TName(T_ANYTYPE)) return T_ANYTYPE;
                            if (sattr == TName(T_ATTRIBUTE)) return T_ATTRIBUTE;
                            if (sattr == TName(T_ABSTRACT)) return T_ABSTRACT;
                            break;
                        case 'b':
                            if (sattr == TName(T_BREAK)) return T_BREAK;
                            break;
                        case 'c':
                            if (sattr == TName(T_CLASS)) return T_CLASS;
                            if (sattr == TName(T_CASE)) return T_CASE;
                            if (sattr == TName(T_CONSTRUCTOR)) return T_CONSTRUCTOR;
                            if (sattr == TName(T_CONTINUE)) return T_CONTINUE;
                            if (sattr == TName(T_CONSTTYPE)) return T_CONSTTYPE;
                            break;
                        case 'd':
                            if (sattr == TName(T_FUN)) return T_FUN;
                            if (sattr == TName(T_DEFAULT)) return T_DEFAULT;
                            if (sattr == TName(T_DEFER)) return T_DEFER;
                            break;
                        case 'e':
                            if (sattr == TName(T_ELSE)) return T_ELSE;
                            if (sattr == TName(T_ELIF)) return T_ELIF;
                            if (sattr == TName(T_ENUM)) return T_ENUM;
                            if (sattr == TName(T_ENUM_FLAGS)) return T_ENUM_FLAGS;
                            if (sattr == TName(T_EXTERN)) return T_EXTERN;
                            break;
                        case 'f':
                            if (sattr == TName(T_FLOATTYPE)) return T_FLOATTYPE;
                            if (sattr == TName(T_FOR)) return T_FOR;
                            if (sattr == TName(T_LAMBDA)) return T_LAMBDA;
                            if (sattr == TName(T_FROM)) return T_FROM;
                            break;
                        case 'g':
                            if (sattr == TName(T_GUARD)) return T_GUARD;
                            break;
                        case 'i':
                            if (sattr == TName(T_INTTYPE)) return T_INTTYPE;
                            if (sattr == TName(T_IF)) return T_IF;
                            if (sattr == TName(T_INCLUDE)) return T_INCLUDE;
                            if (sattr == TName(T_IS)) return T_IS;
                            if (sattr == "inf" || sattr == "infinity") return Float();
                            break;
                        case 'l':
                            if (sattr == TName(T_CONST)) return T_CONST;
                            break;
                        case 'm':
                            if (sattr == TName(T_MEMBER)) return T_MEMBER;
                            if (sattr == TName(T_MEMBER_FRAME)) return T_MEMBER_FRAME;
                            break;
                        case 'n':
                            if (sattr == TName(T_NIL)) return T_NIL;
                            if (sattr == TName(T_NOT)) return T_NOT;
                            if (sattr == TName(T_NAMESPACE)) return T_NAMESPACE;
                            if (sattr == "nan") return Float();
                            if (sattr == TName(T_PREFERFREE)) return T_PREFERFREE;
                            break;
                        case 'o':
                            if (sattr == TName(T_OR)) { cont = true; return T_OR; }
                            if (sattr == TName(T_OPERATOR)) { cont = true; return T_OPERATOR; }
                            if (sattr == TName(T_OUT_OF_RANGE)) return T_OUT_OF_RANGE;
                            break;
                        case 'p':
                            if (sattr == TName(T_PROGRAM)) return T_PROGRAM;
                            if (sattr == TName(T_PRIVATE)) return T_PRIVATE;
                            if (sattr == TName(T_PAKFILE)) return T_PAKFILE;
                            break;
                        case 'r':
                            if (sattr == TName(T_RETURN)) return T_RETURN;
                            if (sattr == TName(T_RESOURCE)) return T_RESOURCE;
                            break;
                        case 's':
                            if (sattr == TName(T_STRUCT)) return T_STRUCT;
                            if (sattr == TName(T_STRTYPE)) return T_STRTYPE;
                            if (sattr == TName(T_SWITCH)) return T_SWITCH;
                            if (sattr == TName(T_SUPER)) return T_SUPER;
                            if (sattr == TName(T_STATIC)) return T_STATIC;
                            if (sattr == TName(T_STATIC_FRAME)) return T_STATIC_FRAME;
                            break;
                        case 't':
                            if (sattr == TName(T_TYPEOF)) return T_TYPEOF;
                            if (sattr == TName(T_TYPEIDTYPE)) return T_TYPEIDTYPE;
                            break;
                        case 'u':
                            if (sattr == TName(T_UNION)) return T_UNION;
                            break;
                        case 'v':
                            if (sattr == TName(T_VOIDTYPE)) return T_VOIDTYPE;
                            if (sattr == TName(T_VAR)) return T_VAR;
                            break;
                        case 'w':
                            if (sattr == TName(T_WHILE)) return T_WHILE;
                            break;
                    }
                    return T_IDENT;
                }
                bool isfloat = c == '.' && *p != '.';
                if (IsDigit(c) || (isfloat && IsDigit(*p))) {
                    std::errc ec;
                    if (c == '0' && (*p == 'x' || *p == 'X')) {
                        p++;
                        ScanDigits(IsXDigit);
                        sattr = string_view(tokenstart, p - tokenstart);
                        // Note: unsigned, we allow hex constants to poke into the sign bit.
                        ival = parse_int<uint64_t>(StripSeparators(sattr).substr(2), 16, &ec);
                        if (ec == std::errc::result_out_of_range) Report("hex constant overflow");
                        else if (ec != std::errc()) Report("hex constant has no digits");
                        return T_INT;
                    } else {
                        ScanDigits(IsDigit);
                        if (!isfloat && *p == '.' && *(p + 1) != '.' && !IsIdentStart(*(p + 1))) {
                            p++;
                            isfloat = true;
                            ScanDigits(IsDigit);
                        }
                        // An `e` with a letter after it starts a name or keyword instead, like
                        // in `if a: 1else: 2`.
                        if ((*p == 'e' || *p == 'E') && !IsAlpha(*(p + 1))) {
                            isfloat = true;
                            p++;
                            if (*p == '+' || *p == '-') p++;
                            if (!IsDigit(*p)) Report("float exponent has no digits");
                            ScanDigits(IsDigit);
                        }
                        sattr = string_view(tokenstart, p - tokenstart);
                        if (isfloat) {
                            return Float();
                        } else {
                            ival = parse_int<int64_t>(StripSeparators(sattr), 10, &ec);
                            if (ec != std::errc()) Report("int constant overflow");
                            return T_INT;
                        }
                    }
                }
                if (c == '.') {
                    if (*p == '.') { p++; return T_DOTDOT; }
                    islf = false;  // Support "builder" APIs.
                    return T_DOT;
                }
                auto u = (uint8_t)c;
                auto tok = u < ' ' || u >= 127
                    ? cat("[ascii ", int(u), "]")
                    : cat("\'", string(1, c), "\'");
                Report("illegal token: " + tok);
                break;
            }
        }
    }

    // Scans the rest of a run of digits, whose first may have been scanned already. A `_` is
    // part of the run, but only allowed between two of its digits.
    void ScanDigits(bool (*is_digit)(char)) {
        for (; is_digit(*p) || *p == '_'; p++) {
            if (*p == '_' && (!is_digit(p[-1]) || !is_digit(p[1])))
                Report("`_` in a number must be between two digits");
        }
    }

    static string StripSeparators(string_view number) {
        string digits;
        for (auto c : number) if (c != '_') digits += c;
        return digits;
    }

    TType Float() {
        fval = parse_float<double>(StripSeparators(sattr), nullptr);
        return T_FLOAT;
    }

    TType CharConstant() {
        if (sval.size() > 8) Report("character constant too long");
        ival = 0;
        for (auto c : sval) ival = (ival << 8) + (unsigned char)c;
        return T_INT;
    }

    TType StringConstant(bool character_constant, bool interp) {
        sval.clear();
        auto start = p - 1;
        char c = 0;
        // Check if its a multi-line constant.
        if (!interp && !character_constant && p[0] == '\"' && p[1] == '\"') {
            p += 2;
            if (*p == '\r') p++;
            if (*p == '\n') {
                p++;
                tokline++;
            }
            // Check amount of spaces on first line, as we'll skip that on each line.
            int spaces = 0;
            while (*p == ' ') {
                spaces++;
                p++;
            }
            for (;;) {
                switch (c = *p++) {
                    case '\0':
                        p--;
                        Report("end of file found in multi-line string constant");
                        sattr = string_view(start, p - start);
                        return T_STR;
                    case '\r':
                        break;
                    case '\"':
                        if (p[0] == '\"' && p[1] == '\"') {
                            p += 2;
                            sattr = string_view(start, p - start);
                            return T_STR;
                        }
                        sval += c;
                        break;
                    case '\n': {
                        tokline++;
                        sval += c;
                        // Skip initial spaces.
                        auto start = p;
                        while (p - start < spaces && *p == ' ') p++;
                        break;
                    }
                    default:
                        sval += c;
                        break;
                }
            }
        }
        // Regular string or character constant.
        for(;;) switch (c = *p++) {
            case 0:
            case '\r':
            case '\n':
                p--;
                Report("end of line found in string constant");
                // What there is of it, as if it was closed here.
                sattr = string_view(start, p - start);
                if (character_constant) return CharConstant();
                return interp ? T_STR_INT_END : T_STR;
            case '\'':
                if (!character_constant) {
                    Report("\' should be prefixed with a \\ in a string constant");
                    sval += c;
                    break;
                }
                sattr = string_view(start, p - start);
                return CharConstant();
            case '\"':
                if (character_constant) {
                    Report("\" should be prefixed with a \\ in a character constant");
                    sval += c;
                    break;
                }
                sattr = string_view(start, p - start);
                return interp ? T_STR_INT_END : T_STR;
            case '\\': {
                auto HexDigit = [](char c) -> char {
                    if (IsDigit(c)) return c - '0';
                    assert(IsXDigit(c));
                    return c - (c < 'a' ? 'A' : 'a') + 10;
                };
                switch (c = *p++) {
                    case 0:
                    case '\r':
                    case '\n':
                        // Nothing to escape: the constant ends here unclosed, which is for
                        // the loop to find, the end of the source included.
                        p--;
                        continue;
                    case 'n': c = '\n'; break;
                    case 't': c = '\t'; break;
                    case 'r': c = '\r'; break;
                    case '0':
                        // `\033` is an octal code in other languages, so is not taken to be a
                        // zero byte and the characters `33`.
                        if (IsDigit(*p))
                            Report("illegal octal escape code in string constant, use \\x");
                        c = '\0';
                        break;
                    case '\\':
                    case '\"':
                    case '\'':
                    case '{':
                    case '}':
                        break;
                    case 'x':
                        if (!IsXDigit(*p) || !IsXDigit(p[1])) {
                            Report("illegal hexadecimal escape code in string constant");
                            break;
                        }
                        c = HexDigit(*p++) << 4;
                        c |= HexDigit(*p++);
                        break;
                    case 'u': {
                        if (!IsXDigit(*p) || !IsXDigit(p[1]) || !IsXDigit(p[2]) || !IsXDigit(p[3])) {
                            Report("illegal unicode escape code in string constant");
                            break;
                        }
                        int i = HexDigit(*p++) << 12;
                        i |= HexDigit(*p++) << 8;
                        i |= HexDigit(*p++) << 4;
                        i |= HexDigit(*p++);
                        char buf[7];
                        sval.append(buf, ToUTF8(i, buf));
                        continue;
                    }
                    default:
                        Report("unknown control code in string constant");
                };
                sval += c;
                break;
            }
            case '{':
                if (!do_string_interpolation || character_constant) {
                    sval += c;
                } else if (*p == '{') {  // Escaped.
                    sval += c;
                    p++;
                } else if (*p == '\"') {
                    // Special purpose error for the common case of "{".
                    Report("{ in string constant must be escaped as {{");
                    sval += c;
                } else {
                    sattr = string_view(start, p - start);
                    bracketstack.push_back({ T_STR_INT_START, T_STR_INT_END });
                    return interp ? T_STR_INT_MIDDLE : T_STR_INT_START;
                }
                break;
            case '}':
                if (!do_string_interpolation || character_constant) {
                    sval += c;
                } else if (*p == '}') {  // Escaped.
                    sval += c;
                    p++;
                } else {
                    Report("} in string constant must be escaped as }}");
                    sval += c;
                }
                break;
            default:
                // Allow UTF-8 chars.
                if ((uint8_t)c < ' ' || (uint8_t)c == 127)
                    Report("unprintable character in string constant");
                sval += c;
        };
    };

    string_view TokStr(TType t) {
        return TName(t);
    }

    string_view TokStr() {
        switch (token) {
            case T_IDENT:
            case T_FLOAT:
            case T_INT:
            case T_STR:
                return sattr;
            default:
                return TName(token);
        }
    }

    string Location(const Line &ln) {
        return cat(filenames[ln.fileidx].first, "(", ln.line, ")");
    }

    string FormatError(string_view msg, const Line *ln) {
        auto err = Location(ln ? *ln : *this) + ": error: " + msg;
        if (!ln) {
            auto begin = prevtokenstart;
            auto end = prevtokenend;
            while (begin > source.get()->c_str() && *(begin - 1) != '\n') begin--;
            while (*end && *end != '\n' && *end != '\r') end++;
            if (end - begin > 0) {
                append(err, "\nin: ", string_view(begin, end - begin));
                if (prevtokenend - prevtokenstart > 0) {
                    append(err, "\nat: ");
                    for (; begin < prevtokenstart; begin++) err.push_back(' ');
                    for (; begin < prevtokenend; begin++) err.push_back('^');
                }
            }
        }
        return err;
    }

    // A fatal error, by throwing. Not used by the compiler, which recovers from all of its
    // errors (see Report); this is for the runtime's use of the lexer, see lobsterreader.cpp.
    [[noreturn]] void Error(string_view msg, const Line *ln = nullptr) {
        num_errors++;
        auto err = FormatError(msg, ln);
        if (!errors.empty()) err = errors + "\n" + err;
        THROW_OR_ABORT(err);
    }

    // An error compilation recovers from, see Parser::Error and TypeChecker::Error: it is
    // collected in `errors` (the first max_errors of them, the rest are only counted), and
    // the pass carries on to its end, where compilation stops when there were any (see
    // Compile). An error about the current token (no `ln`) is dropped when the last one
    // reported was too: it is almost certainly a consequence of that one rather than an
    // error of its own, like each construct enclosing a bad token expecting something else
    // in its place. The same error at the same location is reported once, since a function
    // gets typechecked once per specialization.
    void Report(string_view msg, const Line *ln = nullptr) {
        if (!ln && token_count == last_error_token) return;
        last_error_token = token_count;
        auto err = FormatError(msg, ln);
        if (!reported_errors.insert(err.substr(0, err.find('\n'))).second) return;
        if (num_errors == max_errors) errors += "\n(max errors reached, --errors to see more)";
        if (++num_errors > max_errors) return;
        if (!errors.empty()) errors += "\n";
        errors += err;
    }

    // Makes Report() treat the current token as one an error was already reported at, for
    // after the parser skipped tokens to recover from an error: whatever it stopped at is
    // not what the error was about.
    void SuppressErrorsHere() { last_error_token = token_count; }

    std::set<string> all_warnings;
    // If set, warnings are appended to this, one per line, instead of logged.
    string *collected_warnings = nullptr;
    void Warn(string_view msg, const Line *ln = nullptr) {
        // Once there are errors, warnings are likely about what those left behind.
        if (num_errors) return;
        auto warning = Location(ln ? *ln : *this) + ": warning: " + msg;
        auto [_it, was_inserted] = all_warnings.insert(warning);
        if (!was_inserted) return;
        if (collected_warnings) append(*collected_warnings, warning, "\n");
        else LOG_WARN(warning);
    }
};

}  // namespace lobster

#endif  // LOBSTER_LEX
