#ifndef MINI_RTOS_H
#define MINI_RTOS_H

#include <stdint.h>

typedef enum
{
    RTOS_TASK_READY,
    RTOS_TASK_RUNNING,
    RTOS_TASK_BLOCKED
} rtos_task_state_t;

typedef struct rtos_tcb
{
    uint32_t *sp;
    rtos_task_state_t state;
    uint8_t priority;
    struct rtos_tcb *next;
    uint32_t delay_start;
    uint32_t delay_ticks;
} rtos_tcb_t;

typedef struct
{
    rtos_tcb_t *head;
    rtos_tcb_t *tail;
} rtos_ready_queue_t;

typedef struct
{
    uint32_t count;
    uint32_t max_count;

    rtos_tcb_t *wait_head;
    rtos_tcb_t *wait_tail;

} rtos_sem_t;

uint32_t *rtos_stack_init(
    uint32_t *stack_top,
    void (*entry)(void *),
    void *arg);

int rtos_task_create(
    rtos_tcb_t *tcb,
    uint32_t *stack,
    uint32_t stack_size,
    void (*entry)(void *),
    void *arg,
    uint8_t priority
);

void rtos_delay(uint32_t ticks);

void rtos_start(rtos_tcb_t *tcb);

void rtos_init(void);

void rtos_schedule(void);

void rtos_yield(void);

void rtos_tick_handler(void);

uint32_t rtos_get_tick(void);

int rtos_sem_take(rtos_sem_t *sem);

int rtos_sem_give(rtos_sem_t *sem);

#endif