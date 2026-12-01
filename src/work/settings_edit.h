/* c3code work: a rule Claude Code keeps, forgotten (roadmap 83). One permission rule (its kind, allow, ask or deny,
 * and its text exactly as the file has it) taken out of a Claude Code settings file, the rest of the file as it was,
 * byte for byte: no re-indenting, comments kept. The result is checked to read as the same settings less that rule;
 * if it doesn't, the file is left alone. Portable C. */
#ifndef C3_SETTINGS_EDIT_H
#define C3_SETTINGS_EDIT_H
#include <stddef.h>

/* The file's text without the rule: 1 and *out (malloc'd); 0 if the rule isn't in it (as permissions.<kind>[]);
 * -1 if the text can't be read as settings, or what's left wouldn't read as the same settings less the rule. */
int se_remove_rule(const char *text, const char *behavior, const char *rule, char **out);

/* Which file a rule's source is kept in: userSettings, the settings.json in user_dir (the user's .claude folder, or
 * CLAUDE_CONFIG_DIR); projectSettings and localSettings, .claude/settings.json and .claude/settings.local.json in
 * project (Claude Code's originalCwd). 1 and out, or 0 for any other source (those aren't kept in a file c3code may
 * change). */
int se_settings_file(const char *source, const char *project, const char *user_dir, char *out, size_t cap);

/* Takes the rule out of that file and writes it whole or not at all (a new file beside it, renamed over it).
 * 1: done; 0: it isn't in the file (why says so); -1: couldn't (why says why). */
int se_forget_rule(const char *path, const char *behavior, const char *rule, char *why, size_t why_cap);

#endif
