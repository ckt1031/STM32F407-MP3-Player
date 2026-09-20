# ELEC3300 Project (Group 32)

## Basic Commands

UART Communication:

```bash
# MacOS/Linux
picocom -b 115200 /dev/cu.usbserial-1130
```

Flashing the firmware:

```bash
# MacOS/Linux
# -v = verbose, -rst = reset after flashing
STM32_Programmer_CLI -c port=SWD -w build/Debug/ELEC3300-Project.elf -v -rst
```
