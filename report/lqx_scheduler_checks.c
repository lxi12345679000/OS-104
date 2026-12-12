/* Append to a temporary copy of code/tools/test_lab6.c. */
static void
lqx_init_proc(struct proc_struct *proc, int pid, uint32_t priority)
{
    memset(proc, 0, sizeof(*proc));
    list_init(&proc->run_link);
    skew_heap_init(&proc->lab6_run_pool);
    proc->pid = pid;
    proc->lab6_priority = priority;
}

static void
lqx_check_stride(struct sched_class *policy, int *order)
{
    struct run_queue rq = { .max_time_slice = MAX_TIME_SLICE };
    struct proc_struct a, b, sleeper;
    unsigned int counts[2] = { 0, 0 };

    policy->init(&rq);
    assert(policy->pick_next(&rq) == NULL);
    lqx_init_proc(&a, 1, 0);
    lqx_init_proc(&b, 2, 3);
    lqx_init_proc(&sleeper, 3, 1);

    /* Begin near the 32-bit boundary and retain the correct ordering past it. */
    rq.lab6_min_vtime = 0xfffffff0ULL;
    a.lab6_stride = 0xfffffff0U;
    a.lab6_vtime_at_dispatch = rq.lab6_min_vtime;
    b.lab6_stride = 0x10U;
    b.lab6_vtime_at_dispatch = rq.lab6_min_vtime;
    policy->enqueue(&rq, &b);
    policy->enqueue(&rq, &a);

    for (int i = 0; i < 200; i++)
    {
        struct proc_struct *proc = policy->pick_next(&rq);
        assert(proc == &a || proc == &b);
        order[i] = proc->pid;
        counts[proc->pid - 1]++;
        policy->dequeue(&rq, proc);
        assert(proc->rq == NULL && rq.proc_num == 1);
        proc->time_slice = 1;
        proc->need_resched = 0;
        policy->proc_tick(&rq, proc);
        assert(proc->time_slice == 0 && proc->need_resched);
        policy->enqueue(&rq, proc);
    }
    assert(order[0] == a.pid && order[1] == b.pid);
    assert(rq.lab6_min_vtime > 0xffffffffULL);
    assert(counts[0] >= 49 && counts[0] <= 51);

    /* An old stride aliases to a valid but too-large key after a long sleep. */
    uint32_t floor = (uint32_t)rq.lab6_min_vtime;
    sleeper.lab6_stride = floor + 99;
    policy->enqueue(&rq, &sleeper);
    assert(sleeper.lab6_stride == floor);
    policy->dequeue(&rq, &sleeper);
    policy->dequeue(&rq, &a);
    policy->dequeue(&rq, &b);
    assert(rq.proc_num == 0 && policy->pick_next(&rq) == NULL);
    cprintf("[LQX %s] PASS wrap, wakeup, slices; dispatches %d:%d\n",
            policy->name, counts[0], counts[1]);
}

static void
lqx_check_cfs(void)
{
    struct sched_class *policy = &cfs_sched_class;
    struct run_queue rq = { 0 };
    struct proc_struct a, b, sleeper;
    unsigned int counts[2] = { 0, 0 };
    unsigned int switches = 0;

    policy->init(&rq);
    lqx_init_proc(&a, 1, 1);
    lqx_init_proc(&b, 2, 3);
    lqx_init_proc(&sleeper, 3, 1);
    policy->enqueue(&rq, &a);
    policy->enqueue(&rq, &b);

    struct proc_struct *running = policy->pick_next(&rq);
    policy->dequeue(&rq, running);
    for (int i = 0; i < 200; i++)
    {
        counts[running->pid - 1]++;
        policy->proc_tick(&rq, running);
        if (running->need_resched)
        {
            running->need_resched = 0;
            policy->enqueue(&rq, running);
            struct proc_struct *next = policy->pick_next(&rq);
            switches += next != running;
            running = next;
            policy->dequeue(&rq, running);
        }
    }

    assert(counts[0] >= 49 && counts[0] <= 51 && switches > 0);
    assert(rq.lab6_min_vtime > 0);
    policy->enqueue(&rq, &sleeper);
    assert(sleeper.lab6_vruntime == rq.lab6_min_vtime);
    policy->dequeue(&rq, &sleeper);
    policy->dequeue(&rq, running == &a ? &b : &a);
    assert(rq.proc_num == 0 && policy->pick_next(&rq) == NULL);
    cprintf("[LQX CFS] PASS weighted ticks %d:%d, switches %d, wakeup floor\n",
            counts[0], counts[1], switches);
}

static void
lqx_scheduler_checks(void)
{
    int heap_order[200], list_order[200];

    lqx_check_stride(&stride_sched_class, heap_order);
    lqx_check_stride(&stride_list_sched_class, list_order);
    for (int i = 0; i < 200; i++)
    {
        assert(heap_order[i] == list_order[i]);
    }
    cprintf("[LQX Stride] PASS identical selection order\n");
    lqx_check_cfs();
}
