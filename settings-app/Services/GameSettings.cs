using System.Globalization;
using System.Text;

namespace VendettaSettings.Services;

/// <summary>The game's settings, as in <c>settings.toml</c> (the game reads it at start; each line is explained in the
/// file). Saving changes only the values, in place: comments and lines added by hand stay.</summary>
public sealed class GameSettings
{
    public const int RefreshSmoothest = -1; // "smoothest": the highest multiple of 60 Hz the screen has
    public const int RefreshScreens = 0;    // the screen's own rate
    public const int RefreshAutomatic = -2; // "automatic": the screen's rate when it suits 60 frames, else the smoothest

    // [display]
    public string Mode = "borderless";      // borderless (the default) | window (fullscreen is no longer offered)
    /// <summary>The file said mode = "fullscreen": read as borderless; the page saves at once, so the file says so too.</summary>
    public bool WasFullscreen;
    public int Screen = 1;
    public bool Maximised = true;
    public int FullscreenWidth;             // 0 = the screen's own resolution
    public int FullscreenHeight;
    public int RefreshRate = RefreshAutomatic; // the default
    public bool Vsync = true;
    public string Shape = "widescreen";     // widescreen (the default) | 4:3 | stretch
    // [graphics]
    public string Renderer = "gpu";         // gpu | cpu
    public int Scale = 16;                  // 1 2 4 8 16 (16 the default)
    public string Filter = "fsr";           // fsr | smooth | blocky
    public int Sharpening = 75;             // 0-100
    public bool Sharp2D = true;             // the HUD, text and menus in the 3-D's detail
    public string Camera = "vendetta";      // the fight camera: vendetta (the game's own) | nomercy | wk2
    // [sound]
    public int Volume = 100;                // 0-100
    public bool Reverb = true;
    // [controls]
    public bool Multitap = true;            // up to 4 players (a multitap in port 2)
    public bool[] Vibration = { true, true, true, true }; // per player
    public int Keyboard = 0;                // the player the keyboard plays as: 1-4, 0 = nobody (the default)
    // [gameplay]
    public bool UnlockAll;                  // every wrestler, attire, arena and picture, the save unchanged
    public string MatchSpeed = "vendetta";  // the fight's speed: vendetta (the game's own) | nomercy (WWF No Mercy's)
    public bool CustomSpeed;                // CustomMatchSpeed instead of the preset
    public double CustomMatchSpeed = 1.0;   // MinSpeed-MaxSpeed, three decimals
    public bool SizeAccurate = true;        // every wrestler at their own size (on by default, also when the line is missing)
    public bool DefenceByArea = true;       // each body area's own defence (on by default, also when the line is missing)

    public const double MinSpeed = 0.75, MaxSpeed = 1.25;
    public const double NoMercySpeed = 0.86;   // WWF No Mercy's pace, measured against it
    /// <summary>The speed of a preset (vendetta / nomercy).</summary>
    public static double PresetSpeed(string preset) => preset == "nomercy" ? NoMercySpeed : 1.0;
    // [updates] (this program and the game)
    public bool CheckUpdates = true;        // ask GitHub for a newer version when this program or the game starts

    /// <summary>The same file the game writes when there is none.</summary>
    public const string DefaultFile =
        "# The game's settings. A settings program writes this file; you can also edit it by hand.\n" +
        "# A VENDETTA_* switch set in the environment wins over a line here.\n" +
        "\n" +
        "[display]\n" +
        "mode = \"borderless\"      # \"window\" or \"borderless\" (a frameless window the size of the screen)\n" +
        "screen = 1               # which screen: 1 = the main one\n" +
        "maximised = true         # start maximised (window only)\n" +
        "fullscreen_width = 0     # these three: only with the test switch VENDETTA_WINDOW=fullscreen\n" +
        "fullscreen_height = 0\n" +
        "refresh_rate = \"automatic\" # \"automatic\" (the screen's rate when it suits the game's 60 frames a\n" +
        "                         # second, else the smoothest rate it has), \"smoothest\" (the highest multiple of 60 Hz),\n" +
        "                         # 0 = the screen's own (no switch), or a number such as 60 or 120\n" +
        "vsync = true             # wait for the screen before showing each picture (no tearing)\n" +
        "shape = \"widescreen\"     # \"widescreen\" (matches at 16:9 with more of the arena; menus and movies 4:3),\n" +
        "                         # \"4:3\" (as on the PS2, bars at the sides) or \"stretch\" (fill the window)\n" +
        "\n" +
        "[graphics]\n" +
        "renderer = \"gpu\"         # \"gpu\" (the graphics card) or \"cpu\"\n" +
        "scale = 16               # how much sharper than the PS2: 1, 2, 4, 8 or 16 (16: four times its detail)\n" +
        "filter = \"fsr\"           # scaling to the window: \"fsr\", \"smooth\" or \"blocky\"\n" +
        "sharpening = 75          # 0-100, with \"fsr\"\n" +
        "sharp_2d = true          # the HUD, text and menus in the same detail as the 3-D (as PCSX2 upscales them); false = as on the PS2\n" +
        "camera = \"vendetta\"      # the camera in matches: \"vendetta\" (the game's own), \"nomercy\" (WWF No Mercy's\n" +
        "                         # style) or \"wk2\" (Wrestle Kingdom 2's style)\n" +
        "\n" +
        "[sound]\n" +
        "volume = 100             # 0-100\n" +
        "reverb = true            # the echo the PS2's sound chip adds in matches\n" +
        "\n" +
        "[controls]\n" +
        "multitap = true          # up to 4 players (a multitap in port 2, as on the PS2); false = 2 controllers\n" +
        "vibration_1 = true       # each player's controller vibrates (Xbox-style / XInput controllers)\n" +
        "vibration_2 = true\n" +
        "vibration_3 = true\n" +
        "vibration_4 = true\n" +
        "keyboard = 0             # which player the keyboard plays as (with their controller): 1-4, 0 = nobody\n" +
        "\n" +
        "[gameplay]\n" +
        "unlock_all = false       # every wrestler, attire, arena and picture for every player, with or without a save.\n" +
        "                         # The save itself is not changed (false = what the save has unlocked)\n" +
        "match_speed = \"vendetta\" # how fast the fight plays: \"vendetta\" (the game's own) or \"nomercy\" (WWF No Mercy's\n" +
        "                         # pace, 0.86); intros, menus and the end of a match keep the game's own speed\n" +
        "custom_speed = false     # true = custom_match_speed instead of match_speed\n" +
        "custom_match_speed = 1.000 # 0.750-1.250: 1.000 = the game's own speed, lower = slower\n" +
        "size_accurate_wrestlers = true # every wrestler at their own size (small, normal, big) in the fight, the intros\n" +
        "                         # and the victories; false = as on the PS2 (only with a normal-size wrestler in the fight)\n" +
        "defence_by_area = true   # each body area (head, body, arms, legs) uses its own defence, as the game's data sets\n" +
        "                         # it; false = as on the PS2 (only the whole-body defence, and only against head hits)\n" +
        "\n" +
        "[updates]\n" +
        "check_on_open = true     # check for a new version when the game or the settings program starts\n" +
        "\n" +
        "[play]\n" +
        "project = \"\"             # what the game plays when started on its own: a project (projects\\<name>), \"\" = the\n" +
        "                         # original game (no mods); the settings program's Play page sets it\n";

    public static GameSettings Load(string path)
    {
        var s = new GameSettings();
        if (!File.Exists(path))
            return s;
        foreach (var (key, value) in Parse(File.ReadAllLines(path)))
        {
            switch (key)
            {
                case "display.mode":
                    // fullscreen is no longer offered (borderless does the same): borderless
                    s.WasFullscreen = value.Equals("fullscreen", StringComparison.OrdinalIgnoreCase);
                    s.Mode = s.WasFullscreen ? "borderless" : OneOf(value, s.Mode, "window", "borderless");
                    break;
                case "display.screen": s.Screen = Int(value, s.Screen, 1, 16); break;
                case "display.maximised": s.Maximised = Bool(value, s.Maximised); break;
                case "display.fullscreen_width": s.FullscreenWidth = Int(value, s.FullscreenWidth, 0, 16384); break;
                case "display.fullscreen_height": s.FullscreenHeight = Int(value, s.FullscreenHeight, 0, 16384); break;
                case "display.refresh_rate":
                    s.RefreshRate = value.Equals("smoothest", StringComparison.OrdinalIgnoreCase) ? RefreshSmoothest
                        : value.Equals("automatic", StringComparison.OrdinalIgnoreCase) ? RefreshAutomatic
                        : Int(value, s.RefreshRate, 0, 1000);
                    break;
                case "display.vsync": s.Vsync = Bool(value, s.Vsync); break;
                case "display.shape": s.Shape = OneOf(value, s.Shape, "4:3", "stretch", "widescreen"); break;
                case "graphics.renderer": s.Renderer = OneOf(value, s.Renderer, "gpu", "cpu"); break;
                case "graphics.scale":
                    var scale = Int(value, s.Scale, 1, 16);
                    s.Scale = scale is 1 or 2 or 4 or 8 or 16 ? scale : s.Scale;
                    break;
                case "graphics.filter": s.Filter = OneOf(value, s.Filter, "fsr", "smooth", "blocky"); break;
                case "graphics.sharpening": s.Sharpening = Int(value, s.Sharpening, 0, 100); break;
                case "graphics.sharp_2d": s.Sharp2D = Bool(value, s.Sharp2D); break;
                case "graphics.camera": s.Camera = OneOf(value, s.Camera, "vendetta", "nomercy", "wk2"); break;
                case "sound.volume": s.Volume = Int(value, s.Volume, 0, 100); break;
                case "sound.reverb": s.Reverb = Bool(value, s.Reverb); break;
                case "controls.multitap": s.Multitap = Bool(value, s.Multitap); break;
                case "controls.vibration_1": s.Vibration[0] = Bool(value, s.Vibration[0]); break;
                case "controls.vibration_2": s.Vibration[1] = Bool(value, s.Vibration[1]); break;
                case "controls.vibration_3": s.Vibration[2] = Bool(value, s.Vibration[2]); break;
                case "controls.vibration_4": s.Vibration[3] = Bool(value, s.Vibration[3]); break;
                case "controls.keyboard": s.Keyboard = Int(value, s.Keyboard, 0, 4); break;
                case "gameplay.unlock_all": s.UnlockAll = Bool(value, s.UnlockAll); break;
                case "gameplay.match_speed": s.MatchSpeed = OneOf(value, s.MatchSpeed, "vendetta", "nomercy"); break;
                case "gameplay.custom_speed": s.CustomSpeed = Bool(value, s.CustomSpeed); break;
                case "gameplay.custom_match_speed": s.CustomMatchSpeed = Speed(value, s.CustomMatchSpeed); break;
                case "gameplay.size_accurate_wrestlers": s.SizeAccurate = Bool(value, s.SizeAccurate); break;
                case "gameplay.defence_by_area": s.DefenceByArea = Bool(value, s.DefenceByArea); break;
                case "updates.check_on_open": s.CheckUpdates = Bool(value, s.CheckUpdates); break;
            }
        }
        return s;
    }

    /// <summary>[play] project: the project last picked on the Play page ("" = the original game).</summary>
    public static string LoadProject(string path) =>
        File.Exists(path) ? Parse(File.ReadAllLines(path)).LastOrDefault(kv => kv.Key == "play.project").Value ?? "" : "";

    /// <summary>Writes [play] project alone (the other lines as they are).</summary>
    public static void SaveProject(string path, string project)
    {
        var lines = (File.Exists(path) ? File.ReadAllText(path) : DefaultFile).Replace("\r\n", "\n").Split('\n').ToList();
        if (lines.Count > 0 && lines[^1] == "")
            lines.RemoveAt(lines.Count - 1);
        SetLine(lines, "play", "project", Quote(project));
        var temp = path + ".new";
        File.WriteAllText(temp, string.Join("\n", lines) + "\n", new UTF8Encoding(false));
        File.Move(temp, path, overwrite: true);
    }

    /// <summary>Writes the values into the file (the default file first when there is none), each in its own line. With
    /// <c>since</c> (what the file held when it was last read or written here) only the values changed since then are
    /// written: a line the game changed meanwhile (the pause menu's camera) is never put back to an old value.</summary>
    public void Save(string path, GameSettings? since = null)
    {
        var exists = File.Exists(path);
        var lines = (exists ? File.ReadAllText(path) : DefaultFile)
            .Replace("\r\n", "\n").Split('\n').ToList();
        if (lines.Count > 0 && lines[^1] == "")
            lines.RemoveAt(lines.Count - 1);
        var before = exists && since != null ? since.Values().ToHashSet() : null;
        var changed = 0;
        foreach (var (section, key, value) in Values())
        {
            if (before != null && before.Contains((section, key, value)))
                continue;
            SetLine(lines, section, key, value);
            changed++;
        }
        if (exists && changed == 0)
            return;
        var text = string.Join("\n", lines) + "\n";
        var temp = path + ".new";
        File.WriteAllText(temp, text, new UTF8Encoding(false));
        File.Move(temp, path, overwrite: true);
    }

    /// <summary>Every value as the file writes it: (section, key, the value's text).</summary>
    public IEnumerable<(string Section, string Key, string Value)> Values()
    {
        return new (string Section, string Key, string Value)[]
        {
            ("display", "mode", Quote(Mode)),
            ("display", "screen", Screen.ToString(CultureInfo.InvariantCulture)),
            ("display", "maximised", Maximised ? "true" : "false"),
            ("display", "fullscreen_width", FullscreenWidth.ToString(CultureInfo.InvariantCulture)),
            ("display", "fullscreen_height", FullscreenHeight.ToString(CultureInfo.InvariantCulture)),
            ("display", "refresh_rate", RefreshRate == RefreshSmoothest ? Quote("smoothest")
                : RefreshRate == RefreshAutomatic ? Quote("automatic") : RefreshRate.ToString(CultureInfo.InvariantCulture)),
            ("display", "vsync", Vsync ? "true" : "false"),
            ("display", "shape", Quote(Shape)),
            ("graphics", "renderer", Quote(Renderer)),
            ("graphics", "scale", Scale.ToString(CultureInfo.InvariantCulture)),
            ("graphics", "filter", Quote(Filter)),
            ("graphics", "sharpening", Sharpening.ToString(CultureInfo.InvariantCulture)),
            ("graphics", "sharp_2d", Sharp2D ? "true" : "false"),
            ("graphics", "camera", Quote(Camera)),
            ("sound", "volume", Volume.ToString(CultureInfo.InvariantCulture)),
            ("sound", "reverb", Reverb ? "true" : "false"),
            ("controls", "multitap", Multitap ? "true" : "false"),
            ("controls", "vibration_1", Vibration[0] ? "true" : "false"),
            ("controls", "vibration_2", Vibration[1] ? "true" : "false"),
            ("controls", "vibration_3", Vibration[2] ? "true" : "false"),
            ("controls", "vibration_4", Vibration[3] ? "true" : "false"),
            ("controls", "keyboard", Keyboard.ToString(CultureInfo.InvariantCulture)),
            ("gameplay", "unlock_all", UnlockAll ? "true" : "false"),
            ("gameplay", "match_speed", Quote(MatchSpeed)),
            ("gameplay", "custom_speed", CustomSpeed ? "true" : "false"),
            ("gameplay", "custom_match_speed", SpeedText(CustomMatchSpeed)),
            ("gameplay", "size_accurate_wrestlers", SizeAccurate ? "true" : "false"),
            ("gameplay", "defence_by_area", DefenceByArea ? "true" : "false"),
            ("updates", "check_on_open", CheckUpdates ? "true" : "false"),
        };
    }

    /// <summary>The same values as another's.</summary>
    public bool SameAs(GameSettings other) => Values().SequenceEqual(other.Values());

    // --- the file's TOML: [section], key = "string" | number | true / false, # comments ---

    private static IEnumerable<(string Key, string Value)> Parse(IEnumerable<string> lines)
    {
        var section = "";
        foreach (var raw in lines)
        {
            var line = StripComment(raw).Trim();
            if (line.Length == 0)
                continue;
            if (line.StartsWith('[') && line.EndsWith(']'))
            {
                section = line[1..^1].Trim().ToLowerInvariant();
                continue;
            }
            var eq = line.IndexOf('=');
            if (eq < 0)
                continue;
            var key = line[..eq].Trim().ToLowerInvariant();
            var value = line[(eq + 1)..].Trim();
            if (value.Length >= 2 && value[0] == '"' && value[^1] == '"')
                value = value[1..^1];
            yield return (section.Length == 0 ? key : section + "." + key, value);
        }
    }

    private static string StripComment(string line)
    {
        var inString = false;
        for (int i = 0; i < line.Length; i++)
        {
            if (line[i] == '"')
                inString = !inString;
            else if (line[i] == '#' && !inString)
                return line[..i];
        }
        return line;
    }

    /// <summary>Replaces the value of <c>key</c> in <c>[section]</c>, keeping the line's spacing and comment; adds the line
    /// (and the section) when missing.</summary>
    private static void SetLine(List<string> lines, string section, string key, string value)
    {
        var current = "";
        int sectionEnd = -1;
        for (int i = 0; i < lines.Count; i++)
        {
            var trimmed = StripComment(lines[i]).Trim();
            if (trimmed.StartsWith('[') && trimmed.EndsWith(']'))
            {
                current = trimmed[1..^1].Trim().ToLowerInvariant();
                continue;
            }
            if (current != section)
                continue;
            // a setting's line, or an indented comment line carrying on the comment of the one above
            if (trimmed.Length > 0 || (sectionEnd == i - 1 && IsCommentCarryOn(lines[i])))
                sectionEnd = i;
            var eq = trimmed.IndexOf('=');
            if (eq < 0 || !trimmed[..eq].Trim().Equals(key, StringComparison.OrdinalIgnoreCase))
                continue;
            lines[i] = WithValue(lines[i], value);
            return;
        }
        // a missing line comes with its comment from the default file
        var added = DefaultLines(section, key) is { Count: > 0 } block
            ? block.Select((line, n) => n == 0 ? WithValue(line, value) : line).ToList()
            : new List<string> { $"{key} = {value}" };
        if (sectionEnd < 0)
        {
            if (lines.Count > 0 && lines[^1].Trim().Length > 0)
                lines.Add("");
            lines.Add($"[{section}]");
            lines.AddRange(added);
        }
        else
            lines.InsertRange(sectionEnd + 1, added);
    }

    private static bool IsCommentCarryOn(string line) => line.StartsWith(' ') && line.TrimStart().StartsWith('#');

    /// <summary>The line's value replaced, its spacing and comment kept.</summary>
    private static string WithValue(string line, string value)
    {
        var valueStart = line.IndexOf('=') + 1;
        while (valueStart < line.Length && line[valueStart] == ' ')
            valueStart++;
        var body = StripComment(line);
        var oldValue = body[valueStart..].TrimEnd();
        var comment = line[(valueStart + oldValue.Length)..];
        // keep the comment's column where the old value was padded to it
        if (comment.StartsWith(' ') && value.Length != oldValue.Length)
        {
            var spaces = comment.Length - comment.TrimStart(' ').Length;
            comment = new string(' ', Math.Max(1, spaces + oldValue.Length - value.Length)) + comment.TrimStart(' ');
        }
        return line[..valueStart] + value + comment;
    }

    /// <summary>A setting's line in the default file and the comment lines carrying on below it; empty when it has none.</summary>
    private static List<string> DefaultLines(string section, string key)
    {
        var lines = DefaultFile.Split('\n');
        var current = "";
        for (int i = 0; i < lines.Length; i++)
        {
            var trimmed = StripComment(lines[i]).Trim();
            if (trimmed.StartsWith('[') && trimmed.EndsWith(']'))
            {
                current = trimmed[1..^1].Trim().ToLowerInvariant();
                continue;
            }
            var eq = trimmed.IndexOf('=');
            if (current != section || eq < 0 || !trimmed[..eq].Trim().Equals(key, StringComparison.OrdinalIgnoreCase))
                continue;
            var block = new List<string> { lines[i] };
            while (i + 1 < lines.Length && IsCommentCarryOn(lines[i + 1]))
                block.Add(lines[++i]);
            return block;
        }
        return new List<string>();
    }

    private static string Quote(string text) => "\"" + text + "\"";

    private static string OneOf(string value, string fallback, params string[] words) =>
        words.FirstOrDefault(w => w.Equals(value, StringComparison.OrdinalIgnoreCase)) ?? fallback;

    private static int Int(string value, int fallback, int min, int max) =>
        int.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out var n) && n >= min && n <= max ? n : fallback;

    /// <summary>A speed as written in the file and shown in the program: three decimals, within the range.</summary>
    public static string SpeedText(double speed) =>
        Math.Clamp(Math.Round(speed, 3), MinSpeed, MaxSpeed).ToString("0.000", CultureInfo.InvariantCulture);

    private static double Speed(string value, double fallback) =>
        double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out var n) && double.IsFinite(n)
            ? Math.Clamp(Math.Round(n, 3), MinSpeed, MaxSpeed) : fallback;

    private static bool Bool(string value, bool fallback) =>
        value.Equals("true", StringComparison.OrdinalIgnoreCase) ? true
        : value.Equals("false", StringComparison.OrdinalIgnoreCase) ? false : fallback;
}
