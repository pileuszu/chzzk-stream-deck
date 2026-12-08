# DirectShow output filter support

The files in `source/` and `dshowcapture.hpp` are the unmodified output-filter
subset of OBS Project's libdshowcapture, from the official OBS Studio **32.0.1**
source release, `deps/libdshowcapture/src/`.

Source archive: https://github.com/obsproject/obs-studio/releases/tag/32.0.1

Archive SHA-256: `72b19fcc970f9b066b512326a3377526e1eefb0ca1eb92cf89af26a1167f2fe35`.

Copyright (C) 2023 Lain Bailey and contributors. Licensed under
**LGPL-2.1-or-later**, retained in each source file and [COPYING](COPYING).
This license applies to this library even though the dashboard's own code is MIT.

`chzzk-camera.dll` links this library. The release includes all corresponding
camera/library sources and CMake files so it can be rebuilt/relinked with a
modified library using `npm run build:native`. The standalone engine shares only
our own `camera_shared.hpp` protocol; it does not link this library or OBS.
No OBS executable, plugin, shared-memory queue, branding or virtual-camera GUID
is reused by the new camera. The independent camera has its own GUID and name.
