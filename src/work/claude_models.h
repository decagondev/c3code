/* c3code work: Claude Code's own model list (roadmap 68), from its initialize answer's `models` (the SDK's ModelInfo:
 * value, displayName, description, supportedEffortLevels). Portable C. */
#ifndef C3_CLAUDE_MODELS_H
#define C3_CLAUDE_MODELS_H

#define CM_MAX 40
#define CM_MAX_EFF 8

typedef struct {
    char value[96], name[96], desc[200];   /* "opus", "Opus", "Most capable for complex work" */
    char eff[CM_MAX_EFF][16]; int neff;     /* the effort levels it takes */
    int effort_known;                       /* 1 if it said which (supportsEffort / supportedEffortLevels) */
} ClModel;

/* The models in a JSON array (initialize's `models`), in its order: its "default" row is left out (c3code's own
 * "Default model" stands for it) but its effort levels are kept in *def, if def isn't NULL. The count, 0 if none. */
int cm_parse(const char *models_json, ClModel *out, int max, ClModel *def);
/* The model by its value ("" or "default": def), or NULL */
const ClModel *cm_find(const ClModel *list, int n, const ClModel *def, const char *value);
/* 1 if that model takes that effort ("" always; a model that didn't say: any) */
int cm_takes_effort(const ClModel *m, const char *effort);

#endif
