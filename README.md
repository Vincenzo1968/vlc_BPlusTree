# libvlcbtree

[![CI](https://github.com/Vincenzo1968/vlc_BPlusTree/actions/workflows/ci.yml/badge.svg)](https://github.com/Vincenzo1968/vlc_BPlusTree/actions/workflows/ci.yml)

![License](https://img.shields.io/badge/License-GPLv3-blue.svg)
![Language](https://img.shields.io/badge/Language-C11-00599C.svg)
![Platform](https://img.shields.io/badge/Platform-Linux%20%7C%20Windows-lightgrey.svg)
![Dependencies](https://img.shields.io/badge/Dependencies-Zero%20(Optional%20GTK4)-orange.svg)
![Release](https://img.shields.io/badge/release-v1.0.0-brightgreen.svg)

**libvlcbtree** is a self-contained, thread-safe, disk-based **B+Tree** storage engine written in pure **C11** with zero mandatory external dependencies.

It features fixed **4096-byte page allocation**, portable **Little-Endian** binary serialization, a **64-page write-back LRU RAM cache**, doubly-linked leaf cursors for fast range queries, automatic **free-page recycling**, full **rebalancing deletion** (redistribution and coalescing), cross-platform **GNU Autotools / Libtool** build support (Linux `.so`/`.a` and Windows `.dll`/`.lib`), **GTK4** visual tools, and step-by-step manuals in both **English** and **Italian**.

## Features

* **Disk-Paged Architecture (4096 bytes):** Explicit Little-Endian serialization ensures database files (`.db`) are binary-compatible across Linux and Windows.
* **In-RAM Write-Back LRU Cache:** 64-slot buffer pool (`256 KB` per handle) with hit/miss telemetry.
* **Full B+Tree Operations:**
  * `vlc_btree_insert` (leaf copy-up split & internal push-up split)
  * `vlc_btree_find` & `vlc_btree_update` (in-place payload update)
  * `vlc_btree_delete` (left/right sibling borrowing, node merging, root collapse, and Superblock free-list recycling)
  * `vlc_btree_cursor_*` (`first`, `last`, `seek`, `next`, `prev`) for $O(1)$-step sequential scans and range queries
  * `vlc_btree_inspect` pre-order structural traversal callback
* **Thread-Safe Handle:** Per-instance locking via `pthread_mutex_t` (POSIX) or `CRITICAL_SECTION` (Windows), with zero global state.
* **Interactive GTK4 Examples:**
  * `example_gtk4`: Real-time Cairo tree visualizer showing splits, redistribution, and merges.
  * `example_gtk4_grid`: Spreadsheet-style `GtkColumnView` data grid with CRUD dialogs and cursor range filtering.

## Building on Linux

```bash
autoreconf -fi
./configure
make -j4
./examples/example_console
```

If `pdflatex` is installed, `make` also builds the two PDF manuals in `docs/`:
* `docs/manuale_vlc_btree_en.pdf` (English edition)
* `docs/manuale_vlc_btree_it.pdf` (Italian edition)

## Cross-Compiling for Windows (MinGW-w64)

```bash
mkdir -p build-win64 && cd build-win64
../configure --host=x86_64-w64-mingw32
make -j4
```

## Step-by-Step Git History

Each chapter of the manual corresponds to an annotated Git tag (`v0.0-skeleton` through `v1.0-release`). You can inspect any milestone in an isolated directory using `git worktree`:

```bash
git tag -n1
git worktree add /tmp/step4 v0.4-step4
```

## Author & License

* **Author:** Vincenzo Lo Cicero (`vincenzolocicero68@gmail.com`)
* **License:** GNU General Public License v3.0 or later (`COPYING` / `LICENSE`)
