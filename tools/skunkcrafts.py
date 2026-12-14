#!/usr/bin/env python3
"""The Skunkcrafts Updater's files for Xnounce (docs/ARCHITECTURE.md § 6).

    skunkcrafts.py package <plugin-dir> --version V --base-url URL --changelog CHANGELOG.md
        Writes skunkcrafts_updater.cfg and changelog.txt into <plugin-dir>, the package's Xnounce folder.
    skunkcrafts.py depot <plugin-dir> <out-dir>
        Copies <plugin-dir> to the new folder <out-dir> and adds the whitelist, sizes list and blacklist: a depot,
        ready to be served at the config's module URL (or a channel's URL).

The formats follow the Skunkcrafts publishing guide (https://updater.skunkcrafts.com/PUBLISHING.md) and its
reference publisher, xp_depot.py: "key|value" lines ending in LF, paths relative to the plugin folder with "/",
sorted ignoring case, the CRC-32 as an unsigned decimal. Every config, in the package and in each depot, is the same
apart from `version`: `module` is always the main depot, as the guide requires.

Standard library only; CI runs it as `python3 -I`.
"""

import argparse
import re
import shutil
import sys
import zlib
from pathlib import Path

CONFIG = "skunkcrafts_updater.cfg"
WHITELIST = "skunkcrafts_updater_whitelist.txt"
SIZESLIST = "skunkcrafts_updater_sizeslist.txt"
BLACKLIST = "skunkcrafts_updater_blacklist.txt"
CHANGELOG = "changelog.txt"
# Never listed in a depot (xp_depot.py's NEVERLIST): the config, which the client merges instead of replacing, the
# lists themselves and xp_depot's local inputs. They are matched at the plugin folder's root only, as there.
NEVER_LISTED = {
    CONFIG,
    WHITELIST,
    SIZESLIST,
    BLACKLIST,
    "skunkcrafts_updater_config.txt",
    "skunkcrafts_updater_ignorelist.txt",
    "skunkcrafts_updater_oncelist.txt",
}


def die(message):
    sys.exit("skunkcrafts.py: " + message)


def write_lines(path, lines):
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.writelines(line + "\n" for line in lines)


def plain(text):
    """Markdown inline formatting to plain text: the updater shows changelog.txt as it is."""
    text = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", text)  # [text](url)
    text = re.sub(r"\*\*(.+?)\*\*", r"\1", text)
    text = re.sub(r"(?<![\w*])\*(?=\S)(.+?)(?<=\S)\*(?![\w*])", r"\1", text)  # *emphasis*, not "x * y"
    text = text.replace("`", "")
    return " ".join(text.split())


def changelog_entries(lines):
    """One entry per top-level bullet or paragraph of a CHANGELOG.md section.

    An entry runs to the next line at column 0, so a bullet's sub-bullets and later paragraphs (indented) join it.
    ### headings are dropped.
    """
    entries, current = [], None

    def flush():
        if current:
            entries.append(plain(" ".join(current)))

    for line in lines:
        if not line.strip():
            if current is not None:
                current.append("")  # a paragraph ends; plain() drops the extra space
            continue
        if line.startswith("#"):
            flush()
            current = None
        elif line[0] not in " \t":
            if line.startswith("- ") or current is None or current[-1] == "":
                flush()
                current = [line[2:] if line.startswith("- ") else line]
            else:
                current.append(line)  # the next line of a paragraph
        elif current is not None:
            text = line.strip()
            current.append(text[2:] if text.startswith("- ") else text)
    flush()
    return entries


def skunkcrafts_changelog(changelog_md, version):
    """changelog.txt: each version, newest first, as a bare line, then its "- " entries, a blank line between.

    The section of the version being packaged is labelled with the full version (1.0.0-rc.6), the others with theirs.
    """
    base = version.split("-", 1)[0]
    sections, current = [], None
    for line in Path(changelog_md).read_text(encoding="utf-8").splitlines():
        if line.startswith("## "):
            current = (line[3:].split()[0], [])
            sections.append(current)
        elif current is not None:
            current[1].append(line.rstrip())
    out = []
    for name, body in sections:
        entries = changelog_entries(body)
        if not entries:
            continue
        if out:
            out.append("")
        out.append(version if name == base else name)
        out.extend("- " + entry for entry in entries)
    return out


def cmd_package(args):
    plugin = Path(args.plugin_dir)
    if not plugin.is_dir():
        die(f"no folder {plugin}")
    base = args.base_url.rstrip("/")
    if not base.startswith("https://"):
        die(f"the base URL must be https: {base}")
    if "|" in args.version or not args.version.strip():
        die(f"bad version {args.version!r}")
    write_lines(plugin / CONFIG, [
        "name|Xnounce",
        f"module|{base}/main",
        f"version|{args.version}",
        "locked|false",
        "zone|custom",
        f"channel.Beta|{base}/beta",
    ])
    write_lines(plugin / CHANGELOG, skunkcrafts_changelog(args.changelog, args.version))


def depot_files(plugin):
    """Relative paths of the files a depot lists, sorted ignoring case as xp_depot.py sorts them."""
    found = []
    for path in plugin.rglob("*"):
        rel = path.relative_to(plugin)
        if any(part.startswith(".") for part in rel.parts):  # xp_depot.py never publishes dot files
            continue
        if path.is_dir() or rel.as_posix() in NEVER_LISTED:
            continue
        if path.is_symlink() or not path.is_file():
            die(f"not a plain file: {rel}")
        if "|" in rel.as_posix():
            die(f"a '|' can't be in a depot path: {rel}")
        found.append(rel.as_posix())
    return sorted(found, key=str.lower)


def crc32(path):
    crc = 0
    with open(path, "rb") as fh:
        while chunk := fh.read(1 << 20):
            crc = zlib.crc32(chunk, crc)
    return crc & 0xFFFFFFFF


def cmd_depot(args):
    plugin, out = Path(args.plugin_dir), Path(args.out_dir)
    if not (plugin / CONFIG).is_file():
        die(f"no {CONFIG} in {plugin}: run 'package' first")
    if out.exists():
        die(f"{out} already exists")
    files = depot_files(plugin)
    out.mkdir(parents=True)
    for rel in files + [CONFIG]:
        (out / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(plugin / rel, out / rel)
    write_lines(out / WHITELIST, [f"{rel}|{crc32(plugin / rel)}" for rel in files])
    write_lines(out / SIZESLIST, [f"{rel}|{(plugin / rel).stat().st_size}" for rel in files])
    write_lines(out / BLACKLIST, [])  # nothing to delete yet; published anyway, as xp_depot.py does
    print(f"skunkcrafts.py: depot {out} ({len(files)} files)")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("package", help="write the config and changelog.txt into a package's plugin folder")
    p.add_argument("plugin_dir")
    p.add_argument("--version", required=True)
    p.add_argument("--base-url", required=True, help="the folder holding the main/ and beta/ depots")
    p.add_argument("--changelog", required=True, help="CHANGELOG.md")
    p.set_defaults(run=cmd_package)
    d = sub.add_parser("depot", help="make a depot from a packaged plugin folder")
    d.add_argument("plugin_dir")
    d.add_argument("out_dir")
    d.set_defaults(run=cmd_depot)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
