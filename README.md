# MacOS 27 fixes (Beta)

Unofficial fixes for the interface of macOS 27.2 "Golden Gate" on Intel and AMD PCs that run it with NullMoth's Liberator.

Not made by or affiliated with NullMoth, Apple or AMD.

## What it fixes
- Dock: the right-click menu opens again, with the correct background and position
- Menus: menus open faster, Control Center keeps working
- Icons: no more blank or white icons
- Finder: no crash when opening folders or the Trash
- Preview: opens images and PDFs instead of crashing

## Requirements
- macOS 27.2 (26B123), installed with NullMoth's Liberator
- macOS 26 Tahoe on the same Mac. Tested: 26.7.5 (25G450)

So far this app has only been tested together with Mac27 Polaris on a Ryzen 7 5700X with an RX 570.

## Install
1. Make a backup and make sure you can still start Tahoe.
2. Download `MacOS.27.fixes.dmg` from **Releases** and drag the app to Applications.
3. Open it in Tahoe, choose your macOS 27 volume and click **Install**.
4. Start macOS 27.

If macOS blocks the app: System Settings > Privacy & Security > Open Anyway.

If you also use Mac27 Polaris, install that one first and use the same version of both apps.

To update, open the new version in Tahoe and click **Install** again.

## Undo
Start Tahoe, open the app, choose the volume and click **Reset**. Replaced files are renamed, not deleted.

## Warning
Use at your own risk. Do not update macOS 27, the patches only fit 27.2 (26B123).

## Build it yourself
Needs Apple's Command Line Tools. Run `bash source/bauen.sh`, the app appears next to `source`.
The source of the small helper programs is in `source/programme`. Comments are in German.

## License
Free for private use. You may make private copies and change them, but you may not publish the project or changed versions of it again. See [LICENSE.md](LICENSE.md) for the details.
