from typing import Optional
import serial.tools.list_ports as list_ports


def list_serial_ports() -> list[str]:
    ports = list(list_ports.comports())

    def score(device: str) -> int:
        if device.startswith("/dev/ttyACM"):
            return 0
        if device.startswith("/dev/ttyUSB"):
            return 1
        return 2

    devices = [p.device for p in ports]
    devices.sort(key=score)
    return devices


def autodetect_port() -> Optional[str]:
    ports = list_serial_ports()
    if not ports:
        return None

    return ports[0]


def priority_color(priority: int) -> str:
    if priority <= 0:
        return "#202020"

    if priority == 1:
        return "#00b050"      # verde

    if priority == 2:
        return "#ff8c00"      # naranja

    if priority == 3:
        return "#b000ff"      # morado

    return "#ffffff"


def priority_text(priority: int) -> str:
    if priority <= 0:
        return "—"

    return f"P{priority}"


def normalize_direction_text(value) -> str:
    if value is None:
        return "NONE"

    text = str(value).strip()

    if text in ("LtR", "LTR", "ltr", "0"):
        return "LtR"

    if text in ("RtL", "RTL", "rtl", "1"):
        return "RtL"

    return "NONE"


def direction_label(direction_text_value: str, active_count: int = 0) -> str:
    direction = normalize_direction_text(direction_text_value)

    if active_count <= 0 or direction == "NONE":
        return "NONE"

    if direction == "LtR":
        return "LtR →"

    if direction == "RtL":
        return "← RtL"

    return "NONE"


def direction_bootstyle(direction_text_value: str, active_count: int = 0) -> str:
    direction = normalize_direction_text(direction_text_value)

    if active_count <= 0 or direction == "NONE":
        return "secondary"

    if direction == "LtR":
        return "success"

    if direction == "RtL":
        return "danger"

    return "secondary"


def ship_direction_marker(direction_text_value: str) -> str:
    direction = normalize_direction_text(direction_text_value)

    if direction == "LtR":
        return ">"

    if direction == "RtL":
        return "<"

    return "•"