#include "app/c3.h"

/* c3code: providers/acp_catalog.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- ACP agents: per-provider catalogue of models, reasoning levels and modes ---------- */



AcpCatalog g_acp[PROV_COUNT];

const AcpChoice *acp_find(const AcpChoice *list, int n, const char *id)
{
    for (int i = 0; i < n; i++) if (!strcmp(list[i].id, id)) return &list[i];
    return NULL;
}



const wchar_t *k_sec_names[SEC_COUNT] = { L"PINNED", L"ACTIVE", L"IDLE", L"COMPLETED", L"STASHED", L"ARCHIVED" };



HWND g_output;
int  g_dpi = 96;
wchar_t g_mono_face[LF_FACESIZE] = L"Consolas";

HWND  g_hwnd, g_input, g_send, g_folder, g_browse, g_mode, g_start, g_sidebar, g_tabs, g_prov;
HWND  g_appr_allow, g_appr_always, g_appr_deny, g_model;
RECT  g_rc_approval;
int   g_notice_tid;
wchar_t g_flash[120];   /* short-lived status message about the app itself (no thread) */
DWORD g_flash_tick;
wchar_t g_notice[200];
DWORD g_notice_tick;
HWND  g_hot;
HFONT g_ui_font, g_ui_bold, g_small_font, g_small_bold, g_input_font, g_brand_font;
HBRUSH g_br_bg, g_br_panel;
HICON g_brand_icon;

RECT  g_rc_folder_panel, g_rc_composer, g_rc_status, g_rc_transcript;
int   g_sep_y, g_sidebar_w;

/* preferences (saved in index.json "settings") */
BOOL g_show_reasoning = TRUE;   /* reasoning summaries / thinking in transcripts */
BOOL g_notifications = TRUE;    /* desktop notifications when the window isn't focused */
int  g_hotkey = 1;              /* global hotkey preset (0 = off) */
BOOL g_sb_projects = TRUE;      /* sidebar grouped by project folder */
wchar_t g_proj_collapsed[64][MAX_PATH];   /* projects you collapsed (folder keys) */
int g_nproj_collapsed;
int g_qf;                       /* sidebar quick filter: 0 all, 1 needs you, 2 working, 3 unread */
BOOL g_focus_mode;              /* F11: no sidebar or tabs */
int g_lf;                       /* sidebar label filter (0 = any) */
BOOL g_undo_send = TRUE;        /* a few seconds to take a message back */
BOOL g_chime;                   /* a sound when a thread finishes or needs you */
const wchar_t *k_label_names[6] = { L"", L"Urgent", L"Review", L"Blocked", L"Idea", L"Waiting" };
const COLORREF k_label_colors[6] = { 0, RGB(229, 83, 75), RGB(230, 172, 60), RGB(165, 110, 235), RGB(80, 160, 240), RGB(140, 146, 160) };
int g_prev_tid;                 /* the thread before this one (Ctrl+`) */
HWND g_tip;                     /* hover tooltips */
wchar_t g_tip_text[600];
HWND g_tip_src;
int g_closed_ids[20], g_nclosed;   /* recently closed tabs, for Ctrl+Shift+T */
cJSON *g_allow;                 /* per-project allow list: { "<project key>": ["npm test", ...] } */
cJSON *g_backlog;               /* the board's backlog: [{ "id", "text", "folder" }] */
cJSON *g_projset;               /* per-project settings: { "<project key>": { setup, copy, after_turn, before_commit, webhook, quiet } } */
time_t g_away_since;            /* when c3code lost focus (0: you're here) */
time_t g_last_digest_since;
cJSON *g_packs;
cJSON *g_routing;               /* model routing: { "<provider>": { "quick": model, "deep": model } } */
cJSON *g_spend;                 /* today's spend per project: { "<key>": { "day": "2026-10-27", "usd": 1.2, "warned": 1 } } */
BOOL g_hotkey_failed;           /* another app owns it */
BOOL g_close_to_tray;           /* closing the window keeps c3code running in the tray */
BOOL g_quitting, g_tray_hint_shown;
wchar_t g_ui_face[LF_FACESIZE] = L"Segoe UI";   /* interface (and transcript text) font */
int  g_ui_scale = 100;          /* interface text size, percent */
BOOL g_mono_chosen;             /* the code font was picked in settings */
const struct k_hotkeys_s k_hotkeys[] = {
    { 0, 0, L"Off" },
    { MOD_CONTROL | MOD_ALT, VK_SPACE, L"Ctrl+Alt+Space" },
    { MOD_CONTROL | MOD_ALT, 'C', L"Ctrl+Alt+C" },
    { MOD_CONTROL | MOD_SHIFT, VK_SPACE, L"Ctrl+Shift+Space" },
    { MOD_ALT | MOD_SHIFT, 'C', L"Alt+Shift+C" },
};
const int g_n_hotkeys = (int)(sizeof k_hotkeys / sizeof k_hotkeys[0]);

int  g_zoom = 100;              /* transcript zoom, percent */
int  g_render_gen = 1;          /* bump to make every transcript re-render when next shown */
int  g_sidebar_pref = 268;      /* sidebar width at 96 dpi; drag its edge to change */
int  g_composer_pref;           /* message box height at 96 dpi you dragged it to (0 = grows with the text) */
int  g_composer_lines = 1;      /* wrapped lines in the message box, for auto-grow */
BOOL g_comp_dragging;
RECT g_win_rect;                /* saved normal-window rectangle (screen coords) */
wchar_t g_recent[10][MAX_PATH];  /* most recently used project folders */
int g_nrecent;
cJSON *g_folder_defs;            /* { "<folder, lowercased>": { provider, mode, model, effort, cyber } } */
BOOL g_win_saved, g_win_max;

HWND g_findbar;








BatchCore g_batch;









Recipe g_recipes[40];
int g_nrecipes;















HWND g_digwin, g_digedit;












































int g_pal_mode;   /* the palette: 0 commands and threads, 1 your past messages */








char *g_hist_all[260];
int g_nhist_all;




































HWND g_reviewwin;
int g_review_tid;






























const wchar_t *g_prompt_ok_label;   /* the prompt's OK button text (NULL: "Use model") */
BOOL g_prompt_secret;












int g_search_gen, g_search_done;










struct Thread *g_span_thread;   /* the thread being rendered (code-block spans go here) */
RECT g_rc_attach, g_chip_rc[6], g_chip_x[6], g_shchip_rc, g_shchip_x, g_offer_rc, g_offer_x, g_undo_rc;
RECT g_rc_git;   /* the branch pill inside the folder box */
RECT g_rc_allowrule;   /* "Always allow ... in this project" in the approval bar */
RECT g_rc_open;  /* the "open in…" button inside the folder box */
BOOL g_slash_suppress_tab;
HWND g_jump;   /* "↓ New output" */

long long g_event_ts;   /* time of the event being rendered (0: unknown) */
BOOL g_split;                   /* split view: two threads side by side */
struct Thread *g_split_a, *g_split_b;
RECT g_split_hdr[2], g_split_close;
BOOL g_hist_setting;   /* our own SetWindowText on the composer: not a user edit */
Thread *g_threads[MAX_THREADS];
int g_nthreads, g_next_id = 1;
Thread *g_tabs_list[MAX_THREADS];
int g_ntabs;
Thread *g_cur;
wchar_t g_data_dir[MAX_PATH];
BOOL g_loading;

int S(int px) { return MulDiv(px, g_dpi, 96); }
