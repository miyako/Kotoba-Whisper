# _CLI (internal convention)

`cs._CLI.new(executableName : Text; target : Text)` is the reusable bundled
executable resolver. The host can technically access `cs.KotobaWhisper._CLI`;
underscore naming is not true private access in 4D.

This resolves a standalone CLI for separate-process execution, not a native
4D plug-in. A plug-in must be installed in the host; this resolver and component
packaging cannot privately load/deploy it or satisfy that installation requirement.

`execute(arguments : Collection; timeout : Integer) : Object` selects
`/RESOURCES/bin/macOS/<name>`, `/RESOURCES/bin/Windows/<name>.exe` or
`/RESOURCES/bin/WindowsARM/<name>.exe`, checks existence, expands the virtual
File to a physical path using `File(file.platformPath; fk platform path)`, then
delegates to `_Process`. There is deliberately no PATH search, permission repair,
shell or download.

macOS default/`macOS-universal` uses the two-slice executable. Windows accepts
explicit `Windows-x64` (default) or `WindowsARM`; the caller chooses, because the
architecture is never inferred from processor names. Unknown selection or OS
returns an explicit error. The optional `timeout` (seconds, minimum 30) bounds
long transcriptions; see [Transcriber](Transcriber.md) for the common
result/error shape.

The read-only `compiled` Boolean evaluates `Is compiled mode` inside the
component. The release host fixture uses it to reject an interpreted fallback.
