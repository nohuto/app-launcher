# AppLauncher

An intentionally simple and resource efficient native app launcher for W10/11 (x64), it finds everything in the `shell:AppsFolder` folder, so desktop apps from the *Start menu* and *Store apps*.

## Installation

The binaries can be downloaded via the [releases](https://github.com/nohuto/app-launcher/releases), winget ([not yet](https://github.com/microsoft/winget-pkgs/pull/523266)) or by building them on your own (`build.bat`).

```powershell
winget install nohuto.AppLauncher
```

Installed copies have their data in `%LOCALAPPDATA%\Noverse\AppLauncher`, portable ones in `data` next to `app-launcher.exe`, which you can toggle via `Store data next to AppLauncher` in the menu of the search box.

### Verify Binaries

All releases have a detached GPG sig, import the [public key](https://pgp.noverse.dev) and verify the file next to its sig:

```powershell
curl.exe -fsSL https://pgp.noverse.dev -o public.asc
gpg --import public.asc

gpg --verify app-launcher-Setup-<version>-x64.exe.sig app-launcher-Setup-<version>-x64.exe
gpg --verify app-launcher-Portable-<version>-x64.zip.sig app-launcher-Portable-<version>-x64.zip
gpg --verify app-launcher.exe.sig app-launcher.exe
```

It must show `Good signature from "nohuto <contact@noverse.dev>"`, made by the signing subkey `FF65 399D 1B28 95F6 CC34  BE79 1853 081F E103 04A2`.

## Preview

![](https://github.com/nohuto/app-launcher/blob/main/assets/images/default-dark.png?raw=true)
![](https://github.com/nohuto/app-launcher/blob/main/assets/images/default-light.png?raw=true)
![](https://github.com/nohuto/app-launcher/blob/main/assets/images/menu.png?raw=true)

## Preferences

Right click the search box to change most of them or to open `preferences.json`.

```jsonc
{
  "hotkey": "Ctrl+Space",         // Ctrl, Alt, Shift, Win with a letter, digit, Space or F1 to F24, F keys also work alone
  "disable_in_fullscreen": true,  // hotkey does nothing while a fullscreen window is in front
  "theme": "system",              // system, light, dark, custom
  "theme_preset": "Default Dark", // preset for custom
  "font_face": "",                // empty = font from Windows
  "font_size": 0,                 // points up to 72, 0 = size from Windows
  "font_weight": 400,             // 400 = normal, 700 = bold
  "font_italic": false,
  "history": false,               // apps you start often move up
  "history_list": true,           // also list them while the search box is empty
  "history_count": 3,             // number of apps in that list
  "auto_check_updates": false,
  "data_next_to_exe": true        // portable copies only
}
```
