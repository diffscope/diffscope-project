#!/usr/bin/env python3
"""Unit tests for skills/dspx/scripts/dspx_tool.py."""

from __future__ import annotations

import base64
import copy
import io
import json
import math
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

import dspx_tool


def make_valid_project() -> dict:
    return {
        "$schema": dspx_tool.SCHEMA_URL,
        "version": "1.0.0",
        "content": {
            "global": {
                "name": "Demo",
                "author": "Tester",
                "centShift": 0,
                "editorId": "org.diffscope.diffscope",
                "editorName": "DiffScope",
            },
            "master": {
                "control": {"gain": 0.0, "pan": 0.0, "mute": False},
            },
            "timeline": {
                "labels": [{"pos": 0, "text": "Intro"}],
                "tempos": [{"pos": 0, "value": 120.0}],
                "timeSignatures": [{"index": 0, "numerator": 4, "denominator": 4}],
            },
            "tracks": [
                {
                    "name": "Vocal",
                    "control": {"gain": 0.0, "pan": 0.0, "mute": False, "solo": False},
                    "clips": [
                        {
                            "type": "singing",
                            "name": "Verse 1",
                            "control": {"gain": 0.0, "pan": 0.0, "mute": False},
                            "time": {"pos": 480, "length": 0, "clipStart": 0, "clipLen": 1920},
                            "notes": [
                                {
                                    "pos": 0,
                                    "length": 480,
                                    "keyNum": 60,
                                    "centShift": 0,
                                    "language": "cmn",
                                    "lyric": "la",
                                    "pronunciation": {"original": "la", "edited": ""},
                                    "phonemes": {
                                        "original": [
                                            {"start": -30, "token": "l", "language": "cmn", "onset": False},
                                            {"start": 0, "token": "a", "language": "cmn", "onset": True},
                                        ],
                                        "edited": [],
                                    },
                                    "vibrato": {
                                        "start": 0.0,
                                        "end": 1.0,
                                        "amp": 0,
                                        "freq": 5.5,
                                        "phase": 0.0,
                                        "offset": 0,
                                        "points": {"amp": [], "freq": []},
                                    },
                                    "workspace": {},
                                }
                            ],
                            "params": {
                                "pitch": {
                                    "original": [{"type": "free", "start": 0, "step": 5, "values": [3780000] * 40}],
                                    "transform": [],
                                    "edited": [
                                        {
                                            "type": "anchor",
                                            "start": 100,
                                            "nodes": [
                                                {"x": 0, "y": 3780000, "interp": "hermite"},
                                                {"x": 120, "y": 3906000, "interp": "none"},
                                            ],
                                        }
                                    ],
                                }
                            },
                            "sources": {
                                "category": "diffsinger",
                                "singers": [
                                    {"type": "single", "id": "singer-a", "extra": {"speaker": "sp1"}, "workspace": {}},
                                    {"type": "single", "id": "singer-b", "extra": {}, "workspace": {}},
                                ],
                                "mix": [{"pos": 0, "ratio": [0.6]}],
                            },
                            "workspace": {"diffscope": {"defaultLanguage": "cmn"}},
                        },
                        {
                            "type": "audio",
                            "name": "BGM",
                            "control": {"gain": -3.0, "pan": 0.0, "mute": False},
                            "time": {"pos": 0, "length": 3840, "clipStart": 0, "clipLen": 3840},
                            "path": "",
                            "workspace": {
                                "diffscope": {
                                    "audio": {"embeddedKey": "0123456789abcdef0123456789abcdef"}
                                }
                            },
                        },
                    ],
                    "workspace": {
                        "diffscope": {
                            "colorId": 1,
                            "height": 96.0,
                            "audioDSP": [
                                {
                                    "id": "org.diffscope.gain",
                                    "enabled": True,
                                    "data": {"leftGainDb": 0.0, "rightGainDb": 0.0, "channelsLinked": True},
                                }
                            ],
                        }
                    },
                }
            ],
            "workspace": {
                "diffscope": {
                    "editorVersion": "0.1.0",
                    "loop": {"enabled": False, "start": 0, "length": 1920},
                    "master": {"multiChannelOutput": False},
                    "keySignatures": [{"pos": 0, "mode": 2741, "tonality": 0, "accidentalType": 1}],
                    "audioDSP": [],
                    "embeddedAudio": {
                        "0123456789abcdef0123456789abcdef": base64.b64encode(b"wvpk-test-payload").decode("ascii")
                    },
                }
            },
        },
    }


class DspxToolTests(unittest.TestCase):
    def test_valid_project_passes_schema_and_semantic_validation(self) -> None:
        report = dspx_tool.validate_document(make_valid_project())
        self.assertTrue(report["valid"], msg=report)
        self.assertTrue(report["schemaValidated"])
        self.assertEqual(report["errorCount"], 0)
        self.assertEqual(report["warningCount"], 0)

    def test_pack_unpack_roundtrip_compressed_and_plain(self) -> None:
        project = make_valid_project()
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "src.json"
            packed = tmp_path / "packed.dspx"
            plain = tmp_path / "plain.dspx"
            unpacked = tmp_path / "unpacked.json"
            src.write_text(json.dumps(project), encoding="utf-8")

            self.assertEqual(dspx_tool.main(["pack", str(src), "-o", str(packed), "--validate"]), 0)
            self.assertTrue(dspx_tool.is_zstd(packed.read_bytes()))

            self.assertEqual(dspx_tool.main(["pack", str(src), "-o", str(plain), "--no-compress"]), 0)
            self.assertFalse(dspx_tool.is_zstd(plain.read_bytes()))

            self.assertEqual(dspx_tool.main(["unpack", str(packed), "-o", str(unpacked)]), 0)
            self.assertEqual(json.loads(unpacked.read_text(encoding="utf-8")), project)

    def test_inspect_and_query_strip_heavy(self) -> None:
        project = make_valid_project()
        with tempfile.TemporaryDirectory() as tmp:
            dspx_file = Path(tmp) / "test.dspx"
            dspx_file.write_bytes(dspx_tool.compress_zstd(json.dumps(project).encode("utf-8")))

            buf = io.StringIO()
            with redirect_stdout(buf):
                code = dspx_tool.main(["inspect", str(dspx_file)])
            self.assertEqual(code, 0)
            summary = json.loads(buf.getvalue())
            self.assertTrue(summary["compressed"])
            self.assertEqual(summary["trackCount"], 1)
            self.assertEqual(
                summary["diffscope"]["embeddedAudio"]["0123456789abcdef0123456789abcdef"]["format"],
                "wavpack",
            )
            self.assertEqual(summary["tracks"][0]["clips"][0]["params"]["pitch"]["original"]["freeSamples"], 40)

            qbuf = io.StringIO()
            with redirect_stdout(qbuf):
                code = dspx_tool.main(["query", str(dspx_file), "content.tracks[0].clips[0].params.pitch", "--strip-heavy"])
            self.assertEqual(code, 0)
            queried = json.loads(qbuf.getvalue())
            self.assertTrue(queried["original"][0]["values"]["_truncated"])
            self.assertEqual(queried["original"][0]["values"]["length"], 40)

    def test_semantic_errors_caught(self) -> None:
        bad = make_valid_project()
        bad["content"]["timeline"]["tempos"].append({"pos": 0, "value": 140.0})
        bad["content"]["workspace"]["diffscope"]["keySignatures"].append(
            {"pos": 0, "mode": 5000, "tonality": 12, "accidentalType": 2}
        )
        bad["content"]["tracks"][0]["clips"][0]["sources"]["mix"][0]["ratio"] = [0.6, 0.5]
        bad["content"]["tracks"][0]["clips"][0]["params"]["pitch"]["original"][0]["start"] = 3
        bad["content"]["workspace"]["diffscope"]["embeddedAudio"] = {}

        report = dspx_tool.validate_document(bad)
        self.assertFalse(report["valid"])
        joined = "\n".join(report["errors"])
        self.assertIn("duplicate tempo position", joined)
        self.assertIn("duplicate key signature position", joined)
        self.assertIn("sum of weights", joined)
        self.assertIn("multiple of 5", joined)
        self.assertIn("missing entry for referenced embeddedKey", joined)

    def test_diffsinger_param_conversions_roundtrip(self) -> None:
        cases = {
            "pitch": [0.0, 6000.0, 6900.0, 12800.0],
            "expressiveness": [0.0, 0.5, 1.0],
            "energy": [-96.0, -24.0, -6.0, 0.0],
            "breathiness": [-96.0, -12.0, 0.0],
            "voicing": [-96.0, -3.0, 0.0],
            "tension": [-10.0, -4.5, 0.0, 4.5, 10.0],
            "mouth_opening": [0.0, 0.4, 1.0],
            "gender": [-1.0, 0.0, 0.25, 1.0],
            "velocity": [0.5, 1.0, 1.5, 2.0],
            "tone_shift": [-1200.0, 0.0, 300.0, 1200.0],
        }
        for param_id, values in cases.items():
            for val in values:
                norm = dspx_tool.display_to_norm(param_id, val)
                self.assertGreaterEqual(norm, -1e-12)
                self.assertLessEqual(norm, 1.0 + 1e-12)
                recovered = dspx_tool.norm_to_display(param_id, norm)
                self.assertTrue(math.isclose(recovered, val, abs_tol=1e-6), msg=(param_id, val, norm, recovered))

        buf = io.StringIO()
        with redirect_stdout(buf):
            code = dspx_tool.main(["convert-param", "pitch", "--to-dspx", "6000"])
        self.assertEqual(code, 0)
        res = json.loads(buf.getvalue())
        self.assertEqual(res["dspxInt"], 3780000)
        self.assertAlmostEqual(res["midiSemitones"], 60.0)


if __name__ == "__main__":
    unittest.main()
