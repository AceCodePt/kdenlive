# Agent notes

This repository is a local Kdenlive fork (`feature/context-aware-shortcuts`) with
focus-based timeline actions and context-aware shortcuts.

## Build

The configured build tree is `/tmp/opencode/kdenlive-fork-build` (Ninja, install
prefix `/usr`). Build with:

```bash
cmake --build /tmp/opencode/kdenlive-fork-build \
  --target kdenlive kdenlive_render mltpreview -j$(nproc)
```

## Package and install

Code changes are not live until the package is installed system-wide. After any
modification that should be available in the user's Kdenlive:

1. Stage the install tree and strip debug symbols:

```bash
rm -rf /tmp/opencode/kdenlive-fork-stage/usr
DESTDIR=/tmp/opencode/kdenlive-fork-stage \
  cmake --install /tmp/opencode/kdenlive-fork-build --prefix /usr
strip --strip-all /tmp/opencode/kdenlive-fork-stage/usr/bin/kdenlive \
  /tmp/opencode/kdenlive-fork-stage/usr/bin/kdenlive_render
strip --strip-unneeded \
  /tmp/opencode/kdenlive-fork-stage/usr/lib/qt6/plugins/kf6/thumbcreator/mltpreview.so
```

2. Bump `pkgrel` in `/tmp/opencode/kdenlive-pkg/PKGBUILD`.

3. Build the package:

```bash
cd /tmp/opencode/kdenlive-pkg
makepkg -f --noconfirm
```

4. Ask the user whether to install the new package, then install with:

```bash
pkexec pacman -U --noconfirm \
  /tmp/opencode/kdenlive-pkg/kdenlive-27.03.70-<pkgrel>-x86_64.pkg.tar.zst
```

Verify with `pacman -Q kdenlive`.

## Shortcut configuration

Built-in context defaults live in `src/shortcuts/contextshortcutmanager.cpp`.
The active user configuration is `~/.config/kdenlive/shortcuts.toml`, which is
a symlink into the user's `dotfiles` repository; update both when adding or
changing a context shortcut.
