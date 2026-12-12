#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 function3 2412634

/* Keep all runnable strides within less than half the 32-bit counter range. */
#define BIG_STRIDE ((uint32_t)0x7fffffffU)

static int
stride_compare(const struct proc_struct *a, const struct proc_struct *b)
{
    uint32_t delta = a->lab6_stride - b->lab6_stride;
    if (delta != 0)
    {
        return delta > BIG_STRIDE ? -1 : 1;
    }
    /* Use the same tie-break in the heap and list implementations. */
    if (a->pid == b->pid)
    {
        return 0;
    }
    return a->pid < b->pid ? -1 : 1;
}

static int
proc_stride_comp_f(void *a, void *b)
{
    return stride_compare(le2proc(a, lab6_run_pool), le2proc(b, lab6_run_pool));
}

static void
stride_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->lab6_run_pool = NULL;
    rq->lab6_min_vtime = 0;
}

static void
stride_prepare_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL);
    uint32_t floor = (uint32_t)rq->lab6_min_vtime;

    /* A new or waking task joins at least at the current virtual time.
     * A sleep longer than half the ring makes a bare 32-bit comparison
     * ambiguous, so also check the elapsed virtual time since dispatch. */
    if (rq->lab6_min_vtime - proc->lab6_vtime_at_dispatch > BIG_STRIDE ||
        proc->lab6_stride - floor > BIG_STRIDE)
    {
        proc->lab6_stride = floor;
    }
    proc->lab6_vtime_at_dispatch = rq->lab6_min_vtime;

    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    rq->proc_num++;
}

static void
stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    stride_prepare_enqueue(rq, proc);
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                       &proc->lab6_run_pool, proc_stride_comp_f);
}

static void
stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                       &proc->lab6_run_pool, proc_stride_comp_f);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
stride_charge_dispatch(struct run_queue *rq, struct proc_struct *proc)
{
    uint32_t priority = proc->lab6_priority;
    uint32_t pass = BIG_STRIDE / (priority == 0 ? 1 : priority);

    rq->lab6_min_vtime += proc->lab6_stride - (uint32_t)rq->lab6_min_vtime;
    proc->lab6_vtime_at_dispatch = rq->lab6_min_vtime;
    proc->lab6_stride += pass == 0 ? 1 : pass;
    return proc;
}

static struct proc_struct *
stride_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL)
    {
        return NULL;
    }

    /* schedule() removes this root immediately after pick_next(). */
    return stride_charge_dispatch(rq, le2proc(rq->lab6_run_pool, lab6_run_pool));
}

static void
stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    (void)rq;
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
    if (proc->time_slice == 0)
    {
        proc->need_resched = 1;
    }
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};

static void
stride_list_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&proc->run_link));
    stride_prepare_enqueue(rq, proc);
    list_add_before(&rq->run_list, &proc->run_link);
}

static void
stride_list_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0 && !list_empty(&proc->run_link));
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
stride_list_pick_next(struct run_queue *rq)
{
    struct proc_struct *best = NULL;
    list_entry_t *head = &rq->run_list;

    for (list_entry_t *entry = list_next(head); entry != head; entry = list_next(entry))
    {
        struct proc_struct *proc = le2proc(entry, run_link);
        if (best == NULL || stride_compare(proc, best) < 0)
        {
            best = proc;
        }
    }
    return best == NULL ? NULL : stride_charge_dispatch(rq, best);
}

struct sched_class stride_list_sched_class = {
    .name = "stride_list_scheduler",
    .init = stride_init,
    .enqueue = stride_list_enqueue,
    .dequeue = stride_list_dequeue,
    .pick_next = stride_list_pick_next,
    .proc_tick = stride_proc_tick,
};
