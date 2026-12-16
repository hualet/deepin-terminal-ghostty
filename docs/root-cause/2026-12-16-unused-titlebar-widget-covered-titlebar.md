# Unused Titlebar Widget Covered the Titlebar

## Symptom

Clicks on the top-left corner of the titlebar, where the application icon
sits, had no effect. Nothing on screen hinted at why.

## Cause

`MainWindow` keeps one custom titlebar widget per tab mode and hands the
active one to `DTitlebar::setCustomWidget()`. The widget of the other mode is
never put in a layout, but it is still a child of the window. A child of a
shown window that has no layout is displayed at its default geometry,
`(0, 0, 100x30)`, on top of the titlebar's top-left corner. It paints
nothing, so it cannot be seen, but it takes every mouse event that lands on
it instead of the titlebar. In vertical mode that is the tab titlebar
widget; in horizontal mode it is the compact one.

## Fix

Hide the titlebar widget of the mode that is not in use, and show the used
one explicitly, in `MainWindow::updateTitlebarPresentation()`.

## Verification

`testUnusedTitlebarWidgetDoesNotCoverTitlebar` checks in both tab modes that
the widget of the unused mode is hidden, and that it is no longer the widget
found at the position it used to cover. The first assertion fails without the
fix.

The offscreen platform puts the titlebar in embed mode, where the
application icon is hidden, so the covered area was not measured on screen.

## Prevention

- A widget that is swapped out of a layout must be hidden, or it keeps its
  last or default geometry on screen.
- When a click has no effect, ask `QApplication::widgetAt()` which widget is
  at that position; an invisible widget can still take the event.
