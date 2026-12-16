# Current Tab Ring Stayed on the Previous Tab

## Symptom

In the vertical sidebar, switching to another tab left the blue ring around
the icon of the tab that was current before, and the new current tab got
none. The ring caught up only when something unrelated applied the sidebar's
style sheet again, such as a font or palette change.

## Cause

The ring of a tab icon is styled by
`#verticalTabSection[isCurrent="true"] #verticalTabBadge`. Qt style sheets
match the rules of a widget once, when the widget is polished, and cache the
result. The badge got its rules while its tab was current, or not, and kept
that result. When the current tab changed, only the section itself was
polished again. That refreshed the rules of the section, not those of its
children.

## Fix

`updateSectionHeader()` polishes the child widgets of the tab again whenever
the tab gains or loses `isCurrent`.

## Verification

- `testVerticalSidebarBadgeTintFollowsCurrentTab` samples the ring of both
  tabs before and after the current tab changes, without processing events in
  between. Processing them would let a pending font or palette change apply
  the style sheet again and hide the stale rule: an earlier version of the
  test passed on unfixed sources when it ran after a test that leaves such a
  change pending. The assertions fail on unfixed sources alone and after four
  other tests.
- Measured on unmodified sources with a shown window: after clicking another
  tab, the ring was still on the previous tab 200 ms later.
- `testSidebarCollapsedTileKeepsStatusAndActivatesTab` checks the same on
  collapsed tiles.

## Prevention

- When a style sheet rule keys on a property of an ancestor, polish the
  descendants again when that property changes.
- A regression test for a stale style should assert before the event loop
  runs again, and should be checked unfixed in more than one test order.
