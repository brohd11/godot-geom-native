#!/usr/bin/env python3
"""Run GeomNative regression tests against a compiled extension in a temporary project."""

import argparse
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", required=True, help="Godot 4.5+ executable or command")
    parser.add_argument("--library", required=True, type=Path, help="Compiled GeomNative library for this host")
    args = parser.parse_args()

    godot = shutil.which(args.godot)
    if godot is None:
        parser.error(f"Godot executable not found: {args.godot}")
    library = args.library.resolve()
    if not library.is_file():
        parser.error(f"Library not found: {library}")
    host = {"Darwin": "macos", "Linux": "linux", "Windows": "windows"}.get(platform.system())
    if host is None:
        parser.error(f"Unsupported host: {platform.system()}")

    with tempfile.TemporaryDirectory(prefix="geom-native-tests-") as directory:
        project = Path(directory)
        (project / ".godot").mkdir()
        (project / "project.godot").write_text(
            'config_version=5\n[application]\nconfig/name="GeomNative tests"\n'
            '[rendering]\nrenderer/rendering_method="gl_compatibility"\n',
            encoding="utf-8",
        )
        library_name = "geomnative" + library.suffix
        shutil.copy2(library, project / library_name)
        (project / "geomnative.gdextension").write_text(
            '[configuration]\nentry_symbol="geom_native_init"\n'
            'compatibility_minimum="4.5"\n[libraries]\n'
            f'{host}="res://{library_name}"\n',
            encoding="utf-8",
        )
        (project / ".godot" / "extension_list.cfg").write_text(
            "res://geomnative.gdextension\n", encoding="utf-8"
        )
        shutil.copy2(Path(__file__).with_name("test_geom_native.gd"), project)
        try:
            result = subprocess.run(
                [godot, "--headless", "--path", str(project),
                 "--script", "res://test_geom_native.gd",
                 "--log-file", str(project / "godot.log")],
                timeout=120,
            )
        except subprocess.TimeoutExpired:
            parser.exit(1, "Godot regression tests timed out after 120 seconds.\n")
        return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
