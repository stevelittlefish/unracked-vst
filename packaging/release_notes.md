Free, open-source VST3 and CLAP plugins based on Mutable Instruments' open-source Eurorack modules.

## Install

**Windows** (64-bit, Windows 10 or 11): run `Unracked-…-Windows-x64-Setup.exe`. The installer isn't signed, so Windows may say *"Windows protected your PC"*: click **More info**, then **Run anyway**. Or unzip `Unracked-…-Windows-x64.zip` and copy the plugins into `C:\Program Files\Common Files\VST3` and `…\CLAP` by hand.

**macOS** (10.13 or later, Apple Silicon and Intel): open `Unracked-…-macOS.pkg`. The installer isn't notarized, so macOS will refuse to open it the first time. Click **Done** (not *Move to Trash*), open **System Settings → Privacy & Security**, scroll down and click **Open Anyway** beside the Unracked message, then open the `.pkg` again. You only need to do this once; the installed plugins load without further prompts.

**Logic** (macOS, experimental): Logic needs Audio Units, which have their own installer, `Unracked-…-macOS-AU-experimental.pkg`; open it the same way. They pass Apple's validation tool and a user reports that they work in Logic 11.2 on Apple Silicon, but we don't have Logic ourselves, and a later version may stop Logic projects made with this one from loading them. For any other DAW, use the normal installer.

**Linux** (x86_64, glibc 2.35 or newer): unpack `Unracked-…-Linux-x86_64.tar.gz` and run `./install.sh`. It copies the plugins into `~/.vst3` and `~/.clap`; `./install.sh --uninstall` removes them.

Then rescan plugins in your DAW.

Mutable Instruments is a trademark of its owner; Unracked is not affiliated with or endorsed by it.
