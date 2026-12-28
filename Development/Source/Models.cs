using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.CompilerServices;

namespace JPOGModManager;

public enum ManagerEdition { OriginalJpog, HammondsDream }

public sealed class ModPackage : INotifyPropertyChanged
{
    private bool _enabled;
    public required string FileName { get; init; }
    public string FullPath { get; init; } = "";
    public long SizeBytes { get; init; }
    public DateTime Modified { get; init; }
    public bool IsZip { get; init; } = true;
    public string Note { get; init; } = "";
    public bool Enabled
    {
        get => _enabled;
        set { if (_enabled == value) return; _enabled = value; PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Enabled))); }
    }
    public string SizeText => SizeBytes <= 0 ? "" : SizeBytes >= 1073741824L
        ? (SizeBytes / 1073741824d).ToString("0.0") + " GB"
        : SizeBytes >= 1048576L ? (SizeBytes / 1048576d).ToString("0.0") + " MB" : (SizeBytes / 1024d).ToString("0") + " KB";
    public string ModifiedText => Modified == default ? "" : Modified.ToString("yyyy-MM-dd HH:mm");
    public string StatusText => IsZip ? (Note.Length > 0 ? Note : "ZIP package") : ("Not loadable as-is. " + Note);
    public event PropertyChangedEventHandler? PropertyChanged;
}

public sealed class GameVersion
{
    public required string Folder { get; init; }
    public required string Name { get; init; }
    public required string Kind { get; init; }
    public int DinoEntries { get; init; }
    public int ZipCount { get; init; }
    public string Detail => $"{Kind} — {DinoEntries} roster entries, {ZipCount} ZIP(s)";
    public override string ToString() => Name;
}

// One entry in the health-scan target list: Original JPOG plus each Legacy instance.
public sealed class HealthTarget
{
    public required string Label { get; init; }
    public required string Root { get; init; }
    public bool Hammond { get; init; }
    public override string ToString() => Label;
}

public sealed class ModProfile
{
    public string Name { get; set; } = "";
    public List<string> Packages { get; set; } = new();
}

public sealed class AppSettings
{
    public string OriginalGamePath { get; set; } = "";
    public string HammondDreamPath { get; set; } = "";
    public string HammondVersion { get; set; } = "";
}

public sealed class ImportResult
{
    public List<string> Added { get; } = new();
    public List<string> Duplicates { get; } = new();
    public List<string> Rejected { get; } = new();
    public List<string> NotZip { get; } = new();
}
