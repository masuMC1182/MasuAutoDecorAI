# masu AutoDecor AI — Geometry Dash decoration Geode MOD (development source)

**Status: development prototype; NOT BUILT or TESTED against the real game yet.**

The intent is: select level objects -> tap **AI Deco** -> type a description -> send a constrained prompt to a Gemini API model -> receive a JSON decoration plan -> add only curated decorative Geometry Dash IDs around the selected anchor. Original objects are not intentionally deleted or changed.

## Supported build targets

This project **targets**, but does **not yet certify**, Geode v6 / Geometry Dash 2.2091 on Windows, macOS, Android armv7/arm64, and iOS. Native Linux Geometry Dash is not supported by Geode; the common Linux route is Proton/Wine.

The included GitHub Actions workflow builds five targets and combines the resulting `.geode` package. For iOS, installing and running a Geode mod also depends on the iOS launcher and signing environment; compilation alone is not enough.

## Termux mobile workflow (recommended for all-platform builds)

1. Extract the ZIP into a directory accessible in Termux, ideally under `$HOME`.
2. Open Termux and run `pkg update && pkg install -y git python unzip`.
3. Optionally run `python tools/check_project.py` in the project folder. This is a static project check, not compilation.
4. Create your own **private** GitHub repository (for example `MasuAutoDecor`), and push this source to it from Termux. Never commit the Gemini key.
5. On GitHub open **Actions -> Build Geode Mod - five targets -> Run workflow**. Once finished, download the artifact named `masu-AutoDecor-AI-geode`.
6. If the workflow fails, read its error logs and fix the source. It is not guaranteed to compile as written.

### Termux git commands after creating a blank repository

```sh
cd ~/GDAutoDecor
python tools/check_project.py
git init
git branch -M main
git add .
git commit -m 'Initial auto-decoration mod source'
git remote add origin https://github.com/YOUR_NAME/MasuAutoDecor.git
git push -u origin main
```

This needs GitHub authentication (e.g. a token or SSH key) and a remote repository you own. Do not paste tokens into chats or into project files.

### Local Android-only compilation

Termux *may* be able to build an Android Geode mod with a compatible Android NDK, Clang, Geode CLI, and SDK. The compatibility of the user's particular Termux, NDK, and Geode CLI environment was not verified. Do not treat `pkg install clang cmake` alone as sufficient to compile the mod. The official supported route is to compile with an installed Android NDK and `geode build -p android64` after SDK setup.

## AI configuration and limitations

- In the installed Geode mod settings, enter your own Google Gemini API key and, if needed, a valid model ID. **Never embed a paid secret in distributed source/binaries.** Using a direct client-side key is suitable only for a personal prototype; a commercial release requires a secured server-side API gateway, rate limits, and entitlement validation.
- The default model is `gemini-3.5-flash-lite` (model availability and usage limits may change).
- The text input is a basic GD-style field; Japanese IME rendering can vary between platforms.
- The prototype sends a list of up to 32 selected object IDs/coordinates and the decoration request to Google; it does not send the entire level file or a screenshot.
- A response is filtered to the following decoration IDs: 495-505 (excluding any absent IDs). Unsupported IDs are discarded. Max 100, default 40.
- Gemini may suggest visually poor or overlapping placements; this is not a full screenshot-aware designer.
- **Undo grouping and preservation of editor history have not been validated**. First test on a **duplicate level** and save a backup before running the mod. Reopen original if something goes wrong.
- The user must have a legitimate provider account/API access under the provider's requirements. API calls may incur charges or rate limits.

## Files

- `src/main.cpp` — Geode editor UI, Gemini HTTP call, JSON validation, object placement
- `mod.json` — mod metadata and API settings
- `CMakeLists.txt` — Geode CMake build
- `.github/workflows/build.yml` — official Geode GitHub Actions build action for five platforms
- `tools/check_project.py` — static structure test

## Next engineering steps before commercial release

Successful CI build, physical device test, safe multi-object undo, save-file safety, preview/confirm, color channels, 2D context analysis, no-secret backend, API usage caps, payments/licensing and platform compatibility testing.

### References
- https://github.com/geode-sdk/docs/blob/main/getting-started/create-mod.md
- https://github.com/geode-sdk/docs/blob/main/tutorials/fetch.md
- https://github.com/geode-sdk/build-geode-mod/blob/main/examples/multi-platform.yml
- https://flowvix.github.io/gd-info-explorer/ids
