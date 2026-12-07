# mini_rtos

基于 ARM Cortex-M3（STM32F103x6，32 KB Flash / 10 KB RAM，8 MHz HSI）从零手写的轻量级抢占式 RTOS 内核。

## 里程碑进度

- [x] **Level 0**：独立 CMake 工程搭建 + Git 初始化 + DWT 周期计数器测量模块
- [ ] **Level 1**：TCB 任务控制块 + 初始栈帧伪造 + SVC 启动首个任务（MSP → PSP）
- [ ] **Level 2**：PendSV 上下文切换 + SysTick 节拍，双任务轮流运行
- [ ] **Level 3**：优先级位图 O(1) 抢占调度 + 延时链表
- [ ] **Level 4**：信号量 + 消息队列（阻塞 / 超时 / 唤醒）
- [ ] **Level 5**：互斥锁 + 优先级继承（优先级翻转对比实验）
- [ ] **Level 6**：任务栈溢出检测（栈底魔数 + 高水位）
- [ ] **Level 7**：移植 DS3231 + OLED + 串口校时应用
- [ ] **Level 8**：与 FreeRTOS 同场景对比（Flash / RAM / 上下文切换周期）

## 编译与烧录

```powershell
cmake --preset Debug
cmake --build --preset Debug
openocd -f openocd.cfg -c "program build/Debug/mini_rtos.elf verify reset exit"
```

串口日志：`USART1`（`PA9` TX / `PA10` RX），`115200 8N1`。
