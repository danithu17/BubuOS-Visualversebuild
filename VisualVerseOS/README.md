# VisualVerse OS — clean start

VisualVerse OS is a separate, clean-start project for a macOS-inspired desktop
experience running on Windows 11. It is not macOS and does not copy Apple's
proprietary system binaries or artwork.

This project intentionally does not reuse the old Win32/GDI prototype code.
It starts with a WPF desktop shell so the whole visual system can be designed
cohesively before low-level system integration is added.

## Current foundation

- Borderless immersive desktop canvas with an original gradient wallpaper.
- Compact top menu/status bar.
- Floating Dock with hover magnification.
- Live clock and date widget.
- Search panel for apps, paths and web queries.
- Launchpad application grid.
- Control Center links to Windows network, Bluetooth, display, sound and
  personalization settings.
- Notification Center preview.
- Finder-style file browser with Home, Desktop, Documents, Downloads,
  Pictures, Music, folder navigation, file opening and New Folder.

## Build without Visual Studio on the laptop

The GitHub Actions workflow builds a self-contained Windows x64 release.
The development computer only needs Git or a browser to download the artifact.

## Current limitations

This is the first clean-start shell foundation, not a complete operating-system
replacement. It does not replace Windows Explorer, Start, task switching or
the notification service. The shell covers the primary display while it is
running; exiting it returns to the normal Windows desktop. Real-time GPU glass,
live wallpaper capture, system-wide shortcuts, taskbar recovery, multi-monitor
support, installer and full system integration remain later milestones.

## Safety

- The app runs as the current user (no administrator requirement).
- It does not disable or terminate Explorer.
- Close with Ctrl+Alt+Shift+Q or Alt+F4 to return to Windows.
- Individual Windows apps continue to run as normal processes.
