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

        private static readonly string[] Languages = { "zh-CN", "zh-TW", "en", "ja", "ko", "fr", "de", "es", "ru", "pt", "it", "ar", "hi", "id", "vi" };
        private static readonly string[][] Labels = {
            new string[] {"MoleculeStudio 数据库", "MoleculeStudio 資料庫", "MoleculeStudio Database", "MoleculeStudio データベース", "MoleculeStudio 데이터베이스", "MoleculeStudio Base de données", "MoleculeStudio Datenbank", "MoleculeStudio Base de datos", "MoleculeStudio База данных", "MoleculeStudio Banco de dados", "MoleculeStudio Database", "MoleculeStudio قاعدة البيانات", "MoleculeStudio डेटाबेस", "MoleculeStudio Basis data", "MoleculeStudio Cơ sở dữ liệu"},
            new string[] {"无法启动数据库服务。请检查本地端口和 Python 环境。", "無法啟動資料庫服務。請檢查本地埠和 Python 環境。", "Cannot start the database service; check the local port and Python environment", "データベースサービスを起動できません。ローカルポートと Python 環境を確認してください", "데이터베이스 서비스를 시작할 수 없습니다. 로컬 포트와 Python 환경을 확인하십시오", "Impossible de démarrer le service de base de données ; vérifiez le port local et l'environnement Python", "Datenbankdienst kann nicht gestartet werden; prüfen Sie den lokalen Port und die Python-Umgebung", "No se puede iniciar el servicio de la base de datos; compruebe el puerto local y el entorno de Python", "Не удалось запустить службу базы данных; проверьте локальный порт и среду Python", "Não foi possível iniciar o serviço do banco de dados; verifique a porta local e o ambiente Python", "Impossibile avviare il servizio del database; controlla la porta locale e l'ambiente Python", "تعذر بدء خدمة قاعدة البيانات؛ تحقق من المنفذ المحلي وبيئة Python", "डेटाबेस सेवा प्रारंभ करने में विफल; स्थानीय पोर्ट और Python वातावरण जाँचें", "Tidak dapat memulai layanan basis data; periksa port lokal dan lingkungan Python", "Không thể khởi động dịch vụ cơ sở dữ liệu; hãy kiểm tra cổng cục bộ và môi trường Python"},
            new string[] {"打开数据库网页失败", "開啟資料庫網頁失敗", "Failed to open database web page", "データベースのウェブページを開けませんでした", "데이터베이스 웹 페이지를 열지 못했습니다", "Impossible d'ouvrir la page web de la base de données", "Datenbank-Webseite konnte nicht geöffnet werden", "No se pudo abrir la página web de la base de datos", "Не удалось открыть веб-страницу базы данных", "Não foi possível abrir a página da web do banco de dados", "Impossibile aprire la pagina web del database", "تعذر فتح صفحة ويب قاعدة البيانات", "डेटाबेस वेब पेज खोलने में विफल", "Gagal membuka halaman web basis data", "Không thể mở trang web cơ sở dữ liệu"},
            new string[] {"找不到数据库后端脚本", "找不到資料庫後端指令碼", "Database backend script not found", "データベースのバックエンドスクリプトが見つかりません", "데이터베이스 백엔드 스크립트를 찾을 수 없습니다", "Script de backend de la base de données introuvable", "Datenbank-Backend-Skript nicht gefunden", "No se encontró el script de backend de la base de datos", "Скрипт бэкенда базы данных не найден", "Script de backend do banco de dados não encontrado", "Script backend del database non trovato", "لم يتم العثور على النص البرمجي الخلفي لقاعدة البيانات", "डेटाबेस बैकएंड स्क्रिप्ट नहीं मिली", "Skrip backend basis data tidak ditemukan", "Không tìm thấy tập lệnh backend của cơ sở dữ liệu"}
        };
        private static int lang = 2;
        private static string T(int index) { return Labels[index][lang]; }

        [STAThread]
        private static void Main(string[] args)
        {
            string initialTab = "reactions";
            string action = "open";
            string inputCdxml = "";
            string insertBridge = "";
            string previewPng = "";
            bool daemonOnly = false;
            string language = "";

            for (int i = 0; i < args.Length; i++)
            {
                if (args[i] == "--lang" && i + 1 < args.Length) language = args[++i];
                else if (args[i] == "--tab" && i + 1 < args.Length) initialTab = args[++i];
                else if (args[i] == "--action" && i + 1 < args.Length) action = args[++i];
                else if (args[i] == "--input-cdxml" && i + 1 < args.Length) inputCdxml = args[++i];
                else if (args[i] == "--insert-bridge" && i + 1 < args.Length) insertBridge = args[++i];
                else if (args[i] == "--preview-png" && i + 1 < args.Length) previewPng = args[++i];
                else if (args[i] == "--daemon-only") daemonOnly = true;
            }

            try
            {
                int selected = Array.IndexOf(Languages, language);
                if (selected >= 0) lang = selected;
                int port = ReadConfiguredPort();
                string baseUrl = "http://127.0.0.1:" + port;

                // Keep an older running host alive until the next restart. The
                // temporary upgraded service is strictly local, never advertised.
                bool localUpgrade = IsServerAlive(baseUrl) && !SupportsFolderUpload(baseUrl);
                if (localUpgrade)
                {
                    port = port == 65535 ? port - 1 : port + 1;
                    baseUrl = "http://127.0.0.1:" + port;
                    if (IsServerAlive(baseUrl) && !SupportsFolderUpload(baseUrl))
                        throw new InvalidOperationException("Database upgrade port unavailable: " + port);
                }
                if (!IsServerAlive(baseUrl))
                {
                    StartWebServer(port, localUpgrade);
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
                            T(1) + " (" + port + ")",
                            T(0),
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
                if (selected >= 0) url += "&lang=" + Languages[selected];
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
                    T(2) + "\n" + ex.Message,
                    T(0),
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

        private static bool SupportsFolderUpload(string baseUrl)
        {
            var request = (HttpWebRequest)WebRequest.Create(baseUrl + "/api/client_info");
            request.Proxy = null;
            request.Timeout = 3500;
            using (var response = request.GetResponse())
            using (var reader = new StreamReader(response.GetResponseStream()))
            {
                var info = new JavaScriptSerializer().Deserialize<Dictionary<string, object>>(reader.ReadToEnd());
                return info.ContainsKey("attachment_upload_version");
            }
        }

        private static void StartWebServer(int port, bool localUpgrade)
        {
            string exeDir = AppDomain.CurrentDomain.BaseDirectory;
            string pythonExe = ResolvePython(exeDir);
            string scriptPath = Path.Combine(exeDir, "database_service.py");
            if (!File.Exists(scriptPath))
                throw new FileNotFoundException(T(3) + " " + scriptPath);

            var psi = new ProcessStartInfo
            {
                FileName = pythonExe,
                Arguments = "-X utf8 \"" + scriptPath + "\" --web-app --host " + (localUpgrade ? "127.0.0.1" : "0.0.0.0") + " --port " + port,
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
