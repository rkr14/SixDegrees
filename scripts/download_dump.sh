#!/usr/bin/env bash
# download_dump.sh — Download English Wikipedia SQL dumps and preprocess them.
#
# Usage:
#   ./scripts/download_dump.sh [OUTPUT_DIR]
#
# Defaults:
#   OUTPUT_DIR = ./data
#
# This script:
#   1. Determines the latest available dump date from dumps.wikimedia.org.
#   2. Downloads the page and pagelinks SQL dumps (gzipped).
#   3. Runs preprocess_dump.py to produce titles.tsv and edges.tsv.
#   4. Validates the output file sizes.

set -euo pipefail

OUTPUT_DIR="${1:-./data}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DUMP_MIRROR="https://dumps.wikimedia.org/enwiki"

# ── Helpers ──────────────────────────────────────────────────────────────────

log()  { echo "[$(date +%H:%M:%S)] $*"; }
die()  { echo "ERROR: $*" >&2; exit 1; }

# ── Determine latest dump date ───────────────────────────────────────────────

log "Checking for latest dump at ${DUMP_MIRROR}/ ..."
LATEST_DATE=$(
    curl -fsSL "${DUMP_MIRROR}/" \
    | grep -Eo '[0-9]{8}' \
    | sort -rn \
    | head -1
)

if [[ -z "${LATEST_DATE}" ]]; then
    die "Could not determine latest dump date from ${DUMP_MIRROR}/. Check network access or download a specific dump date manually."
fi

log "Latest dump date: ${LATEST_DATE}"

BASE_URL="${DUMP_MIRROR}/${LATEST_DATE}"
PAGE_FILE="enwiki-${LATEST_DATE}-page.sql.gz"
LINKS_FILE="enwiki-${LATEST_DATE}-pagelinks.sql.gz"

# ── Create output directory ──────────────────────────────────────────────────

mkdir -p "${OUTPUT_DIR}"

# ── Download dumps ───────────────────────────────────────────────────────────

download() {
    local url="$1"
    local dest="$2"

    if [[ -f "${dest}" ]]; then
        log "File already exists, skipping: ${dest}"
        return 0
    fi

    log "Downloading ${url} ..."
    curl -L --progress-bar -o "${dest}" "${url}" \
        || die "Failed to download ${url}"
    log "Downloaded: ${dest} ($(du -h "${dest}" | cut -f1))"
}

download "${BASE_URL}/${PAGE_FILE}" "${OUTPUT_DIR}/${PAGE_FILE}"
download "${BASE_URL}/${LINKS_FILE}" "${OUTPUT_DIR}/${LINKS_FILE}"

# ── Preprocess ───────────────────────────────────────────────────────────────

log "Running preprocessing script ..."
python3 "${SCRIPT_DIR}/preprocess_dump.py" \
    --page-sql  "${OUTPUT_DIR}/${PAGE_FILE}" \
    --links-sql "${OUTPUT_DIR}/${LINKS_FILE}" \
    --output-dir "${OUTPUT_DIR}"

# ── Validate output ─────────────────────────────────────────────────────────

TITLES_FILE="${OUTPUT_DIR}/titles.tsv"
EDGES_FILE="${OUTPUT_DIR}/edges.tsv"

validate() {
    local file="$1"
    local label="$2"
    local min_bytes=1000

    if [[ ! -f "${file}" ]]; then
        die "${label} file not found: ${file}"
    fi

    local size
    size=$(stat --printf="%s" "${file}" 2>/dev/null \
        || stat -f "%z" "${file}" 2>/dev/null \
        || echo "0")

    if (( size < min_bytes )); then
        log "WARNING: ${label} file is suspiciously small (${size} bytes): ${file}"
    else
        log "${label}: ${file} ($(du -h "${file}" | cut -f1))"
    fi
}

validate "${TITLES_FILE}" "Titles"
validate "${EDGES_FILE}"  "Edges"

# ── Done ─────────────────────────────────────────────────────────────────────

echo
echo "════════════════════════════════════════════════════════════"
echo "  Download and preprocessing complete!"
echo "  Output directory: ${OUTPUT_DIR}"
echo "  Titles: ${TITLES_FILE}"
echo "  Edges:  ${EDGES_FILE}"
echo "════════════════════════════════════════════════════════════"
