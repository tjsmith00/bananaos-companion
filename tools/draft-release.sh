#!/bin/sh
# A draft release with the zip, or the draft there is with its zip replaced (.github/workflows/build.yml runs it).
#   tools/draft-release.sh <version> <commit> <zip>
# The tag v<version> is made at that commit when the draft is published. A published release is left as it is.
set -eu
V=$1 COMMIT=$2 ZIP=$3
SUM="sha256: \`$(sha256sum "$ZIP" | cut -d' ' -f1)\`"
draft=$(gh release list --limit 100 --json tagName,isDraft --jq ".[] | select(.tagName == \"v$V\") | .isDraft")
case $draft in
"") gh release create "v$V" "$ZIP" --draft --target "$COMMIT" --title "BananaOS Companion $V" --generate-notes --notes "$SUM" ;;
true)
    # (notes already written stay, but for the sum)
    notes=$(gh release view "v$V" --json body --jq .body | sed -E "s/sha256: \`[0-9a-f]{64}\`/$SUM/")
    gh release upload "v$V" "$ZIP" --clobber
    gh release edit "v$V" --draft --target "$COMMIT" --notes "$notes" ;;
*) echo "v$V is published already: nothing to do (raise VERSION for a new release)" ;;
esac
