"""Build the Fightcade Win32 Release project with portable w64devkit and Git Perl."""

import argparse
import os
import shutil
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

MSC = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
RELEASE = "'$(Configuration)|$(Platform)'=='Release|Win32'"


def command(args, repo, output=None):
    kwargs = {"cwd": repo, "check": True}
    if output is None:
        subprocess.run(args, **kwargs)
    else:
        with output.open("wb") as stream:
            subprocess.run(args, stdout=stream, **kwargs)


def write_if_changed(path, text):
    text = text.replace("\r\n", "\n")
    old = path.read_text(encoding="utf-8") if path.exists() else None
    if old != text:
        path.write_text(text, encoding="utf-8", newline="\n")


def quote(path):
    return f'"{path}"'


def find_perl(override):
    if override:
        return override.resolve()
    on_path = shutil.which("perl.exe")
    if on_path:
        return Path(on_path)
    program_files = os.environ.get("ProgramFiles")
    if program_files:
        return Path(program_files) / "Git" / "usr" / "bin" / "perl.exe"
    raise ValueError("Perl was not found. Pass the path to perl.exe with --perl.")


def older_than(output, *inputs):
    if not output.is_file():
        return True
    timestamp = output.stat().st_mtime_ns
    return any(path.stat().st_mtime_ns > timestamp for path in inputs)


def run(options, repo):
    out = options.out.resolve()
    tools = options.toolchain.resolve() / "bin"
    perl = find_perl(options.perl)
    cc, cxx, rc, ninja_tool = [
        tools / executable for executable in (
            "i686-w64-mingw32-gcc.exe", "i686-w64-mingw32-g++.exe",
            "i686-w64-mingw32-windres.exe", "ninja.exe",
        )
    ]
    for tool in (cc, cxx, rc, ninja_tool, perl):
        if not tool.is_file():
            raise ValueError(f"Missing build tool: {tool}. Check --toolchain or --perl.")
    gen = out / "generated"
    gen.mkdir(parents=True, exist_ok=True)
    os.environ["PATH"] = str(tools) + os.pathsep + os.environ["PATH"]
    os.environ.setdefault("SOURCE_DATE_EPOCH", "0")
    identity = gen / "toolchain.txt"
    write_if_changed(identity, "\n".join([
        str(tools), os.environ["SOURCE_DATE_EPOCH"],
        *(f"{tool}:{tool.stat().st_mtime_ns}" for tool in (cc, cxx, rc)),
    ]) + "\n")

    projdir = repo / "projectfiles/visualstudio-2015"
    proj = ET.parse(projdir / "fbneo_vs2015.vcxproj")
    definition = next(
        item for item in proj.findall("m:ItemDefinitionGroup", MSC)
        if item.get("Condition") == RELEASE
    )
    srcfiles = []
    for item in proj.findall("m:ItemGroup/m:ClCompile", MSC):
        if any(ex.get("Condition") == RELEASE and ex.text.strip() == "true"
               for ex in item.findall("m:ExcludedFromBuild", MSC)):
            continue
        where = item.get("Include")
        # These assembly-based VBA filters are disabled for non-MSVC builds.
        if Path(where).name in {"hq3xs.cpp", "hq_shared32.cpp"}:
            continue
        if where.replace("\\", "/") == "generated/m68kops.c":
            srcfiles.append(gen / "m68kops.c")
        else:
            srcfiles.append((projdir / where).resolve())

    scripts = repo / "src/dep/scripts"
    generators = {
        "ctv": repo / "src/burn/drv/capcom/ctv_make.cpp",
        "pgm_sprite": repo / "src/burn/drv/pgm/pgm_sprite_create.cpp",
        "m68kmake": repo / "src/cpu/m68k/m68kmake.c",
        "build_details": scripts / "build_details.cpp",
    }
    for name, source in generators.items():
        helper = gen / f"{name}.exe"
        if older_than(helper, source, identity):
            compiler = cxx if source.suffix == ".cpp" else cc
            command([compiler, "-D_UNICODE", str(source), "-o", str(helper)], repo)
        if name == "m68kmake":
            input_file = repo / "src/cpu/m68k/m68k_in.c"
            if any(older_than(gen / output, helper, input_file) for output in ("m68kops.c", "m68kops.h")):
                command([str(helper), gen.as_posix(), str(input_file)], repo)
        else:
            header = gen / f"{name}.h"
            if older_than(header, helper):
                command([str(helper)], repo, header)

    def perl_files(script, args):
        script = scripts / f"{script}.pl"
        command([str(perl), str(script), *map(str, args)], repo)

    argsfile = gen / "driver-files.txt"
    driver_list = [p.relative_to(repo).as_posix() for p in srcfiles if p.is_relative_to(repo / "src/burn/drv")]
    write_if_changed(argsfile, "\n".join(driver_list) + "\n")
    driverlist = gen / "driverlist.h"
    script = scripts / "gamelist.pl"
    gamelist = gen / "gamelist.txt"
    driver_headers = (repo / "src/burn/drv").rglob("d_*.h")
    driver_dependencies = [script, argsfile, *(repo / source for source in driver_list), *driver_headers]
    if older_than(driverlist, *driver_dependencies) or older_than(gamelist, *driver_dependencies):
        command([
            str(perl), "-e",
            "my ($script, $list) = splice @ARGV, 0, 2; open my $fh, '<', $list or die $!;"
            "push @ARGV, map { chomp; $_ } <$fh>; my $result = do $script; "
            "die $@ if $@; die $! unless defined $result;",
            script.as_posix(), argsfile.as_posix(), "-o", driverlist.as_posix(),
            "-l", gamelist.as_posix(),
        ], repo)
    perl_generators = {
        "toa_gp9001_func": ("toa_gp9001_func_table.h",),
        "neo_sprite_func": ("neo_sprite_func_table.h",),
        "cave_tile_func": ("cave_tile_func_table.h",),
        "cave_sprite_func": ("cave_sprite_func_table.h",),
        "psikyo_tile_func": ("psikyo_tile_func_table.h",),
    }
    for script, additional_headers in perl_generators.items():
        header = gen / f"{script}.h"
        dependencies = [scripts / f"{script}.pl"]
        if any(older_than(path, *dependencies) for path in (header, *(gen / p for p in additional_headers))):
            perl_files(script, ["-o", header.as_posix()])
    license_rtf = gen / "license.rtf"
    if older_than(license_rtf, scripts / "license2rtf.pl", repo / "src/license.txt"):
        perl_files("license2rtf", ["src/license.txt", "-o", license_rtf.as_posix()])
    gnuc_rc = gen / "app_gnuc.rc"
    if older_than(gnuc_rc, scripts / "fixrc.pl", repo / "src/burner/win32/app.rc"):
        perl_files("fixrc", ["src/burner/win32/app.rc", "-o", gnuc_rc.as_posix()])

    # MinGW-w64 supplies the modern definitions previously supplied by mingw_win32.h.
    write_if_changed(gen / "mingw_win32.h", """#pragma once
#ifndef HANDLE_WM_DISPLAYCHANGE
#define HANDLE_WM_DISPLAYCHANGE(hwnd, wParam, lParam, fn) ((fn)((hwnd), (UINT)(wParam), (UINT)LOWORD(lParam), (UINT)HIWORD(lParam)), 0L)
#endif
""")
    includes = [gen]
    for include in definition.find("m:ClCompile/m:AdditionalIncludeDirectories", MSC).text.split(";"):
        if include in {"generated", "%(AdditionalIncludeDirectories)"}:
            continue
        includes.append(projdir / include)
    includes.extend((repo / "src" / path for path in ("cpu/tms34", "dep/mingw/include", "dep/mingw/include/xaudio2")))
    inc = " ".join(f"-I{quote(i.resolve().as_posix())}" for i in dict.fromkeys(includes))
    defs = (
        "-DBUILD_WIN32 -DUNICODE -D_UNICODE -DFILENAME=fcadefbneo -DLSB_FIRST -DFASTCALL "
        "-DINCLUDE_LIB_PNGH -DINCLUDE_AVI_RECORDING -DNO_VIZ -D_CRT_SECURE_NO_WARNINGS "
        '"-DINLINE=__inline static" -DC_INLINE=__inline "-DMAME_INLINE=__inline static"'
    )
    common = "-O2 -fno-strict-aliasing -ffunction-sections -fdata-sections -w"
    # MSVC accepted an ordered pointer/null comparison in this older source.
    # GCC requires an explicit null check. Keep the source checkout untouched.
    overlay_source = repo / "src/intf/video/win32/vid_overlay.cpp"
    overlay = gen / "vid_overlay_mingw.cpp"
    content = overlay_source.read_text(encoding="utf-8")
    write_if_changed(overlay, content.replace("while (ini > 0 && ini < end)", "while (ini != nullptr && ini < end)"))
    encoding_source = repo / "src/intf/video/win32/vid_directx_support.cpp"
    encoding_overlay = gen / encoding_source.name
    encoded = encoding_source.read_bytes()
    try:
        decoded = encoded.decode("utf-8")
    except UnicodeDecodeError:
        decoded = encoded.decode("cp1252")
    write_if_changed(encoding_overlay, decoded)
    lua_source = repo / "src/burner/luaengine.cpp"
    lua_overlay = gen / lua_source.name
    # Lua's private ring cursor must not share the UI's extern save-slot symbol.
    write_if_changed(lua_overlay, lua_source.read_text(encoding="utf-8").replace("nSavestateSlot", "luaSavestateSlot"))
    overlays = {overlay_source: overlay, encoding_source: encoding_overlay, lua_source: lua_overlay}
    libs = (
        "user32 gdi32 comdlg32 comctl32 shell32 winmm shlwapi advapi32 setupapi ole32 oleaut32 "
        "uuid wininet vfw32 ws2_32 d3d9 d3dx9 dinput8 dxguid dsound ksguid"
    )
    ggpo = "src/dep/ggpo/lib/ggponet.lib"
    resources = []
    for item in proj.findall("m:ItemGroup/m:ResourceCompile", MSC):
        # 7zVersion.rc only declares a reusable macro. It emits no resources.
        if Path(item.get("Include")).name != "7zVersion.rc":
            resources.append((projdir / item.get("Include")).resolve())

    def name(path):
        # Ninja's syntax requires escaping the drive separator and space.
        return path.as_posix().replace("$", "$$").replace(":", "$:").replace(" ", "$ ")

    lines = [
        f"builddir = {out.as_posix()}",
        f"cc = {quote(cc.as_posix())}", f"cxx = {quote(cxx.as_posix())}",
        f"rc = {quote(rc.as_posix())}", f"base_inc = {inc}", "inc = $base_inc", f"defs = {defs}",
        f"common = {common}", f"libs = {ggpo} " + " ".join(f"-l{lib}" for lib in libs.split()),
        "rule c",
        '  command = $cc -std=gnu99 $common $defs $inc -MMD -MF $out.d -c $in -o $out',
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = C $in",
        "rule c11",
        '  command = $cc -std=gnu11 $common $defs $inc -MMD -MF $out.d -c $in -o $out',
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = C11 $in",
        "rule cxx",
        '  command = $cxx -std=gnu++14 -fpermissive -Wno-narrowing $common $defs $inc -MMD -MF $out.d -c $in -o $out',
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = CC $in",
        "rule rc",
        '  command = $rc -F pe-i386 -DUNICODE -D_UNICODE -DFILENAME=fcadefbneo $inc $in -o $out',
        "  description = RC $in",
        "rule link",
        '  command = $cxx -mwindows -static -Wl,--gc-sections,--no-insert-timestamp @$out.rsp $libs -o $out',
        "  rspfile = $out.rsp",
        "  rspfile_content = $in",
        "  description = LINK $out",
    ]
    renderer_sources = {
        "ctv.cpp", "cave_sprite.cpp", "cave_tile.cpp", "neo_sprite.cpp",
        "psikyo_tile.cpp", "toa_bcu2.cpp", "toa_gp9001.cpp",
    }
    objfiles = []
    for src in [*srcfiles, *resources]:
        if src.is_relative_to(gen):
            source = src
            obj = out / "obj" / "generated" / (src.name + ".o")
        else:
            source = src.relative_to(repo)
            obj = out / "obj" / source.with_suffix(source.suffix + ".o")
        objfiles.append(obj)
        obj.parent.mkdir(parents=True, exist_ok=True)
        rule = {".c": "c", ".cpp": "cxx", ".rc": "rc"}[src.suffix.lower()]
        if src.is_relative_to(repo / "src/burn/devices/ragerecomp") and rule == "c":
            rule = "c11"
        if src in overlays:
            source = overlays[src]
        if rule == "rc":
            resource_dir = src.parent
            resource_inputs = [
                gnuc_rc, license_rtf, gen / "build_details.h", *(resource_dir.glob("*.rc")),
                *(resource_dir.glob("*.h")), *((resource_dir / "resource").rglob("*")),
            ]
            deps = [name(path) for path in resource_inputs if path != src and path.is_file()]
        else:
            deps = [name(identity)]
        lines.append(f"build {name(obj)}: {rule} {name(source)} | {' '.join(deps)}")
        if src.name in renderer_sources or src in overlays:
            lines.append(f"  inc = $base_inc -I{quote(src.parent.as_posix())}")
        if src.name == "fbn_ggpo.cpp" and options.ggpo_diagnostics:
            lines.append("  inc = $base_inc -DFBNEO_GGPO_DIAGNOSTICS")

    exe = out / "fcadefbneo.exe"
    lines.append(f"build {name(exe)}: link {' '.join(map(name, objfiles))} | {ggpo}")
    ninja = out / "build.ninja"
    write_if_changed(ninja, "\n".join(lines) + "\n")
    if not options.generate_only:
        command([str(ninja_tool), "-f", str(ninja), "-j", str(options.jobs), "-k", "0"], repo)


def main():
    repo = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", type=Path, required=True, help="Root of a portable w64devkit 2.10+")
    parser.add_argument("--perl", type=Path, help="Path to perl.exe (defaults to PATH or Git for Windows)")
    parser.add_argument("--out", type=Path, default=repo / "build" / "mingw-i686",
                        help="Build directory containing fcadefbneo.exe")
    parser.add_argument("--jobs", type=int, default=min(16, os.cpu_count() or 1))
    parser.add_argument("--generate-only", action="store_true", help="Write the build graph and generated headers only")
    parser.add_argument("--ggpo-diagnostics", action="store_true", help="Enable Fightcade direct-session diagnostic logs")
    options = parser.parse_args()
    if options.jobs < 1:
        parser.error("--jobs must be positive")
    try:
        run(options, repo)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)


if __name__ == "__main__":
    main()
