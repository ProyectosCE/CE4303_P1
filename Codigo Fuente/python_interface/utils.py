from typing import Optional
import serial.tools.list_ports as list_ports

def autodetect_port() -> Optional[str]:
    ports = list(list_ports.comports())
    if not ports:
        return None

    preferred_prefixes = ("/dev/ttyACM", "/dev/ttyUSB", "/dev/ttyACM0")
    for p in ports:
        if p.device.startswith(preferred_prefixes):
            return p.device

    return ports[0].device

def priority_color(priority: int) -> str:
    if priority <= 0:
        return "#2b2b2b"  # off
    if priority == 1:
        return "#198754"  # green (ttkbootstrap success)
    if priority == 2:
        return "#ffc107"  # amber (ttkbootstrap warning)
    if priority == 3:
        return "#dc3545"  # red (ttkbootstrap danger)
    return "#6f42c1"  # purple (ttkbootstrap primary)