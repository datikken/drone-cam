const GStreamerInstallerWindows = require('./GStreamerInstallerWindows');
const GStreamerInstallerLinux = require('./GStreamerInstallerLinux');

/**
 * GStreamerFinder orchestrates the discovery and installation of the GStreamer executable.
 */
class GStreamerFinder {
  constructor() {
    this.osType = this._detectOSType();
    this.installer = this._getInstaller(this.osType);
  }

  /**
   * Detect the current operating system.
   * @returns {'windows' | 'linux' | 'macos' | 'unsupported'}
   */
  _detectOSType() {
    const os = process.platform;
    if (os === 'win32') return 'windows';
    if (os === 'linux') return 'linux';
    if (os === 'darwin') return 'macos';
    return 'unsupported';
  }

  /**
   * Returns the appropriate installer class based on the detected OS.
   * @param {'windows' | 'linux' | 'macos' | 'unsupported'} type
   * @returns {GStreamerInstallerWindows | GStreamerInstallerLinux | null}
   */
  _getInstaller(type) {
    switch (type) {
      case 'windows':
        return new GStreamerInstallerWindows();
      case 'linux':
        return new GStreamerInstallerLinux();
      case 'macos':
        // Future implementation for macOS
        console.warn('macOS GStreamer installer is not implemented.');
        return null;
      default:
        return null;
    }
  }

  /**
   * Attempts to locate the GStreamer executable.
   * @returns {string | null} Full path to the executable or null if not found.
   */
  findExecutable() {
    if (!this.installer) {
      return null;
    }
    return this.installer.findGstExecutable();
  }

  /**
   * Attempts to ensure GStreamer is installed and returns the path to the executable.
   * @returns {string | null} Full path to the executable, or null if installation/discovery fails.
   */
  ensureInstalled() {
    if (!this.installer) {
      return null;
    }

    // 1. Try to find it first
    let foundPath = this.findExecutable();
    if (foundPath) {
      console.log(`[GStreamerFinder] GStreamer found at: ${foundPath}`);
      return foundPath;
    }

    // 2. If not found, attempt to install it
    console.log('[GStreamerFinder] GStreamer executable not found. Attempting installation...');
    const installed = this.installer.installGst();

    // 3. Check again after installation attempt
    if (installed) {
      const foundAfterInstall = this.findExecutable();
      if (foundAfterInstall) {
        console.log('[GStreamerFinder] GStreamer successfully installed and found.');
        return foundAfterInstall;
      }
    }

    return null;
  }
}

module.exports = GStreamerFinder;