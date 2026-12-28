using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection.PortableExecutable;
using System.Text;

namespace JPOGModManager;

public sealed record GameIntegration(
    string Launcher, bool AssetLoaderFound, bool ControllerFound,
    bool HudReady, bool ToolsReady, bool ControllerEnabled, bool BrowserEnabled)
{
    public static GameIntegration Detect(string folder, bool featuresOnly = false)
    {
        string root = Path.GetFullPath(folder);
        if (!File.Exists(Path.Combine(root, "SimJP.exe"))) throw new IOException("Choose a folder containing SimJP.exe first.");
        bool assetLoader = File.Exists(Path.Combine(root, "JPOGMods.exe"));
        string launcher = !featuresOnly && assetLoader ? "JPOGMods.exe" : File.Exists(Path.Combine(root, "JPOGPlay.exe")) ? "JPOGPlay.exe" : "SimJP.exe";
        bool controller = HasExport(Path.Combine(root, "dinput8.dll"), "JPOGControllerSetUIFocus");
        bool hud = controller && Flag(root, "ModMenuEnabled", true) && HasExport(Path.Combine(root, "JPOGModMenu.dll"), "JPOGModMenuTick");
        bool tools = controller && Flag(root, "ToolsEnabled", false) && HasExport(Path.Combine(root, "JPOGTools.dll"), "JPOGToolsTick");
        return new(Path.Combine(root, launcher), assetLoader, controller, hud, tools,
            controller && Flag(root, "Enabled", true), hud && Flag(root, "ModBrowserEnabled", true));
    }

    public IEnumerable<string> Report(bool featuresOnly)
    {
        yield return "Launch target: " + Path.GetFileName(Launcher) + ".";
        yield return AssetLoaderFound ? (featuresOnly ? "Asset launcher detected; bypassed for Hammond gameplay mode." : "Asset launcher detected; Original JPOG launch uses it automatically.") : "No asset launcher detected; normal game launch remains available.";
        yield return ControllerFound ? "JPOG controller input hook detected: " + (ControllerEnabled ? "controller input enabled." : "controller input disabled in INI.") : "JPOG controller input hook not detected. Another dinput8.dll is not treated as this addon.";
        yield return HudReady ? "In-game HUD detected and enabled; the game loads it through its input hook at startup." : "In-game HUD missing, disabled, or incomplete. Install / Update Gameplay Features to repair it.";
        yield return ToolsReady ? "Pause/Undo/pricing tools detected and enabled." : "Gameplay tools missing, disabled, or incomplete.";
        yield return BrowserEnabled ? "In-game Mods browser enabled by this installation's configuration." : "In-game Mods browser unavailable or disabled.";
        yield return "Detection checks files/exports/configuration only; it does not prove that hooks loaded or gameplay works.";
    }

    private static bool Flag(string root, string key, bool fallback)
    {
        string path = Path.Combine(root, "JPOGController.ini");
        if (!File.Exists(path)) return fallback;
        bool section = false;
        foreach (string raw in File.ReadLines(path)) {
            string line = raw.Trim();
            if (line.StartsWith(';') || line.StartsWith('#')) continue;
            if (line.StartsWith('[')) { section = line.Equals("[Controller]", StringComparison.OrdinalIgnoreCase); continue; }
            int equal = line.IndexOf('=');
            if (section && equal > 0 && line[..equal].Trim().Equals(key, StringComparison.OrdinalIgnoreCase))
                return int.TryParse(line[(equal + 1)..].Trim(), out int value) ? value != 0 : fallback;
        }
        return fallback;
    }

    // Inspect the PE export-name table; never load or execute a candidate DLL.
    private static bool HasExport(string path, string expected)
    {
        try {
            using var stream = File.OpenRead(path);
            using var pe = new PEReader(stream);
            if (pe.PEHeaders.CoffHeader.Machine != Machine.I386 || pe.PEHeaders.PEHeader is null) return false;
            var directory = pe.PEHeaders.PEHeader.ExportTableDirectory;
            if (directory.RelativeVirtualAddress == 0 || directory.Size < 40) return false;
            var table = pe.GetSectionData(directory.RelativeVirtualAddress).GetReader();
            if (table.Length < 40) return false;
            table.Offset = 24;
            uint count = table.ReadUInt32();
            table.ReadUInt32(); // AddressOfFunctions
            int namesRva = table.ReadInt32();
            if (count > 65536 || namesRva <= 0) return false;
            var names = pe.GetSectionData(namesRva).GetReader();
            if ((long)count * 4 > names.Length) return false;
            for (uint i = 0; i < count; i++) {
                int nameRva = names.ReadInt32();
                if (nameRva <= 0) continue;
                var name = pe.GetSectionData(nameRva).GetReader();
                if (name.Length < expected.Length + 1) continue;
                if (Encoding.ASCII.GetString(name.ReadBytes(expected.Length)) == expected && name.ReadByte() == 0) return true;
            }
        } catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or BadImageFormatException or ArgumentOutOfRangeException) { }
        return false;
    }
}
