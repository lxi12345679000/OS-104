# Lab6 功能模块二：RR 调度器提示词与生成记录

**负责人：** 2412105-贺佳怡

## 1. 完整提示词

以下是我用于生成 RR 调度器实现的提示词（在已阅读 `sched.h`、`proc.h`、`tools/test_lab6.c` 和石欣哲的 `report/sxz_module1.md` 之后使用）：

```text
你在 ucore lab6（RISC-V）的 code/ 目录下工作。

背景：
- kern/schedule/sched.h 定义了 struct sched_class 和 struct run_queue。
- sched.c 已经通过 sched_class->init/enqueue/dequeue/pick_next/proc_tick
  接入调度框架，sched_init() 目前选择 stride_sched_class。
- struct proc_struct 已有字段：rq、run_link、time_slice、lab6_run_pool、
  lab6_stride、lab6_priority。
- tools/test_lab6.c 会断言 default_sched_class.name == "RR_scheduler"，
  并用 mock proc 检查 enqueue/pick_next/proc_tick/dequeue。

任务：
只修改 kern/schedule/default_sched.c，实现 Round-Robin 调度：
1. RR_init(rq)：初始化 run_list，proc_num = 0，max_time_slice = MAX_TIME_SLICE。
2. RR_enqueue(rq, proc)：按 FIFO 插入队尾；time_slice 为 0 或超过
   max_time_slice 时重置为 max_time_slice；设置 proc->rq；proc_num++。
3. RR_dequeue(rq, proc)：从链表删除并 list_del_init；proc_num--。
4. RR_pick_next(rq)：返回队首进程；队列为空返回 NULL。
5. RR_proc_tick(rq, proc)：time_slice 减 1（不能减成负数）；
   减到 0 时置 need_resched = 1。
6. 定义 struct sched_class default_sched_class，name 必须是 "RR_scheduler"，
   五个函数指针绑定到上述函数。

约束：
- 不修改 sched.c、sched.h、default_sched_stride.c、proc.h、tools/ 等公共代码。
- 保留 "//lab6 function2" 注释，把 YOUR CODE 替换为 2412105。
- 使用 <list.h> 的 list_init / list_add_before / list_del_init / list_next /
  le2proc，不要自己遍历 proc_list。
- enqueue 前用 assert 检查 run_link 为空，避免同一进程重复入队。
- pick_next 只选择、不从队列删除；由 schedule() 在选中后调用 dequeue。

请输出完整的 default_sched.c，并说明空队列、重复入队、时间片耗尽和
idleproc 四种边界情况分别由哪段代码处理。
```

## 2. 生成结果

生成的代码位于 [default_sched.c](../code/kern/schedule/default_sched.c)，实现了
`RR_init`、`RR_enqueue`、`RR_dequeue`、`RR_pick_next`、`RR_proc_tick` 和
`default_sched_class`。与提示词一致，`pick_next` 只返回队首，不删除；
`schedule()` 在选中后调用 `dequeue`，因此测试可以在 `pick_next` 之后、
`dequeue` 之前检查同一进程。

## 3. 生成代码中的问题与修复

### 3.1 `RR_init` 没有设置 `max_time_slice`

第一版只在 `sched_init()` 里依赖框架设置 `rq->max_time_slice`，但
`tools/test_lab6.c` 用 `memset` 构造 mock `run_queue` 后直接调用
`default_sched_class.init(&test_rq)`，再断言
`test_rq.max_time_slice == MAX_TIME_SLICE`。因此 `init` 必须自己完成初始化，
不能依赖框架的调用顺序。

修复：在 `RR_init` 中显式写入

```c
rq->max_time_slice = MAX_TIME_SLICE;
```

### 3.2 `proc_tick` 可能把时间片减成负数

如果时钟节拍在 `time_slice == 0` 之后仍然到达（例如调度点延迟），直接
`proc->time_slice--` 会得到 -1，之后再比较 `== 0` 就永远不成立。
修复为：

```c
if (proc->time_slice > 0) {
    proc->time_slice--;
}
if (proc->time_slice == 0) {
    proc->need_resched = 1;
}
```

### 3.3 重复入队

`RR_enqueue` 保留 `assert(list_empty(&(proc->run_link)))`。正常路径不会
重复入队：`wakeup_proc()` 发现进程已经是 `PROC_RUNNABLE` 时只打印警告，
不调用 enqueue；`schedule()` 总是先 dequeue 再在下一轮 enqueue。该断言把
隐式的队列破坏变成可定位的错误，而不是让同一节点在链表中出现两次。

## 4. 两道提示词设计题

### 4.1 如何实现优先级 RR

思路是“多级队列 + RR”：

- 为每个优先级维护一个 `run_queue`，或者在 `run_queue` 内维护按优先级
  分组的链表数组 `run_list[NR_PRIO]`。
- `enqueue` 按 `proc->lab6_priority` 放入对应优先级队列的队尾。
- `pick_next` 从最高非空优先级队列取队首；同优先级内部仍是 FIFO/时间片
  轮转。
- `proc_tick` 与 RR 相同，只递减当前进程时间片；时间片耗尽后重新入队到
  原优先级队尾。
- 如果要求严格优先级且抢占，`wakeup_proc`/`enqueue` 发现新进程优先级高于
  当前进程时置 `current->need_resched = 1`；否则只做非抢占的多级队列。
- 低优先级队列可能饥饿。常见改进是老化（aging）：每隔固定 tick 提升等待
  过久的进程优先级，或给每级分配不同的时间片权重。

需要权衡的点：优先级数量、同优先级时间片大小、是否抢占、饥饿与实现复杂度。
本实验的静态优先级 Challenge 采用“取 `lab6_priority` 最大者、同级 FIFO”
的简化策略，不引入多级队列数组。

### 4.2 如何支持多核（SMP）

当前 `sched.c` 只有一份全局 `rq`、`sched_class` 和 `current`，每个 hart
共享，不能直接多核运行。改造要点：

1. **每 CPU 运行队列**：把 `run_queue`、`current`、`idleproc` 改成
   per-CPU 数组（如 `struct cpu { struct run_queue rq; struct proc_struct *current; }`），
   用 `hartid`/`tp` 寄存器索引。
2. **锁**：`enqueue/dequeue/pick_next` 必须持有本 CPU 的 `rq_lock`；
   跨 CPU 唤醒时需要目标 CPU 的锁，避免同时操作同一链表。
3. **调度类可重入**：`sched_class` 的函数不能依赖全局变量；RR 的链表操作
   本身可重入，只要每个队列有独立锁。Stride 的斜堆同理。
4. **负载均衡**：空闲 CPU 从其他 CPU 的队列迁移进程；需要避免同时抓取
   同一进程，常用“锁住两个队列 + 迁移 + 释放”的顺序。
5. **IPI 与时钟**：每个 hart 都有自己的时钟中断和 `need_resched`；
   唤醒远程 CPU 时发送 IPI，让对方在安全调度点进入 `schedule()`。
6. **进程亲和性**：记录允许运行的 CPU 掩码，迁移时尊重亲和性；`proc_run`
   切换页表、刷新 TLB 的代码要保持 per-CPU 语义。
7. **idle 进程**：每个 CPU 一个 idleproc，队列为空时运行本 CPU 的 idle。

难点在锁顺序、迁移时的竞态和 TLB shootdown，而不是调度算法本身。

## 5. Challenge 1 的 spec 与提示词

### 5.1 spec

指导书原文只要求“实现尽可能多的基本调度算法（FIFO、SJF 等），设计测试
用例定量分析差异”。结合分工，我把 spec 具体化为：

- 在 `default_sched.c` 中实现 FIFO、非抢占 SJF、SRTF、静态优先级四种
  `struct sched_class`，不新增文件、不改 Makefile、不改公共结构；
- 复用 `lab6_stride` 保存总 burst、`time_slice` 保存剩余时间、
  `lab6_priority` 保存优先级；
- 用统一负载比较等待、周转、响应时间和完成顺序；
- 默认 `default_sched_class` 仍是 RR，新增类不影响 `make grade`。

### 5.2 完整提示词

```text
在 ucore lab6 的 code/kern/schedule/default_sched.c 中，RR 已经实现。
现在完成 Challenge 1：实现 FIFO、非抢占 SJF、SRTF、静态优先级四种
调度类。约束：
- 不新增文件、不改 Makefile、不改 proc.h/sched.h/sched.c；
- 复用 proc_struct 已有字段：lab6_stride = 作业总 burst（0 表示未知），
  time_slice = 剩余时间，lab6_priority = 静态优先级；
- 每种策略定义独立的 struct sched_class，name 分别为
  "FIFO_scheduler"、"SJF_scheduler"、"SRTF_scheduler"、
  "Priority_scheduler"，函数指针绑定 init/enqueue/dequeue/pick_next/proc_tick；
- 队列操作复用 list_init/list_add_before/list_del_init/list_next/le2proc，
  enqueue 前 assert run_link 为空，维护 proc->rq 和 rq->proc_num；
- FIFO：非抢占，pick 队首，proc_tick 空操作；
- SJF：非抢占，pick 总 burst 最小者，proc_tick 只扣剩余时间、不置
  need_resched；首次入队把总 burst 记录到 lab6_stride；
- SRTF：pick 剩余时间最小者，proc_tick 扣剩余时间，若队列中还有其他进程
  剩余更少则置 need_resched；
- 静态优先级：pick lab6_priority 最大者，同级 FIFO；enqueue 补满时间片，
  更高优先级进程变为可运行时置 current->need_resched；proc_tick 在时间片
  耗尽时置 need_resched，实现同级轮转；
- pick_next 用严格比较，键值相同时保留队列中靠前的进程（FIFO 打破平局）；
- 不改变 default_sched_class（仍为 RR_scheduler）。
```

### 5.3 生成结果与修复

生成代码包含四个全局 `sched_class` 对象和一组共用 helper
（`challenge_burst`、`challenge_remaining`、`challenge_init`、
`challenge_enqueue_tail`、`challenge_dequeue`、`challenge_pick_min`、
`challenge_pick_priority`）。

实际调试中确认了两个容易混淆的点：

1. **SJF 的总 burst 与剩余时间要分开**：如果 `pick_next` 直接用会被
   `proc_tick` 递减的 `time_slice`，非抢占 SJF 会逐渐表现得像 SRTF。
   修复是在首次 `enqueue` 时把总 burst 固定到 `lab6_stride`，`pick_next`
   读 `lab6_stride`，`proc_tick` 只递减 `time_slice`。
2. **静态优先级的抢占入口**：只在 `proc_tick` 里判断时间片不够，无法在
   高优先级进程被唤醒时立即抢占。修复是在 `enqueue` 中比较
   `proc->lab6_priority` 与 `current->lab6_priority`，更高时置
   `current->need_resched`；同时保留时间片耗尽时的同级轮转。

最终集成时，为了让 `LAB6_SCHED_CLASS` 能按名字选中这四类，在共享头文件
`default_sched.h` 中补充了 `fifo_sched_class`、`sjf_sched_class`、
`srtf_sched_class`、`prio_sched_class` 四个 `extern` 声明；没有改动
`default_sched.c` 之外的实现代码。

### 5.4 测试与结果

临时内核测试构造三组负载（同时到达的 8/4/2/1 混合、短作业晚到、burst 相同
但优先级不同），逐个调用四种调度类和 RR，输出平均等待/周转/响应时间和
完成顺序。结果与适用范围分析见
[hjy_rr.md](hjy_rr.md) 第 6 节。测试代码和 `sched_init()` 中的 hook 只在
临时副本中，不提交。

## 6. 复跑命令

最终 `lab6` 通过 `LAB6_SCHED_CLASS` 在编译期选择调度类。在 `code/` 下：

```bash
make clean
make build-priority LAB6_SCHED_CLASS=default_sched_class
timeout 12s make qemu </dev/null
```

预期输出包含：

```text
sched class: RR_scheduler
[Test RR Scheduler] PASS
```

Challenge 1 的四种策略也可以直接选择：

```bash
make clean
make build-priority LAB6_SCHED_CLASS=fifo_sched_class
# 也可以换成 sjf_sched_class / srtf_sched_class / prio_sched_class
timeout 30s make qemu </dev/null
```

最终 `make grade` 已在集成后的 `lab6` 上通过（RR/Stride/priority，
Total Score 60/60）：

```bash
make grade
```
