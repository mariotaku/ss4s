# Simple Sink For Streaming

SS4S is a library to provide a simpler interface for playing audio/video streams.

## Video stats in playback modules

Build and deploy libss4s and its modules together. Both sides must use the same
`SS4S_LibraryContext` layout. The context carries no size or version, so a module
cannot safely check for `VideoStats.IsEnabled` in a shorter context from an older library.

Call `SS4S_LibraryVideoStatsEnabled()` before collecting latency data. It defaults
to enabled when a full-sized context sets the callback to `NULL`. Apps can call
`SS4S_PlayerSetVideoStatsEnabled()` to pause or resume collection.

## End-of-sequence NAL on webOS TVs with the K5LP chip

The K5LP decoder doesn't start a picture until data of the next one arrives. The `ndl-webos4` (H.264) and `smp-webos*`
(H.265) modules append an end-of-sequence NAL to each frame there, which saves about one frame of latency. It needs
`SS4S_VIDEO_FEED_DATA_FRAME_END` in the feed flags, and applies from the next time video is opened.

Set the environment variable `SS4S_WEBOS_END_OF_SEQUENCE` to `0` to turn it off, or to `1` to try it on another TV.
