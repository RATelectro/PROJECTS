using System;
using System.Collections.Generic;
using System.Globalization;

namespace SerialKeyboardBridge
{
    internal sealed class HidEvent
    {
        internal bool Pressed { get; private set; }
        internal bool Clear { get; private set; }
        internal uint Usage { get; private set; }
        internal uint Modifiers { get; private set; }

        internal static bool TryParse(string line, out HidEvent hidEvent)
        {
            hidEvent = null;
            if (line == null) return false;
            string[] parts = line.Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length != 5 || parts[0] != "EVENT" || parts[1] != "HID") return false;

            bool pressed = false;
            bool clear = false;
            uint usage = 0;
            uint modifiers = 0;
            bool haveType = false;
            bool haveUsage = false;
            bool haveModifiers = false;

            for (int i = 2; i < parts.Length; ++i)
            {
                int separator = parts[i].IndexOf('=');
                if (separator <= 0 || separator == parts[i].Length - 1) return false;
                string name = parts[i].Substring(0, separator);
                string value = parts[i].Substring(separator + 1);
                if (name == "type" && !haveType)
                {
                    if (value == "PRESS") pressed = true;
                    else if (value == "RELEASE") pressed = false;
                    else if (value == "CLEAR") clear = true;
                    else return false;
                    haveType = true;
                }
                else if (name == "usage" && !haveUsage)
                {
                    if (!TryParseByte(value, out usage) || usage > 0xE7) return false;
                    haveUsage = true;
                }
                else if (name == "mods" && !haveModifiers)
                {
                    if (!TryParseByte(value, out modifiers)) return false;
                    haveModifiers = true;
                }
                else
                {
                    return false;
                }
            }

            if (!haveType || !haveUsage || !haveModifiers || (clear && (usage != 0 || modifiers != 0))) return false;
            hidEvent = new HidEvent { Pressed = pressed, Clear = clear, Usage = usage, Modifiers = modifiers };
            return true;
        }

        private static bool TryParseByte(string text, out uint value)
        {
            if (text.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
                return uint.TryParse(text.Substring(2), NumberStyles.AllowHexSpecifier,
                    CultureInfo.InvariantCulture, out value) && value <= 0xFF;
            return uint.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out value) && value <= 0xFF;
        }
    }

    internal struct VirtualKeyChange
    {
        internal readonly ushort Key;
        internal readonly bool Pressed;

        internal VirtualKeyChange(ushort key, bool pressed)
        {
            Key = key;
            Pressed = pressed;
        }

        public override string ToString()
        {
            return string.Format(CultureInfo.InvariantCulture, "key=0x{0:X2} state={1}", Key, Pressed ? "PRESS" : "RELEASE");
        }
    }

    internal static class HidKeyMap
    {
        private static readonly ushort[] ModifierKeys =
        {
            0xA2, 0xA0, 0xA4, 0x5B, 0xA3, 0xA1, 0xA5, 0x5C
        };

        internal static bool IsModifier(uint usage)
        {
            return usage >= 0xE0 && usage <= 0xE7;
        }

        internal static ushort ModifierVirtualKey(uint usage)
        {
            return ModifierKeys[usage - 0xE0];
        }

        internal static ushort ModifierVirtualKeyForBit(uint bit)
        {
            return ModifierKeys[bit];
        }

        internal static bool TryGetVirtualKey(uint usage, out ushort key)
        {
            key = 0;
            if (usage >= 0x04 && usage <= 0x1D)
                key = (ushort)(0x41 + usage - 0x04);
            else if (usage >= 0x1E && usage <= 0x26)
                key = (ushort)(0x31 + usage - 0x1E);
            else if (usage == 0x27)
                key = 0x30;
            else if (usage >= 0x3A && usage <= 0x45)
                key = (ushort)(0x70 + usage - 0x3A);
            else if (usage >= 0x68 && usage <= 0x73)
                key = (ushort)(0x7C + usage - 0x68);
            else if (usage >= 0x59 && usage <= 0x61)
                key = (ushort)(0x61 + usage - 0x59);
            else
            {
                switch (usage)
                {
                    case 0x28: key = 0x0D; break;
                    case 0x29: key = 0x1B; break;
                    case 0x2A: key = 0x08; break;
                    case 0x2B: key = 0x09; break;
                    case 0x2C: key = 0x20; break;
                    case 0x2D: key = 0xBD; break;
                    case 0x2E: key = 0xBB; break;
                    case 0x2F: key = 0xDB; break;
                    case 0x30: key = 0xDD; break;
                    case 0x31: key = 0xDC; break;
                    case 0x33: key = 0xBA; break;
                    case 0x34: key = 0xDE; break;
                    case 0x35: key = 0xC0; break;
                    case 0x36: key = 0xBC; break;
                    case 0x37: key = 0xBE; break;
                    case 0x38: key = 0xBF; break;
                    case 0x39: key = 0x14; break;
                    case 0x46: key = 0x2C; break;
                    case 0x47: key = 0x91; break;
                    case 0x48: key = 0x13; break;
                    case 0x49: key = 0x2D; break;
                    case 0x4A: key = 0x24; break;
                    case 0x4B: key = 0x21; break;
                    case 0x4C: key = 0x2E; break;
                    case 0x4D: key = 0x23; break;
                    case 0x4E: key = 0x22; break;
                    case 0x4F: key = 0x27; break;
                    case 0x50: key = 0x25; break;
                    case 0x51: key = 0x28; break;
                    case 0x52: key = 0x26; break;
                    case 0x53: key = 0x90; break;
                    case 0x54: key = 0x6F; break;
                    case 0x55: key = 0x6A; break;
                    case 0x56: key = 0x6D; break;
                    case 0x57: key = 0x6B; break;
                    case 0x58: key = 0x0D; break;
                    case 0x62: key = 0x60; break;
                    case 0x63: key = 0x6E; break;
                    case 0x64: key = 0xE2; break;
                    case 0x65: key = 0x5D; break;
                    case 0x66: key = 0x5E; break;
                    default: return false;
                }
            }
            return true;
        }
    }

    internal sealed class KeyboardState
    {
        private readonly int[] _usageCounts = new int[256];
        private readonly int[] _modifierCounts = new int[8];

        internal List<VirtualKeyChange> Apply(HidEvent hidEvent)
        {
            if (hidEvent.Clear) return ReleaseAll();
            var changes = new List<VirtualKeyChange>();
            if (hidEvent.Pressed)
            {
                AddModifiers(hidEvent.Modifiers, changes);
                AddUsage(hidEvent.Usage, changes);
            }
            else
            {
                RemoveUsage(hidEvent.Usage, changes);
                RemoveModifiers(hidEvent.Modifiers, changes);
            }
            return changes;
        }

        internal List<VirtualKeyChange> ReleaseAll()
        {
            var changes = new List<VirtualKeyChange>();
            for (uint usage = 0; usage < _usageCounts.Length; ++usage)
            {
                if (_usageCounts[usage] == 0) continue;
                ushort key;
                if (HidKeyMap.TryGetVirtualKey(usage, out key)) changes.Add(new VirtualKeyChange(key, false));
                _usageCounts[usage] = 0;
            }
            for (uint bit = 0; bit < _modifierCounts.Length; ++bit)
            {
                if (_modifierCounts[bit] != 0) changes.Add(new VirtualKeyChange(HidKeyMap.ModifierVirtualKeyForBit(bit), false));
                _modifierCounts[bit] = 0;
            }
            return changes;
        }

        private void AddUsage(uint usage, List<VirtualKeyChange> changes)
        {
            if (usage == 0) return;
            if (HidKeyMap.IsModifier(usage))
            {
                AddModifier((uint)(usage - 0xE0), changes);
                return;
            }
            ushort key;
            if (!HidKeyMap.TryGetVirtualKey(usage, out key)) return;
            if (_usageCounts[usage]++ == 0) changes.Add(new VirtualKeyChange(key, true));
        }

        private void RemoveUsage(uint usage, List<VirtualKeyChange> changes)
        {
            if (usage == 0) return;
            if (HidKeyMap.IsModifier(usage))
            {
                RemoveModifier((uint)(usage - 0xE0), changes);
                return;
            }
            ushort key;
            if (!HidKeyMap.TryGetVirtualKey(usage, out key)) return;
            if (_usageCounts[usage] > 0 && --_usageCounts[usage] == 0)
                changes.Add(new VirtualKeyChange(key, false));
        }

        private void AddModifiers(uint mask, List<VirtualKeyChange> changes)
        {
            for (uint bit = 0; bit < 8; ++bit)
                if ((mask & (1U << (int)bit)) != 0) AddModifier(bit, changes);
        }

        private void RemoveModifiers(uint mask, List<VirtualKeyChange> changes)
        {
            for (uint bit = 0; bit < 8; ++bit)
                if ((mask & (1U << (int)bit)) != 0) RemoveModifier(bit, changes);
        }

        private void AddModifier(uint bit, List<VirtualKeyChange> changes)
        {
            if (_modifierCounts[bit]++ == 0)
                changes.Add(new VirtualKeyChange(HidKeyMap.ModifierVirtualKeyForBit(bit), true));
        }

        private void RemoveModifier(uint bit, List<VirtualKeyChange> changes)
        {
            if (_modifierCounts[bit] > 0 && --_modifierCounts[bit] == 0)
                changes.Add(new VirtualKeyChange(HidKeyMap.ModifierVirtualKeyForBit(bit), false));
        }
    }
}
