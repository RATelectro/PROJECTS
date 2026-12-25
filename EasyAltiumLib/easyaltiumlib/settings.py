from __future__ import annotations

import json
import os
from dataclasses import asdict, dataclass
from pathlib import Path


def _documents() -> Path:
    return Path.home() / "Documents"


def detect_altium() -> str:
    candidates = [Path("E:/Altium/X2.EXE")]
    for root in (Path(os.environ.get("ProgramFiles", "C:/Program Files")), Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)"))):
        candidates.extend(root.glob("Altium*/X2.EXE"))
        candidates.extend(root.glob("Altium*/**/X2.EXE"))
    for candidate in candidates:
        if candidate.is_file():
            return str(candidate)
    return ""


@dataclass
class AppSettings:
    download_dir: str = str(_documents() / "EasyAltiumLib")
    altium_exe: str = ""
    symbol_template_lib: str = ""
    kimi_command: str = "kimi"
    include_shared: bool = False
    shared_schlib: str = str(_documents() / "EasyAltiumLib" / "ProjectParts" / "ProjectParts.SchLib")
    shared_pcblib: str = str(_documents() / "EasyAltiumLib" / "ProjectParts" / "ProjectParts.PcbLib")
    download_3d: bool = True
    keep_model_logo: bool = True
    auto_group: bool = False
    grouping_provider: str = "offline"
    auto_launch_regroup: bool = False

    def __post_init__(self) -> None:
        if not self.altium_exe:
            self.altium_exe = detect_altium()
        if not self.symbol_template_lib:
            bundled = Path(__file__).resolve().parent.parent / "Altium Scripts Examples" / "symbols_examples.SchLib"
            self.symbol_template_lib = str(bundled if bundled.is_file() else Path("templates/DiscreteSymbols.SchLib").resolve())

    @classmethod
    def path(cls) -> Path:
        base = Path(os.environ.get("APPDATA", str(Path.home())))
        return base / "EasyAltiumLib" / "settings.json"

    @classmethod
    def load(cls) -> "AppSettings":
        path = cls.path()
        if not path.is_file():
            return cls()
        try:
            values = json.loads(path.read_text(encoding="utf-8"))
            allowed = cls.__dataclass_fields__
            return cls(**{key: value for key, value in values.items() if key in allowed})
        except (OSError, ValueError, TypeError):
            return cls()

    def save(self) -> None:
        path = self.path()
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(asdict(self), indent=2), encoding="utf-8")

    def shared_pair_is_valid(self) -> bool:
        sch = Path(self.shared_schlib)
        pcb = Path(self.shared_pcblib)
        return sch.parent == pcb.parent and sch.stem == pcb.stem and bool(sch.stem)
