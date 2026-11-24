/* c3code work: parsing recipes.md. Portable C, no platform headers. */
#ifndef C3_RECIPE_PARSE_H
#define C3_RECIPE_PARSE_H

typedef struct { char name[96], agent[16], model[96], mode[16], loop[16], check[300]; int worktree; char *prompt; } Recipe;

/* The text a new recipes.md starts with. */
extern const char *const recipe_defaults;

/* "## name" sections: "key: value" lines until "---", then the prompt. Fills up to max recipes (each prompt is a new
 * string); returns how many. */
int recipe_parse(const char *src, Recipe *out, int max);
void recipe_free(Recipe *r, int n);

#endif
