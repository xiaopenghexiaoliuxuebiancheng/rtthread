#include <rtthread.h>
#include <rthw.h>
// #include "cpuusage.h"

#define CPU_USAGE_CALC_PERIOD  1000 // 计算周期 1000ms (1秒)

// 全局定时器句柄
static rt_timer_t cpu_usage_timer = RT_NULL;

// 采样钩子：在时钟中断中调用
void cpu_usage_tick_hook(void)
{
    rt_thread_t tid = rt_thread_self();
    
    // 排除空闲线程，如果你想看空闲率也可以不排除，
    // 但通常应用层不关心 idle 线程的 "负载"
    // if (tid->priority != RT_THREAD_PRIORITY_MAX - 1) 
    {
        tid->user_tick_count++;
    }
}
// 2. 定时器超时回调：替代了之前的线程入口函数
void cpu_usage_calc_callback(void *parameter)
{
    rt_uint32_t total_tick_count;
    rt_thread_t thread;
    rt_list_t *node;
    struct rt_object_information *information;

    // 获取总 Tick 数 (即定时器周期)
    total_tick_count = rt_tick_from_millisecond(CPU_USAGE_CALC_PERIOD);
    if (total_tick_count == 0) total_tick_count = 1;

    information = rt_object_get_information(RT_Object_Class_Thread);

    // 关中断保护，防止遍历过程中链表变动
    rt_enter_critical(); 

    node = information->object_list.next;
    while (node != &information->object_list)
    {
        thread = (rt_thread_t)rt_list_entry(node, struct rt_object, list);
        
        // 计算利用率
        thread->user_cpu_usage = (thread->user_tick_count * 100 + total_tick_count / 2) / total_tick_count;
        if (thread->user_cpu_usage > 100) thread->user_cpu_usage = 100;

        // 清零计数器
        thread->user_tick_count = 0;

        node = node->next;
    }
    rt_kprintf("rt_cpu_index(0)->tick:%d\n",rt_cpu_index(0)->tick);
    rt_kprintf("rt_cpu_index(1)->tick:%d\n",rt_cpu_index(1)->tick);

    rt_exit_critical();
}
// 3. 初始化：创建定时器而不是线程
int cpu_usage_init(void)
{
    // 设置采样钩子
    rt_tick_sethook(cpu_usage_tick_hook);
    
    // 创建周期性定时器
    // RT_TIMER_FLAG_PERIODIC: 周期执行
    // RT_TIMER_FLAG_SOFT_TIMER: (可选) 建议加上这个标志。
    // 如果不加，回调会在中断里跑；加了会在 timer 线程跑。
    // 为了安全起见，我们优先使用 SOFT_TIMER，前提是你 rtconfig.h 开启了 RT_USING_TIMER_SOFT
    rt_uint8_t timer_flags = RT_TIMER_FLAG_PERIODIC;
    
#ifdef RT_USING_TIMER_SOFT
    timer_flags |= RT_TIMER_FLAG_SOFT_TIMER;
#endif

    cpu_usage_timer = rt_timer_create("cpu_stat",
                                      cpu_usage_calc_callback,
                                      RT_NULL,
                                      rt_tick_from_millisecond(CPU_USAGE_CALC_PERIOD),
                                      timer_flags);

    if (cpu_usage_timer != RT_NULL)
    {
        rt_timer_start(cpu_usage_timer);
    }
    
    return 0;
}
// INIT_APP_EXPORT(cpu_usage_init);
