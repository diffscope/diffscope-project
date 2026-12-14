#!/usr/bin/env python3
"""Utility for inspecting, querying, validating, packing, and unpacking DSPX 1.0.0 files."""

from __future__ import annotations

import argparse
import base64
import binascii
import json
import math
import re
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

ZSTD_MAGIC = b"\x28\xb5\x2f\xfd"
INT32_MIN = -2147483648
INT32_MAX = 2147483647
MAX_NUMERATOR = INT32_MAX // 1920
PARAM_SCALE = 8064000
SCHEMA_URL = "https://dspx.diffscope.org/schema/1.0.0/dspx.schema.json"
EMBEDDED_KEY_RE = re.compile(r"^[0-9a-f]{32}$")
VALID_DENOMINATORS = frozenset({1, 2, 4, 8, 16, 32, 64, 128})
VALID_INTERP = frozenset({"none", "linear", "hermite"})

SCRIPT_DIR = Path(__file__).resolve().parent
DEFAULT_SCHEMA_PATH = SCRIPT_DIR.parent / "references" / "spec" / "dspx.schema.json"


class DspxToolError(RuntimeError):
    """Raised on operational errors in dspx_tool."""


def is_zstd(data: bytes) -> bool:
    return len(data) >= 4 and data[:4] == ZSTD_MAGIC


def decompress_zstd(data: bytes) -> bytes:
    try:
        from compression import zstd as stdlib_zstd  # type: ignore[import-not-found]

        return stdlib_zstd.decompress(data)
    except ImportError:
        pass

    try:
        import zstandard  # type: ignore[import-not-found]

        dctx = zstandard.ZstdDecompressor()
        with dctx.stream_reader(data) as reader:
            return reader.read()
    except ImportError:
        pass

    try:
        import pyzstd  # type: ignore[import-not-found]

        return pyzstd.decompress(data)
    except ImportError:
        pass

    zstd_bin = shutil.which("zstd")
    if zstd_bin:
        proc = subprocess.run(
            [zstd_bin, "-d", "-c"],
            input=data,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            check=False,
        )
        if proc.returncode != 0:
            raise DspxToolError(f"zstd decompression failed: {proc.stderr.decode('utf-8', errors='replace').strip()}")
        return proc.stdout

    raise DspxToolError(
        "No Zstandard decoder available. Install the Python 'zstandard' package, use Python 3.14+, or install the 'zstd' CLI."
    )


def compress_zstd(data: bytes, level: int = 3) -> bytes:
    try:
        from compression import zstd as stdlib_zstd  # type: ignore[import-not-found]

        return stdlib_zstd.compress(data, level=level)
    except ImportError:
        pass

    try:
        import zstandard  # type: ignore[import-not-found]

        cctx = zstandard.ZstdCompressor(level=level)
        return cctx.compress(data)
    except ImportError:
        pass

    try:
        import pyzstd  # type: ignore[import-not-found]

        return pyzstd.compress(data, level_or_option=level)
    except ImportError:
        pass

    zstd_bin = shutil.which("zstd")
    if zstd_bin:
        proc = subprocess.run(
            [zstd_bin, f"-{level}", "-c"],
            input=data,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            check=False,
        )
        if proc.returncode != 0:
            raise DspxToolError(f"zstd compression failed: {proc.stderr.decode('utf-8', errors='replace').strip()}")
        return proc.stdout

    raise DspxToolError(
        "No Zstandard encoder available. Install the Python 'zstandard' package, use Python 3.14+, or install the 'zstd' CLI."
    )


def load_dspx_file(path: Path) -> tuple[Any, bool, int, int]:
    raw = path.read_bytes()
    compressed = is_zstd(raw)
    payload = decompress_zstd(raw) if compressed else raw
    try:
        text = payload.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise DspxToolError(f"File is not valid UTF-8 JSON: {exc}") from exc
    try:
        doc = json.loads(text)
    except json.JSONDecodeError as exc:
        raise DspxToolError(f"Invalid JSON at line {exc.lineno}, column {exc.colno}: {exc.msg}") from exc
    return doc, compressed, len(raw), len(payload)


def is_strict_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def is_finite_number(value: Any) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def detect_audio_magic(b64_text: str) -> str:
    try:
        prefix = base64.b64decode(b64_text[:32], validate=False)
    except (binascii.Error, ValueError):
        return "invalid-base64"
    if prefix.startswith(b"wvpk"):
        return "wavpack"
    if prefix.startswith(b"OggS"):
        return "ogg"
    return "unknown"


def summarize_curve_list(curves: Any) -> dict[str, int]:
    if not isinstance(curves, list):
        return {"curveCount": 0, "freeCurves": 0, "freeSamples": 0, "anchorCurves": 0, "anchorNodes": 0}
    free_curves = 0
    free_samples = 0
    anchor_curves = 0
    anchor_nodes = 0
    for curve in curves:
        if not isinstance(curve, dict):
            continue
        ctype = curve.get("type")
        if ctype == "free":
            free_curves += 1
            values = curve.get("values")
            if isinstance(values, list):
                free_samples += len(values)
        elif ctype == "anchor":
            anchor_curves += 1
            nodes = curve.get("nodes")
            if isinstance(nodes, list):
                anchor_nodes += len(nodes)
    return {
        "curveCount": len(curves),
        "freeCurves": free_curves,
        "freeSamples": free_samples,
        "anchorCurves": anchor_curves,
        "anchorNodes": anchor_nodes,
    }


def summarize_singer(singer: Any) -> Any:
    if not isinstance(singer, dict):
        return singer
    stype = singer.get("type")
    if stype == "single":
        return {"type": "single", "id": singer.get("id"), "extra": singer.get("extra")}
    if stype == "mixed":
        ws_ds = singer.get("workspace", {}).get("diffscope", {}) if isinstance(singer.get("workspace"), dict) else {}
        return {
            "type": "mixed",
            "name": ws_ds.get("name") if isinstance(ws_ds, dict) else None,
            "ratio": singer.get("ratio"),
            "singers": [summarize_singer(child) for child in singer.get("singers", [])]
            if isinstance(singer.get("singers"), list)
            else [],
        }
    return {"type": stype}


def summarize_dsp_list(dsps: Any) -> list[dict[str, Any]]:
    if not isinstance(dsps, list):
        return []
    result = []
    for item in dsps:
        if isinstance(item, dict):
            result.append({"id": item.get("id"), "enabled": item.get("enabled")})
    return result


def build_summary(doc: Any, compressed: bool, file_bytes: int, json_bytes: int) -> dict[str, Any]:
    if not isinstance(doc, dict):
        return {"error": "Root document is not a JSON object", "compressed": compressed, "fileBytes": file_bytes}

    content = doc.get("content") if isinstance(doc.get("content"), dict) else {}
    global_meta = content.get("global") if isinstance(content.get("global"), dict) else {}
    master = content.get("master") if isinstance(content.get("master"), dict) else {}
    timeline = content.get("timeline") if isinstance(content.get("timeline"), dict) else {}
    tracks = content.get("tracks") if isinstance(content.get("tracks"), list) else []
    root_ws = content.get("workspace") if isinstance(content.get("workspace"), dict) else {}
    root_ds = root_ws.get("diffscope") if isinstance(root_ws.get("diffscope"), dict) else {}

    embedded_summary: dict[str, Any] = {}
    raw_embedded = root_ds.get("embeddedAudio")
    if isinstance(raw_embedded, dict):
        for key, value in raw_embedded.items():
            if isinstance(value, str):
                embedded_summary[key] = {
                    "base64Length": len(value),
                    "approxBytes": (len(value) * 3) // 4,
                    "format": detect_audio_magic(value),
                }
            else:
                embedded_summary[key] = {"invalidType": type(value).__name__}

    track_summaries = []
    for track_idx, track in enumerate(tracks):
        if not isinstance(track, dict):
            continue
        t_ws = track.get("workspace") if isinstance(track.get("workspace"), dict) else {}
        t_ds = t_ws.get("diffscope") if isinstance(t_ws.get("diffscope"), dict) else {}
        clips = track.get("clips") if isinstance(track.get("clips"), list) else []
        clip_summaries = []
        for clip_idx, clip in enumerate(clips):
            if not isinstance(clip, dict):
                continue
            ctype = clip.get("type")
            ctime = clip.get("time") if isinstance(clip.get("time"), dict) else {}
            c_ws = clip.get("workspace") if isinstance(clip.get("workspace"), dict) else {}
            c_ds = c_ws.get("diffscope") if isinstance(c_ws.get("diffscope"), dict) else {}
            pos = ctime.get("pos", 0)
            clip_start = ctime.get("clipStart", 0)
            clip_len = ctime.get("clipLen", 0)
            entry: dict[str, Any] = {
                "index": clip_idx,
                "type": ctype,
                "name": clip.get("name"),
                "time": ctime,
                "control": clip.get("control"),
            }
            if is_strict_int(pos) and is_strict_int(clip_start) and is_strict_int(clip_len):
                entry["contentStartProjectTick"] = pos - clip_start
                entry["visibleProjectRange"] = [pos, pos + clip_len]
            if ctype == "audio":
                entry["path"] = clip.get("path")
                if "audio" in c_ds:
                    entry["diffscopeAudio"] = c_ds["audio"]
            elif ctype == "singing":
                notes = clip.get("notes") if isinstance(clip.get("notes"), list) else []
                params = clip.get("params") if isinstance(clip.get("params"), dict) else {}
                sources = clip.get("sources")
                entry["defaultLanguage"] = c_ds.get("defaultLanguage")
                entry["noteCount"] = len(notes)
                if notes:
                    positions = [n.get("pos") for n in notes if isinstance(n, dict) and is_strict_int(n.get("pos"))]
                    ends = [
                        n["pos"] + n["length"]
                        for n in notes
                        if isinstance(n, dict) and is_strict_int(n.get("pos")) and is_strict_int(n.get("length"))
                    ]
                    if positions and ends:
                        entry["noteContentSpan"] = [min(positions), max(ends)]
                if isinstance(sources, dict):
                    entry["sources"] = {
                        "category": sources.get("category"),
                        "singers": [summarize_singer(s) for s in sources.get("singers", [])]
                        if isinstance(sources.get("singers"), list)
                        else [],
                        "mixAnchorCount": len(sources.get("mix", [])) if isinstance(sources.get("mix"), list) else 0,
                    }
                else:
                    entry["sources"] = sources
                param_summary = {}
                for pid, pval in params.items():
                    if isinstance(pval, dict):
                        param_summary[pid] = {
                            layer: summarize_curve_list(pval.get(layer))
                            for layer in ("original", "transform", "edited")
                        }
                entry["params"] = param_summary
            clip_summaries.append(entry)

        track_summaries.append(
            {
                "index": track_idx,
                "name": track.get("name"),
                "control": track.get("control"),
                "colorId": t_ds.get("colorId"),
                "height": t_ds.get("height"),
                "audioDSP": summarize_dsp_list(t_ds.get("audioDSP")),
                "clipCount": len(clips),
                "clips": clip_summaries,
            }
        )

    labels = timeline.get("labels") if isinstance(timeline.get("labels"), list) else []
    return {
        "compressed": compressed,
        "fileBytes": file_bytes,
        "jsonBytes": json_bytes,
        "version": doc.get("version"),
        "schema": doc.get("$schema"),
        "global": global_meta,
        "master": {
            "control": master.get("control"),
            "multiChannelOutput": root_ds.get("master", {}).get("multiChannelOutput")
            if isinstance(root_ds.get("master"), dict)
            else None,
            "audioDSP": summarize_dsp_list(root_ds.get("audioDSP")),
        },
        "diffscope": {
            "editorVersion": root_ds.get("editorVersion"),
            "loop": root_ds.get("loop"),
            "keySignatures": root_ds.get("keySignatures"),
            "embeddedAudio": embedded_summary,
            "otherWorkspaceNamespaces": [k for k in root_ws.keys() if k != "diffscope"],
        },
        "timeline": {
            "tempos": timeline.get("tempos"),
            "timeSignatures": timeline.get("timeSignatures"),
            "labelCount": len(labels),
            "labels": labels[:20],
        },
        "trackCount": len(tracks),
        "tracks": track_summaries,
    }


def resolve_path(doc: Any, path_expr: str) -> Any:
    expr = path_expr.strip()
    if expr.startswith("$"):
        expr = expr[1:]
    if expr.startswith("."):
        expr = expr[1:]
    if not expr:
        return doc

    tokens = re.findall(r"[^.\[\]]+|\[\d+\]", expr)
    current = doc
    for token in tokens:
        if token.startswith("[") and token.endswith("]"):
            idx = int(token[1:-1])
            if not isinstance(current, list) or idx < 0 or idx >= len(current):
                raise DspxToolError(f"Index {idx} out of range while resolving '{path_expr}'")
            current = current[idx]
        else:
            if not isinstance(current, dict) or token not in current:
                raise DspxToolError(f"Key '{token}' not found while resolving '{path_expr}'")
            current = current[token]
    return current


def strip_heavy(value: Any, max_array: int, key_name: str | None = None) -> Any:
    if isinstance(value, dict):
        if key_name == "embeddedAudio":
            return {
                k: f"<base64:{len(v)} chars, {detect_audio_magic(v)}>" if isinstance(v, str) else v
                for k, v in value.items()
            }
        return {k: strip_heavy(v, max_array, k) for k, v in value.items()}
    if isinstance(value, list):
        if key_name == "values" and len(value) > max_array and all(is_strict_int(x) for x in value[:5]):
            return {
                "_truncated": True,
                "length": len(value),
                "min": min(value),
                "max": max(value),
                "head": value[: min(5, max_array)],
                "tail": value[-min(5, max_array) :],
            }
        return [strip_heavy(item, max_array) for item in value]
    return value


def _check_int32(errors: list[str], path: str, value: Any, minimum: int = 0, maximum: int = INT32_MAX) -> bool:
    if not is_strict_int(value):
        errors.append(f"{path}: expected integer, got {type(value).__name__}")
        return False
    if value < minimum or value > maximum:
        errors.append(f"{path}: integer {value} out of range [{minimum}, {maximum}]")
        return False
    return True


def _check_control(errors: list[str], path: str, value: Any, is_track: bool = False) -> None:
    if not isinstance(value, dict):
        errors.append(f"{path}: expected object")
        return
    expected = {"gain", "pan", "mute", "solo"} if is_track else {"gain", "pan", "mute"}
    missing = expected - set(value.keys())
    extra = set(value.keys()) - expected
    if missing:
        errors.append(f"{path}: missing required keys {sorted(missing)}")
    if extra:
        errors.append(f"{path}: unexpected keys {sorted(extra)}")
    gain = value.get("gain")
    if not is_finite_number(gain):
        errors.append(f"{path}.gain: expected finite number")
    else:
        try:
            linear = 10.0 ** (gain / 20.0)
            if not math.isfinite(linear):
                errors.append(f"{path}.gain: 10^(gain/20) overflows finite float")
        except OverflowError:
            errors.append(f"{path}.gain: 10^(gain/20) overflows finite float")
    pan = value.get("pan")
    if not is_finite_number(pan) or pan < -1 or pan > 1:
        errors.append(f"{path}.pan: expected number in [-1, 1]")
    if not isinstance(value.get("mute"), bool):
        errors.append(f"{path}.mute: expected boolean")
    if is_track and not isinstance(value.get("solo"), bool):
        errors.append(f"{path}.solo: expected boolean")


def _check_ratio(errors: list[str], path: str, ratio: Any, singer_count: int | None) -> None:
    if not isinstance(ratio, list):
        errors.append(f"{path}: expected array")
        return
    total = 0.0
    for idx, item in enumerate(ratio):
        if not is_finite_number(item) or item < 0.0 or item > 1.0:
            errors.append(f"{path}[{idx}]: expected number in [0, 1]")
        else:
            total += float(item)
    if total > 1.0 + 1e-12:
        errors.append(f"{path}: sum of weights {total} exceeds 1")
    if singer_count is not None:
        expected_len = max(0, singer_count - 1)
        if len(ratio) != expected_len:
            errors.append(f"{path}: expected length {expected_len} for {singer_count} singers, got {len(ratio)}")


def _check_audio_dsp_list(errors: list[str], warnings: list[str], path: str, value: Any) -> None:
    if not isinstance(value, list):
        errors.append(f"{path}: expected array")
        return
    for idx, item in enumerate(value):
        epath = f"{path}[{idx}]"
        if not isinstance(item, dict):
            errors.append(f"{epath}: expected object")
            continue
        expected = {"id", "data", "enabled"}
        missing = expected - set(item.keys())
        extra = set(item.keys()) - expected
        if missing:
            errors.append(f"{epath}: missing required keys {sorted(missing)}")
        if extra:
            errors.append(f"{epath}: unexpected keys {sorted(extra)}")
        dsp_id = item.get("id")
        if not isinstance(dsp_id, str):
            errors.append(f"{epath}.id: expected string")
        if not isinstance(item.get("enabled"), bool):
            errors.append(f"{epath}.enabled: expected boolean")
        data = item.get("data")
        if dsp_id == "org.diffscope.equalizer" and isinstance(data, dict):
            bands = data.get("bands")
            if isinstance(bands, list) and len(bands) > 16:
                warnings.append(f"{epath}.data.bands: {len(bands)} bands exceeds DiffScope limit of 16")
            if isinstance(bands, list):
                for bidx, band in enumerate(bands):
                    if isinstance(band, dict):
                        btype = band.get("type")
                        if btype is not None and btype not in {"bell", "lowShelf", "highShelf"}:
                            warnings.append(f"{epath}.data.bands[{bidx}].type: unknown band type '{btype}'")


def _check_workspace(
    errors: list[str],
    warnings: list[str],
    path: str,
    ws: Any,
    scope_kind: str,
    referenced_embedded_keys: set[str],
) -> None:
    if not isinstance(ws, dict):
        errors.append(f"{path}: expected object")
        return
    for ns, ns_val in ws.items():
        if not isinstance(ns_val, dict):
            errors.append(f"{path}.{ns}: workspace namespace value must be an object")
    ds = ws.get("diffscope")
    if not isinstance(ds, dict):
        return
    dpath = f"{path}.diffscope"

    if scope_kind == "root":
        if "editorVersion" in ds and not isinstance(ds["editorVersion"], str):
            errors.append(f"{dpath}.editorVersion: expected string")
        if "loop" in ds:
            loop = ds["loop"]
            if not isinstance(loop, dict):
                errors.append(f"{dpath}.loop: expected object")
            else:
                if "enabled" in loop and not isinstance(loop["enabled"], bool):
                    errors.append(f"{dpath}.loop.enabled: expected boolean")
                start = loop.get("start", 0)
                length = loop.get("length", 1920)
                ok_s = _check_int32(errors, f"{dpath}.loop.start", start, 0, INT32_MAX) if "start" in loop else True
                ok_l = _check_int32(errors, f"{dpath}.loop.length", length, 1, INT32_MAX) if "length" in loop else True
                if ok_s and ok_l and start + length > INT32_MAX:
                    errors.append(f"{dpath}.loop: start + length overflows int32")
        if "master" in ds:
            master_ds = ds["master"]
            if not isinstance(master_ds, dict):
                errors.append(f"{dpath}.master: expected object")
            elif "multiChannelOutput" in master_ds and not isinstance(master_ds["multiChannelOutput"], bool):
                errors.append(f"{dpath}.master.multiChannelOutput: expected boolean")
        if "keySignatures" in ds:
            ks_list = ds["keySignatures"]
            if not isinstance(ks_list, list):
                errors.append(f"{dpath}.keySignatures: expected array")
            else:
                seen_pos: set[int] = set()
                for idx, ks in enumerate(ks_list):
                    kpath = f"{dpath}.keySignatures[{idx}]"
                    if not isinstance(ks, dict):
                        errors.append(f"{kpath}: expected object")
                        continue
                    expected = {"pos", "mode", "tonality", "accidentalType"}
                    missing = expected - set(ks.keys())
                    extra = set(ks.keys()) - expected
                    if missing:
                        errors.append(f"{kpath}: missing keys {sorted(missing)}")
                    if extra:
                        errors.append(f"{kpath}: unexpected keys {sorted(extra)}")
                    if _check_int32(errors, f"{kpath}.pos", ks.get("pos"), 0, INT32_MAX):
                        if ks["pos"] in seen_pos:
                            errors.append(f"{kpath}.pos: duplicate key signature position {ks['pos']}")
                        seen_pos.add(ks["pos"])
                    _check_int32(errors, f"{kpath}.mode", ks.get("mode"), 0, 4095)
                    _check_int32(errors, f"{kpath}.tonality", ks.get("tonality"), 0, 11)
                    if ks.get("accidentalType") not in {0, 1} or isinstance(ks.get("accidentalType"), bool):
                        errors.append(f"{kpath}.accidentalType: expected 0 (Flat) or 1 (Sharp)")
        if "audioDSP" in ds:
            _check_audio_dsp_list(errors, warnings, f"{dpath}.audioDSP", ds["audioDSP"])
        if "embeddedAudio" in ds:
            emb = ds["embeddedAudio"]
            if not isinstance(emb, dict):
                errors.append(f"{dpath}.embeddedAudio: expected object")
            else:
                for key, val in emb.items():
                    if not EMBEDDED_KEY_RE.match(key):
                        errors.append(f"{dpath}.embeddedAudio['{key}']: key must be 32 lowercase hex characters")
                    if not isinstance(val, str):
                        errors.append(f"{dpath}.embeddedAudio['{key}']: value must be a base64 string")
                    else:
                        try:
                            base64.b64decode(val, validate=True)
                        except (binascii.Error, ValueError):
                            errors.append(f"{dpath}.embeddedAudio['{key}']: invalid base64 payload")
    elif scope_kind == "track":
        if "colorId" in ds:
            _check_int32(errors, f"{dpath}.colorId", ds["colorId"], INT32_MIN, INT32_MAX)
        if "height" in ds:
            if not is_finite_number(ds["height"]) or ds["height"] <= 0:
                errors.append(f"{dpath}.height: expected finite number > 0")
        if "audioDSP" in ds:
            _check_audio_dsp_list(errors, warnings, f"{dpath}.audioDSP", ds["audioDSP"])
    elif scope_kind == "audioClip":
        if "audio" in ds:
            audio_meta = ds["audio"]
            if not isinstance(audio_meta, dict):
                errors.append(f"{dpath}.audio: expected object")
            else:
                emb_key = audio_meta.get("embeddedKey")
                if emb_key is not None:
                    if not isinstance(emb_key, str):
                        errors.append(f"{dpath}.audio.embeddedKey: expected string")
                    elif emb_key:
                        if not EMBEDDED_KEY_RE.match(emb_key):
                            errors.append(f"{dpath}.audio.embeddedKey: must be 32 lowercase hex characters")
                        referenced_embedded_keys.add(emb_key)
                for field in ("relativeDir", "formatEntryClassName", "userData", "digest"):
                    if field in audio_meta and not isinstance(audio_meta[field], str):
                        errors.append(f"{dpath}.audio.{field}: expected string")
    elif scope_kind == "singingClip":
        if "defaultLanguage" in ds and not isinstance(ds["defaultLanguage"], str):
            errors.append(f"{dpath}.defaultLanguage: expected string")
    elif scope_kind == "singer":
        if "name" in ds and not isinstance(ds["name"], str):
            errors.append(f"{dpath}.name: expected string")


def _check_singer(errors: list[str], warnings: list[str], path: str, singer: Any, ref_keys: set[str]) -> None:
    if not isinstance(singer, dict):
        errors.append(f"{path}: expected object")
        return
    stype = singer.get("type")
    if stype == "single":
        expected = {"type", "id", "extra", "workspace"}
        missing = expected - set(singer.keys())
        extra = set(singer.keys()) - expected
        if missing:
            errors.append(f"{path}: missing keys {sorted(missing)}")
        if extra:
            errors.append(f"{path}: unexpected keys {sorted(extra)}")
        if not isinstance(singer.get("id"), str):
            errors.append(f"{path}.id: expected string")
        _check_workspace(errors, warnings, f"{path}.workspace", singer.get("workspace"), "singer", ref_keys)
    elif stype == "mixed":
        expected = {"type", "singers", "ratio", "extra", "workspace"}
        missing = expected - set(singer.keys())
        extra = set(singer.keys()) - expected
        if missing:
            errors.append(f"{path}: missing keys {sorted(missing)}")
        if extra:
            errors.append(f"{path}: unexpected keys {sorted(extra)}")
        children = singer.get("singers")
        if not isinstance(children, list) or len(children) < 1:
            errors.append(f"{path}.singers: expected non-empty array")
            _check_ratio(errors, f"{path}.ratio", singer.get("ratio"), None)
        else:
            for idx, child in enumerate(children):
                _check_singer(errors, warnings, f"{path}.singers[{idx}]", child, ref_keys)
            _check_ratio(errors, f"{path}.ratio", singer.get("ratio"), len(children))
        _check_workspace(errors, warnings, f"{path}.workspace", singer.get("workspace"), "singer", ref_keys)
    else:
        errors.append(f"{path}.type: expected 'single' or 'mixed'")


def _check_params(errors: list[str], warnings: list[str], path: str, params: Any) -> None:
    if not isinstance(params, dict):
        errors.append(f"{path}: expected object")
        return
    for pid, pval in params.items():
        ppath = f"{path}.{pid}"
        if not pid:
            errors.append(f"{ppath}: parameter ID must be non-empty")
        if not isinstance(pval, dict):
            errors.append(f"{ppath}: expected object")
            continue
        expected = {"original", "transform", "edited"}
        missing = expected - set(pval.keys())
        extra = set(pval.keys()) - expected
        if missing:
            errors.append(f"{ppath}: missing keys {sorted(missing)}")
        if extra:
            errors.append(f"{ppath}: unexpected keys {sorted(extra)}")
        for layer in ("original", "transform", "edited"):
            curves = pval.get(layer)
            lpath = f"{ppath}.{layer}"
            if not isinstance(curves, list):
                errors.append(f"{lpath}: expected array")
                continue
            seen_anchor_x: set[int] = set()
            for cidx, curve in enumerate(curves):
                cpath = f"{lpath}[{cidx}]"
                if not isinstance(curve, dict):
                    errors.append(f"{cpath}: expected object")
                    continue
                ctype = curve.get("type")
                if ctype == "free":
                    expected_c = {"type", "start", "step", "values"}
                    if set(curve.keys()) != expected_c:
                        errors.append(f"{cpath}: expected exact keys {sorted(expected_c)}")
                    start = curve.get("start")
                    if _check_int32(errors, f"{cpath}.start", start, INT32_MIN, INT32_MAX):
                        if start < 0 or start % 5 != 0:
                            errors.append(f"{cpath}.start: DiffScope requires non-negative multiple of 5, got {start}")
                    if curve.get("step") != 5 or isinstance(curve.get("step"), bool):
                        errors.append(f"{cpath}.step: must be 5")
                    values = curve.get("values")
                    if not isinstance(values, list):
                        errors.append(f"{cpath}.values: expected array")
                    else:
                        if is_strict_int(start) and start + len(values) * 5 > INT32_MAX:
                            errors.append(f"{cpath}: start + len(values) * 5 overflows int32")
                        for vidx, sample in enumerate(values):
                            if not is_strict_int(sample) or sample < INT32_MIN or sample > INT32_MAX:
                                errors.append(f"{cpath}.values[{vidx}]: expected int32")
                                break
                elif ctype == "anchor":
                    expected_c = {"type", "start", "nodes"}
                    if set(curve.keys()) != expected_c:
                        errors.append(f"{cpath}: expected exact keys {sorted(expected_c)}")
                    start = curve.get("start")
                    ok_start = _check_int32(errors, f"{cpath}.start", start, INT32_MIN, INT32_MAX)
                    nodes = curve.get("nodes")
                    if not isinstance(nodes, list):
                        errors.append(f"{cpath}.nodes: expected array")
                        continue
                    prev_x = -1
                    for nidx, node in enumerate(nodes):
                        npath = f"{cpath}.nodes[{nidx}]"
                        if not isinstance(node, dict):
                            errors.append(f"{npath}: expected object")
                            continue
                        if set(node.keys()) != {"x", "y", "interp"}:
                            errors.append(f"{npath}: expected exact keys ['interp', 'x', 'y']")
                        ok_x = _check_int32(errors, f"{npath}.x", node.get("x"), 0, INT32_MAX)
                        _check_int32(errors, f"{npath}.y", node.get("y"), INT32_MIN, INT32_MAX)
                        if node.get("interp") not in VALID_INTERP:
                            errors.append(f"{npath}.interp: expected one of {sorted(VALID_INTERP)}")
                        if ok_x:
                            nx = node["x"]
                            if nx <= prev_x:
                                errors.append(f"{npath}.x: anchor node x values must be strictly increasing")
                            prev_x = nx
                            if ok_start:
                                abs_x = start + nx
                                if abs_x < 0 or abs_x > INT32_MAX:
                                    errors.append(f"{npath}: start + x ({abs_x}) out of range [0, {INT32_MAX}]")
                                elif abs_x in seen_anchor_x:
                                    errors.append(f"{npath}: duplicate absolute anchor position {abs_x} in {lpath}")
                                else:
                                    seen_anchor_x.add(abs_x)
                    if nodes and isinstance(nodes[-1], dict) and nodes[-1].get("interp") != "none":
                        warnings.append(f"{cpath}.nodes[-1].interp: final anchor node should use 'none'")
                else:
                    errors.append(f"{cpath}.type: expected 'free' or 'anchor'")


def validate_document(doc: Any, schema_path: Path | None = DEFAULT_SCHEMA_PATH, run_schema: bool = True) -> dict[str, Any]:
    errors: list[str] = []
    warnings: list[str] = []
    schema_validated = False

    if run_schema and schema_path and schema_path.is_file():
        try:
            import jsonschema  # type: ignore[import-not-found]

            schema = json.loads(schema_path.read_text(encoding="utf-8"))
            validator_cls = getattr(jsonschema, "Draft202012Validator", jsonschema.validators.validator_for(schema))
            validator = validator_cls(schema)
            for err in sorted(validator.iter_errors(doc), key=lambda e: list(e.absolute_path)):
                loc = "$" + "".join(
                    f"[{p}]" if isinstance(p, int) else f".{p}" for p in err.absolute_path
                )
                errors.append(f"[schema] {loc}: {err.message}")
            schema_validated = True
        except ImportError:
            warnings.append("Python 'jsonschema' package is not installed; ran built-in structural and semantic validator only.")

    if not isinstance(doc, dict):
        errors.append("$: root must be a JSON object")
        return {"valid": False, "schemaValidated": schema_validated, "errors": errors, "warnings": warnings}

    allowed_root = {"version", "content", "$schema"}
    for key in ("version", "content"):
        if key not in doc:
            errors.append(f"$: missing required key '{key}'")
    extra_root = set(doc.keys()) - allowed_root
    if extra_root:
        errors.append(f"$: unexpected root keys {sorted(extra_root)}")
    if doc.get("version") != "1.0.0":
        errors.append(f"$.version: expected '1.0.0', got {doc.get('version')!r}")
    if "$schema" in doc and not isinstance(doc["$schema"], str):
        errors.append("$.$schema: expected string")

    content = doc.get("content")
    if not isinstance(content, dict):
        errors.append("$.content: expected object")
        return {"valid": False, "schemaValidated": schema_validated, "errors": errors, "warnings": warnings}

    expected_content = {"global", "master", "timeline", "tracks", "workspace"}
    missing_c = expected_content - set(content.keys())
    extra_c = set(content.keys()) - expected_content
    if missing_c:
        errors.append(f"$.content: missing keys {sorted(missing_c)}")
    if extra_c:
        errors.append(f"$.content: unexpected keys {sorted(extra_c)}")

    global_obj = content.get("global")
    if isinstance(global_obj, dict):
        for field in ("author", "name", "editorId", "editorName"):
            if not isinstance(global_obj.get(field), str):
                errors.append(f"$.content.global.{field}: expected string")
        _check_int32(errors, "$.content.global.centShift", global_obj.get("centShift"), -50, 50)
    else:
        errors.append("$.content.global: expected object")

    master_obj = content.get("master")
    if isinstance(master_obj, dict):
        _check_control(errors, "$.content.master.control", master_obj.get("control"), is_track=False)
    else:
        errors.append("$.content.master: expected object")

    timeline = content.get("timeline")
    if isinstance(timeline, dict):
        tempos = timeline.get("tempos")
        if isinstance(tempos, list):
            seen_tempo_pos: set[int] = set()
            for idx, tempo in enumerate(tempos):
                tpath = f"$.content.timeline.tempos[{idx}]"
                if not isinstance(tempo, dict):
                    errors.append(f"{tpath}: expected object")
                    continue
                if _check_int32(errors, f"{tpath}.pos", tempo.get("pos"), 0, INT32_MAX):
                    if tempo["pos"] in seen_tempo_pos:
                        errors.append(f"{tpath}.pos: duplicate tempo position {tempo['pos']}")
                    seen_tempo_pos.add(tempo["pos"])
                tval = tempo.get("value")
                if not is_finite_number(tval) or tval < 10 or tval > 1000:
                    errors.append(f"{tpath}.value: expected number in [10, 1000]")
        else:
            errors.append("$.content.timeline.tempos: expected array")

        tsigs = timeline.get("timeSignatures")
        if isinstance(tsigs, list):
            seen_ts_idx: set[int] = set()
            for idx, ts in enumerate(tsigs):
                tspath = f"$.content.timeline.timeSignatures[{idx}]"
                if not isinstance(ts, dict):
                    errors.append(f"{tspath}: expected object")
                    continue
                if _check_int32(errors, f"{tspath}.index", ts.get("index"), 0, INT32_MAX):
                    if ts["index"] in seen_ts_idx:
                        errors.append(f"{tspath}.index: duplicate time signature index {ts['index']}")
                    seen_ts_idx.add(ts["index"])
                _check_int32(errors, f"{tspath}.numerator", ts.get("numerator"), 1, MAX_NUMERATOR)
                if ts.get("denominator") not in VALID_DENOMINATORS or isinstance(ts.get("denominator"), bool):
                    errors.append(f"{tspath}.denominator: expected power of two in {sorted(VALID_DENOMINATORS)}")
        else:
            errors.append("$.content.timeline.timeSignatures: expected array")

        labels = timeline.get("labels")
        if isinstance(labels, list):
            for idx, label in enumerate(labels):
                lpath = f"$.content.timeline.labels[{idx}]"
                if not isinstance(label, dict):
                    errors.append(f"{lpath}: expected object")
                    continue
                _check_int32(errors, f"{lpath}.pos", label.get("pos"), 0, INT32_MAX)
                if not isinstance(label.get("text"), str):
                    errors.append(f"{lpath}.text: expected string")
        else:
            errors.append("$.content.timeline.labels: expected array")
    else:
        errors.append("$.content.timeline: expected object")

    ref_embedded_keys: set[str] = set()
    _check_workspace(errors, warnings, "$.content.workspace", content.get("workspace"), "root", ref_embedded_keys)

    tracks = content.get("tracks")
    if isinstance(tracks, list):
        for tidx, track in enumerate(tracks):
            tpath = f"$.content.tracks[{tidx}]"
            if not isinstance(track, dict):
                errors.append(f"{tpath}: expected object")
                continue
            if not isinstance(track.get("name"), str):
                errors.append(f"{tpath}.name: expected string")
            _check_control(errors, f"{tpath}.control", track.get("control"), is_track=True)
            _check_workspace(errors, warnings, f"{tpath}.workspace", track.get("workspace"), "track", ref_embedded_keys)
            clips = track.get("clips")
            if not isinstance(clips, list):
                errors.append(f"{tpath}.clips: expected array")
                continue
            for cidx, clip in enumerate(clips):
                cpath = f"{tpath}.clips[{cidx}]"
                if not isinstance(clip, dict):
                    errors.append(f"{cpath}: expected object")
                    continue
                ctype = clip.get("type")
                if ctype not in {"audio", "singing"}:
                    errors.append(f"{cpath}.type: expected 'audio' or 'singing'")
                    continue
                if not isinstance(clip.get("name"), str):
                    errors.append(f"{cpath}.name: expected string")
                _check_control(errors, f"{cpath}.control", clip.get("control"), is_track=False)
                ctime = clip.get("time")
                if isinstance(ctime, dict):
                    ok_p = _check_int32(errors, f"{cpath}.time.pos", ctime.get("pos"), 0, INT32_MAX)
                    _check_int32(errors, f"{cpath}.time.length", ctime.get("length"), 0, INT32_MAX)
                    ok_cs = _check_int32(errors, f"{cpath}.time.clipStart", ctime.get("clipStart"), 0, INT32_MAX)
                    ok_cl = _check_int32(errors, f"{cpath}.time.clipLen", ctime.get("clipLen"), 0, INT32_MAX)
                    if ok_p and ok_cl and ctime["pos"] + ctime["clipLen"] > INT32_MAX:
                        errors.append(f"{cpath}.time: pos + clipLen overflows int32")
                    if ok_cs and ok_cl and ctime["clipStart"] + ctime["clipLen"] > INT32_MAX:
                        errors.append(f"{cpath}.time: clipStart + clipLen overflows int32")
                else:
                    errors.append(f"{cpath}.time: expected object")

                if ctype == "audio":
                    if not isinstance(clip.get("path"), str):
                        errors.append(f"{cpath}.path: expected string")
                    _check_workspace(errors, warnings, f"{cpath}.workspace", clip.get("workspace"), "audioClip", ref_embedded_keys)
                else:
                    _check_workspace(errors, warnings, f"{cpath}.workspace", clip.get("workspace"), "singingClip", ref_embedded_keys)
                    notes = clip.get("notes")
                    if isinstance(notes, list):
                        for nidx, note in enumerate(notes):
                            npath = f"{cpath}.notes[{nidx}]"
                            if not isinstance(note, dict):
                                errors.append(f"{npath}: expected object")
                                continue
                            ok_np = _check_int32(errors, f"{npath}.pos", note.get("pos"), 0, INT32_MAX)
                            ok_nl = _check_int32(errors, f"{npath}.length", note.get("length"), 0, INT32_MAX)
                            if ok_np and ok_nl and note["pos"] + note["length"] > INT32_MAX:
                                errors.append(f"{npath}: pos + length overflows int32")
                            _check_int32(errors, f"{npath}.keyNum", note.get("keyNum"), 0, 127)
                            _check_int32(errors, f"{npath}.centShift", note.get("centShift"), -50, 50)
                            phonemes = note.get("phonemes")
                            if isinstance(phonemes, dict):
                                for role in ("original", "edited"):
                                    plist = phonemes.get(role)
                                    if isinstance(plist, list):
                                        seen_pstart: set[int] = set()
                                        for pidx, ph in enumerate(plist):
                                            phpath = f"{npath}.phonemes.{role}[{pidx}]"
                                            if isinstance(ph, dict) and _check_int32(
                                                errors, f"{phpath}.start", ph.get("start"), INT32_MIN, INT32_MAX
                                            ):
                                                if ph["start"] in seen_pstart:
                                                    errors.append(f"{phpath}.start: duplicate phoneme start {ph['start']}")
                                                seen_pstart.add(ph["start"])
                            _check_workspace(errors, warnings, f"{npath}.workspace", note.get("workspace"), "note", ref_embedded_keys)
                    else:
                        errors.append(f"{cpath}.notes: expected array")

                    _check_params(errors, warnings, f"{cpath}.params", clip.get("params"))

                    sources = clip.get("sources")
                    if sources is not None:
                        spath = f"{cpath}.sources"
                        if not isinstance(sources, dict):
                            errors.append(f"{spath}: expected object or null")
                        else:
                            if not isinstance(sources.get("category"), str):
                                errors.append(f"{spath}.category: expected string")
                            singers = sources.get("singers")
                            singer_count: int | None = None
                            if not isinstance(singers, list) or len(singers) < 1:
                                errors.append(f"{spath}.singers: expected non-empty array")
                            else:
                                singer_count = len(singers)
                                for sidx, singer in enumerate(singers):
                                    _check_singer(errors, warnings, f"{spath}.singers[{sidx}]", singer, ref_embedded_keys)
                                    if (
                                        sources.get("category") == "diffsinger"
                                        and isinstance(singer, dict)
                                        and singer.get("type") == "single"
                                        and not isinstance(singer.get("extra"), dict)
                                    ):
                                        warnings.append(
                                            f"{spath}.singers[{sidx}].extra: DiffSinger single singer expects a JSON object (e.g. {{}})"
                                        )
                            mix = sources.get("mix")
                            if isinstance(mix, list):
                                seen_mix_pos: set[int] = set()
                                for midx, anchor in enumerate(mix):
                                    mpath = f"{spath}.mix[{midx}]"
                                    if not isinstance(anchor, dict):
                                        errors.append(f"{mpath}: expected object")
                                        continue
                                    if _check_int32(errors, f"{mpath}.pos", anchor.get("pos"), 0, INT32_MAX):
                                        if anchor["pos"] in seen_mix_pos:
                                            errors.append(f"{mpath}.pos: duplicate dynamic mixing anchor position {anchor['pos']}")
                                        seen_mix_pos.add(anchor["pos"])
                                    _check_ratio(errors, f"{mpath}.ratio", anchor.get("ratio"), singer_count)
                            else:
                                errors.append(f"{spath}.mix: expected array")
    else:
        errors.append("$.content.tracks: expected array")

    root_ws = content.get("workspace") if isinstance(content.get("workspace"), dict) else {}
    root_ds = root_ws.get("diffscope") if isinstance(root_ws.get("diffscope"), dict) else {}
    embedded_store = root_ds.get("embeddedAudio") if isinstance(root_ds.get("embeddedAudio"), dict) else {}
    for key in sorted(ref_embedded_keys):
        if key not in embedded_store:
            errors.append(f"$.content.workspace.diffscope.embeddedAudio: missing entry for referenced embeddedKey '{key}'")
    for key in sorted(embedded_store.keys()):
        if key not in ref_embedded_keys:
            warnings.append(f"$.content.workspace.diffscope.embeddedAudio['{key}']: unreferenced by any audio clip")

    return {
        "valid": len(errors) == 0,
        "schemaValidated": schema_validated,
        "errorCount": len(errors),
        "warningCount": len(warnings),
        "errors": errors,
        "warnings": warnings,
    }


DIFFSINGER_PARAMS: dict[str, dict[str, Any]] = {
    "pitch": {"unit": "cent", "min": 0.0, "max": 12800.0, "defaultNorm": 0.0},
    "expressiveness": {"unit": "", "min": 0.0, "max": 1.0, "defaultNorm": 1.0},
    "energy": {"unit": "dB", "min": -96.0, "max": 0.0, "defaultNorm": 1.0},
    "breathiness": {"unit": "dB", "min": -96.0, "max": 0.0, "defaultNorm": 1.0},
    "voicing": {"unit": "dB", "min": -96.0, "max": 0.0, "defaultNorm": 1.0},
    "tension": {"unit": "", "min": -10.0, "max": 10.0, "defaultNorm": 0.5},
    "mouth_opening": {"unit": "", "min": 0.0, "max": 1.0, "defaultNorm": 0.0},
    "gender": {"unit": "", "min": -1.0, "max": 1.0, "defaultNorm": 0.5},
    "velocity": {"unit": "factor", "min": 0.5, "max": 2.0, "defaultNorm": 0.5},
    "tone_shift": {"unit": "cent", "min": -1200.0, "max": 1200.0, "defaultNorm": 0.5},
}


def norm_to_display(param_id: str, x: float) -> float:
    x = max(0.0, min(1.0, x))
    if param_id == "pitch":
        return 12800.0 * x
    if param_id in {"energy", "breathiness", "voicing"}:
        return -96.0 * ((1.0 - x) ** 0.8)
    if param_id == "tension":
        axis = 2.0 * x - 1.0
        return math.copysign(10.0 * (1.0 - ((1.0 - abs(axis)) ** 0.7)), axis)
    if param_id == "gender":
        return 2.0 * x - 1.0
    if param_id == "velocity":
        return 2.0 ** (2.0 * x - 1.0)
    if param_id == "tone_shift":
        return 2400.0 * x - 1200.0
    return x


def display_to_norm(param_id: str, y: float) -> float:
    meta = DIFFSINGER_PARAMS[param_id]
    if y < meta["min"] or y > meta["max"]:
        raise DspxToolError(f"Value {y} is outside [{meta['min']}, {meta['max']}] for parameter '{param_id}'")
    if param_id == "pitch":
        return y / 12800.0
    if param_id in {"energy", "breathiness", "voicing"}:
        return 1.0 - ((-y / 96.0) ** 1.25)
    if param_id == "tension":
        return 0.5 + math.copysign(0.5 * (1.0 - ((1.0 - abs(y) / 10.0) ** (1.0 / 0.7))), y)
    if param_id == "gender":
        return (y + 1.0) / 2.0
    if param_id == "velocity":
        return (math.log2(y) + 1.0) / 2.0
    if param_id == "tone_shift":
        return (y + 1200.0) / 2400.0
    return y


def cmd_unpack(args: argparse.Namespace) -> int:
    doc, _, _, _ = load_dspx_file(Path(args.input))
    indent = None if args.indent == 0 else args.indent
    text = json.dumps(doc, ensure_ascii=False, indent=indent) + "\n"
    if args.output:
        Path(args.output).write_text(text, encoding="utf-8", newline="\n")
    else:
        sys.stdout.write(text)
    return 0


def cmd_pack(args: argparse.Namespace) -> int:
    doc, _, _, _ = load_dspx_file(Path(args.input))
    if args.add_schema and isinstance(doc, dict) and "$schema" not in doc:
        doc["$schema"] = SCHEMA_URL
    if args.validate:
        report = validate_document(doc)
        if not report["valid"]:
            sys.stderr.write(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
            return 1
    payload = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    out_bytes = payload if args.no_compress else compress_zstd(payload, level=args.level)
    Path(args.output).write_bytes(out_bytes)
    return 0


def cmd_inspect(args: argparse.Namespace) -> int:
    doc, compressed, file_bytes, json_bytes = load_dspx_file(Path(args.input))
    summary = build_summary(doc, compressed, file_bytes, json_bytes)
    sys.stdout.write(json.dumps(summary, ensure_ascii=False, indent=2) + "\n")
    return 0


def cmd_query(args: argparse.Namespace) -> int:
    doc, _, _, _ = load_dspx_file(Path(args.input))
    value = resolve_path(doc, args.path)
    if args.strip_heavy:
        value = strip_heavy(value, args.max_array)
    sys.stdout.write(json.dumps(value, ensure_ascii=False, indent=2) + "\n")
    return 0


def cmd_validate(args: argparse.Namespace) -> int:
    doc, _, _, _ = load_dspx_file(Path(args.input))
    schema_path = Path(args.schema) if args.schema else DEFAULT_SCHEMA_PATH
    report = validate_document(doc, schema_path=schema_path, run_schema=not args.no_schema)
    sys.stdout.write(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    return 0 if report["valid"] else 1


def cmd_convert_param(args: argparse.Namespace) -> int:
    param_id = args.param
    if param_id not in DIFFSINGER_PARAMS:
        raise DspxToolError(f"Unknown parameter '{param_id}'. Supported: {', '.join(DIFFSINGER_PARAMS)}")
    meta = DIFFSINGER_PARAMS[param_id]

    if args.to_dspx is not None:
        norm = display_to_norm(param_id, args.to_dspx)
        dspx_int = round(max(0.0, min(1.0, norm)) * PARAM_SCALE)
        display = args.to_dspx
    elif args.from_dspx is not None:
        if args.from_dspx < 0 or args.from_dspx > PARAM_SCALE:
            raise DspxToolError(f"Stored DSPX integer must be in [0, {PARAM_SCALE}]")
        dspx_int = args.from_dspx
        norm = dspx_int / PARAM_SCALE
        display = norm_to_display(param_id, norm)
    elif args.from_norm is not None:
        if args.from_norm < 0.0 or args.from_norm > 1.0:
            raise DspxToolError("Normalized value must be in [0, 1]")
        norm = args.from_norm
        dspx_int = round(norm * PARAM_SCALE)
        display = norm_to_display(param_id, norm)
    else:
        raise DspxToolError("Specify one of --to-dspx, --from-dspx, or --from-norm")

    result = {
        "parameter": param_id,
        "unit": meta["unit"],
        "displayValue": display,
        "normalized": norm,
        "dspxInt": dspx_int,
    }
    if param_id == "pitch":
        result["midiSemitones"] = display / 100.0
    sys.stdout.write(json.dumps(result, ensure_ascii=False, indent=2) + "\n")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="CLI for inspecting, validating, and converting DSPX 1.0.0 files.")
    sub = parser.add_subparsers(dest="command", required=True)

    p_unpack = sub.add_parser("unpack", help="Decompress (if zstd) and output UTF-8 JSON.")
    p_unpack.add_argument("input", help="Input .dspx or JSON file.")
    p_unpack.add_argument("-o", "--output", help="Output JSON file path (defaults to stdout).")
    p_unpack.add_argument("--indent", type=int, default=2, help="JSON indentation spaces (0 for compact).")
    p_unpack.set_defaults(func=cmd_unpack)

    p_pack = sub.add_parser("pack", help="Pack JSON or DSPX into a .dspx file (zstd-compressed by default).")
    p_pack.add_argument("input", help="Input JSON or .dspx file.")
    p_pack.add_argument("-o", "--output", required=True, help="Output .dspx file path.")
    p_pack.add_argument("--no-compress", action="store_true", help="Write uncompressed UTF-8 JSON.")
    p_pack.add_argument("--level", type=int, default=3, help="Zstandard compression level (default: 3).")
    p_pack.add_argument("--add-schema", action="store_true", help="Set root $schema to the DSPX 1.0.0 URL if missing.")
    p_pack.add_argument("--validate", action="store_true", help="Validate before writing output.")
    p_pack.set_defaults(func=cmd_pack)

    p_inspect = sub.add_parser("inspect", help="Print a compact structural summary without dumping large arrays.")
    p_inspect.add_argument("input", help="Input .dspx or JSON file.")
    p_inspect.set_defaults(func=cmd_inspect)

    p_query = sub.add_parser("query", help="Extract a subtree by dot/bracket path (e.g. content.tracks[0].clips[0].notes).")
    p_query.add_argument("input", help="Input .dspx or JSON file.")
    p_query.add_argument("path", help="Path expression starting at root or '$.'.")
    p_query.add_argument("--strip-heavy", action="store_true", help="Truncate long free-curve arrays and embeddedAudio base64.")
    p_query.add_argument("--max-array", type=int, default=16, help="Threshold for --strip-heavy value arrays.")
    p_query.set_defaults(func=cmd_query)

    p_val = sub.add_parser("validate", help="Validate against the bundled DSPX 1.0.0 schema and DiffScope invariants.")
    p_val.add_argument("input", help="Input .dspx or JSON file.")
    p_val.add_argument("--schema", help="Override path to dspx.schema.json.")
    p_val.add_argument("--no-schema", action="store_true", help="Skip jsonschema validation and run built-in checks only.")
    p_val.set_defaults(func=cmd_validate)

    p_conv = sub.add_parser("convert-param", help="Convert DiffSinger parameter values between display units, [0, 1], and DSPX ints.")
    p_conv.add_argument("param", choices=sorted(DIFFSINGER_PARAMS.keys()), help="DiffSinger parameter ID.")
    group = p_conv.add_mutually_exclusive_group(required=True)
    group.add_argument("--to-dspx", type=float, help="Convert a display value to normalized [0, 1] and DSPX integer.")
    group.add_argument("--from-dspx", type=int, help="Convert a stored DSPX integer [0, 8064000] to normalized and display value.")
    group.add_argument("--from-norm", type=float, help="Convert a normalized [0, 1] value to DSPX integer and display value.")
    p_conv.set_defaults(func=cmd_convert_param)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except DspxToolError as exc:
        sys.stderr.write(f"Error: {exc}\n")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
