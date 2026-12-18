#!/usr/bin/env python3
"""Writes the sdkconfig of one probe variant from a copy of the project's. SPDX-License-Identifier: GPL-3.0-or-later

    variant_sdkconfig.py SOURCE DEST VARIANT      SOURCE is only read
"""
import re
import sys

OVERRIDES = {
    "stub": {}, "platform": {}, "lvgl": {},
    "radio": {"CONFIG_BT_ENABLED": "y", "CONFIG_BT_NIMBLE_ENABLED": "y"},
    # QEMU: no octal PSRAM, console on UART0, no watchdogs
    "qemu": {"CONFIG_SPIRAM": "n", "CONFIG_ESP_CONSOLE_UART_DEFAULT": "y", "CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG": "n",
             "CONFIG_ESP_INT_WDT": "n", "CONFIG_ESP_TASK_WDT_EN": "n"},
}


def main(src, dst, variant):
    over = dict(OVERRIDES[variant])
    if variant != "stub":   # the probe is another project directory: same reference table, absolute path
        over["CONFIG_PARTITION_TABLE_CUSTOM_FILENAME"] = '"/work/firmware/partitions/cc700pro_reference.csv"'
    with open(src, encoding="utf-8") as f:
        lines = f.read().splitlines()
    pat = re.compile(r"^(?:# )?(CONFIG_\w+)(?:=| is not set)")
    kept = [line for line in lines if not ((m := pat.match(line)) and m.group(1) in over)]
    kept += ["# %s is not set" % k if v == "n" else "%s=%s" % (k, v) for k, v in over.items()]
    with open(dst, "w", encoding="utf-8") as f:
        f.write("\n".join(kept) + "\n")


if __name__ == "__main__":
    main(*sys.argv[1:4])
