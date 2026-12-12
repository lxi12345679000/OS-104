# 两版 Stride 与 CFS

负责人为 2412634 罗茜。基线为正式仓库 `lab6` 分支的 `820c0a4`。验证环境为 Docker Ubuntu 22.04.5、SiFive RISC-V GCC 10.2.0 和 QEMU 4.1.1。

## 实现规格

功能模块三使用同一份选取规则、时间片逻辑和边界处理。斜堆版从堆根取得最小 stride，链表版遍历就绪队列选取最小 stride。两个版本都按 PID 打破相同 stride 的平局，入队和出队同步维护 `rq` 和 `proc_num`。空队列返回 `NULL`，零优先级按 1 处理，极高优先级的步长至少为 1。选取时更新 stride，框架紧接着出队被选中的进程。

CFS 是单核简化实现。就绪链表按虚拟运行时间排序，每个节拍将 `2^32 / max(weight, 1)` 加到当前任务的虚拟运行时间上。若队首任务的虚拟运行时间已经追平或低于当前任务，标记重新调度。新进程和唤醒进程入队时会把虚拟运行时间抬高到队列下限，以限制休眠带来的调度优势。排序链表的插入为线性复杂度。

### 共享接口改动

- **编译时选择调度类。** `code/Makefile` 将显式指定的 `LAB6_SCHED_CLASS` 作为内核编译宏传入，`sched.c` 在 `sched_init()` 中绑定所选调度类，省略该参数时选择斜堆版 `stride_sched_class`。`default_sched.h` 新增链表版 `stride_list_sched_class` 和简化版 `cfs_sched_class` 的声明，三种策略共用现有的 `sched_class` 回调。
- **保存虚拟时间。** `proc.h` 新增两个 64 位进程字段，由 `proc.c` 的 `alloc_proc()` 初始化为零。两版 Stride 使用 `lab6_vtime_at_dispatch` 记录最近一次派发时的队列虚拟时间，以识别长期休眠进程的旧 stride。CFS 使用 `lab6_vruntime` 累计按权重折算的实际 CPU 节拍。`sched.h` 在运行队列中新增 `lab6_min_vtime`，由所选算法初始化，分别作为 Stride 的虚拟进度下限或 CFS 的最小虚拟运行时间。

### Stride 的差值上界、回绕与份额

设最大步长为 `PASS_MAX`。若一轮开始时全部就绪进程的 stride 落在 `[m, m + PASS_MAX]`，本轮只推进最小值 `m`，推进后它仍在该区间内。因此新的最大值与最小值之差仍不超过 `PASS_MAX`。初始 stride 相同，所以固定就绪集合下可逐轮归纳。实际实现把较旧的入队值抬到当前虚拟时间，并用 64 位队列下限识别长期休眠的进程，避免古老的 32 位数值回绕后看起来仍然有效。

两个有效 stride 的真实差值必须小于半个 32 位环。取 `BIG_STRIDE = 2^31 - 1`，即 `0x7fffffff`。先做 32 位无符号减法，再用差值是否位于上半环判断顺序。

若进程长期同时可运行且用满相同长度的时间片，令 `n_i` 是其被选中的次数，`pass_i` 是步长。各进程的 `n_i × pass_i` 长期只差一个有界量，所以 `n_i / n_j` 趋近于 `pass_j / pass_i`。在常用优先级范围内，按优先级倒数选步长，份额近似与优先级成正比。整数除法和最小步长会限制极端权重的分辨率。

## 实际提示词与验证过程

任务的原始提示词：

> 我是罗茜。请基于正式仓库的 lab6 分支创建 feat/lab6-stride-lqx，完成我负责的两版 Stride 和 CFS，用 QEMU 4.1.1 验证并保留日志，然后推送分支。合并和完整 make grade 由石欣哲负责。

实现细节由指导书、正式分支中的 `sched_class` 接口和上面的规格确定。回归测试从 32 位回绕边界开始，验证两版 Stride 的 200 次调度顺序相同。另检查长休眠回队、空队列、零优先级和时间片耗尽。CFS 用固定的 200 个节拍核对权重分配，同时验证重新调度和唤醒下限。测试过程中，首次专项运行让 QEMU 继承了 Docker 中执行脚本的标准输入，干扰了脚本的后续命令。重跑时把 QEMU 的标准输入接到 `/dev/null`，保留成功运行的日志。

## QEMU 4.1.1 验证记录

| 调度器 | `priority.c` 的 `sched result` | 完整串口日志 |
|---|---|---|
| 斜堆版 Stride | `1 2 2 3 3` | [stride_scheduler.txt](lqx-logs/stride_scheduler.txt) |
| 链表版 Stride | `1 2 2 3 3` | [stride_list_scheduler.txt](lqx-logs/stride_list_scheduler.txt) |
| CFS | `1 2 3 4 5` | [cfs_scheduler.txt](lqx-logs/cfs_scheduler.txt) |

三次都观察到五个子进程退出和内存检查通过。现有 `priority.c` 报告的是固定窗口内的工作量估计，包含进程启动和结束开销。专项测试中，两版 Stride 的 200 次选取顺序完全相同，权重 1:3 的任务分别获得 50 和 150 次调度。CFS 对相同权重分别分配了 50 和 150 个节拍，并发生了 99 次进程切换。[专项测试日志](lqx-logs/focused.txt)

在仓库根目录进入 `code/` 后可逐个复跑。每次切换调度类前清理构建缓存。

```bash
export PATH=/opt/riscv/bin:/opt/qemu-4.1.1/bin:$PATH
for policy in stride_sched_class stride_list_sched_class cfs_sched_class; do
    make clean
    make build-priority LAB6_SCHED_CLASS="$policy"
    timeout 12s make qemu </dev/null
done
```

专项用例在临时副本中运行。下面的命令从仓库根目录开始，并使用同一套工具链环境变量。

```bash
checks=$(mktemp -d)
cp -R code/. "$checks/"
sed -i '/^static void lab6_pass/i static void lqx_scheduler_checks(void);' "$checks/tools/test_lab6.c"
sed -i '/lab6_pass("Stride Scheduler");/a\    lqx_scheduler_checks();' "$checks/tools/test_lab6.c"
cat report/lqx_scheduler_checks.c >> "$checks/tools/test_lab6.c"
(
    cd "$checks"
    python3 tools/inject.py "$PWD"
    make clean
    make build-priority
    timeout 12s make qemu </dev/null
)
```

默认启动仍选择斜堆版 Stride。主分支合并和完整 `make grade` 由石欣哲执行。
