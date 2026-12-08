# Mini RTOS v0.3 — 开发进度与内核框架

> 阶段零至阶段三已完成基础实验，下一步进入阶段四：任务间通信与同步。v0.3 为建议版本号。

## 1. 项目概况

| 项目 | 配置 |
|---|---|
| MCU | STM32F103C8T6 / ARM Cortex-M3 |
| 语言与工具链 | C、Thumb 汇编、ARM GCC、CMake |
| 调试 | ST-Link V2、OpenOCD、GDB |
| 底层支持 | HAL、CMSIS |
| 内存管理 | 静态分配 |
| 调度策略 | 固定优先级抢占、同优先级轮转 |
| 优先级 | 0～31，数值越小优先级越高 |
| 系统节拍 | 当前实验为 1 ms |
| 当前任务容量 | 3（A、B、Idle） |

## 2. 内核整体架构

```mermaid
flowchart TD
    A[应用任务 A / B / Idle] --> B[RTOS API]
    B --> C[任务管理与 TCB]
    B --> D[调度器与就绪队列]
    B --> E[节拍与延时链表]
    C --> F[Cortex-M3 移植层]
    D --> F
    E --> F
    F --> G[SVC / PendSV / SysTick]
    G --> H[STM32F103C8T6]
```

- 应用层：独立任务及任务栈。
- API 层：初始化、创建、启动、主动让出 CPU、延时和节拍读取。
- 内核层：任务状态、注册表、就绪队列、优先级位图、有序延时链表、临界区。
- 移植层：异常机制、MSP/PSP、EXC_RETURN、寄存器保存恢复、PRIMASK。

## 3. 已完成阶段

| 阶段 | 内容 | 进度 |
|---|---|---|
| 0 | 独立工程、GDB、DWT 计时 | 完成 |
| 1 | TCB、任务栈、SVC 启动首任务 | 完成 |
| 2 | PendSV、主动切换、SysTick 抢占 | 完成 |
| 3 | 任务状态、优先级、位图、Idle、阻塞及延时链表 | 基础实验完成 |
| 4 | 信号量与消息队列 | 下一阶段 |
| 5 | 互斥锁与优先级继承 | 未开始 |
| 6 | 栈溢出检测与内核监控 | 未开始 |
| 7 | 实际项目移植 | 未开始 |
| 8 | FreeRTOS 对比分析 | 未开始 |

## 4. 核心数据结构

以下为根据历次代码审查整理的结构示意；最终源码中的枚举顺序及字段排列以实际工程为准。

```c
typedef enum {
    RTOS_TASK_RUNNING,
    RTOS_TASK_READY,
    RTOS_TASK_BLOCKED
} rtos_task_state_t;

typedef struct rtos_tcb {
    uint32_t *sp;
    rtos_task_state_t state;
    uint8_t priority;
    struct rtos_tcb *next;
    uint32_t delay_start;
    uint32_t delay_ticks;
} rtos_tcb_t;

typedef struct {
    rtos_tcb_t *head;
    rtos_tcb_t *tail;
} rtos_ready_queue_t;
```

`sp` 必须位于 TCB 首成员，现有汇编依赖偏移量为 0。每个任务有独立任务栈，栈顶满足 8 字节对齐。

| 内核变量 | 职责 |
|---|---|
| `rtos_task_list[]`、`rtos_task_count` | 所有已注册任务 |
| `rtos_current_tcb`、`rtos_next_tcb` | 当前任务与下一任务 |
| `rtos_ready_queues[32]` | 每个优先级的可运行任务队列（含 RUNNING） |
| `rtos_ready_bitmap` | 记录哪些优先级队列非空 |
| `rtos_delay_list` | 按唤醒时间排序的阻塞任务链表 |
| `rtos_tick_count` | 内核独立节拍 |
| `rtos_running` | 内核启动状态 |
| `rtos_idle_tcb`、`idle_stack[128]` | Idle 控制块与 512 字节独立栈 |

就绪队列与延时链表互斥，当前复用 TCB 的 `next` 指针。任务必须从原链表摘除后才能加入新链表。

## 5. 已实现函数

| 模块 | 函数 |
|---|---|
| 初始化及启动 | `rtos_init()`、`rtos_start()` |
| 任务管理 | `rtos_task_create()`、`rtos_task_register()`、`rtos_stack_init()`、`rtos_switch_state()` |
| 异常处理 | `SVC_Handler()`、`PendSV_Handler()` |
| 调度 | `rtos_schedule()`、`rtos_yield()` |
| 系统节拍 | `rtos_tick_handler()`、`rtos_get_tick()` |
| 优先级位图 | `rtos_bitmap_set()`、`rtos_bitmap_clear()`、`rtos_get_highest_priority()` |
| 就绪队列 | `rtos_ready_insert()`、`rtos_ready_remove()`、`rtos_ready_rotate()` |
| 空闲任务 | `rtos_idle_task()` |
| 延时管理 | `rtos_delay()`、`rtos_delay_insert()`、`rtos_delay_pop()`、`rtos_delay_check()` |

共 23 个核心函数，另在现有 HAL `SysTick_Handler()` 中接入内核节拍处理，保留 `HAL_IncTick()`。

## 6. 内核运行机制

### 6.1 首任务启动

```text
main → rtos_init（创建 Idle）→ 创建用户任务 → rtos_start
  → SVC → 恢复 R4～R11 → 设置 PSP → rtos_running = 1
  → EXC_RETURN（0xFFFFFFFD）→ 恢复硬件栈帧 → 首任务运行
```

### 6.2 上下文切换

Cortex-M3 基本上下文共 16 个 32 位寄存器，占 64 字节，不含额外对齐及函数栈空间。

| 栈帧 | 寄存器 | 大小 |
|---|---|---|
| 软件保存（低地址，TCB.sp 指向此处） | R4～R11 | 32 B |
| 硬件异常栈帧 | R0～R3、R12、LR、PC、xPSR | 32 B |

PendSV 保存旧任务 PSP 对应上下文，将旧栈指针写入 TCB，更新状态及当前任务指针，再恢复新任务上下文。调用 C 辅助函数时保存 LR（EXC_RETURN），并维持 MSP 的 8 字节对齐。

### 6.3 抢占式调度

```mermaid
flowchart TD
    A[SysTick 中断] --> B[更新 HAL 与 RTOS 节拍]
    B --> C[唤醒到期任务]
    C --> D[rtos_yield / rtos_schedule]
    D --> E[RBIT + CLZ 查找最高就绪优先级]
    E --> F[选择队首，必要时同优先级轮转]
    F --> G{需要切换?}
    G -->|否| H[继续当前任务]
    G -->|是| I[设置 ICSR PENDSVSET]
    I --> J[PendSV 保存旧任务上下文]
    J --> K[更新任务状态及 TCB 指针]
    K --> L[恢复新任务上下文]
```

- 位图 bit p 表示优先级 p 存在可运行任务。
- `__CLZ(__RBIT(bitmap))` 找到最低置位 bit；空位图返回 `0xFF`。
- 高优先级任务优先；同优先级队列通过队首移至队尾实现轮转。
- PendSV 优先级 15，SysTick 优先级 14（当前配置）。

### 6.4 阻塞与唤醒

```mermaid
stateDiagram-v2
    [*] --> READY: 创建
    READY --> RUNNING: 调度选中
    RUNNING --> READY: 抢占或轮转
    RUNNING --> BLOCKED: rtos_delay
    BLOCKED --> READY: 延时到期
```

`rtos_delay()` 在临界区内记录开始节拍及延时时长，设置 BLOCKED，从就绪队列删除并插入延时链表，挂起 PendSV 后恢复中断屏蔽状态。

SysTick 只检查延时链表头部，逐个摘除到期任务并重新加入就绪队列，最后执行调度。

延时到期判断：

```c
(uint32_t)(rtos_tick_count - tcb->delay_start) >= tcb->delay_ticks
```

截止时间排序使用无符号差值再转有符号数（当前 GCC/Cortex-M3 实现），约束延时时长不超过 `INT32_MAX`，并保证待比较时间在半个计数周期内。该回绕边界仍需专项验证。

### 6.5 Idle 空闲任务

Idle 优先级为 31，始终可运行，循环执行 `__WFI()`。当所有用户任务阻塞时，Idle 获得 CPU，使调度器始终有合法候选任务。

## 7. 算法复杂度

| 操作 | 当前复杂度 |
|---|---|
| 最高就绪优先级查找 | O(1) |
| 调度任务选择 | O(1) |
| 就绪队列插入 / 轮转 | O(1) |
| 单向就绪队列任意节点删除 | O(n) |
| 有序延时链表插入 | O(n) |
| 延时链表队首摘除 | O(1) |
| 无任务到期时检查 | O(1) |
| 唤醒 k 个到期任务 | O(k) |

复杂度是算法分析，不是实测执行时间。完整上下文切换耗时尚待 DWT 测量。

## 8. 硬件验证记录

已完成 DWT 计时、首任务启动、双向上下文切换、主动调度、SysTick 抢占、任务状态转换、不同及相同优先级调度、位图调度、Idle 注册及运行、阻塞唤醒和延时链表基础实验。

| 实验 | 观测结果 |
|---|---|
| 不同优先级 A=2、B=3 | A 增长，B=0 |
| 相同优先级 A=B=2 | 位图 0x4，队首队尾交换，A=49171521、B=49171471 |
| Idle 注册 | 任务数 3，位图 0x8000000C |
| 基础延时实验 | A=30、B=60，均 BLOCKED，Idle 运行 |
| 延时链表实验 | A=88、B=176，链表头 A，next 指向 B |
| 用户任务阻塞期间 | 位图 0x80000000，当前任务 Idle |
| A 唤醒断点 | 位图 0x8000000C，延时链表 NULL，A 获得 CPU，B 也已就绪 |

最近实验表明 A 延时 1000 ticks、B 延时 500 ticks 时，执行次数呈 1:2。基本功能闭环已验证，但未专项验证所有插入顺序、节拍回绕、长时间运行和中断竞争边界。

GDB 调试注意事项：

- `p/x` 查看十六进制位图，`p` 查看 TCB 与队列；先判断链表指针非 NULL，再访问成员。
- 复位入口处 `.bss` 尚未初始化，不应把此时的随机 RAM 值当作内核故障。
- `b` 仅设置断点，`c` 才继续运行；`si` 执行单条机器指令。
- OpenOCD 断连后需重新建立调试现场。
- 最近实验出现 `Source file is more recent than executable`，应重新编译、烧录并加载匹配的 ELF 后复核。

## 9. 当前限制及待完善事项

- 临界区已采用 PRIMASK，但尚未统一封装；尚未建立完整的 ISR API 和并发保护规范。
- 当前限定启动前创建任务、普通任务在中断未屏蔽时调用延时；Idle 禁止阻塞。普通任务是否禁止使用优先级 31 尚需落实。
- `rtos_yield()` 在找不到候选任务时的保护、启动时首任务选择规则、主动 yield 与节拍并发时的调度一致性仍需审查。
- 延时半周期约束、Tick 回绕与边界条件需要专项测试。
- 尚无信号量、消息队列、互斥锁、优先级继承、任务删除、动态内存管理、栈溢出检测及统一错误处理。
- 尚未测量完整内核的 Flash/RAM 占用与上下文切换延迟。

## 10. 后续开发计划

阶段四：任务间通信与同步。

1. 4.1 临界区接口封装。
2. 4.2 信号量原理与数据结构。
3. 4.3 信号量获取与任务阻塞。
4. 4.4 信号量释放与任务唤醒。
5. 4.5 等待超时机制。
6. 4.6 消息队列。
7. 4.7 生产者与消费者综合实验。

引入事件等待与超时机制后，任务可能同时属于事件等待链表及超时链表，现有单一 `next` 指针设计届时需要扩展。

---

当前定位：具备基本实时调度能力的教学型微型 RTOS，而非生产级内核。本文依据对话中的代码和 GDB 实验整理，未直接审计完整工程源码。
