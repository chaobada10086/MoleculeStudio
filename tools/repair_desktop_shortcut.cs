using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Windows.Forms;

[assembly: AssemblyTitle("MoleculeStudio")]
[assembly: AssemblyDescription("MoleculeStudio desktop shortcut launcher")]

internal static class ShortcutRepair
{
    const string LinkDescription = "MoleculeStudio document launcher";
    const string LinkName = "MoleculeStudio（拖放打开）.lnk";

    [ComImport, Guid("2e941141-7f97-4756-ba1d-9decde894a3d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAppActivation
    {
        [PreserveSig]
        int ActivateApplication([MarshalAs(UnmanagedType.LPWStr)] string id,
            [MarshalAs(UnmanagedType.LPWStr)] string arguments, int options, out uint processId);
    }

    static bool IsMoleculeApp(string id)
    {
        return Regex.IsMatch(id ?? "", @"^(?:ChaobaDa\.MoleculeStudio_|MoleculeStudio\.)[A-Za-z0-9._-]+!MoleculeStudio$",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
    }

    static string Quote(string value) { return "\"" + value + "\""; }

    static void Activate(string id, string[] files)
    {
        if (!IsMoleculeApp(id)) throw new InvalidOperationException("未识别到 MoleculeStudio 的商店应用。");
        foreach (var file in files)
            if (!File.Exists(file)) throw new FileNotFoundException("找不到要打开的文件。", file);
        var manager = (IAppActivation)Activator.CreateInstance(Type.GetTypeFromCLSID(
            new Guid("45BA127D-10A8-46EA-8AB7-56EA9078943C")));
        try
        {
            uint processId;
            Marshal.ThrowExceptionForHR(manager.ActivateApplication(id, string.Join(" ", files.Select(Quote)), 0, out processId));
        }
        finally { Marshal.FinalReleaseComObject(manager); }
    }

    static string InstalledStoreApp()
    {
        dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("Shell.Application"));
        foreach (dynamic item in shell.NameSpace("shell:AppsFolder").Items())
        {
            string id = item.Path;
            if (IsMoleculeApp(id) && id.StartsWith("ChaobaDa.MoleculeStudio_", StringComparison.OrdinalIgnoreCase)) return id;
        }
        return null;
    }

    static void CreateLink(string input, string desktop, string launcherDirectory)
    {
        string original = input ?? Path.Combine(desktop, "MoleculeStudio.lnk");
        dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
        string executable = null, appId = null, icon = null;
        if (File.Exists(original))
        {
            dynamic old = shell.CreateShortcut(original);
            string target = old.TargetPath;
            string arguments = old.Arguments;
            icon = old.IconLocation;
            if (string.Equals(Path.GetFileName(target), "explorer.exe", StringComparison.OrdinalIgnoreCase))
            {
                var appsFolder = Regex.Match(arguments, @"shell:AppsFolder\\([A-Za-z0-9._-]+![A-Za-z0-9_-]+)", RegexOptions.IgnoreCase);
                if (appsFolder.Success && IsMoleculeApp(appsFolder.Groups[1].Value)) appId = appsFolder.Groups[1].Value;
            }
            else if (File.Exists(target) && string.IsNullOrWhiteSpace(arguments) &&
                     string.Equals(System.Diagnostics.FileVersionInfo.GetVersionInfo(target).ProductName, "MoleculeStudio", StringComparison.OrdinalIgnoreCase))
                executable = target;
        }
        if (executable == null && appId == null) appId = InstalledStoreApp();
        if (executable == null && appId == null)
            throw new InvalidOperationException("找不到已安装的 MoleculeStudio。请把原来的 MoleculeStudio 快捷方式拖到这个修复工具上重试。");

        string argumentsForLink = "";
        if (appId != null)
        {
            Directory.CreateDirectory(launcherDirectory);
            executable = Path.Combine(launcherDirectory, "MoleculeStudioLauncher.exe");
            string self = Assembly.GetExecutingAssembly().Location;
            if (!File.Exists(executable) || !File.ReadAllBytes(executable).SequenceEqual(File.ReadAllBytes(self)))
                File.Copy(self, executable, true);
            argumentsForLink = "--app " + Quote(appId);
        }

        string destination = Path.Combine(desktop, LinkName);
        dynamic link = shell.CreateShortcut(destination);
        if (File.Exists(destination) && (string)link.Description != LinkDescription)
            throw new IOException("桌面已有同名快捷方式，请先给它改名。");
        link.TargetPath = executable;
        link.Arguments = argumentsForLink;
        link.WorkingDirectory = Path.GetDirectoryName(executable);
        link.IconLocation = string.IsNullOrWhiteSpace(icon) || icon.StartsWith(",") ? executable + ",0" : icon;
        link.Description = LinkDescription;
        link.Save();
    }

    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            if (args.Length >= 2 && args[0] == "--app")
                Activate(args[1], args.Skip(2).ToArray());
            else
            {
                CreateLink(args.Length == 1 ? args[0] : null,
                    Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
                    Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "MoleculeStudio", "Shortcut"));
                MessageBox.Show("桌面已创建「MoleculeStudio（拖放打开）」。现在可以把 .cdxml 拖到这个快捷方式上。",
                    "MoleculeStudio", MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
            return 0;
        }
        catch (Exception error)
        {
            MessageBox.Show(error.Message, "MoleculeStudio", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
