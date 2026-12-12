# Controller Workbench (Windows)

A laptop-only desktop utility for inspecting Quest VrShell APK assets. It does not run on the headset and does not start an OpenXR session.

## Features
- Open and browse `VrShell.apk` as a ZIP archive.
- Filter entries by filename.
- Extract selected assets or all controller-related filename candidates.
- Scan binary files for printable strings.
- Find and attempt to decode Zstandard frames in selected binary assets.
- Write results to `%USERPROFILE%\\Downloads\\ControllerWorkbench`.

## Important limitations
This is an asset-inspection workbench, not yet a controller model editor or system replacement tool. A filename or shader reference does not prove that the actual controller geometry is present. The app will report decoded frame headers and matching strings so the next step can identify the model format. It never changes the headset or original APK.

## Build
GitHub Actions builds a portable Windows executable. Download the `ControllerWorkbench-Windows` artifact from the successful run, unzip it, and double-click `ControllerWorkbench.exe`. No Android Studio, NDK, ADB, or Quest connection is required to use the desktop workbench.
