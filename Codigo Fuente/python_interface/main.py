import argparse
from serial_handler import SerialReceiver
from state import UiState
from ui_components import QueueView, CanalView
from utils import autodetect_port, priority_color
from app import App

def main() -> int:
    parser = argparse.ArgumentParser(description="GUI para Scheduling Ships (ESP32 → Serial → Tkinter)")
    parser.add_argument("--port", default=None, help="Puerto serial (ej: /dev/ttyACM0). Si se omite, autodetecta")
    parser.add_argument("--baud", type=int, default=115200, help="Baudrate (default: 115200)")
    args = parser.parse_args()

    app = App(port=args.port, baud=args.baud)
    app.run()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())

