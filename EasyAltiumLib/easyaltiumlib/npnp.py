from __future__ import annotations

import os
import subprocess
import tempfile
from pathlib import Path


class ConverterError(RuntimeError):
    pass


class NPNPConverter:
    def __init__(self, executable: str | Path | None = None) -> None:
        default = Path(__file__).resolve().parent.parent / "tools" / "npnp" / "npnp.exe"
        self.executable = Path(executable) if executable else default

    def version(self) -> str:
        return self._run(["--version"], timeout=30).strip()

    def _run(self, args: list[str], timeout: int = 600) -> str:
        if not self.executable.is_file():
            raise ConverterError(f"npnp converter was not found: {self.executable}")
        flags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
        process = subprocess.run(
            [str(self.executable), *args],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
            creationflags=flags,
        )
        output = "\n".join(part for part in (process.stdout.strip(), process.stderr.strip()) if part)
        if process.returncode:
            raise ConverterError(output or f"npnp exited with code {process.returncode}")
        return output

    def export_variant(self, lcsc_id: str, output_dir: Path, keep_logo: bool = True) -> list[Path]:
        output_dir.mkdir(parents=True, exist_ok=True)
        args = ["altium", lcsc_id, "-o", str(output_dir), "--language", "en", "--force"]
        if keep_logo:
            args.append("--keep-model-logo")
        self._run(args)
        libraries = sorted(output_dir.glob("*.SchLib")) + sorted(output_dir.glob("*.PcbLib"))
        if not any(path.suffix.lower() == ".schlib" for path in libraries):
            raise ConverterError(f"No schematic library was generated for {lcsc_id}")
        if not any(path.suffix.lower() == ".pcblib" for path in libraries):
            raise ConverterError(f"No PCB library was generated for {lcsc_id}")
        return libraries

    def download_model(self, lcsc_id: str, output_dir: Path, keep_logo: bool = True) -> list[Path]:
        output_dir.mkdir(parents=True, exist_ok=True)
        args = ["model", lcsc_id, "-o", str(output_dir), "--force"]
        if keep_logo:
            args.append("--keep-model-logo")
        self._run(args)
        models = sorted(output_dir.glob("*.step")) + sorted(output_dir.glob("*.stp"))
        if not models:
            raise ConverterError(f"No STEP model was generated for {lcsc_id}")
        return models

    def add_to_shared(self, lcsc_id: str, schlib: Path, pcblib: Path, keep_logo: bool = True) -> tuple[Path, Path]:
        if schlib.parent != pcblib.parent or schlib.stem != pcblib.stem:
            raise ConverterError("Shared SchLib and PcbLib must have the same folder and base name")
        schlib.parent.mkdir(parents=True, exist_ok=True)
        append = schlib.is_file() and pcblib.is_file()
        with tempfile.TemporaryDirectory(prefix="easyaltiumlib-shared-") as temp:
            id_file = Path(temp) / "ids.txt"
            id_file.write_text(lcsc_id + "\n", encoding="ascii")
            args = [
                "altium",
                "-i",
                str(id_file),
                "-o",
                str(schlib.parent),
                "--name",
                schlib.stem,
                "--language",
                "en",
            ]
            if append:
                args.extend(("--append", "--schlib"))
            if keep_logo:
                args.append("--keep-model-logo")
            self._run(args)
        if not schlib.is_file() or not pcblib.is_file():
            raise ConverterError("The shared library pair was not generated")
        return schlib, pcblib
