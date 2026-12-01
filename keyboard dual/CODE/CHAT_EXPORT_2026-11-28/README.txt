MultiKey ESP32-C3 - chat export, 2026-11-28

CHAT_CONTEXT_EXPORT.md     Compressed project context for continuing in a new chat
                           (paste or attach it first). Supersedes ..\CHAT_CONTEXT_EXPORT.md.
CHAT_TRANSCRIPT.md         Readable conversation: your messages, the assistant's replies
                           and one line per tool call (tool outputs omitted).
session-transcript-raw.zip Full raw session export (JSONL transcript + metadata),
                           as produced by the app's Export.
TIMING_DIAGRAM.html        Interactive timing diagram (open in a browser). It shows the
                           first scheduler design: LED refresh on the 400 Hz scan-slot
                           grid (now "LED CLOCK GRID"). The current default, LED CLOCK
                           MAX (~740 Hz free-running DMA, 3.2 MHz encoding), is described
                           in CHAT_CONTEXT_EXPORT.md section 3.4 and TIMING.md.
