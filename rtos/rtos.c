#include <stddef.h>
#include "stm32f1xx.h"
#include "rtos.h"

static void rtos_idle_task(void *arg);
static void rtos_delay_insert(rtos_tcb_t *tcb);
static rtos_tcb_t *rtos_delay_pop(void);
void rtos_ready_insert(rtos_tcb_t *tcb);
void rtos_ready_remove(rtos_tcb_t *tcb);
static uint32_t rtos_enter_critical(void);
static void rtos_exit_critical(uint32_t primask);

#define RTOS_MAX_TASKS 3U

static rtos_tcb_t *rtos_task_list[RTOS_MAX_TASKS];
static uint32_t idle_stack[128] __attribute__((aligned(8)));
static rtos_ready_queue_t rtos_ready_queues[32] = {0};
static rtos_tcb_t *rtos_delay_list = NULL;
static uint32_t rtos_task_count = 0U;

static volatile uint32_t rtos_tick_count = 0;
static volatile uint8_t rtos_running = 0;
static uint32_t rtos_ready_bitmap = 0;
rtos_tcb_t * volatile rtos_current_tcb = NULL;
rtos_tcb_t * volatile rtos_next_tcb = NULL;
static rtos_tcb_t rtos_idle_tcb;

static uint32_t rtos_enter_critical(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void rtos_exit_critical(uint32_t primask)
{
    __set_PRIMASK(primask);
}
static int rtos_task_register(rtos_tcb_t *tcb)
{
    if (tcb == NULL || tcb->sp == NULL)
    {
        return -1;
    }

    if (rtos_task_count >= RTOS_MAX_TASKS)
    {
        return -1;
    }

    for (uint32_t i = 0U; i < rtos_task_count; i++)
    {
        if (rtos_task_list[i] == tcb)
        {
            return -1;
        }
    }

    rtos_task_list[rtos_task_count] = tcb;

    rtos_task_count++;

    return 0;
}

void rtos_init(void)
{
    NVIC_SetPriority(PendSV_IRQn, 15U);
    NVIC_SetPriority(SysTick_IRQn, 14U);
    int ret = rtos_task_create(&rtos_idle_tcb,
                                idle_stack,
                                128U,
                                rtos_idle_task,
                                NULL,
                                31U);
    if(ret != 0){
        while(1)
        {

        }
    }
}

void rtos_delay(uint32_t ticks)
{
    // 1. 如果 ticks 为 0，直接返回
    if(ticks == 0) return;
    if (ticks > INT32_MAX) return;
    // 2. 进入临界区
    uint32_t primask = rtos_enter_critical();
    // 3. 记录当前任务的 delay_start 和 delay_ticks
    rtos_current_tcb->delay_start = rtos_tick_count;
    rtos_current_tcb->delay_ticks = ticks;
    // 4. 将当前任务状态设置为 BLOCKED
    rtos_current_tcb->state = RTOS_TASK_BLOCKED;
    // 5. 将当前任务从就绪队列删除
    rtos_ready_remove(rtos_current_tcb);
    rtos_delay_insert(rtos_current_tcb);
    // 6. 调用 rtos_yield() 请求任务切换
    rtos_yield();
    // 7. 退出临界区
    rtos_exit_critical(primask);
}

static void rtos_delay_check(void)
{
    while(rtos_delay_list != NULL)
    {
         rtos_tcb_t *p = rtos_delay_list;
        /* code */
         if ((uint32_t)(rtos_tick_count - p->delay_start)
            < p->delay_ticks)
        {
            return;
        }
        p = rtos_delay_pop();
        p->state = RTOS_TASK_READY;
        rtos_ready_insert(p);
    }
   
    return;
}

static void rtos_task_exit_error(void)
{
    while (1)
    {
    }
}

void rtos_start(rtos_tcb_t *tcb)
{
    if (tcb == NULL || tcb->sp == NULL)
    {
        return;
    }

    uint32_t found = 0U;

    for (uint32_t i = 0U; i < rtos_task_count; i++)
    {
        if (rtos_task_list[i] == tcb)
        {
            found = 1U;
            break;
        }
    }

    if (found == 0U)
    {
        return;
    }

    tcb->state = RTOS_TASK_RUNNING;
    rtos_current_tcb = tcb;

    rtos_next_tcb = tcb;

    __asm volatile("svc 0" ::: "memory");

    while (1)
    {
    }

}

__attribute__((naked))
void SVC_Handler(void)
{
    __asm volatile(
        "ldr r0, =rtos_current_tcb \n"
        "ldr r0, [r0]             \n"
        "ldr r0, [r0]             \n"
        "ldmia r0!, {r4-r11}      \n"
        "msr psp, r0             \n"
        "ldr r0, =rtos_running   \n"
        "movs r1, #1             \n"
        "strb r1, [r0]           \n"
        "ldr lr, =0xFFFFFFFD     \n"
        "bx lr                   \n"
    );

}

uint32_t *rtos_stack_init(
    uint32_t *stack_top,
    void (*entry)(void *),
    void *arg)
{
    uint32_t *sp = stack_top;

    /* 硬件异常栈帧 */
    *(--sp) = 0x01000000U;                     // xPSR
    *(--sp) = (uint32_t)(uintptr_t)entry & ~1U; // PC
    *(--sp) = (uint32_t)(uintptr_t)rtos_task_exit_error; // LR
    *(--sp) = 0U;                             // R12
    *(--sp) = 0U;                             // R3
    *(--sp) = 0U;                             // R2
    *(--sp) = 0U;                             // R1
    *(--sp) = (uint32_t)(uintptr_t)arg;        // R0
    /* 软件上下文 */

    *(--sp) = 0U; // R11
    *(--sp) = 0U; // R10
    *(--sp) = 0U; // R9
    *(--sp) = 0U; // R8
    *(--sp) = 0U; // R7
    *(--sp) = 0U; // R6
    *(--sp) = 0U; // R5
    *(--sp) = 0U; // R4

    return sp;
}

void rtos_switch_state(void)
{
    rtos_task_state_t state = rtos_current_tcb->state;
    if(state == RTOS_TASK_RUNNING)
    {
        rtos_current_tcb->state = RTOS_TASK_READY;
    }

    rtos_next_tcb->state = RTOS_TASK_RUNNING;
}
__attribute__((naked))
void PendSV_Handler(void)
{
    __asm volatile(
        "cpsid i                     \n"
        
        /* 1. 保存旧任务上下文 */
        "mrs r0, psp                 \n"
        "stmdb r0!, {r4-r11}         \n"

        "ldr r1, =rtos_current_tcb   \n"
        "ldr r1, [r1]               \n"
        "str r0, [r1]               \n"
        "push {r3, lr}              \n"
        "bl rtos_switch_state       \n"
        "pop {r3, lr}               \n"
        /* 2. 更新当前任务指针 */
        "ldr r1, =rtos_next_tcb      \n"
        "ldr r2, [r1]               \n"

        "ldr r1, =rtos_current_tcb   \n"
        "str r2, [r1]               \n"

        /* 3. 恢复新任务上下文 */
        "ldr r0, [r2]               \n"
        "ldmia r0!, {r4-r11}         \n"

        "msr psp, r0                \n"
         "cpsie i                     \n"
        /* 4. 异常返回 */
        "bx lr                      \n"
       
    );
}

void rtos_yield(void)
{
    rtos_schedule();
    if(rtos_next_tcb == rtos_current_tcb) 
        return;
    
    SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
}

void rtos_tick_handler(void)
{
    if(rtos_running == 0)
        return;

    rtos_tick_count++;
    rtos_delay_check();
    rtos_yield();
}

uint32_t rtos_get_tick(void)
{
    return rtos_tick_count;
}

void rtos_bitmap_set(uint8_t priority)
{
    rtos_ready_bitmap |= 1U << priority ;// 将对应的 bit 置 1
}

void rtos_bitmap_clear(uint8_t priority)
{
    rtos_ready_bitmap &= ~(1U << priority);// 将对应的 bit 清 0
}

uint8_t rtos_get_highest_priority(void)
{
    if(rtos_ready_bitmap == 0)
        return 0xFF;

    return __CLZ(__RBIT(rtos_ready_bitmap));// 否则找到最低置位 bit 对应的优先级
}

void rtos_ready_insert(rtos_tcb_t *tcb)
{
    if(tcb == NULL) return;
    // 1. 根据任务优先级获取对应的就绪队列
    rtos_ready_queue_t *queue = &rtos_ready_queues[tcb->priority];
    // 2. 将 tcb->next 设置为 NULL
    tcb->next = NULL;
    // 3. 分别处理空队列和非空队列的插入
    if(queue->head == NULL)
    {
        queue->head = tcb;
    }
    else
    {
        queue->tail->next = tcb;
    }
    
    // 4. 更新 tail 指针
    queue->tail = tcb;
    // 5. 设置对应的优先级位图
    rtos_bitmap_set(tcb->priority);
}

void rtos_ready_remove(rtos_tcb_t *tcb)
{
    if(tcb == NULL) return;
    // 1. 获取对应优先级的队列
    rtos_ready_queue_t *queue = &rtos_ready_queues[tcb->priority];
    // 2. 遍历链表，找到目标节点及其前驱节点
    rtos_tcb_t *pre = NULL;
    rtos_tcb_t *current = queue->head;

    while (current != NULL && current != tcb)
    {
        pre = current;
        current = current->next;
    }
    // 3. 将目标节点从链表中移除
    if (current == NULL)
        return;

    if (pre == NULL)
    {
        queue->head = current->next;
    }
    else
    {
        pre->next = current->next;
    }

    if (current == queue->tail)
    {
        queue->tail = pre;
    }
    // 5. 如果队列为空，清除对应位图
    if(queue->head == NULL) rtos_bitmap_clear(tcb->priority);
    // 6. 将被删除节点的 next 设置为 NULL
    current->next = NULL;
}

void rtos_ready_rotate(uint8_t priority)
{
    // 将队首任务移动到队尾
    rtos_ready_queue_t *queue = &rtos_ready_queues[priority];
    if(queue->head == NULL || queue->head->next == NULL)
        return;
    
    rtos_tcb_t *head = queue->head;
    queue->head = head->next;
    head->next = NULL;
    queue->tail->next = head;
    queue->tail = head;
}

static void rtos_idle_task(void *arg)
{
    (void)arg;
    while (1)
    {
        /* code */
        __WFI();
    }

}

int rtos_task_create(rtos_tcb_t *tcb,
                     uint32_t *stack,
                     uint32_t stack_size,
                     void (*entry)(void *),
                     void *arg,
                     uint8_t priority)
{
    uint32_t *stack_top;

    if (tcb == NULL || stack == NULL || entry == NULL)
    {
        return -1;
    }

    if (stack_size < 16U || priority > 31U)
    {
        return -1;
    }

    if (rtos_task_count >= RTOS_MAX_TASKS)
    {
        return -1;
    }

    for (uint32_t i = 0U; i < rtos_task_count; i++)
    {
        if (rtos_task_list[i] == tcb)
        {
            return -1;
        }
    }

    stack_top = stack + stack_size;

    if (((uintptr_t)stack_top & 0x7U) != 0U)
    {
        return -1;
    }

    tcb->sp = rtos_stack_init(stack_top, entry, arg);
    tcb->state = RTOS_TASK_READY;
    tcb->priority = priority;
    tcb->delay_start = 0;
    tcb->delay_ticks = 0;

    int ret = rtos_task_register(tcb);
    if(ret < 0) return ret;
    rtos_ready_insert(tcb);
    return ret;
}

void rtos_schedule(void)
{
    uint8_t hpriority = rtos_get_highest_priority();
    if (hpriority == 0xFF)
    {
        rtos_next_tcb = NULL;
        return;
    }

    rtos_ready_queue_t *queue = &rtos_ready_queues[hpriority];
    if(rtos_current_tcb == queue->head)
    {
        rtos_ready_rotate(hpriority);   
    }
    rtos_next_tcb = queue->head;
}

static void rtos_delay_insert(rtos_tcb_t *tcb)
{
    if(tcb == NULL) return;

    rtos_tcb_t *prev = NULL;
    rtos_tcb_t *current = rtos_delay_list;
    uint32_t new_deadline = tcb->delay_start+tcb->delay_ticks;
    uint32_t current_deadline;
    while (current != NULL)
    {
        /* code */
        current_deadline = current->delay_start + current->delay_ticks;
        if((int32_t)(current_deadline - new_deadline) > 0)
            break;
        
        prev = current;
        current = current->next;

    }

    if(prev == NULL) 
    {
        tcb->next = current;
        rtos_delay_list = tcb;
    }
    else
    {
        tcb->next = current;
        prev->next = tcb;
    }
    
}

static rtos_tcb_t *rtos_delay_pop(void)
{
    // 1. 如果链表为空，返回 NULL
    if(rtos_delay_list == NULL) return NULL;
    // 2. 保存原来的头节点
    rtos_tcb_t *head = rtos_delay_list;
    // 3. 更新链表头指针
    rtos_delay_list = head->next;
    // 4. 清除被删除节点的 next
    head->next = NULL;
    // 5. 返回被删除的节点
    return head;
}

static void rtos_sem_wait_insert(rtos_sem_t *sem,
                                 rtos_tcb_t *tcb)
{
    if(sem == NULL || tcb == NULL) return;
    rtos_tcb_t *prev = NULL;
    rtos_tcb_t *current = sem->wait_head;
    while (current != NULL)
    {
        /* code */
        if(current->priority > tcb->priority)
        {
            break;
        }
        prev = current;
        current = current->next;
    }

    if(prev == NULL)
    {
        tcb->next = current;
        sem->wait_head = tcb;
    }
    else
    {
        tcb->next = current;
        prev->next = tcb;
    }
    
    if(current == NULL)
    {
        sem->wait_tail = tcb;
        tcb->next = NULL;
    }
    
    return;
}

static rtos_tcb_t *rtos_sem_wait_pop(rtos_sem_t *sem)
{
    if(sem == NULL || sem->wait_head == NULL) return NULL;

    rtos_tcb_t *wait_head = sem->wait_head;
    sem->wait_head = wait_head->next;

    if(sem->wait_head == NULL)
    {
        sem->wait_tail = NULL;
    }

    wait_head->next = NULL;

    return wait_head;
}

int rtos_sem_init(rtos_sem_t *sem,
                  uint32_t initial_count,
                  uint32_t max_count)
{
    if(sem == NULL || max_count == 0 || initial_count > max_count) return -1;
    
    sem->count = initial_count;
    sem->max_count = max_count;
    sem->wait_head = NULL;
    sem->wait_tail = NULL;

    return 0;
}

int rtos_sem_take(rtos_sem_t *sem)
{
    if(sem == NULL) return -1;
    uint32_t primask = rtos_enter_critical();
    
    if(sem->count > 0)
    {
        sem->count--;
    }
    else
    {
        rtos_current_tcb->state = RTOS_TASK_BLOCKED;
        rtos_ready_remove(rtos_current_tcb);
        rtos_sem_wait_insert(sem, rtos_current_tcb);
        rtos_yield();
    }

    rtos_exit_critical(primask);
    return 0;
}

int rtos_sem_give(rtos_sem_t *sem)
{
    
    if(sem == NULL) 
        return -1;
    int ret = 0;
    uint32_t primask = rtos_enter_critical();
    if(sem->wait_head != NULL)
    {
        rtos_tcb_t *tcb = rtos_sem_wait_pop(sem);
        tcb->state = RTOS_TASK_READY;
        rtos_ready_insert(tcb);
        ret = 0;
    }else if(sem->count == sem->max_count) 
    {
        ret = -2;
    }else
    {
        sem->count++;
    }
    

    rtos_exit_critical(primask);

    return ret;
}