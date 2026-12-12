/* c3code work: local and private models (roadmap 20a), portable. Endpoints that serve models on your own machines
 * (Ollama, LM Studio, any OpenAI-compatible server: vLLM, llama.cpp...), the models one offers, which agents can use one
 * and how each is pointed at it (Claude Code through an Anthropic-compatible endpoint, Codex as a model provider of its
 * own, Qwen Code and Goose through their environment), and what counts as local. And the project's privacy policy
 * (.c3code/privacy.json): "local-only" keeps the repository away from cloud models; c3code holds to it wherever an agent
 * starts (helpers too), and says so where you pick one. The front end asks the endpoint for its models and starts the
 * agent with what this says. */
#ifndef C3_LOCAL_MODELS_H
#define C3_LOCAL_MODELS_H
#include <stddef.h>
#include "cJSON.h"

enum { LE_OLLAMA, LE_LMSTUDIO, LE_OPENAI };
typedef struct {
    char name[40];             /* how you call it ("ollama", "gpu-box") */
    int kind;                  /* LE_*: Ollama and LM Studio speak Anthropic's API too, an OpenAI-compatible one only if anthropic */
    char url[300];             /* its base, without /v1 ("http://localhost:11434") */
    char key[200];             /* its API key, if it wants one ("" none) */
    int anthropic;             /* an OpenAI-compatible one that also answers Anthropic's /v1/messages (vLLM, LiteLLM...) */
} LocalEndpoint;
#define LOCAL_ENDPOINTS 16
typedef struct { LocalEndpoint e[LOCAL_ENDPOINTS]; int n; } LocalEndpoints;

const char *local_kind_name(int kind);           /* "Ollama", "LM Studio", "OpenAI-compatible" */
int local_kind_parse(const char *s);             /* "ollama", "lmstudio", "openai" -> LE_* (-1 none) */
void local_defaults(LocalEndpoints *L);          /* Ollama on 11434 and LM Studio on 1234, on this machine */
/* yours, as JSON ([{"name","kind","url","key","anthropic"}]): the defaults first, yours after (one named the same
 * replaces it). 0: err says why (L as it was) */
int local_parse(LocalEndpoints *L, const char *json, char *err, size_t cap);
cJSON *local_to_json(const LocalEndpoints *L);   /* yours, the defaults left out unless changed */
const LocalEndpoint *local_find(const LocalEndpoints *L, const char *name);
int local_add(LocalEndpoints *L, const LocalEndpoint *e, char *err, size_t cap);   /* (or replaces one of that name) */

/* where to ask for its models, and what it said: the names (each up to 96 bytes), how many */
const char *local_models_path(int kind);         /* "/api/tags" (Ollama), "/v1/models" */
int local_models_parse(int kind, const char *json, char (*names)[96], int max);
/* the URL's host and port ("http://box:8080/x" -> "box", 8080; no port: 80 or 443); 0 if it isn't one */
int local_url_host(const char *url, char *host, size_t cap, int *port, int *https);

/* this machine, the private network (10/8, 172.16/12, 192.168/16, 169.254/16, fc00::/7, .local, .lan, .internal, a name
 * without a dot) or a host named in allow (comma-separated): a local endpoint */
int local_host_private(const char *url, const char *allow);

/* an agent ("claude", "codex", "qwen", "goose"...) and an endpoint: can it use it? 0: why */
int local_agent_ok(const char *agent, const LocalEndpoint *e, char *why, size_t cap);
/* how it's pointed at it: environment variables to set when it starts, and arguments (Codex's -c overrides, before its
 * subcommand). Claude's telemetry and other calls home are turned off too. 0: it can't (why) */
typedef struct { char name[8][48]; char value[8][420]; int nenv; char args[1400]; char cx_config[1400], cx_model[200]; } LocalLaunch;   /* cx_*: Codex's, for thread/start: its config's members as a JSON object, and the model (roadmap 161) */
int local_launch(const char *agent, const LocalEndpoint *e, const char *model, LocalLaunch *out, char *why, size_t cap);

/* the project's privacy policy, .c3code/privacy.json: {"models": "local-only" | "any", "use": "<endpoint>/<model>",
 * "allow_hosts": ["gpu-box.example.com"]} */
typedef struct { int found, local_only; char use_ep[40], use_model[96], allow[400], error[200]; } PrivacyPolicy;
int privacy_load(const char *folder, PrivacyPolicy *p);   /* 1 found, 0 none, -1 not valid (error) */
int privacy_parse(const char *json, PrivacyPolicy *p);    /* 1, or -1 (error) */
/* an agent about to start in the project, on an endpoint (NULL: its own, a cloud model): may it? 0: why, in words
 * that say what to do */
int privacy_allows(const PrivacyPolicy *p, const char *agent, const LocalEndpoint *e, char *why, size_t cap);

#endif
