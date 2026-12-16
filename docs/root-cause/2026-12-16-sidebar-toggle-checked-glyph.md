# Sidebar Toggle Lost Its Glyph When Checked

## Symptom

The glyph of the new sidebar toggle turned white and disappeared from the
titlebar whenever the sidebar was expanded, which is the checked state of the
toggle.

Clicking the toggle first did nothing at all. That had a different cause, an
unused titlebar widget covering the spot, described in
`2026-12-16-unused-titlebar-widget-covered-titlebar.md`.

## Cause

DTK paints a checked flat icon button in the wrong color. `DStyle` draws the
glyph of an icon button in `State_On` with the highlighted-text color, which
is meant for a highlight background. A flat button never draws that
background, so the glyph ends up white on a light titlebar, and black on a
dark one.

## Fix

Build the toggle from a local `DIconButton` subclass whose `initStyleOption()`
drops `State_On`. The glyph then keeps its normal color while the button
still reports its checked state to assistive technology.

## Verification

- `testSidebarToggleFollowsDtkTitlebarDesign` checks that the widget under
  the toggle's center is the toggle itself, and that the glyph keeps enough
  contrast against the background in both states. The contrast assertion
  fails with `State_On` left in place.
- `testSidebarCollapseShrinksToIconRailAndRestoresWidth` and
  `testSidebarCollapsedStateSurvivesModeSwitchAndRestart` click the toggle to
  collapse and expand the sidebar.

The contrast check only covers the palette of the test run, and the offscreen
platform puts the titlebar in embed mode where the application icon is
hidden, so the toggle's position relative to the icon was not measured on
screen.

## Prevention

When a DTK flat icon button is checkable, check how the checked state is
painted; `DTitlebar::setSidebarHelper()` has the same white-glyph problem.
