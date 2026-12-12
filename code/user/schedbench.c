#include <ulib.h>
#include <stdio.h>
#include <string.h>

#define MAX_CHILD 3

static unsigned int fork_time[MAX_CHILD];
static int work_ms_arr[MAX_CHILD];
static int pids[MAX_CHILD];
static int my_idx;
static int blocking_mode;

static void
spin_delay(void)
{
    volatile int j;
    for (int i = 0; i != 200; ++i)
    {
        j = !j;
    }
}

static void
work_for_ms(int ms)
{
    unsigned int end = gettime_msec() + ms;
    while (gettime_msec() < end)
    {
        for (int i = 0; i != 100; ++i)
        {
            spin_delay();
        }
    }
}

static void
child_run(int idx)
{
    unsigned int fork_t = fork_time[idx];
    unsigned int start = gettime_msec();
    unsigned int yield0 = gettime_msec();

    yield();
    unsigned int yield1 = gettime_msec();

    work_for_ms(work_ms_arr[idx]);

    unsigned int block0 = gettime_msec();
    if (blocking_mode)
    {
        for (int i = 0; i != 5; ++i)
        {
            yield();
        }
        work_for_ms(work_ms_arr[idx]);
    }
    unsigned int block1 = gettime_msec();

    unsigned int end = gettime_msec();
    unsigned int response = start - fork_t;
    unsigned int yield_wait = yield1 - yield0;
    if (blocking_mode)
    {
        yield_wait = block1 - block0;
    }
    unsigned int turnaround = end - fork_t;

    if (response > 63) response = 63;
    if (yield_wait > 1023) yield_wait = 1023;
    if (turnaround > 65535) turnaround = 65535;

    exit((response << 26) | (yield_wait << 16) | turnaround);
}

static void
run_scenario(const char *name, int n, const int *works, int late, int blocking)
{
    cprintf("BENCH scenario %s\n", name);
    unsigned int t0 = gettime_msec();

    blocking_mode = blocking;
    for (int i = 0; i < n; i++)
    {
        if (late && i == 1)
        {
            for (int j = 0; j != 5; j++)
            {
                yield();
            }
        }

        my_idx = i;
        fork_time[i] = gettime_msec();
        work_ms_arr[i] = works[i];

        if ((pids[i] = fork()) == 0)
        {
            child_run(my_idx);
        }
        if (pids[i] < 0)
        {
            cprintf("BENCH fork failed\n");
            return;
        }
    }

    unsigned int late_delay = (late && n > 1) ? (fork_time[1] - t0) : 0;
    for (int i = 0; i < n; i++)
    {
        int code = 0;
        waitpid(pids[i], &code);
        unsigned int response = (code >> 26) & 0x3F;
        unsigned int yield_wait = (code >> 16) & 0x3FF;
        unsigned int turnaround = code & 0xFFFF;
        cprintf("BENCH result %s idx=%d pid=%d response=%u yieldwait=%u turnaround=%u\n",
                name, i, pids[i], response, yield_wait, turnaround);
    }
    if (late)
    {
        cprintf("BENCH late_delay=%u\n", late_delay);
    }
    cprintf("BENCH scenario %s done total=%u\n", name, gettime_msec() - t0);
}

int
main(void)
{
    const int simultaneous[3] = {300, 300, 300};
    const int mixed[3] = {700, 200, 200};
    const int late[2] = {700, 200};
    const int blocking[2] = {200, 200};

    run_scenario("simultaneous", 3, simultaneous, 0, 0);
    run_scenario("mixed", 3, mixed, 0, 0);
    run_scenario("late", 2, late, 1, 0);
    run_scenario("blocking", 2, blocking, 0, 1);

    cprintf("BENCH all done\n");
    return 0;
}
