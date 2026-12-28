using System;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Linq;
using System.Collections.Generic;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace JPOGModManager;

public static class RuntimeInstaller
{
    private static readonly string[] Files = {
        "dinput8.dll", "JPOGModMenu.dll", "JPOGTools.dll", "JPOGPlay.exe",
        "JPOGController.ini", "JPOGTools.ini", "README.txt",
        "JPOGHUD/pause.png", "JPOGHUD/resume.png", "JPOGHUD/undo.png", "JPOGHUD/mods.png",
        "LICENSES/MinHook.txt"
    };

    public static string Install(string gameRoot, bool featuresOnly = false)
        => InstallFiles(ValidateClosedGame(gameRoot), BundledPayload(), featuresOnly);

    public static string BundledGuide() => Path.Combine(BundledPayload(), "README.txt");

    private static string BundledPayload()
    {
        var assembly = Assembly.GetExecutingAssembly();
        var resources = assembly.GetManifestResourceNames().ToDictionary(x => x.Replace('\\','/'), x => x, StringComparer.OrdinalIgnoreCase);
        const string manifestName = "JPOGGameplay/payload-sha256.json";
        if (!resources.TryGetValue(manifestName, out var embeddedManifest)) {
            string external = Path.Combine(AppContext.BaseDirectory, "Runtime");
            if (File.Exists(Path.Combine(external, "payload-sha256.json"))) return external;
            throw new IOException("This build has no bundled gameplay payload.");
        }
        byte[] manifest;
        using (var stream = assembly.GetManifestResourceStream(embeddedManifest)!) {
            using var data = new MemoryStream(); stream.CopyTo(data); manifest = data.ToArray();
        }
        var hashes = JsonSerializer.Deserialize<Dictionary<string,string>>(manifest) ?? throw new IOException("Embedded gameplay manifest is invalid.");
        string version = Convert.ToHexString(SHA256.HashData(manifest));
        string cache = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "JPOGModManager", "BundledGameplay", version);
        Directory.CreateDirectory(cache);
        foreach (string name in Files) {
            if (!hashes.TryGetValue(name, out string? expected) || !resources.TryGetValue("JPOGGameplay/" + name, out string? resource)) throw new IOException("Embedded payload missing: " + name);
            string target = Path.Combine(cache, name);
            if (File.Exists(target) && Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(target))).Equals(expected, StringComparison.OrdinalIgnoreCase)) continue;
            using var stream = assembly.GetManifestResourceStream(resource)!;
            using var data = new MemoryStream(); stream.CopyTo(data); byte[] bytes = data.ToArray();
            if (!Convert.ToHexString(SHA256.HashData(bytes)).Equals(expected, StringComparison.OrdinalIgnoreCase)) throw new IOException("Embedded payload checksum failed: " + name);
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.WriteAllBytes(target, bytes);
        }
        File.WriteAllBytes(Path.Combine(cache, "payload-sha256.json"), manifest);
        return cache;
    }

    private static string ValidateClosedGame(string gameRoot)
    {
        string root = Path.GetFullPath(gameRoot);
        if (!File.Exists(Path.Combine(root, "SimJP.exe")))
            throw new IOException("Choose a folder containing SimJP.exe first.");
        foreach (var process in Process.GetProcessesByName("SimJP"))
        {
            using (process)
            {
                try {
                    if (string.Equals(Path.GetDirectoryName(process.MainModule?.FileName), root.TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase))
                        throw new IOException("Close this game's SimJP.exe before installing or updating controller support.");
                } catch (System.ComponentModel.Win32Exception) {
                    throw new IOException("Could not check the running game's location. Close JPOG before installing.");
                }
            }
        }
        return root;
    }

    public static bool IsGameplayPackage(string zipPath)
    {
        using var archive = ZipFile.OpenRead(zipPath);
        return PackagePrefix(archive) is not null;
    }

    private static string? PackagePrefix(ZipArchive archive)
    {
        var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var entry in archive.Entries)
            if (!names.Add(entry.FullName.Replace('\\','/'))) throw new IOException("ZIP has duplicate entry names.");
        string[] prefixes = new[] { "", "Runtime/", "Development/Runtime/" }.Where(x => names.Contains(x + "payload-sha256.json")).ToArray();
        if (prefixes.Length > 1) throw new IOException("ZIP has ambiguous gameplay payloads.");
        return prefixes.Length == 1 ? prefixes[0] : null;
    }

    public static string InstallPackage(string gameRoot, string zipPath, bool featuresOnly = false)
    {
        string root = ValidateClosedGame(gameRoot);
        using var archive = ZipFile.OpenRead(zipPath);
        string prefix = PackagePrefix(archive) ?? throw new IOException("This is not a supported gameplay-addon ZIP. Ordinary asset mods belong in Original JPOG's Import ZIP Mod workflow.");
        var entries = archive.Entries.ToDictionary(x => x.FullName.Replace('\\','/'), StringComparer.OrdinalIgnoreCase);
        string stage = Path.Combine(Path.GetTempPath(), "JPOGGameplayImport-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(stage);
        try {
            long total = 0;
            foreach (string name in Files.Append("payload-sha256.json")) {
                if (!entries.TryGetValue(prefix + name, out var entry)) throw new IOException("Gameplay payload missing: " + name);
                long limit = name == "payload-sha256.json" ? 65536 : 8 * 1024 * 1024;
                if (entry.Length < 0 || entry.Length > limit || (total += entry.Length) > 32 * 1024 * 1024) throw new IOException("Gameplay ZIP exceeds its payload limits.");
                string path = Path.Combine(stage, name); // name comes only from the fixed whitelist above.
                Directory.CreateDirectory(Path.GetDirectoryName(path)!);
                using var input = entry.Open();
                using var output = File.Create(path);
                byte[] buffer = new byte[16384]; long written = 0; int count;
                while ((count = input.Read(buffer, 0, buffer.Length)) > 0) {
                    written += count;
                    if (written > entry.Length || written > limit) throw new IOException("Gameplay ZIP entry exceeds its declared size.");
                    output.Write(buffer, 0, count);
                }
                if (written != entry.Length) throw new IOException("Gameplay ZIP entry is incomplete.");
            }
            return InstallFiles(root, stage, featuresOnly);
        } finally {
            string tempRoot = Path.GetFullPath(Path.GetTempPath()).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string resolved = Path.GetFullPath(stage);
            if (resolved.StartsWith(tempRoot + "JPOGGameplayImport-", StringComparison.OrdinalIgnoreCase) && Directory.Exists(resolved)) Directory.Delete(resolved, true);
        }
    }

    // Separate from process inspection so file behavior can be tested in a disposable fixture.
    public static string InstallFiles(string root, string payload, bool featuresOnly = false)
    {
        if (!File.Exists(Path.Combine(root, "SimJP.exe"))) throw new IOException("SimJP.exe is missing.");
        var manifest = JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(Path.Combine(payload, "payload-sha256.json")))
            ?? throw new IOException("Runtime manifest is invalid.");
        foreach (string name in Files) {
            string source = Path.Combine(payload, name);
            if (!manifest.TryGetValue(name, out string? hash) || !File.Exists(source) || !Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(source))).Equals(hash, StringComparison.OrdinalIgnoreCase))
                throw new IOException("Runtime payload is missing or changed: " + name);
        }
        string backup = Path.Combine(root, "JPOGControllerBackups", DateTime.Now.ToString("yyyyMMdd-HHmmss-fff") + "-" + Guid.NewGuid().ToString("N")[..8]);
        Directory.CreateDirectory(backup);
        var originals = new Dictionary<string, bool>();
        // Snapshot everything before the first game-file change.
        foreach (string name in Files) {
            string target = Target(root, name);
            originals[name] = File.Exists(target);
            if (originals[name]) {
                string saved = Path.Combine(backup, name);
                Directory.CreateDirectory(Path.GetDirectoryName(saved)!);
                File.Copy(target, saved);
            }
        }
        File.WriteAllText(Path.Combine(backup, "original-files.json"), JsonSerializer.Serialize(originals, new JsonSerializerOptions { WriteIndented = true }));
        var changed = new List<string>();
        try {
            foreach (string name in Files) {
                string target = Target(root, name);
                // Existing pricing choices and tuning remain user controlled.
                if (name == "JPOGTools.ini" && originals[name]) continue;
                Directory.CreateDirectory(Path.GetDirectoryName(target)!);
                changed.Add(name);
                if (name == "JPOGController.ini") {
                    string ini = File.ReadAllText(originals[name] ? target : Path.Combine(payload, name));
                    foreach (var pair in new Dictionary<string,string> {
                        ["Enabled"]="1", ["ToolsEnabled"]="1", ["ModMenuEnabled"]="1",
                        // The overlay, pause/undo and automatic pricing work on both
                        // editions. ZIP packages exist only for Original JPOG, so the
                        // Legacy Dream overlay hides the package list.
                        ["ModBrowserEnabled"]="1", ["ModPackagesEnabled"]=featuresOnly?"0":"1",
                        ["NativeHUDEnabled"]="0", ["SyncCursor"]="0", ["TestMouseMode"]="0"
                    }) ini = SetController(ini, pair.Key, pair.Value);
                    File.WriteAllText(target, ini);
                } else File.Copy(Path.Combine(payload, name), target, true);
            }
            return backup;
        } catch {
            foreach (string name in changed.AsEnumerable().Reverse()) {
                string target = Target(root, name);
                if (originals[name]) {
                    string saved = Path.Combine(backup, name);
                    if (!File.Exists(target) || !SHA256.HashData(File.ReadAllBytes(saved)).SequenceEqual(SHA256.HashData(File.ReadAllBytes(target))))
                        File.Copy(saved, target, true);
                }
                else if (File.Exists(target)) File.Delete(target);
            }
            throw;
        }
    }

    private static string Target(string root, string name) => Path.Combine(root,
        name == "README.txt" ? "JPOGHUD-Readme.txt" : name == "LICENSES/MinHook.txt" ? "JPOGHUD/MinHook-LICENSE.txt" : name);

    public static bool ReadPricing(string root)
    {
        string file = Path.Combine(root, "JPOGTools.ini");
        if (!File.Exists(file)) throw new IOException("Install gameplay features first.");
        string text = File.ReadAllText(file);
        var section = Regex.Match(text, @"(?ims)^\[TicketPricing\][^\r\n]*\r?\n(?<body>.*?)(?=^\[|\z)");
        return section.Success && Regex.IsMatch(section.Groups["body"].Value, @"(?im)^Enabled\s*=\s*1\s*$");
    }

    public static void SetPricing(string root, bool enabled)
    {
        if (!File.Exists(Path.Combine(root, "SimJP.exe"))) throw new IOException("Choose a game folder first.");
        string file = Path.Combine(root, "JPOGTools.ini");
        if (!File.Exists(file)) throw new IOException("Install gameplay features first.");
        File.WriteAllText(file, SetController(File.ReadAllText(file), "Enabled", enabled ? "1" : "0", "TicketPricing"));
    }

    private static string SetController(string ini, string key, string value, string sectionName = "Controller")
    {
        var section = Regex.Match(ini, @"(?ims)^\[" + Regex.Escape(sectionName) + @"\][^\r\n]*\r?\n(?<body>.*?)(?=^\[|\z)");
        if (!section.Success) return ini + "\r\n[" + sectionName + "]\r\n" + key + "=" + value + "\r\n";
        string body = section.Groups["body"].Value;
        string pattern = @"(?im)^" + Regex.Escape(key) + @"\s*=.*$";
        body = Regex.IsMatch(body, pattern) ? Regex.Replace(body, pattern, key + "=" + value) : body.TrimEnd() + "\r\n" + key + "=" + value + "\r\n";
        return ini[..section.Groups["body"].Index] + body + ini[(section.Groups["body"].Index + section.Groups["body"].Length)..];
    }
}
