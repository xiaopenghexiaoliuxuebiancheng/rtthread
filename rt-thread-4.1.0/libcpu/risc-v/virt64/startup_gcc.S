/*
 * Copyright (c) 2006-2022, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2018/10/01     Bernard      The first version
 * 2018/12/27     Jesven       Add SMP support
 * 2020/6/12      Xim          Port to QEMU and remove SMP support
 */

#define XSTATUS_FS         (3 << 13) /* initial state of FPU, clear to disable */
#define XSTATUS_PUM        (1 << 18)
#include <cpuport.h>

  /* [修改点 A] 将变量移动到 .data 段，确保可读写，且初始化为 0 */
  .section ".data"
  .align 2
  
  .global boot_lottery
boot_lottery:
  .word 0            /* 彩票箱：0=未被抢占，1=已被抢占 */

  .global boot_hartid
boot_hartid:
  .word 0            /* 存放赢家（主核）的 ID */


  .global   _start
  .section ".start", "ax"
_start:
#ifndef RISCV_S_MODE
  csrr a0, mhartid  /* m模式下读取hartid*/
#endif
  mv tp, a0

  /* 1. 关中断 (所有核都需要) */
  csrw SRC_XIE, 0
  csrw SRC_XIP, 0

  /* 2. 设置 GP (Global Pointer) - 所有核共享 */
.option push
.option norelax
  la gp, __global_pointer$
.option pop

  /* 3. 关键：为每个核计算独立的栈指针 (SP) */
  /* 算法: sp = __stack_start__ + (__STACKSIZE__ * (hartid + 1)) */
  
  la   t0, __stack_start__   /* 加载栈底地址 */
  li   t1, __STACKSIZE__     /* 加载每个栈的大小 */
  
  /* 计算当前核的栈顶: offset = size * (hartid + 1) */
  addi t2, tp, 1             /* t2 = hartid + 1 */
  mul  t1, t1, t2            /* t1 = size * (hartid + 1) (假设支持 MUL 指令) */
  
  add  sp, t0, t1            /* sp = stack_start + offset */
  
#ifdef RISCV_S_MODE
  /* S-Mode: 将 Hart ID (存在 tp 中) 备份到 sscratch */
  csrw sscratch, tp
#else
  /* M-Mode: 保持原样，或根据需要修改 */
  csrw mscratch, sp
#endif

  /* 4. 设置异常入口地址 (Trap Vector) */
  la t0, trap_entry
  csrw SRC_XTVEC, t0

  /* 5. 禁用 FPU (如果存在) */
  li t0, XSTATUS_FS
  csrc SRC_XSTATUS, t0
  /* ================================================= */
  /* [修改点 C] 启动优化：彩票机制 (Lottery)           */
  /* ================================================= */
  
  /* 加载彩票箱地址 */
  la   t0, boot_lottery
  li   t1, 1
  
  /* * 原子交换 (Atomic Swap):
   * 尝试将 t1(1) 写入 *t0，并将旧值读回 t2。
   * aq (acquire) 保证顺序。
   * 这一步是互斥的，多核同时执行也没问题。
   */
  amoswap.w.aq t2, t1, (t0)
  
  /* * 判决时刻：
   * 如果 t2 == 0，说明我是第一个来的 -> 我是主核 (Winner)
   * 如果 t2 != 0，说明旧值已经是 1 了 -> 我是从核 (Loser)
   */
  bnez t2, secondary_cpu_entry

  /* === 主核逻辑 (Winner) === */
  
  /* 1. 既然赢了，就要把自己的 ID 登记到 boot_hartid */
  la   t0, boot_hartid
  sw   tp, 0(t0)


  /* === 主核逻辑 (Hart 0) === */
  j primary_cpu_entry

/* === 从核逻辑 (Hart N) === */
secondary_cpu_entry:
#ifdef RT_USING_SMP
    /* 声明在 C 文件中定义的变量 */
    .extern secondary_boot_flag

    /* 加载 flag 地址 */
    la t0, secondary_boot_flag
    li t1, 0xa55a

wait_for_flag:
    /* 循环检查 secondary_boot_flag 是否变为 0xa55a */
    ld t2, 0(t0)
    bne t2, t1, wait_for_flag

    /* 收到信号！加屏障确保内存同步 */
    fence

    /* 跳转到 C 语言的从核初始化函数 */
    tail secondary_cpu_c_start
#else
    /* 非 SMP 模式下，从核只能休眠 */
    wfi
    j secondary_cpu_entry
#endif

/* 原来的 park 标签可以保留作为兜底，或者删掉 */
park:
    wfi
    j park
