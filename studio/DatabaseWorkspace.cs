using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace MoleculeStudioDatabase
{
    internal static class Program
    {
        private const int DefaultPort = 18680;

        [STAThread]
        private static void Main(string[] args)
        {
            string initialTab = "reactions";
            string action = "open";
            string inputCdxml = "";
            string insertBridge = "";
            string previewPng = "";
            bool daemonOnly = false;

            for (int i = 0; i < args.Length; i++)
            {
                if (args[i] == "--tab" && i + 1 < args.Length) initialTab = args[++i];
                else if (args[i] == "--action" && i + 1 < args.Length) action = args[++i];
                else if (args[i] == "--input-cdxml" && i + 1 < args.Length) inputCdxml = args[++i];
                else if (args[i] == "--insert-bridge" && i + 1 < args.Length) insertBridge = args[++i];
                else if (args[i] == "--preview-png" && i + 1 < args.Length) previewPng = args[++i];
                else if (args[i] == "--daemon-only") daemonOnly = true;
            }

            try
            {
                int port = ReadConfiguredPort();
                string baseUrl = "http://127.0.0.1:" + port;

                if (!IsServerAlive(baseUrl))
                {
                    StartWebServer(port);
                    if (daemonOnly) return;
                    bool ready = false;
                    for (int attempt = 0; attempt < 45; attempt++)
                    {
                        Thread.Sleep(180);
                        if (IsServerAlive(baseUrl))
                        {
                            ready = true;
                            break;
                        }
                    }
                    if (!ready)
                    {
                        MessageBox.Show(
                            "无法在本地端口 " + port + " 启动 MoleculeStudio 数据库网页服务。\n请检查 chemistry_python 环境或端口占用情况。",
                            "MoleculeStudio 数据库",
                            MessageBoxButtons.OK,
                            MessageBoxIcon.Error);
                        return;
                    }
                }
                if (daemonOnly) return;

                string cdxmlContent = "";
                if (!string.IsNullOrEmpty(inputCdxml) && File.Exists(inputCdxml))
                {
                    try { cdxmlContent = File.ReadAllText(inputCdxml, Encoding.UTF8); } catch { }
                    try { File.Delete(inputCdxml); } catch { }
                }

                string previewB64 = "";
                if (!string.IsNullOrEmpty(previewPng) && File.Exists(previewPng))
                {
                    try { previewB64 = Convert.ToBase64String(File.ReadAllBytes(previewPng)); } catch { }
                    try { File.Delete(previewPng); } catch { }
                }

                string intentId = PostIntent(baseUrl, initialTab, action, insertBridge, cdxmlContent, previewB64);
                string url = baseUrl + "/?tab=" + Uri.EscapeDataString(initialTab);
                if (!string.IsNullOrEmpty(intentId))
                {
                    url += "&intent=" + Uri.EscapeDataString(intentId);
                }

                Process.Start(new ProcessStartInfo
                {
                    FileName = url,
                    UseShellExecute = true
                });
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    "打开数据库网页失败：\n" + ex.Message,
                    "MoleculeStudio 数据库",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error);
            }
        }

        private static int ReadConfiguredPort()
        {
            try
            {
                string cfg = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "MoleculeStudio",
                    "databases.json");
                if (!File.Exists(cfg)) return DefaultPort;
                var ser = new JavaScriptSerializer();
                var dict = ser.Deserialize<Dictionary<string, object>>(File.ReadAllText(cfg, Encoding.UTF8));
                if (dict != null && dict.ContainsKey("web_access"))
                {
                    var wa = dict["web_access"] as Dictionary<string, object>;
                    if (wa != null && wa.ContainsKey("port"))
                    {
                        int p = Convert.ToInt32(wa["port"]);
                        if (p >= 1024 && p <= 65535) return p;
                    }
                }
            }
            catch { }
            return DefaultPort;
        }

        private static bool IsServerAlive(string baseUrl)
        {
            try
            {
                var req = (HttpWebRequest)WebRequest.Create(baseUrl + "/api/health");
                req.Method = "GET";
                req.Timeout = 700;
                req.ReadWriteTimeout = 700;
                req.Proxy = null;
                using (var resp = (HttpWebResponse)req.GetResponse())
                {
                    return resp.StatusCode == HttpStatusCode.OK;
                }
            }
            catch
            {
                return false;
            }
        }

        private static void StartWebServer(int port)
        {
            string exeDir = AppDomain.CurrentDomain.BaseDirectory;
            string pythonExe = ResolvePython(exeDir);
            string scriptPath = Path.Combine(exeDir, "database_service.py");
            if (!File.Exists(scriptPath))
                throw new FileNotFoundException("找不到数据库后端脚本：" + scriptPath);

            var psi = new ProcessStartInfo
            {
                FileName = pythonExe,
                Arguments = "-X utf8 \"" + scriptPath + "\" --web-app --host 0.0.0.0 --port " + port,
                WorkingDirectory = exeDir,
                UseShellExecute = false,
                CreateNoWindow = true,
                WindowStyle = ProcessWindowStyle.Hidden
            };
            Process.Start(psi);
        }

        private static string PostIntent(string baseUrl, string tab, string action, string insertBridge, string cdxml, string previewPngB64)
        {
            try
            {
                var ser = new JavaScriptSerializer { MaxJsonLength = 64 * 1024 * 1024 };
                var payload = new Dictionary<string, object>
                {
                    { "tab", tab ?? "reactions" },
                    { "action", action ?? "open" },
                    { "insert_bridge", insertBridge ?? "" },
                    { "cdxml", cdxml ?? "" },
                    { "preview_png_b64", previewPngB64 ?? "" }
                };
                byte[] bytes = Encoding.UTF8.GetBytes(ser.Serialize(payload));
                var req = (HttpWebRequest)WebRequest.Create(baseUrl + "/api/desktop/intent");
                req.Method = "POST";
                req.ContentType = "application/json; charset=utf-8";
                req.ContentLength = bytes.Length;
                req.Timeout = 3000;
                req.Proxy = null;
                using (var stream = req.GetRequestStream())
                {
                    stream.Write(bytes, 0, bytes.Length);
                }
                using (var resp = (HttpWebResponse)req.GetResponse())
                using (var reader = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
                {
                    var dict = ser.Deserialize<Dictionary<string, object>>(reader.ReadToEnd());
                    if (dict != null && dict.ContainsKey("intent_id"))
                        return Convert.ToString(dict["intent_id"]);
                }
            }
            catch { }
            return "";
        }

        private static string ResolvePython(string exeDir)
        {
            string appDataIni = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "MoleculeStudio",
                "chemistry_backend.ini");
            string localIni = Path.Combine(exeDir, "chemistry_backend.ini");
            string iniPath = File.Exists(appDataIni) ? appDataIni : localIni;
            string py = "";
            if (File.Exists(iniPath))
            {
                string text = ReadIniText(iniPath);
                foreach (string raw in text.Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries))
                {
                    string line = raw.Trim();
                    if (line.StartsWith("ChemistryPython=", StringComparison.OrdinalIgnoreCase))
                        py = line.Substring("ChemistryPython=".Length).Trim();
                    else if (string.IsNullOrEmpty(py) && line.StartsWith("Python=", StringComparison.OrdinalIgnoreCase))
                        py = line.Substring("Python=".Length).Trim();
                }
            }
            if (!string.IsNullOrEmpty(py))
            {
                if (!Path.IsPathRooted(py)) py = Path.Combine(exeDir, py);
                if (File.Exists(py)) return py;
            }
            string bundled = Path.Combine(exeDir, "chemistry_python", "python.exe");
            if (File.Exists(bundled)) return bundled;
            return "python.exe";
        }

        private static string ReadIniText(string path)
        {
            byte[] bytes = File.ReadAllBytes(path);
            if (bytes.Length >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
                return Encoding.Unicode.GetString(bytes, 2, bytes.Length - 2);
            if (bytes.Length >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
                return Encoding.BigEndianUnicode.GetString(bytes, 2, bytes.Length - 2);
            return Encoding.UTF8.GetString(bytes);
        }
    }
}
