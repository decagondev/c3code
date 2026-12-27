/* c3code: functions shared between modules. */
#ifndef C3_PROTOS_H
#define C3_PROTOS_H

BOOL cx_accepts(const CxModel *c, const char *program);
BOOL cx_any_accepts(const char *program);
const CxModel *cx_find(const char *model);
const CxModel *cx_default(void);
int mode_count(int prov);
const wchar_t *mode_name(int prov, int m);
const char *plan_mode_words(const char *mode);
int claude_mode_index(const char *id);   /* app/prelude.c: Claude Code's mode by name, its place in the picker, or -1 */   /* app/prelude.c (roadmap 40a): "acceptEdits" as "accept edits" */
const wchar_t *mode_desc(int prov, int m);
const AcpChoice *acp_find(const AcpChoice *list, int n, const char *id);
int S(int px);
wchar_t *utf8_to_wide_n(const char *s, int len);
wchar_t *utf8_to_wide(const char *s);
char *wide_to_utf8(const wchar_t *w);
void utf8_to_wbuf(const char *s, wchar_t *out, int cap);
char *xstrdup(const char *s);
const char *jstr(const cJSON *obj, const char *key);
void first_line(const char *s, char *out, size_t outsz, size_t max);
long long now_unix(void);
const wchar_t *path_basename(const wchar_t *p);
void rel_time(long long ts, wchar_t *out, int n);
const wchar_t *WT(const char *u);
void u8_set(char *dst, size_t cap, const char *src);
void wset(char *dst, size_t cap, const wchar_t *w);
void wsetf(char *dst, size_t cap, const wchar_t *fmt, ...);
void dark_init(void);
void dark_control(HWND h);
void dark_titlebar(HWND h);
BOOL font_exists(const wchar_t *face);
void out_begin(void);
void out_end(void);
void out_para_ex(int indent, int offset, int before, int after, int ntabs, const int *tabs);
void out_para(int indent, int before, int after);
int measure_twips(const char *utf8, size_t len, const Style *s);
int out_probe_twips(const char *utf8, size_t len, const Style *s);
int path_linkable(const char *s, size_t n);
void open_path(const Thread *t, const wchar_t *text);
void out_link_action(const char *text, const char *action, const Style *st);
long out_pos(void);
int out_width_twips(void);
void out_n(const char *utf8, size_t len, const Style *s);
void out(const char *utf8, const Style *s);
Section sidebar_section(const Thread *t);
Section thread_section(const Thread *t);
COLORREF thread_dot(const Thread *t);
Thread *thread_by_id(int id);
int tab_index(const Thread *t);
int count_running(void);
BOOL any_busy(void);
void invalidate_chrome(void);
void storage_init(void);
void thread_log_path(const Thread *t, wchar_t *out);
void thread_log_append(Thread *t, const char *line);
void save_index(void);
char *read_file(const wchar_t *path, size_t *len_out);
Thread *thread_alloc(void);
void load_index(void);
void remember_tool(Thread *t, const char *id, const char *name);
void buf_add(char **buf, size_t *len, size_t *cap, const char *s, size_t n);
void add_lines(char **buf, size_t *len, size_t *cap, const char *text, char prefix, int max_lines);
BOOL tool_result_summary(Thread *t, const cJSON *block, char *summary, size_t sz, BOOL *is_error_out);
void render_welcome(void);
void fmt_ts(long long ts, char *out, size_t n, BOOL full);
void out_header(const char *who, const Style *st, long long ts);
void span_add(Thread *t, long start, long end, int event, int kind, const char *code, size_t len);
void spans_clear(Thread *t);
void out_mark_code(const char *code, size_t len, long start, long end);
BOOL edit_at_bottom(HWND e);
void scroll_capture(Thread *t);
void scroll_to_cp(HWND e, long cp);
void scroll_restore(Thread *t);
void render_logged(Thread *t, const cJSON *j);
void draft_erase(Thread *t);
void draft_begin(Thread *t);
void draft_append(Thread *t, const char *s);
void draft_discard(Thread *t);
void draft_commit(Thread *t);
void stream_tick(void);
void thread_render_all(Thread *t);
void log_c3(Thread *t, const char *kind, const char *text);
BOOL agent_start(Thread *t);
void agent_stop(Thread *t);
void agent_kill_sync(Thread *t);
void clear_codex_state(Thread *t);
BOOL agent_write_line(Thread *t, const char *json);
void tray_remove(void);
void desktop_notify(Thread *t, const wchar_t *what, const char *detail);
void set_notice(Thread *t, const wchar_t *what);
void notify_done(Thread *t);
void usage_text(const Thread *t, wchar_t *out, int n, BOOL compact);
void on_live_line(Thread *t, const char *line);
int codex_request(Thread *t, const char *method, cJSON *params);
void emit_c3(Thread *t, cJSON *o);
cJSON *c3_event(const char *kind, const char *text);
const char *err_message(const cJSON *e);
const cJSON *jpath(const cJSON *o, const char *path);
void approval_answer(Thread *t, int choice);
void engine_approval_ui(void *thread, const TurnApproval *a);
extern void (*g_mcp_ask_show)(void *thread, const TurnAsk *q);   /* providers/claude_engine.c's hooks, set by features/mcp_ask_ui.c: an MCP server asks you (roadmap 38) */
extern void (*g_mcp_ask_gone)(void *thread);   /* providers/codex_engine.c: an engine agent waits for you */
void acp_respond(Thread *t, const cJSON *id, cJSON *result);
void acp_respond_error(Thread *t, const cJSON *id, int code, const char *message);
void acp_apply_choices(Thread *t);
void acp_thought_flush(Thread *t);
void acp_on_update(Thread *t, const cJSON *u);
void acp_on_response(Thread *t, int id, const cJSON *j);
void q_clear(Thread *t);
const cJSON *q_current(const Thread *t);
void q_send(Thread *t, cJSON *outcome);
void q_answer(Thread *t, const char **ids, int n);
const ProviderOps *provider_ops(int provider);
void q_button(Thread *t, int which);
void q_labels(const Thread *t, const wchar_t **a, const wchar_t **b, const wchar_t **c, wchar_t *buf1, wchar_t *buf2);
Thread *thread_new(const wchar_t *folder, int mode, int provider);
void thread_delete(Thread *t);
void thread_delete_ex(Thread *t, BOOL ask);
void thread_fork(Thread *t);
void try_with(Thread *t, int provider, const cJSON *user_event);
void thread_title_from(Thread *t, const char *text);
void tab_open(Thread *t);
void save_draft(Thread *t);
void thread_select(Thread *t);
void thread_new_and_select(void);
void maybe_release_edit(Thread *t);
void tab_close(Thread *t);
BOOL confirm_stop(Thread *t, const wchar_t *what);
void thread_set_flags(Thread *t, int stash, int archive);
char *ctx_join(const char *ctx, const char *cmd);
BOOL send_text(Thread *t, const char *text_in, const char *images, const char *context);
int thread_plain_level(Thread *t);
char *thread_last_reply(Thread *t);   /* its agent's words in its last turn (features/plain_check.c) */   /* the plain-language mode it's in (core/session.c) */
BOOL is_image_path(const wchar_t *p);
void update_attach_ui(void);
void attach_add(Thread *t, const wchar_t *path, int w, int h);
void attach_remove(Thread *t, int i);
BOOL paste_image(Thread *t);
char *base64_file(const char *path_utf8, size_t *raw_len, const char **media);
char *take_attachments(Thread *t);
char *console_to_utf8(const char *s);
void shell_run(Thread *t, const char *cmd);
void shell_ctx_clear(Thread *t);
void hist_add(Thread *t, const char *text);
void composer_set(const char *utf8);
BOOL hist_key(WPARAM vk);
void dispatch_queue(Thread *t);
void clear_queue(Thread *t);
void send_prompt(void);
void turn_finished(Thread *t);
void context_offer(Thread *t);   /* the "getting full" offer, after Claude Code's own measure comes (roadmap 85) */
void recent_add(const wchar_t *folder);
void folder_defaults_record(Thread *t);
BOOL folder_defaults_apply(Thread *t);
void set_thread_folder(Thread *t, const wchar_t *folder);
void show_browse_menu(void);
const char *stristr_a(const char *hay, const char *needle);
void show_acp_model_menu(Thread *t);
void show_mode_menu(void);
void show_provider_menu(void);
void set_provider(Thread *t, int pv);
void model_label(const Thread *t, wchar_t *out, int n);
BOOL prompt_text(const wchar_t *title, const wchar_t *hint, wchar_t *io, int cap);
void model_changed(Thread *t);
void mode_changed(Thread *t);   /* ui/model_menus.c (roadmap 57): saved; in place in a running session */
void show_model_menu(void);
void interrupt_turn(Thread *t);
void interrupt_watchdog(Thread *t);
void end_session(Thread *t);
void md_add(char **b, size_t *l, size_t *c, const char *s);
char *thread_to_markdown(Thread *t);
char *thread_to_markdown_range(Thread *t, int from, int to, BOOL header);
void export_thread(Thread *t);
void toggle_reasoning(void);
void thread_context_menu(Thread *t, POINT screen_pt, BOOL from_tab);
void fill_round(HDC dc, const RECT *r, COLORREF fill, COLORREF border, int radius);
void fill_rect(HDC dc, const RECT *r, COLORREF c);
void draw_dot(HDC dc, int cx, int cy, int r, COLORREF c, BOOL hollow);
void draw_chevron(HDC dc, int cx, int cy, int r, int dir, COLORREF c);
void draw_cross(HDC dc, int cx, int cy, int r, COLORREF c);
void draw_text(HDC dc, const wchar_t *s, RECT *r, HFONT f, COLORREF c, UINT flags);
void buffered_paint(HWND h, void (*fn)(HDC, RECT *));
void track_leave(HWND h);
void menu_register(const MenuItem *m);
int menu_append(HMENU m, MenuId id, const MenuCtx *c, UINT base, int lo, int hi);
BOOL menu_run(MenuId id, UINT cmd, UINT base, const MenuCtx *c);
void proj_key(const wchar_t *folder, wchar_t *key);
void proj_set_collapsed(const wchar_t *key, BOOL on);
int cmp_updated(const void *a, const void *b);
void begin_rename(Thread *t);
LRESULT CALLBACK sidebar_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK tabs_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
wchar_t *find_query(void);
void find_go(int dir, BOOL from_start);
void find_place(void);
void find_open(void);
void find_create(void);
void clipboard_set_utf8(const char *utf8);
char **log_lines(Thread *t, int *n, char **storage);
BOOL line_is_user(const char *l);
char *reply_text(char **v, int from, int to);
void transcript_menu(Thread *t, HWND edit, POINT screen);
char *run_capture(const wchar_t *cmdline, const wchar_t *cwd, size_t cap, DWORD ms, DWORD *exit_code);
char *run_capture_env(const wchar_t *cmdline, const wchar_t *cwd, size_t cap, DWORD ms, DWORD *exit_code, const wchar_t *extra_env);
BOOL find_git(wchar_t *out);
void git_refresh(Thread *t, BOOL force);
LRESULT CALLBACK diffedit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
void git_show_diff(Thread *t);
void git_menu(Thread *t, POINT pt);
void files_index(const wchar_t *folder);
void files_result(FileJob *j);
void prompts_path(wchar_t *out);
void prompts_load(void);
void slash_hide(void);
void slash_update(void);
BOOL slash_key(WPARAM vk);
void slash_create(void);
void jump_place(void);
void jump_update(void);
void jump_to_bottom(void);
void jump_message(int dir);
void usage_open(void);
LRESULT CALLBACK report_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
int selected_threads(Thread **out);
void clear_selection(void);
void bulk_menu(POINT pt);
void tidy_completed(int days);
void section_menu(int sec, POINT pt);
int count_lines_file(const wchar_t *folder, const char *rel);
void snap_begin(Thread *t);
void snap_end(Thread *t);
void snap_result(Snap *s);
void cmd_register(const Command *c);
void pal_add(int act, int arg, const wchar_t *label, const wchar_t *sub, const wchar_t *key);
void pal_open(void);
void make_ui_fonts(void);
void apply_fonts(void);
HMENU fonts_menu(void);
BOOL fonts_command(int cmd);
void hotkey_register(void);
void tray_ensure(void);
void show_main(void);
void hide_main(void);
void quit_app(void);
void tray_menu(void);
char *gitf(const wchar_t *cwd, DWORD *code, const wchar_t *env, const wchar_t *fmt, ...);
BOOL first_hash(const char *s, char *out);
BOOL git_toplevel_w(const wchar_t *folder, wchar_t *top);
BOOL ckpt_create(const wchar_t *folder, char *commit);
void list_lines(char *buf, char ***out, int *n);
void undo_to(Thread *t, const char *commit, BOOL is_redo);
void undo_restore(Thread *t, const char *commit, BOOL is_redo);
void undo_result(UndoJob *u);
void review_reload(void);
void review_open(Thread *t);
void worktree_pr(Thread *t);
void commit_result(CommitJob *j);
void commit_open(Thread *t);
void commit_open_with(Thread *t, const char *message);
void intent_ask_model(Thread *t, const char *phrase);
void pal_open_with(const char *query);
void project_menu(int pidx, POINT pt);
Thread *thread_by_uid(const char *uid);
void start_review(Thread *t, int provider, const char *ckpt);
/* features/findings.c */
struct RfReview;
char *findings_reply(Thread *t);
void findings_set(Thread *t, struct RfReview *r);
void findings_state(Thread *t, int i, int state);
void findings_sent(Thread *t);
void review_menu(Thread *t, const char *ckpt, POINT pt);
void send_review_back(Thread *rv);
Thread *worktree_thread(const wchar_t *folder, int provider, const wchar_t *name, BOOL quiet);
void worktree_new_ask(const wchar_t *folder, int provider);
void worktree_merge(Thread *t);
void worktree_discard(Thread *t);
void batch_pump(void);
void batch_board_open(void);
void batch_open(Thread *base);
BOOL split_ok(void);
void pane_rect(int k, RECT *r);
void split_show(void);
void split_open(Thread *a, Thread *b);
void split_close(void);
void split_toggle(void);
void split_paint(HDC dc);
BOOL compact_native(const Thread *t);
void codex_compact_now(Thread *t);
void compact_start(Thread *t);
void side_ask(Thread *t, const char *question);   /* a question on the side, to Claude Code (roadmap 87) */
void claude_status(Thread *t);   /* Claude Code's status, its own /status, said in the thread (roadmap 96) */
void claude_cd(Thread *t, const char *path);   /* Claude Code moved to another folder, its own /cd, and the thread with it (roadmap 97) */
void compact_choose(Thread *t, const char *choice);   /* where Claude Code compacts, for this thread (roadmap 86) */
void handoff_finish(Thread *t);
void proc_stop(BgProc *bp);
void proc_start(const wchar_t *folder, const char *cmd);
void procs_panel_open(void);
int procs_running(void);
void jump_needs_you(void);
void thread_new_like(Thread *t);
void reopen_closed_tab(void);
void allow_key(const Thread *t, char *out, size_t cap);
void allow_rule_for(const char *cmd, char *rule, size_t cap);
void allow_add(const Thread *t, const char *rule);
void allow_menu(Thread *t, POINT pt);
BOOL allow_auto(Thread *t);
char *fix_message(const cJSON *j);
void hist_build(void);
void history_open(void);
BOOL is_bookmarked(const Thread *t, int ev);
void bookmark_toggle(Thread *t, int ev);
void bookmarks_menu(Thread *t);
char *expand_placeholders(Thread *t, const char *body);
void resend_with(Thread *t, const char *model, const cJSON *user_event);
void cheatsheet_open(void);
void focus_toggle(void);
void prev_thread(void);
void tip_hover(HWND src, const wchar_t *text);
void tip_show_now(void);
void pending_send_flush(Thread *t);
void pending_send_undo(Thread *t);
void pending_send_tick(void);
void find_clear_highlights(void);
void find_highlight_all(void);
void chime(void);
Loop *loop_by_id(int id);
BOOL loop_active(const Loop *L);
void loop_finish(Loop *L, int state, const char *why);
void loop_turn_done(Thread *t);
void loop_check_result(LoopCheck *c);
void goal_ui_start(void);
void loop_tick(void);
void loop_pause_resume(Loop *L);
Loop *loop_start(int kind, const wchar_t *folder, int provider, const char *goal, const char *check, int max_iter, int stall_limit, BOOL fresh, BOOL worktree, const wchar_t *name);
void triage_collect(Loop *L, Thread *t);
void triage_results_open(Loop *L);
int triage_load(Loop *L, const char *text, const wchar_t *folder);
void board_open(void);
const char *projset_get(const Thread *t, const char *name);
void project_settings(Thread *t);
void cmdjob_start(Thread *t, int kind, const char *cmds, const char *copy, const wchar_t *from);
char *tail_lines(const char *s, int n);
void cmdjob_result(CmdJob *j);
void hooks_turn_end(Thread *t);
void inbox_open(void);
void digest_show(time_t since, BOOL automatic);
void away_changed(BOOL active);
const char *route_model(int provider, int role);
void route_apply(Thread *t, int role, const char *why);
void routing_dialog(void);
void cache_expiry_note(Thread *t);
void budget_check(Thread *t);
void insights_show(Thread *t);
void write_text_file(const wchar_t *path, const char *text);
void remember_rule(Thread *t, const char *seed);
void context_manager(Thread *t);
void sharpen_prompt(Thread *t);
void sharpen_tighten(Thread *t);   /* to the plain-language rules (features/plain_ui.c) */
void sharpen_done(Thread *sc);
void recipes_path(wchar_t *out);
void recipes_load(void);
void recipe_run(int i, Thread *base);
void board_import_issues(void);
void issue_close_offer(Thread *t);
char *edit_text_utf8(HWND e);
void loop_dialog(Thread *base, int kind);
void loop_board_open(void);
void open_project_in(Thread *t, int which);
void open_project_menu(Thread *t, POINT pt);
void taskbar_update(void);
void taskbar_init(void);
void search_start(void);
BOOL content_match(const Thread *t);
void open_search_hit(Thread *t);
void ui_events_init(void);
void set_window_title(void);
void update_controls(void);
void update_approval_ui(void);
void set_zoom(int z);
HWND create_transcript(void);
BOOL paste_files_or_image(void);
LRESULT CALLBACK button_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
void draw_button(const DRAWITEMSTRUCT *d);
HWND make(DWORD ex, const wchar_t *cls, const wchar_t *text, DWORD style, int id, HFONT font);
int font_height(HFONT f);
int composer_line_h(void);
void layout(void);
void drop_files(HDROP drop);
void drop_files_ex(HDROP drop, BOOL finish);

void offer_set(Thread *t, const wchar_t *label, void (*fn)(Thread *t), char *data);
void ci_check(Thread *t);
void worktree_discard_quiet(Thread *t);
void race_new(Thread *base);
void notes_suggest(Thread *t, BOOL quiet);
void notes_after_turn(Thread *t);
void notes_done(Thread *sc);
BOOL cli_handoff(void);
void cli_after_start(void);
BOOL cli_copydata(HWND hwnd, const COPYDATASTRUCT *cds);
void automations_start(void);
void projset_set(const Thread *t, const char *name, const char *value);
void commit_job_start(CommitJob *j);
void terminal_open(Thread *t);
void remote_autostart(void);
void report_show(const wchar_t *title, const char *md);
BOOL agent_exe_path(int provider, wchar_t *out);
void agent_cmdline8(const wchar_t *exe, const char *args, char *out, size_t cap);
void doctor_run(void);
void agent_signin(int provider);   /* features/agent_signin_ui.c (roadmap 52a): sign this agent in */
int agent_health_notice(wchar_t *out, size_t cap);
int agent_limits_notice(wchar_t *out, size_t cap, int *prov);   /* features/agent_limits_ui.c (roadmap 42a): a limit reached, not yet reset: 1, with what to say */
extern void (*g_limit_show)(void *thread, const AgentLimit *l, int say);   /* providers/claude_engine.c's hooks, set by features/agent_limits_ui.c (roadmap 42a) */
extern void (*g_retry_show)(void *thread, const char *line);
void engine_limit(void *c, const AgentLimit *l, int say);   /* the sinks' calls to them (providers/claude_engine.c) */
void engine_retry(void *c, const char *line);
extern void (*g_said_show)(void *thread, int kind, const char *text);   /* (roadmap 43a: set by features/agent_say_ui.c) */
void engine_said(void *c, int kind, const char *text);
const char *hist_last(Thread *t);   /* ui/history.c */
void engine_account(void *c, const char *words);
void engine_signin_hint(void *c, const char *text);
void engine_mcp_fix(void *c, const char *server, int ev, const char *text);
extern void (*g_mode_switch)(Thread *t);   /* core/folders.c; set by ui/model_menus.c (roadmap 57) */
int plan_usage_sync(int p, char *out, size_t cap);   /* features/plan_usage_ui.c (roadmap 58a): how much of the plan is used, asked of the agent; a background thread only */
extern void (*g_steer_failed)(void *thread, const char *text, const char *why);   /* providers/codex_engine.c; set by ui/history.c (roadmap 61a) */
extern void (*g_hooks_show)(void *thread, int codex, int ok, const char *json);   /* providers/claude_engine.c; set by features/hooks_view.c (roadmap 62a) */
extern void (*g_perms_show)(void *thread, int codex, int ok, const char *json);   /* providers/claude_engine.c; set by features/perm_view.c (roadmap 65a) */
void engine_perms(void *c, int codex, int ok, const char *json);
void engine_running(void *c, const RunNow *r);
void engine_changes(void *c, const TcSummary *s);
extern void (*g_codex_goal_show)(void *thread, const CgGoal *g, int changed);   /* providers/codex_engine.c; set by features/codex_goal_ui.c (roadmap 77a) */
extern void (*g_codex_goal_failed)(void *thread, const char *why);
extern void (*g_codex_agent_turn)(void *thread);   /* providers/claude_engine.c: both engines' (roadmap 76a) */
void engine_turn_ids(void *c, const char *session, const char *before, const char *prompt, const char *turn);   /* providers/claude_engine.c: both engines' (roadmap 67a) */
void engine_rewind_result(void *c, int ok, const char *why);
void menu_test_dump(HMENU m);   /* ui/model_menus.c: a menu as listed, for the tests (C3_TEST_MENU_DUMP) */
extern void (*g_skill_set_show)(void *thread, const char *name, int ok, int enabled, const char *why);   /* providers/codex_engine.c; set by features/skill_toggle.c (roadmap 70a) */
extern void (*g_rewind_result)(void *thread, int ok, const char *why);
extern void (*g_rewind_files_show)(void *thread, int dry, int ok, const char *json);   /* providers/claude_engine.c; set by features/rewind.c (roadmap 71a) */   /* set by features/rewind.c (roadmap 67a) */
void main_status_text(wchar_t *buf, int n);   /* ui/main_window.c: what the status line says (roadmap 66a) */   /* providers/claude_engine.c: both engines' sink.running (roadmap 66a) */   /* providers/claude_engine.c: both engines' sink.permissions */
extern void (*g_ext_import_show)(void *thread, int what, int ok, const char *json);   /* providers/codex_engine.c; set by features/ext_import_ui.c (roadmap 69a) */
extern void (*g_sandbox_show)(void *thread, int ws, const char *words);   /* providers/codex_engine.c; set by features/win_sandbox_ui.c (roadmap 64a) */
extern void (*g_side_show)(void *thread, int ok, const char *text);   /* providers/claude_engine.c; set by features/side_question.c (roadmap 87a) */
extern void (*g_claude_cwd)(void *thread, int what, const char *folder);   /* providers/claude_engine.c; set by features/claude_cd.c (roadmap 97) */
extern void (*g_side_ended)(void *thread);
extern void (*g_steer_state)(void *thread, int what, const char *text);   /* providers/claude_engine.c; set by features/steer_back.c (roadmap 88a) */
extern void (*g_git_did)(void *thread, const char *kind, const char *branch, const char *words, int what);   /* providers/claude_engine.c; set by features/agent_git_ui.c (roadmap 91a) */
extern char g_claude_fallback[96];   /* another of Claude Code's models for a turn whose model fails ("": none); core/agent_process.c; chosen in features/fallback_model.c (roadmap 90a) */
extern void (*g_fast_state)(void *thread, int on, const char *state, const char *reason);   /* providers/claude_engine.c; set by features/fast_mode.c (roadmap 89a) */
void engine_fast_state(void *c, int on, const char *state, const char *reason);   /* (both engines' sinks) */
extern void (*g_context_show)(void *thread, int ok, const char *json);   /* providers/claude_engine.c; set by features/context_view.c (roadmap 59a) */
extern void (*g_task_output_show)(void *thread, const char *task, int ok, const char *text, long long total, int truncated);   /* providers/claude_engine.c; set by features/task_output_ui.c (roadmap 60a) */
extern void (*g_mcp_fix_show)(void *thread, const char *server, int ev, const char *text);
void engine_credential(void *c, long long expires, int signed_out);
extern void (*g_credential_show)(long long expires, int signed_out);   /* (roadmap 53a: set by features/agent_health_ui.c) */
extern void (*g_mcp_status_show)(void *thread, const McpSt *s, const char *words);   /* (roadmap 45a: set by features/agent_say_ui.c) */
void engine_mcp(void *c, const McpSt *s, const char *words);   /* features/agent_health_ui.c (roadmap 32): the sign-in's AH_* state; from AH_SOON, what to say */
void agent_health_check(void);
void agent_health_tick(void);
void agent_health_doctor(char **md, size_t *l, size_t *c);
void inbox_changed(void);
BOOL mcp_ask_front(Thread *t);   /* features/mcp_ask_ui.c (roadmap 39a): a question's window (an MCP server's, or Claude's), in front; FALSE if none */
BOOL thread_needs_you(const Thread *t);   /* ui/sidebar.c: an approval, or a question, waiting for you */
cJSON *loops_to_json(void);
void loops_from_json(const cJSON *a);
cJSON *batch_to_json(void);
void batch_from_json(const cJSON *o);
char *commit_draft(Thread *t, BOOL staged_only);
void commit_ask(Thread *t);
int tri_prio(const char *p);
int cmp_tri(const void *a, const void *b);
void triage_show(Loop *L);
void rn_add(Thread *t, const char *path, const char *line, const char *text);
int rn_count(const Thread *t, const char *state);
void rn_set_state(Thread *t, int i, const char *state);
void rn_delete(Thread *t, int i);
char *rn_compose(Thread *t, int *count);
int rn_check_addressed(Thread *t);
void changes_overview_open(void);
int risk_for_file(const wchar_t *top, const char *path, int deleted, int untracked, char *why, size_t cap);
int risk_scan_changes(const wchar_t *top, char *why, size_t cap);
void tests_after_changes(Thread *t);
const char *tests_guess(const wchar_t *folder);
BOOL spec_path(const wchar_t *folder, wchar_t *out);
BOOL spec_read(const wchar_t *folder, SpecInfo *s);
void spec_loop_start(Thread *t);
void palette_pick_thread(const wchar_t *banner, void (*cb)(Thread *picked, void *ctx), void *ctx, Thread *exclude);
void remote_threads_start(void);
void publish_start(void);
void team_ui_start(void);
void trace_export_ui_start(void);
int packs_plugin_dirs(char (*out)[1100], int max);   /* features/packs.c: each pack's plugins folder (that's there) */
int packs_mcp_jsons(char **out, int max);            /* ... each pack's mcp.json (new strings) */
void packs_start(void);                              /* ... at start-up: a newer version, once a day */
BOOL mcp_config_path_agent(const wchar_t *folder, wchar_t *out);
BOOL mcp_config_path(const wchar_t *folder, wchar_t *out);
char *mcp_config_read(const wchar_t *folder);
void mcp_codex_args(const wchar_t *folder, wchar_t *out, size_t cap);
void recipe_run_with(int i, Thread *base, const char *task_utf8);
void spec_send_next(Thread *t);
void linear_started(Thread *t);
void linear_done(Thread *t);
void editor_open(Thread *t, const wchar_t *path, int line);
int editor_count_open(void);
BOOL editor_owns(HWND h);
void open_path_external(const Thread *t, const wchar_t *full, int line);
int resolve_path(const Thread *t, const wchar_t *text, wchar_t *full);
void pull_requests_open(Thread *t);
void extra_dir_add(Thread *t, const wchar_t *path);
int extra_dirs_count(const Thread *t);
void replay_open(Thread *t, int at);
int install_main(void);
int install_run(BOOL quiet);
int uninstall_run(BOOL quiet);
BOOL install_is_installed_copy(void);
void replay_open_sub(Thread *t, int k);
void visual_check(Thread *t, BOOL quiet);
char *thread_to_html(Thread *t);
void spending_open(void);
void update_check(BOOL quiet);
void updates_startup(void);
void plugins_load(void);
void keymap_desktop_load(void);
const char *keymap_desktop_problems(void);
BOOL keymap_desktop_dispatch(const MSG *m);
struct Command;
const char *keymap_desktop_key_for(const struct Command *c);
void contrast_apply(void);
void styles_refresh(void);
BOOL contrast_on(void);
double contrast_ratio(COLORREF a, COLORREF b);
void codex_present(Thread *t, const char *line);
void acp_present(Thread *t, const char *line);
int acp_cursor_request(Thread *t, const char *line);
void acp_catalog_json(Thread *t, const char *json);
void acp_turn_end(Thread *t, const char *stop, const char *error);
const ProviderOps *acp_engine_ops(int provider);
extern const ProviderOps k_claude_engine_ops;
void trace_sink_line(void *ctx, const char *json);   /* core/traces.c */
void thread_trace_on(Thread *t);
void codex_response_line(Thread *t, int id, const char *line);
extern const ProviderOps k_codex_engine_ops;
#endif
