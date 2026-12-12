import GStreamerInstallerWindows from './GStreamerInstallerWindows';
import GStreamerInstallerLinux from './GStreamerInstallerLinux';

type OSType = 'windows' | 'linux' | 'macos' | 'unsupported';

interface GStreamerInstaller {
  findGstExecutable(): string | null;
  installGst(): boolean;
}

/**
 * GStreamerFinder orchestrates the discovery and installation of the GStreamer executable.
 */
class GStreamerFinder {
  private readonly osType: OSType;
  private readonly installer: GStreamerInstaller | null;

  constructor() {
    this.osType = this._detectOSType();
    this.installer = this._getInstaller(this.osType);
  }

  /**
   * Detect the current operating system.
   */
  private _detectOSType(): OSType {
    const os = process.platform;
    if (os === 'win32') return 'windows';
    if (os === 'linux') return 'linux';
    if (os === 'darwin') return 'macos';
    return 'unsupported';
  }

  /**
   * Returns the appropriate installer instance based on the detected OS.
   */
  private _getInstaller(type: OSType): GStreamerInstaller | null {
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
   * @returns Full path to the executable or null if not found.
   */
  public findExecutable(): string | null {
    if (!this.installer) {
      return null;
    }
    return this.installer.findGstExecutable();
  }

  /**
   * Attempts to ensure GStreamer is installed and returns the path to the executable.
   * @returns Full path to the executable, or null if installation/discovery fails.
   */
  public ensureInstalled(): string | null {
    if (!this.installer) {
      return null;
    }

    // 1. Try to find it first
    const foundPath = this.findExecutable();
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

export default GStreamerFinder;