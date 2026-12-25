using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;

namespace SerialKeyboardBridge
{
    internal interface IKeyboardSink
    {
        void Send(IList<VirtualKeyChange> changes);
    }

    internal sealed class ConsoleKeyboardSink : IKeyboardSink
    {
        public void Send(IList<VirtualKeyChange> changes)
        {
            foreach (VirtualKeyChange change in changes) Console.WriteLine(change);
        }
    }

    internal sealed class WindowsKeyboardSink : IKeyboardSink
    {
        private const uint InputKeyboard = 1;
        private const uint KeyeventfKeyup = 0x0002;

        public void Send(IList<VirtualKeyChange> changes)
        {
            if (changes == null || changes.Count == 0) return;
            var inputs = new INPUT[changes.Count];
            for (int i = 0; i < changes.Count; ++i)
            {
                inputs[i] = new INPUT
                {
                    type = InputKeyboard,
                    U = new InputUnion
                    {
                        ki = new KEYBDINPUT
                        {
                            wVk = changes[i].Key,
                            wScan = 0,
                            dwFlags = changes[i].Pressed ? 0 : KeyeventfKeyup,
                            time = 0,
                            dwExtraInfo = UIntPtr.Zero
                        }
                    }
                };
            }
            uint sent = SendInput((uint)inputs.Length, inputs, Marshal.SizeOf(typeof(INPUT)));
            if (sent != inputs.Length)
                throw new Win32Exception(Marshal.GetLastWin32Error(), "SendInput could not inject the key event");
        }

        [DllImport("user32.dll", SetLastError = true)]
        private static extern uint SendInput(uint nInputs, INPUT[] pInputs, int cbSize);

        [StructLayout(LayoutKind.Sequential)]
        private struct INPUT
        {
            public uint type;
            public InputUnion U;
        }

        [StructLayout(LayoutKind.Explicit)]
        private struct InputUnion
        {
            [FieldOffset(0)] public MOUSEINPUT mi;
            [FieldOffset(0)] public KEYBDINPUT ki;
            [FieldOffset(0)] public HARDWAREINPUT hi;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct MOUSEINPUT
        {
            public int dx;
            public int dy;
            public uint mouseData;
            public uint dwFlags;
            public uint time;
            public UIntPtr dwExtraInfo;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct KEYBDINPUT
        {
            public ushort wVk;
            public ushort wScan;
            public uint dwFlags;
            public uint time;
            public UIntPtr dwExtraInfo;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct HARDWAREINPUT
        {
            public uint uMsg;
            public ushort wParamL;
            public ushort wParamH;
        }
    }
}
