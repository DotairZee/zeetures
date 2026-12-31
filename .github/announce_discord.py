#!/usr/bin/env python3
"""Announces a published update in the Discord server's #announcements.

    announce_discord.py VERSION [--previous TITLE] [--mac-pending] [--print]

Discord's own GitHub message shows a release's tag, not its title, and the tag
is always "nightly" (every installed copy's updater looks there). So the
release workflow posts this instead: the version, its summary from VERSIONS in
changelog.py, and how to get it (in the game, or from the download page).

--previous is the title of the release this one replaced. The summaries of any
versions in between are included, and nothing is posted when it is the same
version (a release built again). --print shows the message and sends nothing.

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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from changelog import VERSIONS

LIMIT = 2000  # characters in a Discord message


def message(version, previous, mac_pending, repository):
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


def post(address, text):
    # (the address with /github on the end takes only GitHub's own messages)
    address = re.sub(r"/github/?$", "", address.strip())
    try:
        request = urllib.request.Request(
            address,
            data=json.dumps({"content": text, "allowed_mentions": {"parse": []}}).encode(),
            # (Discord refuses Python's default User-Agent)
            headers={"Content-Type": "application/json", "User-Agent": "zeetures-release"})
        with urllib.request.urlopen(request, timeout=30) as answer:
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
    parser.add_argument("--print", action="store_true", dest="show")
    args = parser.parse_args()

    text = message(args.version, args.previous, args.mac_pending,
                   os.environ.get("GITHUB_REPOSITORY", "DotairZee/zeetures"))
    if text is None:
        print(f"{args.version} was already released: nothing to announce.")
        return 0
    print(text)
    if args.show:
        return 0
    address = os.environ.get("DISCORD_WEBHOOK", "")
    if not address:
        print("\nNo DISCORD_WEBHOOK secret: not posted.")
        return 0
    result = post(address, text)
    print(f"\nDiscord answered: {result}")
    return 0 if result in (200, 204) else 1


if __name__ == "__main__":
    sys.exit(main())
