#!/usr/bin/env python3
"""preprocess_dump.py — Convert Wikipedia SQL dumps to TSV edge/title files.

Parses the MediaWiki SQL dump files (page.sql.gz and pagelinks.sql.gz) and
produces two TSV files suitable for loading into the graph engine:

  • titles.tsv  — page_id<TAB>page_title
  • edges.tsv   — source_id<TAB>target_id

Only namespace-0 (main articles) non-redirect pages are included.
"""

import argparse
import gzip
import os
import re
import sys
import time
from typing import Dict, IO, Optional, Tuple


# ── SQL INSERT VALUE parsing ─────────────────────────────────────────────────
# MediaWiki dumps use:
#   INSERT INTO `page` VALUES (id,ns,'title',restrictions,is_redirect,...),(...),...;
# We extract individual tuples with a regex.

_INSERT_RE = re.compile(
    r"INSERT\s+INTO\s+`\w+`\s+VALUES\s+", re.IGNORECASE
)
_TUPLE_RE = re.compile(r"\(([^)]+)\)")


def _open_file(path: str) -> IO[str]:
    """Open a plain text or gzip-compressed file for reading."""
    if path.endswith(".gz"):
        return gzip.open(path, "rt", encoding="utf-8", errors="replace")
    return open(path, "r", encoding="utf-8", errors="replace")


def _parse_sql_value(val: str) -> str:
    """Strip surrounding quotes and unescape a SQL string literal."""
    val = val.strip()
    if val.startswith("'") and val.endswith("'"):
        val = val[1:-1]
        val = val.replace("\\'", "'").replace("\\\\", "\\")
    return val


# ── Page table parsing ───────────────────────────────────────────────────────

def parse_page_dump(
    page_sql_path: str,
) -> Tuple[Dict[int, str], Dict[str, int]]:
    """Parse the page SQL dump and return (id→title, title→id) dicts.

    Only namespace=0, non-redirect articles are included.
    """
    id_to_title: Dict[int, str] = {}
    title_to_id: Dict[str, int] = {}
    total_lines = 0
    matched_rows = 0

    print(f"[page] Parsing {page_sql_path} ...")
    t0 = time.time()

    with _open_file(page_sql_path) as f:
        for line in f:
            total_lines += 1
            if total_lines % 500 == 0:
                elapsed = time.time() - t0
                print(
                    f"\r[page] Lines: {total_lines:,}  |  "
                    f"Articles: {matched_rows:,}  |  "
                    f"Elapsed: {elapsed:.1f}s",
                    end="",
                    flush=True,
                )

            if not _INSERT_RE.match(line):
                continue

            for m in _TUPLE_RE.finditer(line):
                fields = m.group(1).split(",")
                if len(fields) < 5:
                    continue

                try:
                    page_id = int(fields[0])
                    namespace = int(fields[1])
                    title = _parse_sql_value(fields[2])
                    is_redirect = int(fields[4])
                except (ValueError, IndexError):
                    continue

                # Only main namespace, non-redirect pages
                if namespace != 0 or is_redirect != 0:
                    continue

                id_to_title[page_id] = title
                title_to_id[title] = page_id
                matched_rows += 1

    elapsed = time.time() - t0
    print(
        f"\n[page] Done. {matched_rows:,} articles extracted "
        f"from {total_lines:,} lines in {elapsed:.1f}s."
    )
    return id_to_title, title_to_id


# ── Pagelinks table parsing ─────────────────────────────────────────────────

def parse_pagelinks_dump(
    pagelinks_sql_path: str,
    id_to_title: Dict[int, str],
    title_to_id: Dict[str, int],
    output_path: str,
) -> int:
    """Parse the pagelinks SQL dump and write edges to a TSV file.

    Each output line is: source_id\ttarget_id

    Handles the 2026 schema (pl_from, pl_from_namespace, pl_target_id).
    Only links where both source and target are known namespace-0 articles
    are included.
    """
    total_lines = 0
    edge_count = 0

    # Build a set of valid article IDs for fast membership checks
    valid_ids = set(id_to_title.keys())

    print(f"[pagelinks] Parsing {pagelinks_sql_path} ...")
    t0 = time.time()

    with _open_file(pagelinks_sql_path) as f, open(
        output_path, "w", encoding="utf-8"
    ) as out:
        for line in f:
            total_lines += 1
            if total_lines % 500 == 0:
                elapsed = time.time() - t0
                print(
                    f"\r[pagelinks] Lines: {total_lines:,}  |  "
                    f"Edges: {edge_count:,}  |  "
                    f"Elapsed: {elapsed:.1f}s",
                    end="",
                    flush=True,
                )

            if not _INSERT_RE.match(line):
                continue

            for m in _TUPLE_RE.finditer(line):
                fields = m.group(1).split(",")
                if len(fields) < 3:
                    continue

                try:
                    pl_from = int(fields[0])
                    pl_from_ns = int(fields[1])
                    # New schema: third field is pl_target_id (integer)
                    pl_target_id = int(fields[2])
                except (ValueError, IndexError):
                    continue

                # Only namespace-0 sources
                if pl_from_ns != 0:
                    continue

                # Both source and target must be known articles
                if pl_from not in valid_ids:
                    continue
                if pl_target_id not in valid_ids:
                    continue

                out.write(f"{pl_from}\t{pl_target_id}\n")
                edge_count += 1

    elapsed = time.time() - t0
    print(
        f"\n[pagelinks] Done. {edge_count:,} edges extracted "
        f"from {total_lines:,} lines in {elapsed:.1f}s."
    )
    return edge_count


# ── Write titles TSV ─────────────────────────────────────────────────────────

def write_titles(id_to_title: Dict[int, str], output_path: str) -> None:
    """Write the id→title mapping to a TSV file."""
    print(f"[titles] Writing {len(id_to_title):,} titles to {output_path} ...")
    with open(output_path, "w", encoding="utf-8") as f:
        for page_id in sorted(id_to_title.keys()):
            title = id_to_title[page_id]
            f.write(f"{page_id}\t{title}\n")
    print(f"[titles] Done.")


# ── CLI ──────────────────────────────────────────────────────────────────────

def main() -> None:
    parser = argparse.ArgumentParser(
        description="Convert Wikipedia SQL dumps to TSV files for the graph engine.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""\
Examples:
  python preprocess_dump.py \\
      --page-sql   enwiki-20240601-page.sql.gz \\
      --links-sql  enwiki-20240601-pagelinks.sql.gz \\
      --output-dir ./data

  This produces:
      ./data/titles.tsv   — page_id<TAB>page_title
      ./data/edges.tsv    — source_id<TAB>target_id
""",
    )

    parser.add_argument(
        "--page-sql",
        required=True,
        help="Path to enwiki-*-page.sql.gz (gzipped or plain SQL).",
    )
    parser.add_argument(
        "--links-sql",
        required=True,
        help="Path to enwiki-*-pagelinks.sql.gz (gzipped or plain SQL).",
    )
    parser.add_argument(
        "--output-dir",
        default="./data",
        help="Directory for output TSV files (default: ./data).",
    )

    args = parser.parse_args()

    # Validate inputs
    for path in [args.page_sql, args.links_sql]:
        if not os.path.isfile(path):
            print(f"Error: file not found: {path}", file=sys.stderr)
            sys.exit(1)

    os.makedirs(args.output_dir, exist_ok=True)

    titles_path = os.path.join(args.output_dir, "titles.tsv")
    edges_path = os.path.join(args.output_dir, "edges.tsv")

    # Step 1: Parse page dump
    id_to_title, title_to_id = parse_page_dump(args.page_sql)

    # Step 2: Write titles
    write_titles(id_to_title, titles_path)

    # Step 3: Parse pagelinks and write edges
    edge_count = parse_pagelinks_dump(
        args.links_sql, id_to_title, title_to_id, edges_path
    )

    # Summary
    print()
    print("=" * 60)
    print(f"  Articles:  {len(id_to_title):>12,}")
    print(f"  Edges:     {edge_count:>12,}")
    print(f"  Titles:    {titles_path}")
    print(f"  Edges:     {edges_path}")
    print("=" * 60)

    # Validate output file sizes
    titles_size = os.path.getsize(titles_path)
    edges_size = os.path.getsize(edges_path)

    if titles_size < 100:
        print(
            f"WARNING: titles.tsv is suspiciously small ({titles_size} bytes).",
            file=sys.stderr,
        )
    if edges_size < 100:
        print(
            f"WARNING: edges.tsv is suspiciously small ({edges_size} bytes).",
            file=sys.stderr,
        )


if __name__ == "__main__":
    main()
