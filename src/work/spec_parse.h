/* c3code work: a project spec's checklist (SPEC.md): how many items, how many done, the next one. Portable C.
 * Items are Markdown task lines: "- [ ] ...", "* [x] ...", "1. [ ] ..." (indented ones count too). */
#ifndef C3_SPEC_PARSE_H
#define C3_SPEC_PARSE_H
#include <stddef.h>

typedef struct { int total, done; char next[400]; int next_line; } SpecInfo;   /* next_line: 1-based, 0 if none */
void spec_parse(const char *md, SpecInfo *out);
int spec_complete(const SpecInfo *s);   /* it has items, and every one is ticked */
int spec_open_items(const char *md, char items[][400], int max);   /* the unticked items' text, in order; how many */
extern const char k_spec_template[];
extern const char k_spec_loop_goal[];   /* a spec loop's goal: one item per turn, ticked off when it works */
void spec_next_prompt(const SpecInfo *s, char *out, size_t cap);   /* "Work on the next item of the project spec ..." */

#endif
