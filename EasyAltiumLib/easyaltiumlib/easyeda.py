from __future__ import annotations

import json
import os
import re
import ssl
import time
from html import unescape
from pathlib import Path
from typing import Any
from urllib.error import HTTPError, URLError
from urllib.parse import quote
from urllib.request import Request, urlopen

from .models import ComponentData, PartGroup, Pin, SearchResult, datasheet_filename


EASYEDA_ATTRIBUTION = "JLCEDA/EasyEDA Official Library — https://lceda.cn/ and https://easyeda.com"


class EasyEDAError(RuntimeError):
    pass


def _create_ssl_context() -> ssl.SSLContext:
    context = ssl.create_default_context()
    if os.name == "nt":
        for store_name in ("ROOT", "CA"):
            try:
                certificates = ssl.enum_certificates(store_name)
            except (OSError, AttributeError):
                continue
            for certificate, _, trust in certificates:
                if not trust:
                    continue
                try:
                    context.load_verify_locations(cadata=certificate)
                except (ssl.SSLError, ValueError):
                    continue
    else:
        try:
            import certifi

            context.load_verify_locations(certifi.where())
        except (ImportError, OSError):
            pass
    return context


SSL_CONTEXT = _create_ssl_context()


def get_bytes(url: str, timeout: int = 45, attempts: int = 3) -> bytes:
    last_error: Exception | None = None
    for attempt in range(attempts):
        request = Request(
            url,
            headers={
                "User-Agent": "EasyAltiumLib/1.0 (+https://github.com/ref42/npnp)",
                "Accept": "application/json, text/html, application/pdf, */*",
                "Accept-Encoding": "identity",
                "Referer": "https://easyeda.com/",
            },
        )
        try:
            with urlopen(request, timeout=timeout, context=SSL_CONTEXT) as response:
                return response.read()
        except (HTTPError, URLError, TimeoutError) as error:
            last_error = error
            retryable = not isinstance(error, HTTPError) or error.code in (408, 425, 429, 500, 502, 503, 504)
            if not retryable or attempt + 1 == attempts:
                break
            time.sleep(0.5 * (2**attempt))
    raise EasyEDAError(f"Download failed: {url}\n{last_error}")


def get_json(url: str) -> dict[str, Any]:
    try:
        value = json.loads(get_bytes(url).decode("utf-8-sig"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise EasyEDAError(f"Invalid JSON from {url}: {error}") from error
    if not isinstance(value, dict):
        raise EasyEDAError(f"Unexpected response from {url}")
    return value


def _standard_pin(shape: str) -> Pin | None:
    segments = shape.split("^^")
    if not segments:
        return None
    fields = segments[0].split("~")
    if len(fields) < 7 or fields[0] != "P":
        return None
    name = ""
    designator = ""
    if len(segments) > 3:
        values = segments[3].split("~")
        if len(values) > 4:
            name = values[4]
    if len(segments) > 4:
        values = segments[4].split("~")
        if len(values) > 4:
            designator = values[4]
    if not designator and len(fields) > 3:
        designator = fields[3]
    if not designator:
        return None
    return Pin(designator=designator, name=name or f"PIN{designator}", electrical=fields[2])


def _standard_parts(result: dict[str, Any]) -> list[PartGroup]:
    data_str = result.get("dataStr") or {}
    shape_sets: list[list[str]] = [data_str.get("shape") or []]
    for subpart in result.get("subparts") or []:
        if isinstance(subpart, dict):
            shapes = (subpart.get("dataStr") or {}).get("shape") or []
            if shapes:
                shape_sets.append(shapes)
    parts: list[PartGroup] = []
    for shapes in shape_sets:
        pins = [pin for shape in shapes if isinstance(shape, str) and shape.startswith("P~") if (pin := _standard_pin(shape))]
        if pins:
            parts.append(PartGroup(name=f"Part {chr(65 + len(parts))}", pins=pins))
    return parts


def _pro_parts(result: dict[str, Any]) -> list[PartGroup]:
    data_str = result.get("dataStr") or ""
    if isinstance(data_str, dict):
        return _standard_parts(result)
    if not isinstance(data_str, str):
        return []
    rows: list[list[Any]] = []
    for line in data_str.splitlines():
        try:
            row = json.loads(line)
        except json.JSONDecodeError:
            continue
        if isinstance(row, list):
            rows.append(row)
    pins: dict[str, dict[str, Any]] = {}
    order: list[int] = []
    current_part = 1
    for row in rows:
        kind = row[0] if row else None
        if kind == "PART":
            current_part = len(order) + 1
            if current_part not in order:
                order.append(current_part)
        elif kind == "PIN" and len(row) > 1:
            owner = row[11] if len(row) > 11 and isinstance(row[11], int) else current_part
            if owner not in order:
                order.append(owner)
            pins[str(row[1])] = {"owner": owner, "pin": Pin(str(row[1]), "")}
        elif kind == "ATTR" and len(row) > 4:
            pin_data = pins.get(str(row[2]))
            field = str(row[3]).upper()
            if pin_data and field in ("NAME", "NUMBER"):
                pin = pin_data["pin"]
                if field == "NAME":
                    pin.name = str(row[4])
                else:
                    pin.designator = str(row[4])
    grouped: dict[int, list[Pin]] = {}
    for pin_data in pins.values():
        pin = pin_data["pin"]
        if pin.designator:
            if not pin.name:
                pin.name = f"PIN{pin.designator}"
            grouped.setdefault(pin_data["owner"], []).append(pin)
    parts = [PartGroup(name=f"Part {chr(65 + index)}", pins=grouped[owner]) for index, owner in enumerate(order) if grouped.get(owner)]
    return parts


def _walk_json(value: Any):
    if isinstance(value, dict):
        yield value
        for child in value.values():
            yield from _walk_json(child)
    elif isinstance(value, list):
        for child in value:
            yield from _walk_json(child)


class EasyEDAClient:
    search_url = "https://pro.lceda.cn/api/szlcsc/eda/product/list?wd="

    def search(self, keyword: str) -> list[SearchResult]:
        keyword = keyword.strip()
        if not keyword:
            return []
        payload = get_json(self.search_url + quote(keyword))
        if payload.get("success") is False:
            raise EasyEDAError(str(payload.get("message") or "EasyEDA search failed"))
        results = [SearchResult.from_api(raw) for raw in payload.get("result") or [] if isinstance(raw, dict)]
        if not results and re.fullmatch(r"[Cc]\d+", keyword):
            try:
                raw = self._standard_search_result(keyword.upper())
                if raw:
                    results = [SearchResult.from_api(raw)]
            except EasyEDAError:
                pass
        return results

    def _standard_search_result(self, lcsc_id: str) -> dict[str, Any]:
        result = get_json(f"https://easyeda.com/api/products/{lcsc_id}/components?version=6.4.19.5").get("result")
        if not result:
            return {}
        head = (result.get("dataStr") or {}).get("head") or {}
        params = head.get("c_para") or {}
        package = result.get("packageDetail") or {}
        return {
            "display_title": result.get("title") or lcsc_id,
            "product_code": lcsc_id,
            "description": result.get("description") or "",
            "attributes": {
                **params,
                "Supplier Part": lcsc_id,
                "Manufacturer Part": result.get("title") or lcsc_id,
                "Supplier Footprint": package.get("title") or params.get("package") or "",
                "3D Model": "yes" if package else "",
            },
            "footprint": {"display_title": package.get("title") or params.get("package") or ""},
        }

    def component_data(self, item: SearchResult) -> ComponentData:
        standard_error: Exception | None = None
        if item.lcsc_id:
            try:
                payload = get_json(f"https://easyeda.com/api/products/{item.lcsc_id}/components?version=6.4.19.5")
                result = payload.get("result") or {}
                if result and result.get("dataStr"):
                    parts = _standard_parts(result)
                    if not parts:
                        raise EasyEDAError(f"No pins were found in the EasyEDA symbol for {item.lcsc_id}")
                    package = result.get("packageDetail") or {}
                    head = (result.get("dataStr") or {}).get("head") or {}
                    params = head.get("c_para") or {}
                    footprint = package.get("title") or params.get("package") or item.footprint
                    previews = self.previews(item.lcsc_id)
                    license_notice = str((package.get("dataStr") or {}).get("head", {}).get("license") or head.get("license") or "")
                    return ComponentData(parts, str(footprint), payload, "standard", license_notice, previews)
            except EasyEDAError as error:
                standard_error = error
        uuid = (item.raw.get("symbol") or {}).get("uuid") or (item.raw.get("attributes") or {}).get("Symbol")
        if not uuid:
            if standard_error:
                raise standard_error
            raise EasyEDAError(f"No EasyEDA symbol UUID is available for {item.mpn}")
        payload = get_json(f"https://pro.lceda.cn/api/components/{quote(str(uuid))}?uuid={quote(str(uuid))}")
        result = payload.get("result") or payload
        parts = _pro_parts(result)
        if not parts:
            raise EasyEDAError(f"No pins were found in the EasyEDA Pro symbol for {item.mpn}")
        footprint = (item.raw.get("footprint") or {}).get("display_title") or result.get("package") or item.footprint
        return ComponentData(parts, str(footprint), payload, "pro", "", {})

    def previews(self, lcsc_id: str) -> dict[str, str]:
        try:
            payload = get_json(f"https://easyeda.com/api/products/{lcsc_id}/svgs")
            entries = payload.get("result") or []
            if not entries:
                return {}
            result = {"footprint": entries[-1].get("svg", "")}
            if len(entries) > 1:
                result["symbol"] = entries[0].get("svg", "")
            return result
        except (EasyEDAError, AttributeError):
            return {}

    def lcsc_datasheet(self, lcsc_id: str) -> str:
        if not lcsc_id:
            return ""
        try:
            text = get_bytes(f"https://www.lcsc.com/product-detail/{lcsc_id}.html", timeout=20).decode("utf-8", errors="replace")
        except EasyEDAError:
            return ""
        scripts = re.findall(r"<script[^>]+type=[\"']application/ld\+json[\"'][^>]*>(.*?)</script>", text, re.DOTALL | re.IGNORECASE)
        for script in scripts:
            try:
                payload = json.loads(unescape(script.strip()))
            except json.JSONDecodeError:
                continue
            for value in _walk_json(payload):
                subject = value.get("subjectOf")
                if isinstance(subject, dict) and subject.get("url"):
                    return str(subject["url"])
        return ""

    def resolve_datasheet(self, item: SearchResult) -> tuple[str, str]:
        if item.datasheet_url:
            name = item.datasheet_name if item.datasheet_name.lower().endswith(".pdf") else f"{safe_part_name(item.mpn)}.pdf"
            return item.datasheet_url, name
        url = self.lcsc_datasheet(item.lcsc_id)
        return url, f"{safe_part_name(item.mpn)}.pdf"


def safe_part_name(value: str) -> str:
    from .models import safe_name

    return safe_name(value)


def download_pdf(url: str, destination: Path) -> None:
    data = get_bytes(url, timeout=60)
    if not data.startswith(b"%PDF-"):
        raise EasyEDAError(f"The datasheet server did not return a PDF: {url}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_suffix(destination.suffix + ".part")
    temporary.write_bytes(data)
    temporary.replace(destination)
