#!/bin/bash
# Regenerates docs/QInkDoc.html (embedded in the app for Help) from the Markdown manual.
# Needs md2html, which comes with md4c, a library Qt uses itself, and perl. Works from any
# directory. The pictures of icons stay links to artwork/toolbar/: QInk's Help shows the icons QInk
# shows in their place (src/app/ui/helpbrowser.h).
set -euo pipefail
cd "$(dirname "$0")"
made=$(mktemp)
trap 'rm -f "$made"' EXIT
md2html --github --full-html --html-title=QInk --output="$made" QInkDoc.md
# md2html gives headings no names, which the links at the top of the manual go to: the names GitHub
# gives them. The style is the page's margins.
perl -CSD -pe '
  s{<h([1-6])>(.*?)</h\1>}{
    my ($level, $text) = ($1, $2);
    my $name = lc($text =~ s/<[^>]*>|&[^;]*;//gr);
    $name =~ s/[^\w -]//g;
    $name =~ tr/ /-/;
    "<h$level id=\"$name\">$text</h$level>"
  }ge;
  s{</head>}{<style>body { margin: 0 auto; max-width: 36em; padding: 50px; }</style>\n</head>};
' "$made" > QInkDoc.html
