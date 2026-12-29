#!/usr/bin/env python3
# Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
"""What the three libraries export is what the public headers declare (12.12.1, requirement b).

Two checks, each on the RTI library, the logical time library and the authorization library:

* `nothing-else`: every exported symbol belongs to a class or a function of the public headers. A function of the
  core, of the C++ library or of the inside of this library is a failure.
* `every-declaration`: every function and every static member that the headers declare without defining is exported,
  by the right library. Clang reads the headers and gives the name each has for the linker, so the check needs one,
  whatever compiler made the libraries; without Clang it ends with the code 77 (not run).

usage: check_exports.py CHECK --include DIR --rti FILE --fedtime FILE --authorizer FILE
                        [--clang PROGRAM] [--symbols PROGRAM] [--require-clang]
`--symbols` is nm, or dumpbin on Windows.
"""

import argparse
import json
import pathlib
import re
import subprocess
import sys

NAMESPACES = ("rti1516_2025", "microrti")
# Private functions the headers declare so that nobody calls them ("not allowed"): they have no definition.
FORBIDDEN = {(array, member, signature % {"array": array})
             for array in ("HLAfixedArray", "HLAvariableArray")
             for member, signature in ((array, "void ()"), ("operator=", "%(array)s &(const %(array)s &)"))}
# The two classes that are not in the RTI library (12.12.1.1).
ELSEWHERE = {"LogicalTimeFactoryFactory": "fedtime", "AuthorizerFactoryFactory": "authorizer"}


def run(*command):
    return subprocess.run([str(c) for c in command], check=True, stdout=subprocess.PIPE,
                          universal_newlines=True, encoding="utf-8", errors="replace").stdout


def exported(library, symbols):
    """The names the linker sees in a library, without the leading underscore of macOS."""
    if library.suffix == ".dll":
        table = run(symbols or "dumpbin", "/nologo", "/exports", library)
        return set(re.findall(r"^ +\d+ +[0-9A-F]+ +[0-9A-F]{8} +(\S+)", table, re.M))
    if library.suffix == ".dylib":
        table = run(symbols or "nm", "-gUm", library)
        return {name[1:] for name in re.findall(r"^(?!.*\(indirect\)).* external (\S+)", table, re.M)}
    table = run(symbols or "nm", "-D", "--defined-only", "--format=posix", library)
    return {line.split()[0].split("@")[0] for line in table.splitlines()}


def reexported(library, symbols):
    """The names a library for macOS exports for another one, without the leading underscore."""
    return {name[1:] for name in re.findall(r"\(indirect\) external (\S+)", run(symbols or "nm", "-gm", library))}


def equivalents(name):
    """The names the linker may have for a function that Clang gives this one."""
    # Clang names a destructor for Microsoft as the one that destroys virtual bases too, which no class has here:
    # ??_DClass@space@@QEAAXXZ. The plain one says whether it is virtual: ??1Class@space@@UEAA@XZ.
    destructor = re.match(r"\?\?_D(.+@@)Q(.*)XXZ$", name)
    if destructor:
        return {"??1%s%s%s@XZ" % (destructor.group(1), access, destructor.group(2)) for access in "QUIM"}
    # An abstract class has only the constructor of a base, C2 in the place of C1, with some compilers.
    return {name, re.sub(r"([CD])1E", r"\g<1>2E", name, count=1)}


def owner(name):
    """The namespace of the public headers a symbol is in, and the class or function there; or None."""
    spaces = "|".join(NAMESPACES)
    if name.startswith("?"):
        # Microsoft writes the qualified name from the inside out, an operator first and without a separator:
        # ?member@Class@space@@, ??0Class@space@@ (a constructor), ??_7Class@space@@ (a table), ??6space@@ (<<).
        operator = re.match(r"\?\?_?[0-9A-Z](%s)@@" % spaces, name)
        if operator:
            return operator.group(1), "operator"
        found = re.match(r"\?(?:\?_?[0-9A-Z])?(?:\w+@)*?(\w+)@(%s)@@" % spaces, name)
        return (found.group(2), found.group(1)) if found else None
    found = re.match(r"_Z(?:T[VISTC]|T[hv]n?[0-9n_]+)?N[KVrRO]*(\d+)", name)
    if not found:
        return None
    space = name[found.end():found.end() + int(found.group(1))]
    if space not in NAMESPACES:
        return None
    rest = name[found.end() + len(space):]
    length = re.match(r"(\d+)", rest)
    if not length:
        return space, "operator"
    return space, rest[length.end():length.end() + int(length.group(1))]


class Headers:
    """The declarations of the public headers, as Clang reads them."""

    def __init__(self, include, clang):
        self.functions = {}  # linker name: (library, readable name)
        self.unmarked = []  # declared, not defined, and not marked for export
        headers = sorted(h.relative_to(include).as_posix() for h in include.rglob("*.h"))
        source = "".join('#include "%s"\n' % h for h in headers)
        # The C++ library of Microsoft refuses a Clang older than itself; to read declarations any will do.
        source = "#define _ALLOW_COMPILER_AND_STL_VERSION_MISMATCH\n" + source
        for space in NAMESPACES:
            text = subprocess.run(
                [clang, "-x", "c++", "-std=c++14", "-fsyntax-only", "-w", "-I", str(include), "-DBUILDING_RTI",
                 "-DBUILDING_FEDTIME", "-DBUILDING_AUTHORIZER", "-Xclang", "-ast-dump=json", "-Xclang",
                 "-ast-dump-filter=" + space, "-"],
                input=source, check=True, stdout=subprocess.PIPE, universal_newlines=True, encoding="utf-8").stdout
            decoder, at = json.JSONDecoder(), 0
            while True:
                start = text.find("{", at)
                if start < 0:
                    break
                node, at = decoder.raw_decode(text, start)
                if node.get("kind") == "NamespaceDecl" and node.get("name") == space:
                    for child in node.get("inner", []):
                        self.read(child, space, [], False)

    def read(self, node, space, path, marked):
        kind, name = node.get("kind"), node.get("name", "")
        inner = node.get("inner", [])
        marked = marked or any(i.get("kind") in ("VisibilityAttr", "DLLExportAttr") for i in inner)
        if kind == "CXXRecordDecl":
            for child in inner:
                self.read(child, space, path + [name], marked)
        elif kind == "LinkageSpecDecl":
            for child in inner:
                self.read(child, space, path, marked)
        elif kind in ("FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl", "CXXDestructorDecl",
                      "CXXConversionDecl", "VarDecl"):
            if kind == "VarDecl":
                absent = node.get("storageClass") in ("static", "extern") and "init" not in node and bool(path)
            else:
                absent = not (node.get("pure") or node.get("explicitlyDeleted") or node.get("explicitlyDefaulted")
                              or node.get("isImplicit") or any(i.get("kind") == "CompoundStmt" for i in inner))
            signature = node.get("type", {}).get("qualType", "").replace("rti1516_2025::", "")
            if path and (path[-1], name, signature) in FORBIDDEN:
                absent = False
            if absent:
                readable = "::".join([space] + path + [name])
                if marked:
                    library = ELSEWHERE.get(path[0], "rti") if path else "rti"
                    # Clang writes the underscore macOS puts before every name.
                    name = re.sub(r"^__Z", "_Z", node["mangledName"])
                    self.functions[name] = (library, readable)
                else:
                    self.unmarked.append(readable)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("check", choices=["nothing-else", "every-declaration"])
    parser.add_argument("--include", type=pathlib.Path, required=True)
    for library in ("rti", "fedtime", "authorizer"):
        parser.add_argument("--" + library, type=pathlib.Path, required=True)
    parser.add_argument("--clang", default="")
    parser.add_argument("--symbols", default="")
    parser.add_argument("--require-clang", action="store_true")
    options = parser.parse_args()
    libraries = {name: exported(getattr(options, name), options.symbols)
                 for name in ("rti", "fedtime", "authorizer")}
    failures = []
    if options.check == "nothing-else":
        public = set()
        for header in options.include.rglob("*.h"):
            public.update(re.findall(r"[A-Za-z_]\w+", header.read_text(encoding="utf-8", errors="replace")))
        for library, names in libraries.items():
            if not names:
                failures.append("%s exports nothing" % library)
            for name in sorted(names):
                found = owner(name)
                if not found:
                    failures.append("%s exports %s, which is in no public namespace" % (library, name))
                elif found[1] != "operator" and found[1] not in public:
                    failures.append("%s exports %s: no public header has %s" % (library, name, found[1]))
                elif library != "rti" and ELSEWHERE.get(found[1]) != library:
                    failures.append("%s exports %s, which is not its own" % (library, name))
                elif library == "rti" and found[1] in ELSEWHERE:
                    failures.append("rti exports %s, which is of the library %s" % (name, ELSEWHERE[found[1]]))
        if options.rti.suffix == ".dylib":
            # Those two functions, for the programs that look for them there (src/CMakeLists.txt), and no other.
            again, theirs = reexported(options.rti, options.symbols), libraries["fedtime"] | libraries["authorizer"]
            failures.extend("rti re-exports " + name for name in sorted(again - theirs))
            failures.extend("rti does not re-export " + name for name in sorted(theirs - again))
        print("%d symbols of rti, %d of fedtime, %d of authorizer"
              % tuple(len(libraries[name]) for name in ("rti", "fedtime", "authorizer")))
    else:
        if not options.clang:
            print("no Clang to read the headers with: not checked")
            return 1 if options.require_clang else 77
        headers = Headers(options.include, options.clang)
        if len(headers.functions) < 500:
            failures.append("only %d declarations read: the headers were not understood" % len(headers.functions))
        for name, (library, readable) in sorted(headers.functions.items(), key=lambda item: item[1][1]):
            if not libraries[library].intersection(equivalents(name)):
                failures.append("%s does not export %s (%s)" % (library, readable, name))
        for readable in headers.unmarked:
            failures.append("%s is declared, not defined, and not marked for export" % readable)
        print("%d declarations of the headers" % len(headers.functions))
    for failure in failures:
        print(failure)
    print("%d failures" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
