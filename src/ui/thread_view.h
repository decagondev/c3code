/* c3code ui: what it takes to show a thread (phase 5). Thread holds one (t->view); the core never touches it. */
#ifndef C3_THREAD_VIEW_H
#define C3_THREAD_VIEW_H

struct Span { long start, end; int event, kind; char *code; };   /* what's where in the transcript */

typedef struct {
    HWND edit;                    /* the transcript (RichEdit), created when first shown */
    int rendered_width, rendered_gen, rendered_zoom;   /* what it was last drawn for */
    int scroll_event;             /* the message at the top of the view (event index) */
    BOOL scroll_bottom;           /* following the end of the conversation */
    BOOL new_below;               /* output arrived while you were scrolled up */
    struct Span *spans;           /* transcript positions -> events, links, code blocks */
    int nspans, cspans;
    /* the live draft of the reply being written, drawn at the end of the transcript */
    char *sd_text;
    size_t sd_len, sd_cap;
    long sd_start;                /* where the draft begins (-1: not drawn yet) */
    size_t sd_frozen;             /* this much of sd_text is drawn for good (whole paragraphs) */
    long sd_tail_start;           /* where the paragraph still being written begins */
    int sd_pending;               /* Markdown spacing owed by the last frozen block */
    BOOL sd_active, sd_dirty, after_header;
} ThreadView;

#endif
