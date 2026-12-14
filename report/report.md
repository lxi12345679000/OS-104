# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 6：进程调度 |
| **小组成员** | 2412896-石欣哲、2412105-贺佳怡、2412634-罗茜 |
| **完成日期** | 2026-12-12 |

### 小组分工

| 成员 | 负责的模块 |
|------|------------|
| 2412896-石欣哲 | 功能模块一：调度器框架、`alloc_proc` 调度字段、`interrupt_handler`、`schedule()`/`sched_init()`；Lab2–5 公共回填；统一测评与最终集成 |
| 2412105-贺佳怡 | 功能模块二：RR 调度器；Challenge 1：FIFO / 非抢占 SJF / SRTF / 静态优先级 |
| 2412634-罗茜 | 功能模块三：斜堆版 Stride、链表版 Stride；Challenge 2：简化 CFS |

报告分工：各成员撰写本人模块，石欣哲负责汇总、代码集成、统一测评与最终 `make grade`。

---

## 一、实验目的

1. 理解操作系统的调度管理机制和调度器框架。
2. 实现 Round-Robin 调度算法，并接入 `sched_class` 调度框架。
3. 实现 Stride Scheduling，理解优先级与 CPU 时间份额的关系。
4. 比较 RR、两版 Stride 以及附加调度策略在统一负载下的表现。

---

## 二、实验环境

| 成员 | 宿主系统 | 交叉编译器 | 模拟器 | 编辑器 |
|---|---|---|---|---|
| 2412896-石欣哲 | WSL Ubuntu 24.04 | riscv64-unknown-elf-gcc 15.1.0 | QEMU 4.1.1 | VS Code + WSL |
| 2412105-贺佳怡 | Windows + WSL2 Ubuntu | riscv64-unknown-elf-gcc 13.2.0 | QEMU 8.2.2 | VS Code + WSL |
| 2412634-罗茜 | Intel Mac + Docker Ubuntu 22.04.5 | riscv64-unknown-elf-gcc 10.2.0 | QEMU 4.1.1 | VS Code + Docker |

| 成员 | AI 编程工具 | 底层模型 |
|---|---|---|
| 2412896-石欣哲 | Claude Code | DeepSeek-v4-flash |
| 2412105-贺佳怡 | Claude Code | DeepSeek-V4-Pro |
| 2412634-罗茜 | Claude Code | DeepSeek-V4-Pro |

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

Lab6 围绕“把调度策略从通用调度流程中解耦”展开。Lab5 的 `sched.c` 直接实现 FIFO 扫描；Lab6 将它拆成两层：

- `sched.c` 只负责运行队列、当前调度类、`wakeup_proc()`、`schedule()` 和时钟节拍入口；
- `sched_class` 的具体实现负责 RR、Stride、CFS 等策略。

进程状态变化、trap 返回和时钟中断都通过统一接口触发调度，不直接依赖某一种算法。

### 2.2 功能的逐步实现

1. 先补回 Lab2–5 的 pmm、vmm、proc、switch、syscall、trap 前置代码，保证 Lab6 能运行在完整的进程管理基础上；
2. 在 `alloc_proc()` 中初始化 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority` 等调度字段；
3. 在 `interrupt_handler()` 中把时钟节拍交给 `sched_class_proc_tick()`；
4. 在 `sched.c` 中实现基于 `sched_class` 的 `schedule()`，并在 `sched_init()` 中选择最终调度类；
5. 分别实现 RR、Stride、链表版 Stride 和 CFS，并通过 `default_sched_class`、`stride_sched_class` 等对象接入框架；
6. 用 `priority`、`test_lab6` 和统一负载验证调度顺序、优先级份额、内存回收和评分检查。

---

## 四、实验内容与实现

### 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2412896-石欣哲

**需要实现/修改的函数：** `alloc_proc()`、`interrupt_handler()`、`schedule()`、`sched_init()`。


**负责人：** 2412896-石欣哲

#### 模块功能描述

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

#### 最终提示词

完整提示词见 `prompt.md` 中“2412896-石欣哲”的 1.1–1.3。

#### 实现迭代过程

生成结果与修正记录见 `prompt.md` 1.1–1.3。

#### 核心代码改动

##### 2.1 `alloc_proc()` 的调度字段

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

##### 2.2 `interrupt_handler()` 的时钟接入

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

##### 2.3 `schedule()` 与 `sched_init()`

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
sched_class = &LAB6_SCHED_CLASS;
rq = &__rq;
rq->max_time_slice = MAX_TIME_SLICE;
sched_class->init(rq);
cprintf("sched class: %s\n", sched_class->name);
```

默认选择斜堆版 Stride。验证 RR 时，可在清理构建缓存后用 `make build-priority LAB6_SCHED_CLASS=default_sched_class` 选择 RR。

#### 六项分析

##### 3.1 调度类结构体 `struct sched_class`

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

##### 3.2 `struct run_queue` 在 Lab5 与 Lab6 中的差异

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

##### 3.3 `sched_init()`、`wakeup_proc()` 和 `schedule()` 的变化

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

##### 3.4 调度类初始化流程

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

##### 3.5 进程调度流程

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

##### 3.6 调度算法切换机制

增加一种新调度算法时，需要做三件事：

1. 新建调度类实现文件，完成 `init/enqueue/dequeue/pick_next/proc_tick` 五个函数；
2. 定义对应的 `struct sched_class` 对象，例如 `stride_sched_class`；
3. 在头文件声明该对象，并在编译时通过 `LAB6_SCHED_CLASS` 选择它。

如果新算法需要额外的进程字段或运行队列结构，还需要在 `proc_struct`/`run_queue` 中增加字段并在 `alloc_proc()` 中初始化；Lab6 已经为 Stride 预留了 `lab6_run_pool`、`lab6_stride`、`lab6_priority` 和 `lab6_run_pool` 指针。

当前框架便于切换的原因：

- `schedule()` 只调用统一的类接口，不包含算法分支；
- 调度类的数据结构由类自己维护，框架只持有 `rq` 指针；
- 测试程序可以独立调用某个类，不需要改内核启动流程；
- 切换算法只需改 `sched_init()` 的一行指针赋值，其他调度路径不变。

#### 测试验证

- `make`：所有源码编译通过，`stride_sched_class` 已由罗茜的 Stride 模块补齐；
- `make grade`：最终 lab6 在 GCC 15.1.0 + QEMU 4.1.1 上通过 `RR Scheduler`、`Stride Scheduler` 和 `priority`，Total Score 60/60；
- 最终验收环境：GCC 15.1.0 + QEMU 4.1.1（本机集成），以及罗茜的 GCC 10.2.0 + QEMU 4.1.1 复现环境。


---

### 功能模块二：RR 调度器

**负责人：** 2412105-贺佳怡  
**代码位置：** `code/kern/schedule/default_sched.c`  
**个人分支：** `feat/lab6-rr-hjy`（基于 `origin/lab6`）

**需要实现/修改的函数：** `RR_init()`、`RR_enqueue()`、`RR_dequeue()`、`RR_pick_next()`、`RR_proc_tick()` 和 `default_sched_class`。

#### 模块功能描述

本模块在 Lab6 的 `sched_class` 框架下实现 Round-Robin（RR）调度类：

- `RR_init`：初始化运行队列；
- `RR_enqueue`：按 FIFO 规则入队并补充时间片；
- `RR_dequeue`：从运行队列删除；
- `RR_pick_next`：选择队首进程；
- `RR_proc_tick`：每个时钟节拍递减时间片；
- `struct sched_class default_sched_class`，类名为 `RR_scheduler`。

`default_sched_class` 与 Stride 的 `stride_sched_class` 通过同一组函数指针接入
`kern/schedule/sched.c`，切换算法只需修改 `sched_init()` 中的一次赋值。

#### 最终提示词

完整提示词见 `prompt.md` 中“2412105-贺佳怡”部分。

#### 实现迭代过程

生成结果与修正记录见 `prompt.md` 中 RR 的“生成代码中的问题与修复”。

#### 实现说明

##### 2.1 数据结构与关键链表操作

RR 只使用 `struct run_queue` 中的 `run_list`、`proc_num` 和
`max_time_slice`。每个进程通过 `proc_struct.run_link` 挂到队列上。

| 操作 | 代码 | 作用 |
|---|---|---|
| 初始化 | `list_init(&rq->run_list)` | 建立空的双向循环链表 |
| 入队 | `list_add_before(&rq->run_list, &proc->run_link)` | 插入到 head 之前，即队尾，保持 FIFO |
| 取队首 | `list_next(&rq->run_list)` | 返回 head 的下一个节点 |
| 删除 | `list_del_init(&proc->run_link)` | 从链表摘下并把节点重新初始化 |
| 节点转进程 | `le2proc(le, run_link)` | 由链表节点取回 `proc_struct` |

`pick_next` 只读取队首、不删除节点；`schedule()` 在调用
`sched_class_pick_next()` 之后调用 `sched_class_dequeue(next)`。这样
“选择”和“移除”分开，测试可以在 `pick_next` 之后继续检查该进程。

##### 2.2 五个接口

```c
static void RR_init(struct run_queue *rq) {
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
}

static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc) {
    assert(list_empty(&proc->run_link));
    list_add_before(&rq->run_list, &proc->run_link);
    if (proc->time_slice == 0 || proc->time_slice > rq->max_time_slice)
        proc->time_slice = rq->max_time_slice;
    proc->rq = rq;
    rq->proc_num++;
}

static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc) {
    assert(!list_empty(&proc->run_link) && proc->rq == rq);
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *RR_pick_next(struct run_queue *rq) {
    list_entry_t *le = list_next(&rq->run_list);
    return le == &rq->run_list ? NULL : le2proc(le, run_link);
}

static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc) {
    if (proc->time_slice > 0) proc->time_slice--;
    if (proc->time_slice == 0) proc->need_resched = 1;
}
```

##### 2.3 边界处理

- **空队列**：`RR_pick_next` 返回 `NULL`；`schedule()` 随后回退到
  `idleproc`，不会解引用空节点。
- **时间片耗尽**：`RR_proc_tick` 递减到 0 时只设置
  `need_resched = 1`，不在中断上下文直接切换；真正的切换发生在 trap
  返回、`cpu_idle()`、`do_wait()` 等安全调度点。
- **重新入队**：`schedule()` 先把 `current` enqueue 再 pick；enqueue 发现
  `time_slice == 0` 时自动补满，因此刚耗尽时间片的进程不会以 0 时间片
  再次运行。
- **重复入队**：`RR_enqueue` 用 `assert(list_empty(&proc->run_link))`
  拒绝同一进程重复入队。正常路径由两方面保证：`wakeup_proc()` 对已经是
  `PROC_RUNNABLE` 的进程只警告、不 enqueue；`schedule()` 在重新入队前
  已经 dequeue 过 `current`。
- **idleproc**：`sched_class_enqueue()` 和 `sched_class_proc_tick()` 都会
  跳过 `idleproc`；`sched_class_proc_tick()` 对 idleproc 直接置
  `need_resched`。因此 RR 的队列里只有普通进程。

#### 与 Lab5 的同名函数变化

Lab5 的 `schedule()` 直接扫描全局 `proc_list`，把 FIFO 策略、运行队列和
上下文切换写在同一处；进程的时间片也由时钟中断直接修改。

Lab6 的 `schedule()` 改为：

```c
current->need_resched = 0;
if (current->state == PROC_RUNNABLE)
    sched_class_enqueue(current);
if ((next = sched_class_pick_next()) != NULL)
    sched_class_dequeue(next);
if (next == NULL)
    next = idleproc;
next->runs++;
if (next != current)
    proc_run(next);
```

变化的原因是**策略与机制分离**：`schedule()` 只负责“重新入队当前进程 →
选择下一个 → 出队 → 切换”，不关心队列是链表还是斜堆、选择依据是 FIFO
还是 stride。这样 RR 和 Stride 可以共用同一套进程管理、trap 返回和时钟
中断代码，新增算法不需要改 `sched.c`。RR 的队列操作全部收敛在
`default_sched.c`，也避免 Lab5 中“扫描 `proc_list` 时还要判断状态”的
隐式耦合。

#### RR 分析

##### 4.1 优点

- 实现简单，只需一个 FIFO 链表和 O(1) 的入队/出队/取队首。
- 公平：所有可运行进程按顺序获得 CPU，等待时间有上界，不会饥饿。
- 响应时间可预测，适合分时交互和批处理混合的通用负载。
- 与优先级无关，不需要估计运行时间，工程上容易部署。

##### 4.2 缺点

- 不区分进程重要性，高优先级或交互进程不能优先获得 CPU。
- 平均周转时间通常不如 SJF/SRTF，短任务可能排在大任务后面。
- 时间片过小会导致频繁上下文切换，TLB/缓存失效，有效吞吐下降。
- 对 I/O 密集型进程不友好：它可能每次只用很短 CPU 就阻塞，却仍按
  固定时间片排队。

##### 4.3 时间片大小的影响

以 `MAX_TIME_SLICE = 5` 个 tick 为例：

- 时间片过小（如 1 tick）：轮转快、响应好，但切换开销占比高；
  QEMU 下会明显看到 `switch_to` 次数增加。
- 时间片过大（如 100 tick）：退化为 FIFO，短任务和交互进程等待变长，
  公平性仍在但响应性变差。
- 5 tick 是折中：既能让 5 个 CPU 密集型子进程在一秒内多次轮转，又不会
  把大部分时间花在上下文切换上。实际系统还会根据进程类型动态调整
  （交互进程小时间片、CPU 密集型大时间片）。

#### 验证

##### 5.1 单元测试（tools/test_lab6.c）

测试由 `tools/inject.py` 注入到临时评分副本的 `sched_init()` 末尾，验证：

| 场景 | 断言 |
|---|---|
| 初始化 | `proc_num == 0`，`max_time_slice == MAX_TIME_SLICE` |
| 入队 | `proc_num == 1`，`time_slice == MAX_TIME_SLICE` |
| 选择 | `pick_next()` 返回刚入队的 pid 100 |
| 时间片耗尽 | `time_slice: 1 → 0`，`need_resched == 1` |
| 出队 | `proc_num == 0` |
| 类名 | `strcmp(name, "RR_scheduler") == 0` |

实际运行输出（GCC 13.2.0，`qemu-system-riscv64` 4.1.1 / OpenSBI v0.4）：

```text
check_vmm() succeeded.
sched class: RR_scheduler
[Test RR Scheduler] PASS
++ setup timer interrupts
```

##### 5.2 priority 负载下的轮转记录

在最终 `lab6` 上用 `LAB6_SCHED_CLASS=default_sched_class` 构造包含
`priority` 用户程序的镜像（`make build-priority`）。`priority` 创建 5 个
CPU 密集型子进程并分别设置 priority 1~5；RR 不读取 priority，因此预期
5 个子进程的 `acc` 计数大致相等，而不会像 Stride 那样按 1:2:3:4:5 分配。

实际运行输出（最终 lab6，GCC 13.2.0 + QEMU 4.1.1）：

```text
sched class: RR_scheduler
++ setup timer interrupts
kernel_execve: pid = 2, name = "priority".
set priority to 6
main: fork ok,now need to wait pids.
set priority to 1
set priority to 2
set priority to 3
set priority to 4
set priority to 5
100 ticks
100 ticks
child pid 7, acc 400000, time 2010
child pid 3, acc 408000, time 2020
child pid 4, acc 408000, time 2020
child pid 5, acc 416000, time 2030
child pid 6, acc 412000, time 2030
main: pid 3, acc 408000, time 2030
main: pid 4, acc 408000, time 2030
main: pid 5, acc 416000, time 2040
main: pid 6, acc 412000, time 2040
main: pid 7, acc 400000, time 2040
main: wait pids over
sched result: 1 1 1 1 1
all user-mode processes have quit.
init check memory pass.
```

5 个子进程的 `acc` 在 400000～416000 之间，最大差异约 4%，`sched result`
为 `1 1 1 1 1`。这说明 RR 完全不读取 `lab6_priority`，5 个 CPU 密集型进程
在 2 秒窗口内近似均分 CPU；`100 ticks` 是 `print_ticks()` 的正常周期输出。
作为对照，Stride 在同样负载下应得到接近 1:2:3:4:5 的比例。

> **环境说明：** 早期验证时 `origin/lab6` 的 `kern/trap/trapentry.S` 中
> `RESTORE_ALL` 和 `__alltraps → trap` 还是空的 Lab3/Lab5 占位注释，
> 内核会停在 `++ setup timer interrupts` 之后。最终 `lab6` 已由石欣哲用
> Lab5 提交 `1e619bc` 的版本回填，RR 与 `priority` 负载都能正常跑完。
>
> **QEMU 版本：** 本机 `/usr/bin/qemu-system-riscv64` 是 8.2.2（OpenSBI
> v1.3），但本实验 `libs/sbi.h` 使用旧版 SBI 调用（a7=EID），OpenSBI 1.3
> 下内核没有任何控制台输出；改用 4.1.1（OpenSBI v0.4）后日志正常。因此
> 本文的 QEMU 记录均来自 4.1.1，与石欣哲/罗茜的最终评分环境一致。若必须
> 在 QEMU 8.2.2 上跑，需要把 `libs/sbi.h` 改成 SBI v0.2+（a6=FID）调用，
> 这属于公共代码，未在本分支修改。

##### 5.3 复跑命令

最终 `lab6` 通过 `LAB6_SCHED_CLASS` 在编译期选择调度类，切回 RR 不需要
再修改 `sched_init()`：

```bash
cd code
make clean
make build-priority LAB6_SCHED_CLASS=default_sched_class
timeout 12s make qemu </dev/null
```

最终在集成后的 `lab6` 上运行 `make grade`（GCC 15.1.0 + QEMU 4.1.1），
结果：

```text
RR Scheduler:       OK
Stride Scheduler:   OK
priority:           OK
Total Score:        60/60
```

完整日志见 logs/make_grade_lab6.txt（归档于提交历史）。

#### Challenge 1：FIFO / SJF / SRTF / 静态优先级

指导书 Challenge 1 的要求是“实现尽可能多的基本调度算法，并设计测试用例，
定量分析不同指标上的差异，说明适用范围”。本实验在
`default_sched.c` 中实现了四种附加策略，**不新增源文件、不修改 Makefile、
不修改 `proc.h`/`proc.c` 等公共结构**；仅在共享的 `default_sched.h` 中
补充四个 `extern` 声明，使最终 `LAB6_SCHED_CLASS` 能按名字选择这些类。
因此不会和石欣哲的公共构建、罗茜的 Stride 文件冲突。

##### 6.1 字段复用约定

新增 burst/剩余时间字段需要改 `proc_struct`，不在本模块的修改范围内。
四种策略复用已有字段：

| 字段 | Challenge 1 中的含义 |
|---|---|
| `lab6_stride` | 作业总 CPU burst（0 表示未知） |
| `time_slice` | 剩余 CPU 时间 |
| `lab6_priority` | 静态优先级（越大越优先） |

测试负载在 enqueue 前显式设置 `lab6_stride` 和 `time_slice`。普通内核线程
的 `lab6_stride` 为 0，SJF/SRTF 会退化为 `MAX_TIME_SLICE`，等价于 FIFO；
这是“不改公共结构”的代价，已在代码注释中说明。

##### 6.2 四种策略的实现

| 策略 | 入队 | `pick_next` | `proc_tick`（抢占行为） |
|---|---|---|---|
| `FIFO_scheduler` | 队尾，不处理时间片 | 队首 | 空操作，非抢占 |
| `SJF_scheduler` | 队尾，首次入队记录总 burst | 总 burst 最小者 | 只扣剩余时间，不抢占 |
| `SRTF_scheduler` | 队尾，保留剩余时间 | 剩余时间最小者 | 扣剩余时间；若有其他进程剩余更少则置 `need_resched` |
| `Priority_scheduler` | 队尾；补满时间片；更高优先级到达时置 `need_resched` | `lab6_priority` 最大者，同级 FIFO | 时间片耗尽置 `need_resched`，同级进程轮转 |

`pick_next` 都用严格 `<` / `>` 比较，因此键值相同时保留队列中靠前的进程，
天然按 FIFO 打破平局。除 FIFO 外，运行队列仍按入队顺序挂链，选择时扫描
链表；四种策略的 `dequeue` 和队列状态维护复用同一组 helper。

##### 6.3 测试负载与指标

测试在临时评分副本中作为内核启动测试运行（不提交），直接调用真实的
`sched_class` 实现，按 tick 模拟进程到达、运行、抢占和完成，统计：

- 等待时间 = 完成时间 − 到达时间 − burst；
- 周转时间 = 完成时间 − 到达时间；
- 响应时间 = 首次运行时间 − 到达时间。

三组负载：

1. **W1-same-mixed**：4 个进程同时到达，burst = {8, 4, 2, 1}，priority = 1~4；
2. **W2-short-late**：长作业 burst 10 在 t=0 到达，短作业 burst 2 在 t=1 到达；
3. **W3-priority**：4 个进程同时到达、burst 都为 4，priority = 1~4。

##### 6.4 定量结果

```text
[Challenge1] W1-same-mixed RR_scheduler wait=8.0 turn=11.7 resp=6.2 order=101,102,103,100
[Challenge1] W1-same-mixed FIFO_scheduler wait=8.5 turn=12.2 resp=8.5 order=100,101,102,103
[Challenge1] W1-same-mixed SJF_scheduler wait=2.7 turn=6.5 resp=2.7 order=103,102,101,100
[Challenge1] W1-same-mixed SRTF_scheduler wait=2.7 turn=6.5 resp=2.7 order=103,102,101,100
[Challenge1] W1-same-mixed Priority_scheduler wait=2.7 turn=6.5 resp=2.7 order=103,102,101,100
[Challenge1] W2-short-late RR_scheduler wait=3.0 turn=9.0 resp=2.0 order=101,100
[Challenge1] W2-short-late FIFO_scheduler wait=4.5 turn=10.5 resp=4.5 order=100,101
[Challenge1] W2-short-late SJF_scheduler wait=4.5 turn=10.5 resp=4.5 order=100,101
[Challenge1] W2-short-late SRTF_scheduler wait=1.5 turn=7.5 resp=0.5 order=101,100
[Challenge1] W2-short-late Priority_scheduler wait=1.5 turn=7.5 resp=0.5 order=101,100
[Challenge1] W3-priority RR_scheduler wait=6.0 turn=10.0 resp=6.0 order=100,101,102,103
[Challenge1] W3-priority FIFO_scheduler wait=6.0 turn=10.0 resp=6.0 order=100,101,102,103
[Challenge1] W3-priority SJF_scheduler wait=6.0 turn=10.0 resp=6.0 order=100,101,102,103
[Challenge1] W3-priority SRTF_scheduler wait=6.0 turn=10.0 resp=6.0 order=100,101,102,103
[Challenge1] W3-priority Priority_scheduler wait=6.0 turn=10.0 resp=6.0 order=103,102,101,100
========== Challenge 1 test done ==========
```

说明：W1 中 priority 恰好与 burst 反向（priority 越大 burst 越小），所以
SJF、SRTF、Priority 的顺序相同；W3 中 burst 全相等，只有 Priority 改变了
完成顺序，可区分“按 burst”与“按优先级”。

##### 6.5 差异与适用范围

- **FIFO**：实现最简单、无抢占、切换最少；但短作业排在大作业后面时等待
  时间被放大（W1 平均等待 8.5，W2 短作业等待 9 tick），适合作业长度接近、
  吞吐优先的批处理场景。
- **SJF（非抢占）**：在已知 burst 时平均周转时间最优（W1 从 12.2 降到 6.5），
  但不能响应晚到的短作业（W2 与 FIFO 相同），且需要预测 burst，长作业可能
  饥饿，适合可预估运行时间的批处理。
- **SRTF（抢占）**：晚到短作业能立即抢占（W2 响应从 4.5 降到 0.5），适合
  交互/短任务混合负载；代价是切换更频繁、长作业等待变长、仍需 burst 预测。
- **静态优先级**：能表达进程重要性（W3 高优先级先完成），适合有明确服务
  等级的实时/系统进程场景；低优先级可能饥饿，工程上需要 aging 或配额。
- **RR**：不依赖 burst、无饥饿、响应有上界，适合通用分时；但不区分重要性，
  平均周转通常不如 SJF/SRTF（W1 周转 11.7 高于 6.5）。

> 测试按 tick 粒度模拟，W2 中 SRTF 在短作业到达后的下一个 tick 才完成抢占，
> 因此绝对数值比理论值晚 1 个 tick；这不影响策略之间的相对比较。

##### 6.6 如何选择 Challenge 1 的策略

四种策略的 `struct sched_class` 对象都是全局符号：
`fifo_sched_class`、`sjf_sched_class`、`srtf_sched_class`、
`prio_sched_class`，并已在 `default_sched.h` 中声明。最终 `lab6` 的
`LAB6_SCHED_CLASS` 编译选项可以直接按名字选择：

```bash
cd code
make clean
make build-priority LAB6_SCHED_CLASS=fifo_sched_class
# 也可以换成 sjf_sched_class / srtf_sched_class / prio_sched_class
timeout 30s make qemu </dev/null
```

不传 `LAB6_SCHED_CLASS` 时仍以 `stride_sched_class` 为默认调度类；
`make grade` 只检查 RR 和 Stride，新增的四个类不会改变默认调度行为。

##### 6.7 QEMU 实际运行对照

用 `priority.c` 在最终 `lab6` 上对比 RR 和 FIFO；两者都不读取
`lab6_priority`，但抢占行为不同：

```bash
# RR
make clean
make build-priority LAB6_SCHED_CLASS=default_sched_class
timeout 30s make qemu </dev/null

# FIFO（非抢占）
make clean
make build-priority LAB6_SCHED_CLASS=fifo_sched_class
timeout 30s make qemu </dev/null
```

实测结果（GCC 13.2.0 + QEMU 4.1.1）：

| 策略 | 5 个子进程的 acc | `sched result` |
|---|---|---|
| RR | 392000, 392000, 380000, 416000, 416000 | `1 1 1 1 1` |
| FIFO | 2024000, 4000, 4000, 4000, 4000 | `1 0 0 0 0` |

RR 让 5 个子进程在 2 秒窗口内轮流执行，acc 接近均分。FIFO 非抢占，第一个
子进程独占 CPU 直到自己的 2 秒窗口结束；其余进程在排队期间
`gettime_msec()` 已经超过 2000 ms，被调度后只累加 4000 就退出，因此
`sched result` 为 `1 0 0 0 0`。这与 6.5 的结论一致：FIFO 对“同时到达、
各有响应时限”的负载会产生明显的护航效应（convoy effect），RR 则能让所有
进程都获得执行机会。


---

### 功能模块三：Stride 与 CFS

**负责人：** 2412634-罗茜

**需要实现/修改的函数：** `proc_stride_comp_f()`、`stride_init()`、`stride_enqueue()`、`stride_dequeue()`、`stride_pick_next()`、`stride_proc_tick()`、`stride_sched_class`，以及链表版 Stride 和简化 CFS。

#### 模块功能描述

实现斜堆版 Stride、链表扫描版 Stride 和简化 CFS，验证调度顺序、32 位 stride 回绕、长期休眠任务重新入队及按权重分配 CPU 的行为。专项测试在 Intel Mac 上的 Docker Ubuntu 22.04.5 中运行，使用 SiFive RISC-V GCC 10.2.0 和 QEMU 4.1.1。实现提交为 `6e3332b`。[实现提交](https://github.com/lxi12345679000/OS-104/commit/6e3332bd3916e2c899b639d6029fac9008a0a7dd)

#### 最终提示词

完整提示词与验证记录见 `prompt.md` 中“2412634-罗茜”部分。

#### 实现迭代过程

生成结果、验证过程与问题记录见 `prompt.md` 中“2412634-罗茜”部分。

#### Stride 调度实现

两版都通过 `sched_class` 的五个回调接入框架。初始化清空运行队列和进程计数，入队和出队同步维护 `proc->rq` 与 `rq->proc_num`。选取时返回 stride 最小的进程并累加步长，框架随后将其出队。相同 stride 用 PID 决定先后。时钟回调递减剩余时间片，耗尽时设置 `need_resched`。空队列返回 `NULL`，零优先级按 1 处理，步长下限为 1。

- **斜堆版**使用 `lab6_run_pool` 存放就绪进程，从堆根取得最小值，出队后清理堆节点。
- **链表版**复用 `run_list` 和 `run_link`，每次遍历队列寻找最小值，选取成本为 O(n)。两版共用比较、步长更新和时钟节拍逻辑，数据结构是主要差异。

##### 32 位回绕与长期份额

设一轮开始时所有就绪任务的真实 stride 落在区间 `[m, m + PASS_MAX]`，其中 `m` 是最小 stride，`PASS_MAX` 是最大步长。本轮只给最小项增加步长，更新后的值仍落在这个区间内，因而最大值与最小值的差仍不超过 `PASS_MAX`。对初始 stride 相同、持续就绪的任务，可以逐轮归纳。

32 位环上的顺序判定要求两值的真实差小于半环，因此取 `BIG_STRIDE = 2^31 − 1`。比较时先做 32 位无符号减法，再用差值所在的半环判断大小。长时间休眠可能使旧的低 32 位看起来仍在有效区间，入队时因此还要用 64 位虚拟时间判断其是否过旧，并在需要时把旧值抬到当前下限。

若任务持续可运行且每次用满同长时间片，经过 `n_i` 次调度后，任务 `i` 的虚拟进度增加 `n_i × pass_i`。任务间的进度差有界，所以长期调度次数之比趋近于步长的反比。步长按 `BIG_STRIDE / priority` 取整并设置下限 1，常用权重下的 CPU 份额近似与优先级成正比。

#### Challenge 2：简化 CFS

单核运行队列按虚拟运行时间排序，调度时取队首。实际运行一 tick 后，当前进程的虚拟运行时间增加 `2^32 / max(weight, 1)`。权重越大，每 tick 增长越慢。当队首任务的虚拟运行时间小于或等于当前任务时，设置 `need_resched`，由通用调度路径完成切换。新进程和唤醒进程入队时，虚拟运行时间至少取队列的当前下限，避免积累过多休眠优势。这个版本采用排序链表，插入成本为 O(n)，适用于本实验的单核场景。

#### 共享接口改动

- **调度类选择。** `code/Makefile` 将显式指定的 `LAB6_SCHED_CLASS` 传给内核编译，`sched.c` 的 `sched_init()` 绑定相应对象。默认选择斜堆版 `stride_sched_class`。`default_sched.h` 新增链表版和 CFS 的调度类声明，现有 `sched_class` 回调接口保持一致。
- **虚拟时间字段。** `proc.h` 新增 64 位的 `lab6_vtime_at_dispatch` 和 `lab6_vruntime`，由 `proc.c` 的 `alloc_proc()` 初始化为零。前者供两版 Stride 识别进程长睡眠后的旧值，后者供 CFS 累计按权重折算的实际 CPU 节拍。`sched.h` 在运行队列新增 `lab6_min_vtime`，由所选算法初始化，分别充当 Stride 的队列虚拟进度下限和 CFS 的最小虚拟运行时间。

#### 验证结果

| 调度器 | `priority.c` 的 `sched result` | 专项结果 |
|---|---|---|
| 斜堆版 Stride | `1 2 2 3 3` | 通过回绕、长休眠入队和时间片检查 |
| 链表版 Stride | `1 2 2 3 3` | 与斜堆版的 200 次选取顺序完全一致 |
| 简化 CFS | `1 2 3 4 5` | 权重 1:3 的任务获得 50:150 个节拍，发生 99 次进程切换 |

三种策略都跑完了 `priority.c`，用户进程正常退出，内存检查通过。两版 Stride 的专项用例对权重 1:3 的任务分别选取 50 和 150 次。`priority.c` 的 `sched result` 由固定窗口内的工作量换算，包含进程启动和结束的影响。专项用例的选取次数和节拍数提供了直接的份额数据。[完整串口日志](https://github.com/lxi12345679000/OS-104/tree/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/lqx-logs) · [专项测试源码](https://github.com/lxi12345679000/OS-104/blob/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/lqx_scheduler_checks.c)

石欣哲合并后在 GCC 15.1.0 和 QEMU 4.1.1 环境运行完整 `make grade`，得分 **60/60**。RR Scheduler、Stride Scheduler 和 `priority` 三项通过。CFS 的验证结果见上表的专项日志。[整组评分日志](https://github.com/lxi12345679000/OS-104/blob/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/make_grade_lab6.txt)

##### 复跑命令

在仓库的 `code/` 目录执行，每切换一种策略就清理一次构建缓存。

```bash
export PATH=/opt/riscv/bin:/opt/qemu-4.1.1/bin:$PATH
for policy in stride_sched_class stride_list_sched_class cfs_sched_class; do
    make clean
    make build-priority LAB6_SCHED_CLASS="$policy"
    timeout 12s make qemu </dev/null
done
```

## 五、测试与验证

在 GCC 15.1.0 + QEMU 4.1.1 环境执行完整 `make grade`：

```text
lab6 injection complete
priority:                (3.1s)
  -check result:                               OK
  -RR Scheduler:                             OK
  -Stride Scheduler:                         OK
  -check output:                             OK
Total Score: 60/60
```

- `[Test RR Scheduler] PASS`：RR 的五个接口、队列状态和时间片处理通过；
- `[Test Stride Scheduler] PASS`：Stride 的斜堆组织、stride 更新和优先级份额通过；
- `priority`：完整输出 `set priority`、子进程统计、`all user-mode processes have quit.` 和 `init check memory pass.`，无用户态 panic。

完整日志文件：

- `logs/make_grade_lab6.txt`：`make grade` 完整输出（归档于提交历史）；
- `logs/priority_qemu_output.txt`：`priority` 在 QEMU 中的完整串口输出（归档于提交历史）；
- `logs/lqx-logs/`：罗茜提供的 Stride、链表版 Stride、CFS 专项日志（归档于提交历史）。

评测过程中修正了一个公共问题：`print_ticks()` 在 `DEBUG_GRADE` 下原本会在 100 ticks 时提前 `panic("EOT: kernel seems ok.")`，导致 `priority` 跑不完；移除该提前 panic 后，评分完整通过。

---

### 5.3 统一负载横向测评

新增 `code/user/schedbench.c` 作为统一负载。每个子进程用 `gettime_msec()` 记录首次运行时间、`yield()` 后恢复时间和结束时间；父进程用 `waitpid()` 取回打包后的结果。计时单位为毫秒，`gettime_msec()` 的粒度为 10ms。

四个场景：

- `simultaneous`：同时创建 3 个 300ms 子进程；
- `mixed`：创建 1 个 700ms 长任务和 2 个 200ms 短任务；
- `late`：先创建 700ms 长任务，父进程 `yield()` 5 次后再创建 200ms 短任务；
- `blocking`：2 个 200ms 子进程，执行中连续 `yield()` 5 次再继续工作，记录阻塞后的恢复延迟。

**同时到达与长短混合（response / turnaround，单位 ms）：**

| 调度器 | simultaneous response | simultaneous turnaround | mixed response | mixed turnaround |
|---|---|---|---|---|
| RR | 20 / 10 / 10 | 320 / 410 / 410 | 10 / 10 / 0 | 710 / 360 / 350 |
| Stride（斜堆） | 20 / 10 / 10 | 320 / 410 / 410 | 20 / 10 / 10 | 720 / 360 / 360 |
| Stride（链表） | 10 / 10 / 0 | 310 / 410 / 400 | 20 / 10 / 10 | 720 / 360 / 360 |
| CFS | 10 / 20 / 20 | 330 / 330 / 330 | 10 / 20 / 20 | 710 / 230 / 230 |

**晚到、阻塞与总时长：**

| 调度器 | late 短任务 response / turnaround | late_delay | blocking yieldwait | blocking turnaround | 四场景总时长 |
|---|---|---|---|---|---|
| RR | 50 / 300 | 200 | 300 / 300 | 500 / 550 | 2380 |
| Stride（斜堆） | 50 / 300 | 200 | 300 / 300 | 560 / 600 | 2450 |
| Stride（链表） | 50 / 300 | 200 | 300 / 300 | 510 / 550 | 2390 |
| CFS | 0 / 200 | 10 | 220 / 210 | 430 / 440 | 2200 |

原始串口日志在 `logs/bench-logs/`：`rr.txt`、`stride_heap.txt`、`stride_list.txt`、`cfs.txt`（归档于提交历史）。

**结果分析：**

1. **同等优先级下 RR 与两版 Stride 接近**。三个 Stride 场景的 response/turnaround 与 RR 基本在同一量级，说明在优先级都为 1 时，Stride 的 `pass` 相同，退化为近似轮转。
2. **斜堆版与链表版差异很小**。本次只有 3 个左右的就绪进程，链表扫描的 O(n) 开销不明显；斜堆的 O(log n) 优势要在就绪进程更多时才会体现。两者总时长分别为 2450ms 和 2390ms，差值在 10ms 计时粒度和 QEMU 抖动范围内。
3. **CFS 对短任务和晚到任务更友好**。`simultaneous` 中三个子进程的 turnaround 都是 330ms；`mixed` 中两个短任务 230ms 完成，而 RR/Stride 约 350~360ms；晚到短任务的 response 为 0ms，RR/Stride 为 50ms。
4. **阻塞恢复延迟**：RR/Stride 约 300ms，CFS 约 210~220ms。CFS 的 `vruntime` 下限使长期休眠/让出 CPU 的进程回到队列后不会因为虚拟时间过旧而获得过大优势，恢复更快。
5. **公平性与优先级份额**：本表使用相同优先级，无法体现 Stride 的优先级比例；`priority.c` 的专项结果见罗茜的日志：斜堆/链表 Stride 的 `sched result` 为 `1 2 2 3 3`，CFS 为 `1 2 3 4 5`，分别体现 Stride 的优先级比例和 CFS 的权重公平性。

计时粒度为 10ms，数据为单次运行的代表值；趋势用于比较算法差异，不作为精确基准。

## 六、实验总结与收获

### 6.1 重要知识点与 OS 原理对应

| 实验中的知识点 | OS 原理中的对应概念 | 含义、关系与差异 |
|---|---|---|
| `struct sched_class` | 调度策略与机制分离 | 原理中调度器由就绪队列和策略组成；实验中用函数指针把策略抽象成类，`sched.c` 只保留机制 |
| `struct run_queue` | 就绪队列 | 原理中就绪队列保存所有可运行进程；Lab6 同时提供链表和斜堆，分别服务 RR 和 Stride |
| `time_slice` / `need_resched` | 时间片与抢占 | 时钟中断递减时间片，耗尽后设置 `need_resched`，在安全调度点调用 `schedule()` |
| `stride` / `pass` | 比例公平调度 | Stride 用 `pass = BIG_STRIDE / priority`，选择 stride 最小者并累加 pass，长期份额与优先级成正比 |
| CFS `vruntime` | 虚拟运行时间 | CFS 用加权运行时间排序，权重越大 vruntime 增长越慢，获得更多 CPU |
| `switch_to` / `proc_run` | 上下文切换 | `proc_run` 切换页表和 `current`，`switch_to` 保存/恢复 callee-saved 寄存器 |

### 6.2 OS 原理中重要、但本实验未覆盖的知识点

1. **多核调度与负载均衡**：实验是单核全局运行队列，没有 per-CPU runqueue、迁移和负载均衡。
2. **实时调度**：没有 deadline、优先级反转、优先级继承等实时调度机制。
3. **睡眠与唤醒的完整等待队列**：只有简单的 `PROC_SLEEPING` 和 `do_wait`，没有复杂等待队列和超时机制。
4. **调度器安全与权限**：没有考虑用户设置优先级的权限边界和资源限制。
5. **能耗与异构调度**：没有 big.LITTLE、EAS 等现代调度问题。

### 6.3 AI 协作经验

- 提示词先固定接口和边界，再描述行为规格，生成结果更容易直接接入框架；
- 调度类这种“策略多、接口固定”的模块，适合先写 `sched_class` 规格，再让生成结果只填五个函数；
- 生成结果必须用测试断言核对：RR 的队列状态、Stride 的 stride 更新、`priority` 的份额都不能只看“能编译”；
- 工具链差异要单独记录，例如 QEMU 8.2.2 + OpenSBI 1.3 下本实验没有控制台输出，最终评分使用 QEMU 4.1.1。
