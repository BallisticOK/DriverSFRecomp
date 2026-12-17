using System.Diagnostics;
using System.Text.Json;
using System.Security.Cryptography;

namespace DriverSF;

internal sealed class SessionReport
{
    public string Id { get; init; } = "";
    public DateTimeOffset Started { get; init; } = DateTimeOffset.Now;
    public DateTimeOffset? Ended { get; set; }
    public int? Pid { get; set; }
    public int? ExitCode { get; set; }
    public string State { get; set; } = "starting";
    public string? Error { get; set; }
    public string? RuntimeVersion { get; init; }
    public string? RuntimeSha256 { get; init; }
    public DateTimeOffset? ProcessStarted { get; set; }
    public string? InputSha256 { get; init; }
    public Dictionary<string,string> Settings { get; init; } = new();
    public string? Adapter { get; set; }
    public List<string> RuntimeWarnings { get; set; } = new();

    public static SessionReport Create(string id,string binary,string configPath) {
        var cfg=new GameConfig(configPath);
        var settings=new Dictionary<string,string>();
        foreach(var (section,key) in new[]{("gpu","driver"),("gpu.d3d12","adapter"),("gpu.vulkan","device"),("gpu","frame_limit"),("gpu","resolution_scale_x"),("gpu","resolution_scale_y"),("gpu","vsync"),("ui","window_width"),("ui","window_height"),("ui","video_mode_refresh_rate"),("ui","fullscreen")})
            settings[section+"."+key]=cfg.Get(section,key,"default");
        var stamp=Path.Combine(Path.GetDirectoryName(binary)!,"input-sha256.txt");
        using var runtime=File.OpenRead(binary);
        return new SessionReport {Id=id,RuntimeSha256=Convert.ToHexString(SHA256.HashData(runtime)),RuntimeVersion=FileVersionInfo.GetVersionInfo(binary).FileVersion,InputSha256=File.Exists(stamp)?File.ReadAllText(stamp).Trim():null,Settings=settings};
    }
    public void Complete(string folder,int? code,string? error=null) {
        Ended=DateTimeOffset.Now; ExitCode=code; Error=error;
        State=error!=null?"start-failed":code==null?"exit-unknown":code==0?"exited":"nonzero-exit";
        // Preserve only adapter and relevant warning lines. Reports never include save contents or full logs.
        try {
            foreach(var path in Directory.EnumerateFiles(folder,Id+"*.log")) {
                using var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete);
                using var reader=new StreamReader(stream);
                while(reader.ReadLine() is string line) {
                    if(Adapter==null&&(line.Contains("DXGI adapter:")||line.Contains("Vulkan device '"))) Adapter=line;
                    if(RuntimeWarnings.Count<20&&(line.Contains("still running after")||line.Contains("indirect buffer failed to execute a packet")||line.Contains("VK_ERROR_DEVICE_LOST")||line.Contains("DXGI_ERROR_DEVICE_REMOVED"))) RuntimeWarnings.Add(line);
                }
            }
        } catch(IOException) {} catch(UnauthorizedAccessException) {}
        Save(folder);
    }
    public void Save(string folder) {
        Directory.CreateDirectory(folder);
        var path=Path.Combine(folder,Id+".session.json"); var temp=path+"."+Guid.NewGuid()+".tmp";
        try {File.WriteAllText(temp,JsonSerializer.Serialize(this,new JsonSerializerOptions{WriteIndented=true}));File.Move(temp,path,true);}
        finally {if(File.Exists(temp))File.Delete(temp);}
    }
    public string Summary() => $"{Started.LocalDateTime:g} | {State} | Exit {ExitCode?.ToString()??"unknown"}\n{Adapter??"Adapter not recorded"}\nRuntime warnings: {RuntimeWarnings.Count}. Report: {Id}.session.json";
    bool IsRunning() {
        if(Pid is not int pid || pid<=0)return false;
        try {
            using var process=Process.GetProcessById(pid);
            return !process.HasExited && process.ProcessName.Equals("DriverSFRecomp",StringComparison.OrdinalIgnoreCase) && Math.Abs((process.StartTime.ToUniversalTime()-(ProcessStarted??Started).UtcDateTime).TotalSeconds)<15;
        } catch(ArgumentException) {return false;} catch(InvalidOperationException) {return false;} catch(System.ComponentModel.Win32Exception) {return true;}
    }
    public static SessionReport? Latest(string folder,bool reconcile=false) {
        if(!Directory.Exists(folder))return null;
        foreach(var file in Directory.EnumerateFiles(folder,"launcher-*.session.json").OrderByDescending(File.GetLastWriteTimeUtc)) {
            try {
                if(JsonSerializer.Deserialize<SessionReport>(File.ReadAllText(file)) is not SessionReport report)continue;
                if(reconcile && (report.State is "running" or "starting") && DateTimeOffset.Now-report.Started>TimeSpan.FromSeconds(15) && !report.IsRunning()) {
                    report.State="interrupted";report.Ended=null;report.ExitCode=null;report.Error="No matching runtime process remains. Exit status unavailable.";
                    try {report.Save(folder);} catch(IOException) {} catch(UnauthorizedAccessException) {}
                }
                return report;
            }
            catch(JsonException) {} catch(IOException) {} catch(UnauthorizedAccessException) {}
        }
        return null;
    }
}
