# F-024: `stroke`, `text`, `image`, `background` and `page` are read at any depth and in any namespace

`tst_f024_unknown_elements.cpp` is a `Qt6::Test` case that links `QInkCore`
(`qink_add_test(tst_f024_unknown_elements)` in `tests/CMakeLists.txt`), run on the offscreen platform:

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
