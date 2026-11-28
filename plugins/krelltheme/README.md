# KrellTheme

KrellTheme rotates installed themes in the background. It does not add a
monitor panel or require any network connection.

In **Settings > Plugins > KrellTheme**, check at least two installed themes,
set an interval from 1 minute to 24 hours, pick alphabetical order or shuffle,
and turn on rotation. The first switch happens after the selected interval.
Missing or invalid themes and the currently active theme are skipped.

Settings apply immediately to this instance only. When Settings is open, an
automatic switch is skipped. Rotation does not overwrite the manually selected
startup theme. A manual switch via Appearance or the keyboard keeps working.

Build the `krelltheme` target and use it with a Krellix build supporting the
background plugin interface. Older hosts can still load the module but cannot
run it. No existing plugin interfaces or monitor settings are changed.
