/* c3code providers: each agent protocol's own per-thread state (phase 4).
 * Thread holds one of each (t->cx, t->acp, t->cl); only that provider's code touches it. What every provider shares
 * stays in Thread: the session id, the JSON-RPC id counter (Codex and ACP), queued input and images, approvals. */
#ifndef C3_PROVIDER_STATE_H
#define C3_PROVIDER_STATE_H

typedef struct {   /* Codex: app-server JSON-RPC */
    int rpc_init, rpc_thread, rpc_turn, rpc_interrupt, rpc_models;   /* ids of the requests in flight */
    char turn_id[96];             /* the running turn */
    char item_id[96];             /* the last command / file-change item, for approval prompts */
    char stream_item[96];         /* the agentMessage item being streamed */
    double in, cached, cache_write, out;           /* cumulative tokens, for cost and cache insights */
    double in0, cached0, cache_write0, out0;       /* ... at the turn's start */
    BOOL compact_pending;         /* compaction asked for before the thread was open */
} CodexState;

typedef struct {   /* ACP: Grok, OpenCode, Cursor */
    BOOL ready, loading, can_load, can_resume, images;   /* session open; agent capabilities */
    int prompt_rpc, auth_rpc;     /* ids of the requests in flight */
    char *thought;                /* thought chunks of the current step, shown as one reasoning block */
    size_t thought_len, thought_cap;
    double cost_last;             /* the cumulative cost last reported (deltas go to the usage totals) */
    struct { char id[64]; char kind[16]; BOOL diff_shown; } tools[48];
    int ntools;
    char opt_allow[64], opt_always[64], opt_deny[64];   /* the permission request's option ids */
    cJSON *plan;                  /* latest plan, shown at the end of the turn */
    BOOL plan_dirty;
} AcpState;

typedef struct {   /* Claude Code: stream-json */
    char interrupt_req[32];       /* the interrupt control request in flight */
    int interrupt_seq;
    BOOL can_compact;             /* /compact is among its slash commands */
} ClaudeState;

#endif
