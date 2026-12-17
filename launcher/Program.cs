using System.Diagnostics;
using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using Microsoft.Win32;

namespace DriverSF;

internal static class Program
{
    [STAThread]
    static int Main(string[] args)
    {
        if (args.Contains("--self-test")) return SelfTest();
        ApplicationConfiguration.Initialize();
        try { Application.Run(new Launcher(FindRoot())); return 0; }
        catch (Exception e) { MessageBox.Show(e.Message, "DriverSFRecomp"); return 1; }
    }
    static string FindRoot()
    {
        for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
            if (File.Exists(Path.Combine(dir.FullName, "DriverSFRecomp_manifest.toml"))) return dir.FullName;
        throw new DirectoryNotFoundException("Place the launcher inside the DriverSFRecomp project.");
    }
    static int SelfTest()
    {
        string path = Path.Combine(Path.GetTempPath(), Guid.NewGuid() + ".toml");
        try {
            File.WriteAllText(path, "[gpu]\nvsync = false\n[unrelated]\nkeep = 42\n");
            var config = new GameConfig(path);
            config.Set("gpu", "vsync", "true");
            config.Set("ui", "window_width", "1920");
            config.Set("hid", "keybind_a", GameConfig.Quote("Space,Shift+Up"));
            config.Set("hid", "keybind_guide", GameConfig.Quote(""));
            config.Set("test", "quoted", GameConfig.Quote("a#b\"c\\d"));
            config.Set("gpu.d3d12", "adapter", "-1");
            config.Set("gpu.vulkan", "device", "2");
            config.Save();
            var reread = new GameConfig(path);
            if (reread.Get("gpu", "vsync", "") != "true" ||
                reread.Get("ui", "window_width", "") != "1920" ||
                reread.Get("unrelated", "keep", "") != "42" ||
                reread.Get("hid", "keybind_a", "") != "Space,Shift+Up" ||
                reread.Get("hid", "keybind_guide", "fallback") != "" ||
                reread.Get("test", "quoted", "") != "a#b\"c\\d" ||
                reread.Get("gpu.d3d12", "adapter", "") != "-1" ||
                reread.Get("gpu.vulkan", "device", "") != "2") return 2;
            ApplicationConfiguration.Initialize();
            string testRoot = Path.Combine(Path.GetTempPath(), "DriverSFLauncher-" + Guid.NewGuid());
            try {
                using var launcher = new Launcher(testRoot);
                launcher.VerifySettingsControls();
            } finally { if (Directory.Exists(testRoot)) Directory.Delete(testRoot, true); }
            return 0;
        } finally { File.Delete(path); }
    }
}

internal sealed class GameConfig
{
    readonly string path;
    readonly List<string> lines;
    public GameConfig(string path) { this.path = path; lines = File.Exists(path) ? File.ReadAllLines(path).ToList() : []; }
    static string? Section(string line)
    {
        line = line.Trim();
        if (!line.StartsWith('[') || line.StartsWith("[[")) return null;
        int end = line.IndexOf(']');
        return end > 0 ? line[1..end].Trim().Trim('"', '\'') : null;
    }
    static bool Matches(string line, string key) {
        var pos = line.IndexOf('=');
        return pos >= 0 && line[..pos].Trim().Trim('"', '\'') == key;
    }
    public static string Quote(string value) => JsonSerializer.Serialize(value, new JsonSerializerOptions { Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping });
    public string Get(string section, string key, string fallback)
    {
        string? current = null;
        foreach (var line in lines) {
            if (Section(line) is string header) current = header;
            else if (current == section && Matches(line, key)) {
                var value = line[(line.IndexOf('=')+1)..].Trim();
                if (value.StartsWith('"')) {
                    bool escaped = false;
                    for (int i = 1; i < value.Length; i++) {
                        if (escaped) { escaped = false; continue; }
                        if (value[i] == '\\') { escaped = true; continue; }
                        if (value[i] == '"') {
                            try { return JsonSerializer.Deserialize<string>(value[..(i+1)]) ?? fallback; }
                            catch (JsonException) { return fallback; }
                        }
                    }
                    return fallback;
                }
                if (value.StartsWith('\'')) {
                    int end = value.IndexOf('\'', 1);
                    return end >= 1 ? value[1..end] : fallback;
                }
                return value.Split('#')[0].Trim();
            }
        }
        return fallback;
    }
    public void Set(string section, string key, string value)
    {
        int start = lines.FindIndex(l => Section(l) == section);
        if (start < 0) { lines.Add(""); lines.Add("[" + section + "]"); lines.Add(key + " = " + value); return; }
        int end = lines.FindIndex(start+1, l => l.TrimStart().StartsWith('['));
        if (end < 0) end = lines.Count;
        for (int i=start+1; i<end; i++) if (Matches(lines[i], key)) { lines[i] = key + " = " + value; return; }
        lines.Insert(end, key + " = " + value);
    }
    public void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        string temp = path + "." + Guid.NewGuid() + ".tmp";
        try { File.WriteAllLines(temp, lines, new UTF8Encoding(false)); File.Move(temp,path,true); }
        finally { if (File.Exists(temp)) File.Delete(temp); }
    }
}

internal sealed class Launcher : Form
{
    readonly string root, configPath, launcherConfigPath;
    readonly Label lastSession = new() { AutoSize=true, MaximumSize=new Size(650,0) };
    readonly Color bg = Color.FromArgb(13,16,21), panel = Color.FromArgb(23,28,36), ink = Color.FromArgb(231,236,243), accent = Color.FromArgb(255,174,52);
    readonly Dictionary<string, Control> controls = new();
    readonly ErrorProvider bindingErrors = new() { BlinkStyle=ErrorBlinkStyle.NeverBlink };
    readonly Panel pagesHost = new() { Dock=DockStyle.Fill };
    readonly FlowLayoutPanel navigation = new() { Dock=DockStyle.Fill, FlowDirection=FlowDirection.TopDown, WrapContents=false, AutoScroll=true };
    readonly Dictionary<string,FlowLayoutPanel> pages = new();
    readonly Dictionary<string,Button> navButtons = new();
    readonly Label pageTitle = new() { Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft };
    readonly Label dashboard = new() { AutoSize=true, MaximumSize=new Size(680,0) };
    readonly Label setupStatus = new() { AutoSize=true, MaximumSize=new Size(680,0) };
    readonly Label runtimeStatus = new() { AutoSize=true, MaximumSize=new Size(680,0) };
    readonly TextBox logView = new() { Multiline=true, ReadOnly=true, ScrollBars=ScrollBars.Both, WordWrap=false, Width=680, Height=300 };
    readonly System.Windows.Forms.Timer logTimer = new() { Interval=2000 };
    readonly Button stop = new() { Text="Close game", Width=112, Height=44 };
    readonly List<Control> locked = new();
    string activePage = "";
    string? activeLogPrefix;
    string lastLogText = "";
    string? verifiedPath;
    readonly Label status = new() { AutoSize=false, Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft };
    readonly Button play = new() { Text="PLAY  >", Width=150, Height=44 };
    readonly Button save = new() { Text="Save settings", Width=145, Height=44 };
    readonly TextBox assets = new() { Width=440 };
    readonly Label sourceStatus = new() { AutoSize=true, MaximumSize=new Size(650,0) };
    Process? game;
    public Launcher(string root)
    {
        this.root=root; configPath=Path.Combine(root,"config","game.toml"); launcherConfigPath=Path.Combine(root,"config","launcher.toml");
        Text="Driver: San Francisco | Recomp"; Size=new Size(1220,820); MinimumSize=new Size(1000,680);
        StartPosition=FormStartPosition.CenterScreen; BackColor=bg; ForeColor=ink; Font=new Font("Segoe UI",10);
        AutoScaleMode=AutoScaleMode.Dpi; bindingErrors.ContainerControl=this;
        var layout=new TableLayoutPanel { Dock=DockStyle.Fill, ColumnCount=2, RowCount=1, BackColor=bg, Margin=new Padding(0) };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,220));
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        var sidebar=new TableLayoutPanel { Dock=DockStyle.Fill, BackColor=panel, RowCount=3, ColumnCount=1, Padding=new Padding(16), Margin=new Padding(0) };
        sidebar.RowStyles.Add(new RowStyle(SizeType.Absolute,112));
        sidebar.RowStyles.Add(new RowStyle(SizeType.Percent,100));
        sidebar.RowStyles.Add(new RowStyle(SizeType.Absolute,64));
        var brand=new Label { Text="DRIVER\nSAN FRANCISCO", Dock=DockStyle.Fill, Font=new Font("Segoe UI",19,FontStyle.Bold), ForeColor=accent, TextAlign=ContentAlignment.MiddleLeft };
        sidebar.Controls.Add(brand,0,0); sidebar.Controls.Add(navigation,0,1);
        sidebar.Controls.Add(new Label { Text="RECOMP  /  WINDOWS x64\nDevelopment build", Dock=DockStyle.Fill, ForeColor=Color.Silver, Font=new Font("Segoe UI",9), TextAlign=ContentAlignment.MiddleLeft },0,2);
        var shell=new TableLayoutPanel { Dock=DockStyle.Fill, RowCount=3, ColumnCount=1, Padding=new Padding(22,12,22,12), Margin=new Padding(0) };
        shell.RowStyles.Add(new RowStyle(SizeType.Absolute,70)); shell.RowStyles.Add(new RowStyle(SizeType.Percent,100)); shell.RowStyles.Add(new RowStyle(SizeType.Absolute,65));
        pageTitle.Font=new Font("Segoe UI",24,FontStyle.Bold); pageTitle.ForeColor=ink;
        shell.Controls.Add(pageTitle,0,0); shell.Controls.Add(pagesHost,0,1);
        var foot=new TableLayoutPanel { Dock=DockStyle.Fill, ColumnCount=4, Padding=new Padding(0,9,0,0) };
        foot.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100)); foot.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,116)); foot.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,150)); foot.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,155));
        status.ForeColor=ink; foot.Controls.Add(status,0,0); foot.Controls.Add(stop,1,0); foot.Controls.Add(save,2,0); foot.Controls.Add(play,3,0);
        shell.Controls.Add(foot,0,2); layout.Controls.Add(sidebar,0,0); layout.Controls.Add(shell,1,0); Controls.Add(layout);
        var home=Page("Play");
        AddText(home,"SAN FRANCISCO / 2011","Native Windows development build • Bring your own original Xbox 360 game data.");
        dashboard.Font=new Font("Segoe UI",12,FontStyle.Bold); dashboard.ForeColor=ink; dashboard.Padding=new Padding(12); dashboard.BackColor=Color.FromArgb(35,43,54); home.Controls.Add(dashboard);
        AddText(home,"Quick graphics presets","Change supported settings before launching. Presets remain unsaved until Save or Play.");
        var quick=new FlowLayoutPanel { AutoSize=true, WrapContents=true, Width=680 };
        foreach(var (name,scale,cap,filter) in new[]{("Performance","1",60,"3"),("Balanced","2",60,"4"),("Quality","3",60,"5")}) {
            var b=new Button { Text=name, Width=145, Height=42 };
            b.Click+=(_,_)=>ApplyPreset(scale,cap,filter); quick.Controls.Add(b); locked.Add(b);
        }
        home.Controls.Add(quick);
        AddText(home,"Game source","Select a folder containing extracted original game data. Xbox 360 code generation uses the assets folder. PS3 detection is informational.");
        var browse=new Button { Text="Browse", AutoSize=true };
        var pathRow=new FlowLayoutPanel { AutoSize=true, WrapContents=false }; pathRow.Controls.Add(assets); pathRow.Controls.Add(browse); home.Controls.Add(pathRow); locked.Add(assets); locked.Add(browse);
        browse.Click+=(_,_)=> { using var dialog=new FolderBrowserDialog { SelectedPath=assets.Text }; if(dialog.ShowDialog(this)==DialogResult.OK) assets.Text=dialog.SelectedPath; };
        home.Controls.Add(sourceStatus);
        var verify=new Button { Text="Verify executable fingerprint", AutoSize=true, Height=38 };
        verify.Click+=(_,_)=>TryAction(()=>{ try { VerifyGame(); } finally { RefreshStatus(); } status.Text="Game executable fingerprint verified."; }); home.Controls.Add(verify);
        var reload=new Button { Text="Discard unsaved changes", AutoSize=true };
        reload.Click+=(_,_)=>{LoadConfig(); assets.Text=new GameConfig(launcherConfigPath).Get("launcher","asset_root",Path.Combine(root,"assets")); status.Text="Saved settings restored.";}; home.Controls.Add(reload); locked.Add(reload);
        AddText(home,"Detected graphics hardware",Hardware());
        AddText(home,"Settings while playing","Open Options in the game's main or pause menu and choose PC SETTINGS for display, graphics, audio, keyboard, mouse and controller options. Both places use the same saved settings.");
        var graphics=Page("Graphics");
        AddText(graphics,"Graphics quality","Start with automatic graphics, native render resolution and vertical sync. Changes to the renderer require a restart.");
        Choice(graphics,"gpu","driver","Graphics renderer (restart)",["any","d3d12","vulkan"],"any",["Automatic (recommended)","DirectX 12","Vulkan"]);
        var quality=new FlowLayoutPanel { AutoSize=true, WrapContents=false };
        foreach(var (label,scale) in new[]{("Native (1×)","1"),("High (2×)","2"),("Ultra (3×)","3")}) {
            var preset=new Button { Text=label, AutoSize=true, Height=34 };
            preset.Click+=(_,_)=>SetRenderScale(scale); quality.Controls.Add(preset);
        }
        graphics.Controls.Add(quality);
        Choice(graphics,"gpu","resolution_scale_x","Horizontal render scale (restart)",["1","2","3","4","5","6","7","8"],"1");
        Choice(graphics,"gpu","resolution_scale_y","Vertical render scale (restart)",["1","2","3","4","5","6","7","8"],"1");
        Number(graphics,"gpu","frame_limit","Frame cap (FPS, 0 = up to 240)",0,1000,0);
        Toggle(graphics,"gpu","vsync","Vertical sync (reduce tearing)",true);
        Choice(graphics,"gpu","anisotropic_override","Texture filtering",["-1","0","1","2","3","4","5"],"3",["Game default","Off","1×","2×","4×","8×","16×"]);
        AddText(graphics,"Advanced hardware selection","Leave these on automatic unless you need to select a different graphics card.");
        Number(graphics,"gpu.d3d12","adapter","D3D12 adapter index (-1 = automatic)",-1,15,-1);
        Number(graphics,"gpu.vulkan","device","Vulkan device index (-1 = automatic)",-1,15,-1);
        var display=Page("Display");
        AddText(display,"Window size","Choose a common display size or enter a custom width and height. These presets only change the window; the console-reported mode remains separate.");
        var sizes=new FlowLayoutPanel { AutoSize=true, WrapContents=false };
        foreach(var (label,w,h) in new[]{("Automatic",0,0),("720p",1280,720),("1080p",1920,1080),("1440p",2560,1440),("4K",3840,2160)}) {
            var preset=new Button { Text=label, AutoSize=true, Height=34 };
            preset.Click+=(_,_)=>SetWindowSize(w,h);sizes.Controls.Add(preset);
        }
        display.Controls.Add(sizes);
        Number(display,"ui","window_width","Window width (0 = automatic)",0,16384,0);
        Number(display,"ui","window_height","Window height (0 = automatic)",0,16384,0);
        Toggle(display,"ui","fullscreen","Fullscreen",true);
        Toggle(display,"ui","fullscreen_exclusive","Exclusive fullscreen",false);
        Choice(display,"ui","aspect_ratio","Aspect ratio",["stretch","4:3","5:4","3:2","16:10","16:9","21:9","32:9"],"stretch");
        Number(display,"ui","monitor","Display index",0,16,0);
        AddText(display,"Experimental guest video mode","The original game sees these dimensions and refresh rate. Changing them may affect UI, physics or mission timing. Restart required; 1280 × 720 at 60 Hz is the SDK default.");
        Number(display,"ui","video_mode_width","Guest width",640,4095,1280);
        Number(display,"ui","video_mode_height","Guest height",480,4095,720);
        Number(display,"ui","video_mode_refresh_rate","Guest refresh rate (Hz)",24,240,60);
        var audio=Page("Audio");
        Number(audio,"apu","gain","Output gain",0,4,1,2);
        Toggle(audio,"apu","mute_unfocused","Mute when unfocused",false);
        var input=Page("Input");
        AddText(input,"Keyboard and controller","Keyboard acts as player 1 alongside the first controller. Defaults map W/S to the triggers and A/D to steering. Return opens Start; Space confirms and Backspace cancels. Actual driving behavior needs playtesting.");
        Toggle(input,"hid","mnk_mode","Keyboard as controller",true);
        Toggle(input,"hid","vibration","Controller vibration",true);
        Toggle(input,"hid","background_input","Controller input while unfocused",false);
        Toggle(input,"hid","shared_pads","Combine controllers into player 1 (restart)",false);
        Toggle(input,"hid","mnk_mouse","Mouse controls right stick",false);
        Number(input,"hid","mnk_sensitivity","Mouse sensitivity",0.01m,100m,1,2);
        Number(input,"hid","left_stick_deadzone","Left stick deadzone",0,0.99m,0,2);
        Number(input,"hid","right_stick_deadzone","Right stick deadzone",0,0.99m,0,2);
        AddText(input,"Keyboard bindings","Comma-separated key names, e.g. Space,Return or Shift+Up. Empty disables a binding.");
        foreach(var (key,label,initial) in new (string,string,string)[]{
            ("right_trigger","RT / accelerator","W"),("left_trigger","LT / brake","S"),
            ("lstick_left","Left stick left / steer","A"),("lstick_right","Left stick right / steer","D"),
            ("lstick_up","Left stick up","R"),("lstick_down","Left stick down","T"),
            ("a","A","Semicolon,Space"),("b","B","Quote,Backspace"),("x","X","L"),("y","Y","P"),
            ("left_shoulder","LB","1"),("right_shoulder","RB","3"),
            ("lstick_press","Left stick press","F"),("rstick_press","Right stick press","K"),
            ("back","Back","Z,Tab"),("start","Start","X,Return"),
            ("dpad_up","D-pad up","Shift+Up"),("dpad_down","D-pad down","Shift+Down"),
            ("dpad_left","D-pad left","Shift+Left"),("dpad_right","D-pad right","Shift+Right"),
            ("rstick_up","Right stick up","Up"),("rstick_down","Right stick down","Down"),
            ("rstick_left","Right stick left","Left"),("rstick_right","Right stick right","Right"),
            ("guide","Guide","")}) Add(input,"hid","keybind_"+key,label,new TextBox{Width=230},initial);
        var resetInput=new Button { Text="Restore input defaults", AutoSize=true };
        resetInput.Click+=(_,_)=> { foreach(var (name,field) in controls.Where(p=>p.Key.StartsWith("hid."))) ApplyValue(field,(string)field.Tag!); };
        input.Controls.Add(resetInput);
        var online=Page("Multiplayer");
        AddText(online,"Play with others","Turns on the game's original online mode with this project's own session service. Choose Online Multiplayer, then Find Public Match, to see open servers or open one. Experimental: use it with people you trust.");
        Toggle(online,"community","enabled","Community online mode",false);
        Add(online,"community","player_name","Your name (12 characters)",new TextBox{Width=230,MaxLength=12},"");
        Add(online,"community","server_name","Your server's name (24 characters, optional)",new TextBox{Width=230,MaxLength=24},"");
        AddText(online,"Finding other PCs","PCs on the same network find each other by themselves. For virtual LAN programs such as Tailscale, enter the other players' addresses, separated by commas.");
        Add(online,"community","peers","Other players' addresses (optional)",new TextBox{Width=230},"");
        Add(online,"community","list_server","Internet server list (optional)",new TextBox{Width=230},"");
        var setup=Page("PC Setup");
        AddText(setup,"System readiness","Read-only checks for the local PC and game build. No registry changes or automatic driver downloads.");
        setup.Controls.Add(setupStatus);
        var scan=new Button { Text="Refresh checks", AutoSize=true };
        scan.Click+=(_,_)=>RefreshSetup(); setup.Controls.Add(scan);
        AddText(setup,"GPU compatibility",Hardware());
        AddText(setup,"Renderer support","DirectX 12 and Vulkan are implemented. Adapter detection alone cannot guarantee driver or feature compatibility.");
        var runtimes=Page("Runtimes");
        AddText(runtimes,"Installed runtime files","Check the native build and supporting libraries. File presence does not prove API compatibility.");
        runtimes.Controls.Add(runtimeStatus);
        var refreshRuntime=new Button { Text="Refresh runtime files", AutoSize=true };
        refreshRuntime.Click+=(_,_)=>RefreshRuntimes(); runtimes.Controls.Add(refreshRuntime);
        var openRuntime=new Button { Text="Open runtime folder", AutoSize=true };
        openRuntime.Click+=(_,_)=>TryAction(()=>{var binary=Binary()??throw new InvalidOperationException("Build the native executable first.");Process.Start(new ProcessStartInfo(Path.GetDirectoryName(binary)!){UseShellExecute=true});}); runtimes.Controls.Add(openRuntime);
        var features=Page("Feature status");
        AddText(features,"Available","Native Xbox 360 runtime • DirectX 12 / Vulkan • integer render scaling • frame cap • VSync • controller and keyboard settings.");
        AddText(features,"In development","Full gameplay validation, PS3 backend, split-screen, LAN and online multiplayer.");
        AddText(features,"Planned graphics features","DLSS, FSR, XeSS, frame generation and HDR are not implemented. Integer render scaling does not provide temporal upscaling.");
        var profiles=Page("Profiles");
        AddText(profiles,"Save data and backups","Snapshots copy and SHA-256 verify the complete profile, including caches. Restore retains the previous profile as a separate snapshot. Close all game processes before using these tools.");
        var backup=new Button {Text="Create verified backup",AutoSize=true};
        backup.Click+=(_,_)=>TryAction(()=>{EnsureGameClosed();var path=ProfileSnapshots.Backup(root);MessageBox.Show(this,"Verified backup created:\n"+path);});profiles.Controls.Add(backup);locked.Add(backup);
        var restore=new Button {Text="Restore a snapshot",AutoSize=true};
        restore.Click+=(_,_)=>TryAction(()=>{
            EnsureGameClosed();var directory=Path.Combine(root,"profile-backups");Directory.CreateDirectory(directory);
            using var dialog=new FolderBrowserDialog{SelectedPath=directory,Description="Select a completed profile snapshot"};
            if(dialog.ShowDialog(this)!=DialogResult.OK)return;
            if(MessageBox.Show(this,"Restore this snapshot? The current profile will be retained separately.","Restore profile",MessageBoxButtons.YesNo,MessageBoxIcon.Question)!=DialogResult.Yes)return;
            EnsureGameClosed();var retained=ProfileSnapshots.Restore(root,dialog.SelectedPath);MessageBox.Show(this,"Profile restored. Previous profile location (if one existed):\n"+retained);
        });profiles.Controls.Add(restore);locked.Add(restore);
        var openBackups=new Button{Text="Open backups folder",AutoSize=true};openBackups.Click+=(_,_)=>TryAction(()=>{var directory=Path.Combine(root,"profile-backups");Directory.CreateDirectory(directory);Process.Start(new ProcessStartInfo(directory){UseShellExecute=true});});profiles.Controls.Add(openBackups);
        var diag=Page("Diagnostics");
        AddText(diag,"Under development","FSR, DLSS, XeSS, frame generation, multiplayer and PS3 support are tracked in the roadmap and are not available yet.");
        AddText(diag,"Configuration",configPath);
        AddText(diag,"Project",root);
        AddText(diag,"Runtime status","A compiled and fingerprinted Xbox 360 executable is required to play. This launcher does not contain game data.");
        AddText(diag,"Persistent game profile",Path.Combine(root,"profile"));
        AddText(diag,"Runtime logs",Path.Combine(root,"logs"));
        AddText(diag,"Last session","Session summaries persist locally in the logs folder, including exit status and selected runtime warnings. No automatic upload.");
        diag.Controls.Add(lastSession);
        AddText(diag,"Runtime log tail","Automatically refreshes while this page is visible. Shows the most recent 48 KiB.");
        diag.Controls.Add(logView);
        var refreshLogs=new Button { Text="Refresh log", AutoSize=true }; refreshLogs.Click+=(_,_)=>RefreshLog(); diag.Controls.Add(refreshLogs);
        foreach(var (label,path) in new[]{("Open profile",Path.Combine(root,"profile")),("Open configuration",Path.Combine(root,"config"))}) {
            var b=new Button { Text=label, AutoSize=true }; b.Click+=(_,_)=>TryAction(()=>{Directory.CreateDirectory(path); Process.Start(new ProcessStartInfo(path){UseShellExecute=true});}); diag.Controls.Add(b);
        }
        var logs=new Button { Text="Open runtime logs",AutoSize=true }; logs.Click+=(_,_)=>TryAction(()=>{var path=Path.Combine(root,"logs");Directory.CreateDirectory(path);Process.Start(new ProcessStartInfo(path){UseShellExecute=true});}); diag.Controls.Add(logs);
        var folder=new Button { Text="Open project folder",AutoSize=true }; folder.Click+=(_,_)=>TryAction(()=>Process.Start(new ProcessStartInfo(root){UseShellExecute=true})); diag.Controls.Add(folder);
        assets.Text=new GameConfig(launcherConfigPath).Get("launcher","asset_root",Path.Combine(root,"assets"));
        assets.TextChanged+=(_,_)=>{verifiedPath=null;RefreshStatus();};
        save.Click+=(_,_)=>TryAction(Save);
        play.Click+=(_,_)=>TryAction(Launch); stop.Click+=(_,_)=>TryAction(()=>{if(game!=null&&!game.HasExited&&!game.CloseMainWindow()) throw new InvalidOperationException("The game has no responsive main window. Close it from Windows if necessary.");});
        Activated+=(_,_)=>RefreshStatus();
        FormClosing+=(_,e)=>{if(game!=null && !game.HasExited){ e.Cancel=true; MessageBox.Show("Close the game before closing the launcher."); }};
        LoadConfig(); try {lastSession.Text=SessionReport.Latest(Path.Combine(root,"logs"),reconcile:true)?.Summary()??"No previous session report.";} catch(IOException) {} catch(UnauthorizedAccessException) {} StyleTree(this); play.BackColor=accent; play.ForeColor=bg; ShowPage("Play"); RefreshStatus(); RefreshSetup(); logTimer.Tick+=(_,_)=>{if(activePage=="Diagnostics") RefreshLog();}; logTimer.Start(); Disposed+=(_,_)=>{logTimer.Dispose();bindingErrors.Dispose();};
    }
    internal void VerifySettingsControls() {
        if(!BindingEditor.Valid("W,Shift+Up,Ctrl+Alt+F12,Mouse4,") || BindingEditor.Valid("Shift+Shift") || BindingEditor.Valid("BogusKey") || BindingEditor.FromKeys(Keys.Control|Keys.D3)!="Ctrl+3")
            throw new InvalidOperationException("Key binding validation failed.");
        var binding=(TextBox)controls["hid.keybind_a"];
        var oldBinding=binding.Text; binding.Text="BogusKey";
        bool badBindingRejected=false;
        try { Save(); } catch(InvalidOperationException) { badBindingRejected=true; }
        binding.Text=oldBinding;
        if(!badBindingRejected)throw new InvalidOperationException("Invalid binding persisted.");
        var renderer = (ComboBox)controls["gpu.driver"];
        renderer.SelectedItem = "d3d12";
        if (renderer.GetItemText(renderer.SelectedItem) != "DirectX 12") throw new InvalidOperationException("Renderer caption failed.");
        var filtering = (ComboBox)controls["gpu.anisotropic_override"];
        filtering.SelectedItem = "5";
        if (filtering.GetItemText(filtering.SelectedItem) != "16×") throw new InvalidOperationException("Filtering caption failed.");
        ApplyPreset("3",60,"5");
        ShowPage("Graphics");
        if(activePage!="Graphics" || pageTitle.Text!="Graphics") throw new InvalidOperationException("Navigation failed.");
        if(((NumericUpDown)controls["gpu.frame_limit"]).Value!=60 || !((CheckBox)controls["gpu.vsync"]).Checked) throw new InvalidOperationException("Quick preset failed.");
        SetWindowSize(2560,1440);
        Save();
        var config = new GameConfig(configPath);
        if (config.Get("gpu","driver","") != "d3d12" || config.Get("gpu","anisotropic_override","") != "5" ||
            config.Get("gpu","resolution_scale_x","") != "3" || config.Get("gpu","resolution_scale_y","") != "3" ||
            config.Get("ui","window_width","") != "2560" || config.Get("ui","window_height","") != "1440")
            throw new InvalidOperationException("Preset or raw value persistence failed.");
        SetRenderScale("1"); SetWindowSize(0,0); LoadConfig();
        if ((string?)((ComboBox)controls["gpu.resolution_scale_x"]).SelectedItem != "3" ||
            (string?)((ComboBox)controls["gpu.resolution_scale_y"]).SelectedItem != "3" ||
            ((NumericUpDown)controls["ui.window_width"]).Value != 2560 || ((NumericUpDown)controls["ui.window_height"]).Value != 1440)
            throw new InvalidOperationException("Preset reload failed.");
        // The in-game PC SETTINGS page saves in this form.
        File.WriteAllText(configPath,"[gpu]\ndriver = 'vulkan'\nframe_limit = 120.0\nvblank_rate = 120.0\n\n[hid]\nkeybind_right_trigger = 'A'\n\n[ui]\nfullscreen = false\n\n    [ui.bind]\n    settings = ''\n");
        LoadConfig(); Save(); config=new GameConfig(configPath);
        if(config.Get("gpu","driver","")!="vulkan"||((NumericUpDown)controls["gpu.frame_limit"]).Value!=120||config.Get("gpu","vblank_rate","") is not ("120" or "120.0")||
            config.Get("hid","keybind_right_trigger","")!="A"||config.Get("ui","fullscreen","")!="false"||config.Get("ui.bind","settings","missing")!="")
            throw new InvalidOperationException("In-game settings round trip failed.");
        var fakeAssets=Path.Combine(root,"test-assets");
        Directory.CreateDirectory(fakeAssets);
        var entry=Path.Combine(fakeAssets,"default.xex");
        File.WriteAllBytes(entry,"XEX2test"u8.ToArray());
        var build=Path.Combine(root,"out","build","win-amd64","Release");
        Directory.CreateDirectory(build);
        File.WriteAllText(Path.Combine(build,"DriverSFRecomp.exe"),"test only");
        var stamp=Path.Combine(build,"input-sha256.txt");
        File.WriteAllText(stamp,Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(entry))));
        assets.Text=fakeAssets; VerifyGame();
        if(verifiedPath!=entry) throw new InvalidOperationException("Fingerprint verification failed.");
        File.AppendAllText(entry,"changed");
        bool rejected=false;
        try { VerifyGame(); } catch(InvalidOperationException) { rejected=true; }
        if(!rejected || verifiedPath!=null) throw new InvalidOperationException("Fingerprint mismatch was not rejected.");
        var profile=Path.Combine(root,"profile"); Directory.CreateDirectory(profile);
        var saveFile=Path.Combine(profile,"save.bin"); File.WriteAllText(saveFile,"before");
        var snapshot=ProfileSnapshots.Backup(root);File.WriteAllText(saveFile,"after");
        var retained=ProfileSnapshots.Restore(root,snapshot);
        if(File.ReadAllText(saveFile)!="before"||File.ReadAllText(Path.Combine(retained,"data","save.bin"))!="after")throw new InvalidOperationException("Profile backup/restore failed.");
        File.WriteAllText(Path.Combine(snapshot,"data","save.bin"),"tampered");
        bool corruptRejected=false;try{ProfileSnapshots.Restore(root,snapshot);}catch(IOException){corruptRejected=true;}
        if(!corruptRejected||File.ReadAllText(saveFile)!="before")throw new InvalidOperationException("Corrupt backup was not rejected.");
        var reportFolder=Path.Combine(root,"logs");Directory.CreateDirectory(reportFolder);
        var session=new SessionReport{Id="launcher-self-test",State="running",Pid=42};session.Save(reportFolder);
        File.WriteAllText(Path.Combine(reportFolder,"launcher-self-test.log"),"DXGI adapter: Test GPU\nGuest thread still running after 2000 ms\n");
        session.Complete(reportFolder,7);
        var previous=SessionReport.Latest(reportFolder);
        if(previous?.ExitCode!=7||previous.State!="nonzero-exit"||previous.RuntimeWarnings.Count!=1||previous.Adapter!="DXGI adapter: Test GPU")throw new InvalidOperationException("Session report failed.");
        var stale=new SessionReport{Id="launcher-stale-self-test",State="running",Pid=int.MaxValue,Started=DateTimeOffset.Now.AddMinutes(-1)};stale.Save(reportFolder);
        var recovered=SessionReport.Latest(reportFolder,reconcile:true);
        if(recovered?.State!="interrupted"||recovered.ExitCode!=null||recovered.Ended!=null||SessionReport.Latest(reportFolder)?.State!="interrupted")throw new InvalidOperationException("Stale session recovery failed.");
        File.Delete(Path.Combine(reportFolder,"launcher-stale-self-test.session.json"));
        File.Delete(Path.Combine(reportFolder,"launcher-self-test.log"));
        ShowPage("Diagnostics"); RefreshLog();
        if(activePage!="Diagnostics" || !logView.Text.Contains("No launcher runtime log")) throw new InvalidOperationException("Diagnostics failed.");
    }
    void SetRenderScale(string scale) {
        ApplyValue(controls["gpu.resolution_scale_x"],scale);
        ApplyValue(controls["gpu.resolution_scale_y"],scale);
    }
    void SetWindowSize(int width,int height) {
        ((NumericUpDown)controls["ui.window_width"]).Value=width;
        ((NumericUpDown)controls["ui.window_height"]).Value=height;
    }
    void ApplyPreset(string scale,int cap,string filter) {
        SetRenderScale(scale);
        ApplyValue(controls["gpu.frame_limit"],cap.ToString(CultureInfo.InvariantCulture));
        ApplyValue(controls["gpu.vsync"],"true");
        ApplyValue(controls["gpu.anisotropic_override"],filter);
        status.Text="Preset staged. Save or Play to apply.";
    }
    FlowLayoutPanel Page(string title) {
        var flow=new FlowLayoutPanel { Dock=DockStyle.Fill, FlowDirection=FlowDirection.TopDown, WrapContents=false, AutoScroll=true, Padding=new Padding(20), BackColor=panel, ForeColor=ink, Visible=false };
        pages.Add(title,flow); pagesHost.Controls.Add(flow);
        var nav=new Button { Text=title, Width=182, Height=45, TextAlign=ContentAlignment.MiddleLeft, Padding=new Padding(12,0,0,0), Margin=new Padding(0,2,0,2) };
        nav.Click+=(_,_)=>ShowPage(title); navButtons.Add(title,nav); navigation.Controls.Add(nav);
        return flow;
    }
    void ShowPage(string title) {
        activePage=title; pageTitle.Text=title;
        foreach(var (key,p) in pages) p.Visible=key==title;
        pages[title].BringToFront();
        foreach(var (key,b) in navButtons) {b.BackColor=key==title?Color.FromArgb(54,48,38):panel; b.ForeColor=key==title?accent:ink;}
        if(title=="Diagnostics") RefreshLog();
        if(title=="PC Setup") RefreshSetup();
        if(title=="Runtimes") RefreshRuntimes();
    }
    void StyleTree(Control c) {
        if(c is Button b) {b.FlatStyle=FlatStyle.Flat; b.FlatAppearance.BorderColor=Color.FromArgb(63,73,86); b.BackColor=Color.FromArgb(35,43,54); b.ForeColor=ink; b.Cursor=Cursors.Hand;}
        else if(c is TextBox or ComboBox or NumericUpDown) { c.BackColor=bg; c.ForeColor=ink; if(c is TextBox t)t.BorderStyle=BorderStyle.FixedSingle; if(c is ComboBox box)box.FlatStyle=FlatStyle.Flat; }
        foreach(Control child in c.Controls) StyleTree(child);
    }
    void RefreshRuntimes() {
        var binary=Binary();
        if(binary==null) {runtimeStatus.Text="Native build missing.";return;}
        var directory=Path.GetDirectoryName(binary)!;
        var report=new StringBuilder();
        report.AppendLine("Build: "+new DirectoryInfo(directory).Name+" / "+File.GetLastWriteTime(binary).ToString("yyyy-MM-dd HH:mm"));
        report.AppendLine("Executable version: "+(FileVersionInfo.GetVersionInfo(binary).FileVersion??"Unavailable"));
        report.AppendLine("Launcher version: "+(typeof(Launcher).Assembly.GetName().Version?.ToString()??"Unavailable"));
        var stamp=Path.Combine(directory,"input-sha256.txt");
        if(File.Exists(stamp))report.AppendLine("Input SHA-256: "+File.ReadAllText(stamp).Trim());
        foreach(var (label,file) in new[]{("Native executable","DriverSFRecomp.exe"),("Build fingerprint","input-sha256.txt"),("DirectX 12 backend","rexgpu-xenos-d3d12.dll"),("Vulkan backend","rexgpu-xenos-vulkan.dll"),("Runtime core","rexapp.dll"),("Controller backend","rexhid-xinput.dll"),("SDL3","SDL3.dll")}) report.AppendLine((File.Exists(Path.Combine(directory,file))?"PRESENT  ":"MISSING  ")+label);
        runtimeStatus.Text=report.ToString().TrimEnd();
    }
    void RefreshSetup() {
        try {
            var drive=new DriveInfo(Path.GetPathRoot(root)!);
            setupStatus.Text=$"Windows: {Environment.OSVersion.VersionString}\nArchitecture: {System.Runtime.InteropServices.RuntimeInformation.OSArchitecture}\nLogical processors: {Environment.ProcessorCount}\nInstalled RAM: {new Microsoft.VisualBasic.Devices.ComputerInfo().TotalPhysicalMemory/1073741824.0:F1} GiB\nPrimary display: {Screen.PrimaryScreen?.Bounds.Width} × {Screen.PrimaryScreen?.Bounds.Height}\nFree disk space: {drive.AvailableFreeSpace/1073741824.0:F1} GiB\nNative runtime: {(Binary()!=null?"Found":"Missing")}\nXbox entrypoint: {(Entry()!=null?"Found":"Missing")}\nBuild fingerprint: {(Binary() is string binary && File.Exists(Path.Combine(Path.GetDirectoryName(binary)!,"input-sha256.txt"))?"Found":"Missing")}";
        } catch(Exception ex) {setupStatus.Text="System check failed: "+ex.Message;}
    }
    void RefreshLog() {
        try {
            var folder=Path.Combine(root,"logs");
            var file=Directory.Exists(folder)?Directory.EnumerateFiles(folder,(activeLogPrefix??"launcher-")+"*.log").OrderByDescending(File.GetLastWriteTimeUtc).FirstOrDefault():null;
            string content="No launcher runtime log found.";
            if(file!=null) {using var stream=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete); stream.Seek(Math.Max(0,stream.Length-49152),SeekOrigin.Begin); using var reader=new StreamReader(stream); content=Path.GetFileName(file)+Environment.NewLine+reader.ReadToEnd();}
            if(content!=lastLogText){lastLogText=content; logView.Text=content; logView.SelectionStart=logView.TextLength; logView.ScrollToCaret();}
        } catch(IOException ex){logView.Text="Log temporarily unavailable: "+ex.Message;} catch(UnauthorizedAccessException ex){logView.Text=ex.Message;}
    }
    void AddText(FlowLayoutPanel p,string title,string body) {
        p.Controls.Add(new Label{Text=title,Font=new Font(Font,FontStyle.Bold),AutoSize=true,ForeColor=accent,Margin=new Padding(0,12,0,3)});
        p.Controls.Add(new Label{Text=body,AutoSize=true,MaximumSize=new Size(680,0),Margin=new Padding(0,0,0,9)});
    }
    void Add(FlowLayoutPanel p,string scope,string key,string label,Control field,string fallback) {
        var row=new FlowLayoutPanel{Width=690,Height=42,WrapContents=false,Margin=new Padding(0,2,0,2),BackColor=Color.FromArgb(29,35,44),Padding=new Padding(8,5,0,0)};
        row.Controls.Add(new Label{Text=label,Width=345,Height=30,TextAlign=ContentAlignment.MiddleLeft}); row.Controls.Add(field);
        field.Tag=fallback; field.AccessibleName=label; controls[scope+"."+key]=field; locked.Add(field);
        if(scope=="hid" && key.StartsWith("keybind_") && field is TextBox binding) {
            binding.Width=205;
            var capture=new Button { Text="Capture", Width=85, Height=28, AccessibleName="Capture "+label };
            capture.Click+=(_,_)=>{using var dialog=new BindingEditor.CaptureDialog();if(dialog.ShowDialog(this)==DialogResult.OK&&dialog.Captured!=null)binding.Text=dialog.Captured;};
            binding.TextChanged+=(_,_)=>bindingErrors.SetError(binding,BindingEditor.Valid(binding.Text)?"":"Invalid key or chord. Example: W,Shift+Up");
            bindingErrors.SetIconAlignment(binding,ErrorIconAlignment.MiddleLeft);
            row.Controls.Add(capture); locked.Add(capture);
        }
        p.Controls.Add(row);
    }
    void Choice(FlowLayoutPanel p,string scope,string key,string label,string[] values,string fallback,string[]? captions=null) {
        var c=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=265,FormattingEnabled=true};
        c.Items.AddRange(values);
        if(captions!=null) c.Format+=(_,e)=>{int index=Array.IndexOf(values,e.ListItem as string);if(index>=0)e.Value=captions[index];};
        Add(p,scope,key,label,c,fallback);
    }
    void Number(FlowLayoutPanel p,string scope,string key,string label,decimal min,decimal max,decimal fallback,int decimals=0) {
        var c=new NumericUpDown{Minimum=min,Maximum=max,Width=230,DecimalPlaces=decimals,Increment=decimals==0?1:decimals==2?0.01m:0.1m};
        Add(p,scope,key,label,c,fallback.ToString(CultureInfo.InvariantCulture));
    }
    void Toggle(FlowLayoutPanel p,string scope,string key,string label,bool fallback) => Add(p,scope,key,label,new CheckBox{AutoSize=true},fallback?"true":"false");
    void LoadConfig() {
        var config=new GameConfig(configPath);
        foreach(var (name,c) in controls) {
            int dot=name.LastIndexOf('.'); var v=config.Get(name[..dot],name[(dot+1)..],(string)c.Tag!);
            ApplyValue(c,v);
        }
    }
    static void ApplyValue(Control c,string v) {
            if(c is TextBox tb) tb.Text=v;
            if(c is ComboBox cb) cb.SelectedItem=cb.Items.Contains(v)?v:c.Tag;
            if(c is CheckBox ch) ch.Checked=v=="true";
            if(c is NumericUpDown n) n.Value=decimal.TryParse(v,CultureInfo.InvariantCulture,out var d)?Math.Clamp(d,n.Minimum,n.Maximum):decimal.Parse((string)c.Tag!,CultureInfo.InvariantCulture);
    }
    void Save() {
        if(game!=null&&!game.HasExited) throw new InvalidOperationException("Close the game before changing PC settings.");
        foreach(var (name,c) in controls)
            if(name.StartsWith("hid.keybind_") && c is TextBox binding && !BindingEditor.Valid(binding.Text)) {
                ShowPage("Input"); binding.Focus(); throw new InvalidOperationException("Invalid binding for "+binding.AccessibleName+". Correct it before saving.");
            }
        var config=new GameConfig(configPath);
        foreach(var (name,c) in controls) {
            int dot=name.LastIndexOf('.');
            string value=c switch { ComboBox cb when cb.SelectedItem is string s && int.TryParse(s,out _) => s, ComboBox cb when cb.SelectedItem is string s => GameConfig.Quote(s), TextBox tb => GameConfig.Quote(tb.Text.Trim()), CheckBox ch=>ch.Checked?"true":"false", NumericUpDown n=>n.Value.ToString(CultureInfo.InvariantCulture), _=>throw new InvalidOperationException() };
            config.Set(name[..dot],name[(dot+1)..],value);
        }
        // The title waits for its guest vblank, 60 Hz by default. Higher caps need a
        // faster one. The in-game PC SETTINGS page writes the same pair.
        var cap=((NumericUpDown)controls["gpu.frame_limit"]).Value;
        config.Set("gpu","vblank_rate",cap==0?"240":cap>60?cap.ToString(CultureInfo.InvariantCulture):"0");
        config.Save();
        var launcherConfig=new GameConfig(launcherConfigPath);
        launcherConfig.Set("launcher","asset_root",GameConfig.Quote(Path.GetFullPath(assets.Text)));
        launcherConfig.Save(); status.Text="Settings saved.";
    }
    string? Binary() {
        foreach(string cfg in new[]{"Release","RelWithDebInfo","Debug"}) {
            var path=Path.Combine(root,"out","build","win-amd64",cfg,"DriverSFRecomp.exe"); if(File.Exists(path))return path;
        } return null;
    }
    string? Entry() {
        var path=Path.Combine(assets.Text,"default.xex");
        if(!File.Exists(path))return null;
        try { using var stream=File.OpenRead(path); Span<byte> b=stackalloc byte[4]; return stream.Read(b)==4&&b.SequenceEqual("XEX2"u8)?path:null; } catch { return null; }
    }
    void RefreshStatus() {
        bool running=game!=null&&!game.HasExited;
        bool xbox=Entry()!=null, ps3=File.Exists(Path.Combine(assets.Text,"PS3_GAME","USRDIR","EBOOT.BIN"))||File.Exists(Path.Combine(assets.Text,"USRDIR","EBOOT.BIN"));
        sourceStatus.Text=xbox?"Xbox 360 XEX2 detected. Version verification occurs before launch.":ps3?"PS3 data detected. PS3 recompilation backend is not implemented.":"No supported Xbox 360 entrypoint detected.";
        play.Enabled=!running&&xbox&&Binary()!=null; save.Enabled=!running; stop.Enabled=running; foreach(var c in locked)c.Enabled=!running; foreach(var key in new[]{"Graphics","Display","Audio","Input","Multiplayer"}) if(pages.TryGetValue(key,out var page))page.Enabled=!running; dashboard.Text="GAME DATA   "+(xbox?"DETECTED":"REQUIRED")+Environment.NewLine+"NATIVE BUILD   "+(Binary()!=null?"AVAILABLE":"MISSING")+Environment.NewLine+"FINGERPRINT   "+(verifiedPath!=null?"VERIFIED (last check)":"NOT CHECKED");
        status.Text=running?"Game running. Use the original pause menu.":!xbox?"Original game data required.":Binary()==null?"Native executable has not been built.":"Ready to play after game file verification.";
    }
    void VerifyGame() {
        verifiedPath=null;
        var entry=Entry()??throw new InvalidOperationException("Valid Xbox 360 data required.");
        var binary=Binary()??throw new InvalidOperationException("Build the native executable first.");
        var stamp=Path.Combine(Path.GetDirectoryName(binary)!,"input-sha256.txt");
        if(!File.Exists(stamp))throw new InvalidOperationException("Build fingerprint missing. Rebuild through scripts/recomp.ps1.");
        using(var input=File.OpenRead(entry)) {
            if(!Convert.ToHexString(SHA256.HashData(input)).Equals(File.ReadAllText(stamp).Trim(),StringComparison.OrdinalIgnoreCase))
                throw new InvalidOperationException("Game executable does not match this build.");
        }
        verifiedPath=entry;
    }
    void Launch() {
        EnsureGameClosed();
        VerifyGame();
        var binary=Binary()??throw new InvalidOperationException("Build the native executable first.");
        Save();
        var start=new ProcessStartInfo(binary){WorkingDirectory=Path.GetDirectoryName(binary)!,UseShellExecute=false};
        start.ArgumentList.Add("--app.config_file="+configPath);
        start.ArgumentList.Add("--ui.bind.settings=");
        start.ArgumentList.Add("--title.game_root="+Path.GetFullPath(assets.Text));
        start.ArgumentList.Add("--app.user_root="+Path.Combine(root,"profile"));
        Directory.CreateDirectory(Path.Combine(root,"logs"));
        start.ArgumentList.Add("--app.log_root="+Path.Combine(root,"logs"));
        var logName="launcher-"+DateTime.Now.ToString("yyyyMMdd-HHmmss-fff",CultureInfo.InvariantCulture);
        start.ArgumentList.Add("--log.file_name="+logName); activeLogPrefix=logName;
        var reportFolder=Path.Combine(root,"logs");
        var report=SessionReport.Create(logName,binary,configPath);
        report.Save(reportFolder);
        Process launched;
        try {launched=Process.Start(start)??throw new InvalidOperationException("Game process failed to start.");}
        catch(Exception ex) {try {report.Complete(reportFolder,null,ex.GetType().Name);lastSession.Text=report.Summary();} catch(Exception reportError) when(reportError is IOException or UnauthorizedAccessException) {lastSession.Text="Game failed to start. Session report could not be written.";} throw;}
        game=launched;
        report.Pid=launched.Id;report.State="running";
        try {report.ProcessStarted=launched.StartTime;} catch(InvalidOperationException) {} catch(System.ComponentModel.Win32Exception) {}
        try {report.Save(reportFolder);} catch(IOException) {} catch(UnauthorizedAccessException) {}
        lastSession.Text="Running PID "+launched.Id+". Log prefix: "+logName;
        launched.Exited+=(_,_)=>{if(!IsDisposed&&IsHandleCreated) BeginInvoke((Action)(()=>{
            if(game!=launched)return;
            int? code=null;
            try {code=launched.ExitCode;} catch(InvalidOperationException) {}
            try {report.Complete(reportFolder,code);lastSession.Text=report.Summary();}
            catch(Exception ex) when(ex is IOException or UnauthorizedAccessException) {lastSession.Text="Exit code: "+code+". Session report could not be written.";}
            launched.Dispose();game=null;LoadConfig();RefreshStatus();
        }));};
        launched.EnableRaisingEvents=true;
        RefreshStatus();
    }
    void EnsureGameClosed() {
        if(game!=null&&!game.HasExited)throw new InvalidOperationException("Close the game first.");
        var processes=Process.GetProcessesByName("DriverSFRecomp");
        try {if(processes.Length>0)throw new InvalidOperationException("Another DriverSFRecomp process is running. Close it first.");}
        finally {foreach(var p in processes)p.Dispose();}
    }
    void TryAction(Action a){try{a();}catch(Exception ex){MessageBox.Show(this,ex.Message,"DriverSFRecomp",MessageBoxButtons.OK,MessageBoxIcon.Warning);}}
    static string Hardware() {
        try {
            using var key=Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}");
            var names=new HashSet<string>();
            foreach(var sub in key?.GetSubKeyNames()??[]) {
                using var device=key!.OpenSubKey(sub);
                var id=device?.GetValue("MatchingDeviceId")?.ToString()??"";
                if(!id.Contains("VEN_",StringComparison.OrdinalIgnoreCase))continue;
                var vendor=id.Contains("VEN_10DE",StringComparison.OrdinalIgnoreCase)?"NVIDIA":id.Contains("VEN_1002",StringComparison.OrdinalIgnoreCase)?"AMD":id.Contains("VEN_8086",StringComparison.OrdinalIgnoreCase)?"Intel":"Other";
                names.Add(vendor+" • "+(device?.GetValue("DriverDesc")??"Display adapter")+" • "+(device?.GetValue("DriverVersion")??"Unknown driver"));
            }
            return names.Count>0?string.Join(Environment.NewLine,names):"No PCI display adapters found. API capability testing occurs in the renderer.";
        } catch {return "Adapter detection unavailable.";}
    }
}




