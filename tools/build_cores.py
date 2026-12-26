#!/usr/bin/env python3
"""Generate namespace-isolated static core libraries from eagler-touhou ports.

Every selected port is rewritten into its own generated include/source tree and
wrapped in `namespace core_thXX { ... }`. This lets multiple upstream games with
identical global symbols (g_Supervisor, FileSystem, GameWindow, SDL_AppInit, ...)
coexist in one native application without dynamic libraries or WebKit.

Usage:
  python3 tools/build_cores.py --upstream vendor/touhou-engine \
      --out build/generated --ports 6,7 [--ios]

Outputs <out>/cores.cmake and <out>/cores_generated.cpp.
"""

import argparse
import os
import re
import sys
from pathlib import Path

PRELUDE = """// Force-include system/SDL headers before any core namespace opens.
#pragma once
#define SDL_MAIN_USE_CALLBACKS 1
#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <AudioToolbox/AudioToolbox.h>
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#if !defined(__APPLE__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
// These cores render through GLES on Linux/iOS. GLES exposes glClearDepthf,
// while desktop OpenGL (macOS) exposes glClearDepth.
#define glClearDepth glClearDepthf
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cctype>
#include <cerrno>
#include <cfloat>
#include <charconv>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <initializer_list>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <stack>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace tp { const bool *overlayKeyboardState(int *numKeys); }
"""

SOURCE_EXTS = {".cpp", ".cc", ".cxx"}
HEADER_EXTS = {".h", ".hpp", ".hxx", ".inc", ".inl"}
SYSTEM_INCLUDE = re.compile(r"^\s*#\s*include\s*<[^>]+>\s*$")
SOURCES_BLOCK = re.compile(
    r"\bset\s*\(\s*TH(\d\d)_SOURCES\b([^)]*)\)", re.IGNORECASE | re.DOTALL
)


def wrap_source(text: str, namespace: str, header: bool, token: str) -> str:
    """Hoist system includes, then wrap the remaining translation unit.

    A header may be included while an enclosing source or another header has
    already opened the core namespace. The guard prevents nested
    `namespace core_thXX { namespace core_thXX { ... } }` in that case.
    """
    hoisted = []
    body = []
    depth = 0
    for line in text.splitlines(keepends=True):
        stripped = line.rstrip("\r\n")
        s = stripped.lstrip()
        # Track preprocessor conditional nesting so that a system include
        # guarded by `#ifdef` (e.g. `<emscripten.h>`) stays inside its guard
        # instead of being hoisted unconditionally.
        if s.startswith("#if"):
            depth += 1
            body.append(line)
            continue
        if s.startswith("#endif"):
            depth = max(0, depth - 1)
            body.append(line)
            continue
        # miniaudio's Apple backend includes Objective-C frameworks and POSIX
        # headers. Keep both its implementation define and include outside the
        # generated core namespace; otherwise those platform declarations are
        # accidentally emitted into core_th07.
        if namespace == "core_th07" and depth == 0 and (
            s == "#define MINIAUDIO_IMPLEMENTATION"
            or s == '#include "miniaudio.h"'
        ):
            if line not in hoisted:
                hoisted.append(line)
            continue
        # SDL_MAIN_USE_CALLBACKS is defined once in the prelude; drop any
        # duplicate definition here so it always precedes SDL_main.h.
        if s.startswith("#define") and "SDL_MAIN_USE_CALLBACKS" in s:
            continue
        if depth == 0 and SYSTEM_INCLUDE.match(stripped):
            if line not in hoisted:
                hoisted.append(line)
        else:
            body.append(line)
    body_text = "".join(body)
    # Cores that poll SDL_GetKeyboardState() must see the merged hardware +
    # on-screen overlay key state; synthetic SDL key events alone do not update
    # SDL's internal keyboard state array.
    body_text = re.sub(r"(?<!\w)SDL_GetKeyboardState\s*\(",
                       "tp::overlayKeyboardState(", body_text)
    # TH07's default MIDI backend references a generated localization header
    # which isn't present in the upstream native source tree. Keep the backend
    # functional as a silent no-op without requiring a generated locale file.
    if namespace == "core_th07":
        body_text = body_text.replace('#include "i18n.hpp"', "")
        body_text = body_text.replace(
            "g_GameErrorContext.Log(TH_ERR_NO_MIDI_SUPPORT);",
            'g_GameErrorContext.Log("MIDI output is unavailable on this platform.");',
        )
    if not body_text.endswith("\n"):
        body_text += "\n"

    guard = f"TP_NS_{namespace.upper()}"
    if header:
        owner = f"{guard}_OWNED_{token}"
        head = (
            f"\n#ifndef {guard}\n#define {guard}\n"
            f"#define {owner}\nnamespace {namespace} {{\n#endif\n"
        )
        tail = (
            f"\n#ifdef {owner}\n#undef {owner}\n#undef {guard}\n"
            f"}} // namespace {namespace}\n#endif\n"
        )
    else:
        head = f"\n#define {guard}\nnamespace {namespace} {{\n"
        tail = f"\n}} // namespace {namespace}\n#undef {guard}\n"
    return "".join(hoisted) + head + body_text + tail


def copy_tree_wrapped(src_root: Path, dst_root: Path, namespace: str) -> int:
    count = 0
    if not src_root.is_dir():
        return 0
    for path in sorted(src_root.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(src_root)
        dst = dst_root / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        suffix = path.suffix.lower()
        if namespace == "core_th07" and path.name == "miniaudio.h":
            # Keep third-party platform headers at global scope. SoundPlayer's
            # implementation include is hoisted by wrap_source() above.
            dst.write_bytes(path.read_bytes())
        elif suffix in SOURCE_EXTS | HEADER_EXTS:
            try:
                text = path.read_text(encoding="utf-8")
            except UnicodeDecodeError:
                text = path.read_text(encoding="latin-1")
            if namespace == "core_th12" and rel.as_posix() == "Application.cpp":
                for callback in ("SDL_AppInit", "SDL_AppIterate", "SDL_AppEvent", "SDL_AppQuit"):
                    text = text.replace(callback, f"tp_core_th12_{callback}")
                text = text.replace('extern "C" ', "")
                text = text.replace('extern "C" {', "{")
            token = re.sub(r"[^A-Za-z0-9]", "_", str(rel))[:48]
            dst.write_text(
                wrap_source(text, namespace, suffix in HEADER_EXTS, token),
                encoding="utf-8",
            )
        else:
            dst.write_bytes(path.read_bytes())
        count += 1
    return count


def cmake_quote(path: Path) -> str:
    return '"' + str(path).replace("\\", "/").replace('"', '\\"') + '"'


def parse_cmake_sources(cmake_text: str, num: int):
    match = SOURCES_BLOCK.search(cmake_text)
    if match:
        body = match.group(2)
    else:
        # Some ports (th07 and later) use a plain `set(SOURCES ...)` list rather
        # than the per-title `TH##_SOURCES` name.
        match = re.search(
            r"\bset\s*\(\s*SOURCES\b([^)]*)\)", cmake_text, re.IGNORECASE | re.DOTALL
        )
        if not match:
            return None
        body = match.group(1)
    return [entry.strip().strip('"') for entry in body.split() if entry.strip()]


def generate(upstream: Path, out: Path, ports, ios: bool) -> int:
    out.mkdir(parents=True, exist_ok=True)
    (out / "tp_core_prelude.hpp").write_text(PRELUDE, encoding="utf-8")
    prelude_path = str(out / "tp_core_prelude.hpp").replace("\\", "/")

    cmake_lines = [
        "# Auto-generated by tools/build_cores.py. Do not edit.",
        "set(TP_CORE_TARGETS)",
    ]
    bridge_includes = []
    bridge_entries = []
    enabled = []
    skipped = []

    for num in ports:
        tag = f"th{num:02d}"
        namespace = f"core_{tag}"
        port_dir = upstream / "ports" / tag
        cmake_file = port_dir / "CMakeLists.txt"
        if not cmake_file.is_file() and num != 12:
            skipped.append(f"{tag}: no CMakeLists.txt")
            continue
        if num == 12:
            # TH12's native SDL3 host has a callback lifecycle in portable/sdl,
            # while its game and host sources are split across two trees.
            sources = [
                *[p.relative_to(port_dir).as_posix() for p in sorted((port_dir / "src/game").glob("*.cpp"))],
                "src/wasm/Exports.cpp",
                *[
                    p.relative_to(port_dir).as_posix()
                    for p in sorted((port_dir / "portable/sdl").glob("*.cpp"))
                    if p.name not in {"main.cpp", "Memory.cpp"}
                ],
            ]
            app_file = port_dir / "portable/sdl/Application.cpp"
            if not app_file.is_file() or "SDL_AppInit" not in app_file.read_text(encoding="utf-8", errors="replace"):
                skipped.append("th12: native SDL3 callback host not found")
                continue
        else:
            sources = parse_cmake_sources(cmake_file.read_text(encoding="utf-8", errors="replace"), num)
            if sources is None:
                skipped.append(f"{tag}: no {tag.upper()}_SOURCES or SOURCES list")
                continue
            main_file = port_dir / "src" / "main.cpp"
            if not main_file.is_file() or "SDL_AppInit" not in main_file.read_text(encoding="utf-8", errors="replace"):
                skipped.append(f"{tag}: no SDL_AppInit callback entry point")
                continue

        # The default (non-thprac / non-thcrac) variants are `list(APPEND ...)`
        # in the CMake else() branches, so the base list omits them. Add the
        # stub translation units explicitly when the full variant isn't listed.
        for stub, real in (
            ("src/PracticeRuntimeStub.cpp", "src/PracticeRuntime.cpp"),
            ("src/LocalizationStub.cpp", "src/Localization.cpp"),
        ):
            if real not in sources and (port_dir / stub).is_file():
                sources.append(stub)

        # Apple's DLSynth and DefaultOutput AudioUnits are unavailable on iOS.
        # Use the existing no-op MIDI backend there instead of compiling the
        # macOS CoreAudio implementation.
        if (port_dir / "src/midi/MidiDefault.cpp").is_file():
            sources.append("src/midi/MidiDefault.cpp")

        gen_root = out / "cores" / tag
        gen_src = gen_root / "src"
        gen_common = gen_root / "common"
        copy_tree_wrapped(port_dir / "src", gen_src, namespace)
        copy_tree_wrapped(upstream / "common" / "include", gen_common, namespace)
        if num == 12:
            gen_sdl = gen_root / "portable" / "sdl"
            copy_tree_wrapped(port_dir / "portable/sdl", gen_sdl, namespace)
            gen_third_party = gen_root / "third_party"
            copy_tree_wrapped(port_dir / "third_party", gen_third_party, namespace)

        generated_sources = []
        for rel in sources:
            if num == 12 and rel.startswith("portable/sdl/"):
                src = gen_sdl / Path(rel).name
            else:
                rel_in_tree = rel[4:] if rel.startswith("src/") else rel
                src = gen_src / rel_in_tree
            if src.is_file():
                generated_sources.append(src)
            else:
                print(f"warn {tag}: generated source missing for {rel}", file=sys.stderr)

        lib = f"tp_core_{tag}"
        if num == 12:
            cp932_table = out / "generated" / "cp932_table.inc"
            cmake_lines += [
                f"add_custom_command(OUTPUT {cmake_quote(cp932_table)}",
                "  COMMAND ${CMAKE_COMMAND} -E make_directory " + cmake_quote(cp932_table.parent),
                "  COMMAND ${Python3_EXECUTABLE} "
                + cmake_quote(port_dir / "portable/sdl/scripts/gen-cp932.py")
                + " " + cmake_quote(cp932_table),
                "  DEPENDS " + cmake_quote(port_dir / "portable/sdl/scripts/gen-cp932.py")
                + " VERBATIM)",
            ]
            generated_sources.append(cp932_table)
        if ios and num == 7:
            cmake_lines.append(
                "set_source_files_properties("
                + cmake_quote(gen_src / "SoundPlayer.cpp")
                + " PROPERTIES LANGUAGE OBJCXX)"
            )
        cmake_lines += [
            "",
            f"add_library({lib} STATIC",
        ]
        for s in generated_sources:
            cmake_lines.append("  " + cmake_quote(s))
        include_dirs = [gen_src, gen_common]
        if num == 12:
            include_dirs += [
                gen_sdl,
                gen_sdl / "third_party/khronos",
                gen_third_party / "stb_vorbis",
                out / "generated",
            ]
        cmake_lines += [
            ")",
            f"target_include_directories({lib} PRIVATE",
            *["  " + cmake_quote(p) for p in include_dirs],
            ")",
            f"target_compile_features({lib} PRIVATE cxx_std_20)",
            f"target_compile_definitions({lib} PRIVATE "
            + ("TH12_SDL_HOST=1" if num == 12 else "TH_EXTERNAL_ASSETS USING_GL")
            + ")",
            f"target_compile_options({lib} PRIVATE \"$<$<COMPILE_LANGUAGE:CXX>:-include;{prelude_path}>\")",
            f"list(APPEND TP_CORE_TARGETS {lib})",
        ]
        if ios and num == 7:
            cmake_lines.append(
                f"set_target_properties({lib} PROPERTIES "
                "OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)"
            )
        if ios:
            cmake_lines.append(
                f"target_compile_options({lib} PRIVATE "
                f"\"$<$<COMPILE_LANGUAGE:OBJCXX>:-include;{prelude_path}>\")"
            )
        if num == 12:
            cmake_lines += [
                "find_package(Threads REQUIRED)",
                "if(TARGET freetype)",
                f"  target_link_libraries({lib} PUBLIC SDL3::SDL3 freetype Threads::Threads)",
                "else()",
                "  find_package(Freetype REQUIRED)",
                f"  target_link_libraries({lib} PUBLIC SDL3::SDL3 Freetype::Freetype Threads::Threads)",
                "endif()",
            ]
            cmake_lines.append(
                f"if(CMAKE_CXX_COMPILER_ID MATCHES \"Clang|GNU\")\n"
                f"  target_compile_options({lib} PRIVATE -ffp-contract=off -fsigned-char -fno-strict-aliasing)\n"
                "endif()"
            )
        else:
            cmake_lines.append(
                f"target_link_libraries({lib} PUBLIC SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)"
            )
        if ios:
            cmake_lines.append(
                f"target_compile_definitions({lib} PRIVATE COREAUDIO_MIDI_SUPPORT)"
            )
            cmake_lines.append(
                f"target_link_libraries({lib} PUBLIC \"-framework AudioToolbox\" \"-framework AudioUnit\")"
            )

        callback_prefix = "tp_core_th12_" if num == 12 else ""
        bridge_includes.append(
            f"namespace {namespace} {{\n"
            f"SDL_AppResult {callback_prefix}SDL_AppInit(void **appstate, int argc, char **argv);\n"
            f"SDL_AppResult {callback_prefix}SDL_AppIterate(void *appstate);\n"
            f"SDL_AppResult {callback_prefix}SDL_AppEvent(void *appstate, SDL_Event *event);\n"
            f"void {callback_prefix}SDL_AppQuit(void *appstate, SDL_AppResult result);\n"
            "}\n"
        )
        bridge_entries.append(
            f"  static const GameCore k{tag} = {{ {num}, \"{tag}\", "
            f"{namespace}::{'tp_core_th12_' if num == 12 else ''}SDL_AppInit, "
            f"{namespace}::{'tp_core_th12_' if num == 12 else ''}SDL_AppIterate, "
            f"{namespace}::{'tp_core_th12_' if num == 12 else ''}SDL_AppEvent, "
            f"{namespace}::{'tp_core_th12_' if num == 12 else ''}SDL_AppQuit }};\n"
            f"  registeredCores().push_back(&k{tag});"
        )
        enabled.append(num)

    cmake_lines.append("")
    cmake_lines.append("set(TP_CORE_ENABLED " + ";".join(map(str, enabled)) + ")")
    (out / "cores.cmake").write_text("\n".join(cmake_lines) + "\n", encoding="utf-8")

    bridge = (
        "// Auto-generated by tools/build_cores.py. Do not edit.\n"
        "#include <SDL3/SDL.h>\n"
        '#include "cores.hpp"\n\n'
        + "\n".join(bridge_includes)
        + "\nnamespace tp {\nvoid registerCores() {\n"
        + "\n".join(bridge_entries)
        + "\n}\n} // namespace tp\n"
    )
    (out / "cores_generated.cpp").write_text(bridge, encoding="utf-8")

    print(f"cores: {', '.join('th%02d' % n for n in enabled) or 'none'}")
    for reason in skipped:
        print(f"skip {reason}", file=sys.stderr)
    return len(enabled)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--ports", default="6,7,8,9,10,11,12,13,14,15,16,17,18,19,20")
    ap.add_argument("--ios", action="store_true")
    args = ap.parse_args()
    ports = sorted({int(p) for p in args.ports.split(",") if p.strip()})
    generate(args.upstream.resolve(), args.out.resolve(), ports, args.ios)


if __name__ == "__main__":
    main()
