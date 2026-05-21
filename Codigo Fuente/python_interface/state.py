from dataclasses import dataclass
from typing import Any, Optional

@dataclass
class UiState:
    connected: bool = False
    port: str = ""
    status: str = "Esperando dispositivo…"
    last_seq: Optional[int] = None
    last_update_monotonic: Optional[float] = None
    intr: int = 0
    ledL: list[int] = None
    ledR: list[int] = None
    canLen: int = 0
    canDir: int = -1
    ships: list[dict[str, Any]] = None

    def __post_init__(self) -> None:
        self.ledL = self.ledL or [0] * 4
        self.ledR = self.ledR or [0] * 4
        self.ships = self.ships or []