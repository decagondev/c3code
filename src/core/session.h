/* c3code core: the live agent session of a thread (phase 5). Thread holds one (t->session); what's here exists only
 * while (or because) an agent process runs. The thread's data (title, folder, settings) and its view (t->view) are apart. */
#ifndef C3_SESSION_H
#define C3_SESSION_H

typedef struct {
    PlProc *proc;                 /* platform/platform.h: the agent's process, pipes and output reader */
    BOOL running;
} Agent;

typedef struct {
    Agent agent;
    char id[128];                 /* the agent's session / thread id (resume uses it) */
    BOOL busy, got_init, stopping;   /* a turn is running; the handshake is done; stopping on purpose */
    int start_failed;             /* Claude Code said why it didn't start (work/agent_health's AR_* flags, roadmap 84a) */
    int allow_switch;             /* ...another account's conversation (AR_ACCOUNT): its next start goes on with it (--allow-account-switch, once: roadmap 163) */
    DWORD turn_start;             /* when the running turn began */
    BOOL restart_pending;         /* relaunch with new flags once the turn ends (a model change) */
    BOOL quiet_stop;              /* stopped for a relaunch: don't log "session ended" */
    BOOL resuming, forking;
    BOOL compacting;
    int rpc_next;                 /* JSON-RPC request ids (Codex and ACP) */
    DWORD interrupt_tick;         /* nonzero while an interrupt is pending (the watchdog's clock) */
    BOOL interrupt_acked;
    char *pending_input;          /* a message held until the session is ready */
    char *pending_images;         /* ... and its images ("path\npath") */
    cJSON *approval_id;           /* the agent's pending request (owned) */
    BOOL approval_file;           /* ... to edit a file (else: run a command) */
    char *approval_text;
    int q_kind, q_index;          /* Cursor's blocking questions: 1 = ask_question, 2 = create_plan */
    cJSON *q_params, *q_answers;
    char q_sel[16][64];           /* multi-select choices so far */
    int q_nsel;
    CodexState cx;                /* each protocol's own state: providers/provider_state.h */
    AcpState acp;
    ClaudeState cl;
} Session;

#endif
