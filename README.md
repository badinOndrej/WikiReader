WikiReader
==========

A native, lightweight Wikipedia reader for Linux-based PocketBook touchscreen e-readers, designed as an e-ink-friendly alternative to the built-in web browser.

## Features

- **E-ink-first paginated reading:** Articles are paginated into clean screen pages with hardware button support (`Prev`/`Next`), left/right edge taps, and horizontal swipe gestures — no laggy scrolling.
- **Clickable wikilinks & history:** Follow internal Wikipedia links directly inside articles with full Back / Forward navigation history.
- **Offline cache & Saved articles:** Recently read articles and thumbnails are cached automatically in SQLite (`wikireader.sqlite3`), and you can save favorite articles permanently for offline reading.
- **Table of Contents & Typography:** Jump to any section via the Table of Contents, switch between 4 font sizes (`Small` – `Extra Large`), choose `Serif` or `Sans-Serif`, and toggle inline grayscale images on or off.
- **Multi-language support:** Built-in quick switcher for English (`en`), Czech (`cs`), and other Wikipedia editions, plus per-article translation switching (`Lang` button).
- **Desktop SDL2 Simulator:** Includes a Linux desktop simulator (`make sim`) so you can search, browse, and test layouts locally before copying `wiki_reader.app` to your PocketBook.

## Usage

See [USAGE.md](USAGE.md)

## Installation

See [INSTALL.md](INSTALL.md)

## Build from source

See [BUILD.md](BUILD.md)
