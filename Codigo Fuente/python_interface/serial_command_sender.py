import random
import json


class SerialCommandSender:
    def __init__(self, serial_handler):
        self.serial_handler = serial_handler

    def _send_command(
        self,
        command: dict,
    ) -> str:

        line = f"@CMD {json.dumps(command, separators=(',', ':'))}"

        ok = self.serial_handler.send(line)

        if not ok:
            print(f"[TX ERROR] No se pudo enviar: {line}")

        return line

    def send_new_barco(
        self,
        direction: str,
        priority: int,
        period_ticks: int,
    ) -> str:

        command = {
            "command": "newBarco",
            "direction": direction,
            "priority": priority,
            "period_ticks": period_ticks,
        }

        return self._send_command(command)

    def generate_random_command(self) -> str:
        direction = random.choice(["LTR", "RTL"])
        priority = random.randint(1, 3)
        period_ticks = random.randint(50, 100)

        return self.send_new_barco(
            direction,
            priority,
            period_ticks,
        )

    def send_shutdown(self) -> str:
        """
        Requiere que el ESP32 implemente:
          @CMD {"command":"shutdown"}

        Si aún no existe en firmware, recibirá unknown_command.
        """
        command = {
            "command": "shutdown"
        }

        return self._send_command(command)

    def stop(self) -> None:
        pass