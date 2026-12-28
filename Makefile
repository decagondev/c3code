SHELL := /bin/bash   # (PIPESTATUS, in tui-test)
# Cross-compile from Linux:   make
# Native on Windows (MSYS2):  make CROSS=
CROSS   ?= x86_64-w64-mingw32-
CC      := $(CROSS)gcc
WINDRES := $(CROSS)windres
CFLAGS  := -O2 -Wall -Wextra -std=c11 -municode -D_WIN32_WINNT=0x0A00 -Ivendor -Isrc
LDFLAGS := -mwindows -municode -static -s
LIBS    := -lcomctl32 -lshell32 -lole32 -loleaut32 -loleacc -luuid -luxtheme -ldwmapi -ladvapi32 -lcomdlg32 -lwindowscodecs -lws2_32 -lbcrypt -lwinhttp -lcrypt32

# Every module is compiled on its own (see ARCHITECTURE.md). PORTABLE modules don't use Windows at all and also build
# natively (make test); the rest share app/c3.h (types, shared functions and variables).
PORTABLE := src/core/textutil.c src/core/placeholders.c src/work/recipe_parse.c src/work/loop_rules.c \
            src/work/triage_parse.c src/work/board_rules.c src/work/board_core.c src/text/lexer.c src/work/insights_calc.c \
            src/git/git_core.c src/core/events.c src/work/turn_steps.c src/text/md_html.c src/work/push_req.c src/work/usage_line.c src/work/update_check.c src/core/sha256.c src/work/plugin_manifest.c src/work/plugins_core.c src/work/share_core.c src/work/mirror_core.c src/work/pack_core.c src/work/handoff_core.c src/work/team_core.c src/work/sched_core.c src/work/goal_core.c src/work/local_models.c src/work/trace.c src/work/trace_export.c src/work/trace_view.c src/work/trace_local.c src/work/plain_lang.c src/work/ste_check.c src/work/plain_trial.c src/work/review_gate.c src/work/agent_health.c src/work/agent_limits.c src/work/agent_say.c src/work/agent_tasks.c src/work/mcp_status.c src/work/agent_commands.c src/work/agent_signin.c src/work/plan_usage.c src/work/hooks_list.c src/work/win_sandbox.c src/work/perm_rules.c src/work/running_now.c src/work/turn_changes.c src/work/codex_goal.c src/work/claude_models.c src/work/fast_mode.c src/work/extra_repos.c src/work/saved_prompts.c src/work/ci_checks.c src/work/pull_reqs.c src/work/thread_budget.c src/work/next_steps.c src/work/sharpen_brief.c src/work/project_notes.c src/work/agent_git.c src/work/ext_import.c src/work/mcp_ask.c src/work/tool_detail.c src/work/settings_edit.c src/core/sse_hub.c src/text/wcwidth.c src/tui/keys.c src/tui/screen.c src/tui/app.c src/tui/theme.c src/tui/widgets.c src/tui/md_term.c src/tui/main_screen.c src/tui/keymap.c src/git/review_core.c src/work/done_checks.c src/work/explain.c src/work/rewind.c src/work/sandbox_policy.c src/work/context_report.c src/work/onboarding.c src/work/focus.c src/work/outline.c src/work/intent.c src/engine/turn.c src/engine/agent_cmd.c src/work/loop_core.c src/work/race_core.c src/core/fuzzy.c src/work/automations_core.c src/core/http.c src/providers/claude_stream.c src/providers/codex_rpc.c src/providers/acp_rpc.c src/text/vt.c src/git/risk_rules.c src/work/spec_parse.c src/work/memory_rank.c src/work/linear_api.c src/work/away_digest.c src/work/convo_search.c src/work/agent_doctor.c src/work/cross_review.c src/work/share_page.c src/work/review_findings.c
# The platform layer: Win32 for the app, POSIX for the native unit tests
PLATFORM_WIN   := src/platform/win32/platform_win32.c
PLATFORM_POSIX := src/platform/posix/platform_posix.c
APP_SRC := $(filter-out $(PLATFORM_POSIX) src/server/% src/client/% $(filter-out src/tui/keys.c src/tui/keymap.c,$(wildcard src/tui/*.c)),$(wildcard src/*/*.c src/*/*/*.c))   # the desktop shares the keymap with c3 tui, nothing else of it
APP_OBJ := $(patsubst src/%.c,build/obj/%.o,$(APP_SRC))
HEADERS := $(wildcard src/*.h src/*/*.h)

build/obj/%.o: src/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/c3code.exe: $(APP_OBJ) build/vendor.o build/app.res.o
	$(CC) $(CFLAGS) -o $@ $(APP_OBJ) build/vendor.o build/app.res.o $(LDFLAGS) $(LIBS)

# The headless server (a native build, POSIX): make server
server: src/server/server.c $(PORTABLE) $(PLATFORM_POSIX) build/md4c_native.o | build
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Wshadow -Isrc -Ivendor -o build/c3code-server src/server/server.c src/core/http.c src/core/sse_hub.c src/git/review_core.c src/git/git_core.c src/core/textutil.c src/core/placeholders.c src/work/usage_line.c src/work/done_checks.c src/work/explain.c src/work/rewind.c src/work/sandbox_policy.c src/work/context_report.c src/work/onboarding.c src/work/outline.c src/engine/turn.c src/engine/agent_cmd.c src/work/loop_core.c src/work/loop_rules.c src/work/race_core.c src/work/board_core.c src/work/board_rules.c src/work/spec_parse.c src/work/memory_rank.c src/work/plugins_core.c src/work/share_core.c src/work/mirror_core.c src/work/pack_core.c src/work/handoff_core.c src/work/team_core.c src/work/sched_core.c src/work/goal_core.c src/work/local_models.c src/work/trace.c src/work/trace_export.c src/work/trace_view.c src/work/trace_local.c src/work/plain_lang.c src/work/ste_check.c src/work/plain_trial.c src/work/review_gate.c src/work/agent_health.c src/work/agent_limits.c src/work/agent_say.c src/work/agent_tasks.c src/work/mcp_status.c src/work/agent_commands.c src/work/agent_signin.c src/work/plan_usage.c src/work/hooks_list.c src/work/win_sandbox.c src/work/perm_rules.c src/work/running_now.c src/work/turn_changes.c src/work/codex_goal.c src/work/claude_models.c src/work/fast_mode.c src/work/extra_repos.c src/work/saved_prompts.c src/work/ci_checks.c src/work/pull_reqs.c src/work/thread_budget.c src/work/insights_calc.c src/work/next_steps.c src/work/sharpen_brief.c src/work/project_notes.c src/work/automations_core.c src/work/push_req.c src/work/linear_api.c src/work/away_digest.c src/work/convo_search.c src/work/agent_doctor.c src/work/cross_review.c src/work/share_page.c src/work/triage_parse.c src/text/md_html.c src/text/lexer.c build/md4c_native.o src/work/focus.c src/work/agent_git.c src/work/ext_import.c src/work/mcp_ask.c src/work/tool_detail.c src/work/settings_edit.c src/work/plugin_manifest.c src/work/turn_steps.c src/git/risk_rules.c src/core/sha256.c src/providers/claude_stream.c src/providers/codex_rpc.c src/providers/acp_rpc.c src/work/review_findings.c $(PLATFORM_POSIX) vendor/cJSON.c -lpthread -lutil -lutil

# The TUI end to end, in a pseudo-terminal (POSIX): make tui-test
tui-test: client server
	gcc -O2 -w -o build/fake_claude_native tests/fake_claude.c -lpthread
	gcc -O2 -w -o build/fake_codex_native tests/fake_codex.c -lpthread
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Isrc -Ivendor -o build/test_tui tests/tui/test_tui.c src/text/vt.c src/text/wcwidth.c $(PLATFORM_POSIX) -lpthread -lutil
	./build/test_tui 2>&1 | tee build/tui-test.log; exit $${PIPESTATUS[0]}   # the whole run kept: a failure's screen dump, when it's intermittent

build/md4c_native.o: vendor/md4c.c | build   # (md4c, quietly: the server and c3 tui render Markdown with it)
	$(HOSTCC) -std=c11 -O2 -w -Ivendor -c -o build/md4c_native.o vendor/md4c.c

# A terminal client for c3code-server (Linux, macOS): make client
client: src/client/c3.c src/core/http.c src/core/http.h $(PLATFORM_POSIX) $(wildcard src/tui/*.c src/tui/*.h) | build
	$(HOSTCC) -std=c11 -O2 -w -Ivendor -c -o build/md4c_native.o vendor/md4c.c
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Wshadow -Isrc -Ivendor -o build/c3 src/client/c3.c src/core/http.c src/tui/app.c src/tui/keys.c src/tui/screen.c src/tui/theme.c src/tui/widgets.c src/tui/md_term.c src/tui/main_screen.c src/tui/keymap.c src/work/onboarding.c src/work/intent.c src/work/mcp_ask.c src/work/review_findings.c src/client/engine_http.c src/core/fuzzy.c src/text/lexer.c src/text/wcwidth.c build/md4c_native.o $(PLATFORM_POSIX) vendor/cJSON.c -lpthread -lutil

server-test: server client
	./tests/server/test_server.sh

# The layering rule: core/, providers/, git/, work/ don't use ui/ or features/ (known exceptions: tools/layers_baseline.txt)
layers:
	@python3 tools/check_layers.py

# Unit tests for the portable modules, built and run natively (no Wine): make test
HOSTCC ?= gcc
test: $(PORTABLE) $(PORTABLE:.c=.h) $(PLATFORM_POSIX) tests/unit/test_main.c fuzz | build
	$(HOSTCC) -std=c11 -Wall -Wextra -Wshadow -Isrc -Ivendor -o build/unit_tests tests/unit/test_main.c $(PORTABLE) $(PLATFORM_POSIX) vendor/cJSON.c vendor/md4c.c -lpthread -lutil
	./build/unit_tests

# The text parsers and the agents' stream parsers fuzzed, with the sanitizers (roadmap 162): make fuzz (make test runs it first)
FUZZ_CFLAGS := -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -Wall -Wextra -Isrc -Ivendor
FUZZ_TEXT := src/work/ste_check.c src/work/plain_lang.c src/work/spec_parse.c src/work/triage_parse.c src/work/recipe_parse.c src/work/project_notes.c src/work/race_core.c src/text/md_html.c src/text/lexer.c src/work/review_findings.c
FUZZ_STREAM := src/providers/claude_stream.c src/providers/codex_rpc.c src/providers/acp_rpc.c src/work/tool_detail.c
fuzz: | build
	$(HOSTCC) $(FUZZ_CFLAGS) -o build/fuzz_text tests/fuzz/fuzz_text.c $(FUZZ_TEXT) $(PLATFORM_POSIX) vendor/cJSON.c vendor/md4c.c -lpthread -lutil
	$(HOSTCC) $(FUZZ_CFLAGS) -o build/fuzz_stream tests/fuzz/fuzz_stream.c $(FUZZ_STREAM) $(PLATFORM_POSIX) vendor/cJSON.c -lpthread -lutil
	./build/fuzz_text 3000
	./build/fuzz_stream 3000 tests/fuzz/stream_lines.txt
	$(HOSTCC) $(FUZZ_CFLAGS) -o build/fuzz_http tests/fuzz/fuzz_http.c src/core/http.c $(PLATFORM_POSIX) -lpthread -lutil
	./build/fuzz_http 3000

# The portable modules must not depend on Windows: compile each one natively
portable-check: | build
	@for f in $(PORTABLE); do $(HOSTCC) -std=c11 -Wall -Wextra -Wshadow -Werror -Isrc -Ivendor -fsyntax-only $$f || exit 1; done
	@! grep -l "windows.h" $(PORTABLE) $(PORTABLE:.c=.h) && echo "portable modules: no windows.h, all compile natively"

build/app.res.o: src/app.rc src/app.manifest src/app.ico | build
	$(WINDRES) -i src/app.rc -o $@ --include-dir src

build:
	mkdir -p build

clean:
	rm -rf build

# vendored libraries, built without our warning flags
build/vendor.o: vendor/cJSON.c vendor/md4c.c vendor/qrcodegen.c | build
	$(CC) -O2 -std=c11 -w -c vendor/cJSON.c -o build/cjson.o
	$(CC) -O2 -std=c11 -w -c vendor/md4c.c -o build/md4c.o
	$(CC) -O2 -std=c11 -w -c vendor/qrcodegen.c -o build/qrcodegen.o
	$(CROSS)ld -r build/cjson.o build/md4c.o build/qrcodegen.o -o $@

.PHONY: clean test fuzz portable-check layers client tui-test server server-test
