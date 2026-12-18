"""Check the linked HDMI pin map against the adapter and YCS scan routing."""

import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "build" / "tools"))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB  # noqa: E402
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP  # noqa: E402

if os.name == "nt":
    NM = Path(
        r"C:\Program Files (x86)\GNU Arm Embedded Toolchain\10 2021.10\bin"
        r"\arm-none-eabi-nm.exe"
    )
else:
    NM = os.environ.get("ARM_NONE_EABI_NM", "arm-none-eabi-nm")
ELF = ROOT / "build" / "firmware" / "prototype.elf"
BIN = ROOT / "build" / "firmware" / "prototype.bin"
names = subprocess.check_output([str(NM), str(ELF)], text=True)
symbols = {
    name: int(address, 16)
    for address, name in re.findall(r"^([0-9a-f]+) [Tt] (\w+)$", names, re.MULTILINE)
}
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
uc.mem_map(0, 0x80000)
uc.mem_write(0xE000, BIN.read_bytes())
uc.mem_map(0x1FFF8000, 0x10000)


def call(name: str, pin: int) -> int:
    uc.reg_write(UC_ARM_REG_SP, 0x1FFFE000)
    uc.reg_write(UC_ARM_REG_LR, 0x70001)
    uc.reg_write(UC_ARM_REG_R0, pin)
    uc.emu_start(symbols[name] | 1, 0x70000, count=1000)
    assert uc.reg_read(UC_ARM_REG_PC) == 0x70000
    return uc.reg_read(UC_ARM_REG_R0)


# Verified 2026-12-15 against the technician measurement table (live iBridge
# A3 + Mozzwald HDMI-T824-01). Every numbered row cross-checks against the
# Type-C page lane layout in ycs_connectors.c. The previous table had both
# screen column blocks mirrored and used slot 19, which is out of range.
# Pin 11 (RX2+) is measured on USB-C A11, scan slot 0.
# Four VBUS/GND contacts share slot 18.
slots = [5, 6, 18, 17, 12, 13, 14, 18, 11, 10,
         0, 1, 18, 2, 3, 4, 16, 18, 8]
for pin, slot in enumerate(slots, 1):
    assert call("ycs_hdmi_scan_slot", pin) == slot, pin
assert [pin for pin in range(1, 20)
        if call("ycs_hdmi_scan_slot", pin) == 18] == [3, 8, 13, 18]
assert call("ycs_hdmi_scan_slot", 11) == 0
for pin in (0, 20, 255):
    assert call("ycs_hdmi_scan_slot", pin) == 255, pin

print("Linked HDMI mapping passed for 19 pins")
