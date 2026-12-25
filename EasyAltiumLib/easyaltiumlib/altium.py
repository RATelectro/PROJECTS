from __future__ import annotations

import os
import subprocess
import threading
import time
from pathlib import Path
from typing import Any

from .library import load_manifest, save_manifest, variant_from_manifest
from .settings import AppSettings


class AltiumError(RuntimeError):
    pass


class AltiumLauncher:
    _lock = threading.Lock()

    def __init__(self, settings: AppSettings) -> None:
        self.settings = settings
        self.script_project = Path(__file__).resolve().parent.parent / "altium" / "EasyAltiumLib.PrjScr"
        self.job_path = Path(os.environ.get("PUBLIC", "C:/Users/Public")) / "EasyAltiumLib" / "altium-job.ini"

    def regroup(self, root: Path, lcsc_id: str, sync_shared: bool = False) -> list[Path]:
        root = root.resolve()
        with self._lock:
            manifest = load_manifest(root)
            variant = variant_from_manifest(manifest, lcsc_id)
            outputs = [self._regroup_target(root, manifest, variant, shared=False)]
            if sync_shared:
                outputs.append(self._regroup_target(root, manifest, variant, shared=True))
            manifest = load_manifest(root)
            variant = variant_from_manifest(manifest, lcsc_id)
            variant["regrouped_at"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
            save_manifest(root, manifest)
            return outputs

    def _regroup_target(self, root: Path, manifest: dict[str, Any], variant: dict[str, Any], shared: bool) -> Path:
        if shared:
            output = Path(self.settings.shared_schlib)
            pcblib = Path(self.settings.shared_pcblib)
            target_name = f"{variant['mpn']}__{variant['lcsc_id']}"
            footprint_name = f"{variant['footprint']}__{variant['lcsc_id']}"
            if not output.is_file() or not pcblib.is_file():
                raise AltiumError(
                    "The shared library pair does not exist. Download the part with shared-library inclusion enabled first.\n\n"
                    f"Expected SchLib: {output}\nExpected PcbLib: {pcblib}"
                )
        else:
            grouped = variant.get("grouped_schlib") or f"{variant['variant_dir']}/Altium/Grouped.SchLib"
            output = root / grouped
            pcblib = root / variant["pcblib"]
            target_name = variant["mpn"]
            footprint_name = Path(variant["pcblib"]).stem
        template_components = {
            "opamp": "NE5532DRE4",
            "transistor_npn": "MMBT5551",
            "transistor_pnp": "MMBT3906",
            "mosfet_n": "2N7002",
            "mosfet_p": "AO4606",
            "mosfet_complementary": "AO4606",
        }
        layout = variant.get("layout", "multipart")
        values = {
            "Operation": "Regroup",
            "SourceSchLib": str(root / variant["source_schlib"]),
            "SourceComponentName": variant["mpn"],
            "OutputSchLib": str(output),
            "OutputPcbLib": str(pcblib),
            "TargetComponentName": target_name,
            "FootprintName": footprint_name,
            "Layout": layout,
            "TemplateSchLib": self.settings.symbol_template_lib,
            "TemplateComponentName": template_components.get(layout, ""),
            "ResultFile": str(output.parent / f"regroup-{variant['lcsc_id']}-{'shared' if shared else 'variant'}.result"),
        }
        self._run_job(values, variant["parts"], output.parent / f"regroup-{variant['lcsc_id']}.job")
        return output

    def place(self, root: Path, lcsc_id: str, use_shared: bool = False, prefer_grouped: bool = True, new_sheet: bool = False) -> None:
        root = root.resolve()
        with self._lock:
            manifest = load_manifest(root)
            variant = variant_from_manifest(manifest, lcsc_id)
            if use_shared:
                schlib = Path(self.settings.shared_schlib)
                pcblib = Path(self.settings.shared_pcblib)
                component = f"{variant['mpn']}__{variant['lcsc_id']}"
            else:
                grouped = root / variant.get("grouped_schlib", "")
                schlib = grouped if prefer_grouped and grouped.is_file() else root / variant["source_schlib"]
                pcblib = root / variant["pcblib"]
                component = variant["mpn"]
            values = {
                "Operation": "Place",
                "SourceSchLib": str(schlib),
                "SourceComponentName": component,
                "OutputPcbLib": str(pcblib),
                "TargetComponentName": component,
                "CreateNewSheet": "1" if new_sheet else "0",
                "ResultFile": str((root / variant["variant_dir"] / "Altium") / "place.result"),
            }
            self._run_job(values, [], root / variant["variant_dir"] / "Altium" / "place.job")

    def sync_pcblib(self, root: Path, lcsc_id: str) -> Path:
        root = root.resolve()
        with self._lock:
            manifest = load_manifest(root)
            variant = variant_from_manifest(manifest, lcsc_id)
            output = Path(self.settings.shared_pcblib)
            values = {
                "Operation": "SyncPcb",
                "SourcePcbLib": str(root / variant["pcblib"]),
                "SourceFootprintName": Path(variant["pcblib"]).stem,
                "OutputPcbLib": str(output),
                "FootprintName": f"{variant['footprint']}__{lcsc_id}",
                "ResultFile": str(output.parent / f"sync-pcb-{lcsc_id}.result"),
            }
            self._run_job(values, [], output.parent / f"sync-pcb-{lcsc_id}.job")
            return output

    def _run_job(self, values: dict[str, str], parts: list[dict[str, Any]], archive_job: Path) -> None:
        executable = Path(self.settings.altium_exe)
        if not executable.is_file():
            raise AltiumError(f"Altium executable was not found: {executable}")
        if not self.script_project.is_file():
            raise AltiumError(f"Altium script project was not found: {self.script_project}")
        for key in ("SourceSchLib", "OutputSchLib", "OutputPcbLib", "ResultFile", "TemplateSchLib", "SourcePcbLib"):
            if key in values:
                values[key] = str(Path(values[key]).resolve())
        result_path = Path(values["ResultFile"])
        result_path.parent.mkdir(parents=True, exist_ok=True)
        result_path.unlink(missing_ok=True)
        text = self._job_text(values, parts)
        self.job_path.parent.mkdir(parents=True, exist_ok=True)
        self.job_path.write_text(text, encoding="utf-8")
        archive_job.parent.mkdir(parents=True, exist_ok=True)
        archive_job.write_text(text, encoding="utf-8")
        procedure = {
            "Regroup": "RegroupFromJob",
            "SyncPcb": "SyncPcbFromJob",
            "Place": "PlaceFromJob",
        }[values["Operation"]]
        project_value = f'"{self.script_project}"' if " " in str(self.script_project) else str(self.script_project)
        argument = f"-RScriptingSystem:RunScript(ProjectName={project_value}|ProcName=EasyAltiumLib.vbs>{procedure})"
        try:
            subprocess.Popen([str(executable), str(self.script_project)], cwd=str(self.job_path.parent))
            time.sleep(3)
            subprocess.Popen([str(executable), argument], cwd=str(self.job_path.parent))
        except OSError as error:
            raise AltiumError(f"Could not launch Altium: {error}") from error
        deadline = time.monotonic() + 240
        while time.monotonic() < deadline:
            if result_path.is_file():
                result = self._read_result(result_path)
                status = result.get("Status", "").upper()
                if status == "OK":
                    return
                if status == "ERROR":
                    raise AltiumError(result.get("Message", "Altium reported an unknown error"))
            time.sleep(0.5)
        raise AltiumError("Altium did not finish within 240 seconds. Check Altium for a script error or modal dialog, then try again.")

    @staticmethod
    def _job_text(values: dict[str, str], parts: list[dict[str, Any]]) -> str:
        lines = ["[Job]"]
        for key, value in values.items():
            lines.append(f"{key}={_clean(value)}")
        for part in parts:
            lines.extend(["", "[Part]", f"Name={_clean(part['name'])}"])
            for pin in part["pins"]:
                lines.append(
                    "Pin="
                    + "\t".join(
                        (_clean(pin["designator"]), _clean(pin["name"]), _clean(pin.get("electrical", "0")), _clean(pin.get("group", "")))
                    )
                )
        return "\n".join(lines) + "\n"

    @staticmethod
    def _read_result(path: Path) -> dict[str, str]:
        result: dict[str, str] = {}
        for line in path.read_text(encoding="utf-8-sig", errors="replace").splitlines():
            if "=" in line:
                key, value = line.split("=", 1)
                result[key.strip()] = value.strip()
        return result


def _clean(value: Any) -> str:
    return " ".join(str(value).replace("\t", " ").replace("\r", " ").replace("\n", " ").split())
