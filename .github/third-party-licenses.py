#!/usr/bin/env python3
# Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
"""Writes the licences of what the core holds beside the code of this project: the crates it is compiled from, on
the platforms of the archives, and the Rust standard library. Each archive of a release carries the result.

usage: third-party-licenses.py OUTPUT    (from the root of the repository, with cargo)

A crate that has no licence file in its package gets the text of its licence from another crate under the same one;
a licence with no text at all is an error.
"""

import json
import pathlib
import re
import subprocess
import sys

# The platforms of the archives (release.yml).
TARGETS = ["x86_64-unknown-linux-gnu", "aarch64-unknown-linux-gnu", "x86_64-unknown-linux-musl",
           "aarch64-unknown-linux-musl", "x86_64-apple-darwin", "aarch64-apple-darwin", "x86_64-pc-windows-msvc",
           "aarch64-pc-windows-msvc"]
TEXT = re.compile(r"^(LICEN[CS]E|COPYING|COPYRIGHT|NOTICE|UNLICENSE)", re.I)


def run(*command, cwd=None):
    return subprocess.run(command, cwd=cwd, check=True, stdout=subprocess.PIPE, universal_newlines=True,
                          encoding="utf-8").stdout


def crates():
    """The packages the library is made of: not those of the tests, nor of the build alone."""
    platforms = [argument for target in TARGETS for argument in ("--filter-platform", target)]
    metadata = json.loads(run("cargo", "metadata", "--locked", "--format-version", "1", *platforms, cwd="native"))
    packages = {package["id"]: package for package in metadata["packages"]}
    nodes = {node["id"]: node for node in metadata["resolve"]["nodes"]}
    root = metadata["resolve"]["root"]
    seen, todo = {root}, [root]
    while todo:
        for dependency in nodes[todo.pop()]["deps"]:
            normal = any(kind["kind"] is None for kind in dependency["dep_kinds"])
            procedural = any("proc-macro" in target["kind"] for target in packages[dependency["pkg"]]["targets"])
            if normal and not procedural and dependency["pkg"] not in seen:
                seen.add(dependency["pkg"])
                todo.append(dependency["pkg"])
    seen.remove(root)
    return sorted((packages[i] for i in seen), key=lambda p: (p["name"], p["version"]))


def texts(directory):
    return {file.name: file.read_text(encoding="utf-8", errors="replace").strip() + "\n"
            for file in sorted(directory.iterdir()) if file.is_file() and TEXT.match(file.name)}


def main():
    output = pathlib.Path(sys.argv[1])
    packages = crates()
    by_text, by_expression, missing = {}, {}, []
    for package in packages:
        found = texts(pathlib.Path(package["manifest_path"]).parent)
        package["texts"] = found
        if found:
            by_expression.setdefault(package["license"], found)
    for package in packages:
        if not package["texts"]:
            package["texts"] = by_expression.get(package["license"], {})
            package["borrowed"] = True
        if not package["texts"]:
            missing.append("%s %s (%s)" % (package["name"], package["version"], package["license"]))
        for text in package["texts"].values():
            by_text.setdefault(text, []).append("%s %s" % (package["name"], package["version"]))
    # The standard library of Rust is inside the core too.
    rust = pathlib.Path(run("rustc", "--print", "sysroot").strip()) / "share" / "doc" / "rust"
    standard = "Rust standard library"
    for name in ("LICENSE-MIT", "LICENSE-APACHE", "licenses/MIT.txt", "licenses/Apache-2.0.txt"):
        if (rust / name).is_file():
            text = (rust / name).read_text(encoding="utf-8").strip() + "\n"
            by_text.setdefault(text, []).append(standard)
    if not any(standard in owners for owners in by_text.values()):
        missing.append("the Rust standard library: no licence under %s" % rust)
    if missing:
        sys.exit("no licence text for:\n  " + "\n  ".join(missing))
    lines = ["MicroRTI for C++ is under the Apache License, Version 2.0 (LICENSE). Its core, which is inside the RTI",
             "library (on Windows, microrti_core.dll), is compiled from the following third-party packages, on all or",
             "some of the platforms. The texts of their licences follow the list.", ""]
    for package in packages:
        lines.append("%s %s: %s%s" % (package["name"], package["version"], package["license"],
                                      " - " + package["repository"] if package["repository"] else ""))
    lines += ["Rust standard library: MIT OR Apache-2.0 - https://github.com/rust-lang/rust", ""]
    for text, owners in by_text.items():
        lines += ["=" * 100, "of " + ", ".join(dict.fromkeys(owners)), "=" * 100, "", text]
    output.write_text("\n".join(lines), encoding="utf-8")
    borrowed = [package["name"] for package in packages if package.get("borrowed")]
    print("%d crates, %d texts; without a licence file of their own: %s"
          % (len(packages), len(by_text), ", ".join(borrowed) or "none"))


if __name__ == "__main__":
    main()
