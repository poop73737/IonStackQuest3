# Quest Controller Model Extractor — experimental

This is a **read-only** Quest OpenXR test utility. It attempts to request GLB controller model data using `XR_FB_render_model`, and saves any returned models to the app-specific external files folder. It does **not** replace system controller models, install Magisk modules, or modify system partitions.

## Cloud build
A commit to the dedicated `quest-controller-extractor` branch automatically runs [Build Quest Controller Extractor](../../actions/workflows/build-quest-controller-extractor.yml). Download the `quest-controller-extractor-debug` artifact from the successful workflow run and unzip the APK. No NDK or Android Studio needs to be installed on the PC.

## Install and collect results
```cmd
adb install -r app-debug.apk
```
Open **Quest Controller Extractor** on the headset and press **Extract OpenXR controller GLB models**.

Afterward collect logs and any GLB files with:
```cmd
adb pull /sdcard/Android/data/com.jad.questextractor/files ControllerExtracted
```
On some Horizon OS versions, OpenXR sessions cannot be created from a conventional Android activity. In that case the app will show a diagnostic result rather than pretend extraction succeeded.

## Limits
Only GLB assets exposed to third-party applications by OpenXR can be retrieved. It may expose zero models, or models different from those used by Horizon OS. A global controller model override is **not implemented** or guaranteed.
