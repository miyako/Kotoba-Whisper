---
title: Errors
description: Error codes returned by the component and exit statuses of the CLI.
---

## Component error codes

| Code | Meaning |
| --- | --- |
| `invalid_argument` | Missing model or audio file, or an unusable option |
| `missing_executable` | No bundled executable for the target |
| `unsupported_platform` | Not macOS or Windows |
| `unsupported_architecture` | The target does not match the platform |
| `launch_failed` | 4D could not start the process |
| `process_error` | The system worker reported an error |
| `process_terminated` | Abnormal exit or timeout |
| `cli_error` | The CLI exited with a non-zero status |
| `invalid_protocol` | The response was not the expected JSON |

For `cli_error`, `error.message` is the CLI's diagnostic line, for example
`[error] invalid_arguments: --beam-size must be between 1 and 20 (--beam-size=50)`.

## CLI exit statuses

| Status | Category |
| --- | --- |
| 0 | Success |
| 1 | Internal error |
| 2 | Arguments or configuration |
| 3 | Model |
| 4 | Audio or permission |
| 5 | Inference |
| 6 | Network |
| 7 | Output or protocol |
