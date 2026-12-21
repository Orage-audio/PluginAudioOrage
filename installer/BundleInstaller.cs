using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

namespace OrageAudioInstaller
{
    internal static class WinSqlite3
    {
        [DllImport("winsqlite3.dll", CallingConvention = CallingConvention.Cdecl)]
        public static extern int sqlite3_open(byte[] filename, out IntPtr db);

        [DllImport("winsqlite3.dll", CallingConvention = CallingConvention.Cdecl)]
        public static extern int sqlite3_exec(IntPtr db, byte[] sql, IntPtr callback, IntPtr arg, out IntPtr errMsg);

        [DllImport("winsqlite3.dll", CallingConvention = CallingConvention.Cdecl)]
        public static extern int sqlite3_close(IntPtr db);

        public static void ExecuteSql(string dbPath, string sql)
        {
            if (!File.Exists(dbPath)) return;
            IntPtr db = IntPtr.Zero;
            try
            {
                byte[] pathBytes = Encoding.UTF8.GetBytes(dbPath + "\0");
                if (sqlite3_open(pathBytes, out db) == 0 && db != IntPtr.Zero)
                {
                    byte[] sqlBytes = Encoding.UTF8.GetBytes(sql + "\0");
                    IntPtr err;
                    sqlite3_exec(db, sqlBytes, IntPtr.Zero, IntPtr.Zero, out err);
                }
            }
            catch
            {
                // Ignore if winsqlite3 is unavailable or DB is busy
            }
            finally
            {
                if (db != IntPtr.Zero)
                    sqlite3_close(db);
            }
        }
    }

    internal class PluginMeta
    {
        public string DisplayName;
        public string Version;
        public string Tagline;
        public string Vst3Name;
    }

    public class InstallerForm : Form
    {
        private Button installBtn;
        private TextBox logBox;
        private Label statusLabel;

        private string bundleVersion = "2.0.0";
        private List<PluginMeta> manifestPlugins = new List<PluginMeta>();

        public InstallerForm(bool autoRunOnLoad)
        {
            LoadEmbeddedManifestInfo();

            int pluginCount = manifestPlugins.Count;
            string countText = pluginCount > 0 ? pluginCount.ToString() : "tutti i";

            Text = string.Format("Orage Audio Studio Bundle v{0} - Installer VST3 & Standalone", bundleVersion);
            Size = new Size(680, 490);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            BackColor = Color.FromArgb(0, 0, 0);
            ForeColor = Color.FromArgb(236, 238, 242);
            Font = new Font("Segoe UI", 9.5f, FontStyle.Regular);

            Panel headerPanel = new Panel();
            headerPanel.Dock = DockStyle.Top;
            headerPanel.Height = 82;
            headerPanel.BackColor = Color.FromArgb(20, 20, 23);

            Panel hairline = new Panel();
            hairline.Dock = DockStyle.Bottom;
            hairline.Height = 1;
            hairline.BackColor = Color.FromArgb(42, 42, 48);
            headerPanel.Controls.Add(hairline);

            Label brandTitle = new Label();
            brandTitle.Text = string.Format("ORAGE AUDIO  //  STUDIO BUNDLE v{0}", bundleVersion);
            brandTitle.ForeColor = Color.FromArgb(245, 245, 248);
            brandTitle.Font = new Font("Segoe UI", 13.0f, FontStyle.Bold);
            brandTitle.Location = new Point(22, 16);
            brandTitle.AutoSize = true;

            StringBuilder namesBuilder = new StringBuilder();
            for (int i = 0; i < manifestPlugins.Count; i++)
            {
                if (i > 0) namesBuilder.Append("  +  ");
                namesBuilder.Append(manifestPlugins[i].DisplayName);
            }
            string subList = namesBuilder.Length > 0
                ? namesBuilder.ToString()
                : "Installazione dinamica di tutti i plugin Orage Audio nel pacchetto";

            Label subTitle = new Label();
            subTitle.Text = subList;
            subTitle.ForeColor = Color.FromArgb(217, 155, 50);
            subTitle.Font = new Font("Segoe UI", 8.8f, FontStyle.Regular);
            subTitle.Location = new Point(22, 46);
            subTitle.Size = new Size(628, 24);
            subTitle.AutoEllipsis = true;

            headerPanel.Controls.Add(brandTitle);
            headerPanel.Controls.Add(subTitle);
            Controls.Add(headerPanel);

            statusLabel = new Label();
            statusLabel.Text = string.Format("Pronto a installare {0} plugin nella cartella 'Orage Audio' (VST3 64-bit + Standalone).", countText);
            statusLabel.ForeColor = Color.FromArgb(217, 155, 50);
            statusLabel.Font = new Font("Segoe UI", 9.2f, FontStyle.Bold);
            statusLabel.Location = new Point(22, 96);
            statusLabel.Size = new Size(624, 24);
            Controls.Add(statusLabel);

            logBox = new TextBox();
            logBox.Multiline = true;
            logBox.ReadOnly = true;
            logBox.ScrollBars = ScrollBars.Vertical;
            logBox.BackColor = Color.FromArgb(14, 14, 17);
            logBox.ForeColor = Color.FromArgb(216, 220, 228);
            logBox.Font = new Font("Consolas", 9.0f);
            logBox.Location = new Point(22, 126);
            logBox.Size = new Size(624, 246);
            logBox.BorderStyle = BorderStyle.FixedSingle;
            Controls.Add(logBox);

            installBtn = new Button();
            installBtn.Text = string.Format("INSTALLA ORAGE AUDIO BUNDLE ({0} PLUGIN)", countText.ToUpperInvariant());
            installBtn.BackColor = Color.FromArgb(217, 155, 50);
            installBtn.ForeColor = Color.FromArgb(0, 0, 0);
            installBtn.FlatStyle = FlatStyle.Flat;
            installBtn.Font = new Font("Segoe UI", 10.2f, FontStyle.Bold);
            installBtn.Location = new Point(22, 386);
            installBtn.Size = new Size(624, 46);
            installBtn.Cursor = Cursors.Hand;
            installBtn.FlatAppearance.BorderSize = 0;
            installBtn.Click += delegate { RunInstallation(false); };
            Controls.Add(installBtn);

            Log(string.Format("Orage Audio Studio Bundle v{0} - Installer Dinamico Windows x64", bundleVersion));
            Log("Tutti i plugin verranno installati in: C:\\Program Files\\Common Files\\VST3\\Orage Audio\\");
            Log("");
            if (manifestPlugins.Count > 0)
            {
                Log(string.Format("Plugin inclusi in questo pacchetto ({0}):", manifestPlugins.Count));
                for (int i = 0; i < manifestPlugins.Count; i++)
                {
                    PluginMeta pm = manifestPlugins[i];
                    Log(string.Format("  {0}. {1} (v{2}) - {3}", i + 1, pm.DisplayName, pm.Version, pm.Tagline));
                }
            }
            else
            {
                Log("Modalita scansione automatica: verranno installati tutti i .vst3 e .exe nel pacchetto.");
            }
            Log("");
            Log("Premi il pulsante ambra qui sotto per installare i plugin e aggiornare la cache VST3 di Ableton Live.");

            if (autoRunOnLoad)
            {
                Shown += delegate { RunInstallation(false); };
            }
        }

        private void LoadEmbeddedManifestInfo()
        {
            try
            {
                Assembly asm = Assembly.GetExecutingAssembly();
                string[] resNames = asm.GetManifestResourceNames();
                if (resNames.Length == 0) return;

                using (Stream resStream = asm.GetManifestResourceStream(resNames[0]))
                {
                    if (resStream == null) return;
                    using (ZipArchive archive = new ZipArchive(resStream, ZipArchiveMode.Read))
                    {
                        ZipArchiveEntry infoEntry = archive.GetEntry("bundle_info.txt");
                        if (infoEntry == null) return;

                        using (StreamReader reader = new StreamReader(infoEntry.Open(), Encoding.UTF8))
                        {
                            string line;
                            while ((line = reader.ReadLine()) != null)
                            {
                                line = line.Trim();
                                if (line.Length == 0) continue;

                                if (line.StartsWith("VERSION="))
                                {
                                    bundleVersion = line.Substring("VERSION=".Length).Trim();
                                }
                                else if (line.StartsWith("PLUGIN="))
                                {
                                    string raw = line.Substring("PLUGIN=".Length);
                                    string[] parts = raw.Split('|');
                                    if (parts.Length >= 4)
                                    {
                                        PluginMeta pm = new PluginMeta();
                                        pm.DisplayName = parts[0].Trim();
                                        pm.Version = parts[1].Trim();
                                        pm.Vst3Name = parts[2].Trim();
                                        pm.Tagline = parts[3].Trim();
                                        manifestPlugins.Add(pm);
                                    }
                                }
                            }
                        }
                    }
                }
            }
            catch
            {
                // Fallback gracefully if bundle_info.txt is missing
            }
        }

        private void Log(string msg)
        {
            if (logBox != null)
            {
                logBox.AppendText(msg + Environment.NewLine);
            }
            Console.WriteLine(msg);
        }

        private static bool CanWriteToVst3Folder(string vst3Root)
        {
            try
            {
                Directory.CreateDirectory(vst3Root);
                string testFile = Path.Combine(vst3Root, ".orage_write_test_" + Guid.NewGuid().ToString("N"));
                File.WriteAllText(testFile, "ok");
                File.Delete(testFile);
                return true;
            }
            catch
            {
                return false;
            }
        }

        private static string SqlEscape(string value)
        {
            return value.Replace("'", "''");
        }

        public bool RunInstallation(bool silent)
        {
            try
            {
                if (installBtn != null) installBtn.Enabled = false;

                string commonVst3 = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonProgramFiles), "VST3");

                if (!CanWriteToVst3Folder(commonVst3) && !silent)
                {
                    Log("[*] Richiesta permessi di Amministratore per scrivere in C:\\Program Files\\Common Files\\VST3...");
                    ProcessStartInfo psi = new ProcessStartInfo();
                    psi.FileName = Application.ExecutablePath;
                    psi.Arguments = "--elevated-auto";
                    psi.UseShellExecute = true;
                    psi.Verb = "runas";
                    Process.Start(psi);
                    Application.Exit();
                    return true;
                }

                // 1. Check if Ableton Live is running
                Process[] allProcs = Process.GetProcesses();
                List<Process> liveList = new List<Process>();
                foreach (Process p in allProcs)
                {
                    try
                    {
                        if (p.ProcessName.Equals("Live", StringComparison.OrdinalIgnoreCase) ||
                            p.ProcessName.IndexOf("Ableton Live", StringComparison.OrdinalIgnoreCase) >= 0)
                        {
                            liveList.Add(p);
                        }
                    }
                    catch { }
                }

                if (liveList.Count > 0 && !silent)
                {
                    DialogResult dr = MessageBox.Show(
                        "Ableton Live e attualmente aperto.\nPer garantire che Ableton rilevi subito la nuova versione e aggiorni il database senza conflitti di cache, vuoi chiudere Ableton Live automaticamente adesso?",
                        "Ableton Live Rilevato",
                        MessageBoxButtons.YesNoCancel,
                        MessageBoxIcon.Warning);

                    if (dr == DialogResult.Cancel)
                    {
                        if (installBtn != null) installBtn.Enabled = true;
                        return false;
                    }
                    if (dr == DialogResult.Yes)
                    {
                        Log("[*] Chiusura di Ableton Live in corso...");
                        foreach (Process p in liveList)
                        {
                            try
                            {
                                p.CloseMainWindow();
                                p.WaitForExit(4000);
                                if (!p.HasExited) p.Kill();
                            }
                            catch { }
                        }
                        System.Threading.Thread.Sleep(800);
                    }
                }

                // 2. Extract embedded bundle_payload.zip
                string targetVst3Dir = Path.Combine(commonVst3, "Orage Audio");
                Directory.CreateDirectory(targetVst3Dir);

                string standaloneDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Orage Audio", "Standalone");
                Directory.CreateDirectory(standaloneDir);

                string tempZip = Path.Combine(Path.GetTempPath(), "OrageBundle_" + Guid.NewGuid().ToString("N") + ".zip");
                string tempExtract = Path.Combine(Path.GetTempPath(), "OrageExtract_" + Guid.NewGuid().ToString("N"));

                Log("[*] Estrazione binari Orage Audio Bundle...");
                Assembly asm = Assembly.GetExecutingAssembly();
                string[] resNames = asm.GetManifestResourceNames();
                if (resNames.Length == 0)
                    throw new Exception("Nessuna risorsa compressa trovata nell'eseguibile.");

                using (Stream resStream = asm.GetManifestResourceStream(resNames[0]))
                {
                    if (resStream == null)
                        throw new Exception("Impossibile leggere la risorsa: " + resNames[0]);

                    using (FileStream fs = new FileStream(tempZip, FileMode.Create, FileAccess.Write))
                    {
                        resStream.CopyTo(fs);
                    }
                }

                ZipFile.ExtractToDirectory(tempZip, tempExtract);

                // 3. Dynamically discover every .vst3 inside extracted VST3/
                List<string> installedVstNames = new List<string>();
                List<string> pluginBaseNames = new List<string>();
                string extractedVstRoot = Path.Combine(tempExtract, "VST3");

                if (Directory.Exists(extractedVstRoot))
                {
                    foreach (string srcVstDir in Directory.GetDirectories(extractedVstRoot, "*.vst3"))
                    {
                        string vstName = Path.GetFileName(srcVstDir);
                        installedVstNames.Add(vstName);
                        string baseName = vstName.Substring(0, vstName.Length - 5);
                        if (!pluginBaseNames.Contains(baseName))
                            pluginBaseNames.Add(baseName);
                    }
                }

                // 4. Clean old duplicate VST3 folders outside 'Orage Audio' dynamically
                Log("[*] Rimozione vecchie copie e duplicati VST3 fuori da 'Orage Audio'...");
                string[] legacyFolders = new string[] { "DaMA", "Orage", "PLF Antigravity", "PLF Audio Lab" };
                foreach (string vstName in installedVstNames)
                {
                    // Root VST3 duplicate
                    RemovePathSafe(Path.Combine(commonVst3, vstName));
                    foreach (string lf in legacyFolders)
                    {
                        RemovePathSafe(Path.Combine(commonVst3, lf, vstName));
                    }
                }
                foreach (string lf in legacyFolders)
                {
                    string legacyPath = Path.Combine(commonVst3, lf);
                    if (Directory.Exists(legacyPath) && Directory.GetFileSystemEntries(legacyPath).Length == 0)
                    {
                        try { Directory.Delete(legacyPath); } catch { }
                    }
                }

                // 5. Install bundled Montserrat fonts
                string fontsSrcDir = Path.Combine(tempExtract, "Fonts");
                if (Directory.Exists(fontsSrcDir))
                {
                    string userFontsDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Microsoft", "Windows", "Fonts");
                    try
                    {
                        Directory.CreateDirectory(userFontsDir);
                        foreach (string fontFile in Directory.GetFiles(fontsSrcDir, "*.ttf"))
                        {
                            string destFont = Path.Combine(userFontsDir, Path.GetFileName(fontFile));
                            if (!File.Exists(destFont))
                                File.Copy(fontFile, destFont, false);
                        }
                        Log("[OK] Font Orage (Montserrat) verificati sul sistema.");
                    }
                    catch { }
                }

                // 6. Install all discovered VST3 bundles
                foreach (string vstName in installedVstNames)
                {
                    string srcVst = Path.Combine(extractedVstRoot, vstName);
                    string dstVst = Path.Combine(targetVst3Dir, vstName);
                    CopyDirectory(srcVst, dstVst);
                    Log("[OK] Installato VST3: " + dstVst);
                }

                // 7. Install all discovered Standalone .exe files
                int standaloneCount = 0;
                string extractedStandaloneRoot = Path.Combine(tempExtract, "Standalone");
                if (Directory.Exists(extractedStandaloneRoot))
                {
                    foreach (string srcExe in Directory.GetFiles(extractedStandaloneRoot, "*.exe"))
                    {
                        string exeName = Path.GetFileName(srcExe);
                        File.Copy(srcExe, Path.Combine(standaloneDir, exeName), true);
                        standaloneCount++;
                    }
                }
                if (standaloneCount > 0)
                {
                    Log(string.Format("[OK] Installate {0} app Standalone in: {1}", standaloneCount, standaloneDir));
                }

                // 8. Touch timestamps to force fresh DAW scan
                DateTime nowUtc = DateTime.UtcNow;
                TouchDirectoryTimestamps(targetVst3Dir, nowUtc);
                Log("[OK] Timestamp dei binari VST3 aggiornati.");

                // 9. Clean Ableton Live SQLite Plugin Cache & PluginScanDb.txt dynamically
                Log("[*] Aggiornamento cache database Ableton Live...");
                CleanAbletonCache(pluginBaseNames, installedVstNames);
                Log("[OK] Cache VST3 di Ableton Live aggiornata con successo.");

                // Cleanup temp files
                try { File.Delete(tempZip); Directory.Delete(tempExtract, true); } catch { }

                if (statusLabel != null)
                {
                    statusLabel.Text = "INSTALLAZIONE COMPLETATA! Apri Ableton Live -> Plug-in -> VST3 -> Orage Audio.";
                    statusLabel.ForeColor = Color.FromArgb(34, 197, 94);
                }
                if (installBtn != null)
                {
                    installBtn.Text = "INSTALLAZIONE COMPLETATA CON SUCCESSO";
                    installBtn.BackColor = Color.FromArgb(34, 197, 94);
                }

                if (!silent)
                {
                    StringBuilder summary = new StringBuilder();
                    summary.AppendFormat("Orage Audio Studio Bundle v{0} installato con successo!\n\n", bundleVersion);
                    if (manifestPlugins.Count > 0)
                    {
                        foreach (PluginMeta pm in manifestPlugins)
                        {
                            summary.AppendFormat("- {0} (v{1}): {2}\n", pm.DisplayName, pm.Version, pm.Tagline);
                        }
                    }
                    else
                    {
                        foreach (string vst in installedVstNames)
                        {
                            summary.AppendFormat("- {0}\n", vst);
                        }
                    }
                    summary.AppendLine();
                    summary.AppendLine("Posizione VST3: C:\\Program Files\\Common Files\\VST3\\Orage Audio\\");
                    summary.AppendLine("Posizione Standalone: " + standaloneDir);

                    MessageBox.Show(
                        summary.ToString(),
                        "Installazione Completata",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Information);
                }
                return true;
            }
            catch (Exception ex)
            {
                Log("[ERRORE] " + ex.Message);
                if (!silent)
                {
                    MessageBox.Show("Errore durante l'installazione:\n" + ex.Message, "Errore", MessageBoxButtons.OK, MessageBoxIcon.Error);
                }
                if (installBtn != null) installBtn.Enabled = true;
                return false;
            }
        }

        private void RemovePathSafe(string path)
        {
            if (Directory.Exists(path))
            {
                try { Directory.Delete(path, true); Log("    Rimosso duplicato: " + path); } catch { }
            }
            else if (File.Exists(path))
            {
                try { File.Delete(path); Log("    Rimosso duplicato: " + path); } catch { }
            }
        }

        private static void CopyDirectory(string sourceDir, string destDir)
        {
            Directory.CreateDirectory(destDir);
            foreach (string file in Directory.GetFiles(sourceDir))
            {
                string destFile = Path.Combine(destDir, Path.GetFileName(file));
                try
                {
                    File.Copy(file, destFile, true);
                }
                catch
                {
                    try
                    {
                        string oldLocked = destFile + ".old_" + Guid.NewGuid().ToString("N");
                        if (File.Exists(destFile))
                            File.Move(destFile, oldLocked);
                        File.Copy(file, destFile, true);
                        try { File.Delete(oldLocked); } catch { }
                    }
                    catch { }
                }
            }
            foreach (string subDir in Directory.GetDirectories(sourceDir))
            {
                string destSub = Path.Combine(destDir, Path.GetFileName(subDir));
                CopyDirectory(subDir, destSub);
            }
        }

        private static void TouchDirectoryTimestamps(string dir, DateTime utcNow)
        {
            try { Directory.SetCreationTimeUtc(dir, utcNow); Directory.SetLastWriteTimeUtc(dir, utcNow); } catch { }
            try
            {
                foreach (string f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories))
                {
                    if (f.Contains(".old_"))
                    {
                        try { File.Delete(f); } catch { }
                        continue;
                    }
                    try
                    {
                        File.SetCreationTimeUtc(f, utcNow);
                        File.SetLastWriteTimeUtc(f, utcNow);
                    }
                    catch { }
                }
                foreach (string d in Directory.GetDirectories(dir, "*", SearchOption.AllDirectories))
                {
                    try
                    {
                        Directory.SetCreationTimeUtc(d, utcNow);
                        Directory.SetLastWriteTimeUtc(d, utcNow);
                    }
                    catch { }
                }
            }
            catch { }
        }

        private void CleanAbletonCache(List<string> pluginBaseNames, List<string> installedVstNames)
        {
            List<string> tokens = new List<string>(pluginBaseNames);
            string[] extraTokens = new string[] { "Orage 2D-VOX", "2D-VOX", "Little Cosm", "PLF Antigravity" };
            foreach (string t in extraTokens)
            {
                if (!tokens.Contains(t)) tokens.Add(t);
            }

            // Build dynamic SQL conditions
            StringBuilder pluginLikeSql = new StringBuilder();
            pluginLikeSql.Append("vendor IN ('Orage Audio', 'Orage', 'DaMA', 'PLF Antigravity')");
            foreach (string tok in tokens)
            {
                pluginLikeSql.AppendFormat(" OR name LIKE '%{0}%'", SqlEscape(tok));
            }

            StringBuilder moduleLikeSql = new StringBuilder();
            for (int i = 0; i < installedVstNames.Count; i++)
            {
                if (i > 0) moduleLikeSql.Append(" OR ");
                moduleLikeSql.AppendFormat("path LIKE '%{0}%'", SqlEscape(installedVstNames[i]));
            }
            if (moduleLikeSql.Length == 0)
            {
                moduleLikeSql.Append("path LIKE '%Orage Audio%'");
            }

            StringBuilder searchLikeSql = new StringBuilder();
            for (int i = 0; i < tokens.Count; i++)
            {
                if (i > 0) searchLikeSql.Append(" OR ");
                searchLikeSql.AppendFormat("content LIKE '%{0}%'", SqlEscape(tokens[i]));
            }

            string localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            string liveDbDir = Path.Combine(localAppData, "Ableton", "Live Database");
            if (Directory.Exists(liveDbDir))
            {
                foreach (string dbFile in Directory.GetFiles(liveDbDir, "Live-plugins-*.db"))
                {
                    string sql = string.Format(
                        "DELETE FROM plugins WHERE {0}; DELETE FROM plugin_modules WHERE {1};",
                        pluginLikeSql.ToString(),
                        moduleLikeSql.ToString());
                    WinSqlite3.ExecuteSql(dbFile, sql);
                    Log("    Aggiornato DB: " + Path.GetFileName(dbFile));
                }

                foreach (string dbFile in Directory.GetFiles(liveDbDir, "Live-files-*.db"))
                {
                    string sql = string.Format(
                        "DELETE FROM search_aggregation_content WHERE {0};",
                        searchLikeSql.ToString());
                    WinSqlite3.ExecuteSql(dbFile, sql);
                    Log("    Puliti indici in: " + Path.GetFileName(dbFile));
                }
            }

            string roamAppData = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
            string abletonRoam = Path.Combine(roamAppData, "Ableton");
            if (Directory.Exists(abletonRoam))
            {
                foreach (string scanFile in Directory.GetFiles(abletonRoam, "PluginScanDb*.txt", SearchOption.AllDirectories))
                {
                    try
                    {
                        string[] lines = File.ReadAllLines(scanFile);
                        using (StreamWriter sw = new StreamWriter(scanFile, false, Encoding.UTF8))
                        {
                            foreach (string line in lines)
                            {
                                bool removeLine = false;
                                foreach (string tok in tokens)
                                {
                                    if (line.IndexOf(tok, StringComparison.OrdinalIgnoreCase) >= 0)
                                    {
                                        removeLine = true;
                                        break;
                                    }
                                }
                                if (!removeLine)
                                {
                                    sw.WriteLine(line);
                                }
                            }
                        }
                    }
                    catch { }
                }
            }
        }

        [STAThread]
        public static int Main(string[] args)
        {
            bool silent = false;
            bool autoRun = false;
            foreach (string a in args)
            {
                if (a.Equals("--silent", StringComparison.OrdinalIgnoreCase) ||
                    a.Equals("/S", StringComparison.OrdinalIgnoreCase))
                {
                    silent = true;
                }
                else if (a.Equals("--elevated-auto", StringComparison.OrdinalIgnoreCase))
                {
                    autoRun = true;
                }
            }

            if (silent)
            {
                InstallerForm f = new InstallerForm(false);
                return f.RunInstallation(true) ? 0 : 1;
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new InstallerForm(autoRun));
            return 0;
        }
    }
}
