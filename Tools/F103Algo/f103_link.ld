/* F103 Flash 算法 blob 链接脚本：把算法代码链接到目标 SRAM 基址 */
ENTRY(algo_init)
MEMORY
{
    RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 4K
}
SECTIONS
{
    . = ORIGIN(RAM);
    .text : ALIGN(4)
    {
        /* 第一条指令必须是 BKPT：drv_flash_run 把 LR 设为 ram_base，
         * 算法返回时执行此处 BKPT 使内核 halt，主机才能读回状态字 */
        LONG(0xBE00BE00)
        KEEP(*(.text*))
        KEEP(*(.rodata*))
    } > RAM
    /DISCARD/ : { *(.ARM.exidx*) *(.comment*) }
}
