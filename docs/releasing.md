# Making a release

1. **The version** in `src/version.h`: the numbers, and `VERSION_SUFFIX` (`"-beta.1"`, or `""` for a
   release). Everything else takes it from there.
2. **The release** at the top of the list in `artwork/io.github.majd04_ad.QInk.metainfo.xml`, with its
   date; a label follows a tilde there (`0.5.0~beta.1`). CI fails while it differs from `src/version.h`.
3. **The README.** For a version without a label, the note "QInk is beta software" goes. The release
   workflow fails while it is there.
4. **The manual** (`docs/QInkDoc.md`, then `cd docs && ./make_doc.sh`): what is new is in it, and its
   Files part says which older versions open the files.
5. **The format.** If `DOC_VERSION` was raised since the last release: `docs/file-format.md` describes
   it, and `tests/data/format/` has a file of it.
6. **Try the packages**: push the commit to a branch named `packaging/...`, which builds them without a
   release. Start each on its system.
7. **The tag**, once CI is green: `git tag -a v0.5.0-beta.1`. Its message is the release's notes, from
   the third line on: a title, an empty line, then what is new.
8. **The draft release** appears on GitHub once the tests have passed on every system and the packages
   are built. Read it, try the packages, then publish it.

What the packages are, and why: [ADR 0012](adr/0012-release-packages.md).
