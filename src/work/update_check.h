/* c3code work: update checks: where a release is, what it says, whether it's newer. Portable C (cJSON). */
#ifndef C3_UPDATE_CHECK_H
#define C3_UPDATE_CHECK_H

typedef struct { char version[32], url[600], notes[2000], sha256[65]; } UpdateInfo;

/* The address to ask: "owner/repo" means GitHub's latest release; an http(s) address is used as it is. 0 if neither. */
int update_feed_url(const char *source, char *out, unsigned cap);
/* A release from GitHub's latest-release JSON (the .exe asset, its sha256 digest if given) or a plain feed
 * ({"version","url","notes","sha256"}). 1 if it names a version and a download. */
int update_parse(const char *json, UpdateInfo *out);
/* Is version a newer than b? ("v0.83" > "0.82"; "0.10" > "0.9"; "1.0" > "0.99") */
int update_newer(const char *a, const char *b);

#endif
