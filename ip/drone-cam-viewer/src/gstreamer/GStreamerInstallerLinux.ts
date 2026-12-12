import { execSync } from 'child_process';
import fs from 'fs';

class GStreamerInstallerLinux {
  findGstExecutable(): string | null {
    try {
      const out = execSync('which gst-launch-1.0', {
        encoding: 'utf-8',
        shell: '/bin/sh',
      });
      const pathFound = out.trim().split(/\r?\n/)[0];
      if (pathFound && fs.existsSync(pathFound)) return pathFound;
    } catch {
      // not found
    }
    return null;
  }

  installGst(): boolean {
    console.log('[GStreamerInstallerLinux] Attempting GStreamer installation...');

    // 1. Check if running as root (avoids sudo hanging)
    const isRoot = (() => {
      try {
        return execSync('id -u', { encoding: 'utf-8' }).trim() === '0';
      } catch {
        return false;
      }
    })();

    if (!isRoot) {
      console.error('[GStreamerInstallerLinux] This script must run as root to auto-install.');
      console.error('[GStreamerInstallerLinux] Please run: sudo node your-script.js');
      console.error('[GStreamerInstallerLinux] Or install manually:');
      console.error('  Ubuntu/Debian: sudo apt install -y gstreamer1.0-tools');
      console.error('  Fedora/RHEL:   sudo dnf install -y gstreamer1');
      return false;
    }

    // 2. Detect package manager and use correct package name
    let installCommand: string | null = null;
    try {
      execSync('which apt-get', { stdio: 'ignore' });
      installCommand = 'apt-get update && apt-get install -y gstreamer1.0-tools';
    } catch {
      try {
        execSync('which dnf', { stdio: 'ignore' });
        installCommand = 'dnf install -y gstreamer1';
      } catch {
        try {
          execSync('which yum', { stdio: 'ignore' });
          installCommand = 'yum install -y gstreamer1';
        } catch {
          console.error('[GStreamerInstallerLinux] No supported package manager found (apt-get, dnf, yum).');
          return false;
        }
      }
    }

    console.log(`[GStreamerInstallerLinux] Executing: ${installCommand}`);
    try {
      execSync(installCommand, { shell: '/bin/sh', stdio: 'inherit' });
      return true;
    } catch {
      console.error('[GStreamerInstallerLinux] Installation failed.');
      return false;
    }
  }
}

export default GStreamerInstallerLinux;