"""로컬은 저장소 폴더에 기록하고, Vercel은 그 인스턴스의 /tmp에 기록한다."""

from __future__ import annotations

import os
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def on_vercel() -> bool:
    return bool(os.environ.get("VERCEL") or os.environ.get("VERCEL_ENV") or os.environ.get("AWS_LAMBDA_FUNCTION_NAME"))


def repo_root() -> Path:
    return REPO


def writable_root() -> Path:
    if not on_vercel():
        return REPO
    root = Path("/tmp/parkguard")
    root.mkdir(parents=True, exist_ok=True)
    return root


def state_file() -> Path:
    if on_vercel():
        return writable_root() / "data" / "state.json"
    return REPO / "backend" / "data" / "state.json"


def runtime_dir() -> Path:
    if on_vercel():
        return writable_root() / "runtime"
    return REPO / "runtime"


def evidence_dir() -> Path:
    path = writable_root() / "outputs" / "evidence" if on_vercel() else REPO / "outputs" / "evidence"
    try:
        path.mkdir(parents=True, exist_ok=True)
        return path
    except OSError:
        fallback = Path("/tmp/parkguard/outputs/evidence")
        fallback.mkdir(parents=True, exist_ok=True)
        return fallback
