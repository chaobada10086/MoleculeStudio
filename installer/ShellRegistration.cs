using System;
using System.IO;
using System.Runtime.InteropServices;
using Microsoft.Win32;

internal static class ShellRegistration
{
    const string Classes = @"Software\Classes\";
    const string FileExts = @"Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\";
    const string Capabilities = @"Software\MoleculeStudio\Capabilities";

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    static extern void SHChangeNotify(uint eventId, uint flags, string item1, IntPtr item2);

    internal static void NotifyShortcutUpdated(string linkPath)
    {
        if (!String.IsNullOrEmpty(linkPath))
            SHChangeNotify(0x00002000, 0x0005, linkPath, IntPtr.Zero); // SHCNE_UPDATEITEM | SHCNF_PATHW
        SHChangeNotify(0x08000000, 0, null, IntPtr.Zero); // SHCNE_ASSOCCHANGED
    }

    static bool NonEmpty(RegistryKey root, string path)
    {
        using (var key = root.OpenSubKey(path))
            return key != null && (key.ValueCount != 0 || key.SubKeyCount != 0);
    }

    static bool HasHandler(string extension)
    {
        using (var choice = Registry.CurrentUser.OpenSubKey(FileExts + extension + @"\UserChoice"))
            if (choice != null && !String.IsNullOrEmpty(choice.GetValue("ProgId") as string)) return true;
        using (var key = Registry.ClassesRoot.OpenSubKey(extension))
            if (key != null && !String.IsNullOrEmpty(key.GetValue("") as string)) return true;
        return NonEmpty(Registry.ClassesRoot, extension + @"\OpenWithProgids")
            || NonEmpty(Registry.ClassesRoot, extension + @"\OpenWithList")
            || NonEmpty(Registry.CurrentUser, FileExts + extension + @"\OpenWithProgids")
            || NonEmpty(Registry.CurrentUser, FileExts + extension + @"\OpenWithList");
    }

    static void Write(string keyPath, string name, string value)
    {
        using (var key = Registry.CurrentUser.CreateSubKey(keyPath))
            key.SetValue(name, value);
    }

    static void RegisterType(string extension, string progId, string label, string exe)
    {
        // Compare against registrations from both hives before adding our candidate.
        bool unclaimed = !HasHandler(extension);
        string command = "\"" + exe + "\" \"%1\"";
        Write(Classes + progId, "", label);
        Write(Classes + progId + @"\DefaultIcon", "", exe + ",0");
        Write(Classes + progId + @"\shell\open\command", "", command);
        using (var openWith = Registry.CurrentUser.CreateSubKey(Classes + extension + @"\OpenWithProgids"))
            openWith.SetValue(progId, new byte[0], RegistryValueKind.None);
        if (unclaimed || (extension == ".molstudio" && HasEmptyNativePlaceholder()))
            Write(Classes + extension, "", progId);
        Write(Capabilities + @"\FileAssociations", extension, progId);
    }

    static bool HasEmptyNativePlaceholder()
    {
        // Explorer can create this placeholder after a failed Open With attempt.
        // Repair it only for our native extension and leave any working handler alone.
        const string placeholder = "molstudio_auto_file";
        using (var key = Registry.ClassesRoot.OpenSubKey(".molstudio"))
            if (key == null || !String.Equals(key.GetValue("") as string, placeholder, StringComparison.OrdinalIgnoreCase))
                return false;
        using (var command = Registry.ClassesRoot.OpenSubKey(placeholder + @"\shell\open\command"))
            return command == null || String.IsNullOrEmpty(command.GetValue("") as string);
    }

    internal static void Register(string root, string executable = "MoleculeStudio.exe")
    {
        string exe = Path.GetFullPath(Path.Combine(root, executable));
        if (!File.Exists(exe)) throw new FileNotFoundException("MoleculeStudio.exe", exe);
        RegisterType(".molstudio", "MoleculeStudio.NativeDocument", "MoleculeStudio Document", exe);
        RegisterType(".cdxml", "MoleculeStudio.Cdxml", "ChemDraw XML Document", exe);
        string application = Classes + @"Applications\" + Path.GetFileName(exe);
        Write(application, "FriendlyAppName", "MoleculeStudio");
        Write(application + @"\shell\open\command", "", "\"" + exe + "\" \"%1\"");
        Write(application + @"\SupportedTypes", ".molstudio", "");
        Write(application + @"\SupportedTypes", ".cdxml", "");
        Write(Capabilities, "ApplicationName", "MoleculeStudio");
        Write(Capabilities, "ApplicationDescription", "Molecular structure and drawing editor");
        Write(@"Software\RegisteredApplications", "MoleculeStudio", Capabilities);
        SHChangeNotify(0x08000000, 0, null, IntPtr.Zero);
    }

    internal static bool IsExplorerShortcut(string target, string arguments)
    {
        return String.Equals(Path.GetFileName(target), "explorer.exe", StringComparison.OrdinalIgnoreCase)
            && (arguments.IndexOf("!MoleculeStudio", StringComparison.OrdinalIgnoreCase) >= 0
                || arguments.IndexOf("MoleculeStudio.exe", StringComparison.OrdinalIgnoreCase) >= 0);
    }
}
