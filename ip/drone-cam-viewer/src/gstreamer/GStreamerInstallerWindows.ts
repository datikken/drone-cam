import { execSync } from 'child_process';
import fs from 'fs';
import path from 'path';

class GStreamerInstallerWindows {
  /**
   * Checks if GStreamer is installed by looking at common paths or system PATH.
   * @returns Full path to gst-launch-1.0.exe or null if not found.
   */
  findGstExecutable(): string | null {
    const programFiles = process.env['ProgramFiles'] || 'C:\\Program Files';
    const localAppData =
      process.env['LOCALAPPDATA'] ||
      path.join(process.env.USERPROFILE || '', 'AppData\\Local');

    // GStreamer 1.28+ Inno Setup installer defaults:
    // System-wide: %ProgramFiles%\gstreamer\1.0\<abi>_<arch>
    // User-only: %LOCALAPPDATA%\Programs\gstreamer\1.0\<abi>_<arch>
    const candidates = [
      path.join(programFiles, 'gstreamer\\1.0\\msvc_x86_64\\bin\\gst-launch-1.0.exe'),
      localAppData
        ? path.join(localAppData, 'Programs\\gstreamer\\1.0\\msvc_x86_64\\bin\\gst-launch-1.0.exe')
        : null,
    ].filter((p): p is string => p !== null);

    for (const p of candidates) {
      if (fs.existsSync(p)) return p;
    }

    try {
      const out = execSync('where gst-launch-1.0.exe', {
        encoding: 'utf8',
        shell: 'cmd.exe',
      });
      const found = out.trim().split(/\r?\n/)[0];
      if (found && fs.existsSync(found.trim())) return found.trim();
    } catch {
      // 'where' failed (GStreamer not on PATH)
    }

    return null;
  }

  /**
   * Attempts to install GStreamer via winget.
   * @returns True if installation succeeded.
   */
  installGst(): boolean {
    console.log(
      '[GStreamerInstallerWindows] Attempting GStreamer installation via winget...'
    );
    try {
      // Correct package ID: gstreamerproject.gstreamer
      // -e ensures exact match, avoiding ambiguity
      // --silent suppresses installer UI
      // --accept-package-agreements and --accept-source-agreements skip prompts
      execSync(
        'winget install --id gstreamerproject.gstreamer -e --silent --accept-package-agreements --accept-source-agreements',
        {
          shell: 'cmd.exe',
          stdio: 'inherit',
        }
      );
      console.log('[GStreamerInstallerWindows] Installation command executed successfully.');
      return true;
    } catch (error) {
      console.error(
        '[GStreamerInstallerWindows] winget installation failed. Manual steps required.'
      );
      console.log(
        '[GStreamerInstallerWindows] MANUAL INSTALL: download the GStreamer Windows MSVC x86_64 installer'
      );
      console.log(
        '[GStreamerInstallerWindows] from https://gstreamer.freedesktop.org/download/ and install it.'
      );
      console.log(
        '[GStreamerInstallerWindows] Or try running: winget install -e --id gstreamerproject.gstreamer'
      );
      // Log the actual error for debugging
      if (error instanceof Error) {
        console.error('[GStreamerInstallerWindows] Error details:', error.message);
      }
      return false;
    }
  }
}

export default GStreamerInstallerWindows;