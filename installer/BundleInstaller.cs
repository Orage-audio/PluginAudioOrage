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
        public string Vst3Name;
        public string ExeName;
        public string Tagline;
    }

    public class InstallerForm : Form
    {
        private Button installBtn;
        private Button selectAllBtn;
        private Button selectNoneBtn;
        private CheckBox cleanCacheCheck;
        private Panel pluginListPanel;
        private TextBox logBox;
        private Label statusLabel;

        private string bundleVersion = "2.0.1";
        private List<PluginMeta> manifestPlugins = new List<PluginMeta>();
        private List<CheckBox> pluginCheckBoxes = new List<CheckBox>();

        private static readonly Color BgBlack = Color.FromArgb(0, 0, 0);
        private static readonly Color BgCard = Color.FromArgb(20, 20, 23);
        private static readonly Color BgRowHover = Color.FromArgb(28, 28, 33);
        private static readonly Color Hairline = Color.FromArgb(44, 44, 52);
        private static readonly Color Amber = Color.FromArgb(217, 155, 50);
        private static readonly Color GreenOk = Color.FromArgb(34, 197, 94);
        private static readonly Color TextPrimary = Color.FromArgb(242, 244, 248);
        private static readonly Color TextMuted = Color.FromArgb(166, 174, 188);

        public InstallerForm(bool autoRunOnLoad, List<string> preselectedVst3s, bool cleanCacheDefault)
        {
            LoadEmbeddedManifestInfo();

            Text = string.Format("Orage Audio Studio Bundle v{0} - Installer Selettivo VST3 & Standalone", bundleVersion);
            ClientSize = new Size(700, 620);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            BackColor = BgBlack;
            ForeColor = TextPrimary;
            Font = new Font("Segoe UI", 9.2f, FontStyle.Regular);

            // Header Panel
            Panel headerPanel = new Panel();
            headerPanel.Dock = DockStyle.Top;
            headerPanel.Height = 74;
            headerPanel.BackColor = BgCard;

            Panel headerLine = new Panel();
            headerLine.Dock = DockStyle.Bottom;
            headerLine.Height = 1;
            headerLine.BackColor = Hairline;
            headerPanel.Controls.Add(headerLine);

            Label brandTitle = new Label();
            brandTitle.Text = string.Format("ORAGE AUDIO  //  STUDIO BUNDLE v{0}", bundleVersion);
            brandTitle.ForeColor = TextPrimary;
            brandTitle.Font = new Font("Segoe UI", 12.5f, FontStyle.Bold);
            brandTitle.Location = new Point(22, 14);
            brandTitle.AutoSize = true;

            Label subTitle = new Label();
            subTitle.Text = "Scegli quali plugin installare o aggiornare (VST3 64-bit + Standalone Windows)";
            subTitle.ForeColor = Amber;
            subTitle.Font = new Font("Segoe UI", 8.8f, FontStyle.Regular);
            subTitle.Location = new Point(22, 42);
            subTitle.AutoSize = true;

            headerPanel.Controls.Add(brandTitle);
            headerPanel.Controls.Add(subTitle);
            Controls.Add(headerPanel);

            // Selection Toolbar
            Label selectTitle = new Label();
            selectTitle.Text = "1. SELEZIONA I PLUGIN DA INSTALLARE";
            selectTitle.ForeColor = TextMuted;
            selectTitle.Font = new Font("Segoe UI", 8.2f, FontStyle.Bold);
            selectTitle.Location = new Point(22, 88);
            selectTitle.AutoSize = true;
            Controls.Add(selectTitle);

            selectAllBtn = new Button();
            selectAllBtn.Text = "Seleziona tutti";
            selectAllBtn.BackColor = BgCard;
            selectAllBtn.ForeColor = TextPrimary;
            selectAllBtn.FlatStyle = FlatStyle.Flat;
            selectAllBtn.FlatAppearance.BorderColor = Hairline;
            selectAllBtn.FlatAppearance.BorderSize = 1;
            selectAllBtn.Font = new Font("Segoe UI", 8.0f, FontStyle.Bold);
            selectAllBtn.Size = new Size(108, 24);
            selectAllBtn.Location = new Point(448, 84);
            selectAllBtn.Cursor = Cursors.Hand;
            selectAllBtn.Click += delegate { SetAllPluginsChecked(true); };
            Controls.Add(selectAllBtn);

            selectNoneBtn = new Button();
            selectNoneBtn.Text = "Deseleziona tutti";
            selectNoneBtn.BackColor = BgCard;
            selectNoneBtn.ForeColor = TextMuted;
            selectNoneBtn.FlatStyle = FlatStyle.Flat;
            selectNoneBtn.FlatAppearance.BorderColor = Hairline;
            selectNoneBtn.FlatAppearance.BorderSize = 1;
            selectNoneBtn.Font = new Font("Segoe UI", 8.0f, FontStyle.Regular);
            selectNoneBtn.Size = new Size(116, 24);
            selectNoneBtn.Location = new Point(562, 84);
            selectNoneBtn.Cursor = Cursors.Hand;
            selectNoneBtn.Click += delegate { SetAllPluginsChecked(false); };
            Controls.Add(selectNoneBtn);

            // Scrollable Plugin Checklist Container
            Panel listBorder = new Panel();
            listBorder.Location = new Point(22, 114);
            listBorder.Size = new Size(656, 232);
            listBorder.BackColor = Hairline;
            listBorder.Padding = new Padding(1);
            Controls.Add(listBorder);

            pluginListPanel = new Panel();
            pluginListPanel.Dock = DockStyle.Fill;
            pluginListPanel.BackColor = BgCard;
            pluginListPanel.AutoScroll = true;
            listBorder.Controls.Add(pluginListPanel);

            PopulatePluginRows(preselectedVst3s);

            // Cache option checkbox
            cleanCacheCheck = new CheckBox();
            cleanCacheCheck.Text = "Aggiorna cache Ableton Live solo per i plugin selezionati (lascia intatti gli altri preset)";
            cleanCacheCheck.Checked = cleanCacheDefault;
            cleanCacheCheck.ForeColor = TextMuted;
            cleanCacheCheck.BackColor = BgBlack;
            cleanCacheCheck.Font = new Font("Segoe UI", 8.2f, FontStyle.Regular);
            cleanCacheCheck.Location = new Point(22, 354);
            cleanCacheCheck.Size = new Size(656, 22);
            Controls.Add(cleanCacheCheck);

            // Status Label
            statusLabel = new Label();
            statusLabel.ForeColor = Amber;
            statusLabel.Font = new Font("Segoe UI", 9.0f, FontStyle.Bold);
            statusLabel.Location = new Point(22, 384);
            statusLabel.Size = new Size(656, 22);
            Controls.Add(statusLabel);

            // Log Box
            logBox = new TextBox();
            logBox.Multiline = true;
            logBox.ReadOnly = true;
            logBox.ScrollBars = ScrollBars.Vertical;
            logBox.BackColor = BgCard;
            logBox.ForeColor = Color.FromArgb(208, 214, 224);
            logBox.Font = new Font("Consolas", 8.6f);
            logBox.Location = new Point(22, 410);
            logBox.Size = new Size(656, 134);
            logBox.BorderStyle = BorderStyle.FixedSingle;
            Controls.Add(logBox);

            // Primary Amber Install Button
            installBtn = new Button();
            installBtn.BackColor = Amber;
            installBtn.ForeColor = BgBlack;
            installBtn.FlatStyle = FlatStyle.Flat;
            installBtn.Font = new Font("Segoe UI", 10.2f, FontStyle.Bold);
            installBtn.Location = new Point(22, 556);
            installBtn.Size = new Size(656, 46);
            installBtn.Cursor = Cursors.Hand;
            installBtn.FlatAppearance.BorderSize = 0;
            installBtn.Click += delegate { RunInstallation(false); };
            Controls.Add(installBtn);

            UpdateSelectionUiState();

            Log(string.Format("Orage Audio Studio Bundle v{0} - Installer Selettivo Windows x64", bundleVersion));
            Log("Cartella VST3: C:\\Program Files\\Common Files\\VST3\\Orage Audio\\");
            Log("Spunta i plugin desiderati qui sopra e premi il pulsante ambra per avviare l'installazione.");
            Log("I plugin NON selezionati non verranno toccati ne sovrascritti.");

            if (autoRunOnLoad)
            {
                Shown += delegate { RunInstallation(false); };
            }
        }

        private void PopulatePluginRows(List<string> preselectedVst3s)
        {
            pluginListPanel.Controls.Clear();
            pluginCheckBoxes.Clear();

            int rowHeight = 45;
            int y = 0;
            int rowWidth = pluginListPanel.ClientSize.Width - (manifestPlugins.Count * rowHeight > 228 ? 20 : 2);
            if (rowWidth < 600) rowWidth = 630;

            for (int i = 0; i < manifestPlugins.Count; i++)
            {
                PluginMeta pm = manifestPlugins[i];
                bool isChecked = true;
                if (preselectedVst3s != null && preselectedVst3s.Count > 0)
                {
                    isChecked = false;
                    foreach (string s in preselectedVst3s)
                    {
                        if (s.Equals(pm.Vst3Name, StringComparison.OrdinalIgnoreCase))
                        {
                            isChecked = true;
                            break;
                        }
                    }
                }

                Panel row = new Panel();
                row.Location = new Point(0, y);
                row.Size = new Size(rowWidth, rowHeight);
                row.BackColor = BgCard;
                row.Cursor = Cursors.Hand;

                CheckBox cb = new CheckBox();
                cb.Tag = pm;
                cb.Checked = isChecked;
                cb.Text = string.Format("{0}   (v{1})", pm.DisplayName, pm.Version);
                cb.ForeColor = TextPrimary;
                cb.Font = new Font("Segoe UI", 9.2f, FontStyle.Bold);
                cb.Location = new Point(12, 4);
                cb.Size = new Size(rowWidth - 24, 20);
                cb.Cursor = Cursors.Hand;
                cb.CheckedChanged += delegate { UpdateSelectionUiState(); };

                Label desc = new Label();
                desc.Text = pm.Tagline;
                desc.ForeColor = TextMuted;
                desc.Font = new Font("Segoe UI", 8.0f, FontStyle.Regular);
                desc.Location = new Point(30, 24);
                desc.Size = new Size(rowWidth - 42, 16);
                desc.AutoEllipsis = true;
                desc.Cursor = Cursors.Hand;

                CheckBox localCb = cb;
                desc.Click += delegate { localCb.Checked = !localCb.Checked; };
                row.Click += delegate { localCb.Checked = !localCb.Checked; };

                row.Controls.Add(cb);
                row.Controls.Add(desc);

                if (i < manifestPlugins.Count - 1)
                {
                    Panel sep = new Panel();
                    sep.Dock = DockStyle.Bottom;
                    sep.Height = 1;
                    sep.BackColor = Color.FromArgb(32, 32, 38);
                    row.Controls.Add(sep);
                }

                pluginListPanel.Controls.Add(row);
                pluginCheckBoxes.Add(cb);
                y += rowHeight;
            }
        }

        private void SetAllPluginsChecked(bool state)
        {
            foreach (CheckBox cb in pluginCheckBoxes)
            {
                cb.Checked = state;
            }
            UpdateSelectionUiState();
        }

        private List<PluginMeta> GetSelectedPlugins()
        {
            List<PluginMeta> selected = new List<PluginMeta>();
            foreach (CheckBox cb in pluginCheckBoxes)
            {
                if (cb.Checked && cb.Tag is PluginMeta)
                {
                    selected.Add((PluginMeta)cb.Tag);
                }
            }
            return selected;
        }

        private void UpdateSelectionUiState()
        {
            int count = GetSelectedPlugins().Count;
            int total = manifestPlugins.Count;

            if (statusLabel != null)
            {
                if (count == 0)
                {
                    statusLabel.Text = "Nessun plugin selezionato. Spunta almeno un modulo dalla lista sopra.";
                    statusLabel.ForeColor = Color.FromArgb(239, 68, 68);
                }
                else if (count == total)
                {
                    statusLabel.Text = string.Format("Pronto a installare tutti i {0} plugin del bundle in 'Orage Audio'.", count);
                    statusLabel.ForeColor = Amber;
                }
                else
                {
                    statusLabel.Text = string.Format("Pronto a installare solo {0} di {1} plugin selezionati (gli altri non verranno toccati).", count, total);
                    statusLabel.ForeColor = Amber;
                }
            }

            if (installBtn != null)
            {
                if (count == 0)
                {
                    installBtn.Enabled = false;
                    installBtn.Text = "SELEZIONA ALMENO UN PLUGIN";
                    installBtn.BackColor = Color.FromArgb(52, 52, 58);
                    installBtn.ForeColor = TextMuted;
                }
                else
                {
                    installBtn.Enabled = true;
                    installBtn.BackColor = Amber;
                    installBtn.ForeColor = BgBlack;
                    installBtn.Text = count == 1
                        ? "INSTALLA 1 PLUGIN SELEZIONATO"
                        : string.Format("INSTALLA {0} PLUGIN SELEZIONATI", count);
                }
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
                        if (infoEntry != null)
                        {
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
                                        if (parts.Length >= 5)
                                        {
                                            PluginMeta pm = new PluginMeta();
                                            pm.DisplayName = parts[0].Trim();
                                            pm.Version = parts[1].Trim();
                                            pm.Vst3Name = parts[2].Trim();
                                            pm.ExeName = parts[3].Trim();
                                            pm.Tagline = parts[4].Trim();
                                            manifestPlugins.Add(pm);
                                        }
                                        else if (parts.Length >= 4)
                                        {
                                            PluginMeta pm = new PluginMeta();
                                            pm.DisplayName = parts[0].Trim();
                                            pm.Version = parts[1].Trim();
                                            pm.Vst3Name = parts[2].Trim();
                                            pm.ExeName = pm.Vst3Name.EndsWith(".vst3", StringComparison.OrdinalIgnoreCase)
                                                ? pm.Vst3Name.Substring(0, pm.Vst3Name.Length - 5) + ".exe"
                                                : pm.Vst3Name + ".exe";
                                            pm.Tagline = parts[3].Trim();
                                            manifestPlugins.Add(pm);
                                        }
                                    }
                                }
                            }
                        }

                        // Fallback: discover any VST3 folders in the zip not listed in bundle_info.txt
                        List<string> discoveredVsts = new List<string>();
                        foreach (ZipArchiveEntry entry in archive.Entries)
                        {
                            string norm = entry.FullName.Replace('\\', '/');
                            if (norm.StartsWith("VST3/", StringComparison.OrdinalIgnoreCase))
                            {
                                string rest = norm.Substring(5);
                                int slash = rest.IndexOf('/');
                                if (slash > 0)
                                {
                                    string vstFolder = rest.Substring(0, slash);
                                    if (vstFolder.EndsWith(".vst3", StringComparison.OrdinalIgnoreCase) &&
                                        !discoveredVsts.Contains(vstFolder))
                                    {
                                        discoveredVsts.Add(vstFolder);
                                    }
                                }
                            }
                        }

                        foreach (string vstFolder in discoveredVsts)
                        {
                            bool exists = false;
                            foreach (PluginMeta pm in manifestPlugins)
                            {
                                if (pm.Vst3Name.Equals(vstFolder, StringComparison.OrdinalIgnoreCase))
                                {
                                    exists = true;
                                    break;
                                }
                            }
                            if (!exists)
                            {
                                string baseName = vstFolder.Substring(0, vstFolder.Length - 5);
                                PluginMeta pm = new PluginMeta();
                                pm.DisplayName = baseName;
                                pm.Version = bundleVersion;
                                pm.Vst3Name = vstFolder;
                                pm.ExeName = baseName + ".exe";
                                pm.Tagline = "Plugin VST3 & Standalone Orage Audio";
                                manifestPlugins.Add(pm);
                            }
                        }
                    }
                }
            }
            catch
            {
                // Ignore and rely on extracted fallback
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

        private void SetControlsEnabled(bool enabled)
        {
            if (installBtn != null) installBtn.Enabled = enabled;
            if (selectAllBtn != null) selectAllBtn.Enabled = enabled;
            if (selectNoneBtn != null) selectNoneBtn.Enabled = enabled;
            if (cleanCacheCheck != null) cleanCacheCheck.Enabled = enabled;
            foreach (CheckBox cb in pluginCheckBoxes)
            {
                cb.Enabled = enabled;
            }
        }

        public bool RunInstallation(bool silent)
        {
            try
            {
                List<PluginMeta> selectedPlugins = GetSelectedPlugins();
                if (selectedPlugins.Count == 0)
                {
                    if (!silent)
                    {
                        MessageBox.Show("Seleziona almeno un plugin prima di avviare l'installazione.", "Nessun plugin selezionato", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    }
                    return false;
                }

                SetControlsEnabled(false);

                string commonVst3 = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonProgramFiles), "VST3");

                if (!CanWriteToVst3Folder(commonVst3) && !silent)
                {
                    Log("[*] Richiesta permessi di Amministratore per scrivere in C:\\Program Files\\Common Files\\VST3...");
                    StringBuilder selArg = new StringBuilder();
                    for (int i = 0; i < selectedPlugins.Count; i++)
                    {
                        if (i > 0) selArg.Append("|");
                        selArg.Append(selectedPlugins[i].Vst3Name);
                    }
                    string extraArgs = string.Format("--elevated-auto \"--select={0}\"", selArg.ToString());
                    if (cleanCacheCheck != null && !cleanCacheCheck.Checked)
                    {
                        extraArgs += " --no-cache-clean";
                    }

                    ProcessStartInfo psi = new ProcessStartInfo();
                    psi.FileName = Application.ExecutablePath;
                    psi.Arguments = extraArgs;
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
                        "Ableton Live e attualmente aperto.\nPer garantire che Ableton rilevi subito i plugin selezionati senza blocchi sui file, vuoi chiudere Ableton Live automaticamente adesso?",
                        "Ableton Live Rilevato",
                        MessageBoxButtons.YesNoCancel,
                        MessageBoxIcon.Warning);

                    if (dr == DialogResult.Cancel)
                    {
                        SetControlsEnabled(true);
                        UpdateSelectionUiState();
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

                Log(string.Format("[*] Estrazione dei {0} plugin selezionati...", selectedPlugins.Count));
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

                // 3. Install bundled Montserrat fonts (if missing)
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

                // 4. Clean legacy duplicates ONLY for selected plugins
                string[] legacyFolders = new string[] { "DaMA", "Orage", "PLF Antigravity", "PLF Audio Lab" };
                List<string> installedVstNames = new List<string>();
                List<string> pluginBaseNames = new List<string>();

                string extractedVstRoot = Path.Combine(tempExtract, "VST3");
                string extractedStandaloneRoot = Path.Combine(tempExtract, "Standalone");
                DateTime nowUtc = DateTime.UtcNow;
                int standaloneCount = 0;

                foreach (PluginMeta pm in selectedPlugins)
                {
                    // Remove old duplicates outside 'Orage Audio' ONLY for this plugin
                    RemovePathSafe(Path.Combine(commonVst3, pm.Vst3Name));
                    foreach (string lf in legacyFolders)
                    {
                        RemovePathSafe(Path.Combine(commonVst3, lf, pm.Vst3Name));
                    }

                    // Copy VST3
                    string srcVst = Path.Combine(extractedVstRoot, pm.Vst3Name);
                    if (Directory.Exists(srcVst))
                    {
                        string dstVst = Path.Combine(targetVst3Dir, pm.Vst3Name);
                        CopyDirectory(srcVst, dstVst);
                        TouchDirectoryTimestamps(dstVst, nowUtc);
                        installedVstNames.Add(pm.Vst3Name);

                        string baseName = pm.Vst3Name.EndsWith(".vst3", StringComparison.OrdinalIgnoreCase)
                            ? pm.Vst3Name.Substring(0, pm.Vst3Name.Length - 5)
                            : pm.Vst3Name;
                        if (!pluginBaseNames.Contains(baseName))
                            pluginBaseNames.Add(baseName);

                        Log("[OK] Installato VST3: " + dstVst);
                    }
                    else
                    {
                        Log("[!] Attenzione: cartella VST3 non trovata nel pacchetto per " + pm.Vst3Name);
                    }

                    // Copy corresponding Standalone .exe
                    if (!string.IsNullOrEmpty(pm.ExeName))
                    {
                        string srcExe = Path.Combine(extractedStandaloneRoot, pm.ExeName);
                        if (File.Exists(srcExe))
                        {
                            File.Copy(srcExe, Path.Combine(standaloneDir, pm.ExeName), true);
                            standaloneCount++;
                        }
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

                if (standaloneCount > 0)
                {
                    Log(string.Format("[OK] Installate {0} app Standalone in: {1}", standaloneCount, standaloneDir));
                }

                // 5. Clean Ableton Live Cache ONLY for the selected plugins (if checkbox is checked)
                bool shouldCleanCache = cleanCacheCheck == null || cleanCacheCheck.Checked;
                if (shouldCleanCache && installedVstNames.Count > 0)
                {
                    Log("[*] Aggiornamento mirato cache Ableton Live solo per i plugin installati...");
                    CleanAbletonCacheSelective(pluginBaseNames, installedVstNames);
                    Log("[OK] Cache VST3 di Ableton Live aggiornata (altri plugin intatti).");
                }
                else
                {
                    Log("[i] Pulizia cache Ableton saltata come richiesto.");
                }

                // Cleanup temp files
                try { File.Delete(tempZip); Directory.Delete(tempExtract, true); } catch { }

                if (statusLabel != null)
                {
                    statusLabel.Text = string.Format("INSTALLAZIONE COMPLETATA ({0} plugin)! Apri Ableton -> Plug-in -> VST3 -> Orage Audio.", installedVstNames.Count);
                    statusLabel.ForeColor = GreenOk;
                }
                if (installBtn != null)
                {
                    installBtn.Text = "INSTALLAZIONE COMPLETATA CON SUCCESSO";
                    installBtn.BackColor = GreenOk;
                    installBtn.ForeColor = BgBlack;
                }

                if (!silent)
                {
                    StringBuilder summary = new StringBuilder();
                    summary.AppendFormat("Installazione completata ({0} plugin installati su {1}):\n\n", selectedPlugins.Count, manifestPlugins.Count);
                    foreach (PluginMeta pm in selectedPlugins)
                    {
                        summary.AppendFormat("- {0} (v{1})\n", pm.DisplayName, pm.Version);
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
                SetControlsEnabled(true);
                UpdateSelectionUiState();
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

        private void CleanAbletonCacheSelective(List<string> pluginBaseNames, List<string> installedVstNames)
        {
            if (pluginBaseNames.Count == 0 && installedVstNames.Count == 0) return;

            List<string> tokens = new List<string>(pluginBaseNames);
            foreach (string b in pluginBaseNames)
            {
                if (b.Equals("Vox2D", StringComparison.OrdinalIgnoreCase))
                {
                    if (!tokens.Contains("Orage 2D-VOX")) tokens.Add("Orage 2D-VOX");
                    if (!tokens.Contains("2D-VOX")) tokens.Add("2D-VOX");
                }
                else if (b.IndexOf("Little Cosm", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    if (!tokens.Contains("Little Cosm")) tokens.Add("Little Cosm");
                }
            }

            StringBuilder pluginLikeSql = new StringBuilder();
            for (int i = 0; i < tokens.Count; i++)
            {
                if (i > 0) pluginLikeSql.Append(" OR ");
                pluginLikeSql.AppendFormat("name LIKE '%{0}%'", SqlEscape(tokens[i]));
            }

            StringBuilder moduleLikeSql = new StringBuilder();
            for (int i = 0; i < installedVstNames.Count; i++)
            {
                if (i > 0) moduleLikeSql.Append(" OR ");
                moduleLikeSql.AppendFormat("path LIKE '%{0}%'", SqlEscape(installedVstNames[i]));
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
                    Log("    Aggiornati indici in: " + Path.GetFileName(dbFile));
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
            bool cleanCacheDefault = true;
            List<string> preselectedVst3s = null;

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
                else if (a.Equals("--no-cache-clean", StringComparison.OrdinalIgnoreCase))
                {
                    cleanCacheDefault = false;
                }
                else if (a.StartsWith("--select=", StringComparison.OrdinalIgnoreCase))
                {
                    string val = a.Substring("--select=".Length);
                    preselectedVst3s = new List<string>();
                    foreach (string item in val.Split('|'))
                    {
                        string trimmed = item.Trim();
                        if (trimmed.Length > 0) preselectedVst3s.Add(trimmed);
                    }
                }
            }

            if (silent)
            {
                InstallerForm f = new InstallerForm(false, preselectedVst3s, cleanCacheDefault);
                return f.RunInstallation(true) ? 0 : 1;
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new InstallerForm(autoRun, preselectedVst3s, cleanCacheDefault));
            return 0;
        }
    }
}
