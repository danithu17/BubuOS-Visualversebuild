# VisualVerse Desktop

A separate macOS-inspired Windows desktop environment prototype built in the
BubuOS-Visualversebuild fork. It is not the original BubuOS application.

## Current preview features
- Floating light-style menu bar
- Bottom application dock with working launch actions
- Live clock/date widget
- Control Center shortcuts to Windows Settings pages
- Spotlight-style app matching and web search
- Launchpad-style application grid

## Build
This repository uses GitHub Actions on a Windows hosted runner. Open **Actions**,
select **Build VisualVerse (Windows)**, then download the
**VisualVerse-Windows-x64** artifact from a successful run.

## Roadmap
1. Native shell surfaces and interaction (current preview)
2. Real-time desktop capture + BubuOS HLSL shader integration
3. Finder-style file manager and application discovery
4. Mission Control / task switcher and notifications
5. Wallpaper, widgets, themes, settings and optional taskbar management
6. Installer, startup integration and safe uninstall/restore

## Upstream attribution
The HLSL shader, browser demo, build tools and associated website source are
provided by the upstream BubuOS project under the MIT License where stated.
See NOTICE.md and LICENSE. The original BubuOS Windows application and
installer are not open source and are not included as our application source.
