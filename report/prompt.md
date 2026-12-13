# Lab6 AI 提示词汇总

> 按成员整理实际使用的提示词、生成结果和修复记录。各成员章节按原文合并。

# 2412896-石欣哲 Lab6 提示词与迭代记录

> 按“功能模块 → 提示词 → 生成结果 → 核对与修正”的顺序整理，只保留能代表实现思路的轮次。

## 1. 功能模块一：调度器框架准备与代码更新

### 1.1 `alloc_proc()` 的 Lab6 调度字段

**提示词：**

```text
〖任务说明〗
在 Lab6 的 kern/process/proc.c 中，补全 //lab6 function1-1 标记处的
alloc_proc()。要求在保留 Lab5 已有 PCB 初始化逻辑的基础上，初始化
Lab6 调度框架使用的字段：rq、run_link、time_slice、lab6_run_pool、
lab6_stride、lab6_priority。

约束：
- 只修改 alloc_proc()，不改动其他进程管理函数；
- 不修改 struct proc_struct、struct run_queue、struct sched_class；
- 不把进程提前加入运行队列；
- 保留 lab6 注释，把 YOUR CODE 替换为 2412896。

输出要求：给出完整的 alloc_proc()，并说明每个新增字段的初始值为什么
必须确定。

〖依赖说明〗
- proc.h 已定义 struct proc_struct 及 Lab6 新增字段；
- sched.h 包含 struct run_queue 和 skew_heap.h；
- kmalloc、memset、list_init、skew_heap_init 已可用；
- 前序实验的 state/pid/kstack/parent/mm/context/tf/pgdir/flags/name/
  exit_code/wait_state/cptr/optr/yptr 初始化必须保留。

〖接口清单〗
- 保持 static struct proc_struct *alloc_proc(void) 不变；
- 允许在函数内部增加局部变量；
- 不新增对外接口。

〖行为规格〗
- kmalloc 失败返回 NULL；
- state=PROC_UNINIT，pid=-1，runs=0，kstack=0，need_resched=0；
- parent=NULL，mm=NULL，tf=NULL，pgdir=boot_pgdir_pa；
- context 用 memset 清零；
- exit_code=0，wait_state=0，cptr/optr/yptr=NULL；
- rq=NULL；
- list_init(&run_link)；
- time_slice=0；
- skew_heap_init(&lab6_run_pool)；
- lab6_stride=0，lab6_priority=1；
- list_link/hash_link 初始化；
- 不调用 sched_class_enqueue()。

验证：
- make 通过；
- 进程第一次入队前 rq 为 NULL、run_link 已初始化、斜堆节点已初始化。
```

**生成结果与核对：**

生成结果保留了 Lab5 的 PCB 初始化，并补上了六个调度字段。核对时重点检查了两点：

1. `run_link` 必须用 `list_init()`，不能只把 `rq` 置 NULL；
2. `lab6_run_pool` 必须用 `skew_heap_init()`，否则 Stride 的 `skew_heap_insert()` 会操作未初始化节点。

**修正：**

第一版生成结果只补了 `rq = NULL` 和 `time_slice = 0`，漏掉了 `run_link` 和 `lab6_run_pool` 的初始化；在提示词的行为规格中逐个列出六个字段后补齐。

### 1.2 `interrupt_handler()` 的时钟接入

**提示词：**

```text
〖任务说明〗
在 Lab6 的 kern/trap/trap.c 中，补全 //lab6 function1-2 标记处的
interrupt_handler()。保留 Lab5 的时钟、软件中断和未知中断处理，
并把每个时钟节拍交给 sched_class_proc_tick(current)。

约束：
- 只修改 interrupt_handler()，不修改 exception_handler()、trap()、
  trapentry.S 和 struct trapframe；
- 不在中断处理函数中直接实现 RR 或 Stride 的时间片逻辑；
- 保留 lab6 注释，把 YOUR CODE 替换为 2412896。

〖依赖说明〗
- clock_set_next_event()、ticks 来自 clock.h；
- IRQ_S_TIMER、IRQ_S_SOFT、SIP_SSIP 来自 riscv.h；
- sched_class_proc_tick() 在 sched.h 中声明；
- current 在 proc.h 中声明，时钟中断发生时可能为 NULL。

〖接口清单〗
- 保持 void interrupt_handler(struct trapframe *tf)；
- 不新增全局接口。

〖行为规格〗
- 先去掉 cause 的最高位得到 irq；
- 时钟中断：clock_set_next_event()、ticks++，
  每 TICK_NUM 次调用 print_ticks()；
- current != NULL 时调用 sched_class_proc_tick(current)；
- 软件中断：清除 sip.SSIP；
- 其他中断：输出 irq 并打印 trapframe；
- 不删除其他中断原因的处理逻辑。

验证：
- make 通过；
- QEMU 中时钟中断持续触发；
- RR/Stride 的时间片能随时钟节拍递减。
```

**生成结果与核对：**

生成结果保留了 Lab5 的时钟计数和软件中断处理，并增加了 `sched_class_proc_tick(current)`。

**修正：**

最初的版本只在 `ticks % TICK_NUM == 0` 时设置 `current->need_resched = 1`，这是 Lab5 FIFO 的写法。Lab6 的时间片由调度类的 `proc_tick()` 管理，必须每个时钟节拍都调用 `sched_class_proc_tick(current)`，否则 RR/Stride 的 `time_slice` 不会递减。提示词中明确“每个时钟节拍交给调度类”后修正。

### 1.3 `schedule()` 与 `sched_init()`

**提示词：**

```text
〖任务说明〗
在 Lab6 的 kern/schedule/sched.c 中完成两件事：
1. 补全 //lab4 标记处的 schedule()；
2. 在 sched_init() 中选择最终调度类。
schedule() 必须基于 sched_class 框架，不再直接扫描 proc_list。

约束：
- 只修改 sched.c 的 schedule() 和 sched_init()；
- 不修改 sched.h、default_sched.c、default_sched_stride.c；
- 不修改 proc_run()、proc_struct、run_queue；
- 保留 lab6 注释。

〖依赖说明〗
- sched_class_enqueue()/sched_class_dequeue()/sched_class_pick_next()
  是 sched.c 内部的静态辅助函数；
- proc_run() 在 proc.h 中声明；
- idleproc、current、PROC_RUNNABLE 在 proc.h 中定义；
- default_sched_class、stride_sched_class 在 default_sched.h 中声明；
- local_intr_save/local_intr_restore 在 sync.h 中。

〖接口清单〗
- 保持 void schedule(void) 和 void sched_init(void)；
- 不新增对外接口。

〖行为规格〗
schedule()：
- 在 local_intr_save/restore 保护区内执行；
- 清除 current->need_resched；
- current->state == PROC_RUNNABLE 时 sched_class_enqueue(current)；
- next = sched_class_pick_next()；
- next 非空时 sched_class_dequeue(next)；
- next 为空时 next = idleproc；
- next->runs++；
- next != current 时 proc_run(next)；
- 不直接操作 run_list/lab6_run_pool。

sched_init()：
- 初始化 timer_list；
- 选择 sched_class（最终为 stride_sched_class）；
- rq = &__rq，设置 max_time_slice；
- 调用 sched_class->init(rq)；
- 打印 sched class 名称。

验证：
- make 通过；
- RR 测试可直接调用 default_sched_class；
- priority 在 Stride 下输出 sched class: stride_scheduler。
```

**生成结果与核对：**

生成结果给出了基于 `sched_class_pick_next()`/`sched_class_dequeue()` 的 `schedule()`，并把 `sched_init()` 的选择改为 `stride_sched_class`。

**修正：**

第一版 `schedule()` 沿用了 Lab5 的写法，直接扫描 `proc_list`，没有调用 `sched_class_enqueue()`/`pick_next()`/`dequeue()`。这样 RR/Stride 的 `rq` 状态不会更新，调度类实际上没有参与调度。提示词中明确“不直接操作 run_list/lab6_run_pool”后改为框架版本。

第二个问题是 `sched_init()` 仍指向 `default_sched_class`，导致 `priority` 实际运行 RR。最终把指针改为 `stride_sched_class`，并在注释中保留切回 RR 的方式。

## 2. 公共基础回填

### 2.1 Lab2–5 前置代码

**提示词：**

```text
〖任务说明〗
Lab6 的 code/ 目录中标有 //lab2、//lab4、//lab5 的位置需要回填前序实验
的依赖代码，使 Lab6 能编译并运行在完整的进程/内存管理基础上。
需要补回：
- default_pmm.c 的 First-Fit 分配器；
- pmm.c 的 page_init、page_insert/page_remove、copy_range；
- vmm.c 的 dup_mmap；
- switch.S 的 switch_to；
- syscall.c 的 sys_* 和 syscall 分发；
- trap.c 的 interrupt_handler/exception_handler；
- proc.c 的 alloc_proc/proc_init/kernel_thread/do_fork/copy_thread/
  copy_mm/init_main/user_main/kernel_execve/do_execve/load_icode/
  do_wait/do_exit/do_yield/do_kill/cpu_idle/proc_run。

约束：
- 只填占位区域，不改 Lab6 新增的 sched_class、run_queue、
  lab6_* 字段和 default_sched/stride 的 lab6 标记；
- 不修改 tools/test_lab6.c、tools/grade.sh；
- 保留 lab6 注释。

〖依赖说明〗
- 前序 Lab5 成品代码在本地可参考；
- Lab6 的 mmu.h 没有 PTE_COW/PFAULT_*，所以 copy_range/dup_mmap
  按深复制实现，不引入 COW；
- Lab6 的 proc_struct 多了 rq/run_link/time_slice/lab6_* 字段。

〖接口清单〗
- 保持各前序函数原有签名；
- 不新增对外接口。

〖行为规格〗
- page_init 从 DTB 建立 Page 数组和空闲页链表；
- page_insert/page_remove 维护 PTE、Page.ref 和 TLB；
- copy_range/dup_mmap 深复制用户页和 VMA；
- switch_to 保存/恢复 struct context；
- syscall 从 current->tf 取号并回写 a0；
- trap 的时钟分支接入 sched_class_proc_tick；
- proc.c 的进程创建/exec/exit 链路保持 Lab5 语义。

验证：
- make 的源码全部编译通过；
- 链接阶段只缺 default_sched_class/stride_sched_class（后续模块）。
```

**生成结果与核对：**

回填后 `make` 的源码全部编译通过。

**修正：**

1. Lab6 的 `default_pmm.h` 声明了 `extern free_area_t free_area`，而 Lab2 的写法是 `static free_area_t free_area`，编译报 `static declaration follows non-static declaration`；改为非 static 全局定义。
2. Lab5 的 `copy_range` 使用了 `PTE_COW`，Lab6 的 `mmu.h` 没有该标志；改为深复制版本，`dup_mmap` 调用 `copy_range(..., 0)`。
3. GCC 15 下 `kva2page(kva)` 报整数到指针的转换错误，补 `(void *)kva`。

## 3. 当前状态

- 功能模块一代码已完成：`alloc_proc` 调度字段、`interrupt_handler` 时钟接入、`schedule()`、`sched_init()` 调度类选择；
- Lab2–5 前置代码已回填；
- `make` 源码编译通过，最终链接等待贺佳怡的 `default_sched_class` 和罗茜的 `stride_sched_class`；
- 六项分析见 `../artifacts/sections/sxz_module1.md`。


---

# Lab6 功能模块二：RR 调度器提示词与生成记录

**负责人：** 2412105-贺佳怡

## 1. 完整提示词

以下是我用于生成 RR 调度器实现的提示词（在已阅读 `sched.h`、`proc.h`、`tools/test_lab6.c` 和石欣哲的 `../artifacts/sections/sxz_module1.md` 之后使用）：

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
[hjy_rr.md](../artifacts/sections/hjy_rr.md) 第 6 节。测试代码和 `sched_init()` 中的 hook 只在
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


---

## 2412634-罗茜

### 实际使用的完整提示词

```text
我是罗茜。请基于正式仓库的 lab6 分支创建 feat/lab6-stride-lqx，完成我负责的两版 Stride 和 CFS，用 QEMU 4.1.1 验证并保留日志，然后推送分支。合并和完整 make grade 由石欣哲负责。
```

### 实现规格与核对依据

下表整理了从指导书、已有接口和任务要求中落实的规格，供核对生成结果。

| 项目 | 行为规格 | 核对办法 |
|---|---|---|
| 两版 Stride | 接入 `sched_class` 五个回调。斜堆取堆根，链表遍历取最小值。共用比较、步长和时间片逻辑，同值以 PID 决定顺序。 | 比较两版 200 次选取序列，核对入队、出队、空队列和时间片耗尽。 |
| Stride 计数边界 | 32 位无符号差值按半环判序。零优先级按 1 处理，步长下限为 1。用 64 位虚拟时间识别长休眠任务的旧值。 | 从接近 32 位回绕处开始调度，检查跨过边界后的顺序、重新入队和权重比例。 |
| 简化 CFS | 按虚拟运行时间维护就绪队列，每 tick 按权重倒数累加。队首任务追平或领先时标记重调度，入队时应用虚拟时间下限。 | 统计权重为 1:3 的两个进程在 200 个 tick 内的份额，检查抢占和唤醒下限。 |
| 调度类接入 | 保持原有回调签名。通过 `LAB6_SCHED_CLASS` 在编译时选策略，默认使用斜堆版 Stride。新增字段在进程创建和运行队列初始化时设置。 | 每次切换调度类后清理构建缓存，以串口打印的 `sched class` 确认实际运行的策略。 |
| 交付 | 在正式 `lab6` 基线上提交实现，保存 QEMU 4.1.1 日志和复跑命令。 | 记录实现提交和三种算法的串口日志，完整评分由石欣哲在合并后执行。 |

### 生成结果与迭代

- **结果核对。** 两版 Stride 共用比较和步长逻辑，保留了各自的运行队列。简化 CFS 按实际节拍记账。编译选项允许复跑三种策略，进程及运行队列字段负责管理虚拟时间。
- **实际遇到的问题。** 首次运行专项镜像时，QEMU 继承了 `docker exec -i` 脚本的标准输入，读走了后续命令的一部分，验证脚本提前报错。复跑时使用 `timeout 12s make qemu </dev/null`，再读取串口日志核对结果。
- **验证证据。** 在 GCC 10.2.0 和 QEMU 4.1.1 上，两版 Stride 的选取顺序一致。权重 1:3 的专项用例中，两版 Stride 均为 50:150 次调度，CFS 为 50:150 个节拍。三种策略均跑完 `priority.c` 并通过内存检查。[专项日志](https://github.com/lxi12345679000/OS-104/blob/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/lqx-logs/focused.txt)
