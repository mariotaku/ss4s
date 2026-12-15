# Simple Sink For Streaming

SS4S is a library to provide a simpler interface for playing audio/video streams.

## Video stats in playback modules

Build and deploy libss4s and its modules together. Both sides must use the same
`SS4S_LibraryContext` layout. The context carries no size or version, so a module
cannot safely check for `VideoStats.IsEnabled` in a shorter context from an older library.

Call `SS4S_LibraryVideoStatsEnabled()` before collecting latency data. It defaults
to enabled when a full-sized context sets the callback to `NULL`. Apps can call
`SS4S_PlayerSetVideoStatsEnabled()` to pause or resume collection.
