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

        # Dibujar líneas del canal con zoom
        canal_length = int(w * 1)  # Reducir el canal al 60% del ancho
        start_x = (w - canal_length) // 2
        end_x = start_x + canal_length

        self.canvas.create_line(
            start_x,
            top_y,
            end_x,
            top_y,
            fill="#7a7a7a",
            width=2,
        )

        self.canvas.create_line(
            start_x,
            bottom_y,
            end_x,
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

        # Mapear la dirección del canal a texto y color
        if can_dir == -1:
            dir_text = "DERECHA"
            dir_color = "success"  # Verde
        elif can_dir == 1:
            dir_text = "IZQUIERDA"
            dir_color = "danger"  # Rojo
        else:
            dir_text = "NONE"
            dir_color = "secondary"  # Gris

        # Actualizar la etiqueta de dirección con texto y color
        self.dir_label.configure(
            text=f"Dirección: {dir_text}",
            bootstyle=dir_color,
        )

        # Dibujar el estado estático del canal
        self._draw_static()

        # Dibujar los barcos en el canal
        self.canvas.delete("ships")  # Limpiar barcos previos
        w = int(self.canvas["width"])  # Asegurar que 'w' esté definido
        canal_length = int(w * 1)  # Asegurar que 'canal_length' esté definido
        for ship in ships:
            pos = int((can_len - ship.get("pos", 0)) * 0.6) + (w - canal_length) // 2  # Ajustar posición con zoom
            self.canvas.create_oval(
                pos - 5, 100, pos + 5, 110,  # Coordenadas del barco
                fill=priority_color(ship.get("priority", 0)),
                tags="ships",
            )