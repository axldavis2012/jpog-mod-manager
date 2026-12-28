using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace JPOGModManager;

public sealed class ManagerService
{
    public string DataRoot => Path.Combine(AppContext.BaseDirectory, "Data");
    public string ProfilesRoot => Path.Combine(DataRoot, "Profiles");
    public string BackupRoot => Path.Combine(DataRoot, "Backups");
    private string SettingsPath => Path.Combine(DataRoot, "Settings.json");
    private static readonly JsonSerializerOptions JsonOptions = new() { WriteIndented = true };

    public ManagerService()
    {
        Directory.CreateDirectory(DataRoot);
        Directory.CreateDirectory(ProfilesRoot);
        Directory.CreateDirectory(BackupRoot);
    }

    public AppSettings LoadSettings()
    {
        try { return File.Exists(SettingsPath) ? JsonSerializer.Deserialize<AppSettings>(File.ReadAllText(SettingsPath)) ?? new() : new(); }
        catch { return new(); }
    }

    public void SaveSettings(AppSettings settings) => File.WriteAllText(SettingsPath, JsonSerializer.Serialize(settings, JsonOptions));

    public static bool IsGameRoot(string? path) =>
        !string.IsNullOrWhiteSpace(path) && Directory.Exists(path) && File.Exists(Path.Combine(path, "SimJP.exe"));

    public static string ResolveLauncher(string path) => GameIntegration.Detect(path).Launcher;
    public static string ModsFolder(string root) => Path.Combine(root, "Mods");
    private static string Clean(string? text) => string.IsNullOrWhiteSpace(text) ? "" : Path.GetFullPath(text.Trim().Trim('"', ' '));

    // ---------- launching ----------

    public Process LaunchGame(string root, bool hammond)
    {
        if (!IsGameRoot(root)) throw new IOException("Choose a folder containing SimJP.exe first.");
        // Launching while that same folder is already running just refocuses the
        // old game, so new mod files never load. Say so instead of silently
        // opening the previous instance.
        if (IsGameRunning(root))
            throw new IOException($"{Path.GetFileName(root)} is already running. Close that game window first, then launch again so the current files load.");
        string gameExe = GameIntegration.Detect(root, featuresOnly: hammond).Launcher;
        return Process.Start(new ProcessStartInfo(gameExe) { WorkingDirectory = root, UseShellExecute = true })
            ?? throw new IOException("Windows could not start the game.");
    }

    public Process Launch(string root) => LaunchGame(root, hammond: false);
    public Process LaunchHammondDream(string root) => LaunchGame(root, hammond: true);

    public Process RunHammondSetup(string root)
    {
        string setup = Path.Combine(root, "Setup", "Setup.exe");
        if (!File.Exists(setup)) throw new FileNotFoundException("Setup\\Setup.exe was not found in this game folder.");
        return Process.Start(new ProcessStartInfo(setup) { WorkingDirectory = Path.GetDirectoryName(setup)!, UseShellExecute = true })
            ?? throw new IOException("Windows could not open Setup.");
    }

    public static bool IsGameRunning(string root)
    {
        string expected = Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
        foreach (Process process in Process.GetProcessesByName("SimJP"))
        {
            try { if (process.MainModule?.FileName is string file && file.StartsWith(expected, StringComparison.OrdinalIgnoreCase)) return true; }
            catch (System.ComponentModel.Win32Exception) { }
            finally { process.Dispose(); }
        }
        return false;
    }

    private static void EnsureGameNotRunning(string root)
    {
        if (IsGameRunning(root)) throw new IOException("Close the game in that folder before changing its files.");
    }

    // ---------- explorer helpers ----------

    public static void ShowInExplorer(string path)
    {
        if (string.IsNullOrWhiteSpace(path)) throw new IOException("Nothing selected.");
        if (File.Exists(path))
            Process.Start(new ProcessStartInfo("explorer.exe", "/select,\"" + path + "\"") { UseShellExecute = true });
        else if (Directory.Exists(path))
            Process.Start(new ProcessStartInfo("explorer.exe", "\"" + path + "\"") { UseShellExecute = true });
        else throw new FileNotFoundException("That item no longer exists:\n" + path);
    }

    // ---------- Original JPOG packages ----------

    public List<ModPackage> ScanOriginalPackages(string root)
    {
        string folder = ModsFolder(root);
        if (!Directory.Exists(folder)) return new();

        HashSet<string> disabled = new(StringComparer.OrdinalIgnoreCase);
        string disabledFile = Path.Combine(folder, "disabled.txt");
        if (File.Exists(disabledFile))
            foreach (string line in File.ReadAllLines(disabledFile))
                if (!string.IsNullOrWhiteSpace(line)) disabled.Add(line.Trim());

        List<string> names = Directory.GetFiles(folder, "*.*", SearchOption.TopDirectoryOnly)
            .Select(Path.GetFileName).Where(n => n is not null).Cast<string>()
            .Where(n => n.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)
                     || n.EndsWith(".zip.disabled", StringComparison.OrdinalIgnoreCase)
                     || n.EndsWith(".rar", StringComparison.OrdinalIgnoreCase)
                     || n.EndsWith(".7z", StringComparison.OrdinalIgnoreCase))
            .OrderBy(n => n, StringComparer.OrdinalIgnoreCase).ToList();

        string orderFile = Path.Combine(folder, "loadorder.txt");
        List<string> order = File.Exists(orderFile)
            ? File.ReadAllLines(orderFile).Select(x => x.Trim()).Where(x => x.Length > 0 && !x.StartsWith('#')).ToList()
            : names.ToList();

        List<string> ordered = order.Where(n => names.Contains(n, StringComparer.OrdinalIgnoreCase)).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        ordered.AddRange(names.Where(n => !ordered.Contains(n, StringComparer.OrdinalIgnoreCase)));

        var result = new List<ModPackage>();
        foreach (string name in ordered)
        {
            string path = Path.Combine(folder, name);
            FileInfo info = new(path);
            bool isZip = name.EndsWith(".zip", StringComparison.OrdinalIgnoreCase);
            bool suffixDisabled = name.EndsWith(".zip.disabled", StringComparison.OrdinalIgnoreCase);
            string note = isZip ? (order.Contains(name, StringComparer.OrdinalIgnoreCase) ? "In load order" : "Not in load order yet")
                : suffixDisabled ? "Renamed '.zip.disabled' — the loader ignores it."
                : "The loader only reads .zip with Data/ at the archive root. Extract or repack this file.";
            result.Add(new ModPackage
            {
                FileName = name,
                FullPath = path,
                SizeBytes = info.Exists ? info.Length : 0,
                Modified = info.Exists ? info.LastWriteTime : default,
                IsZip = isZip && !suffixDisabled,
                Note = note,
                Enabled = isZip && !suffixDisabled && !disabled.Contains(name)
            });
        }
        return result;
    }

    // Persist the current check state and ordering so toggling in the list actually changes what the loader loads.
    public void SaveModState(string root, IEnumerable<ModPackage> ordered)
    {
        string folder = ModsFolder(root);
        Directory.CreateDirectory(folder);
        List<ModPackage> list = ordered.ToList();
        List<string> enabled = list.Where(x => x.Enabled && x.IsZip).Select(x => x.FileName).ToList();
        List<string> disabled = list.Where(x => !x.Enabled || !x.IsZip).Select(x => x.FileName).ToList();
        BackupLoaderConfig(root);
        File.WriteAllLines(Path.Combine(folder, "loadorder.txt"), enabled);
        File.WriteAllLines(Path.Combine(folder, "disabled.txt"), disabled);
    }

    private void BackupLoaderConfig(string root)
    {
        string folder = ModsFolder(root);
        string backup = Path.Combine(BackupRoot, "LoaderConfig-" + DateTime.Now.ToString("yyyyMMdd-HHmmss-fff"));
        Directory.CreateDirectory(backup);
        foreach (string name in new[] { "loadorder.txt", "disabled.txt" })
        {
            string source = Path.Combine(folder, name);
            if (File.Exists(source)) File.Copy(source, Path.Combine(backup, name), true);
        }
    }

    public string ImportZip(string root, string source)
    {
        if (!File.Exists(source) || !Path.GetExtension(source).Equals(".zip", StringComparison.OrdinalIgnoreCase))
            throw new IOException("Choose a .zip mod archive.");
        using (ZipArchive archive = ZipFile.OpenRead(source))
        {
            bool hasData = false;
            foreach (ZipArchiveEntry entry in archive.Entries)
            {
                string name = entry.FullName.Replace('\\', '/');
                if (name.StartsWith('/') || name.Contains(':') || name.Split('/').Any(part => part == ".."))
                    throw new IOException("The archive contains an unsafe file path.");
                if (!name.EndsWith('/') && name.StartsWith("Data/", StringComparison.OrdinalIgnoreCase)) hasData = true;
            }
            if (!hasData) throw new IOException("This loader expects game files directly under Data/ at the ZIP root. This archive has no root Data/ folder. Repack it so Data/ is at the top level.");
        }
        string folder = ModsFolder(root);
        Directory.CreateDirectory(folder);
        string destination = Path.Combine(folder, Path.GetFileName(source));
        if (File.Exists(destination)) throw new IOException("A ZIP with that name already exists in Mods. Rename the new archive first; the manager will not overwrite it.");
        File.Copy(source, destination);
        BackupLoaderConfig(root);
        string disabledFile = Path.Combine(folder, "disabled.txt");
        List<string> disabled = File.Exists(disabledFile) ? File.ReadAllLines(disabledFile).Select(x => x.Trim()).Where(x => x.Length > 0).ToList() : new();
        if (!disabled.Contains(Path.GetFileName(destination), StringComparer.OrdinalIgnoreCase)) disabled.Add(Path.GetFileName(destination));
        File.WriteAllLines(disabledFile, disabled);
        return destination;
    }

    // Adds many selected files at once. Non-ZIP archives are reported, never silently copied.
    public ImportResult AddMods(string root, IEnumerable<string> sources)
    {
        ImportResult result = new();
        string folder = ModsFolder(root);
        Directory.CreateDirectory(folder);
        foreach (string source in sources)
        {
            string name = Path.GetFileName(source);
            if (!File.Exists(source)) { result.Rejected.Add(name + " (missing)"); continue; }
            if (!source.EndsWith(".zip", StringComparison.OrdinalIgnoreCase))
            {
                result.NotZip.Add(name);
                continue;
            }
            try
            {
                string destination = Path.Combine(folder, name);
                if (File.Exists(destination)) { result.Duplicates.Add(name); continue; }
                ImportZip(root, source);
                result.Added.Add(name);
            }
            catch (Exception ex) when (ex is IOException or InvalidDataException or UnauthorizedAccessException)
            {
                result.Rejected.Add(name + " — " + ex.Message);
            }
        }
        return result;
    }

    // ---------- Hammond's Dream / Legacy Dream versions ----------

    // A Legacy Dream package root holds one folder per playable instance (base game, sandbox, challenge, DLCs).
    public static string FindPackageRoot(string path)
    {
        string full = Clean(path);
        if (full.Length == 0) return "";
        if (IsGameRoot(full)) return Directory.GetParent(full)?.FullName ?? full;
        return full;
    }

    public List<GameVersion> FindVersions(string path)
    {
        List<GameVersion> versions = new();
        string root = FindPackageRoot(path);
        if (root.Length == 0 || !Directory.Exists(root)) return versions;

        IEnumerable<string> candidates = Directory.GetDirectories(root).Append(root);
        foreach (string dir in candidates.OrderBy(d => d, StringComparer.OrdinalIgnoreCase))
        {
            if (!IsGameRoot(dir)) continue;
            string name = string.Equals(dir, root, StringComparison.OrdinalIgnoreCase) ? "This package folder" : Path.GetFileName(dir);
            if (name.StartsWith("JPOG", StringComparison.OrdinalIgnoreCase) && !name.Contains("TLD", StringComparison.OrdinalIgnoreCase))
                name = "Original JPOG (base)";

            string data = Path.Combine(dir, "Data");
            string dino = Path.Combine(data, "DinoList.ini");
            int dinoCount = File.Exists(dino) ? CountDinosaurEntries(dino) : 0;
            string mods = ModsFolder(dir);
            int zips = Directory.Exists(mods) ? Directory.GetFiles(mods, "*.zip", SearchOption.AllDirectories).Length : 0;
            versions.Add(new GameVersion
            {
                Folder = dir,
                Name = name,
                Kind = DescribeVersion(name),
                DinoEntries = dinoCount,
                ZipCount = zips
            });
        }
        return versions;
    }

    private static string DescribeVersion(string folder)
    {
        string n = folder.ToLowerInvariant();
        if (n.Contains("exclusive dinosaurs")) return "Legacy Dream — DLC: Exclusive Dinosaurs";
        if (n.Contains("ingen forgotten")) return "Legacy Dream — DLC: InGen Forgotten";
        if (n.Contains("site b")) return "Legacy Dream — DLC: Site B Enigma";
        if (n.Contains("parasaur")) return "Legacy Dream — DLC: Ballad of the Parasaur";
        if (n.Contains("sandbox") && n.Contains("ed")) return "Legacy Dream — Exclusive Dinosaurs sandbox";
        if (n.Contains("sandbox") && n.Contains("if")) return "Legacy Dream — InGen Forgotten sandbox";
        if (n.Contains("challenge")) return "Legacy Dream — Challenge Mode";
        if (n.Contains("sandbox")) return "Legacy Dream — Sandbox Mode";
        if (n.Contains("jpog")) return "Original JPOG";
        return "Legacy Dream — Main Game";
    }

    public List<string> InspectVersions(string path)
    {
        List<string> lines = new();
        List<GameVersion> versions = FindVersions(path);
        if (versions.Count == 0) { lines.Add("No playable folders found. Point at the Legacy Dream package folder (the one that holds the TLD folders)."); return lines; }
        foreach (GameVersion version in versions)
        {
            bool running = IsGameRunning(version.Folder);
            lines.Add($"{version.Name}: {(running ? "RUNNING" : "ready")} — {version.Kind}; {version.DinoEntries} roster entries; {version.ZipCount} ZIP(s).");
        }
        return lines;
    }

    private static int CountDinosaurEntries(string path)
    {
        string text = File.ReadAllText(path);
        System.Text.RegularExpressions.Match match = System.Text.RegularExpressions.Regex.Match(text, @"DinoList\s*=\s*\{([^}]*)\}", System.Text.RegularExpressions.RegexOptions.IgnoreCase | System.Text.RegularExpressions.RegexOptions.Singleline);
        return match.Success ? System.Text.RegularExpressions.Regex.Matches(match.Groups[1].Value, @"[A-Za-z][A-Za-z0-9_]*").Count : 0;
    }

    // ---------- profiles ----------

    public void SaveProfile(string name, IEnumerable<string> packages)
    {
        ValidateName(name);
        Directory.CreateDirectory(ProfilesRoot);
        var profile = new ModProfile { Name = name.Trim(), Packages = packages.Distinct(StringComparer.OrdinalIgnoreCase).ToList() };
        File.WriteAllText(Path.Combine(ProfilesRoot, name.Trim() + ".json"), JsonSerializer.Serialize(profile, JsonOptions));
    }

    public List<string> GetProfileNames()
    {
        Directory.CreateDirectory(ProfilesRoot);
        List<string> result = new();
        foreach (string file in Directory.GetFiles(ProfilesRoot, "*.json"))
            try { var item = JsonSerializer.Deserialize<ModProfile>(File.ReadAllText(file)); if (item != null && item.Name.Length > 0) result.Add(item.Name); } catch { }
        return result.OrderBy(x => x, StringComparer.OrdinalIgnoreCase).ToList();
    }

    public ModProfile? ReadProfile(string name)
    {
        ValidateName(name);
        string path = Path.Combine(ProfilesRoot, name + ".json");
        try { return File.Exists(path) ? JsonSerializer.Deserialize<ModProfile>(File.ReadAllText(path)) : null; } catch { return null; }
    }

    public void ApplyProfile(string root, IEnumerable<string> requested)
    {
        string folder = ModsFolder(root);
        Directory.CreateDirectory(folder);
        string[] available = Directory.GetFiles(folder, "*.zip", SearchOption.TopDirectoryOnly).Select(Path.GetFileName).Where(x => x != null).Cast<string>().OrderBy(x => x, StringComparer.OrdinalIgnoreCase).ToArray();
        HashSet<string> names = new(available, StringComparer.OrdinalIgnoreCase);
        List<string> selected = requested.Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        string[] missing = selected.Where(x => !names.Contains(x)).ToArray();
        if (missing.Length > 0) throw new IOException("Profile references ZIPs that are not installed: " + string.Join(", ", missing));
        BackupLoaderConfig(root);
        File.WriteAllLines(Path.Combine(folder, "loadorder.txt"), selected);
        File.WriteAllLines(Path.Combine(folder, "disabled.txt"), available.Where(x => !selected.Contains(x, StringComparer.OrdinalIgnoreCase)));
    }

    // ---------- loader calls ----------

    public string Preview(string root) => RunLoader(root, "preview", wait: true);
    public string Restore(String root) => RunLoader(root, "restore", wait: true);

    private static string RunLoader(string root, string argument, bool wait)
    {
        string launcher = Path.Combine(root, "JPOGMods.exe");
        if (!File.Exists(launcher)) throw new FileNotFoundException("JPOGMods.exe is required for this operation.");
        using Process process = Process.Start(new ProcessStartInfo(launcher, argument)
        {
            WorkingDirectory = root,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true
        }) ?? throw new IOException("Could not start JPOGMods.exe.");
        if (!wait) return "Started.";
        string stdout = process.StandardOutput.ReadToEnd();
        string stderr = process.StandardError.ReadToEnd();
        process.WaitForExit();
        string result = (stdout + Environment.NewLine + stderr).Trim();
        if (process.ExitCode != 0) throw new IOException($"JPOGMods {argument} exited with code {process.ExitCode}.\n{result}");
        return result.Length == 0 ? $"JPOGMods {argument} completed successfully." : result;
    }

    private static void ValidateName(string name)
    {
        if (string.IsNullOrWhiteSpace(name) || name is "." or ".." || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 || name.Contains('/') || name.Contains('\\'))
            throw new IOException("Enter a simple profile name without path characters.");
    }

    public static string NormalizeOptionalPath(string? text) => Clean(text);
}
