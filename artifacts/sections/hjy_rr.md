# Lab6 功能模块二：RR 调度器

**负责人：** 2412105-贺佳怡  
**代码位置：** `code/kern/schedule/default_sched.c`  
**个人分支：** `feat/lab6-rr-hjy`（基于 `origin/lab6`）

## 1. 交付范围

本模块在 Lab6 的 `sched_class` 框架下实现 Round-Robin（RR）调度类：

- `RR_init`：初始化运行队列；
- `RR_enqueue`：按 FIFO 规则入队并补充时间片；
- `RR_dequeue`：从运行队列删除；
- `RR_pick_next`：选择队首进程；
- `RR_proc_tick`：每个时钟节拍递减时间片；
- `struct sched_class default_sched_class`，类名为 `RR_scheduler`。

`default_sched_class` 与 Stride 的 `stride_sched_class` 通过同一组函数指针接入
`kern/schedule/sched.c`，切换算法只需修改 `sched_init()` 中的一次赋值。

## 2. 实现说明

### 2.1 数据结构与关键链表操作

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

### 2.2 五个接口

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

### 2.3 边界处理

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

## 3. 与 Lab5 的同名函数变化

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

## 4. RR 分析

### 4.1 优点

- 实现简单，只需一个 FIFO 链表和 O(1) 的入队/出队/取队首。
- 公平：所有可运行进程按顺序获得 CPU，等待时间有上界，不会饥饿。
- 响应时间可预测，适合分时交互和批处理混合的通用负载。
- 与优先级无关，不需要估计运行时间，工程上容易部署。

### 4.2 缺点

- 不区分进程重要性，高优先级或交互进程不能优先获得 CPU。
- 平均周转时间通常不如 SJF/SRTF，短任务可能排在大任务后面。
- 时间片过小会导致频繁上下文切换，TLB/缓存失效，有效吞吐下降。
- 对 I/O 密集型进程不友好：它可能每次只用很短 CPU 就阻塞，却仍按
  固定时间片排队。

### 4.3 时间片大小的影响

以 `MAX_TIME_SLICE = 5` 个 tick 为例：

- 时间片过小（如 1 tick）：轮转快、响应好，但切换开销占比高；
  QEMU 下会明显看到 `switch_to` 次数增加。
- 时间片过大（如 100 tick）：退化为 FIFO，短任务和交互进程等待变长，
  公平性仍在但响应性变差。
- 5 tick 是折中：既能让 5 个 CPU 密集型子进程在一秒内多次轮转，又不会
  把大部分时间花在上下文切换上。实际系统还会根据进程类型动态调整
  （交互进程小时间片、CPU 密集型大时间片）。

## 5. 验证

### 5.1 单元测试（tools/test_lab6.c）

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

### 5.2 priority 负载下的轮转记录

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

### 5.3 复跑命令

最终 `lab6` 通过 `LAB6_SCHED_CLASS` 在编译期选择调度类，切回 RR 不需要
再修改 `sched_init()`：

```bash
cd code
make clean
make build-priority LAB6_SCHED_CLASS=default_sched_class
timeout 12s make qemu </dev/null
```

最终 `make grade`（GCC 15.1.0 + QEMU 4.1.1）结果：

```text
RR Scheduler:       OK
Stride Scheduler:   OK
priority:           OK
Total Score:        60/60
```

完整日志见 `logs/make_grade_lab6.txt`。

## 6. Challenge 1：FIFO / SJF / SRTF / 静态优先级

指导书 Challenge 1 的要求是“实现尽可能多的基本调度算法，并设计测试用例，
定量分析不同指标上的差异，说明适用范围”。本实验在
`default_sched.c` 中实现了四种附加策略，**不新增源文件、不修改 Makefile、
不修改 `proc.h`/`proc.c` 等公共结构**；仅在共享的 `default_sched.h` 中
补充四个 `extern` 声明，使最终 `LAB6_SCHED_CLASS` 能按名字选择这些类。
因此不会和石欣哲的公共构建、罗茜的 Stride 文件冲突。

### 6.1 字段复用约定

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

### 6.2 四种策略的实现

| 策略 | 入队 | `pick_next` | `proc_tick`（抢占行为） |
|---|---|---|---|
| `FIFO_scheduler` | 队尾，不处理时间片 | 队首 | 空操作，非抢占 |
| `SJF_scheduler` | 队尾，首次入队记录总 burst | 总 burst 最小者 | 只扣剩余时间，不抢占 |
| `SRTF_scheduler` | 队尾，保留剩余时间 | 剩余时间最小者 | 扣剩余时间；若有其他进程剩余更少则置 `need_resched` |
| `Priority_scheduler` | 队尾；补满时间片；更高优先级到达时置 `need_resched` | `lab6_priority` 最大者，同级 FIFO | 时间片耗尽置 `need_resched`，同级进程轮转 |

`pick_next` 都用严格 `<` / `>` 比较，因此键值相同时保留队列中靠前的进程，
天然按 FIFO 打破平局。除 FIFO 外，运行队列仍按入队顺序挂链，选择时扫描
链表；四种策略的 `dequeue` 和队列状态维护复用同一组 helper。

### 6.3 测试负载与指标

测试在临时评分副本中作为内核启动测试运行（不提交），直接调用真实的
`sched_class` 实现，按 tick 模拟进程到达、运行、抢占和完成，统计：

- 等待时间 = 完成时间 − 到达时间 − burst；
- 周转时间 = 完成时间 − 到达时间；
- 响应时间 = 首次运行时间 − 到达时间。

三组负载：

1. **W1-same-mixed**：4 个进程同时到达，burst = {8, 4, 2, 1}，priority = 1~4；
2. **W2-short-late**：长作业 burst 10 在 t=0 到达，短作业 burst 2 在 t=1 到达；
3. **W3-priority**：4 个进程同时到达、burst 都为 4，priority = 1~4。

### 6.4 定量结果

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

### 6.5 差异与适用范围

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

### 6.6 如何选择 Challenge 1 的策略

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

### 6.7 QEMU 实际运行对照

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
