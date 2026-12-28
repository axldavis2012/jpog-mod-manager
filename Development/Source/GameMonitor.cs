using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Xml.Linq;

namespace JPOGModManager;

// Watches a game folder and reports what Windows and the game's own logs say when it dies.
public sealed class GameMonitor : IDisposable
{
    private static readonly string[] WatchedLogs =
    {
        "JPOGController.log", "JPOGTools.log", "JPOGModMenu.log", "ReShade.log",
        "JPOGMods-report.txt", "ErrorLog.txt", "JPOG.log"
    };

    private static readonly Regex Interesting = new(
        @"(error|fail|exception|crash|missing|invalid|cannot|unable|denied|0x[0-9a-f]{8}|violation|fatal|refus|not found)",
        RegexOptions.IgnoreCase | RegexOptions.Compiled);

    private readonly string _root;
    private readonly Action<string> _emit;
    private readonly CancellationTokenSource _cts = new();
    private readonly Dictionary<string, long> _offsets = new(StringComparer.OrdinalIgnoreCase);
    private readonly HashSet<string> _seenEvents = new(StringComparer.OrdinalIgnoreCase);
    private readonly HashSet<int> _knownPids = new();
    private DateTime _started = DateTime.Now;
    private DateTime _lastStatus = DateTime.Now;
    private bool _firstPoll = true;
    private Task? _loop;
    private int _crashSeen;

    public GameMonitor(string root, Action<string> emit)
    {
        _root = Path.GetFullPath(root);
        _emit = emit;
    }

    public void Start()
    {
        _started = DateTime.Now;
        Write("Watching " + _root);
        Write("Logs: " + string.Join(", ", WatchedLogs.Where(n => File.Exists(Path.Combine(_root, n)))));
        Write(BuildPreflight());
        _loop = Task.Run(() => LoopAsync(_cts.Token));
    }

    public void WatchProcess(Process process) => _ = Task.Run(async () =>
    {
        try
        {
            await process.WaitForExitAsync();
            int code = process.ExitCode;
            Write($"Game process exited with code 0x{(uint)code:X8}{(code == 0 ? " (normal close)" : " (abnormal)")}.");
            ExplainExitCode(code);
            if (code != 0) ScanWindowsEvents(sinceMinutes: 10);
        }
        catch (Exception ex) { Write("Could not read the game's exit code: " + ex.Message); }
    });

    private string BuildPreflight()
    {
        StringBuilder sb = new();
        sb.AppendLine("At watch time:");
        string mods = Path.Combine(_root, "Mods");
        try
        {
            string loadOrder = Path.Combine(mods, "loadorder.txt");
            string disabled = Path.Combine(mods, "disabled.txt");
            if (File.Exists(loadOrder))
            {
                string[] enabled = File.ReadAllLines(loadOrder).Where(x => x.Trim().Length > 0).ToArray();
                sb.AppendLine($"  Enabled packages: {(enabled.Length == 0 ? "none" : string.Join(", ", enabled))}");
            }
            else sb.AppendLine("  No loadorder.txt — the loader would use every non-disabled ZIP alphabetically.");
            if (File.Exists(disabled)) sb.AppendLine("  Disabled list: " + string.Join(", ", File.ReadAllLines(disabled).Where(x => x.Trim().Length > 0)));
        }
        catch (Exception ex) { sb.AppendLine("  Could not read Mods configuration: " + ex.Message); }

        foreach (string dll in new[] { "dinput8.dll", "JPOGModMenu.dll", "JPOGTools.dll", "JPOGNativeHUD.dll", "d3d9.dll" })
            sb.AppendLine($"  {dll}: {(File.Exists(Path.Combine(_root, dll)) ? "present" : "not present")}");
        string report = Path.Combine(_root, "JPOGMods-report.txt");
        if (File.Exists(report))
            try { sb.AppendLine("  Loader report: " + string.Join(" | ", File.ReadAllLines(report).Where(l => l.Trim().Length > 0).Take(3))); } catch { }
        return sb.ToString().TrimEnd();
    }

    private async Task LoopAsync(CancellationToken token)
    {
        while (!token.IsCancellationRequested)
        {
            try { Poll(); } catch (Exception ex) { Write("Watch error: " + ex.Message); }
            try { await Task.Delay(2500, token); } catch (OperationCanceledException) { break; }
        }
    }

    private void Poll()
    {
        CheckProcesses();
        CheckLogs();
        CheckCrashDumps();
        if ((DateTime.Now - _lastStatus).TotalSeconds >= 60)
        {
            _lastStatus = DateTime.Now;
            Write($"…watching: game {(AnyGameRunning() ? "running" : "not running")}; crash reports found: {_crashSeen}.");
        }
    }

    private bool AnyGameRunning() => _knownPids.Count > 0;

    private void CheckProcesses()
    {
        foreach (Process process in Process.GetProcessesByName("SimJP"))
        {
            try
            {
                string? dir = process.MainModule?.FileName is string file ? Path.GetDirectoryName(file) : null;
                if (dir is null || !string.Equals(dir.TrimEnd('\\'), _root.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) continue;
                if (_knownPids.Add(process.Id))
                    Write(_firstPoll ? $"Game already running: SimJP.exe (PID {process.Id})." : $"Game started: SimJP.exe (PID {process.Id}).");
            }
            catch (System.ComponentModel.Win32Exception) { }
            finally { process.Dispose(); }
        }
        _firstPoll = false;
        List<int> gone = _knownPids.Where(pid => !ProcessExists(pid)).ToList();
        foreach (int pid in gone)
        {
            _knownPids.Remove(pid);
            Write($"Game process PID {pid} ended. Reading Windows crash records…");
            ScanWindowsEvents(sinceMinutes: 5);
        }
    }

    private static bool ProcessExists(int pid)
    {
        try { using Process p = Process.GetProcessById(pid); return !p.HasExited; }
        catch (ArgumentException) { return false; }
    }

    private void CheckLogs()
    {
        foreach (string name in WatchedLogs)
        {
            string path = Path.Combine(_root, name);
            if (!File.Exists(path)) continue;
            long length;
            try { length = new FileInfo(path).Length; } catch { continue; }
            long offset = _offsets.TryGetValue(name, out long current) ? current : Math.Max(0, length - 4096);
            if (length < offset) offset = 0;
            if (length == offset) continue;
            string text;
            try
            {
                using FileStream stream = new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                stream.Seek(offset, SeekOrigin.Begin);
                using StreamReader reader = new(stream);
                text = reader.ReadToEnd();
            }
            catch (Exception ex) { Write($"Could not read {name}: {ex.Message}"); continue; }
            _offsets[name] = length;
            List<string> lines = text.Split('\n').Select(l => l.TrimEnd('\r')).Where(l => l.Trim().Length > 0).ToList();
            List<string> important = lines
                .Where(l => !l.Contains("Undo invalidated", StringComparison.OrdinalIgnoreCase))
                .Where(l => Interesting.IsMatch(l) || l.Contains("initialized", StringComparison.OrdinalIgnoreCase))
                .TakeLast(12).ToList();
            foreach (string line in important) Write($"[{name}] {Clip(line)}");
        }
    }

    private void CheckCrashDumps()
    {
        string dumps = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CrashDumps");
        if (!Directory.Exists(dumps)) return;
        foreach (string file in Directory.GetFiles(dumps, "SimJP*.dmp"))
        {
            if (new FileInfo(file).LastWriteTime < _started) continue;
            if (!_seenEvents.Add("dmp:" + file)) continue;
            _crashSeen++;
            Write("Windows wrote a crash dump: " + file);
        }
    }

    private void ScanWindowsEvents(int sinceMinutes)
    {
        string xml;
        try { xml = QueryApplicationLog(sinceMinutes); }
        catch (Exception ex) { Write("Could not read the Windows event log (" + ex.Message + "). Run the manager as administrator to see system crash entries."); return; }
        foreach (EventEntry entry in ParseEvents(xml))
        {
            if (!entry.Text.Contains("SimJP", StringComparison.OrdinalIgnoreCase)) continue;
            if (!_seenEvents.Add("evt:" + entry.Id)) continue;
            _crashSeen++;
            Write($"Windows event: {entry.Provider} id {entry.Id} at {entry.Time}");
            Write("  " + Clip(entry.Text, 500));
            foreach (string hint in Explain(entry.Text)) Write("  → " + hint);
        }
    }

    private void ExplainExitCode(int code)
    {
        uint u = unchecked((uint)code);
        switch (u)
        {
            case 0xC0000005: Write("0xC0000005 = access violation: the game read or wrote memory it does not own. Usually a mod asset or a DLL that does not match the exe."); break;
            case 0xC0000135: Write("0xC0000135 = a required DLL was not found next to SimJP.exe."); break;
            case 0xC000007B: Write("0xC000007B = bad image / wrong DLL version loaded."); break;
            case 0xC0000142: Write("0xC0000142 = DLL initialization failed (often dinput8.dll / d3d9.dll / ReShade)."); break;
            case 0xC0000409: Write("0xC0000409 = stack buffer overrun / fast fail."); break;
            case 0xE06D7363: Write("0xE06D7363 = an unhandled C++ exception was thrown."); break;
            case 0xC000001D: Write("0xC000001D = illegal instruction — the exe or a DLL does not match this CPU."); break;
        }
    }

    private static IEnumerable<string> Explain(string text)
    {
        string t = text.ToLowerInvariant();
        if (t.Contains("0xc0000005") || t.Contains("access violation"))
            yield return "Access violation: an enabled mod asset or a mismatched DLL is the usual cause. Turn mods off one at a time (Mods list checkboxes) and relaunch.";
        if (t.Contains("0xc0000135") || t.Contains("0xc000007b"))
            yield return "Missing or wrong-version DLL. Re-run Install / Update Controller + HUD, and check ReShade/d3d9 files.";
        if (t.Contains("0xc0000142"))
            yield return "A DLL failed to initialise. Most often dinput8.dll, d3d9.dll (ReShade) or an antivirus block.";
        if (t.Contains("stack overflow"))
            yield return "Stack overflow inside the game or a hook.";
        if (t.Contains("outofmemory") || t.Contains("out of memory"))
            yield return "Out of memory: try fewer mods at once and a smaller park.";
        if (t.Contains("daynight") || t.Contains("day-night") || t.Contains("shadows"))
            yield return "The crash names a shader/day-night addon. Disable that package before launching.";
        if (t.Contains("reshade") || t.Contains("d3d9"))
            yield return "ReShade/d3d9 is named. Try launching once without ReShade to confirm.";
        if (t.Contains("dinput8") || t.Contains("jpogcontroller"))
            yield return "The controller hook (dinput8.dll) is named. Re-install the gameplay features, then confirm with a clean launch.";
        if (t.Contains("system.io") || t.Contains("filenotfound") || t.Contains("directorynotfound"))
            yield return "A file was missing at runtime. Check that the mod's Data/ files exist and that Data\\DinoList.ini is intact.";
    }

    private static string Clip(string text, int max = 220) =>
        text.Length <= max ? text : text[..max] + "…";

    // ---- Windows Application log via wevtutil (no extra dependency, no admin needed for Application) ----

    private static string QueryApplicationLog(int minutes)
    {
        var psi = new ProcessStartInfo("wevtutil")
        {
            Arguments = "qe Application /q:\"*[System[TimeCreated[timediff(@SystemTime) <= " + (minutes * 60000) + "]]]\" /f:xml /c:80",
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
            CreateNoWindow = true
        };
        using Process process = Process.Start(psi) ?? throw new IOException("wevtutil not available.");
        string stdout = process.StandardOutput.ReadToEnd();
        string stderr = process.StandardError.ReadToEnd();
        process.WaitForExit(15000);
        if (stdout.Trim().Length == 0) throw new IOException(stderr.Trim().Length > 0 ? stderr.Trim() : "empty event log response");
        return stdout;
    }

    private static IEnumerable<EventEntry> ParseEvents(string xml)
    {
        XDocument doc;
        try
        {
            string stripped = Regex.Replace(xml, @"<\?xml[^>]*\?>", "");
            doc = XDocument.Parse("<Events>" + stripped + "</Events>");
        }
        catch { yield break; }

        foreach (XElement ev in doc.Descendants().Where(e => e.Name.LocalName == "Event"))
        {
            string provider = ev.Descendants().FirstOrDefault(e => e.Name.LocalName == "Provider")?.Attribute("Name")?.Value ?? "?";
            string id = ev.Descendants().FirstOrDefault(e => e.Name.LocalName == "EventID")?.Value ?? "?";
            string time = ev.Descendants().FirstOrDefault(e => e.Name.LocalName == "TimeCreated")?.Attribute("SystemTime")?.Value ?? "";
            IEnumerable<string> data = ev.Descendants().Where(e => e.Name.LocalName == "Data").Select(e => e.Value).Where(v => v.Trim().Length > 0);
            string message = ev.Descendants().FirstOrDefault(e => e.Name.LocalName == "Message")?.Value ?? "";
            string text = (string.Join(" | ", data) + " | " + message).Trim(' ', '|');
            if (text.Length == 0) continue;
            yield return new EventEntry(provider, id, time, text);
        }
    }

    private void Write(string message) => _emit(DateTime.Now.ToString("HH:mm:ss") + "  " + message);

    public void Dispose()
    {
        try { _cts.Cancel(); } catch { }
        try { _loop?.Wait(1500); } catch { }
        _cts.Dispose();
    }

    private sealed record EventEntry(string Provider, string Id, string Time, string Text);
}
