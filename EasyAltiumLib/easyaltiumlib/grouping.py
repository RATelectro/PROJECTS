from __future__ import annotations

import json
import re
import shlex
import subprocess
from collections import Counter
from pathlib import Path
from typing import Any

from .component_rules import detect_component_type, group_component, layout_for_type
from .models import PartGroup, Pin


PROMPT_PRESETS = {
    "Functional groups": (
        "Group the pins into logical Altium multipart symbols. Separate power and ground, "
        "digital audio/control interfaces, analog inputs, analog outputs, and miscellaneous "
        "functions where those groups exist. Keep every physical pin designator exactly once, "
        "preserve pin names and electrical types, and use clear part names."
    ),
    "Power separated": (
        "Create multipart groupings with digital power, analog power, grounds, digital signal "
        "interfaces, analog inputs, and analog outputs in separate parts where applicable. "
        "Do not invent pins and do not change any designator."
    ),
    "Compact symbol": (
        "Use as few functional parts as practical while keeping unrelated interfaces and power "
        "pins easy to find. Preserve every designator exactly once and retain all pin metadata."
    ),
    "Custom": "",
}


def heuristic_groups(parts: list[PartGroup]) -> list[PartGroup]:
    pins = [pin for part in parts for pin in part.pins]
    buckets: dict[str, list[Pin]] = {}
    order = [
        "Power & References",
        "Ground",
        "Digital Audio",
        "Control & Interface",
        "Analog Inputs",
        "Analog Outputs",
        "Clocks",
        "No Connect",
        "Other",
    ]
    for pin in pins:
        buckets.setdefault(_pin_group(pin.name), []).append(pin)
    return [PartGroup(name, buckets[name]) for name in order if buckets.get(name)]


def _pin_group(name: str) -> str:
    value = name.upper().replace("-", "_")
    if re.search(r"(^|_)(NC|DNC|DNP|DNU)($|_)", value):
        return "No Connect"
    if re.search(r"AVSS|DVSS|IOVSS|GND|VSS|AGND|DGND|(^|_)EP($|_)", value):
        return "Ground"
    if re.search(r"VDD|VCC|VBAT|LDOIN|AVDD|DVDD|IOVDD|VREF|MICBIAS|(^|_)REF($|_)", value):
        return "Power & References"
    if re.search(r"MCLK|BCLK|WCLK|LRCLK|DIN|DOUT|I2S|TDM|PCM|SDIN|SDOUT", value):
        return "Digital Audio"
    if re.search(r"SCL|SDA|SCLK|SPI|MISO|MOSI|SSZ|CS|RESET|RST|ADDR|GPIO|IRQ|INT|MFP|SELECT", value):
        return "Control & Interface"
    if re.search(r"MIC|LINE|^IN[0-9]|_IN[0-9]|AIN|IN1|IN2|IN3|IN4|LP|LM|RP|RM", value):
        return "Analog Inputs"
    if re.search(r"HPL|HPR|HPOUT|HPLOUT|HPROUT|LOL|LOR|LOP|LOM|OUT|DAC", value):
        return "Analog Outputs"
    if re.search(r"CLK|OSC|XTAL|PLL", value):
        return "Clocks"
    return "Other"


def grouping_from_manifest(manifest: dict[str, Any]) -> dict[str, Any]:
    return {
        "schema_version": 1,
        "component": manifest["component"],
        "datasheet": manifest.get("datasheet", ""),
        "datasheet_url": manifest.get("datasheet_url", ""),
        "variants": [
            {
                "lcsc_id": variant["lcsc_id"],
                "mpn": variant["mpn"],
                "footprint": variant["footprint"],
                "source_schlib": variant["source_schlib"],
                "grouped_schlib": variant.get("grouped_schlib", ""),
                "pcblib": variant["pcblib"],
                "step_file": variant.get("step_file", ""),
                "manufacturer": variant.get("manufacturer", ""),
                "description": variant.get("description", ""),
                "component_type": variant.get("component_type", ""),
                "layout": variant.get("layout", "multipart"),
                "parts": variant["parts"],
            }
            for variant in manifest["variants"]
        ],
    }


def validate_grouping(grouping: dict[str, Any], manifest: dict[str, Any] | None = None) -> None:
    if grouping.get("schema_version") != 1:
        raise ValueError("Unsupported grouping schema_version; expected 1")
    variants = grouping.get("variants")
    if not isinstance(variants, list) or not variants:
        raise ValueError("The grouping must contain at least one variant")
    expected_by_id = {item["lcsc_id"]: item for item in (manifest or {}).get("variants", [])}
    seen_variants: set[str] = set()
    for variant in variants:
        lcsc_id = str(variant.get("lcsc_id", ""))
        if not lcsc_id or lcsc_id in seen_variants:
            raise ValueError(f"Missing or duplicate LCSC ID: {lcsc_id!r}")
        seen_variants.add(lcsc_id)
        layout = variant.get("layout", "multipart")
        if layout not in ("multipart", "single_part", "opamp", "transistor_npn", "transistor_pnp", "mosfet_n", "mosfet_p", "mosfet_complementary", "diode"):
            raise ValueError(f"{lcsc_id}: unsupported layout {layout!r}")
        parts = variant.get("parts")
        if not isinstance(parts, list) or not parts:
            raise ValueError(f"{lcsc_id}: at least one part is required")
        designators: list[str] = []
        part_names: set[str] = set()
        for part in parts:
            name = str(part.get("name", "")).strip()
            if not name:
                raise ValueError(f"{lcsc_id}: every part needs a name")
            if name.lower() in part_names:
                raise ValueError(f"{lcsc_id}: duplicate part name {name!r}")
            part_names.add(name.lower())
            if not part.get("pins"):
                raise ValueError(f"{lcsc_id}/{name}: a part cannot be empty")
            for pin in part["pins"]:
                designator = str(pin.get("designator", "")).strip()
                if not designator:
                    raise ValueError(f"{lcsc_id}/{name}: a pin has no designator")
                if not str(pin.get("name", "")).strip():
                    raise ValueError(f"{lcsc_id}/{designator}: a pin has no name")
                designators.append(designator)
        duplicates = [item for item, count in Counter(designators).items() if count > 1]
        if duplicates:
            raise ValueError(f"{lcsc_id}: duplicate pin designators: {', '.join(duplicates)}")
        expected = expected_by_id.get(lcsc_id)
        if expected:
            source = [str(pin["designator"]) for pin in expected.get("source_pins", [])]
            if Counter(source) != Counter(designators):
                missing = list((Counter(source) - Counter(designators)).elements())
                extra = list((Counter(designators) - Counter(source)).elements())
                details = []
                if missing:
                    details.append("missing: " + ", ".join(missing))
                if extra:
                    details.append("unexpected: " + ", ".join(extra))
                raise ValueError(f"{lcsc_id}: pin set differs from the source ({'; '.join(details)})")
    if manifest and seen_variants != set(expected_by_id):
        raise ValueError("The grouping does not contain every downloaded variant")


def parse_grouping_markdown(path: Path) -> dict[str, Any]:
    text = path.read_text(encoding="utf-8")
    match = re.search(r"```json\s+easyaltium-grouping\s*\n(.*?)\n```", text, re.DOTALL)
    if not match:
        raise ValueError(f"No easyaltium-grouping JSON block was found in {path}")
    try:
        return json.loads(match.group(1))
    except json.JSONDecodeError as error:
        raise ValueError(f"Invalid grouping JSON in {path}: {error}") from error


def render_grouping_markdown(grouping: dict[str, Any]) -> str:
    lines = [
        f"# {grouping['component']} pin groups",
        "",
        "Source: **JLCEDA/EasyEDA Official Library** — https://lceda.cn/ and https://easyeda.com",
        "Altium conversion: **npnp by Ref42** — https://github.com/ref42/npnp",
        "",
    ]
    if grouping.get("datasheet"):
        lines.extend([
            f"Datasheet: [{Path(grouping['datasheet']).name}]({grouping['datasheet']})",
            "",
        ])
    if grouping.get("datasheet_url"):
        lines.extend([
            f"Online datasheet: {grouping['datasheet_url']}",
            "",
        ])
    lines.extend([
        "Edit the `easyaltium-grouping` JSON block to change multipart assignments. Parts are "
        "written to Altium as A, B, C, and so on in their listed order. Every physical pin "
        "designator must occur exactly once in each variant. Do not remove `source_schlib`, "
        "`pcblib`, or `source_pins` metadata from the companion manifest.",
        "",
        "```json easyaltium-grouping",
        json.dumps(grouping, indent=2, ensure_ascii=False),
        "```",
        "",
        "## Readable pin tables",
        "",
    ])
    for variant in grouping["variants"]:
        lines.extend([
            f"### {variant['mpn']} ({variant['lcsc_id']})",
            "",
            f"Footprint: `{variant['footprint']}`",
            "",
            f"Component type: `{variant.get('component_type') or 'auto'}`; layout: `{variant.get('layout', 'multipart')}`",
            "",
        ])
        for index, part in enumerate(variant["parts"]):
            lines.extend([
                f"#### Part {chr(65 + index)} — {part['name']}",
                "",
                "| Designator | Pin name | Electrical type |",
                "|---|---|---|",
            ])
            for pin in part["pins"]:
                name = str(pin["name"]).replace("|", "\\|")
                lines.append(f"| {pin['designator']} | {name} | {pin.get('electrical', '0')} |")
            lines.append("")
    return "\n".join(lines)


def auto_group_variant(variant: dict[str, Any]) -> dict[str, Any]:
    parts = [PartGroup.from_dict(part) for part in variant["parts"]]
    component_type = detect_component_type(
        variant.get("mpn", ""), variant.get("description", ""), parts
    )
    variant["component_type"] = component_type
    variant["layout"] = layout_for_type(component_type)
    variant["parts"] = [
        {"name": part.name, "pins": [pin.__dict__ for pin in part.pins]}
        for part in group_component(parts, component_type)
    ]
    return variant


def apply_offline_grouping(root: Path) -> None:
    from .library import load_manifest, save_grouping

    manifest = load_manifest(root)
    grouping = grouping_from_manifest(manifest)
    for index, variant in enumerate(grouping["variants"]):
        grouping["variants"][index] = auto_group_variant(variant)
    save_grouping(root, grouping)


class KimiRunner:
    def __init__(self, command: str = "kimi") -> None:
        self.command = command

    def group(self, root: Path, prompt: str) -> str:
        md_path = root / "pins.md"
        if not md_path.is_file():
            raise ValueError(f"Pin Markdown file was not found: {md_path}")
        full_prompt = (
            f"Edit {md_path} in place. {prompt}\n"
            "Modify only the easyaltium-grouping JSON block and the readable pin tables. "
            "Keep schema_version at 1, retain every variant and all file paths, and preserve "
            "each physical pin designator exactly once per variant. Do not change source_schlib, "
            "pcblib, footprint, LCSC IDs, or the datasheet link. Save the file when finished."
        )
        args = [*shlex.split(self.command), "--prompt", full_prompt]
        process = subprocess.run(args, cwd=root, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=1800)
        output = "\n".join(part for part in (process.stdout.strip(), process.stderr.strip()) if part)
        if process.returncode:
            raise RuntimeError(output or f"Kimi Code exited with code {process.returncode}")
        from .library import load_manifest, save_grouping

        grouping = parse_grouping_markdown(md_path)
        save_grouping(root, grouping)
        return output
