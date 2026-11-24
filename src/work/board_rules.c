/* c3code work: which board column a thread belongs in (see board_rules.h). */
#include "work/board_rules.h"

int board_column(const BoardFacts *f)
{
    if (f->waiting || f->loop_paused) return BC_NEEDS;
    if (f->busy || f->loop_active) return BC_WORKING;
    if (f->stage == BOARD_STAGE_DONE) return BC_DONE;
    if (f->stage == BOARD_STAGE_REVIEW || f->worktree_work) return BC_REVIEW;
    return BC_DONE;
}
