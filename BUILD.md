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
- `R`: Rotate screen (Portrait / Landscape)
- `Ctrl+Q`: Quit

Simulate other PocketBook screen sizes / DPIs via environment variables:
```bash
# 6" 212 DPI (e.g. Touch Lux 5)
WIKI_SIM_W=758 WIKI_SIM_H=1024 WIKI_SIM_DPI=212 ./wiki_reader_sim

# 7.8" 300 DPI (e.g. InkPad 4 / InkPad Color 3)
WIKI_SIM_W=1404 WIKI_SIM_H=1872 WIKI_SIM_DPI=300 ./wiki_reader_sim
```
