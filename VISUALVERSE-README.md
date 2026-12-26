# VisualVerse Desktop v0.3

An independent macOS-inspired Windows companion shell developed in the
BubuOS-Visualversebuild fork. It is not the original BubuOS executable.

## Included in this preview
- macOS-inspired light menu bar and application dock
- Live clock, date and battery widget
- Control Center shortcuts to Windows Settings pages
- Spotlight-style search for known apps, paths and web queries
- Launchpad-style application grid
- Mission Control-style open-window switcher
- Notification Center preview panel
- Finder-style file browser with Home, Documents, Downloads, folder navigation and file opening

## Keyboard shortcuts
- Ctrl + Shift + Space: Spotlight
- Ctrl + Alt + C: Control Center
- Ctrl + Alt + M: Mission Control
- Ctrl + Alt + N: Notification Center
- Ctrl + Alt + Shift + Q: Exit VisualVerse

## Build and download
GitHub Actions builds the Windows x64 executable. Open **Actions**, select
**Build VisualVerse Full Desktop (Windows)** and download
**VisualVerse-FullDesktop-Windows-x64** from a successful run.

## Current limitations
This is a companion shell preview, not a replacement Windows shell. Windows
Explorer, the taskbar, Start menu and desktop remain intact. The preview uses
native Win32/GDI composition with translucent panels. The upstream BubuOS
HLSL shader is included in the build package but is not yet connected to a
Direct3D 11 real-time desktop-capture renderer. That renderer, true glass
refraction, desktop wallpaper layer, richer settings, notifications and
installer integration are future milestones.

## Upstream licensing
The upstream BubuOS shader, browser demo and website files are MIT-licensed
where stated by the upstream notice. The original BubuOS Windows application,
installer and screenshots are not open source. Keep the upstream LICENSE and
NOTICE files with redistributed shader material.
