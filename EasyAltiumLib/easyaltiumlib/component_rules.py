from __future__ import annotations

import re
from collections.abc import Callable

from .models import PartGroup, Pin


SINGLE_PART_TYPES = {"sram", "sdram", "shift_register", "logic", "mux", "ldo", "dcdc"}
NATIVE_SYMBOL_TYPES = {"opamp", "transistor_npn", "transistor_pnp", "mosfet_n", "mosfet_p", "mosfet_complementary", "diode"}


def detect_component_type(mpn: str, description: str, parts: list[PartGroup]) -> str:
    text = f"{mpn} {description}".upper()
    if re.search(r"TLV320|WM87|WM88|CS42|CS43|ES83|AC101|NAU88|AUDIO\s+CODEC|\bCODEC\b", text):
        return "audio_codec"
    if re.search(r"ESP32|WROOM|WROVER", text):
        return "esp32"
    if re.search(r"SRAM|SDRAM|PSRAM|\bDRAM\b|\bDDR[234]?\b|IS62|IS61|AS6C|CY7C|W9864|W9825|MT48|K4S|HY57", text):
        return "sdram" if re.search(r"SDRAM|DRAM|DDR|W9864|W9825|MT48|K4S|HY57", text) else "sram"
    if re.search(r"74HC595|74HCT595|74LS595|74HC164|74HC165|74HC594|74HC299|74HC4094", text):
        return "shift_register"
    if re.search(r"74HC4051|74HC4052|74HC4053|74HC4067|74HC151|74HC153|74HC157", text):
        return "mux"
    if re.search(r"SHIFT\s+REGISTER|74HC|74HCT|74LS|74LV|74AHC|SN74|CD40|CD45|HEF40", text):
        if re.search(r"MULTIPLEXER|DEMULTIPLEXER|\bMUX\b", text):
            return "mux"
        if re.search(r"SHIFT\s+REGISTER", text):
            return "shift_register"
        return "logic"
    if re.search(r"MULTIPLEXER|DEMULTIPLEXER|\bMUX\b", text):
        return "mux"
    if re.search(r"DC[-/ ]?DC|BUCK|BOOST|STEP[- ]?DOWN|STEP[- ]?UP|SWITCHING\s+REGULATOR|MP15|MP23|SY8|MT36", text):
        return "dcdc"
    if re.search(r"\bLDO\b|LINEAR\s+REGULATOR|AMS1117|LD1117|LM78|LM79|XC62|ME62|RT90", text):
        return "ldo"
    if re.search(r"OPERATIONAL\s+AMPLIFIER|\bOP\s*AMP|\bOPA\d|LM358|LM324|LM321|LM339|TL07|TL08|OP07|MCP600|NE553|COMPARATOR", text):
        return "opamp"
    if re.search(r"MOSFET|\bBJT\b|TRANSISTOR|\bNPN\b|\bPNP\b|MMBT|2N222|2N390|2N7002|BC8|BC5|IRF|BSS|AO\d|SI\d", text):
        if re.search(r"AO4606|N\s*\+?\s*P[- ]?CHANNEL|N.*P.*MOSFET", text):
            return "mosfet_complementary"
        if re.search(r"MOSFET|2N7002|IRF|BSS|AO\d|SI\d|P[- ]?CHANNEL|PMOS", text):
            return "mosfet_p" if re.search(r"P[- ]?CHANNEL|PMOS", text) else "mosfet_n"
        if re.search(r"PNP|MMBT3906|2N3906|BC857|BC856|BC557|BC807", text):
            return "transistor_pnp"
        return "transistor_npn"
    if re.search(r"DIODE|SCHOTTKY|RECTIFIER|ZENER|\bTVS\b|1N4148|1N400|1N58|BAV|BAT|SS[0-9]|SB[0-9]|MMBD", text):
        return "diode"
    if re.search(r"SSD1306|SH1106|ST7789|ST7735|ILI9|HX83|LCD|OLED|TFT|DISPLAY", text):
        return "lcd"
    if re.search(r"STM32|GD32|ATMEGA|ATTINY|PIC16|PIC18|MSP430|LPC|RP2040|CH32|HC32|MICROCONTROLLER|\bMCU\b", text):
        return "mcu"
    return "generic"


def layout_for_type(component_type: str) -> str:
    if component_type in SINGLE_PART_TYPES:
        return "single_part"
    if component_type in NATIVE_SYMBOL_TYPES:
        return component_type
    return "multipart"


def group_component(parts: list[PartGroup], component_type: str) -> list[PartGroup]:
    pins = [pin for part in parts for pin in part.pins]
    if component_type == "diode":
        return _one_group("Diode", pins, _diode_role, ["Anode", "Cathode", "Other"])
    if component_type == "mosfet_complementary":
        midpoint = (len(pins) + 1) // 2
        groups = []
        for name, channel_pins in (("N-channel", pins[:midpoint]), ("P-channel", pins[midpoint:])):
            for pin in channel_pins:
                pin.group = _transistor_role(pin.name)
            groups.append(PartGroup(name, channel_pins))
        return groups
    if component_type.startswith("transistor") or component_type.startswith("mosfet"):
        return _one_group("Transistor", pins, _transistor_role, ["Base/Gate", "Collector/Drain", "Emitter/Source", "Other"])
    if component_type == "opamp":
        return _group_opamp(pins)
    classifiers: dict[str, tuple[Callable[[str], str], list[str]]] = {
        "sram": (_memory_role, ["Power & Ground", "Address", "Data", "Control", "Other"]),
        "sdram": (_memory_role, ["Power & Ground", "Address", "Data", "Control", "Other"]),
        "shift_register": (_logic_role, ["Power & Ground", "Inputs", "Outputs", "Control", "Other"]),
        "logic": (_logic_role, ["Power & Ground", "Inputs", "Outputs", "Control", "Other"]),
        "mux": (_logic_role, ["Power & Ground", "Inputs", "Outputs", "Control", "Other"]),
        "ldo": (_regulator_role, ["Input", "Output", "Ground", "Feedback", "Control", "Other"]),
        "dcdc": (_regulator_role, ["Input", "Output", "Ground", "Feedback", "Control", "Other"]),
        "esp32": (_esp32_role, ["Power & Ground", "Boot & Reset", "Debug & Programming", "SPI & Flash", "RF & Analog", "GPIO", "Other"]),
        "audio_codec": (_audio_role, ["Power & References", "Ground", "Digital Audio", "Control & Interface", "Analog Inputs", "Analog Outputs", "Clocks", "No Connect", "Other"]),
        "lcd": (_lcd_role, ["Power & Ground", "Data / Parallel", "SPI / Serial", "Control", "Backlight", "Other"]),
        "mcu": (_mcu_role, ["Power & Ground", "Clock & Reset", "Debug & Programming", "Communication", "Analog", "Timers & PWM", "GPIOA", "GPIOB", "GPIOC", "GPIOD", "GPIOE", "GPIOF", "GPIOG", "GPIOH", "GPIO", "Other"]),
    }
    if component_type not in classifiers:
        from .grouping import heuristic_groups

        return heuristic_groups(parts)
    classifier, order = classifiers[component_type]
    return _group_with_roles(pins, classifier, order, single=component_type in SINGLE_PART_TYPES)


def _one_group(name: str, pins: list[Pin], classifier: Callable[[str], str], order: list[str]) -> list[PartGroup]:
    return _group_with_roles(pins, classifier, order, single=True, name=name)


def _group_with_roles(pins: list[Pin], classifier: Callable[[str], str], order: list[str], single: bool, name: str = "") -> list[PartGroup]:
    buckets: dict[str, list[Pin]] = {role: [] for role in order}
    for pin in pins:
        role = classifier(pin.name)
        pin.group = role
        buckets.setdefault(role, []).append(pin)
    groups = [PartGroup(role, buckets[role]) for role in order if buckets.get(role)]
    if single:
        return [PartGroup(name or "Grouped by function", [pin for group in groups for pin in group.pins])]
    return groups


def _power_ground(value: str) -> str:
    if re.search(r"GND|VSS|AGND|DGND|AVSS|DVSS|(^|_)EP($|_)", value):
        return "Ground"
    return ""


def _memory_role(name: str) -> str:
    value = name.upper().replace("-", "_")
    if _power_ground(value) or re.search(r"VDD|VCC|VDDQ|VPP", value):
        return "Power & Ground"
    if re.search(r"DQ|D[0-9]|IO[0-9]|I/O[0-9]", value):
        return "Data"
    if re.search(r"CS|CE|OE|WE|RAS|CAS|CLK|CKE|DQM|UDQM|LDQM|RESET|(^|_)(UB|LB|BHE|BLE)($|_)", value):
        return "Control"
    if re.search(r"(^|_)(A[0-9]+|BA[0-9]+)($|_)|^A[0-9]+", value):
        return "Address"
    return "Other"


def _logic_role(name: str) -> str:
    value = name.upper().replace("-", "_")
    if _power_ground(value) or re.search(r"VDD|VCC", value):
        return "Power & Ground"
    if re.search(r"CLK|CP|SH|ST|MR|CLR|RESET|OE|EN|LE|LATCH|LOAD|SEL|SELECT|(^|_)S[0-9]", value):
        return "Control"
    if re.search(r"(^|_)(Q[0-9]*|Y[0-9]*|Z[0-9]*|OUT|QH|Q7S|QN)($|_)", value):
        return "Outputs"
    if re.search(r"(^|_)(A[0-9]*|B[0-9]*|D[0-9]*|DS|SI|IN)($|_)", value):
        return "Inputs"
    return "Other"


def _regulator_role(name: str) -> str:
    value = name.upper().replace("-", "_")
    if _power_ground(value):
        return "Ground"
    if re.search(r"FB|ADJ|SENSE|COMP", value):
        return "Feedback"
    if re.search(r"EN|SHDN|ON|OFF|SS|PG|PGOOD|RESET|SYNC|MODE", value):
        return "Control"
    if re.search(r"VIN|PVIN|AVIN|(^|_)IN($|_)|IN[0-9]", value):
        return "Input"
    if re.search(r"VOUT|OUT|SW|LX|BOOT|BST", value):
        return "Output"
    return "Other"


def _esp32_role(name: str) -> str:
    value = name.upper().replace("-", "_")
    if _power_ground(value) or re.search(r"VDD|VCC|VDDA|VDD3P3", value):
        return "Power & Ground"
    if re.search(r"(^|_)EN($|_)|RESET|BOOT|GPIO0$|GPIO2$|GPIO12$", value):
        return "Boot & Reset"
    if re.search(r"TXD|RXD|U0|USB|JTAG|MTMS|MTCK|MTDI|MTDO", value):
        return "Debug & Programming"
    if re.search(r"SPI|SD[0-9]|CLK|CS|MISO|MOSI|WP|HOLD|HD", value):
        return "SPI & Flash"
    if re.search(r"ADC|DAC|TOUCH|SENSOR|ANT", value):
        return "RF & Analog"
    if re.search(r"GPIO|IO[0-9]|IO_MUX|RTC", value):
        return "GPIO"
    return "Other"


def _audio_role(name: str) -> str:
    from .grouping import _pin_group

    return _pin_group(name)


def _lcd_role(name: str) -> str:
    value = name.upper().replace("-", "_")
    if _power_ground(value) or re.search(r"VDD|VCC|VCI|VPP|VGH|VGL|VCOM", value):
        return "Power & Ground"
    if re.search(r"LED|BL|BACKLIGHT|(^|_)[AK]($|_)", value):
        return "Backlight"
    if re.search(r"RST|RESET|RS|RW|(^|_)E($|_)|EN|TE|IM|DC|A0", value):
        return "Control"
    if re.search(r"SCL|SCK|SDA|MOSI|MISO|CS", value):
        return "SPI / Serial"
    if re.search(r"(^|_)(D[0-9]+|DB[0-9]+)($|_)", value):
        return "Data / Parallel"
    return "Other"


def _mcu_role(name: str) -> str:
    value = name.upper().replace("-", "_")
    if _power_ground(value) or re.search(r"VDD|VCC|VBAT|VDDA|VREF", value):
        return "Power & Ground"
    if re.search(r"OSC|XTAL|CLK|RESET|NRST|BOOT", value):
        return "Clock & Reset"
    if re.search(r"SWD|JTAG|SWDIO|SWCLK|ICE|ICSP|TXD|RXD", value):
        return "Debug & Programming"
    if re.search(r"SPI|I2C|IIC|UART|USART|CAN|USB|ETH|I2S", value):
        return "Communication"
    if re.search(r"ADC|AIN|DAC|COMP|AIN[0-9]", value):
        return "Analog"
    if re.search(r"TIM|CH[0-9]|PWM|OC|IC[0-9]", value):
        return "Timers & PWM"
    port = re.match(r"^P([A-Z])[0-9]+", value)
    if port:
        return f"GPIO{port.group(1)}"
    if re.search(r"(^|_)(GPIO[0-9]+|IO[0-9]+)($|_)", value):
        return "GPIO"
    return "Other"


def _group_opamp(pins: list[Pin]) -> list[PartGroup]:
    channels: dict[int, list[Pin]] = {}
    power: list[Pin] = []
    for pin in pins:
        role = _opamp_role(pin.name)
        pin.group = role
        if role in ("Positive Supply", "Negative Supply"):
            power.append(pin)
            continue
        match = re.search(r"(?:IN|OUT)([0-9]+)", pin.name.upper())
        if not match:
            match = re.search(r"^([0-9]+)(?:IN|OUT)", pin.name.upper())
        channel = int(match.group(1)) if match else 1
        channels.setdefault(channel, []).append(pin)
    groups: list[PartGroup] = []
    role_order = ["Non-inverting Input", "Inverting Input", "Output", "Other"]
    for channel in sorted(channels):
        label = chr(64 + channel)
        channel_pins = channels[channel]
        groups.append(PartGroup(f"Channel {label}", [pin for role in role_order for pin in channel_pins if pin.group == role]))
    if power:
        groups.append(PartGroup("Power", power))
    return groups


def _opamp_role(name: str) -> str:
    value = name.upper().replace(" ", "")
    if re.search(r"IN\+|INP|NONINV|\+", value):
        return "Non-inverting Input"
    if re.search(r"IN-|INN|INV|(?<!V)-", value):
        return "Inverting Input"
    if re.search(r"OUT|VOUT|VO", value):
        return "Output"
    if re.search(r"VCC|VDD|VS\+|V\+|POS", value):
        return "Positive Supply"
    if re.search(r"VEE|VSS|VS-|V-|NEG|GND", value):
        return "Negative Supply"
    return "Other"


def _transistor_role(name: str) -> str:
    value = name.upper().strip().rstrip("0123456789")
    if value in ("B", "G", "BASE", "GATE"):
        return "Base/Gate"
    if value in ("C", "D", "COLLECTOR", "DRAIN"):
        return "Collector/Drain"
    if value in ("E", "S", "EMITTER", "SOURCE"):
        return "Emitter/Source"
    return "Other"


def _diode_role(name: str) -> str:
    value = name.upper().strip()
    if value in ("A", "ANODE", "+", "P"):
        return "Anode"
    if value in ("K", "CATHODE", "-", "N"):
        return "Cathode"
    return "Other"
