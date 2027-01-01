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
   `/usr/share/bayu-compositor/chrome-tab-badge` directory). Copy the extension
   ID shown on its card.
3. Create Chrome's per-user Native Messaging directory and copy the generated
   host manifest there, replacing `__EXTENSION_ID__` with that ID:

   ```sh
   mkdir -p "$HOME/.config/google-chrome/NativeMessagingHosts"
   sed 's/__EXTENSION_ID__/PASTE_EXTENSION_ID_HERE/' \
     /usr/share/bayu-compositor/chrome-tab-badge/com.bayu.ChromeTabBadge.json \
     > "$HOME/.config/google-chrome/NativeMessagingHosts/com.bayu.ChromeTabBadge.json"
   ```

4. Reload the extension from `chrome://extensions` or restart Chrome.

For Chromium, use `~/.config/chromium/NativeMessagingHosts` instead. The
manifest allows only the extension ID entered above. If the extension or host
is unavailable, Chrome continues to work and no badge update is sent. Closing
Chrome disconnects the host, which makes the Dock clear the badge.

The count covers tabs visible to the extension in the profile where it is
enabled, including that profile's windows. Keep it enabled in one profile at a
time: Chrome starts a separate native host per profile, while the Dock's
standard launcher badge is one count per desktop ID.
