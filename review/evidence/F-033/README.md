# F-033: a failing recovery copy is told once, in the status bar only

No test of its own: the window test of F-008
(`review/evidence/F-008/tst_f008_control_character.cpp`, `pastedVerticalTabDoesNotStopSaving`)
shows it. Build and run it as `review/evidence/F-008/README.md` says. At 263abef it prints:

```
QINFO  : TestF008::pastedVerticalTabDoesNotStopSaving() recovery copies: QList() Autosave::failed emitted: 1 status bar: "Could not keep a copy of unsaved changes in /tmp/tst_f008_control_character-YNUVsv"
```

The copy could not be written, `Autosave::failed` was emitted, and all the user gets is one
status bar message (`src/app/ui/mainwindow.cpp:252-257`, shown only the first time until a copy
succeeds again). No test in `tests/` covers what the user is shown when copies fail.
