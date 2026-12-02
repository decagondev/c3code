/* c3code: what every module includes. */
#ifndef C3_H
#define C3_H

#include "ui.h"
#include "ui/accessible.h"   /* screen readers: what c3code draws itself, named (ui/accessible.c) */
#include <richedit.h>
#include <commdlg.h>
#include <wincodec.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <time.h>
#include "cJSON.h"
#include "core/textutil.h"      /* portable modules, compiled separately */
#include "core/placeholders.h"
#include "work/recipe_parse.h"
#include "work/loop_rules.h"
#include "work/triage_parse.h"
#include "work/board_rules.h"
#include "work/board_core.h"
#include "work/context_report.h"
#include "work/fast_mode.h"
#include "work/local_models.h"
#include "work/trace.h"
#include "work/plain_lang.h"
#include "work/ste_check.h"
#include "work/insights_calc.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include "providers/provider_state.h"
#include "core/session.h"
#include "core/events.h"
#include "ui/thread_view.h"
#include "ui/commands.h"
#include "ui/menus.h"

#include "work/automations_core.h"
#include "core/http.h"
#include "providers/claude_stream.h"
#include "providers/codex_rpc.h"
#include "providers/acp_rpc.h"
#include "text/vt.h"
#include "git/risk_rules.h"
#include "work/spec_parse.h"
#include "work/memory_rank.h"
#include "work/linear_api.h"
#include "work/agent_health.h"
#include "work/mcp_ask.h"
#include "app/types.h"
#include "app/globals.h"
#include "app/protos.h"

#endif
