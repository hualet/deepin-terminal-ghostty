# Collapsed Sidebar Left an Empty Strip

## Symptom

After collapsing the vertical sidebar, the icon rail was 56 px wide but the
terminals did not start until 93 px: an empty strip sat between the rail and
the splitter handle, so the collapsed sidebar looked too wide.

## Cause

**The scroll area asked for room the rail cannot spare.** `QSplitter` never
makes a child smaller than `qMax(minimumSizeHint(), minimumSize())`.
`MainWindow` fixed the collapsed sidebar at the width of the rail, but the
sidebar reported the minimum size hint of its `QScrollArea`, which is 92 px
on both the real X11 platform and offscreen: the size of two classic scroll
bars that the rail never shows, because the chameleon scroll bars overlay the
content. The splitter therefore reserved 92 px, the widget clamped itself to
56 px, and the difference was left empty.

## Fix

`VerticalTabSidebar::minimumSizeHint()` reports `collapsedWidth()` while
collapsed.

## Verification

`testSidebarCollapseShrinksToIconRailAndRestoresWidth` checks the minimum
size hint, the width the splitter allocates, and that the terminal stack
starts right after the handle, also after a window resize and after dragging
the handle. The assertions fail with the override removed.

Measured on the real X11 platform (xcb, scale factor 2) with an unmapped
window: the splitter reports 56 px for the rail before and after a resize,
and the viewport stays 56 px wide when a vertical scroll bar is needed.

## Prevention

- Assert on what the parent layout allocates, not only on the widget's own
  size. A widget clamped by its minimum and maximum width hides the mismatch.
- Do not size a collapsed or icon-only widget from the minimum size hints of
  its scroll areas.
