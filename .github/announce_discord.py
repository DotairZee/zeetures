#!/usr/bin/env python3
"""Announces a published update in the Discord server's #announcements.

    announce_discord.py VERSION [--previous TITLE] [--mac-pending]
                        [--pictures FOLDER] [--print]

Discord's own GitHub message shows a release's tag, not its title, and the tag
is always "nightly" (every installed copy's updater looks there). So the
release workflow posts this instead: the version, its summary from VERSIONS in
changelog.py, and how to get it (in the game, or from the download page).

--previous is the title of the release this one replaced. The summaries of any
versions in between are included, and nothing is posted when it is the same
version (a release built again). --print shows the message and sends nothing.

--pictures is a folder of pictures (or short clips) of what is new, shown under
the message in the order of their names. A name is the caption, after any number
in front: "1 Snow settles on the railings.png". They are screenshots of the
game, so they are never kept in this repository: release.sh hands them to the
workflow in a draft release, which only the owner can see, and it is deleted
once they are posted. If Discord refuses them, the message goes out without.

The channel's webhook address comes from the environment, DISCORD_WEBHOOK (a
repository secret: anyone who has it can post in the channel, so it is never
printed). Without it, nothing is posted.
"""

import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.request
import uuid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from changelog import VERSIONS

LIMIT = 2000  # characters in a Discord message
MOST = 10  # files in a Discord message
MOST_BYTES = 9_500_000  # (Discord takes 10 MB in all from a server without boosts)
KINDS = {".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg",
         ".gif": "image/gif", ".webp": "image/webp", ".mp4": "video/mp4"}


def pictures(folder):
    """The folder's pictures that fit in a message: (caption, kind, bytes)."""
    found, size = [], 0
    if not folder or not os.path.isdir(folder):
        return found
    # (by the number in front, so that 10 comes after 9)
    def order(name):
        number = re.match(r"\d+", name)
        return (int(number.group()) if number else 10**9, name)
    for name in sorted(os.listdir(folder), key=order):
        stem, kind = os.path.splitext(name)
        if kind.lower() not in KINDS or name.startswith("."):
            continue
        with open(os.path.join(folder, name), "rb") as f:
            data = f.read()
        if len(found) == MOST or size + len(data) > MOST_BYTES:
            print(f"Left out, too many or too large: {name} ({len(data):,} bytes)")
            continue
        size += len(data)
        found.append((re.sub(r"^\d+[\s.)_-]*", "", stem).strip(), kind.lower(), data))
    return found


def message(version, previous, mac_pending, repository, captions=()):
    """The text to post, or None if this version was already released."""
    names = [v for v, _, _ in VERSIONS]
    found = re.search(r"\b(\d+\.\d+\.\d+)\b", previous or "")
    old = found.group(1) if found else None
    if old == version:
        return None

    summaries = []
    if version in names:
        last = names.index(version)
        first = names.index(old) + 1 if old in names[:last] else last
        summaries = [(v, s) for v, _, s in VERSIONS[first:last + 1]]

    start = f"**Zeetures update {version} is out!**"
    # (both ways to get it: owner, 2026-12-30)
    end = ("**Two ways to get it:**\n"
           "- In the game: Help > Check for Updates\n"
           f"- From the site: <https://github.com/{repository}/releases>")
    if mac_pending:
        end += "\nThe Mac version is still being built and will follow."

    captions = [c for c in captions if c]
    if captions:
        end += "\n\n**In the pictures:** " + "; ".join(captions)

    # The newest first; the older ones are left out if they do not all fit
    middle = ""
    for v, s in reversed(summaries):
        part = s if v == version else f"**Also new, from {v}:** {s}"
        room = LIMIT - len(start) - len(end) - len(middle) - 6
        if len(part) > room:
            if not middle:
                middle = part[:room - 3].rstrip() + "...\n\n"
            break
        middle += part + "\n\n"
    return f"{start}\n\n{middle}{end}"


def body(text, files):
    """The request's content type and bytes."""
    content = {"content": text, "allowed_mentions": {"parse": []}}
    if not files:
        return "application/json", json.dumps(content).encode()
    content["attachments"] = [
        {"id": i, "filename": f"zeetures-{i + 1}{kind}", "description": caption[:1000]}
        for i, (caption, kind, _) in enumerate(files)]
    edge = uuid.uuid4().hex
    parts = [f"--{edge}\r\nContent-Disposition: form-data; name=\"payload_json\"\r\n"
             "Content-Type: application/json\r\n\r\n".encode() + json.dumps(content).encode()]
    for i, (_, kind, data) in enumerate(files):
        parts.append(f"--{edge}\r\nContent-Disposition: form-data; name=\"files[{i}]\"; "
                     f"filename=\"zeetures-{i + 1}{kind}\"\r\n"
                     f"Content-Type: {KINDS[kind]}\r\n\r\n".encode() + data)
    return f"multipart/form-data; boundary={edge}", b"\r\n".join(parts) + f"\r\n--{edge}--\r\n".encode()


def post(address, text, files=()):
    # (the address with /github on the end takes only GitHub's own messages)
    address = re.sub(r"/github/?$", "", address.strip())
    try:
        kind, data = body(text, files)
        request = urllib.request.Request(
            address, data=data,
            # (Discord refuses Python's default User-Agent)
            headers={"Content-Type": kind, "User-Agent": "zeetures-release"})
        with urllib.request.urlopen(request, timeout=120 if files else 30) as answer:
            return answer.status
    except urllib.error.HTTPError as e:
        return e.code
    except Exception as e:
        # (the type only: the text could hold the address)
        return type(e).__name__


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("version")
    parser.add_argument("--previous", default="")
    parser.add_argument("--mac-pending", action="store_true")
    parser.add_argument("--pictures", default="")
    parser.add_argument("--print", action="store_true", dest="show")
    args = parser.parse_args()

    about = (args.version, args.previous, args.mac_pending,
             os.environ.get("GITHUB_REPOSITORY", "DotairZee/zeetures"))
    files = pictures(args.pictures)
    text = message(*about, [caption for caption, _, _ in files])
    if text is None:
        print(f"{args.version} was already released: nothing to announce.")
        return 0
    print(text)
    if files:
        print(f"\nWith {len(files)} pictures, {sum(len(d) for _, _, d in files):,} bytes")
    if args.show:
        return 0
    address = os.environ.get("DISCORD_WEBHOOK", "")
    if not address:
        print("\nNo DISCORD_WEBHOOK secret: not posted.")
        return 0
    result = post(address, text, files)
    if files and result in (400, 413, 415):
        # (refused outright, so this cannot post it twice)
        print(f"\nDiscord refused the pictures ({result}): posting without them.")
        result = post(address, message(*about))
    print(f"\nDiscord answered: {result}")
    return 0 if result in (200, 204) else 1


if __name__ == "__main__":
    sys.exit(main())
