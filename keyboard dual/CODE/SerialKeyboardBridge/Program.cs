using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Ports;
using System.Linq;

namespace SerialKeyboardBridge
{
    internal static class Program
    {
        private static volatile bool _cancelRequested;

        private static int Main(string[] args)
        {
            try
            {
                Options options = Options.Parse(args);
                if (options.ShowHelp)
                {
                    PrintUsage();
                    return 0;
                }
                if (options.ListPorts)
                {
                    ListPorts();
                    return 0;
                }
                if (options.PortName == null && options.ReplayPath == null)
                {
                    PrintUsage();
                    return 2;
                }

                IKeyboardSink sink = options.DryRun
                    ? (IKeyboardSink)new ConsoleKeyboardSink()
                    : new WindowsKeyboardSink();
                if (options.ReplayPath != null) return RunReplay(options.ReplayPath, sink);
                return RunSerial(options.PortName, options.BaudRate, sink);
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine("SerialKeyboardBridge: " + ex.Message);
                return 1;
            }
        }

        private static int RunReplay(string path, IKeyboardSink sink)
        {
            var state = new KeyboardState();
            int count;
            if (path == "-")
            {
                count = ProcessLines(Console.In, state, sink);
            }
            else
            {
                using (var reader = new StreamReader(path)) count = ProcessLines(reader, state, sink);
            }
            sink.Send(state.ReleaseAll());
            Console.WriteLine("Processed " + count + " HID events");
            return 0;
        }

        private static int RunSerial(string portName, int baudRate, IKeyboardSink sink)
        {
            _cancelRequested = false;
            Console.CancelKeyPress += delegate(object sender, ConsoleCancelEventArgs e)
            {
                e.Cancel = true;
                _cancelRequested = true;
            };

            using (var port = new SerialPort(portName, baudRate))
            {
                port.NewLine = "\n";
                port.ReadTimeout = 250;
                port.WriteTimeout = 1000;
                port.Open();
                try
                {
                    port.DiscardInBuffer();
                    WaitForReply(port, "PING", "OK PING", 10000);
                    WaitForReply(port, "EVENTS ON", "OK EVENTS enabled=1", 5000);
                    Console.WriteLine("Bridging " + portName + " to Windows keyboard input. Press Ctrl+C to stop.");
                    Console.WriteLine("Disable the keyboard's BLE HID connection to avoid duplicate input.");
                    var state = new KeyboardState();
                    try
                    {
                        while (!_cancelRequested)
                        {
                            try
                            {
                                ProcessLine(port.ReadLine(), state, sink);
                            }
                            catch (TimeoutException)
                            {
                            }
                        }
                    }
                    finally
                    {
                        try { port.Write("EVENTS OFF\n"); }
                        catch (Exception ex) { Console.Error.WriteLine("Could not disable firmware events: " + ex.Message); }
                        sink.Send(state.ReleaseAll());
                    }
                }
                finally
                {
                    if (port.IsOpen) port.Close();
                }
            }
            return 0;
        }

        private static void WaitForReply(SerialPort port, string command, string expected, int timeoutMs)
        {
            DateTime deadline = DateTime.UtcNow.AddMilliseconds(timeoutMs);
            DateTime nextSend = DateTime.MinValue;
            while (DateTime.UtcNow < deadline)
            {
                if (DateTime.UtcNow >= nextSend)
                {
                    port.Write(command + "\n");
                    nextSend = DateTime.UtcNow.AddMilliseconds(700);
                }
                try
                {
                    string line = port.ReadLine().Trim();
                    if (line == expected) return;
                    if (line.StartsWith("ERR ", StringComparison.Ordinal))
                        throw new InvalidOperationException(line);
                }
                catch (TimeoutException)
                {
                }
            }
            throw new TimeoutException("Timed out waiting for " + expected);
        }

        private static int ProcessLines(TextReader reader, KeyboardState state, IKeyboardSink sink)
        {
            int count = 0;
            string line;
            while ((line = reader.ReadLine()) != null)
                if (ProcessLine(line, state, sink)) ++count;
            return count;
        }

        private static bool ProcessLine(string line, KeyboardState state, IKeyboardSink sink)
        {
            HidEvent hidEvent;
            if (HidEvent.TryParse(line, out hidEvent))
            {
                List<VirtualKeyChange> changes = state.Apply(hidEvent);
                if (changes.Count != 0) sink.Send(changes);
                return true;
            }
            if (line != null && line.StartsWith("EVENT HID ", StringComparison.Ordinal))
                Console.Error.WriteLine("Ignored malformed HID event: " + line);
            return false;
        }

        private static void ListPorts()
        {
            string[] ports = SerialPort.GetPortNames().OrderBy(name => name).ToArray();
            if (ports.Length == 0)
            {
                Console.WriteLine("No serial ports found");
                return;
            }
            foreach (string port in ports) Console.WriteLine(port);
        }

        private static void PrintUsage()
        {
            Console.WriteLine("SerialKeyboardBridge - ESP32-C3 CDC HID events to Windows keyboard input");
            Console.WriteLine();
            Console.WriteLine("  SerialKeyboardBridge.exe --list");
            Console.WriteLine("  SerialKeyboardBridge.exe --port COM5 [--dry-run]");
            Console.WriteLine("  SerialKeyboardBridge.exe --replay events.log [--dry-run]");
            Console.WriteLine("  SerialKeyboardBridge.exe --replay - [--dry-run]  (read standard input)");
            Console.WriteLine();
            Console.WriteLine("Use --dry-run to print key changes instead of injecting them.");
            Console.WriteLine("This app uses Win32 SendInput; it does not create a USB HID device.");
        }

        private sealed class Options
        {
            internal string PortName;
            internal int BaudRate = 115200;
            internal string ReplayPath;
            internal bool DryRun;
            internal bool ListPorts;
            internal bool ShowHelp;

            internal static Options Parse(string[] args)
            {
                var options = new Options();
                for (int i = 0; i < args.Length; ++i)
                {
                    switch (args[i])
                    {
                        case "--port":
                            options.PortName = RequireValue(args, ref i, "--port");
                            break;
                        case "--baud":
                            int baud;
                            if (!int.TryParse(RequireValue(args, ref i, "--baud"), out baud) || baud <= 0)
                                throw new ArgumentException("Invalid --baud value");
                            options.BaudRate = baud;
                            break;
                        case "--replay":
                            options.ReplayPath = RequireValue(args, ref i, "--replay");
                            break;
                        case "--dry-run":
                            options.DryRun = true;
                            break;
                        case "--list":
                            options.ListPorts = true;
                            break;
                        case "--help":
                        case "-h":
                        case "/?":
                            options.ShowHelp = true;
                            break;
                        default:
                            throw new ArgumentException("Unknown option: " + args[i]);
                    }
                }
                if (options.PortName != null && options.ReplayPath != null)
                    throw new ArgumentException("Use either --port or --replay, not both");
                return options;
            }

            private static string RequireValue(string[] args, ref int index, string option)
            {
                if (index + 1 >= args.Length) throw new ArgumentException(option + " requires a value");
                return args[++index];
            }
        }
    }
}
