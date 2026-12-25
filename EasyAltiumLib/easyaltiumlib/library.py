from __future__ import annotations

import json
from dataclasses import asdict
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Callable

from .component_rules import detect_component_type, layout_for_type
from .easyeda import EasyEDAClient, EasyEDAError, download_pdf
from .grouping import (
    KimiRunner,
    PROMPT_PRESETS,
    grouping_from_manifest,
    heuristic_groups,
    parse_grouping_markdown,
    render_grouping_markdown,
    validate_grouping,
)
from .models import PartGroup, SearchResult, safe_name
from .npnp import ConverterError, NPNPConverter
from .settings import AppSettings


Progress = Callable[[str], None]


def _now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def _relative(path: Path, root: Path) -> str:
    return path.resolve().relative_to(root.resolve()).as_posix()


def load_manifest(root: Path) -> dict[str, Any]:
    path = root / "manifest.json"
    if not path.is_file():
        raise ValueError(f"Component manifest was not found: {path}")
    return json.loads(path.read_text(encoding="utf-8"))


def save_manifest(root: Path, manifest: dict[str, Any]) -> None:
    manifest["updated_at"] = _now()
    (root / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")


def load_grouping(root: Path) -> dict[str, Any]:
    grouping = parse_grouping_markdown(root / "pins.md")
    validate_grouping(grouping, load_manifest(root))
    return grouping


def save_grouping(root: Path, grouping: dict[str, Any]) -> None:
    manifest = load_manifest(root)
    validate_grouping(grouping, manifest)
    by_id = {variant["lcsc_id"]: variant for variant in grouping["variants"]}
    for variant in manifest["variants"]:
        edited = by_id[variant["lcsc_id"]]
        variant["parts"] = edited["parts"]
        if edited.get("component_type"):
            variant["component_type"] = edited["component_type"]
        if edited.get("layout"):
            variant["layout"] = edited["layout"]
    manifest["grouping_updated_at"] = _now()
    save_manifest(root, manifest)
    normalized = grouping_from_manifest(manifest)
    (root / "pins.md").write_text(render_grouping_markdown(normalized), encoding="utf-8")


def _source_parts(parts: list[PartGroup]) -> list[dict[str, Any]]:
    return [
        {
            "name": part.name,
            "pins": [asdict(pin) for pin in part.pins],
        }
        for part in parts
    ]


def _preserve_or_initial_groups(new_parts: list[PartGroup], old_variant: dict[str, Any] | None) -> list[dict[str, Any]]:
    if not old_variant or not old_variant.get("parts"):
        return _source_parts(new_parts)
    assignment: dict[str, tuple[int, str]] = {}
    names: list[str] = []
    for index, part in enumerate(old_variant["parts"]):
        name = part["name"]
        if name not in names:
            names.append(name)
        for pin in part["pins"]:
            assignment[str(pin["designator"])] = (index, name)
    grouped: dict[str, list[dict[str, str]]] = {}
    for part in new_parts:
        for pin in part.pins:
            value = asdict(pin)
            if pin.designator in assignment:
                name = assignment[pin.designator][1]
            else:
                name = heuristic_groups([PartGroup("Temporary", [pin])])[0].name
                if name not in names:
                    names.append(name)
            grouped.setdefault(name, []).append(value)
    return [{"name": name, "pins": grouped[name]} for name in names if grouped.get(name)]


class DownloadManager:
    def __init__(
        self,
        settings: AppSettings,
        client: EasyEDAClient | None = None,
        converter: NPNPConverter | None = None,
    ) -> None:
        self.settings = settings
        self.client = client or EasyEDAClient()
        self.converter = converter or NPNPConverter()

    def component_root(self, item: SearchResult) -> Path:
        return Path(self.settings.download_dir) / safe_name(item.component_key)

    def download(self, item: SearchResult, progress: Progress = lambda _: None) -> Path:
        if not item.lcsc_id:
            raise ValueError(f"{item.mpn}: no LCSC ID was returned")
        primary_datasheet, datasheet_name = self.client.resolve_datasheet(item)
        item.datasheet_url = primary_datasheet
        item.datasheet_name = datasheet_name
        root = self.component_root(item)
        variant_dir = root / "variants" / safe_name(f"{item.lcsc_id}_{item.mpn}")
        source_dir = variant_dir / "Source"
        altium_dir = variant_dir / "Altium"
        model_dir = variant_dir / "3D"
        for directory in (source_dir, altium_dir, model_dir, root / "Datasheet"):
            directory.mkdir(parents=True, exist_ok=True)

        old_manifest = load_manifest(root) if (root / "manifest.json").is_file() else None
        old_variant = None
        if old_manifest:
            old_variant = next((value for value in old_manifest["variants"] if value["lcsc_id"] == item.lcsc_id), None)

        progress(f"{item.lcsc_id}: downloading EasyEDA source and pin data")
        data = self.client.component_data(item)
        item.footprint = data.footprint or item.footprint
        (source_dir / "search.json").write_text(json.dumps(item.raw, indent=2, ensure_ascii=False), encoding="utf-8")
        (source_dir / "component.json").write_text(json.dumps(data.payload, indent=2, ensure_ascii=False), encoding="utf-8")
        for name, svg in data.previews.items():
            if svg:
                (source_dir / f"{name}.svg").write_text(svg, encoding="utf-8")
        if data.license_notice:
            (source_dir / "EasyEDA-license.txt").write_text(data.license_notice, encoding="utf-8")

        progress(f"{item.lcsc_id}: converting symbol and footprint to Altium libraries")
        libraries = self.converter.export_variant(item.lcsc_id, altium_dir, self.settings.keep_model_logo)
        schlibs = [path for path in libraries if path.suffix.lower() == ".schlib"]
        pcblibs = [path for path in libraries if path.suffix.lower() == ".pcblib"]
        source_schlib = next((path for path in schlibs if path.stem.lower() == item.mpn.lower()), schlibs[0])
        pcblib = pcblibs[0]

        step_file = Path(old_variant["step_file"]) if old_variant and old_variant.get("step_file") else None
        if self.settings.download_3d:
            progress(f"{item.lcsc_id}: downloading and placing the 3D STEP model")
            try:
                models = self.converter.download_model(item.lcsc_id, model_dir, self.settings.keep_model_logo)
                step_file = models[0]
            except (ConverterError, EasyEDAError) as error:
                progress(f"{item.lcsc_id}: 3D model warning: {error}")
        if step_file and not step_file.is_absolute() and not step_file.exists():
            step_file = root / step_file

        datasheet_relative = old_manifest.get("datasheet", "") if old_manifest else ""
        datasheet_error = ""
        datasheet_path = root / "Datasheet" / safe_name(datasheet_name, f"{item.mpn}.pdf")
        if datasheet_path.is_file():
            datasheet_relative = _relative(datasheet_path, root)
        elif primary_datasheet:
            progress(f"{item.mpn}: downloading shared datasheet")
            try:
                download_pdf(primary_datasheet, datasheet_path)
                datasheet_relative = _relative(datasheet_path, root)
            except EasyEDAError as primary_error:
                fallback = self.client.lcsc_datasheet(item.lcsc_id)
                if fallback and fallback != primary_datasheet:
                    try:
                        download_pdf(fallback, datasheet_path)
                        datasheet_relative = _relative(datasheet_path, root)
                    except EasyEDAError as fallback_error:
                        datasheet_error = str(fallback_error)
                else:
                    datasheet_error = str(primary_error)
        if datasheet_error:
            progress(f"{item.mpn}: datasheet warning: {datasheet_error}")

        parts = _preserve_or_initial_groups(data.parts, old_variant)
        component_type = detect_component_type(item.mpn, item.description, data.parts)
        variant = {
            "mpn": item.mpn,
            "lcsc_id": item.lcsc_id,
            "manufacturer": item.manufacturer,
            "description": item.description,
            "footprint": item.footprint,
            "variant_dir": _relative(variant_dir, root),
            "source_schlib": _relative(source_schlib, root),
            "grouped_schlib": old_variant.get("grouped_schlib", "") if old_variant else _relative(altium_dir / "Grouped.SchLib", root),
            "pcblib": _relative(pcblib, root),
            "step_file": _relative(step_file, root) if step_file and step_file.exists() else "",
            "source_format": data.source_format,
            "component_type": component_type,
            "layout": layout_for_type(component_type),
            "source_pins": [pin for part in parts for pin in part["pins"]],
            "parts": parts,
            "downloaded_at": _now(),
        }
        if old_manifest:
            old_manifest.setdefault("variants", [])
            old_manifest["variants"] = [value for value in old_manifest["variants"] if value["lcsc_id"] != item.lcsc_id]
            old_manifest["variants"].append(variant)
            old_manifest["variants"].sort(key=lambda value: value["lcsc_id"])
            manifest = old_manifest
            manifest["datasheet"] = datasheet_relative
            manifest["datasheet_url"] = primary_datasheet
            manifest["datasheet_error"] = datasheet_error
        else:
            manifest = {
                "schema_version": 1,
                "component": root.name,
                "datasheet": datasheet_relative,
                "datasheet_url": primary_datasheet,
                "datasheet_error": datasheet_error,
                "attribution": "JLCEDA/EasyEDA Official Library — https://lceda.cn/ and https://easyeda.com",
                "converter": "npnp by Ref42 — https://github.com/ref42/npnp",
                "created_at": _now(),
                "variants": [variant],
            }
        save_manifest(root, manifest)
        (root / "pins.md").write_text(render_grouping_markdown(grouping_from_manifest(manifest)), encoding="utf-8")
        progress(f"{item.lcsc_id}: wrote {root / 'pins.md'}")

        if self.settings.include_shared:
            progress(f"{item.lcsc_id}: updating shared project libraries")
            shared_pair_exists = Path(self.settings.shared_schlib).is_file() and Path(self.settings.shared_pcblib).is_file()
            self.converter.add_to_shared(
                item.lcsc_id,
                Path(self.settings.shared_schlib),
                Path(self.settings.shared_pcblib),
                self.settings.keep_model_logo,
            )
            manifest = load_manifest(root)
            manifest["shared_schlib"] = self.settings.shared_schlib
            manifest["shared_pcblib"] = self.settings.shared_pcblib
            save_manifest(root, manifest)
            if shared_pair_exists:
                from .altium import AltiumLauncher

                progress(f"{item.lcsc_id}: synchronizing shared footprint through Altium")
                AltiumLauncher(self.settings).sync_pcblib(root, item.lcsc_id)

        if self.settings.auto_group:
            progress(f"{item.lcsc_id}: generating functional pin groups")
            if self.settings.grouping_provider == "kimi":
                KimiRunner(self.settings.kimi_command).group(root, PROMPT_PRESETS["Functional groups"])
            else:
                from .grouping import apply_offline_grouping

                apply_offline_grouping(root)
            if self.settings.auto_launch_regroup:
                from .altium import AltiumLauncher

                AltiumLauncher(self.settings).regroup(root, item.lcsc_id, sync_shared=self.settings.include_shared)
        progress(f"{item.lcsc_id}: complete")
        return root


def list_components(download_dir: str | Path) -> list[tuple[str, Path, dict[str, Any]]]:
    root = Path(download_dir)
    if not root.is_dir():
        return []
    components = []
    for manifest_path in root.glob("*/manifest.json"):
        try:
            manifest = load_manifest(manifest_path.parent)
            components.append((manifest["component"], manifest_path.parent, manifest))
        except (OSError, ValueError, KeyError, json.JSONDecodeError):
            continue
    return sorted(components, key=lambda value: value[0].lower())


def variant_from_manifest(manifest: dict[str, Any], lcsc_id: str) -> dict[str, Any]:
    for variant in manifest["variants"]:
        if variant["lcsc_id"] == lcsc_id:
            return variant
    raise ValueError(f"Variant {lcsc_id} was not found")
