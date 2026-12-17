#pragma once

#include <QEasingCurve>

// Motion shared by the panels at the sides of the window: the remote
// management panel slides in and out with it, and the vertical tab sidebar
// folds into its icon rail and unfolds with it.
constexpr int kPanelMotionDurationMs = 250;
constexpr auto kPanelMotionCurve = QEasingCurve::OutQuad;
