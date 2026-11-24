#include "app/c3.h"

/* c3code: features/resend.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- "Resend with": your message again, with another model for just this turn ---------- */

void resend_with(Thread *t, const char *model, const cJSON *user_event)
{
    if (t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish first"); g_flash_tick = GetTickCount(); return; }
    const char *text = jstr(user_event, "text");
    char *imgs = NULL;
    size_t il = 0, ic = 0;
    const cJSON *im;
    cJSON_ArrayForEach(im, cJSON_GetObjectItemCaseSensitive((cJSON *)user_event, "images"))
        if (cJSON_IsString(im)) { if (il) buf_add(&imgs, &il, &ic, "\n", 1); buf_add(&imgs, &il, &ic, im->valuestring, strlen(im->valuestring)); }
    free(t->model_restore);
    t->model_restore = xstrdup(t->model_sel);
    snprintf(t->model_sel, sizeof t->model_sel, "%s", model);
    model_changed(t);
    send_text(t, text ? text : "", imgs, NULL);
    free(imgs);
}
