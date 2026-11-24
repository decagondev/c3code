#include <stdlib.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    int list = 0, close = 0;
    if (argc >= 3 && !strcmp(argv[1], "pr") && !strcmp(argv[2], "list")) {   /* pull requests (FAKE_GH_LOG: record calls) */
        printf("[{\"number\":7,\"title\":\"Make the port configurable\",\"author\":{\"login\":\"dana\"},\"headRefName\":\"port-env\",\"isDraft\":false,"
               "\"reviewDecision\":\"CHANGES_REQUESTED\",\"url\":\"https://github.com/me/app/pull/7\"},"
               "{\"number\":9,\"title\":\"Add a health check\",\"author\":{\"login\":\"lee\"},\"headRefName\":\"health\",\"isDraft\":true,"
               "\"reviewDecision\":\"\",\"url\":\"https://github.com/me/app/pull/9\"}]\n");
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "pr") && !strcmp(argv[2], "view")) {
        printf("{\"number\":%s,\"title\":\"Make the port configurable\",\"body\":\"Reads PORT from the environment.\",\"url\":\"https://github.com/me/app/pull/7\","
               "\"comments\":[{\"author\":{\"login\":\"sam\"},\"body\":\"Please add a test for a bad PORT.\"}],"
               "\"reviews\":[{\"author\":{\"login\":\"sam\"},\"state\":\"CHANGES_REQUESTED\",\"body\":\"Close, a couple of things.\"}]}\n", argv[3]);
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "pr") && !strcmp(argv[2], "diff")) {
        printf("diff --git a/app.js b/app.js\n--- a/app.js\n+++ b/app.js\n@@ -1,2 +1,2 @@\n-const port = 3000;\n+const port = Number(process.env.PORT) || 3000;\n module.exports = port;\n");
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "pr") && !strcmp(argv[2], "checkout")) {
        const char *lg = getenv("FAKE_GH_LOG");
        FILE *f = lg ? fopen(lg, "a") : NULL;
        if (f) { fprintf(f, "checkout %s\n", argv[3]); fclose(f); }
        printf("Switched to branch 'port-env'\n");
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "api") && strstr(argv[2], "/pulls/") && strstr(argv[2], "/comments")) {
        printf("[{\"path\":\"app.js\",\"line\":1,\"body\":\"Number() of a bad value is NaN: reject it.\",\"user\":{\"login\":\"sam\"}}]\n");
        return 0;
    }
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "list")) list = 1; if (!strcmp(argv[i], "close")) close = 1; }
    if (list) { printf("[{\"number\":12,\"title\":\"Login fails with an empty password\",\"body\":\"Steps: submit the form with no password.\",\"url\":\"https://github.com/me/app/issues/12\"},"
                       "{\"number\":15,\"title\":\"Server crashes when PORT is not a number\",\"body\":\"PORT=abc npm start\",\"url\":\"https://github.com/me/app/issues/15\"}]\n"); return 0; }
    FILE *f = fopen("C:\\c3\\gh_log.txt", "a");
    if (f) { for (int i = 1; i < argc; i++) fprintf(f, "%s ", argv[i]); fprintf(f, "\n"); fclose(f); }
    if (close) printf("Closed issue\n");
    int icreate = 0;
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "issue") && !strcmp(argv[i + 1], "create")) icreate = 1;
    if (icreate) { printf("https://github.com/me/app/issues/99\n"); return 0; }
    int checks = 0, runview = 0;
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "checks")) checks = 1; if (!strcmp(argv[i], "--log-failed")) runview = 1; }
    if (checks) {   /* FAKE_GH_CI=fail: one failing check */
        const char *ci = getenv("FAKE_GH_CI");
        int fail = ci && !strcmp(ci, "fail");
        if (ci && !strcmp(ci, "fail_then_pass")) {   /* the first check fails, later ones pass (a counter in the folder) */
            FILE *cf = fopen("fake_gh_ci_count.txt", "r"); int n = 0; if (cf) { if (fscanf(cf, "%d", &n) != 1) n = 0; fclose(cf); }
            cf = fopen("fake_gh_ci_count.txt", "w"); if (cf) { fprintf(cf, "%d", n + 1); fclose(cf); }
            fail = n == 0;
        }
        printf("[{\"name\":\"lint\",\"state\":\"SUCCESS\",\"bucket\":\"pass\",\"link\":\"https://github.com/me/app/actions/runs/700/job/1\"},"
               "{\"name\":\"build\",\"state\":\"%s\",\"bucket\":\"%s\",\"link\":\"https://github.com/me/app/actions/runs/701/job/2\"}]\n",
               fail ? "FAILURE" : "SUCCESS", fail ? "fail" : "pass");
        return fail ? 1 : 0;
    }
    int merge = 0;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "merge")) merge = 1;
    if (merge) { FILE *lf = fopen("fake_gh_log.txt", "a"); if (lf) { fputs("pr merge\n", lf); fclose(lf); } printf("Merged pull request #12\n"); return 0; }
    if (runview) { printf("build\tRun npm test\tsrc/app.test.js: expected 3000, got NaN\nbuild\tRun npm test\t1 failing\n"); return 0; }
    return 0;
}
