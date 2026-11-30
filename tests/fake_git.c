/* Stand-in for git.exe: canned output for c3code's git features.
 * status/diff/rev-parse/ls-files; `diff --numstat` prints numstat.txt and `ls-files --others` prints
 * untracked.txt from the working folder (so a test can "change files" mid-turn); `ls-files --cached`
 * prints files.txt (the project's files for @-mentions). */
#include <stdio.h>
#include <string.h>
#include <windows.h>
static void cat(const char *f) { FILE *in = fopen(f, "rb"); if (!in) return; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, in))) fwrite(b, 1, n, stdout); fclose(in); }
int main(int argc, char **argv) {
    FILE *lf = fopen("fake_git_log.txt", "a");
    if (lf) { fprintf(lf, "%s\n", GetCommandLineA()); fclose(lf); }
    int numstat = 0, others = 0, cached = 0, porcelain = 0;
    for (int i = 1; i < argc; i++) {
        if (strstr(argv[i], "numstat")) numstat = 1;
        if (!strcmp(argv[i], "--others")) others = 1;
        if (!strcmp(argv[i], "--cached")) cached = 1;
        if (strstr(argv[i], "porcelain")) porcelain = 1;
    }
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "rev-parse")) {   /* a folder with no_git_here in it isn't a repository (roadmap 76's tests) */
            FILE *ng = fopen("no_git_here", "rb");
            if (ng) { fclose(ng); fprintf(stderr, "fatal: not a git repository (or any of the parent directories): .git\n"); return 128; }
            printf("0123456789abcdef0123456789abcdef01234567\n"); return 0;
        }
        if (!strcmp(argv[i], "ls-files")) {
            if (cached) { FILE *f = fopen("files.txt", "rb"); if (!f) return 1; fclose(f); cat("files.txt"); }
            else if (others) cat("untracked.txt");
            return 0;
        }
        if (!strcmp(argv[i], "status")) {
            if (porcelain) printf("## main...origin/main [ahead 1]\n M src/app.js\n?? notes.txt\n");
            else printf(" M src/app.js\n?? notes.txt\n");
            return 0;
        }
        if (!strcmp(argv[i], "diff")) {
            if (numstat) { cat("numstat.txt"); return 0; }
            printf("diff --git a/src/app.js b/src/app.js\nindex 1111111..2222222 100644\n--- a/src/app.js\n+++ b/src/app.js\n"
                   "@@ -1,3 +1,3 @@\n const express = require('express');\n-const port = 3000;\n+const port = process.env.PORT || 3100;\n app.listen(port);\n");
            return 0;
        }
    }
    return 1;
}
