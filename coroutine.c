#include "coroutine.h"
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

enum {
    CO_R15 = 0,
    CO_R14,
    CO_R13,
    CO_R12,
    CO_R9,
    CO_R8,
    CO_RBP,
    CO_RDI, //第一参数寄存器
    CO_RSI, //第二参数寄存器
    CO_RDX,
    CO_RCX,
    CO_RBX,
    CO_RSP,
};

struct co_context {
    void *regs[13]; //记录13个寄存器的内容
};

//一个协程的结构体
struct coroutine { 
    struct co_context ctx; //13元素数组
    char *stack; //指向栈的指针
    size_t stack_size;
    int status; //当前协程状态指示，一共5种
    struct coroutine *prev; //记录唤醒当前协程的协程，在yield的时候用
    start_coroutine start; //入口函数
    void *data; //需要传参的时候使用
};


//这是该线程中指向当前运行协程的静态指针
static __thread struct coroutine *g_curr_co = NULL;
extern void co_ctx_swap(struct co_context *curr, struct co_context *next); 
//co_swap.S中的汇编代码，用来交换通用寄存器和栈中的内容，实现上下文切换


//协程初始化，形参：入口函数，栈大小
struct coroutine *co_new(start_coroutine start, size_t stack_size) {
    struct coroutine *co = malloc(sizeof(struct coroutine));
    memset(&co->ctx, 0, sizeof(co->ctx));
    if (stack_size) {
        co->stack = malloc(stack_size);
    } else {
        co->stack = NULL;
    }
    co->stack_size = stack_size;
    co->status = CO_STATUS_INIT; //刚出生的协程状态置为init
    co->prev = NULL;
    co->start = start;
    co->data = NULL;

    return co; //返回一个指向该协程的指针
}

void co_free(struct coroutine *co) {
    free(co->stack);
    free(co);
}

int co_status(struct coroutine *co) {
    return co->status;
}



//主要用于yield中，若用户函数执行完了，需要将状态改为dead，
//yield中不再修改切前协程状态为pending，在resume中也就不会再唤醒该协程
static void co_entrance(struct coroutine *co) {
    void *result = co->start(co->data); //得用户函数执行完之后才进行下一句
    co->status = CO_STATUS_DEAD; //用户函数返回后，通过co_yield返回dead并挂起
    co_yield(result, NULL);
    // never run here
}


//初始化新协程，将栈顶置为协程入口函数的地址
static void co_ctx_make(struct coroutine *co) {
    char *sp = co->stack + co->stack_size - sizeof(void*); 
    sp = (char*)((intptr_t)sp & -16LL); //本句和上一句都在找栈顶位置
    *(void**)sp = (void*)co_entrance; //在栈顶写入协程入口函数co_entrance地址
    co->ctx.regs[CO_RSP] = sp;
    co->ctx.regs[CO_RDI] = co;
}
 

//检查当前执行协程是否存在,若不存在则创建一个并将状态改为running
//初始化主协程
static void check_init() {
    if (!g_curr_co) {
        g_curr_co = co_new(NULL, 0);
        g_curr_co->status = CO_STATUS_RUNNING;
    }
}

struct coroutine *co_curr() {
    check_init();
    return g_curr_co;
}


//协程切换-唤醒新协程，挂起当前协程
//形参：新启动谁，带什么参数，返回被挂起协程的参数
int co_resume(struct coroutine *next, void *param, void **result) {
    check_init(); //初始化主协程

    switch (next->status) {
        case CO_STATUS_INIT: //若为初始状态，需要执行co_进行上下文初始化
            co_ctx_make(next);
        case CO_STATUS_PENDING: //只有处于init和pending时才可被resume唤醒
            break;
        default:
            return -1;
    }

    struct coroutine *curr = g_curr_co; //获得切换前的协程
    g_curr_co = next; //指向新协程
    next->prev = curr; //记录是谁resume的新协程，yield时用
    next->data = param; //给新协程传数据参数
    curr->status = CO_STATUS_NORMAL;
    next->status = CO_STATUS_RUNNING; //修改两个协程状态
    co_ctx_swap(&curr->ctx, &next->ctx); //用汇编交换上下文内容
    if (result) {
        *result = curr->data; //用第三个形参记录被挂起协程的数据参数
    }

    return 0;
}


//协程切换-挂起当前协程，换成上次resume它的协程
//形参：切回上次协程时给它的数据参数，其他协程唤醒它时给它的参数
int co_yield(void *result, void **param) {
    check_init();

    struct coroutine *curr = g_curr_co; //找到当前协程，记录的是切换前协程
    struct coroutine *prev = curr->prev; //在当前协程结构体中找到上次resume它的协程

    if (!prev) {
        return -1;
    }

    g_curr_co = prev; //将当前协程设置为上次resume它的协程，只是维护指针，还未切换
    prev->data = result; //给上次resume它的协程传参
    if (curr->status != CO_STATUS_DEAD) {
        curr->status = CO_STATUS_PENDING; //若用户函数没执行完，则当前协程修改状态
    }
    prev->status = CO_STATUS_RUNNING; //修改上次resume它协程的状态
    co_ctx_swap(&curr->ctx, &prev->ctx); //交换栈和寄存器内容，切换上下文
    if (param) {
        *param = curr->data; //用第二个形参记录被挂起协程的数据参数
    }

    return 0;
}
