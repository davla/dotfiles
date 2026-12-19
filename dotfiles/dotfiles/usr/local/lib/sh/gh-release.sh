#!/usr/bin/env sh

# This file contains shared utility functions for software management based on
# GitHub releases
#
# {{@@ header() @@}}

#######################################
# Imports
#######################################

. "{{@@ logger_path @@}}"
. "{{@@ completion_install_path @@}}"

########################################
# Functions
########################################

# This function outputs the current machine's CPU architechture name, such as
# "x86_64" or "arm64".
#
# Arguments:
#   - $1: One of 'x86_64' or 'amd64'. Controls what's output for the x86-64
#         architechture. Optional, defaults to 'x86_64'
cpu_arch() (
    FORMAT="${1:-x86_64}"

    case "$(echo "$FORMAT" | tr '[:upper:]' '[:lower:]')" in
        'x86_64')
            uname --machine
            ;;

        'amd64')
            uname --machine | sed 's/x86_64/amd64/'
            ;;

        *)
            echo >&2 "Unknown output format: $FORMAT"
            ;;
    esac
)

# This function removes its arguments. It is mean to be used as a script
# termination trap.
#
# Arguments:
#   - $@: Files and directories to be removed.
cleanup_trap() {
    log_debug "Remove $*"
    rm --force --recursive "$@"
    trap - EXIT
    exit
}

# This function downloads and installs a binary file .deb file from the assets
# of a GitHub release.
#
# Arguments:
#   - $1: The GitHub repository that made the release
#   - $2: The GitHub release tag
#   - $3: A glob matching the binary release artifact by name
#   - $4: The path the binary artifact will be written to. Either absolute or
#         relative to `/usr/local/bin`
install_github_release_bin() (
    GITHUB_REPO="$1"
    RELEASE_TAG="$2"
    BIN_GLOB="$3"
    DST_BIN="$4"

    case "$DST_BIN" in
        /*)
            ;;

        *)
            DST_BIN="/usr/local/bin/$DST_BIN"
            ;;
    esac

    printf "Download asset '%s' from %s release %s as %s\n" "$BIN_GLOB" \
        "$GITHUB_REPO" "$RELEASE_TAG" "$DST_BIN" | log_debug

    gh --repo "$GITHUB_REPO" release download "$RELEASE_TAG" --clobber \
        --output "$DST_BIN" --pattern "$BIN_GLOB"
    chmod +x "$DST_BIN"
)

# This function downloads and installs a .deb file from the assets of a GitHub
# release.
#
# Arguments:
#   - $1: The GitHub repository that made the release
#   - $2: The GitHub release tag
#   - $3: A glob matching the .deb release artifact by name
install_github_release_deb() (
    GITHUB_REPO="$1"
    RELEASE_TAG="$2"
    DEB_GLOB="$3"

    PACKAGE_NAME="${GITHUB_REPO##*/}"
    TMP_DEB="$(mktemp --dry-run "XXX-$PACKAGE_NAME.deb")"
    # shellcheck disable=SC2064
    trap "cleanup_trap $TMP_DEB" EXIT INT HUP TERM

    printf "Download .deb archive at '%s' from %s release %s\n" "$DEB_GLOB" \
        "$GITHUB_REPO" "$RELEASE_TAG" | log_debug
    gh --repo "$GITHUB_REPO" release download "$RELEASE_TAG" \
        --output "$TMP_DEB" --pattern "$DEB_GLOB"

    log_debug "Install $GITHUB_REPO via .deb archive '$DEB_GLOB'"
    dpkg --install "$TMP_DEB" | log_debug
)

# This function downloads a tar archive from the assets of a GitHub release and
# extracts its content into a directory, stripping any directories in the
# archive.
#
# Arguments:
#   - $1: The GitHub repository that made the release
#   - $2: The GitHub release tag
#   - $3: A glob matching the tar archive release artifact by name
#   - $4: A glob used to select the files extracted from the tar archive
#         Optional, defults to extracting all the files in the archive
#   - $5: The directory where the tar archive is extracted to. Optional,
#         defaults to `/usr/local/bin`
install_github_release_tar() (
    GITHUB_REPO="$1"
    RELEASE_TAG="$2"
    ARCHIVE_GLOB="$3"
    BIN_GLOB="${4:-*}"
    DST_DIR="${5:-/usr/local/bin}"

    COMPRESS=''
    case "$ARCHIVE_GLOB" in
        *.tar.gz)
            COMPRESS='--gzip'
            ;;

        *.tar.bz2)
            COMPRESS='--bzip2'
            ;;

        *.tar.xz)
            COMPRESS='--xz'
            ;;
    esac

    printf "Download asset '%s' from %s release %s\n" "$ARCHIVE_GLOB" \
        "$GITHUB_REPO" "$RELEASE_TAG" | log_debug
    log_debug "Extract '$BIN_GLOB' via $COMPRESS to $DST_DIR"

    # The --transform option to tar extracts the basename
    gh --repo "$GITHUB_REPO" release download "$RELEASE_TAG" --output - \
            --pattern "$ARCHIVE_GLOB" \
        | tar --extract "$COMPRESS" --directory "$DST_DIR" --no-same-owner \
            --transform 's|.*/||g' --wildcards "$BIN_GLOB"
)
