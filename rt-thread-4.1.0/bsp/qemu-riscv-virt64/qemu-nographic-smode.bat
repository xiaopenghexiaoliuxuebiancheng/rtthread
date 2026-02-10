@echo off
if exist sd.bin goto run
qemu-img create -f raw sd.bin 64M

:run
qemu-system-riscv64 -nographic -machine virt -m 256M -smp 2 -kernel rtthread.bin 