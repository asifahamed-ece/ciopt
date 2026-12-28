# Change Log

All notable changes to the "ciopt-core" extension will be documented in this file.

Check [Keep a Changelog](http://keepachangelog.com/) for recommendations on how to structure this file.

## [0.2.1] - 2026-12-28

### Changed

- The extension is now listed as **CiOpt: Embedded C Checker**, with a description and tags that mention the interrupt and FreeRTOS checks. The command name is the same

## [0.2.0] - 2026-12-28

### Added

- Checks for interrupt handlers and FreeRTOS tasks: calls that are unsafe or slow in an interrupt, waiting inside a critical section, tasks that return, and loops that wait for a variable without `volatile`
- `// ciopt-ignore: rule_name` silences a finding
- Findings are underlined in the code and listed in the Problems panel, with the rule name, the suggestion and the call path
- Setting `ciopt-core.analyzeOnSave`, off by default, analyzes C files when they are saved, without opening the report
- Settings for the analysis are read from `.ciopt.conf` in the workspace folder, or beside the file if no folder is open
- Works in untrusted workspaces: your code is only read, never run

## [0.1.1] - 2026-12-25

### Changed

- The extension is now listed as **CiOpt: C Complexity Analyzer**, with a clearer description and tags. The command name is the same
- Shorter README and smaller images

## [0.1.0] - 2026-12-24

### Fixed

- Functions rated INFO or WARNING were missing from the report
- Failures were shown as a finished analysis
- Text from the analyzed project was not escaped in the report
- VS Code froze during analysis; it can now be cancelled
- Unsaved changes were ignored

### Changed

- All findings of a function are shown, each with its suggestion
- One report panel is reused and opens beside the code
- C++ files are no longer offered for analysis

## [0.0.4]

- Initial release
