"""Tests for version/icon resources, notices, deterministic packaging, soak limits, and clean-VM diffing."""

import io
import json
import os
import re
import subprocess
import sys
import tempfile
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


class Packaging(unittest.TestCase):
    def _sdk_dir(self):
        sdk_commit = package.read_sdk_commit(ROOT)
        cached = Path.home() / f".cache/impossible-sdk/sdk-{sdk_commit}"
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
        text = package.render_readme_txt("0.9.0", ROOT)
        for phrase in (
            "Extract the Sudoku folder",
            "docs/releases/0.9.0.md",
            "publisher is unknown",
            r"%LOCALAPPDATA%\Sudoku\puzzle.sdk",
            "read-only folder",
            "Nothing is sent anywhere",
            "How to remove Sudoku",
            "SOURCE.txt",
            "https://github.com/rizonesoft/Sudoku",
        ):
            self.assertIn(phrase, text)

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

            # Simulated write failure (e.g. full disk) leaves the old pair untouched.
            with mock.patch.object(Path, "write_bytes", side_effect=OSError("No space left")):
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
            (repo / "docs/performance.md").write_text("# Speed\n\nIntro.\n", encoding="utf-8")
            release = Path(tmp) / "release"
            release.mkdir()
            exe_bytes = b"release-exe"
            zip_path = release / "Sudoku-0.9.0-windows-x64.zip"
            package.make_deterministic_zip({"Sudoku/Sudoku.exe": exe_bytes}, zip_path)
            exe_sha = package.sha256_bytes(exe_bytes)
            src_commit = "c" * 40
            soak_doc = {
                "program_sha256": exe_sha,
                "commit": src_commit,
                "seed": 20261226,
                "minutes": 20,
                "frames": 1000,
                "saves": 100,
                "restarts": 10,
                "baseline": {
                    "private bytes": 15000000,
                    "kernel handles": 420,
                    "GDI objects": 45,
                    "USER objects": 55,
                    "frame_p10_ms": 10.0,
                    "frame_p95_ms": 15.0,
                },
                "final": {
                    "private bytes": 15100000,
                    "kernel handles": 421,
                    "GDI objects": 45,
                    "USER objects": 55,
                    "frame_p10_ms": 10.1,
                    "frame_p95_ms": 15.2,
                },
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
                "modules": ["Sudoku.exe", "C:\\Windows\\System32\\ntdll.dll"],
                "readonly_ok": True,
                "persistence_ok": True,
                "unexpected": [],
            }
            p_soak = Path(tmp) / "soak.json"
            p_meas = Path(tmp) / "meas.json"
            p_clean = Path(tmp) / "clean.json"
            p_soak.write_text(json.dumps(soak_doc), encoding="utf-8")
            p_meas.write_text(json.dumps(measure_doc), encoding="utf-8")
            p_clean.write_text(json.dumps(clean_doc), encoding="utf-8")

            package.record_release(p_soak, p_meas, p_clean, repo_dir=repo, out_dir=release)

            rec_text = (repo / "docs/releases/0.9.0.md").read_text(encoding="utf-8")
            perf_text = (repo / "docs/performance.md").read_text(encoding="utf-8")
            for text in (rec_text, perf_text):
                self.assertNotIn("unknown", text.lower())
                self.assertIn(src_commit, text)
                self.assertIn("Windows 11, build 26300.10253", text)
                self.assertIn("Test CPU @ 4.00GHz", text)
                self.assertIn("63.8 GB RAM", text)
                self.assertIn("tools/measure.py --archive --json out.json", text)
                self.assertIn("120.5 ms", text)
                self.assertIn("410.2 ms", text)
                self.assertIn("8.80", text)
                self.assertIn("23.10", text)
                self.assertNotIn("\u2014", text)
                self.assertNotIn("\u2013", text)
            for line in perf_text.splitlines():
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
            package.make_deterministic_zip(
                {"Sudoku/Sudoku.exe": exe_bytes, "Sudoku/SOURCE.txt": good_source_txt.encode("utf-8")},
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


class CleanWindows(unittest.TestCase):
    @needs_windows
    def test_diff_detects_all_four_planted_mutations(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import clean_windows

        ps_exe = clean_windows.powershell_exe()
        ps_script = native(ROOT / "tests/clean_windows.ps1")
        for kind in ("new-file", "overwrite-file", "remove-file", "change-reg"):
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


if __name__ == "__main__":
    unittest.main()
