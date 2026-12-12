#include <assert.h>
#include <default_sched.h>
#include <proc.h>

/* A single-CPU CFS variant. The list is ordered by vruntime, with FIFO for
 * equal keys. A tick charges actual runtime in inverse proportion to weight. */
#define CFS_VTIME_PER_TICK (1ULL << 32)

static void
cfs_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->lab6_run_pool = NULL;
    rq->lab6_min_vtime = 0;
}

static void
cfs_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL && list_empty(&proc->run_link));

    /* Prevent new or sleeping tasks from accumulating unlimited credit. */
    if (proc->lab6_vruntime < rq->lab6_min_vtime)
    {
        proc->lab6_vruntime = rq->lab6_min_vtime;
    }

    list_entry_t *head = &rq->run_list;
    list_entry_t *entry = list_next(head);
    while (entry != head)
    {
        struct proc_struct *other = le2proc(entry, run_link);
        if (proc->lab6_vruntime < other->lab6_vruntime)
        {
            break;
        }
        entry = list_next(entry);
    }
    list_add_before(entry, &proc->run_link);
    proc->rq = rq;
    rq->proc_num++;
}

static void
cfs_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0 && !list_empty(&proc->run_link));
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
cfs_pick_next(struct run_queue *rq)
{
    list_entry_t *entry = list_next(&rq->run_list);
    return entry == &rq->run_list ? NULL : le2proc(entry, run_link);
}

static void
cfs_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    uint32_t weight = proc->lab6_priority;
    proc->lab6_vruntime += CFS_VTIME_PER_TICK / (weight == 0 ? 1 : weight);

    uint64_t min_vruntime = proc->lab6_vruntime;
    struct proc_struct *next = cfs_pick_next(rq);
    if (next != NULL && next->lab6_vruntime <= proc->lab6_vruntime)
    {
        min_vruntime = next->lab6_vruntime;
        proc->need_resched = 1;
    }
    if (min_vruntime > rq->lab6_min_vtime)
    {
        rq->lab6_min_vtime = min_vruntime;
    }
}

struct sched_class cfs_sched_class = {
    .name = "cfs_scheduler",
    .init = cfs_init,
    .enqueue = cfs_enqueue,
    .dequeue = cfs_dequeue,
    .pick_next = cfs_pick_next,
    .proc_tick = cfs_proc_tick,
};
