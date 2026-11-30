$ErrorActionPreference = "Stop"
$bin = "C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin"
$cc = "$bin\arm-none-eabi-gcc.exe"
$objcopy = "$bin\arm-none-eabi-objcopy.exe"

$root = "c:\Users\Admin\Desktop\smart\os"
$out = "$root\build"
New-Item -ItemType Directory -Force -Path $out | Out-Null

$cflags = @("-Os", "-Wall", "-Wextra", "-ffreestanding", "-march=armv5te", "-mthumb", "-mthumb-interwork", "-I$root")

& $cc -march=armv5te -mthumb-interwork -c "$root\start_ram.S" -o "$out\start_ram.o"
& $cc @cflags -c "$root\hal\lcd_gc9305.c" -o "$out\lcd_gc9305.o"
& $cc @cflags -c "$root\hal\touch_cst.c" -o "$out\touch_cst.o"
& $cc @cflags -c "$root\hal\pmu_key.c" -o "$out\pmu_key.o"
& $cc @cflags -c "$root\test_ram.c" -o "$out\test_ram.o"

& $cc -nostartfiles -nodefaultlibs -nostdlib "-Wl,-T,$root\link_ram.ld" `
    "$out\start_ram.o" "$out\lcd_gc9305.o" "$out\touch_cst.o" "$out\pmu_key.o" "$out\test_ram.o" -lgcc -o "$out\test_lcd_ram.elf"

& $objcopy -O binary "$out\test_lcd_ram.elf" "$out\test_lcd_ram.bin"
Get-Item "$out\test_lcd_ram.bin" | Select-Object FullName, Length
