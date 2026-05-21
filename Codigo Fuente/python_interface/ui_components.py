import tkinter as tk
import ttkbootstrap as tb

from utils import (
    priority_color,
    priority_text,
    normalize_direction_text,
    direction_label,
    direction_bootstyle,
    ship_direction_marker,
)


class QueueView(tb.Frame):
    def __init__(self, parent, title: str) -> None:
        super().__init__(parent, padding=12, bootstyle="secondary")

        self.title = title

        tb.Label(
            self,
            text=title,
            font=("TkDefaultFont", 12, "bold"),
            bootstyle="info",
        ).grid(
            row=0,
            column=0,
            sticky="w",
            pady=(0, 8),
        )

        self.canvas = tk.Canvas(
            self,
            width=170,
            height=250,
            bg="#151515",
            highlightthickness=0,
        )

        self.canvas.grid(
            row=1,
            column=0,
            sticky="nsew",
        )

        self.legend = tb.Label(
            self,
            text="P1 verde · P2 naranja · P3 morado",
            bootstyle="secondary",
            font=("TkDefaultFont", 8),
        )

        self.legend.grid(
            row=2,
            column=0,
            sticky="w",
            pady=(8, 0),
        )

        self.grid_rowconfigure(1, weight=1)
        self.grid_columnconfigure(0, weight=1)

        self._slots: list[int] = []
        self._texts: list[int] = []

        self.canvas.bind(
            "<Configure>",
            lambda event: self._draw_base(),
        )

        self._last_values = [0, 0, 0, 0]
        self._draw_base()

    def _draw_base(self) -> None:
        self.canvas.delete("all")

        w = max(120, int(self.canvas.winfo_width()))
        h = max(210, int(self.canvas.winfo_height()))

        pad = 12
        gap = 10
        slot_h = int((h - (pad * 2) - (gap * 3)) / 4)

        self._slots.clear()
        self._texts.clear()

        for i in range(4):
            y0 = pad + i * (slot_h + gap)
            y1 = y0 + slot_h

            pr = int(self._last_values[i]) if i < len(self._last_values) else 0

            rect = self.canvas.create_rectangle(
                pad,
                y0,
                w - pad,
                y1,
                fill=priority_color(pr),
                outline="#5c5c5c",
                width=2,
            )

            txt = self.canvas.create_text(
                w // 2,
                (y0 + y1) // 2,
                text=f"{i + 1}: {priority_text(pr)}",
                fill="#f3f3f3",
                font=("TkDefaultFont", 11, "bold"),
            )

            self._slots.append(rect)
            self._texts.append(txt)

    def update_slots(self, values: list[int]) -> None:
        if not values:
            values = [0, 0, 0, 0]

        padded = list(values[:4])
        while len(padded) < 4:
            padded.append(0)

        self._last_values = padded

        if len(self._slots) < 4:
            self._draw_base()
            return

        for i in range(4):
            pr = int(padded[i])

            self.canvas.itemconfigure(
                self._slots[i],
                fill=priority_color(pr),
            )

            self.canvas.itemconfigure(
                self._texts[i],
                text=f"{i + 1}: {priority_text(pr)}",
            )

class CanalView(tb.Frame):
    def __init__(self, parent) -> None:
        super().__init__(parent, padding=12, bootstyle="secondary")

        header = tb.Frame(self, bootstyle="secondary")
        header.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        header.grid_columnconfigure(1, weight=1)

        tb.Label(
            header,
            text="Canal",
            font=("TkDefaultFont", 12, "bold"),
            bootstyle="info",
        ).grid(row=0, column=0, sticky="w")

        self.dir_label = tb.Label(
            header,
            text="Dirección: NONE",
            bootstyle="secondary",
            font=("TkDefaultFont", 10, "bold"),
        )

        self.dir_label.grid(row=0, column=1, sticky="e")

        self.canvas = tk.Canvas(
            self,
            width=560,
            height=280,
            bg="#151515",
            highlightthickness=0,
        )

        self.canvas.grid(
            row=1,
            column=0,
            sticky="nsew",
        )

        self.info_label = tb.Label(
            self,
            text="Activos: 0 · Completados: 0/0",
            bootstyle="secondary",
            font=("TkDefaultFont", 9),
        )

        self.info_label.grid(
            row=2,
            column=0,
            sticky="w",
            pady=(8, 0),
        )

        self.grid_rowconfigure(1, weight=1)
        self.grid_columnconfigure(0, weight=1)

        self._last_can_len = 128
        self._last_ships: list[dict] = []
        self._last_can_dir = -1
        self._last_can_dir_text = "NONE"
        self._last_active_direction_text = "NONE"
        self._last_active = 0
        self._last_completed = 0
        self._last_total = 0

        self.canvas.bind(
            "<Configure>",
            lambda event: self._redraw(),
        )

    def update_view(
        self,
        can_len: int,
        ships: list[dict],
        can_dir: int,
        can_dir_text: str = "NONE",
        active_direction_text: str = "NONE",
        active_count: int = 0,
        completed: int = 0,
        total_ships: int = 0,
    ) -> None:

        self._last_can_len = max(1, int(can_len or 128))
        self._last_ships = ships or []
        self._last_can_dir = int(can_dir)
        self._last_can_dir_text = normalize_direction_text(can_dir_text)
        self._last_active_direction_text = normalize_direction_text(
            active_direction_text
        )
        self._last_active = int(active_count)
        self._last_completed = int(completed)
        self._last_total = int(total_ships)

        display_direction = self._last_active_direction_text

        if self._last_active <= 0:
            display_direction = "NONE"

        self.dir_label.configure(
            text=f"Dirección: {direction_label(display_direction, self._last_active)}",
            bootstyle=direction_bootstyle(display_direction, self._last_active),
        )

        self.info_label.configure(
            text=(
                f"Activos: {self._last_active} · "
                f"Completados: {self._last_completed}/{self._last_total} · "
                f"Longitud: {self._last_can_len}"
            )
        )

        self._redraw()

    def _ship_x(
        self,
        pos: int,
        start_x: int,
        end_x: int,
    ) -> int:

        can_len = max(1, self._last_can_len)

        pos = max(0, min(can_len - 1, int(pos)))

        if can_len <= 1:
            return start_x

        # IMPORTANTE:
        # En el modelo C:
        #   LtR entra en position_count - 1 y se mueve restando.
        #   RtL entra en 0 y se mueve sumando.
        #
        # Para que visualmente LtR sea izquierda -> derecha,
        # se invierte la coordenada.
        visual_pos = (can_len - 1) - pos

        ratio = visual_pos / float(can_len - 1)

        return int(start_x + ratio * (end_x - start_x))

    
    def _redraw(self) -> None:
        self.canvas.delete("all")

        w = max(360, int(self.canvas.winfo_width()))
        h = max(220, int(self.canvas.winfo_height()))

        margin_x = 34
        start_x = margin_x
        end_x = w - margin_x

        lane_top = int(h * 0.34)
        lane_bottom = int(h * 0.66)
        lane_mid = int((lane_top + lane_bottom) / 2)

        self.canvas.create_text(
            w // 2,
            18,
            text="Canal físico",
            fill="#dcdcdc",
            font=("TkDefaultFont", 12, "bold"),
        )

        self.canvas.create_line(
            start_x,
            lane_top,
            end_x,
            lane_top,
            fill="#808080",
            width=3,
        )

        self.canvas.create_line(
            start_x,
            lane_bottom,
            end_x,
            lane_bottom,
            fill="#808080",
            width=3,
        )

        self.canvas.create_rectangle(
            start_x,
            lane_top,
            end_x,
            lane_bottom,
            outline="#404040",
            width=1,
        )

        self.canvas.create_text(
            start_x,
            lane_bottom + 20,
            text="Entrada LtR",
            fill="#9a9a9a",
            font=("TkDefaultFont", 8),
        )

        self.canvas.create_text(
            end_x,
            lane_bottom + 20,
            text="Entrada RtL",
            fill="#9a9a9a",
            font=("TkDefaultFont", 8),
        )

        if self._last_active <= 0:
            arrow = "SIN DIRECCIÓN"
        elif self._last_active_direction_text == "LtR":
            arrow = "LtR  →"
        elif self._last_active_direction_text == "RtL":
            arrow = "←  RtL"
        else:
            arrow = "SIN DIRECCIÓN"

        self.canvas.create_text(
            w // 2,
            lane_bottom + 44,
            text=arrow,
            fill="#cfcfcf",
            font=("TkDefaultFont", 10, "bold"),
        )

        used_slots: set[tuple[int, int]] = set()

        for ship in self._last_ships:
            priority = int(ship.get("priority", 0))
            ship_id = ship.get("id", "?")
            ship_dir_text = normalize_direction_text(
                ship.get("dirText", ship.get("directionText", "NONE"))
            )

            raw_pos = int(ship.get("pos", ship.get("canal_pos", 0)))

            x = self._ship_x(
                raw_pos,
                start_x,
                end_x,
            )

            y = lane_mid

            # Evita traslapes visuales si llegan posiciones muy cercanas.
            slot_key = (x // 16, y)
            offset_index = 0

            while slot_key in used_slots:
                offset_index += 1
                direction_offset = -1 if offset_index % 2 else 1
                y = lane_mid + direction_offset * (
                    12 + 8 * ((offset_index + 1) // 2)
                )
                slot_key = (x // 16, y)

            used_slots.add(slot_key)

            radius = 8

            self.canvas.create_oval(
                x - radius,
                y - radius,
                x + radius,
                y + radius,
                fill=priority_color(priority),
                outline="#ffffff",
                width=1,
            )

            self.canvas.create_text(
                x,
                y,
                text=ship_direction_marker(ship_dir_text),
                fill="#ffffff",
                font=("TkDefaultFont", 9, "bold"),
            )

            self.canvas.create_text(
                x,
                y - 18,
                text=f"#{ship_id}",
                fill="#e8e8e8",
                font=("TkDefaultFont", 8, "bold"),
            )

            self.canvas.create_text(
                x,
                y + 19,
                text=f"P{priority}",
                fill="#e8e8e8",
                font=("TkDefaultFont", 8),
            )