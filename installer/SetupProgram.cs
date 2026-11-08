using System;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Windows.Forms;
using System.Reflection;

namespace WinDropSetup
{
    static class Program
    {
        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            string installDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "WinDrop");

            DialogResult confirm = MessageBox.Show(
                "Do you want to install WinDrop to:\n" + installDir + "\n\nClick OK to continue, or Cancel to abort.",
                "WinDrop Setup",
                MessageBoxButtons.OKCancel,
                MessageBoxIcon.Question
            );

            if (confirm != DialogResult.OK) return;

            try
            {
                if (Directory.Exists(installDir))
                {
                    try { Directory.Delete(installDir, true); } catch { }
                }
                Directory.CreateDirectory(installDir);

                string tempZip = Path.Combine(Path.GetTempPath(), "WinDrop_setup_" + Guid.NewGuid().ToString("N") + ".zip");
                
                // Read embedded resource stream
                Assembly asm = Assembly.GetExecutingAssembly();
                using (Stream stream = asm.GetManifestResourceStream("payload.zip"))
                {
                    if (stream == null)
                    {
                        MessageBox.Show("Internal error: setup payload resource not found.", "Error", MessageBoxButtons.OK, MessageBoxIcon.Error);
                        return;
                    }
                    using (FileStream fs = new FileStream(tempZip, FileMode.Create, FileAccess.Write))
                    {
                        stream.CopyTo(fs);
                    }
                }

                ZipFile.ExtractToDirectory(tempZip, installDir);
                try { File.Delete(tempZip); } catch { }

                // Desktop and Start Menu Shortcuts
                try
                {
                    Type shellType = Type.GetTypeFromProgID("WScript.Shell");
                    if (shellType != null)
                    {
                        object shell = Activator.CreateInstance(shellType);
                        string exePath = Path.Combine(installDir, "WinDrop.exe");

                        // Desktop shortcut
                        string desktopDir = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                        string deskLnk = Path.Combine(desktopDir, "WinDrop.lnk");
                        object shortcut = shellType.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { deskLnk });
                        shellType.InvokeMember("TargetPath", BindingFlags.SetProperty, null, shortcut, new object[] { exePath });
                        shellType.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, shortcut, new object[] { installDir });
                        shellType.InvokeMember("Description", BindingFlags.SetProperty, null, shortcut, new object[] { "WinDrop - Local File Sharing" });
                        shellType.InvokeMember("Save", BindingFlags.InvokeMethod, null, shortcut, null);

                        // Start menu shortcut
                        string startMenuDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "WinDrop");
                        if (!Directory.Exists(startMenuDir)) Directory.CreateDirectory(startMenuDir);
                        string menuLnk = Path.Combine(startMenuDir, "WinDrop.lnk");
                        object smShortcut = shellType.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { menuLnk });
                        shellType.InvokeMember("TargetPath", BindingFlags.SetProperty, null, smShortcut, new object[] { exePath });
                        shellType.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, smShortcut, new object[] { installDir });
                        shellType.InvokeMember("Save", BindingFlags.InvokeMethod, null, smShortcut, null);
                    }
                }
                catch { }

                DialogResult runNow = MessageBox.Show(
                    "WinDrop has been successfully installed!\n\nWould you like to run WinDrop now?",
                    "WinDrop Setup Complete",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Information
                );

                if (runNow == DialogResult.Yes)
                {
                    Process.Start(Path.Combine(installDir, "WinDrop.exe"));
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show("Installation failed:\n" + ex.Message, "WinDrop Setup Error", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }
}
