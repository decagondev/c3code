/* c3code: work/spec_read.c. A project's spec: SPEC.md at the repository's top (or the folder, outside git). */
#include "app/c3.h"

BOOL spec_path(const wchar_t *folder, wchar_t *out)
{
    wchar_t top[MAX_PATH];
    if (!git_toplevel_w(folder, top)) wcsncpy(top, folder, MAX_PATH - 1), top[MAX_PATH - 1] = 0;
    _snwprintf(out, MAX_PATH - 1, L"%ls\\SPEC.md", top);
    out[MAX_PATH - 1] = 0;
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

BOOL spec_read(const wchar_t *folder, SpecInfo *s)   /* FALSE: there's no spec */
{
    wchar_t p[MAX_PATH];
    memset(s, 0, sizeof *s);
    if (!spec_path(folder, p)) return FALSE;
    char *md = read_file(p, NULL);
    if (!md) return FALSE;
    spec_parse(md, s);
    free(md);
    return TRUE;
}
