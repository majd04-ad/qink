# F-027: no description of the `.qink` format; the "file format notes" describe another one

Nothing to build. `check.log` is the output of these commands, run in a checkout of the reviewed commit:

    head -4 docs/line-based-file-format.md; sed -n 44,49p docs/line-based-file-format.md
    grep -rn "line-based\|src/xopp.cpp" CLAUDE.md README.md docs/*.md
    ls src/xopp.cpp src/core/formats/xopp.cpp
    grep -rln "docversion" docs/ src/version.h | sort
    grep -rn "pressures=\|capStyle\|matrix=" docs/*.md docs/adr/*.md

What they show: `docs/line-based-file-format.md` is a draft of a line-based text format
(`MrDoc; doc-version:1; app-version:0.0.1`) that no version of MrWriter or QInk reads or writes;
CLAUDE.md lists it as "the line-based file format notes" and names `src/xopp.cpp`, which is now
`src/core/formats/xopp.cpp`; `docversion` is explained only in the comment of `src/version.h` and in
four ADRs, each for the one change it made; the attributes of a stroke (`pressures`), the order of a
`matrix`, the units and the colour form are described nowhere outside the code.

What a `.qink` holds today, as written by the reviewed commit, is in the area file
(`review/areas/14-format-freeze.md`, "What 1.0 writes today").

## Added by the verifier (v14)

`check-v14.log` has one command for each difference the finding lists (the first log covers only
the first two). Three of the reviewer's "said nowhere" items were wrong and are corrected in the
finding: what `fill` means is in ADR 0024 lines 20-21, that pressures are relative to the pen
width is in ADR 0009 lines 33-34, and the unit (a point) is in ADR 0010 lines 8-9; the entry limit
is in ADR 0031 and ADR 0036. They are said in the record of a decision each, not in a description
of the format, which is what the finding is about.
