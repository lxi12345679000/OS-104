# Lab 6 进程调度实验报告

2412634 罗茜 · 功能模块三与 Challenge 2

## 实验任务与环境

实现斜堆版 Stride、链表扫描版 Stride 和简化 CFS，验证调度顺序、32 位 stride 回绕、长期休眠任务重新入队及按权重分配 CPU 的行为。专项测试在 Intel Mac 上的 Docker Ubuntu 22.04.5 中运行，使用 SiFive RISC-V GCC 10.2.0 和 QEMU 4.1.1。实现提交为 `6e3332b`。[实现提交](https://github.com/lxi12345679000/OS-104/commit/6e3332bd3916e2c899b639d6029fac9008a0a7dd)

## 功能模块三 · Stride 调度

两版都通过 `sched_class` 的五个回调接入框架。初始化清空运行队列和进程计数，入队和出队同步维护 `proc->rq` 与 `rq->proc_num`。选取时返回 stride 最小的进程并累加步长，框架随后将其出队。相同 stride 用 PID 决定先后。时钟回调递减剩余时间片，耗尽时设置 `need_resched`。空队列返回 `NULL`，零优先级按 1 处理，步长下限为 1。

- **斜堆版**使用 `lab6_run_pool` 存放就绪进程，从堆根取得最小值，出队后清理堆节点。
- **链表版**复用 `run_list` 和 `run_link`，每次遍历队列寻找最小值，选取成本为 O(n)。两版共用比较、步长更新和时钟节拍逻辑，数据结构是主要差异。

### 32 位回绕与长期份额

设一轮开始时所有就绪任务的真实 stride 落在区间 `[m, m + PASS_MAX]`，其中 `m` 是最小 stride，`PASS_MAX` 是最大步长。本轮只给最小项增加步长，更新后的值仍落在这个区间内，因而最大值与最小值的差仍不超过 `PASS_MAX`。对初始 stride 相同、持续就绪的任务，可以逐轮归纳。

32 位环上的顺序判定要求两值的真实差小于半环，因此取 `BIG_STRIDE = 2^31 − 1`。比较时先做 32 位无符号减法，再用差值所在的半环判断大小。长时间休眠可能使旧的低 32 位看起来仍在有效区间，入队时因此还要用 64 位虚拟时间判断其是否过旧，并在需要时把旧值抬到当前下限。

若任务持续可运行且每次用满同长时间片，经过 `n_i` 次调度后，任务 `i` 的虚拟进度增加 `n_i × pass_i`。任务间的进度差有界，所以长期调度次数之比趋近于步长的反比。步长按 `BIG_STRIDE / priority` 取整并设置下限 1，常用权重下的 CPU 份额近似与优先级成正比。

## Challenge 2 · 简化 CFS

单核运行队列按虚拟运行时间排序，调度时取队首。实际运行一 tick 后，当前进程的虚拟运行时间增加 `2^32 / max(weight, 1)`。权重越大，每 tick 增长越慢。当队首任务的虚拟运行时间小于或等于当前任务时，设置 `need_resched`，由通用调度路径完成切换。新进程和唤醒进程入队时，虚拟运行时间至少取队列的当前下限，避免积累过多休眠优势。这个版本采用排序链表，插入成本为 O(n)，适用于本实验的单核场景。

## 共享接口改动

- **调度类选择。** `code/Makefile` 将显式指定的 `LAB6_SCHED_CLASS` 传给内核编译，`sched.c` 的 `sched_init()` 绑定相应对象。默认选择斜堆版 `stride_sched_class`。`default_sched.h` 新增链表版和 CFS 的调度类声明，现有 `sched_class` 回调接口保持一致。
- **虚拟时间字段。** `proc.h` 新增 64 位的 `lab6_vtime_at_dispatch` 和 `lab6_vruntime`，由 `proc.c` 的 `alloc_proc()` 初始化为零。前者供两版 Stride 识别进程长睡眠后的旧值，后者供 CFS 累计按权重折算的实际 CPU 节拍。`sched.h` 在运行队列新增 `lab6_min_vtime`，由所选算法初始化，分别充当 Stride 的队列虚拟进度下限和 CFS 的最小虚拟运行时间。

## 验证结果

| 调度器 | `priority.c` 的 `sched result` | 专项结果 |
|---|---|---|
| 斜堆版 Stride | `1 2 2 3 3` | 通过回绕、长休眠入队和时间片检查 |
| 链表版 Stride | `1 2 2 3 3` | 与斜堆版的 200 次选取顺序完全一致 |
| 简化 CFS | `1 2 3 4 5` | 权重 1:3 的任务获得 50:150 个节拍，发生 99 次进程切换 |

三种策略都跑完了 `priority.c`，用户进程正常退出，内存检查通过。两版 Stride 的专项用例对权重 1:3 的任务分别选取 50 和 150 次。`priority.c` 的 `sched result` 由固定窗口内的工作量换算，包含进程启动和结束的影响。专项用例的选取次数和节拍数提供了直接的份额数据。[完整串口日志](https://github.com/lxi12345679000/OS-104/tree/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/lqx-logs) · [专项测试源码](https://github.com/lxi12345679000/OS-104/blob/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/lqx_scheduler_checks.c)

石欣哲合并后在 GCC 15.1.0 和 QEMU 4.1.1 环境运行完整 `make grade`，得分 **60/60**。RR Scheduler、Stride Scheduler 和 `priority` 三项通过。CFS 的验证结果见上表的专项日志。[整组评分日志](https://github.com/lxi12345679000/OS-104/blob/7b9a379e8dd67f4fe2e4e9edde867ef60698f5a4/logs/make_grade_lab6.txt)

### 复跑命令

在仓库的 `code/` 目录执行，每切换一种策略就清理一次构建缓存。

```bash
export PATH=/opt/riscv/bin:/opt/qemu-4.1.1/bin:$PATH
for policy in stride_sched_class stride_list_sched_class cfs_sched_class; do
    make clean
    make build-priority LAB6_SCHED_CLASS="$policy"
    timeout 12s make qemu </dev/null
done
```
