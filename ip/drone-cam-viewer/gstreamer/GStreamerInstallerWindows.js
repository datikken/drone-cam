const { execSync } = require('child_process');
const fs = require('fs');
const path = require('path');

class GStreamerInstallerWindows {
  /**
   * Checks if GStreamer is installed by looking at common paths or system PATH.
   * @returns {string | null} Full path to gst-launch-1.0.exe or null if not found.
   */
  findGstExecutable() {
    const programFiles = process.env['ProgramFiles'] || 'C:\\Program Files';
    const localAppData = process.env['LOCALAPPDATA'] || path.join(process.env.USERPROFILE || '', 'AppData\\Local');
    const candidates = [
      path.join(programFiles, 'gstreamer\\1.0\\msvc_x86_64\\bin\\gst-launch-1.0.exe'),
      localAppData ? path.join(localAppData, 'Programs\\gstreamer\\1.0\\msvc_x86_64\\bin\\gst-launch-1.0.exe') : null,
    ].filter(Boolean);

    for (const p of candidates) {
      if (fs.existsSync(p)) return p;
    }

    try {
      // Fallback: check system PATH using 'where' command
      const out = execSync('where gst-launch-1.0.exe', { encoding: 'utf8', shell: 'cmd.exe' });
      const found = out.trim().split(/\r?\n/)[0];
      if (found && fs.existsSync(found.trim())) return found.trim();
    } catch (e) {
      // 'where' failed (GStreamer not on PATH)
    }

    return null;
  }

  /**
   * Attempts to install GStreamer via winget.
   * @returns {boolean} True if installation succeeded.
   */
  installGst() {
    console.log('[GStreamerInstallerWindows] Attempting GStreamer installation via winget...');
    try {
      // Attempt to install GStreamer. Requires admin elevation.
      execSync('winget install --id GStreamer.GStreamer --accept-source-agreements --silent --log %LOCALAPPDATA%\\gstreamer-install.log', {
        shell: 'cmd.exe', stdio: 'inherit',
      });
      console.log('[GStreamerInstallerWindows] Installation command executed.');
      return true;
    } catch (err) {
      console.error('[GStreamerInstallerWindows] winget installation failed. Manual steps required.');
      console.log('[GStreamerInstallerWindows] MANUAL INSTALL: download the GStreamer Windows MSVC x86_64 installer');
      console.log('[GStreamerInstallerWindows] from https://gstreamer.freedesktop.org/download/ and install it.');
      console.log('[GStreamerInstallerWindows] Or try running: winget install GStreamer.GStreamer');
      return false;
    }
  }
}

module.exports = GStreamerInstallerWindows;