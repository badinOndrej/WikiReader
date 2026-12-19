# Installation

1. Build from source (see [BUILD.md](BUILD.md)) to produce `wiki_reader.app`.
2. Connect your PocketBook e-reader via USB and copy `wiki_reader.app` into the `applications/` folder on the device.
3. **(Optional) Desktop icon integration:**
   - Copy the `icons/` folder (`wiki_reader.bmp` and `wiki_reader_f.bmp`) into `applications/` on the device (merge if `applications/icons/` already exists).
   - Add the following entry to `system/config/desktop/view.json` inside the `"applications"` object (before `"_comment"`):

     ```json
     "U_WikiReader": {
         "path": "/mnt/ext1/applications/wiki_reader.app",
         "title": "WikiReader",
         "icon": "/mnt/ext1/applications/icons/wiki_reader.bmp",
         "focused_icon": "/mnt/ext1/applications/icons/wiki_reader_f.bmp"
     },
     ```

   - Add `"U_WikiReader"` to one of the `"groups"` (e.g. `"@General"`):

     ```json
     "groups": [{
         "title": "@General",
         "sort": "title",
         "apps": [
             "PB_Dictionary",
             "PB_Library",
             "PB_Settings",
             "U_WikiReader"
         ]
     }]
     ```

4. Safely eject the device and launch **WikiReader** from the Applications menu.

Data (offline saved articles, cache, pinned images, reading history, and settings) is stored in `/mnt/ext1/WikiReader/wikireader.sqlite3` on the device (or `./sim_data/WikiReader/wikireader.sqlite3` in the desktop simulator).
