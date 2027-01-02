# BAYU Chrome Tab Badge

The Dock already renders the badge. This optional Manifest V3 extension counts
tabs in the current Chrome profile and sends the count to the
`bayu-chrome-tab-badge-host` Native Messaging program. It does not use remote
debugging or access page contents.

## Enable it

1. Install the BAYU compositor package containing
   `bayu-chrome-tab-badge-host`.
2. In Chrome, open `chrome://extensions`, enable **Developer mode**, and choose
   **Load unpacked**. Select this directory (or the installed
   `/usr/share/bayu-compositor/chrome-tab-badge` directory for RPM Chrome).
   For Flatpak Chrome, copy the extension into its private data directory first:

   ```sh
   mkdir -p "$HOME/.var/app/com.google.Chrome/data/bayu-chrome-tab-badge"
   cp /usr/share/bayu-compositor/chrome-tab-badge/manifest.json \
      /usr/share/bayu-compositor/chrome-tab-badge/service_worker.js \
      "$HOME/.var/app/com.google.Chrome/data/bayu-chrome-tab-badge/"
   ```

   Load that copied directory in Flatpak Chrome. Copy the extension ID shown
   on its card.
3. Register the Native Messaging host for the browser you use. Replace
   `__EXTENSION_ID__` with the extension ID from `chrome://extensions`.

   For Chrome installed from an RPM:

   ```sh
   mkdir -p "$HOME/.config/google-chrome/NativeMessagingHosts"
   sed 's/__EXTENSION_ID__/PASTE_EXTENSION_ID_HERE/' \
     /usr/share/bayu-compositor/chrome-tab-badge/com.bayu.ChromeTabBadge.json \
     > "$HOME/.config/google-chrome/NativeMessagingHosts/com.bayu.ChromeTabBadge.json"
   ```

   For Chrome installed from Flatpak, allow the browser to start this one host
   on the system and register the Flatpak-specific manifest inside its config:

   ```sh
   flatpak override --user --talk-name=org.freedesktop.Flatpak com.google.Chrome
   mkdir -p "$HOME/.var/app/com.google.Chrome/config/google-chrome/NativeMessagingHosts"
   sed 's/__EXTENSION_ID__/PASTE_EXTENSION_ID_HERE/' \
     /usr/share/bayu-compositor/chrome-tab-badge/com.bayu.ChromeTabBadge.flatpak.json \
     > "$HOME/.var/app/com.google.Chrome/config/google-chrome/NativeMessagingHosts/com.bayu.ChromeTabBadge.json"
   ```

   Restart Chrome after changing the Flatpak permission. The Flatpak manifest
   uses `flatpak-spawn --host` to reach the packaged host outside the sandbox.

4. Reload the extension from `chrome://extensions` or restart Chrome.

For RPM Chromium, use `~/.config/chromium/NativeMessagingHosts` and the regular
manifest. For Flatpak Chromium, use
`~/.var/app/org.chromium.Chromium/config/chromium/NativeMessagingHosts` and the
Flatpak manifest, with `org.chromium.Chromium` in the `flatpak override`
command. The manifest allows only the extension ID entered above. If the
extension or host is unavailable, Chrome continues to work and no badge update
is sent. Closing Chrome disconnects the host, which makes the Dock clear the
badge.

The count covers tabs visible to the extension in the profile where it is
enabled, including that profile's windows. Keep it enabled in one profile at a
time: Chrome starts a separate native host per profile, while the Dock's
standard launcher badge is one count per desktop ID.
