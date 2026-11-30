$ErrorActionPreference = "Stop"
$bin = "C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin"
$cc = "$bin\arm-none-eabi-gcc.exe"
$objcopy = "$bin\arm-none-eabi-objcopy.exe"

$root = "c:\Users\Admin\Desktop\smart\os"
$out = "$root\build"
New-Item -ItemType Directory -Force -Path $out | Out-Null

$cflags = @("-Os", "-Wall", "-Wextra", "-Werror", "-ffreestanding", "-march=armv5te", "-mthumb", "-mthumb-interwork", "-I$root")

& $cc -march=armv5te -mthumb-interwork -c "$root\start_flash.S" -o "$out\start_flash.o"
& $cc @cflags -c "$root\hal\lcd_gc9305.c" -o "$out\lcd_gc9305_f.o"
& $cc @cflags -c "$root\hal\touch_cst.c" -o "$out\touch_cst_f.o"
& $cc @cflags -c "$root\hal\pmu_key.c" -o "$out\pmu_key_f.o"
& $cc @cflags -c "$root\ui\gfx.c" -o "$out\gfx.o"
& $cc @cflags -c "$root\ui\watchos.c" -o "$out\watchos.o"
& $cc @cflags -c "$root\main_flash.c" -o "$out\main_flash.o"

& $cc -nostartfiles -nodefaultlibs -nostdlib "-Wl,-T,$root\link_flash.ld" `
    "$out\start_flash.o" "$out\lcd_gc9305_f.o" "$out\touch_cst_f.o" "$out\pmu_key_f.o" `
    "$out\gfx.o" "$out\watchos.o" "$out\main_flash.o" -lgcc -o "$out\watchos_flash.elf"

& $objcopy -O binary "$out\watchos_flash.elf" "$out\watchos_raw.bin"
python "c:\Users\Admin\Desktop\smart\scripts\gfh_pack.py" "$out\watchos_raw.bin" "$out\watchos_gfh.bin"
Get-Item "$out\watchos_gfh.bin" | Select-Object FullName, Length
