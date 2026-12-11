/*
 * Challenge 1 validation harness (kept under report/, NOT built by default).
 *
 * To rerun:
 *   1. copy this file to code/kern/schedule/challenge1_test.c;
 *   2. in a temporary copy of code/kern/schedule/sched.c, add
 *          extern void challenge1_test(void);
 *          challenge1_test();
 *      at the end of sched_init();
 *   3. make && run QEMU.
 *
 * The file is part of the report only: it adds no source to the default
 * kernel build and does not touch the shared Makefile.
 *
 * Runs deterministic workloads through the real sched_class implementations
 * and reports average waiting / turnaround / response time plus completion
 * order.
 */

#include <defs.h>
#include <list.h>
#include <proc.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <default_sched.h>

extern struct sched_class fifo_sched_class;
extern struct sched_class sjf_sched_class;
extern struct sched_class srtf_sched_class;
extern struct sched_class prio_sched_class;

#define MAXP 8
#define MAXT 2000

struct challenge_workload
{
    const char *name;
    int n;
    int arrival[MAXP];
    int burst[MAXP];
    int prio[MAXP];
};

static struct proc_struct procs[MAXP];

static void
print_avg(const char *label, int sum, int n)
{
    cprintf("%s=%d.%d ", label, sum / n, (sum * 10 / n) % 10);
}

static void
run_challenge(struct sched_class *cls, const struct challenge_workload *w)
{
    struct run_queue rq;
    int remaining[MAXP], first[MAXP], completion[MAXP], order[MAXP];
    int i, t, done = 0, cur = -1, norder = 0;
    int wait_sum = 0, turn_sum = 0, resp_sum = 0;

    memset(&rq, 0, sizeof(rq));
    cls->init(&rq);

    for (i = 0; i < w->n; i++)
    {
        memset(&procs[i], 0, sizeof(procs[i]));
        list_init(&procs[i].run_link);
        procs[i].pid = 100 + i;
        procs[i].state = PROC_RUNNABLE;
        procs[i].lab6_stride = w->burst[i];
        procs[i].time_slice = w->burst[i];
        procs[i].lab6_priority = w->prio[i];
        procs[i].need_resched = 0;
        remaining[i] = w->burst[i];
        first[i] = -1;
        completion[i] = -1;
    }

    for (t = 0; done < w->n && t < MAXT; t++)
    {
        for (i = 0; i < w->n; i++)
        {
            if (w->arrival[i] == t)
            {
                cls->enqueue(&rq, &procs[i]);
            }
        }

        if (cur < 0)
        {
            struct proc_struct *next = cls->pick_next(&rq);
            if (next == NULL)
            {
                continue;
            }
            cls->dequeue(&rq, next);
            cur = next->pid - 100;
            if (first[cur] < 0)
            {
                first[cur] = t;
            }
        }

        remaining[cur]--;
        cls->proc_tick(&rq, &procs[cur]);

        if (remaining[cur] == 0)
        {
            completion[cur] = t + 1;
            order[norder++] = procs[cur].pid;
            done++;
            cur = -1;
            continue;
        }

        int preempt = procs[cur].need_resched;
        if (cls == &prio_sched_class)
        {
            list_entry_t *head = &rq.run_list, *le;
            for (le = list_next(head); le != head; le = list_next(le))
            {
                struct proc_struct *p = le2proc(le, run_link);
                if (p->lab6_priority > procs[cur].lab6_priority)
                {
                    preempt = 1;
                    break;
                }
            }
        }
        if (preempt)
        {
            cls->enqueue(&rq, &procs[cur]);
            cur = -1;
        }
    }

    for (i = 0; i < w->n; i++)
    {
        int turn = completion[i] - w->arrival[i];
        int wait = turn - w->burst[i];
        int resp = first[i] - w->arrival[i];
        turn_sum += turn;
        wait_sum += wait;
        resp_sum += resp;
    }

    cprintf("[Challenge1] %s %s ", w->name, cls->name);
    print_avg("wait", wait_sum, w->n);
    print_avg("turn", turn_sum, w->n);
    print_avg("resp", resp_sum, w->n);
    cprintf("order=");
    for (i = 0; i < norder; i++)
    {
        cprintf("%d%s", order[i], i + 1 < norder ? "," : "");
    }
    cprintf("\n");

    int ok = (done == w->n);
    for (i = 0; i < w->n; i++)
    {
        if (completion[i] < 0)
        {
            ok = 0;
        }
    }
    if (!ok)
    {
        cprintf("[Challenge1] %s %s FAIL\n", w->name, cls->name);
    }
}

static const struct challenge_workload workload_same_mixed = {
    "W1-same-mixed", 4,
    {0, 0, 0, 0},
    {8, 4, 2, 1},
    {1, 2, 3, 4},
};

static const struct challenge_workload workload_short_late = {
    "W2-short-late", 2,
    {0, 1},
    {10, 2},
    {1, 2},
};

static const struct challenge_workload workload_priority = {
    "W3-priority", 4,
    {0, 0, 0, 0},
    {4, 4, 4, 4},
    {1, 2, 3, 4},
};

void
challenge1_test(void)
{
    static struct sched_class *classes[] = {
        &default_sched_class,
        &fifo_sched_class,
        &sjf_sched_class,
        &srtf_sched_class,
        &prio_sched_class,
    };
    static const struct challenge_workload *workloads[] = {
        &workload_same_mixed,
        &workload_short_late,
        &workload_priority,
    };
    int i, j;

    cprintf("========== Challenge 1 scheduling comparison ==========\n");
    for (i = 0; i < (int)(sizeof(workloads) / sizeof(workloads[0])); i++)
    {
        for (j = 0; j < (int)(sizeof(classes) / sizeof(classes[0])); j++)
        {
            run_challenge(classes[j], workloads[i]);
        }
    }
    cprintf("========== Challenge 1 test done ==========\n");
}
