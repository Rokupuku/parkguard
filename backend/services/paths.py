"""로컬은 저장소 폴더에 기록하고, Vercel은 그 인스턴스의 /tmp에 기록한다."""

from __future__ import annotations

import os
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ON_VERCEL = os.environ.get("VERCEL") == "1"


def repo_root() -> Path:
    return REPO


def writable_root() -> Path:
    if not ON_VERCEL:
        return REPO
    root = Path("/tmp/parkguard")
    root.mkdir(parents=True, exist_ok=True)
    return root


def state_file() -> Path:
    if ON_VERCEL:
        return writable_root() / "data" / "state.json"
    return REPO / "backend" / "data" / "state.json"


def runtime_dir() -> Path:
    if ON_VERCEL:
        return writable_root() / "runtime"
    return REPO / "runtime"


def evidence_dir() -> Path:
    path = writable_root() / "outputs" / "evidence" if ON_VERCEL else REPO / "outputs" / "evidence"
    path.mkdir(parents=True, exist_ok=True)
    return path
