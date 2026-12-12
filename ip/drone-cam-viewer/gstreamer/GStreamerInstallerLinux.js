const { execSync } = require('child_process');
const fs = require('fs');
const path = require('path');

class GStreamerInstallerLinux {
  /**
   * Attempts to find the GStreamer executable in the system PATH.
   * @returns {string | null} Full path to the executable or null if not found.
   */
  findGstExecutable() {
    // Use 'which' or 'where' depending on the shell/OS
    try {
      // For Linux/macOS, 'which' is standard
      const out = execSync('which gst-launch-1.0', { encoding: 'utf-8', shell: '/bin/sh' });
      const pathFound = out.trim().split(/\r?\n/)[0];
      if (pathFound && fs.existsSync(pathFound)) return pathFound;
    } catch (e) {
      // Executable not found
    }
    return null;
  }

  /**
   * Determines the package manager and attempts installation.
   * @returns {boolean} True if installation succeeded.
   */
  installGst() {
    console.log('[GStreamerInstallerLinux] Attempting GStreamer installation...');
    let installCommand = null;

    // 1. Detect package manager based on common commands
    try {
      // Check if 'apt' is available (Debian/Ubuntu)
      execSync('which apt', { stdio: 'ignore' });
      installCommand = 'sudo apt update && sudo apt install -y gstreamer1.0-tools';
    } catch (e) {
      try {
        // Check if 'dnf' is available (Fedora/RHEL 8+)
        execSync('which dnf', { stdio: 'ignore' });
        installCommand = 'sudo dnf install -y gstreamer1.0-tools';
      } catch (e2) {
        // Fallback to 'yum' (older RHEL/CentOS)
        try {
          execSync('which yum', { stdio: 'ignore' });
          installCommand = 'sudo yum install -y gstreamer1.0-tools';
        } catch (e3) {
          console.error('[GStreamerInstallerLinux] No supported package manager (apt, dnf, yum) found.');
          return false;
        }
      }
    }

    console.log(`[GStreamerInstallerLinux] Executing installation: ${installCommand}`);
    try {
      // Execute the command. Requires appropriate permissions (sudo).
      execSync(installCommand, { shell: '/bin/sh', stdio: 'inherit' });
      return true;
    } catch (err) {
      console.error('[GStreamerInstallerLinux] Installation failed.');
      console.error('Please run the installer manually, or ensure your package manager has proper permissions.');
      return false;
    }
  }
}

module.exports = GStreamerInstallerLinux;