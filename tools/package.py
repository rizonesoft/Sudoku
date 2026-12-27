#!/usr/bin/env python3
"""Build, verify notices for, record, and check the deterministic Sudoku release archive.

    python3 tools/package.py [--commit HEAD] [--out-dir build/release]
    python3 tools/package.py --record --soak FILE --measure FILE --clean FILE
    python3 tools/package.py --check [--out-dir build/release]
"""

import argparse
import ctypes
import hashlib
import io
import json
import os
import posixpath
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPO_URL = "https://github.com/rizonesoft/Sudoku"
SDK_URL = "https://github.com/rizonesoft/ImpossibleSDK"
ZIP_TIME = (2020, 1, 1, 0, 0, 0)
WORK_DIR_NAME = ".release-at-work"
TEST_MARKERS = (b"im_test_build_marker", b"im_file_test_marker")
# Paths that may change after the release source commit without invalidating the archive.
POST_RELEASE_PREFIXES = (
    "docs/releases/",
    "docs/performance.md",
    "docs/reviews/",
    "docs/phase-runs/",
    "todo/",
)
BUILD_CMD = "python3 ../SDK/tools/app_build.py . --no-test --any-sdk"
DOC_CHANGELOG_RE = re.compile(r"^##\s+(\d+\.\d+\.\d+)\b", re.MULTILINE)
README_KEPT_RE = re.compile(r"%LOCALAPPDATA%\\[^\s]+puzzle\.sdk")


def verify_archive_readme(zip_path, version, expected_kept_path):
    """Read Sudoku/README.txt directly out of zip_path and verify required sections and kept path."""
    with zipfile.ZipFile(zip_path, "r") as zf:
        try:
            text = zf.read("Sudoku/README.txt").decode("utf-8")
        except KeyError as err:
            raise PackageError(f"{zip_path} is missing Sudoku/README.txt") from err
    required = (
        "Extract the Sudoku folder",
        f"docs/releases/{version}.md",
        "publisher is unknown",
        "read-only folder",
        "Nothing is sent anywhere",
        "How to remove Sudoku",
        "SOURCE.txt",
        REPO_URL,
    )
    for phrase in required:
        if phrase not in text:
            raise PackageError(f"Sudoku/README.txt in {zip_path} is missing required text: {phrase!r}")
    match = README_KEPT_RE.search(text)
    if not match:
        raise PackageError(f"Sudoku/README.txt in {zip_path} is missing kept puzzle path")
    if match.group(0) != expected_kept_path:
        raise PackageError(
            f"Sudoku/README.txt kept puzzle path {match.group(0)!r} does not match {expected_kept_path!r}"
        )
    return text


class PackageError(Exception):
    """Raised whenever packaging, notice checking, recording, or verification fails."""


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def sha256_file(path):
    return sha256_bytes(Path(path).read_bytes())


def read_app_json(repo_dir):
    path = Path(repo_dir) / "app.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    version = data.get("version")
    name = data.get("name")
    if not version or not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise PackageError(f"invalid version in {path}: {version!r}")
    if not name:
        raise PackageError(f"missing name in {path}")
    return name, version


def read_sdk_commit(repo_dir):
    path = Path(repo_dir) / "sdk.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    commit = data.get("commit", "")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise PackageError(f"invalid SDK commit in {path}: {commit!r}")
    return commit


def read_sdk_commit_at(repo_dir, commit):
    res = subprocess.run(
        ["git", "show", f"{commit}:sdk.json"],
        cwd=repo_dir,
        capture_output=True,
        text=True,
        check=True,
    )
    data = json.loads(res.stdout)
    sdk_commit = data.get("commit", "")
    if not re.fullmatch(r"[0-9a-f]{40}", sdk_commit):
        raise PackageError(f"invalid SDK commit in {commit}:sdk.json: {sdk_commit!r}")
    return sdk_commit


def check_changelog_version(repo_dir, version):
    path = Path(repo_dir) / "CHANGELOG.md"
    if not path.is_file():
        raise PackageError("CHANGELOG.md is missing")
    text = path.read_text(encoding="utf-8")
    match = DOC_CHANGELOG_RE.search(text)
    if not match:
        raise PackageError("CHANGELOG.md has no ## X.Y.Z heading")
    if match.group(1) != version:
        raise PackageError(
            f"CHANGELOG.md version {match.group(1)} does not match app.json version {version}"
        )
    return text


def refuse_dirty(repo_dir):
    res = subprocess.run(
        ["git", "status", "--porcelain"],
        cwd=repo_dir,
        capture_output=True,
        text=True,
        check=True,
    )
    if res.stdout.strip():
        raise PackageError(f"repository is dirty:\n{res.stdout.strip()}")


def refuse_test_build(exe_path, build_dir=None):
    exe_path = Path(exe_path)
    data = exe_path.read_bytes()
    for marker in TEST_MARKERS:
        if marker in data:
            raise PackageError(f"{exe_path} is a test build (contains {marker.decode()})")
    if build_dir is not None:
        bdir = Path(build_dir)
        not_shipped = bdir / ".im-parts/not-shipped.txt"
        if not_shipped.is_file():
            banned = set(not_shipped.read_text(encoding="utf-8").split())
            if exe_path.name in banned:
                raise PackageError(f"{exe_path} is listed as NOT_SHIPPED")
            exe_sha = sha256_bytes(data)
            for name in sorted(banned):
                candidate = bdir / name
                if candidate.is_file() and candidate.resolve() != exe_path.resolve():
                    if sha256_file(candidate) == exe_sha:
                        raise PackageError(
                            f"{exe_path} matches NOT_SHIPPED test build {name}"
                        )
        said = bdir / "Sudoku.sha256"
        if said.is_file():
            raw = said.read_text(encoding="utf-8").strip()
            match = re.fullmatch(r"([0-9a-f]{64})  Sudoku\.exe", raw)
            if not match or sha256_bytes(data) != match.group(1):
                raise PackageError(f"{exe_path} does not match {said}")


def parse_map_inputs(map_path):
    """Return sorted unique object/member basenames linked into Sudoku.exe from lld-link's map."""
    text = Path(map_path).read_text(encoding="utf-8", errors="replace")
    found = set()
    for match in re.finditer(r"^\s*[0-9a-f]+\s+[0-9a-f]+\s+\d+\s+([^\s:]+):\(", text, re.M):
        token = match.group(1)
        if token.startswith("internal"):
            continue
        found.add(Path(token).name)
    return sorted(found)


def _owner_for_source(source, sdk_dir, repo_dir):
    """Return (owner_name, list_of_(archive_rel_path, source_file_path)) or None if unowned."""
    norm = source.replace("\\", "/")
    if norm.startswith(("src/", "engine/", "identity/", "build/generated/", "generated/")):
        return "Sudoku", [("LICENSE.txt", Path(repo_dir) / "LICENSE")]
    if norm.startswith("assets/fonts/SeleniumUI-"):
        return "Selenium UI", [("licenses/SeleniumUI-OFL.txt", Path(repo_dir) / "assets/fonts/OFL.txt")]
    if norm.startswith("sdk/parts/unicode/"):
        return "Unicode data", [
            ("licenses/UNICODE-LICENSE-V3.txt", Path(sdk_dir) / "licenses/UNICODE-LICENSE-V3.txt")
        ]
    if norm.startswith(("sdk/src/", "sdk/ui/", "sdk/parts/", "sdk/abi/", "sdk/include/")):
        return "Impossible SDK", [
            ("licenses/ImpossibleSDK.txt", Path(sdk_dir) / "LICENSE"),
            ("licenses/WinUI.txt", Path(sdk_dir) / "licenses/WinUI.txt"),
        ]
    if norm.startswith("llvm-runtimes/"):
        return "LLVM runtime", [
            ("licenses/LLVM-libcxx.txt", Path(sdk_dir) / "licenses/LLVM-libcxx.txt"),
            ("licenses/LLVM-libcxxabi.txt", Path(sdk_dir) / "licenses/LLVM-libcxxabi.txt"),
            ("licenses/LLVM-libunwind.txt", Path(sdk_dir) / "licenses/LLVM-libunwind.txt"),
        ]
    return None


def _build_obj_source_map(objects_json):
    """Map object basename -> set of logical source paths recorded in objects.json."""
    mapping = {}
    for entry in objects_json.get("objects", []):
        path = entry.get("path", "")
        src = entry.get("source")
        if path.startswith("CMakeFiles/") and not path.startswith(
            ("CMakeFiles/Sudoku.dir/", "CMakeFiles/Impossible")
        ):
            continue
        if isinstance(src, str):
            mapping.setdefault(Path(path).name, set()).add(src)
        prov = entry.get("member_provenance")
        if isinstance(prov, list):
            for mem in prov:
                rel = mem.get("rel", "")
                origin = mem.get("origin", "")
                if origin == "sdk":
                    full = f"sdk/{rel}"
                elif origin == "llvm-runtimes":
                    full = f"llvm-runtimes/{rel}"
                else:
                    full = rel
                if full:
                    mapping.setdefault(mem.get("name", ""), set()).add(full)
                    mapping.setdefault(Path(rel).name + ".obj", set()).add(full)
    return mapping


def _cmake_cache_roots(build_dir):
    """Return build-time (normalized_root, prefix) pairs from CMakeCache.txt, longest root first."""
    cache_path = Path(build_dir) / "CMakeCache.txt"
    if not cache_path.is_file():
        return []
    key_prefixes = {
        "CMAKE_HOME_DIRECTORY": "",
        "Sudoku_SOURCE_DIR": "",
        "IMPOSSIBLE_SDK_DIR": "sdk/",
        "CMAKE_CACHEFILE_DIR": "build/",
        "Sudoku_BINARY_DIR": "build/",
    }
    found = {}
    for line in cache_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith(("#", "//")) or "=" not in line:
            continue
        lhs, val = line.split("=", 1)
        key = lhs.split(":", 1)[0]
        if key not in key_prefixes:
            continue
        val = val.strip()
        if not val:
            continue
        norm = posixpath.normpath(val.replace("\\", "/")).rstrip("/")
        if not norm or norm == ".":
            continue
        found.setdefault(norm, key_prefixes[key])
    return sorted(found.items(), key=lambda item: len(item[0]), reverse=True)


def _collect_sudoku_deps(build_dir, repo_dir, sdk_dir):
    """Collect #embed and resource inputs from ninja -t deps for Sudoku targets."""
    ninja = shutil.which("ninja")
    if not ninja:
        cache = Path.home() / ".cache/impossible-sdk"
        candidates = sorted(cache.glob("ninja-*/ninja"))
        ninja = str(candidates[-1]) if candidates else None
    if not ninja:
        raise PackageError("ninja is required to inspect #embed and resource dependencies")
    res = subprocess.run(
        [ninja, "-C", str(build_dir), "-t", "deps"],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        raise PackageError(
            f"ninja -t deps failed for {build_dir} (exit {res.returncode}): {res.stderr.strip()}"
        )
    live_bases = (
        (Path(build_dir).resolve(), "build/"),
        (Path(repo_dir).resolve(), ""),
        (Path(sdk_dir).resolve(), "sdk/"),
    )
    cache_roots = _cmake_cache_roots(build_dir)
    deps = []
    keep = False
    for line in res.stdout.splitlines():
        if not line.startswith(" "):
            keep = line.startswith("CMakeFiles/Sudoku.dir/")
            continue
        if not keep:
            continue
        dep = line.strip()
        norm_dep = dep.replace("\\", "/")
        if "/llvm-mingw-" in norm_dep and norm_dep.endswith((".h", ".def")):
            continue
        p = Path(dep)
        matched = False
        for base, prefix in live_bases:
            try:
                deps.append(prefix + p.resolve().relative_to(base).as_posix())
                matched = True
                break
            except ValueError:
                continue
        if matched:
            continue
        # Fall back to build-time CMakeCache.txt roots when tests inspect a cross-host build dir (e.g. prove.py).
        clean_dep = posixpath.normpath(norm_dep)
        for root, prefix in cache_roots:
            root_prefix = root + "/"
            is_win_drive = len(root) >= 2 and root[1] == ":"
            hit = (
                clean_dep.lower().startswith(root_prefix.lower())
                if is_win_drive
                else clean_dep.startswith(root_prefix)
            )
            if hit:
                deps.append(prefix + clean_dep[len(root_prefix) :])
                matched = True
                break
        if not matched:
            deps.append(dep)
    found = sorted(set(deps))
    if not any("SeleniumUI-" in d and d.endswith(".ttf") for d in found):
        raise PackageError("ninja -t deps did not report embedded SeleniumUI font dependencies")
    if not any(d.endswith("icon-64.png") for d in found):
        raise PackageError("ninja -t deps did not report embedded icon-64.png dependency")
    return found


def check_notices(repo_dir, sdk_dir, build_dir, extra_sources=()):
    """Verify every linked object, library member, #embed, and resource has a license notice.

    Returns dict of archive_rel_path -> (source_file_path, bytes) for all required notices.
    """
    map_path = Path(build_dir) / "Sudoku.map"
    obj_path = Path(build_dir) / "objects.json"
    if not map_path.is_file():
        raise PackageError(f"{map_path} is missing")
    if not obj_path.is_file():
        raise PackageError(f"{obj_path} is missing")
    objects_json = json.loads(obj_path.read_text(encoding="utf-8"))
    obj_map = _build_obj_source_map(objects_json)
    linked = parse_map_inputs(map_path)
    if not linked:
        raise PackageError("Sudoku.map listed no linked objects")

    all_sources = set(extra_sources)
    all_sources.update(_collect_sudoku_deps(build_dir, repo_dir, sdk_dir))
    for name in linked:
        sources = obj_map.get(name)
        if not sources:
            raise PackageError(f"linked object has no source record in objects.json: {name}")
        all_sources.update(sources)

    licenses = {}
    unowned = []
    for src in sorted(all_sources):
        owned = _owner_for_source(src, sdk_dir, repo_dir)
        if owned is None:
            unowned.append(src)
            continue
        _, files = owned
        for rel_path, disk_path in files:
            if not disk_path.is_file():
                raise PackageError(f"notice file is missing for {src}: {disk_path}")
            data = disk_path.read_bytes()
            if rel_path in licenses and licenses[rel_path][1] != data:
                raise PackageError(f"conflicting notice content for {rel_path}")
            licenses[rel_path] = (disk_path, data)
    if unowned:
        raise PackageError(f"unowned linked source(s) without notice: {', '.join(unowned)}")
    return licenses


def render_source_txt(version, commit, sdk_commit, exe_sha256):
    return "\n".join(
        [
            f"Sudoku {version} source code",
            "",
            "Sudoku is licensed under GPL-3.0-only (see LICENSE.txt).",
            "The exact source archives for this build are available without an account:",
            "",
            f"Sudoku commit: {commit}",
            f"Sudoku source: {REPO_URL}/archive/{commit}.tar.gz",
            "",
            f"Impossible SDK commit: {sdk_commit}",
            f"Impossible SDK source: {SDK_URL}/archive/{sdk_commit}.tar.gz",
            "",
            "Build command (with both archives unpacked as Sudoku and SDK beside each other):",
            f"  {BUILD_CMD}",
            "",
            f"Expected Sudoku.exe SHA-256: {exe_sha256}",
            "",
        ]
    )


def render_readme_txt(version, repo_dir):
    _ = Path(repo_dir)
    release_url = f"{REPO_URL}/blob/main/docs/releases/{version}.md"
    return "\n".join(
        [
            f"Sudoku {version}",
            "",
            "Sudoku is a single Windows 11 x64 program with no installer, no account, and no network access.",
            "",
            "How to unpack",
            "  Extract the Sudoku folder from this zip archive using File Explorer (Extract All) or Expand-Archive.",
            "  A read-only folder is enough; Sudoku never writes into its own program folder.",
            "",
            "How to verify the digest",
            "  Compare the SHA-256 of the downloaded zip file against the release record in the repository:",
            f"  {release_url}",
            "  In PowerShell: Get-FileHash Sudoku-" + version + "-windows-x64.zip -Algorithm SHA256",
            "",
            "Publisher notice",
            "  This archive is unsigned, so Windows will say that its publisher is unknown.",
            "",
            "Your files and privacy",
            "  Your puzzle, history, settings, and statistics are kept locally in:",
            r"  %LOCALAPPDATA%\Sudoku\puzzle.sdk",
            "  Nothing is sent anywhere. Sudoku writes nothing to the registry.",
            "",
            "How to remove Sudoku",
            "  1. Close Sudoku.",
            "  2. Delete the unpacked Sudoku folder (including Sudoku.exe).",
            r"  3. To delete your saved puzzle, settings, and statistics too, delete %LOCALAPPDATA%\Sudoku.",
            "",
            "Source code and licenses",
            f"  Source repository: {REPO_URL}",
            "  Exact commits, anonymous download URLs, and build command are in SOURCE.txt.",
            "  The license is in LICENSE.txt; third-party notices are in licenses/.",
            "",
        ]
    )


def make_deterministic_zip(entries, zip_path):
    """Write entries (arcname -> bytes) in fixed sorted order with fixed timestamp and modes."""
    target = Path(zip_path)
    with zipfile.ZipFile(target, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for arcname in sorted(entries):
            data = entries[arcname]
            info = zipfile.ZipInfo(arcname, date_time=ZIP_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.extra = b""
            mode = 0o755 if arcname.endswith(".exe") else 0o644
            info.external_attr = (0o100000 | mode) << 16
            zf.writestr(info, data)


def verify_zip_entries(zip_path, expected_entries):
    """Re-read zip_path and verify every entry matches expected_entries byte for byte."""
    with zipfile.ZipFile(zip_path, "r") as zf:
        names = zf.namelist()
        if names != sorted(expected_entries):
            raise PackageError(f"zip entry list mismatch: {names}")
        for name in names:
            got = zf.read(name)
            if got != expected_entries[name]:
                raise PackageError(f"zip verification failed for {name}")


def recover_interrupted_publish(release_dir):
    """Restore the previous release directory if a Windows exchange was interrupted mid-swap."""
    release_dir = Path(release_dir)
    backup = release_dir.with_name(f".{release_dir.name}.old")
    if not release_dir.exists() and backup.exists():
        os.rename(backup, release_dir)


def _exchange_dir(made, kept):
    if not kept.exists():
        os.rename(made, kept)
        return
    if hasattr(ctypes, "CDLL") and os.name != "nt":
        exchange = 2
        libc = ctypes.CDLL(None, use_errno=True)
        if libc.renameat2(-100, os.fsencode(made), -100, os.fsencode(kept), exchange):
            code = ctypes.get_errno()
            raise OSError(code, os.strerror(code), str(kept))
    else:
        # WORKAROUND: Windows lacks atomic directory RENAME_EXCHANGE on NTFS; backup + rename is
        # paired with recover_interrupted_publish() so a kill between renames restores backup.
        backup = kept.with_name(f".{kept.name}.old")
        if backup.exists():
            shutil.rmtree(backup)
        os.rename(kept, backup)
        try:
            os.rename(made, kept)
        except BaseException:
            os.rename(backup, kept)
            raise
        shutil.rmtree(backup, ignore_errors=True)


def _write_and_fsync(path, data):
    with open(path, "wb") as handle:
        handle.write(data)
        handle.flush()
        os.fsync(handle.fileno())


def publish_pair(release_dir, zip_name, zip_bytes, sha_text, expected_entries):
    """Atomically publish zip and .sha256 together; leave old pair intact on any error."""
    release_dir = Path(release_dir)
    recover_interrupted_publish(release_dir)
    allowed = {zip_name, f"{zip_name}.sha256"}
    if release_dir.exists():
        extra = sorted(p.name for p in release_dir.iterdir() if p.name not in allowed)
        if extra:
            raise PackageError(
                f"output directory {release_dir} contains unrelated files: {', '.join(extra)}"
            )
    work = release_dir.parent / WORK_DIR_NAME
    work.mkdir(parents=True, exist_ok=True)
    for old in work.iterdir():
        if time.time() - old.stat().st_mtime > 3600:
            shutil.rmtree(old, ignore_errors=True)
    made = Path(tempfile.mkdtemp(dir=work))
    try:
        zip_path = made / zip_name
        sha_path = made / f"{zip_name}.sha256"
        _write_and_fsync(zip_path, zip_bytes)
        _write_and_fsync(sha_path, sha_text.encode("utf-8"))
        # Re-read BOTH the written checksum sidecar and full archive before publishing.
        written_sha = sha_path.read_text(encoding="utf-8")
        if written_sha != sha_text:
            raise PackageError("written .sha256 sidecar did not match expected text")
        if sha256_file(zip_path) != written_sha.split()[0]:
            raise PackageError("written archive digest does not match .sha256")
        verify_zip_entries(zip_path, expected_entries)
        os.chmod(made, 0o755)
        os.chmod(zip_path, 0o644)
        os.chmod(sha_path, 0o644)
        _exchange_dir(made, release_dir)
    finally:
        if made.exists():
            shutil.rmtree(made, ignore_errors=True)
        if work.exists() and not any(work.iterdir()):
            work.rmdir()


def build_clean_clone(source_repo, commit, sdk_repo, sdk_commit, work_dir):
    """Clone exact commits of Sudoku and SDK into fresh folders and build Sudoku.exe."""
    work = Path(work_dir)
    sudoku_dir = work / "Sudoku"
    sdk_dir = work / "SDK"
    subprocess.run(["git", "clone", "--no-checkout", str(source_repo), str(sudoku_dir)], check=True)
    subprocess.run(["git", "-C", str(sudoku_dir), "checkout", "--detach", commit], check=True)
    subprocess.run(["git", "clone", "--no-checkout", str(sdk_repo), str(sdk_dir)], check=True)
    subprocess.run(["git", "-C", str(sdk_dir), "checkout", "--detach", sdk_commit], check=True)
    subprocess.run(
        [
            sys.executable,
            str(sdk_dir / "tools/app_build.py"),
            ".",
            "--no-test",
            "--any-sdk",
        ],
        cwd=sudoku_dir,
        check=True,
    )
    host = "windows" if os.name == "nt" else "linux"
    return sudoku_dir, sdk_dir, sudoku_dir / "build" / host


def verify_imports(exe_path, sdk_dir, build_dir):
    """Run the SDK's shipping import check against exe_path and refuse failures."""
    exe_path = Path(exe_path)
    sdk_dir = Path(sdk_dir)
    build_dir = Path(build_dir)
    checker = sdk_dir / "tools/check_imports.py"
    targets = build_dir / ".im-parts/targets.txt"
    parts_json = sdk_dir / "parts.json"
    objects_dir = build_dir / ".objects"
    if not checker.is_file():
        raise PackageError(f"missing SDK import checker: {checker}")
    if not targets.is_file():
        raise PackageError(f"missing parts target list: {targets}")
    cmd = [
        sys.executable,
        str(checker),
        str(exe_path),
        "--tier",
        "2",
        "--parts-file",
        str(targets),
        "--target",
        "Sudoku",
        "--parts-json",
        str(parts_json),
        "--objects-dir",
        str(objects_dir),
        "--build-dir",
        str(build_dir),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        detail = (res.stderr or res.stdout).strip() or f"exit {res.returncode}"
        raise PackageError(f"import check failed for {exe_path}: {detail}")


def assemble_entries(repo_dir, sdk_dir, build_dir, commit, sdk_commit):
    """Validate exe/imports/notices/changelog and return (version, zip_entries_dict, exe_sha256)."""
    _, version = read_app_json(repo_dir)
    changelog_text = check_changelog_version(repo_dir, version)
    exe_path = Path(build_dir) / "Sudoku.exe"
    if not exe_path.is_file():
        raise PackageError(f"{exe_path} was not built")
    refuse_test_build(exe_path, build_dir=build_dir)
    verify_imports(exe_path, sdk_dir, build_dir)
    exe_bytes = exe_path.read_bytes()
    exe_sha = sha256_bytes(exe_bytes)
    notices = check_notices(repo_dir, sdk_dir, build_dir)
    entries = {
        "Sudoku/Sudoku.exe": exe_bytes,
        "Sudoku/LICENSE.txt": (Path(repo_dir) / "LICENSE").read_bytes(),
        "Sudoku/README.txt": render_readme_txt(version, repo_dir).encode("utf-8"),
        "Sudoku/SOURCE.txt": render_source_txt(version, commit, sdk_commit, exe_sha).encode("utf-8"),
        "Sudoku/CHANGELOG.txt": changelog_text.encode("utf-8"),
    }
    for rel_path, (_, data) in sorted(notices.items()):
        if rel_path == "LICENSE.txt":
            continue
        entries[f"Sudoku/{rel_path}"] = data
    return version, entries, exe_sha


def package_release(repo_dir=ROOT, sdk_dir=None, commit="HEAD", out_dir=None):
    refuse_dirty(repo_dir)
    full_commit = subprocess.run(
        ["git", "rev-parse", commit], cwd=repo_dir, capture_output=True, text=True, check=True
    ).stdout.strip()
    sdk_commit = read_sdk_commit_at(repo_dir, full_commit)
    sdk_repo = Path(sdk_dir) if sdk_dir else (Path(repo_dir).parent / "SDK")
    release_dir = Path(out_dir) if out_dir else (Path(repo_dir) / "build/release")

    with tempfile.TemporaryDirectory(prefix="sudoku-pkg-") as tmp:
        c_sudoku, c_sdk, c_build = build_clean_clone(
            repo_dir, full_commit, sdk_repo, sdk_commit, tmp
        )
        version, entries, exe_sha = assemble_entries(
            c_sudoku, c_sdk, c_build, full_commit, sdk_commit
        )
        zip_name = f"Sudoku-{version}-windows-x64.zip"
        tmp_zip = Path(tmp) / zip_name
        make_deterministic_zip(entries, tmp_zip)
        zip_bytes = tmp_zip.read_bytes()
        zip_sha = sha256_bytes(zip_bytes)
        sha_text = f"{zip_sha}  {zip_name}\n"
        publish_pair(release_dir, zip_name, zip_bytes, sha_text, entries)
    print(f"packaged {release_dir / zip_name} ({zip_sha})")
    print(f"Sudoku.exe SHA-256: {exe_sha}")
    return 0


def _read_exe_sha_from_zip(zip_path):
    with zipfile.ZipFile(zip_path, "r") as zf:
        return sha256_bytes(zf.read("Sudoku/Sudoku.exe"))


def record_release(soak_path, measure_path, clean_path, repo_dir=ROOT, out_dir=None):
    _, version = read_app_json(repo_dir)
    sdk_commit = read_sdk_commit(repo_dir)
    release_dir = Path(out_dir) if out_dir else (Path(repo_dir) / "build/release")
    zip_name = f"Sudoku-{version}-windows-x64.zip"
    zip_path = release_dir / zip_name
    if not zip_path.is_file():
        raise PackageError(f"{zip_path} does not exist; run package.py first")
    zip_sha = sha256_file(zip_path)
    exe_sha = _read_exe_sha_from_zip(zip_path)

    soak = json.loads(Path(soak_path).read_text(encoding="utf-8"))
    measure = json.loads(Path(measure_path).read_text(encoding="utf-8"))
    clean = json.loads(Path(clean_path).read_text(encoding="utf-8"))
    for label, doc in (("soak", soak), ("measure", measure), ("clean", clean)):
        got = doc.get("program_sha256")
        if got != exe_sha:
            raise PackageError(
                f"{label} result is for program {got!r}, not archived {exe_sha}"
            )
    if clean.get("archive_sha256") != zip_sha:
        raise PackageError(
            f"clean result is for archive {clean.get('archive_sha256')!r}, not {zip_sha}"
        )
    source_commit = measure.get("commit") or soak.get("commit")
    if not source_commit or not re.fullmatch(r"[0-9a-f]{40}", source_commit):
        raise PackageError("measurement JSON is missing a valid 40-char source commit")

    sys.path.insert(0, str(ROOT / "tools"))
    import measure as measure_mod
    import soak as soak_mod

    if soak.get("commit") != source_commit:
        raise PackageError(
            f"soak commit {soak.get('commit')!r} does not match measure commit {source_commit!r}"
        )
    if measure.get("commit") != source_commit:
        raise PackageError(
            f"measure commit {measure.get('commit')!r} does not match {source_commit!r}"
        )
    if (soak.get("minutes") or 0) < soak_mod.DEFAULT_MINUTES:
        raise PackageError(
            f"soak ran only {soak.get('minutes')} minutes, need >= {soak_mod.DEFAULT_MINUTES}"
        )
    if soak.get("min_ops_enforced") is not True:
        raise PackageError("soak JSON did not enforce minimum operation coverage")
    if (soak.get("restarts") or 0) < 1:
        raise PackageError("soak JSON recorded no restart persistence checks")
    if len(soak.get("looks") or []) < 15:
        raise PackageError(
            f"soak JSON has only {len(soak.get('looks') or [])} looks, need >= 15"
        )
    soak_wrong = soak_mod.judge(soak)
    if soak_wrong:
        raise PackageError(f"soak results failed limits: {'; '.join(soak_wrong)}")

    if (
        len(measure.get("starts") or []) < measure_mod.STARTS
        or len(measure.get("pages") or []) < measure_mod.STARTS
    ):
        raise PackageError(
            f"measure JSON needs >= {measure_mod.STARTS} starts and pages"
        )
    measure_wrong = measure_mod.judge(measure)
    if measure_wrong:
        raise PackageError(f"measure results failed limits: {'; '.join(measure_wrong)}")

    if clean.get("readonly_ok") is not True:
        raise PackageError("clean Windows result did not pass read-only folder check")
    if clean.get("persistence_ok") is not True:
        raise PackageError("clean Windows result did not pass persistence check")
    if clean.get("unexpected") != []:
        raise PackageError(
            f"clean Windows result has unexpected changes: {clean.get('unexpected')!r}"
        )
    modules = clean.get("modules") or []
    if not modules or any(
        not (
            m.lower().endswith("\\sudoku.exe") or m.lower().startswith("c:\\windows\\")
        )
        for m in modules
    ):
        raise PackageError(
            f"clean Windows result has invalid loaded modules: {modules!r}"
        )

    slow_start = sorted(measure["starts"])[-2]
    slow_page = sorted(measure["pages"])[-2]
    mach = measure.get("machine", {})
    windows_ver = measure.get("windows") or mach.get("windows") or "unknown"
    processor = measure.get("processor") or mach.get("processor") or "unknown"
    memory_gb = measure.get("memory_gb")
    if memory_gb is None:
        memory_gb = mach.get("memory_gb", "unknown")
    measure_cmd = measure.get("command") or mach.get("command") or "unknown"
    new_100 = measure["new"]["100%"]
    new_300 = measure["new"]["300%"]
    kept_100 = measure["kept"]["100%"]
    kept_300 = measure["kept"]["300%"]
    rest_new = measure["new"]["processor seconds at rest"]
    rest_kept = measure["kept"]["processor seconds at rest"]
    lines = [
        f"# Release {version}",
        "",
        f"- Source commit: `{source_commit}`",
        f"- SDK commit: `{sdk_commit}`",
        f"- Archive: `{zip_name}`",
        f"- Archive SHA-256: `{zip_sha}`",
        f"- Program SHA-256: `{exe_sha}`",
        "",
        "## Start, memory, and rest",
        "",
        f"Measured on {windows_ver}, {processor}, {memory_gb} GB RAM.",
        "",
        f"Command: `{measure_cmd}`",
        "",
        f"- Slowest-but-one window start: {slow_start:.1f} ms (limit 300 ms)",
        f"- Slowest-but-one puzzle ready: {slow_page:.1f} ms (limit 2000 ms)",
        f"- New puzzle 100% private bytes / working set: "
        f"{new_100['private bytes'] / 1e6:.2f} MB / {new_100['private working set'] / 1e6:.2f} MB",
        f"- New puzzle 300% private bytes / working set: "
        f"{new_300['private bytes'] / 1e6:.2f} MB / {new_300['private working set'] / 1e6:.2f} MB",
        f"- Kept puzzle 100% private bytes / working set: "
        f"{kept_100['private bytes'] / 1e6:.2f} MB / {kept_100['private working set'] / 1e6:.2f} MB",
        f"- Kept puzzle 300% private bytes / working set: "
        f"{kept_300['private bytes'] / 1e6:.2f} MB / {kept_300['private working set'] / 1e6:.2f} MB",
        f"- Rest CPU seconds (new / kept): {rest_new} / {rest_kept}",
        "",
        "## Endurance",
        "",
        f"Seed `{soak['seed']}`, {soak['minutes']} minutes, {soak['frames']} frames, "
        f"{soak['saves']} saves, {soak['restarts']} restarts.",
        "",
        "| Metric | Baseline | Final |",
        "| --- | --- | --- |",
    ]
    for key in (
        "private bytes",
        "kernel handles",
        "GDI objects",
        "USER objects",
        "frame_p10_ms",
        "frame_p95_ms",
    ):
        lines.append(f"| {key} | {soak['baseline'][key]} | {soak['final'][key]} |")
    kept_path = clean.get("kept_path")
    if not isinstance(kept_path, str) or not re.fullmatch(README_KEPT_RE.pattern, kept_path):
        raise PackageError("clean Windows result is missing kept_path")
    lines += [
        "",
        "## Clean Windows 11",
        "",
        f"- Loaded modules verified: {len(clean.get('modules', []))} (executable and Windows system files only)",
        f"- Read-only folder unchanged: {clean.get('readonly_ok')}",
        f"- Persistence after restart: {clean.get('persistence_ok')}",
        f"- Kept puzzle path: `{kept_path}`",
        f"- Unexpected profile or registry changes: {len(clean.get('unexpected', []))}",
        "",
    ]
    rec_path = Path(repo_dir) / "docs/releases" / f"{version}.md"
    rec_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_rec = rec_path.with_name(f".{rec_path.name}.tmp")
    tmp_rec.write_text("\n".join(lines), encoding="utf-8")
    os.replace(tmp_rec, rec_path)
    print(f"wrote {rec_path}")
    return 0


def parse_record(rec_path):
    text = Path(rec_path).read_text(encoding="utf-8")
    fields = {}
    for label, key in (
        ("Source commit", "source_commit"),
        ("SDK commit", "sdk_commit"),
        ("Archive", "archive_name"),
        ("Archive SHA-256", "archive_sha256"),
        ("Program SHA-256", "program_sha256"),
        ("Kept puzzle path", "kept_path"),
    ):
        match = re.search(rf"^- {re.escape(label)}: `([^`]+)`$", text, re.MULTILINE)
        if not match:
            raise PackageError(f"{rec_path} is missing field {label!r}")
        fields[key] = match.group(1)
    return fields


def _download_tarball(url, dest_dir, expected_commit=None):
    req = urllib.request.Request(url, headers={"User-Agent": "Sudoku-package-check"})
    with urllib.request.urlopen(req, timeout=120) as resp:
        data = resp.read()
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as tf:
        if expected_commit:
            comment = (tf.pax_headers.get("comment") or "").strip()
            if comment and comment != expected_commit:
                raise PackageError(
                    f"source archive commit {comment!r} from {url} does not match {expected_commit}"
                )
        tf.extractall(dest_dir, filter="data")
    entries = [p for p in Path(dest_dir).iterdir() if p.is_dir()]
    if len(entries) != 1:
        raise PackageError(f"unexpected archive layout from {url}")
    if expected_commit and not entries[0].name.endswith(expected_commit):
        raise PackageError(
            f"source archive directory {entries[0].name!r} from {url} does not match commit {expected_commit}"
        )
    return entries[0]


def _validate_record_metrics(rec_path):
    """Verify recorded metrics in docs/releases/<version>.md satisfy release limits."""
    text = Path(rec_path).read_text(encoding="utf-8")
    sys.path.insert(0, str(ROOT / "tools"))
    import measure as measure_mod
    import soak as soak_mod

    m_start = re.search(r"^- Slowest-but-one window start: ([0-9.]+) ms", text, re.M)
    m_page = re.search(r"^- Slowest-but-one puzzle ready: ([0-9.]+) ms", text, re.M)
    m_rest = re.search(r"^- Rest CPU seconds \(new / kept\): ([0-9.]+) / ([0-9.]+)$", text, re.M)
    m_soak = re.search(r"^Seed `[^`]+`, ([0-9.]+) minutes,", text, re.M)
    if m_start and float(m_start.group(1)) > measure_mod.START_MS:
        raise PackageError(f"recorded window start {m_start.group(1)} ms exceeds {measure_mod.START_MS} ms")
    if m_page and float(m_page.group(1)) > measure_mod.PAGE_MS:
        raise PackageError(f"recorded puzzle ready {m_page.group(1)} ms exceeds {measure_mod.PAGE_MS} ms")
    if m_rest and (float(m_rest.group(1)) > 0.01 or float(m_rest.group(2)) > 0.01):
        raise PackageError(f"recorded rest CPU {m_rest.group(1)}/{m_rest.group(2)} s exceeds 0.01 s")
    if m_soak and float(m_soak.group(1)) < soak_mod.DEFAULT_MINUTES:
        raise PackageError(f"recorded soak duration {m_soak.group(1)} min < {soak_mod.DEFAULT_MINUTES} min")
    rows = {}
    for key in (
        "private bytes",
        "kernel handles",
        "GDI objects",
        "USER objects",
        "frame_p10_ms",
        "frame_p95_ms",
    ):
        rm = re.search(rf"^\| {re.escape(key)} \| ([0-9.]+) \| ([0-9.]+) \|$", text, re.M)
        if rm:
            rows[key] = (float(rm.group(1)), float(rm.group(2)))
    if len(rows) == 6:
        base = {k: v[0] for k, v in rows.items()}
        final = {k: v[1] for k, v in rows.items()}
        wrong = soak_mod.judge({"baseline": base, "final": final, "looks": [base, final]})
        if wrong:
            raise PackageError(f"recorded endurance metrics failed limits: {'; '.join(wrong)}")
    for check_line in (
        "- Read-only folder unchanged: True",
        "- Persistence after restart: True",
        "- Unexpected profile or registry changes: 0",
    ):
        if m_start and check_line not in text:
            raise PackageError(f"release record missing passing check: {check_line}")


def update_performance_doc(repo_dir=ROOT):
    """Update the ## Release record section of docs/performance.md from docs/releases/<version>.md."""
    _, version = read_app_json(repo_dir)
    rec_path = Path(repo_dir) / "docs/releases" / f"{version}.md"
    if not rec_path.is_file():
        raise PackageError(f"release record is missing: {rec_path}")
    rec = parse_record(rec_path)
    rec_text = rec_path.read_text(encoding="utf-8")
    perf_path = Path(repo_dir) / "docs/performance.md"
    if not perf_path.is_file():
        raise PackageError(f"performance document is missing: {perf_path}")
    perf_text = perf_path.read_text(encoding="utf-8")
    marker = "## Release record\n"
    if marker not in perf_text:
        raise PackageError(f"{perf_path} is missing {marker.strip()!r} section")
    prefix = perf_text.split(marker, 1)[0]
    start_section = rec_text.split("## Start, memory, and rest\n", 1)[1].split(
        "\n## Endurance\n", 1
    )[0].strip()
    endurance_section = rec_text.split("## Endurance\n", 1)[1].split(
        "\n## Clean Windows 11\n", 1
    )[0].strip()
    block = [
        "## Release record",
        "<!-- D01 T01 §26 -->",
        "",
        f"Each release archive has its own committed record in `docs/releases/<version>.md` written by `tools/package.py --record`, so recording a release updates only that single page. The figures below come from commit `{rec['source_commit']}` (SDK `{rec['sdk_commit']}`, archive `{rec['archive_sha256']}`, program `{rec['program_sha256']}`).",
        "",
        "### Start, memory, and rest",
        "",
        start_section,
        "",
        "### Endurance",
        "",
        endurance_section,
        "",
        f"The current release record is [docs/releases/{version}.md](releases/{version}.md).",
        "",
    ]
    tmp_perf = perf_path.with_name(f".{perf_path.name}.tmp")
    tmp_perf.write_text(prefix + "\n".join(block), encoding="utf-8")
    os.replace(tmp_perf, perf_path)
    print(f"updated {perf_path}")
    return 0


def check_release(repo_dir=ROOT, out_dir=None):
    _, version = read_app_json(repo_dir)
    rec_path = Path(repo_dir) / "docs/releases" / f"{version}.md"
    if not rec_path.is_file():
        raise PackageError(f"release record is missing: {rec_path}")
    rec = parse_record(rec_path)
    _validate_record_metrics(rec_path)
    release_dir = Path(out_dir) if out_dir else (Path(repo_dir) / "build/release")
    recover_interrupted_publish(release_dir)
    zip_path = release_dir / rec["archive_name"]
    sha_path = release_dir / f"{rec['archive_name']}.sha256"
    if not zip_path.is_file() or not sha_path.is_file():
        raise PackageError(f"release pair missing in {release_dir}")
    actual_zip_sha = sha256_file(zip_path)
    if actual_zip_sha != rec["archive_sha256"]:
        raise PackageError(
            f"archive SHA-256 mismatch: file has {actual_zip_sha}, record has {rec['archive_sha256']}"
        )
    if sha_path.read_text(encoding="utf-8").split()[0] != rec["archive_sha256"]:
        raise PackageError(".sha256 file does not match release record")
    actual_exe_sha = _read_exe_sha_from_zip(zip_path)
    if actual_exe_sha != rec["program_sha256"]:
        raise PackageError(
            f"program SHA-256 mismatch: archive has {actual_exe_sha}, record has {rec['program_sha256']}"
        )

    diff = subprocess.run(
        ["git", "diff", "--name-only", f"{rec['source_commit']}..HEAD"],
        cwd=repo_dir,
        capture_output=True,
        text=True,
        check=True,
    )
    status = subprocess.run(
        ["git", "status", "--porcelain", "--untracked-files=all"],
        cwd=repo_dir,
        capture_output=True,
        text=True,
        check=True,
    )
    dirty_paths = []
    for raw in status.stdout.splitlines():
        if not raw:
            continue
        entry = raw[3:]
        if " -> " in entry:
            dirty_paths.extend(entry.split(" -> "))
        else:
            dirty_paths.append(entry)
    stale = sorted(
        {
            line
            for line in [*diff.stdout.splitlines(), *dirty_paths]
            if line and not any(line.startswith(p) for p in POST_RELEASE_PREFIXES)
        }
    )
    if stale:
        raise PackageError(
            f"release inputs changed since {rec['source_commit'][:7]}: {', '.join(stale)}"
        )

    verify_archive_readme(zip_path, version, rec["kept_path"])
    with zipfile.ZipFile(zip_path, "r") as zf:
        source_txt = zf.read("Sudoku/SOURCE.txt").decode("utf-8")
    urls = re.findall(r"^(?:Sudoku|Impossible SDK) source: (\S+)$", source_txt, re.MULTILINE)
    if len(urls) != 2:
        raise PackageError("SOURCE.txt does not list both anonymous source URLs")
    if rec["source_commit"] not in urls[0] or rec["sdk_commit"] not in urls[1]:
        raise PackageError("SOURCE.txt URLs do not match release record commits")
    if f"  {BUILD_CMD}" not in source_txt:
        raise PackageError("SOURCE.txt build command does not match documented BUILD_CMD")

    with tempfile.TemporaryDirectory(prefix="sudoku-check-") as tmp:
        sudoku_dl = _download_tarball(
            urls[0], Path(tmp) / "s", expected_commit=rec["source_commit"]
        )
        sdk_dl = _download_tarball(
            urls[1], Path(tmp) / "k", expected_commit=rec["sdk_commit"]
        )
        work_sudoku = Path(tmp) / "Sudoku"
        work_sdk = Path(tmp) / "SDK"
        sudoku_dl.rename(work_sudoku)
        sdk_dl.rename(work_sdk)
        subprocess.run(
            [sys.executable, "../SDK/tools/app_build.py", ".", "--no-test", "--any-sdk"],
            cwd=work_sudoku,
            check=True,
        )
        host = "windows" if os.name == "nt" else "linux"
        rebuilt_exe = work_sudoku / "build" / host / "Sudoku.exe"
        rebuilt_sha = sha256_file(rebuilt_exe)
        if rebuilt_sha != rec["program_sha256"]:
            raise PackageError(
                f"rebuilt program from anonymous source is {rebuilt_sha}, expected {rec['program_sha256']}"
            )
        rebuilt_ver, rebuilt_entries, _ = assemble_entries(
            work_sudoku, work_sdk, work_sudoku / "build" / host, rec["source_commit"], rec["sdk_commit"]
        )
        rebuilt_zip = Path(tmp) / f"Sudoku-{rebuilt_ver}-windows-x64.zip"
        make_deterministic_zip(rebuilt_entries, rebuilt_zip)
        rebuilt_zip_sha = sha256_file(rebuilt_zip)
        if rebuilt_zip_sha != rec["archive_sha256"]:
            raise PackageError(
                f"rebuilt archive from anonymous source is {rebuilt_zip_sha}, expected {rec['archive_sha256']}"
            )
    print(f"release {version} verified against record and anonymous source")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--commit", default="HEAD")
    parser.add_argument("--out-dir", type=Path)
    parser.add_argument("--record", action="store_true")
    parser.add_argument("--update-performance", action="store_true")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--soak", type=Path)
    parser.add_argument("--measure", type=Path)
    parser.add_argument("--clean", type=Path)
    args = parser.parse_args(argv)
    try:
        if args.record:
            if not (args.soak and args.measure and args.clean):
                parser.error("--record requires --soak, --measure, and --clean")
            return record_release(args.soak, args.measure, args.clean, out_dir=args.out_dir)
        if args.update_performance:
            return update_performance_doc()
        if args.check:
            return check_release(out_dir=args.out_dir)
        return package_release(commit=args.commit, out_dir=args.out_dir)
    except (OSError, ValueError, PackageError, subprocess.CalledProcessError) as err:
        print(f"error: {err}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
