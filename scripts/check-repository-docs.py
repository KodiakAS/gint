#!/usr/bin/env python3
"""Check local Markdown links in the repository."""

import html
import os
import re
import subprocess
import sys
import unicodedata
from pathlib import Path
from urllib.parse import unquote, urlsplit


DESTINATION = r'(?:<([^>\n]+)>|((?:\\.|[^()\s]|\([^()\n]*\))+))'
INLINE_LINK = re.compile(r"\[([^\]\n]*)\]\(\s*" + DESTINATION + r"""(?:\s+["'][^)\n]*["'])?\s*\)""")
REFERENCE_LINK = re.compile(r"^ {0,3}\[[^\]\n]+\]:\s*" + DESTINATION)
FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})(.*)$")
ATX_HEADING = re.compile(r"^ {0,3}#{1,6}\s+(.+?)(?:\s+#+\s*)?$")
SETEXT_HEADING = re.compile(r"^ {0,3}(?:=+|-+)\s*$")
COMMENT = re.compile(r"<!--.*?-->", re.DOTALL)
CODE_SPAN = re.compile(r"(`+).*?\1")
HTML_TAG = re.compile(r"<[^>]+>")


def markdown_lines(path):
    """Yield numbered lines outside fenced code blocks and HTML comments."""
    source = COMMENT.sub(lambda match: "\n" * match.group(0).count("\n"), path.read_text(encoding="utf-8"))
    fence = None
    for line_number, line in enumerate(source.splitlines(), 1):
        match = FENCE.match(line)
        if fence:
            if match and match.group(1).startswith(fence) and not match.group(2).strip():
                fence = None
        elif match:
            fence = match.group(1)
        else:
            yield line_number, line


def heading_slug(title):
    title = INLINE_LINK.sub(r"\1", title)
    title = html.unescape(HTML_TAG.sub("", title)).strip().lower().replace(" ", "-")
    return "".join(
        character for character in title
        if character in "-_" or unicodedata.category(character)[0] in "LNM"
    )


def heading_anchors(lines):
    anchors = set()
    previous = ""
    previous_line = 0
    for line_number, line in lines:
        match = ATX_HEADING.match(line)
        if match:
            title = match.group(1)
        elif previous.strip() and line_number == previous_line + 1 and SETEXT_HEADING.match(line):
            title = previous
        else:
            previous, previous_line = line, line_number
            continue
        slug = heading_slug(title)
        anchor = slug
        suffix = 1
        while anchor in anchors:
            anchor = "{0}-{1}".format(slug, suffix)
            suffix += 1
        anchors.add(anchor)
        previous = ""
    return anchors


def link_targets(lines):
    for line_number, line in lines:
        line = CODE_SPAN.sub("", line)
        for match in INLINE_LINK.finditer(line):
            yield line_number, match.group(2) or match.group(3)
        reference = REFERENCE_LINK.match(line)
        if reference:
            yield line_number, reference.group(1) or reference.group(2)


def check_links(root, documents):
    lines = {path: list(markdown_lines(path)) for path in documents}
    anchors = {path: heading_anchors(content) for path, content in lines.items()}
    for source, content in sorted(lines.items()):
        for line_number, destination in link_targets(content):
            url = urlsplit(destination)
            if url.scheme or url.netloc:
                continue
            filename = unquote(url.path)
            target = Path(os.path.realpath(str(source.parent / filename))) if filename else source
            if not target.exists():
                issue = "missing target"
            elif not (target == root or root in target.parents):
                issue = "target outside the repository"
            elif url.fragment and target.suffix.lower() == ".md":
                if target not in anchors:
                    anchors[target] = heading_anchors(markdown_lines(target))
                if unquote(url.fragment) in anchors[target]:
                    continue
                issue = "missing heading anchor"
            else:
                continue
            yield "{0}:{1}: {2}: {3}".format(source.relative_to(root), line_number, issue, destination)


def main():
    root = Path(subprocess.check_output(["git", "rev-parse", "--show-toplevel"]).decode().strip()).resolve()
    files = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "*.md"], cwd=str(root)
    )
    documents = {root / name for name in files.decode().split("\0") if name and (root / name).is_file()}
    violations = list(check_links(root, documents))
    if violations:
        print("\n".join(violations), file=sys.stderr)
        return 1
    print("Checked local links in {0} Markdown files.".format(len(documents)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
