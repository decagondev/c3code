/* c3code: features/rule_forget.c. A rule Claude Code keeps, forgotten (roadmap 83a): "Forget a rule Claude Code
 * keeps..." in the command palette asks Claude Code's rules (list_permission_rules, as 65's view does), then lists those
 * kept in a settings file (the user's, the project's, the project's local one), what each does and where it's kept;
 * one chosen is taken out of that file (work/settings_edit: the rest of the file as it was), and the rules are asked
 * again until Claude Code no longer lists it (it reads the file again within a second or two), and the thread says so.
 * Rules for this session only end with it; the rest are fixed: listed as such, not offered. */
#include "app/c3.h"
#include "ui/commands.h"
#include "work/settings_edit.h"
#include "cJSON.h"

static struct { char uid[40]; int stage; char beh[8], src[24], rule[700], file[1400]; int tries; } g_rf;   /* 1: asked, to list; 2: taken out, to see it gone */

static void rf_user_dir(char *out, size_t cap)   /* Claude Code's own folder: CLAUDE_CONFIG_DIR, or .claude in the user's */
{
    const wchar_t *c = _wgetenv(L"CLAUDE_CONFIG_DIR"), *h = _wgetenv(L"USERPROFILE");
    wchar_t w[MAX_PATH * 2];
    if (c && *c) _snwprintf(w, MAX_PATH * 2 - 1, L"%ls", c);
    else _snwprintf(w, MAX_PATH * 2 - 1, L"%ls\\.claude", h ? h : L"");
    w[MAX_PATH * 2 - 1] = 0;
    char *u = wide_to_utf8(w);
    snprintf(out, cap, "%s", u ? u : "");
    free(u);
}

static void CALLBACK rf_again(HWND h, UINT m, UINT_PTR id, DWORD now)
{
    (void)h; (void)m; (void)now;
    KillTimer(g_hwnd, id);
    Thread *t = g_rf.stage == 2 ? thread_by_uid(g_rf.uid) : NULL;
    if (!t || !t->session.agent.running || !turn_permissions(&t->tn)) g_rf.stage = 0;
}

static void rf_pick(Thread *t, const char *json)
{
    int session = 0, fixed = 0;
    char *kj = se_kept_rules(json, &session, &fixed), cwd[MAX_PATH * 3] = "";
    cJSON *kept = kj ? cJSON_Parse(kj) : NULL, *r;
    free(kj);
    se_original_cwd(json, cwd, sizeof cwd);
    int n = 0;
    HMENU m = CreatePopupMenu();
    cJSON_ArrayForEach(r, kept) {
        char line[1200];
        const char *b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "behavior"));
        snprintf(line, sizeof line, "%s: %s\t%s", !strcmp(b, "allow") ? "Allowed" : !strcmp(b, "ask") ? "Asks first" : "Never allowed",
                 cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "rule")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "where")));
        wchar_t *w = utf8_to_wide(line);
        AppendMenuW(m, MF_STRING, 1 + n++, w ? w : L"");
        free(w);
    }
    if (!n) {
        DestroyMenu(m);
        cJSON_Delete(kept);
        char msg[400];
        snprintf(msg, sizeof msg, "Claude Code keeps no rules in a settings file here%s%s.", session ? "; those for this session only end with it" : "",
                 fixed ? (session ? ", and the others are fixed" : "; the ones it has are fixed") : "");
        log_c3(t, "info", msg);
        return;
    }
    if (session || fixed) {
        wchar_t w[300];
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        if (session) { _snwprintf(w, 299, L"%d for this session only: they end with it", session); w[299] = 0; AppendMenuW(m, MF_STRING | MF_GRAYED, 0, w); }
        if (fixed) { _snwprintf(w, 299, L"%d fixed: set where c3code doesn't change them", fixed); w[299] = 0; AppendMenuW(m, MF_STRING | MF_GRAYED, 0, w); }
    }
    menu_test_dump(m);
    RECT rc;
    GetWindowRect(g_input, &rc);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, rc.left, rc.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    r = cmd >= 1 && cmd <= n ? cJSON_GetArrayItem(kept, cmd - 1) : NULL;
    const char *b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "behavior")), *src = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "source")),
               *rule = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "rule"));
    char user[MAX_PATH * 3], file[1400], why[400], msg[2400];
    rf_user_dir(user, sizeof user);
    if (!r || !se_settings_file(src, cwd[0] ? cwd : t->folder, user, file, sizeof file)) { cJSON_Delete(kept); return; }
    if (se_forget_rule(file, b, rule, why, sizeof why) != 1) {
        se_couldnt_words(msg, sizeof msg, rule, why, file);
        log_c3(t, "error", msg);
        cJSON_Delete(kept);
        return;
    }
    snprintf(g_rf.beh, sizeof g_rf.beh, "%s", b);
    snprintf(g_rf.src, sizeof g_rf.src, "%s", src);
    snprintf(g_rf.rule, sizeof g_rf.rule, "%s", rule);
    snprintf(g_rf.file, sizeof g_rf.file, "%s", file);
    snprintf(g_rf.uid, sizeof g_rf.uid, "%s", t->uid);
    cJSON_Delete(kept);
    g_rf.stage = 2;
    g_rf.tries = 0;
    SetTimer(g_hwnd, 0xF083, 1200, rf_again);   /* (Claude Code reads the file again within a second or two) */
}

static void rf_check(Thread *t, const char *json)
{
    int still = se_rule_listed(json, g_rf.beh, g_rf.src, g_rf.rule) == 1;
    if (still && ++g_rf.tries < 5) { SetTimer(g_hwnd, 0xF083, 1000, rf_again); return; }
    g_rf.stage = 0;
    char msg[3000];
    se_forgot_words(msg, sizeof msg, g_rf.beh, g_rf.src, g_rf.rule, g_rf.file, still);
    log_c3(t, still ? "error" : "info", msg);
}

/* features/perm_view.c's answer comes here first: 1 if it was this command's to take. */
int rule_forget_take(Thread *t, int ok, const char *json)
{
    if (!g_rf.stage || strcmp(t->uid, g_rf.uid)) return 0;
    int stage = g_rf.stage;
    if (stage == 1) g_rf.stage = 0;
    if (!ok || se_rule_listed(json, "", "", "") < 0) {
        char msg[600];
        g_rf.stage = 0;
        snprintf(msg, sizeof msg, "Claude Code couldn't say which rules it keeps (%.400s).", ok ? "its answer wasn't one c3code knows" : json ? json : "no answer");
        log_c3(t, "error", msg);
    } else if (stage == 1) rf_pick(t, json);
    else rf_check(t, json);
    return 1;
}

static BOOL when_forget(Thread *t) { return t && t->provider == PROV_CLAUDE; }
static void run_forget(Thread *t)
{
    snprintf(g_rf.uid, sizeof g_rf.uid, "%s", t->uid);
    g_rf.stage = 1;
    if (!t->session.agent.running || !turn_permissions(&t->tn)) {
        g_rf.stage = 0;
        log_c3(t, "info", "Claude Code's session isn't running: send a message first, then forget a rule.");
    }
}
CMD(k_cmd_rule_forget, 112, L"Forget a rule Claude Code keeps\x2026", L"the rules it keeps in a settings file: one chosen is taken out of it", NULL, NULL, NULL, when_forget, run_forget)
