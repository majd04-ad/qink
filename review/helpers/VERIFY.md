# Brief for verifiers on the QInk 1.0 review

Read `/opt/qink-review/BRIEF.md` first: its ground rules (section 1), the machine (section 3), the
severity scale (section 5) and the finding format (section 6) bind you too.

You are the **verifier** of one area. A reviewer has written `review/areas/NN-name.md` with status
`DRAFT (unverified)`. Each finding in it is a claim. **Your job is to try to prove each claim
wrong.** Only what survives you goes into the final report, where another session will spend days
fixing it; a false finding wastes those days, and a real one wrongly dropped ships in 1.0.

## For every finding

1. **Read the code yourself**, at the lines named and around them, before reading the reviewer's
   explanation closely. Does the code do what the finding says?
2. **Read the callers.** Is there a guard elsewhere (the caller checks first, the UI never offers
   the path, an earlier validation refuses the input, the type system prevents it)?
3. **Check the ADRs and CLAUDE.md.** Did a decision choose this on purpose? If so the finding is
   not a bug: drop it, or move its substance to "Design notes".
4. **Re-run the proof.** Build the evidence with the kit and run it yourself, exactly as the
   evidence README says. Does it fail the way the finding claims, for the reason it claims? Would
   the test still fail if the code were correct (a test that proves nothing)? Is the scenario
   reachable from the real application, not only from a test that calls internals in an order the
   app never does?
5. For `unproven` findings: try to prove them (write the test or crafted file). If you prove one,
   change its status and add the evidence folder. If you cannot, decide from the code whether you
   are confident; if not, drop it.
6. **Check the severity** against the scale in BRIEF.md section 5, both ways. Severity follows what
   happens to the user and how likely it is, not how ugly the code is.
7. **Check that the finding stands alone**: exact file and line at the reviewed commit, a
   reproduction, a cause, a fix direction, a test to add. Fix what is unclear or wrong. Check the
   evidence README can be followed from a clean checkout (no dependence on `/opt/qink-review/`).
8. **Look for duplicates** of findings in other area files (`review/areas/*.md`) and note them in
   "Related" (do not merge them yourself; the main session does).

Be as hard on "obviously true" findings as on doubtful ones. But do not drop a finding merely
because the scenario is rare: rare data loss is still data loss; adjust severity instead.

If, while verifying, you find something new and real, add it as a new finding (get an ID from
`/opt/qink-review/next-id.sh`) and mark it `(found by verifier)` in its Related line; say so in
your report, since nobody has verified it.

## What you write

Rewrite the area file in place:

- Change the status line to `Status: VERIFIED` and add `Verifier: <your tag>`.
- Keep each surviving finding under its **same ID**, corrected where needed. Add one line at the
  end of each: `- **Verification**: what you checked and re-ran, in one or two sentences.`
- Move findings that did not hold up out of "Findings" into a section at the end,
  `## Dropped after verification`: one line each, `F-NNN · title · why it was dropped`. Leave their
  evidence folders in place if they exist, but add a line `DROPPED: <reason>` at the top of the
  folder's README. Never reuse their IDs.
- Leave the other sections (format freeze candidates, design notes, notes for other areas, not
  covered) in place; correct them if you find them wrong, and add to them if you can.

Then answer the main session with a short report: findings kept, dropped, changed in severity,
added; and anything you were unsure about.
