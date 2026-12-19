#!/usr/bin/env python3
"""Fetch repository contributors and their avatars from GitHub into core/data/contributors/.

Uses only Python standard library so it runs on macOS, Windows, and Linux CI runners
without installing extra packages. Uses GITHUB_TOKEN / GH_TOKEN when present to avoid
unauthenticated rate limits. Keeps existing files untouched if GitHub is unreachable.
"""

from __future__ import annotations

import json
import os
import sys
import urllib.error
import urllib.request
from pathlib import Path

REPO = os.environ.get("GITHUB_REPOSITORY", "KoukeNeko/Project-Key")
OUT_DIR = Path(__file__).resolve().parent.parent / "core" / "data" / "contributors"


def api_headers() -> dict[str, str]:
    headers = {
        "User-Agent": "ProjectKey",
        "Accept": "application/vnd.github+json",
    }
    token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"
    return headers


def fetch_bytes(url: str, headers: dict[str, str] | None = None) -> bytes:
    req = urllib.request.Request(url, headers=headers or {"User-Agent": "ProjectKey"})
    with urllib.request.urlopen(req, timeout=20) as resp:
        return resp.read()


def fetch_json(url: str):
    return json.loads(fetch_bytes(url, api_headers()).decode("utf-8"))


def load_existing_names(tsv_path: Path) -> dict[str, str]:
    names: dict[str, str] = {}
    if not tsv_path.is_file():
        return names
    for line in tsv_path.read_text(encoding="utf-8").splitlines():
        parts = line.split("\t")
        if len(parts) < 2:
            continue
        login = Path(parts[0]).stem
        if login and parts[1].strip():
            names[login] = parts[1].strip()
    return names


def image_extension(data: bytes) -> str:
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        return ".png"
    return ".jpg"


def fetch_completed_issue_reporters() -> list[dict]:
    """Return unique users who opened an issue closed as 'completed', ordered by count desc then login."""
    counts: dict[str, int] = {}
    users: dict[str, dict] = {}
    page = 1
    while page <= 10:
        items = fetch_json(f"https://api.github.com/repos/{REPO}/issues?state=closed&per_page=100&page={page}")
        if not isinstance(items, list) or not items:
            break
        for item in items:
            if not isinstance(item, dict) or "pull_request" in item:
                continue
            if item.get("state_reason") != "completed":
                continue
            user = item.get("user")
            if not isinstance(user, dict) or user.get("type") != "User":
                continue
            login = (user.get("login") or "").strip()
            if not login:
                continue
            counts[login] = counts.get(login, 0) + 1
            users.setdefault(login, user)
        if len(items) < 100:
            break
        page += 1
    return [users[login] for login in sorted(users, key=lambda l: (-counts[l], l.lower()))]


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    tsv_path = OUT_DIR / "people.tsv"
    existing_names = load_existing_names(tsv_path)

    try:
        contributors = fetch_json(f"https://api.github.com/repos/{REPO}/contributors?per_page=100")
    except Exception as exc:
        print(f"warning: could not fetch contributors from GitHub ({exc}); keeping existing list", file=sys.stderr)
        return 0

    if not isinstance(contributors, list):
        return 0

    people: list[tuple[dict, str]] = [(p, "code") for p in contributors]
    # Keep manual credits separate even if GitHub also lists the user.
    extra_login = "chiakich"
    people.append(({"type": "User", "login": extra_login,
                    "avatar_url": f"https://github.com/{extra_login}.png"}, "extra"))
    try:
        people.extend((p, "issue") for p in fetch_completed_issue_reporters())
    except Exception as exc:
        print(f"warning: could not fetch completed issue reporters ({exc}); using code contributors only", file=sys.stderr)


    rows: list[str] = []
    seen_logins: set[str] = set()

    for person, role in people:
        if not isinstance(person, dict) or person.get("type") != "User":
            continue
        login = (person.get("login") or "").strip()
        avatar_url = (person.get("avatar_url") or "").strip()
        if not login or not avatar_url or "/" in login or ".." in login:
            continue
        if role != "extra" and login.lower() == extra_login:
            continue
        if login.lower() in seen_logins:
            continue
        seen_logins.add(login.lower())

        display_name = existing_names.get(login, "")
        if not display_name:
            try:
                profile = fetch_json(f"https://api.github.com/users/{login}")
                display_name = (profile.get("name") or "").strip() if isinstance(profile, dict) else ""
            except Exception:
                display_name = ""
        if not display_name:
            display_name = login
        display_name = display_name.replace("\t", " ").replace("\n", " ").strip()

        sep = "&" if "?" in avatar_url else "?"
        try:
            img_data = fetch_bytes(f"{avatar_url}{sep}s=96")
            ext = image_extension(img_data)
            filename = f"{login}{ext}"
            (OUT_DIR / filename).write_bytes(img_data)
            # Remove stale file if extension changed (e.g. .png -> .jpg)
            other_ext = ".jpg" if ext == ".png" else ".png"
            other_path = OUT_DIR / f"{login}{other_ext}"
            if other_path.exists():
                other_path.unlink()
        except Exception as exc:
            # Keep any already-present local avatar if download failed
            existing_file = next((f"{login}{e}" for e in (".png", ".jpg") if (OUT_DIR / f"{login}{e}").is_file()), None)
            if not existing_file:
                print(f"warning: skipping avatar for {login} ({exc})", file=sys.stderr)
                continue
            filename = existing_file

        rows.append(f"{filename}\t{display_name}\t{role}")

    if rows:
        tsv_path.write_text("\n".join(rows) + "\n", encoding="utf-8")
        print(f"updated {tsv_path} ({len(rows)} contributors)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
