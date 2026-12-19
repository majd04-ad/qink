# F-024: `stroke`, `text`, `image`, `background` and `page` are read at any depth and in any namespace

`tst_f024_unknown_elements.cpp` is a `Qt6::Test` case that links `QInkCore`
(`qink_add_test(tst_f024_unknown_elements QInkCore)` in `tests/CMakeLists.txt`), run on the offscreen platform:

    QT_QPA_PLATFORM=offscreen build/bin/tst_f024_unknown_elements

Each row is a `docversion="8"` page with one stroke of its own and something a later version might
add, inside an element today's reader does not know. Observed at the reviewed commit
(`tst_f024_unknown_elements.log`), all five rows fail:

    a bin of deleted strokes            page 1 holds ("stroke", "stroke", "stroke")   <deleted> is looked into
    a template's page inside a page     pages 2                                       a nested <page> is a page
    an embedded SVG drawing             page 1 holds ("stroke", "text", "image")      SVG's <text> and <image>
    a stroke of another namespace       page 1 holds ("stroke", "stroke")             <x:stroke xmlns:x="urn:example:other">
    a note with its own text element    page 1 holds ("stroke", "text")               <comment><text>

The only notice is the log line "has document version 8 but this build knows 7" (the window shows one
box when the file opens, F-012). Saving writes what was read as the page's own ink.

## Added by the verifier (v14)

`tst_f024_more_probes.cpp` (same way to build; it prints, it asserts nothing) and its log show three
more things the reader does with a `docversion="8"` page:

    text with a child element (rich text)       opened false   <text>a<span>b</span></text>: the whole file is refused
    svg text with tspan in unknown wrapper      opened false   the same for a <text> of SVG anywhere in the file
    stroke with a child element                 opened false   <stroke ...>1 1 2 2<time>5</time></stroke>
    background nested in unknown                opened true    "#ff000000" "graph": <theme><background/></theme> set the page's colour and paper
    second hidden layer                         opened true    ("stroke", "stroke"): <layer hidden="true"> is shown
    default namespace on root                   opened true    a root with xmlns="..." reads as before
    title holding text element                  opened false   <title><text>x</text></title> before the first page: refused

The refusals come from `QXmlStreamReader::readElementText()` (`text.cpp:76`, `stroke.cpp:397`), which
by default raises an error at a child element, and from `document.cpp:339-341`.

Note by the verifier (v14): copy `tst_f024_unknown_elements.cpp` into `tests/` before adding the line `qink_add_test(tst_f024_unknown_elements QInkCore)` (the function builds `tests/<name>.cpp`), then configure and build as CLAUDE.md section 2 says. Re-run by the verifier at the reviewed commit with Qt 6.8.3: same output as the log here.

Note by the verifier (v14): `tst_f024_more_probes.cpp` is built the same way (`qink_add_test(tst_f024_more_probes QInkCore)`).
