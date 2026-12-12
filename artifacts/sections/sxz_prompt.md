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
- 六项分析见 `report/sxz_module1.md`。
