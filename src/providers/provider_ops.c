/* c3code: providers/provider_ops.c. Each agent's operations: all of them run on the turn engine (engine/turn, roadmap
 * 3d), each with the desktop's side of it: Claude (providers/claude_engine.c), Codex (codex_engine.c) and the ACP agents
 * (acp_engine.c: Grok, OpenCode, Cursor, Gemini, Qwen Code, Goose, Copilot). */
#include "app/c3.h"

const ProviderOps *provider_ops(int provider)
{
    if (provider == PROV_CODEX) return &k_codex_engine_ops;
    if (IS_ACP(provider) && provider < PROV_COUNT) return acp_engine_ops(provider);
    return &k_claude_engine_ops;   /* Claude, and anything unknown */
}
