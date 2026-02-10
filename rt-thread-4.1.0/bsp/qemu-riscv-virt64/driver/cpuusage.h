#ifndef __CPUUSAGE_H__
#define __CPUUSAGE_H__


#include <rtthread.h>
#include <rthw.h>
#include <string.h>
// 在适当的头文件或源文件中添加
typedef struct {
    char *name;
    rt_uint32_t time;
    rt_uint8_t usage;  // CPU 使用率 (0-100)
} thread_run_info_def;

#define THREAD_NBR_MAX 32  // 根据实际需求调整
static thread_run_info_def thread_usage_info[THREAD_NBR_MAX];
static rt_uint32_t thread_usage_count = 0;
static rt_bool_t thread_usage_ready = RT_FALSE;
rt_uint8_t get_thread_cpu_usage_by_name(const char *name);
void thread_cal_usage(void);
/* 获取cpu利用率 */
int cpu_usage_init(void);
void cpu_usage_get(rt_uint8_t *major, rt_uint8_t *minor);

#endif