using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using Microsoft.Win32;

namespace JPOGModManager;

public partial class MainWindow : Window
{
    private readonly ManagerService _service = new();
    private readonly ObservableCollection<ModPackage> _packages = new();
    private readonly List<string> _liveLines = new();
    private AppSettings _settings;
    private List<GameVersion> _versions = new();
    private GameMonitor? _monitor;
    private string _monitorRoot = "";
    private bool _loadingTargets;

    public MainWindow()
    {
        InitializeComponent();
        _settings = _service.LoadSettings();
        if (string.IsNullOrWhiteSpace(_settings.OriginalGamePath) && ManagerService.IsGameRoot(@"E:\jurassic park")) _settings.OriginalGamePath = @"E:\jurassic park";
        OriginalPathBox.Text = _settings.OriginalGamePath;
        HammondPathBox.Text = _settings.HammondDreamPath;
        PackagesList.ItemsSource = _packages;
        ProfileBox.ItemsSource = _service.GetProfileNames();
        FooterText.Text = "Manager data: " + _service.DataRoot;
        RefreshAll();
    }

    private void SavePaths_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            _settings.OriginalGamePath = ManagerService.NormalizeOptionalPath(OriginalPathBox.Text);
            _settings.HammondDreamPath = ManagerService.NormalizeOptionalPath(HammondPathBox.Text);
            if (_settings.OriginalGamePath.Length > 0 && _settings.HammondDreamPath.Length > 0 && string.Equals(_settings.OriginalGamePath.TrimEnd('\\'), _settings.HammondDreamPath.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase))
                throw new IOException("Original JPOG and the Legacy Dream package must use different folders.");
            _service.SaveSettings(_settings);
            SetStatus("Saved both paths.");
            RefreshAll();
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void BrowseOriginal_Click(object sender, RoutedEventArgs e) => BrowseGame(OriginalPathBox, selectExe: true);
    private void BrowseHammond_Click(object sender, RoutedEventArgs e) => BrowseGame(HammondPathBox, selectExe: false);

    private void BrowseGame(TextBox target, bool selectExe)
    {
        if (selectExe)
        {
            OpenFileDialog dialog = new() { Title = "Select this JPOG installation's SimJP.exe", Filter = "JPOG game executable (SimJP.exe)|SimJP.exe|All files (*.*)|*.*", CheckFileExists = true, FileName = "SimJP.exe" };
            if (Directory.Exists(target.Text)) dialog.InitialDirectory = target.Text;
            if (dialog.ShowDialog(this) == true) { target.Text = Path.GetDirectoryName(dialog.FileName) ?? ""; SavePaths_Click(this, new RoutedEventArgs()); }
            return;
        }
        // Folder picker: the Legacy Dream package folder holds one folder per version.
        OpenFileDialog folder = new() { Title = "Select the Legacy Dream package folder (or a version folder)", ValidateNames = false, CheckFileExists = false, CheckPathExists = true, FileName = "Select this folder" };
        if (Directory.Exists(ManagerService.FindPackageRoot(target.Text))) folder.InitialDirectory = ManagerService.FindPackageRoot(target.Text);
        if (folder.ShowDialog(this) != true) return;
        string chosen = Path.GetDirectoryName(folder.FileName) ?? "";
        target.Text = chosen;
        SavePaths_Click(this, new RoutedEventArgs());
    }

    private void Refresh_Click(object sender, RoutedEventArgs e) => RefreshAll();

    private void RefreshAll()
    {
        // ZIP packages exist only for Original JPOG.
        _packages.Clear();
        if (ManagerService.IsGameRoot(OriginalPathBox.Text))
            foreach (ModPackage package in _service.ScanOriginalPackages(OriginalPathBox.Text)) _packages.Add(package);
        if (ProfileBox != null) ProfileBox.ItemsSource = _service.GetProfileNames();
        RefreshVersions();
        UpdateSideStates();
        if (StatusBox != null) SetStatus(BuildReportFor(CurrentTarget()));
    }

    private void UpdateSideStates()
    {
        OriginalStateText.Text = ManagerService.IsGameRoot(OriginalPathBox.Text) ? $"ready  •  {_packages.Count} ZIP(s)" : "no game folder set";
        if (_versions.Count > 0) HammondStateText.Text = $"{_versions.Count} instance(s)";
        else HammondStateText.Text = ManagerService.IsGameRoot(HammondPathBox.Text) ? "single instance" : "no package folder set";
    }

    private void RefreshVersions()
    {
        _versions = _service.FindVersions(HammondPathBox.Text);
        string? previous = HammondVersionBox.SelectedItem is GameVersion selected ? selected.Folder : _settings.HammondVersion;
        HammondVersionBox.ItemsSource = _versions;
        if (_versions.Count > 0)
        {
            GameVersion? match = _versions.FirstOrDefault(v => string.Equals(v.Folder, previous, StringComparison.OrdinalIgnoreCase));
            HammondVersionBox.SelectedItem = match ?? _versions.First();
        }
        UpdateVersionInfo();
        RefreshTargets();
    }

    private void UpdateVersionInfo()
    {
        if (HammondVersionInfo is null) return;
        if (_versions.Count == 0)
        {
            HammondVersionInfo.Text = "No versions listed yet. Set the Legacy Dream package folder (the one that holds the TLD folders) and the existing instances appear here.";
            return;
        }
        if (HammondVersionBox.SelectedItem is GameVersion v)
            HammondVersionInfo.Text = $"{v.Kind}  •  {v.DinoEntries} roster entries  •  {v.ZipCount} ZIP(s)  •  {v.Folder}";
        else
            HammondVersionInfo.Text = $"{_versions.Count} versions found.";
    }

    private void HammondVersionBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (HammondVersionBox.SelectedItem is not GameVersion v) return;
        _settings.HammondVersion = v.Folder;
        try { _service.SaveSettings(_settings); } catch { }
        UpdateVersionInfo();
    }

    // ---------- health report + target ----------

    private List<HealthTarget> BuildTargets()
    {
        List<HealthTarget> targets = new();
        if (ManagerService.IsGameRoot(OriginalPathBox.Text))
            targets.Add(new HealthTarget { Label = "Original JPOG", Root = OriginalPathBox.Text, Hammond = false });
        foreach (GameVersion version in _versions)
            targets.Add(new HealthTarget { Label = "Legacy — " + version.Name, Root = version.Folder, Hammond = true });
        return targets;
    }

    private void RefreshTargets()
    {
        if (HealthTargetBox is null) return;
        _loadingTargets = true;
        string? previous = (HealthTargetBox.SelectedItem as HealthTarget)?.Root;
        List<HealthTarget> targets = BuildTargets();
        HealthTargetBox.ItemsSource = targets;
        HealthTarget? match = targets.FirstOrDefault(t => string.Equals(t.Root, previous, StringComparison.OrdinalIgnoreCase));
        HealthTargetBox.SelectedItem = match ?? targets.FirstOrDefault();
        _loadingTargets = false;
    }

    private HealthTarget CurrentTarget()
    {
        if (HealthTargetBox?.SelectedItem is HealthTarget target) return target;
        if (ManagerService.IsGameRoot(OriginalPathBox.Text)) return new HealthTarget { Label = "Original JPOG", Root = OriginalPathBox.Text };
        if (ManagerService.IsGameRoot(HammondPathBox.Text)) return new HealthTarget { Label = "Legacy Dream", Root = HammondPathBox.Text, Hammond = true };
        return new HealthTarget { Label = "No game folder set", Root = "" };
    }

    private void HealthTargetBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loadingTargets || StatusBox is null) return;
        SetStatus(BuildReportFor(CurrentTarget()));
    }

    private string BuildReportFor(HealthTarget target)
    {
        List<string> lines = new() { target.Label.ToUpperInvariant() };
        if (target.Root.Length == 0 || !ManagerService.IsGameRoot(target.Root))
        {
            lines.Add("No game folder set. Use Browse… on the matching row above.");
            return string.Join(Environment.NewLine, lines);
        }
        if (target.Hammond) BuildHammondReport(lines, target.Root);
        else BuildOriginalReport(lines, target.Root);
        lines.Add("");
        lines.Add(target.Hammond
            ? "Launching a version starts that folder's own SimJP.exe; no files are copied between instances."
            : "A successful scan does not verify gameplay. Use Preview Loader Set before launching.");
        return string.Join(Environment.NewLine, lines);
    }

    private void BuildOriginalReport(List<string> lines, string path)
    {
        lines.Add("Original JPOG: found — " + path);
        lines.Add(File.Exists(Path.Combine(path, "JPOGMods.exe")) ? "JPOGMods.exe is present." : "JPOGMods.exe is missing; direct SimJP launch works, but ZIP profiles/preview need the loader.");
        lines.Add(Directory.Exists(Path.Combine(path, "Data")) ? "Data folder is present." : "Data folder is missing.");
        lines.AddRange(GameIntegration.Detect(path).Report(false));

        string modFolder = ManagerService.ModsFolder(path);
        string[] zips = Directory.Exists(modFolder) ? Directory.GetFiles(modFolder, "*.zip").Select(Path.GetFileName).Where(x => x != null).Cast<string>().ToArray() : Array.Empty<string>();
        string[] other = Directory.Exists(modFolder) ? Directory.GetFiles(modFolder).Where(f => f.EndsWith(".rar", StringComparison.OrdinalIgnoreCase) || f.EndsWith(".7z", StringComparison.OrdinalIgnoreCase)).Select(Path.GetFileName).Where(x => x != null).Cast<string>().ToArray() : Array.Empty<string>();
        lines.Add($"ZIP packages: {zips.Length}; enabled now: {_packages.Count(x => x.Enabled)}.");
        if (zips.Length == 0) lines.Add("  Mods holds no ZIPs. Use Add Mods… in the ZIP package panel, or drop ZIPs onto the list.");
        if (other.Length > 0) lines.Add("  Not loadable: " + string.Join(", ", other) + " — extract and repack so Data/ sits at the ZIP root.");
        string report = Path.Combine(path, "JPOGMods-report.txt");
        if (File.Exists(report)) lines.Add("Loader report found: " + report);
        if (!File.Exists(Path.Combine(modFolder, "loadorder.txt"))) lines.Add("No explicit load order exists; the loader uses alphabetical order minus disabled.txt entries.");
    }

    private void BuildHammondReport(List<string> lines, string path)
    {
        lines.Add("Instance folder: " + path);
        lines.Add($"Versions installed in this package: {_versions.Count}.");
        GameVersion? version = _versions.FirstOrDefault(v => string.Equals(v.Folder, path, StringComparison.OrdinalIgnoreCase));
        if (version is not null)
        {
            lines.Add($"  {version.Name}: {(ManagerService.IsGameRunning(version.Folder) ? "RUNNING" : "ready")} — {version.Detail}");
            lines.Add("  Roster file: " + (version.DinoEntries > 0 ? $"{version.DinoEntries} entries" : "missing Data\\DinoList.ini"));
        }
        lines.Add("  Loader target: " + Path.GetFileName(GameIntegration.Detect(path, featuresOnly: true).Launcher));
        lines.AddRange(GameIntegration.Detect(path, featuresOnly: true).Report(true).Select(l => "  " + l));
        lines.Add("ZIP mods are not available for the Legacy Dream; it keeps the controller, Mods overlay, pause, undo and pricing add-ons only.");
    }

    private void UpdateWatchButtons()
    {
        WatchStartButton.IsEnabled = _monitor is null;
        WatchStopButton.IsEnabled = _monitor is not null;
    }

    // ---------- package list actions (Original JPOG only) ----------

    private void AddMods_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            OpenFileDialog dialog = new()
            {
                Title = "Add mod archives to Original JPOG\\Mods",
                Filter = "ZIP mods (*.zip)|*.zip|Archives (*.zip;*.rar;*.7z)|*.zip;*.rar;*.7z|All files (*.*)|*.*",
                Multiselect = true
            };
            Directory.CreateDirectory(ManagerService.ModsFolder(OriginalPathBox.Text));
            dialog.InitialDirectory = ManagerService.ModsFolder(OriginalPathBox.Text);
            if (dialog.ShowDialog(this) != true) return;
            ImportSelection(dialog.FileNames);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void ImportSelection(IEnumerable<string> files)
    {
        ImportResult result = _service.AddMods(OriginalPathBox.Text, files);
        RefreshAll();
        List<string> lines = new();
        if (result.Added.Count > 0) lines.Add("Added (disabled until ticked): " + string.Join(", ", result.Added));
        if (result.Duplicates.Count > 0) lines.Add("Already in Mods: " + string.Join(", ", result.Duplicates));
        if (result.Rejected.Count > 0) lines.Add("Rejected:\n  " + string.Join("\n  ", result.Rejected));
        if (result.NotZip.Count > 0) lines.Add("Not added — the loader only reads ZIPs with Data/ at the archive root. Extract and repack these first:\n  " + string.Join("\n  ", result.NotZip));
        SetStatus(lines.Count == 0 ? "Nothing was added." : string.Join(Environment.NewLine, lines));
    }

    private void OpenModsFolder_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            string folder = ManagerService.ModsFolder(OriginalPathBox.Text);
            Directory.CreateDirectory(folder);
            ManagerService.ShowInExplorer(folder);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void PackagesList_MouseDoubleClick(object sender, MouseButtonEventArgs e)
    {
        try
        {
            if (PackagesList.SelectedItem is not ModPackage package) return;
            ManagerService.ShowInExplorer(package.FullPath);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void PackagesList_DragOver(object sender, DragEventArgs e) =>
        e.Effects = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;

    private void PackagesList_Drop(object sender, DragEventArgs e)
    {
        try
        {
            if (!e.Data.GetDataPresent(DataFormats.FileDrop)) return;
            EnsureOriginalPath();
            ImportSelection((string[])e.Data.GetData(DataFormats.FileDrop));
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void OpenSelectedMod_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            ModPackage? package = PackagesList.SelectedItem as ModPackage
                ?? (sender as MenuItem)?.DataContext as ModPackage;
            if (package is null) throw new IOException("Select a package in the list first.");
            ManagerService.ShowInExplorer(package.FullPath);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void ToggleSelectedMod_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            ModPackage? package = PackagesList.SelectedItem as ModPackage
                ?? (sender as MenuItem)?.DataContext as ModPackage;
            if (package is null) throw new IOException("Select a package in the list first.");
            if (!package.IsZip) throw new IOException(package.FileName + " cannot be loaded. The loader only reads ZIP archives with Data/ at the root.");
            package.Enabled = !package.Enabled;
            PersistPackages();
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void PackagesList_PreviewMouseRightButtonDown(object sender, MouseButtonEventArgs e)
    {
        if (e.OriginalSource is not DependencyObject source) return;
        while (source is not null && source is not ListViewItem)
            source = System.Windows.Media.VisualTreeHelper.GetParent(source);
        if (source is ListViewItem item) item.IsSelected = true;
    }

    private void PackageEnabled_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            if (sender is not CheckBox box || box.DataContext is not ModPackage package) return;
            if (!package.IsZip)
            {
                if (box.IsChecked == true) box.IsChecked = false;
                SetStatus(package.FileName + " cannot be loaded. The loader only reads ZIP archives with Data/ at the root; extract and repack this file, then add the ZIP.");
                return;
            }
            package.Enabled = box.IsChecked == true;
            PersistPackages();
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void PersistPackages()
    {
        EnsureOriginalPath();
        _service.SaveModState(OriginalPathBox.Text, _packages);
        UpdateSideStates();
        SetStatus(BuildReportFor(CurrentTarget()));
    }

    private IEnumerable<ModPackage> OrderedPackages() => _packages.ToArray();

    private void MoveUp_Click(object sender, RoutedEventArgs e) => MoveSelected(-1);
    private void MoveDown_Click(object sender, RoutedEventArgs e) => MoveSelected(1);
    private void MoveSelected(int delta)
    {
        int index = PackagesList.SelectedIndex;
        int next = index + delta;
        if (index < 0 || next < 0 || next >= _packages.Count) return;
        ModPackage item = _packages[index];
        _packages.RemoveAt(index);
        _packages.Insert(next, item);
        PackagesList.SelectedItem = item;
        try { PersistPackages(); } catch (Exception ex) { ShowError(ex); }
    }

    private void SaveProfile_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            string name = ProfileBox.Text.Trim();
            if (name.Length == 0) throw new IOException("Enter a profile name first.");
            if (_service.GetProfileNames().Contains(name, StringComparer.OrdinalIgnoreCase) && MessageBox.Show(this, $"Replace the saved package list for '{name}'?", "Replace profile", MessageBoxButton.YesNo, MessageBoxImage.Question) != MessageBoxResult.Yes) return;
            _service.SaveProfile(name, OrderedPackages().Where(x => x.Enabled).Select(x => x.FileName));
            ProfileBox.ItemsSource = _service.GetProfileNames();
            ProfileBox.Text = name;
            SetStatus($"Saved profile '{name}'.");
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void ApplyProfile_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            string name = ProfileBox.Text.Trim();
            ModProfile profile = _service.ReadProfile(name) ?? throw new IOException("Select a saved profile.");
            _service.ApplyProfile(OriginalPathBox.Text, profile.Packages);
            SetStatus($"Applied profile '{name}'. Loader configuration backed up in {_service.BackupRoot}.");
            RefreshAll();
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private async void Preview_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            Mouse.OverrideCursor = System.Windows.Input.Cursors.Wait;
            string report = await Task.Run(() => _service.Preview(OriginalPathBox.Text));
            SetStatus("JPOGMods preview completed. No game assets were applied.\n\n" + report);
        }
        catch (Exception ex) { ShowError(ex); }
        finally { Mouse.OverrideCursor = null; }
    }

    private void Restore_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            if (MessageBox.Show(this, "This runs JPOGMods restore in Original JPOG. It removes loader-managed mod files and restores their saved originals. Continue?", "Restore Original JPOG", MessageBoxButton.YesNo, MessageBoxImage.Warning) != MessageBoxResult.Yes) return;
            string result = _service.Restore(OriginalPathBox.Text);
            SetStatus("Loader restore completed.\n\n" + result);
            RefreshAll();
        }
        catch (Exception ex) { ShowError(ex); }
    }

    // ---------- launch ----------

    private string SelectedRoot() => HammondVersionBox.SelectedItem is GameVersion v ? v.Folder : HammondPathBox.Text;

    private void LaunchOriginal_Click(object sender, RoutedEventArgs e) => LaunchFrom(OriginalPathBox.Text, false, "Original JPOG");

    private void LaunchSelectedVersion_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureHammondPath();
            string root = SelectedRoot();
            if (!ManagerService.IsGameRoot(root)) throw new IOException("Select a version in the list first.");
            Process process = _service.LaunchHammondDream(root);
            SetStatus($"Launched {Path.GetFileName(root)} using {Path.GetFileName(process.StartInfo.FileName)}.\n" +
                      string.Join("\n", GameIntegration.Detect(root, true).Report(true)));
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void LaunchFrom(string path, bool hammond, string label)
    {
        try
        {
            if (!ManagerService.IsGameRoot(path)) throw new IOException("Choose a folder containing SimJP.exe first.");
            if (hammond && ManagerService.IsGameRoot(OriginalPathBox.Text) &&
                string.Equals(Path.GetFullPath(path).TrimEnd('\\'), Path.GetFullPath(OriginalPathBox.Text).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase))
                throw new IOException("The Legacy Dream must use its own separate install folder.");
            Process process = hammond ? _service.LaunchHammondDream(path) : _service.Launch(path);
            SetStatus($"Launched {label} using {Path.GetFileName(process.StartInfo.FileName)}.\n" +
                      string.Join("\n", GameIntegration.Detect(path, hammond).Report(hammond)));
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void RunHammondSetup_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureHammondPath();
            Process process = _service.RunHammondSetup(SelectedRoot());
            SetStatus("Opened Setup: " + process.StartInfo.FileName);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    // ---------- instance actions ----------

    // Re-reads every game folder after the player changes files, so the roster
    // size, ZIP count and launch target shown here match what is on disk.
    private void RefreshVersions_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            RefreshVersions();
            UpdateSideStates();
            SetStatus(BuildReportFor(CurrentTarget()));
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void OpenSelectedVersionFolder_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureHammondPath();
            ManagerService.ShowInExplorer(SelectedRoot());
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void OpenReport_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            HealthTarget target = CurrentTarget();
            if (!ManagerService.IsGameRoot(target.Root)) throw new IOException("Set the selected game's path first.");
            string report = Path.Combine(target.Root, "JPOGMods-report.txt");
            if (!File.Exists(report)) throw new FileNotFoundException("The loader report does not exist yet. Run Preview Loader Set or launch the game once.");
            Process.Start(new ProcessStartInfo(report) { UseShellExecute = true });
        }
        catch (Exception ex) { ShowError(ex); }
    }

    // ---------- live watch ----------

    private void LaunchAndWatch_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            HealthTarget target = CurrentTarget();
            if (!ManagerService.IsGameRoot(target.Root)) throw new IOException("Set a valid game folder first.");
            StopWatch();
            StartWatch(target.Root);
            Process process = target.Hammond ? _service.LaunchHammondDream(target.Root) : _service.Launch(target.Root);
            AppendLive($"Watch target: {target.Label}");
            AppendLive($"Launch target: {process.StartInfo.FileName}");
            if (!target.Hammond && Path.GetFileName(process.StartInfo.FileName).Equals("JPOGMods.exe", StringComparison.OrdinalIgnoreCase))
                AppendLive("JPOGMods starts the game and may exit immediately; the watch follows SimJP.exe itself.");
            _monitor?.WatchProcess(process);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void WatchStart_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            HealthTarget target = CurrentTarget();
            if (!ManagerService.IsGameRoot(target.Root)) throw new IOException("Set a valid game folder first.");
            if (_monitor is not null) throw new IOException("A watch is already running. Press Stop first.");
            StartWatch(target.Root);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void StartWatch(string root)
    {
        _monitorRoot = root;
        _monitor = new GameMonitor(root, AppendLive);
        _monitor.Start();
        UpdateWatchButtons();
    }

    private void WatchStop_Click(object sender, RoutedEventArgs e) => StopWatch();

    private void StopWatch()
    {
        if (_monitor is null) return;
        _monitor.Dispose();
        _monitor = null;
        AppendLive("Watch stopped.");
        UpdateWatchButtons();
    }

    private void AppendLive(string line)
    {
        if (!Dispatcher.CheckAccess()) { Dispatcher.BeginInvoke(new Action<string>(AppendLive), line); return; }
        _liveLines.Add(line);
        if (_liveLines.Count > 4000) _liveLines.RemoveRange(0, 1000);
        LiveLogBox.AppendText(line + Environment.NewLine);
        LiveLogBox.ScrollToEnd();
    }

    private void ClearLiveLog_Click(object sender, RoutedEventArgs e)
    {
        _liveLines.Clear();
        LiveLogBox.Clear();
    }

    private void SaveLiveLog_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            if (_liveLines.Count == 0) throw new IOException("The live log is empty.");
            Directory.CreateDirectory(_service.DataRoot);
            string path = Path.Combine(_service.DataRoot, "crash-watch-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".txt");
            File.WriteAllLines(path, new[] { "Root: " + (_monitorRoot.Length > 0 ? _monitorRoot : CurrentTarget().Root), "Saved: " + DateTime.Now.ToString("u"), "" }.Concat(_liveLines));
            SetStatus("Live log saved: " + path);
            ManagerService.ShowInExplorer(path);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    protected override void OnClosed(EventArgs e)
    {
        StopWatch();
        base.OnClosed(e);
    }

    // ---------- add-ons + settings ----------

    private void EnsureOriginalPath()
    {
        if (!ManagerService.IsGameRoot(OriginalPathBox.Text)) throw new IOException("Set Original JPOG to a folder containing SimJP.exe.");
    }

    private void EnsureHammondPath()
    {
        if (_versions.Count > 0) return;
        if (ManagerService.IsGameRoot(HammondPathBox.Text)) return;
        throw new IOException("Set the Legacy Dream package folder (the one that holds the TLD folders) or a folder containing SimJP.exe.");
    }

    private void SetStatus(string message) => StatusBox.Text = message;
    private void ShowError(Exception ex) { SetStatus("ISSUE\n" + ex.Message); MessageBox.Show(this, ex.Message, "JPOG Mod Manager", MessageBoxButton.OK, MessageBoxImage.Warning); }

    private void InstallOriginalRuntime_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            InstallRuntime(OriginalPathBox.Text, featuresOnly: false);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void InstallLegacyRuntime_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureHammondPath();
            InstallRuntime(SelectedRoot(), featuresOnly: true);
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void InstallRuntime(string root, bool featuresOnly)
    {
        // The Legacy Dream gets the controller, overlay, pause, undo and pricing,
        // but never the ZIP package browser.
        string backup = RuntimeInstaller.Install(root, featuresOnly);
        UpdateSideStates();
        SetStatus($"Installed into {Path.GetFileName(root)}. Restart the game. Backup: {backup}");
        string modsHint = featuresOnly
            ? "Left-stick click + Y, or F8: add-ons overlay (no ZIP mods on Legacy)."
            : "Left-stick click + Y, or F8: Mods overlay with ZIP packages.";
        MessageBox.Show(this, $"Installed controller, overlay, pause, undo and optional admission pricing. Restart the game.\n\nClick right stick: camera / pointer mode.\n{modsHint}\nSelect/View: pause. LB + RB: Undo.\n\nSee Controller Guide for details.", "Controller + HUD", MessageBoxButton.OK, MessageBoxImage.Information);
    }

    private void ControllerGuide_Click(object sender, RoutedEventArgs e)
    {
        try { Process.Start(new ProcessStartInfo(RuntimeInstaller.BundledGuide()) { UseShellExecute = true }); }
        catch (Exception ex) { ShowError(ex); }
    }

    private void GameplaySettingsOriginal_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureOriginalPath();
            ShowGameplaySettings(OriginalPathBox.Text, "Original JPOG");
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void GameplaySettingsLegacy_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            EnsureHammondPath();
            ShowGameplaySettings(SelectedRoot(), Path.GetFileName(SelectedRoot()));
        }
        catch (Exception ex) { ShowError(ex); }
    }

    private void ShowGameplaySettings(string root, string label)
    {
        var pricing = new CheckBox { Foreground = System.Windows.Media.Brushes.Black, Content = "Automatic admission pricing", IsChecked = RuntimeInstaller.ReadPricing(root), Margin = new Thickness(0, 10, 0, 12) };
        var save = new Button { Content = "Save", HorizontalAlignment = HorizontalAlignment.Right, MinWidth = 90 };
        var body = new StackPanel { Margin = new Thickness(18) };
        body.Children.Add(new TextBlock { Text = $"Target: {label}\n\nAdjusts park entry fees using attendance feedback.\nDoes not guarantee full attendance or maximum profit.\nTurning it off keeps the current fee for manual control.", TextWrapping = TextWrapping.Wrap });
        body.Children.Add(pricing); body.Children.Add(save);
        var dialog = new Window { Owner = this, Title = "Gameplay Settings", Width = 460, SizeToContent = SizeToContent.Height, ResizeMode = ResizeMode.NoResize, WindowStartupLocation = WindowStartupLocation.CenterOwner, Content = body };
        save.Click += (_, _) => { try { RuntimeInstaller.SetPricing(root, pricing.IsChecked == true); SetStatus("Automatic admission pricing " + (pricing.IsChecked == true ? "ON" : "OFF") + " for " + label + "."); dialog.Close(); } catch (Exception ex) { ShowError(ex); } };
        dialog.ShowDialog();
    }
}
