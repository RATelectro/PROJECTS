from __future__ import annotations

from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any


@dataclass
class Pin:
    designator: str
    name: str
    electrical: str = "0"
    group: str = ""

    @classmethod
    def from_dict(cls, value: dict[str, Any]) -> "Pin":
        return cls(
            designator=str(value.get("designator", "")).strip(),
            name=str(value.get("name", "")).strip(),
            electrical=str(value.get("electrical", "0")),
            group=str(value.get("group", "")),
        )


@dataclass
class PartGroup:
    name: str
    pins: list[Pin] = field(default_factory=list)

    @classmethod
    def from_dict(cls, value: dict[str, Any]) -> "PartGroup":
        return cls(
            name=str(value.get("name", "Part")).strip() or "Part",
            pins=[Pin.from_dict(pin) for pin in value.get("pins", [])],
        )


@dataclass
class SearchResult:
    mpn: str
    lcsc_id: str
    manufacturer: str = ""
    footprint: str = ""
    description: str = ""
    datasheet_url: str = ""
    datasheet_name: str = ""
    has_3d: bool = False
    raw: dict[str, Any] = field(default_factory=dict)

    @property
    def component_key(self) -> str:
        if self.datasheet_name:
            return Path(self.datasheet_name).stem.upper()
        return self.mpn.upper()

    @classmethod
    def from_api(cls, raw: dict[str, Any]) -> "SearchResult":
        attrs = raw.get("attributes") or {}
        footprint = (raw.get("footprint") or {}).get("display_title", "")
        if not footprint:
            footprint = attrs.get("Supplier Footprint", "")
        datasheet_url = attrs.get("Datasheet", "") or ""
        datasheet_name = datasheet_filename(datasheet_url)
        return cls(
            mpn=str(
                raw.get("display_title")
                or attrs.get("Manufacturer Part")
                or raw.get("title")
                or raw.get("product_code")
                or "Component"
            ),
            lcsc_id=str(raw.get("product_code") or attrs.get("Supplier Part") or "").upper(),
            manufacturer=str(attrs.get("Manufacturer") or ""),
            footprint=str(footprint),
            description=str(attrs.get("LCSC Part Name") or raw.get("description") or ""),
            datasheet_url=str(datasheet_url),
            datasheet_name=datasheet_name,
            has_3d=bool(attrs.get("3D Model")),
            raw=raw,
        )


@dataclass
class VariantRecord:
    mpn: str
    lcsc_id: str
    footprint: str
    variant_dir: str
    source_schlib: str
    pcblib: str
    step_file: str = ""
    grouped_schlib: str = ""
    manufacturer: str = ""
    description: str = ""

    @property
    def shared_name(self) -> str:
        return f"{self.mpn}__{self.lcsc_id}"

    @classmethod
    def from_dict(cls, value: dict[str, Any]) -> "VariantRecord":
        fields = cls.__dataclass_fields__
        return cls(**{name: value.get(name, field.default) for name, field in fields.items()})

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


@dataclass
class ComponentData:
    parts: list[PartGroup]
    footprint: str
    payload: dict[str, Any]
    source_format: str
    license_notice: str = ""
    previews: dict[str, str] = field(default_factory=dict)


def datasheet_filename(url: str) -> str:
    from urllib.parse import unquote, urlparse

    if not url:
        return ""
    name = Path(unquote(urlparse(url).path)).name
    if not name or "." not in name:
        return ""
    return name


def safe_name(value: str, fallback: str = "Component") -> str:
    import re

    cleaned = re.sub(r'[<>:"/\\|?*\x00-\x1f]', "_", value).strip(" .")
    cleaned = re.sub(r"\s+", " ", cleaned)
    return (cleaned or fallback)[:160]
