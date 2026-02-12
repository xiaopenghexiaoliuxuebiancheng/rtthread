/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2018/12/23     Bernard      The first version
 * 2018/12/27     Jesven       Add secondary cpu boot
 */

#include <rthw.h>
#include <rtthread.h>
#include <stdint.h>

#include "board.h"
#include <encoding.h>
#include <io.h>

#ifdef RISCV_S_MODE
#include "sbi.h"
#endif

// #include <clint.h>
// #include <atomic.h>
/* QEMU virt64-riscv M-mode CLINT 地址 */
#define CLINT_BASE        0x2000000
#define CLINT_MSIP(hartid) (CLINT_BASE + 4 * (hartid))
/* 定义 S-Mode 下的寄存器读取宏 */
#define read_csr(reg) ({ unsigned long __tmp; \
  asm volatile ("csrr %0, " #reg : "=r"(__tmp)); \
  __tmp; })
#ifdef RT_USING_SMP

int rt_hw_cpu_id(void)
{
#ifdef RISCV_S_MODE
    // long hartid;    
    // __asm__ volatile ("mv %0, tp" : "=r" (hartid));
    // return (int)hartid;
    /* S-Mode: 从 sscratch 中读取启动时保存的 Hart ID */
    return (int)read_csr(sscratch);
#endif
    return read_csr(mhartid);
}
void rt_hw_spin_lock_init(rt_hw_spinlock_t *lock)
{
    lock->slock = 0;
}

void rt_hw_spin_lock(rt_hw_spinlock_t *lock)
{
    unsigned short my_ticket = __atomic_fetch_add(&lock->tickets.next, 1, __ATOMIC_RELAXED);
    while (__atomic_load_n(&lock->tickets.owner, __ATOMIC_ACQUIRE) != my_ticket)
    {
        // 可选：添加 RISC-V 的 WFI 指令帮助低功耗
        // __asm__ volatile("wfi");
    }
}

void rt_hw_spin_unlock(rt_hw_spinlock_t *lock)
{
    __atomic_add_fetch(&lock->tickets.owner, 1, __ATOMIC_RELEASE);
}
void clint_ipi_clear(int hartid)
{
#ifdef RISCV_S_MODE
    clear_csr(sip, SIP_SSIP);
#else
    if(hartid < 0||hartid >= RT_CPUS_NR){
        return;
    }
    volatile uint32_t *msip = (volatile uint32_t *)(uintptr_t)CLINT_MSIP(hartid);
    *msip = 0;
#endif
}
/**
 * 向指定的 hart 发送 IPI（通过设置 MSIP）
 *
 * @param hartid 目标 hart 的编号
 */
void clint_ipi_send(int hartid)
{
    if (hartid < 0 || hartid >= RT_CPUS_NR)
    {
        return;
    }

    volatile uint32_t *msip = (volatile uint32_t *)(uintptr_t)CLINT_MSIP(hartid);
    *msip = 1;  // 写入任意非零值即可触发 IPI（软件中断）
}
void rt_hw_ipi_send(int ipi_vector, unsigned int cpu_mask)
{
#ifdef RISCV_S_MODE
    unsigned long mask = cpu_mask;
    sbi_send_ipi(&mask);
#else
    int idx;

    for (idx = 0; idx < RT_CPUS_NR; idx ++)
    {
        if (cpu_mask & (1 << idx))
        {
            clint_ipi_send(idx);
        }
    }
#endif
}

volatile rt_base_t secondary_boot_flag;
void rt_hw_secondary_cpu_up(void)
{
    mb();
    secondary_boot_flag = 0xa55a;
#ifdef RISCV_S_MODE
    int i;
    int ret;
    extern void _start(void); // 汇编入口地址
    extern int boot_hartid;
    for (i = 0; i < RT_CPUS_NR; i++)
    {
        /* 跳过当前正在运行的主核 */
        if (i == boot_hartid)
        {
            continue;
        }

        /* * 使用 HSM 扩展唤醒目标核
         * 参数 1 (hart): 目标核心 ID (i)
         * 参数 2 (start_addr): 目标核醒来后跳转的物理地址 (_start)
         * 参数 3 (priv): 传递给目标核 a1 寄存器的参数 (这里传 0 即可)
         */
        ret = sbi_hsm_hart_start(i, (unsigned long)_start, 0);

        if (ret != 0)
        {
            rt_kprintf("[SMP] Error: Failed to start Hart %d, SBI error code: %d\n", i, ret);
        }
        else
        {
            rt_kprintf("[SMP] Hart %d started successfully via SBI.\n", i);
        }

    }
#endif

}

extern void rt_hw_scondary_interrupt_init(void);
extern int rt_hw_tick_init(void);
extern int rt_hw_clint_ipi_enable(void);
void secondary_cpu_c_start(void)
{
    // rt_kprintf("smp:rt_hw_spin_lock\n");
    rt_hw_spin_lock(&_cpus_lock);

    /* initialize interrupt controller */
    // rt_kprintf("smp:rt_hw_scondary_interrupt_init\n");
    rt_hw_scondary_interrupt_init();
    // rt_kprintf("smp:rt_hw_tick_init\n");
    rt_hw_tick_init();
    // rt_kprintf("smp:rt_hw_clint_ipi_enable\n");
    rt_hw_clint_ipi_enable();
    // rt_hw_ipi_enable();
    // rt_kprintf("smp:rt_system_scheduler_start\n");
    rt_system_scheduler_start();
}

void rt_hw_secondary_cpu_idle_exec(void)
{
    asm volatile ("wfi");
    // rt_kprintf("L1\n");
}
#endif /*RT_USING_SMP*/
