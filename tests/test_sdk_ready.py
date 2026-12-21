import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("sdk_ready", ROOT / "tools/sdk_ready.py")
sdk_ready = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sdk_ready)
NEED = {"sections": ["D05 T01 §2"]}


class SdkReady(unittest.TestCase):
    def test_only_the_stamped_section_meets_the_need(self):
        for plan, held in (("| [x]    | D05 T01 §2  | Scroll view | none | 14 |", 0), ("| [ ]    | D05 T01 §2  | Scroll view | none | 14 |", 1),
                           ("| [x]    | D05 T01 §27 | Title bar | none | 13 |", 1), ("", 1)):
            with self.subTest(plan):
                self.assertEqual(len(sdk_ready.missing(NEED, lambda path, plan=plan: plan)), held)

    def test_pin_must_match_the_exact_stamped_implementation(self):
        pin = "1" * 40
        pending = "| [ ] | D05 T01 §2 | Scroll view |"
        receipt = {"ref": "D05 T01 §2", "implementation_sha": pin}
        files = {"todo/implementation-plan.md": pending.replace("[ ]", "[x]"),
                 "docs/reviews/d05-t01-s2.json": json.dumps(receipt)}
        with mock.patch.object(sdk_ready, "at", return_value=lambda path: pending), mock.patch.object(
                sdk_ready, "newest", return_value=files.get):
            self.assertEqual(sdk_ready.pinned_missing(NEED, pin), [])
            self.assertTrue(sdk_ready.pinned_missing(NEED, "2" * 40))
            files["todo/implementation-plan.md"] = ""
            self.assertTrue(sdk_ready.pinned_missing(NEED, pin))
            files["todo/implementation-plan.md"] = pending
            self.assertTrue(sdk_ready.pinned_missing(NEED, pin))

    def test_caption_requires_compact_brand_picture(self):
        need = json.loads((ROOT / "tools/sdk_needs.json").read_text(encoding="utf-8"))["caption"]
        header = "ui/controls/title_bar.h"
        files = {"todo/implementation-plan.md": "| [x] | D05 T01 §27 | Title bar |",
                 header: "im_icon_id icon;"}
        self.assertEqual(sdk_ready.missing(need, files.get), [f"{header} icon_picture"])
        files[header] += " const im_picture *icon_picture;"
        self.assertEqual(sdk_ready.missing(need, files.get), [])
        files["todo/implementation-plan.md"] = "| [ ] | D05 T01 §27 | Title bar |"
        self.assertEqual(sdk_ready.missing(need, files.get), ["D05 T01 §27"])

    def test_recovery_requires_all_sdk_capabilities(self):
        need = {"sections": [], "symbols": {"file.h": ["observer", "full"], "window.h": ["close"]}}
        files = {"todo/implementation-plan.md": "plan", "file.h": "observer full", "window.h": "close"}
        self.assertFalse(sdk_ready.missing(need, files.get))
        files["file.h"] = "observer"
        self.assertEqual(sdk_ready.missing(need, files.get), ["file.h full"])

    def test_a_failed_fetch_is_tried_again(self):
        with tempfile.TemporaryDirectory() as folder:
            mark = Path(folder) / "build/sdk-fetched"
            for answer, marked in ((None, False), ("", True)):
                with mock.patch.object(sdk_ready, "MARK", mark), mock.patch.object(sdk_ready, "git", return_value=answer):
                    sdk_ready.newest()
                self.assertEqual(mark.is_file(), marked)

    def test_desktop_probe_uses_windows_launcher(self):
        from tools import windows_host

        with mock.patch.object(windows_host, "run_windows", create=True) as launch, mock.patch.object(
                windows_host.subprocess, "run", side_effect=FileNotFoundError):
            launch.return_value.returncode = 0
            launch.return_value.stdout = "True\r\n"
            self.assertTrue(windows_host.met("desktop"))
            self.assertEqual(launch.call_args.args[0][0], "powershell.exe")
            launch.return_value.stdout = "False\r\n"
            self.assertFalse(windows_host.met("desktop"))

    def test_every_need_has_its_probe(self):
        plan = json.loads((ROOT / "todo/plan.json").read_text(encoding="utf-8"))
        for name in json.loads((ROOT / "tools/sdk_needs.json").read_text(encoding="utf-8")):
            self.assertIn(name, plan["needs"])
            self.assertEqual(plan["probes"][name], ["python3", "tools/sdk_ready.py", name])


if __name__ == "__main__":
    unittest.main()
