using System.ComponentModel;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using VendettaSettings.Services;

namespace VendettaSettings.ViewModels;

/// <summary>One entry of a drop-down list.</summary>
public sealed record Choice(string Label, int Value, int Value2 = 0);

/// <summary>The Settings page: every change is written to settings.toml at once (the game reads it when it starts; the
/// camera also while it runs). Only the lines changed here are written, and a change made to the file meanwhile (the
/// game's pause menu writes the camera) is shown here at once.</summary>
public partial class SettingsViewModel : ObservableObject
{
    private static readonly int[] Scales = { 1, 2, 4, 8, 16 };
    private static readonly string[] Modes = { "window", "borderless" };
    private static readonly string[] Filters = { "fsr", "smooth", "blocky" };
    private static readonly string[] Cameras = { "vendetta", "nomercy", "wk2" };
    private static readonly string[] SpeedPresets = { "vendetta", "nomercy" };

    // the properties that are settings (a change is saved); the others are worked out from them
    private static readonly HashSet<string> Saved = new()
    {
        nameof(ModeIndex), nameof(Screen), nameof(Maximised), nameof(Resolution), nameof(Refresh), nameof(VsyncIndex),
        nameof(ShapeIndex), nameof(RendererIndex), nameof(ScaleIndex), nameof(FilterIndex), nameof(Sharpening),
        nameof(Volume), nameof(Reverb), nameof(Multitap), nameof(Vibration1), nameof(Vibration2), nameof(Vibration3),
        nameof(Vibration4), nameof(Sharp2D), nameof(KeyboardIndex), nameof(CheckUpdates), nameof(CameraIndex),
        nameof(UnlockAll), nameof(MatchSpeedIndex), nameof(CustomSpeed), nameof(CustomMatchSpeed), nameof(SizeAccurate), nameof(DefenceByArea),
    };

    private readonly GameFolder _folder;
    private readonly bool _readOnly;
    private readonly IReadOnlyList<Displays.Screen> _screens;
    private bool _loading;
    private GameSettings _onDisk;                    // what the file held when last read or written here
    private FileSystemWatcher? _watcher;
    private Avalonia.Threading.DispatcherTimer? _reread;

    public SettingsViewModel(GameFolder folder, bool readOnly)
    {
        _folder = folder;
        _readOnly = readOnly;
        _screens = Displays.Find();
        var settings = GameSettings.Load(folder.SettingsPath);
        _onDisk = settings;
        Load(settings);
        if (settings.WasFullscreen)
            Save(all: true); // the file said fullscreen: it says borderless from now on
        WatchFile();
        UpdatePads();
        if (!readOnly)
        {
            // which controllers are plugged in, for the Controls page (asking XInput about an empty slot is slow, so
            // every 2 s)
            var timer = new Avalonia.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
            timer.Tick += (_, _) => UpdatePads();
            timer.Start();
        }
    }

    // the Controls page: what each player has (the game gives the Xbox-style controllers out in order)
    [ObservableProperty] private string _pad1 = "";
    [ObservableProperty] private string _pad2 = "";
    [ObservableProperty] private string _pad3 = "";
    [ObservableProperty] private string _pad4 = "";
    [ObservableProperty] private bool _pad1In;
    [ObservableProperty] private bool _pad2In;
    [ObservableProperty] private bool _pad3In;
    [ObservableProperty] private bool _pad4In;

    private void UpdatePads()
    {
        var count = Controllers.XInputCount();
        bool Keyboard(int player) => KeyboardIndex == player;
        string Pad(int player) =>
            player >= 2 && !Multitap ? "Off (2 players)"
            : player < count ? (Keyboard(player) ? "Xbox-style controller + the keyboard" : "Xbox-style controller")
            : Keyboard(player) ? "The keyboard" : "Not plugged in";
        bool In(int player) => (player < 2 || Multitap) && (player < count || Keyboard(player));
        Pad1 = Pad(0);
        Pad2 = Pad(1);
        Pad3 = Pad(2);
        Pad4 = Pad(3);
        Pad1In = In(0);
        Pad2In = In(1);
        Pad3In = In(2);
        Pad4In = In(3);
    }

    partial void OnMultitapChanged(bool value) => UpdatePads();
    partial void OnKeyboardIndexChanged(int value) => UpdatePads();

    // the Play page's "how it will open"
    public string SummaryWindow => ModeIndex switch
    {
        1 => "Borderless",
        _ => Maximised ? "Window · maximised" : "Window",
    };

    public string SummaryPicture =>
        (ShapeIndex switch { 1 => "4:3", 2 => "Stretched", _ => "Widescreen" }) + " · " +
        (RendererIndex == 0 ? $"graphics card · {Scales[Math.Clamp(ScaleIndex, 0, 4)]}×" : "CPU");

    public string SummaryPlayers =>
        (Multitap ? "Up to 4" : "2") + " · vibration " +
        (Vibration1 || Vibration2 || Vibration3 || Vibration4 ? "on" : "off");

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(IsDisplayTab), nameof(IsGraphicsTab), nameof(IsSoundTab), nameof(IsControlsTab),
        nameof(IsGameplayTab))]
    private int _tabIndex;

    public bool IsDisplayTab => TabIndex == 0;
    public bool IsGraphicsTab => TabIndex == 1;
    public bool IsSoundTab => TabIndex == 2;
    public bool IsControlsTab => TabIndex == 3;
    public bool IsGameplayTab => TabIndex == 4;

    // Display
    [ObservableProperty] private int _modeIndex;
    [ObservableProperty] private List<Choice> _screenChoices = new();
    [ObservableProperty] private Choice? _screen;
    [ObservableProperty] private bool _maximised;
    [ObservableProperty] private List<Choice> _resolutionChoices = new();
    [ObservableProperty] private Choice? _resolution;
    [ObservableProperty] private List<Choice> _refreshChoices = new();
    [ObservableProperty] private Choice? _refresh;
    [ObservableProperty] private int _vsyncIndex;
    [ObservableProperty] private int _shapeIndex;
    // Graphics
    [ObservableProperty] private int _rendererIndex;
    [ObservableProperty] private int _scaleIndex;
    [ObservableProperty] private int _filterIndex;
    [ObservableProperty] private double _sharpening;
    [ObservableProperty] private bool _sharp2D;
    /// <summary>The fight camera: 0 Def Jam Vendetta (the game's own), 1 WWF No Mercy, 2 Wrestle Kingdom 2.</summary>
    [ObservableProperty] private int _cameraIndex;
    [ObservableProperty] private bool _checkUpdates = true;
    // Sound
    [ObservableProperty] private double _volume;
    [ObservableProperty] private bool _reverb;
    // Controls
    // Gameplay
    [ObservableProperty] private bool _unlockAll;
    [ObservableProperty] private bool _sizeAccurate = true;
    [ObservableProperty] private bool _defenceByArea = true;
    /// <summary>The match speed preset: 0 Def Jam Vendetta (the game's own), 1 WWF No Mercy.</summary>
    [ObservableProperty] private int _matchSpeedIndex;
    /// <summary>Custom speed: the slider / box instead of the preset.</summary>
    [ObservableProperty] private bool _customSpeed;
    [ObservableProperty] private double _customMatchSpeed = 1.0;
    /// <summary>The box beside the slider: typed speeds are used as soon as they read as a number.</summary>
    [ObservableProperty] private string _customSpeedText = "1.000";
    private bool _typing;

    public double MinSpeed => GameSettings.MinSpeed;
    public double MaxSpeed => GameSettings.MaxSpeed;
    public bool PresetEnabled => !CustomSpeed;

    // turning Custom speed on starts it from the preset's speed (off goes back to the preset itself)
    partial void OnCustomSpeedChanged(bool value)
    {
        OnPropertyChanged(nameof(PresetEnabled));
        if (value && !_loading)
            CustomMatchSpeed = GameSettings.PresetSpeed(SpeedPresets[Math.Clamp(MatchSpeedIndex, 0, 1)]);
    }

    // three decimals; the box follows the slider (not while it is being typed in)
    partial void OnCustomMatchSpeedChanged(double value)
    {
        var rounded = Math.Clamp(Math.Round(value, 3), GameSettings.MinSpeed, GameSettings.MaxSpeed);
        if (rounded != value)
        {
            CustomMatchSpeed = rounded;
            return;
        }
        if (!_typing)
            CustomSpeedText = GameSettings.SpeedText(value);
    }

    partial void OnCustomSpeedTextChanged(string value)
    {
        if (_loading || !double.TryParse(value.Trim(), System.Globalization.NumberStyles.Float,
                System.Globalization.CultureInfo.InvariantCulture, out var typed) || !double.IsFinite(typed))
            return;
        _typing = true;
        try
        {
            CustomMatchSpeed = typed;
        }
        finally
        {
            _typing = false;
        }
    }

    /// <summary>When the box is left: shows the speed in use (out of range or not a number: the speed it had).</summary>
    public void TidySpeedText() => CustomSpeedText = GameSettings.SpeedText(CustomMatchSpeed);
    [ObservableProperty] private bool _multitap;
    [ObservableProperty] private int _keyboardIndex;   // 0-3 = players 1-4, 4 = nobody
    [ObservableProperty] private bool _vibration1;
    [ObservableProperty] private bool _vibration2;
    [ObservableProperty] private bool _vibration3;
    [ObservableProperty] private bool _vibration4;

    [ObservableProperty] private string _status = "";

    public bool IsWindowMode => ModeIndex == 0;

    public string ModeHint => ModeIndex switch
    {
        1 => "A window with no frame that covers the whole screen; switching apps is instant",
        _ => "A normal window you can move and resize",
    };

    public string MaximisedHint => IsWindowMode
        ? "Opens filling the screen, title bar kept"
        : "Only for Window: Borderless already fills the screen";

    // the screen's own resolution and refresh rate are kept (the game no longer switches them): the fullscreen values
    // in the file are kept as they are, for the test switch VENDETTA_WINDOW=fullscreen
    private Displays.Screen? CurrentScreen =>
        Screen is { } chosen ? _screens.FirstOrDefault(s => s.Number == chosen.Value) : _screens.FirstOrDefault();

    public string VsyncHint => VsyncIndex == 1
        ? "No tearing: each frame waits for the screen. With G-Sync or FreeSync, smooth at any rate."
        : "The lowest delay; fast moves can tear.";

    public string ShapeHint => ShapeIndex switch
    {
        1 => "As on the PS2: black bars at the sides of a wide screen.",
        2 => "Fills a wide screen, but everyone looks wider.",
        _ => "Matches at 16:9 with more of the arena; menus and movies stay 4:3. New: tested in the warehouse arena so far.",
    };

    public string RendererHint => RendererIndex == 0 ? "Default: sharp and fast"
        : "Slower, 1× only. S-WORD, DABO, the cage, the six-sided ring and mods' models and pictures don't show";

    public string ScaleHint => RendererIndex == 1 ? "The CPU draws at 1×" : ScaleIndex switch
    {
        0 => "As sharp as the PS2",
        1 => "A little sharper",
        2 => "Sharp",
        3 => "Very sharp, lighter on the graphics card",
        _ => "Default: sharpest, four times the PS2's detail",
    };

    public string FilterHint => FilterIndex switch
    {
        1 => "Soft, like a TV",
        2 => "Hard pixels, like an emulator with no filter",
        _ => "Default: smooth and crisp at any window size",
    };

    public string SharpeningText => $"{(int)Math.Round(Sharpening)}%";
    public string VolumeText => $"{(int)Math.Round(Volume)}%";
    public bool SharpeningEnabled => FilterIndex == 0;

    /// <summary>A short line for the Play page: how the game will open.</summary>
    public string Summary
    {
        get
        {
            var mode = ModeIndex switch
            {
                1 => "Borderless",
                _ => Maximised ? "Maximised" : "Window",
            };
            var renderer = RendererIndex == 0 ? $"graphics card · {Scales[Math.Clamp(ScaleIndex, 0, 4)]}×" : "CPU";
            return $"{mode} · {renderer}";
        }
    }

    protected override void OnPropertyChanged(PropertyChangedEventArgs e)
    {
        base.OnPropertyChanged(e);
        if (e.PropertyName is nameof(Screen) or nameof(Resolution) && !_loading)
            RebuildChoices();
        if (e.PropertyName is { } name && Saved.Contains(name))
        {
            foreach (var derived in new[]
                     {
                         nameof(IsWindowMode), nameof(ModeHint), nameof(MaximisedHint),
                         nameof(VsyncHint), nameof(ShapeHint), nameof(RendererHint), nameof(ScaleHint), nameof(FilterHint),
                         nameof(SharpeningText), nameof(VolumeText), nameof(SharpeningEnabled), nameof(Summary),
                         nameof(SummaryWindow), nameof(SummaryPicture), nameof(SummaryPlayers),
                     })
                base.OnPropertyChanged(new PropertyChangedEventArgs(derived));
            Save();
        }
    }

    [RelayCommand]
    private void ResetToDefaults()
    {
        Load(new GameSettings());
        Save();
        Status = "Back to the defaults.";
    }

    private void Load(GameSettings s)
    {
        _loading = true;
        try
        {
            ModeIndex = Math.Max(0, Array.IndexOf(Modes, s.Mode));
            ScreenChoices = _screens.Select(sc => new Choice(
                    $"Screen {sc.Number} · {sc.Current.Width} × {sc.Current.Height} · {sc.Current.Rate} Hz{(sc.Primary ? " (main)" : "")}",
                    sc.Number))
                .ToList();
            if (ScreenChoices.All(c => c.Value != s.Screen))
                ScreenChoices = ScreenChoices.Append(new Choice($"Screen {s.Screen} · not connected (the main one is used)", s.Screen)).ToList();
            Screen = ScreenChoices.First(c => c.Value == s.Screen);
            Maximised = s.Maximised;
            RebuildChoices(s.FullscreenWidth, s.FullscreenHeight, s.RefreshRate);
            VsyncIndex = s.Vsync ? 1 : 0;
            ShapeIndex = s.Shape == "4:3" ? 1 : s.Shape == "stretch" ? 2 : 0; // 0 widescreen (the default), 1 4:3, 2 stretched
            RendererIndex = s.Renderer == "cpu" ? 1 : 0;
            ScaleIndex = Math.Max(0, Array.IndexOf(Scales, s.Scale));
            FilterIndex = Math.Max(0, Array.IndexOf(Filters, s.Filter));
            Sharpening = s.Sharpening;
            Sharp2D = s.Sharp2D;
            CameraIndex = Math.Max(0, Array.IndexOf(Cameras, s.Camera));
            Volume = s.Volume;
            Reverb = s.Reverb;
            Multitap = s.Multitap;
            Vibration1 = s.Vibration[0];
            Vibration2 = s.Vibration[1];
            Vibration3 = s.Vibration[2];
            Vibration4 = s.Vibration[3];
            KeyboardIndex = s.Keyboard is >= 1 and <= 4 ? s.Keyboard - 1 : 4;
            UnlockAll = s.UnlockAll;
            MatchSpeedIndex = Math.Max(0, Array.IndexOf(SpeedPresets, s.MatchSpeed));
            CustomSpeed = s.CustomSpeed;
            CustomMatchSpeed = s.CustomMatchSpeed;
            SizeAccurate = s.SizeAccurate;
            DefenceByArea = s.DefenceByArea;
            CustomSpeedText = GameSettings.SpeedText(s.CustomMatchSpeed);
            CheckUpdates = s.CheckUpdates;
        }
        finally
        {
            _loading = false;
        }
        foreach (var name in new[] { nameof(ModeHint), nameof(Summary), nameof(PresetEnabled) })
            base.OnPropertyChanged(new PropertyChangedEventArgs(name));
    }

    private (int W, int H) FullscreenSize(Displays.Screen screen) =>
        Resolution is { Value: > 0 } r ? (r.Value, r.Value2) : (screen.Current.Width, screen.Current.Height);

    /// <summary>The resolutions and refresh rates of the chosen screen (keeping what is chosen).</summary>
    private void RebuildChoices() => RebuildChoices(Resolution?.Value ?? 0, Resolution?.Value2 ?? 0, Refresh?.Value ?? GameSettings.RefreshAutomatic);

    private void RebuildChoices(int width, int height, int rate)
    {
        var wasLoading = _loading;
        _loading = true;
        try
        {
            var screen = CurrentScreen;
            var sizes = new List<Choice>
            {
                new(screen is { } s0 ? $"Same as the screen · {s0.Current.Width} × {s0.Current.Height}" : "Same as the screen", 0),
            };
            if (screen != null)
                sizes.AddRange(screen.Modes
                    .Where(m => m.Width >= 1024 && !(m.Width == screen.Current.Width && m.Height == screen.Current.Height))
                    .Select(m => (m.Width, m.Height)).Distinct()
                    .OrderByDescending(m => m.Width * m.Height)
                    .Select(m => new Choice($"{m.Width} × {m.Height}", m.Width, m.Height)));
            if (width > 0 && sizes.All(c => c.Value != width || c.Value2 != height))
                sizes.Add(new Choice($"{width} × {height} · not on this screen", width, height));
            ResolutionChoices = sizes;
            Resolution = sizes.FirstOrDefault(c => c.Value == width && c.Value2 == height) ?? sizes[0];

            var rates = new List<Choice>();
            if (screen != null)
            {
                var (w, h) = FullscreenSize(screen);
                rates.Add(new Choice($"Automatic · {screen.AutomaticAt(w, h)} Hz", GameSettings.RefreshAutomatic));
                rates.Add(new Choice($"Smoothest · {screen.SmoothestAt(w, h)} Hz", GameSettings.RefreshSmoothest));
                rates.AddRange(screen.RatesAt(w, h).Select(r => new Choice($"{r} Hz", r)));
                rates.Add(new Choice($"The screen's own · {screen.Current.Rate} Hz", GameSettings.RefreshScreens));
            }
            else
            {
                rates.Add(new Choice("Automatic", GameSettings.RefreshAutomatic));
                rates.Add(new Choice("Smoothest", GameSettings.RefreshSmoothest));
                rates.Add(new Choice("The screen's own", GameSettings.RefreshScreens));
            }
            if (rates.All(c => c.Value != rate))
                rates.Add(new Choice($"{rate} Hz · not on this screen (the closest is used)", rate));
            RefreshChoices = rates;
            Refresh = rates.First(c => c.Value == rate);
        }
        finally
        {
            _loading = wasLoading;
        }
        base.OnPropertyChanged(new PropertyChangedEventArgs(nameof(Summary)));
    }

    private GameSettings Current() => new()
    {
        Mode = Modes[Math.Clamp(ModeIndex, 0, 1)],
        Screen = Screen?.Value ?? 1,
        Maximised = Maximised,
        FullscreenWidth = Resolution?.Value ?? 0,
        FullscreenHeight = Resolution?.Value2 ?? 0,
        RefreshRate = Refresh?.Value ?? GameSettings.RefreshAutomatic,
        Vsync = VsyncIndex == 1,
        Shape = ShapeIndex switch { 1 => "4:3", 2 => "stretch", _ => "widescreen" },
        Renderer = RendererIndex == 1 ? "cpu" : "gpu",
        Scale = Scales[Math.Clamp(ScaleIndex, 0, 4)],
        Filter = Filters[Math.Clamp(FilterIndex, 0, 2)],
        Sharpening = (int)Math.Round(Sharpening),
        Sharp2D = Sharp2D,
        Camera = Cameras[Math.Clamp(CameraIndex, 0, 2)],
        Volume = (int)Math.Round(Volume),
        Reverb = Reverb,
        Multitap = Multitap,
        Vibration = new[] { Vibration1, Vibration2, Vibration3, Vibration4 },
        Keyboard = KeyboardIndex is >= 0 and <= 3 ? KeyboardIndex + 1 : 0,
        UnlockAll = UnlockAll,
        MatchSpeed = SpeedPresets[Math.Clamp(MatchSpeedIndex, 0, 1)],
        CustomSpeed = CustomSpeed,
        CustomMatchSpeed = CustomMatchSpeed,
        SizeAccurate = SizeAccurate,
        DefenceByArea = DefenceByArea,
        CheckUpdates = CheckUpdates,
    };

    private void Save(bool all = false)
    {
        if (_loading || _readOnly)
            return;
        try
        {
            var now = Current();
            var cameraOnly = now.Values().Except(_onDisk.Values()).Select(v => v.Key).SequenceEqual(new[] { "camera" });
            now.Save(_folder.SettingsPath, all ? null : _onDisk);
            _onDisk = now;
            Status = cameraOnly ? "Saved. A game that's running uses it straight away." : "Saved. Used the next time the game starts.";
        }
        catch (Exception ex)
        {
            Status = $"Couldn't save {_folder.SettingsPath}: {ex.Message}";
        }
    }

    // the file changed on disk (the game's pause menu, or a hand edit): read again, shown when its values differ
    private void WatchFile()
    {
        var path = _folder.SettingsPath;
        var folder = Path.GetDirectoryName(path);
        if (string.IsNullOrEmpty(folder) || !Directory.Exists(folder))
            return;
        _reread = new Avalonia.Threading.DispatcherTimer { Interval = TimeSpan.FromMilliseconds(300) };
        _reread.Tick += (_, _) =>
        {
            _reread.Stop();
            Reread();
        };
        try
        {
            _watcher = new FileSystemWatcher(folder, Path.GetFileName(path))
            {
                NotifyFilter = NotifyFilters.LastWrite | NotifyFilters.FileName | NotifyFilters.Size,
            };
            FileSystemEventHandler changed = (_, _) => Avalonia.Threading.Dispatcher.UIThread.Post(() =>
            {
                _reread.Stop();
                _reread.Start();
            });
            _watcher.Changed += changed;
            _watcher.Created += changed;
            _watcher.Renamed += (s, e) => changed(s, e);
            _watcher.EnableRaisingEvents = true;
        }
        catch (Exception)
        {
            _watcher = null; // (no watching: the page shows the file as it was when opened)
        }
    }

    /// <summary>The file read again (the watcher does it; the self-test calls it straight).</summary>
    public void RereadFile() => Reread();

    private void Reread()
    {
        GameSettings disk;
        try
        {
            if (!File.Exists(_folder.SettingsPath))
                return;
            disk = GameSettings.Load(_folder.SettingsPath);
        }
        catch (IOException)
        {
            _reread?.Start(); // being written: a moment later
            return;
        }
        if (disk.SameAs(_onDisk))
            return;
        var cameraOnly = disk.Values().Except(_onDisk.Values()).Select(v => v.Key).SequenceEqual(new[] { "camera" });
        _onDisk = disk;
        Load(disk);
        Status = cameraOnly ? "The camera was changed in the game." : "The settings file was changed: shown as it is now.";
    }
}
