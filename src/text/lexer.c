/* c3code text: the syntax lexers (see lexer.h). Portable C: tokens go to a callback; drawing is highlight.c's job. */
#include "text/lexer.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static hl_emit_fn g_emit;
static void *g_ctx;
static void emit(const char *s, size_t n, Tok t) { g_emit(s, n, (int)t, g_ctx); }

static int ieq(const char *a, const char *b, size_t n)   /* case-insensitive, n bytes */
{
    for (size_t i = 0; i < n; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    return 1;
}

/* ---------- language table ---------- */

enum {
    F_PRE      = 1 << 0,   /* C preprocessor lines */
    F_BACKTICK = 1 << 1,   /* `template strings` (may span lines) */
    F_TRIPLE   = 1 << 2,   /* """ / ''' strings */
    F_CHARLIT  = 1 << 3,   /* '...' is a short char literal (avoids Rust lifetimes etc.) */
    F_VAR      = 1 << 4,   /* $vars */
    F_NOCASE   = 1 << 5,   /* keywords case-insensitive */
    F_KEYS     = 1 << 6,   /* "key": / key: coloured as keys */
    F_DASH     = 1 << 7,   /* identifiers may contain '-' */
    F_CAPTYPE  = 1 << 8,   /* Capitalised identifiers are types */
    F_AT       = 1 << 9,   /* @decorators / @rules */
    F_NOSQ     = 1 << 10,  /* single quote is not a string */
};

typedef struct {
    const char *names;      /* " alias alias " */
    const char *keywords;   /* " kw kw " */
    const char *types;
    const char *lc1, *lc2;  /* line comments */
    const char *bo, *bc;    /* block comment */
    unsigned flags;
} Lang;

#define C_KW " auto break case const continue default do else enum extern for goto if inline register restrict return sizeof static struct switch typedef union volatile while true false NULL nullptr "
#define C_TY " void char short int long float double signed unsigned bool size_t ssize_t uint8_t uint16_t uint32_t uint64_t int8_t int16_t int32_t int64_t uintptr_t FILE int DWORD HANDLE HWND LPARAM WPARAM wchar_t "
#define CPP_KW " class namespace template typename public private protected virtual override final new delete this using operator friend try catch throw noexcept constexpr consteval decltype mutable explicit static_cast dynamic_cast reinterpret_cast const_cast co_await co_return co_yield concept requires "
#define JS_KW " break case catch class const continue debugger default delete do else export extends finally for function if import in instanceof let new return super switch this throw try typeof var void while with yield async await of from as static get set true false null undefined "
#define TS_KW " interface type enum implements namespace declare readonly abstract private public protected keyof infer is satisfies "
#define JS_TY " Array Object String Number Boolean Promise Map Set Date RegExp Error JSON Math console window document process require module exports any unknown never string number boolean bigint symbol object "

static const Lang k_langs[] = {
    { " c h ", C_KW, C_TY, "//", NULL, "/*", "*/", F_PRE | F_CHARLIT },
    { " cpp c++ cc cxx hpp hh hxx ", C_KW CPP_KW, C_TY " string vector map unique_ptr shared_ptr std ", "//", NULL, "/*", "*/", F_PRE | F_CHARLIT | F_CAPTYPE },
    { " cs csharp c# ", " abstract as base break case catch checked class const continue default delegate do else enum event explicit extern finally fixed for foreach goto if implicit in interface internal is lock namespace new operator out override params private protected public readonly ref return sealed sizeof stackalloc static struct switch this throw try typeof unchecked unsafe using virtual volatile while var async await get set record init true false null ",
      " bool byte char decimal double float int long object sbyte short string uint ulong ushort void dynamic ", "//", NULL, "/*", "*/", F_PRE | F_CHARLIT | F_CAPTYPE | F_AT },
    { " java kotlin kt scala ", " abstract assert break case catch class continue default do else enum extends final finally for if implements import instanceof interface native new package private protected public return static super switch synchronized this throw throws try volatile while var val fun when object companion data sealed open override true false null ",
      " boolean byte char double float int long short void String Integer List Map ", "//", NULL, "/*", "*/", F_CHARLIT | F_CAPTYPE | F_AT },
    { " js javascript jsx mjs cjs node ", JS_KW, JS_TY, "//", NULL, "/*", "*/", F_BACKTICK | F_CAPTYPE | F_KEYS },
    { " ts typescript tsx ", JS_KW TS_KW, JS_TY, "//", NULL, "/*", "*/", F_BACKTICK | F_CAPTYPE | F_KEYS | F_AT },
    { " py python python3 ", " and as assert async await break class continue def del elif else except finally for from global if import in is lambda nonlocal not or pass raise return try while with yield match case True False None self ",
      " int float str bool list dict set tuple bytes object type print len range open isinstance super Exception ", "#", NULL, NULL, NULL, F_TRIPLE | F_CAPTYPE | F_AT | F_KEYS },
    { " rs rust ", " as async await break const continue crate dyn else enum extern fn for if impl in let loop match mod move mut pub ref return self Self static struct super trait type unsafe use where while true false ",
      " i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str String Vec Option Result Box Some None Ok Err ", "//", NULL, "/*", "*/", F_CHARLIT | F_CAPTYPE },
    { " go golang ", " break case chan const continue default defer else fallthrough for func go goto if import interface map package range return select struct switch type var true false nil ",
      " bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 uint32 uint64 uintptr any ", "//", NULL, "/*", "*/", F_BACKTICK | F_CHARLIT },
    { " json jsonc json5 ", " true false null ", "", "//", NULL, "/*", "*/", F_KEYS | F_NOSQ },
    { " sh bash zsh shell console fish ", " if then else elif fi for while until do done case esac in function return local export readonly unset shift exit break continue source alias ",
      " echo cd ls cat grep sed awk find mkdir rm cp mv chmod chown curl wget git npm npx node python pip make sudo apt brew claude ", "#", NULL, NULL, NULL, F_VAR | F_DASH },
    { " ps1 powershell pwsh ", " begin break catch class continue data do dynamicparam else elseif end exit filter finally for foreach from function if in param process return switch throw trap try until using var while ",
      "", "#", NULL, "<#", "#>", F_VAR | F_NOCASE | F_DASH },
    { " bat cmd batch ", " echo set if else goto call exit for in do not exist defined errorlevel off on setlocal endlocal ", "", "REM ", "::", NULL, NULL, F_NOCASE | F_VAR },
    { " sql mysql postgres postgresql sqlite ", " select from where insert into values update set delete create table drop alter add index primary key foreign references join left right inner outer on group by order having limit offset as and or not null is in like between distinct union all case when then else end returning with default unique constraint view if exists begin commit rollback ",
      " int integer bigint smallint text varchar char boolean date timestamp serial real float double numeric json jsonb uuid ", "--", NULL, "/*", "*/", F_NOCASE },
    { " css scss less ", " important inherit initial unset none auto ", "", "//", NULL, "/*", "*/", F_DASH | F_AT },
    { " yaml yml ", " true false null yes no on off ", "", "#", NULL, NULL, NULL, F_KEYS | F_DASH },
    { " toml ini cfg conf properties env dotenv ", " true false ", "", "#", ";", NULL, NULL, F_KEYS | F_DASH },
    { " lua ", " and break do else elseif end false for function goto if in local nil not or repeat return then true until while ", "", "--", NULL, "--[[", "]]", 0 },
    { " rb ruby ", " alias and begin break case class def defined? do else elsif end ensure false for if in module next nil not or redo rescue retry return self super then true undef unless until when while yield require attr_accessor ",
      "", "#", NULL, NULL, NULL, F_VAR | F_CAPTYPE },
    { " php ", " abstract and array as break case catch class clone const continue declare default do echo else elseif empty enddeclare endfor endforeach endif endswitch endwhile extends final finally fn for foreach function global if implements include instanceof interface isset list match namespace new or print private protected public readonly require return static switch throw trait try unset use var while yield true false null ",
      "", "//", "#", "/*", "*/", F_VAR | F_CAPTYPE },
    { " swift ", " associatedtype class deinit enum extension fileprivate func import init inout internal let open operator private protocol public rethrows static struct subscript typealias var break case continue default defer do else fallthrough for guard if in repeat return switch where while as catch is nil super self Self throw throws true false try async await ",
      " Int Double Float String Bool Character Array Dictionary Set Optional Any ", "//", NULL, "/*", "*/", F_CAPTYPE | F_AT },
    { " makefile make mk cmake dockerfile docker ", " ifeq ifneq ifdef ifndef else endif include define endef export FROM RUN CMD COPY ADD WORKDIR ENV EXPOSE ENTRYPOINT ARG USER VOLUME LABEL ",
      "", "#", NULL, NULL, NULL, F_VAR },
};
#define NUM_LANGS (sizeof k_langs / sizeof k_langs[0])

static int in_list(const char *list, const char *w, size_t n, int nocase)
{
    char buf[72];
    if (!list || !*list || n == 0 || n > 64) return 0;
    buf[0] = ' ';
    for (size_t i = 0; i < n; i++) buf[i + 1] = nocase ? (char)tolower((unsigned char)w[i]) : w[i];
    buf[n + 1] = ' ';
    buf[n + 2] = 0;
    if (!nocase) return strstr(list, buf) != NULL;
    /* case-insensitive: compare against a lowered copy of the list */
    static char lowered[4096];
    size_t L = strlen(list);
    if (L >= sizeof lowered) L = sizeof lowered - 1;
    for (size_t i = 0; i < L; i++) lowered[i] = (char)tolower((unsigned char)list[i]);
    lowered[L] = 0;
    return strstr(lowered, buf) != NULL;
}

static const Lang *find_lang(const char *name, size_t n)
{
    char buf[40];
    if (n == 0 || n > 32) return NULL;
    buf[0] = ' ';
    for (size_t i = 0; i < n; i++) buf[i + 1] = (char)tolower((unsigned char)name[i]);
    buf[n + 1] = ' ';
    buf[n + 2] = 0;
    for (size_t i = 0; i < NUM_LANGS; i++)
        if (strstr(k_langs[i].names, buf)) return &k_langs[i];
    return NULL;
}

static int starts(const char *s, size_t n, const char *p)
{
    size_t k = strlen(p);
    return p && k <= n && !memcmp(s, p, k);
}

static size_t skip_ws(const char *s, size_t n, size_t i)
{
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    return i;
}

static int is_ident_start(char c) { return isalpha((unsigned char)c) || c == '_'; }
static int is_ident(char c, unsigned f) { return isalnum((unsigned char)c) || c == '_' || ((f & F_DASH) && c == '-'); }

/* ---------- generic lexer ---------- */

static void lex_generic(const Lang *L, const char *s, size_t n)
{
    size_t i = 0;
    int bol = 1;          /* at beginning of line (ignoring indentation) */
    while (i < n) {
        char c = s[i];
        size_t j;

        if (c == '\n') { emit(s + i, 1, T_PLAIN); i++; bol = 1; continue; }
        if (c == ' ') { j = i; while (j < n && s[j] == ' ') j++; emit(s + i, j - i, T_PLAIN); i = j; continue; }

        if (!L) {  /* unknown language: plain text */
            j = i; while (j < n && s[j] != '\n') j++;
            emit(s + i, j - i, T_PLAIN); i = j; continue;
        }

        if (bol && c == '#' && (L->flags & F_PRE)) {
            j = i; while (j < n && s[j] != '\n') j++;
            emit(s + i, j - i, T_PRE); i = j; bol = 0; continue;
        }
        bol = 0;

        /* block comments */
        if (L->bo && starts(s + i, n - i, L->bo)) {
            const char *e = NULL;
            size_t bl = strlen(L->bo), cl = strlen(L->bc);
            for (j = i + bl; j + cl <= n; j++) if (!memcmp(s + j, L->bc, cl)) { e = s + j; break; }
            j = e ? (size_t)(e - s) + cl : n;
            emit(s + i, j - i, T_COMMENT); i = j; continue;
        }
        /* line comments; '#' only counts at line start or after whitespace */
        if ((L->lc1 && starts(s + i, n - i, L->lc1)) || (L->lc2 && starts(s + i, n - i, L->lc2))) {
            int hash = (c == '#');
            if (!hash || i == 0 || s[i - 1] == ' ' || s[i - 1] == '\t' || s[i - 1] == '\n') {
                j = i; while (j < n && s[j] != '\n') j++;
                emit(s + i, j - i, T_COMMENT); i = j; continue;
            }
        }
        /* strings */
        if (c == '"' || (c == '\'' && !(L->flags & F_NOSQ)) || (c == '`' && (L->flags & F_BACKTICK))) {
            int ok = 1;
            if ((L->flags & F_TRIPLE) && i + 2 < n && s[i + 1] == c && s[i + 2] == c) {
                for (j = i + 3; j + 2 < n; j++) if (s[j] == c && s[j + 1] == c && s[j + 2] == c) break;
                j = (j + 2 < n) ? j + 3 : n;
            } else {
                if (c == '\'' && (L->flags & F_CHARLIT)) {   /* 'a' or '\n' only */
                    size_t k = i + 1;
                    if (k < n && s[k] == '\\') k++;
                    while (k < n && k < i + 8 && s[k] != '\'' && s[k] != '\n') k++;
                    ok = (k < n && s[k] == '\'' && k <= i + 7);
                }
                j = i + 1;
                while (j < n && s[j] != c && (c == '`' || s[j] != '\n')) {
                    if (s[j] == '\\' && j + 1 < n) j++;
                    j++;
                }
                if (j < n && s[j] == c) j++;
            }
            if (ok) {
                Tok t = T_STR;
                if (L->flags & F_KEYS) { size_t k = skip_ws(s, n, j); if (k < n && s[k] == ':') t = T_KEY; }
                emit(s + i, j - i, t); i = j; continue;
            }
        }
        /* numbers */
        if (isdigit((unsigned char)c) || (c == '.' && i + 1 < n && isdigit((unsigned char)s[i + 1]))) {
            j = i + 1;
            while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '.' || s[j] == '_')) j++;
            emit(s + i, j - i, T_NUM); i = j; continue;
        }
        /* $variables */
        if (c == '$' && (L->flags & F_VAR) && i + 1 < n) {
            j = i + 1;
            if (s[j] == '{') { while (j < n && s[j] != '}' && s[j] != '\n') j++; if (j < n && s[j] == '}') j++; }
            else if (s[j] == '(' ) { j++; }
            else while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '_')) j++;
            if (j == i + 1 && j < n) j++;
            emit(s + i, j - i, T_VAR); i = j; continue;
        }
        /* %VAR% for batch */
        if (c == '%' && (L->flags & F_VAR) && (L->flags & F_NOCASE)) {
            j = i + 1; while (j < n && s[j] != '%' && s[j] != '\n' && s[j] != ' ') j++;
            if (j < n && s[j] == '%') { j++; emit(s + i, j - i, T_VAR); i = j; continue; }
        }
        /* @decorators */
        if (c == '@' && (L->flags & F_AT) && i + 1 < n && is_ident_start(s[i + 1])) {
            j = i + 1; while (j < n && is_ident(s[j], L->flags)) j++;
            emit(s + i, j - i, T_PRE); i = j; continue;
        }
        /* identifiers & keywords */
        if (is_ident_start(c) || ((L->flags & F_DASH) && c == '-' && i + 1 < n && isalpha((unsigned char)s[i + 1]) && (i == 0 || s[i - 1] == ' '))) {
            j = i + 1;
            while (j < n && is_ident(s[j], L->flags)) j++;
            size_t wl = j - i;
            int nocase = (L->flags & F_NOCASE) != 0;
            size_t k = skip_ws(s, n, j);
            Tok t = T_PLAIN;
            if ((L->flags & F_KEYS) && k < n && s[k] == ':' && (k + 1 >= n || s[k + 1] != ':')) t = T_KEY;
            else if (in_list(L->keywords, s + i, wl, nocase)) t = T_KW;
            else if (in_list(L->types, s + i, wl, nocase)) t = T_TYPE;
            else if (k < n && s[k] == '(') t = T_FUNC;
            else if ((L->flags & F_CAPTYPE) && isupper((unsigned char)c)) t = T_TYPE;
            else if (c == '-' && (L->flags & F_DASH)) t = T_ATTR;   /* --flags */
            emit(s + i, wl, t); i = j; continue;
        }
        /* anything else: one UTF-8 character */
        j = i + 1;
        while (j < n && ((unsigned char)s[j] & 0xC0) == 0x80) j++;
        emit(s + i, j - i, T_PLAIN);
        i = j;
    }
}

/* ---------- diff ---------- */

static void lex_diff(const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        size_t j = i;
        while (j < n && s[j] != '\n') j++;
        Tok t = T_PLAIN;
        if (j > i) {
            if (starts(s + i, j - i, "+++") || starts(s + i, j - i, "---")) t = T_COMMENT;
            else if (s[i] == '+') t = T_ADD;
            else if (s[i] == '-') t = T_DEL;
            else if (s[i] == '@') t = T_HUNK;
            else if (starts(s + i, j - i, "diff ") || starts(s + i, j - i, "index ")) t = T_COMMENT;
        }
        g_emit("", 0, t == T_ADD ? HL_ROW_ADD : t == T_DEL ? HL_ROW_DEL : HL_ROW_PLAIN, g_ctx);   /* whole row tinted */
        emit(s + i, j - i, t);
        if (j < n) emit(s + j, 1, T_PLAIN);   /* newline -> next line */
        i = j + 1;
    }
}

/* ---------- HTML / XML ---------- */

static void lex_markup(const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        size_t j;
        if (starts(s + i, n - i, "<!--")) {
            const char *e = NULL;
            for (j = i + 4; j + 3 <= n; j++) if (!memcmp(s + j, "-->", 3)) { e = s + j; break; }
            j = e ? (size_t)(e - s) + 3 : n;
            emit(s + i, j - i, T_COMMENT); i = j; continue;
        }
        if (s[i] == '<') {
            j = i + 1;
            if (j < n && (s[j] == '/' || s[j] == '!' || s[j] == '?')) j++;
            while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '-' || s[j] == ':' || s[j] == '_')) j++;
            emit(s + i, j - i, T_TAG); i = j;
            while (i < n && s[i] != '>') {     /* attributes */
                if (s[i] == '"' || s[i] == '\'') {
                    char q = s[i]; j = i + 1;
                    while (j < n && s[j] != q) j++;
                    if (j < n) j++;
                    emit(s + i, j - i, T_STR); i = j;
                } else if (isalpha((unsigned char)s[i])) {
                    j = i; while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '-' || s[j] == ':' || s[j] == '_')) j++;
                    emit(s + i, j - i, T_ATTR); i = j;
                } else if (s[i] == '/' || s[i] == '?') {
                    emit(s + i, 1, T_TAG); i++;
                } else {
                    j = i + 1; while (j < n && ((unsigned char)s[j] & 0xC0) == 0x80) j++;
                    emit(s + i, j - i, T_PLAIN); i = j;
                }
            }
            if (i < n) { emit(s + i, 1, T_TAG); i++; }
            continue;
        }
        j = i; while (j < n && s[j] != '<') j++;
        emit(s + i, j - i, T_PLAIN); i = j;
    }
}

/* ---------- entry points ---------- */

char *hl_expand_tabs(const char *s, size_t n, size_t *out_len)
{
    size_t tabs = 0;
    for (size_t i = 0; i < n; i++) if (s[i] == '\t') tabs++;
    char *d = malloc(n + tabs * 4 + 1);
    size_t k = 0;
    int col = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\t') { do { d[k++] = ' '; col++; } while (col % 4); }
        else if (s[i] == '\r') continue;
        else { d[k++] = s[i]; col = (s[i] == '\n') ? 0 : col + ((((unsigned char)s[i]) & 0xC0) != 0x80); }
    }
    d[k] = 0;
    *out_len = k;
    return d;
}

size_t hl_lang_len(const char *lang, size_t lang_len)   /* the first word of a fence's info string */
{
    size_t ll = 0;
    while (ll < lang_len && lang[ll] != ' ' && lang[ll] != '{' && lang[ll] != ',') ll++;
    return ll;
}

void hl_lex(const char *lang, size_t ll, const char *s, size_t n, hl_emit_fn fn, void *ctx)
{
    g_emit = fn;
    g_ctx = ctx;
    int is_diff = (ll == 4 && ieq(lang, "diff", 4)) || (ll == 5 && ieq(lang, "patch", 5));
    int is_markup = ll && !is_diff && (
        (ll == 4 && (ieq(lang, "html", 4) || ieq(lang, "xaml", 4))) ||
        (ll == 3 && (ieq(lang, "xml", 3) || ieq(lang, "svg", 3) || ieq(lang, "vue", 3))) ||
        (ll == 6 && ieq(lang, "svelte", 6)));
    if (is_diff) lex_diff(s, n);
    else if (is_markup) lex_markup(s, n);
    else lex_generic(find_lang(lang, ll), s, n);
}
