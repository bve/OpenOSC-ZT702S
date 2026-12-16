/* OpenOSC on the XE-702S (AT32F403AVGT7), an image in three parts.
   Part 1: 0x08001000, at most 512 KiB: what the factory bootloader installs from a .ZTK file. It holds the
   start-up code, the loader and every driver the loader uses, so it runs alone.
   Part 2: 0x08081000 up to the bootloader's own code at 0x080C0000 (252 KiB): written by the loader in part 1
   from the tail of the update file (src/loader.c).
   Part 3: 0x080D2000 up to the calibration at 0x080FF000 (180 KiB), behind the bootloader: empty in the stock
   device, written by the loader from the same file.
   Nothing the loader or the start-up code calls may be listed in .part2 or .part3.
   RAM: the 224 KiB this device is set to (EOPB0 = 0x00), less the top 256 bytes with the bootloader's
   hand-over words (0x20037FD0). */
MEMORY
{
  FLASH1 (rx)  : ORIGIN = 0x08001000, LENGTH = 512K
  FLASH2 (rx)  : ORIGIN = 0x08081000, LENGTH = 0x3F000
  FLASH3 (rx)  : ORIGIN = 0x080D2000, LENGTH = 0x2D000
  RAM    (rwx) : ORIGIN = 0x20000000, LENGTH = 0x37F00
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_stack_size = 0x2E00;
ENTRY(Reset_Handler)

SECTIONS
{
  /* Reset_Handler directly after the 0x130-byte vector table: its address is 0x080011xx, which the
     ZTK checksum needs (table index = second byte of the reset vector, 0x11 as in the stock image). */
  .isr_vector : { KEEP(*(.isr_vector)) KEEP(*(.text.reset)) . = ALIGN(4); KEEP(*(.part2_info)) } > FLASH1

  /* The first 128 KiB of the flash run without wait states (224 KiB of RAM set): hot.ld (build.py makes it) has what runs most. */
  .hot : {
    /* First, whatever the profile's list takes: the interrupt handlers and the trigger's path. The comparator's
       event reads the capture's DMA cursor; from the flash past the 128 KiB that read came 22 us after the edge
       (measured), further than Auto looks for the edge around the cursor at the fast rates. */
    *(.text.DMA* .text.EXINT* .text.TMR*)
    *(.text._ZN7openosc5scope11TriggerGate* .text._ZNK7openosc5scope11TriggerGate*)
    *(.text._ZN7openosc5scope10CaptureDma12triggerEventEb* .text._ZN7openosc5scope10CaptureDma12triggerArmedEv*)
    *(.text._ZNK7openosc5scope10CaptureDma7writtenEv* .text._ZN7openosc5scope10CaptureDma12freezeRecordEv*)
    *(.text._ZN7openosc5scope10CaptureDma6launch* .text._ZN7openosc5scope10CaptureDma10startLanes*)
    *(.text._ZN7openosc5scope10CaptureDma5refer* .text._ZNK7openosc5scope10CaptureDma7writtenEmm*)
    *(.text._ZN7openosc5scope10CaptureDma9interruptEv* .text._ZN7openosc5scope3Ets*)
    _trigger_end = .;
    /* The wireless module's UART: its interrupt decodes the reply's samples as they come. */
    *(.text._ZN7openosc9companion4Uart* .text._ZNK7openosc9companion4Uart*)
    *(.text._ZN7openosc9companion11UartSamples* .text._ZZN7openosc9companion11UartSamples*)
    INCLUDE hot.ld
    *libgcc.a:*(.text*) *(.text.arm_*)
    *(.rodata.lv_* .rodata._ZN7openosc4plot* .rodata._ZN7openosc5scope*)
    *(.text.DMA* .text.EXINT* .text.TMR*)
    *(.text.lv_draw* .text.*blend* .text.lv_area* .text.lv_color* .text.lv_font* .text.draw_* .text.execute* .text.lv_text*)
    *(.text._ZN7openosc4plot* .text._ZNK7openosc4plot* .text._ZN7openosc5scope* .text._ZNK7openosc5scope* .text._ZN7openosc14WaveformWidget*)
    *libm_nano.a:*(.text*)
    . = ALIGN(4);
    _hot_end = .;
  } > FLASH1

  /* In part 1, ahead of the patterns of .part3 and .part2, which the decoders of OpenOSC 0.23.22 filled: the DCF77
     decoder and the setting paths (none runs in the loader or start-up; SDI-12 went back to .part2 when the fonts shrank). */
  .text1 : {
    *(.text._ZN7openosc8decoding9protocols12Dcf77Decoder* .text._ZNK7openosc8decoding9protocols12Dcf77Decoder*)
    *(.text._ZN7openosc8decoding14EnvelopeStream* .text._ZN7openosc8decoding9DecodeJob16publishRollDcf77*)
    *(.text._ZN7openosc12SettingPaths*)
    /* Out of .part3, which the RS-485 history of OpenOSC 0.23.23 filled: the settings files' JSON and the factory backup. */
    *(.text._ZN7openosc9JsonFiles* .text._ZNK7openosc9JsonFiles* .text._ZN7openosc6zt702s17backupFactoryData*)
    /* The three parts' free room evened out: settings and instrument JSON and the generator editor out of .part3. */
    *(.text._ZN7openosc15PreferencesJson* .text._ZN7openosc14InstrumentJson*)
    *(.text._ZN7openosc2ui15GeneratorEditor* .text._ZNK7openosc2ui15GeneratorEditor*)
  } > FLASH1

  .part3 : {
    _part3_start = .;
    *(.text._ZN7openosc21ApplicationController* .text._ZNK7openosc21ApplicationController*)
    *(.text._ZN7openosc4scpi* .text._ZNK7openosc4scpi* .text._ZN7openosc17InstrumentBackend* .text._ZNK7openosc17InstrumentBackend*)
    *(.text._ZN7openosc8MenuRows*)
    *(.text._ZN7openosc11calibration* .text._ZNK7openosc11calibration*)
    *(.text._ZN7openosc10ThemeStore*)
    /* The link's wire polling, inlined into the controller in most builds: ahead of .part2's companion pattern. */
    *(.text._ZN7openosc9companion4Link8pollWire*)
    /* The Wireless Module menu, its drawing with the keyboard inlined: out of .part1, which GitHub's toolchain fills
       (GCC 12 names the drawing _GLOBAL__N_14show, GCC 15 _GLOBAL__N_1L4show). */
    *(.text._ZN7openosc12_GLOBAL__N_1*showERNS_15ApplicationViewERNS0_13CompanionRows*)
    /* Settings and logging files: run on a save, a load or a logged reading, never in the loader or start-up. */
    *(.text._ZN7openosc15PreferencesFile* .text._ZNK7openosc15PreferencesFile* .text._ZN7openosc11Preferences* .text._ZNK7openosc11Preferences*)
    . = ALIGN(4);
    _part3_end = .;
  } > FLASH3
  .part2 : {
    _part2_start = .;
    /* A logged reading's recorder: out of .part3, which the controller fills. */
    *(.text._ZN7openosc18DmmSessionRecorder* .text._ZNK7openosc18DmmSessionRecorder*)
    /* The DMM logs and sessions of OpenOSC 0.23.31 (files, scan, list) and the 4-20 mA loop: out of part 1, which they filled. */
    *(.text._ZN7openosc3dmm13SessionParser* .text._ZNK7openosc3dmm13SessionParser* .text._ZN7openosc3dmm11SessionScan*)
    *(.text._ZNK7openosc3dmm11SessionScan* .text._ZN7openosc3dmm7Session* .text._ZNK7openosc3dmm7Session*)
    *(.text._ZN7openosc3dmm14SessionCatalog* .text._ZNK7openosc3dmm14SessionCatalog* .text._ZN7openosc3dmm10SessionLog*)
    *(.text._ZNK7openosc3dmm10SessionLog* .text._ZN7openosc3dmm11CurrentLoop* .text._ZNK7openosc3dmm19CurrentLoopSettings*)
    /* Screenshots, CSV and the file list: out of .part3 too. */
    *(.text._ZN7openosc16ScreenshotWriter* .text._ZNK7openosc16ScreenshotWriter* .text._ZN7openosc3Csv* .text._ZNK7openosc3Csv*)
    *(.text._ZN7openosc11FileCatalog* .text._ZNK7openosc11FileCatalog*)
    */fonts/*.o(.text* .rodata*)
    *(.text._ZN7openosc2ui* .text._ZNK7openosc2ui* .text._ZN7openosc8decoding* .text._ZNK7openosc8decoding*)
    *(.text._ZN7openosc9companion* .text._ZNK7openosc9companion*)
    /* The Wireless Module menu's rows (its drawing is in .part3). */
    *(.text._ZN7openosc12_GLOBAL__N_113CompanionRows* .text._ZNK7openosc12_GLOBAL__N_113CompanionRows*)
    /* Writes part 1 (src/self_install.cpp): runs while bank 1 is erased. */
    *(.selfinstall)
    . = ALIGN(4);
    _part2_end = .;
  } > FLASH2

  .text : {
    *(.text*) *(.rodata*)
    . = ALIGN(4);
    KEEP(*(.init)) KEEP(*(.fini))
    __preinit_array_start = .; KEEP(*(.preinit_array*)) __preinit_array_end = .;
    __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) __init_array_end = .;
    __fini_array_start = .; KEEP(*(.fini_array*)) __fini_array_end = .;
    . = ALIGN(4);
  } > FLASH1
  .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH1
  _sidata = LOADADDR(.data);
  .data : { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH1
  .bss (NOLOAD) : { _sbss = .; *(.bss*) *(COMMON) *(.scope_plot .decode_workspace .settings_workspace .scpi_measure .dmm_log) . = ALIGN(8); _ebss = .; } > RAM
  /* What is left is newlib's heap (small: LVGL has its own) below the stack. */
  . = ALIGN(8); end = .; PROVIDE(_end = .);
  _heap_limit = _estack - _stack_size;
  _part1_end = LOADADDR(.data) + SIZEOF(.data); /* Settings > Device > Memory */
  ASSERT(end + 0x100 <= _heap_limit, "RAM is full") /* Nothing calls malloc (sprintf reallocs only for asprintf); _sbrk refuses past the limit. */
  /DISCARD/ : { *(.eh_frame*) }
}
