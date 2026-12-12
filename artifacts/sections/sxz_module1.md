# Lab6 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2412896-石欣哲

## 1. 模块整体逻辑

Lab6 把 Lab5 中直接写在 `sched.c` 里的 FIFO 调度逻辑拆成两层：

- `kern/schedule/sched.c`：只保留通用调度流程，包括运行队列、当前调度类、`wakeup_proc()`、`schedule()` 和时钟节拍入口；
- `kern/schedule/default_sched.[ch]`、`default_sched_stride.c`：分别实现 RR 和 Stride 的具体策略，通过 `struct sched_class` 的函数指针接入通用框架。

这样进程管理、trap 返回和时钟中断都不需要知道当前用的是哪种调度算法，只调用统一的调度类接口。

本模块完成的代码工作包括：

1. `alloc_proc()` 初始化 Lab6 新增的调度字段；
2. `interrupt_handler()` 把时钟节拍交给 `sched_class_proc_tick(current)`；
3. `sched.c` 实现基于 `sched_class` 的 `schedule()`；
4. `sched_init()` 完成调度类选择和运行队列初始化；
5. 回填 Lab2–5 的 pmm、vmm、proc、switch、syscall、trap 等前置代码，使调度框架能够运行在完整的内核上。

## 2. 核心代码改动

### 2.1 `alloc_proc()` 的调度字段

Lab6 的 `struct proc_struct` 新增：

```c
struct run_queue *rq;             // 所属运行队列
list_entry_t run_link;            // 运行队列链表节点
int time_slice;                   // 剩余时间片
skew_heap_entry_t lab6_run_pool;  // Stride 斜堆节点
uint32_t lab6_stride;             // Stride 当前值
uint32_t lab6_priority;           // 进程优先级
```

在 `alloc_proc()` 中保留 Lab5 原有字段初始化，并增加：

```c
proc->rq = NULL;
list_init(&(proc->run_link));
proc->time_slice = 0;
skew_heap_init(&(proc->lab6_run_pool));
proc->lab6_stride = 0;
proc->lab6_priority = 1;
```

这些字段在进程进入运行队列前必须有确定值，否则调度类可能操作未初始化的链表节点或斜堆节点。

### 2.2 `interrupt_handler()` 的时钟接入

Lab6 的时钟中断不再直接修改某一种调度算法的状态，而是统一调用：

```c
if (irq == IRQ_S_TIMER) {
    clock_set_next_event();
    ticks++;
    if (ticks % TICK_NUM == 0) {
        print_ticks();
    }
    if (current != NULL) {
        sched_class_proc_tick(current);
    }
}
```

`sched_class_proc_tick()` 对普通进程调用当前调度类的 `proc_tick()`，对 `idleproc` 则直接设置 `need_resched = 1`。这样 RR 和 Stride 只需要各自实现时间片处理，不需要修改中断处理函数。

### 2.3 `schedule()` 与 `sched_init()`

`schedule()` 不再扫描 `proc_list`，而是通过调度类完成：

```c
current->need_resched = 0;
if (current->state == PROC_RUNNABLE) {
    sched_class_enqueue(current);
}
if ((next = sched_class_pick_next()) != NULL) {
    sched_class_dequeue(next);
}
if (next == NULL) {
    next = idleproc;
}
next->runs++;
if (next != current) {
    proc_run(next);
}
```

`sched_init()` 负责选择调度类并初始化全局运行队列：

```c
sched_class = &stride_sched_class;   // 最终使用 Stride
rq = &__rq;
rq->max_time_slice = MAX_TIME_SLICE;
sched_class->init(rq);
cprintf("sched class: %s\n", sched_class->name);
```

如需验证 RR，只需把 `sched_class` 指向 `default_sched_class`，通用调度流程不变。

## 3. 六项分析

### 3.1 调度类结构体 `struct sched_class`

`struct sched_class` 用五个函数指针描述一种调度策略：

| 成员 | 作用 | 调用时机 |
|---|---|---|
| `name` | 调度类名称 | `sched_init()` 打印、测试断言 |
| `init(rq)` | 初始化运行队列 | `sched_init()` 选择调度类后调用一次 |
| `enqueue(rq, proc)` | 把进程放入运行队列 | 进程变为 `PROC_RUNNABLE` 时，如 `wakeup_proc()`、`schedule()` 重新入队当前进程 |
| `dequeue(rq, proc)` | 从运行队列取出进程 | `schedule()` 选中 `next` 后；进程阻塞或退出时 |
| `pick_next(rq)` | 选择下一个进程 | `schedule()` 中调用；队列为空返回 `NULL` |
| `proc_tick(rq, proc)` | 处理一次时钟节拍 | 时钟中断中经 `sched_class_proc_tick()` 调用 |

使用函数指针而不是固定函数，有几个直接好处：

- `sched.c` 只依赖接口，不依赖 RR 或 Stride 的内部数据结构；
- 增加新算法时不需要修改 `schedule()`、`wakeup_proc()` 和 trap 代码；
- 测试程序可以直接调用某个调度类的接口，验证队列行为；
- 通过修改 `sched_class` 指针即可切换策略，便于比较不同算法。

### 3.2 `struct run_queue` 在 Lab5 与 Lab6 中的差异

Lab5 的调度逻辑直接扫描全局 `proc_list`，没有独立的运行队列结构；进程的 `need_resched` 和时间片处理也写在 FIFO 调度代码里。

Lab6 增加了：

```c
struct run_queue {
    list_entry_t run_list;             // 链表队列
    unsigned int proc_num;             // 队列中的进程数
    int max_time_slice;                // 最大时间片
    skew_heap_entry_t *lab6_run_pool;  // Stride 斜堆
};
```

同时 `proc_struct` 增加 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`。

需要同时支持链表和斜堆，是因为两类算法的“取下一个”语义不同：

- RR/FIFO 需要按入队顺序取队首，链表 `list_add_before`/`list_next` 最直接；
- Stride 需要每次取 `stride` 最小的进程，斜堆 `skew_heap_insert`/`skew_heap_remove` 可以在 O(log n) 内完成插入、删除和取最小。

如果只用链表，Stride 每次 `pick_next` 都要扫描整个队列；如果只用斜堆，RR 的 FIFO 顺序又不好表达。因此 Lab6 在运行队列中同时保留两种结构，由具体调度类决定使用哪一种，未使用的字段保持为空。

### 3.3 `sched_init()`、`wakeup_proc()` 和 `schedule()` 的变化

**`sched_init()`**：

- Lab5 直接初始化 FIFO 所需的全局状态；
- Lab6 先选择 `sched_class`，再初始化 `rq->max_time_slice`，最后调用 `sched_class->init(rq)`。调度类负责自己的队列初始化，框架不关心是链表还是斜堆。

**`wakeup_proc()`**：

- Lab5 只把进程状态改成 `PROC_RUNNABLE`；
- Lab6 在状态改变后，如果进程不是 `current`，调用 `sched_class_enqueue(proc)` 把它加入运行队列；如果已经是 `PROC_RUNNABLE`，只给出警告，避免重复入队。

**`schedule()`**：

- Lab5 扫描 `proc_list` 选择下一个可运行进程；
- Lab6 先按需把 `current` 重新入队，再调用 `sched_class_pick_next()` 选择，选中后 `sched_class_dequeue()` 取出，最后统一调用 `proc_run()`。

这样 `sched.c` 中不再出现任何 RR/Stride 特有的链表或斜堆操作，算法变化被限制在各自的调度类文件内。

### 3.4 调度类初始化流程

内核启动顺序为：

```text
kern_init
  -> pmm_init
  -> pic_init / idt_init
  -> vmm_init
  -> sched_init
  -> proc_init
  -> clock_init / intr_enable
  -> cpu_idle
```

`sched_init()` 的执行顺序：

1. 初始化 `timer_list`；
2. 把 `sched_class` 指向选定的调度类（当前为 `stride_sched_class`）；
3. 让全局 `rq` 指向静态的 `__rq`；
4. 设置 `rq->max_time_slice = MAX_TIME_SLICE`；
5. 调用 `sched_class->init(rq)` 初始化运行队列；
6. 打印 `sched class: ...`。

随后 `proc_init()` 创建 `idleproc` 和 `initproc`，`idleproc->need_resched` 被置 1；进入 `cpu_idle()` 后第一次 `schedule()` 就会通过已绑定的调度类选择 `initproc`。

`default_sched_class` 和 `stride_sched_class` 都是全局 `struct sched_class` 对象，其中的函数指针在编译期绑定到各自实现；`sched_init()` 只保存一个指向它们的指针，后续所有调度操作都通过这个指针调用。

### 3.5 进程调度流程

```text
时钟中断
  -> interrupt_handler()
       -> clock_set_next_event()
       -> ticks++
       -> sched_class_proc_tick(current)
            -> sched_class->proc_tick(rq, current)
                 -> time_slice--
                 -> time_slice == 0 时 need_resched = 1

trap 返回用户态 / cpu_idle / do_wait 等调度点
  -> 检查 need_resched
       -> schedule()
            -> current->need_resched = 0
            -> current 为 RUNNABLE 时 sched_class_enqueue(current)
            -> next = sched_class_pick_next()
            -> sched_class_dequeue(next)
            -> next 为空则使用 idleproc
            -> next->runs++
            -> proc_run(next)
                 -> 切换 current
                 -> 写 satp、刷新 TLB
                 -> switch_to(&prev->context, &next->context)
```

`need_resched` 是“需要重新调度”的延迟标志：时钟中断只负责设置它，不在中断上下文里直接切换进程；真正切换发生在 trap 返回、`cpu_idle()`、`do_wait()` 等安全调度点。这样可以把“发现需要调度”和“执行上下文切换”分开，避免在中断处理过程中破坏当前栈和 trapframe。

### 3.6 调度算法切换机制

增加一种新调度算法时，需要做三件事：

1. 新建调度类实现文件，完成 `init/enqueue/dequeue/pick_next/proc_tick` 五个函数；
2. 定义对应的 `struct sched_class` 对象，例如 `stride_sched_class`；
3. 在 `sched_init()` 中把 `sched_class` 指向新对象。

如果新算法需要额外的进程字段或运行队列结构，还需要在 `proc_struct`/`run_queue` 中增加字段并在 `alloc_proc()` 中初始化；Lab6 已经为 Stride 预留了 `lab6_run_pool`、`lab6_stride`、`lab6_priority` 和 `lab6_run_pool` 指针。

当前框架便于切换的原因：

- `schedule()` 只调用统一的类接口，不包含算法分支；
- 调度类的数据结构由类自己维护，框架只持有 `rq` 指针；
- 测试程序可以独立调用某个类，不需要改内核启动流程；
- 切换算法只需改 `sched_init()` 的一行指针赋值，其他调度路径不变。

## 4. 当前验证状态

- `make`：所有源码编译通过，最终链接只缺 `stride_sched_class`，需要罗茜完成 Stride 模块；
- `make grade`：还需要贺佳怡的 `default_sched_class`（RR），之后才能跑 `[Test RR Scheduler] PASS`、`[Test Stride Scheduler] PASS` 和 `priority`；
- 最终验收环境：GCC 15.1.0 + QEMU 4.1.1（本机集成），以及罗茜的 GCC 10.2.0 + QEMU 4.1.1 复现环境。
