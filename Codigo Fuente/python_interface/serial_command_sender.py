import random
import json

class SerialCommandSender:
    def __init__(self, serial_handler):
        self.serial_handler = serial_handler

    def generate_random_command(self):
        direction = random.choice(["LTR", "RTL"])
        priority = random.randint(1, 3)
        period_ticks = random.randint(50, 100)

        command = {
            "command": "newBarco",
            "direction": direction,
            "priority": priority,
            "period_ticks": period_ticks
        }

        # Serialize the command to JSON and send it
        json_command = f"@CMD {json.dumps(command)}"
        self.serial_handler.send(json_command)
        return json_command