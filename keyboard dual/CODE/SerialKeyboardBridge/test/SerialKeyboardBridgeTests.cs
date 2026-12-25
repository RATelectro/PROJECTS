using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

namespace SerialKeyboardBridge
{
    internal static class SerialKeyboardBridgeTests
    {
        [STAThread]
        private static int Main(string[] args)
        {
            try
            {
                TestParsing();
                TestMapping();
                TestKeyboardState();
                bool inputTest = args.Length == 1 && args[0] == "--input-test";
                if (inputTest) TestWindowsInput();
                Console.WriteLine(inputTest
                    ? "All parser, mapping, state, and Win32 SendInput tests passed"
                    : "All parser, mapping, and keyboard-state tests passed");
                return 0;
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine("TEST FAILED: " + ex.Message);
                return 1;
            }
        }

        private static void TestParsing()
        {
            HidEvent hidEvent;
            Assert(HidEvent.TryParse("EVENT HID type=PRESS usage=0x04 mods=0x01", out hidEvent), "hex press parses");
            Assert(hidEvent.Pressed && hidEvent.Usage == 4 && hidEvent.Modifiers == 1, "press fields");
            Assert(HidEvent.TryParse("EVENT HID type=RELEASE usage=4 mods=0", out hidEvent), "decimal release parses");
            Assert(!hidEvent.Pressed && hidEvent.Usage == 4 && hidEvent.Modifiers == 0, "release fields");
            Assert(HidEvent.TryParse("EVENT HID type=CLEAR usage=0x00 mods=0x00", out hidEvent), "clear parses");
            Assert(hidEvent.Clear && !hidEvent.Pressed, "clear fields");
            Assert(!HidEvent.TryParse("EVENT HID type=CLEAR usage=0x04 mods=0x00", out hidEvent), "clear with a usage rejected");
            Assert(!HidEvent.TryParse("EVENT KEY type=PRESS usage=0x04 mods=0x01", out hidEvent), "wrong event rejected");
            Assert(!HidEvent.TryParse("EVENT HID type=HOLD usage=0x04 mods=0x01", out hidEvent), "hold rejected");
            Assert(!HidEvent.TryParse("EVENT HID type=PRESS usage=0x100 mods=0x01", out hidEvent), "large usage rejected");
            Assert(!HidEvent.TryParse("EVENT HID type=PRESS usage=0x04", out hidEvent), "missing modifiers rejected");
            Assert(!HidEvent.TryParse("EVENT HID type=PRESS usage=0x04 mods=0x00 usage=0x05", out hidEvent), "duplicate field rejected");
        }

        private static void TestMapping()
        {
            ushort key;
            Assert(HidKeyMap.TryGetVirtualKey(0x04, out key) && key == 0x41, "HID A mapping");
            Assert(HidKeyMap.TryGetVirtualKey(0x1E, out key) && key == 0x31, "HID 1 mapping");
            Assert(HidKeyMap.TryGetVirtualKey(0x27, out key) && key == 0x30, "HID 0 mapping");
            Assert(HidKeyMap.TryGetVirtualKey(0x45, out key) && key == 0x7B, "HID F12 mapping");
            Assert(HidKeyMap.TryGetVirtualKey(0x73, out key) && key == 0x87, "HID F24 mapping");
            Assert(HidKeyMap.TryGetVirtualKey(0x62, out key) && key == 0x60, "HID keypad 0 mapping");
            Assert(HidKeyMap.TryGetVirtualKey(0x65, out key) && key == 0x5D, "HID application mapping");
            Assert(HidKeyMap.IsModifier(0xE0) && HidKeyMap.ModifierVirtualKey(0xE0) == 0xA2, "left control mapping");
            Assert(HidKeyMap.IsModifier(0xE5) && HidKeyMap.ModifierVirtualKey(0xE5) == 0xA1, "right shift mapping");
            Assert(!HidKeyMap.TryGetVirtualKey(0, out key), "empty usage has no key");
        }

        private static void TestKeyboardState()
        {
            var state = new KeyboardState();
            var changes = state.Apply(Event("EVENT HID type=PRESS usage=0x04 mods=0x01"));
            ExpectChanges(changes, 0xA2, true, 0x41, true);

            changes = state.Apply(Event("EVENT HID type=PRESS usage=0x05 mods=0x01"));
            ExpectChanges(changes, 0x42, true);

            changes = state.Apply(Event("EVENT HID type=RELEASE usage=0x04 mods=0x01"));
            ExpectChanges(changes, 0x41, false);

            changes = state.Apply(Event("EVENT HID type=PRESS usage=0xE0 mods=0x00"));
            Assert(changes.Count == 0, "shared control remains pressed");

            changes = state.Apply(Event("EVENT HID type=RELEASE usage=0xE0 mods=0x00"));
            Assert(changes.Count == 0, "shared control release remains referenced");

            changes = state.Apply(Event("EVENT HID type=RELEASE usage=0x05 mods=0x01"));
            ExpectChanges(changes, 0x42, false, 0xA2, false);
            Assert(state.ReleaseAll().Count == 0, "state is empty after chord releases");

            state.Apply(Event("EVENT HID type=PRESS usage=0x04 mods=0x00"));
            changes = state.Apply(Event("EVENT HID type=PRESS usage=0x04 mods=0x00"));
            Assert(changes.Count == 0, "duplicate usage press is idempotent");
            changes = state.Apply(Event("EVENT HID type=RELEASE usage=0x04 mods=0x00"));
            Assert(changes.Count == 0, "first duplicate release keeps usage active");
            changes = state.Apply(Event("EVENT HID type=RELEASE usage=0x04 mods=0x00"));
            ExpectChanges(changes, 0x41, false);

            state.Apply(Event("EVENT HID type=PRESS usage=0x04 mods=0x02"));
            changes = state.Apply(Event("EVENT HID type=CLEAR usage=0x00 mods=0x00"));
            ExpectChanges(changes, 0x41, false, 0xA0, false);
            Assert(state.ReleaseAll().Count == 0, "clear empties keyboard state");
        }

        [DllImport("user32.dll")]
        private static extern bool SetForegroundWindow(IntPtr hWnd);

        [DllImport("user32.dll")]
        private static extern IntPtr GetForegroundWindow();

        private static void TestWindowsInput()
        {
            var received = new List<KeyValuePair<Keys, bool>>();
            using (var form = new Form())
            {
                form.Text = "SerialKeyboardBridge input self-test";
                form.Width = 360;
                form.Height = 100;
                form.KeyPreview = true;
                form.TopMost = true;
                form.ShowInTaskbar = false;
                form.KeyDown += delegate(object sender, KeyEventArgs e) { received.Add(new KeyValuePair<Keys, bool>(e.KeyCode, true)); };
                form.KeyUp += delegate(object sender, KeyEventArgs e) { received.Add(new KeyValuePair<Keys, bool>(e.KeyCode, false)); };
                form.Show();
                form.Activate();
                bool foreground = SetForegroundWindow(form.Handle);
                Pump(100);
                Console.WriteLine("Input test foreground requested=" + foreground + " actual=" +
                    (GetForegroundWindow() == form.Handle) + " active=" + (Form.ActiveForm == form));

                var sink = new WindowsKeyboardSink();
                sink.Send(new[] { new VirtualKeyChange(0x87, true), new VirtualKeyChange(0x87, false) });
                Pump(250);
                form.Close();
            }

            foreach (var message in received)
                Console.WriteLine("Input test message: " + message.Key + " " + (message.Value ? "PRESS" : "RELEASE"));
            int press = received.FindIndex(message => message.Key == Keys.F24 && message.Value);
            int release = received.FindIndex(message => message.Key == Keys.F24 && !message.Value);
            Assert(press >= 0, "SendInput F24 key down was not received");
            Assert(release > press, "SendInput F24 key up was not received after the key down");
        }

        private static void Pump(int durationMs)
        {
            DateTime deadline = DateTime.UtcNow.AddMilliseconds(durationMs);
            while (DateTime.UtcNow < deadline)
            {
                Application.DoEvents();
                Thread.Sleep(10);
            }
        }

        private static HidEvent Event(string line)
        {
            HidEvent hidEvent;
            if (!HidEvent.TryParse(line, out hidEvent)) throw new InvalidOperationException("Bad test event: " + line);
            return hidEvent;
        }

        private static void ExpectChanges(List<VirtualKeyChange> changes, params object[] expected)
        {
            Assert(changes.Count * 2 == expected.Length, "unexpected key-change count");
            for (int i = 0; i < changes.Count; ++i)
            {
                Assert(changes[i].Key == Convert.ToUInt16(expected[i * 2]), "unexpected virtual key at index " + i);
                Assert(changes[i].Pressed == Convert.ToBoolean(expected[i * 2 + 1]), "unexpected key state at index " + i);
            }
        }

        private static void Assert(bool condition, string message)
        {
            if (!condition) throw new InvalidOperationException(message);
        }
    }
}
