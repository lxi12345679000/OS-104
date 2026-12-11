#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 function2 2412105

/*
 * Round-Robin (RR) scheduler.
 *
 * The runnable processes are kept in a FIFO list.  Every process gets
 * rq->max_time_slice ticks; when its time slice runs out the process is put
 * back at the tail of the list and the scheduler picks the next one.
 */

static void
RR_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
}

static void
RR_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&(proc->run_link)));
    /* FIFO: insert before the head, i.e. at the tail of the run queue. */
    list_add_before(&(rq->run_list), &(proc->run_link));

    /* Refill the time slice when the process is newly created or has used up
     * its previous one. */
    if (proc->time_slice == 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    rq->proc_num++;
}

static void
RR_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq);
    list_del_init(&(proc->run_link));
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
RR_pick_next(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list));
    if (le != &(rq->run_list))
    {
        return le2proc(le, run_link);
    }
    return NULL;
}

static void
RR_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
    if (proc->time_slice == 0)
    {
        proc->need_resched = 1;
    }
}

struct sched_class default_sched_class = {
    .name = "RR_scheduler",
    .init = RR_init,
    .enqueue = RR_enqueue,
    .dequeue = RR_dequeue,
    .pick_next = RR_pick_next,
    .proc_tick = RR_proc_tick,
};

/* ============================================================================
 * Challenge 1: FIFO / non-preemptive SJF / SRTF / static priority.
 *
 * These classes reuse fields that already exist in struct proc_struct, so no
 * public header has to be modified:
 *
 *   lab6_stride : total CPU burst of the job (0 means "unknown");
 *   time_slice  : remaining CPU time of the job;
 *   lab6_priority: static priority (larger value means more important).
 *
 * A deterministic workload (the challenge test harness) sets lab6_stride and
 * time_slice before enqueue.  An ordinary kernel thread leaves lab6_stride at
 * 0, so SJF/SRTF fall back to MAX_TIME_SLICE and degrade to FIFO.  This is the
 * documented trade-off of implementing the challenge without touching proc.h.
 *
 * To run one of these policies, temporarily point sched_class in sched_init()
 * at the corresponding object; keep the change out of the committed tree.
 * ==========================================================================*/

static inline uint32_t
challenge_burst(struct proc_struct *proc, struct run_queue *rq)
{
    if (proc->lab6_stride != 0)
    {
        return proc->lab6_stride;
    }
    if (proc->time_slice > 0)
    {
        return (uint32_t)proc->time_slice;
    }
    return (uint32_t)rq->max_time_slice;
}

static inline uint32_t
challenge_remaining(struct proc_struct *proc, struct run_queue *rq)
{
    if (proc->time_slice > 0)
    {
        return (uint32_t)proc->time_slice;
    }
    return challenge_burst(proc, rq);
}

static void
challenge_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
}

static void
challenge_enqueue_tail(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&(proc->run_link)));
    list_add_before(&(rq->run_list), &(proc->run_link));
    proc->rq = rq;
    rq->proc_num++;
}

static void
challenge_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq);
    list_del_init(&(proc->run_link));
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
challenge_pick_head(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list));
    return le == &(rq->run_list) ? NULL : le2proc(le, run_link);
}

/* Pick the process with the smallest burst (remaining == false) or the
 * smallest remaining time (remaining == true).  Strict '<' keeps the first
 * process among equal keys, so ties are broken by FIFO order. */
static struct proc_struct *
challenge_pick_min(struct run_queue *rq, bool remaining)
{
    list_entry_t *head = &(rq->run_list), *le;
    struct proc_struct *best = NULL;
    uint32_t best_val = 0;

    for (le = list_next(head); le != head; le = list_next(le))
    {
        struct proc_struct *proc = le2proc(le, run_link);
        uint32_t val = remaining ? challenge_remaining(proc, rq)
                                 : challenge_burst(proc, rq);
        if (best == NULL || val < best_val)
        {
            best = proc;
            best_val = val;
        }
    }
    return best;
}

/* Pick the highest static priority; equal priorities stay in FIFO order. */
static struct proc_struct *
challenge_pick_priority(struct run_queue *rq)
{
    list_entry_t *head = &(rq->run_list), *le;
    struct proc_struct *best = NULL;

    for (le = list_next(head); le != head; le = list_next(le))
    {
        struct proc_struct *proc = le2proc(le, run_link);
        if (best == NULL || proc->lab6_priority > best->lab6_priority)
        {
            best = proc;
        }
    }
    return best;
}

/* ---------------------------- FIFO ---------------------------- */

static void
FIFO_init(struct run_queue *rq)
{
    challenge_init(rq);
}

static void
FIFO_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    challenge_enqueue_tail(rq, proc);
}

static void
FIFO_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    challenge_dequeue(rq, proc);
}

static struct proc_struct *
FIFO_pick_next(struct run_queue *rq)
{
    return challenge_pick_head(rq);
}

static void
FIFO_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    /* Non-preemptive: a running process keeps the CPU until it blocks/exits. */
    (void)rq;
    (void)proc;
}

struct sched_class fifo_sched_class = {
    .name = "FIFO_scheduler",
    .init = FIFO_init,
    .enqueue = FIFO_enqueue,
    .dequeue = FIFO_dequeue,
    .pick_next = FIFO_pick_next,
    .proc_tick = FIFO_proc_tick,
};

/* ------------------ non-preemptive SJF ------------------ */

static void
SJF_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->lab6_stride == 0)
    {
        proc->lab6_stride = challenge_burst(proc, rq);
    }
    if (proc->time_slice <= 0)
    {
        proc->time_slice = (int)proc->lab6_stride;
    }
    challenge_enqueue_tail(rq, proc);
}

static void
SJF_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    challenge_dequeue(rq, proc);
}

static struct proc_struct *
SJF_pick_next(struct run_queue *rq)
{
    return challenge_pick_min(rq, 0);
}

static void
SJF_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    /* Non-preemptive: only account the consumed CPU time. */
    (void)rq;
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
}

struct sched_class sjf_sched_class = {
    .name = "SJF_scheduler",
    .init = challenge_init,
    .enqueue = SJF_enqueue,
    .dequeue = SJF_dequeue,
    .pick_next = SJF_pick_next,
    .proc_tick = SJF_proc_tick,
};

/* ------------------ SRTF (preemptive SJF) ------------------ */

static void
SRTF_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->lab6_stride == 0)
    {
        proc->lab6_stride = challenge_burst(proc, rq);
    }
    if (proc->time_slice <= 0)
    {
        proc->time_slice = (int)proc->lab6_stride;
    }
    challenge_enqueue_tail(rq, proc);
}

static void
SRTF_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    challenge_dequeue(rq, proc);
}

static struct proc_struct *
SRTF_pick_next(struct run_queue *rq)
{
    return challenge_pick_min(rq, 1);
}

static void
SRTF_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }

    /* Preempt the running process if a runnable process has less work left. */
    uint32_t cur_remaining = challenge_remaining(proc, rq);
    list_entry_t *head = &(rq->run_list), *le;
    for (le = list_next(head); le != head; le = list_next(le))
    {
        struct proc_struct *other = le2proc(le, run_link);
        if (challenge_remaining(other, rq) < cur_remaining)
        {
            proc->need_resched = 1;
            break;
        }
    }
}

struct sched_class srtf_sched_class = {
    .name = "SRTF_scheduler",
    .init = challenge_init,
    .enqueue = SRTF_enqueue,
    .dequeue = SRTF_dequeue,
    .pick_next = SRTF_pick_next,
    .proc_tick = SRTF_proc_tick,
};

/* ------------------ static priority (RR within a level) ------------------ */

static void
PRIO_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }
    challenge_enqueue_tail(rq, proc);

    /* Preemptive priority: a newly runnable higher-priority process kicks the
     * current one at the next scheduling point. */
    if (current != NULL && proc != current &&
        proc->lab6_priority > current->lab6_priority)
    {
        current->need_resched = 1;
    }
}

static void
PRIO_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    challenge_dequeue(rq, proc);
}

static struct proc_struct *
PRIO_pick_next(struct run_queue *rq)
{
    return challenge_pick_priority(rq);
}

static void
PRIO_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    (void)rq;
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
    /* Round-robin among processes with the same priority. */
    if (proc->time_slice == 0)
    {
        proc->need_resched = 1;
    }
}

struct sched_class prio_sched_class = {
    .name = "Priority_scheduler",
    .init = challenge_init,
    .enqueue = PRIO_enqueue,
    .dequeue = PRIO_dequeue,
    .pick_next = PRIO_pick_next,
    .proc_tick = PRIO_proc_tick,
};
