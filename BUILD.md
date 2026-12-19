# Building WikiReader

## PocketBook ARM Binary (`wiki_reader.app`)

1. Download the PocketBook SDK for your firmware version and hardware level (e.g. `SDK-B300-6.10`).
2. Check `sdkpath.txt` and ensure it points to the root directory of your PocketBook SDK.
3. Build with:

   ```bash
   make
   ```

   This produces `wiki_reader.app`.

## Desktop Simulator (`wiki_reader_sim`)

Requires `SDL2`, `SDL2_ttf`, `libcurl`, `libxml2`, `libpng`, `libjpeg`, and runtime `libsqlite3.so.0`.

```bash
make sim
make run-sim
```

Simulator keyboard shortcuts:
- `Left` / `PageUp`: Previous page
- `Right` / `PageDown`: Next page
- `Backspace` / `Esc`: Back / Previous article
- `Ctrl+Q`: Quit
