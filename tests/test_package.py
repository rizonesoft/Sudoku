"""Tests for version/icon resources, notices, deterministic packaging, soak limits, and clean-VM diffing."""

import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_resource
import package
import soak
from windows_test import native, needs_windows, run_windows, windows_python


BUILD_DIR = Path(
    os.environ.get(
        "IMPOSSIBLE_BUILD",
        ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
    )
)


def _read_pe_version_and_icons_py():
    """Python snippet run under Windows Python to read VERSIONINFO and RT_ICON from Sudoku.exe."""
    return r"""
import ctypes, json, struct, sys
from ctypes import wintypes as w

exe = sys.argv[1]
ver = ctypes.WinDLL("version", use_last_error=True)
k32 = ctypes.WinDLL("kernel32", use_last_error=True)

size = ver.GetFileVersionInfoSizeW(exe, None)
if not size:
    raise SystemExit("no version info")
buf = ctypes.create_string_buffer(size)
if not ver.GetFileVersionInfoW(exe, 0, size, buf):
    raise SystemExit("GetFileVersionInfoW failed")

fields = {}
ptr = ctypes.c_void_p()
length = w.UINT()
for name in ("CompanyName", "FileDescription", "FileVersion", "InternalName",
             "LegalCopyright", "License", "OriginalFilename", "ProductName", "ProductVersion"):
    if ver.VerQueryValueW(buf, f"\\StringFileInfo\\040904B0\\{name}", ctypes.byref(ptr), ctypes.byref(length)):
        fields[name] = ctypes.wstring_at(ptr.value)

k32.LoadLibraryExW.restype = w.HMODULE
k32.LoadLibraryExW.argtypes = [w.LPCWSTR, w.HANDLE, w.DWORD]
k32.FindResourceW.restype = w.HRSRC
k32.FindResourceW.argtypes = [w.HMODULE, w.LPCWSTR, w.LPCWSTR]
k32.LoadResource.restype = w.HGLOBAL
k32.LoadResource.argtypes = [w.HMODULE, w.HRSRC]
k32.LockResource.restype = ctypes.c_void_p
k32.LockResource.argtypes = [w.HGLOBAL]
k32.SizeofResource.restype = w.DWORD
k32.SizeofResource.argtypes = [w.HMODULE, w.HRSRC]
k32.FreeLibrary.argtypes = [w.HMODULE]

mod = k32.LoadLibraryExW(exe, None, 0x00000002)
if not mod:
    raise SystemExit("LoadLibraryExW failed")
icons = {}
try:
    grp = k32.FindResourceW(mod, ctypes.cast(1, w.LPCWSTR), ctypes.cast(14, w.LPCWSTR))
    if not grp:
        raise SystemExit("RT_GROUP_ICON 1 not found")
    gdata = ctypes.string_at(k32.LockResource(k32.LoadResource(mod, grp)), k32.SizeofResource(mod, grp))
    _, typ, count = struct.unpack_from("<HHH", gdata, 0)
    if typ != 1 or count < 1:
        raise SystemExit(f"bad group icon header: typ={typ} count={count}")
    for i in range(count):
        width, height, _, _, _, bpp, bytes_in_res, res_id = struct.unpack_from("<BBBBHHIH", gdata, 6 + i * 14)
        dim = width or 256
        hres = k32.FindResourceW(mod, ctypes.cast(res_id, w.LPCWSTR), ctypes.cast(3, w.LPCWSTR))
        if not hres:
            raise SystemExit(f"RT_ICON {res_id} missing")
        idata = ctypes.string_at(k32.LockResource(k32.LoadResource(mod, hres)), k32.SizeofResource(mod, hres))
        icons[str(dim)] = {"bytes": len(idata), "bpp": bpp, "hex": idata.hex() if dim in (64, 256) else ""}
finally:
    k32.FreeLibrary(mod)

print(json.dumps({"fields": fields, "icons": icons}))
"""


class Resources(unittest.TestCase):
    def test_make_resource_validates_and_reflects_version(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = Path(tmp) / "app.json"
            out = Path(tmp) / "Sudoku.rc"
            app.write_text(json.dumps({"name": "Sudoku", "version": "1.2.3"}), encoding="utf-8")
            make_resource.generate(app, ROOT / "identity/icon.ico", out)
            text = out.read_text(encoding="utf-8")
            self.assertIn("FILEVERSION 1,2,3,0", text)
            self.assertIn('VALUE "FileVersion", "1.2.3\\0"', text)
            self.assertIn('VALUE "License", "GPL-3.0-only\\0"', text)
            self.assertIn('1 ICON "icon.ico"', text)
            self.assertNotIn(str(ROOT), text)
            self.assertTrue((Path(tmp) / "icon.ico").is_file())

            app.write_text(json.dumps({"name": "Sudoku", "version": "bad"}), encoding="utf-8")
            with self.assertRaises(ValueError):
                make_resource.generate(app, ROOT / "identity/icon.ico", out)

    @needs_windows
    def test_built_exe_version_and_icon_match_sources(self):
        exe = BUILD_DIR / "Sudoku.exe"
        self.assertTrue(exe.is_file(), f"missing {exe}")
        app = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))
        changelog = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        newest = re.search(r"^##\s+(\d+\.\d+\.\d+)\b", changelog, re.M).group(1)
        self.assertEqual(app["version"], newest)

        done = run_windows(
            [windows_python(), "-I", "-c", _read_pe_version_and_icons_py(), native(exe)],
            capture_output=True,
            text=True,
            timeout=60,
        )
        self.assertEqual(done.returncode, 0, done.stderr)
        got = json.loads(done.stdout)
        fields = got["fields"]
        self.assertEqual(fields["ProductName"], app["name"])
        self.assertEqual(fields["FileDescription"], app["name"])
        self.assertEqual(fields["FileVersion"], app["version"])
        self.assertEqual(fields["ProductVersion"], app["version"])
        self.assertEqual(fields["LegalCopyright"], "Copyright (C) Rizonesoft")
        self.assertEqual(fields["License"], "GPL-3.0-only")

        icons = got["icons"]
        for dim in ("16", "20", "24", "32", "40", "48", "64", "96", "128", "256"):
            self.assertIn(dim, icons)
            self.assertGreater(icons[dim]["bytes"], 0)
        for dim in (64, 256):
            blob = bytes.fromhex(icons[str(dim)]["hex"])
            with Image.open(io.BytesIO(blob)) as from_exe, Image.open(
                ROOT / f"identity/icon-{dim}.png"
            ) as ref:
                diff = ImageChops.difference(
                    from_exe.convert("RGBA"), ref.convert("RGBA")
                ).getbbox(alpha_only=False)
                self.assertIsNone(diff, f"icon {dim}x{dim} pixels differed from identity/")

    @needs_windows
    def test_changed_app_json_rebuilds_exe_version(self):
        import importlib.util

        from windows_test import sdk_parts

        bootstrap, parts = sdk_parts()
        sdk_dir = Packaging()._sdk_dir()
        spec = importlib.util.spec_from_file_location("sdk_build", sdk_dir / "tools/build.py")
        sdk_build = importlib.util.module_from_spec(spec)
        sdk_tools_str = str(sdk_dir / "tools")
        added = sdk_tools_str not in sys.path
        if added:
            sys.path.insert(0, sdk_tools_str)
        try:
            spec.loader.exec_module(sdk_build)
        finally:
            if added:
                sys.path.remove(sdk_tools_str)
        ninja = bootstrap.home(parts["ninja"]) / parts["ninja"]["probe"]
        expected_v1 = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))["version"]
        with tempfile.TemporaryDirectory(prefix="sudoku-inc-") as tmp:
            tmp_src = Path(tmp) / "src"
            tmp_build = Path(tmp) / "build"
            tmp_src.mkdir()
            for fname in ("CMakeLists.txt", "app.json", "sdk.json"):
                shutil.copyfile(ROOT / fname, tmp_src / fname)
            (tmp_src / "tools").mkdir()
            shutil.copyfile(ROOT / "tools/make_resource.py", tmp_src / "tools/make_resource.py")
            for dirname in ("identity", "src", "engine", "tests"):
                shutil.copytree(ROOT / dirname, tmp_src / dirname)
            sdk_build.build(
                tmp_src,
                tmp_build,
                test=False,
                definitions={"IMPOSSIBLE_SDK_DIR": sdk_dir},
                check_headers=False,
                targets=["Sudoku"],
            )
            exe_path = tmp_build / "Sudoku.exe"
            exe_v1_sha = hashlib.sha256(exe_path.read_bytes()).hexdigest()
            done1 = run_windows(
                [windows_python(), "-I", "-c", _read_pe_version_and_icons_py(), native(exe_path)],
                capture_output=True,
                text=True,
                timeout=60,
            )
            self.assertEqual(done1.returncode, 0, done1.stderr)
            fields1 = json.loads(done1.stdout)["fields"]
            self.assertEqual(fields1["FileVersion"], expected_v1)
            self.assertEqual(fields1["ProductVersion"], expected_v1)

            app_file = tmp_src / "app.json"
            data = json.loads(app_file.read_text(encoding="utf-8"))
            data["version"] = "9.8.7"
            old_mtime = app_file.stat().st_mtime
            app_file.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
            rc_mtime = (tmp_build / "generated/Sudoku.rc").stat().st_mtime
            new_mtime = max(old_mtime, time.time(), rc_mtime) + 2
            os.utime(app_file, (new_mtime, new_mtime))
            subprocess.run([str(ninja), "-C", str(tmp_build), "Sudoku"], check=True)
            self.assertNotEqual(hashlib.sha256(exe_path.read_bytes()).hexdigest(), exe_v1_sha)
            done2 = run_windows(
                [windows_python(), "-I", "-c", _read_pe_version_and_icons_py(), native(exe_path)],
                capture_output=True,
                text=True,
                timeout=60,
            )
            self.assertEqual(done2.returncode, 0, done2.stderr)
            fields2 = json.loads(done2.stdout)["fields"]
            self.assertEqual(fields2["FileVersion"], "9.8.7")
            self.assertEqual(fields2["ProductVersion"], "9.8.7")


class Packaging(unittest.TestCase):
    def _sdk_dir(self):
        sdk_commit = package.read_sdk_commit(ROOT)
        env_sdk = os.environ.get("IMPOSSIBLE_SDK_DIR")
        if env_sdk and Path(env_sdk).is_dir():
            return Path(env_sdk)
        candidates = []
        local_app_data = os.environ.get("LOCALAPPDATA")
        if local_app_data:
            candidates.append(Path(local_app_data) / f"ImpossibleSDK/sdk-{sdk_commit}")
        candidates.append(Path.home() / f".cache/impossible-sdk/sdk-{sdk_commit}")
        for cached in candidates:
            if cached.is_dir():
                return cached
        return ROOT.parent / "SDK"

    def test_notices_cover_all_linked_inputs_and_refuse_unowned(self):
        sdk = self._sdk_dir()
        licenses = package.check_notices(ROOT, sdk, BUILD_DIR)
        self.assertEqual(
            sorted(licenses),
            [
                "LICENSE.txt",
                "licenses/ImpossibleSDK.txt",
                "licenses/SeleniumUI-OFL.txt",
                "licenses/UNICODE-LICENSE-V3.txt",
                "licenses/WinUI.txt",
            ],
        )
        with self.assertRaises(package.PackageError) as ctx:
            package.check_notices(ROOT, sdk, BUILD_DIR, extra_sources=["vendor/mystery.c"])
        self.assertIn("vendor/mystery.c", str(ctx.exception))

    def test_notices_relativize_cross_host_cmake_cache_roots(self):
        """Cross-host builds (e.g. WSL build/linux proved on Windows) resolve via CMakeCache.txt roots."""
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            repo_dir = base / "other_repo"
            sdk_dir = base / "other_sdk"
            build_dir = base / "other_build"
            repo_dir.mkdir()
            sdk_dir.mkdir()
            build_dir.mkdir()
            (build_dir / "CMakeCache.txt").write_text(
                "\n".join(
                    [
                        "# CMakeCache",
                        "CMAKE_HOME_DIRECTORY:INTERNAL=/home/builder/Sudoku",
                        "IMPOSSIBLE_SDK_DIR:UNINITIALIZED=/home/builder/.cache/impossible-sdk/sdk-abc",
                        "CMAKE_CACHEFILE_DIR:INTERNAL=/home/builder/Sudoku/build/linux",
                        "",
                    ]
                ),
                encoding="utf-8",
            )
            fake_deps = "\n".join(
                [
                    "CMakeFiles/Sudoku.dir/src/window.c.obj: #deps 8, deps mtime 1 (VALID)",
                    "    /home/builder/Sudoku/src/window.c",
                    "    /home/builder/Sudoku/assets/fonts/SeleniumUI-Regular.ttf",
                    "    /home/builder/Sudoku/identity/icon-64.png",
                    "    /home/builder/.cache/impossible-sdk/sdk-abc/include/impossible/base.h",
                    "    /home/builder/Sudoku/build/linux/generated/version.rc",
                    "    /home/builder/Sudoku/src/../../outside/evil.h",
                    "    /opt/foreign/mystery.h",
                    "    /home/builder/Sudoku/vendor/mystery.c",
                    "",
                ]
            )
            fake_proc = subprocess.CompletedProcess(
                ["ninja"], 0, stdout=fake_deps, stderr=""
            )
            with mock.patch.object(package.shutil, "which", return_value="ninja"), mock.patch.object(
                package.subprocess, "run", return_value=fake_proc
            ):
                got = package._collect_sudoku_deps(build_dir, repo_dir, sdk_dir)
            self.assertEqual(
                got,
                [
                    "/home/builder/Sudoku/src/../../outside/evil.h",
                    "/opt/foreign/mystery.h",
                    "assets/fonts/SeleniumUI-Regular.ttf",
                    "build/generated/version.rc",
                    "identity/icon-64.png",
                    "sdk/include/impossible/base.h",
                    "src/window.c",
                    "vendor/mystery.c",
                ],
            )
            for unowned in (
                "/home/builder/Sudoku/src/../../outside/evil.h",
                "/opt/foreign/mystery.h",
                "vendor/mystery.c",
            ):
                self.assertIsNone(package._owner_for_source(unowned, sdk_dir, repo_dir))

    def test_refuses_test_build_and_mismatched_changelog(self):
        planted = BUILD_DIR / "planted.exe"
        if planted.is_file():
            with self.assertRaises(package.PackageError):
                package.refuse_test_build(planted, build_dir=BUILD_DIR)
        package.refuse_test_build(BUILD_DIR / "Sudoku.exe", build_dir=BUILD_DIR)

        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "CHANGELOG.md").write_text("# Changelog\n\n## 0.1.0\n", encoding="utf-8")
            with self.assertRaises(package.PackageError):
                package.check_changelog_version(tmp, "0.9.0")

    def test_readme_txt_has_every_required_section(self):
        import zipfile

        _, version = package.read_app_json(ROOT)
        rec_path = ROOT / "docs/releases" / f"{version}.md"
        self.assertTrue(rec_path.is_file(), f"missing release record {rec_path}")
        rec = package.parse_record(rec_path)
        expected_kept = rec["kept_path"]
        with tempfile.TemporaryDirectory() as tmp:
            _, entries, _ = package.assemble_entries(
                ROOT, self._sdk_dir(), BUILD_DIR, rec["source_commit"], rec["sdk_commit"]
            )
            zpath = Path(tmp) / f"Sudoku-{version}-windows-x64.zip"
            package.make_deterministic_zip(entries, zpath)
            package.verify_archive_readme(zpath, version, expected_kept)

            bad_path_zip = Path(tmp) / "bad-path.zip"
            package.make_deterministic_zip(
                {**entries, "Sudoku/README.txt": entries["Sudoku/README.txt"].replace(b"puzzle.sdk", b"other.sdk")},
                bad_path_zip,
            )
            with self.assertRaises(package.PackageError):
                package.verify_archive_readme(bad_path_zip, version, expected_kept)

            with self.assertRaises(package.PackageError):
                package.verify_archive_readme(zpath, version, r"%LOCALAPPDATA%\Other\puzzle.sdk")

            bad_section_zip = Path(tmp) / "bad-section.zip"
            package.make_deterministic_zip(
                {**entries, "Sudoku/README.txt": entries["Sudoku/README.txt"].replace(b"How to remove Sudoku", b"")},
                bad_section_zip,
            )
            with self.assertRaises(package.PackageError):
                package.verify_archive_readme(bad_section_zip, version, expected_kept)

        real_zip = ROOT / f"build/release/Sudoku-{version}-windows-x64.zip"
        if real_zip.is_file():
            package.verify_archive_readme(real_zip, version, expected_kept)
        ps1 = (ROOT / "tests/clean_windows.ps1").read_text(encoding="utf-8")
        self.assertIn('kept_path = "%LOCALAPPDATA%\\$keptRel"', ps1)
        self.assertEqual(expected_kept, r"%LOCALAPPDATA%\Sudoku\puzzle.sdk")

    def test_soak_save_accounting_and_level_coverage(self):
        self.assertEqual(soak.save_increment("undo", False), 0)
        self.assertEqual(soak.save_increment("redo", False), 0)
        self.assertEqual(soak.save_increment("digit", False), 0)
        self.assertEqual(soak.save_increment("undo", True), 1)
        self.assertEqual(soak.save_increment("hint", True), 0)
        soak_lines = (ROOT / "tools/soak.py").read_text(encoding="utf-8").splitlines()
        self.assertNotIn(
            'if op in ("digit", "erase", "colour", "undo", "redo"):',
            "\n".join(soak_lines),
        )
        call_sites = [
            i for i, line in enumerate(soak_lines)
            if "_run_op(" in line and not line.lstrip().startswith("def ")
        ]
        self.assertGreaterEqual(len(call_sites), 2)
        for idx in call_sites:
            self.assertIn("ran = _run_op(", soak_lines[idx], soak_lines[idx])
            self.assertIn("saves_done += save_increment(op, ran)", soak_lines[idx + 1], soak_lines[idx + 1])
        for lvl in ("level_easy", "level_medium", "level_hard", "level_expert", "level_master"):
            self.assertIn(lvl, soak.OPERATIONS)
        base = {
            "private bytes": 15000000,
            "kernel handles": 420,
            "GDI objects": 45,
            "USER objects": 55,
            "frame_p10_ms": 10.0,
            "frame_p95_ms": 15.0,
        }
        ops = {op: 10 for op in soak.OPERATIONS}
        ops["level_master"] = 3
        wrong = soak.judge(
            {
                "baseline": base,
                "final": base,
                "looks": [base],
                "min_ops_enforced": True,
                "operations": ops,
            }
        )
        self.assertTrue(any("level_master" in w for w in wrong), wrong)

    def test_package_ignores_stale_build_and_refuses_renamed_test_or_bad_imports(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            repo = tmp_path / "repo"
            sdk = tmp_path / "sdk"
            (repo / "identity").mkdir(parents=True)
            (repo / "licenses").mkdir(parents=True)
            (repo / "build/linux").mkdir(parents=True)
            (repo / "build/windows").mkdir(parents=True)
            (repo / "build/linux/Sudoku.exe").write_bytes(b"stale-linux-exe")
            (repo / "build/windows/Sudoku.exe").write_bytes(b"stale-windows-exe")
            (repo / "app.json").write_text(json.dumps({"name": "Sudoku", "version": "0.9.0"}), encoding="utf-8")
            (repo / "sdk.json").write_text(json.dumps({"commit": "b" * 40}), encoding="utf-8")
            (repo / "CHANGELOG.md").write_text("# Changelog\n\n## 0.9.0\n", encoding="utf-8")
            (repo / "LICENSE").write_text("GPL", encoding="utf-8")
            subprocess.run(["git", "init", "-q"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.email", "t@example.com"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.name", "Test"], cwd=repo, check=True)
            subprocess.run(["git", "add", "app.json", "sdk.json", "CHANGELOG.md", "LICENSE"], cwd=repo, check=True)
            subprocess.run(["git", "commit", "-q", "-m", "init"], cwd=repo, check=True)
            (repo / "build").mkdir(exist_ok=True)
            clean_build = tmp_path / "clean_build"
            (clean_build / ".im-parts").mkdir(parents=True)
            (clean_build / ".im-parts/targets.txt").write_text("Sudoku\n", encoding="utf-8")
            (clean_build / "Sudoku.exe").write_bytes(b"fresh-clean-exe")
            (sdk / "tools").mkdir(parents=True)
            (sdk / "tools/check_imports.py").write_text("import sys; sys.exit(0)\n", encoding="utf-8")
            (sdk / "parts.json").write_text("{}", encoding="utf-8")
            out_dir = tmp_path / "out"
            with (
                mock.patch.object(package, "refuse_dirty"),
                mock.patch.object(package, "build_clean_clone", return_value=(repo, sdk, clean_build)),
                mock.patch.object(package, "check_notices", return_value={}),
            ):
                package.package_release(repo_dir=repo, sdk_dir=sdk, out_dir=out_dir)
            import zipfile

            with zipfile.ZipFile(out_dir / "Sudoku-0.9.0-windows-x64.zip", "r") as zf:
                self.assertEqual(zf.read("Sudoku/Sudoku.exe"), b"fresh-clean-exe")

            # Renamed test executable inside build_dir is refused by assemble_entries().
            (clean_build / "Sudoku.exe").write_bytes(b"prefix im_test_build_marker suffix")
            with self.assertRaises(package.PackageError):
                package.assemble_entries(repo, sdk, clean_build, "a" * 40, "b" * 40)

            # NOT_SHIPPED test executable renamed to Sudoku.exe is refused too.
            (clean_build / "planted.exe").write_bytes(b"same-bytes-planted")
            (clean_build / "Sudoku.exe").write_bytes(b"same-bytes-planted")
            (clean_build / ".im-parts/not-shipped.txt").write_text("planted.exe\n", encoding="utf-8")
            with self.assertRaises(package.PackageError):
                package.assemble_entries(repo, sdk, clean_build, "a" * 40, "b" * 40)

            # Failed check_imports.py refuses packaging through assemble_entries().
            (clean_build / "Sudoku.exe").write_bytes(b"bad-imports-exe")
            (sdk / "tools/check_imports.py").write_text(
                "import sys; sys.stderr.write('forbidden import'); sys.exit(1)\n", encoding="utf-8"
            )
            with self.assertRaises(package.PackageError) as ctx:
                package.assemble_entries(repo, sdk, clean_build, "a" * 40, "b" * 40)
            self.assertIn("import check failed", str(ctx.exception))

        if (BUILD_DIR / "Sudoku.exe").is_file() and (BUILD_DIR / ".im-parts/targets.txt").is_file():
            package.verify_imports(BUILD_DIR / "Sudoku.exe", self._sdk_dir(), BUILD_DIR)

    def test_clean_windows_uses_native_sendinput(self):
        ps1 = (ROOT / "tests/clean_windows.ps1").read_text(encoding="utf-8")
        self.assertIn("SendInput", ps1)
        self.assertIn("NativeClick", ps1)
        self.assertIn("NativeKey", ps1)
        self.assertNotIn("PostMessageW($hwnd, 0x0201", ps1)
        self.assertNotIn("PostMessageW($hwnd, 0x0100", ps1)

    def test_deterministic_zip_and_atomic_publish_rollback(self):
        entries = {"Sudoku/a.txt": b"alpha", "Sudoku/Sudoku.exe": b"bin"}
        with tempfile.TemporaryDirectory() as tmp:
            z1 = Path(tmp) / "one.zip"
            z2 = Path(tmp) / "two.zip"
            package.make_deterministic_zip(entries, z1)
            package.make_deterministic_zip(entries, z2)
            self.assertEqual(z1.read_bytes(), z2.read_bytes())

            release = Path(tmp) / "release"
            good_bytes = z1.read_bytes()
            good_sha = f"{package.sha256_bytes(good_bytes)}  Sudoku.zip\n"
            package.publish_pair(release, "Sudoku.zip", good_bytes, good_sha, entries)
            self.assertEqual((release / "Sudoku.zip").read_bytes(), good_bytes)

            # Corrupt checksum leaves the old pair untouched.
            with self.assertRaises(package.PackageError):
                package.publish_pair(release, "Sudoku.zip", b"bad", "0" * 64 + "  Sudoku.zip\n", entries)
            self.assertEqual((release / "Sudoku.zip").read_bytes(), good_bytes)
            self.assertEqual((release / "Sudoku.zip.sha256").read_text(encoding="utf-8"), good_sha)

            # Simulated short checksum write leaves the old pair untouched.
            real_write_fsync = package._write_and_fsync

            def short_sha_write(path, data):
                if path.name.endswith(".sha256"):
                    real_write_fsync(path, data[:10])
                else:
                    real_write_fsync(path, data)

            with mock.patch.object(package, "_write_and_fsync", side_effect=short_sha_write):
                with self.assertRaises(package.PackageError) as ctx:
                    package.publish_pair(release, "Sudoku.zip", good_bytes, good_sha, entries)
            self.assertIn("sidecar", str(ctx.exception))
            self.assertEqual((release / "Sudoku.zip").read_bytes(), good_bytes)

            # Unrelated file in --out-dir is refused and left untouched.
            unrelated = release / "notes.txt"
            unrelated.write_text("keep me", encoding="utf-8")
            with self.assertRaises(package.PackageError) as ctx:
                package.publish_pair(release, "Sudoku.zip", good_bytes, good_sha, entries)
            self.assertIn("unrelated files", str(ctx.exception))
            self.assertEqual(unrelated.read_text(encoding="utf-8"), "keep me")
            unrelated.unlink()

            # Held/failing exchange leaves the old pair untouched and next run succeeds.
            with mock.patch.object(package, "_exchange_dir", side_effect=PermissionError("busy")):
                with self.assertRaises(PermissionError):
                    package.publish_pair(release, "Sudoku.zip", good_bytes, good_sha, entries)
            self.assertEqual((release / "Sudoku.zip").read_bytes(), good_bytes)

            # Interrupted Windows backup swap recovers cleanly on next publish_pair / check.
            backup = release.with_name(f".{release.name}.old")
            release.rename(backup)
            self.assertFalse(release.exists())
            package.recover_interrupted_publish(release)
            self.assertTrue(release.exists())
            self.assertEqual((release / "Sudoku.zip").read_bytes(), good_bytes)

            # Simulated write failure (e.g. full disk) leaves the old pair untouched.
            with mock.patch.object(package, "_write_and_fsync", side_effect=OSError("No space left")):
                with self.assertRaises(OSError):
                    package.publish_pair(release, "Sudoku.zip", good_bytes, good_sha, entries)
            self.assertEqual((release / "Sudoku.zip").read_bytes(), good_bytes)

    def test_record_refuses_wrong_program_sha256(self):
        with tempfile.TemporaryDirectory() as tmp:
            release = Path(tmp) / "release"
            release.mkdir()
            entries = {"Sudoku/Sudoku.exe": b"real"}
            zip_path = release / "Sudoku-0.9.0-windows-x64.zip"
            package.make_deterministic_zip(entries, zip_path)
            bad = {"program_sha256": "f" * 64, "commit": "a" * 40}
            p_soak = Path(tmp) / "soak.json"
            p_meas = Path(tmp) / "meas.json"
            p_clean = Path(tmp) / "clean.json"
            for p in (p_soak, p_meas, p_clean):
                p.write_text(json.dumps(bad), encoding="utf-8")
            with self.assertRaises(package.PackageError) as ctx:
                package.record_release(p_soak, p_meas, p_clean, repo_dir=ROOT, out_dir=release)
            self.assertIn("not archived", str(ctx.exception))

    def test_record_writes_top_level_machine_and_performance_table(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp) / "repo"
            (repo / "docs").mkdir(parents=True)
            (repo / "app.json").write_text(json.dumps({"name": "Sudoku", "version": "0.9.0"}), encoding="utf-8")
            (repo / "sdk.json").write_text(json.dumps({"commit": "b" * 40}), encoding="utf-8")
            (repo / "docs/performance.md").write_text("# Speed\n\nIntro.\n\n## Release record\n\nOld.\n", encoding="utf-8")
            release = Path(tmp) / "release"
            release.mkdir()
            exe_bytes = b"release-exe"
            zip_path = release / "Sudoku-0.9.0-windows-x64.zip"
            package.make_deterministic_zip({"Sudoku/Sudoku.exe": exe_bytes}, zip_path)
            exe_sha = package.sha256_bytes(exe_bytes)
            src_commit = "c" * 40
            soak_base = {
                "private bytes": 15000000,
                "kernel handles": 420,
                "GDI objects": 45,
                "USER objects": 55,
                "frame_p10_ms": 10.0,
                "frame_p95_ms": 15.0,
            }
            soak_final = {
                "private bytes": 15100000,
                "kernel handles": 421,
                "GDI objects": 45,
                "USER objects": 55,
                "frame_p10_ms": 10.1,
                "frame_p95_ms": 15.2,
            }
            soak_doc = {
                "program_sha256": exe_sha,
                "commit": src_commit,
                "seed": 20261226,
                "minutes": 20,
                "frames": 1000,
                "saves": 100,
                "restarts": 10,
                "min_ops_enforced": True,
                "operations": {op: 10 for op in soak.OPERATIONS},
                "looks": [soak_base] * 14 + [soak_final],
                "baseline": soak_base,
                "final": soak_final,
            }
            measure_doc = {
                "program_sha256": exe_sha,
                "commit": src_commit,
                "windows": "Windows 11, build 26300.10253",
                "processor": "Test CPU @ 4.00GHz",
                "memory_gb": 63.8,
                "command": "tools/measure.py --archive --json out.json",
                "starts": [90.0] * 18 + [120.5, 140.0],
                "pages": [300.0] * 18 + [410.2, 450.0],
                "new": {
                    "100%": {"private bytes": 12000000, "private working set": 8800000},
                    "300%": {"private bytes": 26800000, "private working set": 23000000},
                    "processor seconds at rest": 0.0,
                },
                "kept": {
                    "100%": {"private bytes": 12100000, "private working set": 8900000},
                    "300%": {"private bytes": 26900000, "private working set": 23100000},
                    "processor seconds at rest": 0.0,
                },
            }
            clean_doc = {
                "program_sha256": exe_sha,
                "archive_sha256": package.sha256_file(zip_path),
                "modules": ["C:\\Sudoku\\Sudoku.exe", "C:\\Windows\\System32\\ntdll.dll"],
                "readonly_ok": True,
                "persistence_ok": True,
                "kept_path": r"%LOCALAPPDATA%\Sudoku\puzzle.sdk",
                "unexpected": [],
            }
            p_soak = Path(tmp) / "soak.json"
            p_meas = Path(tmp) / "meas.json"
            p_clean = Path(tmp) / "clean.json"
            p_soak.write_text(json.dumps(soak_doc), encoding="utf-8")
            p_meas.write_text(json.dumps(measure_doc), encoding="utf-8")
            p_clean.write_text(json.dumps(clean_doc), encoding="utf-8")

            # Wrong archive_sha256 in clean JSON is refused.
            bad_clean = Path(tmp) / "bad_clean.json"
            bad_clean.write_text(json.dumps({**clean_doc, "archive_sha256": "0" * 64}), encoding="utf-8")
            with self.assertRaises(package.PackageError) as ctx:
                package.record_release(p_soak, p_meas, bad_clean, repo_dir=repo, out_dir=release)
            self.assertIn("clean result is for archive", str(ctx.exception))

            # Abbreviated/failed soak JSON is refused.
            bad_soak = Path(tmp) / "bad_soak.json"
            bad_soak.write_text(json.dumps({**soak_doc, "minutes": 3}), encoding="utf-8")
            with self.assertRaises(package.PackageError) as ctx:
                package.record_release(bad_soak, p_meas, p_clean, repo_dir=repo, out_dir=release)
            self.assertIn("minutes", str(ctx.exception))

            # Missing kept_path in clean evidence is refused (no silent default).
            no_kept_clean = Path(tmp) / "no_kept_clean.json"
            no_kept_clean.write_text(
                json.dumps({k: v for k, v in clean_doc.items() if k != "kept_path"}),
                encoding="utf-8",
            )
            with self.assertRaises(package.PackageError) as ctx:
                package.record_release(p_soak, p_meas, no_kept_clean, repo_dir=repo, out_dir=release)
            self.assertIn("kept_path", str(ctx.exception))

            package.record_release(p_soak, p_meas, p_clean, repo_dir=repo, out_dir=release)

            rec_text = (repo / "docs/releases/0.9.0.md").read_text(encoding="utf-8")
            perf_before = (repo / "docs/performance.md").read_text(encoding="utf-8")
            self.assertEqual(perf_before, "# Speed\n\nIntro.\n\n## Release record\n\nOld.\n")
            package.update_performance_doc(repo_dir=repo)
            perf_text = (repo / "docs/performance.md").read_text(encoding="utf-8")
            for expected in (
                src_commit,
                "120.5 ms",
                "410.2 ms",
                "8.80",
                "23.10",
                "15100000",
                "releases/0.9.0.md",
            ):
                self.assertIn(expected, perf_text)
            self.assertNotIn("\u2014", perf_text)
            self.assertNotIn("\u2013", perf_text)
            for line in perf_text.splitlines():
                if line.startswith("|"):
                    self.assertLessEqual(len(line), 120, line)
            self.assertNotIn("unknown", rec_text.lower())
            self.assertIn(src_commit, rec_text)
            self.assertIn("Windows 11, build 26300.10253", rec_text)
            self.assertIn("Test CPU @ 4.00GHz", rec_text)
            self.assertIn("63.8 GB RAM", rec_text)
            self.assertIn("tools/measure.py --archive --json out.json", rec_text)
            self.assertIn("120.5 ms", rec_text)
            self.assertIn("410.2 ms", rec_text)
            self.assertIn("8.80", rec_text)
            self.assertIn("23.10", rec_text)
            self.assertIn(r"- Kept puzzle path: `%LOCALAPPDATA%\Sudoku\puzzle.sdk`", rec_text)
            self.assertNotIn("\u2014", rec_text)
            self.assertNotIn("\u2013", rec_text)
            for line in rec_text.splitlines():
                if line.startswith("|"):
                    self.assertLessEqual(len(line), 120, line)

    def test_refuse_dirty_and_check_release_tampering(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp) / "repo"
            repo.mkdir()
            subprocess.run(["git", "init", "-q"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.email", "t@example.com"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.name", "Test"], cwd=repo, check=True)
            (repo / "app.json").write_text(json.dumps({"name": "Sudoku", "version": "0.9.0"}), encoding="utf-8")
            subprocess.run(["git", "add", "app.json"], cwd=repo, check=True)
            subprocess.run(["git", "commit", "-q", "-m", "init"], cwd=repo, check=True)
            sha = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=repo, text=True).strip()
            package.refuse_dirty(repo)
            (repo / "app.json").write_text(json.dumps({"name": "Sudoku", "version": "0.9.1"}), encoding="utf-8")
            with self.assertRaises(package.PackageError):
                package.refuse_dirty(repo)
            subprocess.run(["git", "checkout", "--", "app.json"], cwd=repo, check=True)

            # Check release tampering: mismatched .sha256, mismatched archive bytes, and stale commit.
            release = Path(tmp) / "release"
            release.mkdir()
            zip_name = "Sudoku-0.9.0-windows-x64.zip"
            zip_path = release / zip_name
            package.make_deterministic_zip({"Sudoku/Sudoku.exe": b"real", "Sudoku/SOURCE.txt": b""}, zip_path)
            good_zip_sha = package.sha256_file(zip_path)
            good_exe_sha = package.sha256_bytes(b"real")
            rec = repo / "docs/releases/0.9.0.md"
            rec.parent.mkdir(parents=True)
            rec.write_text(
                "\n".join(
                    [
                        "# Release 0.9.0",
                        f"- Source commit: `{sha}`",
                        f"- SDK commit: `{'b' * 40}`",
                        f"- Archive: `{zip_name}`",
                        f"- Archive SHA-256: `{good_zip_sha}`",
                        f"- Program SHA-256: `{good_exe_sha}`",
                        r"- Kept puzzle path: `%LOCALAPPDATA%\Sudoku\puzzle.sdk`",
                    ]
                ),
                encoding="utf-8",
            )
            (release / f"{zip_name}.sha256").write_text(f"{'0' * 64}  {zip_name}\n", encoding="utf-8")
            with self.assertRaises(package.PackageError):
                package.check_release(repo_dir=repo, out_dir=release)

            (release / f"{zip_name}.sha256").write_text(f"{good_zip_sha}  {zip_name}\n", encoding="utf-8")
            (repo / "src").mkdir()
            (repo / "src/a.c").write_text("int x;\n", encoding="utf-8")
            subprocess.run(["git", "add", "src/a.c"], cwd=repo, check=True)
            subprocess.run(["git", "commit", "-q", "-m", "change"], cwd=repo, check=True)
            with self.assertRaises(package.PackageError) as ctx:
                package.check_release(repo_dir=repo, out_dir=release)
            self.assertIn("changed since", str(ctx.exception))

    def test_download_tarball_verifies_commit_and_rejects_mismatch(self):
        import tarfile

        def make_tar(dir_name, pax_comment=None):
            buf = io.BytesIO()
            with tarfile.open(
                fileobj=buf,
                mode="w:gz",
                format=tarfile.PAX_FORMAT,
                pax_headers={"comment": pax_comment} if pax_comment else None,
            ) as tf:
                data = b"hello"
                info = tarfile.TarInfo(f"{dir_name}/file.txt")
                info.size = len(data)
                tf.addfile(info, io.BytesIO(data))
            return buf.getvalue()

        class FakeResp:
            def __init__(self, blob):
                self._blob = blob

            def read(self):
                return self._blob

            def __enter__(self):
                return self

            def __exit__(self, *args):
                return False

        good_sha = "a" * 40
        bad_sha = "b" * 40
        with tempfile.TemporaryDirectory() as tmp:
            blob = make_tar(f"Sudoku-{good_sha}", pax_comment=good_sha)
            with mock.patch("urllib.request.urlopen", return_value=FakeResp(blob)):
                out = package._download_tarball(
                    "https://example.invalid/a.tar.gz", Path(tmp) / "ok", expected_commit=good_sha
                )
            self.assertTrue(out.name.endswith(good_sha))

            blob_bad_dir = make_tar(f"Sudoku-{bad_sha}", pax_comment=good_sha)
            with mock.patch("urllib.request.urlopen", return_value=FakeResp(blob_bad_dir)):
                with self.assertRaises(package.PackageError) as ctx:
                    package._download_tarball(
                        "https://example.invalid/b.tar.gz",
                        Path(tmp) / "bad_dir",
                        expected_commit=good_sha,
                    )
            self.assertIn("directory", str(ctx.exception))

            blob_bad_pax = make_tar(f"Sudoku-{good_sha}", pax_comment=bad_sha)
            with mock.patch("urllib.request.urlopen", return_value=FakeResp(blob_bad_pax)):
                with self.assertRaises(package.PackageError) as ctx:
                    package._download_tarball(
                        "https://example.invalid/c.tar.gz",
                        Path(tmp) / "bad_pax",
                        expected_commit=good_sha,
                    )
            self.assertIn("source archive commit", str(ctx.exception))

    def test_source_txt_uses_any_sdk_and_check_refuses_tampered_rebuild(self):
        src_sha = "a" * 40
        sdk_sha = "b" * 40
        exe_bytes = b"good-exe"
        exe_sha = package.sha256_bytes(exe_bytes)
        source_txt = package.render_source_txt("0.9.0", src_sha, sdk_sha, exe_sha)
        self.assertIn("python3 ../SDK/tools/app_build.py . --no-test --any-sdk", source_txt)

        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp) / "repo"
            repo.mkdir()
            subprocess.run(["git", "init", "-q"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.email", "t@example.com"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.name", "Test"], cwd=repo, check=True)
            (repo / "app.json").write_text(json.dumps({"name": "Sudoku", "version": "0.9.0"}), encoding="utf-8")
            subprocess.run(["git", "add", "app.json"], cwd=repo, check=True)
            subprocess.run(["git", "commit", "-q", "-m", "init"], cwd=repo, check=True)
            head_sha = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=repo, text=True).strip()

            release = Path(tmp) / "release"
            release.mkdir()
            zip_name = "Sudoku-0.9.0-windows-x64.zip"
            zip_path = release / zip_name
            good_source_txt = package.render_source_txt("0.9.0", head_sha, sdk_sha, exe_sha)
            good_readme_txt = package.render_readme_txt("0.9.0", ROOT)
            package.make_deterministic_zip(
                {
                    "Sudoku/Sudoku.exe": exe_bytes,
                    "Sudoku/SOURCE.txt": good_source_txt.encode("utf-8"),
                    "Sudoku/README.txt": good_readme_txt.encode("utf-8"),
                },
                zip_path,
            )
            good_zip_sha = package.sha256_file(zip_path)
            (release / f"{zip_name}.sha256").write_text(f"{good_zip_sha}  {zip_name}\n", encoding="utf-8")
            rec = repo / "docs/releases/0.9.0.md"
            rec.parent.mkdir(parents=True)
            rec.write_text(
                "\n".join(
                    [
                        "# Release 0.9.0",
                        f"- Source commit: `{head_sha}`",
                        f"- SDK commit: `{sdk_sha}`",
                        f"- Archive: `{zip_name}`",
                        f"- Archive SHA-256: `{good_zip_sha}`",
                        f"- Program SHA-256: `{exe_sha}`",
                        r"- Kept puzzle path: `%LOCALAPPDATA%\Sudoku\puzzle.sdk`",
                    ]
                ),
                encoding="utf-8",
            )

            host = "windows" if os.name == "nt" else "linux"

            def fake_dl(url, dest_dir, expected_commit=None):
                d = Path(dest_dir) / f"repo-{expected_commit}"
                d.mkdir(parents=True)
                return d

            real_run = subprocess.run

            def fake_run(cmd, *args, **kwargs):
                if isinstance(cmd, list) and "../SDK/tools/app_build.py" in cmd:
                    self.assertIn("--any-sdk", cmd)
                    built = Path(kwargs["cwd"]) / "build" / host
                    built.mkdir(parents=True, exist_ok=True)
                    (built / "Sudoku.exe").write_bytes(b"good-exf")
                    return subprocess.CompletedProcess(cmd, 0)
                return real_run(cmd, *args, **kwargs)

            with (
                mock.patch.object(package, "_download_tarball", side_effect=fake_dl),
                mock.patch.object(package.subprocess, "run", side_effect=fake_run),
            ):
                with self.assertRaises(package.PackageError) as ctx:
                    package.check_release(repo_dir=repo, out_dir=release)
            self.assertIn("rebuilt program from anonymous source", str(ctx.exception))

            # Uncommitted release-input change escapes HEAD diff unless status is checked too.
            (repo / "src").mkdir()
            (repo / "src/dirty.c").write_text("int d;\n", encoding="utf-8")
            with self.assertRaises(package.PackageError) as ctx:
                package.check_release(repo_dir=repo, out_dir=release)
            self.assertIn("src/dirty.c", str(ctx.exception))

    def test_collect_deps_refuses_unowned_arbitrary_extension(self):
        with tempfile.TemporaryDirectory() as tmp:
            sdk = Path(tmp) / "sdk"
            repo = Path(tmp) / "repo"
            build = Path(tmp) / "build"
            for d in (sdk, repo, build):
                d.mkdir()
            fake_out = "\n".join(
                [
                    "CMakeFiles/Sudoku.dir/src/main.c.obj: #deps 4, deps mtime 1 (VALID)",
                    f"    {repo / 'assets/fonts/SeleniumUI-Regular.ttf'}",
                    f"    {repo / 'identity/icon-64.png'}",
                    f"    {repo / 'vendor/secret.bin'}",
                ]
            )
            fake_res = subprocess.CompletedProcess(["ninja"], 0, stdout=fake_out, stderr="")
            with (
                mock.patch.object(package.shutil, "which", return_value="ninja"),
                mock.patch.object(package.subprocess, "run", return_value=fake_res),
            ):
                deps = package._collect_sudoku_deps(build, repo, sdk)
            self.assertIn("vendor/secret.bin", deps)
            self.assertIsNone(package._owner_for_source("vendor/secret.bin", sdk, repo))

    def test_read_sdk_commit_at_uses_target_commit(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp) / "repo"
            repo.mkdir()
            subprocess.run(["git", "init", "-q"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.email", "t@example.com"], cwd=repo, check=True)
            subprocess.run(["git", "config", "user.name", "Test"], cwd=repo, check=True)
            old_sdk = "1" * 40
            new_sdk = "2" * 40
            (repo / "sdk.json").write_text(json.dumps({"commit": old_sdk}), encoding="utf-8")
            subprocess.run(["git", "add", "sdk.json"], cwd=repo, check=True)
            subprocess.run(["git", "commit", "-q", "-m", "old"], cwd=repo, check=True)
            old_head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=repo, text=True).strip()
            (repo / "sdk.json").write_text(json.dumps({"commit": new_sdk}), encoding="utf-8")
            subprocess.run(["git", "add", "sdk.json"], cwd=repo, check=True)
            subprocess.run(["git", "commit", "-q", "-m", "new"], cwd=repo, check=True)
            self.assertEqual(package.read_sdk_commit_at(repo, old_head), old_sdk)
            self.assertEqual(package.read_sdk_commit(repo), new_sdk)


class SoakLogic(unittest.TestCase):
    def _base(self):
        return {
            "private bytes": 12_000_000,
            "kernel handles": 100,
            "GDI objects": 20,
            "USER objects": 20,
            "frame_p10_ms": 10.0,
            "frame_p95_ms": 20.0,
        }

    def test_judge_passes_healthy_and_flags_each_fault_alone(self):
        ok = {"baseline": self._base(), "final": self._base()}
        self.assertEqual(soak.judge(ok), [])

        mem = {"baseline": self._base(), "final": {**self._base(), "private bytes": 13_000_000}}
        self.assertEqual(len(soak.judge(mem)), 1)
        self.assertIn("private bytes", soak.judge(mem)[0])

        hdl = {"baseline": self._base(), "final": {**self._base(), "kernel handles": 110}}
        self.assertEqual(len(soak.judge(hdl)), 1)
        self.assertIn("kernel handles", soak.judge(hdl)[0])

        p10 = {"baseline": self._base(), "final": {**self._base(), "frame_p10_ms": 12.0}}
        self.assertEqual(len(soak.judge(p10)), 1)
        self.assertIn("p10", soak.judge(p10)[0])

        p95 = {"baseline": self._base(), "final": {**self._base(), "frame_p95_ms": 60.0}}
        self.assertEqual(len(soak.judge(p95)), 1)
        self.assertIn("p95", soak.judge(p95)[0])

        # Intermediate look exceeding 50 ms p95 must fail even when final look recovers.
        mid_p95 = {
            "baseline": self._base(),
            "final": self._base(),
            "looks": [
                {**self._base(), "elapsed_s": 60.0},
                {**self._base(), "elapsed_s": 120.0, "frame_p95_ms": 80.0},
                {**self._base(), "elapsed_s": 180.0},
            ],
        }
        wrong_mid = soak.judge(mid_p95)
        self.assertEqual(len(wrong_mid), 1)
        self.assertIn("80.0 ms", wrong_mid[0])
        self.assertIn("t=120.0s", wrong_mid[0])

    def test_disabled_menu_ops_do_not_increment_and_wheel_verifies_scroll(self):
        import random

        class StubApp:
            def __init__(self):
                self.did = []
                self.scroll_y = 100
                self.ignore_wheel = False
                self.cur_size = soak.CANONICAL_SIZE

            def send(self, msg):
                pass

            def wait(self, pred, msg, timeout):
                if not pred():
                    raise RuntimeError(msg)

            def names(self):
                return {
                    "Notes": True,
                    "Undo": False,
                    "More": True,
                    "Settings": True,
                    "Fill in all notes": False,
                    "Start this puzzle again": False,
                    "Row 1, column 1, empty": True,
                }

            def do(self, cmd):
                self.did.append(cmd)

            def size(self, w, h):
                self.cur_size = (w, h)

            def page(self):
                return self.cur_size

            def ask(self, cmd):
                if cmd.startswith("box "):
                    return f"10 {self.scroll_y} 50 {self.scroll_y + 40}"
                return ""

            def wheel(self, n):
                if not self.ignore_wheel:
                    self.scroll_y += n * 20

            def repaint(self):
                pass

        app = StubApp()
        counters = {op: 0 for op in soak.OPERATIONS}
        self.assertFalse(soak._run_op(app, "fill_notes", random.Random(0), counters))
        self.assertEqual(counters["fill_notes"], 0)
        self.assertFalse(soak._run_op(app, "start_again", random.Random(0), counters))
        self.assertEqual(counters["start_again"], 0)
        self.assertTrue(soak._run_op(app, "wheel", random.Random(0), counters))
        self.assertEqual(counters["wheel"], 1)
        app.ignore_wheel = True
        with self.assertRaises(RuntimeError) as ctx:
            soak._run_op(app, "wheel", random.Random(0), counters)
        self.assertIn("wheel did not scroll", str(ctx.exception))

    def test_save_error_and_board_snapshot(self):
        with self.assertRaises(RuntimeError):
            soak.check_no_save_error(["Your last changes are not saved yet."])
        snap = soak.board_snapshot(["Row 1, column 1, 5, given", "Row 1, column 2, empty"])
        self.assertEqual(snap["givens"], [((1, 1), 5)])
        self.assertEqual(snap["empty"], 1)

    def test_click_cell_scrolls_offscreen_cell_before_clicking(self):
        class FakeApp:
            def __init__(self):
                self.calls = []
                self.scrolled = False

            def ask(self, cmd):
                self.calls.append(cmd)
                if cmd.startswith("where "):
                    return "seen|Row 1, column 1, empty" if self.scrolled else "out of sight|"
                if cmd.startswith("scroll "):
                    self.scrolled = True
                    return "done"
                if cmd.startswith("get "):
                    return "Row 1, column 1, empty||1|-1|-1|1"
                return ""

            def repaint(self):
                self.calls.append("repaint")

            def click(self, name):
                self.calls.append(f"click:{name}")

            def wait(self, pred, msg, timeout):
                if not pred():
                    raise RuntimeError(msg)

        app = FakeApp()
        soak._click_cell(app, "Row 1, column 1, empty")
        self.assertEqual(
            app.calls[:4],
            [
                "where Row 1, column 1, empty",
                "scroll Row 1, column 1, empty",
                "repaint",
                "click:Row 1, column 1, empty",
            ],
        )

    def test_dismiss_overlay_resumes_when_paused_with_disabled_tools(self):
        class PausedApp:
            def __init__(self):
                self.paused = True
                self.done = []

            def names(self):
                if self.paused:
                    return {"Notes": False, "Undo": False, "Resume": True, "Difficulty": False}
                return {"Notes": True, "Undo": True, "Difficulty": True}

            def do(self, cmd):
                self.done.append(cmd)
                if cmd == "invoke Resume":
                    self.paused = False

            def key(self, k):
                self.done.append(f"key:{k}")

        app = PausedApp()
        soak._dismiss_overlay(app)
        self.assertFalse(app.paused)
        self.assertEqual(app.done, ["invoke Resume"])

    def test_wait_quiet_returns_when_processor_stops_advancing(self):
        readings = iter([1.0, 1.2, 1.4, 1.4])

        class BusyThenQuiet:
            def __init__(self):
                self.calls = 0

            def processor(self):
                self.calls += 1
                return next(readings)

        app = BusyThenQuiet()
        soak._wait_quiet(app, timeout_s=5.0)
        self.assertEqual(app.calls, 4)

    def test_ignored_input_fails_by_name(self):
        import random

        class DeafApp:
            def names(self):
                return {"Row 1, column 1, empty": True, "1, 9 left": True, "Undo": False}

            def ask(self, cmd):
                if cmd.startswith("where "):
                    return "seen|Row 1, column 1, empty"
                if cmd.startswith("get "):
                    return "Row 1, column 1, empty||1|-1|-1|1"
                return ""

            def click(self, name):
                pass

            def key(self, k):
                pass

            def wait(self, pred, msg, timeout):
                if not pred():
                    raise RuntimeError(msg)

        counters = {op: 0 for op in soak.OPERATIONS}
        with self.assertRaises(RuntimeError) as ctx:
            soak._run_op(DeafApp(), "digit", random.Random(1), counters)
        self.assertIn("ignored input", str(ctx.exception))

    def test_lost_puzzle_on_restart_fails_by_name(self):
        import types

        class FakeSudoku:
            instances = 0

            def __init__(self, program, client, folder):
                FakeSudoku.instances += 1
                self.run = FakeSudoku.instances
                self.edited = False

            def names(self):
                if self.run == 1:
                    if self.edited:
                        return {
                            "Notes": True,
                            "Row 1, column 1, 5, fixed": True,
                            "Row 1, column 2, 1": True,
                        }
                    return {
                        "Notes": True,
                        "Row 1, column 1, 5, fixed": True,
                        "Row 1, column 2, empty": True,
                    }
                return {
                    "Notes": True,
                    "Row 1, column 1, 7, fixed": True,
                    "Row 1, column 2, empty": True,
                }

            def ask(self, cmd):
                if cmd.startswith("where "):
                    return "seen|Row 1, column 2, empty"
                if cmd.startswith("get "):
                    return "Row 1, column 2, empty||1|-1|-1|1"
                return ""

            def click(self, name):
                pass

            def key(self, k):
                self.edited = True

            def wait(self, pred, msg, timeout):
                if not pred():
                    raise RuntimeError(msg)

            def close(self):
                pass

            def stop(self):
                pass

        fake_drive = types.SimpleNamespace(Sudoku=FakeSudoku)
        with mock.patch.dict(sys.modules, {"drive": fake_drive}):
            with self.assertRaises(RuntimeError) as ctx:
                soak._restart_cycle(Path("Sudoku.exe"), Path("uia.exe"), Path("home"), 0)
        self.assertIn("lost puzzle on restart", str(ctx.exception))

    def test_undo_redo_erase_colour_resize_verify_effects(self):
        import random

        class OpApp:
            def __init__(self):
                self.actions = []
                self.has_undo = False
                self.has_redo = False
                self.filled = True
                self.cur_size = soak.CANONICAL_SIZE
                self.ignore_resize = False

            def names(self):
                cell = (
                    "Row 1, column 2, 4" if self.filled else "Row 1, column 2, empty"
                )
                return {
                    "Row 1, column 1, 5, fixed": True,
                    cell: True,
                    "1, 9 left": True,
                    "Undo": self.has_undo,
                    "Redo": self.has_redo,
                }

            def ask(self, cmd):
                if cmd.startswith("where "):
                    return "seen|" + cmd[6:]
                if cmd.startswith("get "):
                    return cmd[4:] + "||1|-1|-1|1"
                return ""

            def click(self, name):
                self.actions.append(f"click:{name}")

            def key(self, k):
                self.actions.append(f"key:{k}")
                if k == "C":
                    self.has_undo = True
                    self.has_redo = False
                elif k == "delete":
                    self.filled = False
                    self.has_undo = True
                else:
                    self.filled = True

            def do(self, cmd):
                self.actions.append(cmd)
                if cmd == "invoke Undo":
                    self.has_undo = False
                    self.has_redo = True
                elif cmd == "invoke Redo":
                    self.has_undo = True
                    self.has_redo = False

            def size(self, w, h):
                self.actions.append(f"size:{w}x{h}")
                if not self.ignore_resize:
                    self.cur_size = (w, h)

            def page(self):
                return self.cur_size

            def send(self, msg):
                pass

            def repaint(self):
                pass

            def wait(self, pred, msg, timeout):
                if not pred():
                    raise RuntimeError(msg)

        app = OpApp()
        rng = random.Random(2)
        counters = {op: 0 for op in soak.OPERATIONS}

        self.assertTrue(soak._run_op(app, "colour", rng, counters))
        self.assertIn("key:C", app.actions)
        self.assertTrue(soak._run_op(app, "undo", rng, counters))
        self.assertIn("invoke Undo", app.actions)
        self.assertTrue(soak._run_op(app, "redo", rng, counters))
        self.assertIn("invoke Redo", app.actions)

        # Redo with Redo initially disabled and Undo enabled invokes Undo then Redo.
        app.actions.clear()
        self.assertTrue(app.has_undo and not app.has_redo)
        self.assertTrue(soak._run_op(app, "redo", rng, counters))
        self.assertEqual(app.actions, ["invoke Undo", "invoke Redo"])

        app.actions.clear()
        self.assertTrue(soak._run_op(app, "erase", rng, counters))
        self.assertIn("key:delete", app.actions)
        self.assertFalse(app.filled)

        self.assertTrue(soak._run_op(app, "resize", rng, counters))
        app.ignore_resize = True
        with self.assertRaises(RuntimeError) as ctx:
            soak._run_op(app, "resize", rng, counters)
        self.assertIn("resize did not reach", str(ctx.exception))

    def test_median_look_smooths_single_spike_but_catches_leak_and_p95(self):
        def make_look(elapsed_s, priv, p95=15.0):
            return {
                "elapsed_s": elapsed_s,
                "private bytes": priv,
                "kernel handles": 415,
                "GDI objects": 45,
                "USER objects": 52,
                "frame_p10_ms": 10.5,
                "frame_p95_ms": p95,
            }

        base_window = [make_look(300 + i * 60, p) for i, p in enumerate((17_200_000, 17_400_000, 17_300_000, 17_500_000, 17_250_000))]
        final_spike = [make_look(960 + i * 60, p) for i, p in enumerate((17_100_000, 17_300_000, 17_250_000, 17_450_000, 18_200_000))]
        base = soak._median_look(base_window, base_window[0]["elapsed_s"])
        final = soak._median_look(final_spike, final_spike[-1]["elapsed_s"])
        self.assertEqual(base["private bytes"], 17_300_000)
        self.assertEqual(final["private bytes"], 17_300_000)
        self.assertEqual(soak.judge({"baseline": base, "final": final, "looks": base_window + final_spike}), [])

        # Sustained +5% growth across the final 5-look window still fails by private bytes.
        final_leak = [make_look(960 + i * 60, int(17_300_000 * 1.05)) for i in range(5)]
        leak_med = soak._median_look(final_leak, final_leak[-1]["elapsed_s"])
        wrong_leak = soak.judge({"baseline": base, "final": leak_med, "looks": base_window + final_leak})
        self.assertTrue(any("private bytes" in w for w in wrong_leak), wrong_leak)

        # A single slow p95 look still fails even when the 5-look median p95 is under 50 ms.
        final_slow = list(final_spike)
        final_slow[2] = make_look(1080, 17_250_000, p95=62.0)
        slow_med = soak._median_look(final_slow, final_slow[-1]["elapsed_s"])
        self.assertLessEqual(slow_med["frame_p95_ms"], 50.0)
        wrong_slow = soak.judge({"baseline": base, "final": slow_med, "looks": base_window + final_slow})
        self.assertTrue(any("frame time (p95)" in w for w in wrong_slow), wrong_slow)


class CleanWindows(unittest.TestCase):
    @needs_windows
    def test_diff_detects_all_four_planted_mutations(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import clean_windows

        ps_exe = clean_windows.powershell_exe()
        ps_script = native(ROOT / "tests/clean_windows.ps1")
        for kind in (
            "new-file",
            "overwrite-file",
            "remove-file",
            "change-reg",
            "empty-reg-key",
            "ps-value",
            "case-reg",
        ):
            done = subprocess.run(
                [
                    ps_exe,
                    "-NoProfile",
                    "-ExecutionPolicy",
                    "Bypass",
                    "-File",
                    ps_script,
                    "-Plant",
                    kind,
                ],
                stdin=subprocess.DEVNULL,
                capture_output=True,
                text=True,
                timeout=30,
                check=False,
            )
            self.assertEqual(done.returncode, 0, f"{kind}: {done.stderr}")
            self.assertIn("detected:", done.stdout, f"{kind}: {done.stdout}")

    def test_control_filter_never_hides_app_or_startup_entries(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import clean_windows

        self.assertTrue(
            clean_windows._is_forbidden_control_entry(
                r"new:HKEY_CURRENT_USER\Software\Rizonesoft\Sudoku::Mark"
            )
        )
        self.assertTrue(
            clean_windows._is_forbidden_control_entry(
                r"new:HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run\Thing"
            )
        )
        self.assertTrue(
            clean_windows._is_forbidden_control_entry(
                r"new:C:\Users\tester\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup\a.lnk"
            )
        )
        self.assertFalse(
            clean_windows._is_forbidden_control_entry(
                r"new:C:\Users\tester\AppData\Local\Packages\Microsoft.WidgetsPlatformRuntime_8wekyb3d8bbwe\Settings\roaming.lock"
            )
        )

    def test_resolve_expected_digest_rejects_replaced_archive_and_sidecar(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import clean_windows

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "docs/releases").mkdir(parents=True)
            (root / "app.json").write_text(json.dumps({"version": "0.9.0"}), encoding="utf-8")
            trusted = "a" * 64
            replaced = "b" * 64
            (root / "docs/releases/0.9.0.md").write_text(
                f"# Release 0.9.0\n\n- Archive SHA-256: `{trusted}`\n", encoding="utf-8"
            )
            sidecar = root / "Sudoku.zip.sha256"
            sidecar.write_text(f"{replaced}  Sudoku.zip\n", encoding="utf-8")
            with self.assertRaises(ValueError) as ctx:
                clean_windows.resolve_expected_digest(
                    root / "Sudoku.zip", sha256_file=sidecar, root=root
                )
            self.assertIn("does not match release record", str(ctx.exception))
            self.assertEqual(
                clean_windows.resolve_expected_digest(
                    root / "Sudoku.zip", sha256_file=sidecar, allow_unrecorded=True, root=root
                ),
                replaced,
            )

    def test_run_vm_kills_process_tree_on_timeout(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import clean_windows

        fake_proc = mock.Mock()
        fake_proc.pid = 424242
        fake_proc.wait.side_effect = [subprocess.TimeoutExpired(["vm"], 1), 0]
        with tempfile.TemporaryDirectory() as tmp:
            with (
                mock.patch.object(clean_windows, "powershell_exe", return_value="powershell.exe"),
                mock.patch.object(clean_windows, "win_path", return_value="C:\\vm.ps1"),
                mock.patch.object(clean_windows.shutil, "which", return_value=None),
                mock.patch.object(clean_windows.subprocess, "Popen", return_value=fake_proc),
            ):
                if os.name == "nt":
                    with mock.patch.object(clean_windows.subprocess, "run") as mock_run:
                        with self.assertRaises(subprocess.TimeoutExpired):
                            clean_windows._run_vm(
                                Path(tmp), Path(tmp), "", {"name": "vm", "path": "p"}, hard_sec=1
                            )
                    mock_run.assert_called_once()
                    self.assertEqual(mock_run.call_args[0][0][:4], ["taskkill", "/F", "/T", "/PID"])
                else:
                    with mock.patch.object(clean_windows.os, "killpg") as mock_killpg:
                        with self.assertRaises(subprocess.TimeoutExpired):
                            clean_windows._run_vm(
                                Path(tmp), Path(tmp), "", {"name": "vm", "path": "p"}, hard_sec=1
                            )
                    mock_killpg.assert_called_once()

    def test_clean_windows_proves_userassist_via_probe_and_rot13(self):
        ps_text = (ROOT / "tests/clean_windows.ps1").read_text(encoding="utf-8")
        self.assertIn("function ConvertTo-Rot13([string]$Text)", ps_text)
        noise_fn = ps_text.split("function Invoke-NoiseApps", 1)[1].split("# Control mode:", 1)[0]
        self.assertIn("[SudokuWin32]::BringWindowToTop($hwnd)", noise_fn)
        self.assertIn("[SudokuWin32]::SetForegroundWindow($hwnd)", noise_fn)
        self.assertIn("[SudokuWin32]::NativeClick(", noise_fn)
        self.assertIn("[SudokuWin32]::NativeKey([uint16]0x41)", noise_fn)
        self.assertIn('(ConvertTo-Rot13 "probe.exe")', ps_text)
        self.assertIn('(ConvertTo-Rot13 "notepad.exe")', ps_text)
        self.assertIn('(ConvertTo-Rot13 "WindowsNotepad")', ps_text)
        self.assertIn(
            r'$uaControlPattern = "Explorer\\UserAssist\\(\{[^}]+\})\\Count::.*(" + (($uaControlTokens | ForEach-Object { [regex]::Escape($_) }) -join "|") + ")"',
            ps_text,
        )
        self.assertIn("$allowedUserAssist.Contains($regPath)", ps_text)
        ua_block = ps_text.split("$allowedUserAssist =", 1)[1].split("$osNoiseObserved =", 1)[0]
        self.assertIn("${uaPrefix}<KEY>", ua_block)
        self.assertIn("${uaPrefix}${uaSessionRot13}", ua_block)
        self.assertIn("${uaPrefix}${exeRot13}", ua_block)
        self.assertIn("${uaPrefix}${roExeRot13}", ua_block)
        uv_list = ua_block.split("foreach ($uv in @(", 1)[1].split("))", 1)[0]
        self.assertEqual(
            [line.strip().strip(",") for line in uv_list.splitlines() if line.strip()],
            [
                '"${uaPrefix}<KEY>"',
                '"${uaPrefix}${uaSessionRot13}"',
                '"${uaPrefix}${exeRot13}"',
                '"${uaPrefix}${roExeRot13}"',
            ],
        )

    def test_control_filter_normalizes_onedrive_rotating_logs_only(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import clean_windows

        a = r"new:C:\Users\tester\AppData\Local\Microsoft\OneDrive\logs\Common\FileCoAuth-2026-12-26.2106.9012.2.aodl"
        b = r"new:C:\Users\tester\AppData\Local\Microsoft\OneDrive\logs\Common\FileCoAuth-2026-12-26.2110.4321.1.aodl"
        c = r"new:C:\Users\tester\AppData\Local\Microsoft\OneDrive\logs\Common\FileCoAuth-2026-12-26.2106.9012.1.odl"
        d = r"new:C:\Users\tester\AppData\Local\Microsoft\OneDrive\logs\Common\FileCoAuth-2026-12-26.2110.4321.2.odl"
        self.assertEqual(
            clean_windows._normalize_control_entry(a),
            clean_windows._normalize_control_entry(b),
        )
        self.assertEqual(
            clean_windows._normalize_control_entry(c),
            clean_windows._normalize_control_entry(d),
        )
        self.assertNotEqual(
            clean_windows._normalize_control_entry(a),
            clean_windows._normalize_control_entry(c),
        )
        outside = r"new:C:\Users\tester\AppData\Local\Other\FileCoAuth-2026-12-26.2106.9012.2.aodl"
        self.assertEqual(clean_windows._normalize_control_entry(outside), outside.lower())
        for forbidden in (
            r"new:C:\Users\tester\AppData\Local\Microsoft\OneDrive\logs\Common\Sudoku-2026-12-26.2106.9012.1.odl",
            r"new:HKEY_CURRENT_USER\Software\Rizonesoft\Sudoku::Mark",
            r"new:HKEY_CURRENT_USER\Software\Impossible\Thing",
            r"new:HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run\Thing",
            r"new:C:\Users\tester\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup\a.lnk",
        ):
            self.assertTrue(clean_windows._is_forbidden_control_entry(forbidden), forbidden)


if __name__ == "__main__":
    unittest.main()
