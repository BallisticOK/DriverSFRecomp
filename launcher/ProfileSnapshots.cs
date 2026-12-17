using System.Security.Cryptography;
using System.Text.Json;

namespace DriverSF;

internal static class ProfileSnapshots
{
    const string Manifest="snapshot.json";
    static Dictionary<string,string> Hashes(string directory) {
        var files=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        void Walk(string current) {
            foreach(var entry in Directory.EnumerateFileSystemEntries(current)) {
                var attr=File.GetAttributes(entry);
                if(attr.HasFlag(FileAttributes.ReparsePoint))throw new IOException("Profile contains a link: "+entry);
                if(attr.HasFlag(FileAttributes.Directory))Walk(entry);
                else {using var f=File.OpenRead(entry);files.Add(Path.GetRelativePath(directory,entry),Convert.ToHexString(SHA256.HashData(f)));}
            }
        }
        if(File.GetAttributes(directory).HasFlag(FileAttributes.ReparsePoint))throw new IOException("Profile directory is a link.");
        Walk(directory);return files;
    }
    static void Match(Dictionary<string,string> expected,Dictionary<string,string> actual) {
        if(expected.Count!=actual.Count||expected.Any(x=>!actual.TryGetValue(x.Key,out var hash)||hash!=x.Value))throw new IOException("Snapshot verification failed.");
    }
    static void Copy(string source,string destination,Dictionary<string,string> hashes) {
        Directory.CreateDirectory(destination);
        foreach(var key in hashes.Keys) {
            var from=Path.Combine(source,key); var to=Path.Combine(destination,key);
            Directory.CreateDirectory(Path.GetDirectoryName(to)!); File.Copy(from,to,false);
        }
        Match(hashes,Hashes(destination));
    }
    internal static string Backup(string root) {
        var profile=Path.Combine(root,"profile");
        if(!Directory.Exists(profile))throw new DirectoryNotFoundException("No profile exists yet.");
        var snapshots=Path.Combine(root,"profile-backups");Directory.CreateDirectory(snapshots);
        var final=Path.Combine(snapshots,DateTime.Now.ToString("yyyyMMdd-HHmmss-fff")+"-"+Guid.NewGuid().ToString("N")[..8]);
        var stage=final+".partial"; var hashes=Hashes(profile);
        try {
            Copy(profile,Path.Combine(stage,"data"),hashes);
            Match(hashes,Hashes(profile));
            File.WriteAllText(Path.Combine(stage,Manifest),JsonSerializer.Serialize(hashes));
            Directory.Move(stage,final);return final;
        } finally {if(Directory.Exists(stage))Directory.Delete(stage,true);}
    }
    internal static string Restore(string root,string snapshot) {
        var snapshots=Path.GetFullPath(Path.Combine(root,"profile-backups"));
        snapshot=Path.GetFullPath(snapshot);
        if(!string.Equals(Path.GetDirectoryName(snapshot),snapshots,StringComparison.OrdinalIgnoreCase) || snapshot.EndsWith(".partial"))throw new IOException("Choose a completed snapshot from profile-backups.");
        if(File.GetAttributes(snapshot).HasFlag(FileAttributes.ReparsePoint))throw new IOException("Snapshot directory is a link.");
        var data=Path.Combine(snapshot,"data");
        var expected=JsonSerializer.Deserialize<Dictionary<string,string>>(File.ReadAllText(Path.Combine(snapshot,Manifest)))??throw new IOException("Invalid snapshot manifest.");
        var actual=Hashes(data);Match(expected,actual);
        var profile=Path.Combine(root,"profile");
        var stage=Path.Combine(root,"profile-restore-"+Guid.NewGuid().ToString("N"));
        var retained=Path.Combine(snapshots,"pre-restore-"+DateTime.Now.ToString("yyyyMMdd-HHmmss-fff")+"-"+Guid.NewGuid().ToString("N")[..8]);
        try {
            Copy(data,stage,actual);
            if(Directory.Exists(profile)) {
                // Retain the original directory and write a verified manifest before replacing it.
                var before=Hashes(profile);
                Directory.CreateDirectory(retained);
                File.WriteAllText(Path.Combine(retained,Manifest),JsonSerializer.Serialize(before));
                Directory.Move(profile,Path.Combine(retained,"data"));
            }
            try {Directory.Move(stage,profile);}
            catch {if(Directory.Exists(Path.Combine(retained,"data"))&&!Directory.Exists(profile))Directory.Move(Path.Combine(retained,"data"),profile);throw;}
            return retained;
        } finally {if(Directory.Exists(stage))Directory.Delete(stage,true);}
    }
}
