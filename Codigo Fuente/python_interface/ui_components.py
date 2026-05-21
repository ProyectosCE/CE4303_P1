import tkinter as tk
import ttkbootstrap as tb

from utils import priority_color


class QueueView(tb.Frame):
    def __init__(self, parent, title: str) -> None:
        super().__init__(parent, padding=10, bootstyle="secondary")

        tb.Label(
            self,
            text=title,
            font=("TkDefaultFont", 11, "bold"),
            bootstyle="info",
        ).grid(row=0, column=0, sticky="w", pady=(0, 6))

        # Canvas NORMAL de tkinter
        self.canvas = tk.Canvas(
            self,
            width=140,
            height=220,
            bg="#1e1e1e",
            highlightthickness=0,
        )

        self.canvas.grid(row=1, column=0, sticky="nsew")

        self.grid_rowconfigure(1, weight=1)
        self.grid_columnconfigure(0, weight=1)

        self._slots: list[int] = []
        self._texts: list[int] = []

        self._draw_base()

    def _draw_base(self) -> None:
        self.canvas.delete("all")

        pad = 10
        w = int(self.canvas["width"])

        slot_h = 45
        gap = 8

        self._slots.clear()
        self._texts.clear()

        for i in range(4):
            y0 = pad + i * (slot_h + gap)
            y1 = y0 + slot_h

            rect = self.canvas.create_rectangle(
                pad,
                y0,
                w - pad,
                y1,
                fill=priority_color(0),
                outline="#444444",
                width=1,
            )

            txt = self.canvas.create_text(
                w // 2,
                (y0 + y1) // 2,
                text=f"Pos {i}: 0",
                fill="#e0e0e0",
                font=("TkDefaultFont", 10),
            )

            self._slots.append(rect)
            self._texts.append(txt)

        tb.Label(
            self,
            text="(Valores = prioridad enviada al LED)",
            bootstyle="secondary",
        ).grid(
            row=2,
            column=0,
            sticky="w",
            pady=(6, 0),
        )

    def update_slots(self, values: list[int]) -> None:
        if not values or len(values) < 4:
            return

        for i in range(4):
            pr = int(values[i])

            self.canvas.itemconfigure(
                self._slots[i],
                fill=priority_color(pr),
            )

            self.canvas.itemconfigure(
                self._texts[i],
                text=f"Pos {i}: {pr}",
            )


class CanalView(tb.Frame):
    def __init__(self, parent) -> None:
        super().__init__(parent, padding=10, bootstyle="secondary")

        tb.Label(
            self,
            text="Canal",
            font=("TkDefaultFont", 11, "bold"),
            bootstyle="info",
        ).grid(
            row=0,
            column=0,
            sticky="w",
            pady=(0, 6),
        )

        self.dir_label = tb.Label(
            self,
            text="Dirección: NONE",
            bootstyle="secondary",
            font=("TkDefaultFont", 10, "bold"),
        )

        self.dir_label.grid(
            row=1,
            column=0,
            sticky="w",
            pady=(0, 6),
        )

        self.canvas = tk.Canvas(
            self,
            width=420,
            height=220,
            bg="#1e1e1e",
            highlightthickness=0,
        )

        self.canvas.grid(
            row=2,
            column=0,
            sticky="nsew",
        )

        self.grid_rowconfigure(2, weight=1)
        self.grid_columnconfigure(0, weight=1)

        self._static_drawn = False

    def _draw_static(self) -> None:
        self.canvas.delete("all")

        w = int(self.canvas["width"])
        h = int(self.canvas["height"])

        margin_x = 18

        top_y = int(h * 0.35)
        bottom_y = int(h * 0.65)

        self.canvas.create_line(
            margin_x,
            top_y,
            w - margin_x,
            top_y,
            fill="#7a7a7a",
            width=2,
        )

        self.canvas.create_line(
            margin_x,
            bottom_y,
            w - margin_x,
            bottom_y,
            fill="#7a7a7a",
            width=2,
        )

        self.canvas.create_text(
            w // 2,
            14,
            text="Posición de barcos (según snapshot OLED)",
            fill="#cfcfcf",
            font=("TkDefaultFont", 10),
        )

        self._static_drawn = True

    def update_view(
        self,
        can_len: int,
        ships: list[dict],
        can_dir: int,
    ) -> None:

        ships_list = ships or []

        if len(ships_list) == 0:
            self.dir_label.configure(
                text="Dirección: NONE",
                bootstyle="secondary",
            )

        elif int(can_dir) == 0:
            self.dir_label.configure(
                text="Dirección: DERECHA",
                bootstyle="success",
            )

        elif int(can_dir) == 1:
            self.dir_label.configure(
                text="Dirección: IZQUIERDA",
                bootstyle="danger",
            )

        else:
            self.dir_label.configure(
                text="Dirección: NONE",
                bootstyle="secondary",
            )

        # Mapear la dirección del canal a texto
        dir_text = "NONE"
        if can_dir == -1:
            dir_text = "LtR"  # Izquierda a derecha
        elif can_dir == 1:
            dir_text = "RtL"  # Derecha a izquierda

        # Actualizar la etiqueta de dirección
        self.dir_label.configure(
            text=f"Dirección: {dir_text}",
            bootstyle="secondary",
        )

        self._draw_static()

        w = int(self.canvas["width"])
        h = int(self.canvas["height"])

        margin_x = 18

        top_y = int(h * 0.35)
        bottom_y = int(h * 0.65)

        center_y = (top_y + bottom_y) // 2

        length = int(can_len)

        if length <= 1:
            length = 2

        x_min = margin_x
        x_max = w - margin_x

        span = max(1, x_max - x_min)

        # Invertir la representación del canal
        reversed_ships = [
            {
                **ship,
                "pos": can_len - ship["pos"]
            }
            for ship in ships
        ]

        for ship in reversed_ships:

            pos = max(
                0,
                min(length - 1, ship.get("pos", 0)),
            )

            x = x_min + (pos * span) // (length - 1)

            bw = 20
            bh = 12

            y0 = center_y - bh // 2
            y1 = center_y + bh // 2

            x0 = x - bw // 2
            x1 = x + bw // 2

            self.canvas.create_rectangle(
                x0,
                y0,
                x1,
                y1,
                fill="#cfcfcf",
                outline="#7a7a7a",
            )